# Qt 版 0.3.0 与 Electron 1.8.1 功能对照表（0.1.0 基线，0.3.0 服务批更新）

> 2026-12-16 实读 qt-native 全部文档与代码后逐项核对。状态四档：**完整**（代码+本机/CI 测试）／**部分**（有但不全）／**缺失**（没有入口或未接）／**已写未真机验**（本机/CI 验过，Win/Mac/ProPresenter/PowerPoint 真机未验）。字节一致不等于渲染正确。

## 汇总

共 122 项：完整 55、部分 35、缺失 13、已写未真机验 19。（0.2.0 界面批后 45/36/22/19；0.3.0 服务批：缺失→完整 7 项、缺失→部分 2 项、部分→完整 3 项）

结论：Qt 0.1.0 不是 Electron 1.8.1 的功能等价版。core 层（清理/分页/拼音/装饰/四导出/34 主题/五语数据）对齐度高且有新增铁律；实质缺口在搜索正文抓取、GitHub 同步/共享歌库、AI 翻译多提供方、预览背景/演示窗、菜单空项、设置自动落盘不完整；全部导出与界面渲染未真机验证。


## 导入

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 粘贴/剪贴板粘贴/清空 | 粘贴歌词、剪贴板、清空 | 完整 | 界面入口已接，连接测试覆盖 | USER_GUIDE.md:22-33；app/mainwindow_import.cpp |
| 文本/字幕文件导入 | txt/md/srt/vtt/lrc/ass，内容识别 | 完整 | 多格式解析与对齐测试通过 | README.md:30；tests/test_import.cpp |
| 文件编码 | UTF-8/UTF-16/GBK 等 | 完整 | Windows 中文路径宽字符打开已修，CI 通过 | CHANGELOG.md OCR/CI 条；tests/test_import.cpp |
| 图片 OCR 只取歌词 | 多引擎 OCR（快速/Paddle/云端） | 部分 | 随包 tesseract 简体+英文，繁体/日/韩等 12 包可选下载（帮助→OCR 语言包，钉版 tessdata_fast）；Mac gif 先转码 png 再识别；无 Paddle/云端引擎；真实歌谱未验 | OCR_PACKAGING.md:98-100,166,216-233；DECISIONS.md:46-50 |
| PDF 歌谱提取 | PDF 提取歌词 | 部分 | 文本型内置提取；扫描型自动转 OCR（pdftoppm 渲染页图逐页识别，工具/引擎缺失如实报错）；加密不转；不做版面分栏还原 | OCR_PACKAGING.md PDF 节；RELEASE_CHECKLIST.md:106 |
| 导入 .pro / 导入主题样式 | 菜单 importPro、导入主题/版式 | 缺失 | Qt 界面无导入 .pro、导入 .proTheme/主题样式入口（文案表有 key，功能未接） | UI_ALIGN.md:136,144,153；app/mainwindow_import.cpp 无对应入口 |
| 载入示例 | 菜单 demo 载入示例 | 完整 | 0.2.0 歌词菜单「载入示例」，ui020 测试 | UI_ALIGN.md:136；USER_GUIDE.md:124-125 |

## 校对

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 智能清理/谱面整理/智能整理三入口 | cleanLyrics/organizeSheetLyrics/organizeLyrics 逐条规则 | 完整 | 213 项对齐测试；一处 Electron 注释与正则不符按实跑实现 | ELECTRON_RULES.md:35-180；tests/test_clean_align.cpp |
| 清理六开关 | 删简谱/和弦/谱头/标点/括号拼音等 | 完整 | 开关接 core 并进连接测试 | USER_GUIDE.md:34-43 |
| 和弦/谱头/乱码识别 | 和弦行、谱头、乱码行过滤 | 完整 | 规则移植并测试 | ELECTRON_RULES.md:85-115 |
| 段落标记识别 | 主歌/副歌等三套口径 | 完整 | 三套口径保留未合并，重复行不删 | ELECTRON_RULES.md:116-168 |
| 转简体/转繁体 | 短语层+OpenCC 台湾口径 | 完整 | 171/171 与 Electron 流水线一致；祢不转禰为用户决定差异 | CHANGELOG.md 简繁条；DECISIONS.md:24 |
| 语义错字建议 | 语义建议（错字） | 缺失 | 规则文档有提取，Qt 界面/core 无对应功能入口 | ELECTRON_RULES.md:201-207；app/ 无入口 |

## 拆页

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 自动分页 | 默认 24 字、整行装页、段落分组 | 完整 | 整块入画布校验，分页测试通过 | USER_GUIDE.md:44-50；tests/test_connection.cpp |
| 每页字数/行数设置 | 可调 | 完整 | 设置持久化字段含分页参数 | USER_GUIDE.md:46-47 |
| 生成歌名页开关 | 歌名页生成 | 完整 | 开关与导出联动 | USER_GUIDE.md:48 |

## 字体

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 系统字体枚举/推荐清单 | 字体选择 | 已写未真机验 | QFontDatabase 枚举+Windows/WPS 清单推荐；用户电脑字体可用性未验 | README.md:33；USER_GUIDE.md:51-60 |
| 字号/颜色/粗斜/对齐/行距 | 逐项设置贯通导出 | 完整 | 贯通 .pro/.pptx，连接测试覆盖 | USER_GUIDE.md:54-60 |

## 段落

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 段落增删改名排序 | 段落管理 | 完整 | 界面接 core | USER_GUIDE.md:61-71 |
| 逐段对齐/行距 | 逐段样式 | 完整 | 贯通两导出器 | USER_GUIDE.md:64 |
| 逐句/逐字格式 | 逐句逐字颜色粗斜字号字体 | 已写未真机验 | 模型+界面+.pro 多段 RTF+.pptx 多 run 已通；ProPresenter/PowerPoint 真机渲染未验；渐变时逐字颜色让位 | USER_GUIDE.md:65-71；tests/test_char_format_export.cpp |
| 歌名/歌手逐字格式 | 歌名页逐字 | 已写未真机验 | 已贯通预览/.pro/.pptx，真机未验 | CHANGELOG.md 歌名页逐字条 |

## 样式

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 34 个幻灯片主题 | 24 命名+10 gen-* | 完整 | 从 Electron 代码实抽，跨主题一致性测试 | README.md:35；tests/test_style.cpp |
| 装饰五选一 | 无/横线/竖线/四角/边框 | 已写未真机验 | 几何本机回验全在画布，真机观感未验 | USER_GUIDE.md:72-84；samples/验证清单.md |
| 装饰随字号/最长行统一/防溢出 | Electron 旧口径较弱 | 完整 | Qt 新增铁律：臂长线宽间距随字号、整首最长行统一、外扩包住、包不住缩字号，100/160 两档测试 | USER_GUIDE.md:76-81；tests/test_decoration.cpp |
| 样式模板保存/应用/删除 | 模板复用 | 部分 | 功能已接；但自动落盘不完整（见设置行），关机不丢的说法须以实际保存触发为准 | USER_GUIDE.md:82-84,154-160；app/mainwindow_settings.cpp |
| 歌名页跟随/不跟随最长行 | Electron 无此两档 | 已写未真机验 | Qt 新增；两档几何差异测试过，真机未验 | USER_GUIDE.md:145-153；tests/test_title_style.cpp |
| 歌名页样式同步 | 字体/渐变/描边/阴影/滚动同步 | 已写未真机验 | 逐字段断言两档一致；渐变双处写 angle=315；真机未验 | CHANGELOG.md 歌名页样式条 |

## 翻译·拼音

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 逐字拼音一一对应 | 整行拼音为主 | 完整 | Qt 新增逐字居中、长音节缩字号，繁体表 15440 字 | USER_GUIDE.md:99-104；tests/test_pinyin_trad.cpp |
| 拼音带调开关 | 带调拼音 | 完整 | 默认带调，可关；祢 nǐ、一/不变调 | USER_GUIDE.md:102-104 |
| 拼音/译文紧贴整块入画布 | 对照排版 | 已写未真机验 | 整块算高、放不下缩字号，本机几何验过，真机未验 | USER_GUIDE.md:105-106 |
| 机翻（Google/MyMemory） | 无密钥机翻 | 已写未真机验 | 直连优先、MyMemory 兜底、401 不回退；真实接口未联调 | CHANGELOG.md:66-90 |
| AI 翻译多提供方 | 9 家 AI 提供方+模型选择 | 完整 | 0.3.0 九家提供方/模型下拉（照 Electron AI_PROVIDERS，Claude 走 anthropic 鉴权）、端点可改、密钥按提供方本地分存；无密钥降级机翻；真实接口未联调 | app/translate_client.hpp:14；CHANGELOG.md:66-90 |
| 翻译目标语言 | 14 种 | 完整 | 下拉 14 语言贯通，译文可编辑填入、行数不一致拒绝；说明文档只列 4 种已过时 | CHANGELOG.md:66-90；USER_GUIDE.md:87 |

## 预览

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 分页预览/翻页/缩放 | 逐页预览、选中放大 | 完整 | 0.2.0 左页列表+右所见即所得画布、双击/按钮放大弹层、缩放百分比、导航步骤序号胶囊；offscreen 截图 docs/screenshots-0.2.0 | USER_GUIDE.md:107-113 |
| 预览背景图片/视频 | pvBg 背景图/视频循环 | 部分 | 0.2.0 预览背景图可选/清除/持久化并画进画布；背景视频与背景进导出仍无 | core/src/i18n.cpp pvBg*；app/ 无入口 |
| 演示窗/输出屏幕演示 | 演示窗、多显示器、全屏 | 缺失 | 文案 key 已收，Qt 无演示窗功能；首启画布向导只是选画布尺寸，不等于演示输出 | core/src/i18n.cpp demo*；ELECTRON_RULES.md:390-397 |
| 复制分页文本 | copyPaged 复制分页 | 完整 | 0.2.0 歌词菜单复制分页文本，ui020 测试 | UI_ALIGN.md:136,153 |

## 歌库

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 多级分类树/增改删 | 分类管理 | 完整 | 含子树过滤 | USER_GUIDE.md:114-118；tests/test_library_ops.cpp |
| 搜索含简繁变体评分 | 歌名/歌手/分类/歌词评分 | 完整 | 评分口径对齐，1200 首约 6ms/次 | CHANGELOG.md 性能条 |
| 歌库 JSON 导入导出互通 | Electron 格式互通 | 完整 | 247 项互通测试，读入写出再读相等 | ELECTRON_RULES.md:208-280；tests/test_library.cpp |
| 文件夹按分类导出+版权确认 | 层级导出 | 完整 | txt/pro/pptx 三格式，同名加序号 | USER_GUIDE.md:116-118 |
| 去重（歌词为主） | 同步去重口径 | 完整 | 0.3.0 GitHub 同步按歌词哈希（ssLyrHash 同口径）去重+冲突保留双方，假服务端测试 | ELECTRON_RULES.md:281-288；ARCHITECTURE.md:63 |
| GitHub 手动同步 | 手动建仓/索引拉取/冲突保留/删除不同步 | 完整 | 0.3.0 歌库页/帮助入口：PAT 本地存、手动建私有仓、索引+单歌文件推送/拉取、冲突保留双方、删除不同步，只歌库；假服务端测试，真实 GitHub 未联调 | core/include/lyriccore/services.hpp:10,139-144；ELECTRON_RULES.md:356-368 |
| 中央共享歌库 | 共享歌库拉取 | 部分 | 0.3.0 入口+搜索候选入共识池已接；生产端点默认空（未定案不写死），配置基址后可用 | ARCHITECTURE.md:63；services.hpp:139 |

## 搜索

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 四引擎直连搜索 | Bing/DDG/百度/Google 直连+浏览器头 | 已写未真机验 | 本机冒烟 DDG 稳、百度/Bing 不稳定、Google 受限；住宅 IP 稳定性未验 | CHANGELOG.md:7-40；SEARCH_ALIGN.md:151-167 |
| 备用线路兜底 | 中转兜底 | 部分 | 注入点已备但默认空、生产路由未定案，实际只有直连 | CHANGELOG.md:7-40；DECISIONS.md:58-62 |
| 候选正文抓取 | 点开候选抓正文三级降级 | 完整 | 0.3.0 点选/双击抓正文填入：直连优先、备用 /fetch 兜底、401 不回退、受限来源提示；正文到达重算共识；假服务端测试，真实站点未验 | CHANGELOG.md:34-37；core/include/lyriccore/search.hpp:43,72 |
| 共识高亮推荐 | 多来源比对推荐只推荐不覆盖 | 完整 | 0.3.0 真实候选链路：网页抓正文+LRCLIB/Musixmatch/中央库入池比对推荐，离线假服务端验通；真实接口冒烟未声称生产可用 | SEARCH_ALIGN.md:76-118；CHANGELOG.md:36-37 |
| 停止/暂停/继续 | 阶段边界生效 | 完整 | 状态机+界面接线，假服务端测试 | CHANGELOG.md:7-40 |
| 受限提示 | 候选<3 且受限才提示 | 完整 | 界面提示接线，两情形断言 | CHANGELOG.md:7-40 |
| 登录后抓歌词源 | 穷尽技术手段才弹登录 | 缺失 | 无登录抓取流程 | app/search_client.cpp 无登录流程 |

## 导出

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| .txt 段落名行 | H7 格式 | 完整 | 空白页不导出，矩阵 36/36 | USER_GUIDE.md:130-140 |
| .pro | ProPresenter 文稿 | 已写未真机验 | 21.4.2 口径、分组/转场/媒体引用/装饰/多段 RTF，schema 回验逐字节；真机导入未验 | PRO_EXPORT_GAPS.md；RELEASE_CHECKLIST.md:62 |
| .pptx | 真实 OOXML | 已写未真机验 | 三重验证+python-pptx 读回；PowerPoint/WPS/手机真机未验 | RELEASE_CHECKLIST.md:64-65 |
| .proTheme 各页分别文件 | 各页 .proTheme | 已写未真机验 | 7/7 回验；每份含 15 slide 口径与 application_version 7.11 待真机确认 | DECISIONS.md:100-110 |
| .pro6 | Electron 有导出 pro6 | 缺失 | 用户决定砍掉，不做（有意缺失） | DECISIONS.md:24；UI_ALIGN.md:136 |
| .probundle | Electron 有 probundle | 缺失 | Qt 无此导出 | UI_ALIGN.md:136,153 |
| 背景图/视频进导出 | 预览背景写入导出 | 缺失 | 无预览背景功能，导出不含背景媒体（歌名页媒体引用为占位口径） | core/include/lyriccore/export_options.hpp:72-74 |
| 四导出批量矩阵 | — | 完整 | 36 组合 144 文件回验 108/108+txt 36/36 | CHANGELOG.md 矩阵条 |

## 界面

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 五语文案表 | 845 条五语 | 完整 | Qt 1420 条+动态模板 336 条，超 Electron；补译未经母语校对 | UI_ALIGN.md:302-354 |
| 语言切换实时刷新 | 五语切换 | 已写未真机验 | offscreen 五语截图断言，真机字体度量未验 | NOTES.md:124-143 |
| 回退链 | 请求语→en→zh-CN | 部分 | Qt 请求语→zh-CN，themeSuffix 回退 en 未复刻 | UI_ALIGN.md:99-100,288-289 |
| 5 界面主题色值 | 27 CSS 变量/主题 | 完整 | 逐值对齐，49 格修正 | UI_ALIGN.md:13-73 |
| 液态玻璃/渐变渲染 | backdrop blur+渐变 | 部分 | 数据齐全，渲染层为近似，未证真 blur/渐变 | UI_ALIGN.md:75-87,283-287；NOTES.md:142 |
| 菜单六项 | 文件/歌词/编辑/视图/语言/帮助全项 | 完整 | 0.2.0 歌词/编辑补齐（清理三入口/复制分页/示例/撤销重做/剪切复制粘贴/查找替换）、视图缩放/全屏、帮助说明/日志/关于；快捷键齐 | USER_GUIDE.md:119-128；UI_ALIGN.md:136 |
| 快捷键 | 菜单快捷键口径 | 部分 | 文档未声明快捷键对齐 | UI_ALIGN.md 菜单节 |
| app 内使用说明入口 | 帮助菜单 usage | 完整 | 0.2.0 帮助菜单使用说明对话框（五语简版，完整见 USER_GUIDE） | USER_GUIDE.md:128 |
| 运行日志查看 | runlog 菜单+日志 | 完整 | 0.2.0 状态/错误事件进 core Logger，运行日志对话框查看 | core/include/lyriccore/log.hpp:5；UI_ALIGN.md:136 |

## 设置

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 67 字段设置/预设 | SETTINGS_FIELDS 白名单 | 完整 | 字段/默认值/预设增删改名，317 checks | ELECTRON_RULES.md:289-331；tests/test_settings.cpp |
| 设置/歌库/模板自动落盘 | localStorage 自动保存 | 完整 | 0.2.0 变更防抖 800ms 自动保存+关窗保存，ui020 测试验主题/装饰/歌库/模板/最近文件落盘 | app/mainwindow_settings.cpp:21,289；USER_GUIDE.md:154-160 |
| 密钥不落盘 | 密钥键隔离 | 完整 | 翻译密钥独立键、不进 snapshot、不回显；非加密保险库已如实说明 | CHANGELOG.md:66-90 |
| 数据 version | — | 完整 | tqQtVersion=1，旧格式兼容 | DECISIONS.md:19 |

## 新增

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 首启画布向导 | Electron 无 | 已写未真机验 | 720p/1080p/1440p/4K/4:3/自定义，预览与四导出按画布重算；真机渲染未验 | CHANGELOG.md:41-65 |

## 服务

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 更新检查 | GitHub→pluwen→备用多线路+下载 | 部分 | 0.3.0 GitHub 检查+自动下载+sha256 校验、备用注入点（默认空）；无 pluwen 线路；真实端点未验 | USER_GUIDE.md:128；DECISIONS.md:58-62 |
| 意见反馈 | Worker+D1+Issues 镜像+TG/邮件 | 部分 | Issues 预填+本地回执+Issues 状态列表（0.3.0）；无 D1 主存/TG 邮件 | DECISIONS.md:17 |

## 打包

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| Win NSIS+便携 | 安装包可选路径+便携 | 已写未真机验 | CI 双绿生成，安装/卸载/SmartScreen/图标待真机 | PACKAGING.md:170-172；RELEASE_CHECKLIST.md:44-47 |
| Mac universal .app zip | arm64+x64 分包 | 已写未真机验 | universal 单包 CI 生成，真机启动/Gatekeeper/Intel 切片待验 | PACKAGING.md:173-175 |
| 代码签名 | 未签名 | 部分 | 与 Electron 相同未签名（非倒退）；购证书待决定 | DECISIONS.md:118-122 |
| 应用图标 | LOGO 图标 | 已写未真机验 | ico/icns 接入 CI 编译，实际显示待真机 | PACKAGING.md:178-180 |
| OCR 随包 | Electron 多引擎 | 部分 | tesseract 随包 CI 冒烟 HELLO；真实歌谱、Mac gif、繁日韩包缺口见导入行 | OCR_PACKAGING.md:216-233 |
| 分发渠道 | GitHub+pluwen 第9分享+TG | 部分 | Qt 只定 GitHub Releases；pluwen/TG 路线未定（0.1.0 包已应用户要求发 TG 一次） | DECISIONS.md:40-44 |

## 文档

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 使用说明五语 | 应用内说明 | 部分 | 五语章节齐，zh-TW/en/ja/ko 机器翻译未经母语校对；部分内容已过时（翻译语言数） | DECISIONS.md:23；USER_GUIDE.md:87 |
| README/CHANGELOG | 只写当前版+历史 | 完整 | 按模块记录，补丁流程已定 | README.md；ARCHITECTURE.md 补丁节 |

## 真机

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| ProPresenter 21.4.2 导入 | Electron 版已实机使用 | 已写未真机验 | 样件 15 份本机回验，教会电脑未验 | VERIFY_PACKAGE.md；RELEASE_CHECKLIST.md:58-69 |
| Win/Mac 真机安装渲染 | Electron 版已实机使用 | 已写未真机验 | 仅 CI+offscreen 截图 | RELEASE_CHECKLIST.md:44-49,70-71 |

## 补充核查（界面入口与行为差异）

| 功能 | Electron 1.8.1 | Qt 0.1.0 状态 | 差异与缺口 | 依据 |
|---|---|---|---|---|
| 文件导入读校对六开关 | 按当前六开关清理 | 部分 | app 导入传默认选项，不读校对页开关，改开关对文件导入不生效 | app/mainwindow_import.cpp importFile() |
| 清理并分页直达清理强度 | 经三入口整理 | 部分 | runPipeline 只用 cleanText 子集，不经六开关与三入口 | app/mainwindow_import.cpp:172-197 |
| 乱码清单明细 | 列原行/删掉内容/结果 | 部分 | Qt 只报删除处数，不列明细 | app/mainwindow_proof.cpp:67-73 |
| 分页方式选项 | pageBy/mode/labelAsTag 按段落/标签成页 | 缺失 | 只有字数/行数/歌名页三控件 | app/mainwindow_split.cpp |
| 描边/阴影/渐变/字距/段距/边距/大小写设置 | 全套设置项 | 缺失 | core 字段靠主题带入，界面无入口；charSpacing 成员未使用 | core/export_options.hpp:95-115；app 无入口 |
| 歌名页单独字体/字号/颜色 | titleFont/titlePt/titleColor 等 | 缺失 | core 预留 TitleStyleOverride，界面无入口，全跟随全歌 | core/export_options.hpp:55-70 |
| 选主题后字体页设置生效 | 个体改动优先 | 部分 | 导出时 applyTheme 覆盖字体页字体/颜色/粗斜/对齐/行距（字号除外） | app/mainwindow_import.cpp exportProTo |
| 逐字格式界面完整度 | 颜色/粗/斜/倍率/字体 | 部分 | core 五字段贯通导出，界面只有颜色+粗体；逐字格式不入歌库 JSON | app/mainwindow_para.cpp:42-70 |
| 逐页指定主题 | 逐页/歌名页分别指派、随歌保存 | 缺失 | Qt 全歌单主题，歌库 themes 字段只保留互通不写指派 | app/mainwindow_style.cpp:16-44 |
| 主题形状几何 | gen-circle/diamond/bottom-bar 等形状 | 部分 | 34 主题只存文字参数，形状几何无实现，靠装饰五选一近似 | core/theme.hpp:7-50 |
| 形状/逐行显示/段落名颜色快捷键/下一句 | shape/reveal/labelColors/labelHotKeys/下一句 | 缺失 | 仅 settings 字段保留，无渲染无界面 | core/settings.hpp:75-105 |
| 样式模板描边阴影保存 | 模板含 stroke/shadow | 部分 | 保存不写描边、shadow 恒 null，应用不恢复 | app/mainwindow_style.cpp；mainwindow_settings.cpp:68-70 |
| 设置预设界面 | 预设保存/应用/新歌预设/沿用 | 缺失 | core 预设已写，界面无入口；app 只持久化约 12 个键 | core/settings.hpp:147-195；app/mainwindow_settings.cpp:21-53 |
| 所见即所得渲染 | 画布预览主题/装饰/背景 | 完整 | 0.2.0 PreviewCanvas 按导出几何画主题色/字体/描边/阴影/渐变/装饰/背景图/逐字拼音/译文紧贴；主题形状几何仍见上行部分 | app/mainwindow_preview.cpp:17-95 |
| .pro 转场/背景媒体/滚动设置 | 歌名页转场、媒体、滚动文本 | 部分 | core 已写，界面无入口，实际导出恒无转场无媒体不滚动 | core/export_options.hpp:15,36-44,72-131；app exportProTo |
| .pro 分组快捷键/CCLI/timeline | A/C/S/D 快捷键等 | 部分 | 0.1.2 已补分组颜色+快捷键（主歌A/主歌二S/主歌三D/副歌C/桥段B/预副歌P/结尾O）；CCLI/timeline/arrangement 仍无 | core/pro_export.cpp 分组节 |
| 保存捕获主题/歌名页样式 | themes/titlePage/titleStyles 随歌保存 | 部分 | Qt 保存只写歌名/歌手/歌词，不捕获三项（导入的能保留） | app/mainwindow_library.cpp:53-95 |
| 删分类保护/歌曲归类入口 | 子树有歌拒绝删、归类 | 部分 | Qt 直接删并剥离分类 id，与 Electron 相反；归类无界面入口 | app/mainwindow_library.cpp:99-111 |
| 文件夹导出格式选择 | txt/pro/pptx 可选 | 部分 | core 支持三格式，界面写死 txt | app/mainwindow_library.cpp:273-296 |
| LRCLIB/Musixmatch/中央库来源 | 多来源候选入共识 | 完整 | 0.3.0 LRCLIB 直连+备用兜底、Musixmatch 有密钥查、中央库注入基址查，全部入共识池 | SEARCH_ALIGN.md:81-84,115-117 |
| 共识增量/译文对跨语言比对 | 增量到达、跨语言比对 | 部分 | 聚类已对齐，增量/分帧/译文对/中央库纳入未搬 | SEARCH_ALIGN.md:76-117 |
| OCR 语言包数量 | 29 个语言包+Paddle+云端 | 部分 | 随包 chi_sim+eng + 12 包可选下载清单（繁/日/韩/西文等）；非 29 包随包、无 Paddle/云端 | OCR_PACKAGING.md:151-169 |
| 扫描 PDF 自动转 OCR | 扫描版走 OCR | 部分 | 0.3.0 自动串联（pdftoppm 渲染+逐页 OCR）；无 pdftoppm/引擎时如实报错；加密不转 | core/import.hpp:18-27,212-240 |
| 反馈列表/回执/待提交 | 我的反馈/回执缓存 | 完整 | 0.3.0 本地回执（待提交）+Issues 状态刷新列表、双击打开 | core/services.hpp:95-142 |
| 更新自动下载选线 | GitHub→pluwen→备用自动选 | 部分 | 0.3.0 GitHub 自动下载+sha256 校验、备用下载模板注入点默认空；无 pluwen 线路 | app/mainwindow_services.cpp:54-152 |

## 主要缺口清单（按影响排序）

1. ~~搜索候选正文抓取未接~~ 0.3.0 已接（抓正文+多来源入共识，真实站点/接口未验）。
2. ~~设置/歌库/模板自动落盘不完整~~ 0.2.0 已补（防抖+关窗）。
3. ~~GitHub 同步无入口~~ 0.3.0 已接；中央共享歌库生产端点默认空待定案。
4. ~~菜单空项~~ 0.2.0 已补齐。
5. 预览背景视频与演示窗缺失（背景图 0.2.0 已补）。
6. ~~AI 翻译多提供方缺失~~ 0.3.0 九家已接（真实接口未联调）。
7. OCR 随包简体+英文，繁/日/韩等可选下载；无 Paddle/云端，Mac gif 转码识别。
8. 导入 .pro/主题、复制分页、probundle、语义错字建议缺失（.pro6 为用户决定砍掉）。
9. 更新自动下载+校验已接，无 pluwen 线路、备用默认空；反馈回执/列表已接，无 D1/TG。
10. 全线真机未验：Win/Mac 安装渲染、ProPresenter 导入、PowerPoint/WPS、OCR 真谱、搜索/翻译真接口。
11. 液态玻璃/渐变渲染为近似；四语使用说明机器翻译未校对且个别内容过时。

## 遗漏审计补录（2026-12-16，0.1.2 收尾轻量实读）

对照 Electron 全部界面元素/菜单/设置/快捷键/右键/拖放/剪贴板/文件关联/托盘/多窗口/无障碍/高 DPI/离线行为补核，COMPARISON 原表未收录项：

| 功能 | 状态 | 说明 |
|---|---|---|
| 拖放文件导入 | 完整 | 0.2.0 dragEnter/drop 导入文本/字幕/图片/PDF/歌库 json，ui020 测试 |
| 业务右键菜单 | 部分 | 文本框有系统右键；页列表/歌库/段落无业务右键菜单 |
| 文件关联/双击打开 | 完整 | 0.3.0 命令行参数+Mac QFileOpenEvent 打开；NSIS 注册 ProgId/OpenWithProgids、Mac Info.plist 文档类型；真机安装未验 |
| 最近文件 | 完整 | 0.2.0 文件菜单最近文件（10 条，导入/导出记录，持久化，可清除） |
| 编辑器查找/替换 | 完整 | 0.2.0 编辑菜单查找/替换对话框（Ctrl+F/Ctrl+H，全部替换计数） |
| 窗口状态记忆 | 完整 | 0.2.0 geometry/state+显式宽高/最大化存取，ui020 测试 |
| 高 DPI 缩放 | 部分 | Qt 自动缩放，Win/Mac 真机未验，图标小尺寸已修 |
| 无障碍 | 部分 | 控件有文本标签；无 accessibleName/键盘全流程核对 |
| 离线行为 | 部分 | 本地导入/分页/导出/歌库离线可用；搜索/翻译/更新需网络，降级文案有 |
| 崩溃恢复/草稿自动保存 | 完整 | 0.3.0 输入防抖落 draft.json，启动无文件参数时恢复并提示 |
| 打印 | 完整 | 0.3.0 文件菜单打印歌词（QPrintDialog）+打印到 PDF 验证 |
| 系统托盘/多窗口 | 待核 | Electron 与 Qt 均未见实现证据，不计缺口，界面对齐时确认 |

界面布局与 Electron 不一致（预览形态/控件位置）另见 UI_ALIGN_PLAN.md，0.2.0 主线逐模块截图对照。
