add_library(lyriccore STATIC
  src/utf8.cpp src/model.cpp src/clean.cpp src/paginate.cpp
  src/txt_export.cpp src/pinyin.cpp src/rtf.cpp src/pro_export.cpp src/log.cpp
  src/json.cpp src/library.cpp src/pptx_export.cpp src/zip.cpp src/theme.cpp
  src/protheme_export.cpp src/search.cpp)
target_include_directories(lyriccore PUBLIC include)
if(MSVC)
  target_compile_options(lyriccore PRIVATE /utf-8 /W4)
else()
  target_compile_options(lyriccore PRIVATE -Wall -Wextra)
endif()
target_sources(lyriccore PRIVATE src/i18n.cpp src/i18n_dynamic.cpp src/ui_theme.cpp src/services.cpp)

target_sources(lyriccore PRIVATE src/import.cpp)
target_sources(lyriccore PRIVATE src/library_ops.cpp src/char_format.cpp src/settings.cpp)
