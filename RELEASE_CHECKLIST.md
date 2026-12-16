# 发版清单 — 转歌词工具 Qt 版

> 状态口径：已备＝本机已写好并验过能验的部分；待用户决定＝须用户点头；
> 待真机＝须 Win/Mac/ProPresenter/PowerPoint 真机确认；待建仓后＝建仓后才能做。
> 边界：不做 .pro6；导出不考虑 7.16，以 21.4.2 真实样件为准；
> 不动 Electron/网页/生产路由。当前版本 0.1.0-dev，未发版。

## 1. 建仓

- [ ] 仓库名：**待用户决定**。依据：PACKAGING.md「建仓/发版等用户确认」。
- [ ] 仓库形态：**待用户决定**。独立仓（qt-native/ 即仓库根）或并入大仓库。
  依据：.github/workflows/build.yml 头注释。并入大仓库须给各 step 加 working-directory。
- [ ] 推送前补 .gitignore：**待建仓后**。现已覆盖 .qt/.sysroot/build/dist 等；
  ocr/ 模型是否入仓**待用户决定**。依据：PACKAGING.md 未验证项。
- [ ] 本机产物不入仓：.qt/、.aqt-tools/、.sysroot/、.apt-debs/、build*/、
  aqtinstall.log。依据：NOTES.md 工具链节。
- [x] 生成脚本入仓完整性：C7 已落地，s2t 生成器 tools/gen_wm_st_pairs.py、
  i18n 生成器迁 tools/gen/，全链重跑数据字节不变。依据：ARCHITECTURE.md §8-C7。

## 2. CI 首跑

- [x] workflow 已写：.github/workflows/build.yml。**已备**。
  Win（windows-latest，MSVC 2022 x64）+ Mac（macos-latest，universal2）两 job。
  触发：push / pull_request / 手动。Qt 钉 6.8.3。
- [x] workflow YAML 本机解析通过。**已备**。依据：PACKAGING.md 本机已验证。
- [ ] CI 首次运行：**待建仓后**。install-qt-action 的 arch 名
  （win64_msvc2022_64 / clang_64）与 Qt 6.8.3 组合未实跑。
- [ ] windows-latest 是否自带 makensis：**待建仓后**。CI 有缺失补装兜底。
- [ ] Mac universal2 链接：**待建仓后**。出问题退路为只出 arm64，
  产物名自动变 macos-arm64。依据：PACKAGING.md CI 节。
- [ ] CI 产物内容校验步通过：必备文件齐、禁入路径零混入、Mac zip 软链接非零。
  **待建仓后**。校验逻辑已写，**已备**。

## 3. 打包

- [x] 打包配置已写：CPack + install 白名单。**已备**。依据：PACKAGING.md。
  包里只有 app 本体、Qt 运行时、ocr/ 预留目录。
- [x] Linux 本机 cpack zip 实出并逐项核对。**已备**。仅作配置验证，
  不是可分发产物。
- [x] CPack ZIP 保留软链接本机实测。**已备**。
- [ ] Win NSIS 安装包生成、安装、卸载：**待真机**。
  快捷方式命令转义未经 makensis 实跑。
- [ ] Win 便携 zip 解压即用：**待真机**。windeployqt 拷 DLL/插件未实跑。
- [ ] Mac .app zip 解压后软链接完整、Apple Silicon 能启动：**待真机**。
  macdeployqt 与 ad-hoc 签名未实跑。
- [ ] 每产物附 .sha256：配置**已备**（CPACK_PACKAGE_CHECKSUM SHA256），
  真产物**待建仓后**由 CI 生成。
- [ ] 产物命名核对：ProPagesToolNative-<版本>-windows-x64.exe / .zip、
  -macos-universal.zip。**待建仓后**看 CI 实际产物名。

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
- [ ] 更新检查、意见反馈真实端点：**待用户决定**配置后**待真机**。
  现为骨架，未配置不真发请求。

## 5. OCR 随包分发

- [x] 路径解析与降级代码 + 单测已落地。**已备**。依据：OCR_PACKAGING.md。
  随包优先、系统 PATH 救援、缺包点名降级。
- [ ] app 层切换到 makeTesseractEngine(appDir)：**待真机**前须做。
  现默认构造只找 PATH。依据：OCR_PACKAGING.md 头部。
- [ ] Win ocr/tesseract.exe + DLL + tessdata 入包：**待真机**。
  语言包最小集 chi_sim + eng。
- [ ] Mac ocr/bin/tesseract + lib/*.dylib 入包、执行位保留、rpath 修正：
  **待真机**。架构与主程序一致（arm64+x64 或 universal）。
- [ ] tesseract 来源、版本、校验和定版，LICENSE 随包：**待用户决定**。
  Apache-2.0，须随包附许可证。
- [ ] 繁体/日韩语言包是否扩包：**待用户决定**。现只带 chi_sim+eng。
- [ ] 真实歌谱图片、真实 PDF（Word/WPS/Chrome 导出）识别：**待真机**。

## 6. 图标

- [x] 图标已接入：Win app.rc 编进 exe、NSIS 图标、Mac app.icns 随 bundle。
  **已备**。源图为用户 LOGO，尺寸集由 app/icons/generate_icons.py 生成。
  依据：PACKAGING.md 白名单节。
- [ ] Win exe/NSIS 图标实际显示：**待真机**。MSVC rc.exe 编译未实跑。
- [ ] Mac Finder/Dock 图标显示：**待真机**。

## 7. 版本号与 CHANGELOG 流程

- [x] 版本号单一来源：根 CMakeLists.txt 的 project VERSION。**已备**。
  现 0.1.0，README 记 0.1.0-dev。改版本只改那里。
- [ ] 首发版本号定版：**待用户决定**。0.1.0 或其他。
- [x] CHANGELOG 流程已定：条目开头标 [模块名]，写依据、改动文件、
  跑了哪组测试标签及结果、未验项明说。**已备**。
  依据：ARCHITECTURE.md §6 第 6 步。
- [ ] 发版条目写入 CHANGELOG.md：**待用户决定**发版时由父级统一记。
- [ ] README 版本行与已接模块行同步：发版时改。现记 0.1.0-dev、ctest 18/18。

## 8. 发版前全量测试

- [x] 测试标签体系已落地：ctest -L <模块> 只跑相关套件。**已备**。
  依据：ARCHITECTURE.md §7。
- [ ] 发版前全量 ctest 跑一次（不带 -L）：**待真机**环境与本机各一次。
  全量只在发版前/合并并行分支后跑。依据：ARCHITECTURE.md §6 第 5 步。
  基线 ctest 18/18（README）；ARCHITECTURE §7 记静态 18 个 add_test，
  下次全量时对齐计数并回改文档。
- [ ] 导出改动另跑回验脚本：verify_pro / verify_pptx / verify_protheme
  + samples 样件核对。**已备**命令，见 samples/验证清单.md。
- [ ] CI 两 job ctest 全绿：**待建仓后**。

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
- [ ] 使用说明随产物附带：USER_GUIDE.md 已备，zh-CN 全文，
  其余四语骨架+核心段落、缺译待补。是否等四语补齐再发：**待用户决定**。

## 待用户决定项汇总

1. 仓库名。
2. 仓库形态：独立仓或并入大仓库。
3. ocr/ 模型是否入仓；生成脚本（s2t/i18n）是否一并入仓。
4. tesseract 来源/版本定版；繁体/日韩语言包是否扩包。
5. 首发版本号。
6. 更新/反馈真实端点配置。
7. 是否购证书签名。
8. 发版渠道与同步范围。
9. 使用说明四语补齐前是否先发。
