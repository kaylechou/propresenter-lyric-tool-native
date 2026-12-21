# ARCHITECTURE — Qt 原生版模块架构与补丁机制

> 目的（2026-12-16 用户定）：后续更新/补丁**只更新相应功能环节、不整体更新**；
> 每步求证、避免返工浪费额度。本文是定位模块、判断影响面、只跑相关测试的依据。
> 现状以 2026-12-16 静态实查为准（#include 全量扫描）；与代码不符时以代码为准并回改本文。

## 1. 分层总览

```
┌─ app/（Qt6 Widgets，唯一 Qt 依赖层）────────────────────────────┐
│ main.cpp(9L 入口) · mainwindow.hpp(232L 共享状态+公开接口)          │
│ mainwindow.cpp(176L 外壳)+mainwindow_<模块>.cpp×11（9 模块+         │
│ i18n/settings，补丁 C 分文件实现同一类）+mainwindow_internal.hpp   │
│ i18n_bind（文案绑控件）· ui_style（QSS）· translate_client（翻译网络）│
│ 静态库 mainwindow：app 与 connection/translate 测试共用           │
└──────────────┬───────────────────────────────────────────────────┘
               │ 只向下依赖 lyriccore 公开头文件（core/include/lyriccore/）
┌─ core/ lyriccore 静态库（纯 C++17，零 Qt、零第三方依赖）──────────┐
│ 领域：model · clean · paginate · pinyin · decoration · char_format│
│ 样式：theme（34 主题）· ui_theme（5 界面主题）· rtf               │
│ 导出：txt_export · pro_export · pptx_export · protheme_export     │
│ 数据：library（歌库 JSON+最小 JSON）· library_ops（搜索/分类/简繁）│
│       settings（67 字段/预设/样式模板/KV）                          │
│ 服务：search（全网搜索）· services（更新/反馈/共享同步骨架）        │
│       import（文本/字幕/OCR 接口/PDF 提取）                         │
│ 文案：i18n（1420 条五语）· i18n_dynamic（336 条动态模板）           │
│ 基础设施：utf8 · zip（stored）· log（内存环形 1000 条）             │
│ 私有：src/proto_wire.hpp（protobuf wire，仅 pro/protheme 导出用）   │
│       src/*.inc 生成数据（勿手改，见 §5）                           │
└──────────────────────────────────────────────────────────────────┘
tests/  每模块一套件（§7 映射表）+ pro_sample 样例生成器（非 ctest）
tools/  回验脚本 verify_pro/protheme/pptx + check_samples + 生成器 gen_*
samples/ 真机验证样件 15 份 + 验证清单.md（导出改动的回验基线）
```

构建目标只有三个：`lyriccore`（core/CMakeLists.txt，单静态库全模块）、
`mainwindow`（app 静态库）、`ProPagesTool`（exe/.app）。
**注意：core 是单库不是每模块一库**——“只更新相应环节”靠的是源码模块边界 +
测试标签（§7），不是链接隔离；改任一 core .cpp 都会重链 lyriccore 与 app，
但只需重跑相关套件验证（§6）。

## 2. core 模块表（职责 / 公开接口 / 实现）

| 模块 | 公开头文件 | 实现 | 职责（一句话） |
|---|---|---|---|
| model | model.hpp (70L) | model.cpp (44L) | Song/Section/Line/Page/CharFormat/ParaFormat 数据模型（含歌名/歌手逐字格式 title/artistCharFormats，默认空向后兼容，补丁 B）；parsePlainText/isSectionLabel |
| clean | clean.hpp (148L) | clean.cpp (2110L) | 谱面清理/校对规则（Electron §1 对齐，六开关）；旧 cleanText/isChordOnlyLine 保留 |
| paginate | paginate.hpp (49L) | paginate.cpp (124L) | 整行装页（默认 24 字/2 行/歌名页，歌名/歌手逐字格式透传歌名页）；fitBlock 整块高度（拼音+中文+英文紧贴入画布；逐字最大倍率重算中文框高+自动缩整页字号+装饰间距预留，补丁 B） |
| pinyin | pinyin.hpp (13L) | pinyin.cpp (126L)+pinyin_table.inc | 逐字拼音（15440 字，带调可选默认带调；多音字 override+一/不变调） |
| decoration | decoration.hpp (188L，header-only inline) | — | 装饰几何（横线/竖线/四角/边框），随字号+整首最长行统一缩放、防溢出；预览/.pro/.pptx 共用 |
| char_format | char_format.hpp (59L) | char_format.cpp (136L) | 逐段/逐句/逐字格式编辑（歌词行+歌名/歌手 applyTitleCharFormat，补丁 B）与 ResolvedRun 解析（导出/预览共用） |
| theme | theme.hpp (80L) | theme.cpp (88L)+theme_data.inc | 34 主题样式数据；applyTheme 写入 Pro/PptxOptions；hexToRgb/rgbToHex |
| ui_theme | ui_theme.hpp (104L) | ui_theme.cpp (32L) | 5 界面主题色值+液态玻璃 chrome 参数（与幻灯片主题无关，勿混） |
| rtf | rtf.hpp (66L) | rtf.cpp (142L) | Rgb/TextAlign/TextShadow/RtfStyle；RTF 生成（扩展色表三项、\cb3 分隔空格三坑） |
| txt_export | txt_export.hpp (7L) | txt_export.cpp (18L) | H7 定案：段落名行无冒号、空白页不导出 |
| pro_export | pro_export.hpp (152L) | pro_export.cpp (765L)+proto_wire.hpp | .pro 手写 protobuf wire（21.4.2 schema 子集）；转场/媒体/滚动/渐变/装饰/拼音英文层；歌名页逐字 RTF 多段（渐变让位同歌词页）、逐字倍率框高防护（补丁 B） |
| pptx_export | pptx_export.hpp (65L) | pptx_export.cpp (782L) | 真实 OOXML .pptx（手写 zip+XML）；几何与 .pro 同源、行高余量 1.58；歌名/歌手逐字多 run、逐字倍率框高防护（补丁 B） |
| protheme_export | protheme_export.hpp (55L) | protheme_export.cpp (199L) | .proTheme（zip 内 Theme 文档+Assets/）；双层样式（基准层+生效层） |
| library | library.hpp (250L) | library.cpp (1204L) | 歌库 JSON 读写/清洗/归一化/导入导出/合并；**最小 JSON 值/解析/序列化也住这里** |
| library_ops | library_ops.hpp (43L) | library_ops.cpp (329L)+s2t_table.inc+opencc_data.inc | 歌库评分搜索/分类过滤/文件夹导出计划；简繁转换（短语+OpenCC）唯一公开入口 |
| settings | settings.hpp (411L) | settings.cpp (979L) | 67 字段 snapshot/apply、设置预设、样式模板、KV 存储（密钥拒绝落盘） |
| search | search.hpp (321L) | search.cpp (1640L) | 四引擎搜索解析/共识高亮推荐（只推荐不覆盖）；直连优先、401/403 不回退；停/暂停/继续 |
| services | services.hpp (113L) | services.cpp (275L) | 更新检查/反馈/共享歌库同步骨架；网络经可注入 transport，core 不真发请求 |
| import | import.hpp (240L) | import.cpp (1779L) | 文本/字幕导入、OCR 接口（TesseractCli 外部进程）、内置 PDF 文本提取（自带 DEFLATE） |
| i18n | i18n.hpp (48L) | i18n.cpp (1097L)+i18n_extra_data.inc | 五语（zh-CN/zh-TW/en/ja/ko）1420 条文案表+回退逻辑 |
| i18n_dynamic | i18n_dynamic.hpp (74L) | i18n_dynamic.cpp (175L)+i18n_dynamic_data.inc | 336 条动态模板匹配翻译（FIXB2 305+TRILANG 31，channel 优先级） |
| utf8 | utf8.hpp (14L) | utf8.cpp (38L) | UTF-8 编解码/码点计数/isHan/trim；core 字符串一律 UTF-8 std::string |
| zip | zip.hpp (21L) | zip.cpp (92L) | stored 方法最小 zip+CRC32（pptx/protheme 共用） |
| log | log.hpp (18L) | log.cpp (7L) | 内存环形日志 1000 条；不记歌词/搜索词；落盘在 app 层 |

app 层：mainwindow 是唯一接线点（9 模块导航、预览、导出调用、QSettings 落盘）；
translate_client 独立网络层（直连优先/备用线路/401 不回退，与 search/services 同口径）；
i18n_bind 把 core 文案绑到控件 objectName；ui_style 由 ui_theme 数据生成 QSS。

## 3. 依赖方向（实查 #include，2026-12-16）

箭头 = 依赖（A → B 表示 A 的头文件或实现 include B）。头文件依赖是强耦合，
实现文件依赖是弱耦合（改 B 接口才波及 A，改 B 实现不波及）。

```
基础设施（无 core 依赖）：utf8 · zip · log · model · clean · decoration
                         rtf · pinyin · i18n · ui_theme · library · search(头)
领域层：  paginate → model
          char_format → model, rtf
          import → clean（头）；import.cpp → utf8
          i18n_dynamic → i18n
          library_ops → library（头）；library_ops.cpp → utf8 + 两张 .inc
导出层：  txt_export → model
          pro_export → decoration, model, rtf（头）；.cpp → char_format,
                       paginate, pinyin, utf8, proto_wire(私有)
          pptx_export → decoration, model, rtf（头）；.cpp → char_format,
                        theme, zip, paginate, pinyin, utf8
          protheme_export → theme（头）；.cpp → utf8, zip, proto_wire
样式层：  theme → pptx_export, pro_export, rtf（头）⚠ 反向依赖导出层，见 §8-C1
数据层：  settings → library, theme（头）→ 间接拖入全部导出头
          services → library（头）；services.cpp → i18n
搜索：    search.cpp → clean, utf8（头文件本身零 core 依赖）
app：     mainwindow.hpp → model, library, clean, decoration, search, char_format
          mainwindow_<模块>.cpp → 各只 include 本模块 core 头（补丁 C 后：
                           import 6/library 5/i18n 3/preview 3/外壳 3/style 2/
                           proof 1/split 1，font/para/translate/settings 零；
                           合计仍覆盖原 18 个模块头，单文件波及面已收窄）
          i18n_bind.hpp → i18n, i18n_dynamic；ui_style.hpp → ui_theme
          translate_client → （零 core 依赖，自带网络口径）
tests：   每套件只 include 被测模块（+构造数据所需的 model/paginate 等），见 §7
tools：   verify_*.py 依赖工程外恢复 schema（../../hidden_files/pro21/protos_py）；
          gen_samples.cpp 只调 core 导出接口
```

无循环 include（theme→导出是单向，导出头不回 include theme；仅 pptx_export.cpp
实现层 include theme.hpp，属弱耦合）。core 不依赖 app、Qt、网络、文件系统路径
（services/search/import 的外部能力全部经接口注入：transport/OcrEngine/PdfTextExtractor）。

## 4. 数据格式与版本（现状核查）

| 格式 | version 字段 | 导入校验 | 备注 |
|---|---|---|---|
| 歌库 JSON（library） | ✅ `version: 2`（LIB_VERSION，library.hpp:109；导出恒写 2，library.cpp:943） | parseImport：version 存在时非有限 number/<1 无效、**>2 拒绝**（“比本工具新”）；无 version 视为 v1 宽容读入（补丁 A，Electron 严格拒绝为有意放宽，导出恒写 2）；songs 须数组；逐首清洗、无效计数 | 与 Electron 互通；字段序 version/exportedAt/categoryTree/categories/songs/shareManifest；未知歌曲字段丢弃（同 Electron） |
| 设置 snapshot（settings） | ✅ `tqQtVersion: 1`（补丁 A，2026-12-16；Qt 前缀键不进 67 白名单） | 无 version 视为 v1；>1 拒绝（applySnapshot 返回 -1 不改动、parse nullopt+error）；未知/类型不符字段进 `extra`（tqQtVersion 除外） | snapshot=67 字段+tqQtVersion+extra |
| 设置预设 tqSettingsPresets | ✅ 每项 `tqQtVersion: 1`（补丁 A） | 无 version 视为 v1；未来版条目逐项跳过；其余容错同前 | 形状 {id,name,settings,savedAt,tqQtVersion}，同名覆盖 |
| 样式模板 tqStyleTemplates | ✅ 每项 `tqQtVersion: 1`（补丁 A） | 无 version 视为 v1；未来版条目逐项跳过；style 字段可 null、只应用非 null | 形状 {id,name,style:{...},tqQtVersion} |
| KV 键表（settings.hpp） | — | 密钥键（ssGhPat/lyricCloudToken.*/lyricMxKey/lyricAuth）拒绝落盘 | 键名对齐 Electron localStorage；密钥走 app 层安全存储 |
| .pro 导出 | schema 以 ProPresenter **21.4.2** 真实样件恢复版为准（不考虑 7.16、不做 .pro6） | 回验：tools/verify_pro.py parse→serialize 逐字节一致+几何/RTF/转场断言 | 手写 wire，字段号见 PRO_EXPORT_GAPS.md；画布随输出屏幕（默认 1280×720 只是默认值） |
| .proTheme 导出 | ⚠ 包内 application_version 写 7.11/build 111816149、platform_version 12.3（protheme_export.hpp:47-48，照 Electron，未真机验） | tools/verify_protheme.py（zip STORED/15 slide/双层数值） | 与 .pro 的 21.4.2 口径不一致，见 §8 待补 |
| .pptx 导出 | OOXML（无自有 version） | tools/verify_pptx.py 三重验证（zip/XML、soffice 转 PDF、python-pptx 读回） | stored zip；幻灯宽固定 13.333in、高按画布比例 |
| .txt 导出 | H7 定案格式（无 version） | test_main 断言 | 段落名行无冒号；导入时段落名会被当歌词行（用户已接受） |
| 主题数据 theme_data.inc | 无 version（生成物） | style/title_style 测试断言 34 主题 | 见 §5 生成关系 |
| 拼音表 pinyin_table.inc | 头注释记 Entries: 15440 | pinyin_trad 测试 | 见 §5 |
| 简繁表 opencc_data.inc + s2t_table.inc | 无 version（生成物，.inc 头记来源/许可） | library_ops 测试（160 checks）+Electron 真值对照 | 见 §5 |
| i18n 文案/动态表 .inc | 无 version（生成物，头记条数与 Electron 行号） | i18n_dynamic/ui_align 测试（键齐全断言） | 见 §5 |

**版本化待补项（只记录、不擅自改格式，改前须用户点头+Electron 互通评估）：**
1. ~~设置 snapshot/预设/样式模板无 version~~ 已关闭（补丁 A，2026-12-16）：
   `tqQtVersion: 1` 已落地（见上表），无 version 视为 v1、>1 拒绝/跳过。
2. .proTheme 内 application_version 7.11 与 .pro 的 21.4.2 口径不一：真机导入验证时
   一并确认 ProPresenter 是否看此字段，再决定是否对齐。
3. 生成数据 .inc 无内容哈希/源版本戳：源（Electron index.html 等）变更后无自动
   过期检测，靠人工重跑生成器（§5）。建议生成器在 .inc 头写源文件行号/条数
   （现已部分做到）+ 生成日期。

## 5. 生成数据：脚本 ↔ 产物（勿手改 .inc）

| 产物（core/src/） | 生成脚本 | 数据源（只读） | 重跑时机 |
|---|---|---|---|
| pinyin_table.inc (274K, 15440 字) | tools/gen_pinyin_table.py | GB2312+Big5 字集+pypinyin 首读音；多音字 override 在 pinyin.cpp 手工维护 | 字集/读音源变更；改 override 只改 pinyin.cpp 不重跑 |
| theme_data.inc (7.8K, 34 主题) | tools/gen_theme_data.py | Electron index.html THEME_STYLES+THEME_PS_MAP+THEME_FAMILY_MAP+themeShadowStd() | Electron 主题变更 |
| opencc_data.inc (1.1M) | tools/gen_s2t_table.py（名带 s2t 但只生成 opencc_data.inc，勿与下行混） | Electron app/s2t-phrases.js（717 短语）+ app/vendor/opencc-full.js（cn↔tw 词表） | Electron 简繁源变更；许可标注在 .inc 头（OpenCC Apache-2.0/opencc-js MIT） |
| s2t_table.inc (17K, kS2tPairs 421+kT2sPairs 423) | tools/gen_wm_st_pairs.py（补丁 C7 新写，2026-12-16） | Electron index.html WM_ST_PAIRS（739 对，正则定位不靠行号；建表逻辑同 Electron L5419） | Electron WM_ST_PAIRS 变更 |
| i18n_dynamic_data.inc (163K, 336 条) | tools/gen/gen_i18n_dynamic.js（原 hidden_files/i18n-dynamic/gen.js，C7 迁入） | Electron index.html FIXB2_TABLE/TRILANG_*（按基线行号定位+条数断言，漂移即报错） | Electron 动态文案变更 |
| i18n_extra_data.inc (164K, 482 条) | tools/gen/gen_i18n_dynamic.js（手工补译在该脚本 MANUAL；覆盖扫描 tools/gen/scan_static.py） | Electron TRILANG_* 等 | 同上；补译改脚本 MANUAL 不改 .inc |
| i18n.cpp 内文案表（938 条，+extra 482=1420） | tools/gen/extract_i18n_strings.js → tools/gen/strings.json → tools/gen/gen_i18n_cpp.py（一次性插入，见下） | Electron UI_STRINGS+app/menu.js | Electron 文案变更 |
| tests/i18n_dynamic_cases.inc | 同 gen_i18n_dynamic.js 生成链 | Electron 动态文案用例 | 同上 |

原则：**.inc 是构建产物不是源码**。改数据先改数据源或生成脚本、重跑、再跑对应
模块测试（§7）；直接手改 .inc 的补丁一律退回（下次重跑即丢失）。
数据源位置（C7 实查，2026-12-16）：Electron 只读源在工程外
`../files/desktop-lyric-tool/app/`（index.html/menu.js/theme-manager.js/
s2t-phrases.js/vendor/opencc-full.js 均在），全部生成脚本以相对路径引用，
换机/交接须保持 qt-native 与 files/ 的同级布局；pinyin 链无 Electron 源，
靠 GB2312+Big5 字集+pypinyin（重跑需装 pypinyin）。
重跑命令已写进每个 .inc 头注释（pinyin_table.inc 原有，其余 C7 补）。
C7 重跑验证（2026-12-16）：六条链全部实际重跑——pinyin/theme/opencc/
s2t/i18n 动态+extra+cases 产物与迁移前逐字节比对，**数据字节不变**，
差异仅头注释行（脚本路径/重跑命令）；extract 重跑 strings.json 逐字节
一致；gen_i18n_cpp.py 为一次性插入（生成段标记已在 i18n.cpp 内，重跑按
设计 assert 报错），以「剥离生成段→重插」在副本上验证：重构结果与现
i18n.cpp 仅差后加的 i18n_extra_data.inc include 三行，生成段逐字节可复现；
scan_static.py 输入 runtime 池改由
`I18N_DUMP_RUNTIME=/tmp/runtime_ui.json node tools/gen/gen_i18n_dynamic.js`
导出（原 /tmp 文件生产脚本未留存），重跑数字与 UI_ALIGN.md §6 一致
（静态唯一 490、runtime 覆盖 420、extra 后仅构建标识未覆盖）。
Electron 文案再变更时：动态/extra 走 gen_i18n_dynamic.js 增量；
i18n.cpp 938 条段须先移除生成段再跑 extract+gen_i18n_cpp 两步。

## 6. 补丁流程（只改相应环节）

```
1. 定位模块：按 §2 表找到唯一主模块；跨模块时列出全部波及模块（查 §3 依赖：
   改头文件接口 → 所有 include 它的模块都要验；只改 .cpp 实现 → 只验本模块）。
2. 求证（§9 清单）：先核依据来源并记录——Electron 原码行号 / 真实样件字段 /
   用户铁律出处。依据不明先查清再动手，不凭印象改。
3. 只改该模块：源码只动主模块的 .hpp/.cpp（+.inc 走 §5 重跑）；
   顺手重构无关模块禁止（扩大回归面、浪费额度）。
4. 只跑相关测试：ctest --test-dir build-qt -L '<模块>|connection' --output-on-failure
   （标签见 §7；connection 固定加跑，验前后端接线未断）。
   改导出（pro/pptx/protheme）另加回验脚本（§7 右列）+ samples/ 样件核对。
   改头文件接口/数据格式/生成数据：额外跑 §3 下游模块标签。
5. 全量 ctest 只在发版前/合并并行分支后跑一次，不作为每个补丁的默认动作。
6. CHANGELOG 按模块记：条目开头标 [模块名]，写清依据（Electron 行号/样件/
   用户决定日期）、改了哪个文件、跑了哪组标签及结果、未验项明说。
```

构建目录约定：`build-qt` 为主构建目录；并行任务各用独立构建目录
（如 build-charfmt、build-qt-i18n），避免竞态；补丁验证在自己的目录跑，
不与他人共用同一 build 目录同时构建。

## 7. 模块 → 测试映射（ctest 标签已落地 tests/CMakeLists.txt）

基线：**ctest 20/20**（2026-12-16 发版前 build-final 全量实跑：
16 个 core 套件 + connection/translate/search_net/canvas 四个 Qt 套件，100% passed）。
断言数：只写源码/CHANGELOG 能查到的（带 checks 计数的套件运行时自报）；
其余套件只有 failures 计数，断言数以 CHECK 出现次数静态估（标注≈）。

| 模块 | 套件 | 只跑这一模块 | 断言基线 | 额外回验 |
|---|---|---|---|---|
| model/paginate/txt/rtf/log/clean(旧接口) | lyriccore_tests | `ctest --test-dir build-qt -L core-smoke` | ≈58 CHECK | pro_sample 生成后 verify_pro.py --expect-full |
| clean | clean_align_tests | `-L clean` | 自报 checks（≈216 CHECK） | — |
| library | library_tests | `-L library` | 自报 checks（≈193） | — |
| library_ops（简繁/搜索/分类） | library_ops_tests | `-L library-ops` | **160 checks**（CHANGELOG）+Electron 真值 171/171 | — |
| pinyin | pinyin_trad_tests | `-L pinyin` | ≈51 | samples 06/07 带调/不带调对照 |
| decoration | decoration_tests | `-L decoration` | ≈47 | check_samples.py 几何核查 |
| theme/protheme | style_tests | `-L theme`（含 title_style） | ≈90 | verify_protheme.py --expect-npcc-sample |
| theme（歌名页样式） | title_style_tests | `-L title-style` | ≈83 | verify_pro.py 查 title_style_sample.pro |
| pro_export | （lyriccore/decoration/style/title_style/char_format 连带） | `-L export-pro` | — | verify_pro.py + samples 01–07 |
| pptx_export | pptx_tests | `-L export-pptx` | ≈15 | verify_pptx.py 三重验证 |
| char_format | char_format_export_tests | `-L char-format` | ≈60 | verify_pro/pptx 查 charfmt.* |
| search | search_tests | `-L search` | ≈205（fixtures/search 13 样本离线） | 真实接口联调未验 |
| services | services_tests | `-L services` | 自报 checks（≈81） | 真实端点未验（骨架） |
| import | import_tests | `-L import` | 自报 checks（≈135，fixtures/pdf 5 样本） | OCR 随包分发未验 |
| settings | settings_tests | `-L settings` | **317 checks**（CHANGELOG） | — |
| i18n/i18n_dynamic | i18n_dynamic_tests | `-L i18n` | **11610 checks**（CHANGELOG，动态模板全量） | — |
| ui_theme | ui_align_tests | `-L ui-theme` | 自报 checks（≈106） | offscreen 截图（connection 内） |
| app 接线 | connection_tests | `-L connection`（每补丁固定加跑） | ≈199（offscreen） | Win/Mac 真机渲染未验 |
| translate（app 网络） | translate_tests | `-L translate` | Qt Test（无 CHECK 计数） | 真实接口联调未验 |
| 全部 core | 上列 core 套件 | `-L core` | — | 发版前才跑全量（不带 -L） |

标签规则：首标签=主模块，其余=连带覆盖（如 decoration_tests 带 export-pro/
export-pptx/theme）；`-L` 是正则匹配，`export-pro` 也会命中带该标签的连带套件，
这正是想要的波及面。注意 `-L library` 同时命中 library_ops/settings/services
（都带 library 标签）——只想跑歌库本体用 `-R '^library_tests$'`。

## 8. 耦合排查清单（静态实查；C1/C2/C4/C6/C7 已落地，C3 页面类待定，P2 取舍见各行）

| # | 位置 | 耦合类型 | 风险 | 解耦建议 | 优先级 |
|---|---|---|---|---|---|
| C1 | theme.hpp:2-3 include pptx_export.hpp+pro_export.hpp；settings.hpp:3 include theme.hpp | 头文件反向依赖：样式数据层依赖导出层，settings 再传递拖入全部导出头 | 改导出 options 结构 → theme/settings/app 全部重编+回归面放大；与“只改一环节”相悖 | 把 ProOptions/PptxOptions 抽到独立 options 头（或 theme 只声明 applyTheme 前向声明）；settings 只需 ThemeStyle 本体，可拆 theme_style.hpp | **P0 已落地（补丁 A，2026-12-16）** |
| C2 | search.cpp:679-716 内嵌旧 WM_ST_PAIRS 繁转简表+匿名 namespace toSimplified，与 library_ops.cpp:167 公开 toSimplified（短语+OpenCC 全流水线）同名不同实现 | 重复实现/双口径：search 的繁转简是旧兜底口径，注释自承“OpenCC/短语表不在 core 内”已过时（library_ops 已补齐） | 两处简繁结果不一致（请/诞/头发类）；改简繁只改一处会漏 search | search 改调 library_ops::toSimplified，删内嵌表（补丁 A 已落地，2026-12-16） | **P0 已落地** |
| C3 | ~~app/mainwindow.cpp 1913L 单类巨石~~ 补丁 C 已分文件：外壳 176L+9 模块/i18n/settings 共 12 个 .cpp（最大 library 370L）+internal 头 36L；mainwindow.hpp 232L 持共享状态（按模块分组） | 巨石接线层已缓解：单模块改动只碰本模块文件；但仍是同一类共享全部状态，跨页读开关（pinyinCheck_/englishCheck_ 等）未收 | 并行冲突面已收窄；拆页面类仍须先抽共享状态结构+回调，connection 唯一防线 | 后续（可选）：抽共享状态结构后逐页拆页面类，每页一类一文件，mainwindow 只留导航+共享状态；须用户点头分步做 | P1 分文件已落地（补丁 C）；页面类评估结论：现在不拆（见本节后 C3 评估，2026-12-16） |
| C4 | library.hpp 同时是歌库模型+最小 JSON 库；settings/services 都 include 它只为 JsonValue/IdGen | 基础设施寄生在业务模块 | 改歌库模型波及 settings/services 编译；JSON 无法单独复用/测试 | 抽 json.hpp（JsonValue/parse/stringify）为基础设施模块，library/settings/services 改 include 它（补丁 A 已落地，2026-12-16） | P1 已落地 |
| C5 | decoration.hpp 188L 全 inline 在头文件，被 pro/pptx 头+mainwindow.hpp include | header-only 实现进公开头 | 改装饰公式 → 全部下游重编；公式细节暴露为接口 | 拆 decoration.cpp，头文件只留声明 | **P2 缓**：装饰公式仍在铁律迭代期（2026-12-15/16 多次调整），header-only 的代价只是重编面（单库本就全重链）；触发：公式稳定一版无改且编译时间成痛点，或对外发布 core 头文件时再拆 |
| C6 | 硬编码散布：pro_export.cpp:535 拼音/英文固定字体 MicrosoftYaHei-Bold；protheme_export.cpp:174 中性 Arial 44；pro_export.hpp:79 媒体 naturalW/H=1920×1080 占位、:85 画布默认 1280×720、:118 baseZhSizeAt720=84（pptx_export.hpp:42 同值重复）；decoration.hpp:42-43 基准 720/84 | 魔数多处重复（84/720 出现在 decoration/pro/pptx 三处） | 改基准字号漏一处 → 装饰与文本缩放不一致（2026-12-15 已多次踩） | 基准常量收进 layout_const.hpp 单一来源（kCanvasBaseW/H、kBaseZhSizeAt720），decoration/pro/pptx/paginate 引用（补丁 A 已落地，2026-12-16，导出字节不变） | P1 已落地 |
| C7 | ~~s2t_table.inc 生成脚本不在 tools/；i18n 生成器在 hidden_files/~~ 补丁 C7 已入仓：新写 tools/gen_wm_st_pairs.py，i18n 生成器迁 tools/gen/（gen_i18n_dynamic.js/extract_i18n_strings.js/gen_i18n_cpp.py/scan_static.py+strings.json），硬编码绝对路径改相对 | 生成链不可复现（换机/交接即断） | 数据过期无人能重跑（已解） | 已落地并全链重跑验证（数据字节不变、仅头注释差异，见 §5）；剩余约束：Electron 源在工程外 ../files/ 须同级布局、gen_i18n_cpp 一次性插入语义 | **P1 已落地（2026-12-16）** |
| C8 | clean.cpp 2110L / import.cpp 1779L / search.cpp 1606L（C2 删内嵌表后） 单文件多职责（clean 含旧接口+Electron 对齐+标签词表；import 含字幕+OCR+PDF DEFLATE；search 含四引擎解析+共识+简繁） | 模块内聚过载 | 补丁定位慢、并行改同文件冲突；测试套件无法再细分 | 按子职责拆 .cpp（接口不变） | **P2 缓**：测试已按模块分套件，内部边界靠注释可定位；并行补丁期拆文件只制造冲突。触发：某文件再增约 300L 新职责、或同文件并行冲突实际发生；顺序 import_pdf（DEFLATE 自包含）→search_parse→clean 最后（规则表与逻辑交织） |
| C9 | 全局/静态状态：library.cpp:162 static counter（id 生成）、zip.cpp:7 static bool init（CRC 表）、各 .inc 静态表、theme.cpp builtinThemes() 函数内 static | 共享可变全局（counter 非原子） | 多线程调用 id 生成/zip 存在竞态（当前单线程 UI 未爆）；测试确定性靠 IdGen 注入绕开 | counter 改 atomic；CRC 表改 constexpr/once_flag（builtinThemes 的 static const 按 C++11 线程安全，不在问题内） | **P2 缓、但为 P2 先做候选**：当前单线程 UI+IdGen 注入未爆，本次只记录不顺手改；触发（硬性）：搜索/翻译/导出改后台线程或 core 被多线程调用**之前**必须先做，验证跑 library+export 标签 |
| C10 | core/CMakeLists.txt 单静态库+target_sources 分段追加（历史分批加模块痕迹）；tests 套件与模块非一一对应（lyriccore_tests 混测 8 模块、pro 导出无专属套件靠连带） | 构建/测试粒度粗 | 改一模块全库重链（不可避免但可知）；pro 导出回归靠 5 个连带套件，漏跑风险 | 保持单库；LABELS 已补粒度（§7） | **P2 不做拆库**（CMake/链接维护成本>收益）；pro 专属套件**缓**（现连带套件+verify_pro+samples 覆盖）；触发：pro 导出出现漏跑回归、或发版前全量对齐套件数时一并评估 |
| C11 | services.hpp:40 directApiBase 默认 https://api.github.com 写死在头文件；translate_client/search 端点口径三处各写一份注释 | 配置硬编码+口径重复 | 改线路口径漏一处（直连优先/401 不回退是项目总原则） | 端点默认值移 app 注入；线路口径抽共享头/三处互引 | **P2 缓**：默认值可注入覆盖、生产路由未定案，现在抽共享口径易与路由定案返工；触发：生产路由定案时一并做（不动生产路由的边界内只改默认值归属与注释） |

**C3 页面类拆分评估（2026-12-16 实查，结论：现在不拆）**
实查方法：mainwindow.hpp private 区 62 个成员 × 12 个 mainwindow*.cpp
引用计数（脚本 hidden_files/c7-gen-verify/c3_cross_ref.py）。
- 跨文件成员 37/62；成员引用共 610 处，其中 183 处（30%）不在该成员的
  主文件。每文件触及成员数：import 28（主链路枢纽：输入/清理/分页/导出/
  搜索）、library 19、settings 15（横切读写）、style 14、preview/i18n 12
  （i18n 横切：retranslate 按 objectName findChild 绑文案+状态文案来源）、
  font 10、proof 9、translate 8、shell 6、split 5、para 4。
- 真共享状态（拆类也必须共享）：song_（5 文件/45 处）、pages_（6/28）、
  fontFamily_/zhBaseSize_（各 6 文件）、titleEdit_/input_（5/4）、
  pinyinCheck_/toneCheck_/englishCheck_（跨页读开关 4/4/3）、
  decoration_/themeId_/maxChars_/maxLines_/titlePage_、library_/templates_
  （settings 读写）。单文件成员 25 个（proof 六开关、font 控件、
  sectionList_、library 控件等）可随页走；charSpacing_ 无任何 .cpp 引用
  （死成员，拆分前可先删，属行为不变小清理、未在本任务动）。
- 跨页方法互调面小而清晰：repaginate（para/style→split）、refreshPreview
  （import/para/split/style→preview）、refreshSectionList、showStatusKey/
  setErrorKey/uiTr（各页→i18n），适合做回调接口。
- 不拆理由：补丁 C 分文件已把并行冲突面收窄到单模块文件；37/62 成员
  跨文件时硬拆页面类只能把成员改 public/友元或全塞构造参数，耦合不减
  反增；公开接口+objectName 被 connection 测试与 i18n 绑定双重依赖，
  且 Win/Mac 真机渲染未验，此时大重构回归面最大、收益（封装）最小。
- 若拆的前置（缺一不可）：① 抽 SharedState 结构（song/pages/分页选项/
  字体样式/三开关/theme/decoration/library/templates/状态文案来源，
  MainWindow 单一所有）；② PageContext{SharedState& + 回调}
  （repaginate/refreshPreview/refreshSectionList/showStatusKey/
  setErrorKey/uiTr 用 std::function 或 signals）；③ settings/i18n 改经
  SharedState 读写、objectName 不变；④ connection 测试先补 objectName
  清单与公开接口快照断言作防线。
- 分步顺序（低耦合先、每步一页一类一文件、MainWindow 保留同名转发
  公开接口）：proof → split → font → para → translate → style →
  preview → library → import 最后（枢纽）。每步验证：ctest -L
  'connection|<相关模块>' + objectName 清单 diff + offscreen 截图对比；
  涉导出步（style/preview/import）另加 verify_pro/pptx+samples；
  全量 ctest 只在全部完成或发版前跑。
- 触发条件：用户点头 + 真机渲染验证完成 + 无并行大补丁；或单页文件
  涨过约 600L、新增跨页互写时，先做前置①（抽 SharedState）那一步。

[简繁] 祢守卫（用户 2026-12-16 决定，覆盖此前保留 Electron 口径）：
祢繁简一致、不转禰——library_ops::convert 内掩码守卫，转繁/转简祢不变、
搜索变体不产生禰变体；与 Electron（OpenCC 祢->禰）为有意差异，
search 统一调 library_ops 后自动一致。

已落地的解耦：tests LABELS 模块标签（§7）；C1/C2/C4/C6（补丁 A）、
C3 分文件（补丁 C）、C7 生成链入仓+全链重跑验证（§5）。剩余：C3 页面类
（评估结论现在不拆，见上）、P2 五项取舍见表内（C10 拆库不做，其余缓+
触发条件）。

## 9. 求证清单（改动前逐项核对，防返工）

改任何模块前，先回答并记录在 CHANGELOG 条目里：

- [ ] **依据来源**：这条规则/数值从哪来？Electron 原码（文件+行号）/ 真实样件
      （2026-12-15 六份 .pro 字段实测）/ 用户决定（日期原话）/ 官方文档。
      说不出来源 = 先查，不许凭印象写。
- [ ] **铁律核对**（导出/排版类必查）：拼音逐字一一对应（带调可选）、拼音/译文
      与原文紧贴、全部文本完整入画布、装饰随字号+整首最长行统一、歌名页两档
      （默认跟随）、展开以适应文本 scale_behavior=1、中文保留原字体/填充/描边、
      RTF 三坑（扩展色表三项/\cb3 分隔空格/描边等比）。
- [ ] **边界核对**：不做 .pro6、不考虑 7.16、画布随输出屏幕（1280×720 只是
      本批样件）、歌词只要歌词不要谱面、界面过审叫法（备用线路/网络工具）。
- [ ] **影响面**：改的是头文件接口还是 .cpp 实现？查 §3 下游 include 者；
      改数据格式查 §4 互通（Electron 读写同一格式的字段不许单方改语义）；
      改 .inc 数据走 §5 生成链。
- [ ] **网络口径**（search/services/translate/import 云端）：直连优先、备用线路
      兜底、401/403 明确拒绝不回退、日志不记歌名/歌词、生产端点不写死在 core。
- [ ] **验证范围**：跑哪组标签（§7）+ 哪个回验脚本；字节一致 ≠ ProPresenter
      渲染正确——导出类改动最终以用户真机照片为准，汇报时明说验到哪一层。
- [ ] **未验明说**：Win/Mac 真机构建渲染、ProPresenter 真机导入、PowerPoint/WPS
      真机、翻译/搜索真实接口、OCR 随包分发——凡没验的写进汇报，不含糊带过。

## 10. 文档地图（求证时去哪查）

| 文档 | 内容 |
|---|---|
| ELECTRON_RULES.md | Electron 1.8.1 规则全量（清理/歌库/设置/文案，带行号）——行为对齐的第一依据 |
| PRO_EXPORT_GAPS.md | .pro 导出字段缺口与样件实测（schema 字段号/转场/装饰数值） |
| PREPARATION.md | 前期预备（基线/铁律/数据格式/schema/工具链） |
| UI_ALIGN.md / SEARCH_ALIGN.md | 界面主题色值对齐 / 搜索四引擎对齐记录 |
| OCR_PACKAGING.md / PACKAGING.md | OCR 随包方案 / Win NSIS+Mac .app 打包白名单 |
| samples/验证清单.md | 15 份真机样件清单与回验命令 |
| NOTES.md / CHANGELOG.md | 细节问题记录 / 按版本变更（今后条目标 [模块名]，见 §6） |
| 本文件 ARCHITECTURE.md | 模块边界/依赖/补丁流程/测试标签/耦合清单 |

## 0.4.0 模块补充

- `core/src/extras040.cpp`：语义建议/导入 .pro/.proTheme/.probundle/主题形状几何（纯 C++，词表 `semantic_wordlist.inc` 由 `tools/gen_semantic_wordlist.py` 生成，勿手改）。
- `app/mainwindow_040.cpp`：高级设置/逐页主题/预设/语义/背景视频（Qt Multimedia）/演示窗/右键菜单与无障碍；CI install-qt-action 加 `modules: qtmultimedia`。
