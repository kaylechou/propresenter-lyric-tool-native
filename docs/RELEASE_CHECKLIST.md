# 发版清单 — 转歌词工具 Qt 版

> 状态口径：已备＝本机已写好并验过能验的部分；待用户决定＝须用户点头；
> 待真机＝须 Win/Mac/ProPresenter/PowerPoint 真机确认。仓库已建、CI 已双绿
> （见第 1、2、5 节），原「待建仓后/待 CI 首跑」口径已全部关闭。
> 决策项汇总见 DECISIONS.md，真机验证包见 VERIFY_PACKAGE.md。
> 边界：不做 .pro6；导出不考虑 7.16，以 21.4.2 真实样件为准；
> 不动 Electron/网页/生产路由。当前版本 0.1.0-dev，未发版。

## 1. 建仓

- [x] 仓库已建并推送（2026-12-16 用户批准）：公开仓
  https://github.com/kaylechou/propresenter-lyric-tool-native ，
  独立仓（qt-native/ 即仓库根）。推送前全仓查密钥/隐私通过
  （无 token/密码/邮箱，本地路径脱敏）；远端文件清单与关键文件
  逐字节核对一致。ocr/ 已决定不入仓：由 CI 生成、已 gitignore（见第 5 节）。
- [x] .gitignore 已补全并生效：.qt/.sysroot/build*/dist/hidden_files/
  渲染中间物不入仓（远端清单核对无混入）。
- [x] 生成脚本入仓完整性：C7 已落地，s2t 生成器 tools/gen_wm_st_pairs.py、
  i18n 生成器迁 tools/gen/，全链重跑数据字节不变。依据：ARCHITECTURE.md §8-C7。

## 2. CI 首跑

- [x] workflow：.github/workflows/build.yml。Win（windows-2022，
  MSVC 2022 x64）+ Mac（macos-15，universal2）两 job；触发 push /
  pull_request / 手动；Qt 钉 6.8.3。（windows-latest 已切 VS2026、
  macos-latest 新 SDK 移除 AGL、macos-14 镜像退役，均 CI 实证后钉版。）
- [x] CI 首跑已完成并修绿（2026-12-16，run 49745087254）：
  Win/Mac 构建+ctest 18/18+cpack+包内容校验+artifact 上传全 success。
  artifact：ProPagesToolNative-windows-x64（43,174,589 B，NSIS+便携 zip）、
  ProPagesToolNative-macos-universal（28,460,938 B，.app zip），保留 14 天。
  （上为首跑、含 OCR 前的体积；含 OCR 双绿版体积见第 5 节/CHANGELOG：
  Win artifact 80,831,009 B、Mac 38,161,313 B。）
  首跑修复链：libiconv 链接、MSVC gmtime_s/localtime_s、全目标 /utf-8、
  OCR 路径分隔符与中文路径宽字符、字体空库兜底、导航胶囊度量。

## 3. 打包

- [x] 打包配置已写：CPack + install 白名单。**已备**。依据：PACKAGING.md。
  包里只有 app 本体、Qt 运行时、ocr/ 预留目录。
- [x] Linux 本机 cpack zip 实出并逐项核对。**已备**。仅作配置验证，
  不是可分发产物。
- [x] CPack ZIP 保留软链接本机实测。**已备**。
- [ ] Win NSIS 安装、卸载：**待真机**。安装包生成已在 CI 双绿实跑
  （makensis/windeployqt 均已执行、包内容校验过），安装/卸载/快捷方式
  实际形态待真机。
- [ ] Win 便携 zip 解压即用：**待真机**（CI 已生成并校验包内容）。
- [ ] Mac .app zip 解压后软链接完整、Apple Silicon 能启动：**待真机**。
  macdeployqt 与 ad-hoc 签名已在 CI 实跑，真机启动待验。
- [ ] 每产物附 .sha256：配置**已备**（CPACK_PACKAGE_CHECKSUM SHA256）；
  CI 产物已生成（双绿），.sha256 实际文件待下载 artifact 解包核对后勾选。
- [ ] 产物命名核对：artifact 名已确认（ProPagesToolNative-windows-x64 /
  -macos-universal）；包内 ProPagesToolNative-<版本>-windows-x64.exe / .zip、
  -macos-universal.zip 待解包核对后勾选。

## 4. 样件真机验证

- [x] 样件已生成：samples/ 共 15 份。**已备**。依据：samples/验证清单.md。
  7 份 .pro、1 份 .pptx、7 份 .proTheme（09a–09g 各页分别文件）。
- [x] 本机回验全过：verify_pro 7/7、verify_pptx 三重、verify_protheme 7/7。
  **已备**。只证明 schema 可解析、几何在画布内。
- [ ] ProPresenter 21.4.2 逐份导入 01–07 .pro 并拍照：**待真机**。
  逐份看什么见 samples/验证清单.md。同名导入逐份进行，提示框拍照。
- [ ] PowerPoint 打开 08 .pptx 逐页放映：**待真机**。
  弹修复提示先拍照，不先点修复。手机 PowerPoint/WPS 方便时也看。
- [ ] 09a–09g .proTheme 逐个导入并套用测试文稿：**待真机**。
  确认每份 15 张 slide 的「各页」口径是否符合期望。
- [ ] .proTheme 包内 application_version 7.11 是否被 ProPresenter 看重：
  **待真机**。依据：ARCHITECTURE.md §4 待补项 2。
- [ ] Win/Mac 真机构建与界面渲染截图：**待真机**。字体度量、圆角、
  玻璃近似以真机截图为准。依据：NOTES.md i18n 节。
- [ ] 翻译、搜索真实接口联调：**待真机**。依据：ARCHITECTURE.md §7。
- [x] 更新检查、意见反馈接线已备（[services] 2026-12-16）：默认仓库
  kaylechou/propresenter-lyric-tool-native、版本取 CMake
  PROJECT_VERSION 注入；检查更新异步直连 GitHub Releases、备用线路
  基址经环境变量 LYRICTOOL_UPDATE_BACKUP_API / QSettings 键
  tqQtUpdateBackupApi 注入（默认空，生产路由未定案不写死），
  401/403 不回退；反馈对话框组装 GitHub Issue 预填 URL 经浏览器
  提交（app 内无 token、联系方式不进公开页）。离线测试已覆盖
  （services/connection 标签）。**已备**。
- [ ] 更新检查真实端点端到端：**待真机**。首个 Release 发布后才能
  验「发现新版」全链路；反馈 Issue 预填页真机打开形态同待确认。

## 5. OCR 随包分发

- [x] 路径解析与降级代码 + 单测已落地。**已备**。依据：OCR_PACKAGING.md。
  随包优先、系统 PATH 救援、缺包点名降级。
- [x] app 层已切换 makeTesseractEngine(applicationDirPath)：
  **已备**（app/mainwindow_import.cpp 导入与 OCR 状态均走随包解析）。
- [ ] Win ocr/tesseract.exe + DLL + tessdata 入包：CI 已接线
  （[ocr-ci] 2026-12-16，官方 tesseract 5.5.3 安装包解压，
  语言包 chi_sim + eng），**CI 已双绿（run 49770991743）** + **待真机**装包实测。
- [ ] Mac Contents/Resources/ocr/bin/tesseract 入包：CI 已接线
  （钉版源码逐架构静态构建 universal arm64+x86_64，无 dylib/rpath；
  执行位保留、ad-hoc 签名后 macdeployqt 封存），
  **CI 已双绿（run 49770991743）** + **待真机**（含 Intel 切片实跑；Mac gif OCR
  不支持，见 OCR_PACKAGING.md）。
- [x] tesseract 来源、版本定版，LICENSE 随包：**已备**（CI 接线）。
  tesseract 5.5.3、leptonica 1.87.0、tessdata_fast 钉 commit
  8741641…；LICENSE-tesseract/leptonica/tessdata 必备抓取，
  语言包 sha256 已在 CI 日志记录（chi_sim 2,469,156 B、eng 4,113,088 B）。
  ocr/ 由 CI 生成、已 gitignore，不入仓。
- [x] CI OCR 冒烟全绿（run 49770991743 双绿，包内副本读 HELLO）：
  --version/--list-langs/HELLO 真识别，源码树与解压包内各一遍，体积打印。
- [ ] 繁体/日韩语言包是否扩包：**待用户决定**。现只带 chi_sim+eng。
- [ ] 真实歌谱图片、真实 PDF（Word/WPS/Chrome 导出）识别：**待真机**。

## 6. 图标

- [x] 图标已接入：Win app.rc 编进 exe、NSIS 图标、Mac app.icns 随 bundle。
  **已备**。源图为用户 LOGO，尺寸集由 app/icons/generate_icons.py 生成。
  依据：PACKAGING.md 白名单节。
- [ ] Win exe/NSIS 图标实际显示：**待真机**（MSVC rc.exe 已在 CI 编译通过）。
- [ ] Mac Finder/Dock 图标显示：**待真机**。

## 7. 版本号与 CHANGELOG 流程

- [x] 版本号单一来源：根 CMakeLists.txt 的 project VERSION。**已备**。
  现 0.1.0，README 记 0.1.0-dev。改版本只改那里。
- [ ] 首发版本号定版：**待用户决定**。草稿提案 0.1.0 测试版
  （pre-release），见 release-notes/RELEASE_NOTES_0.1.0.md（草稿，未发布）；
  版本号方案（0.1.x 修复 / 0.2.0 功能 / 真机齐备再定 1.0.0）
  同在该草稿内，待用户确认。
- [x] CHANGELOG 流程已定：条目开头标 [模块名]，写依据、改动文件、
  跑了哪组测试标签及结果、未验项明说。**已备**。
  依据：ARCHITECTURE.md §6 第 6 步。
- [ ] 发版条目写入 CHANGELOG.md：**待用户决定**发版时由父级统一记。
  [services]/[release-draft] 准备条目已记在 0.1.0-dev 下（非发版条目）。
- [ ] README 版本行与已接模块行同步：发版时改。现记 0.1.0 pre-release、ctest 20/20。

## 8. 发版前全量测试

- [x] 测试标签体系已落地：ctest -L <模块> 只跑相关套件。**已备**。
  依据：ARCHITECTURE.md §7。
- [x] 发版前全量 ctest 本机已跑：20/20（2026-12-16 build-final）；真机环境待验。
  全量只在发版前/合并并行分支后跑。依据：ARCHITECTURE.md §6 第 5 步。
  基线 ctest 20/20，add_test 20 个，已对齐。
- [ ] 导出改动另跑回验脚本：verify_pro / verify_pptx / verify_protheme
  + samples 样件核对。**已备**命令，见 samples/验证清单.md。
- [x] CI 两 job ctest 全绿：首跑 run 49745087254 与含 OCR run 49770991743
  均 Win/Mac 构建+ctest 18/18 全 success。

## 9. 未签名说明

- [x] 说明文案已备，可直接贴下载页/发版说明。**已备**。依据：PACKAGING.md。
- [ ] Win SmartScreen 实际提示形态：**待真机**。
  文案：点「更多信息」→「仍要运行」。
- [ ] Mac Gatekeeper 拦截形态：**待真机**。
  文案：右键打开；提示已损坏执行 xattr -cr 后再右键打开。
- [ ] 是否购证书签名：**待用户决定**。现无证书，未签名分发。
  有证书后 Win 签 exe+NSIS、Mac Developer ID 签名+公证，文案同步撤下。

## 10. 发版渠道

- [ ] 发版渠道与同步范围：**待用户决定**。
  Electron 版现行路线（GitHub + file.pluwen.com 第 9 分享 + TG）是否沿用，
  Qt 版未定。本清单不预设。
- [x] 发版说明草稿已备：release-notes/RELEASE_NOTES_0.1.0.md（[release-draft]
  2026-12-16，未发布）。含产物命名、未签名打开说明（Win
  SmartScreen / Mac Gatekeeper + xattr）、已知未验证项等；
  注意草稿内「OCR 待 CI 验证」措辞已过时（CI 已双绿），发布前须更新。
  另含反馈走 GitHub Issues、检查更新说明。
  发布与否/渠道仍**待用户决定**。
- [x] 反馈渠道已备：GitHub Issues（本仓库），app 内对话框预填、
  浏览器确认提交；不依赖发版渠道决定。**已备**（真机形态待确认，
  见第 4 节）。
- [ ] 使用说明随产物附带：USER_GUIDE.md 已备，zh-CN 全文，
  其余四语骨架+核心段落、缺译待补。是否等四语补齐再发：**待用户决定**。

## 待用户决定项汇总

已决定（依据见 DECISIONS.md 已决定 A1–A10）：仓库名
kaylechou/propresenter-lyric-tool-native、独立仓形态、ocr/ 不入仓
（CI 生成）、生成脚本入仓（C7）、tesseract 来源/版本定版
（5.5.3、chi_sim+eng、CI 双绿）、反馈走 GitHub Issues。

未决定（共 16 项，逐项现状/选项/建议/影响见 DECISIONS.md）：

1. 首发版本号。
2. 首发时机：真机验证前还是后。
3. 发版渠道与同步范围。
4. OCR 繁体/日韩语言包是否扩包。
5. 使用说明四语补齐前是否先发。
6. 更新备用线路基址（默认空、直连可用）。
7. C3 页面类拆分（评估结论现在不拆）。
8. C5 decoration.hpp 拆 .cpp（P2 缓）。
9. C8 大文件拆分（P2 缓）。
10. C9 全局状态线程安全（P2 先做候选、多线程前硬性）。
11. C10 拆库与 pro 专属套件（建议不拆、缓）。
12. C11 端点默认值归属与线路口径共享（随路由定案）。
13. .proTheme application_version 7.11 口径（真机确认后定）。
14. .proTheme 每份 15 slide「各页」口径是否符合期望。
15. 生成数据 .inc 版本戳（P2 缓）。
16. 是否购证书签名。
