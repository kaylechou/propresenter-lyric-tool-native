# 打包预备（Qt 版 Win/Mac）

状态：配置已写好并在本机（Linux）验证了能验的部分；**Win/Mac 真打包未验**
（本机无 MSVC/macOS/makensis），须等 CI 首次运行或对应真机确认，见文末未验证项。
不推 GitHub、不发 TG，建仓/发版等用户确认。

## 产物形态

| 平台 | 产物 | 说明 |
|---|---|---|
| Windows x64 | `ProPagesToolNative-<版本>-windows-x64.exe` | NSIS 安装包，装到 Program Files，桌面+开始菜单快捷方式，带卸载器 |
| Windows x64 | `ProPagesToolNative-<版本>-windows-x64.zip` | 便携版，解压即用，顶层目录同名，exe 在目录根 |
| macOS universal | `ProPagesToolNative-<版本>-macos-universal.zip` | 内含 `ProPagesToolNative.app`（arm64+x86_64），拖到「应用程序」 |

每个产物附 `.sha256` 校验文件（`CPACK_PACKAGE_CHECKSUM SHA256`）。
版本号取根 `CMakeLists.txt` 的 `project(... VERSION ...)`，改版本只改那里。
NSIS 与便携 zip 共用同一份 install 白名单，内容一致，只差外壳。

## 白名单（包里只有这三样）

`app/CMakeLists.txt` 的 `install()` 规则是唯一入口，CPack 不扫源码树：

1. **app 本体**：`install(TARGETS ProPagesToolNative ...)`，
   Win 装 exe 到包根，Mac 装 `.app` bundle 到包根。
   静态库 `lyriccore`/`mainwindow` 已链进 exe，不单独装；测试程序不装。
2. **Qt 运行时**：install 阶段调 Qt 官方部署工具拷入（见下节），
   不手工列 DLL/framework 清单。
3. **ocr/ 随包目录**：CI 在 configure 前按钉版生成工程根 `ocr/`
   （Win 官方 tesseract 安装包解压 exe+DLL；Mac 源码逐架构静态构建
   universal `bin/tesseract`；双平台 tessdata chi_sim+eng 与
   LICENSE 文件，详见 OCR_PACKAGING.md「CI 生成」节），整目录随包：
   Win 在 exe 同级 `ocr/`，Mac 在 `Contents/Resources/ocr/`
   （`USE_SOURCE_PERMISSIONS` 保执行位，install 时先 ad-hoc 签
   ocr 二进制、macdeployqt 最后签 bundle 封存）。
   `ocr/` 已 gitignore、二进制不入仓；本机无 `ocr/` 时装一个
   `ocr/.gitkeep` 占位把空目录撑进包（NSIS/ZIP 会丢纯空目录），
   运行时走 OCR 降级文案。
   `ocr/` 内的 `dist-*`/`staging*`/`*-backup-*`/`*~`/`.DS_Store` 被排除。

**明确进不了包**（不在白名单内，与磁盘上有什么无关）：
`.qt/`、`.sysroot/`、`.aqt-tools/`、`.apt-debs/`、`build/`、`build-qt/`、
`dist*/`、`staging*/`、各类 `*-backup-*`/`*-prev*`、源码、测试、文档。
这是 Electron 时代默认 `files` 误打包备份目录（asar 19GB）教训的对应防线：
白名单制而不是黑名单制；另有 `CPACK_SOURCE_IGNORE_FILES` 给源码包做第二道闸。
CI 打包后还有一道内容校验（见 CI 一节），必备文件缺失或禁入路径混入直接失败。

注意：将来往包里加任何东西（主题资源、翻译文件等），
必须显式加 `install()` 规则并同步更新本文与 CI 校验清单，不许整树拷贝。
应用图标是例外形态（2026-12-16 落地）：Win 图标经 `app/app.rc` 编进 exe 资源、
Mac `app/icons/app.icns` 随 bundle 进 `Contents/Resources/`（`MACOSX_BUNDLE_ICON_FILE`），
都随 app 本体进包、不占单独 install 规则；NSIS 安装/卸载图标走
`CPACK_NSIS_MUI_ICON`/`CPACK_NSIS_MUI_UNIICON`（同源 `app/icons/app.ico`）。
图标源图为用户 LOGO，尺寸集由 `app/icons/generate_icons.py` 生成
（PNG 16–1024、ICO 16–256、ICNS 含 retina 类型），CI Mac 校验已加
`Contents/Resources/app.icns` 必备项。

## Qt 运行时部署（windeployqt / macdeployqt）

开关 `LYRICTOOL_DEPLOY_QT`（默认 ON，仅 Win/Mac 生效）：

- Win：`windeployqt.exe --release --compiler-runtime <exe>`
  ——Qt DLL、`platforms/qwindows.dll` 等插件、VC 运行库 DLL 一并进包，
  便携版免装 VC redist。工具路径由 `Qt6::qmake` 位置推导，不写死。
- Mac：`macdeployqt <app> -verbose=1 -codesign=-`
  ——frameworks 进 `Contents/Frameworks`、插件进 `Contents/PlugIns`、修 rpath。
  `-codesign=-` 是 ad-hoc 签名：macdeployqt 改 framework install name 后
  Qt 原签名失效，Apple Silicon 上签名失效的 arm64 代码会被系统直接杀掉；
  ad-hoc 不是 Developer ID 签名，Gatekeeper 仍会拦（见未签名说明）。
- 触发时机：`install(CODE ...)`，`cmake --install` 与 cpack 暂存安装都会跑，
  所以 CI 里只需 `cpack` 一条命令，不必单独跑部署工具。
- Linux 本机不部署（靠 rpath + `LD_LIBRARY_PATH`，见 NOTES.md），
  本机 cpack 出的 linux zip 只有 exe + `ocr/`，**不是可分发产物**，仅作配置验证。

Qt 用 LGPL 动态链接（与 README 边界一致），部署工具拷的是动态库，
不要改静态链接 Qt。

## 软链接（Mac .app zip）

Qt framework 内含软链接（如 `Versions/Current -> A`、
`QtCore.framework/QtCore -> Versions/Current/QtCore`），
zip 若跟随链接复制成普通文件，体积膨胀且 bundle 结构损坏
（Electron 手工打 Mac zip 的同一教训）。

- 本机实测（CMake/CPack 3.28.3，Linux）：CPack ZIP 保留软链接条目
  （`external_attr` 为 `0o120777`，条目内容为链接目标），顶层目录正常。
- CI 的 Mac 校验步会数 zip 里的软链接条目，**为零即失败**，不许放宽。
- 若某天 CI 上 CPack zip 不保留链接，改用 Apple 官方 `ditto` 打包
  （保留软链接与 bundle 元数据），替换 CI 的 Package 步：

  ```
  cmake --install build --prefix dist-stage   # 触发 macdeployqt
  ditto -c -k --sequesterRsrc --keepParent \
    dist-stage/ProPagesToolNative.app \
    dist/ProPagesToolNative-<版本>-macos-universal.zip
  ```

## 未签名说明文案（发版时随产物附上）

两平台均未做代码签名（无证书），首次打开被系统拦截属预期，不是病毒。
建议原文（可直接贴到下载页/发版说明）：

> **Windows**：首次运行若弹出「Windows 已保护你的电脑」，
> 点「更多信息」→「仍要运行」即可。安装包与程序均未做代码签名，
> SmartScreen 对未签名的新程序都会这样提示。
>
> **Mac**：首次打开请**右键点 app →「打开」**，在弹窗里再点「打开」；
> 直接双击会被 Gatekeeper 拦下。若提示「已损坏，无法打开」，
> 多为下载隔离标记，在终端执行
> `xattr -cr /Applications/ProPagesToolNative.app` 后再右键打开。

将来有证书时：Win 在根 CMakeLists 加 `CPACK_NSIS_SIGN_COMMAND` 并签 exe；
Mac 需 Developer ID 签名 + 公证（notarize），`macdeployqt -codesign=-`
换成正式签名身份，文案同步撤下。

## CI 流程（.github/workflows/build.yml）

假设 `qt-native/` 即仓库根；若并入大仓库，各 step 需加 `working-directory`。
触发：push / pull_request / 手动。Qt 版本钉 6.8.3（与本机已验一致，
`env.QT_VERSION` 一处改）。两 job 并行：

- **windows**（windows-2022）：生成 ocr/（缓存命中跳过；官方
  tesseract 5.5.3 安装包解压 exe+DLL + 钉版 tessdata/许可证）→
  OCR 冒烟（--version/--list-langs/HELLO 真识别）→
  装 Qt（win64_msvc2022_64）→ VS2022 x64 配置 → Release 编译 →
  ctest（offscreen）→ 确认 makensis（镜像自带，缺失才 choco 补）→
  `cpack -G "NSIS;ZIP"`（暂存安装触发 windeployqt）→
  校验 zip 必备文件与禁入路径、OCR 件逐个非空并打印体积 →
  解压便携 zip 复跑 OCR 冒烟 → 上传 exe+zip+sha256（保留 14 天）。
- **macos**（macos-15）：生成 ocr/（缓存命中跳过；钉版源码逐架构
  静态构建 universal tesseract + tessdata/许可证）→ OCR 冒烟
  （双架构断言/--version/--list-langs/HELLO）→ 装 Qt（clang_64）→
  universal2（arm64;x86_64）配置 → 编译 → ctest（offscreen）→
  `cpack -G ZIP`（触发 macdeployqt，ocr 在 Resources 先签后封存）→
  校验 bundle 必备路径、禁入路径、软链接条目非零、OCR 件非空与
  执行位并打印体积 → 解压 .app 复跑 OCR + 签名校验 →
  上传 zip+sha256。OCR 钉版在 workflow `env.OCR_*`，见
  OCR_PACKAGING.md「CI 生成」节。

universal 链接若在 CI 出问题，退路：去掉 `-DCMAKE_OSX_ARCHITECTURES`
只出 arm64，产物名自动变 `macos-arm64`。

本地手动打包（对应平台机器上）：

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release   # Win 另加 -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cpack --config build/CPackConfig.cmake -C Release -B dist   # 生成器由平台决定
```

## 本机已验证（2026-12-16，Linux）

- 临时构建目录完整 configure + 编译通过（Qt 6.8.3，Release）；
  共享的 `build-qt/` 重新 configure 通过，未破坏现有构建
  （configure 输出仅有既存的 lyriccore AUTOMOC dev 警告，与打包无关）。
- `CPackConfig.cmake`/`CPackSourceConfig.cmake` 正常生成，
  包名/生成器/校验和变量正确。
- 本机 `cpack -G ZIP` 实出包并逐项核对内容：只有
  `ProPagesToolNative` + `ocr/.gitkeep`（带顶层目录）+ `.sha256`，
  禁入路径零混入——白名单在本机成立。
- CPack ZIP 保留软链接：独立最小工程实测（framework 式链接结构）。
- workflow YAML 用 python yaml 解析通过（两 job、步骤、触发器齐全）。
- ctest：打包改动不涉及编译/链接选项；验证期间并行任务正在改 core/tests
  （测试数已由 12 增至 14），临时目录全量跑为 12/14，
  失败的 `search_tests`/`title_style_tests` 是并行任务进行中的用例，
  须待其落地后由父代理在 `build-qt` 复跑确认全绿，不能据此说 ctest 已全过。

## 未验证项（明说）

- **Win 真打包未验**：MSVC 编译、windeployqt 拷 DLL/插件、NSIS 安装包生成与
  安装/卸载、SmartScreen 实际提示，CI 已双绿实跑（MSVC/windeployqt/NSIS 生成），安装/卸载与 SmartScreen 提示待 Win 真机。
  NSIS 快捷方式命令的转义只按 CPack 文档写，未经 makensis 实跑。
- **Mac 真打包未验**：universal2 链接、macdeployqt、ad-hoc 签名后
  Apple Silicon 能否启动、Gatekeeper 拦截形态、zip 解压后软链接完整性，
  CI 已双绿实跑（universal2/macdeployqt/ad-hoc 签名），Apple Silicon 启动与 Gatekeeper 形态待 Mac 真机。
- install-qt-action 的 arch 名（win64_msvc2022_64 / clang_64）与 Qt 6.8.3
  组合未实跑；windows-latest 是否自带 makensis 未实测（CI 有缺失补装兜底）。
- 应用图标已接入（2026-12-16，见白名单一节），但 Win exe/NSIS 与 Mac bundle
  的图标实际显示未验：本机 Linux 只能验图标文件内部条目与 CMake configure，
  `.rc` 编译 CI 已通过；Finder/Dock 显示、NSIS 图标实际显示待真机。
- **OCR 随包 CI 已双绿**（run 49770991743，包内 HELLO 真识别）：Win 官方
  安装包解压、Mac 双架构静态构建 universal tesseract、tessdata/
  许可证抓取、包内 OCR 冒烟与签名校验均已 CI 实跑；真实歌谱待真机。本机另验了
  YAML/脚本语法、包校验逻辑模拟、CMake configure 与同规则
  最小工程 install 执行位保留。
  `ocr/` 已 gitignore（CI 生成、不入仓），`dist/` 亦已忽略。
  细节与已知缺口（Mac gif OCR）见 OCR_PACKAGING.md 未验证项。
