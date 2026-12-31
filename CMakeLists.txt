cmake_minimum_required(VERSION 3.21)
project(ProPagesTool VERSION 1.2.0 LANGUAGES CXX)
# 验收版显示版本（pre-release）：project VERSION 须为纯数字供 Mac bundle/
# 资源版本用；产物名/CPack/界面显示/更新检查用带 -beta 后缀的显示版本。
set(LYRICTOOL_DISPLAY_VERSION "1.2.0-beta.9")
# N1: 测试专用 obf 降级编译开关，默认 OFF；生产包绝不定义该宏
# （CI 测试构建开、打包前重配关，见 build.yml）。
option(LYRICTOOL_TEST_ALLOW_OBF "Allow obf secret fallback in test builds only" OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(MSVC)
  add_compile_options(/utf-8)  # 全目标源码/执行字符集 UTF-8，否则中文窄字面量乱码（CI Win 实证）
endif()
option(LYRICTOOL_BUILD_APP "Build Qt Widgets app (needs Qt6)" ON)
enable_testing()
add_subdirectory(core)
if(LYRICTOOL_BUILD_APP)
  find_package(Qt6 COMPONENTS Widgets Network PrintSupport Multimedia QUIET)
  if(Qt6_FOUND)
    add_subdirectory(app)
  else()
    message(WARNING "Qt6 not found: building core+tests only. App layer待 CI/装 Qt 后验证。")
  endif()
endif()
add_subdirectory(tests)  # tests 在 app 之后，连接测试才能链接 mainwindow

# ---- CPack 打包（详见 PACKAGING.md）----
# 产物：Win = NSIS 安装包 + 便携 zip；Mac = .app bundle 的 zip。
# 包内容完全由 app/CMakeLists.txt 的 install() 白名单决定
# （app 本体 + Qt 运行时 + ocr/ 预留），CPack 不额外扫源码树。
# 无 app 目标（没装 Qt）时不生成 CPack 配置，避免打出空包。
if(TARGET ProPagesTool)
  set(CPACK_PACKAGE_NAME "ProPagesTool")
  set(CPACK_PACKAGE_VENDOR "JK SPACE")
  set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ProPresenter 歌词分页工具（Qt 原生版）")
  set(CPACK_PACKAGE_VERSION "${LYRICTOOL_DISPLAY_VERSION}")
  set(CPACK_PACKAGE_INSTALL_DIRECTORY "Pro Pages tool")
  set(CPACK_MONOLITHIC_INSTALL ON)
  set(CPACK_PACKAGE_CHECKSUM SHA256)
  # 产物文件名带平台/架构，避免 Win/Mac、arm64/x64 包互相覆盖混淆
  if(WIN32)
    set(CPACK_SYSTEM_NAME "windows-x64")
    set(CPACK_GENERATOR "NSIS;ZIP")
  elseif(APPLE)
    # CI 传 -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" 时为 universal 包
    if(CMAKE_OSX_ARCHITECTURES MATCHES "arm64" AND CMAKE_OSX_ARCHITECTURES MATCHES "x86_64")
      set(CPACK_SYSTEM_NAME "macos-universal")
    else()
      set(CPACK_SYSTEM_NAME "macos-${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    set(CPACK_GENERATOR "ZIP")
  else()
    set(CPACK_SYSTEM_NAME "linux-${CMAKE_SYSTEM_PROCESSOR}")
    set(CPACK_GENERATOR "ZIP")
  endif()
  set(CPACK_PACKAGE_FILE_NAME
    "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CPACK_SYSTEM_NAME}")
  # zip 内带顶层目录（便携版/.app 解压出一个干净目录，不散落文件）
  set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
  set(CPACK_ARCHIVE_FILE_NAME "${CPACK_PACKAGE_FILE_NAME}")

  # NSIS（仅 Win 生成器用到）：exe 在包根目录，故 EXECUTABLES_DIRECTORY="."
  set(CPACK_NSIS_PACKAGE_NAME "Pro Pages tool")
  set(CPACK_NSIS_DISPLAY_NAME "Pro Pages tool ${LYRICTOOL_DISPLAY_VERSION}")
  set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
  set(CPACK_NSIS_INSTALLED_ICON_NAME "Pro Pages tool.exe")
  # NSIS 安装/卸载程序图标（与 exe 内嵌图标同源，见 app/icons/）
  set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/app/icons/app.ico")
  set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/app/icons/app.ico")
  set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
  set(CPACK_NSIS_MODIFY_PATH OFF)
  # 桌面 + 开始菜单快捷方式（只改快捷方式，不动 exe 名/productName，
  # 避免重蹈 Electron 改名丢 userData 的坑；卸载时同步删）
  # beta.2 真机：安装包/exe 图标已是方案 B，桌面快捷方式仍旧图——
  # CreateShortCut 不给图标参数时 .lnk 图标位置为空，Shell 按目标 exe
  # 路径查图标缓存，覆盖安装同路径直接命中旧缓存。故 beta.3 起：
  # ① 先 Delete 旧 .lnk 再重建；② 显式指向随包安装的独立图标文件
  # $INSTDIR\ProPagesTool.ico（新文件名从未被缓存，绕开旧缓存）；
  # ③ EXTRA_INSTALL 末尾 SHChangeNotify 广播图标关联变更刷新 Shell。
  # beta.3 真机桌面仍旧 LOGO 图（淡粉发白）：随包 ProPagesTool.ico 与 exe
  # 内嵌图实测均为方案 B（ico 与仓库 app.ico 逐字节一致、256 PNG 条目在
  # exe 内），抠图未伤主体（源图不透明均色 RGB 111,205,213）。根源是
  # 管理员安装时 SetShellVarContext all 使 $DESKTOP/$SMPROGRAMS 指向
  # 公共桌面/开始菜单，用户桌面上旧快捷方式（此前手动发送到桌面那枚，
  # 图标位置指向 exe、命中旧缓存）未被删，同名遮蔽公共桌面新快捷方式。
  # beta.4：公共与当前用户两处（User Shell Folders，含 OneDrive 重定向
  # 桌面）都先删旧 .lnk 再显式图标重建，卸载同样两处删。
  set(_lyrictool_shortcut_cmds
    "Delete \\\"$DESKTOP\\\\Pro Pages tool.lnk\\\""
    "Delete \\\"$SMPROGRAMS\\\\Pro Pages tool.lnk\\\""
    "Delete \\\"$%PUBLIC%\\\\Desktop\\\\Pro Pages tool.lnk\\\""
    "ReadRegStr $R0 HKCU \\\"Software\\\\Microsoft\\\\Windows\\\\CurrentVersion\\\\Explorer\\\\User Shell Folders\\\" \\\"Desktop\\\""
    "ExpandEnvStrings $R0 $R0"
    "Delete \\\"$R0\\\\Pro Pages tool.lnk\\\""
    "CreateShortCut \\\"$R0\\\\Pro Pages tool.lnk\\\" \\\"$INSTDIR\\\\Pro Pages tool.exe\\\" \\\"\\\" \\\"$INSTDIR\\\\ProPagesTool.ico\\\" 0"
    "ReadRegStr $R1 HKCU \\\"Software\\\\Microsoft\\\\Windows\\\\CurrentVersion\\\\Explorer\\\\User Shell Folders\\\" \\\"Programs\\\""
    "ExpandEnvStrings $R1 $R1"
    "Delete \\\"$R1\\\\Pro Pages tool.lnk\\\""
    "CreateShortCut \\\"$R1\\\\Pro Pages tool.lnk\\\" \\\"$INSTDIR\\\\Pro Pages tool.exe\\\" \\\"\\\" \\\"$INSTDIR\\\\ProPagesTool.ico\\\" 0"
    "CreateShortCut \\\"$DESKTOP\\\\Pro Pages tool.lnk\\\" \\\"$INSTDIR\\\\Pro Pages tool.exe\\\" \\\"\\\" \\\"$INSTDIR\\\\ProPagesTool.ico\\\" 0"
    "CreateShortCut \\\"$SMPROGRAMS\\\\Pro Pages tool.lnk\\\" \\\"$INSTDIR\\\\Pro Pages tool.exe\\\" \\\"\\\" \\\"$INSTDIR\\\\ProPagesTool.ico\\\" 0")
  set(CPACK_NSIS_DELETE_ICONS_EXTRA
    "Delete \\\"$DESKTOP\\\\Pro Pages tool.lnk\\\""
    "Delete \\\"$SMPROGRAMS\\\\Pro Pages tool.lnk\\\""
    "Delete \\\"$%PUBLIC%\\\\Desktop\\\\Pro Pages tool.lnk\\\""
    "ReadRegStr $R0 HKCU \\\"Software\\\\Microsoft\\\\Windows\\\\CurrentVersion\\\\Explorer\\\\User Shell Folders\\\" \\\"Desktop\\\""
    "ExpandEnvStrings $R0 $R0"
    "Delete \\\"$R0\\\\Pro Pages tool.lnk\\\""
    "ReadRegStr $R1 HKCU \\\"Software\\\\Microsoft\\\\Windows\\\\CurrentVersion\\\\Explorer\\\\User Shell Folders\\\" \\\"Programs\\\""
    "ExpandEnvStrings $R1 $R1"
    "Delete \\\"$R1\\\\Pro Pages tool.lnk\\\""
    "Delete \\\"$DESKTOP\\\\ProPagesToolNative.lnk\\\""
    "Delete \\\"$SMPROGRAMS\\\\ProPagesToolNative.lnk\\\"")

  # 文件关联（0.3.0）：双击歌词文本/字幕/PDF/图片用本工具打开。
  # ProgId 注册 + 各扩展名 OpenWithProgids（不抢默认打开方式，
  # 用户右键「打开方式」可选；卸载时删 ProgId）。
  # beta.6 CI NSIS 冒烟实证：CREATE_ICONS_EXTRA 在静默安装时不执行
  # （MUI_STARTMENU_WRITE_BEGIN 在静默时跳过整段，装完零快捷方式，
  # 正是真机「桌面无图标」根源）。改走 EXTRA_INSTALL_COMMANDS，
  # 且必须换行连接：分号连接进 .nsi 后首条后全变 NSIS 注释（冒烟实证，
  # 文件关联此前也因此从未生效）。
  set(_lyrictool_extra_install
    ${_lyrictool_shortcut_cmds}
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\ProPagesTool.LyricFile\\\" \\\"\\\" \\\"Pro Pages tool 歌词文件\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\ProPagesTool.LyricFile\\\\DefaultIcon\\\" \\\"\\\" \\\"$INSTDIR\\\\ProPagesTool.ico,0\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\ProPagesTool.LyricFile\\\\shell\\\\open\\\\command\\\" \\\"\\\" \\\"$\\\\\\\"$INSTDIR\\\\Pro Pages tool.exe$\\\\\\\" $\\\\\\\"%1$\\\\\\\"\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\.txt\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\" \\\"\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\.md\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\" \\\"\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\.lrc\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\" \\\"\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\.srt\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\" \\\"\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\.vtt\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\" \\\"\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\.ass\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\" \\\"\\\""
    "WriteRegStr HKCU \\\"Software\\\\Classes\\\\.pdf\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\" \\\"\\\"")
  # 图标缓存刷新：广播 SHCNE_ASSOCCHANGED，Shell 重读快捷方式/关联图标
  list(APPEND _lyrictool_extra_install
    "System::Call 'shell32::SHChangeNotify(i 0x8000000, i 0, i 0, i 0)'")
  string(JOIN "\n" CPACK_NSIS_EXTRA_INSTALL_COMMANDS ${_lyrictool_extra_install})
  string(JOIN "\n" CPACK_NSIS_DELETE_ICONS_EXTRA ${CPACK_NSIS_DELETE_ICONS_EXTRA})
  # 卸载清理与 install 一一对应:删 ProgId + 7 个扩展名 OpenWithProgids 值
  # (beta.8 只删 ProgId,OpenWithProgids 残留指向已删 ProgId,审计 P1;
  # CI NSIS 冒烟已加卸载全清硬断言)。同样必须换行连接,分号会变注释
  # (beta.6 教训,见上)。末尾 SHChangeNotify 刷新 Shell 关联缓存。
  set(_lyrictool_extra_uninstall
    "DeleteRegKey HKCU \\\"Software\\\\Classes\\\\ProPagesTool.LyricFile\\\""
    "DeleteRegValue HKCU \\\"Software\\\\Classes\\\\.txt\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\""
    "DeleteRegValue HKCU \\\"Software\\\\Classes\\\\.md\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\""
    "DeleteRegValue HKCU \\\"Software\\\\Classes\\\\.lrc\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\""
    "DeleteRegValue HKCU \\\"Software\\\\Classes\\\\.srt\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\""
    "DeleteRegValue HKCU \\\"Software\\\\Classes\\\\.vtt\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\""
    "DeleteRegValue HKCU \\\"Software\\\\Classes\\\\.ass\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\""
    "DeleteRegValue HKCU \\\"Software\\\\Classes\\\\.pdf\\\\OpenWithProgids\\\" \\\"ProPagesTool.LyricFile\\\""
    "System::Call 'shell32::SHChangeNotify(i 0x8000000, i 0, i 0, i 0)'")
  string(JOIN "\n" CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS ${_lyrictool_extra_uninstall})
  # 未签名：NSIS 安装包与 exe 均无代码签名，SmartScreen 首次拦截属预期，
  # 说明文案见 PACKAGING.md。将来有证书时在此加 CPACK_NSIS_SIGN_COMMAND。

  # 源码包防线（当前不用 cpack --config CPackSourceConfig，但先堵死）：
  # 本机 Qt/sysroot/构建/备份目录永不进任何包——Electron 19GB asar 教训的第二道闸。
  set(CPACK_SOURCE_GENERATOR "ZIP")
  set(CPACK_SOURCE_IGNORE_FILES
    "/\\.git/" "/\\.qt/" "/\\.sysroot/" "/\\.aqt-tools/" "/\\.apt-debs/"
    "/build/" "/build-qt/" "/dist/" "/dist-.*/" "/staging.*/"
    "/.*-backup-.*/" "/.*-prev.*/" "aqtinstall\\.log" "sample\\.pro$")

  include(CPack)
endif()
