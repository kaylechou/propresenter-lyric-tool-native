add_library(lyriccore STATIC
  src/utf8.cpp src/model.cpp src/clean.cpp src/paginate.cpp
  src/txt_export.cpp src/pinyin.cpp src/rtf.cpp src/pro_export.cpp src/log.cpp
  src/json.cpp src/library.cpp src/pptx_export.cpp src/zip.cpp src/theme.cpp
  src/protheme_export.cpp src/search.cpp src/search_body.cpp src/services_sync.cpp)
target_include_directories(lyriccore PUBLIC include)
if(MSVC)
  target_compile_options(lyriccore PRIVATE /utf-8 /W4)
else()
  target_compile_options(lyriccore PRIVATE -Wall -Wextra)
endif()
target_sources(lyriccore PRIVATE src/i18n.cpp src/i18n_dynamic.cpp src/ui_theme.cpp src/services.cpp)

target_sources(lyriccore PRIVATE src/import.cpp)
target_sources(lyriccore PRIVATE src/library_ops.cpp src/char_format.cpp src/settings.cpp src/font_names.cpp src/extras040.cpp)

# macOS 的 iconv 在独立 libiconv 里（Linux glibc 内置、Windows 走 Win32 API）：
# 不链接则 import_tests 等链接期 Undefined symbols _iconv（CI 首跑实证）。
if(APPLE)
  find_library(ICONV_LIBRARY iconv REQUIRED)
  target_link_libraries(lyriccore PUBLIC ${ICONV_LIBRARY})
endif()
