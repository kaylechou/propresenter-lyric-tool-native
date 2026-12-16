#include "lyriccore/i18n_dynamic.hpp"
namespace lyriccore {
namespace {
std::size_t langIndex(UiLang lang) { return static_cast<std::size_t>(lang); }

struct Match {
  std::vector<int> present;      // 命中的段序号（升序，含首段 0）
  std::vector<std::string> gaps; // present[k] 与 present[k+1] 之间的变量
  std::string tail;              // 末段后剩余文本
};

// 对齐 Electron fixb2Match；suffixMatch 时对齐 trilnagTranslateToast/Live
// 的前缀+后缀判定（变量为中间整体）。
bool matchPattern(const std::string& msg, const DynamicTextPattern& pat,
                  Match& m) {
  const std::vector<std::string>& segs = pat.segments[0];
  if (segs.empty()) return false;
  if (pat.suffixMatch) {
    const std::string& a = segs[0];
    if (msg.compare(0, a.size(), a) != 0) return false;
    m.present.push_back(0);
    if (segs.size() == 1) {
      if (msg.size() != a.size()) return false;  // b 为空时须整句相等
      return true;
    }
    const std::string& b = segs.back();
    if (msg.size() < a.size() + b.size()) return false;
    if (msg.compare(msg.size() - b.size(), b.size(), b) != 0) return false;
    m.gaps.push_back(msg.substr(a.size(), msg.size() - a.size() - b.size()));
    m.present.push_back(static_cast<int>(segs.size()) - 1);
    return true;
  }
  std::size_t pos = 0;
  for (std::size_t i = 0; i < segs.size(); ++i) {
    if (i == 0) {
      if (!segs[0].empty()) {
        if (msg.compare(0, segs[0].size(), segs[0]) != 0) return false;
        pos = segs[0].size();
      }
      m.present.push_back(0);
    } else {
      std::size_t idx = msg.find(segs[i], pos);  // 空段在 pos 处命中（同 JS）
      if (idx == std::string::npos) {
        if (i < pat.optional.size() && pat.optional[i]) continue;
        return false;
      }
      m.gaps.push_back(msg.substr(pos, idx - pos));
      pos = idx + segs[i].size();
      m.present.push_back(static_cast<int>(i));
    }
  }
  m.tail = msg.substr(pos);
  if (!pat.tail && !m.tail.empty()) return false;
  return true;
}

// 对齐 Electron fixb2RenderParallel。
std::string renderParallel(const Match& m, const DynamicTextPattern& pat,
                           const std::vector<std::string>& tr) {
  std::string out = tr[static_cast<std::size_t>(m.present[0])];
  for (std::size_t k = 1; k < m.present.size(); ++k)
    out += m.gaps[k - 1] + tr[static_cast<std::size_t>(m.present[k])];
  if (pat.tail) out += m.tail;
  return out;
}

// 对齐 Electron fixb2RenderTpl：{v:i}=第 i 段后变量，未知序号为空串。
std::string renderTpl(const Match& m, const DynamicTextPattern& pat,
                      const std::string& tpl) {
  auto varAfter = [&](int seg) -> std::string {
    for (std::size_t k = 0; k < m.present.size(); ++k) {
      if (m.present[k] != seg) continue;
      if (k + 1 < m.present.size()) return m.gaps[k];
      return pat.tail ? m.tail : std::string();
    }
    return std::string();
  };
  std::string out, rest = tpl;
  while (true) {
    std::size_t a = rest.find("{v:");
    if (a == std::string::npos) { out += rest; break; }
    std::size_t b = rest.find('}', a);
    if (b == std::string::npos) { out += rest; break; }
    // parseInt 语义：取前导整数（可带符号），无数字则为 NaN -> 空串。
    std::string num = rest.substr(a + 3, b - (a + 3));
    std::size_t used = 0;
    int seg = -1;
    try {
      seg = std::stoi(num, &used);
    } catch (...) {
      seg = -1;
      used = 0;
    }
    out += rest.substr(0, a);
    if (used > 0) out += varAfter(seg);
    rest = rest.substr(b + 1);
  }
  return out;
}

bool channelAllows(DynamicChannel channel, DynamicSource source) {
  switch (channel) {
    case DynamicChannel::Any: return true;
    case DynamicChannel::Status: return source == DynamicSource::Fixb2;
    case DynamicChannel::Toast:
      return source != DynamicSource::TrilangLive;
    case DynamicChannel::Live:
      return source != DynamicSource::TrilangToast;
  }
  return true;
}
}  // namespace

const std::vector<DynamicTextPattern>& dynamicTextPatterns() {
  // 数据由 tools/gen/gen_i18n_dynamic.js 从 Electron index.html 生成：
  // FIXB2_TABLE 初表 296 + TITLEPAGE push 9 + TRILANG_TOASTS 24 +
  // TRILANG_LIVEPROG 7 = 336 条，顺序即 Electron 匹配优先级。
  static const std::vector<DynamicTextPattern> patterns = {
#include "i18n_dynamic_data.inc"
  };
  return patterns;
}

DynamicTranslateResult translateDynamic(const std::string& text, UiLang lang,
                                        DynamicChannel channel) {
  const auto& patterns = dynamicTextPatterns();
  for (std::size_t i = 0; i < patterns.size(); ++i) {
    const DynamicTextPattern& pat = patterns[i];
    if (!channelAllows(channel, pat.source)) continue;
    Match m;
    if (!matchPattern(text, pat, m)) continue;
    DynamicTranslateResult r;
    r.hit = true;
    r.index = static_cast<int>(i);
    if (lang == UiLang::ZhCN) {
      r.text = text;  // 中文原样返回，hit 照常报告（Electron 同）
      return r;
    }
    const std::string& tpl = pat.tpl[langIndex(lang)];
    if (!tpl.empty()) {
      r.text = renderTpl(m, pat, tpl);
      return r;
    }
    // 平行段；该语段表为空时回退 en（Electron: pat[key] || pat["en"]）。
    const auto& tr = pat.segments[langIndex(lang)].empty()
                         ? pat.segments[langIndex(UiLang::En)]
                         : pat.segments[langIndex(lang)];
    r.text = renderParallel(m, pat, tr);
    return r;
  }
  return {text, false, -1};  // 未命中原样返回，绝不改写未知文本
}

std::vector<std::string> missingDynamicTexts(
    const std::vector<DynamicTextPattern>& patterns) {
  std::vector<std::string> missing;
  for (std::size_t i = 0; i < patterns.size(); ++i) {
    const DynamicTextPattern& pat = patterns[i];
    const std::size_t n = pat.segments[0].size();
    if (n == 0) {
      missing.push_back(std::to_string(i) + "@zh-CN");
      continue;
    }
    for (UiLang lang : allUiLangs()) {
      if (lang == UiLang::ZhCN) continue;
      // 有调序模板时段表可不参与渲染，但数据里段表仍齐全，一并核。
      if (pat.segments[langIndex(lang)].size() != n)
        missing.push_back(std::to_string(i) + "@" + uiLangCode(lang));
    }
    if (!pat.optional.empty() && pat.optional.size() != n)
      missing.push_back(std::to_string(i) + "@optional");
  }
  return missing;
}
}  // namespace lyriccore
