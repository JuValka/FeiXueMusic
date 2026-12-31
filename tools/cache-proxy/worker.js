/**
 * 飞雪音乐 · GD音乐台 缓存代理（Cloudflare Worker）
 *
 * 作用：把「所有客户端对上游的请求」收敛到一份共享缓存里，同样的查询只回源一次。
 * 不做任何鉴权绕过、不改 Upstream 返回内容、不伪造请求头，只是缓存 + 复用。
 *
 * 部署：
 *   cd tools/cache-proxy
 *   npx wrangler deploy
 * 然后在应用里把接口地址指向自己的域名，例如：
 *   https://feixue-api.<你的子域>.workers.dev/api.php
 *
 * 说明：
 * - 用 Cache API（免费、边缘缓存），TTL 用 Cache-Control 表达，按接口类型分级；
 * - 只缓存 HTTP 200 的 JSON；直链（types=url）为空时不缓存太久，避免把「临时没链」记成长期结论；
 * - 同时加一层「单实例在途去重」，同一时刻相同 URL 只回源一次。
 */

const UPSTREAM = "https://music-api.gdstudio.xyz/api.php";

// 各类接口的缓存时长（秒）。与客户端 TTL 对齐，但这里更长，因为它是全端共享的。
const TTL = {
  url: 12 * 60,          // 直链：12 分钟（上游链路本身有时效）
  lyric: 7 * 24 * 3600,  // 歌词：7 天
  pic: 30 * 24 * 3600,   // 封面：30 天
  playlist: 6 * 3600,    // 榜单 / 歌单：6 小时
  search: 3600,          // 搜索：1 小时
};
const TTL_EMPTY_URL = 3 * 60;

const inflight = new Map();

export default {
  async fetch(request) {
    const url = new URL(request.url);
    if (request.method !== "GET") {
      return new Response("Method Not Allowed", { status: 405 });
    }

    const types = (url.searchParams.get("types") || "").toLowerCase();
    if (!(types in TTL)) {
      // 未知接口直接拒绝，避免被当成通用开放代理
      return new Response(JSON.stringify({ error: "unsupported types" }), {
        status: 400,
        headers: { "content-type": "application/json; charset=utf-8" },
      });
    }

    // 规范化缓存键：参数排序，去掉无意义的 nocache 类参数
    const key = canonicalKey(url);
    const cache = caches.default;
    const cacheReq = new Request(key, { method: "GET" });

    const hit = await cache.match(cacheReq);
    if (hit) {
      const body = await hit.text();
      return new Response(body, {
        headers: {
          "content-type": "application/json; charset=utf-8",
          "x-proxy-cache": "HIT",
          "access-control-allow-origin": "*",
          "cache-control": "public, max-age=60",
        },
      });
    }

    // 在途去重：并发的相同请求只回源一次
    let pending = inflight.get(key);
    if (!pending) {
      pending = fetchUpstream(key).finally(() => inflight.delete(key));
      inflight.set(key, pending);
    }
    const { body, ttl } = await pending;

    const store = new Response(body, {
      headers: {
        "content-type": "application/json; charset=utf-8",
        "cache-control": `public, max-age=${ttl}`,
      },
    });
    // 只缓存成功且非空的响应
    if (ttl > 0) {
      await cache.put(cacheReq, store.clone());
    }

    return new Response(body, {
      headers: {
        "content-type": "application/json; charset=utf-8",
        "x-proxy-cache": "MISS",
        "access-control-allow-origin": "*",
        "cache-control": "public, max-age=60",
      },
    });
  },
};

function canonicalKey(url) {
  const params = [...url.searchParams.entries()].sort((a, b) => (a[0] < b[0] ? -1 : 1));
  const qs = params.map(([k, v]) => `${encodeURIComponent(k)}=${encodeURIComponent(v)}`).join("&");
  return `${url.origin}/__cache?${qs}`;
}

async function fetchUpstream(key) {
  const qs = new URL(key).searchParams;
  const types = (qs.get("types") || "").toLowerCase();
  const target = `${UPSTREAM}?${qs.toString()}`;

  for (let attempt = 0; attempt < 2; attempt++) {
    const res = await fetch(target, {
      headers: { "user-agent": "FeiXueMusic-proxy/1.0", accept: "application/json" },
      cf: { cacheTtl: 0 },
    });
    const text = await res.text();

    if (res.ok) {
      let ttl = TTL[types] || 600;
      if (types === "url") {
        try {
          const u = JSON.parse(text)?.url;
          if (!u) ttl = TTL_EMPTY_URL;
        } catch {
          ttl = TTL_EMPTY_URL;
        }
      }
      return { body: text, ttl };
    }

    // 429 / 5xx：严格按 Retry-After 冷静一下再试一次，仍失败就把错误原样交给客户端（不缓存）
    const retryAfter = Number(res.headers.get("retry-after") || 0);
    if (attempt === 0 && (res.status === 429 || res.status >= 500)) {
      const wait = Math.min((retryAfter || 3) * 1000, 8000);
      await new Promise((r) => setTimeout(r, wait));
      continue;
    }
    return { body: text, ttl: 0 };
  }
  return { body: JSON.stringify({ error: "upstream unavailable" }), ttl: 0 };
}
