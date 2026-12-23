#pragma once
// 最小 protobuf wire 写入子集（core 内部共用：pro_export / protheme_export）。
// 字段号来自 21.4.2 恢复 schema + 真实样件（PREPARATION.md 第 4 节、
// PRO_EXPORT_GAPS.md）。不用 protoc 生成全量 schema。
// Wire order note: fields are always written in ascending field-number order
// so parse->serialize with the recovered schema is byte-identical.
#include "lyriccore/rtf.hpp"  // Rgb
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
namespace lyriccore::wire {
using Bytes = std::vector<uint8_t>;
inline void varint(Bytes& o, uint64_t v) { while (v >= 0x80) { o.push_back((v & 0x7F) | 0x80); v >>= 7; } o.push_back(v & 0x7F); }
inline void tag(Bytes& o, int field, int wireType) { varint(o, (uint64_t(field) << 3) | wireType); }
inline void lenField(Bytes& o, int field, const Bytes& payload) { tag(o, field, 2); varint(o, payload.size()); o.insert(o.end(), payload.begin(), payload.end()); }
inline void strField(Bytes& o, int field, const std::string& s) { lenField(o, field, Bytes(s.begin(), s.end())); }
inline void varField(Bytes& o, int field, uint64_t v) { tag(o, field, 0); varint(o, v); }
inline void dblField(Bytes& o, int field, double d) { tag(o, field, 1); uint8_t b[8]; std::memcpy(b, &d, 8); o.insert(o.end(), b, b + 8); }
inline void fltField(Bytes& o, int field, float f) { tag(o, field, 5); uint8_t b[4]; std::memcpy(b, &f, 4); o.insert(o.end(), b, b + 4); }

inline Bytes uuidMsg(const std::string& s) { Bytes o; strField(o, 1, s); return o; }
inline Bytes colorMsg(Rgb c, double alpha = 1.0) {
  Bytes o; fltField(o, 1, (float)c.r); fltField(o, 2, (float)c.g); fltField(o, 3, (float)c.b); fltField(o, 4, (float)alpha); return o;
}
inline Bytes boundsMsg(double x, double y, double w, double h) {
  Bytes origin; dblField(origin, 1, x); dblField(origin, 2, y);
  Bytes size; dblField(size, 1, w); dblField(size, 2, h);
  Bytes bounds; lenField(bounds, 1, origin); lenField(bounds, 2, size);
  return bounds;
}
inline std::string genUuid() {
  // thread_local：mt19937_64 非线程安全，共享静态实例并发调用是数据竞争。
  thread_local std::mt19937_64 rng{std::random_device{}()};
  char buf[40];
  uint64_t a = rng(), b = rng();
  std::snprintf(buf, sizeof(buf), "%08x-%04x-4%03x-%04x-%012llx",
    (unsigned)(a >> 32), (unsigned)((a >> 16) & 0xFFFF), (unsigned)(a & 0xFFF),
    (unsigned)(0x8000 | ((b >> 48) & 0x3FFF)), (unsigned long long)(b & 0xFFFFFFFFFFFFULL));
  return buf;
}
struct UuidSource {
  const std::vector<std::string>& preset; size_t i = 0;
  std::string next() { return i < preset.size() ? preset[i++] : genUuid(); }
};
}  // namespace lyriccore::wire
