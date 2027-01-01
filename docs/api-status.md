# 上游接口状态码与请求配额说明

> 对象：GD音乐台接口 `https://music-api.gdstudio.xyz/api.php`（Cloudflare + envoy 前置）
> 实测时间：2026-12-29，出口位于欧洲（cf-ray `-AMS` / `-LAX`）

## 一、接口返回形态

| 场景 | Content-Type | 结构 |
| --- | --- | --- |
| 正常 | `application/json` | 数组（search）或对象（playlist / url / lyric / pic） |
| 被 Cloudflare 拦截 | `text/plain` 或 `application/json` | `error code: 1015` / `error code: 5xx` |
| 源站自己报错 | `text/html` | nginx 的 `<title>503 Service Temporarily Unavailable</title>` 页面 |

**关键点**：`503` / `521` 这类响应体是 **HTML 而不是 JSON**，所以客户端绝不能「先当 JSON 解析再看错误」——必须先看 HTTP 状态码，非 2xx 直接走失败分支。

## 二、状态码含义与实测

| 状态码 | 含义 | 谁产生 | 客户端能做与不能做 |
| --- | --- | --- | --- |
| 200 | 正常返回 | 源站 | 正常使用；顺便缓存 |
| 429 | 请求过多 | Cloudflare 规则 / 源站限流 | **不能跳过**：必须按 `Retry-After` 或指数退避降频，降低并发 |
| 1015 | `error code: 1015`：站点被 CF 限速 | Cloudflare | 同 429；这是「你打太快了」的另一种写法 |
| 503 | `Service Temporarily Unavailable`（HTML） | 源站 nginx / envoy | 上游过载或正在限流，**不是客户端错**；短退避 10–30s 再试 |
| 521 | `Web server is down`（`error code: 521`） | Cloudflare 回源失败 | **源站宕机/被断开**，客户端无能为力，只能等 + 用缓存 |
| 522 / 523 / 524 | 连接超时 / 源站不可达 / 回源超时 | Cloudflare | 同 521，退避更久（30–120s） |
| 502 / 504 | 网关错误 / 网关超时 | envoy | 同 503，短退避 |
| 403 | 被拦截（UA / 地区 / 规则） | Cloudflare | 别换 UA 硬顶；换合规的接入方式 |
| 5xx 持续 | 源站故障期间 | — | 熔断，直接用磁盘缓存出声，停止回源 |

### 实测记录（2026-12-29）

1. `types=playlist` 首次 `521`（2.4s，`server: envoy`，body `error code: 521`）
2. `types=search` 首次 `521`（2.1s）
3. `types=url` / `types=lyric` 同时段 **200**（5.6s / 6.3s）→ 说明不是全站限流，而是**按路由/实例的可用性差异**
4. 连续 8 并发 `types=search` → 全部 `503`（HTML），其中 1 个连接直接失败
5. 静默 25s 后单发 `types=search` → **200**（14.6s），说明 `503` 是**突发即触发、退避即恢复**的过载保护
6. 《热歌榜》`types=playlist` 恢复后 200，但耗时 23s
7. **521 响应自带 `Retry-After: 120`**（Cloudflare 回源失败提示），实测必须尊重，否则会连续撞墙
8. 短时间内连发 6 个请求（含重试）后，`types=lyric` 收到 **`429` 且带 `Retry-After: 10`** → 说明全局限流阈值不高，客户端必须自己限速
9. 再次压测（把令牌桶降到 15 次/分钟）后不再出现 429，只出现 521 → **限速确实能把 429 消掉，但救不了源站宕机**

**结论**：目前主要瓶颈不是 HTTP 429，而是**源站吞吐极低（单请求 5–23s）+ 突发即 503 + 偶发 521 宕机**。任何「多线程猛刷」都会立刻把接口打成 503。

## 三、所以「跳过限制」的正确做法

429 / 503 / 521 都不能从客户端绕过，能做的只有三件事：

1. **降频到阈值以下**：全局令牌桶（当前实现 0.25 个/秒 ≈ 15 次/分钟，桶容量 3，并发 2）。实测 24 次/分钟仍会撞 429，15 次/分钟才稳定。
2. **把请求换成缓存命中**：直链 40 分钟、歌词 30 天、封面 7 天、榜单 6 小时、搜索 1 小时，磁盘 + 内存两级。
3. **把回源集中到自己的缓存层**：`tools/cache-proxy`（Cloudflare Worker）让所有客户端共享一份缓存，同一个查询全网只回源一次；上游 503/521 时它还能顶住并返回上一次的结果。

外加客户端必须做的：

- 遵守 `Retry-After`（有就照做，这是最不容易再撞墙的）；
- 无 `Retry-After` 时用指数退避 + 抖动，而不是固定间隔猛retry；
- 按接口类型熔断（`url` 挂了不影响 `lyric`，实测同一时刻确实存在 `url` 200 而 `playlist` 521），失败连击越多熔断越久，最多 5 分钟；
- **只有 429 / 1015 冻结整个出口**（按 IP 计），521 / 503 只熔断出事的那一类接口，避免榜单故障连坐播放；
- 5xx/429 期间**快速失败**，让播放器走自己的延迟重试并给用户提示，别让 UI 一直转圈。

## 四、当前实现对应的参数

| 项 | 值 | 位置 |
| --- | --- | --- |
| 令牌桶 | 容量 3、0.25 个/秒（15 次/分钟） | `src/MusicApi.cpp` `kBucketCap` / `kRefillPerSec` |
| 并发 | 2 | `MusicApi::kConcurrency` |
| 队列优先级 | url > lyric > search/playlist > pic | `MusicApi::priorityOf` |
| 就地重试 | 1 次，且冷却 ≤ 8s 才就地重试 | `kMaxAttempts` |
| 退避 | base × 2^attempt × 抖动(0.75–1.25)，上限 120s | `MusicApi::backoffMs` |
| 熔断 | 按接口类型；源站宕机最多 60s、限流最多 120s；连续 3 次后 `break × streak`，上限 5 分钟 | `_failStreak` / `_breakUntil` |
| 缓存 | 磁盘 JSON，启动时清理过期，超 4000 条按到期时间裁一半 | `loadDiskCache` |

第 3 条（自建缓存代理）是唯一能把「请求数」真正压下一个数量级的手段，部署见 `tools/cache-proxy/README.md`。

---

## 五、2027-01-01 复测（本轮结论）

同一台机器重新压测，结论和 2026-12-29 有出入，**当前根本没有 429**：

| 测试 | 结果 |
| --- | --- |
| 单发 `types=search`（各音源） | 200，但耗时 **13–16 秒**；`source=kuwo / tencent / tidal` → **400 "Value of `source` is not supported"** |
| 单发 `types=url` / `types=lyric` | 200（`url` 13s，`lyric` 秒回） |
| 6 并发 `search` | `200 200 200 200 503 503`，**没有 429** |
| 20 连发（0.3s 间隔）`url` | 200×12 / 503×8，**没有 429** |
| 随后全站任意接口（`url`/`lyric`/`search`/`playlist`） | 全部 **521**（`error code: 521`，<1s 返回），源站整体宕机 |
| 其它 host（`api.gdstudio.xyz`、`gdstudio.xyz`） | 不存在 / 400，**没有可用镜像域名** |

结论：

1. **429 不是当前瓶颈**，5xx（尤其 521）才是；把 503 当 429 处理会直接冻结榜单好几分钟，这是「榜单加载不出来」的主因。
2. `503` 是源站过载保护，出现率约 40%，但**返回很快**，多试几次就能成 → 用 1.2s/2.4s/4.8s 快速重试（最多 4 次）。
3. `521` 是回源失败/源站宕机，**整站一起 521 时客户端无能为力**；唯一能保住体验的是磁盘里的「最后一份好数据」→ 失败后直接展示过期缓存。
4. 上游 `source` 只支持 **netease / joox**，`kuwo` 已不可用 → 换源兜底改成 netease ⇄ joox。
5. 「绕过限制」在技术上不成立，也不做（伪造 `cf_clearance`、换 UA 硬顶都属于滥用）。能做的只有：降频、缓存、预取、自建缓存代理（`tools/cache-proxy`）。

---

## 六、自建接口联调：忽略 429（强制调用）模式

接口是自己部署的时候，客户端的自动降频会把「服务端到底怎么回」这件事藏起来。设置页
「接口调试」里提供了联调模式：

- **忽略 429（强制调用）** 开关（持久化在 `QSettings: api/ignore429`）
  - 429 / 1015 不再触发全局冷却，也不做退避
  - 第 1 次重试**换方法**：同一个接口改用 `POST`（form-urlencoded，参数放 body）
  - 第 2 次及以后：`GET` 并追加 `_fx=<毫秒时间戳>`，绕过中间层缓存，确保请求真的打到服务端
  - 最多重试 **60 次**，间隔固定 800ms；每次都在日志与设置页输出一行定位信息：
    `[429] url attempt 3/60 retryAfter=7 server=nginx cf-ray=- cf-mitigated=- body=...`
    - `cf-ray` 有值 + `server=cloudflare` → **Cloudflare 拦的**（人机校验/规则），不是你的服务端
    - `server=你的服务端` / `cf-ray=-` → 是**你自己的服务端返回的 429**，可以顺着这个 attempt 序列查
    - `cf-mitigated=challenge` → 命中的是 CF 人机校验，重试不会通过
- **接口基址** 输入框：改完立即生效，写入 `QSettings: api/base`（与 AppSettings 共用一份）
- **连发自检 ×3 / ×5 / ×10**：对 url 接口连发 N 次，逐条显示 `HTTP 状态 / 耗时 / 响应片段`，并把同样的内容打到日志 `[Probe]`

联调优先用环境变量（优先级最高，会锁定基址不被界面覆盖）：

```bash
FEIXUE_API_BASE=https://你的接口/api.php FEIXUE_TEST_429=1 ./appSolaraQt
FEIXUE_API_BASE=https://你的接口/api.php FEIXUE_PROBE=5 ./appSolaraQt
```

验证记录（本地 mock：GET 返回 429 + `Retry-After: 7`，POST 返回 200）：

```
[MusicApi] "url" HTTP 429 已忽略（验证模式）→ 强制重试 attempt 1 POST
SRV GET  /api.php?types=url&br=320&id=347230&source=netease            429
SRV POST body: types=url&br=320&id=347230&source=netease&              200
```

关闭开关即恢复正式行为：429 按 `Retry-After` 全局限频 + 指数退避。

---

## 七、源站直连（绕过 CDN / Cloudflare 边缘）

CF 返回的 429 是边缘节点给的，客户端再怎么重试都拿不到 200。要「强行绕过」，唯一合规有效的做法是**越过边缘直连源站**：连接目标换成源站 IP，但 `Host` 头、TLS SNI、证书校验名仍然是域名。

设置页「接口调试」：

- **源站直连**开关（`QSettings: api/originDirect`）
- **源站地址**（`api/originAddress`）：`1.2.3.4` 或 `1.2.3.4:8443`
- **Host / SNI 域名**（`api/originHost`）：留空则取接口基址的域名

实现要点（`src/OriginSocket.{h,cpp}`）：

- 自己拼 HTTP/1.1（`GET/POST + Host: 域名 + Connection: close`），支持 `Content-Length` 与 `chunked`
- https 先建 TCP，再 `startClientEncryption()`，并用 `setPeerVerifyName(域名)` 让证书仍按域名校验——**没有关掉 TLS 校验**
- 和正常请求共用同一套 `processReply()`（重试 / 熔断 / 缓存 / 429 处理完全一致），不会出现两套逻辑分叉
- 自检按钮在直连模式下也走源站，方便对比「边缘 vs 源站」两个结果

验证（本地 mock，`baseUrl=https://api.example-origin.test/api.php`，源站 `127.0.0.1:18093`）：

```
REQ GET Host= api.example-origin.test:18093 path= /api.php?types=url&br=320&id=347230&source=netease
→ 200 {"url": ...}   # 域名解析失败也能出声，说明确实连的是 IP、用的是域名 Host
```

注意：如果源站只接受 `https` 且证书不覆盖该域名，直连会因证书校验失败而报错——这时把证书补成域名证书（或换成源站自己的域名）即可，不建议关校验。

## 八、2027-01-01 复核：全站 521

同一个时间点连测四个路由，**全部 521**（Cloudflare 边缘报的源站不可达，不是 429、不是限流）：

| 请求 | 状态码 | 耗时 |
| --- | --- | --- |
| `types=playlist&id=3778678&limit=20` | 521 | 2.3s |
| `types=url&source=netease&id=347230&br=320` | 521 | 4.2s |
| `types=lyric&source=netease&id=347230` | 521 | 1.0s |
| `types=search&source=netease&name=test` | 521 | 0.9s |

由此确认：

1. **榜单 / 歌曲 / 歌词全挂，而播放列表还能显示**——因为队列是本地持久化的，不需要网络；
2. **429 忽略模式、源站直连都不解决问题**：这两者绕的是 Cloudflare 边缘，而 521 表示源站自己活着回不来（或已宕机）。
   直连自检如果也是 521，说明打到的是同一个不健康的源站，客户端无解；只有在源站恢复或换成自建缓存代理后才可能恢复；
3. 客户端行为：5xx 快重试 4 次（1.2/2.4/4.8s）后放弃，回退磁盘过期缓存（上次成功的结果），失败原因会以 toast 显示，不再只是“一直加载中”。

## 九、客户端对策清单（截至 1.8.8）

| 问题 | 客户端处理 |
| --- | --- |
| 429 / 1015 限流 | 全局令牌桶（容量 3、0.25 次/秒）+ 并发 2 + 遵守 `Retry-After`；联调可选「忽略 429」强制重打（60 次 / 800ms，POST → GET+`_fx`） |
| 503 源站过载 | 对该类接口 1.2/2.4/4.8s 快重试 4 次，只熔断 1.5s，不连坐播放请求 |
| 521 源站不可达 | 同样快重试后放弃，回退磁盘里上次成功的过期缓存（最长 30 天），界面 toast 显示失败原因 |
| 单请求 11~23s | 榜单/搜索超时 32s（20s 会把正常响应剪断） |
| 配额紧张 | 在途同 `cacheKey` 去重、切歌只发 `url`+`lyric` 两个、歌词与封面预取、命中缓存 0 请求、歌词另有与音源无关的缓存 |
| 边缘 429 无法自洽 | 可选「源站直连」（连 IP、Host/SNI 用域名、证书按域名校验）；绕不过源站自身 503/521 |
