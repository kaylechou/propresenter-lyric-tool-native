#include "lyriccore/txt_export.hpp"
#include "lyriccore/utf8.hpp"
#include "export_sanitize.hpp"
namespace lyriccore {
std::string exportTxt(const std::vector<Page>& pagesIn,
                      const std::string& labelLangIn) {
  std::vector<Page> pages = pagesIn;
  exportsanitize::sanitizePages(pages);
  const std::string labelLang = sanitizeUtf8(labelLangIn);
  // 无有效歌词页返回空串，调用方据此报错不写文件（不导出只有
  // 歌名/段落名的空壳 txt）。
  if (!hasExportableLyricPages(pages)) return "";
  std::string out; bool first = true;
  std::string prevSection;
  for (const auto& p : pages) {
    if (p.blank()) continue;
    if (!first) out += "\n\n";
    first = false;
    // 段落名标签只标一次（2026-12-17 用户定，参考 ProPresenter
    // 样件分组）：同一段落连续多页只在首页标，后续页不重复。
    if (!p.sectionName.empty() && !p.isTitlePage &&
        p.sectionName != prevSection)
      out += localizedSectionLabel(p.sectionName, labelLang) + "\n";
    if (!p.isTitlePage) prevSection = p.sectionName;
    for (size_t i = 0; i < p.lines.size(); ++i) {
      if (i) out += "\n";
      out += p.lines[i];
    }
  }
  return out;
}
}
