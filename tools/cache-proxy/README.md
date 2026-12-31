# 飞雪音乐 · 上游缓存代理（Cloudflare Worker）

一句话：**把所有客户端对 GD音乐台的请求收敛成一份共享缓存**，同一个查询全网只回源一次。
它不破解限流、不改上游内容、不伪造身份，只是「缓存 + 复用 + 遵守 Retry-After」。

## 为什么需要它

上游接口单请求常要 5–23 秒，突发几个请求就返回 `503` / `521`（详见 `docs/api-status.md`）。
单个客户端再怎么优化，只要用户量上来，回源次数还是会撞墙。把缓存放到边缘，让 N 个客户端共享 1 次回源，是唯一能把请求数压下一个数量级的手段。

## 部署

```bash
cd tools/cache-proxy
npx wrangler login        # 首次
npx wrangler deploy       # 得到 https://feixue-api.<子域>.workers.dev
```

## 让应用用上它

接口地址支持三种覆盖方式，优先级从高到低：

1. 环境变量 `FEIXUE_API_BASE`（Android 不方便设置，主要用于桌面端 / 调试）
2. `QSettings` 的 `api/base`（设置页里「接口基址」项，改完重启生效）
3. 内置默认 `https://music-api.gdstudio.xyz/api.php`

填自己的地址即可，例如：

```
https://feixue-api.xxx.workers.dev/api.php
```

## 缓存策略（秒）

| 接口 | TTL | 说明 |
| --- | --- | --- |
| `url` | 720 | 直链本身有时效，取 12 分钟；空结果只缓存 3 分钟 |
| `lyric` | 7 天 | 歌词基本不变 |
| `pic` | 30 天 | 封面 URL 基本不变 |
| `playlist` | 6 小时 | 榜单 / 歌单 |
| `search` | 1 小时 | 搜索结果 |

## 行为

- 只处理 `types` 属于上表的 GET 请求，其他一律 `400`，不做通用开放代理。
- 缓存键对查询参数排序后规范化，`pages=1&count=20` 和 `count=20&pages=1` 命中同一条。
- 命中返回 `x-proxy-cache: HIT`，未命中 `MISS`，方便用 `curl -I` 自证。
- 上游 `429` / `5xx` 时按 `Retry-After`（最多等 8 秒）重试 1 次；仍失败就原样返回错误，**且不缓存错误**。
- 同一时刻相同 URL 只回源一次（单实例在途去重）。

## 自测

```bash
# 第一次：MISS 且耗时较长
curl -s -D - "https://<你的域名>/api.php?types=lyric&id=347230&source=netease" -o /dev/null | grep -i x-proxy-cache
# 第二次：HIT 且几乎瞬时
curl -s -D - "https://<你的域名>/api.php?types=lyric&id=347230&source=netease" -o /dev/null | grep -i x-proxy-cache
```

## 注意

- 这是自建服务，请遵守上游的使用条款与频率约定；不要把 Cloudflare 免费额度当作「无限配额」。
- Worker 换域名/换账号不影响客户端，只需改一次 `api/base`。
