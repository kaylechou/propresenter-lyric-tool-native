#include "lyriccore/zip.hpp"
#include <array>
#include <ctime>
namespace lyriccore {
namespace {
// 编译期生成 CRC 表：无懒初始化、无静态可变状态，多线程并发调用安全。
constexpr std::array<uint32_t, 256> makeCrc32Table() {
  std::array<uint32_t, 256> table{};
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t c = i;
    for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    table[i] = c;
  }
  return table;
}
constexpr std::array<uint32_t, 256> kCrc32Table = makeCrc32Table();
uint32_t crc32(const std::vector<uint8_t>& data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (uint8_t b : data) crc = kCrc32Table[(crc ^ b) & 0xFF] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}
void put16(std::vector<uint8_t>& o, uint32_t v) {
  o.push_back(static_cast<uint8_t>(v & 0xFF));
  o.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}
void put32(std::vector<uint8_t>& o, uint32_t v) {
  put16(o, v & 0xFFFF);
  put16(o, (v >> 16) & 0xFFFF);
}
}  // namespace

std::vector<uint8_t> zipStored(const std::vector<ZipEntry>& entries,
                               bool fixedTimestamp) {
  uint32_t dosTime = 0, dosDate = 0x21;  // 1980-01-01（Electron prothemeZip）
  if (!fixedTimestamp) {
    std::time_t now = std::time(nullptr);
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    dosTime = static_cast<uint32_t>((tmv.tm_hour << 11) | (tmv.tm_min << 5) |
                                    (tmv.tm_sec / 2));
    dosDate = static_cast<uint32_t>(((tmv.tm_year - 80) << 9) |
                                    ((tmv.tm_mon + 1) << 5) | tmv.tm_mday);
  }
  std::vector<uint8_t> out;
  struct Central { std::string name; uint32_t crc, size, offset, extAttr; };
  std::vector<Central> centrals;
  for (const auto& e : entries) {
    uint32_t crc = crc32(e.data);
    centrals.push_back({e.name, crc, static_cast<uint32_t>(e.data.size()),
                        static_cast<uint32_t>(out.size()),
                        e.isDirectory ? 0x10u : 0u});
    put32(out, 0x04034b50);            // local file header
    put16(out, 20);                    // version needed
    put16(out, 0x0800);                // flags: UTF-8 names
    put16(out, 0);                     // method: stored
    put16(out, dosTime);
    put16(out, dosDate);
    put32(out, crc);
    put32(out, static_cast<uint32_t>(e.data.size()));  // compressed = stored
    put32(out, static_cast<uint32_t>(e.data.size()));
    put16(out, static_cast<uint32_t>(e.name.size()));
    put16(out, 0);                     // extra len
    out.insert(out.end(), e.name.begin(), e.name.end());
    out.insert(out.end(), e.data.begin(), e.data.end());
  }
  uint32_t cdStart = static_cast<uint32_t>(out.size());
  for (const auto& c : centrals) {
    put32(out, 0x02014b50);            // central directory
    put16(out, 20);                    // version made by
    put16(out, 20);                    // version needed
    put16(out, 0x0800);
    put16(out, 0);
    put16(out, dosTime);
    put16(out, dosDate);
    put32(out, c.crc);
    put32(out, c.size);
    put32(out, c.size);
    put16(out, static_cast<uint32_t>(c.name.size()));
    put16(out, 0); put16(out, 0); put16(out, 0); put16(out, 0);  // extra/comment/disk/int attr
    put32(out, c.extAttr);             // external attr（目录 0x10，其余 0）
    put32(out, c.offset);
    out.insert(out.end(), c.name.begin(), c.name.end());
  }
  uint32_t cdSize = static_cast<uint32_t>(out.size()) - cdStart;
  put32(out, 0x06054b50);              // end of central directory
  put16(out, 0); put16(out, 0);
  put16(out, static_cast<uint32_t>(centrals.size()));
  put16(out, static_cast<uint32_t>(centrals.size()));
  put32(out, cdSize);
  put32(out, cdStart);
  put16(out, 0);                       // comment len
  return out;
}
}  // namespace lyriccore
