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
