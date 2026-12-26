# BiliBiliQt（bili-qt）

一个用 **Qt 6 / C++17** 写的 Linux 版哔哩哔哩客户端，源码独立于 `BiliBili.UWP` 仓库。

它不依赖 UWP、WinRT 或原项目的 C# 代码。接口和业务链路的取舍来自对 UWP 项目的分析，但请求层使用公开的 Web API / WBI，不携带原项目里的 `appkey`、Secret 或 `access_key`。

![主界面](docs/screenshot-home.png)

视频页（720P 渐进播放 + 弹幕叠加）：

![视频页](docs/screenshot-video.png)

全屏（画面挂到独立窗口，控制条同样会自动隐藏）：

![全屏](docs/screenshot-fullscreen.png)

评论区（含回复预览和展开全部回复）：

![评论区](docs/screenshot-comments.png)

## 已实现

- 首页热门视频、响应式四/五列卡片、异步封面与头像缓存
- 热门分类标签、关键词搜索；首页和搜索结果滚动到底自动加载下一页
- 视频详情页：标题、UP 主、播放/弹幕数、日期、分P、简介
- 视频自动播放；**点击视频画面或播放按钮暂停，再点继续**；进度条和音量条支持点击跳转、按住拖动；静音开关、分P 切换
- **控制条自动隐藏**：鼠标离开画面立即收起，停在画面内 3 秒不动也收起，再动一下鼠标就出来
- **全屏**：控制条右侧的全屏按钮，或直接双击画面进入；按 Esc 或再双击退出
- **DASH 音视频分离播放**：登录后请求 `fnval=4048`，分别播放视频流和音频流并同步；失败时自动回退到渐进式 MP4
- **弹幕**：新版分段接口 `x/v2/dm/web/view` + `x/v2/dm/wbi/web/seg.so`，解析 protobuf；旧 XML 接口作为降级；在自绘视频画面上叠加滚动、顶部、底部弹幕，可开关
- **弹幕密度与性能**：滚动弹幕最多 8 行、顶部/底部各 2 行。加载时按时间顺序一次性把每条弹幕固定到某一行，该行被占用期间装不下的弹幕直接丢弃；轨道分配后播放过程中不再变化，弹幕不会跳行。统一 20px 字号与 34px 行高，不会上下压字；文本预渲染成小图缓存，总条数超过 5000 时按时间等距抽样
- **评论区**：热门评论列表、游标分页加载、楼层回复预览、展开全部回复、点赞评论、发表评论和回复
- **视频互动**：点赞、投币、收藏；收藏时可勾选或移除收藏夹，并新建收藏夹
- 网页二维码登录、Cookie 持久化、退出登录；登录后请求携带登录态
- 播放器内叠加作者头像/昵称、标题、进度条和控制条；不再使用独立停止按钮
- 播放时通过本地媒体代理补 UA / Referer / Range；主线路失败时切换备用 CDN

## 当前不支持

- 独立的“收藏夹浏览页”：收藏夹选择和新建已经实现，但还不能从顶部导航进入某个收藏夹连续浏览
- 播放器字幕/翻译、倍速、设置、画中画等官方截图里的附加按钮（当前保留播放、进度、清晰度、静音/音量、全屏）
- 发送弹幕、弹幕过滤、BAS / 互动弹幕
- 番剧 / 影视 / 课程等 PGC 播放；顶部导航里的“番剧”“直播”只是外观占位
- 直播、动态、关注、历史、下载
- 推荐流和个性化首页
- Windows 平台（当前按 Linux / Qt 6 桌面环境提供）

清晰度取决于账号权限和视频本身。未登录时 `playurl` 的渐进式 MP4 常见上限是 720P；登录后客户端会切到 DASH，由服务端返回 1080P、4K 等可用流。4K / HDR / 高帧率是否可播放还取决于账号和编码格式。登录后需要重新打开视频（或重新进入详情页）才会切到 DASH。

## 构建依赖

需要 Qt 6.5 或更高版本，至少包含：

- `Qt6::Core`、`Qt6::Gui`、`Qt6::Widgets`
- `Qt6::Network`
- `Qt6::Multimedia`

以及 CMake 3.16+、支持 C++17 的编译器。

```bash
# Fedora
sudo dnf install cmake gcc-c++ qt6-qtbase-devel qt6-qtmultimedia-devel

# Debian / Ubuntu
sudo apt install cmake g++ qt6-base-dev qt6-multimedia-dev

# Arch Linux
sudo pacman -S cmake gcc qt6-base qt6-multimedia
```

QtMultimedia 还需要系统上有可用的媒体后端（通常随发行版包安装 FFmpeg 后端 Qt 插件）。

## 构建

标准方式（系统已安装上面的开发包时）：

```bash
cd bili-qt
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### 不需要 root 的本地工具链

开发这台机器上没有安装 cmake / qt6-devel，也不方便用 root 装包，所以仓库带了一套
可复用的本地构建脚本：从 Fedora 仓库解包头文件、`moc` 和 `g++` 到
`~/.cache/bili-qt-dev`，再用它们直接编译。

```bash
tools/setup-build-env.sh          # 首次准备工具链（幂等，已存在就跳过下载）
tools/build.sh                    # 增量编译，输出 build/bili-qt
tools/setup-build-env.sh build    # 两步合一
```

工具链目录是持久缓存，不会被脚本删除。只有需要彻底重来时，才手动
`rm -rf ~/.cache/bili-qt-dev` 再重新运行 `tools/setup-build-env.sh`。
之前这个目录经常“消失”，是因为旧流程把它当成临时文件、每次装完就删掉了。
```

启动：

```bash
./build/bili-qt
```

本机也安装了一份用户级副本：

```text
~/.local/bin/bili-qt
~/.local/share/applications/bili-qt.desktop
```

## 使用

1. 启动后加载“热门”；向下滚动会继续加载下一页，不再需要手动点按钮。
2. 顶部输入关键词回车搜索，或点击“动画 / 音乐 / 游戏”等分类。
3. 点击卡片进入视频页自动播放；返回后保留列表状态。
4. 点击视频画面暂停，再点一次继续；播放器内可切换清晰度，分P 在播放器上方选择。
5. 控制条会自动隐藏：鼠标移出画面立即隐藏，停在画面内 3 秒也会隐藏，移动鼠标即恢复。
6. 双击画面或点右下角全屏按钮进入全屏，按 Esc 或再双击退出。
7. 多 P 视频切换后需要重新点击播放；登录后可以切换到更高清晰度。播放器上方有“弹幕”开关。
6. 视频下方的操作条可以点赞、投币、收藏。收藏按钮会打开收藏夹弹窗。
7. 评论区可以加载更多、查看全部回复、点赞、发表评论和回复；写操作需要登录。
8. 点击右上角“登录”弹出二维码，用哔哩哔哩手机客户端扫码确认。

## 界面实现

- **顶部**：`bilibili` 文字标识、首页/番剧/直播导航、搜索框、账号头像与登录区。
- **首页**：分类标签 + 自适应网格。卡片宽 230px，1024px 窗口为 4 列，1280px 为 5 列。
- **卡片**：封面用 Bilibili 图片服务的 `@480w_270h_1c.webp` 缩略图，角标叠放播放数、弹幕数和时长。
- **视频页**：返回、标题、元信息、分P/弹幕开关；视频画面内叠加作者、标题、进度条、播放/暂停、清晰度、静音/音量和全屏按钮；下方是互动条、简介和评论区。
- **评论区**：头像、作者、时间、正文、点赞、回复、回复预览；评论卡片用细分隔线分开。
- **样式**：Fusion 风格 + 浅色 QSS，主色 `#fb7299`。

视频画面使用 `VideoSurface`，通过 `QVideoSink` 接收解码后的帧并用 `QPainter` 绘制，同时在同一控件里画弹幕。播放器顶栏、标题和控制条作为它的子控件叠在画面上；点击画面空白处会发出 `clicked()`，主窗口据此暂停或继续。这样不会遇到 `QVideoWidget` 原生窗口表面上叠 QWidget 的层级问题，也避免了旧版离屏截图取不到视频画面的问题。

弹幕渲染做了几件事：把解码帧缩放到控件尺寸后缓存（位置变化时不再重新缩放）、把每条弹幕文本预渲染成小图并缓存、按时间窗口二分查找只遍历当前可见的弹幕，并按轨道限制同屏数量。

轨道分配在 `setDanmaku()` 里一次性完成：按时间顺序给每条弹幕找一行空着的轨道，找不到就直接丢弃。所以播放过程中每条弹幕的行位置是固定的，不会因为别的弹幕离开而整体挪行。

同屏密度由 `VideoSurface.cpp` 顶部的几个常量控制，想更热闹或更清爽可以直接调：

```cpp
constexpr int kFontPixelSize   = 20;  // 弹幕字号
constexpr int kLineHeight      = 34;  // 行高，必须大于字号，否则两行会压在一起
constexpr int kMaxScrollLanes  = 8;   // 滚动弹幕最多几行
constexpr int kMaxTopLanes     = 2;   // 顶部固定弹幕最多几行
constexpr int kMaxBottomLanes  = 2;   // 底部固定弹幕最多几行
```

实测加载 8000 条弹幕后单帧重绘约 0.4ms。

清晰度下拉列表是独立的弹出窗口，会继承播放器叠加层的白色文字，导致列表看起来一片空白。样式表选择器无法作用到这个弹出窗口，因此改用自绘 `QStyledItemDelegate`，固定浅底深字。

控制条显隐由一个 150ms 的定时器轮询鼠标位置实现：光标落在画面矩形之外立刻隐藏；在画面内移动就显示并重新计时；原地不动超过 3 秒隐藏。拖动进度条或按住鼠标时不会隐藏。

全屏是把 `VideoSurface` 临时挂到一个新的顶层窗口上（`showFullScreen()`），退出时再插回原布局的同一位置。这样播放器的 `QVideoSink`、弹幕和叠加控件都不用重建，全屏切换不影响播放。

## 实现说明

### 本地媒体代理

Bilibili 视频 CDN 需要桌面浏览器 UA 和视频页 Referer。`QMediaPlayer` 没有给单个媒体源设置任意请求头的公开接口，所以 `LocalMediaProxy` 在 `127.0.0.1` 启动带随机 token 的短期 HTTP 转发器：

```text
QMediaPlayer
  -> http://127.0.0.1:<随机端口>/media/<token>/<base64url(CDN URL)>
  -> LocalMediaProxy（补 UA / Referer / Range）
  -> Bilibili CDN
```

代理只监听回环地址，只转发 HTTPS，支持 Range / 206。它使用一次性 HTTP/1.0 响应，以提高 Qt FFmpeg 后端拖动进度的稳定性。

### DASH 播放

登录状态下调用 `playurl?fnval=4048`，解析 `data.dash.video[]` 和 `data.dash.audio[]`：

- 画质选择优先 AVC，其次 HEVC，最后 AV1；音频优先 AAC。
- 视频由视频播放器解码，音频由第二个 `QMediaPlayer` 播放；两边都使用本地代理。
- 以视频播放位置为主时钟，视频和音频偏差超过约 400ms 时修正。
- 暂停、继续、拖动进度同时作用于两个播放器。
- 主片段失败时切备用 CDN；最终失败时回退到无条件请求的 MP4 直链。
- 画质列表来自接口的 `accept_quality / accept_description`。

当前实现已验证访客 DASH（480P 双播放器同步，视频位置 2535ms 时音频位置 2432ms）。登录后的 1080P / 4K 需要真实账号权限，未在本机无登录凭证的环境中做端到端验证。

### 弹幕

优先新版接口：

1. `GET /x/v2/dm/web/view?type=1&oid=<cid>&pid=<aid>` 获取弹幕状态和每段时长。
2. 按视频时长计算分段数。
3. 逐段请求 `/x/v2/dm/wbi/web/seg.so`，WBI 签名。
4. 解析 protobuf 中的 `DanmakuElem` 列表，按时间排序。

新版接口失败时回退到 `/x/v1/dm/list.so` 的 XML 格式。弹幕只做显示，当前不发送。

### 评论区

评论列表使用新版 WBI 主接口：

```text
GET /x/v2/reply/wbi/main?oid=<aid>&type=1&mode=3&pagination_str=<cursor>
```

`pagination_str` 里的 `offset` 使用上一页的 `cursor.pagination_reply.next_offset`。回复列表仍使用 `/x/v2/reply/reply` 分页。发表评论和回复走 `/x/v2/reply/add`，评论点赞走 `/x/v2/reply/action`；写操作需要登录 Cookie、`bili_jct` CSRF 和 `buvid3`。

### 登录与互动凭证

- 登录使用网页端二维码接口，Qt CookieJar 保存返回的 Cookie。
- `bili_jct` 作为 CSRF。
- 写操作前通过 `/x/frontend/finger/spi` 获取并写入 `buvid3` / `buvid4`，保证 Web 写接口所需的基础标识存在。
- Cookie 以 Base64 形式保存在 Qt `QSettings`，没有接入系统密钥环；这是本机明文配置，不要在不信任的账号环境中使用。
- 点赞、投币、收藏、评论和回复的写接口在当前环境没有真实登录账号，未做端到端验证；未登录时的“请先登录”行为和请求构造已验证。

### WBI

搜索、评论列表和弹幕分段都使用 WBI。客户端从 `/x/web-interface/nav` 的 `wbi_img` 取 key，按原 UWP 的混淆表生成 mixin key，对排序、过滤后的参数计算 `wts`、`w_rid`。遇到 `-352` 会清 key 并重试一次。

## 代码结构

```text
BiliBiliQt/
├── CMakeLists.txt
├── README.md
├── ANALYSIS.md
├── LICENSE
├── tools/
│   ├── setup-build-env.sh   无 root 的本地工具链准备
│   └── build.sh             用该工具链增量编译
├── docs/
│   ├── screenshot-home.png
│   ├── screenshot-video.png
│   ├── screenshot-fullscreen.png
│   └── screenshot-comments.png
├── src/
│   ├── BiliClient.*        Web API、WBI、Cookie、登录、DASH、评论、弹幕、互动
│   ├── ImageLoader.*       封面和头像的异步加载、内存/磁盘缓存
│   ├── LocalMediaProxy.*   QtMultimedia 的本地请求头转发器
│   ├── MainWindow.*        页面导航、列表、视频页、播放器、评论区和互动
│   ├── VideoCard.*         封面绘制、视频卡片、响应式视频网格
│   ├── VideoSurface.*      QVideoSink 帧绘制 + 弹幕叠加（轨道限制、sprite 缓存）
│   ├── ClickableSlider.*   点击跳转 + 拖动，用于进度条和音量条
│   ├── FavoriteDialog.*    收藏夹勾选和新建
│   ├── Theme.*             Fusion 浅色主题与 QSS
│   ├── LoginDialog.*       扫码登录弹窗
│   ├── QrCodeImage.*       qrcodegen -> QPixmap
│   ├── Util.*              时间/日期/计数/缩略图/HTML 文本工具
│   ├── Models.h            数据模型
│   └── main.cpp
└── third_party/
    ├── qrcodegen.*         Project Nayuki，MIT
    └── LICENSE-qrcodegen.txt
```

## 验证记录

当前环境为 Fedora 45 / x86_64 / Qt 6.12.1。开发时使用本地解包的 Qt 头文件和运行库编译（系统未安装 CMake 所需的 Qt 开发包），源码本身按上面的 CMake 方式组织。

已完成：

- 全部 C++ 源码编译、链接通过；`-Wall -Wextra` 无报错
- 首页加载 18 条，滚动到底后自动加载到 38 条
- 点击卡片进入视频页，`VideoSurface` 收到 1280×720 视频帧并实际播放
- 新版分段弹幕加载 800 余条，叠加到视频画面；弹幕开关
- 评论首屏 19 条，点击“加载更多评论”增加到 39 条
- 展开某条评论的“查看全部 7 条回复”，实际加载 7 条
- 访问 DASH 双播放器路径（访客 480P）：视频与音频同时推进并保持同步；独立 API 测试确认 `isDash`、音视频 URL 和质量列表正确
- 播放器叠加层：真实播放中点击画面暂停、再点继续；暂停时中心播放按钮出现；页面中已确认没有独立停止按钮
- 弹幕密度：合成 9000 条密集弹幕时，同屏只出现 8 行滚动 + 2 行顶部 + 2 行底部，逐行像素统计确认各行之间有空白间隔、没有互相压字；连续 60 帧重绘 23ms（约 0.4ms/帧）
- 弹幕轨道稳定性：0.2 秒间隔两帧对比，8 行弹幕的列剖面位移都是 -26px 左右（匀速左移），行位置固定在 13/47/81/…，没有出现跳行
- 控制条自动隐藏：鼠标移出画面 → 0.5 秒内隐藏；移回画面 → 立即显示；原地不动 2 秒仍显示、4 秒后隐藏；再次移动又显示
- 全屏：点按钮后画面挂到独立窗口且 `isFullScreen()` 为真，视频继续播放（位置 8.7 秒）；Esc 返回后高度恢复 480；双击画面同样能进入全屏
- 音量条点击/拖动：点击左端得 5、右端 96、四分之三处 78，拖动过程中数值实时变化
- 清晰度下拉：列表文字像素统计从 0 提升到 252（灰阶 <200），切换清晰度会重新请求播放地址
- 未登录时调用点赞接口返回“请先登录”，接口参数检查通过
- API 自测：WBI 评论分页、评论回复分页、弹幕分段 protobuf、DASH / MP4 `playurl` 解析均成功
- 二维码登录弹窗成功生成并显示二维码

依赖或接口可能变化，以上结果不能替代在你本机目标桌面环境上的验证。

## 第三方代码

`third_party/qrcodegen.*` 来自 [Project Nayuki / QR-Code-generator](https://github.com/nayuki/QR-Code-generator)，使用 MIT 许可证，许可证文本见 `third_party/LICENSE-qrcodegen.txt`。

项目其余代码采用 MIT 许可证，完整文本见 `LICENSE`。

本项目是非官方第三方客户端，与哔哩哔哩官方无关。接口和播放策略可能随服务端调整而失效。
