# Pro Pages tool 1.0.0（Qt 原生版正式版）

Qt 原生桌面版（Windows + macOS）首个正式版号。版本号单一来源为根
CMakeLists.txt `project(... VERSION 1.0.0)`，关于对话框、更新检查、
打包产物名、Mac bundle 版本均由此注入。

## 下载

- Windows 安装版：`ProPagesTool-1.0.0-windows-x64.exe`（NSIS，可选安装路径）
- Windows 便携版：`ProPagesTool-1.0.0-windows-x64.zip`（解压即用，exe 与同目录文件不要拆开）
- macOS：`ProPagesTool-1.0.0-macos-universal.zip`（Intel / Apple Silicon 通用）

每个产物附同名 `.sha256` 校验文件。分发：GitHub Releases 为准；
file.pluwen.com 第 9 分享为镜像，由用户手动上传（清单见
PLUWEN_UPLOAD_1.0.0.md），先同步新包验过再删旧版。

## 未签名，首次打开这样放行（不是病毒）

两平台均未做代码签名（无证书，用户决定维持未签名+说明文案，
见 DECISIONS A17），首次打开被系统拦截属预期：

- **Windows**：首次运行若弹出「Windows 已保护你的电脑」
  （SmartScreen），点「更多信息」→「仍要运行」即可。安装版与
  便携版 exe 都是这个放行法，只需放行一次。
- **Mac**：解压后把 `Pro Pages tool.app` 拖到「应用程序」，
  首次打开请**右键（或 Control+点按）app →「打开」**，弹窗里
  再点「打开」；直接双击会被 Gatekeeper 拦下。若提示
  「已损坏，无法打开」，多为下载隔离标记：打开「终端」执行
  `xattr -cr "/Applications/Pro Pages tool.app"` 后再右键打开。
  若在「系统设置 → 隐私与安全性」里看到被拦截的提示，也可点
  「仍要打开」。

## 本版内容（在 0.4.0 收尾批之上）

- 五语回退链复刻 Electron uiT：请求语 → en → zh-CN → key
  （core 文案表与 app 补充表一致；themeSuffix 中文空串走通用链
  回退 en，不再特判）。
- 液态玻璃真模糊：中央区底把 body 背景（渐变+主题色光晕）经
  QGraphicsBlurEffect 模糊 + saturate 饱和度提升后铺底，chrome
  卡片/胶囊/按钮半透明盖在其上（Qt 无 backdrop-filter 的务实
  等效实现）；玻璃只在 chrome 层，歌词内容区纯色不变。
- .pro 编排与时间线：默认写单个 Master 编排（全部分组）+
  selected_arrangement 指向它（照 Electron）；timeline 默认
  duration=300 与 ProPresenter 21.4.2 真实样件同形，支持多编排、
  按名选 selected、时间线触发点（cues_v2）/loop/timecode 的
  写出与导入解析（导入两表 cues+cues_v2 合并去重）。
- 版本号升 1.0.0（CMake/关于/说明/产物名）；未签名打开方式
  写清（本页 + README + 使用说明 + 关于对话框）。

- 搜索/服务补齐：备用线路默认 Enzonic 搜索应用（升级版已部署，
  Bing/DDG links 实测非空）、中央共享歌库默认现有 Worker、登录后
  抓取、共识增量+跨语言关联；更新选线 GitHub→Enzonic 备用镜像
  （默认 jksearch-express.enzonic.dev，off 可关，流量 80/90/95%
  提醒、满额自动切线）→普鲁文→备用，sha256 逐腿校验。
- OCR 多引擎接入点（快速 tesseract 默认，Paddle/云端可选降级）、
  29 语言包清单、扫描 PDF 渲染布局与文本 PDF 双栏还原。

## 已知未验证（如实标，不假装）

- Win/Mac 真机安装渲染、SmartScreen/Gatekeeper 实际提示形态、
  ProPresenter 21.4.2 真机导入（编排/时间线触发点尤其：无带
  触发点的真实样件，cues_v2 单表写出未经真机确认）、
  PowerPoint/WPS 真机、搜索/翻译真实接口、OCR 真实歌谱。
- 中央共享歌库/反馈 Worker 真实端点未联调；反馈邮件腿关；
  使用说明四语机器翻译未经母语校对；备用线路流量为本地估算
  口径（服务端未配账号 token，明注仅本机）。
- 剩余缺失：.pro6（用户决定砍掉）。登录后抓取已接（系统浏览器
  登录+粘贴 Cookie 仅内存），真实登录站未验。
