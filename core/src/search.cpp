#include "lyriccore/search.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <utility>

#include "lyriccore/clean.hpp"
#include "lyriccore/library_ops.hpp"  // toSimplified 统一口径（§8-C2）
#include "lyriccore/utf8.hpp"

namespace lyriccore {
namespace {

bool isBlank(const std::string& s) { return trim(s).empty();}

std::string lowerAscii(std::string s) {
for (char& c: s)
if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
return s;
}
bool contains(const std::string& hay, const std::string& needle) {
return hay.find(needle)!= std::string::npos;
}
bool startsWith(const std::string& s, const std::string& prefix) {
return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

// 折叠空白（含 NBSP/全角空格）为单个空格并去首尾。
std::string collapseWhitespace(const std::string& s) {
std::vector<char32_t> out;
bool pendingSpace = false;
for (char32_t cp: decodeUtf8(s)) {
bool ws = cp == U' ' || cp == U'\t' || cp == U'\n' || cp == U'\r' ||
cp == 0x00A0 || cp == 0x3000;
if (ws) {
pendingSpace =!out.empty();
continue;
}
if (pendingSpace) out.push_back(U' ');
pendingSpace = false;
out.push_back(cp);
}
return encodeUtf8(out);
}

} // namespace

std::string decodeSearchHtmlEntities(const std::string& text) {
// 命名实体表：Electron wmDecodeEntities 口径（常用集）。
static const std::map<std::string, std::string> kNamed = {
{"nbsp", " "}, {"amp", "&"}, {"lt", "<"}, {"gt", ">"}, {"quot", "\""},
{"apos", "'"}, {"copy", "©"}, {"reg", "®"}, {"hellip", "…"},
{"mdash", "—"}, {"ndash", "–"}, {"lsquo", "‘"}, {"rsquo", "’"},
{"ldquo", "“"}, {"rdquo", "”"}, {"laquo", "«"}, {"raquo", "»"},
{"times", "×"}, {"divide", "÷"}, {"middot", "·"}, {"deg", "°"},
{"plusmn", "±"}, {"micro", "µ"}, {"para", "¶"}, {"sect", "§"},
{"dagger", "†"}, {"bull", "•"}, {"prime", "′"}, {"Prime", "″"},
{"trade", "™"}, {"euro", "€"}, {"pound", "£"}, {"yen", "¥"},
{"cent", "¢"}, {"curren", "¤"}, {"brvbar", "¦"}, {"uml", "¨"},
{"ordf", "ª"}, {"ordm", "º"}, {"iexcl", "¡"}, {"iquest", "¿"},
{"szlig", "ß"}, {"agrave", "à"}, {"eacute", "é"}, {"ccedilla", "ç"},
{"ntilde", "ñ"}, {"auml", "ä"}, {"ouml", "ö"}, {"uuml", "ü"},
{"Auml", "Ä"}, {"Ouml", "Ö"}, {"Uuml", "Ü"},
};
std::string out;
std::size_t i = 0;
while (i < text.size()) {
if (text[i]!= '&') {
out += text[i++];
continue;
}
std::size_t semi = text.find(';', i + 1);
// 实体体最长约 10 字符；太远的分号不当实体。
if (semi == std::string::npos || semi - i > 12 || semi == i + 1) {
out += text[i++];
continue;
}
std::string body = text.substr(i + 1, semi - i - 1);
std::string decoded;
bool ok = false;
if (body[0] == '#') {
bool hex = body.size() > 1 && (body[1] == 'x' || body[1] == 'X');
std::string digits = body.substr(hex? 2: 1);
if (!digits.empty() &&
digits.find_first_not_of(hex? "0123456789abcdefABCDEF"
: "0123456789") == std::string::npos) {
long code = std::strtol(digits.c_str(), nullptr, hex? 16: 10);
if (code > 0 && code <= 0x10FFFF &&
!(code >= 0xD800 && code <= 0xDFFF)) {
decoded = encodeUtf8(static_cast<char32_t>(code));
ok = true;
}
}
} else {
auto it = kNamed.find(body);
if (it == kNamed.end()) it = kNamed.find(lowerAscii(body));
if (it!= kNamed.end()) {
decoded = it->second;
ok = true;
}
}
if (ok) {
out += decoded; // 单遍：解出的文本不再扫描
i = semi + 1;
} else {
out += text[i++];
}
}
return out;
}

namespace {

// 去标签取文本。spaceBetween=true 为中转 stripTags 口径（标签换空格，
// 如百度 <em>如鹿</em>切慕 →「如鹿 切慕」）；false 为 Electron DOM
// textContent 口径（标签直接拼接）。两者都解实体、折叠空白。
std::string stripTags(const std::string& html, bool spaceBetween) {
std::string out;
std::size_t i = 0;
while (i < html.size()) {
if (html[i] == '<') {
std::size_t gt = html.find('>', i);
if (gt == std::string::npos) break;
if (spaceBetween) out += ' ';
i = gt + 1;
} else {
out += html[i++];
}
}
return collapseWhitespace(decodeSearchHtmlEntities(out));
}
// 中转 cleanText 口径：解实体、折叠空白（用于 href）。
std::string cleanAttrText(const std::string& s) {
return collapseWhitespace(decodeSearchHtmlEntities(s));
}

// ---- 极简 HTML 标签扫描（够结果页结构用，非通用 DOM）----
struct Tag {
std::size_t start = 0; // '<' 位置
std::size_t innerStart = 0; // '>' 之后
std::string name; // 小写标签名
std::map<std::string, std::string> attrs; // 小写属性名→解实体后的值
bool closing = false;
bool selfClosing = false;
};

std::vector<Tag> scanTags(const std::string& html) {
std::vector<Tag> tags;
std::size_t i = 0;
while (i < html.size()) {
std::size_t lt = html.find('<', i);
if (lt == std::string::npos) break;
if (html.compare(lt, 4, "<!--") == 0) {
std::size_t end = html.find("-->", lt + 4);
i = end == std::string::npos? html.size(): end + 3;
continue;
}
// 找 '>'，跳过引号内的。
std::size_t j = lt + 1;
char quote = 0;
while (j < html.size()) {
char c = html[j];
if (quote) {
if (c == quote) quote = 0;
} else if (c == '"' || c == '\'') {
quote = c;
} else if (c == '>') {
break;
}
++j;
}
if (j >= html.size()) break;
std::string inside = html.substr(lt + 1, j - lt - 1);
i = j + 1;
std::size_t p = 0;
Tag tag;
tag.start = lt;
tag.innerStart = j + 1;
if (p < inside.size() && inside[p] == '/') {
tag.closing = true;
++p;
}
if (p < inside.size() && (inside[p] == '!' || inside[p] == '?')) continue;
std::size_t nameStart = p;
while (p < inside.size() &&
(std::isalnum(static_cast<unsigned char>(inside[p])) ||
inside[p] == '-' || inside[p] == '_'))
++p;
if (p == nameStart) continue;
tag.name = lowerAscii(inside.substr(nameStart, p - nameStart));
if (!inside.empty() && inside.back() == '/') tag.selfClosing = true;
// 属性：name / name=value（双引号、单引号、无引号）。
while (p < inside.size()) {
while (p < inside.size() &&
std::isspace(static_cast<unsigned char>(inside[p])))
++p;
if (p >= inside.size() || inside[p] == '/') break;
std::size_t attrStart = p;
while (p < inside.size() && inside[p]!= '=' &&
!std::isspace(static_cast<unsigned char>(inside[p])) &&
inside[p]!= '/')
++p;
std::string attrName =
lowerAscii(inside.substr(attrStart, p - attrStart));
while (p < inside.size() &&
std::isspace(static_cast<unsigned char>(inside[p])))
++p;
std::string attrValue;
if (p < inside.size() && inside[p] == '=') {
++p;
while (p < inside.size() &&
std::isspace(static_cast<unsigned char>(inside[p])))
++p;
if (p < inside.size() && (inside[p] == '"' || inside[p] == '\'')) {
char q = inside[p++];
std::size_t valueStart = p;
while (p < inside.size() && inside[p]!= q) ++p;
attrValue = inside.substr(valueStart, p - valueStart);
if (p < inside.size()) ++p;
} else {
std::size_t valueStart = p;
while (p < inside.size() &&
!std::isspace(static_cast<unsigned char>(inside[p])))
++p;
attrValue = inside.substr(valueStart, p - valueStart);
}
}
if (!attrName.empty())
tag.attrs[attrName] = decodeSearchHtmlEntities(attrValue);
}
tags.push_back(std::move(tag));
}
return tags;
}

std::string attrOf(const Tag& tag, const std::string& name) {
auto it = tag.attrs.find(name);
return it == tag.attrs.end()? "": it->second;
}
std::vector<std::string> classTokens(const Tag& tag) {
std::vector<std::string> out;
std::string cls = attrOf(tag, "class");
std::size_t i = 0;
while (i < cls.size()) {
while (i < cls.size() && std::isspace(static_cast<unsigned char>(cls[i])))
++i;
std::size_t start = i;
while (i < cls.size() &&!std::isspace(static_cast<unsigned char>(cls[i])))
++i;
if (i > start) out.push_back(cls.substr(start, i - start));
}
return out;
}
bool hasClassToken(const Tag& tag, const std::string& token) {
for (const auto& t: classTokens(tag))
if (t == token) return true;
return false;
}
bool hasClassTokenPrefix(const Tag& tag, const std::string& prefix) {
for (const auto& t: classTokens(tag))
if (startsWith(t, prefix)) return true;
return false;
}

// tags[idx] 的内部 HTML（同名标签深度配对）；无闭合取到文末。
std::string innerHtml(const std::string& html, const std::vector<Tag>& tags,
std::size_t idx) {
const Tag& open = tags[idx];
if (open.selfClosing) return "";
int depth = 1;
for (std::size_t k = idx + 1; k < tags.size(); ++k) {
if (tags[k].name!= open.name) continue;
if (tags[k].closing) {
if (--depth == 0)
return html.substr(open.innerStart, tags[k].start - open.innerStart);
} else if (!tags[k].selfClosing) {
++depth;
}
}
return html.substr(open.innerStart);
}
// tags[idx] 元素在 html 中的结束位置（闭合标签之后）。
std::size_t elementEnd(const std::string& html, const std::vector<Tag>& tags,
std::size_t idx) {
const Tag& open = tags[idx];
if (open.selfClosing) return open.innerStart;
int depth = 1;
for (std::size_t k = idx + 1; k < tags.size(); ++k) {
if (tags[k].name!= open.name) continue;
if (tags[k].closing) {
if (--depth == 0) return tags[k].innerStart;
} else if (!tags[k].selfClosing) {
++depth;
}
}
return html.size();
}

// 严格百分号解码（decodeURIComponent 口径：'+' 不转空格，
// 非法 % 序列返回 nullopt）。
std::optional<std::string> percentDecode(const std::string& s) {
auto hexVal = [](char c) -> int {
if (c >= '0' && c <= '9') return c - '0';
if (c >= 'a' && c <= 'f') return c - 'a' + 10;
if (c >= 'A' && c <= 'F') return c - 'A' + 10;
return -1;
};
std::string out;
for (std::size_t i = 0; i < s.size(); ++i) {
if (s[i] == '%') {
if (i + 2 >= s.size()) return std::nullopt;
int hi = hexVal(s[i + 1]), lo = hexVal(s[i + 2]);
if (hi < 0 || lo < 0) return std::nullopt;
out += static_cast<char>(hi * 16 + lo);
i += 2;
} else {
out += s[i];
}
}
return out;
}
bool isHttpUrl(const std::string& url) {
return startsWith(url, "http://") || startsWith(url, "https://");
}
// Electron wmHostOf：小写主机名并去掉 www. 前缀。
std::string hostOf(const std::string& url, bool stripWww = true) {
std::size_t scheme = url.find("://");
if (scheme == std::string::npos) return "";
std::size_t start = scheme + 3;
std::size_t end = url.find_first_of("/?#:", start);
std::string host = lowerAscii(url.substr(
start, end == std::string::npos? std::string::npos: end - start));
if (stripWww && startsWith(host, "www.")) host = host.substr(4);
return host;
}

SearchCandidate webCandidate(std::string title, std::string snippet,
std::string source, std::string url) {
SearchCandidate c;
c.title = std::move(title);
c.snippet = std::move(snippet);
c.source = std::move(source);
c.url = std::move(url);
c.needsFetch = true;
return c;
}

// ---- Bing（中转 parseBing 口径；块定位放宽为 class 含 b_algo 的 li，
// 属性顺序/附加类名不限——中转正则要求 class="b_algo" 为首属性且
// 精确值，真实页变体会被它漏掉，此处为有意放宽，见 SEARCH_ALIGN）----
std::vector<SearchCandidate> parseBingHtml(const std::string& html,
std::size_t cap) {
auto tags = scanTags(html);
std::vector<std::size_t> blocks;
for (std::size_t i = 0; i < tags.size(); ++i)
if (tags[i].name == "li" &&!tags[i].closing &&
hasClassToken(tags[i], "b_algo"))
blocks.push_back(i);
std::vector<SearchCandidate> out;
for (std::size_t b = 0; b < blocks.size() && out.size() < cap; ++b) {
std::size_t segStart = tags[blocks[b]].innerStart;
std::size_t segEnd = b + 1 < blocks.size()? tags[blocks[b + 1]].start
: html.size();
// h2 内的第一个 a 为标题链接。
std::string title, url, snippet;
for (std::size_t i = blocks[b] + 1;
i < tags.size() && tags[i].start < segEnd; ++i) {
if (tags[i].name!= "h2" || tags[i].closing) continue;
std::size_t h2End = elementEnd(html, tags, i);
for (std::size_t k = i + 1; k < tags.size() && tags[k].start < h2End;
++k) {
if (tags[k].name == "a" &&!tags[k].closing) {
url = cleanAttrText(attrOf(tags[k], "href"));
title = stripTags(innerHtml(html, tags, k), true);
break;
}
}
break;
}
if (title.empty()) continue; // 中转口径：无标题整条跳过
// 摘要：b_caption 全文；无则第一个 p。
for (std::size_t i = blocks[b] + 1;
i < tags.size() && tags[i].start < segEnd; ++i) {
if (tags[i].name == "div" &&!tags[i].closing &&
hasClassToken(tags[i], "b_caption")) {
snippet = stripTags(innerHtml(html, tags, i), true);
break;
}
}
if (snippet.empty()) {
for (std::size_t i = blocks[b] + 1;
i < tags.size() && tags[i].start < segEnd; ++i) {
if (tags[i].name == "p" &&!tags[i].closing) {
snippet = stripTags(innerHtml(html, tags, i), true);
break;
}
}
}
(void)segStart;
out.push_back(webCandidate(title, snippet, "网页搜索 · Bing", url));
}
return out;
}

// ---- 百度（中转 parseBaidu 口径：全页 h3>a 为结果，c-abstract 摘要
// 按下标配对——某条缺摘要时后续摘要整体错位一位，此为继承中转的
// 已知脆弱行为，样本 baidu_results.html 专门覆盖，见 SEARCH_ALIGN）----
std::vector<SearchCandidate> parseBaiduHtml(const std::string& html,
std::size_t cap) {
auto tags = scanTags(html);
std::vector<SearchCandidate> out;
for (std::size_t i = 0; i < tags.size() && out.size() < cap; ++i) {
if (tags[i].name!= "h3" || tags[i].closing) continue;
std::size_t h3End = elementEnd(html, tags, i);
for (std::size_t k = i + 1; k < tags.size() && tags[k].start < h3End;
++k) {
if (tags[k].name!= "a" || tags[k].closing) continue;
std::string title = stripTags(innerHtml(html, tags, k), true);
if (!title.empty())
out.push_back(webCandidate(title, "", "网页搜索 · 百度",
cleanAttrText(attrOf(tags[k], "href"))));
break;
}
}
std::vector<std::string> abstracts;
for (std::size_t i = 0; i < tags.size(); ++i)
if (tags[i].name == "div" &&!tags[i].closing &&
hasClassTokenPrefix(tags[i], "c-abstract"))
abstracts.push_back(stripTags(innerHtml(html, tags, i), true));
for (std::size_t i = 0; i < out.size() && i < abstracts.size(); ++i)
if (!abstracts[i].empty()) out[i].snippet = abstracts[i];
return out;
}

// ---- DuckDuckGo（Electron wmParseDDGHtml 口径）----
std::vector<SearchCandidate> parseDdgHtml(const std::string& html,
std::size_t cap) {
auto tags = scanTags(html);
//.result 容器区间（摘要在同一容器内找）。
std::vector<std::pair<std::size_t, std::size_t>> containers;
for (std::size_t i = 0; i < tags.size(); ++i)
if (tags[i].name == "div" &&!tags[i].closing &&
hasClassToken(tags[i], "result"))
containers.push_back({tags[i].start, elementEnd(html, tags, i)});
std::vector<SearchCandidate> out;
for (std::size_t i = 0; i < tags.size() && out.size() < cap; ++i) {
if (tags[i].name!= "a" || tags[i].closing ||
!hasClassToken(tags[i], "result__a"))
continue;
std::string href = attrOf(tags[i], "href");
std::string real = href;
std::size_t uddg = href.find("uddg=");
if (uddg!= std::string::npos &&
(uddg == 0 || href[uddg - 1] == '?' || href[uddg - 1] == '&')) {
std::string value = href.substr(uddg + 5);
std::size_t amp = value.find('&');
if (amp!= std::string::npos) value = value.substr(0, amp);
auto decoded = percentDecode(value);
if (!decoded) continue; // Electron 此处会抛错，改为跳过该条
real = *decoded;
}
if (!isHttpUrl(real)) continue;
std::string snippet;
std::size_t segStart = tags[i].start, segEnd = html.size();
for (const auto& c: containers)
if (tags[i].start >= c.first && tags[i].start < c.second) {
segStart = c.first;
segEnd = c.second;
break;
}
for (std::size_t k = 0; k < tags.size(); ++k) {
if (tags[k].start < segStart || tags[k].start >= segEnd) continue;
if (!tags[k].closing && hasClassToken(tags[k], "result__snippet")) {
snippet = stripTags(innerHtml(html, tags, k), false);
break;
}
}
std::string title = stripTags(innerHtml(html, tags, i), false);
if (title.empty()) title = "搜索结果";
// Electron 来源为「网页搜索 · 主机名」（保留 www.）。
out.push_back(webCandidate(title, snippet,
"网页搜索 · " + hostOf(real, false), real));
}
return out;
}

// ---- Google（Electron wmParseGoogleHtml 口径）----
std::optional<std::string> googleRealUrl(const std::string& href) {
std::size_t q = href.find("q=");
if (q == std::string::npos ||
!(q == 0 || href[q - 1] == '?' || href[q - 1] == '&'))
return std::nullopt;
std::string value = href.substr(q + 2);
std::size_t amp = value.find('&');
if (amp!= std::string::npos) value = value.substr(0, amp);
auto decoded = percentDecode(value);
if (!decoded ||!isHttpUrl(*decoded)) return std::nullopt;
return decoded;
}
bool isGoogleInternalUrl(const std::string& url) {
return contains(url, "://www.google.com/search") ||
contains(url, "://google.com/search") ||
contains(url, "://www.google.com/url") ||
contains(url, "://google.com/url");
}
std::vector<SearchCandidate> parseGoogleHtml(const std::string& html,
std::size_t cap) {
auto tags = scanTags(html);
std::vector<SearchCandidate> out;
std::set<std::string> seenUrls;
auto pushOne = [&](const std::string& url, std::string title,
std::string snippet) {
if (url.empty() ||!isHttpUrl(url) || isGoogleInternalUrl(url)) return;
if (!seenUrls.insert(url).second) return;
if (out.size() >= cap) return;
title = trim(title);
if (title.empty()) title = "搜索结果";
out.push_back(webCandidate(title, trim(snippet), "网页搜索 · Google",
url));
};
// 主路径：div.g 结果块。
std::vector<std::size_t> blocks;
for (std::size_t i = 0; i < tags.size(); ++i)
if (tags[i].name == "div" &&!tags[i].closing &&
hasClassToken(tags[i], "g"))
blocks.push_back(i);
for (std::size_t b = 0; b < blocks.size() && out.size() < cap; ++b) {
std::size_t segEnd = b + 1 < blocks.size()? tags[blocks[b + 1]].start
: html.size();
for (std::size_t i = blocks[b] + 1;
i < tags.size() && tags[i].start < segEnd; ++i) {
if (tags[i].name!= "a" || tags[i].closing) continue;
std::string href = attrOf(tags[i], "href");
if (!startsWith(href, "/url?q=")) continue;
auto url = googleRealUrl(href);
if (!url) break;
std::string title;
std::size_t aEnd = elementEnd(html, tags, i);
for (std::size_t k = i + 1; k < tags.size() && tags[k].start < aEnd;
++k) {
if (tags[k].name == "h3" &&!tags[k].closing) {
title = stripTags(innerHtml(html, tags, k), false);
break;
}
}
if (title.empty()) title = stripTags(innerHtml(html, tags, i), false);
std::string snippet;
for (const char* cls: {"VwiC3b", "IsZvec"}) {
for (std::size_t k = blocks[b] + 1;
k < tags.size() && tags[k].start < segEnd; ++k) {
if (!tags[k].closing && hasClassToken(tags[k], cls)) {
snippet = stripTags(innerHtml(html, tags, k), false);
break;
}
}
if (!snippet.empty()) break;
}
pushOne(*url, title, snippet);
break; // 每块只取第一个 /url?q= 链接（Electron 口径）
}
}
if (!out.empty()) return out;
// 回落：#search（无则全页）内所有 /url?q=http 外链，无摘要。
std::size_t scopeStart = 0;
for (std::size_t i = 0; i < tags.size(); ++i)
if (!tags[i].closing && attrOf(tags[i], "id") == "search") {
scopeStart = tags[i].start;
break;
}
for (std::size_t i = 0; i < tags.size() && out.size() < cap; ++i) {
if (tags[i].start < scopeStart) continue;
if (tags[i].name!= "a" || tags[i].closing) continue;
std::string href = attrOf(tags[i], "href");
if (!startsWith(href, "/url?q=http")) continue;
auto url = googleRealUrl(href);
if (!url) continue;
std::string title;
std::size_t aEnd = elementEnd(html, tags, i);
for (std::size_t k = i + 1; k < tags.size() && tags[k].start < aEnd; ++k)
if (tags[k].name == "h3" &&!tags[k].closing) {
title = stripTags(innerHtml(html, tags, k), false);
break;
}
if (title.empty()) title = stripTags(innerHtml(html, tags, i), false);
pushOne(*url, title, "");
}
return out;
}

} // namespace

std::string searchBlockedKind(SearchEngineKind engine,
const std::string& html, int statusCode) {
// 中转 looksBlocked：429/403/503 一律算拦截。
if (statusCode == 429 || statusCode == 403 || statusCode == 503)
return "http";
std::string low = lowerAscii(html);
// Electron wmBlockedPageInfo 硬信号（顺序同原函数）。
if (contains(low, "consent.google.com") ||
contains(low, "consent.youtube.com"))
return "consent";
if (contains(low, "enablejs")) return "enablejs";
if (contains(low, "captcha") &&
(contains(low, "verify") || contains(low, "challenge") ||
contains(low, "not a robot")))
return "captcha";
if (contains(low, "sorry") && contains(low, "unusual traffic"))
return "captcha";
if (contains(low, "attention required")) return "attention";
if (contains(low, "accounts.google.com/signin")) return "login";
// 各引擎专有信号（Electron wmIsGoogleBlockedHtml / 中转 looksBlocked）。
switch (engine) {
case SearchEngineKind::Google:
// Google 裸 captcha 即拦截（Electron 专门判定）；sorry/index 同中转。
if (contains(low, "captcha") || contains(low, "sorry/index"))
return "captcha";
break;
case SearchEngineKind::Bing:
if (contains(low, "challenge.aspx")) return "captcha";
break;
case SearchEngineKind::Baidu:
if (contains(html, "百度安全验证") || contains(html, "安全验证码") ||
contains(low, "seccaptcha") || contains(low, "ds_svcp") ||
contains(low, "bioc-static")) return "captcha";
break;
case SearchEngineKind::DuckDuckGo:
if (contains(low, "anomaly")) return "captcha";
break;
}
return "";
}

SearchParseResult parseSearchHtml(SearchEngineKind engine,
const std::string& html, int statusCode,
std::size_t maxResults) {
SearchParseResult result;
std::string blocked = searchBlockedKind(engine, html, statusCode);
if (!blocked.empty()) {
result.verdict = SearchPageVerdict::Blocked;
result.blockedKind = blocked;
return result;
}
if (statusCode!= 0 && (statusCode < 200 || statusCode >= 300)) {
result.verdict = SearchPageVerdict::HttpError;
return result;
}
std::size_t cap = maxResults;
if (cap == 0) {
// Electron 封顶：直连解析（DDG/Google）5 条，中转解析
// （Bing/百度）10 条；中转口径四引擎 10 条由调用方显式传。
cap = (engine == SearchEngineKind::Bing ||
engine == SearchEngineKind::Baidu)
? 10
: 5;
}
switch (engine) {
case SearchEngineKind::Bing:
result.candidates = parseBingHtml(html, cap);
break;
case SearchEngineKind::Baidu:
result.candidates = parseBaiduHtml(html, cap);
break;
case SearchEngineKind::DuckDuckGo:
result.candidates = parseDdgHtml(html, cap);
break;
case SearchEngineKind::Google:
result.candidates = parseGoogleHtml(html, cap);
break;
}
result.verdict = result.candidates.empty()? SearchPageVerdict::Empty
: SearchPageVerdict::Results;
return result;
}

namespace {

// 繁转简统一调 library_ops::toSimplified（短语+OpenCC 全流水线，
// ARCHITECTURE.md §8-C2）：删内嵌旧 WM_ST_PAIRS 表与匿名 toSimplified，
// 与歌库搜索/转简按钮同口径。祢守卫在 library_ops 内（用户 2026-12-16
// 决定祢不转禰），此处自动一致。
// Electron wmMaybeToSimplified：转简后差异 >=2 字才整体转简。
std::string maybeToSimplified(const std::string& s) {
std::string conv = toSimplified(s);
if (conv == s) return s;
auto a = decodeUtf8(s), b = decodeUtf8(conv);
std::size_t diff = 0;
for (std::size_t i = 0; i < a.size() && i < b.size(); ++i)
if (a[i]!= b[i]) ++diff;
return diff >= 2? conv: s;
}

// Electron wmConsensusFullwidth：全角 ASCII 转半角、全角空格转空格。
std::vector<char32_t> fullwidthToHalf(const std::vector<char32_t>& cps) {
std::vector<char32_t> out;
out.reserve(cps.size());
for (char32_t cp: cps) {
if (cp >= 0xFF01 && cp <= 0xFF5E) out.push_back(cp - 0xFEE0);
else if (cp == 0x3000) out.push_back(U' ');
else out.push_back(cp);
}
return out;
}

} // namespace

std::string searchConsensusLineKey(const std::string& line) {
// Electron PUNCT_RE（L3921）字符集。
static const std::set<char32_t> kPunct = {
0xFF0C, 0x3002, 0x3001, 0xFF1B, 0xFF1A, 0xFF1F, 0xFF01, 0x00B7,
0x30FB, 0x2026, 0x2014, 0x2013, 0x300C, 0x300D, 0x300E, 0x300F,
0xFF08, 0xFF09, 0x3010, 0x3011, 0x300A, 0x300B, 0x3008, 0x3009,
0x201C, 0x201D, 0x2018, 0x2019,
U'"', U'\'', U'.', U',', U';', U':', U'!', U'?', U'(', U')', U'[',
U']', U'{', U'}', U'<', U'>', U'/', U'\\', U'|', U'@', U'#', U'$',
U'%', U'^', U'&', U'*', U'+', U'=', U'~', U'`', U'_', U'-',
};
auto cps = decodeUtf8(toSimplified(encodeUtf8(fullwidthToHalf(decodeUtf8(line)))));
std::vector<char32_t> out;
for (char32_t cp: cps) {
if (kPunct.count(cp)) continue;
if (cp == U' ' || cp == U'\t' || cp == U'\n' || cp == U'\r' ||
cp == 0x00A0)
continue; // wmNorm 去全部空白
if (cp >= U'A' && cp <= U'Z') cp += U'a' - U'A';
out.push_back(cp);
}
return encodeUtf8(out);
}

namespace {

std::string normalizedKey(const std::string& s) {
return searchConsensusLineKey(s);
}
// 候选去重用文本（SearchClient 合并候选时用）：正文优先，空则摘要。
std::string candidateText(const SearchCandidate& c) {
return isBlank(c.text)? c.snippet: c.text;
}

double levRatio(const std::vector<char32_t>& a,
const std::vector<char32_t>& b) {
if (a.empty() && b.empty()) return 1.0;
if (a.empty() || b.empty()) return 0.0;
std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
for (std::size_t j = 0; j <= b.size(); ++j) prev[j] = static_cast<int>(j);
for (std::size_t i = 1; i <= a.size(); ++i) {
cur[0] = static_cast<int>(i);
for (std::size_t j = 1; j <= b.size(); ++j)
cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1,
prev[j - 1] + (a[i - 1] == b[j - 1]? 0: 1)});
std::swap(prev, cur);
}
return 1.0 - static_cast<double>(prev[b.size()]) /
static_cast<double>(std::max(a.size(), b.size()));
}

} // namespace

double searchTextSimilarity(const std::string& a, const std::string& b) {
// Electron wmLineSim（归一化用共识行键口径，见头文件说明）。
auto na = decodeUtf8(searchConsensusLineKey(a));
auto nb = decodeUtf8(searchConsensusLineKey(b));
if (na.empty() || nb.empty()) return 0.0;
if (na == nb) return 1.0;
auto containsCps = [](const std::vector<char32_t>& hay,
const std::vector<char32_t>& needle) {
return std::search(hay.begin(), hay.end(), needle.begin(),
needle.end())!= hay.end();
};
if (na.size() >= 4 && containsCps(nb, na)) return 0.92;
if (nb.size() >= 4 && containsCps(na, nb)) return 0.92;
auto grams = [](const std::vector<char32_t>& v) {
std::set<std::pair<char32_t, char32_t>> g;
for (std::size_t i = 0; i + 1 < v.size(); ++i) g.insert({v[i], v[i + 1]});
return g;
};
auto ga = grams(na), gb = grams(nb);
std::size_t inter = 0;
for (const auto& g: ga)
if (gb.count(g)) ++inter;
double dice = (ga.size() + gb.size())
? 2.0 * static_cast<double>(inter) /
static_cast<double>(ga.size() + gb.size())
: 0.0;
return (dice + levRatio(na, nb)) / 2.0;
}

namespace {

// ---- 候选正文清理（Electron §1.14：杂项行过滤 + 段落名识别）----
bool isJunkLine(const std::string& line, const std::string& host) {
std::string t = trim(line);
if (t.empty()) return true;
if (isLabelLine(t)) return false;
std::string low = lowerAscii(t);
static const char* kStrong[] = {
"扫一扫", "立即安装", "安卓版", "苹果版", "android", "客户端",
"帮助中心", "意见反馈", "意见或建议", "copyright", "©",
"all rights reserved", "版权所有", "版权声明", "添砖加瓦",
"在线试听", "免费试听", "点击下载", "app下载", "下载app",
"扫码下载", "安装app", "icp备", "公网安备", "备案号",
};
for (const char* w: kStrong)
if (contains(low, w)) return true;
// \bios\b 近似：独立词 ios。
for (std::size_t pos = low.find("ios"); pos!= std::string::npos;
pos = low.find("ios", pos + 1)) {
bool leftOk = pos == 0 ||
!std::isalnum(static_cast<unsigned char>(low[pos - 1]));
bool rightOk = pos + 3 >= low.size() ||
!std::isalnum(static_cast<unsigned char>(low[pos + 3]));
if (leftOk && rightOk) return true;
}
static const std::set<std::string> kWeakExact = {
"首页", "主页", "导航", "登录", "注册", "登陆", "搜索", "菜单",
"上一页", "下一页", "返回", "更多", "查看全部", "展开全部",
"关于我们", "联系我们", "网站地图", "用户协议", "隐私政策",
"免责声明", "友情链接", "站点地图", "下载", "试听", "播放",
"收藏", "分享", "评论", "点赞", "关注", "订阅",
};
if (kWeakExact.count(t)) return true;
static const char* kWeakPrefix[] = {
"词", "曲", "编曲", "演唱", "歌手", "专辑", "发行", "出品",
"制作", "监制", "录音", "混音", "母带", "OP", "SP", "ISRC",
};
for (const char* w: kWeakPrefix) {
std::string prefix = w;
if (startsWith(t, prefix) && t.size() > prefix.size() &&
(t.compare(prefix.size(), 1, ":") == 0 ||
t.compare(prefix.size(), 3, "：") == 0))
return true;
}
if (!host.empty() && contains(low, host)) return true;
// 含域名的短行（汉字 <=10）多半是页脚/推广。
if (charCount(t) <= 60 && cjkCount(t) <= 10) {
static const char* kTlds[] = {".com", ".cn", ".net", ".org", ".cc",
".ai", ".io", ".tw", ".hk", ".me",
".app"};
for (const char* tld: kTlds)
if (contains(low, tld)) return true;
}
// 纯分隔/装饰行。
bool allDecor = true;
for (char32_t cp: decodeUtf8(t)) {
if (!(cp == U'-' || cp == U'=' || cp == U'_' || cp == U'~' ||
cp == U'*' || cp == U'#' || cp == U'|' || cp == U'/' ||
cp == U'\\' || cp == U' ' || cp == U'\t' || cp == 0x00B7 ||
cp == 0x2026)) {
allDecor = false;
break;
}
}
return allDecor;
}

std::vector<std::string> splitLines(const std::string& text) {
std::vector<std::string> lines;
std::string cur;
for (char ch: text) {
if (ch == '\n') {
lines.push_back(cur);
cur.clear();
} else if (ch!= '\r') {
cur += ch;
}
}
lines.push_back(cur);
return lines;
}

// Electron wmFilterCandidateText：强制去括号拼音，逐行滤杂项，空行保留。
std::string filterCandidateText(const std::string& text,
const std::string& url) {
std::string host = hostOf(url);
std::string stripped =
stripBracketPinyinText(text, CleanOptions{}, true);
std::string out;
bool first = true;
for (const auto& line: splitLines(stripped)) {
std::string t = trim(line);
if (!t.empty() && isJunkLine(t, host)) continue;
if (!first) out += '\n';
first = false;
out += line;
}
return out;
}

// Electron wmResultDisplayText：解实体→滤杂项→繁转简→折空行→去首尾空行。
std::string candidateDisplayText(const SearchCandidate& cand) {
std::string t = maybeToSimplified(
filterCandidateText(decodeSearchHtmlEntities(cand.text), cand.url));
std::string out;
int blankRun = 0;
for (const auto& line: splitLines(t)) {
if (trim(line).empty()) {
if (++blankRun > 1) continue;
if (out.empty()) continue;
out += '\n';
} else {
blankRun = 0;
if (!out.empty() && out.back()!= '\n') out += '\n';
out += line;
}
}
while (!out.empty() && out.back() == '\n') out.pop_back();
return out;
}

bool isBracketLabelLine(const std::string& t) {
// [X] / / (X) / （X）整行，X 为 1..24 字（Electron wmParseCandidateText）。
auto cps = decodeUtf8(t);
if (cps.size() < 3) return false;
char32_t open = cps.front(), close = cps.back();
std::size_t bodyEnd = cps.size() - 1;
if ((close == U':' || close == 0xFF1A) && cps.size() >= 4) {
close = cps[cps.size() - 2];
bodyEnd = cps.size() - 2;
}
bool pair = (open == U'[' && close == U']') ||
(open == 0x3010 && close == 0x3011) ||
(open == U'(' && close == U')') ||
(open == 0xFF08 && close == 0xFF09);
if (!pair) return false;
std::size_t bodyLen = bodyEnd - 1;
return bodyLen >= 1 && bodyLen <= 24;
}
bool isEnglishLabelLine(const std::string& t) {
// ^(verse|chorus|bridge|intro|outro|refrain|pre[-\s]?chorus)\s*[0-9]*\s*[:：]$
std::string low = lowerAscii(t);
static const char* kWords[] = {"pre-chorus", "pre chorus", "prechorus",
"verse", "chorus", "bridge", "intro",
"outro", "refrain"};
for (const char* w: kWords) {
if (!startsWith(low, w)) continue;
std::string rest = low.substr(std::string(w).size());
std::size_t i = 0;
while (i < rest.size() && (rest[i] == ' ' || rest[i] == '\t')) ++i;
while (i < rest.size() && std::isdigit(static_cast<unsigned char>(rest[i])))
++i;
while (i < rest.size() && (rest[i] == ' ' || rest[i] == '\t')) ++i;
if (rest.compare(i, std::string::npos, ":") == 0 ||
rest.compare(i, std::string::npos, "：") == 0)
return true;
}
return false;
}

// Electron wmParseCandidateText 的 flat 行：段落名行不计、空行丢弃。
std::vector<std::string> candidateFlatLines(const SearchCandidate& cand) {
std::string cleaned = maybeToSimplified(
filterCandidateText(decodeSearchHtmlEntities(cand.text), cand.url));
std::vector<std::string> flat;
for (const auto& raw: splitLines(cleaned)) {
std::string t = trim(raw);
if (t.empty()) continue;
if (isBracketLabelLine(t) || isLabelLine(t) || isEnglishLabelLine(t))
continue;
flat.push_back(t);
}
return flat;
}

// Electron guessSrc + wmConsensusLangOfLines（逐行投票）。
std::string guessLineLang(const std::string& line) {
for (char32_t cp: decodeUtf8(line)) {
if (cp >= 0xAC00 && cp <= 0xD7A3) return "ko";
if (cp >= 0x3040 && cp <= 0x30FF) return "ja";
if (cp >= 0x3400 && cp <= 0x9FFF) return "zh-CN";
if (cp >= 0x0400 && cp <= 0x04FF) return "ru";
if (cp >= 0x0600 && cp <= 0x06FF) return "ar";
if (cp >= 0x0590 && cp <= 0x05FF) return "he";
if (cp >= 0x0E00 && cp <= 0x0E7F) return "th";
}
return "en";
}
std::string langOfLines(const std::vector<std::string>& lines) {
std::map<std::string, int> counts;
std::string best = "en";
int bestN = 0;
for (const auto& line: lines) {
std::string g = guessLineLang(line);
if (++counts[g] > bestN) {
bestN = counts[g];
best = g;
}
}
return best;
}

// Electron wmConsensusDisplayName：域名优先，否则来源名（去线路后缀）。
std::string domainOf(const SearchCandidate& cand) {
std::string host = hostOf(cand.url);
if (!host.empty()) return host;
std::string s = cand.source;
for (const char* suffix: {" · 中转", "（中转）", "（备用线路）"}) {
std::size_t pos = s.find(suffix);
while (pos!= std::string::npos) {
s.erase(pos, std::string(suffix).size());
pos = s.find(suffix);
}
}
s = trim(s);
return s.empty()? "来源": s;
}
// Electron wmConsensusSourceRank：LRCLIB 0、Musixmatch 1、网页 2、中央库 3。
int sourceRank(const SearchCandidate& cand) {
if (contains(cand.source, "中央")) return 3;
if (contains(cand.source, "LRCLIB")) return 0;
if (contains(cand.source, "Musixmatch")) return 1;
return 2;
}

// 行键多重集 Jaccard / 包含率（Electron wmConsensusJaccard/Contain）。
double keyJaccard(const std::vector<std::string>& a,
const std::vector<std::string>& b) {
std::map<std::string, int> ca, cb;
for (const auto& k: a) ca[k]++;
for (const auto& k: b) cb[k]++;
long num = 0, den = 0;
for (const auto& [k, n]: ca) {
auto it = cb.find(k);
if (it!= cb.end()) num += std::min(n, it->second);
den += n;
}
for (const auto& [k, n]: cb) den += n;
if (den - num <= 0) return 0.0;
return static_cast<double>(num) / static_cast<double>(den - num);
}
double keyContain(const std::vector<std::string>& shorter,
const std::vector<std::string>& longer) {
std::map<std::string, int> cs, cl;
for (const auto& k: shorter) cs[k]++;
for (const auto& k: longer) cl[k]++;
long num = 0, den = 0;
for (const auto& [k, n]: cs) {
auto it = cl.find(k);
if (it!= cl.end()) num += std::min(n, it->second);
den += n;
}
return den? static_cast<double>(num) / static_cast<double>(den): 0.0;
}
// Electron wmOverallSim：a 每行在 b 中的最佳行相似度取平均。
double overallSim(const std::vector<std::string>& a,
const std::vector<std::string>& b) {
if (a.empty() || b.empty()) return 0.0;
double total = 0.0;
for (const auto& line: a) {
double best = 0.0;
for (const auto& other: b)
best = std::max(best, searchTextSimilarity(line, other));
total += best;
}
return total / static_cast<double>(a.size());
}

struct PoolItem {
int index = -1; // 候选下标
std::vector<std::string> flat;
std::vector<std::string> keys; // 最多前 300 个非空行键
std::string lang;
std::string domain;
int rank = 2;
bool capped = false;
};

int pickRepresentative(const std::vector<PoolItem>& items,
const std::vector<int>& memberPoolIdx,
const std::vector<SearchCandidate>& candidates,
int maxLines) {
// Electron wmConsensusPickRep：片段靠后，行数多者胜，平局来源序小者胜。
// 审计 S10 增补污染惩罚：整页抓取的非歌词行（相关/推荐/评论/歌单/
// 专辑/歌手信息等）行数最多反易当选——有效行数 = 总行数 - 3*疑似
// 非歌词行，按有效行数比，干净文本优先于污染长文本。
auto effectiveLines = [](const PoolItem& it) {
  static const char* kSuspect[] = {
      "相关歌曲", "相关推荐", "热门推荐", "猜你喜欢", "网友评论",
      "全部评论", "歌单", "专辑：", "专辑:", "歌手：", "歌手:",
      "作词：", "作词:", "作曲：", "作曲:", "发行时间", "播放量",
      "收藏量", "分享到", "扫码", "客户端下载"};
  int suspect = 0;
  for (const auto& line : it.flat)
    for (const char* w : kSuspect)
      if (contains(line, w)) { ++suspect; break; }
  return static_cast<int>(it.flat.size()) - 3 * suspect;
};
int best = -1;
bool bestFrag = false;
int bestEff = 0;
for (int pi: memberPoolIdx) {
const PoolItem& it = items[pi];
bool frag = static_cast<double>(it.flat.size()) < maxLines * 0.6 ||
(contains(candidates[it.index].source, "Musixmatch") &&
static_cast<int>(it.flat.size()) < maxLines);
const int eff = effectiveLines(it);
if (best < 0) {
best = pi;
bestFrag = frag;
bestEff = eff;
continue;
}
if (bestFrag &&!frag) {
best = pi;
bestFrag = frag;
bestEff = eff;
continue;
}
if (bestFrag!= frag) continue;
if (eff > bestEff) {
best = pi;
bestFrag = frag;
bestEff = eff;
continue;
}
if (eff == bestEff &&
it.rank < items[best].rank) {
best = pi;
bestFrag = frag;
bestEff = eff;
}
}
return best;
}

} // namespace

SearchComparison compareSearchCandidates(
const std::vector<SearchCandidate>& candidates) {
SearchComparison result;
const std::size_t n = candidates.size();
result.totalCandidates = n;
result.scores.assign(n, 0.0);
result.similarity.assign(n, std::vector<double>(n, 0.0));
result.differences.assign(n, {});

// ---- 入池（Electron wmConsensusBuildPool）----
std::vector<PoolItem> items;
for (std::size_t i = 0; i < n; ++i) {
const auto& cand = candidates[i];
if (isBlank(cand.text)) {
result.excluded.push_back({static_cast<int>(i), "notext"});
++result.pendingCandidates;
continue;
}
++result.textCandidates;
PoolItem item;
item.index = static_cast<int>(i);
item.flat = candidateFlatLines(cand);
if (item.flat.size() < 4) {
result.excluded.push_back({static_cast<int>(i), "short"});
continue;
}
for (const auto& line: item.flat) {
if (item.keys.size() >= 300) break;
std::string key = searchConsensusLineKey(line);
if (!key.empty()) item.keys.push_back(key);
}
if (item.keys.size() < 4) {
result.excluded.push_back({static_cast<int>(i), "short"});
continue;
}
item.lang = langOfLines(item.flat);
item.domain = domainOf(cand);
item.rank = sourceRank(cand);
item.capped = item.flat.size() > 300;
items.push_back(std::move(item));
}
// 入池 >50：按 relScore 保留 30（Electron wmConsensusRun）。
if (items.size() > 50) {
std::vector<std::size_t> order(items.size());
for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
std::stable_sort(order.begin(), order.end(), [&](std::size_t a,
std::size_t b) {
return candidates[items[a].index].relScore >
candidates[items[b].index].relScore;
});
std::set<std::size_t> keep(order.begin(), order.begin() + 30);
std::vector<PoolItem> kept;
for (std::size_t i = 0; i < items.size(); ++i) {
if (keep.count(i))
kept.push_back(std::move(items[i]));
else
result.excluded.push_back({items[i].index, "cap"});
}
items = std::move(kept);
}
result.poolCandidates = items.size();
for (const auto& it : items)
  if (std::find(result.languages.begin(), result.languages.end(), it.lang) ==
      result.languages.end())
    result.languages.push_back(it.lang);
// 跨语言结构关联：行数比 + 重复行型（副歌重复位置）+ 共享拉丁词。
// 只关联不合并：译文与原文不是同一文本，不进同一共识组。
for (std::size_t i = 0; i < items.size(); ++i)
  for (std::size_t j = i + 1; j < items.size(); ++j) {
    if (items[i].lang == items[j].lang) continue;
    const double lo = std::min(items[i].flat.size(), items[j].flat.size());
    const double hi = std::max(items[i].flat.size(), items[j].flat.size());
    const double countRatio = hi ? lo / hi : 0.0;
    if (countRatio < 0.7) continue;
    auto pattern = [](const PoolItem& it, bool& hasRepeat) {
      std::map<std::string, int> ids;
      std::vector<int> seq;
      hasRepeat = false;
      for (const auto& k : it.keys) {
        auto [pos, inserted] =
            ids.emplace(k, static_cast<int>(ids.size()));
        if (!inserted) hasRepeat = true;
        seq.push_back(pos->second);
      }
      return seq;
    };
    bool repA = false, repB = false;
    const auto pa = pattern(items[i], repA), pb = pattern(items[j], repB);
    double patternScore = 0.5;
    if (repA || repB) {
      std::size_t same = 0;
      const std::size_t m = std::min(pa.size(), pb.size());
      // 重复型只比「是否与前面某行重复」布尔序列，语言无关。
      auto repSeq = [](const std::vector<int>& seq) {
        std::set<int> seen;
        std::vector<int> out;
        for (int v : seq) out.push_back(seen.insert(v).second ? 0 : 1);
        return out;
      };
      const auto ra = repSeq(pa), rb = repSeq(pb);
      for (std::size_t k = 0; k < m; ++k)
        if (ra[k] == rb[k]) ++same;
      patternScore = m ? static_cast<double>(same) / m : 0.0;
    }
    auto latinTokens = [](const PoolItem& it) {
      std::set<std::string> out;
      for (const auto& line : it.flat) {
        std::string cur;
        for (char ch : line + " ") {
          if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))
            cur += static_cast<char>(std::tolower((unsigned char)ch));
          else {
            if (cur.size() >= 3) out.insert(cur);
            cur.clear();
          }
        }
      }
      return out;
    };
    const auto ta = latinTokens(items[i]), tb = latinTokens(items[j]);
    double tokenScore = 0.0;
    if (!ta.empty() && !tb.empty()) {
      std::size_t inter = 0;
      for (const auto& t : ta) if (tb.count(t)) ++inter;
      tokenScore = static_cast<double>(inter) /
                   static_cast<double>(ta.size() + tb.size() - inter);
    }
    double score = 0.45 * countRatio + 0.40 * patternScore +
                   0.15 * tokenScore;
    if (!repA && !repB && tokenScore < 0.1) score = std::min(score, 0.60);
    if (score >= 0.65)
      result.crossLanguagePairs.push_back({items[i].index, items[j].index,
                                           items[i].lang, items[j].lang,
                                           score, "structural"});
  }
if (items.empty()) return result;

// 两两行键 Jaccard（scores/similarity 兼容字段）。
for (std::size_t i = 0; i < items.size(); ++i) {
result.similarity[items[i].index][items[i].index] = 1.0;
for (std::size_t j = 0; j < items.size(); ++j) {
if (i == j) continue;
double s = keyJaccard(items[i].keys, items[j].keys);
result.similarity[items[i].index][items[j].index] = s;
result.scores[items[i].index] =
std::max(result.scores[items[i].index], s);
}
}

// ---- 聚类（Electron wmConsensusCluster：并查集，逐个与先前比对）----
const std::size_t m = items.size();
std::vector<int> parent(m), compSize(m, 1), groupNo(m, 0);
std::vector<std::string> compKind(m, "same");
for (std::size_t i = 0; i < m; ++i) parent[i] = static_cast<int>(i);
std::function<int(int)> find = [&](int x) {
int root = x;
while (parent[root]!= root) root = parent[root];
while (parent[x]!= x) {
int next = parent[x];
parent[x] = root;
x = next;
}
return root;
};
int nextGroup = 1;
for (std::size_t i = 0; i < m; ++i) {
for (std::size_t j = 0; j < i; ++j) {
if (items[j].lang!= items[i].lang) continue;
std::string edge;
double jac = keyJaccard(items[i].keys, items[j].keys);
if (jac >= 0.9) {
edge = "same";
} else if (jac >= 0.6) {
edge = "sim";
} else if (jac >= 0.3) {
double sym = (overallSim(items[i].keys, items[j].keys) +
overallSim(items[j].keys, items[i].keys)) /
2.0;
if (sym >= 0.75) edge = "sim";
}
if (edge.empty()) {
const auto& shorter =
items[i].keys.size() <= items[j].keys.size()? items[i].keys
: items[j].keys;
const auto& longer =
items[i].keys.size() <= items[j].keys.size()? items[j].keys
: items[i].keys;
if (shorter.size() >= 4 && keyContain(shorter, longer) >= 0.9)
edge = "sim"; // Electron 的 "sub" 边在组 kind 上同样记 sim
}
if (edge.empty()) continue;
int ra = find(static_cast<int>(i));
int rb = find(static_cast<int>(j));
if (ra == rb) {
if (edge!= "same") compKind[ra] = "sim";
continue;
}
if (compSize[ra] < compSize[rb]) std::swap(ra, rb);
parent[rb] = ra;
compSize[ra] += compSize[rb];
compKind[ra] = (compKind[ra] == "same" && compKind[rb] == "same" &&
edge == "same")
? "same"
: "sim";
if (groupNo[ra] && groupNo[rb])
groupNo[ra] = std::min(groupNo[ra], groupNo[rb]);
else if (groupNo[rb])
groupNo[ra] = groupNo[rb];
if (compSize[ra] >= 2 &&!groupNo[ra]) groupNo[ra] = nextGroup++;
}
}

// ---- 成组（>=2 独立来源）与选组（Electron wmConsensusPick）----
struct Cluster {
std::vector<int> memberPoolIdx;
SearchConsensusGroup group;
};
std::map<int, Cluster> byRoot;
std::vector<int> rootOrder;
for (std::size_t i = 0; i < m; ++i) {
int root = find(static_cast<int>(i));
if (!byRoot.count(root)) {
byRoot[root].group.no = groupNo[root];
byRoot[root].group.kind = compKind[root];
rootOrder.push_back(root);
}
byRoot[root].memberPoolIdx.push_back(static_cast<int>(i));
}
std::vector<Cluster> clusters;
for (int root: rootOrder) {
Cluster cluster = std::move(byRoot[root]);
for (int pi: cluster.memberPoolIdx) {
const PoolItem& it = items[pi];
cluster.group.memberIndices.push_back(it.index);
if (std::find(cluster.group.domains.begin(),
cluster.group.domains.end(),
it.domain) == cluster.group.domains.end())
cluster.group.domains.push_back(it.domain);
cluster.group.maxLines =
std::max(cluster.group.maxLines, static_cast<int>(it.flat.size()));
cluster.group.totalKeys += static_cast<int>(it.keys.size());
}
int repPool = pickRepresentative(items, cluster.memberPoolIdx, candidates,
cluster.group.maxLines);
cluster.group.representativeIndex = items[repPool].index;
clusters.push_back(std::move(cluster));
}
std::vector<const Cluster*> groupClusters;
for (const auto& cluster: clusters)
if (cluster.group.domains.size() >= 2) groupClusters.push_back(&cluster);
std::stable_sort(groupClusters.begin(), groupClusters.end(),
[](const Cluster* a, const Cluster* b) {
if (a->group.domains.size()!= b->group.domains.size())
return a->group.domains.size() >
b->group.domains.size();
if (a->group.totalKeys!= b->group.totalKeys)
return a->group.totalKeys > b->group.totalKeys;
return (a->group.no? a->group.no: 9999) <
(b->group.no? b->group.no: 9999);
});
for (const Cluster* cluster: groupClusters)
result.groups.push_back(cluster->group);

const Cluster* mainCluster = nullptr;
if (!groupClusters.empty()) {
mainCluster = groupClusters[0];
result.recommendedGroup = 0;
result.independentSources =
static_cast<int>(mainCluster->group.domains.size());
if (groupClusters.size() > 1 &&
static_cast<int>(groupClusters[1]->group.domains.size()) >=
result.independentSources - 1)
result.secondGroup = 1;
result.confidence =
static_cast<double>(result.independentSources) /
static_cast<double>(items.size());
} else if (items.size() == 1) {
// 仅此一源：仍给出该文本供复制，但标注未交叉验证、confidence=0。
mainCluster = &clusters[0];
result.singleSource = true;
result.independentSources = 1;
result.confidence = 0.0;
} else {
return result; // 多来源未形成共识：不硬推（Electron csRecNoConsensus）
}

const int repIndex = mainCluster->group.representativeIndex;
result.recommendedIndex = repIndex;
result.recommendedText = candidateDisplayText(candidates[repIndex]);

// 逐行高亮标记：该行在主组内 >=2 个独立来源出现记一致，
// 仅代表来源有此行记待核对（界面高亮）；段落名行不标。
std::map<std::string, std::set<std::string>> keyDomains;
for (int pi: mainCluster->memberPoolIdx) {
std::set<std::string> seen;
for (const auto& key: items[pi].keys)
if (seen.insert(key).second) keyDomains[key].insert(items[pi].domain);
}
std::size_t lineIndex = 0;
for (const auto& raw: splitLines(result.recommendedText)) {
std::string t = trim(raw);
if (t.empty()) continue;
bool label = isBracketLabelLine(t) || isLabelLine(t) ||
isEnglishLabelLine(t);
bool consensus = label || (!result.singleSource &&
keyDomains[searchConsensusLineKey(t)].size() >=
2);
result.lineMarks.push_back({lineIndex++, t, consensus});
}

// 每入池候选相对代表文本的行级差异（按行键比，繁简/标点差异不计）。
const PoolItem* repItem = nullptr;
for (const auto& it: items)
if (it.index == repIndex) repItem = &it;
std::set<std::string> repKeys(repItem->keys.begin(), repItem->keys.end());
for (const auto& it: items) {
if (it.index == repIndex) continue;
std::set<std::string> itsKeys(it.keys.begin(), it.keys.end());
for (const auto& line: it.flat)
if (!repKeys.count(searchConsensusLineKey(line)))
result.differences[it.index].push_back(
{SearchDiffKind::OnlyInCandidate, line});
for (const auto& line: repItem->flat)
if (!itsKeys.count(searchConsensusLineKey(line)))
result.differences[it.index].push_back(
{SearchDiffKind::MissingFromCandidate, line});
}
return result;
}

bool shouldShowSearchRestrictedHint(std::size_t candidateCount,
bool anyEngineRestricted) {
return candidateCount < 3 && anyEngineRestricted;
}

void SearchConsensusSession::reset() {
  candidates_.clear();
  comparison_ = SearchComparison{};
  lastRecommended_ = -2;
  lastRecommendedText_.clear();
}
SearchConsensusDelta SearchConsensusSession::addCandidates(
    const std::vector<SearchCandidate>& batch) {
  SearchConsensusDelta delta;
  for (const auto& c : batch) {
    bool dup = false;
    for (const auto& e : candidates_) {
      const bool sameText = !c.text.empty() && e.text == c.text;
      if (sameText && (e.source == c.source ||
                       (!c.url.empty() && e.url == c.url)))
        dup = true;
      if (c.text.empty() && !c.url.empty() && e.url == c.url &&
          e.title == c.title)
        dup = true;
    }
    if (dup) { ++delta.duplicates; continue; }
    candidates_.push_back(c);
    ++delta.added;
  }
  comparison_ = compareSearchCandidates(candidates_);
  delta.comparison = comparison_;
  delta.recommendationChanged =
      comparison_.recommendedIndex != lastRecommended_ ||
      comparison_.recommendedText != lastRecommendedText_;
  lastRecommended_ = comparison_.recommendedIndex;
  lastRecommendedText_ = comparison_.recommendedText;
  return delta;
}
SearchConsensusDelta SearchConsensusSession::replaceText(
    std::size_t index, const std::string& text) {
  SearchConsensusDelta delta;
  if (index < candidates_.size() && candidates_[index].text != text) {
    candidates_[index].text = text;
    candidates_[index].needsFetch = text.empty();
    ++delta.updated;
  }
  comparison_ = compareSearchCandidates(candidates_);
  delta.comparison = comparison_;
  delta.recommendationChanged =
      comparison_.recommendedIndex != lastRecommended_ ||
      comparison_.recommendedText != lastRecommendedText_;
  lastRecommended_ = comparison_.recommendedIndex;
  lastRecommendedText_ = comparison_.recommendedText;
  return delta;
}

// ---- 相关性过滤与查询变体（1.1.1）----
namespace {
// 归一化比对串：繁转简、祢/禰等价为你、全角转半角、英文小写、
// 去标点空白符号，只留字母数字与 CJK/假名/谚文。
std::vector<char32_t> relevanceNormCps(const std::string& s) {
  std::vector<char32_t> out;
  for (char32_t cp : decodeUtf8(toSimplified(s))) {
    if (cp == U'祢' || cp == U'禰') cp = U'你';
    if (cp >= 0xFF01 && cp <= 0xFF5E) cp -= 0xFEE0;
    if (cp >= U'A' && cp <= U'Z') cp += U'a' - U'A';
    const bool keep = (cp >= U'a' && cp <= U'z') ||
                      (cp >= U'0' && cp <= U'9') || cp >= 0x2E80;
    if (keep) out.push_back(cp);
  }
  return out;
}
std::string relevanceNorm(const std::string& s) {
  return encodeUtf8(relevanceNormCps(s));
}
// 歌名核心集：全名；首字为代词（你/我/他/她）时去首字；
// 「你使/祢使/你让…」代词+动词前缀再去一字（如一切都更新）。
// 核心至少 2 字，单字歌名不靠核心匹配（防单字词典页混入）。
std::vector<std::string> titleCores(const std::string& title) {
  const auto cps = relevanceNormCps(title);
  std::vector<std::string> cores;
  auto addSuffix = [&](std::size_t drop) {
    if (cps.size() <= drop || cps.size() - drop < 2) return;
    std::string core = encodeUtf8(
        std::vector<char32_t>(cps.begin() + drop, cps.end()));
    if (std::find(cores.begin(), cores.end(), core) == cores.end())
      cores.push_back(core);
  };
  addSuffix(0);
  if (!cps.empty() &&
      (cps[0] == U'你' || cps[0] == U'我' || cps[0] == U'他' ||
       cps[0] == U'她')) {
    addSuffix(1);
    if (cps.size() >= 6 &&
        (cps[1] == U'使' || cps[1] == U'让' || cps[1] == U'叫' ||
         cps[1] == U'令' || cps[1] == U'是'))
      addSuffix(2);
  }
  return cores;
}
std::string urlPathOf(const std::string& url) {
  const std::size_t scheme = url.find("://");
  if (scheme == std::string::npos) return "";
  const std::size_t slash = url.find('/', scheme + 3);
  if (slash == std::string::npos) return "/";
  std::size_t end = url.find_first_of("?#", slash);
  return url.substr(slash, end == std::string::npos
                               ? std::string::npos
                               : end - slash);
}
bool hostIsOrSub(const std::string& host, const std::string& domain) {
  return host == domain ||
         (host.size() > domain.size() &&
          host.compare(host.size() - domain.size(), domain.size(),
                       domain) == 0 &&
          host[host.size() - domain.size() - 1] == '.');
}
// 搜索引擎首页/搜索页、词典、百科、单字页：与歌词无关，直接丢。
// 注意百度结果链接 www.baidu.com/link?url= 是跳转到真实页，保留；
// 只丢百度首页与 /s 搜索页本身。
bool isJunkCandidate(const SearchCandidate& c,
                     const std::string& normTitle) {
  const std::string host = hostOf(c.url);
  const std::string path = urlPathOf(c.url);
  if (!host.empty()) {
    static const char* kJunkHosts[] = {
        "wikipedia.org", "wiktionary.org", "zdic.net", "dict.cn",
        "iciba.com", "youdao.com", "hanyu.baidu.com",
        "baike.baidu.com", "zhidao.baidu.com", "dict.baidu.com",
        "fanyi.baidu.com", "translate.google.com",
        "dictionary.cambridge.org", "merriam-webster.com",
        // 审计 S1：问答/贴吧类标题含歌名但无歌词正文，恒垃圾
        "zhihu.com", "tieba.baidu.com", "douban.com",
    };
    for (const char* d : kJunkHosts)
      if (hostIsOrSub(host, d)) return true;
    const bool searchHost = hostIsOrSub(host, "baidu.com") ||
                            hostIsOrSub(host, "bing.com") ||
                            hostIsOrSub(host, "google.com") ||
                            hostIsOrSub(host, "duckduckgo.com") ||
                            hostIsOrSub(host, "sogou.com") ||
                            hostIsOrSub(host, "so.com");
    if (searchHost &&
        (path == "/" || path.empty() || path == "/s" ||
         path.rfind("/search", 0) == 0 || path.rfind("/html", 0) == 0))
      return true;
  }
  static const char* kJunkTitle[] = {
      "百度一下", "百度首页", "汉典", "新华字典", "维基百科",
      "百度百科", "百科全书", "在线字典", "在线词典", "汉语词典",
      "汉语字典", "成语词典", "单字解释",
  };
  // kJunkTitle 均为简体无标点，归一化后与原文一致（性能：不再
  // 每候选 relevanceNorm 走繁转简）。
  for (const char* t : kJunkTitle)
    if (contains(normTitle, t)) return true;
  // 字典/词典/百科类标题且不带歌词字样：单字/词条页，丢。
  const bool dictLike = contains(normTitle, "字典") ||
                        contains(normTitle, "词典") ||
                        contains(normTitle, "百科");
  if (dictLike && !contains(normTitle, "歌词") &&
      !contains(normTitle, "lyrics"))
    return true;
  return false;
}
bool isVideoHost(const std::string& url) {
  const std::string host = hostOf(url);
  return hostIsOrSub(host, "youtube.com") ||
         hostIsOrSub(host, "youtu.be") ||
         hostIsOrSub(host, "bilibili.com") ||
         hostIsOrSub(host, "vimeo.com");
}
}  // namespace

namespace {
// 相关性查询上下文：cores/artist 只算一次，批量过滤复用
// （此前每候选重算 titleCores+繁转简，200 候选约 15ms）。
struct RelevanceContext {
  std::vector<std::string> cores;
  std::string artist;
};
RelevanceContext makeRelevanceContext(const SearchQuery& query) {
  return {titleCores(query.title), relevanceNorm(query.artist)};
}
double relevanceWithContext(const RelevanceContext& ctx,
                            const SearchCandidate& candidate) {
  const std::string normTitle = relevanceNorm(candidate.title);
  const std::string normSnippet = relevanceNorm(candidate.snippet);
  if (isJunkCandidate(candidate, normTitle)) return 0.0;
  const std::string& artist = ctx.artist;
  const bool artistHit = artist.size() >= 2 &&
                         (contains(normTitle, artist) ||
                          contains(normSnippet, artist));
  const bool lyricWord = contains(normTitle, "歌词") ||
                         contains(normSnippet, "歌词") ||
                         contains(normTitle, "lyrics") ||
                         contains(normSnippet, "lyrics");
  double score = 0.0;
  bool titleHit = false;
  const auto& cores = ctx.cores;
  for (std::size_t i = 0; i < cores.size(); ++i) {
    if (contains(normTitle, cores[i])) {
      score = std::max(score, i == 0 ? 100.0 : 90.0);
      titleHit = true;
    } else if (contains(normSnippet, cores[i]))
      score = std::max(score, 60.0);
  }
  // 审计 S2：短歌名（核心<=2字）误放率高——须歌手或歌词字样佐证，
  // 否则压到门槛下（标题恰为短歌名+歌词页仍可由 lyricWord 放行）。
  if (titleHit && !artistHit && !lyricWord && !cores.empty() &&
      decodeUtf8(cores[0]).size() <= 2)
    score = std::min(score, 35.0);
  // 审计 S2：摘要命中但标题无关（相关推荐区带歌名）不单独放行——
  // 须同时有歌手或歌词字样佐证，否则压到门槛下。
  if (!titleHit && score > 0 && !artistHit && !lyricWord) score = 35.0;
  if (score > 0) {
    if (artistHit) score += 20.0;
    if (lyricWord) score += 15.0;
  } else if (artistHit && lyricWord) {
    score = 40.0;  // 歌手+歌词字样（歌名写法差异大时兜底）
  }
  // 审计 S2：合集/歌单/全部歌曲类列表页降权（抓回整页合集污染共识）；
  // app 层另有标题过滤，core 口径同步收紧，单首歌词页不受影响。
  if (score > 0) {
    static const char* kListTitle[] = {
        "歌词合集", "歌曲合集", "歌词大全", "全部歌曲", "所有歌曲",
        "歌曲列表", "歌单", "专辑列表", "歌手全部", "热门歌曲"};
    for (const char* w : kListTitle)
      if (contains(normTitle, w)) { score -= 70.0; break; }
  }
  if (score > 0 && isVideoHost(candidate.url)) score -= 30.0;
  if (score > 0 && !restrictedCandidateKind(candidate.url).empty())
    score -= 20.0;
  return score;
}
}  // namespace
double searchCandidateRelevance(const SearchQuery& query,
                                const SearchCandidate& candidate) {
  return relevanceWithContext(makeRelevanceContext(query), candidate);
}
bool isRelevantSearchCandidate(const SearchQuery& query,
                               const SearchCandidate& candidate) {
  if (!candidate.text.empty()) return true;  // 已有正文不走网页过滤
  return searchCandidateRelevance(query, candidate) >= 40.0;
}
std::vector<SearchCandidate> filterRelevantSearchCandidates(
    const SearchQuery& query,
    const std::vector<SearchCandidate>& candidates,
    int* filteredCount) {
  std::vector<SearchCandidate> out;
  int filtered = 0;
  const RelevanceContext ctx = makeRelevanceContext(query);
  for (auto c : candidates) {
    const double score = relevanceWithContext(ctx, c);
    if (c.text.empty() && score < 40.0) {
      ++filtered;
      continue;
    }
    c.relScore = std::max(c.relScore, score);
    out.push_back(std::move(c));
  }
  std::stable_sort(out.begin(), out.end(),
                   [](const SearchCandidate& a, const SearchCandidate& b) {
                     return a.relScore > b.relScore;
                   });
  if (filteredCount) *filteredCount = filtered;
  return out;
}
std::vector<SearchQuery> searchQueryVariants(const SearchQuery& query) {
  std::vector<SearchQuery> out;
  auto add = [&](SearchQuery v) {
    v.title = trim(v.title);
    v.artist = trim(v.artist);
    if (v.title.empty() && v.artist.empty()) return;
    if (v.queryString() == query.queryString()) return;
    for (const auto& e : out)
      if (e.queryString() == v.queryString()) return;
    out.push_back(std::move(v));
  };
  auto replaceAll = [](std::string s, const std::string& from,
                       const std::string& to) {
    std::size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
      s.replace(pos, from.size(), to);
      pos += to.size();
    }
    return s;
  };
  // 1) 你↔祢（敬拜歌两种写法都常见）
  if (contains(query.title, "你"))
    add({replaceAll(query.title, "你", "祢"), query.artist});
  if (contains(query.title, "祢"))
    add({replaceAll(query.title, "祢", "你"), query.artist});
  // 2) 简繁互转（港台站多繁体、大陆站多简体；祢繁简一致不转禰）。
  // 审计 S5：变体最多跑 3 轮，原查询为繁体时简体变体排最后永远
  // 轮不到——与原查询不同的一形优先，另一形靠后。
  const bool titleIsTrad = toSimplified(query.title) != query.title;
  if (titleIsTrad) {
    add({toSimplified(query.title), toSimplified(query.artist)});
    add({toTraditional(query.title), toTraditional(query.artist)});
  } else {
    add({toTraditional(query.title), toTraditional(query.artist)});
    add({toSimplified(query.title), toSimplified(query.artist)});
  }
  // 3) 去掉歌手只搜歌名（歌手写法/译名对不上时兜底，审计 S4）
  if (!trim(query.artist).empty() && !trim(query.title).empty())
    add({trim(query.title), ""});
  // 4) 引号精确核心（去代词+动词前缀，如「一切都更新」）
  const auto cores = titleCores(query.title);
  if (cores.size() > 1) add({"\"" + cores.back() + "\"", query.artist});
  // 5) 引号精确全名
  if (!trim(query.title).empty())
    add({"\"" + trim(query.title) + "\"", query.artist});
  // 6) 英文歌名 + lyrics（中文「歌词」后缀对英文站不友好，审计 S4；
  // app queryText 见 lyrics 后缀不再追加「歌词」）
  bool hasLatin = false, hasHan = false;
  for (char32_t cp : decodeUtf8(query.title)) {
    if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z'))
      hasLatin = true;
    if (isHan(cp)) hasHan = true;
  }
  if (hasLatin && !hasHan && !trim(query.title).empty())
    add({trim(query.title) + " lyrics", query.artist});
  return out;
}

std::string SearchQuery::queryString() const {
std::string t = trim(title), a = trim(artist);
if (t.empty()) return a;
if (a.empty()) return t;
return t + " " + a;
}

bool SearchClient::isExplicitRejection(
const SearchTransportResponse& response) {
return response.statusCode == 401 || response.statusCode == 403;
}

bool SearchClient::isFallbackEligible(
const SearchTransportResponse& response) {
if (isExplicitRejection(response)) return false;
return response.networkError || response.timeout ||
(response.statusCode >= 500 && response.statusCode <= 599);
}

SearchOutcome SearchClient::outcome() const {
  SearchOutcome out;
  out.state = state_;
  out.candidates = candidates_;
  out.engineResults = engineResults_;
  out.anyEngineRestricted =
      std::any_of(engineResults_.begin(), engineResults_.end(),
                  [](const SearchEngineResult& r) { return r.restricted; });
  out.restrictedHint = shouldShowSearchRestrictedHint(
      out.candidates.size(), out.anyEngineRestricted);
  out.comparison = comparison_;
  out.error = error_;
  out.variantRounds = variantRounds_;
  for (const auto& r : engineResults_)
    out.filteredCandidates += r.filteredCandidates;
  return out;
}

bool SearchClient::requestPause() {
  if (state_ == SearchState::Running) {
    pauseRequested_ = true;
    state_ = SearchState::PauseRequested;
    return true;
  }
  return state_ == SearchState::PauseRequested || state_ == SearchState::Paused;
}

bool SearchClient::requestStop() {
  if (state_ == SearchState::Running ||
      state_ == SearchState::PauseRequested) {
    stopRequested_ = true;
    pauseRequested_ = false;
    state_ = SearchState::StopRequested;
    return true;
  }
  if (state_ == SearchState::Paused) {
    // 已在阶段边界，停止立即在该边界生效。
    stopRequested_ = true;
    pauseRequested_ = false;
    state_ = SearchState::Stopped;
    return true;
  }
  return state_ == SearchState::StopRequested;
}

bool SearchClient::settleAtBoundary() {
  if (stopRequested_) {
    state_ = SearchState::Stopped;
    return true;
  }
  if (pauseRequested_) {
    state_ = SearchState::Paused;
    return true;
  }
  return false;
}

SearchEngineResult SearchClient::queryEngine(
    const SearchEngineConfig& engine, const SearchQuery& query) {
  SearchEngineResult result;
  result.engine = engine.name;

  auto attempt = [&](SearchRoute route, const std::string& url) {
    result.attemptedRoutes.push_back(route);
    SearchTransportRequest req;
    req.route = route;
    req.engine = engine.name;
    req.url = url;
    req.query = query;
    req.timeoutMs = config_.timeoutMs;
    return transport_(req);
  };
  auto accept = [&](SearchRoute route,
                    const SearchTransportResponse& resp) {
    result.ok = true;
    result.routeUsed = route;
    result.statusCode = resp.statusCode;
    result.restricted = resp.restricted || resp.statusCode == 429;
    result.error = resp.error;  // 200 验证码页 error 须保留（beta.8 P0）
    // 相关性过滤（1.1.1）：按原查询判（变体引号/简繁不影响判定），
    // 垃圾全过滤时不硬留；已有正文候选保留。
    int filtered = 0;
    result.candidates =
        filterRelevantSearchCandidates(query_, resp.candidates, &filtered);
    result.filteredCandidates = filtered;
    result.failureKind = result.restricted ? "restricted"
                         : result.candidates.empty() ? "empty" : "ok";
    for (auto& c : result.candidates)
      if (c.source.empty()) c.source = engine.name;
  };
  auto reject = [&](const SearchTransportResponse& resp) {
    result.ok = false;
    result.statusCode = resp.statusCode;
    result.restricted = resp.restricted || resp.statusCode == 429;
    result.failureKind = resp.statusCode == 499 ? "cancelled"
        : resp.timeout ? "timeout"
        : resp.networkError ? "network"
        : result.restricted ? "restricted"
        : isExplicitRejection(resp) ? "rejected" : "http";
    result.error = resp.error;
    if (result.error.empty()) {
      if (isExplicitRejection(resp))
        result.error = "提供方拒绝请求（状态码 " +
                       std::to_string(resp.statusCode) + "）";
      else if (resp.timeout)
        result.error = "请求超时";
      else if (resp.networkError)
        result.error = "网络不通";
      else
        result.error = "请求失败（状态码 " +
                       std::to_string(resp.statusCode) + "）";
    }
  };
  auto succeeded = [](const SearchTransportResponse& resp) {
    return !resp.networkError && !resp.timeout && resp.statusCode >= 200 &&
           resp.statusCode < 300;
  };

  const bool hasDirect = !isBlank(engine.directUrl);
  const bool hasFallback = !isBlank(engine.fallbackUrl);
  if (hasDirect) {
    auto resp = attempt(SearchRoute::Direct, engine.directUrl);
    if (succeeded(resp)) {
      accept(SearchRoute::Direct, resp);
      // 直连 200 但零相关（垃圾全过滤/空结果）且未受限：同查询
      // 改走备用线路一次（直连优先口径不变，备用只在直连无可用
      // 结果时兜底；401/403/受限不走此路，见下与 restricted 判定）。
      if (result.candidates.empty() && !result.restricted && hasFallback) {
        auto fb = attempt(SearchRoute::Fallback, engine.fallbackUrl);
        if (succeeded(fb)) {
          // 直接过滤判定：备用有相关候选才替换直连空结果。
          int filtered = 0;
          auto fbCandidates = filterRelevantSearchCandidates(
              query_, fb.candidates, &filtered);
          if (!fbCandidates.empty()) {
            result.routeUsed = SearchRoute::Fallback;
            result.statusCode = fb.statusCode;
            result.restricted = fb.restricted || fb.statusCode == 429;
            result.error = fb.error;
            result.failureKind = result.restricted ? "restricted" : "ok";
            result.filteredCandidates += filtered;
            result.candidates = std::move(fbCandidates);
            for (auto& c : result.candidates)
              if (c.source.empty()) c.source = engine.name;
          } else {
            result.filteredCandidates += filtered;
          }
        }
      }
      return result;
    }
    // 401/403 等明确拒绝、及其它不可回退失败：不走备用线路。
    if (!isFallbackEligible(resp) || !hasFallback) {
      reject(resp);
      return result;
    }
    auto fb = attempt(SearchRoute::Fallback, engine.fallbackUrl);
    if (succeeded(fb)) accept(SearchRoute::Fallback, fb);
    else reject(fb);
    return result;
  }
  // 无直连地址时才直接用备用线路（仍是显式配置，不默认启用）。
  auto resp = attempt(SearchRoute::Fallback, engine.fallbackUrl);
  if (succeeded(resp)) accept(SearchRoute::Fallback, resp);
  else reject(resp);
  return result;
}

void SearchClient::rebuildMergedCandidates() {
  candidates_.clear();
  std::set<std::string> seen;
  for (const auto& er : engineResults_) {
    for (const auto& c : er.candidates) {
      std::string key = !isBlank(c.url)
                            ? "u:" + trim(c.url)
                            : "t:" + normalizedKey(c.title) + "|" +
                                  normalizedKey(candidateText(c));
      if (seen.insert(key).second) candidates_.push_back(c);
    }
  }
  // 相关性高者在前（自动抓正文取前 N、界面列表同序）。
  std::stable_sort(candidates_.begin(), candidates_.end(),
                   [](const SearchCandidate& a, const SearchCandidate& b) {
                     return a.relScore > b.relScore;
                   });
}

bool SearchClient::advanceVariantStage() {
  if (variantRounds_ >= config_.maxVariantRounds) return false;
  if (nextVariant_ >= variants_.size()) return false;
  if (candidates_.size() >= config_.minRelevantCandidates) return false;
  // 只重试「零相关」引擎：首轮 ok、未受限、相关候选为 0（回垃圾
  // 被过滤或空结果）；受限/401/403/网络失败引擎不重试（换查询
  // 治不好受限与拒绝），已有相关结果的引擎不重复打。
  std::vector<std::size_t> eligible;
  for (std::size_t i = 0; i < activeEngines_.size() &&
                          i < engineResults_.size();
       ++i) {
    const auto& first = engineResults_[i];
    if (!first.ok || first.restricted) continue;
    bool hasRelevant = false;
    for (const auto& er : engineResults_)
      if (er.engine == activeEngines_[i].name && !er.candidates.empty())
        hasRelevant = true;
    if (!hasRelevant) eligible.push_back(i);
  }
  if (eligible.empty()) return false;
  variantEngines_ = std::move(eligible);
  nextVariantEngine_ = 0;
  ++variantRounds_;
  return true;
}

SearchOutcome SearchClient::search(const SearchQuery& query) {
  if (state_ == SearchState::Running ||
      state_ == SearchState::PauseRequested ||
      state_ == SearchState::StopRequested ||
      state_ == SearchState::Paused) {
    return outcome();  // 忙/暂停中不启动新搜索
  }
  query_ = query;
  activeEngines_.clear();
  for (const auto& e : config_.engines)
    if (e.enabled && (!isBlank(e.directUrl) || !isBlank(e.fallbackUrl)))
      activeEngines_.push_back(e);
  nextEngine_ = 0;
  comparingDone_ = false;
  pauseRequested_ = false;
  stopRequested_ = false;
  engineResults_.clear();
  candidates_.clear();
  comparison_.reset();
  error_.clear();
  variants_ = searchQueryVariants(query);
  nextVariant_ = 0;
  variantEngines_.clear();
  nextVariantEngine_ = 0;
  variantRounds_ = 0;

  if (isBlank(query.title) && isBlank(query.artist)) {
    state_ = SearchState::Failed;
    error_ = "请先填写歌名或歌手";
    return outcome();
  }
  if (!transport_ || activeEngines_.empty()) {
    // 默认骨架不启用生产端点：未配置时优雅失败，不发任何请求。
    state_ = SearchState::Failed;
    error_ = "搜索线路未配置，请检查网络工具设置";
    return outcome();
  }
  state_ = SearchState::Running;
  return runLoop();
}

SearchOutcome SearchClient::resume() {
  if (state_ != SearchState::Paused) return outcome();
  pauseRequested_ = false;
  state_ = SearchState::Running;
  return runLoop();
}

SearchOutcome SearchClient::runLoop() {
  while (true) {
    std::size_t engineIndex;
    SearchQuery stageQuery;
    bool variantStage = false;
    if (nextEngine_ < activeEngines_.size()) {
      engineIndex = nextEngine_;
      stageQuery = query_;
    } else if (nextVariantEngine_ < variantEngines_.size()) {
      engineIndex = variantEngines_[nextVariantEngine_];
      stageQuery = variants_[nextVariant_];
      variantStage = true;
    } else if (advanceVariantStage()) {
      continue;
    } else {
      break;
    }
    if (settleAtBoundary()) return outcome();
    const auto& engine = activeEngines_[engineIndex];
    if (progress_)
      progress_(SearchStage::QueryingEngine, engineIndex, engine.name);
    if (settleAtBoundary()) return outcome();
    engineResults_.push_back(queryEngine(engine, stageQuery));
    if (variantStage) {
      ++nextVariantEngine_;
      if (nextVariantEngine_ >= variantEngines_.size()) {
        ++nextVariant_;  // 本轮变体跑完，下一轮由 advanceVariantStage 决定
        variantEngines_.clear();
        nextVariantEngine_ = 0;
      }
    } else {
      ++nextEngine_;
    }
    rebuildMergedCandidates();
    if (engineDone_)
      engineDone_(engineResults_.back(), candidates_.size(),
                  variantRounds_);
    // 传输回调中请求的暂停/停止在下一轮循环头的阶段边界生效，
    // 当前引擎阶段已完整跑完（非瞬时取消）。
  }
  if (!comparingDone_) {
    if (settleAtBoundary()) return outcome();
    if (progress_)
      progress_(SearchStage::Comparing, nextEngine_, "");
    if (settleAtBoundary()) return outcome();
    comparison_ = compareSearchCandidates(candidates_);
    comparingDone_ = true;
  }
  const bool anyOk =
      std::any_of(engineResults_.begin(), engineResults_.end(),
                  [](const SearchEngineResult& r) { return r.ok; });
  if (!anyOk) {
    state_ = SearchState::Failed;
    error_ = "全部搜索线路均未返回结果，请检查网络工具后重试";
  } else {
    state_ = SearchState::Completed;
  }
  return outcome();
}

}  // namespace lyriccore
