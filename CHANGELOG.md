# CHANGELOG

## 0.1.0-dev（2026-12-16，未发版）
- [repo] 建 GitHub 仓库 propresenter-lyric-tool-native（公开）并首次推送
  Qt 工程、跑 Win/Mac CI 首跑（2026-12-16 用户批准）：推送前全仓查
  密钥/隐私（无 token/密码/邮箱；UUID 仅 ProPresenter 转场 render_id；
  本地路径脱敏；.qt/.sysroot/build*/dist/hidden_files/渲染中间物不入仓，
  .gitignore 补全）；README 改为只写当前版本功能+下载入口+主题截图
  （docs/screenshots/）。CI 首跑修绿（run 49745087254）：Win/Mac
  构建+ctest 18/18+cpack 全 success，artifact Win 43.2MB（NSIS+便携）、
  Mac universal 28.5MB（.app zip）；修复链见 RELEASE_CHECKLIST.md。
- [clean/library-ops] 发版前基线+性能/fuzz（2026-12-16）：独立构建目录
  全量 ctest 18/18；千首级歌库（1200 首）载入 14.2ms、搜索约 6ms/次，
  大文本 12000 行清理约 1.1s、分页 6.7ms，梯度线性；fuzz 7 批 115 例
  （导入/字幕/PDF/歌库 JSON/设置/清理分页/搜索简繁）全过。修复两处
  瓶颈：looksLikeSubtitles O(n²) 致 10 万换行导入挂死（空白落点缓存+
  startsWithAt，回归用例 4 条进 test_clean_align）；searchSongs 分类
  命中集预计算（1200 首 40.8→6.9ms/次，命中不变）。清理线性高常数
  （约 90–115µs/行）记录未优化，需重构逐行管线再议。
- [docs] 使用说明与发版清单（2026-12-16）：USER_GUIDE.md（9 模块+菜单
  逐项短句、zh-CN 全文、其余四语骨架+核心段落，未真机验处标注）；
  RELEASE_CHECKLIST.md（建仓/CI/打包/样件真机/OCR/图标/版本/未签名
  逐项标状态与待决定项）。
- [tools] 耦合 P1 收尾（2026-12-16）：C7 生成链全部入仓可重跑
  （tools/gen_wm_st_pairs.py 新写、i18n 生成器迁 tools/gen/，全链重跑
  数据字节不变）；C3 页面类拆分评估结论现在不拆（37/62 成员跨文件，
  前置与顺序写 ARCHITECTURE §8）；P2 五项逐项记录取舍。
- 补丁 C：mainwindow 按 9 模块分文件拆分（2026-12-16）：
  [app] 依据 ARCHITECTURE §8-C3 与用户 2026-12-16 补丁 C 范围。
  取舍：不拆页面类——跨页共享状态/控件互写遍布（预览读导入页
  拼音开关、歌库载入写导入页输入框、样式/段落改后刷预览、
  retranslateUi 按 objectName 全窗绑定、设置持久化碰多页控件），
  拆页面类须先抽共享状态结构+回调接口，connection 唯一防线下
  风险过高；按任务优先序退回低风险方案：同一 MainWindow 类
  按 9 模块分 .cpp 实现文件 + 内部头，行为不变，后续再视情况
  拆页面类。拆分前后：mainwindow.hpp 208→232L（公开接口逐行
  不变，private 状态按模块分组注释+9 个 buildXxxPage 声明，
  成员集合不变）；mainwindow.cpp 1913L 单文件 → 外壳
  mainwindow.cpp 176L（导航/页栈/菜单/状态栏/界面主题）+
  import 271/proof 91/split 44/font 84/para 188/style 168/
  translate 81/preview 205/library 370/i18n 267/settings 135
  共 12 个 .cpp + mainwindow_internal.hpp 36L（模块地图+
  mwdetail::writeFileBytes 写盘 helper，原 4 处 open/write
  重复块统一，cannotWrite/writeFailed 两 key 口径不变）。
  机械切片脚本 hidden_files/patchC/split.py：原文每行只进
  一个文件，丢弃行仅 for/if/continue 脚手架与不可达的
  「（待实现）」死分支（i=1..8 全有分支）；页构建顺序、
  preview_ 创建时机、objectName、信号连接、字体页建页末尾
  setFontFamily 均与拆分前一致；各模块文件只 include 本模块
  core 头（font/para/translate/settings 零 core 头，靠
  mainwindow.hpp 既有 include）。app/CMakeLists.txt 源文件
  列表更新，静态库名 mainwindow 不变。
  验证：独立构建目录 build-patchC 全目标相关件构建通过；
  ctest -L 'connection|ui-theme|i18n|translate' 5/5
  （connection/translate/services/ui_align/i18n_dynamic，
  断言口径未改）；offscreen 截图与补丁 B 基线比对：五语
  lang_shots 5 张+主题 preview 5 张逐字节一致，主题 5 张
  裁掉状态栏后主体像素一致（差异仅状态栏临时目录路径文字）。
  未验：Win/Mac 真机构建渲染、ProPresenter/PowerPoint/WPS
  真机（本次纯结构拆分，导出字节路径未动）；未跑全量 ctest
  （按补丁流程只跑相关标签，全量基线 18/18 未重跑）。
- 补丁 B：歌名页逐字格式+逐字倍率纵向防护（2026-12-16）：
  [model/paginate/export] 依据用户 2026-12-16 补丁 B 范围与歌名页
  样式同步铁律（字体/颜色/渐变/描边/阴影/滚动与歌词页同步、逐字
  颜色让位于渐变）：Song 加 titleCharFormats/artistCharFormats
  （与 title/artist 码点平行、默认空=无格式向后兼容），paginate
  透传歌名页 Page.charFormats（原注释「歌名页恒空」已改），
  char_format 加 applyTitleCharFormat/clearTitleCharFormats
  （与歌词行共用区间合并口径）；.pro RTF 多段（渐变时逐字颜色
  不进 RTF、字号/字体/粗斜照常）、.pptx 歌名/歌手多 run
  （addRuns 共用，pptx 无渐变字段逐字颜色照常）、预览富文本逐
  run 显示（颜色/粗斜/字体/倍率，无格式保持纯文本）贯通。界面
  入口：段落页逐字行加「歌名逐字格式/歌手逐字格式」按钮（共用
  起止字/颜色、五语文案 qt.applyTitle/ArtistCharFormat），
  applyTitleCharFormatUi 重分页刷新；重新清理分页时歌名/歌手
  未改保留格式、改名失效不错位。
  [paginate/decoration/export] 逐字 sizeScale 过大纵向重叠防护：
  fitBlock 加 maxCharScale 参数（maxCharSizeScale 取本页最大
  倍率），中文框高按 zh*1.16*最大倍率重算（BlockMetrics.
  zhBoxHeight），整块超限自动缩整页字号（拼音/英文等比）并
  预留装饰上下间距+安全边距；.pro/.pptx/预览同一 fitBlock
  几何（pptx 另含 1.58 行高余量与歌名/歌手各自倍率框高），
  拼音/中文/英文层不重叠、不出画布、装饰包住。倍率<=1 几何
  逐值不变（无格式 title_style_sample.pro/sample.proTheme 与
  补丁 A 逐字节一致、sample.pptx 仅 docProps 时间戳差）；>1
  框高变大（如既有 1.25 倍用例 pptx cy 1264158->1580198，
  断言已按新口径更新）。
  验证：ctest -L 'char-format|decoration|export-pro|export-pptx|
  title-style|theme|connection' 13/13（build-patchB 独立构建
  目录，含新增歌名/歌手透传与 3x 断言：字号已缩、层框不重叠、
  在画布内、装饰包住）；verify_pro.py 对 charfmt/歌名/3x/渐变
  及 samples 01/03/06 全 OK；verify_pptx.py 歌名版三重验证全
  过，3x/charfmt 版仅 pdftotext 缺带调音节一项（mǎn/wàng 类
  既有抽取口径问题，渲染图目检层间不重叠、装饰包住）。
  未验：Win/Mac 真机构建渲染、ProPresenter/PowerPoint/WPS
  真机导入（字节/渲染验证≠真机渲染）；歌名/歌手逐字格式不入
  歌库 JSON 持久化（同歌词行逐字格式现状，lyrics 纯文本互通
  不变）；界面入口只设颜色/粗体（同现有逐字入口），字号倍率/
  字体/斜体经 core 模型设置。未跑全量 ctest（按补丁流程）。
- 补丁 A：解耦+基准收敛+数据 version+祢守卫（2026-12-16）：
  [theme/options] 依据 ARCHITECTURE §8-C1：新建 export_options.hpp 承载
  ProOptions/PptxOptions 及依赖类型（TextGradient/TitleStyleOverride/
  MediaRef/TransitionKind/TextScrollerSettings 等），pro_export.hpp/
  pptx_export.hpp 改 include 它、原公开 API 兼容（现有 include 方不改）；
  theme.hpp 改 include export_options.hpp（选此而非前向声明，因
  ThemeStyle.gradient 需 TextGradient 完整类型），不再拖入导出头；
  settings.hpp 改 include json.hpp+theme.hpp（实际只需 JsonValue/IdGen
  与 ThemeStyle），不再传递拖入导出头。app/mainwindow 未动、编译通过。
  [search/library_ops] 依据 §8-C2：search.cpp 删内嵌旧 WM_ST_PAIRS 表与
  匿名 toSimplified/toSimplifiedCps，改调 library_ops::toSimplified
  （短语+OpenCC 统一口径）；maybeToSimplified 差异>=2 逻辑保留——统一
  口径后请/诞等旧表缺字与头发/出发短语歧义计入差异，判定更准，
  既有断言无一需改、新加行键断言求证。search_tests 通过。
  [简繁] 用户 2026-12-16 决定（覆盖此前保留 Electron 口径）：祢繁简
  一致、不转禰。library_ops::convert 加祢守卫（掩码私用区码点、两层
  转换碰不到、后还原，邻字照常转），转繁/转简祢不变，搜索变体不产生
  禰变体；与 Electron（OpenCC 祢->禰）为有意差异。library_ops_tests
  168 checks（含祢/变体断言，原祢->禰两断言按新决定改）。
  [json/library] 依据 §8-C4：最小 JSON（JsonValue/parseJson/
  stringifyJson/IdGen/formatJsNumber）独立成 json.hpp/json.cpp，
  library/settings/services 改 include 它（services 另保留 library.hpp
  因 mergeSharedLibrary 用 Library 类型）；命名空间/名字不变、API 兼容；
  core/CMakeLists.txt 加 src/json.cpp。
  [layout] 依据 §8-C6：新建 layout_const.hpp 单一来源
  kCanvasBaseW/H=1280/720、kBaseZhSizeAt720=84，decoration/pro/pptx/
  paginate 公式与 options 默认值改引用，数值不变；固定 uuid 探针
  新旧库导出 .pro/.pptx 逐字节一致，verify_pro.py --expect-full 与
  samples 01-07 回验通过，verify_pptx.py 仅 pdftotext 缺 wàng 一项
  （改前旧二进制同样失败，属抽取口径既有问题，非本次引入）。
  [settings/library] 依据 §4 待补项：设置 snapshot/预设/样式模板加
  Qt 前缀键 tqQtVersion=1（kQtVersionKey/kQtDataVersion，不进 Electron
  67 字段白名单；snapshot=67 字段+tqQtVersion+extra），旧无 version
  视为 v1 读入，未来版 >1 拒绝（applySnapshot 返回 -1 不改动、
  Settings::parse 返回 nullopt+「比本工具新」、预设/模板逐项跳过未来
  条目）；歌库 version:2 不变，无 version 改宽容视为 v1 读入（导出恒
  写 2，Electron 严格拒绝为有意放宽差异）、v1 迁移与 >2 拒绝已有+
  补无 version 测试。settings_tests 347 checks、library_tests 通过。
  验证：ctest -L '^(theme|settings|library|library-ops|search|
  decoration|export-pro|export-pptx|connection)$' 13/13（build-patchA
  独立构建目录）；未跑全量 ctest（按补丁流程发版前跑）。未验：
  Win/Mac 真机构建渲染、ProPresenter/PowerPoint/WPS 真机导入、
  搜索/翻译真实接口、Electron 读 tqQtVersion 的实际忽略行为
  （按未知键忽略口径推定，未实测 Electron）。
- 逐字格式贯通+简繁 OpenCC+i18n 全量绑定+架构机制（2026-12-16）：
  [export] 逐字/逐句/逐段格式贯通 .pro RTF 多段（扩展色表按段真实色、
  渐变双处写不被覆盖、逐字颜色让位于渐变）与 .pptx 多 run，回验全过；
  [library] 简繁补短语层 717 条+OpenCC 台湾口径全量词表（与 Electron
  实跑 171/171 一致，里→裏/祢→禰照 Electron 口径）；[app] 9 模块+菜单
  i18n 全量绑定五语实时刷新、视觉打磨截图核对；[架构] ARCHITECTURE.md
  模块图/接口契约/数据版本/补丁流程，测试套件加模块 LABELS（补丁只跑
  相关套件+connection），耦合清单 11 项（P0 theme 反向 include、
  search 内嵌旧简繁双口径）。四导出批量矩阵：34 主题抽样 9×歌名页两档
  ×拼音带调两档=36 组合，pro/pptx/proTheme 回验 108/108、txt 36/36。
  ctest 18/18。
- app i18n 全量绑定+视觉打磨（2026-12-16）：9 模块+菜单+全部控件文案
  随五语（zh-CN/zh-TW/en/ja/ko）切换实时刷新（objectName 绑定表+
  app/i18n_bind 补充 117 条 qt.* 五语，core 1420 条不变）；状态/提示/
  错误经 translateDynamic（336 条）+key 模板重译不残留上一语言，
  过审叫法不变；胶囊圆角/边距间距/预览幻灯底/树与焦点样式打磨，
  长语言导航缩字号不溢出；connection 测试加五语切换逐控件断言+
  五语/5 主题（导入+分页预览页）offscreen 截图。Win/Mac 真机渲染未验。
- 简繁转换补 OpenCC 短语层（2026-12-16）：移植 Electron 全流水线——
  WM_S2T_PHRASES 短语表 717 条（最长优先）+ WM_ST_PAIRS 单字兜底
  （裸「干」守卫）与 OpenCC cn<->tw 两段词表（STCharacters/STPhrases/
  TWVariants、TWVariantsRev/TWVariantsRevPhrases/TSCharacters/
  TSPhrases）按 wmMergeConvert 合并补齐，请/诞等缺字可转、头发/出发、
  干杯/干净等短语歧义与 Electron 一致；数据 tools/gen_s2t_table.py
  提取至 core/src/opencc_data.inc（含来源/许可标注：OpenCC 词表
  Apache-2.0、opencc-js MIT）。搜索变体与转简/转繁按钮同源。
  library_ops_tests 160 checks、Electron 真值对照 171/171、ctest 17/17。
- i18n 收尾+9模块对齐+设置/歌库/模板逐字（2026-12-16）：动态模板机制
  （FIXB2 运行时 305+TRILANG 31=336 条，模板匹配/变量替换/tail/tpl 调序/
  optional 段/channel 优先级，五语，11610 checks）；HTML 静态文本覆盖
  489/490、属性 104/104，文案表 938→1420 条，界面主题名五语进表
  （UI_ALIGN.md §6）；歌库界面全量（多级分类树/搜索含简繁变体评分/
  编辑载入删除/分类增删改/文件夹导出按分类层级+版权确认包装）；
  设置持久化 core（67 字段 snapshot/apply+预设+KV 原子写+密钥拒绝落盘，
  317 checks）+app QSettings+本地 JSON 往返；样式模板保存复用、逐段/
  逐句/逐字格式模型与界面入口；9 模块补控件（剪贴板/清空/搜索、转简繁、
  字体颜色粗斜对齐行距、目标语言、预览翻页缩放）逐个进 connection 测试。
  ctest 17/17。
- app 主题渲染+文案全量+样件疑点修正（2026-12-16）：mainwindow 接 5 主题
  QSS 渲染（渐变/液态玻璃 chrome 半透明近似/胶囊按钮配套，offscreen 逐主题
  截图留档 build-qt/tests/theme_shots/，对比度与导航不溢出断言）；OCR 随包
  路径 makeTesseractEngine(appDir)+降级文案、搜索 restricted 界面提示、翻译/
  搜索 transport 可配置注入点（生产默认不变）；五语文案全量补入 884 条
  （UI_STRINGS 845+菜单 39，Node 实读提取，键齐全断言）；样件 5 疑点修正
  （装饰纵向对称/双直线严格统一/整页统一字号/proTheme 内部名逐份唯一/
  pptx 拼音间距）并重生成 15 样件回验；应用图标 ico/icns+尺寸集接入打包。
  ctest 14/14。
- 对齐与打包预备（2026-12-16）：界面 5 主题色值与 Electron CSS 逐值对齐
  （UI_ALIGN.md，五语补齐核心文案、缺失全名单标注）；四引擎搜索 HTML 解析
  与共识高亮推荐对齐 Electron（SEARCH_ALIGN.md，13 样本）；OCR 随包目录/
  路径解析/降级文案+PDF 5 样本交叉验证修多字体串表（OCR_PACKAGING.md）；
  Win NSIS/便携+Mac .app/zip CPack 白名单与 CI 细化（PACKAGING.md）；
  真机样件 15 份攒批（samples/验证清单.md）；歌名页样式全同步（渐变双处/
  描边等比/阴影/滚动/转场，两档只差几何）。ctest 14/14。
- 剩余功能面（2026-12-16）：导入（文本/字幕/图片 OCR 接口+降级/PDF 内置提取，
  歌谱只取歌词）、全网搜索 core（直连优先备用线路兜底、401 不回退、停止/暂停/
  继续、受限提示、比对推荐只推荐不覆盖，离线假服务端测试）、界面五语
  （zh-CN/zh-TW/en/ja/ko）+5 界面主题（液态玻璃仅 chrome、胶囊/按钮配套）、
  更新检查/反馈/共享歌库同步骨架（冲突保留双方、删除不同步）。
- 装饰总则：所有主题/元素按整首最长行统一基准（双直线随最长行），防溢出
  外扩包住、到边距自动缩字号（100/160 两档+极端长行测试）；歌名页可选
  跟随/不跟随最长行规则（默认一致，歌名页保留，防溢出与展开以适应文本
  两档恒生效）。ctest 12/12。
- 其余模块接 core（2026-12-16）：字体（系统枚举+Windows/WPS 清单推荐+字号贯通）、
  段落（增删改/顺序/对齐行距逐段格式贯通导出）、样式（34 主题实抽移植、主题应用
  预览与 .pro/.pptx、.proTheme 各页分别文件+schema 回验）、翻译·拼音（逐字必须/
  带调可选、翻译网络层直连优先备用线路兜底 401 不回退、无密钥优雅降级）、
  分页预览（页列表/放大/整块入画布校验）、拼音表补繁体（6770→15440 字）。
- 装饰随字号缩放（2026-12-16 用户要求）：四角「」/横线/竖线/边框的臂长、线宽、
  与文本块间距按字号等比（共享几何 decoration.hpp，预览/.pro/.pptx 同一几何），
  两档字号比例测试 decoration_tests。ctest 9/9。
- Phase 0 启动：PREPARATION.md 预备核对、CMake 工程骨架（core/app/tests）、CI 配置（未推送）。
- core 第一批：歌词模型、文本清理、分页引擎（24 字/整块入画布）、H7 txt 导出、
  逐字带音调拼音、RTF 生成、.pro 导出起步（21.4.2 schema 子集）。

## 2026-12-16（本阶段）
- Qt 6.8.3 本机装通，app 编译+offscreen 冒烟通过。
- 前后端连接层 MainWindow + 集成测试 connection_tests 全链路通过
  （输入→清理/分页/拼音→预览→导出 txt/.pro，错误回传）。
- 日志轮转骨架（1000 条）、菜单补齐编辑、.gitignore。
- 核对文档：ELECTRON_RULES.md（清理规则/歌库字段/设置键实读）、
  PRO_EXPORT_GAPS.md（转场/媒体/装饰/英文拼音字段核对）。

## 2026-12-16（Phase 1 对齐 + .pro 补齐 + .pptx）
- 清理/校对规则按 ELECTRON_RULES 逐条移植：六开关、三入口
  （智能清理/智能整理结构/谱面过滤＋分组）、字幕解析（SRT/VTT/LRC/ASS）、
  段落标记三套口径、重复行不删；对齐测试 213 项。
- 歌库 JSON 读写与 Electron 互通（themes/titlePage/titleStyles 包装层、
  分类树、导入合并、去重哈希参数实读源核实）；测试 247 项。
- .pro 补齐：歌名页转场预设、媒体引用 action、装饰元素随文本块、
  英文译文行紧贴、拼音布局对对照版；verify_pro --expect-full 通过。
- .pptx 真实 OOXML 导出（stored zip、逐字拼音/英文、备注段落名、
  手机行高 1.58 余量）；三重验证（zip/XML、LibreOffice 转 PDF 渲染、
  python-pptx 读回）全过。
- 界面：文件对话框导入/导出（txt/pro/pptx）、校对页六开关+三入口、
  歌库页保存/导出/导入 JSON；connection 集成测试扩至全链路。

## 2026-12-16（逐字/逐句/逐段格式贯通导出）
- Page.charFormats 平行透传（paginate trim 切片）；.pro RTF 多段
  （逐字颜色/粗斜/字号/字体、扩展色表按段真实色+背景透明、\cb3
  分隔空格、original_font 分段 range），渐变双处写不被逐字颜色
  覆盖（颜色让位于渐变，余逐字生效）；逐句折叠元素级、逐段
  zhSizeScale 贯通；.pptx 多 run（几何/行高余量不变）。
  char_format_export_tests 新增，ctest 18/18（基线 17 不回归）；verify_pro/verify_pptx +
  python-pptx 逐 run 回验过。未验证：ProPresenter/PowerPoint
  真机渲染、逐字大倍率纵向重叠（见 NOTES 本小节）。
