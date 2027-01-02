# 飞雪音乐 · FeiXue Music

用 Qt 6.8.3（C++17 + QML）写的极简音乐播放器，**一套源码出 Android 与 Windows 两个版本**。
音乐数据来自上游接口服务 **GD音乐台**（`https://music.gdstudio.xyz`），应用本身不存储、不分发音频。

| 项目 | 说明 |
| --- | --- |
| 开发者 | JuValka |
| 开源协议 | [CC BY-NC-SA 4.0](LICENSE)（署名—非商业—相同方式共享） |
| 当前版本 | 1.9.3（Android versionCode 30） |
| 技术栈 | Qt 6.8.3 / QML / Qt Quick Controls 2 / Qt Multimedia |

## 下载

| 平台 | 文件 | 说明 |
| --- | --- | --- |
| Android | `FeiXueMusic-1.9.3-arm64-v8a.apk` | arm64-v8a，minSdk 24 / targetSdk 34，Release 编译 + 官方证书签名（v2/v3），28.2 MB |
| Windows | `FeiXueMusic-1.9.3-win64.zip` | 解压后双击 `FeiXueMusic.exe`，已带齐 Qt 运行库 |
| Linux | `FeiXueMusic-1.9.3-linux-x86_64.tar.gz` | 解压后运行 `run.sh`（自带 Qt 运行库与插件） |

产物名与 [`CMakeLists.txt`](CMakeLists.txt) 里的 `PROJECT_VERSION` 一致；版本号同时决定 Release tag（`v<版本>`）、APK 的 `versionName` / `versionCode`，以及程序内「关于」页显示的版本。

三端产物由 GitHub Actions（`.github/workflows/build.yml`）在推送带 `[release]` 的提交时自动构建并挂到 Release。

- Android 侧 CI 用 **Qt 6.7.3**（Qt 6.8.3 的 Android 包只在 Qt 在线安装器提供，公开镜像取不到），桌面端仍是 6.8.3
- Android 产物由 CI 用**仓库内固定发布证书** `signing/feixue-release.jks`（密码在 `signing/keystore.properties`）签名，产物名 `FeiXueMusic-<版本>-arm64-v8a.apk`；若配置了 Secrets 则优先用 Secrets
- ⚠️ 该证书**随仓库公开分发**（便于任何人复现同一签名的包），因此签名只代表「与官方包同一把钥匙、可覆盖安装」，不代表来源可信。发布证书 SHA-256 指纹：`71:6E:4E:60:B7:0F:1A:33:B3:76:11:3E:9A:18:F9:D9:8B:02:10:E0:19:39:DE:71:D2:9C:B9:94:07:17:56:CE`（DN `CN=JuValka, OU=FeiXueMusic, O=JuValka, C=CN`，RSA 4096，有效期至 2057 年）。本地出包请直接用它，换钥匙会导致覆盖安装失败

---

## 一、上游接口

单端点：`https://music-api.gdstudio.xyz/api.php`

| 动作 | 参数 | 返回 |
| --- | --- | --- |
| `types=search` | `name`、`source`、`count`、`pages` | 歌曲数组 `[{id,name,ar,al,pic,...}]` |
| `types=playlist` | `id` 榜单 id | `{playlist:{tracks:[...]}}` |
| `types=url` | `id`、`br` | `{url,br,size}`（VIP / 版权受限时 `url` 为空串） |
| `types=lyric` | `id` | `{lyric}` |
| `types=pic` | `id` | `{url}` |

- 音源：`netease` / `joox`（实测 2027-01 起 `kuwo` / `tencent` / `tidal` 返回 `400 Value of source is not supported`）；音质：`128` / `192` / `320` / `999`
- 榜单 id：`3778678` 热歌榜、`19723756` 飙升榜、`3779629` 新歌榜
- 上游 `types=url` 实测需 11~18 秒回链；稳定性问题分三类：**429 / 1015（限流）**、**503（源站过载，实测约 40% 命中率）**、**521（源站不可达 / 宕机，整站全挂）**，因此请求复用与失败分级是核心设计
- 状态码含义、复测记录与两种联调（429 忽略模式、源站直连）见 [`docs/api-status.md`](docs/api-status.md)

## 二、页面结构

- **首页（启动默认页）**：推荐大卡（封面压深渐变 + 播放圆钮）+ `排行榜` 三张封面图标（热歌 / 飙升 / 新歌）+ `电台` 卡（从已加载榜单里随机抽一首整池入队），点封面即整张榜单入队并进播放页
- **我的页**：`最近播放` 与 `收藏` 两条封面横滑列表（各带 `全部 ›`，收藏另有 ♥ 入口），无统计数字；子页可整段播放 / 单条移除 / 清空
- **播放页**：只能由悬浮播放控制器（或榜单 / 搜索 / 我的页点歌）进入，**不占底栏**，进入时带 230ms 上移 + 淡入 + 轻微缩放
- **底栏**：只有 `首页` / `我的`，播放页内自动隐藏
- **顶栏**：只显示 `飞雪音乐` + 右侧 `搜索` + 最右 `≡`（设置入口）
- **返回键**：设置页 → 全屏歌词 / 播放列表 / 搜索层 → 我的子页 → 播放页 → 首页，逐级退回；**首页再按两次在 Android 上是「退到后台」而不是退出进程**（音乐继续播放），桌面端才是退出
- 返回键只由 C++ 的 `BackKeyFilter` 处理一次（`KeyPress`），QML 层不再挂 `Keys.onReleased`，避免一次按键触发两次「再按一次」提示

## 三、视觉

- 冷调雾蓝底色（`#EDF3FD → #DCE6F6 → #CFDCED`），面板与卡片是带冷蓝的白色半透明叠层
- 背景层：当前封面大半径高斯模糊（`blurMax 36`、`saturation -0.10`、`brightness +0.06`；**页面滑动期间临时降到 12**，抬手恢复，保证跟手）→ 薄冷白罩（alpha 0.38~0.50）→ 顶部 / 底部冷蓝与微紫渐变，形成"白色朦胧 + 色彩层次"
- 毛玻璃透明度全局可调（默认 72%，范围 35%~100%），真实联动 `Theme.glassPanel / glassCard / chipBg`
- 播放列表上滑页为近不透明渐变 + 把手；播放页歌词预览无白色范围框，底部播放管理器与页面融为一体

## 四、图标与启动图

- **应用图标**：透明 PNG 格式的圆形徽章 —— 雾蓝到淡紫渐变底、玻璃质感高光，中间纯白八分音符 + 内嵌六角雪花（音乐 + 飞雪的意象），圆形外侧完全透明
  - `qml/assets/logo_src2.png` 设计源图（1536×1536，带 Alpha），`qml/assets/logo.png` 512px 供 QML 复用
  - `android/res/mipmap-*/ic_launcher.png` 传统图标 48/72/96/144/192；`ic_launcher_foreground.png` + `mipmap-anydpi-v26/ic_launcher.xml` 自适应图标（前景占 72/108 安全区）
  - `qml/assets/logo.ico` 多尺寸图标（256/128/64/48/32/16），经 `src/app.rc` 编进 Windows exe，同时 `main.cpp` 设置窗口图标
- **启动链路（Android）**：系统启动画面（`values-v31`：纯色 `#EDF3FD` + 透明图标 + duration 0，避免与自定义启动页重复）→ **Java 原生启动覆盖层**（`android/src/com/lkii/solara/FeiXueActivity.java`：`TOP_BOTTOM` 渐变 + `drawable-nodpi/splash_logo.png` 116dp + 「飞雪音乐 / 极简 · 毛玻璃 · 无损」）→ 首帧后 900ms 淡出（2600ms 兜底）→ 首页；QML 启动图在 Android 上不显示，全链路只有一张启动图，无黑帧、无二次图标
  - **桌面端**仍使用 QML 启动页（`Main.qml` 的 `splash`，1100ms 淡出 / 1550ms 隐藏）
  - 窗口底色 `windowBackground` 设为同色 `@drawable/window_bg`，消除 Qt 首帧之前的黑屏
- **状态栏沉浸（edge-to-edge）**：`SystemBar`（`src/SystemBar.*`）用 JNI 设 `setStatusBarColor(TRANSPARENT)` + `LAYOUT_FULLSCREEN`，页面背景自己画到状态栏区域 —— 状态栏颜色永远等于当前画面的真实颜色，切页 / 换封面 / 调毛玻璃都天然一致，不靠取色。状态栏高度（`status_bar_height`）经 `SystemBar.topInset` 下发，顶栏 / 设置页 / 搜索 / 全屏歌词按 `topPad` 内缩，控件不会被状态栏压住；图标明暗按顶部色带亮度自动切

## 五、播放页

- 封面（玻璃卡，空态占位）→ 曲名 / 歌手 → 歌词预览（5 行，随进度高亮）
- **点封面或点歌词都进全屏歌词**；全屏歌词底部只有进度条 + 收藏 + 下一首
- 上排快捷：收藏 / 下载 / 歌词 / 品质（弹层单选）
- 一体化底部控制器：循环模式 / 上一首 / 播放暂停 / 下一首 / 播放列表 + 进度条与时间

## 六、悬浮播放控制器（首页 / 我的页）

圆角玻璃卡浮在内容与底栏之间：小封面（打开播放列表）+ 曲名 / 歌手（解析中显示"解析中…"）+ 收藏 + 播放 / 暂停（解析中转自绘白色圈）+ 下一首 + 细进度条；点卡片空白处进播放页。

## 七、播放可靠性

- **预热**：进「我的」预解析前 2 首、播放时预解析队列下一首，命中缓存基本秒开
- **切歌只有 2 个请求**：`url` 与 `lyric` 同级优先、同时发出，队列里还有这两类时封面 / 搜索 / 榜单不占并发槽；两者都命中缓存时为 **0 请求**
- **歌词与歌曲同步**：解析 `[offset:±ms]` 整体偏移（上游歌词普遍带，以前整篇错位）；歌词比直链晚到时按当前播放位置立即对齐，不再从第一行重来；未到位时显示「歌词加载中…」而不是「暂无歌词」
- **榜单条数可配置**：设置 → 外观 →「榜单条数」可选 **20 / 30 / 50**（默认 20），切换后三个榜单立即按新条数重拉；条数是缓存键的一部分，不同条数各存一份
- **歌词不再重复回源**：歌词按 `lyric|*|<id>` 额外存一份**与音源无关**的缓存（换源、从不同列表进入都能命中），播放器侧再用 `_lyricLoadedId` 记住「这首歌的歌词已解析」，同一首反复播放 / 暂停恢复时歌词请求次数为 **0**
- **音质降级链**：999 → 320 → 192 → 128 逐级下探，每级先 nocache 重试
- **失败分级**：仅服务端明确返回空 url 才记 5 分钟负缓存；网络抖动 20 秒；429 / 5xx 完全不写负缓存
- **跨音质复用**：同曲在别的音质解析成功过就直接复用；上游整体挂掉时连过期直链也用于兜底出声
- **换源兜底**：原音源全音质无链时按「歌名 + 歌手」到另一音源重找
- **出口限速**：全局令牌桶（容量 3、0.25 个/秒 ≈ 15 次/分钟）+ 并发 2，统一排队；队列优先级 `url > lyric > search/playlist > pic`（实测 24 次/分钟仍会撞 429）
- **快速失败窗口**：429 / 1015 冻结整个出口（按 IP 计）；521 / 503 只熔断出事的那类接口，播放的直链接口不被榜单故障连坐
- **遵守 Retry-After**：上游给了就严格照做；没给则指数退避 + 抖动（0.75–1.25），上限 120 秒
- **按类型熔断**：连续 3 次失败后按 `wait × streak` 熔断该接口类型，上限 5 分钟；某一类接口挂掉不影响其它类
- **明确反馈**：播放键转圈、9 秒未出声 toast、35 秒才判失败；条目缺 ID 直接提示
- **状态码含义与实测结论**：见 `docs/api-status.md`；共享缓存代理见 `tools/cache-proxy/`

## 八、下载、音质与同步

- 下载目录可点「选择文件夹」直接调系统目录选择器（桌面原生窗口；Android 走系统文件夹选择，选不了就退回默认目录）
- 点下载弹出**音质选择**（跟随当前 / 128K / 192K / 320K / 无损），复用已解析直链不额外请求
- 落盘到设置页配置的目录，Android 默认 `Android/data/com.lkii.solara/files/Music/<歌手> - <歌名>.mp3|flac`，桌面默认系统「音乐」文件夹
- 播放音质同样为弹层单选，选择持久化到 QSettings
- **队列持久化**：播放列表与当前索引写 QSettings（`player/queue`、`player/index`），退出 / 强杀后仍在，按 `source:id` 去重

## 八·五、Android 系统集成

- **注册到系统播放器**：`android/src/com/lkii/solara/MediaSessionService.java` 用平台 `MediaSession` + `Notification.MediaStyle` 把「正在播放」交给系统，锁屏 / 通知栏 / 蓝牙耳机按键都能控制；C++ 侧 `src/MediaSession.*` 通过 JNI 推状态、收按键
- **后台事件循环不停**：`android.app.background_running=true`（等价 `QT_BLOCK_EVENT_LOOPS_WHEN_SUSPENDED=0`），否则 Qt 在 `onStop()` 挂起 QtThread，后台切歌与控制键全部失效；配合关闭后台抓帧，避免 Surface 不可用时崩溃
- **不会被后台冻结**：同一服务以 `foregroundServiceType="mediaPlayback"` 常驻前台（Android 14 需要 `FOREGROUND_SERVICE_MEDIA_PLAYBACK` 权限，且 `startForeground` **必须带 type**，否则服务会崩、进程掉出前台被冻结）；播放期间另持一朵 `PARTIAL_WAKE_LOCK`，息屏 / Doze 也不挂起 CPU
- **退到后台继续播**：首页第二次返回键走 `moveTaskToBack`（`SystemBar::moveToBackground()`），只把 Task 挪到后台、不 finish Activity，Qt 事件循环与前台服务都活着，音乐不中断；回到前台仍是原页面状态
- **下载目录**：设置里「选择文件夹」调系统目录选择器；选到 SAF 目录（`content://`）时先下到缓存再经 `StorageHelper` 用 `DocumentsContract` 写入，不需要额外存储权限

## 八·六、账户（邀请码注册）

- 客户端：`src/AuthService.*`，token 存 QSettings，30 天有效；设置页「账户」卡片支持 登录 / 邀请码注册 / 退出
- 服务端：`tools/auth-proxy`（Cloudflare Worker + D1），PBKDF2-SHA256 12 万次迭代存哈希，邀请码一次性且有有效期
- 部署三步：`wrangler d1 create feixue-auth` → `wrangler d1 execute feixue-auth --file=./schema.sql --remote` → `wrangler secret put ADMIN_TOKEN`，然后 `wrangler deploy`，把地址填进设置页
- 发邀请码：`curl -X POST https://<你的域>/admin/invites -H "X-Admin-Token: <ADMIN_TOKEN>" -H "content-type: application/json" -d '{"count":5,"days":30}'`

## 九、设置页（顶栏 ≡ 进入，全屏子页）

外观（毛玻璃透明度 + 封面模糊开关 + **榜单条数**）→ 播放音质 → 下载（默认音质 / 目录预设与自定义 + 写入测试）→ 存储与同步（本地 / WebDAV / 云数据库）→ **接口调试**（仅联调用）→ 关于（版本、开发者、**版权与来源**、免责声明）。

**接口调试**（默认全部关闭，普通使用无需触碰）

- **忽略 429**：429 后不再降频退避，而是改用 `POST` → 再 `GET + _fx=<时间戳>` 强制重打，最多 60 次 / 间隔 800ms，每次输出 `cf-ray` / `server` / `cf-mitigated` / 响应体开头，便于在服务端日志里顺着查
- **源站直连**：连源站 IP，`Host` / `SNI` 仍用域名、证书仍按域名校验，绕过 CDN / Cloudflare 边缘；**注意它绕不过源站自身的 503 / 521**
- **接口基址**：改完立即生效，留空恢复默认（也可用环境变量 `FEIXUE_API_BASE` 锁定，避免被设置项覆盖）
- **连发自检**：一次打 ×3 / ×5 / ×10 个请求，结果逐条显示在下方日志框

**存储与同步**

- **本地**：`library.json` 存收藏与最近播放，`queue.json` 存播放列表（不设条数上限，每次变更原子落盘）
- **WebDAV**：URL + 账号密码，PUT / GET 合并，404 / 409 自动 MKCOL；两个互斥开关——「下载的音乐同步到 WebDAV」（本地保留 + 下载完自动 PUT 到 `<WebDAV>/music/`）与「仅下载到 WebDAV」（下到缓存临时目录、上传成功后删除，本地不留文件）
- **云数据库**：通用 JSON 端点 + Bearer Token，PUT 失败回退 POST

**关于页文案的三级来源**（自动、无提示）

- **联网**：从本仓库 README 拉取（`raw/main` → `raw/master` → GitHub API 三个候选，8 秒超时），解析「版权与来源」「免责声明」章节
- **缓存**：成功后写 `AppDataLocation/readme_cache.md`，下次启动先用缓存再后台刷新
- **内置**：全部失败时用编译期打包进安装包的本文对应章节
- 每次启动都会尝试联网刷新；界面不显示当前来源，也没有手动刷新按钮

## 十、工程结构

```
SolaraQt/
├─ CMakeLists.txt              # QML 模块 Solara、Android 属性、OpenSSL 打包
├─ src/                        # MusicApi / Lyrics / PlayerController / LibraryStore / SyncService / AppSettings
│                              # app.rc（Windows exe 图标与版本信息）
├─ qml/                        # Main / TopBar / BottomNav / HomePage / PlayPage / MinePage
│                              # PlayerBar / QueueDrawer / FullLyrics / SearchOverlay / SettingsPage
│                              # CoverStrip / SongRow / Icon / Theme(单例·含玻璃色板)
│   └─ assets/                 # logo_src2.png 设计源图 / logo.png(512, 启动图) / logo.ico(Windows)
├─ android/                    # Manifest、res(mipmap 图标 + anydpi-v26 自适应图标 / drawable 窗口底色 / values-v31 启动画面)
├─ third_party/android_openssl/# arm64-v8a 与 x86_64 的 libssl_3 / libcrypto_3
├─ tools/                      # 辅助脚本 + cache-proxy（Cloudflare Worker 共享缓存）
├─ docs/                       # api-status.md（状态码实测）、screenshots/（验证截图）
├─ dist/                       # 交付物：android/*.apk、windows/*.zip
├─ build-android-arm64/        # 安卓打包（arm64-v8a）
├─ build-android-x86_64/       # 安卓 AVD 调试（x86_64）
├─ build-desktop/              # Windows 桌面构建
└─ build-logs/                 # 各次构建日志
```

## 十一、构建

| 组件 | 版本 / 说明 |
| --- | --- |
| Qt | 6.8.3（`android_arm64_v8a`、`android_x86_64`、`mingw_64`） |
| CMake | ≥ 3.21 |
| JDK | 17 |
| Android SDK | platforms 34+、build-tools 34+ |
| Android NDK | 27.2.12479018 |

### Android（arm64-v8a）

```powershell
$env:PATH="<Qt>\mingw_64\bin;<Qt>\Tools\mingw1310_64\bin;"+$env:PATH
$env:JAVA_HOME="<JDK17>"
$env:ANDROID_SDK_ROOT="<AndroidSdk>"; $env:ANDROID_HOME="<AndroidSdk>"
$env:ANDROID_NDK_ROOT="<AndroidSdk>\ndk\27.2.12479018"

cmake -S . -B build-android-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE="<Qt>\lib\cmake\Qt6\qt.toolchain.cmake" -DQT_ANDROID_ABIS=arm64-v8a
cmake --build build-android-arm64 -j 8 --target apk
```

产物：`build-android-arm64/android-build/build/outputs/apk/release/android-build-release-unsigned.apk`（Release 会输出未签名包）。

签名出包（用仓库内发布证书 `signing/feixue-release.jks`；证书指纹见「快速开始」一节）：

```powershell
$bt="<AndroidSdk>\build-tools\35.0.0"
& "$bt\zipalign.exe" -f -p 4 android-build-release-unsigned.apk aligned.apk
& "$bt\apksigner.bat" sign --ks feixue-release.jks --ks-key-alias feixue --ks-pass pass:<密码> --key-pass pass:<密码> `
  --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true `
  --out FeiXueMusic-1.9.3-arm64-v8a.apk aligned.apk
& "$bt\apksigner.bat" verify --print-certs FeiXueMusic-1.9.3-arm64-v8a.apk
```

x86_64 模拟器调试把目录换成 `build-android-x86_64`、ABI 换成 `x86_64`。

### Windows 桌面

```powershell
$env:PATH="<Qt>\mingw_64\bin;<Qt>\Tools\mingw1310_64\bin;"+$env:PATH
cmake -S . -B build-desktop -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="<Qt>\mingw_64"
cmake --build build-desktop -j 8

# 打包：拷 exe 到干净目录后补齐 Qt 运行库
mkdir dist\windows\飞雪音乐
copy build-desktop\appSolaraQt.exe dist\windows\飞雪音乐\FeiXueMusic.exe
& "<Qt>\mingw_64\bin\windeployqt.exe" --release --qmldir qml dist\windows\飞雪音乐\FeiXueMusic.exe
Compress-Archive dist\windows\飞雪音乐 dist\windows\飞雪音乐-1.8.8-win64.zip -Force
```

桌面版窗口是竖屏比例（416×859），布局与手机一致；下载目录默认落到系统 `音乐` 文件夹。

## 十二、关键实现说明

1. **OpenSSL**：Qt for Android 不自带 TLS 后端，从 [KDAB/android_openssl](https://github.com/KDAB/android_openssl) 取 `ssl_3/<abi>/` 的 `libssl_3.so`、`libcrypto_3.so` 放 `third_party/android_openssl/<abi>/`，经 `QT_ANDROID_EXTRA_LIBS` 打进 APK
2. **QML 单例**：`set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)` 必须在 `qt_add_qml_module` 之前
3. **缓存**：`MusicApi` 内存 + `<CacheLocation>/apicache.json`（`QSaveFile` 延时落盘）
4. **限流**：全局令牌桶 15 次/分钟 + 并发 2；429 / 1015 冻结整个出口，521 / 503 只熔断对应接口类型；遵守 `Retry-After`
5. **请求复用**：在途去重、两级 TTL 缓存、负缓存分级、封面零请求（用歌曲自带 `pic` 直链）、下载复用播放直链
6. **系统栏**：状态栏走沉浸（透明 + `LAYOUT_FULLSCREEN`），颜色由 QML 背景自己画，天然与界面一致；`SystemBar::refreshBars(root, 8)` 只在切页 / 换歌 / 调透明度时抓一帧，用顶部 8dp 色带亮度决定状态栏图标深浅（`LIGHT_STATUS_BAR`），底部 8dp 色带平均色写入 `navigationBarColor`

## 十二·五、更新日志

### 1.9.3

- **播放列表改为整屏遮罩**：遮罩铺满全屏、垫在面板下方，面板圆角把遮罩自然裁成弧形（之前按 `panel.y` 给高度，圆角缺口处露出一块方形暗角，即"遮罩没跟着圆角走"）；点面板内部空白不会误关（面板自带点击拦截层）
- **把手可以按住拖动**：`DragHandler` 实测在这个层级拿不到拖动，换成 `MouseArea` 手动算位移，并且用不动的根节点做坐标映射（直接读 `mouse.y` 会把面板自身位移再算一遍，表现为原地抖动）
- **开合补上滑动动画**：改用显式 `NumberAnimation`（`OutCubic`，展开 320ms / 收起 240ms），按下即 `stop()` 保证跟手
- **修掉松手不回弹**：拖到中间松手但没到关闭阈值时，之前 `open()` 因 `opened` 已是 `true` 不触发动画，面板会僵在手指松开的高度；现在显式补一次回弹动画

### 1.9.2

- 播放列表（底部上滑面板）**不再用 Qt `Drawer`，改为自绘面板**，一次解决三个老问题：
  - **点外部就能关**：遮罩只铺在面板上方，点一下任意位置即关闭（之前 `Overlay.modal` 自绘遮罩 + `closePolicy` 实测无效）
  - **面板顶部可下滑关闭**：顶部 46dp 拖拽区跟手移动，松手超过 28% 直接收起，否则回弹；整个面板位置由单一 `progress` 驱动，拖动和动画不会打架
  - 面板自身兜住空白处点击，不再穿透到下面页面误触
- 对外接口仍是 `open()` / `close()` / `opened`，返回键关闭逻辑不变

### 1.9.1

- 播放列表持久化改为**独立 JSON 文件**（`AppDataLocation/queue.json`，`QSaveFile` 原子写），每次增删/换歌立即落盘；**不设条数上限**，也不再受 `QSettings` 值长度限制（旧数据首次启动自动迁移）
- 播放列表可点**外部区域关闭**：显式 `closePolicy` + 自绘遮罩接管点击，不再只能点 × 或返回键

### 1.9.0

- **真正修复「后台不自动切歌 / 系统播放控制键按了没反应，切回前台才生效」**：Qt 在 `Activity.onStop()` 时默认会挂起 QtThread（官方文档：*The QtThread is suspended at this point*），后台期间定时器、队列信号、`QMediaPlayer::pause()` 全部停摆，而音频线程照常出声。Manifest 加 `android.app.background_running=true`（等价 `QT_BLOCK_EVENT_LOOPS_WHEN_SUSPENDED=0`），保持 Qt 事件循环在后台继续跑
- 后台不抓窗口帧（`SystemBar::refreshBars` 在非 Active 状态直接返回），避免 Surface 不可用时 `grabWindow()` 卡住或崩溃

### 1.8.9

- 修复**后台不自动切下一首 / 系统播放控制键在后台无效**：前台服务在 Android 14 上用两参 `startForeground` 会抛 `MissingForegroundServiceTypeException`，服务崩掉后进程随即掉出前台被冻结。改为带 `FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK` 调用并加 try/catch 兜底
- 播放期间持有 `PARTIAL_WAKE_LOCK`，息屏 / Doze 不再挂起 CPU
- 系统控制键改走 `Qt::QueuedConnection` 投递到 Qt 主线程（JNI 回调来自 Java 线程，之前可能投递错线程导致“切回前台才生效”）
- Android 13+ 首次启动申请 `POST_NOTIFICATIONS`，媒体通知与锁屏控制才能显示

### 1.8.8

- Android 首页两次返回改为**退到后台**（`moveTaskToBack`），进程与 MediaSession 存活，音乐不断；桌面端仍为退出
- 歌词新增**音源无关缓存** + 播放器侧「已加载」去重，同一首重复播放不再回源

### 1.8.7

- 设置页滚动手感：`pressDelay 0`、减速率 1350、速度上限 4400，滑动期间全屏模糊 36 → 12
- 修复「接口调试」卡片内容把右侧开关顶出屏幕（`Column` 隐式宽度问题）
- 「关于」页版本号改为编译期注入，不再硬编码

### 1.8.6

- 修复退出 / 再启动白屏：窗口清屏色改为主题底色、启动页等 `markUiReady` 后再撤、退出前内容淡出
- 修复**返回子页时误弹「再按一次」**（返回键被 C++ 与 QML 处理两次）
- 榜单条数可选 20 / 30 / 50；首页新增「电台 · 随机一首」
- 接口失败改为 toast 显式提示（不再只是「一直加载中」）

### 1.8.5

- 新增**源站直连**（`src/OriginSocket`）：连 IP、Host / SNI 用域名、证书仍按域名校验
- `api/base` 与 `AppSettings` 统一，`FEIXUE_API_BASE` 存在时锁定基址

### 1.8.4

- 429 忽略模式重试上限提到 60 次 / 800ms，输出 `cf-ray` / `cf-mitigated` 等定位信息

### 1.8.3

- 设置页新增「接口调试」：429 忽略开关、接口基址、连发自检

### 1.8.2

- 429 与 5xx 分离：5xx 快重试 4 次、过期缓存兜底；榜单 / 搜索超时提到 32s；换源改 joox；歌词预取

### 1.8.1

- 返回键改为属性赋值（`BackKey.handled`），两次返回退桌面；启动图多帧后再撤

### 1.8.0

- Android MediaSession 前台服务、SAF 下载目录、邀请码注册登录（Cloudflare Worker / D1）

### 1.7.4

- 全局 `BackKeyFilter`、顶栏 `topBarH 45`、搜索页过渡、设置页单轴 `Flickable`、系统目录选择

### 1.7.3

- 榜单 `limit` 20、歌词偏移对齐、切歌只发 2 个请求、5xx 熔断 + 过期缓存

### 1.7.2

- 首套三端 Release 产物 + 仓库内固定签名证书（v2/v3）

## 十三、已知限制

- 部分 VIP / 版权歌曲 `types=url` 返回空串，界面提示"无可用直链"，需换音源或换歌；个别歌曲上游无歌词
- Android 包为 **Release 编译 + 固定发布证书签名**（DN `CN=JuValka`）；1.7.0 / 1.7.1 用的是另一把旧密钥，升级到 1.7.2 及以后需先卸载旧版，之后各版本可正常覆盖安装
- 云同步是通用 JSON 端点协议，不含厂商 SDK
- 上游为第三方公共服务，稳定性与限流不受本应用控制；2027-01-01 实测出现过整站 `521`（源站不可达），此时榜单 / 搜索 / 直链 / 歌词全部不可用，仅本地已有的播放队列、收藏与最近播放仍可浏览

## 十四、版权与来源

- 应用名称：飞雪音乐
- 开发者：JuValka
- 项目地址：https://github.com/JuValka/FeiXueMusic
- 开源协议：CC BY-NC-SA 4.0（署名—非商业性使用—相同方式共享），再分发须署名 JuValka、注明项目地址、保留协议并同样开放
- 来源：GD音乐台（music.gdstudio.xyz）
- 曲库内容、音频文件与歌词的版权归 GD音乐台及其上游音乐平台、权利人所有
- 本应用仅按上层接口返回结果做展示与本地播放，不对内容做转存、再分发或商业利用

## 十五、免责声明

- 本应用仅供个人学习与自用，不提供、不上传、不分发任何音频文件
- 曲库、直链与歌词的可用性、合法性与准确性由内容提供方负责
- 请勿将本应用用于商业用途；因使用本应用产生的版权纠纷或损失由使用者自行承担
- 权利人如认为相关内容侵权，请联系内容提供方处理；本应用不对内容做审核
