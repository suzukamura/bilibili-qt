# 原 UWP 项目分析与 Qt 版实现对应关系

本文记录对 UWP 项目 `BiliBili.UWP` 的分析结论，以及独立项目 **BiliBiliQt** 如何用 Qt 实现其中的最小可用子集。

BiliBiliQt 已从 UWP 仓库移出，作为独立项目维护。

## 1. 原项目的大体实现方法

### 1.1 工程与界面

- 主工程是 UWP 应用 `BiliBili.UWP`，使用 XAML + C# code-behind，没有引入第三方 MVVM 框架。
- 业务类多数继承 `Modules/IModules`。这个“接口”实际上是继承 `INotifyPropertyChanged` 的具体基类。
- `Pages/` 是内容页和播放页，`Views/` 是主导航视图，`Controls/` 是自定义控件和弹窗。
- 解决方案还包含 `BiliBili.Background` 后台任务、`NSDanmaku` 弹幕渲染库和 `tests/BiliBili.Tests` 纯逻辑测试。
- 与 Qt 客户端最相关的是普通视频链路：视频详情页、播放页、搜索页、热门/推荐流和登录弹窗。

### 1.2 API 封装与请求链路

原项目没有统一网关，每个 API 类各自在 `ApiModel.baseUrl` 里写接口地址：

1. API 方法构造 `ApiModel`，其中包含 `baseUrl`、`method`、`parameter`、`body`、`headers`、`useWbi`。
2. `ApiUtils.Request()` 扩展方法负责：
   - 搜索类请求强制写入桌面 Chrome UA 和 `https://www.bilibili.com/` 的 Referer；
   - `useWbi=true` 时调用 `ApiHelper.GetWbiSign()`；
   - 请求收到 `-352` 时清空 WBI key 缓存、重新获取并重试一次；
   - 最终转发到 `ApiRequest.Get()` / `Post()`。
3. `ApiRequest` 使用进程级单例的 WinRT `HttpClient`，返回 `HttpResults`，再由调用方通过 Newtonsoft.Json 反序列化。
4. WBI key 来自 `/x/web-interface/nav`，由 `WbiEncodeHelper` 按固定 64 位混淆表取出 mixin key，再进行参数排序、字符过滤、加 `wts` 和 MD5 计算 `w_rid`。

原项目还有 `Helper/WebClientClass.cs` 这套更老的 HTTP 层，部分功能仍在使用；Qt 版不涉及这一层。

### 1.3 登录

原项目登录入口是 `Controls/LoginDialog`，支持二维码、账号密码、WebView2 网页登录和人机验证：

- 二维码、账密和网页登录最终要把 Web Cookie 与 TV 端 `access_key` 互转。
- WebView2 与 WinRT 的 Cookie 存储是两套；登录成功后要把 Chromium Cookie 搬到 WinRT CookieManager，再调用 TV 登录接口换 `access_key`，最后用 SSO 换回 Web Cookie。
- `access_key` 存在 `CredentialVault` 中，其他设置和 Cookie 元数据在 `ApplicationData.Current.LocalSettings`。
- 原项目的 App 接口大多依赖 `access_key` / `appkey` + `sign`，网页 API 则主要依赖 Cookie。

Qt 版只实现“网页扫码登录”这一条最直接的链路：拿 Web Cookie，然后用 Web API。这样不需要接入 TV 授权和 SSO 换票，也不需要复制原项目的 App key。

### 1.4 播放

- 普通视频页 `Pages/PlayerPage` 用 UWP `MediaPlayerElement` / `MediaPlayer`。
- 原项目默认优先请求 DASH（`fnval=16` 或 `4048`），交给 `AdaptiveMediaSource`；特定流会走 `FFmpegDashSource` 或 `SYEngine`。
- 旧的渐进式 MP4 / FLV 走 `durl`。
- 很多播放地址必须带桌面浏览器请求头，CDN 才返回内容。

UWP 的 `AdaptiveMediaSource` 可以直接把 DASH 清单交给系统播放器。Qt 版最终没有追求 DASH 清单层，而是把 `dash.video[]` 与 `dash.audio[]` 拆成两路，分别交给两个 `QMediaPlayer`，再用本地代理补请求头。视频播放器不接音频输出，音频播放器单独接 `QAudioOutput`，以视频位置为主时钟做同步。这条路线已在访客 DASH 480P 上验证；登录后的高画质取决于账号权限。

### 1.5 弹幕、直播和其他模块

- 普通视频弹幕：数据层是 `Helper/BiliDanmakuService`，优先走新版 web 分段接口 `x/v2/dm/web/view` 和 `x/v2/dm/wbi/web/seg.so`，旧接口作为降级；渲染由内嵌的 NSDanmaku 控件完成。
- BAS 弹幕是单独的 WebView2 控件；互动弹幕是另一个 XAML 面板。
- 直播播放走 `Controls/LiveMediaElement`，依赖 FFmpegInteropX；弹幕连接在 `Helper/BiliLiveDanmu.cs`。
- 评论：UWP 评论区主要走 App key + access_key 的旧 `/x/v2/reply`、`/x/v2/reply/reply`；Qt 版评论列表改用新版 WBI `/x/v2/reply/wbi/main`，获得游标分页。
- Qt 版已实现新版分段弹幕、NSDanmaku 风格的渲染（简化版）以及评论列表 / 回复 / 点赞 / 发表。
- 番剧、直播、动态、关注、历史、下载等仍未纳入 Qt 版。

## 2. Qt 版实际使用的 API

Qt 客户端只使用适合浏览器 / Web 端的公开接口，不携带原项目里的 `appkey`、Secret 或 `access_key`。

| 用途 | 方法与地址 | 关键参数 / 返回 | 对应代码 |
|---|---|---|---|
| 账号状态 + WBI key | `GET https://api.bilibili.com/x/web-interface/nav` | `data.isLogin`、`uname`、`mid`、`wbi_img.img_url`、`wbi_img.sub_url` | `refreshAccount`、`ensureWbi` |
| 搜索 | `GET https://api.bilibili.com/x/web-interface/wbi/search/type` | `search_type=video`、`keyword`、`page`、`page_size=20`；分类搜索追加 `tids`；WBI | `searchVideos` |
| 热门 | `GET https://api.bilibili.com/x/web-interface/popular` | `pn`、`ps=20`；解析 `data.list[]` | `loadPopular` |
| 视频详情 | `GET https://api.bilibili.com/x/web-interface/view` | `bvid`；解析 `data`、`data.pages[]`、`data.stat`、`data.req_user` | `loadVideoDetail` |
| 播放地址（MP4） | `GET https://api.bilibili.com/x/player/playurl` | `bvid`、`cid`、`qn`、`fnval=1`、`fnver=0`、`fourk=1`；读取 `data.durl[]` | `loadPlayInfoImpl` |
| 播放地址（DASH） | 同上，`fnval=4048` | 解析 `data.dash.video[]` / `data.dash.audio[]`；AVC / HEVC / AV1 与 AAC 选择 | `loadPlayInfoImpl` |
| 登录二维码生成 | `GET https://passport.bilibili.com/x/passport-login/web/qrcode/generate` | 返回 `data.url`、`data.qrcode_key` | `generateLoginQr` |
| 登录二维码轮询 | `GET https://passport.bilibili.com/x/passport-login/web/qrcode/poll` | `qrcode_key`；`data.code` 表示未扫码 / 已扫码 / 已确认 / 过期 | `pollLoginQr` |
| 网页基础标识 | `GET https://api.bilibili.com/x/frontend/finger/spi` | 返回 `b_3` / `b_4`，写入 `buvid3` / `buvid4` Cookie | `ensureBuvid` |
| 点赞 | `POST https://api.bilibili.com/x/web-interface/archive/like` | `bvid`、`like=1/2`、`csrf`；需要登录和 `buvid3` | `likeVideo` |
| 投币 | `POST https://api.bilibili.com/x/web-interface/coin/add` | `bvid`、`multiply=1/2`、`select_like`、`csrf` | `coinVideo` |
| 收藏夹列表 | `GET https://api.bilibili.com/x/v3/fav/folder/created/list-all` | `up_mid`、`type=2`、`rid=<aid>`；读取 `fav_state`、`media_count` | `loadFavoriteFolders` |
| 收藏 / 取消收藏 | `POST https://api.bilibili.com/x/v3/fav/resource/deal` | `rid=<aid>`、`type=2`、`add_media_ids`、`del_media_ids`、`csrf` | `updateFavorite` |
| 新建收藏夹 | `POST https://api.bilibili.com/x/v3/fav/folder/add` | `title`、`intro`、`privacy`、`csrf` | `createFavoriteFolder` |
| 评论列表 | `GET https://api.bilibili.com/x/v2/reply/wbi/main` | `oid`、`type=1`、`mode=3`、`pagination_str`；WBI；读取 `cursor` 和 `replies[]` | `loadCommentsImpl` |
| 评论回复列表 | `GET https://api.bilibili.com/x/v2/reply/reply` | `type=1`、`oid`、`root`、`pn`、`ps` | `loadReplies` |
| 发表评论 / 回复 | `POST https://api.bilibili.com/x/v2/reply/add` | `type=1`、`oid`、`message`、`root`、`parent`、`plat=1`、`csrf` | `postComment` |
| 评论点赞 | `POST https://api.bilibili.com/x/v2/reply/action` | `type=1`、`oid`、`rpid`、`action=1/0`、`csrf` | `likeComment` |
| 弹幕视图 / 分段 | `GET https://api.bilibili.com/x/v2/dm/web/view`、`.../x/v2/dm/wbi/web/seg.so` | `type=1`、`oid=<cid>`、`pid=<aid>`、`segment_index`、`web_location`；WBI + protobuf | `loadDanmaku`、`fetchDanmakuSegment` |
| 旧版弹幕 | `GET https://api.bilibili.com/x/v1/dm/list.so` | `oid=<cid>`；XML | `loadDanmakuLegacy` |
| 媒体数据 | `data.durl[].url` / `backup_url`，`data.dash.*.baseUrl` / `backupUrl` | 支持 Range 的 CDN 地址 | `LocalMediaProxy` + 两个 `QMediaPlayer` |

设备 HTTP 头：

- 普通 API：桌面 Chrome UA、`Referer: https://www.bilibili.com/`。
- 登录接口：`Referer: https://passport.bilibili.com/login`。
- 播放地址、弹幕和媒体：`Referer: https://www.bilibili.com/video/<bvid>/`。
- 写接口：登录 Cookie、`bili_jct` CSRF、`buvid3`。

原项目里对应但仍**未使用**的接口：

- App 推荐流 `x/v2/feed/index`（依赖 App key）
- 番剧播放 `pgc/player/web/playurl`
- 直播播放地址 `xlive/web-room/v2/index/getRoomPlayInfo`
- 用户空间、关注、历史、下载、动态、私信等
- 旧版评论 App 接口、BAS / 互动弹幕接口

## 3. Qt 版实现结构

### 3.1 `BiliClient`

- 基于 `QNetworkAccessManager`，使用自定义 `PersistentCookieJar` 在 `QSettings` 里持久化 Cookie。
- `makeRequest()` 统一写入 UA、Referer、重定向策略，并使用 `AlwaysNetwork`，避免 API 响应被缓存。
- `getJson()` 统一处理 20 秒超时、JSON 解析和基础网络错误。
- `signWbi()` 实现 WBI：`wts`、参数过滤、按 key 排序、`w_rid`。
- `loadPopular`、`searchVideos`、`loadVideoDetail`、`loadPlayInfo` 都用回调返回结果，避免 Qt 主线程同步阻塞。
- `generateLoginQr` / `pollLoginQr` 负责登录二维码链路；成功的轮询结果会把 Cookie 持久化。
- 搜索结果的封面、播放/弹幕数、日期和作者会进入 `VideoItem`；`tids` 用于“动画 / 音乐 / 游戏”等分类搜索。
- 写操作复用 Cookie 和 CSRF，并在首次写请求前从 `/x/frontend/finger/spi` 补 `buvid3` / `buvid4`。
- 收藏夹使用 `x/v3/fav/...` 接口；文件夹列表把 `fav_state` 作为勾选状态，提交时计算新增和移除的 `media_id`。
- 评论列表使用 WBI 主接口的 offset 游标；评论回复仍用旧的分页接口。
- 弹幕使用新版分段接口并在本地解析 protobuf；新版失败时回退 XML。

### 3.2 `LocalMediaProxy`

QtMultimedia 不能给单个媒体源加 Referer。当前实测，Bilibili 视频 CDN 的 MP4 直链在没有正确 UA/Referer 时会返回 403。

因此：

- 代理只监听 `127.0.0.1` 的随机端口。
- 路径带进程内随机 token，不向外部暴露。
- 把 Base64Url 编码的原始 CDN URL 放在路径中，避免查询参数被再次编码破坏签名。
- 为上游请求补 UA、Referer、`Range`、`Accept-Encoding: identity`。
- 只转发 HTTPS 地址。
- 支持 GET / HEAD、206、`Content-Range`、`Content-Length`、`Accept-Ranges`。
- 播放器断开时中止上游请求；支持备用 URL 重试。

### 3.3 播放流程

```text
用户点击视频卡片
  -> openVideo() 切到视频页并取视频详情
  -> loadVideoDetail() 取 cid、分P、stat、req_user
  -> 自动调用 loadPlayInfo()
     - 未登录：fnval=1，拿 durl MP4
     - 已登录：fnval=4048，拿 dash.video / dash.audio；失败时回退 MP4
  -> populateQualityCombo() 填清晰度
  -> 把媒体 URL 交给 LocalMediaProxy
  -> 渐进式：一个 QMediaPlayer 播视频+音频
  -> DASH：视频 QMediaPlayer + 音频 QMediaPlayer，以视频位置为主时钟
```

- `fnval=1` 仍保留，作为未登录和 DASH 失败的回退路径。
- 渐进式 `durl` 多段时按顺序播放，主地址失败会切 `backup_url`。
- 切换清晰度时保留当前位置重新取地址。
- 切换分P会停止当前播放、清空质量列表并重新加载弹幕。
- DASH 视频画质优先 AVC，音频优先 AAC；视频输出用 `QVideoSink`，音频输出单独接 `QAudioOutput`。
- DASH 音频位置与视频位置偏差超过约 400ms 时纠正；播放 / 暂停 / 拖动会同时作用于两路。
- `VideoSurface` 用 `QPainter` 绘制视频帧和弹幕，不再依赖 `QVideoWidget` 原生窗口。
- 弹幕渲染优化：解码帧缩放结果缓存、弹幕文本预渲染为 sprite、按时间窗二分查找、加载时一次性分配轨道（滚动 8 行、顶部/底部各 2 行，装不下的丢弃）、统一字号与行高避免压字、总量超 5000 条时等距抽样。轨道固定后播放中不会跳行。
- 进度条和音量条使用 `ClickableSlider`，支持点击轨道跳转并继续拖动；清晰度下拉列表使用自绘 delegate，避免弹出窗口继承白色文字。
- 界面数据使用 `Util::formatDuration` 和 `Util::formatCount` 处理时长和播放/弹幕数。

### 3.4 图片加载与视频卡片

`ImageLoader` 负责封面和头像：

- 先查内存 `QCache`；未命中时通过 `QNetworkAccessManager` 请求
- 使用 `QNetworkDiskCache` 做磁盘缓存，并设置 `Referer` / `User-Agent`
- 封面地址追加 Bilibili 图片服务的 `@480w_270h_1c.webp` 缩略图参数；请求失败时回退原图
- 用 `QPointer` 保存等待回调的上下文，卡片或窗口销毁后不会回调悬空对象

`VideoCard` 自绘封面：等比裁切、圆角、底部渐变，然后叠加播放数、弹幕数和时长。标题、UP 主和日期在封面下方。`VideoGrid` 根据可用宽度在 4 列 / 5 列之间重排，并保持卡片固定宽度。

### 3.5 登录界面

`LoginDialog` 用 `qrcodegen` 在本地把登录 URL 转成二维码，不请求第三方二维码服务。定时器轮询登录状态；二维码失效、已扫码、已确认等状态分别更新文字。登录成功后 `QDialog::accept()`，主窗口随后重新调用 nav 刷新账号信息。

### 3.6 UI

`MainWindow` 没有引入 Designer，而是直接用 QWidget 搭建，视觉上参考 Bilibili 桌面首页的结构，但不做逐像素复刻：

- 顶部：文字 logo、首页/番剧/直播导航、搜索框、头像和登录区
- 分类行：热门 + 动画 / 音乐 / 舞蹈 / 游戏 / 知识 / 科技 / 美食 / 鬼畜 / 娱乐 / 影视
- 首页：`QScrollArea` + 响应式 `VideoGrid`，每张卡片有封面、角标、两行标题、UP 主和日期
- 首页和搜索结果：滚动到底自动加载下一页，不再放“加载更多”按钮
- 视频页：返回按钮、标题、元信息、清晰度/分P、弹幕开关、自绘 `VideoSurface`、控制条、互动条、简介和评论区
- 评论区：热门评论、游标分页、回复预览、展开全部回复、评论点赞、发表评论和回复
- 收藏弹窗：勾选收藏夹、移除收藏、新建收藏夹
- 点击卡片自动进入视频页并播放；返回时保留原列表状态
- 样式由 `Theme` 统一提供：Fusion 风格 + 浅色 QSS，主色 `#fb7299`
- 点击视频画面会通过 `VideoSurface::clicked()` 暂停/继续（单击延迟 220ms 判定，双击改发 `doubleClicked()` 切换全屏）；已移除独立停止按钮
- 控制条由 150ms 定时器轮询鼠标位置自动显隐：离开画面立即隐藏，画面内静止 3 秒隐藏；拖动进度条时不隐藏
- 全屏把 `VideoSurface` 重挂到独立顶层窗口并 `showFullScreen()`，退出时插回原布局位置，`QVideoSink` 与弹幕无需重建
- 播放器控制保持在基础水平：没有字幕/翻译、倍速、全屏、快捷键、播放列表、画中画等

### 3.7 弹幕、评论与互动

- **弹幕**：`x/v2/dm/web/view` 拿状态和每段时长，按 `ceil(duration_ms / page_size)` 分段请求 `x/v2/dm/wbi/web/seg.so`，本地解析 `DanmakuElem`。失败时 `x/v1/dm/list.so` 作为回退。`VideoSurface` 按播放位置过滤和绘制，支持滚动 / 顶部 / 底部弹幕。
- **评论**：`x/v2/reply/wbi/main` 返回 `cursor.pagination_reply.next_offset` 和 `all_count`；客户端维护 offset，不按页码猜。回复使用 `/x/v2/reply/reply`。
- **互动**：点赞、投币、收藏走 Web 写接口；收藏弹窗加载当前账号的收藏夹并显示 `fav_state`，提交时计算 `add_media_ids` / `del_media_ids`。
- **登录态**：网页二维码只落 Cookie；写请求前补 `buvid3`，CSRF 取 `bili_jct`。没有引入 App key / access_key。

## 4. 与 UWP 版的关键差异

| 方面 | UWP 原项目 | Qt 版 |
|---|---|---|
| 播放流 | DASH（`fnval=16/4048`）为主，MP4 / FLV 回退 | 登录后 DASH（`4048`）双播放器；未登录或失败时 MP4（`1`） |
| 高画质 | DASH + 登录 + 会员 | DASH + 登录；具体上限由账号和接口返回决定 |
| 登录 | 二维码、账密、WebView2、TV `access_key`、SSO | 只做网页二维码，拿 Web Cookie |
| 请求层 | WinRT HttpClient + appkey/sign + WBI | QtNetwork，只走 Web API / WBI / CSRF |
| DASH 实现 | AdaptiveMediaSource / FFmpeg 中间层 | 两路 `QMediaPlayer` + 本地代理 + 主时钟同步 |
| 弹幕 | NSDanmaku + BAS WebView2 + 互动弹幕 | 自绘简化渲染；新版分段数据；BAS / 互动 / 发送未做 |
| 评论 | App key 旧接口 + WebView 控件 | Web WBI 主接口 + 原生评论卡片 |
| 互动 | 点赞 / 投币 / 收藏 / 关注 / 评论 | 点赞 / 投币 / 收藏 / 评论；关注未做 |
| 收藏 | 收藏夹管理页 | 收藏夹选择和新建；独立浏览页未做 |
| 直播 / 番剧 | 完整链路 | 不实现，顶部入口只是外观占位 |
| 设置存储 | LocalSettings + SQLite + CredentialVault | Cookie 用 QSettings；其它设置暂未做 |
| 请求头 | 分层设置 | 统一在 API 请求与本地媒体代理中设置 |

## 5. 后续扩展路线

1. **收藏夹浏览**：补 `/x/v3/fav/resource/list`，把收藏夹内容接进现有 `VideoGrid`，再提供顶部入口。
2. **评论完善**：支持置顶 / 楼中楼跳转、表情图片、按时间排序、评论删除和举报。
3. **弹幕完善**：发送弹幕、字号 / 透明度 / 屏蔽词设置、BAS 和互动弹幕。
4. **番剧 / OGV**：补 `/pgc/view/web/season` 和 `/pgc/player/web/playurl`，处理地区和登录限制。
5. **直播**：`xlive/web-room/v2/index/getRoomPlayInfo` 返回多协议候选流，配合直播弹幕协议。
6. **历史与设置**：用 SQLite 或 QSettings 保存观看进度、搜索历史、清晰度偏好；Cookie 改系统密钥环。
7. **推荐流**：Web 推荐接口带 WBI 参数较复杂，可先继续用热门；要个性化再补。
8. **账号与互动**：关注、动态、私信、稍后再看等。

## 6. 安全与边界

- 不使用原项目的 App Secret、内置 AI key 或任何硬编码登录凭证；Qt 版只使用公开的 Web API + WBI。
- 点赞、投币、收藏、评论需要登录 Cookie、`bili_jct` 和 `buvid3`，这些资料只用于对 Bilibili 的请求。
- Cookie 只存在本机 Qt 配置中，不会上报到第三方服务；当前以 Base64 明文存 QSettings，没有接系统密钥环。
- 登录二维码由本地库生成，不发送到二维码渲染网站。
- 媒体代理绑定回环地址、路径带随机 token、只允许 HTTPS；它不是为局域网共享设计的。
- 评论写入、点赞、投币和收藏写接口受风控、实名和账号权限影响；未登录时客户端会提示登录。
- 这是非官方客户端；服务端接口、风控策略和可用清晰度均可能变化。
