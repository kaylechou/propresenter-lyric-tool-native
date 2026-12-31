# 转歌词工具 — Pro Pages tool

把歌词整理、分页，导出 ProPresenter / PowerPoint 可用的文件。
Qt 6 / C++17 原生桌面版，Windows + macOS，与 Electron 版功能对齐（基线 1.8.1）。

> 主线说明：Qt 版为主要版本；此前 Electron/网页嵌入版仅作为功能补缺的对照参考仓库。软件显示名统一 Pro Pages tool，GitHub 仓库名 propresenter-lyric-tool-native 暂保留；待 Qt 版确定可用后仓库去掉 native、网页版仓库加「网页嵌入版」标识（改名时同步更新检查/反馈/Release 链接并核旧链接重定向，见 docs/DECISIONS.md A14）。

**当前版本：1.2.0-beta.9（Qt 原生版验收版，pre-release，真机验收后定正式版）**

## 下载

在 [Releases](../../releases) 下载 1.2.0-beta.9 产物（每个产物附同名 `.sha256` 校验文件；file.pluwen.com 第 9 分享为镜像，由用户手动上传，清单见 [docs/PLUWEN_UPLOAD_1.2.0-beta.9.md](docs/PLUWEN_UPLOAD_1.2.0-beta.9.md)，本版发布时 pluwen 尚未同步）：

- Windows 安装版：`ProPagesTool-1.2.0-beta.9-windows-x64.exe`（NSIS，未签名，SmartScreen 点「更多信息」→「仍要运行」）
- Windows 便携版：`ProPagesTool-1.2.0-beta.9-windows-x64.zip`（解压即用，exe 与同目录文件不要拆开；首次运行同样 SmartScreen 放行一次）
- macOS：`ProPagesTool-1.2.0-beta.9-macos-universal.zip`（Intel / Apple Silicon 通用；未签名，拖到「应用程序」后右键打开，提示已损坏在终端执行 `xattr -cr "/Applications/Pro Pages tool.app"` 后再右键打开；最低 macOS 12，beta.8 Mac 包实际门槛 macOS 15 请升级本版）

发版说明见 [docs/release-notes/RELEASE_NOTES_1.2.0-beta.9.md](docs/release-notes/RELEASE_NOTES_1.2.0-beta.9.md)（含未签名打开方式、已知未验证项与真机验收清单）。

开发构建在 [Actions](../../actions) 的每次运行产物（artifact）里，保留 14 天。

## 界面

| 活力粉青 | 液态玻璃 | 科技冰蓝 |
|---|---|---|
| ![活力粉青](docs/screenshots/theme-vibrant.png) | ![液态玻璃](docs/screenshots/theme-glass.png) | ![科技冰蓝](docs/screenshots/theme-ice-blue.png) |

5 个界面主题、五语界面（简体/繁体/English/日本語/한국어）。

## 当前版本功能

- **导入**：文本/字幕（txt/md/srt/vtt/lrc/ass，多编码）、随包 OCR（简体+英文，繁/日/韩等语言包可选下载）、扫描 PDF 自动转 OCR、双击文件打开、草稿自动恢复；全网搜索歌词（候选抓正文填入，LRCLIB/Musixmatch/中央库多来源共识推荐只推荐不覆盖）。
- **校对**：谱面清理六开关+三入口、转简体/转繁体（祢繁简一致）。
- **拆页**：自动分页，整块入画布；段落标记分组。
- **字体/段落**：系统字体枚举、字号/颜色/粗斜/对齐/行距；逐段/逐句/逐字格式，含歌名/歌手逐字。
- **样式**：34 个幻灯片主题、装饰随字号与整首最长行统一缩放、防溢出自动缩字号；样式模板保存复用；歌名页可选择跟随/不跟随最长行规则，字体/渐变/描边/阴影/滚动与歌词页同步。
- **翻译·拼音**：逐字拼音一一对应（带调可选，默认带调）；AI 翻译九家提供方/模型选择、端点可改、密钥按提供方本地存，无密钥降级机翻。
- **分页预览**：所见即所得画布（主题/装饰/背景图/逐字拼音/译文紧贴，与导出同一几何），页列表双击放大、缩放，整块入画布校验。
- **歌库**：多级分类、简繁变体搜索、文件夹导出；GitHub 手动同步（建仓/推送/拉取、冲突保留双方、删除不同步，只歌库）与中央共享歌库入口；与 Electron 版歌库 JSON 互通。
- **服务**：更新检查+自动下载 sha256 校验、反馈回执/列表、打印歌词。
- **0.4.0 收尾**：预览背景视频（循环播放、随导出）、演示窗（选输出屏幕全屏翻页）、主题形状几何、描边/阴影/渐变/字距/段距/边距/大小写高级设置、歌名页单独字体、逐页主题、通用形状/逐行显示/下一句、设置预设、.pro 转场/媒体/滚动/CCLI 入口、导入 .pro/导入主题样式、导出 .probundle、语义错字建议（只建议不自动改）、拆页模式（按字数/行数/连续排满/段落名标签）、歌库保存捕获主题/删分类保护/文件夹导出格式可选、业务右键菜单、高 DPI、无障碍。快捷键：Ctrl+O 导入、Ctrl+S 保存到歌库、Ctrl+Enter 清理并分页、Ctrl+F/H 查找替换、F5 演示、F11 全屏、F1 使用说明。
- **1.1.0**：五语回退链复刻 Electron（请求语→en→zh-CN→key）；液态玻璃真模糊（中央区底 QGraphicsBlurEffect 模糊+saturate，界面外壳半透明层透出）；.pro 编排（Master/多编排+selected）与时间线（duration/触发点/loop/timecode）写出与导入。
- **1.1.0**：PaddleOCR 模型随包离线识别（PP-OCRv4 ONNX 版）；云端 OCR 多家自设 API（教程提示/连接测试/真实状态与额度反馈，密钥受保护存储）；全工具 ❓ 悬浮教程提示（139 处，五语）；段落识别三层统一+繁体全表+Rap 多语言+后副歌/前缀修饰/x2；.proTheme 15 页详细示例；pdftoppm 随包、PDF 多栏/表格/旋转还原。
- **1.1.1**：搜索相关性过滤（丢搜索引擎首页/词典/百科垃圾）+查询变体重试（你↔祢、简繁、引号精确）+相关候选自动抓正文入共识，每来源失败原因（域名/HTTP/超时/验证码/解析不出）界面与日志一致并给下一步；全长操作实时状态（阶段/进度/用时/速度/成功失败变色，OCR 后台线程）；菜单分组子菜单五语；中央共享歌库上传当前歌+同步状态（已同步/待上传/冲突，接口不支持原地更新/删除/版本如实标注）；字体页标签+色块+实时预览、样式主题卡片缩略图+选中预览、拆页分组+实时分页预览+字号单一来源。
- **1.2.0-beta.8（验收版）**：所有颜色改色板可选（字体/段落/下一句/预览逐字/高级描边阴影渐变歌名形状统一预设色板+自定义取色+hex保留三路同步）+字体大小下拉（36–200 十三档）+滑杆与数值框同步+歌名字体下拉（自身字体预览、跟随歌词字体首项）+Google 验证码 200 拦截修复弹窗+段末下一句自定义框启用修复+预览页 14 入口网格防溢出+弹窗不抢焦点/高级保存回同步/快捷键冲突明示/下一句描边跟随开关/PDF 质量门收紧/字体 60 秒重枚举/就近按钮 enabled 同步+高级设置分组标题+滚动文本可选对象（歌词/歌名/下一句/段落标签/自定义提示，速度方向重复淡化可选）+异常净化全覆盖（.pro/.pptx/.proTheme/.txt 共用净化：逐字 NaN/非法字符/zhSizeScale 卡死/CCLI/alignment/lineHeight/shape/画布比例/装饰钳制/fontName 去空格，边距段距进 fitBlock）+ProPresenter 21.4.2 对齐（ApplicationInfo/空壳字段/显式 0，不考虑 7.16）。含 beta.7 全部内容。Win/Mac/ProPresenter 真机待复验。
- **1.2.0-beta.9（验收版）**：整合审计 P0+P1 修复（大小写变换字段、色板同步、操作不跳页、渐变/手选色一致、预览/逐字字体字号可选、小窗不溢出、长操作弹窗、混排拼音锚点、pptx 非法字符、proTheme 渐变、坏 PDF 不转 OCR、空歌词守卫、字号过小提示、字体重枚举、fallback 版本、取消 QPointer）+三项决定（默认歌词 100/歌名 120·115、拼音/英文描边可选默认关、分组主歌1/2/3 对齐样件）+滚动按页/滚动文本分页、启动进度百分比、预览编辑框加大、检查更新含 beta+安装包修复（Mac 最低 macOS 12、VC 运行库与 LICENSE 随包、卸载清理 OpenWithProgids、CI 硬断言）。ctest 45 套件、❓注册 456。含 beta.8 全部内容。真机未验，详见 CHANGELOG。
- **1.2.0-beta.7（验收版）**：段落标签差异化配色（主歌/副歌/桥段/预副歌/前奏/间奏/尾声等每类不同色，预设色板下拉+自定义取色+色值框，逐类可改；分组快捷键下拉可选默认/无/A–Z；预览/.pro 分组色/.pptx 页角标签一致，旧单一背景色迁移为未知段落回退）+下一句底部防裁切（框高随字号、整框钳进画布）+全部文本 expand-to-fit（框随字号展开不裁字，缩到影响观感时预览/导出明确提示需重分页）+PDF 子集字体无 ToUnicode 乱码自动转 OCR（随包 poppler-data）+Google 验证码手动过（打开系统浏览器验证后重试/跳过）+字体下拉滚动条修复+每项以该字体渲染附中文样字预览+首次展开即全部字体+段末下一句三档（下一段首句/不显示/自定义）+.pro 导出净化（非法 UTF-8/NaN/超界值钳制，崩溃排查）+字体描边/阴影/渐变开关默认关+菜单功能分化到各模块就近入口（菜单保留）+长操作弹窗反馈（更新/搜索/导入/OCR/导出/翻译/同步/反馈进度与结果弹窗，失败不静默）。含 beta.6 全部内容。Win/Mac/ProPresenter 真机待复验。
- **1.2.0-beta.6（验收版）**：启动屏动画反馈（图标+转圈+阶段文案+进度条，构造前立即显示）+任务栏图标修复（资源显式注册+ico 兜底+固定 AppUserModelID）+启动提速（字体全量枚举/34 主题缩略图延到主窗口显示后空闲填充、网络监听不挡首屏）+CI 加 NSIS 静默安装/快捷方式/启动冒烟。含 beta.5 全部内容。Win/Mac/ProPresenter 真机待复验。
- **1.2.0-beta.2（验收版）**：真机反馈修复（图标 B、字体下拉滚动条、勾选框、手选颜色优先主题、下一句六位置、预览逐字逐句+描边阴影等字体项、备用线路超时/百度验证码、真机操作审计 23 类、.pro label 对齐样件）+P1 两项（空歌词导出拦截、OCR 子进程超时/取消）。Win/Mac/ProPresenter 真机待复验。
- **1.2.0-beta.1（验收版）**：含未发布的 1.1.1 全部改动+app 层重构批1–4（P0 止血/界面结构对齐网页版 9 模块/贯通与真实状态/细节全覆盖）+拼音成组联动（逐字锚点、字号间隙等比、展开以适应文本、整块入画布）+❓ 覆盖补测（注册 292、314 控件 301 装 13 豁免）。对照表 122 项：完整 56、部分 9、缺失 1（.pro6 砍掉）、已写未真机验 56；Win/Mac/ProPresenter/PowerPoint 真机待验收。
- **导出**：`.txt`（段落名行）、`.pro`（ProPresenter 21.4.2 口径，含编排/时间线）、`.pptx`（真实 OOXML）、`.proTheme`（各页分别文件）。
- **持久化**：设置/样式模板/歌库变更自动保存+关窗保存，窗口状态记忆、最近文件、拖放导入、查找替换；密钥不落盘。

使用说明五语：[简体中文](USER_GUIDE.md) · [繁體中文](USER_GUIDE.zh-TW.md) · [English](USER_GUIDE.en.md) · [日本語](USER_GUIDE.ja.md) · [한국어](USER_GUIDE.ko.md)。
版本历史见 [CHANGELOG.md](CHANGELOG.md)；用户决策清单见 [docs/DECISIONS.md](docs/DECISIONS.md)；
真机验证包见 [docs/VERIFY_PACKAGE.md](docs/VERIFY_PACKAGE.md)；发版说明见 [docs/release-notes/RELEASE_NOTES_1.2.0-beta.9.md](docs/release-notes/RELEASE_NOTES_1.2.0-beta.9.md)。

## 构建

需要 CMake ≥ 3.21、C++17 编译器、Qt 6.8.3（Widgets）。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

无 Qt 时自动只编 core+tests 并警告。打包（Win NSIS+便携 zip / Mac .app zip）见 [docs/PACKAGING.md](docs/PACKAGING.md)。

## 结构

- `core/` 纯 C++17 业务库（零 Qt 依赖，可独立单测，为将来 Flutter FFI 共用）
- `app/` Qt6 Widgets 界面（9 模块）
- `tests/` 模块测试套件（`tests/CMakeLists.txt` 注册 45 个 `add_test`；beta.9 45 套件；ctest 标签按模块，补丁只跑相关套件）
- `tools/` 导出回验与数据生成脚本
- `samples/` 真机验证样件与清单
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) 模块架构/补丁机制；[docs/RELEASE_CHECKLIST.md](docs/RELEASE_CHECKLIST.md) 发版清单

## 边界

- 不做 .pro6；导出不考虑 ProPresenter 7.16，以 21.4.2 真实样件为准。
- 只要歌词，不要谱面。
- macOS 未签名分发（右键打开，或 `xattr -cr` 后打开）；Windows 未签名可能触发 SmartScreen 提示。
- Qt 以 LGPL 动态链接方式使用。
