add_executable(lyriccore_tests test_main.cpp)
target_link_libraries(lyriccore_tests PRIVATE lyriccore)
add_test(NAME lyriccore_tests COMMAND lyriccore_tests)
# .pro 回验：生成样例文件供 Python schema 解析（tools/verify_pro.py）
add_executable(pro_sample pro_sample.cpp)
target_link_libraries(pro_sample PRIVATE lyriccore)
# 前后端连接集成测试（需 Qt6 Test，offscreen 无头跑）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(connection_tests test_connection.cpp)
    target_link_libraries(connection_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME connection_tests COMMAND connection_tests)
    set_tests_properties(connection_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endif()
endif()
add_executable(clean_align_tests test_clean_align.cpp)
target_link_libraries(clean_align_tests PRIVATE lyriccore)
add_test(NAME clean_align_tests COMMAND clean_align_tests)

add_executable(library_tests test_library.cpp)
target_link_libraries(library_tests PRIVATE lyriccore)
add_test(NAME library_tests COMMAND library_tests)
add_executable(pptx_tests test_pptx.cpp)
target_link_libraries(pptx_tests PRIVATE lyriccore)
add_test(NAME pptx_tests COMMAND pptx_tests ${CMAKE_CURRENT_BINARY_DIR}/sample.pptx)
# 任务A 拼音成组联动（锚点/间隙等比、整块入画布、scale_behavior=1）
add_executable(pinyin_linkage_tests test_pinyin_linkage.cpp)
target_link_libraries(pinyin_linkage_tests PRIVATE lyriccore)
add_test(NAME pinyin_linkage_tests COMMAND pinyin_linkage_tests)
set_tests_properties(pinyin_linkage_tests PROPERTIES
  LABELS "pinyin;core;paginate;export-pro;export-pptx")
add_executable(pinyin_trad_tests test_pinyin_trad.cpp)
target_link_libraries(pinyin_trad_tests PRIVATE lyriccore)
add_test(NAME pinyin_trad_tests COMMAND pinyin_trad_tests)
add_executable(decoration_tests test_decoration.cpp)
target_link_libraries(decoration_tests PRIVATE lyriccore)
add_test(NAME decoration_tests COMMAND decoration_tests)
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(translate_tests test_translate.cpp)
    target_link_libraries(translate_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME translate_tests COMMAND translate_tests)
    set_tests_properties(translate_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endif()
endif()
add_executable(style_tests test_style.cpp)
target_link_libraries(style_tests PRIVATE lyriccore)
add_test(NAME style_tests COMMAND style_tests ${CMAKE_CURRENT_BINARY_DIR}/sample.proTheme)
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(network_watch_tests test_network_watch.cpp)
    target_link_libraries(network_watch_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME network_watch_tests COMMAND network_watch_tests)
    set_tests_properties(network_watch_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen" LABELS "network;app")
    add_executable(search_net_tests test_search_net.cpp)
    target_link_libraries(search_net_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME search_net_tests
      COMMAND search_net_tests ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/search)
    set_tests_properties(search_net_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endif()
endif()
add_executable(search_tests test_search.cpp)
target_link_libraries(search_tests PRIVATE lyriccore)
add_test(NAME search_tests COMMAND search_tests ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/search)
add_executable(services_tests test_services.cpp)
target_link_libraries(services_tests PRIVATE lyriccore)
add_test(NAME services_tests COMMAND services_tests)

add_executable(import_tests test_import.cpp)
target_link_libraries(import_tests PRIVATE lyriccore)
target_compile_definitions(import_tests PRIVATE LYRIC_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME import_tests COMMAND import_tests)
add_executable(ui_align_tests test_ui_align.cpp)
target_link_libraries(ui_align_tests PRIVATE lyriccore)
add_test(NAME ui_align_tests COMMAND ui_align_tests)
add_executable(title_style_tests test_title_style.cpp)
target_link_libraries(title_style_tests PRIVATE lyriccore)
add_test(NAME title_style_tests COMMAND title_style_tests ${CMAKE_CURRENT_BINARY_DIR}/title_style_sample.pro)
add_executable(i18n_dynamic_tests test_i18n_dynamic.cpp)
target_link_libraries(i18n_dynamic_tests PRIVATE lyriccore)
add_test(NAME i18n_dynamic_tests COMMAND i18n_dynamic_tests)
add_executable(library_ops_tests test_library_ops.cpp)
target_link_libraries(library_ops_tests PRIVATE lyriccore)
add_test(NAME library_ops_tests COMMAND library_ops_tests)
add_executable(settings_tests test_settings.cpp)
target_link_libraries(settings_tests PRIVATE lyriccore)
add_test(NAME settings_tests COMMAND settings_tests)
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(canvas_tests test_canvas.cpp)
    target_link_libraries(canvas_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME canvas_tests COMMAND canvas_tests)
    set_tests_properties(canvas_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endif()
endif()
add_executable(char_format_export_tests test_char_format_export.cpp)
target_link_libraries(char_format_export_tests PRIVATE lyriccore)
add_test(NAME char_format_export_tests COMMAND char_format_export_tests
  ${CMAKE_CURRENT_BINARY_DIR}/charfmt.pro
  ${CMAKE_CURRENT_BINARY_DIR}/charfmt.pptx
  ${CMAKE_CURRENT_BINARY_DIR}/charfmt_grad.pro)

# ---- 模块标签（ARCHITECTURE.md §6/§7）：补丁只跑相关模块 ----
# 用法：ctest --test-dir build-qt -L <模块>（如 -L clean、-L export-pro）
#       ctest --test-dir build-qt -L core（全部 core 套件，不含 app 层）
# 标签口径：首标签=主模块，其余=连带覆盖的模块；connection 另带
# "connection" 标签，补丁流程固定加跑：-L '<模块>|connection'
set_tests_properties(lyriccore_tests PROPERTIES LABELS
  "core-smoke;core;model;paginate;export-txt;export-pro;rtf;pinyin;clean;log")
set_tests_properties(clean_align_tests PROPERTIES LABELS "clean;core")
set_tests_properties(library_tests PROPERTIES LABELS "library;core")
set_tests_properties(library_ops_tests PROPERTIES LABELS
  "library-ops;core;library;char-format")
set_tests_properties(pptx_tests PROPERTIES LABELS
  "export-pptx;core;paginate;pinyin;decoration")
set_tests_properties(pinyin_trad_tests PROPERTIES LABELS "pinyin;core;utf8")
set_tests_properties(decoration_tests PROPERTIES LABELS
  "decoration;core;export-pro;export-pptx;theme")
set_tests_properties(style_tests PROPERTIES LABELS
  "theme;core;export-pro;export-pptx;export-protheme;zip")
set_tests_properties(title_style_tests PROPERTIES LABELS
  "theme;core;export-pro;title-style")
set_tests_properties(search_tests PROPERTIES LABELS "search;core;clean")
set_tests_properties(services_tests PROPERTIES LABELS
  "services;core;library;i18n;ui-theme")
set_tests_properties(import_tests PROPERTIES LABELS "import;core;clean")
set_tests_properties(ui_align_tests PROPERTIES LABELS "ui-theme;core;i18n")
set_tests_properties(i18n_dynamic_tests PROPERTIES LABELS
  "i18n;core;i18n-dynamic;ui-theme")
set_tests_properties(settings_tests PROPERTIES LABELS
  "settings;core;library;theme")
set_tests_properties(char_format_export_tests PROPERTIES LABELS
  "char-format;core;export-pro;export-pptx;rtf")
if(TARGET canvas_tests)
  set_tests_properties(canvas_tests PROPERTIES LABELS
    "canvas;app;settings;export-pro;export-pptx;export-protheme;decoration;i18n")
endif()
if(TARGET connection_tests)
  set_tests_properties(connection_tests PROPERTIES LABELS
    "connection;app;i18n;ui-theme")
endif()
if(TARGET search_net_tests)
  set_tests_properties(search_net_tests PROPERTIES LABELS
    "search;connection;app")
endif()
if(TARGET translate_tests)
  set_tests_properties(translate_tests PROPERTIES LABELS
    "translate;app;connection")
endif()

# 0.2.0 界面批（菜单/预览画布/自动落盘/拖放/最近/窗口记忆/查找替换）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(ui020_tests test_ui020.cpp)
    target_link_libraries(ui020_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME ui020_tests COMMAND ui020_tests)
    set_tests_properties(ui020_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "ui020;connection;app;i18n;ui-theme;settings;library")
  endif()
endif()

# 0.3.0 服务批（搜索正文/多来源/AI 提供方/GitHub 同步/更新下载/
# 反馈列表/OCR 补包/草稿/打印，离线假服务端）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(services030_tests test_services030.cpp)
    target_link_libraries(services030_tests PRIVATE mainwindow Qt6::Test)
    target_compile_definitions(services030_tests PRIVATE
      LYRIC_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
    add_test(NAME services030_tests COMMAND services030_tests)
    set_tests_properties(services030_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "services030;services;search;translate;connection;app;library;import")
  endif()
endif()

# 0.4.0 收尾批 core（语义/导入/probundle/拆页模式/形状/逐行/CCLI/逐页主题）
add_executable(test040_tests test_040.cpp)
target_link_libraries(test040_tests PRIVATE lyriccore)
add_test(NAME test040_tests COMMAND test040_tests)
set_tests_properties(test040_tests PROPERTIES
  LABELS "core;export-pro;export-pptx;import;theme")
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(test040_app_tests test_040_app.cpp)
    target_link_libraries(test040_app_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME test040_app_tests COMMAND test040_app_tests)
    set_tests_properties(test040_app_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;library;settings;export-pro;export-pptx;import")
  endif()
endif()

# 1.0.0：.pro 编排/时间线闭环（core）+ 液态玻璃真模糊（app）
add_executable(test100_tests test_100.cpp)
target_link_libraries(test100_tests PRIVATE lyriccore)
add_test(NAME test100_tests COMMAND test100_tests)
set_tests_properties(test100_tests PROPERTIES
  LABELS "core;export-pro;import")
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(glass_tests test_glass.cpp)
    target_link_libraries(glass_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME glass_tests COMMAND glass_tests)
    set_tests_properties(glass_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;ui-theme")
  endif()
endif()

# 任务A 搜索/服务批（Enzonic 默认备用/中央库/登录/共识增量跨语言/
# 更新选线/反馈 Worker，离线假服务端）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(search_services_a_tests test_search_services_a.cpp)
    target_link_libraries(search_services_a_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME search_services_a_tests COMMAND search_services_a_tests)
    set_tests_properties(search_services_a_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "search;services;connection;app")
  endif()
endif()

# 任务D Enzonic 流量提示 + CDN 选线（用量解析/阈值/超额切线/镜像腿，
# 离线假服务端）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(enzonic_cdn_tests test_enzonic_cdn.cpp)
    target_link_libraries(enzonic_cdn_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME enzonic_cdn_tests COMMAND enzonic_cdn_tests)
    set_tests_properties(enzonic_cdn_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "services;connection;app")
  endif()
endif()

# ---- 1.1.0 新增套件 ----
add_executable(sections110_tests test_sections110.cpp)
target_link_libraries(sections110_tests PRIVATE lyriccore)
add_test(NAME sections110_tests COMMAND sections110_tests)
set_tests_properties(sections110_tests PROPERTIES LABELS "core;model;clean;export-pro")
add_executable(ocr110_tests test_ocr110.cpp)
target_link_libraries(ocr110_tests PRIVATE lyriccore)
add_test(NAME ocr110_tests COMMAND ocr110_tests)
set_tests_properties(ocr110_tests PROPERTIES LABELS "core;import;ocr")
add_executable(protheme110_tests test_protheme110.cpp)
target_link_libraries(protheme110_tests PRIVATE lyriccore)
add_test(NAME protheme110_tests COMMAND protheme110_tests)
set_tests_properties(protheme110_tests PROPERTIES LABELS "core;theme;export-protheme")

# 批3-D 中央库状态/译文落盘/文件夹批量同源（离线假中央库）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(batch3d_app_tests test_batch3d_app.cpp)
    target_link_libraries(batch3d_app_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME batch3d_app_tests COMMAND batch3d_app_tests)
    set_tests_properties(batch3d_app_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;library;export-pro;export-pptx;translate")
  endif()
endif()

# 批3-B 设置单一来源/密钥安全存储/OCR 语言包目录
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(batch3b_settings_tests test_batch3b_settings.cpp)
    target_link_libraries(batch3b_settings_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME batch3b_settings_tests COMMAND batch3b_settings_tests)
    set_tests_properties(batch3b_settings_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "settings;app;connection;translate;import;ocr")
  endif()
endif()

# 批3-A 长操作真后台/取消令牌/实时反馈（离线慢服务端）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(batch3a_ops_tests test_batch3a_ops.cpp)
    target_link_libraries(batch3a_ops_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME batch3a_ops_tests COMMAND batch3a_ops_tests)
    set_tests_properties(batch3a_ops_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;search;translate;services;import;export-pro")
  endif()
endif()

# 批4集成收口（对比度 AA/编排时间线入口/failureKind/预览全歌基准）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(batch4_close_tests test_batch4_close.cpp)
    target_link_libraries(batch4_close_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME batch4_close_tests COMMAND batch4_close_tests)
    set_tests_properties(batch4_close_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;controls;export-pro;search;ui-theme")
  endif()
endif()

# 批4-A 控件细节（❓扩围/菜单/确认/禁用/空状态/拖放/右键）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(batch4a_controls_tests test_batch4a_controls.cpp)
    target_link_libraries(batch4a_controls_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME batch4a_controls_tests COMMAND batch4a_controls_tests)
    set_tests_properties(batch4a_controls_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;controls")
  endif()
endif()

# ❓残留补测（逐控件覆盖率/豁免清单/菜单57/无死键）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(help_coverage_tests test_help_coverage.cpp)
    target_link_libraries(help_coverage_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME help_coverage_tests COMMAND help_coverage_tests)
    set_tests_properties(help_coverage_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;controls")
  endif()
endif()

# P1 回归：空歌词导出拦截 + OCR 子进程超时/取消（假进程）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(p1_empty_ocr_tests test_p1_empty_ocr.cpp)
    target_link_libraries(p1_empty_ocr_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME p1_empty_ocr_tests COMMAND p1_empty_ocr_tests)
    set_tests_properties(p1_empty_ocr_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "connection;app;import;ocr;export-pro;export-pptx;export-txt")
  endif()
endif()

# 批A 硬化负向/边界（pb/zip/RTF/读取上限/inflate/bundle/云端凭证与 https）
add_executable(batch_a_hardening_tests test_batch_a_hardening.cpp)
target_link_libraries(batch_a_hardening_tests PRIVATE lyriccore)
add_test(NAME batch_a_hardening_tests COMMAND batch_a_hardening_tests)
set_tests_properties(batch_a_hardening_tests PROPERTIES
  LABELS "core;import;ocr;export-pro;zip")

# beta.8 修补真测试（净化/钳制/Google/PDF/滚动对象/描边跟随）
add_executable(beta8_tests test_beta8.cpp)
target_link_libraries(beta8_tests PRIVATE lyriccore)
add_test(NAME beta8_tests COMMAND beta8_tests)
set_tests_properties(beta8_tests PROPERTIES
  LABELS "core;export-pro;export-pptx;export-txt;search;import")

# 滚动按页 + 滚动文本分页（歌名歌词不滚、新增页滚、逐页强制）
add_executable(scroll_pages_tests test_scroll_pages.cpp)
target_link_libraries(scroll_pages_tests PRIVATE lyriccore)
add_test(NAME scroll_pages_tests COMMAND scroll_pages_tests)
set_tests_properties(scroll_pages_tests PROPERTIES
  LABELS "core;export-pro;export-pptx")

# 2026-12-31 整合审计 core 回归（P0/9/10/11/13/14/21/22/23）
add_executable(audit1231_core_tests test_audit1231_core.cpp)
target_link_libraries(audit1231_core_tests PRIVATE lyriccore)
add_test(NAME audit1231_core_tests COMMAND audit1231_core_tests)
set_tests_properties(audit1231_core_tests PROPERTIES
  LABELS "core;export-pro;export-pptx;export-protheme;export-txt;pinyin;paginate")

# 2026-12-31 整合审计 app 层回归（清单2/3/4/5/6/7/8/12/13/14/15/22）
if(TARGET mainwindow)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    add_executable(audit1231_app_tests test_audit1231_app.cpp)
    target_link_libraries(audit1231_app_tests PRIVATE mainwindow Qt6::Test)
    add_test(NAME audit1231_app_tests COMMAND audit1231_app_tests)
    set_tests_properties(audit1231_app_tests PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
      LABELS "app;controls;export-txt;export-pro;import;i18n")
  endif()
endif()
