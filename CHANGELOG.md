# CHANGELOG

## 1.2.0-beta.9（2026-12-31，验收版 pre-release；整合审计P0/P1+三项决定+滚动按页+安装包审计）
> 2026-12-31 整合审计（外部复审 beta.8 + 我方五路审计 beta.8/未发版 + 安装包审计）修复批，含此前未发版三项（滚动按页、预览框加大、更新含 beta）。
- [启动进度百分比] 启动屏加阶段文案+进度百分比（单调不回退、钳 100、完成 100%），构造各段经进度钩子回报；app 测试锁定单调/钳制。
- [滚动按页+滚动文本分页] 不是所有分页都需要滚动：预览页列表右键「本页滚动」三档（跟随全歌/本页滚动全歌关也滚/本页不滚动全歌开也不滚，逐词 reveal 不覆盖显式不滚），高级设置「逐页滚动」可写 2,4-6 / !3（页码含歌名页）。「在此页后添加滚动文本分页」/高级设置「滚动文本分页」每行 页码|文本 插入独立一页：歌名歌词不滚、只有新增页恒滚（不打开全歌滚动，速度/方向/重复/淡化用全歌滚动参数），长文本不缩字号靠滚动呈现，不进装饰基准/拼音/英文/下一句；.pptx 静态成页。插入后逐页样式/译文索引重映射不串页，文件夹批量其它歌不串当前歌页序设置。
- [预览编辑框加大] 预览页右列改上下可拖分隔（画布/编辑面板），编辑滚动区可滚动、文本编辑框加高大字；1024×640 小窗入口不溢出不重叠（清单7）。预览编辑/逐字格式字体改下拉（自身字体预览、全量）、字号改绝对值下拉+滑杆，不再手填字体名/倍数（清单5）。
- [检查更新含预览版] 此前查 /releases/latest 不含 prerelease 且版本比较剥 beta 后缀，beta 版查不到新 beta。改查 releases 列表（跳 draft 取最高版）+ semver 预发布排序（beta.9>beta.8、正式>同核心 beta）；core/app 同口径，services 测试更新。
- [P0/大小写变换字段] .pro 把 textTransform 写进 Text.transform（分行变换）致全小写变每词一行、首字母大写变每字一行：改走 capitalization + RTF \caps，全小写/首字母大写在 RTF 文本层生效，Text.transform 不写；.pro/.pptx 一致，真解析回归锁定。
- [P1/操作路径] 套主题后色板同步主题色不显示旧色（2）；逐页滚动/加滚动文本页/下一句/套主题后停留当前页不跳回第一页（3）；手选色与渐变后操作者胜、预览与导出一致（4）；段落页下一句行 1024 宽不溢出、「位置」下拉可达（6）；长操作弹窗可关不重弹、嵌套失败不只剩状态栏（8，嵌套 QEventLoop 本体 O1 仍排架构期）。
- [P1/样件对照] 中英混排拼音锚点按真实推进宽计算、极端长行拼音不出画布（9）；.pptx/.pro/.proTheme/.txt 共用净化删 U+FFFE/U+FFFF 等非法 XML 字符，PowerPoint 不再弹修复（10）；.proTheme 保留主题渐变（元素级+逐段级，生效层纯色覆盖仍优先）（11）。
- [P1/异常] 坏 PDF/截断/超 128MB/加密明确报错不转 OCR、不整份读内存、不误报扫描型；core pdfShouldFallbackToOcr 改白名单（仅无文本层/ToUnicode 乱码转 OCR，加密文案不再拼「没有文本层」），PDF 质量门复用 decodeUtf8 去重复解析（12/B3，app 预校验+core 双层）；控制字符歌词净化后为空守卫，四导出失败不生成空壳、不覆盖删除原文件（13）；超长单行缩到不可读时预览/导出明确提示并确认（14）；字体进字体/样式页重枚举，新装字体不必重启（15）。
- [三项决定] 21 默认字号对齐样件：歌词 84→100@720、歌名 92→120（带歌手 115），拼音/英文按比例；22 拼音/英文描边改可选、默认关（高级设置开关，预览/.pro/.pptx 一致）；23 分组对齐样件：主歌一/二/三导出「主歌1/2/3」带样件共享分组 ID 与快捷键（用户色/键优先），导入归一不新建重复分组。
- [低风险顺手修] fallback 版本与当前版一致 beta.9（B1/16）；macOS pdftoppm 冒烟去 `|| true` 断言退出码与产物非空（B2/17）；取消 lambda 传 QPointer 并判空（B4/18）。
- [安装包] Mac 主程序部署目标钉 macOS 12.0（beta.8 包 minos=15.0、低于 15 打不开，Info.plist LSMinimumSystemVersion 同步 12.0）；Win 包根补 VC 运行库 msvcp140/vcruntime140/vcruntime140_1；LICENSE+THIRD_PARTY_NOTICES.md 随包（Win 包根/Mac Resources）；卸载删 7 个扩展名 OpenWithProgids 值不残留；CI 硬断言：版本一致性（资产名/fallback/包内版本串）、.sha256 实算、zip CRC、VC 运行库、LICENSE 随包、ocr 核心 DLL、Info.plist/minos≤12、NSIS 双快捷方式/.lnk 目标/注册表/ARP 版本/覆盖安装/卸载全清、Mac 主程序双架构+签名+offscreen 启动。CI 首跑前 pwsh 冒烟与 Mac 启动断言未在本机执行。
- [测试/文档] 新增 audit1231 core/app 回归（P0/9/10/11/13/14/21/22/23 与清单 2–8/12–15/启动百分比/预览框/滚动入口）；scroll_pages 三处弱断言加强为真解析（逐页颜色重映射、pptx slide 部件与文本、下一句逐页与 RTF 内容）；恒真断言 2 处改真（themeShapes 非 gen 为空、运行日志累积）；五语 USER_GUIDE 同步 beta.8+未发版正文（英文补 beta.8 说明，ja/ko/zh-TW 同步翻译、母语未校对）；docs/COMPARISON.md 标注快照失效并更新当前口径；README 数字同步。ctest 45 套件、❓注册 456。
- [残留缺口] 第三方许可证原文未随包（Qt LGPL/FFmpeg/OpenSSL 等随包组件原文不在包内，THIRD_PARTY_NOTICES.md 已注明，待补原文或补全组件行；Win 缺 LICENSE-freetype.txt）；NSIS 安装器与 Win exe 无 VS_VERSION_INFO 版本资源（属性页文件版本为空）；换管理员提权安装时 HKCU 文件关联/当前用户快捷方式落管理员账户（待产品决定改 HKLM 或 per-user）；Paddle ONNX Runtime 门槛 macOS 13.3，12.0–13.2 增强识别降级表现未验；Mac Info.plist 版本无 beta 后缀。P2 与 O1–O5/N6 架构项排 beta.9 之后。
- [版本] LYRICTOOL_DISPLAY_VERSION 1.2.0-beta.9，产物 ProPagesTool-1.2.0-beta.9-*，pre-release。
- [未验] Win/Mac 真机（安装/卸载/快捷方式/图标/Gatekeeper/SmartScreen、macOS 12–14 启动、Apple Silicon）、ProPresenter 21.4.2 真机渲染（尤其 P0 字段与分组 ID 实际表现）、PowerPoint 真机、真实 GitHub 更新检查、ja/ko 母语校对。

## 1.2.0-beta.8（2026-12-30，验收版 pre-release；色板/字号/歌名字体可选+审计P0/P1+异常净化+21.4.2对齐）
- [app/所有颜色色板可选] 字体页文字色、段落页逐字/逐句/歌名/歌手共用色与下一句色（新增 hex 框）、预览逐字编辑色/描边色/阴影色/渐变两端色、高级设置描边/阴影/渐变/歌名/形状填充与描边色统一预设色板下拉（24 色）+自定义取色+hex 保留三路同步（app/color_palette.hpp 共享）；段落标签逐类色沿用 beta.7 色板，高级多行标签色文本表保留逐段精确覆盖。
- [app/字体大小下拉+滑杆] 字体页字号新增预设下拉（36/48/60/72/84/92/100/110/120/140/160/180/200）+水平滑杆（20–200），与数值框经 setZhBaseSize 三者同步；非预设自定义值首项保留不跳档。
- [app/歌名字体下拉] 高级设置歌名字体改下拉：首项跟随歌词字体，其余全部系统字体每项自身字体预览附样字、常显拖动条（app/font_combo.hpp 共享）；旧 key 不在列表时占位保留原值。
- [P0/Google验证码] core SearchClient accept()/fallback 未复制 resp.error，app 靠中文子串判定恒假致 200 验证码页不弹窗；core 复制 error，app 按 restricted/failureKind 判定。
- [P0/段末自定义框] lambda 按值捕获未赋值指针致自定义输入框恒禁用；改切换时按 objectName 即时启用/禁用。
- [P0/预览入口溢出] 模块就近入口单行改网格（每行最多 7 个），预览页 14 入口两行；就近按钮 enabled 随菜单动作同步。
- [P1] 长操作弹窗 WA_ShowWithoutActivating 不抢焦点且不再 raise；高级保存后字体页/下一句/快捷键下拉回同步；分组快捷键重复字母五语警告明示改派口径；下一句描边跟随开关（默认跟随主描边，关保留旧固定细描边，预览/.pro/.pptx 一致）；PDF 质量门收紧（乱码>=8且>=10%/>=4且>=25%/>=20且>=5% 转 OCR）；字体下拉 60 秒重枚举保留当前字体。
- [app/高级分组+滚动对象] 高级设置加分组标题（字体效果/段落与边距/歌名页/形状与下一句/段落标签/转场与滚动/CCLI/编排与时间线）；滚动可选对象歌词/歌名/下一句/段落标签/自定义提示，速度/方向/重复/重复距离/左右淡化/屏外开始可选，自定义提示文本可填（.pro SectionLabel/CustomNotice 元素）。
- [core/异常净化F1-F4] 新增共享净化层 export_sanitize.hpp，.pro/.pptx/.proTheme/.txt 共用：非法 UTF-8/NUL/控制字、逐字 NaN/inf/超界、zhSizeScale 钳 0.3–3 防卡死（fitLineSize/fitWidth 解析缩放）、CCLI/alignment/lineHeight/shape 非法值钳制、画布宽高比钳 0.25–4、装饰最终钳制入画布、fontName 去空格；边距/段距进 fitBlock 整块计算（预览/.pro/.pptx 同口径）。
- [core/21.4.2对齐] ApplicationInfo 改 Windows 10 build 19041 + ProPresenter 21.4.2 build 352584193（.pro/.proTheme 一致，弃 7.11）；文本空壳字段补齐（text_list/underline/strikethrough/margins/transformDelimiter/chord_pro/text_line_mask）；显式写描边宽 0/bold 0。不考虑 7.16。
- [测试] 新增 beta8_tests 真测试（Google restricted 传递、坏 song 四导出净化计时、描边跟随字节差、fitBlock 边距段距、装饰钳制）；❓注册 416->447；ctest 42 套件。
- [版本] LYRICTOOL_DISPLAY_VERSION 1.2.0-beta.8，产物 ProPagesTool-1.2.0-beta.8-*，pre-release。
- [未验] Win/Mac 真机（色板/字号滑杆/歌名字体下拉/高级分组/滚动对象/Google 验证码弹窗/预览布局/弹窗焦点）、ProPresenter/PowerPoint 渲染与 ApplicationInfo/空壳真机接受度、真实网络/云 OCR、ja/ko 母语。

## 1.2.0-beta.7（2026-12-29，验收版 pre-release；标签差异化+防裁切+PDF/Google/下拉修复）
- [app/段落标签差异化] 主歌/预副歌/副歌/后副歌/桥段/前奏/间奏/尾声/说唱/独唱/其他每类不同背景色（core 单表类色为默认，主歌二/三渐深），段落页逐类可改：预设色板下拉点选+自定义取色+色值框；文字色对比不足自动黑/白保可读。预览色块/预览列表/详情、.pro 分组色、.pptx 页角标签共用同一解析（resolveSectionLabelColor），逐段 labelColors 仍最高优先。旧单一标签背景色迁移为「其他」（未知段落）回退，旧设置原样载入不丢色；类色覆盖持久化 tqQtLabelClassColors。
- [app/分组快捷键下拉] 每类快捷键改下拉可选（默认/无/A–Z），按类存键（verse/chorus/…/other），段落名中英都命中；高级设置文本表仍可改逐段名键。core 支持 none 明确无键。
- [core/app/下一句防裁切] 「下一句 → XXXXX」框高随字号走（>=1.45 倍字号留 descender，旧固定 50 在大字号/默认贴边裁字），整框钳进画布（y+h<=画布高），预览/.pro/.pptx 共用 nextLinePlacement.h；.pptx 段落标签框长名向左展开+缩字号兜底不裁字。
- [core/app/expand-to-fit+超限提示] 全部文本元素框随字号展开不裁字（.pro scale_behavior=1、.pptx spAutoFit、预览同几何；原文/拼音/英文/下一句/标签）；新增 assessTextFit 全歌评估（整块高+长行宽 shrink 后实际字号），缩到偏小（<44@720）/极小（<32）时预览校验行与导出状态明确五语提示（建议重分页/拆长行/减小基准字号），下一句截断同样提示，不静默。
- [core/PDF乱码转OCR] Illustrator 子集字体无 ToUnicode 的歌谱 PDF 文本层是乱码方框：文本层质量门判定不可用自动转 OCR，随包 poppler-data（cMap/cidToUnicode），CI 冒烟覆盖。
- [app/Google验证码] 搜索遇 Google 验证码弹对话框：打开系统浏览器手动验证/验证后重试/跳过，五语文案+❓注册；浏览器验证状态不回传工具、重试靠同网络地址解封的说明明示。
- [app/字体下拉预览] 每项以该字体本身渲染并附「歌词赞美 Aa 123」样字看中文字形；delegate 只画可见行+字体缓存上限 256 族+固定行高，数百字体滚动不卡。
- [app/字体下拉滚动条] 整窗布局打磨误伤 Qt 内部布局致下拉滚动条宽 0、无拖动条：跳过 qt_scrollarea_* 等内部布局+兜底清零，回归测试锁定。
- [app/段末下一句三档] 段落页新增「段末下一句」下拉：显示下一段首句/不显示/自定义文本，按段落分别设置（tqQtNextLineMode），core resolveNextLineText 预览/.pro/.pptx 共用；旧设置只有自定义文本自动按自定义档，非段末页不受影响。
- [core/.pro崩溃排查净化] 用户报导出 .pro 在 ProPresenter 打开崩溃，本地无法复现真机崩溃；逐字段对照样件口径排查后修全部可疑点：导出入口净化非法 UTF-8/NUL/控制字符（protobuf string 非法 UTF-8 是解析崩溃诱因）、NaN/inf/超界数值钳制（画布/字号/边距/描边/渐变/阴影/滚动/媒体）、wire 层颜色钳 0..1 与宽高钳正、RTF 字号/描边/行距/纸宽钳制。正常输入逐字节不变；回归测试以 NaN/非法字节/负边距导出并回读断言。是否真机不再崩待用户验证，不声称已验。
- [app/字体效果可选] 字体页新增描边/阴影/渐变开关，默认全关；关时预览/.pro/.pptx 都不带该效果（主题效果不强制打开、旧设置载入不被打开），开时用高级设置数值。core 导出默认描边宽改 0。
- [app/菜单分化到模块] 顶部菜单保留；9 个模块页顶部各加就近入口按钮排（导入/校对/拆页/字体/段落/样式/翻译·拼音/分页预览/歌库），触发同一菜单动作、文案勾选态同步、五语+❓覆盖，功能不丢。
- [app/字体下拉首次全量] 启动延后枚举时若抢在空闲填充前首次展开下拉，弹出层显示时同步补齐全部系统字体，首次展开即全量+每项自身字体预览；回归测试断言下拉项数=系统字体总数。
- [app/长操作弹窗反馈] 全面排查更新检查/下载、搜索、导入/OCR、四导出/批量、翻译、歌库同步/中央库、反馈提交/列表、流量查询等长操作入口：统一 beginOpProgress 机制新增非模态弹窗，开始即显阶段+进度+用时+取消，结束显成功/失败/取消+原因，成功自动关、失败保留待关，不再点了没反应或静默失败。排查清单 docs/OP_FEEDBACK_AUDIT.md，五语文案。
- [版本] LYRICTOOL_DISPLAY_VERSION 1.2.0-beta.7，产物 ProPagesTool-1.2.0-beta.7-*，pre-release。❓注册 321->416。
- [未验] Win/Mac 真机（标签色板/快捷键下拉/下一句底部/字体下拉拖动/Google 验证码对话框）、ProPresenter/PowerPoint 渲染、真实网络/云 OCR、ja/ko 母语。

## 1.2.0-beta.6（2026-12-28，验收版 pre-release；启动动画反馈+启动提速）
- [app/启动屏] beta.5 真机「安装完打不开、桌面无图标」后确认程序能启动只是慢且零反馈。新增 StartupSplash（app/startup_splash.*）：main 构造主窗口前立即显示图标+转圈动画（30fps 圆点尾迹）+阶段文案+进度条，MainWindow 构造各段（shell/9 页/菜单/语言）经进度钩子回报并泵帧，主窗口 show 后关闭；LYRICTOOL_NO_SPLASH=1 可关。
- [app/启动提速] 真实启动（钩子在场）时字体全量枚举+下拉填充延到主窗口显示后空闲（构造期仅当前字体占位，搜索先触发同步懒补齐只跑一次）；34 主题缩略图+大预览渲染延后空闲（themeCardsDeferred_ 挡构造期 retranslate 偷跑）；NetworkWatch 改 show 后空闲启动不挡首屏。测试无钩子走同步旧路，断言不变。
- [app/桌面图标] CI 冒烟实证静默安装零快捷方式：CPACK_NSIS_CREATE_ICONS_EXTRA 不执行，真机桌面无图标同源；快捷方式命令改走 CPACK_NSIS_EXTRA_INSTALL_COMMANDS 安装段恒执行。
- [CI/安装冒烟] Windows job 新增 NSIS 静默安装冒烟：/S 安装→断言 exe/ProPagesTool.ico/Qt 运行时→断言桌面或开始菜单快捷方式存在→offscreen 启动已安装 exe 8 秒断言存活→静默卸载。补此前只验 zip 内容、安装/快捷方式/启动零验证的盲区。
- [app/下一句格式+溢出] 显示格式「下一句 → XXXXX」（预览/.pro/.pptx 共用、不重复加前缀）； 长句按估算宽度缩字号塞进框宽、超长省略号截断，预览/.pro/.pptx 共用 fitNextLine；placement 边距钳进画布，绝不溢出。
- [app/拼音开关] 拼音开/关+带调可选联动：拼音关时带调置灰（状态保留），设置载入同步；预览/导出/分页高度全走开关。
- [app/单行居中] 单行歌词整块垂直居中（pptx 去 56s 预留偏移、预览补边距口径同 .pro）。
- [版本] LYRICTOOL_DISPLAY_VERSION 1.2.0-beta.6，产物 ProPagesTool-1.2.0-beta.6-*，pre-release。
- [未验] Win 真机启动屏观感/实际时长/覆盖安装图标、Mac 真机、ProPresenter/PowerPoint、真实网络/云OCR、ja/ko 母语。

## 1.2.0-beta.5（2026-12-25，验收版 pre-release；复审 N1–N5 收口）
- [审计/N1] secret_store 测试 obf 降级由环境变量改编译宏 LYRICTOOL_TEST_ALLOW_OBF（CMake option 默认 OFF）；CI 测试构建开、打包前重配 OFF 重编，生产包无降级代码、环境变量不可触发。
- [审计/N2] 更新包流式落盘加 512MB 上限（超限中止删 .part）、小请求内存上限 16MB；DlState.current 改 QPointer 防 abort 竞态悬垂指针。
- [审计/N3] isSecureOrLocalBase/isLocalHostName/isLocalBase 合并 app/secure_base.hpp 单一来源，删 services/services030 两份副本。
- [审计/N4] buildProBundle title 净化控制字符（<0x20/0x7F→_，./..→Untitled），与 media/poster 同口径。
- [审计/N5] 腾讯 OCR 无 Response/TextDetections 或非数组显式 UnknownError「响应无法解析」，与 EmptyText 区分。
- [测试] batch_a_hardening 补 N4/N5 用例；版本 1.2.0-beta.5，产物 ProPagesTool-1.2.0-beta.5-*，pre-release。架构优化 O1–O5 排后续。
- [未验] Win/Mac 真机、ProPresenter/PowerPoint、真实网络/云OCR、ja/ko 母语。

## 1.2.0-beta.4（2026-12-23，验收版 pre-release；图标修复+深度审计20项）
- [审计/批A高4] pbDecode/zipRead减法判界防溢出、zip条目≤1024总解压≤128MB、rtfParas from_chars无异常、readFileBytes上限文本32/包128MB、inflate stored块64MB上限、probundle媒体名净化、百度凭证POST body、云OCR强制https(localhost放行)、腾讯host动态解析；新增batch_a_hardening_tests负向边界（41套）。
- [审计/批B中8] secret_store DPAPI entropy(dpapi2,旧dpapi1/obf1可读)/Keychain accessible+CF判空/失败不静默降级；备用更新/反馈/ocrPackBaseUrl强制https；OCR 29包钉版SHA-256强校验（tessdata_fast commit 8741641逐包实算）；更新包流式落盘增量SHA-256。
- [审计/批C低8+许可] crc32 constexpr、thread_local rng/atomic counter、RTF代理对、严格UTF-8、Actions钉SHA、package-lock+egress超时、extractall filter/eval vm沙箱、mirror坏编码400、README 41套；新增专有LICENSE+THIRD_PARTY_NOTICES.md。5项架构优化排beta.5。
- [app/单行居中] 单行歌词整块垂直居中（pptx 去 56s 预留偏移、预览补边距口径同 .pro）。
- [版本] LYRICTOOL_DISPLAY_VERSION 1.2.0-beta.4，产物ProPagesTool-1.2.0-beta.4-*，pre-release。
- [未验] Win图标/DPAPI、Mac Keychain/真机、ProPresenter/PowerPoint、真实网络/云OCR、ja/ko母语。
- [app/快捷方式图标] beta.3 真机桌面仍淡粉发白旧 LOGO 图。实证随包 ProPagesTool.ico 与仓库 app/icons/app.ico 逐字节一致（sha256 74f74a63…，16/32/48/64/128 DIB+256 PNG 六条目），beta.3 便携包 exe 内含 256 PNG 条目，源图方案 B 不透明均色 RGB 111,205,213、48px 均色 113,206,214，透明抠图未伤主体；旧 LOGO 图均色 208,211,236 与真机淡粉一致，即桌面仍是旧快捷方式而非方案 B 发白。根源：管理员安装 SetShellVarContext all 时 $DESKTOP/$SMPROGRAMS 指向公共桌面/开始菜单，用户桌面旧 .lnk（图标指向 exe、命中旧缓存）未被 beta.3 删除，同名遮蔽新快捷方式。修：公共桌面（$%PUBLIC%\Desktop）与当前用户桌面/开始菜单（User Shell Folders 注册表，含 OneDrive 重定向）两处都先删旧 .lnk 再以显式 ProPagesTool.ico 重建，卸载同步两处删；CMake 转义经 cmake -P 解析核对与 beta.3 同口径。Win 真机待 beta.4 复验；当前机器可先删桌面旧快捷方式，公共桌面新图标即显现。

## 1.2.0-beta.3（2026-12-22，验收版 pre-release；beta.2 真机反馈修复）
- [app/网络切换] beta.2 真机：软件打开时开/关 VPN 不能实时适应。根源：各 QNetworkAccessManager 长驻连接池复用旧线路 keep-alive、从未启用系统代理配置（系统代理型 VPN 对工具不可见）、无网络变化监听。修：新增 NetworkWatch——启动启用系统代理跟随、接口地址+系统代理结果+QNetworkInformation 指纹 1.5s 轮询（防抖 700ms）、每次发请求前同步核对指纹即时刷新、变化时全部已注册 NAM（搜索/翻译/更新/同步/网络测试）clearConnectionCache/clearAccessCache 并递增网络代号、状态栏明示已切换选线；在途搜索/抓正文/翻译失败且代号已变时同腿重试一次，不沿用旧网络失败。新增 network_watch_tests（假服务端在途断连+模拟切换重试成功）。Win 真机开/关 VPN 待 beta.3 复验。
- [app/缓存失效] 歌词/设置任何变动以当前设置为准：预览渲染缓存 key 补全主题全字段（描边/阴影/渐变/行距等）、阴影角度/半径/不透明度、段落格式、逐字阴影/渐变角/行距、背景图版本、DPR，此前改这些设置可能贴旧图；搜索每次开搜/继续前重读备用/中央基址与 Musixmatch 密钥（改设置不用重启，测试注入优先）；切到拆页/预览等模块前脏输入先保鲜重跑管线，不看旧分页；字体列表缓存 60 秒过期重枚举（新装字体不用重启）。导出保鲜（改词未重跑先重跑、失败不写旧分页）与翻译配置每次现读经核无旧缓存。
- [app/快捷方式图标] beta.2 真机：安装包图标已是方案 B、安装后桌面快捷方式仍旧图。实证 beta.2 便携包 exe 内嵌图标 16–256 全尺寸均为方案 B（app.rc→app.ico 无误）；根源 NSIS CreateShortCut 未给图标参数，.lnk 图标位置为空，Shell 按目标 exe 路径查图标缓存，覆盖安装同路径命中旧缓存。修：随包安装独立图标文件 ProPagesTool.ico（新文件名未被缓存），桌面/开始菜单快捷方式先删旧 .lnk 再重建并显式指向该 ico，文件关联 DefaultIcon 同步改指 ico，安装末尾 SHChangeNotify 广播刷新 Shell 图标缓存。Win 真机待 beta.3 复验；已装 beta.2 的机器可删桌面快捷方式后从安装目录 exe 右键重建，或清图标缓存（ie4uinit.exe -show）/重启资源管理器。
- [app/下拉] beta.2 真机：装饰下拉弹出项全是「...」、字体下拉滚动条太细拖不动。根源弹出层跟随被布局挤窄的 combo 本体宽、项文本被省略（文本/五语翻译本身正常）。修：全局所有下拉按最长项文本给弹出视图设最小宽（180–520，语言切换重算），弹出层可宽于本体；全局下拉滚动条 14→20px、滑块最小高 44px。回归 connection_tests 实测本体压 90px 打开装饰下拉，弹出宽与项矩形均容纳最长项。Win 真机待 beta.3 复验。
- [docs] 仓库根目录 MD 整理：根目录只留 README/CHANGELOG/USER_GUIDE 五语；RELEASE_NOTES_* 移入 docs/release-notes/，其余文档（ARCHITECTURE/COMPARISON/DECISIONS/REBUILD_PLAN/SEARCH_ALIGN/UI_ALIGN/PACKAGING/PLUWEN_UPLOAD_* 等）移入 docs/；README 与相关链接同步更新。
- [app/单行居中] 单行歌词整块垂直居中（pptx 去 56s 预留偏移、预览补边距口径同 .pro）。
- [版本] LYRICTOOL_DISPLAY_VERSION 1.2.0-beta.3（fallback 与测试断言同步），产物名 ProPagesTool-1.2.0-beta.3-*；pre-release，1.1.0 正式版用户不提示升级验收版。
- [docs] README/RELEASE_NOTES_1.2.0-beta.3.md（验收清单+未签名打开方式+未验项）/PLUWEN_UPLOAD_1.2.0-beta.3.md（pluwen 待用户手动）/五语 USER_GUIDE 状态行同步 beta.3。
- [未验] Win 真机：覆盖安装后桌面/开始菜单快捷方式图标、装饰下拉弹出宽度、全局滚动条拖动、开/关 VPN（网络工具）实时切换选线、改歌词/设置实时生效；Mac 真机、ProPresenter 21.4.2/PowerPoint 渲染、真实网络/中央库/翻译与云端 OCR、真实歌谱 OCR、ja/ko 母语校对均未验，待真机验收清单逐项确认。

## 1.2.0-beta.2（2026-12-21，验收版 pre-release；真机反馈修复）
- [export-pro/label对齐样件] 用户定对齐真实样件：slide action label 只在同 cue 有媒体时出现（歌名媒体优先、每页背景媒体其次，文本=媒体名、无颜色字段），歌词页不带段落名 label；段落分组由 Cue 名+CueGroup 名/色/快捷键承载，逐段色只进 CueGroup。样件实测 6 份：5 首仅歌名 cue 有媒体有 label，《读经》4 cue 全有媒体全有 label。
- [app/图标] 真机反馈软件图标不对，LOGO 原图亦不对：重新设计三方案，用户选定方案 B（浅青液态玻璃分页叠页+大金音符+顶部小十字，源图 app/icons/source-icon-b.png 圆角外透明），PNG 16–1024/app.ico/app.icns 全尺寸重生成；窗口/任务栏图标此前从未设置，现 PNG 集经 Qt 资源嵌入、main.cpp setWindowIcon 全尺寸。exe/快捷方式/NSIS/Mac bundle 同源。
- [app/字体下拉] 真机反馈展开无拖拉条：根源 QComboBox::setView 重置 view 滚动策略为 AlwaysOff。字体下拉显式 QListView，setView 后设垂直滚动条常显、横向关闭、按项滚动（滚轮一致），maxVisibleItems 18；下拉弹出层滚动条加宽至 14px、轨道有底、滑块强调色不透明。connection_tests 锁定策略。
- [app/勾选框] 真机反馈勾选状态看不清（显示下一句等）：全工具复选/单选 indicator 加大 16→20px、边框 1→2px 明显色，勾选强调色实底+粗白对勾图（单选白圆点，qrc 资源 :/ui/），悬停/焦点边框变强调色，禁用态区分。此前自定义 indicator 只换底色无对勾。
- [search/网络测试] 备用线路阶段超时 10→30s、搜索备用腿下限 15→30s；百度验证码页识别补全如实报受限。
- [app/颜色与主题] 修真机「字体页选 #aa007f 后分页预览仍白色」：字体页字体/颜色/粗斜/对齐/行距改逐字段手选覆盖，只有改过的字段优先于主题；应用主题保留手选、未手选字段同步主题实际值并在状态栏明示。预览/放大/演示/.pro/.pptx/.probundle/批量当前歌同口径，手选标记持久化；手选纯色关闭文字渐变，高级设置显式开渐变清除手选颜色，避免静默互盖。
- [app/下一句] 下一句位置扩为底部居中/顶部居中/左下/右下/左上/右上六选，持久化并载入回填；预览/.pro/.pptx 共用 core 几何与四边边距，旧值未知回退底部。
- [app/预览编辑] 分页预览可点选逐字、Shift+点选整句，右侧面板改文本/位置偏移/字体/颜色/字号倍率/粗斜，并可逐句逐字设描边色宽、阴影开关色角度偏移模糊不透明度、渐变填充起止色角度、大小写、字距、行距；歌名/歌手同路，段落名行拒绝误改。编辑同步回歌词输入与逐字格式表，预览/.pro/.pptx 同源。限制：.pro 逐字渐变 RTF 取起色、逐字阴影无独立 run 字段，整句完整；.pptx 逐 run 完整。Win/ProPresenter 真机待 beta.2 复验。
- [审计/真机操作路径] 按真机点击组合审计（hidden_files/op-audit-20261221/，A 78/78、B 46/46、C 83/83 真点击 harness）：修整份替换残留上一首、.docx 不能导入（解包抽文本+拖放/对话框过滤器）、粘贴字幕每行一页、只有段落名假歌名页、搜索未预选填入静默、清理开关改后导出旧分页、行尾括号拼音删不掉；拼音/译文开关预览不刷新、翻译翻旧歌、禁用态靠定时器点选无反应、歌库载入预览残留与样式不恢复、分类 id 撞车、空歌词可存库、标签控件不回填、主题/语言勾选不同步；probundle 样式对齐+重入守卫、演示改词保鲜、pptx 主题渐变、反馈回执状态、proTheme 无主题默认导出/改词保鲜/手选样式与逐页主题进生效层/重入守卫/文件名消毒。
- [P1/空歌词导出] core hasExportableLyricPages 统一判定，.pro/.pptx/.txt/.probundle 无有效歌词页返回空；app 入口保鲜后拦截报错「歌词为空」、不写 .part 不覆盖原文件（.proTheme/打印/复制/演示同口径）。新增 p1_empty_ocr_tests。
- [P1/OCR超时] core runCliProcess 统一子进程运行器（Win CreateProcessW+Job 对象、POSIX 进程组），tesseract/Paddle 默认 120s 超时、取消杀进程树、stdout 上限；pdftoppm 启动失败快速失败。
- [app/单行居中] 单行歌词整块垂直居中（pptx 去 56s 预留偏移、预览补边距口径同 .pro）。
- [版本] LYRICTOOL_DISPLAY_VERSION 1.2.0-beta.2，产物名 ProPagesTool-1.2.0-beta.2-*。
- [未验] Win/Mac 真机复验字体下拉拖拉条、勾选框、颜色优先级、下一句六位置、预览逐字编辑、图标 B、OCR 超时 Win 路径、ProPresenter 渲染，待真机。

## 1.2.0-beta.1（2026-12-21，验收版 pre-release；含未发布的 1.1.1+app 层重构批1–4）
- [版本] project VERSION 1.2.0（Mac bundle 数字版本），LYRICTOOL_DISPLAY_VERSION/CPACK_PACKAGE_VERSION/LYRICTOOL_VERSION 显示 1.2.0-beta.1，fallback 同步；compareVersions 剥 -beta 后缀按数字比较并补测试（1.2.0-beta.1>1.1.0、与 1.2.0 相等）。产物名 ProPagesTool-1.2.0-beta.1-*。
- [app/重构批1-4] P0 止血（下一句自递归崩溃/标签背景覆盖分组色/导出旧分页/❓零宽/歌库损坏备份/更新下载超时校验/中央库撤回落盘/长操作重入）；界面结构对齐网页版 9 模块（顶栏+胶囊+底部导出栏、导入三段、字体全量枚举、34 主题缩略图、拆页实时预览、段落标签只标一次、液态玻璃 5 主题+深色档）；贯通与状态（长操作真后台可取消、设置 67 字段单一来源与密钥安全存储、搜索过滤/共识只推荐、中央库状态真实化、译文落盘、批量导出同源、OCR 语言包真实、顶栏网络测试）；细节全覆盖收口。对照表逐行重标 122 项：完整 56、部分 9、缺失 1（.pro6 砍掉）、已写未真机验 56。
- [拼音成组] 逐字锚点、拼音字号与层间隙随中文字号等比（84/100/150 比例恒定）、scale_behavior=1、拼音/英文框高留足下行部、多语整块不溢出不裁不重叠；新增 pinyin_linkage_tests。
- [❓覆盖] 注册 292 处，314 控件 301 装 ❓、13 豁免，新增 help_coverage_tests 逐控件锁定。
- [docs] README/RELEASE_NOTES_1.2.0-beta.1.md（验收版定位+未验清单+未签名打开方式+真机验收清单）/PLUWEN_UPLOAD_1.2.0-beta.1.md（pluwen 待用户手动）/五语 USER_GUIDE 状态行同步。
- [未验] Win/Mac 真机、ProPresenter 21.4.2/PowerPoint 渲染、真实网络/中央库生产/翻译与云端 OCR 真实账号、真实歌谱 OCR、ja/ko 母语校对均未验，待真机验收清单逐项确认。

## 1.1.1（2026-12-17，真机搜索问题修复+实时状态+界面重整）
- [search] 相关性过滤：搜索引擎首页/词典/百科/单字页等垃圾丢弃，候选标题/摘要须含歌名核心（你使一切都更新→一切都更新，简繁/你祢互通比对）或歌手+歌词字样，全过滤不硬留；直连回垃圾自动试备用线路一次。查询变体重试：相关候选不足时你↔祢、简↔繁、引号精确歌名合并去重（401/403/受限不重试、不回退）。相关候选自动抓正文入共识（前 8 个不同域名、凑满 4 份正文停），每来源失败原因实时反馈（来源/域名/HTTP 状态/超时/验证码/登录墙/解析不出正文）界面与日志一致，给换来源/登录/手动打开下一步，新增「查看来源」按钮。Enzonic/DDG 实测该歌回 mulanci/jgospel 等相关候选。
- [app/实时状态] 搜索/抓正文/OCR/翻译/拼音管线/导出/下载更新/同步全长操作：当前阶段、进度百分比或条数、用时、下载速度、成功绿/失败红即时变色；进度条动画、每引擎/每来源差异化状态、暂停停止即时反馈；OCR 后台线程+事件泵送界面不假死。五语提示文案。
- [app/菜单] 全部菜单逻辑分组+分隔线+子菜单（视图主题/缩放/背景、帮助下更新/反馈/OCR/歌库同步），五语同步。
- [library/中央库] 中央共享歌库补上传当前歌（共享同意勾选持久化、字数/体积校验、上传前核对）、同步状态实时反馈（已同步/待上传/冲突/上传中/失败原因）、搜索元数据（专辑/语言/分类/更新时间）与载入；Worker 不支持原地更新/删除/版本历史/上传者身份，对话框如实标注，同名不同词上传新增不覆盖。
- [app/界面] 字体页每控件标签+颜色色块选择器+分组合理宽度+实时预览；样式页 34 主题卡片缩略小样（主题色/字体/装饰渲染）+选中实时预览+装饰与主题关系说明；拆页页分组说明+改动实时分页预览（页数/前几页）+歌词字号单一来源（只引用字体页）；问号紧跟控件、各页数字框/下拉限宽；歌名页跟随 checkbox 截断修复（help-tip 不再清最小宽）；状态栏高度/省略号/悬浮全文。
- [preview/拼音] 预览画布段落名不上屏；装饰 fit 缩小与文字块同步（横线不压拼音、细线非粗条）；拼音逐字槽与中文同槽居中、全行统一字号（长音节决定缩比）、字体回退链整音节绘制不拆字母声调不错位，.pro/.pptx 拼音同口径；无译文不占英文框高。段落名标签只标一次（预览/txt/pptx 同一段落首个分组标、后续不重复，.pro 一组一标签含快捷键/颜色按样件）。
- [test] 新增相关性/变体/该歌样本回归、菜单子菜单/字体色块预览/主题缩略图/拆页预览/中央库假服务器上传重复断言。真机未验：Win/Mac 界面渲染、用户网络正文抓取、中央库生产上传、ProPresenter 导入。

## 1.1.0（2026-12-17，用户五项定案+段落审计补齐）
- [import/OCR] PaddleOCR 随包：PP-OCRv4 mobile 官方权重 RapidOCR ONNX 转换版+ONNX Runtime 1.20.1+自研 CLI，Win/Mac CI 钉版 sha256 校验随包离线可用（包变大，用户接受）；pdftoppm 随包（Win Poppler 24.08 预构建剪枝、Mac 同版源码静态 universal）；PDF 多栏 XY-cut 最多4栏/表格/旋转页还原补强。
- [import/云端OCR] 多家可选自设 API：设置界面教程提示四步、8家预设（自定义/OpenAI/通义/豆包/智谱/硅基流动/Kimi/Gemini）+core 五家契约（generic/百度/腾讯/Google/OpenAI兼容）；连接测试真实请求，状态反馈成功/失败分类/额度（接口未返回不编造）；密钥 Win DPAPI/Mac Keychain/其它平台混淆标注，旧明文迁移。
- [app/教程] 全工具 ❓ 悬浮提示 139 处五语：悬浮/点击问号显示说明窗，离开/关闭收起，点击功能按钮后悬浮提示自动收起。
- [段落] 三层统一单表（29类约400别名）：繁体全表、Rap多语言带编号、后副歌/Dメロ/ラスサビ等别名、前缀修饰 Final Chorus/最后副歌、x2重复、罗马/全角/圈号/英文拼写数字；.pro快捷键同源（Rap R、后副歌 T）。
- [export-protheme] 15页详细示例补全各段落/样式（歌名/拼音译文/段落索引/Rap/经文/倒计时/贴底等）。
- [docs] 说明五语更新1.1.0+翻译14语/九家提供方校正；本机无AI凭据未能AI校对，术语统一校对并注明未母语校对。
- [test] 新增 sections110(711 checks)/ocr110(83)/protheme110 套件。真机未验：Win/Mac CI首跑、Paddle真机识别、云端真实账号、ProPresenter导入。

## 1.0.0（2026-12-17，正式版；用户六项决定见 DECISIONS A15–A20）
- [集成发版] 搜索升级版部署 jksearch-hono（部署 #7，Bing b_algo 块内 h2+ck/a 解码、DDG result__a 任意属性序）：/search-check 两首歌实测 Bing/DDG links 各 10 条非空（Google 0、百度验证码）。镜像应用 tools/enzonic-mirror-app 部署 jksearch-express（/download/<附件名> 流式+Range、/usage-summary 未配 token 如实回 local-estimate 形状），占位路由实测通后代码默认镜像基址 https://jksearch-express.enzonic.dev（off 可关，enzonic_cdn_tests 默认/off 断言，旧下载测试显式 off 隔离）；对照表重算更新。
- [import 任务B] OCR 多引擎接入点：默认快速 tesseract，帮助→OCR 引擎设置可选增强 PaddleOCR（外部命令行+模型目录契约，随包布局 ocr/paddle 或 ocr/bin/paddle_ocr）/云端（端点+模型+密钥独立键，手动选才上传，直连优先、401/403 不回退备用），找不到/未配置/失败自动降级快速识别并在 notice 说明；语言包清单扩到 29 包（随包 chi_sim+eng、27 包可选下载，与 Electron tessdata 实列对齐）；扫描 PDF 渲染 pdftoppm 随包布局优先/PATH 兜底（Qt 无 QtPdf，暂存脚本 tools/ci/stage_pdf_renderer.py+CI 包校验，预构建包未随包），文本 PDF 双栏基础还原（x 坐标分栏先左后右）；五语 USER_GUIDE 校对更新（状态/菜单/OCR·PDF/过时项）。import_tests/services030_tests 相关断言新增；Paddle 模型、云端端点、随包 pdftoppm 真机均未验证，未发版。
- [services 任务D] Enzonic 流量提示+文件 CDN 选线：官方 /v1/usage 须账号 token 不内嵌，工具内双口径显示本月已用/150GB（服务端可选 /usage-summary 汇总优先、无则本地估算明注仅本机），帮助菜单「备用线路流量」+关于对话框，80/90/95% 提醒、>=100% 自动切其它线路；更新选线 GitHub（主）→Enzonic 备用镜像（配置 URL/模板，默认空待镜像包部署核验）→普鲁文→备用模板，sha256 逐腿校验坏包换线，镜像下载记本地累计。CDN 对比表记 DECISIONS A21/A22（R2 需绑卡不选、jsDelivr 不适合大包、数据库存包不选）。新增 enzonic_cdn_tests 离线假服务端；服务端 /usage-summary 与真实镜像包未部署联调，未发版。
- [search/services 任务A] 备用线路默认 Enzonic 搜索网页应用 jksearch-hono（直连优先、/search-check 实测形状、配置可改/off 关闭；现部署版只回元数据，确认引擎可达后直连重试一次、不编造候选，升级服务端源在 tools/enzonic-search-app 未部署）；中央共享歌库默认现有 Worker shared.ckaylechou.de5.net（/search?q= 列表→/song?id= 正文，配置可改/off）；登录后抓取（穷尽直连+备用才提示，系统浏览器登录+手动粘贴 Cookie 仅内存不落盘，无 QWebEngine 务实方案）；共识增量会话+跨语言结构关联（只关联不合并）；更新下载选线 GitHub→普鲁文（分享 id 配置，未配置跳过）→备用模板；反馈主腿现有 Worker /submit（TG/Issues 镜像服务端触发、邮件腿关），不通回退 Issues 预填。新增 search_services_a_tests 离线假服务端；真实 Enzonic/中央库/反馈/pluwen 端点未联调，未发版。
- [i18n] 五语回退链复刻 Electron uiT：请求语→en→zh-CN→key，core 文案表（uiTextIn）与 app 补充表（entryText）一致；themeSuffix 中文空串走通用链回退 en，特判删除。services_tests 新增 en 先于 zh-CN 断言。
- [界面] 液态玻璃真模糊：GlassBackdrop 中央区底把 body 背景（渐变+主题色光晕）经 QGraphicsBlurEffect 模糊+saturate（HSL 饱和度倍率）半分辨率缓存铺底，chrome 卡片/胶囊/按钮半透明层透出模糊层（Qt 无 backdrop-filter 的务实等效）；卡片下高光边、菜单栏 actionbar 半透明。glass_tests offscreen 验锐边模糊/饱和度/主题参数/中央区接入；Win/Mac 真机视觉未验。
- [export-pro] 编排与时间线：默认单个 Master 编排（全部分组）+selected_arrangement（字段 10/11，照 Electron 与 sample-zanmei），支持多编排/分组子集/按名选 selected；timeline（17）默认 duration=300 与 21.4.2 真实样件同形，触发点只写 cues_v2（防两表合并重复触发）、loop/timecode 可写。导入 parseProImport 解析 arrangements（分组名经 Group uuid 解析）/selected/timeline（cues+cues_v2 合并去重、pageIndex 解析）；真实样件只有 selected 无 arrangements 时如实为空。test100_tests 闭环锁定；带触发点无真实样件、ProPresenter 真机未验。
- [版本/文档] 版本号 0.4.0→1.0.0（根 CMake 单一来源，关于/更新检查/产物名/Mac bundle 注入；fallback 定义同步）；RELEASE_NOTES_1.0.0.md、PLUWEN_UPLOAD_1.0.0.md（pluwen 第 9 分享用户手动上传清单）、README/使用说明/关于对话框未签名打开方式写清（Win SmartScreen 更多信息→仍要运行；Mac 右键打开、已损坏 xattr -cr 后右键打开）；DECISIONS 记录用户六项决定（A15–A20）与仓库改名后续（A18）。未发版、未推 GitHub/TG（版本号改动先行）。

## 0.4.0（2026-12-16，pre-release 收尾批）
- [core] 新增 extras040 模块：语义错字建议（移植 semantic-check.js，词表 tools/gen_semantic_wordlist.py 生成 45605 词/107 常用单字，只建议不自动改）、导入 .pro（每页取最大字号段、分组/CCLI/快捷键）、导入 .proTheme 文字样式、zip 读取（stored/deflate/zip64）、.probundle 打包（Media/+PDF/+歌名.pro）、主题形状几何（gen-* 10 主题 1920×1080 设计坐标）、通用形状矩形。依据 Electron proParsePro/impElementStyle/buildProBundle/TQ17_BUILTIN_SHAPES。
- [paginate] 拆页模式 pageBy（both/lines/chars）/mode（section/flow）/labelAsTag，默认口径不变，拆页页控件+持久化。
- [export-pro] 形状元素（通用+主题形状）、逐行 ChildBuild/逐词滚动、下一句、CCLI 写出、段落名颜色/快捷键覆盖、逐页主题样式、字距/段距/边距/大小写/歌名页字号倍率、背景视频每页挂载；每页 action label 写分组名。
- [export-pptx] 形状 prstGeom、主题形状、下一句、逐页主题、字距/段距/边距/大小写/歌名页倍率、文字渐变、背景图进包。
- [app] 高级设置对话框（描边/阴影/渐变/字距/段距/边距/大小写/歌名页单独/形状/逐行/下一句/段落名/转场媒体滚动/CCLI）、逐页主题右键指派、设置预设（保存/应用/删除/新歌默认）、导入 .pro/.proTheme、导出 .probundle、语义建议面板、预览背景视频（Qt Multimedia 循环帧）、演示窗（选屏幕全屏翻页同步）、业务右键菜单、无障碍 accessibleName、高 DPI PassThrough。
- [library] 保存捕获 themes/titlePage/titleStyles 并载入恢复、删分类子树有歌保护、归类入口（按钮+右键）、文件夹导出格式 txt/pro/pptx 可选；样式模板描边/阴影保存恢复；逐字格式补斜体/倍率/字体；字体页改动优先于主题；文件导入与清理并分页读校对六开关、乱码清单明细。
- [docs] 五语使用说明补 0.4.0 并校对翻译目标语言 14 种；README 当前版本 0.4.0；对照表 122 项完整 55→83、部分 35→17、缺失 13→2（登录抓取、.pro6 有意砍掉）、已写未真机验 19→20。
- [test] 新增 test_040（core）与 test_040_app（连接）测试。Win/Mac/ProPresenter/PowerPoint 真机、背景视频播放、演示多屏、高 DPI 真机仍未验；生产路由未改、备用线路/中央库端点默认空。

## 0.3.0（2026-12-16，pre-release 服务批）
- [search] 候选正文抓取：点选/双击 needsFetch 候选抓正文填入（直连优先、备用线路 /fetch 兜底、401/403 不回退、受限来源 Apple Music/LyricFind 提示查看来源）；core extractLyricsFromHtml 正文提取；正文到达重算共识。LRCLIB（直连+备用 /lrclib）、Musixmatch（有密钥才查）、中央共享歌库（基址注入才查、默认空）候选入共识池，真实候选链路离线假服务端验通。
- [translate] AI 多提供方：九家提供方/模型下拉（照 Electron AI_PROVIDERS 顺序与端点，Claude anthropic 鉴权 x-api-key）、默认端点可改、自定义模型名、密钥按提供方本地分存不回显；无密钥优雅降级机翻（Google 直连/MyMemory 兜底）。
- [library] GitHub 同步入口（歌库页/帮助）：PAT 本地存、手动建私有仓、library-index.json+单歌文件推送/索引拉取、歌词哈希去重、冲突保留双方、删除不同步，只歌库；中央共享歌库入口（搜索填入，端点默认空）。
- [import] OCR 补包：语言包目录随包清单（简体+英文随包，繁/日/韩等 12 包可选下载钉版 tessdata_fast）、扫描 PDF 自动转 OCR（pdftoppm 渲染逐页识别，缺工具如实报错，加密不转）、Mac gif 先转码 png 再识别。
- [services] 更新自动下载：GitHub 检查后下载附件并校验同名 .sha256（校验不过不落盘）、备用下载模板注入点默认空；反馈回执/列表：本地待提交回执+Issues 状态刷新、双击打开。
- [shell] 文件关联/双击打开（命令行参数、Mac QFileOpenEvent、NSIS ProgId 注册、Mac Info.plist 文档类型）；崩溃恢复/草稿（输入防抖落 draft.json、启动恢复）；打印（文件菜单 QPrintDialog、打印到 PDF）。
- [test] 新增 services030_tests（82 checks，离线假服务端），全量 ctest 22/22。版本 0.2.0→0.3.0。对照表 122 项：完整 45→55、部分 36→35、缺失 22→13、已写未真机验 19 不变。真实搜索/翻译/GitHub/中央库接口只冒烟不声称生产可用，备用线路默认空、生产路由未改；Win/Mac/ProPresenter 真机仍未验。

## 0.2.0（2026-12-16，pre-release 界面批）
- [界面] 逐模块布局对齐 Electron：导航胶囊加流程步骤序号；导入歌名/歌手同行；校对六开关两列胶囊网格；拆页参数同行+整块入画布说明；样式 34 主题网格排布。offscreen 逐模块截图留档 docs/screenshots-0.2.0/（9 张）。
- [预览] 所见即所得画布 PreviewCanvas：按导出同一几何（fitBlock+fitDecorationCentered）画主题文字色/字体/粗斜/描边/阴影/渐变、装饰图形、预览背景图（可选/清除/持久化）、逐字拼音居中于每字正上方、译文紧贴；左页列表+右主预览铺满，双击页列表或「放大查看」弹层放大（可翻页），预览缩放百分比。
- [菜单] 空项补齐：歌词（清理并分页/智能清理/谱面过滤/智能整理/复制分页文本/保存到歌库/载入示例）、编辑（撤销/重做/剪切/复制/粘贴/全选/查找/查找替换，带快捷键）、文件最近文件子菜单与 .proTheme 导出、视图预览缩放/全屏（F11）、帮助使用说明/运行日志/关于。菜单动作按 objectName 五语重译，新增 41 条 qt.* 五语文案。
- [设置] 自动落盘：设置/歌库/模板/最近文件变更防抖 800ms 自动保存，关窗保存；窗口大小/位置/最大化记忆恢复。
- [导入] 拖放导入（文本/字幕/图片/PDF/歌库 json 拖进窗口）；最近文件 10 条记录导入/导出并持久化。
- [编辑] 查找替换对话框（查找下一个回绕、替换一处、全部替换计数）。
- [测试] 新增 ui020_tests（菜单/画布/自动落盘/拖放/最近/窗口记忆/查找替换/对话框/截图），全量 ctest 21/21。版本 0.1.2→0.2.0。对照表 122 项：完整 33→45、部分 39→36、缺失 31→22、已写未真机验 19 不变。真机（Win/Mac/ProPresenter）仍未验，不假装。

## 0.1.2（2026-12-16，pre-release 补丁）
- [打包] 真机反馈修复：桌面图标太淡（浅色液态玻璃白底洗白）→ 深蓝圆角底衬+LOGO 内嵌增强对比，Win .ico/Mac .icns/NSIS/快捷方式全更新，白底桌面模拟核对；去 native 字样：产品名/窗口标题/快捷方式/安装显示名统一 Pro Pages tool，exe `Pro Pages tool.exe`、Mac `Pro Pages tool.app`，资产改名 ProPagesTool-0.1.2-*（更新检查按平台后缀匹配旧名兼容），仓库名不变；0.1.0 设置/歌库/模板自动迁移、旧快捷方式删除。版本 0.1.0→0.1.2。
- [段落] 段落识别全表（主歌/副歌/桥段一~九、预副歌/前副歌/副歌预热、结尾/尾句/尾奏、独唱/合唱/说唱等中英结构，【】[]()：写法），段落名不进歌词不上屏、每页分组正确；.pro 分组颜色+快捷键（主歌A/主歌二S/主歌三D/副歌C/桥段B/预副歌P/结尾O等）；《祢使一切都更新》结构回归测试。
- [字体] 字体列表本地化显示名（微软雅黑/宋体/黑体/楷体/仿宋/等线等中文名，内部导出仍英文 family），过滤 standard xx_xx/符号字体/@竖排变体，中文常用字体置顶；core font_names 模块+测试断言。

## 0.1.0（2026-12-16，pre-release 测试版；D3 正式号段待用户另定）
- [release] Phase 0–5 全部完成发布 0.1.0 pre-release：Win NSIS+便携、Mac universal zip 挂本仓库 Releases；发版前全量 ctest 20/20；四语使用说明补齐；首启画布向导、搜索/翻译真实接线。真机项（ProPresenter/Win/Mac 安装）如实标待验，见 RELEASE_NOTES_0.1.0.md。
- [search] 搜索真实 transport 接线（2026-12-16）：依据
  ARCHITECTURE §6/§9（直连优先、备用线路兜底、401/403 不回退、
  生产端点不写死）与 SEARCH_ALIGN 四态口径；URL 照中转 worker
  ENGINES（worker.js L335-350）+ Electron 直连（index.html
  L5860/L5940），查询加「 歌词」，浏览器头照 BROWSER_HEADERS
  （worker.js L53-66）。新增 app/search_client.hpp/.cpp
  （Qt Network 同步 transport：完整浏览器头、15s 整腿超时、
  重定向、charset/GB18030 解码；响应喂 core parseSearchHtml
  四态，Blocked 记 restricted、干净 Empty 不算受限；备用线路
  注入点默认空，可经环境变量 LYRICTOOL_SEARCH_BACKUP_BASE /
  QSettings tqQtSearchBackupBase 注入基址，形状
  {base}/web?q=&engine= JSON，绝不写死生产端点）。
  界面（mainwindow_import）：默认注入真实 transport；结果列表
  （来源/标题/片段，推荐加 ★）、共识高亮推荐（csRec 文案+
  lineMarks 待核对行高亮，只推荐不覆盖）、填入所选/填入推荐
  （无正文候选不拿片段冒充）、停止/暂停/继续接 core 状态机
  （wmSearch* 文案，阶段边界生效）；受限提示沿既有口径
  （候选<3 且受限才提示）。i18n_bind 新增 7 条 qt.search* 五语。
  测试：新增 tests/test_search_net.cpp（标签 search/connection；
  本地假服务端验直连解析/浏览器头/5xx 走备用/401 不回退、
  四态映射、界面呈现与暂停/继续/停止；真实冒烟经
  LYRICTOOL_SEARCH_SMOKE=1 开关、默认跳过不进 CI）。
  独立构建目录 build-searchnet，ctest -L 'search|connection'
  4/4（connection/translate/search_net/search）。
  本机直连冒烟两轮（查询「如鹿切慕溪水 赞美之泉 歌词」）：
  百度 200/8 条→200/0 条（不稳定，第二轮空结果未判受限）；
  Bing 首轮 302 后 15s 超时→第二轮 200/10 条但首条无关
  （机房 IP 软拦，同中转注释预判）；DuckDuckGo 两轮 200/5 条
  相关结果；Google 两轮 200 受限（拦截页，0 条）。
  未验：Win/Mac 真机、住宅 IP 下 Bing/百度稳定性、备用线路
  真实端点（默认空、生产路由未定案）、候选正文抓取
  （needsFetch 点开抓正文未接）、共识在真实候选（无正文）下
  的推荐呈现。未推 GitHub、未发 TG、未动生产路由。
- [canvas] 首次使用设置画布屏幕（2026-12-16 用户追加）：无画布
  记录（tqQtCanvasW/H）时首启弹向导选输出屏幕——预设 1280×720/
  1920×1080/2560×1440/3840×2160/1024×768(4:3) + 自定义宽高
  （宽 320–7680、高 240–7680、宽高比 1:4–4:1 校验，不合理不关
  对话框）；说明画布跟输出屏幕走、字号按画布高缩放（代码实际
  基准歌词 84@720、126@1080，文案数字由 zhBaseSize 现算）。
  选择即落盘 settings.ini，已有记录不弹；之后在分页预览页
  「画布屏幕设置」改（同一对话框）。core 单一来源
  layout_const（CanvasSize/预设/校验/parse/format/缩放）+
  settings 键与 KV helper（同步 Settings.canvasSize）+
  ProOptions/PptxOptions.setCanvas。预览整块校验/装饰、歌库
  文件夹导出、.pro 画布与字号、.pptx 比例、.proTheme 画布与
  生效字号全按所选画布重算（此前 app 导出/预览写死 1280×720，
  core 本已参数化）；.txt 不涉尺寸、三档一致。main 启动接
  loadSettingsNow + maybeShowCanvasSetup。五语文案 14 键进
  i18n_bind 补充表、按钮/当前画布标签随语言重译。新增
  tests/test_canvas.cpp（标签 canvas）：首启弹出/选择保存/
  已有不弹/自定义校验/720·1080·4:3 三档 .pro 画布+字号、
  .pptx 比例、.proTheme 画布、装饰不出画布、五语。验证
  （build-canvas，Release）：ctest -L canvas 1/1 +
  connection_tests 1/1 + settings/decoration 2/2，
  ProPagesToolNative 编译通过。未验：Win/Mac 真机首启向导
  渲染、ProPresenter/PowerPoint 真机打开各画布导出。
- [translate] 翻译真实接线补齐（2026-12-16）：依据 ARCHITECTURE
  §6/§9 网络口径、Electron AI_LANG_NAMES 14 种目标语言与
  googleTranslate/mymemoryTranslate 形状（translate_client.hpp
  文件头核实记录）、core settings 密钥拒绝落盘口径。目标语言下拉
  （en/ja/ko/zh-TW/zh-CN/es/fr/de/ru/pt/it/ar/he/el，单一来源
  TranslateClient::targetLanguages）真正贯通 translateCurrent
  （原写死 en）；译文呈现到可编辑译文区，用户点「填入译文行」才写
  Line.translation（行数不一致拒绝填入、原文不静默覆盖，en 首字母
  大写），填入后 repaginate 进预览/导出。可选 API 密钥密码框入口：
  只存 QSettings 独立键 tqQtTranslateApiKey（不进 settings
  snapshot/KV 白名单、不写日志、不回显明文，保存后清空输入框，
  本地文件收紧权限；QSettings 非加密保险库如实说明）；备用线路
  基址注入点 env LYRICTOOL_TRANSLATE_BACKUP_API / QSettings
  tqQtTranslateBackupApi，默认空（生产路由未定案不填）。线路复核：
  AI 已注入且有密钥时直连优先、仅网络错误/超时/5xx 走备用线路；
  无密钥/未注入 AI 时优雅降级走无密钥机翻 Google gtx 直连优先、
  MyMemory 兜底（MyMemory HTTP200+responseStatus>=400 不当译文）；
  401/403 与其余 4xx 明确拒绝不回退。改文件：
  app/translate_client.hpp/.cpp、app/mainwindow.hpp、
  app/mainwindow_translate.cpp、app/i18n_bind.cpp（19 条 qt.*
  五语文案）、app/mainwindow_i18n.cpp、tests/test_translate.cpp、
  tests/test_connection.cpp。验证：独立构建目录 build-translate2，
  ctest -L 'translate|connection' 3/3 通过（translate/connection +
  并行 search_net 同标签；离线假回复验所选语言 tl 参数、译文
  呈现/填入/行数拒绝、密钥独立键隔离与清除、机翻兜底与不回退）。
  未验：Google/MyMemory/AI 真实接口联调、Win/Mac 真机渲染；
  未推 GitHub、未发 TG、未动 Electron/生产路由、未发布 Release。
- [docs] 全量审计汇总 + 真机验证包整理（2026-12-16）：只写文档、
  不改代码。新增 DECISIONS.md（用户决策清单：已决定 A1–A10 附依据，
  含仓库 kaylechou/propresenter-lyric-tool-native 已建、CI 双绿、
  OCR CI 接线定版、ocr/ 不入仓、生成脚本入仓、反馈走 Issues、
  设置 tqQtVersion 已落地、C1/C2/C4/C6/C7 与 C3 分文件已落地；
  未决定 16 项逐项现状/选项/建议/影响，含版本号/首发时机/发版渠道/
  语言包扩包/四语说明时机/更新备用线路基址/C3 页面类/C5/C8/C9/
  C10/C11/proTheme application_version 与 15 slide 口径/.inc 版本戳/
  证书签名）。新增 VERIFY_PACKAGE.md（samples 15 份索引引用
  samples/验证清单.md 逐份细节、GitHub Actions artifact 下载指引
  与 14 天保留、Win NSIS+便携/Mac .app zip 未签名打开方法、
  验证顺序、拍照回传要点；不打包二进制、不发 TG）。
  修正 RELEASE_CHECKLIST.md 过时勾选：头部状态口径关闭
  「待建仓后/待 CI 首跑」；第 1 节 ocr/ 入仓改已决定不入仓；
  第 2 节补含 OCR 双绿版 artifact 体积（首跑体积为含 OCR 前）；
  第 3 节 NSIS/便携/Mac 生成改 CI 已实跑、待真机安装启动，
  .sha256 与包内命名改待解包核对；第 5 节 OCR 冒烟删
  「待 CI 首跑」矛盾措辞；第 6 节 rc.exe 改 CI 已编译通过；
  第 8 节 CI 两 job ctest 改已双绿勾选；第 10 节注明
  RELEASE_NOTES_0.1.0.md 草稿「OCR 待 CI 验证」措辞已过时、
  发布前须更新；待决定汇总节 1–9 全部重写为已决定/未决定 16 项
  并指向 DECISIONS.md。无代码改动，未跑 ctest（文档变更不涉
  构建）；未推 GitHub（父级统一推）、未发 TG。未验：Win/Mac/
  ProPresenter/PowerPoint 真机（验证包已整理，待实机执行）。
- [ocr-ci] OCR 随包进 CI 双绿（2026-12-16，run 49770991743）：
  Win 官方 tesseract 5.5.3 安装包解压 + PE 导入闭包剪 DLL
  （55→33，ocr 未压缩 55,317,868 B；zip 45,784,125 B、NSIS
  35,301,230 B）；Mac 钉版源码逐架构静态构建+lipo universal
  （ocr 未压缩 19,375,114 B、zip 38,302,608 B）；tessdata_fast
  chi_sim+eng 钉 commit、许可随包；包校验断言 ocr 非空/路径/
  执行位/签名，包内副本真 OCR 读 HELLO。artifact：Win
  80,831,009 B、Mac 38,161,313 B。未验：Win/Mac 真机安装与
  真实歌谱 OCR、Mac Intel 切片实跑。
- [clean] 清理逐行管线性能优化（2026-12-16）：依据 perf-stability
  基准（12000 行 cleanLyrics 约 1.06s、约 90–115µs/行线性高常数）与
  gprof profile（vector 重分配 29%、lowerU 整行拷贝小写 21%、
  decodeUtf8 17%、startsWith 7%；无 std::regex，热点是逐行反复
  decode/拷贝）。只改 core/src/clean.cpp、行为不变：contains/
  startsWith/findSub 原地逐码点比较（ci 现折 lowerCp）+ needle 栈缓冲
  解码，免整行拷贝/lowerU；标签词表 113 词与 markerClass/markerLang
  词表预解码一次 + isLabelLine 首码点快速拒绝；本地 toU reserve 一次
  分配、toS 精确长度 encode（无效字节口径同 utf8.cpp）；trimJs/
  normalizeLineWs/fixHanSpaces/stripBracketPinyin 规范 UTF-8 快路径
  （非规范输入走旧 decode 路径）；isChordLine/isSheetInfoLine/
  isGibberishLine/isNotationLine 单次 decode 复用、断句改码点区间、
  静态字符集、joinStr/splitLinesNorm 切片与 reserve、cleanLyrics
  逐行判定结果缓存。验证（独立构建目录 build-cleanperf，Release，
  同机同输入 perf_bench 大文本 12000 行）：cleanLyrics
  1045.8→50.2ms（87.7→5.2µs/行，中位 7 次）、organizeLyrics
  1364.5→42.3ms、organizeSheetLyrics 1359.9→90.9ms；三入口输出
  字节数与 FNV 哈希优化前后一致。ctest -L 'clean|connection' 6/6
  （clean_align 217 checks 0 failures，断言未改）+ -L core-smoke
  1/1；fuzz clean 批 14 例 0 fails。未验：Win/Mac 真机构建（纯
  core C++17、无平台代码）；findChorus 大输入 join 键未动（不在
  本基准路径，重复段推断大文本另议）。
- [services]/[release-draft] 更新/反馈接线准备 + 0.1.0 发版说明草稿
  （2026-12-16）：依据 ARCHITECTURE §6/§9 网络口径（直连优先、备用
  线路兜底、401 不回退、生产端点不写死 core）与本仓已建
  kaylechou/propresenter-lyric-tool-native。core services 新增纯函数：
  defaultUpdateRepo/defaultUpdateConfig（默认仓库、备用基址注入）、
  UpdateConfig.platform + selectReleaseAssetUrl（平台附件优先、无匹配
  退首个兼容旧行为）、parseUpdateReleaseJson（checkForUpdate 与 app
  异步共用同一解析口径）、buildGithubIssueUrl/buildFeedbackIssuePayload
  （[分类] 标题前缀、版本/平台/语言页脚、RFC3986 编码；contact 不进
  公开 Issue，隐私优先；app 内无 token 不 POST API）。app 新增
  mainwindow_services.cpp：帮助菜单检查更新走异步 Qt Network（不阻塞
  UI、防连点、15s 整腿超时，状态栏报新版+版本+发布链接/已最新/失败），
  版本单一来源 CMake PROJECT_VERSION 经 LYRICTOOL_VERSION 编译定义
  注入（fallback 0.1.0-dev），备用线路基址经环境变量
  LYRICTOOL_UPDATE_BACKUP_API / QSettings 键 tqQtUpdateBackupApi 注入
  （默认空）；意见反馈对话框（分类/标题/描述/可选联系方式，校验不过
  保留输入）组装 Issue 预填 URL 经浏览器打开。i18n_bind 新增 16 条
  qt.* 五语文案。测试：test_services 新增默认配置/平台附件/发布解析/
  Issue URL 编码（中文/换行/&/#）/校验门/联系方式排除断言，
  test_connection 新增版本/objectName/反馈对话框构造断言（不打开
  浏览器）；独立构建目录 build-services 全量构建通过，
  ctest -L 'services|connection' 3/3（services 6042 checks 0 failures，
  connection/translate 同过）。[release-draft] 新增
  RELEASE_NOTES_0.1.0.md 草稿（未发布）：0.1.0 测试版版本号提案、
  功能摘要、产物命名、未签名打开说明（Win SmartScreen/Mac
  Gatekeeper+xattr）、OCR 待 CI 验证措辞、已知未验证项、反馈走
  Issues、检查更新说明；RELEASE_CHECKLIST 第 4/7/10 节状态同步
  （接线已备、版本草稿待用户、反馈渠道已备）。未验：Win/Mac 真机、
  ProPresenter/PowerPoint/WPS 真机、搜索/翻译真实接口、OCR 真实
  歌谱、更新真实端点（首个 Release 后才能端到端验）、反馈预填页
  真机打开形态；未发版、未推送。
- [ocr-ci] OCR 随包进 CI 产物（2026-12-16）：依据 OCR_PACKAGING.md
  布局与 resolveTesseract 解析（Win ocr/tesseract.exe+DLL、
  Mac Resources/ocr/bin/tesseract）、用户钉版（tesseract 5.5.3
  官方 Win 安装包资产、tessdata_fast commit 8741641…）。
  改动：workflow 两 job 在 configure 前生成 ocr/（actions/cache
  按脚本+workflow 哈希缓存，冒烟不跳过）——Win 解压官方安装包
  （7z 优先、静默安装兜底，大小断言 26,573,224 B）取 exe+DLL；
  Mac 因 Homebrew bottle arm64-only 改钉版源码逐架构静态构建
  （leptonica 1.87.0 + libpng 1.6.44/libjpeg-turbo 3.0.4/
  libtiff 4.7.0/libwebp 1.4.0，SIMD 关）lipo universal，
  无 dylib/rpath；双平台抓 chi_sim+eng（sha256 打印 CI 日志，
  待首跑回填文档）与 LICENSE-tesseract/leptonica/tessdata
  （编解码库许可证 best-effort）。新脚本 tools/ci/ 四件
  （build_ocr_windows.ps1/build_ocr_macos.sh/fetch_ocr_data.py/
  make_ocr_smoke_image.py）。app/CMakeLists.txt：Mac ocr 落点
  MacOS/ocr 改 Contents/Resources/ocr、USE_SOURCE_PERMISSIONS
  保执行位、install 顺序 ocr→ad-hoc 签 ocr 二进制→macdeployqt
  封存 bundle。.gitignore 加 ocr/（CI 生成、不入仓）。
  CI 校验：--version/--list-langs/HELLO 真 OCR 冒烟（源码树与
  解压包内各一遍）、zip 内 OCR 件逐个非空、Mac 执行位+双架构+
  签名校验、产物与 ocr 体积打印。文档同步 OCR_PACKAGING.md
  （CI 生成节/未验证项）、PACKAGING.md、RELEASE_CHECKLIST.md §5。
  本机验证：YAML 解析、bash -n（脚本+workflow 内嵌）、python
  编译与包校验逻辑假包模拟（正/负例）、独立构建目录
  build-ocrci configure 成功且 ocr install 规则生成核查、
  同一 install 规则最小工程实测执行位保留（假 ocr 已删；
  本机全量构建未跑）；pwsh 本机无、只做人工语法核对。未验：
  CI 首跑（Win 解压形态、Mac 交叉静态构建、抓取与冒烟）、
  Win/Mac 真机与 Intel 切片实跑；已知缺口 Mac gif OCR 不支持
  （未编 giflib）。未推送。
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
