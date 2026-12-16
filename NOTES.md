# 细节问题记录

## 编码与转义
- core 全 UTF-8（std::string）；Win 路径/UI 转换只在 app/platform 层（QString::fromUtf8/toUtf8），
  MSVC 编译加 /utf-8，否则中文字符串字面量乱码。
- RTF：中文与音调字母 \uN? 转义（N 为 int16，>32767 减 65536）；\cb3 后必须有分隔空格。
- 拼音表生成：tools/gen_pinyin_table.py（GB2312 汉字集 + 敬拜常用字，pypinyin 首读音）；
  多音字靠 override（祢 nǐ/祂 tā/乐歌/一宿）与一/不变调规则，新增多音字先加单测再加表。

## Win/Mac 差异
- 字体：Win 走 DirectWrite、Mac 走 CoreText，QFontMetrics 即系统度量；选字体只从
  Windows/WPS 自带清单挑（~/workspace/your_files/Windows系统自带字体清单.md）。
- Mac 未签名：右键打开，报损坏多为隔离标记 xattr -cr；Win SmartScreen 首次要点更多信息→仍要运行。
- 路径分隔符与大小写敏感：Mac 文件系统默认不区分大小写但保留，代码不假设。

## .pro
- 手写 protobuf wire 子集，字段号逐项核对自 21.4.2 真实样件（PREPARATION.md 第 4 节）；
  回验 parse→serialize 逐字节一致只证明 schema 可解析，不证明 ProPresenter 真机渲染，
  真机导入须教会电脑验（攒批）。
- scale_behavior=1 展开以适应文本：框高起始值仍要给足（拼音 1.32 倍、英文 1.38 倍字号），
  否则展开前首帧可能裁下行部（p/g/y 教训 2026-12-15）。

## Qt 编译验证 2026-12-16

结论：通过。Qt 6.8.3（linux gcc_64，仅 qtbase+icu）装到工程内 `.qt/`，
app（Qt6 Widgets 骨架）实际 cmake 配置+编译成功，offscreen 无头冒烟
运行 5 秒无崩溃（被 timeout 杀掉，退出码 124，事件循环正常跑）。
core/app 代码零改动。ctest 1/1 通过。

环境：Ubuntu 24.04、cmake 3.28.3、g++ 13.3.0、Python 3.12.3；本机原无 Qt。

尝试记录：
1. pip aqtinstall（成功）：`python3 -m pip install --target .aqt-tools aqtinstall`
   得 aqtinstall 3.3.0（装到工程内，未动系统 Python）。
   - 首次用 arch 名 `gcc_64` 失败：`The packages ['qt_base'] were not found`；
     `aqt list-qt linux desktop --arch 6.8.3` 显示 6.8 起 arch 名为
     `linux_gcc_64`（装完目录仍是 `.qt/6.8.3/gcc_64/`）。
   - `PYTHONPATH=$PWD/.aqt-tools python3 -m aqt install-qt linux desktop 6.8.3 linux_gcc_64 --outputdir .qt --archives qtbase`
     约 27 秒装完（159MB）；但 qmake 起不来：缺 `libicui18n.so.73`，
     补装 `--archives icu` 后正常，`qmake -v` 显示 Qt 6.8.3。`.qt/` 共 197MB。
2. 首次 cmake 配置 app 被跳过：`Could NOT find OpenGL`（本机无 GL/EGL
   开发头文件与 libGL.so/libEGL.so 链接名），Qt6_FOUND 为假，
   只配了 core+tests。
3. apt download 解包补 OpenGL（未 apt install、未动系统目录）：
   `apt-get download libgl-dev libegl-dev libglvnd-dev libglx-dev libopengl-dev libegl1 libopengl0 libgl1`
   （noble，1.7.0-1build1，.deb 存 `.apt-debs/`），`dpkg-deb -x` 解到
   `.sysroot/`；libGLX.so.0/libGLdispatch.so.0 在 .sysroot 内软链到系统库。

成功命令（在 qt-native/ 下）：
```
cmake -S . -B build-qt -DCMAKE_PREFIX_PATH="$PWD/.qt/6.8.3/gcc_64;$PWD/.sysroot/usr" -DCMAKE_BUILD_TYPE=Release
cmake --build build-qt -j4
QT_QPA_PLATFORM=offscreen LD_LIBRARY_PATH=$PWD/.qt/6.8.3/gcc_64/lib:$PWD/.sysroot/usr/lib/x86_64-linux-gnu timeout 5 ./build-qt/app/ProPagesToolNative
ctest --test-dir build-qt --output-on-failure
```
- 配置输出 `Found OpenGL: .../.sysroot/usr/lib/x86_64-linux-gnu/libOpenGL.so`，
  无 Qt6-not-found 警告，app 子目录已纳入。
- 编译 100% 成功：lyriccore、lyriccore_tests、pro_sample、
  ProPagesToolNative（build-qt/app/，约 23KB）全部链接通过，无警告需修。
- 冒烟输出仅 locale 提示（C 切 C.UTF-8）与 offscreen 插件
  `This plugin does not support propagateSizeHints()`，无崩溃/报错；
  退出码 124 = timeout 到时杀掉，证明窗口已建、事件循环在跑。
  注意：不带 LD_LIBRARY_PATH 时 ldd 显示 libEGL.so.1 not found
  （系统无 EGL 运行时，靠 .sysroot 补）；Qt 库本身走 build rpath 可找到。
- ctest：lyriccore_tests Passed，100% tests passed。

遗留/注意：
- 本地新增目录 `.qt/`（197MB）、`.aqt-tools/`（27MB）、`.sysroot/`、
  `.apt-debs/`、`build-qt/`、`aqtinstall.log` 均为本机验证产物，
  不要提交/同步；工程目前无 .gitignore，入仓前须先加忽略规则。
- 这只证明 Linux gcc 下 Qt 6.8.3 能编能起；Win（MSVC /utf-8）/Mac
  构建与真机渲染仍待 CI 或对应机器验证，不能据此宣称跨平台已验。

## 前后端连接验证（2026-12-16）
- 连接层 app/mainwindow.{hpp,cpp}：界面只经 MainWindow 调 core
  （cleanText→parsePlainText→paginate→pinyinLine→预览；exportTxt/exportPro 落盘），
  错误经 lastError+状态栏+statusMessage 信号回传，pipelineFinished 信号报页数。
- 集成测试 tests/test_connection.cpp（Qt Test + offscreen，ctest connection_tests）：
  空输入错误链路、按钮点击经信号槽跑主链路（和弦行清理、4 页、逐字带调拼音进预览）、
  带调开关关/开、txt H7 内容、.pro 落盘含歌名与 \cb3 拼音、坏路径导出错误回传，全部通过。
- 坑：CMAKE_AUTOMOC 必须开（Q_OBJECT 信号槽），否则 vtable/信号未定义链接错误；
  全角括号【】在工具写入时曾被吞，代码里用 \u3010/\u3011 转义。
- 未验：Win/Mac 真机构建与渲染、ProPresenter 真机导入 .pro、文件对话框交互。

## Phase 1 数值取舍（2026-12-16）
- fitBlock 块高修正对照版 +10s 偏差：只含实际层间隙 +6s（拼音后 2s、
  中文后 4s），整块居中与对照版差 2s/行，待真机比对确认。
- 歌名页字号以对照版为准（单行 110s/多行 92s、拼音 36s、英文 48s），
  取代旧 120s；歌手行算第 2 行。
- .pptx 文本框高 = max(几何倍数,1.58)×字号，容纳手机 PowerPoint/WPS
  单倍行距；zip 用 stored 方法（体积大但合法），后续可加 deflate。
- lyricsHash 已实读 Electron 源核实（djb2 为 (h*33)^c 异或）。

## 本阶段（i18n/9模块/设置/歌库/模板逐字）
- 简繁转换已补齐 Electron 全流水线（2026-12-16 子任务 B）：短语层
  WM_S2T_PHRASES（717 条，Electron app/s2t-phrases.js，最长优先单遍、
  命中整段发出）+ WM_ST_PAIRS 单字兜底（739 对，转繁裸「干」守卫不转）
  与 OpenCC cn<->tw 台湾口径两段词表（转繁 STCharacters 3883+
  STPhrases 49047 后 TWVariants 39；转简 TWVariantsRev 35+
  TWVariantsRevPhrases 68 后 TSCharacters 4105+TSPhrases 276）按
  wmMergeConvert 合并：短语/单字层改过的位置优先，未改位置 OpenCC
  补齐（请→請、诞→誕）。数据由 tools/gen_s2t_table.py 从 Electron
  app/vendor/opencc-full.js（opencc-js full）+ s2t-phrases.js 提取到
  core/src/opencc_data.inc（约 1.09MB，勿手改）；OpenCC 词表数据
  Apache-2.0（BYVoid/OpenCC 经 nk2028 opencc-data）、opencc-js MIT，
  vendor 文件本身无许可头，归属标注在 .inc 头。搜索变体与转简/转繁
  按钮同走 toTraditional/toSimplified。Electron 口径原样保留两处：
  里→裏（非台湾变体裡，单字层优先）、祢→禰（OpenCC 补齐位）。
  验证：Node 实跑 Electron 同序流水线得 171 条真值，C++ harness
  171/171 一致（hidden_files/s2t-opencc/）；library_ops_tests 160
  checks、ctest 17/17。未验：Win/Mac 真机构建（.inc 已按 MSVC
  字面量上限分片）、search.cpp 共识键自有 toSimplified 未动（非本
  任务范围，与 Electron wmToSimp 口径差异仍在）。
- 歌库搜索对齐 ssSearchSongsUpgraded 评分（歌名100/歌手85/分类75/歌词50，
  变体序惩罚 vi*5、同分 updatedAt 降序）；文件夹导出对齐 ebLibFolderPlan
  （分类层级 relPath、同名 (2)(3)、ebSafeSegment）；版权确认用
  ssShareCopyright 文案包装，确认后才写文件。pro6 不做，文件夹格式传 pro6 按 txt。
- 逐字格式模型 Line.charFormats（码点平行 optional），逐句=整行同值；
  导出层多 run 贯通已接（见下「逐字/逐句/逐段格式贯通导出」小节）。
- 设置持久化：core settings（67 字段+预设+KV+样式模板，密钥键拒绝落盘）+
  app QSettings(settings.ini)+本地 JSON（library.json/templates.json）；
  键名照 Electron，Qt 新增 tqQt 前缀。

## app 控件 i18n 全量绑定 + 视觉打磨（2026-12-16，子任务 C）
- 此前 setUiLangCode 只存代码、控件全硬编码中文；现 retranslateUi() 按
  objectName 绑定表刷新 9 模块胶囊（module.*）、菜单六项+文件/视图/帮助
  动作（视图主题名 uiTheme.*）、全部按钮/开关/标签/占位文/数值前缀/
  对齐·装饰下拉/分类树头/34 样式主题名（tqTheme*/tq17ThemeGen*），
  切语言实时生效。core 表未覆盖的 Qt 独有文案补在 app/i18n_bind.*
  （qt.* 117 条五语，不改 core 1420 条计数）；查文案 core 优先、补充兜底。
- 状态/提示/错误按来源重译：key 模板（qt.* 状态模板）或 zh 原文经
  core translateDynamic（336 条，文件夹导出原句实测命中）翻译，
  未命中再按补充表 zh 模板匹配；切语言后状态栏/搜索提示/翻译状态/
  预览校验/字体提示/段落列表一并刷新，不残留上一语言。过审叫法不变
  （备用线路/网络工具，测试断言无「中转」）。
- 视觉：胶囊圆角 999px 在 Qt 不渲染（截图呈方角）改 18/16px；整窗与
  页面边距/间距、按钮最小高、输入/预览最小高；预览放大区幻灯纯色底、
  校验行弱化色；树控件/表头/复选指示/下拉/焦点边框补样式（此前树无
  样式）；长语言模块名按可用宽缩字号（下限 9pt，全文进 tooltip），
  导航不溢出。offscreen 截图：五语 lang_shots/、5 主题导入页+
  分页预览页 theme_shots/（connection 测试生成并断言文字放得进胶囊）。
- 未验：Win/Mac 真机渲染（字体度量/圆角/玻璃近似以真机截图为准）、
  文件对话框原生文案（标题/过滤已绑，系统按钮随系统语言）。

## 逐字/逐句/逐段格式贯通导出（2026-12-16）
- 数据通路：`Page.charFormats` 与 lines 平行（照 translations 先例），
  paginate 按 trim 后文本切片透传（首尾空白去掉后仍码点对齐）；
  手工构造 Page 缺项按无格式处理。歌名/歌手无逐字格式（模型无此字段）。
- .pro：逐字多段 RTF（makeRtfRuns）——色表前三项恒基准文字色/描边色/
  背景透明（\cf1/\strokec2/\cb3 口径不变），run 真实文字色去重追加
  \cf4…、扩展色表同序追加 alpha=1、背景项恒透明；字体表 \f1…去重；
  run 间只写变化控制字，\cb3 后分隔空格照旧，以字母结尾的 \b/\i
  后补分隔空格防英文首词被吃；fs=字号×2、strokewidth 随 run 字号
  等比（描边色全元素共用，CharFormat 无描边色字段）。
  original_font 按 run 分段 range（码点偏移）。
- 渐变共存：元素级+逐段级渐变双处写不被逐字格式覆盖——有渐变时
  逐字颜色让位于渐变（照对照版 keep_gradient 时 RTF 文字色用基准色
  的口径，custom_attributes 无纯色填充字段），粗斜/字号/字体仍逐字
  生效；渐变条恒整行一条排在 original_font 之后。
- 逐句整行同值折叠进元素级样式（字体/字号/粗斜/纯色与 RTF 同值）；
  .pptx 则单 run 带覆盖。逐段：对齐/行距 customized 时覆盖（原有），
  zhSizeScale 字号倍率新贯通（!=1 即生效、歌名页不套、整块同缩、
  fitBlock shrink 防溢出），.pro/.pptx 同口径。
- .pptx：逐字独立 a:r（颜色/粗斜/字号/字体，描边宽随 run 字号等比），
  几何/框高/1.58 行高余量不变。逐字字号倍率进两导出器的宽度估算
  与拼音字格宽（放大整页 shrink 入框、拼音仍居中字上方）。
- 颜色解析 parseHexColor（#rrggbb/rrggbb）；格式不对按继承，
  不静默变白。无格式导出与旧版逐字节一致（makeRtf 单段等价已测）。
- 测试：char_format_export_tests（ctest 新增，全量 18/18，
  基线 17/17 不回归；构建用独立 build-charfmt 目录避并行构建冲突）；verify_pro.py 回验 charfmt.pro/charfmt_grad.pro
  （parse->serialize 一致、框在画布、scale_behavior=1）+ schema
  解析断言 original_font 分段/渐变双处内容一致；verify_pptx 三重
  验证 + python-pptx 逐 run 读回（文本/字号/颜色/粗斜/字体）。
- 未验证：ProPresenter 真机渲染多段 RTF（\cf4+ 扩展色表、original_font
  分段、渐变下逐字粗斜字号）与 PowerPoint/WPS 真机多 run 渲染均待
  教会电脑/真机攒批；逐字倍率过大时框高几何不变、展开以适应文本
  可能与相邻层重叠（宽度已 shrink 防溢出，纵向未真机验）；歌名页
  逐字格式模型无字段、未做。
