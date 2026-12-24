// test_batch_a_hardening.cpp — 批A 高4+相关中 负向/边界单测：
// pbDecode 长度溢出、zipRead Zip64 溢出/条目数/总解压上限、RTF 坏数字
// 无异常钳制、readFileBytes 文本32MB/包128MB、inflateData 无压缩块
// 64MB 上限、buildProBundle 媒体名净化、百度凭证进 POST body、
// cloudOcrConfigError 强制 https（localhost 放行）、腾讯 host 动态解析。
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "lyriccore/extras040.hpp"
#include "lyriccore/import.hpp"

using namespace lyriccore;
static int failures = 0;
static int checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);        \
      ++failures;                                                       \
    }                                                                   \
  } while (0)
#define CHECK_CONTAINS(hay, needle)                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (std::string(hay).find(needle) == std::string::npos) {           \
      std::printf("FAIL %s:%d [%s] missing [%s]\n", __FILE__, __LINE__, \
                  std::string(hay).c_str(), std::string(needle).c_str()); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)
#define CHECK_NOT_CONTAINS(hay, needle)                                 \
  do {                                                                  \
    ++checks;                                                           \
    if (std::string(hay).find(needle) != std::string::npos) {           \
      std::printf("FAIL %s:%d [%s] must not contain [%s]\n", __FILE__,   \
                  __LINE__, std::string(hay).c_str(),                   \
                  std::string(needle).c_str());                         \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

namespace {
// ---- protobuf 构造（RTF 用例走 parseProImport 全链）----
void putVarint(std::vector<uint8_t>* out, uint64_t v) {
  do {
    uint8_t b = v & 0x7F;
    v >>= 7;
    out->push_back(v ? (b | 0x80) : b);
  } while (v);
}
std::vector<uint8_t> pbBytes(int field, const std::vector<uint8_t>& payload) {
  std::vector<uint8_t> out;
  putVarint(&out, (uint64_t)field * 8 + 2);
  putVarint(&out, payload.size());
  out.insert(out.end(), payload.begin(), payload.end());
  return out;
}
std::vector<uint8_t> pbStr(int field, const std::string& s) {
  return pbBytes(field, std::vector<uint8_t>(s.begin(), s.end()));
}
std::vector<uint8_t> pbVar(int field, uint64_t v) {
  std::vector<uint8_t> out;
  putVarint(&out, (uint64_t)field * 8);
  putVarint(&out, v);
  return out;
}
std::vector<uint8_t> cat(std::vector<std::vector<uint8_t>> parts) {
  std::vector<uint8_t> out;
  for (auto& p : parts) out.insert(out.end(), p.begin(), p.end());
  return out;
}
// 最小 .pro：root13 cue -> 10 action(type11) -> 23 -> 2 -> 1 base
// -> 1 wrapper -> 1 element -> 13 text -> 5 rtf
std::vector<uint8_t> proWithRtf(const std::string& rtf) {
  auto text = pbStr(5, rtf);
  auto element = pbBytes(13, text);
  auto wrapper = pbBytes(1, element);
  auto base = pbBytes(1, wrapper);
  auto pres = pbBytes(1, base);
  auto slide = pbBytes(2, pres);
  auto action = cat({pbVar(9, 11), pbBytes(23, slide)});
  auto cue = pbBytes(10, action);
  return pbBytes(13, cue);
}

// ---- zip 本地文件头构造 ----
void put16(std::vector<uint8_t>* out, uint32_t v) {
  out->push_back(v & 0xFF);
  out->push_back((v >> 8) & 0xFF);
}
void put32(std::vector<uint8_t>* out, uint32_t v) {
  for (int i = 0; i < 4; ++i) out->push_back((v >> (8 * i)) & 0xFF);
}
void put64(std::vector<uint8_t>* out, uint64_t v) {
  for (int i = 0; i < 8; ++i) out->push_back((v >> (8 * i)) & 0xFF);
}
std::vector<uint8_t> zipEntry(const std::string& name,
                              const std::vector<uint8_t>& data,
                              uint32_t method = 0,
                              uint32_t compOverride = 0xFFFFFFFEu,
                              uint32_t rawOverride = 0xFFFFFFFEu,
                              const std::vector<uint8_t>& extra = {}) {
  std::vector<uint8_t> out;
  put32(&out, 0x04034b50);
  put16(&out, 45);  // version
  put16(&out, 0);   // flags
  put16(&out, method);
  put16(&out, 0);
  put16(&out, 0);  // time/date
  put32(&out, 0);  // crc（zipRead 不验）
  put32(&out, compOverride == 0xFFFFFFFEu ? (uint32_t)data.size()
                                          : compOverride);
  put32(&out, rawOverride == 0xFFFFFFFEu ? (uint32_t)data.size()
                                         : rawOverride);
  put16(&out, (uint32_t)name.size());
  put16(&out, (uint32_t)extra.size());
  out.insert(out.end(), name.begin(), name.end());
  out.insert(out.end(), extra.begin(), extra.end());
  out.insert(out.end(), data.begin(), data.end());
  return out;
}
std::vector<uint8_t> zip64Extra(uint64_t raw, uint64_t comp) {
  std::vector<uint8_t> extra;
  put16(&extra, 0x0001);
  put16(&extra, 16);
  put64(&extra, raw);
  put64(&extra, comp);
  return extra;
}

// ---- DEFLATE 固定哈夫曼重复串：小输入膨胀到指定字节数 ----
struct BitWriter {
  std::vector<uint8_t> bytes;
  uint32_t buf = 0;
  int cnt = 0;
  void bits(uint32_t v, int n) {
    buf |= v << cnt;
    cnt += n;
    while (cnt >= 8) {
      bytes.push_back(buf & 0xFF);
      buf >>= 8;
      cnt -= 8;
    }
  }
  void huff(uint32_t code, int n) {  // 哈夫曼码按 MSB 先行
    uint32_t rev = 0;
    for (int i = 0; i < n; ++i) rev = (rev << 1) | ((code >> i) & 1);
    bits(rev, n);
  }
  void finish() {
    if (cnt > 0) bytes.push_back(buf & 0xFF);
    buf = 0;
    cnt = 0;
  }
};
void litSym(BitWriter* w, int sym) {
  if (sym < 144) w->huff(0x30 + sym, 8);
  else if (sym < 256) w->huff(0x190 + (sym - 144), 9);
  else if (sym < 280) w->huff(sym - 256, 7);
  else w->huff(0xC0 + (sym - 280), 8);
}
std::vector<uint8_t> deflateRepeat(size_t total) {
  static const uint16_t kBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15,
                                   17, 19, 23, 27, 31, 35, 43, 51, 59, 67,
                                   83, 99, 115, 131, 163, 195, 227, 258};
  static const uint8_t kExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2,
                                   2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  BitWriter w;
  w.bits(1, 1);  // BFINAL
  w.bits(1, 2);  // BTYPE=01 固定哈夫曼
  litSym(&w, 'A');
  size_t done = 1;
  while (done < total) {
    size_t remain = total - done;
    if (remain < 3) {
      litSym(&w, 'A');
      ++done;
      continue;
    }
    size_t len = remain > 258 ? 258 : remain;
    int idx = 28;
    while (idx > 0 && kBase[idx] > len) --idx;
    litSym(&w, 257 + idx);
    if (kExtra[idx]) w.bits((uint32_t)(len - kBase[idx]), kExtra[idx]);
    w.huff(0, 5);  // 距离码 0 = 距离 1
    done += len;
  }
  litSym(&w, 256);
  w.finish();
  return w.bytes;
}
bool hasHeader(const CloudHttpRequest& r, const std::string& name,
               const std::string& value) {
  for (auto& kv : r.headers)
    if (kv.first == name && kv.second == value) return true;
  return false;
}
std::string headerValue(const CloudHttpRequest& r, const std::string& name) {
  for (auto& kv : r.headers)
    if (kv.first == name) return kv.second;
  return "";
}
}  // namespace

int main() {
  constexpr size_t kMiB = 1024 * 1024;

  // ---- pbDecode：ln 接近 2^64 不得回绕绕过 ----
  {
    std::vector<uint8_t> evil = {0x0A};  // field1 wire2
    putVarint(&evil, UINT64_MAX);
    evil.push_back('x');
    auto r = parseProImport(evil);
    CHECK(!r.ok);
    CHECK_CONTAINS(r.error, "无法解析");
    // ln 恰好比剩余多 1
    std::vector<uint8_t> over = {0x0A, 0x05, 'a', 'b'};
    CHECK(!parseProImport(over).ok);
    // wire1 截断
    std::vector<uint8_t> trunc = {0x09, 0x01, 0x02};
    CHECK(!parseProImport(trunc).ok);
  }

  // ---- RTF：坏十六进制/超长数字不抛异常、钳制后仍出文本 ----
  {
    auto r = parseProImport(proWithRtf(
        "{\\rtf1 \\'zzHello \\'41 \\fs99999999999999999999999 World"
        "\\u99999999999999999999? \\par}"));
    CHECK(r.ok);
    CHECK(!r.pages.empty());
    if (!r.pages.empty() && !r.pages[0].lines.empty()) {
      CHECK_CONTAINS(r.pages[0].lines[0], "Hello");
      CHECK_CONTAINS(r.pages[0].lines[0], "A");
      CHECK_CONTAINS(r.pages[0].lines[0], "World");
    }
    // 负数超长同样钳制
    auto r2 = parseProImport(
        proWithRtf("{\\rtf1 \\fs-99999999999999999999 Text\\par}"));
    CHECK(r2.ok);
  }

  // ---- zipRead：Zip64 溢出/坏附加字段/条目数/总解压上限 ----
  {
    std::vector<ZipReadEntry> out;
    std::string err;
    // 合法 zip64（真实大小在附加字段）
    auto good = zipEntry("a.txt", {'h', 'i'}, 0, 0xFFFFFFFFu, 0xFFFFFFFFu,
                         zip64Extra(2, 2));
    CHECK(zipRead(good, &out, &err));
    CHECK(out.size() == 1 && out[0].data.size() == 2);
    // zip64 compSize = 2^64-1：不得回绕、整包拒且 out 清空
    auto evilComp = zipEntry("a.txt", {'h', 'i'}, 0, 0xFFFFFFFFu,
                             0xFFFFFFFFu, zip64Extra(2, UINT64_MAX));
    CHECK(!zipRead(evilComp, &out, &err));
    CHECK(out.empty());
    CHECK_CONTAINS(err, "越界");
    // zip64 rawSize 声明超 128MB
    auto evilRaw = zipEntry("a.txt", {'h', 'i'}, 0, 0xFFFFFFFFu,
                            0xFFFFFFFFu, zip64Extra(128ull * kMiB + 1, 2));
    CHECK(!zipRead(evilRaw, &out, &err));
    CHECK_CONTAINS(err, "128MB");
    // zip64 附加字段截断（声明 4 字节，不够一个 u64）
    std::vector<uint8_t> shortExtra;
    put16(&shortExtra, 0x0001);
    put16(&shortExtra, 4);
    put32(&shortExtra, 2);
    auto trunc = zipEntry("a.txt", {'h', 'i'}, 0, 0xFFFFFFFFu, 0xFFFFFFFFu,
                          shortExtra);
    CHECK(!zipRead(trunc, &out, &err));
    CHECK_CONTAINS(err, "附加字段");
    // 附加字段长度越出 extra 区
    std::vector<uint8_t> overExtra;
    put16(&overExtra, 0x0001);
    put16(&overExtra, 100);
    auto over = zipEntry("a.txt", {'h', 'i'}, 0, 0xFFFFFFFFu, 0xFFFFFFFFu,
                         overExtra);
    CHECK(!zipRead(over, &out, &err));
    // 条目数边界：1024 过、1025 拒
    std::vector<uint8_t> many;
    for (int i = 0; i < 1024; ++i) {
      auto e = zipEntry("f" + std::to_string(i), {'x'});
      many.insert(many.end(), e.begin(), e.end());
    }
    CHECK(zipRead(many, &out, &err));
    CHECK(out.size() == 1024);
    auto oneMore = zipEntry("extra", {'x'});
    many.insert(many.end(), oneMore.begin(), oneMore.end());
    CHECK(!zipRead(many, &out, &err));
    CHECK(out.empty());
    CHECK_CONTAINS(err, "1024");
    // 实际总解压超 128MB：两条各膨胀 64MB（声明 raw 撒谎写 1）+ 1 字节
    auto big = deflateRepeat(64 * kMiB);
    std::vector<uint8_t> bomb;
    for (int i = 0; i < 2; ++i) {
      auto e = zipEntry("big" + std::to_string(i), big, 8,
                        (uint32_t)big.size(), 1);
      bomb.insert(bomb.end(), e.begin(), e.end());
    }
    auto tail = zipEntry("tail", {'x'});
    bomb.insert(bomb.end(), tail.begin(), tail.end());
    CHECK(!zipRead(bomb, &out, &err));
    CHECK(out.empty());
    CHECK_CONTAINS(err, "128MB");
  }

  // ---- inflateData：无压缩块 64MB 上限（超 1 字节拒）----
  {
    // 小 stored 块正常
    std::vector<uint8_t> small = {0x01, 0x03, 0x00, 0xFC, 0xFF,
                                  'a', 'b', 'c'};
    std::string out;
    CHECK(inflateRaw(small.data(), small.size(), &out));
    CHECK(out == "abc");
    // stored 串累计 64MB+1
    std::vector<uint8_t> stored;
    size_t remain = 64 * kMiB + 1;
    while (remain > 0) {
      size_t chunk = remain > 65535 ? 65535 : remain;
      remain -= chunk;
      stored.push_back(remain == 0 ? 0x01 : 0x00);
      put16(&stored, (uint32_t)chunk);
      put16(&stored, (uint32_t)(chunk ^ 0xFFFF));
      stored.insert(stored.end(), chunk, 'A');
    }
    CHECK(!inflateRaw(stored.data(), stored.size(), &out));
    CHECK(out.empty());
  }

  // ---- readFileBytes 上限：文本 32MB / 包 128MB（稀疏文件）----
  {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / "batch_a_hardening_tests";
    std::error_code ec;
    fs::create_directories(dir, ec);
    auto makeSparse = [&](const char* name, uintmax_t size) {
      fs::path p = dir / name;
      { std::ofstream f(p, std::ios::binary); }
      fs::resize_file(p, size, ec);
      return p.string();
    };
    auto bigTxt = makeSparse("big.txt", 32 * kMiB + 1);
    auto r1 = importTextFile(bigTxt);
    CHECK(!r1.ok);
    CHECK_CONTAINS(r1.error, "32MB");
    auto r1b = importFile(bigTxt);
    CHECK(!r1b.ok);
    CHECK_CONTAINS(r1b.error, "32MB");
    auto bigPdf = makeSparse("big.pdf", 128 * kMiB + 1);
    auto r2 = importPdfFile(bigPdf);
    CHECK(!r2.ok);
    CHECK_CONTAINS(r2.error, "128MB");
    auto bigDocx = makeSparse("big.docx", 128 * kMiB + 1);
    auto r3 = importFile(bigDocx);
    CHECK(!r3.ok);
    CHECK_CONTAINS(r3.error, "128MB");
    // 正常小文本不受影响
    fs::path small = dir / "small.txt";
    { std::ofstream f(small); f << "奇异恩典\n何等甘甜\n"; }
    CHECK(importTextFile(small.string()).ok);
    fs::remove_all(dir, ec);
  }

  // ---- buildProBundle：media/poster 名净化防穿越 ----
  {
    auto bundle = buildProBundle("歌", {1, 2, 3}, "../../evil.mp4", {9},
                                 "..\\..\\poster.png", {8});
    std::vector<ZipReadEntry> entries;
    std::string err;
    CHECK(zipRead(bundle, &entries, &err));
    bool hasMedia = false, hasPoster = false;
    for (auto& e : entries) {
      CHECK_NOT_CONTAINS(e.name, "..");
      if (e.name == "Media/evil.mp4") hasMedia = true;
      if (e.name == "Media/poster.png") hasPoster = true;
    }
    CHECK(hasMedia && hasPoster);
    // 净化后为 .. 的不打包
    auto bundle2 = buildProBundle("歌", {1}, "..", {9}, "/", {8});
    CHECK(zipRead(bundle2, &entries, &err));
    for (auto& e : entries)
      CHECK(e.name == "Media/" || e.name.rfind("Media/", 0) != 0);
  }

  // ---- 百度 token：凭证进 POST body，不进 URL ----
  {
    CloudOcrConfig c;
    c.provider = "baidu";
    c.apiKey = "AK 1";
    c.secretKey = "SK/2";
    auto req = buildBaiduTokenRequest(c);
    CHECK(req.method == "POST");
    CHECK(req.url == "https://aip.baidubce.com/oauth/2.0/token");
    CHECK_NOT_CONTAINS(req.url, "client_secret");
    CHECK_NOT_CONTAINS(req.url, "AK");
    CHECK_CONTAINS(req.body, "grant_type=client_credentials");
    CHECK_CONTAINS(req.body, "client_id=AK%201");
    CHECK_CONTAINS(req.body, "client_secret=SK%2F2");
  }

  // ---- cloudOcrConfigError：强制 https，localhost 放行 ----
  {
    auto cfg = [](const std::string& ep) {
      CloudOcrConfig c;
      c.endpoint = ep;
      c.apiKey = "k";
      return c;
    };
    CHECK(cloudOcrConfigError(cfg("https://example.com/ocr")).empty());
    CHECK(cloudOcrConfigError(cfg("HTTPS://EXAMPLE.COM/ocr")).empty());
    CHECK(cloudOcrConfigError(cfg("http://localhost:8080/ocr")).empty());
    CHECK(cloudOcrConfigError(cfg("http://127.0.0.1:8080/ocr")).empty());
    CHECK(cloudOcrConfigError(cfg("http://[::1]:8080/ocr")).empty());
    std::string e1 = cloudOcrConfigError(cfg("http://example.com/ocr"));
    CHECK_CONTAINS(e1, "https://");
    CHECK_CONTAINS(e1, "localhost");
    // userinfo 伪装：真实 host 是 evil.com
    CHECK(!cloudOcrConfigError(cfg("http://localhost@evil.com/ocr")).empty());
    CHECK(!cloudOcrConfigError(cfg("http://localhost.evil.com/ocr")).empty());
    CHECK(!cloudOcrConfigError(cfg("ftp://example.com/ocr")).empty());
    CHECK(!cloudOcrConfigError(cfg("https://")).empty());
    CHECK(!cloudOcrConfigError(cfg("example.com/ocr")).empty());
  }

  // ---- 腾讯 OCR：host 从端点动态解析进 Host 头与签名 ----
  {
    CloudOcrConfig c;
    c.provider = "tencent";
    c.apiKey = "AKIDtest";
    c.secretKey = "secret";
    auto def = buildCloudOcrRequest(c, "QUJD", "image/png", "", 1700000000);
    CHECK(hasHeader(def, "Host", "ocr.tencentcloudapi.com"));
    c.endpoint = "https://ocr.ap-guangzhou.tencentcloudapi.com";
    auto regional =
        buildCloudOcrRequest(c, "QUJD", "image/png", "", 1700000000);
    CHECK(hasHeader(regional, "Host",
                    "ocr.ap-guangzhou.tencentcloudapi.com"));
    CHECK(headerValue(regional, "Authorization") !=
          headerValue(def, "Authorization"));
    c.endpoint = "https://proxy.example.com:8443/ocr";
    auto proxied =
        buildCloudOcrRequest(c, "QUJD", "image/png", "", 1700000000);
    CHECK(hasHeader(proxied, "Host", "proxy.example.com:8443"));
  }

  // ---- N4：probundle title 控制字符净化 ----
  {
    std::string title = std::string("歌\r\n名\x01\x7f/../x");
    auto bundle = buildProBundle(title, {1,2,3}, "", {}, "", {});
    std::string raw(bundle.begin(), bundle.end());
    // zip 二进制头本身含控制字节，只核条目名已净化
    CHECK_CONTAINS(raw, "歌__名___.._x.pro");
    auto dotdot = buildProBundle("..", {1}, "", {}, "", {});
    std::string raw2(dotdot.begin(), dotdot.end());
    CHECK_CONTAINS(raw2, "Untitled.pro");
  }
  // ---- N5：腾讯响应形状不对显式报错，不当空文本 ----
  {
    CloudOcrConfig c; c.provider = "tencent";
    CloudHttpResponse r; r.status = 200; r.body = "{\"foo\":1}";
    auto st = parseCloudOcrResponse(c, r);
    CHECK(!st.ok);
    CHECK(st.state == CloudOcrState::UnknownError);
    CHECK_CONTAINS(st.messageZh, "无法解析");
    r.body = "{\"Response\":{\"TextDetections\":[]}}";
    auto st2 = parseCloudOcrResponse(c, r);
    CHECK(st2.state == CloudOcrState::EmptyText);
    r.body = "{\"Response\":{\"TextDetections\":[{\"DetectedText\":\"你好\"}]}}";
    auto st3 = parseCloudOcrResponse(c, r);
    CHECK(st3.ok); CHECK_CONTAINS(st3.text, "你好");
  }

  if (failures == 0)
    std::printf("test_batch_a_hardening OK (%d checks)\n", checks);
  return failures ? 1 : 0;
}
