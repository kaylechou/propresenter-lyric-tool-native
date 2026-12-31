#include "lyriccore/import.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <utility>

#include "lyriccore/extras040.hpp"  // zipRead（docx 解包）
#include "lyriccore/json.hpp"
#include "lyriccore/utf8.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__unix__) || defined(__APPLE__)
#include <iconv.h>
#include <cerrno>
#endif
#endif

namespace lyriccore {
namespace {

std::string toLower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
std::string extensionOf(const std::string& path) {
  size_t slash = path.find_last_of("/\\");
  size_t dot = path.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
    return "";
  return toLower(path.substr(dot + 1));
}
#if defined(_WIN32)
// core 路径一律 UTF-8 std::string；Windows 窄路径按 ANSI 代码页解，
// 中文文件名会打不开（CI Win 实证）——统一转宽字符再开。
std::wstring widePath(const std::string& utf8) {
  int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                              static_cast<int>(utf8.size()), nullptr, 0);
  std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                 static_cast<int>(utf8.size()), &w[0], n);
  return w;
}
#endif
// 批A 读取上限：文本 32MB / 包（PDF、docx）128MB。签名为内部函数，
// 公开入口（importTextFile/importPdfFile/importFile）签名不变，
// 各调用方按类型传上限；超限在 resize 前拒绝，不先分配再报错。
constexpr size_t kMaxTextFileBytes = 32u * 1024 * 1024;
constexpr size_t kMaxPackageFileBytes = 128u * 1024 * 1024;
bool readFileBytes(const std::string& path, std::vector<uint8_t>* out,
                   size_t maxBytes, std::string* error = nullptr) {
  out->clear();
#if defined(_WIN32)
  std::ifstream in(widePath(path), std::ios::binary);
#else
  std::ifstream in(path, std::ios::binary);
#endif
  if (!in) return false;
  in.seekg(0, std::ios::end);
  std::streamoff size = in.tellg();
  if (size < 0) return false;
  if (static_cast<uint64_t>(size) > maxBytes) {
    if (error)
      *error = "文件过大（超过 " +
               std::to_string(maxBytes / (1024 * 1024)) +
               "MB 上限），请确认选对了文件：" + path;
    return false;
  }
  in.seekg(0, std::ios::beg);
  out->resize(static_cast<size_t>(size));
  if (size > 0) {
    in.read(reinterpret_cast<char*>(out->data()), size);
    if (in.gcount() != size) { out->clear(); return false; }
  }
  return true;
}
std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> lines;
  std::string cur;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '\r') {
      if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
      lines.push_back(cur);
      cur.clear();
    } else if (c == '\n') {
      lines.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  lines.push_back(cur);
  return lines;
}
std::string joinLines(const std::vector<std::string>& lines) {
  std::string out;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i) out += '\n';
    out += lines[i];
  }
  return out;
}
bool startsWithBytes(const std::vector<uint8_t>& b, const char* prefix) {
  size_t n = std::strlen(prefix);
  if (b.size() < n) return false;
  return std::memcmp(b.data(), prefix, n) == 0;
}

// 整理收尾：谱面过滤或普通整理；结果为空视为导入失败（不返回空歌词假装成功）。
FileImportResult finishImport(const std::string& rawText, ImportSource source,
                          const ImportOptions& opt, bool defaultSheet,
                          const std::string& presetTitle = "") {
  FileImportResult r;
  r.source = source;
  bool sheet = opt.sheetFilterSet ? opt.sheetFilter : defaultSheet;
  OrganizeResult org = sheet ? organizeSheetLyrics(rawText, opt.clean)
                             : organizeLyrics(rawText, opt.clean);
  bool sheetFallback = false;
  if (sheet && trim(org.text).empty() && !trim(rawText).empty()) {
    // 谱面过滤把全文删空（如纯英文歌谱）时回落普通整理，保住歌词不丢；
    // 简谱/和弦行仍由 cleanLyrics 的开关处理。
    std::vector<std::string> kept;
    for (auto& line : splitLines(rawText)) {
      std::string t = trim(line);
      // 只删简谱/和弦行；isSheetInfoLine 会误伤全大写英文歌词行，不在此删
      if (!t.empty() && ((opt.clean.optNotation && isNotationLine(t)) ||
                         (opt.clean.optChords && isChordLine(t))))
        continue;
      kept.push_back(line);
    }
    OrganizeResult alt = organizeLyrics(joinLines(kept), opt.clean);
    if (!trim(alt.text).empty()) { org = alt; sheetFallback = true; }
  }
  r.text = org.text;
  r.title = !presetTitle.empty() ? presetTitle : org.title;
  if (trim(r.text).empty()) {
    r.ok = false;
    r.text.clear();
    r.error = "未识别到歌词内容（文件可能只有谱面/标记，或内容为空），请检查文件后重试。";
    return r;
  }
  r.ok = true;
  if (!org.msg.empty()) r.notice = org.msg;
  if (sheetFallback) {
    std::string note = "谱面过滤后无剩余歌词，已按普通文本整理，请校对。";
    r.notice = r.notice.empty() ? note : r.notice + " " + note;
  }
  return r;
}

}  // namespace

const char* importSourceName(ImportSource s) {
  switch (s) {
    case ImportSource::PlainText: return "txt";
    case ImportSource::Markdown: return "md";
    case ImportSource::Srt: return "srt";
    case ImportSource::Vtt: return "vtt";
    case ImportSource::Lrc: return "lrc";
    case ImportSource::Ass: return "ass";
    case ImportSource::ImageOcr: return "image-ocr";
    case ImportSource::Pdf: return "pdf";
    case ImportSource::Docx: return "docx";
    default: return "unknown";
  }
}

// ---------------- 编码 ----------------
bool isValidUtf8(const std::string& s) {
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { ++i; continue; }
    size_t len = 0;
    char32_t cp = 0, minCp = 0;
    if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; minCp = 0x80; }
    else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; minCp = 0x800; }
    else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; minCp = 0x10000; }
    else return false;
    if (i + len > s.size()) return false;
    for (size_t k = 1; k < len; ++k) {
      unsigned char cc = static_cast<unsigned char>(s[i + k]);
      if ((cc & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    if (cp < minCp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
      return false;
    i += len;
  }
  return true;
}

namespace {
std::string decodeUtf16(const uint8_t* data, size_t size, bool bigEndian) {
  std::string out;
  auto unit = [&](size_t i) -> uint16_t {
    return bigEndian ? static_cast<uint16_t>((data[i] << 8) | data[i + 1])
                     : static_cast<uint16_t>(data[i] | (data[i + 1] << 8));
  };
  for (size_t i = 0; i + 1 < size; i += 2) {
    uint16_t u = unit(i);
    char32_t cp = u;
    if (u >= 0xD800 && u <= 0xDBFF && i + 3 < size) {
      uint16_t lo = unit(i + 2);
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        cp = 0x10000 + ((static_cast<char32_t>(u - 0xD800) << 10) +
                        (lo - 0xDC00));
        i += 2;
      }
    }
    if (cp == 0xFEFF) continue;  // BOM
    out += encodeUtf8(cp);
  }
  return out;
}
// 高字节是否大多构成合法 GBK 双字节对（避免把 Latin-1 等误转成 GBK 乱码）。
bool looksLikeGbk(const std::vector<uint8_t>& b) {
  size_t high = 0, paired = 0;
  for (size_t i = 0; i < b.size();) {
    uint8_t c = b[i];
    if (c < 0x80) { ++i; continue; }
    ++high;
    if (c >= 0x81 && c <= 0xFE && i + 1 < b.size() && b[i + 1] >= 0x40 &&
        b[i + 1] <= 0xFE && b[i + 1] != 0x7F) {
      paired += 2;
      ++high;  // 尾字节也计入 high
      i += 2;
    } else {
      ++i;
    }
  }
  return high >= 2 && paired * 5 >= high * 4;  // >=80% 高字节成对
}
bool convertGbk(const std::vector<uint8_t>& bytes, std::string* out) {
#if defined(_WIN32)
  if (bytes.empty()) { out->clear(); return true; }
  int wlen = MultiByteToWideChar(936, MB_ERR_INVALID_CHARS,
                                 reinterpret_cast<const char*>(bytes.data()),
                                 static_cast<int>(bytes.size()), nullptr, 0);
  if (wlen <= 0) return false;
  std::wstring wide(static_cast<size_t>(wlen), L'\0');
  if (MultiByteToWideChar(936, MB_ERR_INVALID_CHARS,
                          reinterpret_cast<const char*>(bytes.data()),
                          static_cast<int>(bytes.size()), &wide[0], wlen) <= 0)
    return false;
  int ulen = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wlen, nullptr, 0,
                                 nullptr, nullptr);
  if (ulen <= 0) return false;
  out->assign(static_cast<size_t>(ulen), '\0');
  return WideCharToMultiByte(CP_UTF8, 0, wide.data(), wlen, &(*out)[0], ulen,
                             nullptr, nullptr) > 0;
#elif defined(__unix__) || defined(__APPLE__)
  iconv_t cd = iconv_open("UTF-8", "GB18030");
  if (cd == reinterpret_cast<iconv_t>(-1)) return false;
  std::string in(bytes.begin(), bytes.end());
  std::string result;
  result.resize(in.size() * 3 + 16);
  char* inPtr = in.empty() ? nullptr : &in[0];
  size_t inLeft = in.size();
  char* outPtr = &result[0];
  size_t outLeft = result.size();
  size_t rc = iconv(cd, &inPtr, &inLeft, &outPtr, &outLeft);
  iconv_close(cd);
  if (rc == static_cast<size_t>(-1) || inLeft != 0) return false;
  result.resize(result.size() - outLeft);
  *out = result;
  return true;
#else
  (void)bytes; (void)out;
  return false;  // 无系统转换器：上层明确报错，不假装
#endif
}
}  // namespace

DecodeResult decodeTextBytes(const std::vector<uint8_t>& bytes) {
  DecodeResult r;
  if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB &&
      bytes[2] == 0xBF) {
    r.utf8.assign(reinterpret_cast<const char*>(bytes.data() + 3),
                  bytes.size() - 3);
    r.encoding = "UTF-8";
  } else if (bytes.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE) {
    r.utf8 = decodeUtf16(bytes.data() + 2, bytes.size() - 2, false);
    r.encoding = "UTF-16LE";
  } else if (bytes.size() >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF) {
    r.utf8 = decodeUtf16(bytes.data() + 2, bytes.size() - 2, true);
    r.encoding = "UTF-16BE";
  } else {
    r.utf8.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    r.encoding = "UTF-8";
  }
  if (r.encoding == "UTF-8" && !isValidUtf8(r.utf8)) {
    std::string converted;
    if (looksLikeGbk(bytes) && convertGbk(bytes, &converted) &&
        isValidUtf8(converted)) {
      r.utf8 = converted;
      r.encoding = "GBK/GB18030";
      r.ok = true;
      return r;
    }
    r.ok = false;
    r.utf8.clear();
    r.error = "文件不是有效的 UTF-8/UTF-16 文本，疑似 GBK 等旧编码且转码失败；"
              "请先用记事本另存为 UTF-8 再导入（未把乱码当歌词）。";
    return r;
  }
  r.ok = true;
  return r;
}

// ---------------- 文本/字幕 ----------------
ImportSource detectImportSource(const std::string& filename,
                                const std::string& textUtf8) {
  std::string ext = extensionOf(filename);
  // 内容特征优先：字幕文件常被改名 .txt。
  std::string head = textUtf8.substr(0, 4096);
  if (head.rfind("WEBVTT", 0) == 0 ||
      head.find("\nWEBVTT") != std::string::npos)
    return ImportSource::Vtt;
  if (textUtf8.find("[Events]") != std::string::npos &&
      textUtf8.find("Dialogue:") != std::string::npos)
    return ImportSource::Ass;
  if (looksLikeSubtitles(textUtf8)) {
    if (textUtf8.find("-->") != std::string::npos)
      return ext == "vtt" ? ImportSource::Vtt : ImportSource::Srt;
    return ImportSource::Lrc;  // 剩 LRC 时间标签一种情形
  }
  if (ext == "srt") return ImportSource::Srt;
  if (ext == "vtt") return ImportSource::Vtt;
  if (ext == "lrc") return ImportSource::Lrc;
  if (ext == "ass" || ext == "ssa") return ImportSource::Ass;
  if (ext == "md" || ext == "markdown") return ImportSource::Markdown;
  if (ext == "pdf") return ImportSource::Pdf;
  return ImportSource::PlainText;
}

namespace {
std::string stripInlineMarkdown(std::string line) {
  // 图片 ![alt](url) -> alt；链接 [text](url) -> text
  for (int pass = 0; pass < 2; ++pass) {
    std::string out;
    for (size_t i = 0; i < line.size();) {
      size_t open = std::string::npos;
      if (line[i] == '!' && i + 1 < line.size() && line[i + 1] == '[')
        open = i + 1;
      else if (line[i] == '[')
        open = i;
      if (open != std::string::npos) {
        size_t close = line.find(']', open);
        if (close != std::string::npos && close + 1 < line.size() &&
            line[close + 1] == '(') {
          size_t paren = line.find(')', close + 2);
          if (paren != std::string::npos) {
            out += line.substr(open + 1, close - open - 1);
            i = paren + 1;
            continue;
          }
        }
      }
      out += line[i++];
    }
    line = out;
  }
  // 强调/代码/删除线标记与 HTML 标签
  std::string out;
  for (size_t i = 0; i < line.size();) {
    char c = line[i];
    if (c == '*' || c == '`' || c == '~') { ++i; continue; }
    if (c == '_' && i + 1 < line.size() && line[i + 1] == '_') { i += 2; continue; }
    if (c == '<') {
      size_t close = line.find('>', i);
      if (close != std::string::npos && close - i <= 32) { i = close + 1; continue; }
    }
    out += c;
    ++i;
  }
  return out;
}
}  // namespace

std::string stripMarkdown(const std::string& text) {
  std::vector<std::string> out;
  bool inFence = false;
  for (std::string line : splitLines(text)) {
    std::string t = trim(line);
    if (t.rfind("```", 0) == 0 || t.rfind("~~~", 0) == 0) {
      inFence = !inFence;
      continue;  // 围栏行丢弃，围栏内歌词保留
    }
    if (!inFence) {
      if (t == "---" || t == "***" || t == "___") continue;  // 分隔线
      size_t p = 0;
      while (p < t.size() && t[p] == '#') ++p;               // 标题
      if (p > 0 && p < t.size() && t[p] == ' ') t = trim(t.substr(p + 1));
      while (!t.empty() && t[0] == '>') t = trim(t.substr(1));  // 引用
      // 列表标记 -/*/+ 或 1. / 1)
      if (t.size() > 2 && (t[0] == '-' || t[0] == '*' || t[0] == '+') &&
          t[1] == ' ')
        t = trim(t.substr(2));
      else {
        size_t q = 0;
        while (q < t.size() && std::isdigit(static_cast<unsigned char>(t[q])))
          ++q;
        if (q > 0 && q + 1 < t.size() && (t[q] == '.' || t[q] == ')') &&
            t[q + 1] == ' ')
          t = trim(t.substr(q + 2));
      }
      t = stripInlineMarkdown(t);
    }
    out.push_back(t);
  }
  return joinLines(out);
}

FileImportResult importTextBytes(const std::vector<uint8_t>& bytes,
                             const std::string& filename,
                             const ImportOptions& opt) {
  FileImportResult r;
  if (startsWithBytes(bytes, "%PDF-")) {
    r.source = ImportSource::Pdf;
    r.error = "这是 PDF 文件，请走 PDF 导入（importPdfBytes/importFile）。";
    return r;
  }
  DecodeResult dec = decodeTextBytes(bytes);
  if (!dec.ok) {
    r.error = dec.error;
    return r;
  }
  ImportSource source = detectImportSource(filename, dec.utf8);
  std::string raw = source == ImportSource::Markdown
                        ? stripMarkdown(dec.utf8)
                        : dec.utf8;
  std::string title;
  if (source == ImportSource::Lrc) title = parseSubtitles(dec.utf8).title;
  r = finishImport(raw, source, opt, /*defaultSheet=*/false, title);
  r.encoding = dec.encoding;
  return r;
}

FileImportResult importTextFile(const std::string& path, const ImportOptions& opt) {
  std::vector<uint8_t> bytes;
  std::string readError;
  if (!readFileBytes(path, &bytes, kMaxTextFileBytes, &readError)) {
    FileImportResult r;
    r.error = readError.empty() ? "无法读取文件：" + path : readError;
    return r;
  }
  return importTextBytes(bytes, path, opt);
}

// ---------------- OCR ----------------
// 降级文案与 Electron 版对齐（files/desktop-lyric-tool/app/index.html 实读）：
// 引擎/组件起不来 -> 「识别组件加载失败，请重试，或在第 2 步粘贴歌词。」
// 识别出空文本   -> 「没识别出文字。换更清晰的谱面，或在第 2 步粘贴歌词。」
// 括号内附诊断细节（缺哪个文件/退出码），不改 Electron 原句。
const char* ocrComponentLoadFailedNotice() {
  return "识别组件加载失败，请重试，或在第 2 步粘贴歌词。";
}
const char* ocrNoTextNotice() {
  return "没识别出文字。换更清晰的谱面，或在第 2 步粘贴歌词。";
}
const char* ocrUnavailableNotice() {
  return "识别组件加载失败，请重试，或在第 2 步粘贴歌词。"
         "（未找到可用的 OCR 识别引擎 tesseract 及中文语言包 chi_sim；"
         "也可改用文本/字幕文件导入，或手动粘贴歌词。）";
}
std::string ocrLanguagePackMissingNotice(
    const std::vector<std::string>& missingLanguages) {
  std::string files;
  for (size_t i = 0; i < missingLanguages.size(); ++i) {
    if (i) files += "、";
    files += missingLanguages[i] + ".traineddata";
  }
  return std::string(ocrComponentLoadFailedNotice()) + "（缺少识别语言包：" +
         files + "，请重新安装完整版，或手动粘贴歌词。）";
}
std::vector<std::string> requiredOcrLanguages() { return {"chi_sim", "eng"}; }
namespace {
std::vector<std::string> splitLanguages(const std::string& languages) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= languages.size()) {
    size_t end = languages.find('+', start);
    std::string one = languages.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
    if (!one.empty()) out.push_back(one);
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return out;
}
bool fileNonEmpty(const std::string& path) {
#if defined(_WIN32)
  std::ifstream in(widePath(path), std::ios::binary | std::ios::ate);
#else
  std::ifstream in(path, std::ios::binary | std::ios::ate);
#endif
  return in && in.tellg() > 0;
}
std::string joinPath(const std::string& dir, const std::string& leaf) {
  if (dir.empty()) return leaf;
  char last = dir.back();
  if (last == '/' || last == '\\') return dir + leaf;
  return dir + "/" + leaf;  // Windows API 同样接受 '/'
}
}  // namespace
std::vector<std::string> missingOcrLanguages(const std::string& tessdataDir,
                                             const std::string& languages) {
  std::vector<std::string> missing;
  if (tessdataDir.empty()) return missing;  // 未预检（系统引擎自带语言包）
  for (const std::string& lang : splitLanguages(languages)) {
    if (!fileNonEmpty(joinPath(tessdataDir, lang + ".traineddata")))
      missing.push_back(lang);
  }
  return missing;
}
OcrPlatform currentOcrPlatform() {
#if defined(_WIN32)
  return OcrPlatform::Windows;
#elif defined(__APPLE__)
  return OcrPlatform::MacOS;
#else
  return OcrPlatform::Posix;
#endif
}

UnavailableOcrEngine::UnavailableOcrEngine(std::string reason)
    : reason_(std::move(reason)) {}
std::string UnavailableOcrEngine::unavailableReason() const {
  return reason_.empty() ? ocrUnavailableNotice() : reason_;
}
OcrResult UnavailableOcrEngine::recognize(const std::string&) {
  OcrResult r;
  r.error = unavailableReason();
  return r;
}

namespace {
bool fileExecutable(const std::string& path) {
#if defined(_WIN32)
  return _waccess(widePath(path).c_str(), 0) == 0;
#else
  return access(path.c_str(), X_OK) == 0;
#endif
}
bool fileExists(const std::string& path) {
#if defined(_WIN32)
  std::ifstream in(widePath(path), std::ios::binary);
#else
  std::ifstream in(path, std::ios::binary);
#endif
  return static_cast<bool>(in);
}
}  // namespace

namespace {
// 随包候选（按序）：返回 {exe, tessdataDir, libraryDir}，exe 不存在也照列，
// 由调用方判 executable。Mac 额外试 ../Resources（appDir=Contents/MacOS 时）。
struct BundleCandidate {
  std::string exePath, tessdataDir, libraryDir;
};
std::vector<BundleCandidate> bundleCandidates(const std::string& appDir,
                                              OcrPlatform platform) {
  std::vector<BundleCandidate> out;
  if (appDir.empty()) return out;
  std::vector<std::string> roots = {joinPath(appDir, "ocr")};
  if (platform == OcrPlatform::MacOS) {
    // appDir=Contents/MacOS 时试 Contents/Resources/ocr；词法去末段，
    // 不写 ../（MacOS 目录不存在/为符号链接时 ../ 遍历会失效）。
    std::string trimmed = appDir;
    while (trimmed.size() > 1 && trimmed.back() == '/') trimmed.pop_back();
    size_t slash = trimmed.find_last_of('/');
    if (slash != std::string::npos && slash > 0)
      roots.push_back(joinPath(trimmed.substr(0, slash), "Resources/ocr"));
  }
  for (const std::string& ocr : roots) {
    if (platform == OcrPlatform::Windows) {
      out.push_back({joinPath(ocr, "tesseract.exe"),
                     joinPath(ocr, "tessdata"), ocr});
    } else {
      out.push_back({joinPath(ocr, "bin/tesseract"),
                     joinPath(ocr, "tessdata"), joinPath(ocr, "lib")});
    }
  }
  return out;
}
std::string findInPathEnvNames(const std::string& pathEnv,
                               OcrPlatform platform,
                               const std::vector<std::string>& names) {
  const char sep = platform == OcrPlatform::Windows ? ';' : ':';
  size_t start = 0;
  while (start <= pathEnv.size()) {
    size_t end = pathEnv.find(sep, start);
    std::string dir = pathEnv.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
    // Posix 口径在 Windows 宿主上测时，盘符冒号会被 ':' 切开——单字母段与下一段拼回。
    if (sep == ':' && dir.size() == 1 && end != std::string::npos) {
      size_t end2 = pathEnv.find(sep, end + 1);
      dir = pathEnv.substr(start, (end2 == std::string::npos
                                       ? pathEnv.size() : end2) - start);
      end = end2;
    }
    if (!dir.empty()) {
      for (const std::string& name : names) {
        std::string cand = joinPath(dir, name);
        if (fileExecutable(cand)) return cand;
      }
    }
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return "";
}
std::string findInPathEnv(const std::string& pathEnv, OcrPlatform platform) {
  return findInPathEnvNames(
      pathEnv, platform,
      platform == OcrPlatform::Windows
          ? std::vector<std::string>{"tesseract.exe", "tesseract"}
          : std::vector<std::string>{"tesseract"});
}
// ocr/ 根目录候选（Mac 额外试 ../Resources/ocr，词法去末段）。
std::vector<std::string> ocrRoots(const std::string& appDir,
                                  OcrPlatform platform) {
  std::vector<std::string> roots;
  if (appDir.empty()) return roots;
  roots.push_back(joinPath(appDir, "ocr"));
  if (platform == OcrPlatform::MacOS) {
    std::string trimmed = appDir;
    while (trimmed.size() > 1 && trimmed.back() == '/') trimmed.pop_back();
    size_t slash = trimmed.find_last_of('/');
    if (slash != std::string::npos && slash > 0)
      roots.push_back(joinPath(trimmed.substr(0, slash), "Resources/ocr"));
  }
  return roots;
}
std::string normalizeSlashes(std::string v) {
  std::replace(v.begin(), v.end(), '\\', '/');
  return v;
}
}  // namespace

// P1 OCR 子进程超时/取消（见 import.hpp）：不经 shell 直接启动，
// 超时/取消杀整个进程组（POSIX）/Job 对象（Windows）并回收子进程，
// 不留僵尸、不假死。stdout 上限 32MB，超限杀进程如实报错。
CliProcessResult runCliProcess(const std::string& exe,
                               const std::vector<std::string>& args,
                               int timeoutMs,
                               const CliCancelCheck& shouldCancel) {
  CliProcessResult result;
  if (exe.empty()) return result;
  const int timeout = timeoutMs > 0 ? timeoutMs : kOcrCliTimeoutMs;
  if (shouldCancel && shouldCancel()) {
    result.cancelled = true;
    return result;
  }
  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::milliseconds(timeout);
  constexpr size_t kMaxOutputBytes = 32u * 1024u * 1024u;
#if defined(_WIN32)
  // Windows 命令行引号（MSVC 规则）：含空格/引号才加引号，反斜杠
  // 在引号前翻倍、结尾反斜杠翻倍，避免路径被拆/转义吃掉。
  auto quoteWinArg = [](const std::string& arg) {
    if (!arg.empty() &&
        arg.find_first_of(" \t\"") == std::string::npos)
      return arg;
    std::string out = "\"";
    size_t backslashes = 0;
    for (char c : arg) {
      if (c == '\\') {
        ++backslashes;
        continue;
      }
      if (c == '"') out.append(backslashes * 2 + 1, '\\');
      else out.append(backslashes, '\\');
      backslashes = 0;
      out += c;
    }
    out.append(backslashes * 2, '\\');
    out += '"';
    return out;
  };
  std::string cmdline = quoteWinArg(exe);
  for (const std::string& a : args) cmdline += " " + quoteWinArg(a);
  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;
  HANDLE readPipe = nullptr, writePipe = nullptr;
  if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) return result;
  SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                           OPEN_EXISTING, 0, nullptr);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = writePipe;
  si.hStdError = nul;
  si.hStdInput = nul;
  PROCESS_INFORMATION pi{};
  std::wstring cmdW = widePath(cmdline);
  const BOOL created =
      CreateProcessW(nullptr, cmdW.empty() ? nullptr : &cmdW[0], nullptr,
                     nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                     &si, &pi);
  CloseHandle(writePipe);
  if (nul) CloseHandle(nul);
  if (!created) {
    CloseHandle(readPipe);
    return result;
  }
  result.started = true;
  // Job 对象：超时/取消时连同子孙进程一起杀（Paddle 可能派生子进程，
  // 只 TerminateProcess 主进程会留下卡死的孙进程占文件/内存）。
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags =
        JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info,
                            sizeof(info));
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
      CloseHandle(job);
      job = nullptr;
    }
  }
  auto drainPipe = [&]() {
    for (;;) {
      DWORD avail = 0;
      if (!PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) ||
          avail == 0)
        return;
      char buf[4096];
      DWORD want = avail < sizeof(buf) ? avail : (DWORD)sizeof(buf);
      DWORD got = 0;
      if (!ReadFile(readPipe, buf, want, &got, nullptr) || got == 0)
        return;
      if (result.output.size() + got > kMaxOutputBytes) {
        result.outputTooLarge = true;
        return;
      }
      result.output.append(buf, got);
    }
  };
  bool killed = false;
  for (;;) {
    drainPipe();
    if (result.outputTooLarge) break;
    const DWORD wait = WaitForSingleObject(pi.hProcess, 20);
    if (wait == WAIT_OBJECT_0) {
      drainPipe();
      break;
    }
    if (shouldCancel && shouldCancel()) {
      result.cancelled = true;
      break;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      result.timedOut = true;
      break;
    }
  }
  if (result.timedOut || result.cancelled || result.outputTooLarge) {
    killed = true;
    if (job) TerminateJobObject(job, 124);
    else TerminateProcess(pi.hProcess, 124);
    WaitForSingleObject(pi.hProcess, 3000);
  }
  if (!killed) {
    DWORD code = 0;
    if (GetExitCodeProcess(pi.hProcess, &code))
      result.exitCode = static_cast<int>(code);
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  CloseHandle(readPipe);
  if (job) CloseHandle(job);  // KILL_ON_JOB_CLOSE 清残留子孙进程
  return result;
#else
  // argv 在 fork 前备好，子进程只做 dup2/exec，不分配内存。
  std::vector<std::string> all;
  all.reserve(args.size() + 1);
  all.push_back(exe);
  for (const std::string& a : args) all.push_back(a);
  std::vector<char*> argv;
  argv.reserve(all.size() + 1);
  for (std::string& s : all) argv.push_back(s.data());
  argv.push_back(nullptr);
  int outPipe[2] = {-1, -1};
  int errPipe[2] = {-1, -1};
  if (pipe(outPipe) != 0) return result;
  if (pipe(errPipe) != 0) {
    close(outPipe[0]);
    close(outPipe[1]);
    return result;
  }
  // errPipe 写端 CLOEXEC：exec 成功自动关闭，父进程读到 EOF；
  // exec 失败子进程把 errno 写回，父进程据此报「启动失败」而非
  // 把 127 误报成引擎执行失败。
  fcntl(errPipe[1], F_SETFD, FD_CLOEXEC);
  const pid_t pid = fork();
  if (pid < 0) {
    close(outPipe[0]);
    close(outPipe[1]);
    close(errPipe[0]);
    close(errPipe[1]);
    return result;
  }
  if (pid == 0) {
    setpgid(0, 0);  // 独立进程组，超时整组杀（含孙进程）
    const int devNullIn = open("/dev/null", O_RDONLY);
    const int devNullOut = open("/dev/null", O_WRONLY);
    if (devNullIn >= 0) dup2(devNullIn, STDIN_FILENO);
    dup2(outPipe[1], STDOUT_FILENO);
    if (devNullOut >= 0) dup2(devNullOut, STDERR_FILENO);
    close(outPipe[0]);
    close(outPipe[1]);
    close(errPipe[0]);
    execvp(argv[0], argv.data());
    const int e = errno;
    const ssize_t ignored = write(errPipe[1], &e, sizeof(e));
    (void)ignored;
    _exit(127);
  }
  close(outPipe[1]);
  close(errPipe[1]);
  setpgid(pid, pid);  // 与子进程 setpgid 竞争，任一成功即可，忽略失败
  int childErrno = 0;
  {
    char* dst = reinterpret_cast<char*>(&childErrno);
    size_t got = 0;
    while (got < sizeof(childErrno)) {
      const ssize_t n = read(errPipe[0], dst + got, sizeof(childErrno) - got);
      if (n <= 0) break;
      got += static_cast<size_t>(n);
    }
    if (got < sizeof(childErrno)) childErrno = 0;
  }
  close(errPipe[0]);
  if (childErrno != 0) {
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    close(outPipe[0]);
    return result;  // started=false
  }
  result.started = true;
  const int flags = fcntl(outPipe[0], F_GETFL, 0);
  if (flags >= 0) fcntl(outPipe[0], F_SETFL, flags | O_NONBLOCK);
  auto drainPipe = [&]() {
    for (;;) {
      char buf[4096];
      const ssize_t n = read(outPipe[0], buf, sizeof(buf));
      if (n > 0) {
        if (result.output.size() + static_cast<size_t>(n) >
            kMaxOutputBytes) {
          result.outputTooLarge = true;
          return;
        }
        result.output.append(buf, static_cast<size_t>(n));
        continue;
      }
      return;  // EAGAIN（暂无数据）或 EOF
    }
  };
  auto killAndReap = [&]() {
    kill(-pid, SIGTERM);
    kill(pid, SIGTERM);
    const auto graceEnd = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(500);
    int status = 0;
    for (;;) {
      drainPipe();
      const pid_t w = waitpid(pid, &status, WNOHANG);
      if (w == pid) return status;
      if (std::chrono::steady_clock::now() >= graceEnd) break;
      struct pollfd pfd {};
      pfd.fd = outPipe[0];
      pfd.events = POLLIN;
      poll(&pfd, 1, 20);
    }
    kill(-pid, SIGKILL);
    kill(pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    return status;
  };
  int status = 0;
  bool exited = false;
  for (;;) {
    struct pollfd pfd {};
    pfd.fd = outPipe[0];
    pfd.events = POLLIN;
    poll(&pfd, 1, 20);
    drainPipe();
    const pid_t w = waitpid(pid, &status, WNOHANG);
    if (w == pid) {
      exited = true;
      drainPipe();
      break;
    }
    if (result.outputTooLarge) break;
    if (shouldCancel && shouldCancel()) {
      result.cancelled = true;
      break;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      result.timedOut = true;
      break;
    }
  }
  if (!exited) status = killAndReap();
  close(outPipe[0]);
  if (!result.timedOut && !result.cancelled && !result.outputTooLarge &&
      WIFEXITED(status))
    result.exitCode = WEXITSTATUS(status);
  return result;
#endif
}

namespace {
// 外部命令行引擎共用执行：统一走 runCliProcess（超时/取消杀进程），
// 把结果翻成 OcrResult 文案。errorCode="timeout"/"cancelled" 供
// FallbackOcrEngine 区分（取消不降级再跑一遍）。
OcrResult runCliOcr(const std::string& exe,
                    const std::vector<std::string>& args,
                    const std::string& engineLabel, int timeoutMs,
                    const CliCancelCheck& cancelCheck,
                    const std::string& failureHint = "") {
  OcrResult r;
  const CliProcessResult proc =
      runCliProcess(exe, args, timeoutMs, cancelCheck);
  if (proc.cancelled) {
    r.error = engineLabel + " 识别已取消。";
    r.errorCode = "cancelled";
    return r;
  }
  if (proc.timedOut) {
    const int effMs = timeoutMs > 0 ? timeoutMs : kOcrCliTimeoutMs;
    std::string secs = std::to_string(effMs / 1000);
    if (effMs % 1000 != 0) {
      std::string frac = std::to_string(effMs % 1000 + 1000).substr(1);
      while (!frac.empty() && frac.back() == '0') frac.pop_back();
      secs += "." + frac;
    }
    r.error = engineLabel + " 识别超时（" + secs +
              " 秒），已停止；可换小图或换引擎重试。";
    r.errorCode = "timeout";
    return r;
  }
  if (proc.outputTooLarge) {
    r.error = std::string(ocrComponentLoadFailedNotice()) + "（" +
              engineLabel + " 输出异常过大，已停止。）";
    return r;
  }
  if (!proc.started) {
    r.error = std::string(ocrComponentLoadFailedNotice()) +
              "（启动 " + engineLabel + " 失败。）";
    return r;
  }
  if (proc.exitCode != 0) {
    r.error = std::string(ocrComponentLoadFailedNotice()) + "（" +
              engineLabel + " 执行失败，退出码 " +
              std::to_string(proc.exitCode) + "。" + failureHint + "）";
    return r;
  }
  if (trim(proc.output).empty()) { r.error = ocrNoTextNotice(); return r; }
  r.ok = true;
  r.text = proc.output;
  return r;
}
}  // namespace

OcrResolution resolveTesseract(const std::string& appDir,
                               const std::string& pathEnv,
                               OcrPlatform platform,
                               const std::string& languages) {
  // Windows 调用方常传反斜杠路径（fs::path::string/applicationDirPath），
  // 统一成 '/' 再做词法拼接（Windows API 接受 '/'；CI Win 实证）。
  std::string appDirN = appDir, pathEnvN = pathEnv;
  std::replace(appDirN.begin(), appDirN.end(), '\\', '/');
  std::replace(pathEnvN.begin(), pathEnvN.end(), '\\', '/');
  OcrResolution r;
  // 1) 随包：exe 在且语言包齐全才算 usable；缺包先记下，继续试 PATH 救援。
  OcrResolution bundledIncomplete;
  bool haveBundledIncomplete = false;
  for (const BundleCandidate& cand : bundleCandidates(appDirN, platform)) {
    if (!fileExecutable(cand.exePath)) continue;
    std::vector<std::string> missing =
        missingOcrLanguages(cand.tessdataDir, languages);
    if (missing.empty()) {
      r.found = r.usable = true;
      r.source = OcrEngineSource::Bundled;
      r.exePath = cand.exePath;
      r.tessdataDir = cand.tessdataDir;
      r.libraryDir = cand.libraryDir;
      return r;
    }
    if (!haveBundledIncomplete) {
      bundledIncomplete.found = true;
      bundledIncomplete.source = OcrEngineSource::Bundled;
      bundledIncomplete.exePath = cand.exePath;
      bundledIncomplete.tessdataDir = cand.tessdataDir;
      bundledIncomplete.libraryDir = cand.libraryDir;
      bundledIncomplete.missingLanguages = missing;
      bundledIncomplete.notice = ocrLanguagePackMissingNotice(missing);
      haveBundledIncomplete = true;
    }
  }
  // 2) 系统 PATH：语言包由系统引擎自带，不预检、不传 --tessdata-dir。
  std::string sysExe = findInPathEnv(pathEnvN, platform);
  if (!sysExe.empty()) {
    r.found = r.usable = true;
    r.source = OcrEngineSource::SystemPath;
    r.exePath = sysExe;
    return r;
  }
  // 3) 降级：随包缺包时点名缺失文件；否则通用不可用文案。
  if (haveBundledIncomplete) return bundledIncomplete;
  r.notice = ocrUnavailableNotice();
  return r;
}
OcrResolution resolveTesseract(const std::string& appDir,
                               const std::string& languages) {
  const char* pathEnv = std::getenv("PATH");
  return resolveTesseract(appDir, pathEnv ? pathEnv : "",
                          currentOcrPlatform(), languages);
}
OcrResolution resolveTesseract(const std::string& appDir,
                               const std::string& pathEnv,
                               OcrPlatform platform,
                               const std::string& languages,
                               const std::string& extraTessdataDir) {
  OcrResolution base = resolveTesseract(appDir, pathEnv, platform, languages);
  if (extraTessdataDir.empty()) return base;
  // 可写目录所需语言齐全才接管 --tessdata-dir；缺包回退原解析，
  // 已安装状态与识别可用性同口径，不报「已安装」却用不上。
  if (!missingOcrLanguages(extraTessdataDir, languages).empty()) return base;
  if (base.found) {
    base.usable = true;
    base.tessdataDir = extraTessdataDir;
    base.missingLanguages.clear();
    base.notice.clear();
    return base;
  }
  // 无 exe 时仍不假装可用，保留原降级文案。
  return base;
}
OcrResolution resolveTesseract(const std::string& appDir,
                               const std::string& languages,
                               const std::string& extraTessdataDir) {
  const char* pathEnv = std::getenv("PATH");
  return resolveTesseract(appDir, pathEnv ? pathEnv : "",
                          currentOcrPlatform(), languages, extraTessdataDir);
}

TesseractCliOcrEngine::TesseractCliOcrEngine(std::string exePath,
                                             std::string languages,
                                             std::string tessdataDir)
    : exePath_(std::move(exePath)),
      languages_(std::move(languages)),
      tessdataDir_(std::move(tessdataDir)) {}
TesseractCliOcrEngine::TesseractCliOcrEngine(OcrResolution resolution,
                                             std::string languages)
    : exePath_(resolution.exePath),
      languages_(std::move(languages)),
      tessdataDir_(resolution.tessdataDir),
      resolution_(std::move(resolution)),
      hasResolution_(true) {}
TesseractCliOcrEngine makeTesseractEngine(const std::string& appDir,
                                          const std::string& languages) {
  return TesseractCliOcrEngine(resolveTesseract(appDir, languages), languages);
}
TesseractCliOcrEngine makeTesseractEngine(
    const std::string& appDir, const std::string& languages,
    const std::string& extraTessdataDir) {
  return TesseractCliOcrEngine(
      resolveTesseract(appDir, languages, extraTessdataDir), languages);
}

// ---------------- OCR 多引擎（Paddle / 云端 / 降级组合）----------------
const char* ocrEngineKindName(OcrEngineKind k) {
  switch (k) {
    case OcrEngineKind::Paddle: return "paddle";
    case OcrEngineKind::Cloud: return "cloud";
    case OcrEngineKind::Tesseract: return "tesseract";
  }
  return "tesseract";
}
OcrEngineKind parseOcrEngineKind(const std::string& s) {
  std::string v = toLower(trim(s));
  if (v == "paddle" || v == "paddleocr" || v == "enhanced")
    return OcrEngineKind::Paddle;
  if (v == "cloud") return OcrEngineKind::Cloud;
  return OcrEngineKind::Tesseract;  // "fast"/"tesseract"/未知一律默认快速
}

CloudOcrEngine::CloudOcrEngine(CloudOcrConfig config,
                               CloudOcrTransport transport)
    : config_(std::move(config)), transport_(std::move(transport)) {}
bool CloudOcrEngine::available() const {
  return unavailableReason().empty();
}
std::string CloudOcrEngine::unavailableReason() const {
  // 1.1.0 多家契约：generic 沿用端点+密钥必填，已知服务商端点可空
  // 用默认；校验口径与设置页连接测试共用 cloudOcrConfigError。
  std::string err = cloudOcrConfigError(config_);
  if (!err.empty()) return err + "本次已改用本地快速识别。";
  if (!transport_)
    return "云端识别传输未接线，本次已改用本地快速识别。";
  return "";
}
OcrResult CloudOcrEngine::recognize(const std::string& imagePath) {
  OcrResult r;
  if (!available()) { r.error = unavailableReason(); return r; }
  if (!fileExists(imagePath)) {
    r.error = "无法读取图片文件：" + imagePath;
    return r;
  }
  r = transport_(imagePath, config_);
  if (r.ok && trim(r.text).empty()) {
    r.ok = false;
    r.text.clear();
    r.error = ocrNoTextNotice();
  }
  if (!r.ok && r.error.empty())
    r.error = "云端识别失败，本次已改用本地快速识别。";
  if (r.ok) r.engineUsed = "cloud";
  return r;
}

std::vector<std::string> requiredPaddleModelFiles() {
  return {"ch_PP-OCRv4_det_infer.onnx", "ch_PP-OCRv4_rec_infer.onnx",
          "ppocr_keys_v1.txt"};
}
namespace {
std::vector<std::string> missingPaddleModels(const std::string& modelDir) {
  std::vector<std::string> missing;
  if (modelDir.empty()) return missing;  // PATH 引擎自带模型，未预检
  for (const std::string& f : requiredPaddleModelFiles())
    if (!fileNonEmpty(joinPath(modelDir, f))) missing.push_back(f);
  return missing;
}
std::string paddleMissingNotice(const std::vector<std::string>& missing) {
  std::string files;
  for (size_t i = 0; i < missing.size(); ++i) {
    if (i) files += "、";
    files += missing[i];
  }
  return "增强识别（PaddleOCR）模型不完整，缺少：" + files +
         "；本次已改用本地快速识别。";
}
}  // namespace
PaddleResolution resolvePaddleOcr(const std::string& appDir,
                                  const std::string& pathEnv,
                                  OcrPlatform platform,
                                  const std::string& explicitExe,
                                  const std::string& explicitModelDir) {
  const std::string appDirN = normalizeSlashes(appDir);
  const std::string pathEnvN = normalizeSlashes(pathEnv);
  const std::string modelDirN = normalizeSlashes(trim(explicitModelDir));
  PaddleResolution r;
  auto finish = [&](const std::string& exe, OcrEngineSource source,
                    const std::string& modelDir) {
    r.found = true;
    r.source = source;
    r.exePath = exe;
    r.modelDir = modelDir;
    r.missingModels = missingPaddleModels(modelDir);
    r.usable = r.missingModels.empty();
    if (!r.usable) r.notice = paddleMissingNotice(r.missingModels);
    return r;
  };
  // 1) 显式配置优先：配了就认，配错明确报错不偷偷换引擎。
  const std::string exeN = normalizeSlashes(trim(explicitExe));
  if (!exeN.empty()) {
    if (!fileExecutable(exeN)) {
      r.notice = "增强识别（PaddleOCR）程序不可执行：" + exeN +
                 "；本次已改用本地快速识别。";
      return r;
    }
    return finish(exeN, OcrEngineSource::Bundled, modelDirN);
  }
  // 2) 随包：exe+模型齐全才可用；缺模型记下继续试 PATH 救援。
  PaddleResolution incomplete;
  bool haveIncomplete = false;
  for (const std::string& ocr : ocrRoots(appDirN, platform)) {
    const std::string exe =
        platform == OcrPlatform::Windows
            ? joinPath(ocr, "paddle/paddle_ocr.exe")
            : joinPath(ocr, "bin/paddle_ocr");
    if (!fileExecutable(exe)) continue;
    const std::string models =
        modelDirN.empty() ? joinPath(ocr, "paddle/models") : modelDirN;
    PaddleResolution cand =
        finish(exe, OcrEngineSource::Bundled, models);
    if (cand.usable) return cand;
    if (!haveIncomplete) { incomplete = cand; haveIncomplete = true; }
  }
  // 3) 系统 PATH（自带模型，modelDir 未显式配置时不预检）。
  const std::string sysExe = findInPathEnvNames(
      pathEnvN, platform,
      platform == OcrPlatform::Windows
          ? std::vector<std::string>{"paddle_ocr.exe", "paddleocr.exe",
                                     "paddle_ocr", "paddleocr"}
          : std::vector<std::string>{"paddle_ocr", "paddleocr"});
  if (!sysExe.empty())
    return finish(sysExe, OcrEngineSource::SystemPath, modelDirN);
  // 4) 明确降级。
  if (haveIncomplete) return incomplete;
  r.notice =
      "增强识别（PaddleOCR）未找到（随包 ocr/paddle 与系统 PATH 均无"
      " paddle_ocr）；本次已改用本地快速识别。";
  return r;
}
PaddleCliOcrEngine::PaddleCliOcrEngine(PaddleResolution resolution,
                                       std::string languages)
    : resolution_(std::move(resolution)),
      languages_(std::move(languages)) {}
bool PaddleCliOcrEngine::available() const {
  return resolution_.usable && fileExecutable(resolution_.exePath);
}
std::string PaddleCliOcrEngine::unavailableReason() const {
  if (available()) return "";
  if (!resolution_.notice.empty()) return resolution_.notice;
  return "增强识别（PaddleOCR）不可用；本次已改用本地快速识别。";
}
OcrResult PaddleCliOcrEngine::recognize(const std::string& imagePath) {
  OcrResult r;
  if (!available()) { r.error = unavailableReason(); return r; }
  if (!fileExists(imagePath)) {
    r.error = "无法读取图片文件：" + imagePath;
    return r;
  }
  r = runCliOcr(resolution_.exePath,
                {"--image", imagePath, "--model-dir", resolution_.modelDir,
                 "--lang", languages_},
                "增强识别（PaddleOCR）", timeoutMs_, cancelCheck_);
  if (r.ok) r.engineUsed = "paddle-cli";
  return r;
}

FallbackOcrEngine::FallbackOcrEngine(std::unique_ptr<OcrEngine> primary,
                                     std::unique_ptr<OcrEngine> fallback)
    : primary_(std::move(primary)), fallback_(std::move(fallback)) {}
std::string FallbackOcrEngine::name() const {
  return primary_ ? primary_->name() : "unavailable";
}
bool FallbackOcrEngine::available() const {
  return (primary_ && primary_->available()) ||
         (fallback_ && fallback_->available());
}
std::string FallbackOcrEngine::unavailableReason() const {
  if (available()) return "";
  std::string a = primary_ ? primary_->unavailableReason() : "";
  std::string b = fallback_ ? fallback_->unavailableReason() : "";
  if (!a.empty() && !b.empty()) return a + " " + b;
  return a.empty() ? b : a;
}
OcrResult FallbackOcrEngine::recognize(const std::string& imagePath) {
  std::string primaryError;
  if (primary_ && primary_->available()) {
    OcrResult r = primary_->recognize(imagePath);
    if (r.ok) return r;
    // 用户取消不降级：否则取消后兜底引擎又跑一遍，取消形同虚设。
    if (r.errorCode == "cancelled") return r;
    primaryError = r.error;
  } else if (primary_) {
    primaryError = primary_->unavailableReason();
  }
  if (fallback_ && fallback_->available()) {
    OcrResult r = fallback_->recognize(imagePath);
    if (r.ok) {
      // 降级必须看得见：notice 点名首选失败原因与实际所用引擎。
      const std::string note =
          primaryError.empty()
              ? "首选识别引擎不可用，已改用本地快速识别。"
              : primaryError;
      r.notice = r.notice.empty() ? note : note + " " + r.notice;
      if (r.engineUsed.empty()) r.engineUsed = fallback_->name();
      return r;
    }
    if (!primaryError.empty() && !r.error.empty())
      r.error = primaryError + " " + r.error;
    return r;
  }
  OcrResult r;
  r.error = unavailableReason();
  if (r.error.empty()) r.error = primaryError;
  return r;
}

std::unique_ptr<OcrEngine> makeOcrEngine(const std::string& appDir,
                                         const OcrEngineConfig& config) {
  auto tesseract = std::make_unique<TesseractCliOcrEngine>(
      makeTesseractEngine(appDir, config.languages, config.tessdataDir));
  tesseract->setTimeoutMs(config.timeoutMs);
  tesseract->setCancelCheck(config.cancelCheck);
  if (config.kind == OcrEngineKind::Tesseract) return tesseract;
  std::unique_ptr<OcrEngine> primary;
  if (config.kind == OcrEngineKind::Paddle) {
    const char* pathEnv = std::getenv("PATH");
    auto paddle = std::make_unique<PaddleCliOcrEngine>(
        resolvePaddleOcr(appDir, pathEnv ? pathEnv : "",
                         currentOcrPlatform(), config.paddleExe,
                         config.paddleModelDir),
        config.languages);
    paddle->setTimeoutMs(config.timeoutMs);
    paddle->setCancelCheck(config.cancelCheck);
    primary = std::move(paddle);
  } else {
    CloudOcrConfig cloud = config.cloud;
    if (cloud.languages.empty()) cloud.languages = config.languages;
    primary = std::make_unique<CloudOcrEngine>(std::move(cloud),
                                               config.cloudTransport);
  }
  return std::make_unique<FallbackOcrEngine>(std::move(primary),
                                             std::move(tesseract));
}


// ---- 云端 OCR 多家契约（1.1.0）----
namespace {
// SHA-256（腾讯 TC3 签名 + 密钥混淆密钥流共用；core 零第三方依赖）。
struct Sha256 {
  uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                   0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
  uint64_t len = 0;
  uint8_t buf[64] = {};
  size_t buflen = 0;
  static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
  void block(const uint8_t* p) {
    static const uint32_t K[64] = {
      0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
      0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
      0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
      0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
      0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
      0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
      0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
      0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
      w[i] = (uint32_t(p[i*4]) << 24) | (uint32_t(p[i*4+1]) << 16) |
             (uint32_t(p[i*4+2]) << 8) | uint32_t(p[i*4+3]);
    for (int i = 16; i < 64; ++i) {
      uint32_t s0 = rotr(w[i-15],7) ^ rotr(w[i-15],18) ^ (w[i-15] >> 3);
      uint32_t s1 = rotr(w[i-2],17) ^ rotr(w[i-2],19) ^ (w[i-2] >> 10);
      w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
    for (int i = 0; i < 64; ++i) {
      uint32_t S1 = rotr(e,6) ^ rotr(e,11) ^ rotr(e,25);
      uint32_t ch = (e & f) ^ (~e & g);
      uint32_t t1 = hh + S1 + ch + K[i] + w[i];
      uint32_t S0 = rotr(a,2) ^ rotr(a,13) ^ rotr(a,22);
      uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = S0 + mj;
      hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
  }
  void update(const uint8_t* p, size_t n) {
    len += n;
    while (n) {
      size_t take = std::min(n, 64 - buflen);
      std::memcpy(buf + buflen, p, take);
      buflen += take; p += take; n -= take;
      if (buflen == 64) { block(buf); buflen = 0; }
    }
  }
  std::string finish() {  // 32 字节二进制摘要
    uint64_t bits = len * 8;
    uint8_t pad = 0x80;
    update(&pad, 1);
    uint8_t zero = 0;
    while (buflen != 56) update(&zero, 1);
    uint8_t lb[8];
    for (int i = 0; i < 8; ++i) lb[i] = uint8_t(bits >> (56 - 8 * i));
    // 直接喂长度块（不能再走 update 改 len 语义，buflen 已对齐）
    std::memcpy(buf + 56, lb, 8);
    block(buf);
    std::string out;
    for (uint32_t v : h)
      for (int i = 3; i >= 0; --i) out += char((v >> (8 * i)) & 0xFF);
    return out;
  }
};
std::string sha256Raw(const std::string& s) {
  Sha256 h;
  h.update(reinterpret_cast<const uint8_t*>(s.data()), s.size());
  return h.finish();
}
std::string hexOf(const std::string& raw) {
  static const char* kHex = "0123456789abcdef";
  std::string out;
  for (unsigned char c : raw) { out += kHex[c >> 4]; out += kHex[c & 15]; }
  return out;
}
std::string sha256Hex(const std::string& s) { return hexOf(sha256Raw(s)); }
std::string hmacSha256Raw(const std::string& key, const std::string& msg) {
  std::string k = key.size() > 64 ? sha256Raw(key) : key;
  k.resize(64, '\0');
  std::string inner, outer;
  for (char c : k) { inner += char(c ^ 0x36); outer += char(c ^ 0x5c); }
  return sha256Raw(outer + sha256Raw(inner + msg));
}
std::string urlEncode(const std::string& s) {
  static const char* kHex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
      out += char(c);
    else { out += '%'; out += kHex[c >> 4]; out += kHex[c & 15]; }
  }
  return out;
}
std::string headerValue(const CloudHttpResponse& resp, const std::string& name) {
  std::string want = toLower(name);
  for (auto& kv : resp.headers)
    if (toLower(kv.first) == want) return trim(kv.second);
  return "";
}
long long parseLongLong(const std::string& s, long long fallback = -1) {
  if (s.empty()) return fallback;
  char* end = nullptr;
  long long v = std::strtoll(s.c_str(), &end, 10);
  return end != s.c_str() ? v : fallback;
}
const JsonValue* jsonFind(const JsonValue* v, const char* key) {
  return v ? v->find(key) : nullptr;
}
std::string jsonStr(const JsonValue* v, const char* key) {
  const JsonValue* f = jsonFind(v, key);
  if (!f) return "";
  if (f->isString()) return f->stringValue;
  if (f->isNumber()) return formatJsNumber(f->numberValue);
  return "";
}
long long jsonInt(const JsonValue* v, const char* key, long long fb = -1) {
  const JsonValue* f = jsonFind(v, key);
  if (!f) return fb;
  if (f->isNumber()) return static_cast<long long>(f->numberValue);
  if (f->isString()) return parseLongLong(f->stringValue, fb);
  return fb;
}
std::string providerId(const CloudOcrConfig& c) {
  std::string id = toLower(trim(c.provider));
  return id.empty() ? "generic" : id;
}
std::string endpointOf(const CloudOcrConfig& c) {
  std::string ep = trim(c.endpoint);
  if (!ep.empty()) return ep;
  const CloudOcrProviderInfo* info = cloudOcrProviderInfo(providerId(c));
  return info ? info->defaultEndpoint : "";
}
// 端点 URL 拆解（批A：https 强制 + 腾讯 host 动态解析共用）。
// scheme/host 大小写不敏感；authority 去 userinfo（http://localhost@evil
// 的真实 host 是 evil，不能被 localhost 字样骗过），保留端口。
struct EndpointParts {
  std::string scheme;     // 小写
  std::string authority;  // 小写 host[:port]（IPv6 带 []）
  std::string host;       // 小写 host（IPv6 去 []）
  std::string path = "/"; // 规范 URI 路径（腾讯签名用）
  std::string query;      // 查询串（不含 ?）
};
bool parseEndpoint(const std::string& ep, EndpointParts* out) {
  size_t sep = ep.find("://");
  if (sep == std::string::npos || sep == 0) return false;
  out->scheme = toLower(ep.substr(0, sep));
  std::string rest = ep.substr(sep + 3);
  size_t end = rest.find_first_of("/?#");
  std::string authority = rest.substr(0, end);
  if (end != std::string::npos && rest[end] == '/') {
    size_t q = rest.find_first_of("?#", end);
    out->path = rest.substr(end, q == std::string::npos
                                      ? std::string::npos : q - end);
    if (out->path.empty()) out->path = "/";
    if (q != std::string::npos && rest[q] == '?') {
      size_t frag = rest.find('#', q);
      out->query = rest.substr(q + 1, frag == std::string::npos
                                          ? std::string::npos
                                          : frag - q - 1);
    }
  } else if (end != std::string::npos && rest[end] == '?') {
    size_t frag = rest.find('#', end);
    out->query = rest.substr(end + 1, frag == std::string::npos
                                          ? std::string::npos
                                          : frag - end - 1);
  }
  size_t at = authority.rfind('@');
  if (at != std::string::npos) authority = authority.substr(at + 1);
  if (authority.empty()) return false;
  out->authority = toLower(authority);
  if (!out->authority.empty() && out->authority[0] == '[') {
    size_t close = out->authority.find(']');
    if (close == std::string::npos) return false;
    out->host = out->authority.substr(1, close - 1);
  } else {
    out->host = out->authority.substr(0, out->authority.find(':'));
  }
  return !out->host.empty();
}
bool isLoopbackHost(const std::string& host) {
  return host == "localhost" || host == "127.0.0.1" || host == "::1";
}
// UTC 日期 YYYY-MM-DD（腾讯签名 credential scope 用），纯算术不依赖时区库。
std::string utcDateOf(long long epochSec) {
  long long days = epochSec / 86400;
  if (epochSec < 0 && epochSec % 86400) --days;
  // civil_from_days（Howard Hinnant 算法）
  long long z = days + 719468;
  long long era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = static_cast<unsigned>(z - era * 146097);
  unsigned yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;
  long long y = static_cast<long long>(yoe) + era * 400;
  unsigned doy = doe - (365*yoe + yoe/4 - yoe/100);
  unsigned mp = (5*doy + 2)/153;
  unsigned d = doy - (153*mp+2)/5 + 1;
  unsigned m = mp < 10 ? mp + 3 : mp - 9;
  y += (m <= 2);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%04lld-%02u-%02u", y, m, d);
  return buf;
}
CloudOcrStatus baseStatus(const CloudHttpResponse& resp) {
  CloudOcrStatus st;
  st.httpStatus = resp.status;
  st.quotaRemaining = parseLongLong(headerValue(resp, "x-ratelimit-remaining"));
  if (st.quotaRemaining < 0)
    st.quotaRemaining = parseLongLong(headerValue(resp, "x-quota-remaining"));
  st.quotaTotal = parseLongLong(headerValue(resp, "x-ratelimit-limit"));
  st.retryAfterSec = static_cast<int>(
      parseLongLong(headerValue(resp, "retry-after"), -1));
  st.requestId = headerValue(resp, "x-request-id");
  return st;
}
void classifyHttp(CloudOcrStatus* st, const CloudHttpResponse& resp) {
  if (resp.status == 0) {
    st->state = CloudOcrState::NetworkError;
    st->messageZh = "云端识别网络不通" +
        (resp.error.empty() ? std::string("（无响应）") : "：" + resp.error) +
        "；可检查网络后重试，或改用本地识别。";
  } else if (resp.status == 401 || resp.status == 403) {
    st->state = CloudOcrState::AuthFailed;
    st->messageZh = "云端识别鉴权失败（HTTP " + std::to_string(resp.status) +
                    "）：密钥可能填错、过期或无此接口权限，请在设置里核对。";
  } else if (resp.status == 402) {
    st->state = CloudOcrState::QuotaExceeded;
    st->messageZh = "云端识别额度不足/欠费（HTTP 402），请充值或改用本地识别。";
  } else if (resp.status == 429) {
    st->state = CloudOcrState::RateLimited;
    st->messageZh = "云端识别被限流（HTTP 429）" +
        (st->retryAfterSec >= 0
             ? "，约 " + std::to_string(st->retryAfterSec) + " 秒后可重试。"
             : "，请稍后重试。");
  } else if (resp.status >= 500) {
    st->state = CloudOcrState::ServerError;
    st->messageZh = "云端识别服务异常（HTTP " + std::to_string(resp.status) +
                    "），请稍后重试或改用本地识别。";
  } else if (resp.status >= 400) {
    st->state = CloudOcrState::BadRequest;
    st->messageZh = "云端识别请求被拒（HTTP " + std::to_string(resp.status) +
                    "）：图片或参数可能不合接口要求。";
  }
}
}  // namespace

std::string base64Encode(const uint8_t* data, size_t size) {
  static const char* kB64 =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (size_t i = 0; i < size; i += 3) {
    uint32_t v = uint32_t(data[i]) << 16;
    if (i + 1 < size) v |= uint32_t(data[i + 1]) << 8;
    if (i + 2 < size) v |= data[i + 2];
    out += kB64[(v >> 18) & 63];
    out += kB64[(v >> 12) & 63];
    out += i + 1 < size ? kB64[(v >> 6) & 63] : '=';
    out += i + 2 < size ? kB64[v & 63] : '=';
  }
  return out;
}

std::vector<CloudOcrProviderInfo> cloudOcrProviders() {
  return {
      {"generic", "通用端点（自建/中转）", "", false, false,
       "Bearer 密钥（端点必填）"},
      {"baidu", "百度 OCR（通用文字识别）",
       "https://aip.baidubce.com/rest/2.0/ocr/v1/general_basic", true, false,
       "API Key（另填 Secret Key）"},
      {"tencent", "腾讯云 OCR（通用印刷体）",
       "https://ocr.tencentcloudapi.com", true, false,
       "SecretId（另填 SecretKey）"},
      {"google", "Google Cloud Vision",
       "https://vision.googleapis.com/v1/images:annotate", false, false,
       "API Key"},
      {"openai", "OpenAI 兼容视觉模型",
       "https://api.openai.com/v1/chat/completions", false, true,
       "API Key（另填视觉模型名）"},
  };
}
const CloudOcrProviderInfo* cloudOcrProviderInfo(const std::string& id) {
  static const std::vector<CloudOcrProviderInfo> kProviders =
      cloudOcrProviders();
  std::string want = toLower(trim(id));
  for (const auto& p : kProviders)
    if (p.id == want) return &p;
  return nullptr;
}
std::string cloudOcrConfigError(const CloudOcrConfig& config) {
  const std::string id = providerId(config);
  const CloudOcrProviderInfo* info = cloudOcrProviderInfo(id);
  if (!info) return "云端识别服务商不认识：" + id + "（可选 generic/baidu/tencent/google/openai）。";
  const std::string ep = endpointOf(config);
  if (ep.empty())
    return "云端识别未配置端点（帮助→OCR 引擎设置填写后可用）。";
  // 强制 https（密钥/图片不走明文）；本机调试 http://localhost 放行。
  EndpointParts parts;
  if (!parseEndpoint(ep, &parts) ||
      (parts.scheme != "https" &&
       !(parts.scheme == "http" && isLoopbackHost(parts.host))))
    return "云端识别端点不合法（须以 https:// 开头，本机调试可用 "
           "http://localhost）。";
  if (trim(config.apiKey).empty())
    return "云端识别未填写密钥（" + info->keyHintZh + "）。";
  if (info->needsSecretKey && trim(config.secretKey).empty())
    return "云端识别未填写 Secret Key（" + info->nameZh + " 需要两把密钥）。";
  if (info->needsModel && trim(config.model).empty())
    return "云端识别未填写视觉模型名（如 gpt-4o-mini）。";
  return "";
}
const char* cloudOcrStateName(CloudOcrState s) {
  switch (s) {
    case CloudOcrState::Ok: return "ok";
    case CloudOcrState::EmptyText: return "empty_text";
    case CloudOcrState::AuthFailed: return "auth_failed";
    case CloudOcrState::QuotaExceeded: return "quota_exceeded";
    case CloudOcrState::RateLimited: return "rate_limited";
    case CloudOcrState::BadRequest: return "bad_request";
    case CloudOcrState::ServerError: return "server_error";
    case CloudOcrState::NetworkError: return "network_error";
    case CloudOcrState::NotConfigured: return "not_configured";
    case CloudOcrState::UnknownError: return "unknown_error";
  }
  return "unknown_error";
}

CloudHttpRequest buildBaiduTokenRequest(const CloudOcrConfig& config) {
  CloudHttpRequest r;
  r.method = "POST";
  // 凭证放 POST body，不进 URL（URL 会进代理/服务端日志与历史记录）。
  // 调用方 transport 按 CloudHttpRequest.body 发送，无需适配。
  r.url = "https://aip.baidubce.com/oauth/2.0/token";
  r.body = "grant_type=client_credentials&client_id=" +
           urlEncode(trim(config.apiKey)) +
           "&client_secret=" + urlEncode(trim(config.secretKey));
  r.headers = {{"Content-Type", "application/x-www-form-urlencoded"},
               {"Accept", "application/json"}};
  return r;
}
std::string parseBaiduTokenResponse(const CloudHttpResponse& resp,
                                    CloudOcrStatus* status) {
  CloudOcrStatus st = baseStatus(resp);
  auto parsed = parseJson(resp.body);
  const JsonValue* root = parsed ? &*parsed : nullptr;
  std::string token = jsonStr(root, "access_token");
  if (!token.empty() && resp.status >= 200 && resp.status < 300) {
    st.state = CloudOcrState::Ok;
    st.ok = true;
    st.messageZh = "百度 OCR 鉴权成功（access_token 已获取）。";
    if (status) *status = st;
    return token;
  }
  std::string code = jsonStr(root, "error");
  std::string desc = jsonStr(root, "error_description");
  st.errorCode = code;
  if (resp.status == 0 || resp.status >= 500) {
    classifyHttp(&st, resp);
  } else {
    st.state = CloudOcrState::AuthFailed;
    st.messageZh = "百度 OCR 鉴权失败" +
        (code.empty() ? "" : "（" + code + "）") +
        (desc.empty() ? "：API Key / Secret Key 可能填错。" : "：" + desc);
  }
  if (status) *status = st;
  return "";
}

CloudHttpRequest buildCloudOcrRequest(const CloudOcrConfig& config,
                                      const std::string& imageBase64,
                                      const std::string& mimeType,
                                      const std::string& accessToken,
                                      long long nowEpochSec) {
  const std::string id = providerId(config);
  const std::string ep = endpointOf(config);
  CloudHttpRequest r;
  r.method = "POST";
  if (id == "baidu") {
    // 百度 general_basic：form 表单 image=<base64 urlencode>，token 走 query。
    r.url = ep + (ep.find('?') == std::string::npos ? "?" : "&") +
            "access_token=" + urlEncode(accessToken);
    r.headers = {{"Content-Type", "application/x-www-form-urlencoded"},
                 {"Accept", "application/json"}};
    r.body = "image=" + urlEncode(imageBase64) +
             "&language_type=CHN_ENG&detect_direction=true";
    return r;
  }
  if (id == "tencent") {
    // 腾讯云 OCR GeneralBasicOCR，TC3-HMAC-SHA256 签名（官方口径）。
    JsonValue body = JsonValue::makeObject(
        {{"ImageBase64", JsonValue(imageBase64)}});
    r.body = stringifyJson(body, -1);
    r.url = ep;
    // host 从端点动态解析（区域端点/自建代理端点签名才对得上）；
    // 解析不出才回落官方默认 host。canonical 与 Host 头同用此值。
    EndpointParts parts;
    const std::string host = parseEndpoint(ep, &parts)
                                 ? parts.authority
                                 : "ocr.tencentcloudapi.com";
    const std::string service = "ocr";
    const std::string date = utcDateOf(nowEpochSec);
    const std::string timestamp = std::to_string(nowEpochSec);
    const std::string canonicalHeaders =
        "content-type:application/json; charset=utf-8\nhost:" + host +
        "\nx-tc-action:generalbasicocr\n";
    const std::string signedHeaders = "content-type;host;x-tc-action";
    const std::string canonicalRequest =
        "POST\n" + parts.path + "\n" + parts.query + "\n" +
        canonicalHeaders + "\n" + signedHeaders + "\n" +
        sha256Hex(r.body);
    const std::string scope = date + "/" + service + "/tc3_request";
    const std::string stringToSign = "TC3-HMAC-SHA256\n" + timestamp + "\n" +
                                     scope + "\n" + sha256Hex(canonicalRequest);
    std::string kDate = hmacSha256Raw("TC3" + trim(config.secretKey), date);
    std::string kService = hmacSha256Raw(kDate, service);
    std::string kSigning = hmacSha256Raw(kService, "tc3_request");
    std::string signature = hexOf(hmacSha256Raw(kSigning, stringToSign));
    r.headers = {
        {"Content-Type", "application/json; charset=utf-8"},
        {"Host", host},
        {"X-TC-Action", "GeneralBasicOCR"},
        {"X-TC-Version", "2018-11-19"},
        {"X-TC-Timestamp", timestamp},
        {"X-TC-Region", trim(config.region).empty() ? "ap-guangzhou"
                                                    : trim(config.region)},
        {"Authorization",
         "TC3-HMAC-SHA256 Credential=" + trim(config.apiKey) + "/" + scope +
             ", SignedHeaders=" + signedHeaders + ", Signature=" + signature},
    };
    return r;
  }
  if (id == "google") {
    JsonValue feature = JsonValue::makeObject(
        {{"type", JsonValue("DOCUMENT_TEXT_DETECTION")}});
    JsonValue image = JsonValue::makeObject(
        {{"content", JsonValue(imageBase64)}});
    JsonValue req = JsonValue::makeObject(
        {{"image", image},
         {"features", JsonValue::makeArray({feature})}});
    JsonValue body = JsonValue::makeObject(
        {{"requests", JsonValue::makeArray({req})}});
    r.url = ep;
    r.headers = {{"Content-Type", "application/json"},
                 {"X-Goog-Api-Key", trim(config.apiKey)}};
    r.body = stringifyJson(body, -1);
    return r;
  }
  if (id == "openai") {
    // OpenAI 兼容 chat/completions 视觉：data URL 图片 + 只回歌词文本指令。
    std::string mime = mimeType.empty() ? "image/png" : mimeType;
    JsonValue imgUrl = JsonValue::makeObject(
        {{"url", JsonValue("data:" + mime + ";base64," + imageBase64)}});
    JsonValue partImg = JsonValue::makeObject(
        {{"type", JsonValue("image_url")}, {"image_url", imgUrl}});
    JsonValue partText = JsonValue::makeObject(
        {{"type", JsonValue("text")},
         {"text", JsonValue("识别图片中的全部文字，按行输出纯文本，"
                            "不要解释、不要 Markdown。")}});
    JsonValue msg = JsonValue::makeObject(
        {{"role", JsonValue("user")},
         {"content", JsonValue::makeArray({partText, partImg})}});
    JsonValue body = JsonValue::makeObject(
        {{"model", JsonValue(trim(config.model))},
         {"messages", JsonValue::makeArray({msg})},
         {"temperature", JsonValue(0)}});
    r.url = ep;
    r.headers = {{"Content-Type", "application/json"},
                 {"Authorization", "Bearer " + trim(config.apiKey)}};
    r.body = stringifyJson(body, -1);
    return r;
  }
  // generic：既有契约 {model,languages,image_base64,mime_type} + Bearer。
  JsonValue body = JsonValue::makeObject(
      {{"model", JsonValue(trim(config.model))},
       {"languages", JsonValue(config.languages)},
       {"image_base64", JsonValue(imageBase64)},
       {"mime_type", JsonValue(mimeType.empty() ? "image/png" : mimeType)}});
  r.url = ep;
  r.headers = {{"Content-Type", "application/json"},
               {"Authorization", "Bearer " + trim(config.apiKey)}};
  r.body = stringifyJson(body, -1);
  return r;
}

CloudOcrStatus parseCloudOcrResponse(const CloudOcrConfig& config,
                                     const CloudHttpResponse& resp) {
  const std::string id = providerId(config);
  CloudOcrStatus st = baseStatus(resp);
  auto parsed = parseJson(resp.body);
  const JsonValue* root = parsed ? &*parsed : nullptr;
  auto finishOk = [&](std::string text) {
    st.text = trim(text);
    if (st.text.empty()) {
      st.state = CloudOcrState::EmptyText;
      st.ok = false;
      st.messageZh = ocrNoTextNotice();
    } else {
      st.state = CloudOcrState::Ok;
      st.ok = true;
      st.messageZh = "云端识别成功。";
      if (st.quotaRemaining >= 0)
        st.messageZh += "剩余额度约 " + std::to_string(st.quotaRemaining) + "。";
    }
    return st;
  };
  // 体内额度字段（通用/OpenAI 兼容中转常见），头已取到则不覆盖。
  if (st.quotaRemaining < 0)
    st.quotaRemaining = jsonInt(root, "quota_remaining");
  if (st.quotaRemaining < 0) {
    const JsonValue* usage = jsonFind(root, "usage");
    st.quotaRemaining = jsonInt(usage, "quota_remaining");
  }
  if (id == "baidu") {
    st.requestId = jsonStr(root, "log_id");
    long long code = jsonInt(root, "error_code", 0);
    if (code != 0) {
      st.errorCode = std::to_string(code);
      std::string msg = jsonStr(root, "error_msg");
      // 百度错误码口径：17 每日限额、18 QPS、19 总限额、110/111 token
      // 无效/过期、216201 图片格式、216202 图片大小、282000 内部错误。
      if (code == 17 || code == 19) st.state = CloudOcrState::QuotaExceeded;
      else if (code == 18) st.state = CloudOcrState::RateLimited;
      else if (code == 110 || code == 111 || code == 100)
        st.state = CloudOcrState::AuthFailed;
      else if (code >= 216200 && code < 217000)
        st.state = CloudOcrState::BadRequest;
      else if (code == 282000) st.state = CloudOcrState::ServerError;
      else st.state = CloudOcrState::UnknownError;
      st.messageZh = "百度 OCR 识别失败（error_code=" + std::to_string(code) +
                     (msg.empty() ? "" : " " + msg) + "）。";
      if (st.state == CloudOcrState::QuotaExceeded)
        st.messageZh += "额度可能已用尽，请查百度智能云控制台或改用本地识别。";
      return st;
    }
    std::string text;
    const JsonValue* words = jsonFind(root, "words_result");
    if (words && words->isArray())
      for (const auto& w : words->arrayValue) {
        std::string line = jsonStr(&w, "words");
        if (!line.empty()) { if (!text.empty()) text += "\n"; text += line; }
      }
    if (resp.status == 0 || resp.status >= 400) { classifyHttp(&st, resp); return st; }
    return finishOk(text);
  }
  if (id == "tencent") {
    const JsonValue* response = jsonFind(root, "Response");
    st.requestId = jsonStr(response, "RequestId");
    const JsonValue* err = jsonFind(response, "Error");
    if (err && err->isObject()) {
      st.errorCode = jsonStr(err, "Code");
      std::string msg = jsonStr(err, "Message");
      const std::string& c = st.errorCode;
      if (c.rfind("AuthFailure", 0) == 0 || c.rfind("Unauthorized", 0) == 0)
        st.state = CloudOcrState::AuthFailed;
      else if (c.find("LimitExceeded") != std::string::npos ||
               c.find("Quota") != std::string::npos)
        st.state = CloudOcrState::QuotaExceeded;
      else if (c.find("RequestLimitExceeded") != std::string::npos)
        st.state = CloudOcrState::RateLimited;
      else if (c.rfind("InvalidParameter", 0) == 0)
        st.state = CloudOcrState::BadRequest;
      else if (c.rfind("InternalError", 0) == 0)
        st.state = CloudOcrState::ServerError;
      else st.state = CloudOcrState::UnknownError;
      // LimitExceeded 既可能是额度也可能是频率：腾讯口径
      // LimitExceeded.* 多为资源包/额度，RequestLimitExceeded 为频率。
      if (c.rfind("RequestLimitExceeded", 0) == 0)
        st.state = CloudOcrState::RateLimited;
      st.messageZh = "腾讯云 OCR 识别失败（" + c +
                     (msg.empty() ? "" : "：" + msg) + "）。";
      return st;
    }
    // N5：响应形状不对（无 Response/TextDetections 或非数组）显式
    // 报错，不再静默当空文本（与真空识别 EmptyText 区分）。
    const JsonValue* dets = jsonFind(response, "TextDetections");
    if (!response || !response->isObject() || !dets || !dets->isArray()) {
      if (resp.status == 0 || resp.status >= 400) {
        classifyHttp(&st, resp);
        return st;
      }
      st.state = CloudOcrState::UnknownError;
      st.ok = false;
      st.messageZh =
          "腾讯云 OCR 响应无法解析（缺少 Response/TextDetections），"
          "请检查端点与服务状态后重试。";
      return st;
    }
    std::string text;
    if (dets && dets->isArray())
      for (const auto& d : dets->arrayValue) {
        std::string line = jsonStr(&d, "DetectedText");
        if (!line.empty()) { if (!text.empty()) text += "\n"; text += line; }
      }
    if (resp.status == 0 || resp.status >= 400) { classifyHttp(&st, resp); return st; }
    return finishOk(text);
  }
  if (id == "google") {
    const JsonValue* err = jsonFind(root, "error");
    const JsonValue* responses = jsonFind(root, "responses");
    const JsonValue* first =
        (responses && responses->isArray() && !responses->arrayValue.empty())
            ? &responses->arrayValue[0] : nullptr;
    if (!err && first) err = jsonFind(first, "error");
    if (err && err->isObject()) {
      st.errorCode = jsonStr(err, "status");
      if (st.errorCode.empty()) st.errorCode = jsonStr(err, "code");
      std::string msg = jsonStr(err, "message");
      if (st.errorCode == "RESOURCE_EXHAUSTED")
        st.state = CloudOcrState::QuotaExceeded;
      else if (st.errorCode == "UNAUTHENTICATED" ||
               st.errorCode == "PERMISSION_DENIED")
        st.state = CloudOcrState::AuthFailed;
      else if (st.errorCode == "INVALID_ARGUMENT")
        st.state = CloudOcrState::BadRequest;
      else if (resp.status >= 500) st.state = CloudOcrState::ServerError;
      else st.state = CloudOcrState::UnknownError;
      st.messageZh = "Google Vision 识别失败（" + st.errorCode +
                     (msg.empty() ? "" : "：" + msg) + "）。";
      return st;
    }
    std::string text;
    const JsonValue* full = jsonFind(first, "fullTextAnnotation");
    text = jsonStr(full, "text");
    if (text.empty()) {
      const JsonValue* ann = jsonFind(first, "textAnnotations");
      if (ann && ann->isArray() && !ann->arrayValue.empty())
        text = jsonStr(&ann->arrayValue[0], "description");
    }
    if (resp.status == 0 || resp.status >= 400) { classifyHttp(&st, resp); return st; }
    return finishOk(text);
  }
  // openai / generic 共用错误形状 {error:{message,type,code}} 与文本形状。
  const JsonValue* err = jsonFind(root, "error");
  if (err && (err->isObject() || err->isString())) {
    std::string msg = err->isString() ? err->stringValue : jsonStr(err, "message");
    st.errorCode = err->isObject() ? jsonStr(err, "code") : "";
    if (st.errorCode.empty() && err->isObject())
      st.errorCode = jsonStr(err, "type");
    if (st.errorCode == "insufficient_quota" ||
        msg.find("quota") != std::string::npos)
      st.state = CloudOcrState::QuotaExceeded;
    else if (resp.status == 401 || resp.status == 403 ||
             st.errorCode == "invalid_api_key")
      st.state = CloudOcrState::AuthFailed;
    else if (resp.status == 429) st.state = CloudOcrState::RateLimited;
    else if (resp.status >= 500) st.state = CloudOcrState::ServerError;
    else if (resp.status >= 400) st.state = CloudOcrState::BadRequest;
    else st.state = CloudOcrState::UnknownError;
    st.messageZh = "云端识别失败" +
        (st.errorCode.empty() ? "" : "（" + st.errorCode + "）") +
        (msg.empty() ? "。" : "：" + msg);
    return st;
  }
  if (resp.status == 0 || resp.status >= 400) { classifyHttp(&st, resp); return st; }
  std::string text = jsonStr(root, "text");
  if (text.empty()) {
    const JsonValue* choices = jsonFind(root, "choices");
    if (choices && choices->isArray() && !choices->arrayValue.empty()) {
      const JsonValue* message = jsonFind(&choices->arrayValue[0], "message");
      text = jsonStr(message, "content");
    }
  }
  return finishOk(text);
}

namespace {
// 1x1 透明 PNG（连接测试真发识别用）。
const char* kTinyPngBase64 =
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8Xw8AAwMCAO+ip1sAAAAASUVORK5CYII=";
CloudOcrStatus notConfigured(const std::string& why) {
  CloudOcrStatus st;
  st.state = CloudOcrState::NotConfigured;
  st.messageZh = why;
  return st;
}
// 编排：校验配置 -> 百度换 token -> 发请求 -> 解析。test=true 时
// OpenAI 兼容改走 GET /models 且成功文案为连接成功。
CloudOcrStatus runCloud(const CloudOcrConfig& config,
                        const std::string& imageBase64,
                        const std::string& mimeType,
                        const CloudHttpTransport& transport,
                        long long nowEpochSec, bool test) {
  std::string cfgErr = cloudOcrConfigError(config);
  if (!cfgErr.empty()) return notConfigured(cfgErr);
  if (!transport)
    return notConfigured("云端识别传输未接线（app 未注入 HTTP 发送器）。");
  std::string token;
  if (providerId(config) == "baidu") {
    CloudHttpResponse tokResp = transport(buildBaiduTokenRequest(config));
    CloudOcrStatus tokStatus;
    token = parseBaiduTokenResponse(tokResp, &tokStatus);
    if (token.empty()) return tokStatus;
  }
  CloudHttpRequest req =
      test ? buildCloudOcrTestRequest(config, token, nowEpochSec)
           : buildCloudOcrRequest(config, imageBase64, mimeType, token,
                                  nowEpochSec);
  CloudHttpResponse resp = transport(req);
  if (test && providerId(config) == "openai") {
    CloudOcrStatus st = baseStatus(resp);
    if (resp.status >= 200 && resp.status < 300) {
      st.state = CloudOcrState::Ok;
      st.ok = true;
      st.messageZh = "连接成功：端点可达、密钥有效（模型列表已返回；"
                     "识别额度以服务商控制台为准）。";
      if (st.quotaRemaining >= 0)
        st.messageZh += "剩余额度约 " + std::to_string(st.quotaRemaining) + "。";
      return st;
    }
    auto parsed = parseJson(resp.body);
    const JsonValue* root = parsed ? &*parsed : nullptr;
    const JsonValue* err = jsonFind(root, "error");
    if (err && err->isObject()) {
      st.errorCode = jsonStr(err, "code");
      std::string msg = jsonStr(err, "message");
      classifyHttp(&st, resp);
      if (!msg.empty()) st.messageZh += "（" + msg + "）";
      return st;
    }
    classifyHttp(&st, resp);
    return st;
  }
  CloudOcrStatus st = parseCloudOcrResponse(config, resp);
  if (test) {
    // 测试图无文字：EmptyText 说明链路通（鉴权/额度/网络都过），
    // 对连接测试而言是成功，文案如实说明耗了 1 次识别。
    if (st.state == CloudOcrState::EmptyText) {
      st.state = CloudOcrState::Ok;
      st.ok = true;
      st.messageZh = "连接成功：鉴权与接口正常（测试图无文字，"
                     "本次消耗 1 次识别额度）。";
      if (st.quotaRemaining >= 0)
        st.messageZh += "剩余额度约 " + std::to_string(st.quotaRemaining) + "。";
    } else if (st.state == CloudOcrState::Ok) {
      st.messageZh = "连接成功：鉴权与接口正常（本次消耗 1 次识别额度）。";
    }
  }
  return st;
}
}  // namespace

CloudHttpRequest buildCloudOcrTestRequest(const CloudOcrConfig& config,
                                          const std::string& accessToken,
                                          long long nowEpochSec) {
  if (providerId(config) == "openai") {
    // GET {base}/models：端点若以 /chat/completions 结尾则替换尾段。
    std::string ep = endpointOf(config);
    const std::string suffix = "/chat/completions";
    if (ep.size() > suffix.size() &&
        ep.compare(ep.size() - suffix.size(), suffix.size(), suffix) == 0)
      ep = ep.substr(0, ep.size() - suffix.size()) + "/models";
    CloudHttpRequest r;
    r.method = "GET";
    r.url = ep;
    r.headers = {{"Authorization", "Bearer " + trim(config.apiKey)},
                 {"Accept", "application/json"}};
    return r;
  }
  return buildCloudOcrRequest(config, kTinyPngBase64, "image/png",
                              accessToken, nowEpochSec);
}
CloudOcrStatus testCloudOcrConnection(const CloudOcrConfig& config,
                                      const CloudHttpTransport& transport,
                                      long long nowEpochSec) {
  return runCloud(config, kTinyPngBase64, "image/png", transport,
                  nowEpochSec, true);
}
CloudOcrStatus recognizeCloudOcr(const CloudOcrConfig& config,
                                 const std::vector<uint8_t>& imageBytes,
                                 const std::string& mimeType,
                                 const CloudHttpTransport& transport,
                                 long long nowEpochSec) {
  return runCloud(config, base64Encode(imageBytes.data(), imageBytes.size()),
                  mimeType, transport, nowEpochSec, false);
}

// ---- 密钥混淆存储（回退方案，非加密，见 import.hpp 说明）----
namespace {
std::string secretKeystream(const std::string& deviceSalt, size_t n) {
  std::string out;
  uint32_t counter = 0;
  while (out.size() < n) {
    out += sha256Raw("pro-pages-tool-secret-v1|" + deviceSalt + "|" +
                     std::to_string(counter++));
  }
  out.resize(n);
  return out;
}
bool base64Decode(const std::string& s, std::string* out) {
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  std::string clean;
  for (char c : s)
    if (!std::isspace(static_cast<unsigned char>(c))) clean += c;
  if (clean.empty() || clean.size() % 4) return false;
  out->clear();
  for (size_t i = 0; i < clean.size(); i += 4) {
    int pad = 0;
    uint32_t v = 0;
    for (int k = 0; k < 4; ++k) {
      char c = clean[i + k];
      if (c == '=') { ++pad; v <<= 6; }
      else {
        int d = val(c);
        if (d < 0 || pad) return false;
        v = (v << 6) | uint32_t(d);
      }
    }
    if (pad > 2) return false;
    out->push_back(char((v >> 16) & 0xFF));
    if (pad < 2) out->push_back(char((v >> 8) & 0xFF));
    if (pad < 1) out->push_back(char(v & 0xFF));
  }
  return true;
}
}  // namespace
bool isStoredSecretEncoded(const std::string& stored) {
  return stored.rfind("obf1:", 0) == 0;
}
std::string encodeStoredSecret(const std::string& secret,
                               const std::string& deviceSalt) {
  if (secret.empty()) return "";
  std::string ks = secretKeystream(deviceSalt, secret.size());
  std::string xored = secret;
  for (size_t i = 0; i < xored.size(); ++i) xored[i] = char(xored[i] ^ ks[i]);
  return "obf1:" + base64Encode(
      reinterpret_cast<const uint8_t*>(xored.data()), xored.size());
}
std::string decodeStoredSecret(const std::string& stored,
                               const std::string& deviceSalt) {
  if (!isStoredSecretEncoded(stored)) return "";
  std::string raw;
  if (!base64Decode(stored.substr(5), &raw)) return "";
  std::string ks = secretKeystream(deviceSalt, raw.size());
  for (size_t i = 0; i < raw.size(); ++i) raw[i] = char(raw[i] ^ ks[i]);
  return raw;
}
std::string redactSecretForLog(const std::string& secret) {
  if (secret.size() <= 6) return "***";
  return secret.substr(0, 2) + "***" + secret.substr(secret.size() - 2);
}

std::string TesseractCliOcrEngine::resolvedExePath() const {
  if (hasResolution_)
    return resolution_.found && fileExecutable(resolution_.exePath)
               ? resolution_.exePath
               : "";
  if (!exePath_.empty())
    return fileExecutable(exePath_) ? exePath_ : "";
  const char* pathEnv = std::getenv("PATH");
  return findInPathEnv(pathEnv ? pathEnv : "", currentOcrPlatform());
}
bool TesseractCliOcrEngine::available() const {
  if (resolvedExePath().empty()) return false;
  if (hasResolution_) return resolution_.usable;
  // 显式 tessdataDir 时预检语言包，缺包不假装可用。
  return missingOcrLanguages(tessdataDir_, languages_).empty();
}
std::string TesseractCliOcrEngine::unavailableReason() const {
  if (available()) return "";
  if (hasResolution_ && !resolution_.notice.empty()) return resolution_.notice;
  std::vector<std::string> missing =
      missingOcrLanguages(tessdataDir_, languages_);
  if (!resolvedExePath().empty() && !missing.empty())
    return ocrLanguagePackMissingNotice(missing);
  return std::string(ocrUnavailableNotice()) +
         (exePath_.empty() ? "（PATH 中未找到 tesseract）"
                           : "（指定路径不可执行：" + exePath_ + "）");
}
OcrResult TesseractCliOcrEngine::recognize(const std::string& imagePath) {
  OcrResult r;
  std::string exe = resolvedExePath();
  if (exe.empty() || !available()) { r.error = unavailableReason(); return r; }
  if (!fileExists(imagePath)) {
    r.error = "无法读取图片文件：" + imagePath;
    return r;
  }
  for (char c : languages_) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '+') {
      r.error = "OCR 语言参数不合法：" + languages_;
      return r;
    }
  }
  // 统一走 runCliProcess：Windows 亦有超时/取消杀进程（此前 _popen
  // 无超时，tesseract 卡死永久挂起）。参数直传不经 shell，路径含
  // 空格/引号不再需要拼引号。
  std::vector<std::string> args = {imagePath, "stdout", "-l", languages_,
                                   "--psm", "6"};
  if (!tessdataDir_.empty()) {
    args.push_back("--tessdata-dir");
    args.push_back(tessdataDir_);
  }
  // 系统 PATH 引擎语言包未预检，缺包多半在执行失败暴露；文案
  // Electron 打头 + 语言包提示（failureHint）。
  r = runCliOcr(exe, args, "OCR 引擎", timeoutMs_, cancelCheck_,
                "请确认图片格式与语言包 " + languages_ + " 已安装。");
  if (r.ok) r.engineUsed = "tesseract-cli";
  return r;
}

FileImportResult importImageFile(const std::string& path, OcrEngine* engine,
                             const ImportOptions& opt) {
  FileImportResult r;
  r.source = ImportSource::ImageOcr;
  if (!engine || !engine->available()) {
    r.error = engine ? engine->unavailableReason() : ocrUnavailableNotice();
    return r;
  }
  OcrResult ocr = engine->recognize(path);
  if (!ocr.ok) { r.error = ocr.error; return r; }
  r = finishImport(ocr.text, ImportSource::ImageOcr, opt,
                   /*defaultSheet=*/true);
  if (r.ok) {
    // Electron 原文：「识别成功，已过滤谱头、按段落分组。请在第 2 步校对。」
    bool sheet = opt.sheetFilterSet ? opt.sheetFilter : true;
    std::string note = sheet
                           ? "识别成功，已过滤谱头、按段落分组。请在第 2 步校对。"
                           : "识别成功，请在第 2 步校对。";
    // 引擎降级提示（如 Paddle/云端不可用改快速识别）排在最前，不埋没。
    if (!ocr.notice.empty()) note = ocr.notice + " " + note;
    r.notice = r.notice.empty() ? note : r.notice + " " + note;
  }
  return r;
}

// ---------------- PDF 内置最小提取 ----------------
const char* pdfUnavailableNotice() {
  return "PDF 文本提取不可用或该 PDF 没有文本层（可能是扫描图片版）。"
         "请改用图片识别（OCR）导入，或提供文本型 PDF / 歌词文本文件。";
}

namespace {
// ---- DEFLATE (RFC 1951) 解压，core 不依赖 zlib ----
struct BitReader {
  const uint8_t* data;
  size_t size;
  size_t pos = 0;
  uint32_t bitBuf = 0;
  int bitCnt = 0;
  bool getBits(int n, uint32_t* out) {
    while (bitCnt < n) {
      if (pos >= size) return false;
      bitBuf |= static_cast<uint32_t>(data[pos++]) << bitCnt;
      bitCnt += 8;
    }
    *out = bitBuf & ((n == 32) ? 0xFFFFFFFFu : ((1u << n) - 1));
    bitBuf >>= n;
    bitCnt -= n;
    return true;
  }
  void alignByte() {
    int drop = bitCnt % 8;
    bitBuf >>= drop;
    bitCnt -= drop;
  }
};
struct Huffman {
  uint16_t counts[16] = {};
  std::vector<uint16_t> symbols;
  bool build(const std::vector<uint8_t>& lengths) {
    std::memset(counts, 0, sizeof(counts));
    for (uint8_t l : lengths) {
      if (l > 15) return false;
      counts[l]++;
    }
    if (counts[0] == lengths.size()) return false;
    // 完整性校验（允许单符号特例）
    int left = 1;
    for (int len = 1; len <= 15; ++len) {
      left <<= 1;
      left -= counts[len];
      if (left < 0) return false;
    }
    uint16_t offs[16] = {};
    for (int len = 1; len < 15; ++len) offs[len + 1] = offs[len] + counts[len];
    symbols.assign(lengths.size() - counts[0], 0);
    for (size_t i = 0; i < lengths.size(); ++i)
      if (lengths[i]) symbols[offs[lengths[i]]++] = static_cast<uint16_t>(i);
    return true;
  }
  bool decode(BitReader& br, int* sym) const {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len) {
      uint32_t bit;
      if (!br.getBits(1, &bit)) return false;
      code |= static_cast<int>(bit);
      int count = counts[len];
      if (code - first < count) {
        *sym = symbols[static_cast<size_t>(index + (code - first))];
        return true;
      }
      index += count;
      first = (first + count) << 1;
      code <<= 1;
    }
    return false;
  }
};
bool inflateData(const uint8_t* data, size_t size, std::string* out) {
  static const uint16_t kLenBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15,
                                      17, 19, 23, 27, 31, 35, 43, 51, 59, 67,
                                      83, 99, 115, 131, 163, 195, 227, 258};
  static const uint8_t kLenExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2,
                                      2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const uint16_t kDistBase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49,
                                       65, 97, 129, 193, 257, 385, 513, 769,
                                       1025, 1537, 2049, 3073, 4097, 6145,
                                       8193, 12289, 16385, 24577};
  static const uint8_t kDistExtra[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5,
                                       5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11,
                                       11, 12, 12, 13, 13};
  const size_t kMaxOut = 64u * 1024 * 1024;
  BitReader br{data, size};
  out->clear();
  for (;;) {
    uint32_t bfinal, btype;
    if (!br.getBits(1, &bfinal) || !br.getBits(2, &btype)) return false;
    if (btype == 0) {
      br.alignByte();
      // 已读入 bitBuf 的整字节需先吐回：align 后 bitCnt 为 8 的倍数
      std::string pending;
      while (br.bitCnt >= 8) {
        pending += static_cast<char>(br.bitBuf & 0xFF);
        br.bitBuf >>= 8;
        br.bitCnt -= 8;
      }
      size_t start = br.pos - pending.size();
      if (start + 4 > size) return false;
      uint32_t len = data[start] | (data[start + 1] << 8);
      uint32_t nlen = data[start + 2] | (data[start + 3] << 8);
      if (len != (nlen ^ 0xFFFF) || len > size - start - 4) return false;
      // 无压缩块同样受 64MB 总上限（旧实现此处不查，stored 串可无限膨胀）。
      if (out->size() > kMaxOut || len > kMaxOut - out->size()) {
        out->clear();
        return false;
      }
      out->append(reinterpret_cast<const char*>(data + start + 4), len);
      br.pos = start + 4 + len;
      br.bitBuf = 0;
      br.bitCnt = 0;
    } else if (btype == 1 || btype == 2) {
      Huffman litHuff, distHuff;
      if (btype == 1) {
        std::vector<uint8_t> litLen(288), distLen(32, 5);
        for (int i = 0; i < 144; ++i) litLen[i] = 8;
        for (int i = 144; i < 256; ++i) litLen[i] = 9;
        for (int i = 256; i < 280; ++i) litLen[i] = 7;
        for (int i = 280; i < 288; ++i) litLen[i] = 8;
        if (!litHuff.build(litLen) || !distHuff.build(distLen)) return false;
      } else {
        uint32_t hlit, hdist, hclen;
        if (!br.getBits(5, &hlit) || !br.getBits(5, &hdist) ||
            !br.getBits(4, &hclen))
          return false;
        hlit += 257; hdist += 1; hclen += 4;
        if (hlit > 288 || hdist > 32) return false;
        static const uint8_t kOrder[] = {16, 17, 18, 0, 8, 7, 9, 6,
                                         10, 5, 11, 4, 12, 3, 13, 2,
                                         14, 1, 15};
        std::vector<uint8_t> codeLen(19, 0);
        for (uint32_t i = 0; i < hclen; ++i) {
          uint32_t v;
          if (!br.getBits(3, &v)) return false;
          codeLen[kOrder[i]] = static_cast<uint8_t>(v);
        }
        Huffman codeHuff;
        if (!codeHuff.build(codeLen)) return false;
        std::vector<uint8_t> lengths;
        lengths.reserve(hlit + hdist);
        while (lengths.size() < hlit + hdist) {
          int sym;
          if (!codeHuff.decode(br, &sym)) return false;
          if (sym < 16) {
            lengths.push_back(static_cast<uint8_t>(sym));
          } else if (sym == 16) {
            if (lengths.empty()) return false;
            uint32_t rep;
            if (!br.getBits(2, &rep)) return false;
            rep += 3;
            uint8_t prev = lengths.back();
            while (rep--) lengths.push_back(prev);
          } else if (sym == 17 || sym == 18) {
            uint32_t rep;
            if (!br.getBits(sym == 17 ? 3 : 7, &rep)) return false;
            rep += (sym == 17 ? 3 : 11);
            while (rep--) lengths.push_back(0);
          } else {
            return false;
          }
        }
        if (lengths.size() != hlit + hdist) return false;
        std::vector<uint8_t> litLen(lengths.begin(), lengths.begin() + hlit);
        std::vector<uint8_t> distLen(lengths.begin() + hlit, lengths.end());
        if (litLen[256] == 0) return false;
        if (!litHuff.build(litLen)) return false;
        // 距离码全零/单码时 build 可能失败：仅当实际用到才报错，先容忍
        if (!distHuff.build(distLen)) {
          std::vector<uint8_t> one(32, 0);
          one[0] = 1;
          if (!distHuff.build(one)) return false;
        }
      }
      for (;;) {
        int sym;
        if (!litHuff.decode(br, &sym)) return false;
        if (sym < 256) {
          out->push_back(static_cast<char>(sym));
        } else if (sym == 256) {
          break;
        } else {
          int idx = sym - 257;
          if (idx < 0 || idx >= 29) return false;
          uint32_t extra = 0;
          if (kLenExtra[idx] && !br.getBits(kLenExtra[idx], &extra))
            return false;
          uint32_t len = kLenBase[idx] + extra;
          int dsym;
          if (!distHuff.decode(br, &dsym) || dsym >= 30) return false;
          uint32_t dextra = 0;
          if (kDistExtra[dsym] && !br.getBits(kDistExtra[dsym], &dextra))
            return false;
          uint32_t dist = kDistBase[dsym] + dextra;
          if (dist > out->size()) return false;
          size_t from = out->size() - dist;
          for (uint32_t i = 0; i < len; ++i) out->push_back((*out)[from + i]);
        }
        if (out->size() > kMaxOut) { out->clear(); return false; }
      }
    } else {
      return false;
    }
    if (bfinal) break;
  }
  return true;
}
bool flateDecode(const std::string& raw, std::string* out) {
  const uint8_t* d = reinterpret_cast<const uint8_t*>(raw.data());
  // zlib 封装（FlateDecode 标准形态）：跳 2 字节头，忽略 Adler32 尾
  if (raw.size() > 2 && (d[0] & 0x0F) == 8 &&
      inflateData(d + 2, raw.size() - 2, out))
    return true;
  return inflateData(d, raw.size(), out);  // 裸 DEFLATE 兜底
}
}  // namespace
bool inflateRaw(const uint8_t* data, size_t size, std::string* out) {
  return inflateData(data, size, out);
}
namespace {

// ---- ToUnicode CMap ----
int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
std::string hexToBytes(const std::string& hex) {
  std::string digits;
  for (char c : hex)
    if (hexVal(c) >= 0) digits += c;
  if (digits.size() % 2) digits += '0';
  std::string out;
  for (size_t i = 0; i + 1 < digits.size(); i += 2)
    out += static_cast<char>(hexVal(digits[i]) * 16 + hexVal(digits[i + 1]));
  return out;
}
std::string utf16beToUtf8(const std::string& bytes) {
  std::string out;
  for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
    uint16_t u = static_cast<uint16_t>(
        (static_cast<uint8_t>(bytes[i]) << 8) |
        static_cast<uint8_t>(bytes[i + 1]));
    char32_t cp = u;
    if (u >= 0xD800 && u <= 0xDBFF && i + 3 < bytes.size()) {
      uint16_t lo = static_cast<uint16_t>(
          (static_cast<uint8_t>(bytes[i + 2]) << 8) |
          static_cast<uint8_t>(bytes[i + 3]));
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        cp = 0x10000 + ((static_cast<char32_t>(u - 0xD800) << 10) +
                        (lo - 0xDC00));
        i += 2;
      }
    }
    if (cp) out += encodeUtf8(cp);
  }
  return out;
}
// 收集 CMap 中全部 <...> 十六进制串（按出现顺序），供 bfchar/bfrange 解析。
std::vector<std::string> cmapHexTokens(const std::string& s, size_t begin,
                                       size_t end) {
  std::vector<std::string> toks;
  for (size_t i = begin; i < end;) {
    if (s[i] == '<' && i + 1 < end && s[i + 1] != '<') {
      size_t close = s.find('>', i);
      if (close == std::string::npos || close > end) break;
      toks.push_back(s.substr(i + 1, close - i - 1));
      i = close + 1;
    } else if (s[i] == '[' || s[i] == ']') {
      toks.push_back(std::string(1, s[i]));
      ++i;
    } else {
      ++i;
    }
  }
  return toks;
}
uint32_t hexToCode(const std::string& hex) {
  uint32_t v = 0;
  for (char c : hex) {
    int h = hexVal(c);
    if (h >= 0) v = (v << 4) | static_cast<uint32_t>(h);
  }
  return v;
}
void parseToUnicode(const std::string& cmap,
                    std::map<uint32_t, std::string>* map) {
  size_t pos = 0;
  while (true) {
    size_t bf = cmap.find("beginbfchar", pos);
    size_t br = cmap.find("beginbfrange", pos);
    if (bf == std::string::npos && br == std::string::npos) break;
    bool isChar = br == std::string::npos ||
                  (bf != std::string::npos && bf < br);
    size_t begin = isChar ? bf : br;
    size_t end = cmap.find(isChar ? "endbfchar" : "endbfrange", begin);
    if (end == std::string::npos) break;
    auto toks = cmapHexTokens(cmap, begin, end);
    if (isChar) {
      for (size_t i = 0; i + 1 < toks.size(); i += 2) {
        if (toks[i] == "[" || toks[i] == "]") continue;
        (*map)[hexToCode(toks[i])] = utf16beToUtf8(hexToBytes(toks[i + 1]));
      }
    } else {
      for (size_t i = 0; i < toks.size();) {
        if (i + 2 >= toks.size()) break;
        uint32_t lo = hexToCode(toks[i]);
        uint32_t hi = hexToCode(toks[i + 1]);
        if (toks[i + 2] == "[") {
          size_t j = i + 3;
          uint32_t code = lo;
          while (j < toks.size() && toks[j] != "]" && code <= hi) {
            (*map)[code++] = utf16beToUtf8(hexToBytes(toks[j++]));
          }
          i = j + 1;
        } else {
          std::string dst = hexToBytes(toks[i + 2]);
          for (uint32_t code = lo; code <= hi && code - lo < 65536; ++code) {
            (*map)[code] = utf16beToUtf8(dst);
            // 末字节递增（bfrange 标准语义）
            for (size_t k = dst.size(); k-- > 0;) {
              if (++dst[k] != 0) break;
            }
          }
          i += 3;
        }
      }
    }
    pos = end + 8;
  }
}

// ---- 内容流文本 ----
struct PdfStringState {
  const std::map<uint32_t, std::string>* cmap;
  // 当前字体是否已按资源字典确切解析：确切时信任其 ToUnicode；
  // 未确切（合并 CMap 兜底）时先走 ASCII 启发，避免英文行被中文
  // CMap 误解（空格 0x20 恰是某 CID 码时整行变乱码，样本实证）。
  bool fontKnown = false;
  const std::map<std::string, const std::map<uint32_t, std::string>*>* fonts =
      nullptr;
  const std::map<uint32_t, std::string>* fallbackCmap = nullptr;
  bool unmapped = false;
  double pageWidth = 0;  // /MediaBox 宽（分栏判定参考；0=未知按文本跨度估）
  int pageRotation = 0;  // 页 /Rotate（0/90/180/270，显示旋转）
};
std::string decodePdfString(const std::string& bytes, PdfStringState* st) {
  if (bytes.size() >= 2 && static_cast<uint8_t>(bytes[0]) == 0xFE &&
      static_cast<uint8_t>(bytes[1]) == 0xFF)
    return utf16beToUtf8(bytes.substr(2));
  if (!st->fontKnown && bytes.size() >= 2) {
    size_t printable = 0;
    bool alnum = false;
    for (unsigned char c : bytes) {
      if (c >= 0x20 && c <= 0x7E) ++printable;
      if (std::isalnum(c)) alnum = true;
    }
    if (alnum && printable * 5 >= bytes.size() * 4) {
      std::string out;
      for (unsigned char c : bytes) {
        if (c < 0x80) out += static_cast<char>(c);
        else out += encodeUtf8(c);
      }
      return out;
    }
  }
  const auto& cmap = *st->cmap;
  if (!cmap.empty() && bytes.size() >= 2 && bytes.size() % 2 == 0) {
    size_t mapped = 0;
    for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
      uint32_t code = (static_cast<uint8_t>(bytes[i]) << 8) |
                      static_cast<uint8_t>(bytes[i + 1]);
      if (cmap.count(code)) ++mapped;
    }
    if (mapped * 2 >= bytes.size() / 2) {  // 过半命中按双字节 CID 解
      std::string out;
      for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
        uint32_t code = (static_cast<uint8_t>(bytes[i]) << 8) |
                        static_cast<uint8_t>(bytes[i + 1]);
        auto it = cmap.find(code);
        if (it != cmap.end()) out += it->second;
        else st->unmapped = true;
      }
      return out;
    }
  }
  if (!cmap.empty()) {
    size_t mapped = 0;
    for (unsigned char c : bytes)
      if (cmap.count(c)) ++mapped;
    if (mapped > 0 && mapped * 2 >= bytes.size()) {
      std::string out;
      for (unsigned char c : bytes) {
        auto it = cmap.find(c);
        if (it != cmap.end()) out += it->second;
        else if (c < 0x80) out += static_cast<char>(c);
        else st->unmapped = true;
      }
      return out;
    }
  }
  std::string out;
  for (unsigned char c : bytes) {
    if (c == '\t') out += '\t';
    else if (c < 0x20 || c == 0x7F) {
      // 子集字体无 ToUnicode 时字形码常落在控制区（Illustrator
      // 歌谱实证：中文 CID 双字节、英文 gid 单字节全是小码）：
      // 这不是文本，绝不原样输出成方框；记未映射，质量门据此
      // 判定整份文本层不可用并转 OCR。
      st->unmapped = true;
      out += '\x01';  // 内部乱码标记，extract 质量门统计后拦截
    } else if (c < 0x80) out += static_cast<char>(c);
    else {
      out += encodeUtf8(c);  // Latin-1 近似
      st->unmapped = true;
    }
  }
  return out;
}

struct ContentToken {
  enum Kind { Str, Num, Arr, Other } kind = Other;
  std::string str;
  double num = 0;
  std::vector<ContentToken> arr;
};
// 文本宽度粗估（无字形宽度表）：CJK/全角按 1em、ASCII 按 0.55em、
// 空格 0.3em。只用于分栏 gutter 与同行片段间距判定，不求精确排版。
double estimateRunWidth(const std::string& utf8, double fontSize) {
  const double fs = fontSize > 0 ? fontSize : 12.0;
  double w = 0;
  for (size_t i = 0; i < utf8.size();) {
    unsigned char c = static_cast<unsigned char>(utf8[i]);
    size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2
                             : (c & 0xF0) == 0xE0 ? 3 : 4;
    if (len == 1) w += (c == ' ' ? 0.3 : 0.55) * fs;
    else w += 1.0 * fs;
    i += len;
  }
  return w;
}
std::string parseContentStream(const std::string& s, PdfStringState* st) {
  std::string out;
  std::vector<ContentToken> stack;
  // 位置追踪（双栏基础还原）：Td/TD/Tm/T* 更新当前点，Tj/TJ 记 run。
  // cm 变换矩阵不处理（基础还原边界，见 import.hpp）；完全无位置
  // 操作符时 positioned=false，回落内容流顺序的 legacy 文本。
  std::vector<PdfTextRun> runs;
  double curX = 0, curY = 0, lineStartX = 0, leading = 0, fontSize = 0;
  int textRotation = 0;  // Tm 矩阵推导的文本方向（度，吸附 0/90/180/270）
  bool positioned = false;
  auto stackNums = [&]() {
    std::vector<double> nums;
    for (const auto& t : stack)
      if (t.kind == ContentToken::Num) nums.push_back(t.num);
    return nums;
  };
  auto showText = [&](const std::string& frag) {
    if (frag.empty()) return;
    out += frag;
    PdfTextRun run;
    run.text = frag;
    run.x = curX;
    run.y = curY;
    run.fontSize = fontSize;
    run.width = estimateRunWidth(frag, fontSize);
    // /Rotate 是顺时针显示旋转，与 Tm 逆时针文本方向符号相反。
    run.rotation = ((textRotation - st->pageRotation) % 360 + 360) % 360;
    runs.push_back(run);
    // 沿文本方向推进当前点（旋转页行内坐标才对）。
    const double rad = textRotation * 3.141592653589793 / 180.0;
    curX += run.width * std::cos(rad);
    curY += run.width * std::sin(rad);
  };
  auto newline = [&]() {
    if (!out.empty() && out.back() != '\n') out += '\n';
  };
  size_t i = 0;
  while (i < s.size()) {
    char c = s[i];
    if (c == '%') {
      while (i < s.size() && s[i] != '\n') ++i;
      continue;
    }
    if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
    if (c == '(') {  // 字面串
      ++i;
      std::string str;
      int depth = 1;
      while (i < s.size() && depth > 0) {
        char ch = s[i++];
        if (ch == '\\' && i < s.size()) {
          char e = s[i++];
          switch (e) {
            case 'n': str += '\n'; break;
            case 'r': str += '\r'; break;
            case 't': str += '\t'; break;
            case 'b': str += '\b'; break;
            case 'f': str += '\f'; break;
            case '(': str += '('; break;
            case ')': str += ')'; break;
            case '\\': str += '\\'; break;
            case '\n': break;
            case '\r':
              if (i < s.size() && s[i] == '\n') ++i;
              break;
            default:
              if (e >= '0' && e <= '7') {
                int v = e - '0';
                for (int k = 0; k < 2 && i < s.size() && s[i] >= '0' &&
                                s[i] <= '7'; ++k)
                  v = v * 8 + (s[i++] - '0');
                str += static_cast<char>(v & 0xFF);
              } else {
                str += e;
              }
          }
        } else if (ch == '(') {
          ++depth;
          str += ch;
        } else if (ch == ')') {
          if (--depth > 0) str += ch;
        } else {
          str += ch;
        }
      }
      ContentToken t; t.kind = ContentToken::Str; t.str = str;
      stack.push_back(std::move(t));
      continue;
    }
    if (c == '<' && i + 1 < s.size() && s[i + 1] != '<') {  // 十六进制串
      size_t close = s.find('>', i);
      if (close == std::string::npos) break;
      ContentToken t; t.kind = ContentToken::Str;
      t.str = hexToBytes(s.substr(i + 1, close - i - 1));
      stack.push_back(std::move(t));
      i = close + 1;
      continue;
    }
    if (c == '[') {  // 数组（TJ 用）：内部只收串与数字
      ++i;
      ContentToken arr; arr.kind = ContentToken::Arr;
      int depth = 1;
      while (i < s.size() && depth > 0) {
        char ch = s[i];
        if (std::isspace(static_cast<unsigned char>(ch))) { ++i; continue; }
        if (ch == '[') { ++depth; ++i; continue; }
        if (ch == ']') { --depth; ++i; continue; }
        if (ch == '(' || ch == '<') {
          // 复用主循环逻辑太绕：递归切一段子串解析
          size_t start = i;
          if (ch == '(') {
            int d = 0;
            while (i < s.size()) {
              if (s[i] == '\\') { i += 2; continue; }
              if (s[i] == '(') ++d;
              else if (s[i] == ')' && --d == 0) { ++i; break; }
              ++i;
            }
          } else {
            size_t close = s.find('>', i);
            i = close == std::string::npos ? s.size() : close + 1;
          }
          std::string sub = s.substr(start, i - start) + " Tj";
          // 子串单独解析会带换行逻辑副作用，改为直接取串内容：
          ContentToken t; t.kind = ContentToken::Str;
          if (ch == '<') {
            t.str = hexToBytes(s.substr(start + 1, i - start - 2));
          } else {
            // 字面串去括号并处理转义（与主解析同口径的简化版）
            std::string inner = s.substr(start + 1, i - start - 2);
            for (size_t k = 0; k < inner.size(); ++k) {
              if (inner[k] == '\\' && k + 1 < inner.size()) {
                char e = inner[++k];
                if (e == 'n') t.str += '\n';
                else if (e == 'r') t.str += '\r';
                else if (e == 't') t.str += '\t';
                else if (e >= '0' && e <= '7') {
                  int v = e - '0';
                  for (int m = 0; m < 2 && k + 1 < inner.size() &&
                                  inner[k + 1] >= '0' && inner[k + 1] <= '7';
                       ++m)
                    v = v * 8 + (inner[++k] - '0');
                  t.str += static_cast<char>(v & 0xFF);
                } else t.str += e;
              } else {
                t.str += inner[k];
              }
            }
          }
          (void)sub;
          arr.arr.push_back(std::move(t));
          continue;
        }
        // 数字或其它词
        size_t start = i;
        while (i < s.size() &&
               !std::isspace(static_cast<unsigned char>(s[i])) &&
               s[i] != ']' && s[i] != '[')
          ++i;
        std::string word = s.substr(start, i - start);
        ContentToken t; t.kind = ContentToken::Num;
        t.num = std::atof(word.c_str());
        arr.arr.push_back(std::move(t));
      }
      stack.push_back(std::move(arr));
      continue;
    }
    // 词：名字 / 数字 / 操作符
    size_t start = i;
    while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])) &&
           s[i] != '(' && s[i] != '<' && s[i] != '[' && s[i] != ']' &&
           s[i] != '%' && s[i] != '/')
      ++i;
    if (i == start) {  // 单字符定界符（/名字、>> 等）
      ContentToken t; t.kind = ContentToken::Other;
      if (c == '/') {
        ++i;
        size_t nameStart = i;
        while (i < s.size() &&
               !std::isspace(static_cast<unsigned char>(s[i])) &&
               std::strchr("()<>[]{}/%", s[i]) == nullptr)
          ++i;
        t.str = s.substr(nameStart, i - nameStart);  // 字体名等（Tf 用）
      } else {
        ++i;
      }
      stack.push_back(std::move(t));
      continue;
    }
    std::string word = s.substr(start, i - start);
    char* endPtr = nullptr;
    double num = std::strtod(word.c_str(), &endPtr);
    if (endPtr && *endPtr == '\0') {
      ContentToken t; t.kind = ContentToken::Num; t.num = num;
      stack.push_back(std::move(t));
      continue;
    }
    // 操作符：消费栈
    if (word == "BT") {
      curX = curY = lineStartX = 0;
      textRotation = 0;
    } else if (word == "Td" || word == "TD") {
      auto nums = stackNums();
      if (nums.size() >= 2) {
        lineStartX += nums[nums.size() - 2];
        curY += nums[nums.size() - 1];
        curX = lineStartX;
        positioned = true;
        if (word == "TD") leading = -nums[nums.size() - 1];
      }
      newline();
    } else if (word == "Tm") {
      auto nums = stackNums();
      if (nums.size() >= 6) {
        curX = lineStartX = nums[nums.size() - 2];
        curY = nums[nums.size() - 1];
        positioned = true;
        // a b c d e f：文本方向 atan2(b,a)，吸附到直角（斜排按最近直角）。
        double a = nums[nums.size() - 6], b = nums[nums.size() - 5];
        if (a != 0 || b != 0) {
          double deg = std::atan2(b, a) * 180.0 / 3.141592653589793;
          int snapped = static_cast<int>(std::lround(deg / 90.0)) * 90;
          textRotation = ((snapped % 360) + 360) % 360;
        }
      }
    } else if (word == "TL") {
      auto nums = stackNums();
      if (!nums.empty()) leading = nums.back();
    } else if (word == "T*") {
      curY -= leading > 0 ? leading : (fontSize > 0 ? fontSize * 1.2 : 14.4);
      curX = lineStartX;
      newline();
    } else if (word == "Tj" || word == "'" || word == "\"") {
      if (word != "Tj") {
        newline();
        curY -= leading > 0 ? leading : (fontSize > 0 ? fontSize * 1.2 : 14.4);
        curX = lineStartX;
      }
      for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if (it->kind == ContentToken::Str) {
          showText(decodePdfString(it->str, st));
          break;
        }
      }
    } else if (word == "TJ") {
      for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if (it->kind == ContentToken::Arr) {
          std::string frag;
          for (const auto& el : it->arr) {
            if (el.kind == ContentToken::Str)
              frag += decodePdfString(el.str, st);
            else if (el.kind == ContentToken::Num && el.num <= -200 &&
                     !frag.empty() && frag.back() != ' ')
              frag += ' ';  // 大间距视为词间空格
          }
          showText(frag);
          break;
        }
      }
    } else if (word == "Tf") {
      auto nums = stackNums();
      if (!nums.empty()) fontSize = nums.back();
      if (st->fonts) {
      // /Name size Tf：切换到该字体的 ToUnicode（无映射=空表，ASCII 直读）
      static const std::map<uint32_t, std::string> kEmptyCmap;
      for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if (it->kind == ContentToken::Other && !it->str.empty()) {
          auto fit = st->fonts->find(it->str);
          if (fit != st->fonts->end()) {
            st->cmap = fit->second;
            st->fontKnown = true;
          } else {  // 字体对象在 ObjStm 等处未解析到：回落合并 CMap
            st->cmap = st->fallbackCmap ? st->fallbackCmap : &kEmptyCmap;
            st->fontKnown = false;
          }
          break;
        }
      }
      }
    } else if (word == "ET") {
      newline();
    }
    stack.clear();
  }
  // 有位置信息时按版面排序（单栏 y 序 / 双栏先左后右，见
  // orderPdfTextRuns）；排序结果为空才回落内容流顺序，不丢文本。
  if (positioned && !runs.empty()) {
    std::string ordered = orderPdfTextRunsToText(runs, st->pageWidth);
    if (!trim(ordered).empty()) return ordered;
  }
  return out;
}
}  // namespace

namespace {
// ---- 间接对象/引用粗解析（字体 ToUnicode 按页绑定用；ObjStm 内对象
// 解析不到时上层回落合并 CMap + ASCII 启发，不假装精确）----
bool parseRefAt(const std::string& s, size_t pos, int* objNum,
                size_t* nextPos) {
  size_t i = pos;
  auto skipWs = [&]() {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])))
      ++i;
  };
  auto parseInt = [&](int* v) {
    skipWs();
    if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i])))
      return false;
    long val = 0;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])))
      val = val * 10 + (s[i++] - '0');
    *v = static_cast<int>(val);
    return true;
  };
  int num = 0, gen = 0;
  if (!parseInt(&num) || !parseInt(&gen)) return false;
  skipWs();
  if (i >= s.size() || s[i] != 'R') return false;
  *objNum = num;
  if (nextPos) *nextPos = i + 1;
  return true;
}
int refAfterKey(const std::string& dict, const std::string& key) {
  size_t pos = dict.find(key);
  if (pos == std::string::npos) return -1;
  int num = -1;
  return parseRefAt(dict, pos + key.size(), &num, nullptr) ? num : -1;
}
std::vector<int> refsAfterKey(const std::string& dict,
                              const std::string& key) {
  std::vector<int> out;
  size_t pos = dict.find(key);
  if (pos == std::string::npos) return out;
  pos += key.size();
  size_t bracket = dict.find('[', pos);
  int single = -1;
  if (parseRefAt(dict, pos, &single, nullptr)) {
    out.push_back(single);
    return out;
  }
  if (bracket == std::string::npos) return out;
  size_t end = dict.find(']', bracket);
  if (end == std::string::npos) return out;
  size_t i = bracket + 1;
  while (i < end) {
    int num = -1;
    size_t next = i;
    if (parseRefAt(dict, i, &num, &next) && next <= end) {
      out.push_back(num);
      i = next;
    } else {
      ++i;
    }
  }
  return out;
}
// 资源字典 /Font << /FC 5 0 R /FE 6 0 R >> -> {FC:5, FE:6}
std::map<std::string, int> fontRefsInDict(const std::string& dict) {
  std::map<std::string, int> out;
  size_t pos = dict.find("/Font");
  if (pos == std::string::npos) return out;
  size_t i = pos + 5;
  // 只扫 /Font 后的字典段：遇 /XObject 或 /ProcSet 即停（粗略但够用）
  size_t limit = dict.size();
  for (const char* stop : {"/XObject", "/ProcSet", "/ExtGState"}) {
    size_t p = dict.find(stop, i);
    if (p != std::string::npos && p < limit) limit = p;
  }
  while (i < limit) {
    if (dict[i] != '/') { ++i; continue; }
    size_t nameStart = ++i;
    while (i < limit &&
           !std::isspace(static_cast<unsigned char>(dict[i])) &&
           std::strchr("()<>[]{}/%", dict[i]) == nullptr)
      ++i;
    std::string name = dict.substr(nameStart, i - nameStart);
    int num = -1;
    size_t next = i;
    if (!name.empty() && parseRefAt(dict, i, &num, &next) && next <= limit) {
      out[name] = num;
      i = next;
    }
  }
  return out;
}
// 全部间接对象字典：objNum -> obj 与 stream/endobj 之间的文本
std::map<int, std::string> objectDicts(const std::string& doc) {
  std::map<int, std::string> out;
  size_t search = 0;
  while (true) {
    size_t kw = doc.find(" obj", search);
    if (kw == std::string::npos) break;
    search = kw + 4;
    // 向前解析 "N G"
    size_t end = kw;
    while (end > 0 && std::isspace(static_cast<unsigned char>(doc[end - 1])))
      --end;
    size_t genStart = end;
    while (genStart > 0 &&
           std::isdigit(static_cast<unsigned char>(doc[genStart - 1])))
      --genStart;
    size_t numEnd = genStart;
    while (numEnd > 0 && std::isspace(static_cast<unsigned char>(doc[numEnd - 1])))
      --numEnd;
    size_t numStart = numEnd;
    while (numStart > 0 &&
           std::isdigit(static_cast<unsigned char>(doc[numStart - 1])))
      --numStart;
    if (numStart == numEnd || genStart == end) continue;
    int num = std::atoi(doc.substr(numStart, numEnd - numStart).c_str());
    size_t bodyStart = kw + 4;
    size_t bodyEnd = doc.find("endobj", bodyStart);
    if (bodyEnd == std::string::npos) break;
    size_t streamKw = doc.find("stream", bodyStart);
    if (streamKw != std::string::npos && streamKw < bodyEnd)
      bodyEnd = streamKw;
    if (bodyEnd - bodyStart <= 65536)
      out[num] = doc.substr(bodyStart, bodyEnd - bodyStart);
  }
  return out;
}
}  // namespace

namespace {
// /MediaBox [x0 y0 x1 y1] -> 页宽（双栏判定）；解析不到返回 0。
double mediaBoxWidth(const std::string& dict) {
  size_t pos = dict.find("/MediaBox");
  if (pos == std::string::npos) return 0;
  size_t bracket = dict.find('[', pos);
  if (bracket == std::string::npos) return 0;
  const char* p = dict.c_str() + bracket + 1;
  double v[4] = {0, 0, 0, 0};
  for (int i = 0; i < 4; ++i) {
    char* end = nullptr;
    v[i] = std::strtod(p, &end);
    if (end == p) return 0;
    p = end;
  }
  const double w = v[2] - v[0];
  return w > 0 ? w : 0;
}
// /Rotate N -> 吸附 0/90/180/270；无此键返回 -1（可继承父节点）。
int pageRotateOf(const std::string& dict) {
  size_t pos = dict.find("/Rotate");
  if (pos == std::string::npos) return -1;
  const char* p = dict.c_str() + pos + 7;
  char* end = nullptr;
  long v = std::strtol(p, &end, 10);
  if (end == p) return -1;
  int snapped = static_cast<int>(std::lround(v / 90.0)) * 90;
  return ((snapped % 360) + 360) % 360;
}
}  // namespace

PdfTextResult BuiltinPdfTextExtractor::extract(
    const std::vector<uint8_t>& pdfBytes) {
  PdfTextResult r;
  // 清单12/B3：坏/截断/超限先判、明确报错，不转 OCR（误报扫描型
  // 会让 pdftoppm 对坏文件空转）。超限在整份拷贝前拒绝。
  if (pdfBytes.size() > kMaxPackageFileBytes) {
    r.error = "PDF 文件过大（超过 128MB 上限），已拒绝导入，不转 OCR。"
              "请压缩或拆分后重试。";
    return r;
  }
  std::string doc(pdfBytes.begin(), pdfBytes.end());
  const size_t headerPos = doc.find("%PDF-");
  if (headerPos == std::string::npos || headerPos > 1024) {
    r.error = "不是有效的 PDF 文件（文件损坏或已截断），无法导入，"
              "不转 OCR。请重新导出或重新下载该文件。";
    return r;
  }
  // 截断判定与 app 预校验同口径：尾部 2048 字节须有 %%EOF
  // （增量更新的 PDF 最后一个 %%EOF 也在尾部）。
  const size_t tailStart = doc.size() > 2048 ? doc.size() - 2048 : 0;
  if (doc.find("%%EOF", tailStart) == std::string::npos) {
    r.error = "PDF 文件已损坏或被截断（缺 %%EOF 结束标记），无法"
              "导入，不转 OCR。请重新导出或重新下载该文件。";
    return r;
  }
  if (doc.find("/Encrypt") != std::string::npos) {
    // 不拼 pdfUnavailableNotice：其「没有文本层」字样会让
    // pdfShouldFallbackToOcr/app 侧误判扫描型转 OCR。
    r.error = "PDF 已加密，无法提取文本，也不转 OCR。"
              "请先解除密码/限制后重试，或提供未加密的 PDF / "
              "歌词文本文件。";
    return r;
  }
  // 收集并解码全部 stream（记所属间接对象号，供字体/页绑定）
  struct Stream {
    int objNum = -1;
    std::string decoded;
  };
  std::vector<Stream> streams;
  size_t searchFrom = 0;
  while (true) {
    size_t kw = doc.find("stream", searchFrom);
    if (kw == std::string::npos) break;
    if (kw >= 3 && doc.compare(kw - 3, 3, "end") == 0) {
      searchFrom = kw + 6;
      continue;
    }
    size_t dataStart = kw + 6;
    if (dataStart < doc.size() && doc[dataStart] == '\r') ++dataStart;
    if (dataStart < doc.size() && doc[dataStart] == '\n') ++dataStart;
    size_t dataEnd = doc.find("endstream", dataStart);
    if (dataEnd == std::string::npos) break;
    size_t trimmedEnd = dataEnd;
    while (trimmedEnd > dataStart &&
           (doc[trimmedEnd - 1] == '\n' || doc[trimmedEnd - 1] == '\r'))
      --trimmedEnd;
    // 字典窗口：stream 前最近一段（避开上一 stream 的内容）
    size_t winStart = kw > 4096 ? kw - 4096 : 0;
    size_t prevEnd = doc.rfind("endstream", kw);
    if (prevEnd != std::string::npos && prevEnd + 9 > winStart)
      winStart = prevEnd + 9;
    std::string dict = doc.substr(winStart, kw - winStart);
    searchFrom = dataEnd + 9;
    if (dict.find("/Subtype") != std::string::npos &&
        dict.find("/Image") != std::string::npos)
      continue;
    if (dict.find("/ObjStm") != std::string::npos ||
        dict.find("/XRef") != std::string::npos ||
        dict.find("/Metadata") != std::string::npos ||
        dict.find("/FontFile") != std::string::npos)
      continue;
    std::string raw = doc.substr(dataStart, trimmedEnd - dataStart);
    std::string decoded;
    if (dict.find("/FlateDecode") != std::string::npos ||
        dict.find("/Fl") != std::string::npos) {
      if (!flateDecode(raw, &decoded)) continue;
    } else if (dict.find("/Filter") != std::string::npos) {
      continue;  // DCT/JBIG2 等图片或不支持的过滤器
    } else {
      decoded = raw;
    }
    int objNum = -1;
    {
      size_t objKw = dict.rfind(" obj");
      if (objKw != std::string::npos) {
        size_t numEnd = objKw;
        while (numEnd > 0 &&
               std::isspace(static_cast<unsigned char>(dict[numEnd - 1])))
          --numEnd;
        size_t genStart = numEnd;
        while (genStart > 0 &&
               std::isdigit(static_cast<unsigned char>(dict[genStart - 1])))
          --genStart;
        size_t numEnd2 = genStart;
        while (numEnd2 > 0 &&
               std::isspace(static_cast<unsigned char>(dict[numEnd2 - 1])))
          --numEnd2;
        size_t numStart = numEnd2;
        while (numStart > 0 &&
               std::isdigit(static_cast<unsigned char>(dict[numStart - 1])))
          --numStart;
        if (numStart < numEnd2)
          objNum = std::atoi(dict.substr(numStart, numEnd2 - numStart).c_str());
      }
    }
    streams.push_back({objNum, decoded});
  }
  // 先解析全部 ToUnicode，再解析内容流（顺序无关）
  std::map<uint32_t, std::string> cmap;
  std::map<int, std::map<uint32_t, std::string>> cmapByObj;
  std::map<int, const std::string*> streamByObj;
  for (const auto& s : streams) {
    if (s.objNum >= 0) streamByObj[s.objNum] = &s.decoded;
    if (s.decoded.find("beginbf") != std::string::npos) {
      parseToUnicode(s.decoded, &cmap);
      if (s.objNum >= 0) parseToUnicode(s.decoded, &cmapByObj[s.objNum]);
    }
  }
  PdfStringState st;
  st.cmap = &cmap;
  st.fallbackCmap = &cmap;
  std::string text;
  // 按页提取：页资源字体名 -> 该字体 ToUnicode，Tf 切换（多字体歌谱
  // 中英文混排时不串表）。页结构解析不到时回落下面的全 stream 扫描。
  {
    std::map<int, std::string> dicts = objectDicts(doc);
    std::map<int, std::map<uint32_t, std::string>> fontCmaps;
    for (const auto& [num, dict] : dicts) {
      int toUnicode = refAfterKey(dict, "/ToUnicode");
      if (toUnicode >= 0 && cmapByObj.count(toUnicode)) {
        fontCmaps[num] = cmapByObj[toUnicode];
      } else if (dict.find("/Subtype /Type1") != std::string::npos ||
                 dict.find("/Subtype /TrueType") != std::string::npos ||
                 dict.find("/Subtype /MMType1") != std::string::npos ||
                 dict.find("/Subtype /Type3") != std::string::npos ||
                 dict.find("/Subtype /Type0") != std::string::npos) {
        fontCmaps[num] = {};  // 简单字体/无 ToUnicode：ASCII 直读
      }
    }
    std::vector<int> pageOrder;
    for (const auto& [num, dict] : dicts)
      if (dict.find("/Type /Pages") != std::string::npos)
        pageOrder = refsAfterKey(dict, "/Kids");
    std::vector<int> pageNums;
    for (const auto& [num, dict] : dicts) {
      if (dict.find("/Type /Page") != std::string::npos &&
          dict.find("/Type /Pages") == std::string::npos)
        pageNums.push_back(num);
    }
    std::sort(pageNums.begin(), pageNums.end(), [&](int a, int b) {
      auto ia = std::find(pageOrder.begin(), pageOrder.end(), a);
      auto ib = std::find(pageOrder.begin(), pageOrder.end(), b);
      if (ia != pageOrder.end() && ib != pageOrder.end()) return ia < ib;
      return a < b;
    });
    std::string pageText;
    for (int pageNum : pageNums) {
      std::string dict = dicts[pageNum];
      std::map<std::string, int> fontRefs = fontRefsInDict(dict);
      int resourcesRef = refAfterKey(dict, "/Resources");
      if (fontRefs.empty() && resourcesRef >= 0 && dicts.count(resourcesRef))
        fontRefs = fontRefsInDict(dicts[resourcesRef]);
      int parent = refAfterKey(dict, "/Parent");
      for (int depth = 0; fontRefs.empty() && parent >= 0 &&
                          dicts.count(parent) && depth < 4; ++depth) {
        fontRefs = fontRefsInDict(dicts[parent]);
        int resRef = refAfterKey(dicts[parent], "/Resources");
        if (fontRefs.empty() && resRef >= 0 && dicts.count(resRef))
          fontRefs = fontRefsInDict(dicts[resRef]);
        parent = refAfterKey(dicts[parent], "/Parent");
      }
      std::map<std::string, const std::map<uint32_t, std::string>*> fonts;
      for (const auto& [name, fontObj] : fontRefs)
        if (fontCmaps.count(fontObj)) fonts[name] = &fontCmaps[fontObj];
      for (int contentObj : refsAfterKey(dict, "/Contents")) {
        auto sit = streamByObj.find(contentObj);
        if (sit == streamByObj.end()) continue;
        st.fonts = fonts.empty() ? nullptr : &fonts;
        st.pageWidth = mediaBoxWidth(dict);
        if (st.pageWidth <= 0) {  // MediaBox 常在父 Pages 节点继承
          int p = refAfterKey(dict, "/Parent");
          for (int d = 0; p >= 0 && dicts.count(p) && d < 4; ++d) {
            st.pageWidth = mediaBoxWidth(dicts[p]);
            if (st.pageWidth > 0) break;
            p = refAfterKey(dicts[p], "/Parent");
          }
        }
        st.pageRotation = pageRotateOf(dict);
        if (st.pageRotation < 0) {  // /Rotate 同样可继承父 Pages
          int p = refAfterKey(dict, "/Parent");
          for (int d = 0; p >= 0 && dicts.count(p) && d < 4; ++d) {
            st.pageRotation = pageRotateOf(dicts[p]);
            if (st.pageRotation >= 0) break;
            p = refAfterKey(dicts[p], "/Parent");
          }
        }
        if (st.pageRotation < 0) st.pageRotation = 0;
        st.cmap = &cmap;
        st.fontKnown = false;
        std::string page = parseContentStream(*sit->second, &st);
        if (!trim(page).empty()) {
          if (!pageText.empty() && pageText.back() != '\n') pageText += '\n';
          pageText += page;
          if (pageText.back() != '\n') pageText += '\n';
        }
      }
    }
    st.fonts = nullptr;
    if (!trim(pageText).empty()) text = pageText;
  }
  st.pageWidth = mediaBoxWidth(doc);
  st.pageRotation = pageRotateOf(doc);
  if (st.pageRotation < 0) st.pageRotation = 0;
  for (const auto& s : streams) {
    if (!text.empty()) break;  // 按页提取已成功，不再全扫描
    if (s.decoded.find("beginbf") != std::string::npos) continue;
    if (s.decoded.find("Tj") == std::string::npos &&
        s.decoded.find("TJ") == std::string::npos)
      continue;
    std::string page = parseContentStream(s.decoded, &st);
    if (!trim(page).empty()) {
      if (!text.empty() && text.back() != '\n') text += '\n';
      text += page;
      if (text.back() != '\n') text += '\n';
    }
  }
  if (trim(text).empty()) {
    r.error = pdfUnavailableNotice();
    return r;
  }
  {
    // 文本层质量门（2026-12-29《Let's Praise》实证）：Illustrator
    // 导出的歌谱字体只嵌入子集字形、无 ToUnicode，中文是 Adobe-CNS1
    // CID、英文是 gid 码，硬解全是控制字/方框。此前 ok=true 把
    // 乱码填进输入框且不转 OCR。乱码标记占比过高即判文本层
    // 不可用，ok=false 走既有渲染+OCR 串联（pdfShouldFallbackToOcr）。
    // 复用 decodeUtf8（B3：此前手写一遍 UTF-8 解析，与 utf8.cpp
    // 严格口径不一致；非法字节现统一计 U+FFFD 乱码）。
    size_t nonSpace = 0, garbled = 0;
    for (char32_t cp : decodeUtf8(text)) {
      if (cp != ' ' && cp != '\n' && cp != '\r' && cp != '\t') {
        ++nonSpace;
        if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || cp == 0xFFFD ||
            (cp >= 0xE000 && cp <= 0xF8FF))
          ++garbled;
      }
    }
    // 质量门收紧（beta.8）：短歌谱/中文乱码占比低也转 OCR；
    // 正常少量符号（garbled<4）不误转。
    const bool badLayer =
        nonSpace > 0 &&
        ((garbled >= 8 && garbled * 100 >= nonSpace * 10) ||
         (garbled >= 4 && garbled * 100 >= nonSpace * 25) ||
         (garbled >= 20 && garbled * 100 >= nonSpace * 5));
    if (badLayer) {
      r.error =
          "PDF 字体没有 ToUnicode 映射（只嵌入子集字形），文本层"
          "提取为乱码，已自动转 OCR 识别。";
      return r;
    }
    // 少量未映射字形：去掉内部标记，不把方框留给用户。
    text.erase(std::remove(text.begin(), text.end(), '\x01'),
               text.end());
    if (trim(text).empty()) {
      r.error = pdfUnavailableNotice();
      return r;
    }
  }
  r.ok = true;
  r.text = text;
  if (st.unmapped)
    r.notice = "部分字形没有 ToUnicode 映射，提取文本可能有个别缺字/错字，请校对。";
  return r;
}

PdfTextResult extractPdfText(const std::vector<uint8_t>& pdfBytes) {
  return BuiltinPdfTextExtractor().extract(pdfBytes);
}

FileImportResult importPdfBytes(const std::vector<uint8_t>& bytes,
                            const ImportOptions& opt) {
  PdfTextResult pdf = extractPdfText(bytes);
  FileImportResult r;
  r.source = ImportSource::Pdf;
  if (!pdf.ok) { r.error = pdf.error; return r; }
  r = finishImport(pdf.text, ImportSource::Pdf, opt,
                   /*defaultSheet=*/true);
  if (!pdf.notice.empty()) {
    r.notice = r.notice.empty() ? pdf.notice : pdf.notice + " " + r.notice;
  }
  return r;
}

FileImportResult importPdfFile(const std::string& path, const ImportOptions& opt) {
  std::vector<uint8_t> bytes;
  std::string readError;
  if (!readFileBytes(path, &bytes, kMaxPackageFileBytes, &readError)) {
    FileImportResult r;
    r.source = ImportSource::Pdf;
    r.error = readError.empty() ? "无法读取文件：" + path : readError;
    return r;
  }
  return importPdfBytes(bytes, opt);
}


// ---------------- docx 导入（A路审计：此前 .docx 被当纯文本解码，
// 必然失败或乱码；现解 zip 抽 word/document.xml 段落文本）----------------
namespace {
std::string xmlUnescape(const std::string& in) {
  std::string out;
  for (size_t i = 0; i < in.size();) {
    if (in[i] == '&') {
      size_t semi = in.find(';', i);
      if (semi != std::string::npos && semi - i <= 10) {
        std::string ent = in.substr(i + 1, semi - i - 1);
        if (ent == "amp") { out += '&'; i = semi + 1; continue; }
        if (ent == "lt") { out += '<'; i = semi + 1; continue; }
        if (ent == "gt") { out += '>'; i = semi + 1; continue; }
        if (ent == "quot") { out += '"'; i = semi + 1; continue; }
        if (ent == "apos") { out += '\''; i = semi + 1; continue; }
        if (!ent.empty() && ent[0] == '#') {
          long cp = std::strtol(ent.c_str() + 1, nullptr,
                                ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')
                                    ? 16 : 10);
          if (cp > 0 && cp < 0x110000) {
            // UTF-8 编码
            if (cp < 0x80) out += static_cast<char>(cp);
            else if (cp < 0x800) {
              out += static_cast<char>(0xC0 | (cp >> 6));
              out += static_cast<char>(0x80 | (cp & 0x3F));
            } else if (cp < 0x10000) {
              out += static_cast<char>(0xE0 | (cp >> 12));
              out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
              out += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
              out += static_cast<char>(0xF0 | (cp >> 18));
              out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
              out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
              out += static_cast<char>(0x80 | (cp & 0x3F));
            }
            i = semi + 1;
            continue;
          }
        }
      }
    }
    out += in[i++];
  }
  return out;
}
}  // namespace

FileImportResult importDocxBytes(const std::vector<uint8_t>& bytes,
                                 const ImportOptions& opt) {
  FileImportResult r;
  r.source = ImportSource::Docx;
  std::vector<ZipReadEntry> entries;
  std::string zipErr;
  if (!zipRead(bytes, &entries, &zipErr)) {
    r.error = "无法读取 Word 文档（.docx 解包失败：" + zipErr +
              "），请在 Word 里另存为 .txt 后再导入。";
    return r;
  }
  std::string xml;
  for (const auto& e : entries)
    if (e.name == "word/document.xml")
      xml.assign(e.data.begin(), e.data.end());
  if (xml.empty()) {
    r.error = "这不是有效的 Word 文档（缺 word/document.xml），"
              "请另存为 .txt 后再导入。";
    return r;
  }
  // 段落 <w:p> 一行，段内 <w:t> 文本拼接，<w:br/>/<w:tab/> 断行/空格。
  std::vector<std::string> lines;
  size_t pos = 0;
  while (pos < xml.size()) {
    size_t pOpen = xml.find("<w:p", pos);
    if (pOpen == std::string::npos) break;
    // <w:p> 或 <w:p ...>（排除 <w:pPr> 等）
    char after = pOpen + 4 < xml.size() ? xml[pOpen + 4] : '\0';
    if (after != '>' && after != ' ' && after != '\t' && after != '/') {
      pos = pOpen + 4;
      continue;
    }
    size_t pEnd = xml.find("</w:p>", pOpen);
    if (pEnd == std::string::npos) break;
    std::string para = xml.substr(pOpen, pEnd - pOpen);
    std::string line;
    size_t q = 0;
    while (q < para.size()) {
      size_t tOpen = para.find("<w:t", q);
      size_t br = para.find("<w:br", q);
      size_t tab = para.find("<w:tab", q);
      size_t next = std::min({tOpen, br, tab});
      if (next == std::string::npos) break;
      if (next == br) { line += '\n'; q = br + 5; continue; }
      if (next == tab) { line += ' '; q = tab + 6; continue; }
      char tAfter = tOpen + 4 < para.size() ? para[tOpen + 4] : '\0';
      if (tAfter != '>' && tAfter != ' ') { q = tOpen + 4; continue; }
      size_t gt = para.find('>', tOpen);
      if (gt == std::string::npos) break;
      if (gt > tOpen && para[gt - 1] == '/') { q = gt + 1; continue; }
      size_t tEnd = para.find("</w:t>", gt);
      if (tEnd == std::string::npos) break;
      line += xmlUnescape(para.substr(gt + 1, tEnd - gt - 1));
      q = tEnd + 6;
    }
    lines.push_back(line);
    pos = pEnd + 6;
  }
  std::string text;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i) text += '\n';
    text += lines[i];
  }
  r = finishImport(text, ImportSource::Docx, opt, /*defaultSheet=*/false);
  return r;
}

// ---------------- 统一入口 ----------------
FileImportResult importFile(const std::string& path, const ImportOptions& opt,
                        OcrEngine* ocrEngine) {
  {
    std::string ext0 = extensionOf(path);
    static const char* kImg[] = {"png", "jpg", "jpeg", "bmp",
                                 "tif", "tiff", "webp", "gif"};
    for (const char* e : kImg)
      if (ext0 == e) return importImageFile(path, ocrEngine, opt);
  }
  std::string ext = extensionOf(path);
  // 包类（docx/pdf）128MB、其余按文本 32MB；改名 PDF 落在文本档时
  // 超 32MB 会被拒并明说上限（正常歌谱远小于此）。
  const size_t maxBytes = (ext == "docx" || ext == "pdf")
                              ? kMaxPackageFileBytes
                              : kMaxTextFileBytes;
  std::vector<uint8_t> bytes;
  std::string readError;
  if (!readFileBytes(path, &bytes, maxBytes, &readError)) {
    FileImportResult r;
    r.error = readError.empty() ? "无法读取文件：" + path : readError;
    return r;
  }
  if (ext == "docx") return importDocxBytes(bytes, opt);
  if (ext == "pdf" || startsWithBytes(bytes, "%PDF-"))
    return importPdfBytes(bytes, opt);
  static const char* kImageExts[] = {"png", "jpg", "jpeg", "bmp",
                                     "tif", "tiff", "webp", "gif"};
  for (const char* e : kImageExts)
    if (ext == e) return importImageFile(path, ocrEngine, opt);
  return importTextBytes(bytes, path, opt);
}


// ---- OCR 语言包目录与扫描 PDF 判定（0.3.0）----
std::vector<OcrLanguagePack> ocrLanguagePacks() {
  // 29 包与 Electron 版 app/tessdata/ 实列逐一对齐（2026-12-17 核）：
  // 随包 2（chi_sim/eng）+ 可选下载 27。顺序：中英繁日韩在前，
  // 其余按语言码字母序，方便在下载清单里找。
  return {{"chi_sim", "简体中文", true},  {"eng", "英文", true},
          {"chi_tra", "繁体中文", false}, {"jpn", "日文", false},
          {"kor", "韩文", false},         {"ara", "阿拉伯文", false},
          {"ces", "捷克文", false},       {"dan", "丹麦文", false},
          {"deu", "德文", false},         {"ell", "希腊文", false},
          {"fin", "芬兰文", false},       {"fra", "法文", false},
          {"heb", "希伯来文", false},     {"hin", "印地文", false},
          {"hun", "匈牙利文", false},     {"ind", "印尼文", false},
          {"ita", "意大利文", false},     {"msa", "马来文", false},
          {"nld", "荷兰文", false},       {"nor", "挪威文", false},
          {"pol", "波兰文", false},       {"por", "葡萄牙文", false},
          {"rus", "俄文", false},         {"spa", "西班牙文", false},
          {"swe", "瑞典文", false},       {"tha", "泰文", false},
          {"tur", "土耳其文", false},     {"ukr", "乌克兰文", false},
          {"vie", "越南文", false}};
}
std::string ocrPackDownloadUrl(const std::string& code) {
  for (const auto& pack : ocrLanguagePacks())
    if (pack.code == code)
      // 钉版 commit 与 tools/ci/fetch_ocr_data.py / OCR_PACKAGING.md 一致
      return "https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/"
             "87416418657359cb625c412a48b6e1d6d41c29bd/" +
             code + ".traineddata";
  return "";
}
bool pdfShouldFallbackToOcr(const PdfTextResult& r) {
  if (r.ok) return false;
  if (r.error.find("加密") != std::string::npos) return false;
  // 白名单（清单12/B3）：只有真扫描型（无文本层）与子集字体无
  // ToUnicode 乱码才转 OCR；坏/截断/超限/加密/未知错误一律不转，
  // 明确报错。此前除加密外全返回 true，坏文件被误报扫描型空转。
  // 与 app 调用侧判定同口径（没有文本层 / ToUnicode）。
  return r.error.find("没有文本层") != std::string::npos ||
         r.error.find("ToUnicode") != std::string::npos;
}

// ---- 扫描 PDF 渲染工具解析（pdftoppm 随包优先、PATH 兜底）----
PdfRendererResolution resolvePdfRenderer(const std::string& appDir,
                                         const std::string& pathEnv,
                                         OcrPlatform platform) {
  PdfRendererResolution r;
  for (const std::string& ocr :
       ocrRoots(normalizeSlashes(appDir), platform)) {
    // Win 新布局 ocr/poppler/bin/pdftoppm.exe + ocr/share/poppler
    // 数据：Poppler 按 (exe 目录去 bin)/../share/poppler 找
    // Adobe-CNS1 等语言包，旧布局 exe 在 ocr/ 根会去应用根
    // share/ 找而丢中文（2026-12-29 Wine 实证三布局）。
    // 旧布局保留兜底（开发机/旧包）。
    const std::vector<std::string> candidates =
        platform == OcrPlatform::Windows
            ? std::vector<std::string>{
                  joinPath(ocr, "poppler/bin/pdftoppm.exe"),
                  joinPath(ocr, "bin/pdftoppm.exe"),
                  joinPath(ocr, "pdftoppm.exe")}
            : std::vector<std::string>{joinPath(ocr, "bin/pdftoppm")};
    for (const std::string& exe : candidates) {
      if (!fileExecutable(exe)) continue;
      r.found = r.usable = true;
      r.source = OcrEngineSource::Bundled;
      r.exePath = exe;
      r.libraryDir = platform == OcrPlatform::Windows
                         ? exe.substr(0, exe.find_last_of('/'))
                         : joinPath(ocr, "lib");
      return r;
    }
  }
  const std::string sysExe = findInPathEnvNames(
      normalizeSlashes(pathEnv), platform,
      platform == OcrPlatform::Windows
          ? std::vector<std::string>{"pdftoppm.exe", "pdftoppm"}
          : std::vector<std::string>{"pdftoppm"});
  if (!sysExe.empty()) {
    r.found = r.usable = true;
    r.source = OcrEngineSource::SystemPath;
    r.exePath = sysExe;
    return r;
  }
  r.notice =
      "这是扫描型 PDF（无文本层），自动转 OCR 需要渲染工具 pdftoppm"
      "（随包 ocr/ 与系统 PATH 均未找到）；请安装 Poppler，或把页面"
      "导出为图片后导入。";
  return r;
}
PdfRendererResolution resolvePdfRenderer(const std::string& appDir) {
  const char* pathEnv = std::getenv("PATH");
  return resolvePdfRenderer(appDir, pathEnv ? pathEnv : "",
                            currentOcrPlatform());
}
std::vector<std::string> pdfRendererArgs(const std::string& pdfPath,
                                         const std::string& outPrefix,
                                         int dpi) {
  if (dpi < 72) dpi = 72;
  if (dpi > 400) dpi = 400;
  return {"-png", "-r", std::to_string(dpi), pdfPath, outPrefix};
}

// ---- PDF 版面还原（1.1.0 多栏/表格/旋转）----
namespace {
// 同栏内按行合并：y 接近（容差取字号一半，至少 2pt）视为同一行，
// 行内按 x 排序，片段间 x 间隙大时补空格（词距），小间隙直接拼。
// 表格：连续 >=2 行、每行 >=3 个单元格且列 x 起点对齐（±12pt）时
// 判为表格，单元格以制表符连接（歌谱对照表/节目单常见形态）。
std::vector<std::string> mergeRunsToLines(std::vector<PdfTextRun> runs) {
  std::vector<std::string> lines;
  if (runs.empty()) return lines;
  double tol = 2.0;
  for (const auto& r : runs)
    if (r.fontSize > 0) tol = std::max(tol, r.fontSize * 0.5);
  std::sort(runs.begin(), runs.end(), [](const PdfTextRun& a,
                                         const PdfTextRun& b) {
    if (a.y != b.y) return a.y > b.y;  // PDF y 越大越靠上
    return a.x < b.x;
  });
  // 先分组为行（每行 runs 按 x 序）。
  std::vector<std::vector<PdfTextRun>> rows;
  for (const auto& r : runs) {
    if (rows.empty() || std::abs(r.y - rows.back().front().y) > tol)
      rows.push_back({r});
    else
      rows.back().push_back(r);
  }
  for (auto& row : rows)
    std::sort(row.begin(), row.end(),
              [](const PdfTextRun& a, const PdfTextRun& b) {
                return a.x < b.x;
              });
  auto rowCells = [](const std::vector<PdfTextRun>& row) {
    // 单元格切分：x 间隙 > max(14pt, 1.4em) 视为列间隙。
    std::vector<std::pair<double, std::string>> cells;
    double prevEnd = 0;
    for (const auto& r : row) {
      double gapAt = std::max(14.0, (r.fontSize > 0 ? r.fontSize : 12.0) * 1.4);
      if (cells.empty() || r.x - prevEnd > gapAt) {
        cells.push_back({r.x, r.text});
      } else {
        std::string& cell = cells.back().second;
        double spaceAt = r.fontSize > 0 ? r.fontSize * 0.3 : 3.0;
        if (r.x - prevEnd > spaceAt && !cell.empty() && cell.back() != ' ')
          cell += ' ';
        cell += r.text;
      }
      prevEnd = r.x + std::max(0.0, r.width);
    }
    return cells;
  };
  auto rowText = [&](const std::vector<PdfTextRun>& row) {
    std::string text;
    double prevEnd = 0;
    bool first = true;
    for (const auto& r : row) {
      if (!first) {
        const double gap = r.x - prevEnd;
        const double spaceAt = r.fontSize > 0 ? r.fontSize * 0.3 : 3.0;
        if (gap > spaceAt && !text.empty() && text.back() != ' ')
          text += ' ';
      }
      text += r.text;
      prevEnd = r.x + std::max(0.0, r.width);
      first = false;
    }
    return text;
  };
  std::vector<std::vector<std::pair<double, std::string>>> allCells;
  for (auto& row : rows) allCells.push_back(rowCells(row));
  auto isTableRow = [&](size_t i, size_t j) {
    // i,j 两行同列数>=3 且列起点对齐 -> 同一表格。
    if (allCells[i].size() < 3 || allCells[i].size() != allCells[j].size())
      return false;
    for (size_t c = 0; c < allCells[i].size(); ++c)
      if (std::abs(allCells[i][c].first - allCells[j][c].first) > 12.0)
        return false;
    return true;
  };
  for (size_t i = 0; i < rows.size();) {
    bool table = i + 1 < rows.size() && isTableRow(i, i + 1);
    if (!table) {
      std::string text = rowText(rows[i]);
      if (!trim(text).empty()) lines.push_back(text);
      ++i;
      continue;
    }
    size_t j = i + 1;
    while (j + 1 < rows.size() && isTableRow(i, j + 1)) ++j;
    for (size_t k = i; k <= j; ++k) {
      std::string text;
      for (size_t c = 0; c < allCells[k].size(); ++c) {
        if (c) text += '\t';
        text += trim(allCells[k][c].second);
      }
      if (!trim(text).empty()) lines.push_back(text);
    }
    i = j + 1;
  }
  return lines;
}

// 递归 XY-cut 多栏：找纵向空白带（无 run 跨越，或跨越者只是栏外
// 标题/页脚）分左右，递归至多 4 栏（depth<2 两次切分）。
bool looksLikeTable(const std::vector<PdfTextRun>& runs) {
  // 与 mergeRunsToLines 同口径的粗判：>=2 行、每行 >=3 单元格、
  // 列起点对齐。只为在切栏前拦下表格，细判仍在 merge 内。
  double tol = 2.0;
  for (const auto& r : runs)
    if (r.fontSize > 0) tol = std::max(tol, r.fontSize * 0.5);
  std::vector<std::vector<PdfTextRun>> rows;
  std::vector<PdfTextRun> sorted = runs;
  std::sort(sorted.begin(), sorted.end(),
            [](const PdfTextRun& a, const PdfTextRun& b) {
              if (a.y != b.y) return a.y > b.y;
              return a.x < b.x;
            });
  for (const auto& r : sorted) {
    if (rows.empty() || std::abs(r.y - rows.back().front().y) > tol)
      rows.push_back({r});
    else
      rows.back().push_back(r);
  }
  if (rows.size() < 2) return false;
  // 与多栏歌词的几何歧义靠单元格长度分：表格单元格多为短词，
  // 歌词栏行较长。平均 >12 字按多栏处理（长单元格表格会漏判，
  // 属基础还原边界）。
  {
    double totalChars = 0;
    for (const auto& r : runs) {
      size_t chars = 0;
      for (unsigned char c : r.text)
        if ((c & 0xC0) != 0x80) ++chars;
      totalChars += static_cast<double>(chars);
    }
    if (!runs.empty() && totalChars / runs.size() > 12.0) return false;
  }
  auto cellStarts = [](std::vector<PdfTextRun> row) {
    std::sort(row.begin(), row.end(),
              [](const PdfTextRun& a, const PdfTextRun& b) {
                return a.x < b.x;
              });
    std::vector<double> starts;
    double prevEnd = 0;
    for (const auto& r : row) {
      double gapAt =
          std::max(14.0, (r.fontSize > 0 ? r.fontSize : 12.0) * 1.4);
      if (starts.empty() || r.x - prevEnd > gapAt) starts.push_back(r.x);
      prevEnd = r.x + std::max(0.0, r.width);
    }
    return starts;
  };
  std::vector<double> first = cellStarts(rows[0]);
  if (first.size() < 3) return false;
  int aligned = 1;
  for (size_t i = 1; i < rows.size(); ++i) {
    std::vector<double> starts = cellStarts(rows[i]);
    if (starts.size() != first.size()) continue;
    bool ok = true;
    for (size_t c = 0; c < first.size(); ++c)
      if (std::abs(starts[c] - first[c]) > 12.0) ok = false;
    if (ok) ++aligned;
  }
  return aligned >= 2;
}
std::vector<std::string> orderBlock(std::vector<PdfTextRun> runs, int depth) {
  if (runs.size() < 4 || depth >= 2) return mergeRunsToLines(runs);
  if (looksLikeTable(runs)) return mergeRunsToLines(runs);
  double minX = runs.front().x, maxEnd = runs.front().x;
  for (const auto& r : runs) {
    minX = std::min(minX, r.x);
    maxEnd = std::max(maxEnd, r.x + std::max(0.0, r.width));
  }
  const double span = maxEnd - minX;
  if (span <= 0) return mergeRunsToLines(runs);
  // 候选 gutter：run 中心点排序后相邻大间隙（沿用双栏判据并递归）。
  std::vector<double> centers;
  for (const auto& r : runs)
    centers.push_back(r.x + std::max(0.0, r.width) * 0.5);
  std::sort(centers.begin(), centers.end());
  double bestGap = std::max(24.0, span * 0.06);
  double gutter = 0;
  bool found = false;
  for (size_t i = 1; i < centers.size(); ++i) {
    const double mid = (centers[i - 1] + centers[i]) * 0.5;
    const double rel = (mid - minX) / span;
    if (rel < 0.15 || rel > 0.85) continue;
    const double gap = centers[i] - centers[i - 1];
    if (gap <= bestGap) continue;
    size_t left = 0, right = 0;
    double lMinY = 1e18, lMaxY = -1e18, rMinY = 1e18, rMaxY = -1e18;
    for (const auto& r : runs) {
      const double c = r.x + std::max(0.0, r.width) * 0.5;
      if (c < mid) {
        ++left;
        lMinY = std::min(lMinY, r.y); lMaxY = std::max(lMaxY, r.y);
      } else {
        ++right;
        rMinY = std::min(rMinY, r.y); rMaxY = std::max(rMaxY, r.y);
      }
    }
    if (left < 2 || right < 2) continue;
    if (std::min(lMaxY, rMaxY) < std::max(lMinY, rMinY)) continue;
    bestGap = gap;
    gutter = mid;
    found = true;
  }
  if (!found) return mergeRunsToLines(runs);
  std::vector<PdfTextRun> left, right, spanning;
  for (const auto& r : runs) {
    const double end = r.x + std::max(0.0, r.width);
    if (r.width > 0 && r.x < gutter - 6 && end > gutter + 6)
      spanning.push_back(r);
    else if (r.x + std::max(0.0, r.width) * 0.5 < gutter)
      left.push_back(r);
    else
      right.push_back(r);
  }
  if (left.size() < 2 || right.size() < 2) return mergeRunsToLines(runs);
  // 表格行会横跨多列被误判 spanning：跨栏 run 占多数时不是分栏版面，
  // 回落行合并（表格判定在 mergeRunsToLines 内）。
  if (spanning.size() * 2 > runs.size()) return mergeRunsToLines(runs);
  double colTop = -1e18, colBottom = 1e18;
  for (const auto* col : {&left, &right})
    for (const auto& r : *col) {
      colTop = std::max(colTop, r.y);
      colBottom = std::min(colBottom, r.y);
    }
  std::vector<PdfTextRun> head, tail, middle;
  for (const auto& r : spanning) {
    if (r.y > colTop) head.push_back(r);
    else if (r.y < colBottom) tail.push_back(r);
    else middle.push_back(r);
  }
  std::vector<std::string> out;
  auto append = [&](std::vector<std::string> part) {
    out.insert(out.end(), part.begin(), part.end());
  };
  append(mergeRunsToLines(head));
  append(orderBlock(left, depth + 1));
  append(orderBlock(right, depth + 1));
  append(mergeRunsToLines(middle));
  append(mergeRunsToLines(tail));
  return out;
}
}  // namespace
std::vector<std::string> orderPdfTextRuns(
    const std::vector<PdfTextRun>& runsIn, double pageWidth) {
  (void)pageWidth;  // 1.1.0 起按文本跨度判栏，页宽仅保留参数兼容
  std::map<int, std::vector<PdfTextRun>> byPage;
  for (const auto& r : runsIn)
    if (!trim(r.text).empty()) byPage[r.page].push_back(r);
  std::vector<std::string> out;
  for (auto& [page, runs] : byPage) {
    (void)page;
    // 旋转归一：按 run.rotation 把坐标转到阅读系（u 沿行、v 向上），
    // 之后多栏/表格/行序逻辑与正放页完全一致。整页 /Rotate 与 Tm
    // 旋转都在提取时折进 rotation；混排旋转侧栏按各自方向归一，
    // 位置关系为近似（基础还原边界，见 import.hpp）。
    for (auto& r : runs) {
      int rot = ((r.rotation % 360) + 360) % 360;
      double x = r.x, y = r.y;
      if (rot == 90) { r.x = y; r.y = -x; }
      else if (rot == 180) { r.x = -x; r.y = -y; }
      else if (rot == 270) { r.x = -y; r.y = x; }
      r.rotation = 0;
    }
    auto lines = orderBlock(runs, 0);
    out.insert(out.end(), lines.begin(), lines.end());
  }
  return out;
}
std::string orderPdfTextRunsToText(const std::vector<PdfTextRun>& runs,
                                   double pageWidth) {
  std::string out;
  for (const std::string& line : orderPdfTextRuns(runs, pageWidth)) {
    if (!out.empty()) out += '\n';
    out += line;
  }
  if (!out.empty()) out += '\n';
  return out;
}

}  // namespace lyriccore
