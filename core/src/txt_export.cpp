#include "lyriccore/txt_export.hpp"
#include "lyriccore/utf8.hpp"
namespace lyriccore {
std::string exportTxt(const std::vector<Page>& pages) {
  std::string out; bool first = true;
  for (const auto& p : pages) {
    if (p.blank()) continue;
    if (!first) out += "\n\n";
    first = false;
    if (!p.sectionName.empty() && !p.isTitlePage) out += p.sectionName + "\n";
    for (size_t i = 0; i < p.lines.size(); ++i) {
      if (i) out += "\n";
      out += p.lines[i];
    }
  }
  return out;
}
}
