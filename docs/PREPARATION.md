# Qt 版前期预备核对（2026-12-16）

用户要求：预备工作精准做好再写功能代码；预算本周免费额度 50%（总用量约 60% 停）。
核对方法：读现有 Electron 代码（files/desktop-lyric-tool/app/index.html）、
《Pro-Pages-tool-功能架构细节全览-1.8.1.txt》、Qt 分阶段计划、MEMORY/AGENTS/GOAL、
21.4.2 真实样件逐字段 dump。不凭记忆；未核实项明确标注。

## 1. 对齐基线核对（1.8.1）

| 项 | 基线事实（核对来源） | Qt 对应位置 | 验收方法 |
|---|---|---|---|
| 9 模块 | index.html 实测 id：modImport/modProof/modSplit/modFont/modPara/modStyle/modExtra（翻译·拼音）/modPreview/modLibrary | app 主窗口胶囊导航（Phase 3）；core 先行 | 逐模块走通一首歌 |
| 主题样式 | 文档写 34 个（24+10）；2026-11-09 实测 35 张 .proTheme 待核对（全览文档 3.6 节明示未核实） | core 主题引擎（Phase 3）；本阶段不做 | 开工 Phase 3 前数清现有 .proTheme 文件再定数 |
| 界面主题 | 5 个：theme-vibrant/ice-blue/warm-paper/violet/glass.css 实测存在 | app 主题切换（Phase 3） | 5 主题截图比对 |
| 五语界面 | 计划与全览文档确认五语；具体语种表 Phase 3 从 i18n 表读 | Qt Linguist .ts | 五语切换无缺字 |
| 导出 | .txt/.pro/.pptx + .proTheme 各页分别下载不要 zip；.pro6 砍掉 | core 导出器；本阶段 txt+.pro 起步 | H7 用例 + schema 回验 + 真机导入 |
| 1.8.1 四新增 | 搜索浏览器头/分页预览三修/搜索停止暂停继续/受限提示（计划 1.2 节） | Phase 3/4 | 逐项打勾 |

## 2. 铁律清单（来源 → 落实）

| 铁律 | 来源 | 代码/测试落实 |
|---|---|---|
| 拼音逐字一一对应、居中汉字正上方；带音调可选须有开关（2026-12-16 更正，默认带调），带调时祢 nǐ、一/不变调 | MEMORY 2026-12-15 | core/pinyin：逐字表+override+变调规则；单测覆盖祢/一宿/一切/乐歌 |
| 多语/拼音与原文紧贴、整块完整入画布、放不下自动缩/重分页 | MEMORY 2026-12-15 | core/paginate 整块高度计算；单测断言块高≤画布可用高 |
| scale_behavior=1（展开以适应文本），含原文调字号时 | MEMORY/GOAL 2026-12-15 | pro 导出所有文本元素写 1；回验断言 |
| RTF 三坑：扩展色表按元素真实文字色/描边色、背景透明；\cb3 后分隔空格；fs=字号×2、strokewidth=描边×20、paperw=框宽×20 | AGENTS 2026-12-15 | core/rtf 唯一生成入口；单测断言三项 |
| 中文保留原字体/填充/渐变/描边色，描边宽按字号等比，阴影跟原文件 | MEMORY 2026-12-15 | 样式模型保存原值；导出不写死白描边 |
| 画布随输出屏幕，歌词字号按画布高比例（720→100） | MEMORY 2026-12-15 | pro 导出参数化 canvas W/H，字号=100*H/720 |
| H7 txt：每页段落名行无冒号、空白页不进导出、无段落名页不加 | MEMORY 2026-11-08 | core/txt_export；单测逐字节 |
| 网络直连优先、备用线路兜底、401 不回退 | MEMORY 项目网络总原则 | Phase 4 网络层；本阶段不做网络 |
| 界面过审叫法：中转→备用线路、VPN→网络工具 | MEMORY | app 文案审查清单 |
| 导出不考虑 7.16；.pro6 不做 | 用户 2026-12-16 / 2026-11-18 | 只按 21.4.2 schema；不写 7.16 兼容字段 |
| 字体只从 Windows/WPS 自带清单挑 | MEMORY/AGENTS | Phase 3 字体模块查清单文件 |
| 文档同步：改功能同步使用说明与菜单 | MEMORY 2026-10-31 | 每阶段交付含文档更新 |
| 日志不记歌词正文/搜索词，留 1000 条 | Qt 计划 3.3 | Phase 0 日志模块口径 |

## 3. 数据格式核对（从 Electron 代码实读）

- 设置键（localStorage 实测）：lyricAuth、lyricMxKey、PVBG_KEY/PVBG_VIDEO_KEY（预览背景）、
  WM_BLOCKED_SKIP_NEXT_KEY、TITLE_SLIDE_ON_KEY 等；Qt 版 QSettings 键名与语义照旧（计划 3.2）。
  完整键表 Phase 3 前逐个 grep 补齐，本阶段只记录已核实部分，不编造。
- 歌库 JSON：字段结构与 Electron 版一致互通（计划 3.2）；歌曲对象含 themes（trilnagCleanThemes
  清洗，index.html:24571 实测）。完整字段表 Phase 1 歌库开工前从代码逐字段读出并配互读测试。
- 主题样式数据结构：Phase 3 前从 index.html 主题定义区读出，不凭记忆重构。

## 4. .pro schema 字段核对（21.4.2 真实样件逐字段 dump，2026-12-16）

Presentation：1 application_info、2 uuid、3 name、4/5 时间戳、8 background、
10 selected_arrangement、12 cue_groups、13 cues、14 ccli、17 timeline。
Cue：1 uuid、2 name、10 actions、12 isEnabled。
Action：1 uuid、6 isEnabled、9 type（11=slide）、23 slide→2 presentation→1 base_slide。
Slide：1 elements、5 background_color、6 size（1 width/2 height double）、7 uuid。
ElementWrap：1 element、4 info（3=模板+文本）、9 text_scroller（2 scroll_rate/3 should_repeat/4 repeat_distance）。
GraphicsElement：1 uuid、2 name、3 bounds（1 origin{x,y}/2 size{w,h}）、5 opacity、
8 path（1 closed/2 points/3 shape）、9 fill、10 stroke（2 width/3 color）、11 shadow、
13 text、14 text_line_mask。
Text：3 attributes、4 shadow、5 rtf_data、6 vertical_alignment（1=MIDDLE）、
8 margins、9 is_superscript_standardized、11 transformDelimiter、12 chord_pro；
scale_behavior=7（graphicsData.proto:367 实测）；Color：1 red/2 green/3 blue/4 alpha（float）。
Attributes：1 font（1 name/2 size/9 family/10 face）、3 text_solid_fill、6 paragraph_style
（1 alignment 2=CENTER/5 line_height_multiple/8 line_spacing）、7 kerning、11 stroke_width、
12 stroke_color、13 custom_attributes（1 range/12 original_font；渐变另有 text_gradient_fill）。
Group：1 uuid、2 name、5 application_group_identifier、6 application_group_name；
CueGroup：1 group、2 cue_identifiers。
转场：PresentationSlide.transition（歌名页约 1 秒，歌词页无）；媒体：cue action 媒体引用
（只存 D:\...Media\Assets 路径引用，本体不在 .pro 内）。
本阶段 .pro 起步只写：application_info/uuid/name/background/cue_groups/cues
（歌名页+歌词页、分组、文本元素全字段如上）；转场/媒体/装饰元素 Phase 2 补，清单在此不漏。

## 5. 环境与工具链

- 本机：cmake 3.28.3、g++ 13.3；Qt/protoc 待 apt 装（系统 apt replay 占用锁时重试）。
- 决策：core 纯 C++17 零 Qt 依赖，本机可编译单测；app Qt6 Widgets，装不上 Qt 时
  代码写好待 CI（GitHub Actions Win MSVC + Mac 双 runner）验证，如实报告未验证。
- .pro 生成：手写最小 protobuf wire 子集（字段号来自上表实测），不用 protoc 生成
  151 个 proto（移植量大、Phase 2 再评估官方库）；回验用恢复 schema 的 Python 模块
  parse→serialize 逐字节一致 + 文本框在画布内断言。
- CI workflow 写好不推送（建仓/推送等用户确认）。

## 6. 本阶段范围与不做

做：工程骨架、core（模型/清理/分页/H7 txt/逐字拼音/RTF/.pro 起步）+ 单测 + CI 配置。
不做：界面功能、搜索/OCR/翻译、.pptx/.proTheme、歌库、网络；不动 Electron/网页/生产路由；
不发 TG、不推 GitHub。
