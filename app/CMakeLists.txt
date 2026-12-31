# 界面连接层做成静态库，app 与集成测试共用（前后端连接验证）
# 补丁 C：mainwindow 按 9 模块分文件实现同一类（模块地图见
# mainwindow_internal.hpp），静态库名/公开接口不变。
qt_add_library(mainwindow STATIC
  mainwindow.cpp mainwindow.hpp mainwindow_internal.hpp
  mainwindow_import.cpp mainwindow_proof.cpp mainwindow_split.cpp
  mainwindow_font.cpp mainwindow_para.cpp mainwindow_style.cpp
  mainwindow_translate.cpp mainwindow_preview.cpp mainwindow_library.cpp
  mainwindow_i18n.cpp mainwindow_settings.cpp mainwindow_services.cpp
  mainwindow_shell.cpp mainwindow_services030.cpp mainwindow_040.cpp preview_canvas.cpp preview_canvas.hpp
  i18n_bind.cpp i18n_bind.hpp translate_client.cpp translate_client.hpp
  search_client.cpp search_client.hpp network_watch.cpp network_watch.hpp
  help_tip.cpp help_tip.hpp startup_splash.cpp startup_splash.hpp secret_store.cpp secret_store.hpp secure_base.hpp
  ui_style.cpp ui_style.hpp)
# 勾选对勾/单选圆点图（QSS indicator image，:/ui/...）
qt_add_resources(mainwindow "ui_icons" PREFIX "/ui" BASE "icons"
  FILES icons/check-white.png icons/dot-white.png)
target_link_libraries(mainwindow PUBLIC lyriccore Qt6::Widgets Qt6::Network Qt6::PrintSupport Qt6::Multimedia)
# 密钥保护平台库：Win DPAPI（crypt32）/ Mac Keychain（Security 框架）；
# 其它平台走 secret_store 本机绑定混淆兜底，无额外链接。
if(WIN32)
  target_link_libraries(mainwindow PRIVATE crypt32 shell32)
elseif(APPLE)
  target_link_libraries(mainwindow PRIVATE "-framework Security")
endif()
# 版本号单一来源：根 CMake LYRICTOOL_DISPLAY_VERSION（验收版带 -beta 后缀，
# project VERSION 1.2.0 供 Mac bundle 数字版本）-> 编译定义注入 app 层
# （更新检查/反馈页脚共用；代码内有 fallback，见 mainwindow_services.cpp）。
target_compile_definitions(mainwindow PUBLIC
  LYRICTOOL_VERSION="${LYRICTOOL_DISPLAY_VERSION}")
if(LYRICTOOL_TEST_ALLOW_OBF)
  target_compile_definitions(mainwindow PRIVATE LYRICTOOL_TEST_ALLOW_OBF=1)
endif()
# N3 共享头随库源列出（IDE/依赖可见）
target_include_directories(mainwindow PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
qt_add_executable(ProPagesTool main.cpp)
target_link_libraries(ProPagesTool PRIVATE mainwindow)
set_target_properties(ProPagesTool PROPERTIES
  WIN32_EXECUTABLE ON
  MACOSX_BUNDLE ON
  OUTPUT_NAME "Pro Pages tool"
  MACOSX_BUNDLE_BUNDLE_NAME "Pro Pages tool"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  # Mac bundle 图标（Info.plist 的 CFBundleIconFile）；.icns 本体在下方
  # 以 MACOSX_PACKAGE_LOCATION 拷进 bundle 的 Contents/Resources/。
  MACOSX_BUNDLE_ICON_FILE "app.icns")

# ---- 应用图标（方案B浅青液态玻璃，生成脚本 icons/generate_icons.py）----
# Win：app.rc 把 icons/app.ico 编进 exe 资源（资源 ID 1，快捷方式同图）；
#      NSIS 安装包图标在根 CMakeLists 的 CPACK_NSIS_MUI_ICON。
# Mac：icons/app.icns 随 bundle 进 Contents/Resources/，随 install(TARGETS
#      BUNDLE) 一并进包，不需要单独 install 规则（白名单不变）。
# 窗口/任务栏：PNG 尺寸集经 Qt 资源嵌入 exe，main.cpp setWindowIcon 全尺寸
# （此前从未设置，窗口图标靠系统兜底）。图标=方案B源图全幅，勿加边框裁切。
qt_add_resources(mainwindow "app_icon" PREFIX "/icons" BASE "icons"
  FILES icons/app-16.png icons/app-32.png icons/app-48.png icons/app-64.png
        icons/app-128.png icons/app-256.png icons/app-512.png)
configure_file(Info.plist.in ${CMAKE_CURRENT_BINARY_DIR}/Info.plist @ONLY)
set_target_properties(ProPagesTool PROPERTIES
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist)
if(WIN32)
  target_sources(ProPagesTool PRIVATE app.rc)
  # VERSIONINFO 版本资源（审计 P2：beta.8 exe 资源只有图标+manifest，
  # 资源管理器属性文件版本为空）。app.rc 只有图标、无 VERSIONINFO，
  # 故在此按单一版本来源生成 version.rc 一并编译：FILEVERSION/
  # PRODUCTVERSION 用 PROJECT_VERSION 数字版逗号式，字符串版用
  # LYRICTOOL_DISPLAY_VERSION（含 -beta 后缀，Windows 字符串字段允许）。
  # 字符串全 ASCII，避开 rc 默认代码页对中文的转码风险。
  string(REPLACE "." "," _lyrictool_rc_version "${PROJECT_VERSION}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/version.rc"
"1 VERSIONINFO\n"
" FILEVERSION ${_lyrictool_rc_version},0\n"
" PRODUCTVERSION ${_lyrictool_rc_version},0\n"
" FILEFLAGSMASK 0x3fL\n"
" FILEFLAGS 0x0L\n"
" FILEOS 0x40004L\n"
" FILETYPE 0x1L\n"
" FILESUBTYPE 0x0L\n"
"BEGIN\n"
"    BLOCK \"StringFileInfo\"\n"
"    BEGIN\n"
"        BLOCK \"040904b0\"\n"
"        BEGIN\n"
"            VALUE \"CompanyName\", \"JK SPACE\"\n"
"            VALUE \"FileDescription\", \"Pro Pages tool\"\n"
"            VALUE \"FileVersion\", \"${LYRICTOOL_DISPLAY_VERSION}\"\n"
"            VALUE \"InternalName\", \"Pro Pages tool\"\n"
"            VALUE \"OriginalFilename\", \"Pro Pages tool.exe\"\n"
"            VALUE \"ProductName\", \"Pro Pages tool\"\n"
"            VALUE \"ProductVersion\", \"${LYRICTOOL_DISPLAY_VERSION}\"\n"
"        END\n"
"    END\n"
"    BLOCK \"VarFileInfo\"\n"
"    BEGIN\n"
"        VALUE \"Translation\", 0x409, 1200\n"
"    END\n"
"END\n")
  target_sources(ProPagesTool PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
elseif(APPLE)
  target_sources(ProPagesTool PRIVATE icons/app.icns)
  set_source_files_properties(icons/app.icns PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources")
endif()

# ---- 打包白名单（install 规则，详见 PACKAGING.md）----
# 只装白名单几样：app 本体、Qt 运行时（部署工具拷入）、ocr/ 预留目录、
# LICENSE/THIRD_PARTY_NOTICES.md、Win VC 运行库（包根）。
# 绝不 install(DIRECTORY ${CMAKE_SOURCE_DIR}/...) 整树拷贝——
# Electron 时代默认 files 误打包 dist-/staging 备份目录（asar 19GB）的教训：
# 这里没有任何规则会碰 .qt/、.sysroot/、build*/、.aqt-tools/、备份目录，
# 它们不在白名单内就进不了包，与目录里实际有什么无关。
option(LYRICTOOL_DEPLOY_QT "打包时用 windeployqt/macdeployqt 拷 Qt 运行时" ON)

# app 本体：Win/Linux 可执行文件装到包根目录（便携版解压即用、NSIS 同布局）；
# Mac 装 .app bundle 到包根目录。静态库 mainwindow/lyriccore 已链进 exe，不单独装。
install(TARGETS ProPagesTool
  BUNDLE DESTINATION .
  RUNTIME DESTINATION .
  LIBRARY DESTINATION .)
# Win 快捷方式/文件关联显式图标文件（beta.3）：独立文件名 ProPagesTool.ico
# 从未被 Shell 缓存，NSIS CreateShortCut 显式指向它，绕开覆盖安装时
# 按 exe 路径命中旧图标缓存（beta.2 真机桌面仍旧图，exe 内嵌实为新图）。
if(WIN32)
  install(FILES icons/app.ico DESTINATION . RENAME ProPagesTool.ico)
endif()

# 自有 LICENSE + THIRD_PARTY_NOTICES.md 随包（审计 P1：beta.8 两包均缺，
# 与 LICENSE「原样分发须含两文件」自相矛盾；CI 已加硬断言）。
# Win/Linux 装包根（NSIS 与便携 zip 共用同一 install 白名单）；
# Mac 装 .app/Contents/Resources（CI 断言该路径；本规则声明在下方
# macdeployqt -codesign=- 之前，bundle 封存时已含两文件）。
# 注：Qt/FFmpeg 等许可证原文不在仓库、CI 生成物或 Qt 前缀里，
# 本规则无来源可装，THIRD_PARTY_NOTICES.md 对应行已注明原文未随包；
# ocr/ 下 LICENSE-*.txt 随 ocr 目录整装（见下）。
if(APPLE)
  set(_lyrictool_license_dest "Pro Pages tool.app/Contents/Resources")
else()
  set(_lyrictool_license_dest ".")
endif()
install(FILES
  "${CMAKE_SOURCE_DIR}/LICENSE"
  "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
  DESTINATION "${_lyrictool_license_dest}")

# VC 运行库随包到包根（审计 P1：主 exe 导入 MSVCP140/VCRUNTIME140(_1)，
# beta.8 包根一个都没有、只有 ocr/ 子目录副本，exe 搜不到，无 VC++
# redist 的机器打不开；windeployqt --compiler-runtime 因 aqt Qt 无
# redist 目录实际没拷）。改用 CMake 官方 InstallRequiredSystemLibraries：
# 按当前 MSVC 工具链定位运行库 DLL，装到包根（与 exe 同级，
# NSIS/便携 zip 共用）。UCRT 是 Win10+ 系统组件（api-ms-* 转发），不随包。
if(WIN32 AND MSVC)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
  set(CMAKE_INSTALL_UCRT_LIBRARIES FALSE)
  include(InstallRequiredSystemLibraries)
  # configure 期自检：三件必需 DLL 不在官方清单里就大声警告
  # （CI 包校验另有包根硬断言兜底，不在此 FATAL 以免误杀本地异构构建）。
  set(_lyrictool_vc_found "")
  foreach(_lyrictool_vc_lib IN LISTS CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
    get_filename_component(_lyrictool_vc_name "${_lyrictool_vc_lib}" NAME)
    string(TOLOWER "${_lyrictool_vc_name}" _lyrictool_vc_name)
    list(APPEND _lyrictool_vc_found "${_lyrictool_vc_name}")
  endforeach()
  foreach(_lyrictool_vc_req IN ITEMS
      msvcp140.dll vcruntime140.dll vcruntime140_1.dll)
    if(NOT _lyrictool_vc_req IN_LIST _lyrictool_vc_found)
      message(WARNING
        "VC runtime ${_lyrictool_vc_req} not in "
        "CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS="
        "${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}; package root may miss it")
    endif()
  endforeach()
endif()

# ocr/ 随包：CI 在 configure 之前生成工程根 ocr/（Win 官方安装包解压
# exe+DLL、Mac 源码静态构建 universal，见 tools/ci/ 与 OCR_PACKAGING.md；
# 扫描 PDF 渲染工具 pdftoppm 与可选 Paddle 引擎同落 ocr/ 布局——
# Win ocr/pdftoppm.exe、ocr/paddle/paddle_ocr.exe+models/，
# Mac ocr/bin/pdftoppm、ocr/bin/paddle_ocr+ocr/paddle/models/，
# 暂存脚本 tools/ci/stage_pdf_renderer.py，运行时解析见
# lyriccore::resolvePdfRenderer/resolvePaddleOcr），
# 整目录随包；ocr/ 已 gitignore，二进制不入仓。本机无 ocr/ 时装一个
# 占位文件把空目录撑进包（NSIS/ZIP 会丢纯空目录），运行时走降级文案。
# Mac 放 bundle 内 Contents/Resources/ocr（resolveTesseract 以
# applicationDirPath=Contents/MacOS 传入时词法拼 ../Resources/ocr，
# 见 core/src/import.cpp bundleCandidates）；Win/Linux 放包根 ocr/
# （与 exe 同级）。USE_SOURCE_PERMISSIONS 保 Mac bin/tesseract 执行位
# （install(DIRECTORY) 默认权限会把它抹掉，POSIX 可执行判定即失败）。
if(APPLE)
  set(_lyrictool_ocr_dest "Pro Pages tool.app/Contents/Resources/ocr")
else()
  set(_lyrictool_ocr_dest "ocr")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/ocr")
  install(DIRECTORY "${CMAKE_SOURCE_DIR}/ocr/"
    DESTINATION "${_lyrictool_ocr_dest}"
    USE_SOURCE_PERMISSIONS
    PATTERN "*~" EXCLUDE
    PATTERN ".DS_Store" EXCLUDE
    PATTERN "dist-*" EXCLUDE
    PATTERN "staging*" EXCLUDE
    PATTERN "*-backup-*" EXCLUDE)
else()
  file(WRITE "${CMAKE_BINARY_DIR}/ocr-placeholder/.gitkeep"
    "OCR 预留目录占位，真实 OCR 文件落入工程 ocr/ 后此文件不再生成。\n")
  install(FILES "${CMAKE_BINARY_DIR}/ocr-placeholder/.gitkeep"
    DESTINATION "${_lyrictool_ocr_dest}")
endif()

# Mac ocr 二进制 ad-hoc 签名。顺序要紧：install 规则按声明顺序执行，
# 本 CODE 在 ocr 目录安装之后、下方 macdeployqt CODE 之前——先把
# Resources/ocr/bin/{tesseract,pdftoppm,paddle_ocr}（及 lib/*.dylib）签好，
# macdeployqt -codesign=- 最后签整个 bundle 时封存的才是最终内容；
# 反过来在 bundle 签名后再改 ocr 文件会破封。macdeployqt 本身不签
# Resources 里的嵌套可执行文件，arm64 代码无签名会被系统直接杀掉。
# CI 构建脚本已预签一次，这里在暂存副本上重签保证入包件必签。
if(APPLE)
  install(CODE [[
    set(_lyrictool_ocr_root
      "${CMAKE_INSTALL_PREFIX}/Pro Pages tool.app/Contents/Resources/ocr")
    set(_lyrictool_ocr_bins "")
    foreach(_lyrictool_ocr_exe IN ITEMS tesseract pdftoppm paddle_ocr)
      if(EXISTS "${_lyrictool_ocr_root}/bin/${_lyrictool_ocr_exe}")
        list(APPEND _lyrictool_ocr_bins
          "${_lyrictool_ocr_root}/bin/${_lyrictool_ocr_exe}")
      endif()
    endforeach()
    file(GLOB _lyrictool_ocr_dylibs "${_lyrictool_ocr_root}/lib/*.dylib")
    list(APPEND _lyrictool_ocr_bins ${_lyrictool_ocr_dylibs})
    foreach(_lyrictool_ocr_bin IN LISTS _lyrictool_ocr_bins)
      message(STATUS "codesign (ad-hoc) ocr: ${_lyrictool_ocr_bin}")
      execute_process(
        COMMAND codesign --force --sign - "${_lyrictool_ocr_bin}"
        RESULT_VARIABLE _lyrictool_sign_rc)
      if(NOT _lyrictool_sign_rc EQUAL 0)
        message(FATAL_ERROR
          "codesign ocr 失败 ${_lyrictool_ocr_bin}，退出码 ${_lyrictool_sign_rc}")
      endif()
    endforeach()
  ]])
endif()

# Qt 运行时：不手工列 DLL/framework（漏插件是经典坑），
# 在 install 阶段（cpack 打包的暂存安装同样触发）调 Qt 官方部署工具：
# 它按 exe/bundle 实际依赖拷 Qt 库、platforms 等插件并修 rpath。
# Linux 本机验证不部署（系统 Qt/本地 .qt 靠 rpath+LD_LIBRARY_PATH，见 NOTES.md）。
if(LYRICTOOL_DEPLOY_QT AND (WIN32 OR APPLE))
  get_target_property(_lyrictool_qmake Qt6::qmake IMPORTED_LOCATION)
  get_filename_component(_lyrictool_qt_bin "${_lyrictool_qmake}" DIRECTORY)
  if(WIN32)
    # --compiler-runtime 保留作双保险，但 aqt Qt 无 redist 目录时它实际
    # 不拷任何 VC 运行库（beta.8 实测包根缺失）；VC 运行库正路是上方
    # InstallRequiredSystemLibraries 装到包根，勿只靠此开关。
    install(CODE "
      message(STATUS \"windeployqt: 拷 Qt 运行时到 \${CMAKE_INSTALL_PREFIX}\")
      execute_process(
        COMMAND \"${_lyrictool_qt_bin}/windeployqt.exe\"
                --release --compiler-runtime
                \"\${CMAKE_INSTALL_PREFIX}/Pro Pages tool.exe\"
        RESULT_VARIABLE _lyrictool_deploy_rc)
      if(NOT _lyrictool_deploy_rc EQUAL 0)
        message(FATAL_ERROR \"windeployqt 失败，退出码 \${_lyrictool_deploy_rc}\")
      endif()
    ")
  else()
    # -codesign=- ：ad-hoc 签名。macdeployqt 改 framework install name 后
    # 原 Qt 签名失效，Apple Silicon 上签名失效的 arm64 代码会被系统直接杀掉；
    # ad-hoc 不是 Developer ID 签名，Gatekeeper 仍会拦，须右键打开/xattr -cr。
    install(CODE "
      message(STATUS \"macdeployqt: 拷 Qt 运行时进 \${CMAKE_INSTALL_PREFIX}/Pro Pages tool.app\")
      execute_process(
        COMMAND \"${_lyrictool_qt_bin}/macdeployqt\"
                \"\${CMAKE_INSTALL_PREFIX}/Pro Pages tool.app\"
                -verbose=1 -codesign=-
        RESULT_VARIABLE _lyrictool_deploy_rc)
      if(NOT _lyrictool_deploy_rc EQUAL 0)
        message(FATAL_ERROR \"macdeployqt 失败，退出码 \${_lyrictool_deploy_rc}\")
      endif()
    ")
  endif()
endif()
