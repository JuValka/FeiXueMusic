# 飞雪音乐 v1.7.0

首个开源版本。Qt 6.8.3 + QML 写的极简毛玻璃音乐播放器，同时提供 **Android（arm64-v8a）** 与 **Windows 桌面** 两个版本。

## 本次更新

- **全新应用图标**：透明 PNG 圆形徽章，雾蓝→淡紫渐变，白色八分音符 + 六角雪花，贴合音乐应用语义；附带 Android 自适应图标（`mipmap-anydpi-v26`）与 Windows 多尺寸 `.ico`（写入 exe 与窗口图标）
- **单一原生启动页**：Android 只保留一层 Java 原生启动覆盖层（渐变色底 + 音符徽章 + 名称），QML 侧隐藏启动图，彻底消除黑帧与"两次图标"跳动
- **状态栏沉浸（edge-to-edge）**：页面背景直接画到状态栏下方，状态栏颜色永远是当前画面的真实颜色，切页 / 换封面 / 调毛玻璃都一致；系统图标明暗自动跟随，导航栏按底部取色，顶栏与各子页按状态栏高度内缩
- **开源协议改为 CC BY-NC-SA 4.0**（署名 - 非商业性使用 - 相同方式共享）；关于页标注开发者 **JuValka**
- **启动即定位**：沉浸模式与状态栏高度在 QML 加载前就绪，首帧布局即正确，启动无整体下跳 / 布局抖动
- **顶栏比例统一**：首页顶栏与设置子页头共用 `Theme.topBarH`＝36dp 且共用同一状态栏留白，两处高度完全一致；标题 20px / 19px，按钮 34dp
- README 全量重写：双平台下载、页面结构、图标与启动图、构建命令、已知限制、版权与免责声明
- 支持从仓库 README 在线阅读「版权与来源 / 免责声明」，失败时回退本地缓存与内置文案

- **Release 配置构建**：Android 走 `CMAKE_BUILD_TYPE=Release` + Gradle `assembleRelease`，再用项目密钥库（RSA 2048 / 10000 天）zipalign + apksigner 签名；Windows 走 Release + `windeployqt --release`。APK 体积由 34.5MB 降到 30.6MB

## 下载

| 平台 | 文件 | 大小 | 说明 |
| --- | --- | --- | --- |
| Android | `feixue-music-1.7.0-arm64-v8a.apk` | 30.6 MB | arm64-v8a，minSdk 24 / targetSdk 34，Release 编译 + 自签名（签名 DN `CN=JuValka`） |
| Windows | `feixue-music-1.7.0-win64.zip` | 47.8 MB | Release 编译，解压后双击 `飞雪音乐.exe`，已带齐 Qt 运行库 |

SHA-256：

- APK：`0A89E8EA64F0030AEFFE063AEAAD8DBE178DB5B89D082F31749A0152318F1862`
- ZIP：`7E077FAA071A732BA9552E46AC2FCEF84A1259C0ABA3B8C372316E4E2869D08D`

## 主要功能

- 首页：推荐大卡 + 热歌 / 飙升 / 新歌三榜单封面；悬浮毛玻璃播放卡进入播放页
- 播放页：封面、歌词预览、收藏 / 下载 / 歌词 / 品质，一体化底部控制条；全屏歌词（PC 两侧点击退出、中间歌词 seek）
- 我的页：最近播放、收藏，横滑封面列表
- 设置：毛玻璃透明度、搜索音源、下载目录与音质、WebDAV 同步（含「仅下载到 WebDAV」互斥开关）
- 请求复用：在途去重、两级 TTL、负缓存分级、跨音质复用、换源兜底，尽量压低上游调用

## 修复

- 进度条拖动时圆点不跟随、始终停在最左侧：三处自定义 Slider handle（播放页、悬浮播放卡、全屏歌词）补上 `x`/`y` 绑定到 `visualPosition`（Basic 样式不会自动定位自定义 handle）

## 版权与免责

- 上游接口：GD音乐台 `https://music-api.gdstudio.xyz`，仅做客户端封装，不存储音频
- 代码：CC BY-NC-SA 4.0，再分发请署名 **JuValka**、注明项目地址并保留相同协议
- 音乐与封面版权归各权利人所有，本软件仅供学习与个人试听，请勿用于商业用途
