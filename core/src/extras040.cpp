#include "lyriccore/extras040.hpp"
#include "lyriccore/import.hpp"  // inflateRaw
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <set>
#include <unordered_set>
namespace lyriccore {
namespace {
// ---------- protobuf wire 读取（照 Electron pbDecode/impPbFields） ----------
struct PbField {
  int field = 0, wire = 0;
  uint64_t varint = 0;
  double num = 0;  // wire 1/5
  std::vector<uint8_t> bytes;
};
bool pbDecode(const uint8_t* d, size_t n, std::vector<PbField>* out) {
  size_t pos = 0;
  auto rdVarint = [&](uint64_t* v) {
    uint64_t r = 0; int shift = 0;
    while (pos < n && shift < 70) {
      uint8_t b = d[pos++];
      r |= (uint64_t)(b & 127) << (shift < 64 ? shift : 63);
      shift += 7;
      if (!(b & 128)) { *v = r; return true; }
    }
    return false;
  };
  while (pos < n) {
    uint64_t tag;
    if (!rdVarint(&tag)) return false;
    PbField f;
    f.field = (int)(tag / 8); f.wire = (int)(tag % 8);
    if (f.field <= 0) return false;
    if (f.wire == 0) {
      if (!rdVarint(&f.varint)) return false;
      f.num = (double)f.varint;
    } else if (f.wire == 1) {
      if (n - pos < 8) return false;
      double v; std::memcpy(&v, d + pos, 8); pos += 8; f.num = v;
    } else if (f.wire == 5) {
      if (n - pos < 4) return false;
      float v; std::memcpy(&v, d + pos, 4); pos += 4; f.num = v;
    } else if (f.wire == 2) {
      uint64_t ln;
      // 不做 pos+ln：ln 可为接近 2^64 的恶意 varint，相加会回绕绕过检查。
      if (!rdVarint(&ln) || ln > n - pos) return false;
      f.bytes.assign(d + pos, d + pos + (size_t)ln);
      pos += (size_t)ln;
    } else return false;
    out->push_back(std::move(f));
  }
  return true;
}
bool pbDecode(const std::vector<uint8_t>& b, std::vector<PbField>* out) {
  return pbDecode(b.data(), b.size(), out);
}
const std::vector<uint8_t>* pbFirst(const std::vector<PbField>& fs, int f) {
  for (auto& x : fs) if (x.field == f && x.wire == 2) return &x.bytes;
  return nullptr;
}
std::vector<const std::vector<uint8_t>*> pbAll(const std::vector<PbField>& fs, int f) {
  std::vector<const std::vector<uint8_t>*> o;
  for (auto& x : fs) if (x.field == f && x.wire == 2) o.push_back(&x.bytes);
  return o;
}
bool pbNum(const std::vector<PbField>& fs, int f, double* v) {
  for (auto& x : fs)
    if (x.field == f && x.wire != 2) { *v = x.num; return true; }
  return false;
}
std::string pbStr(const std::vector<uint8_t>* b) {
  if (!b) return "";
  return std::string(b->begin(), b->end());
}
std::string trimStr(const std::string& s) { return trim(s); }

// RTF 按段解析（照 Electron pbRtfParas）：返回 (text, pt)
std::vector<std::pair<std::string, double>> rtfParas(const std::string& rtf) {
  std::vector<std::pair<std::string, double>> paras;
  std::string cur; double curFs = 0;
  auto flush = [&] {
    std::string t = trimStr(cur);
    if (!t.empty()) paras.push_back({t, curFs ? curFs / 2 : 0});
    cur.clear();
  };
  auto skipGroup = [&](size_t pos) {
    int depth = 0;
    while (pos < rtf.size()) {
      if (rtf[pos] == '{') ++depth;
      else if (rtf[pos] == '}') { if (--depth <= 0) { ++pos; break; } }
      ++pos;
    }
    return pos;
  };
  size_t i = 0, n = rtf.size();
  while (i < n) {
    char ch = rtf[i];
    if (ch == '{') {
      std::string head = rtf.substr(i + 1, 9);
      if (head.rfind("\\fonttbl", 0) == 0 || head.rfind("\\colortbl", 0) == 0 ||
          head.rfind("\\*", 0) == 0) { i = skipGroup(i); continue; }
      ++i; continue;
    }
    if (ch == '}') { ++i; continue; }
    if (ch == '\\') {
      size_t j = i + 1;
      if (j < n && rtf[j] == '\'') {
        if (j + 2 < n) {
          // from_chars 无异常：\'zz 等坏十六进制直接跳过，不抛 stoi 异常。
          int v = 0;
          const char* first = rtf.data() + j + 1;
          auto res = std::from_chars(first, first + 2, v, 16);
          if (res.ec == std::errc() && res.ptr == first + 2)
            cur += (char)v;
        }
        i = j + 3; continue;
      }
      std::string word;
      while (j < n && std::isalpha((unsigned char)rtf[j])) word += rtf[j++];
      bool neg = false;
      if (j < n && rtf[j] == '-') { neg = true; ++j; }
      size_t numBegin = j;
      while (j < n && std::isdigit((unsigned char)rtf[j])) ++j;
      long num = 0;
      if (j > numBegin) {
        // from_chars 无异常 + 钳制：超长数字串（如 \fs999...9）溢出时
        // 钳到上限而非 stol 抛 out_of_range；RTF 参数远小于此上限。
        constexpr long kMaxRtfParam = 1000000;
        long parsed = 0;
        auto res = std::from_chars(rtf.data() + numBegin, rtf.data() + j,
                                   parsed);
        num = res.ec == std::errc::result_out_of_range
                  ? kMaxRtfParam
                  : std::min(parsed, kMaxRtfParam);
      }
      if (neg) num = -num;
      if (j < n && rtf[j] == ' ') ++j;
      if (word == "par" || word == "line") flush();
      else if (word == "tab") cur += ' ';
      else if (word == "u") {
        long code = num < 0 ? num + 65536 : num;
        if (code > 0 && code < 0x110000) cur += encodeUtf8((char32_t)code);
        if (j < n) ++j;  // 备用字符
      } else if (word == "fs") curFs = (double)num;
      i = j; continue;
    }
    cur += ch; ++i;
  }
  flush();
  return paras;
}
// 分组名归一（2026-12-31）：样件组名主歌1/2/3 与内部段落名
// 主歌一/二/三是同一类，导入统一成内部名，再导出由 pro_export
// 映射回样件名+共享 ID，不新建重复分组语义。
std::string normalizeGroupName(const std::string& name) {
  static const char* kCn[] = {"一","二","三","四","五",
                              "六","七","八","九","十"};
  const std::string prefix = "主歌";
  if (name.rfind(prefix, 0) != 0) return name;
  std::string rest = name.substr(prefix.size());
  if (rest.empty() || rest.size() > 2) return name;
  int n = 0;
  for (char c : rest) {
    if (c < '0' || c > '9') return name;
    n = n * 10 + (c - '0');
  }
  if (n < 1 || n > 10) return name;
  return prefix + kCn[n - 1];
}
std::string hotKeyText(double code) {
  // Electron proHotKeyText：1=A ... 26=Z（分组快捷键码）
  int c = (int)std::llround(code);
  if (c >= 1 && c <= 26) return std::string(1, char('A' + c - 1));
  return "";
}
}  // namespace

ProImportResult parseProImport(const std::vector<uint8_t>& bytes) {
  ProImportResult r;
  std::vector<PbField> root;
  if (!pbDecode(bytes, &root)) { r.error = "文件无法解析（不是有效的 .pro）"; return r; }
  r.name = pbStr(pbFirst(root, 3));
  r.notes = pbStr(pbFirst(root, 7));
  if (auto* ccliB = pbFirst(root, 14)) {
    std::vector<PbField> cf;
    if (pbDecode(*ccliB, &cf)) {
      r.ccli.author = pbStr(pbFirst(cf, 1));
      r.ccli.artist = pbStr(pbFirst(cf, 2));
      r.ccli.songTitle = pbStr(pbFirst(cf, 3));
      r.ccli.publisher = pbStr(pbFirst(cf, 4));
      double v;
      if (pbNum(cf, 5, &v)) r.ccli.year = (int)v;
      if (pbNum(cf, 6, &v)) r.ccli.number = (int)v;
    }
  }
  r.artist = r.ccli.artist;
  std::map<std::string, std::string> cueLabel;
  std::map<std::string, std::string> groupNameByUuid;
  auto pbUuidStr = [](const std::vector<uint8_t>* b) {
    if (!b) return std::string();
    std::vector<PbField> f;
    return pbDecode(*b, &f) ? pbStr(pbFirst(f, 1)) : std::string();
  };
  for (auto* cgB : pbAll(root, 12)) {
    std::vector<PbField> cgf;
    if (!pbDecode(*cgB, &cgf)) continue;
    std::string gName;
    if (auto* gB = pbFirst(cgf, 1)) {
      std::vector<PbField> gf;
      if (pbDecode(*gB, &gf)) {
        gName = normalizeGroupName(pbStr(pbFirst(gf, 2)));
        std::string gUuid = pbUuidStr(pbFirst(gf, 1));
        if (!gUuid.empty()) groupNameByUuid[gUuid] = gName;
        if (auto* hkB = pbFirst(gf, 4)) {
          std::vector<PbField> hkF; double code;
          if (pbDecode(*hkB, &hkF) && pbNum(hkF, 1, &code)) {
            std::string t = hotKeyText(code);
            if (!gName.empty() && !t.empty()) r.hotKeys[gName] = t;
          }
        }
      }
    }
    for (auto* idB : pbAll(cgf, 2)) {
      std::vector<PbField> idf;
      if (pbDecode(*idB, &idf)) {
        std::string s = pbStr(pbFirst(idf, 1));
        if (!s.empty()) cueLabel[s] = gName;
      }
    }
  }
  std::vector<std::string> cueOrder;  // 导出 cue 序 uuid（timeline 解析用）
  int idx = 0;
  for (auto* cueB : pbAll(root, 13)) {
    ++idx;
    std::vector<PbField> cueF;
    if (!pbDecode(*cueB, &cueF)) { r.errors.push_back("第 " + std::to_string(idx) + " 页解析失败"); continue; }
    std::string cueId;
    if (auto* idB = pbFirst(cueF, 1)) {
      std::vector<PbField> idf;
      if (pbDecode(*idB, &idf)) cueId = pbStr(pbFirst(idf, 1));
    }
    cueOrder.push_back(cueId);
    ProImportPage page;
    auto it = cueLabel.find(cueId);
    if (it != cueLabel.end()) page.label = it->second;
    bool haveText = false;
    std::string rtf;
    for (auto* actB : pbAll(cueF, 10)) {
      std::vector<PbField> af; double type;
      if (!pbDecode(*actB, &af) || !pbNum(af, 9, &type) || type != 11) continue;
      auto* slideB = pbFirst(af, 23);
      if (!slideB) continue;
      std::vector<PbField> stF;
      if (!pbDecode(*slideB, &stF)) continue;
      auto* presB = pbFirst(stF, 2);
      if (!presB) continue;
      std::vector<PbField> psF;
      if (!pbDecode(*presB, &psF)) continue;
      auto* baseB = pbFirst(psF, 1);
      if (!baseB) continue;
      if (page.notes.empty()) {
        if (auto* ntB = pbFirst(psF, 2)) {
          std::vector<PbField> ntF;
          if (pbDecode(*ntB, &ntF)) {
            if (auto* nrtB = pbFirst(ntF, 1)) {
              auto nps = rtfParas(pbStr(nrtB));
              for (size_t k = 0; k < nps.size(); ++k) {
                if (k) page.notes += "\n";
                page.notes += nps[k].first;
              }
            }
          }
        }
      }
      std::vector<PbField> bsF;
      if (!pbDecode(*baseB, &bsF)) continue;
      for (auto* wB : pbAll(bsF, 1)) {
        std::vector<PbField> wF;
        if (!pbDecode(*wB, &wF)) continue;
        auto* elB = pbFirst(wF, 1);
        if (!elB) continue;
        std::vector<PbField> elF;
        if (!pbDecode(*elB, &elF)) continue;
        auto* txB = pbFirst(elF, 13);
        if (!txB) continue;
        std::vector<PbField> txF;
        if (!pbDecode(*txB, &txF)) continue;
        std::string thisRtf = pbStr(pbFirst(txF, 5));
        if (thisRtf.empty() || haveText) continue;
        // 取首个有 RTF 的文本元素（主文本；装饰空文本跳过）
        auto paras0 = rtfParas(thisRtf);
        if (paras0.empty()) continue;
        haveText = true;
        rtf = thisRtf;
        if (auto* aB = pbFirst(txF, 3)) {
          std::vector<PbField> aF;
          if (pbDecode(*aB, &aF)) {
            if (auto* fB = pbFirst(aF, 1)) {
              std::vector<PbField> fF;
              if (pbDecode(*fB, &fF)) {
                page.font = pbStr(pbFirst(fF, 1));
                if (page.font.empty()) page.font = pbStr(pbFirst(fF, 9));
                double sz;
                if (pbNum(fF, 2, &sz)) page.size = sz;
              }
            }
            if (auto* pB = pbFirst(aF, 6)) {
              std::vector<PbField> pF; double al;
              if (pbDecode(*pB, &pF) && pbNum(pF, 1, &al))
                page.align = al == 0 ? 0 : al == 1 ? 1 : 2;
            }
          }
        }
      }
    }
    if (!haveText) { r.errors.push_back("第 " + std::to_string(idx) + " 页无文本元素"); continue; }
    auto paras = rtfParas(rtf);
    if (paras.empty()) { r.errors.push_back("第 " + std::to_string(idx) + " 页 RTF 解析失败"); continue; }
    double maxPt = 0;
    for (auto& p : paras) maxPt = std::max(maxPt, p.second);
    for (auto& p : paras) if (p.second == maxPt) page.lines.push_back(p.first);
    r.pages.push_back(page);
  }
  // 编排（10 selected_arrangement / 11 arrangements）与时间线（17）。
  // 放在页解析之后：timeline pageIndex 按 cueOrder 解析。
  r.selectedArrangementUuid = pbUuidStr(pbFirst(root, 10));
  for (auto* arrB : pbAll(root, 11)) {
    std::vector<PbField> af;
    if (!pbDecode(*arrB, &af)) continue;
    ProArrangementImport a;
    a.uuid = pbUuidStr(pbFirst(af, 1));
    a.name = pbStr(pbFirst(af, 2));
    for (auto* idB : pbAll(af, 3)) {
      std::string gu = pbUuidStr(idB);
      if (gu.empty()) continue;
      a.groupUuids.push_back(gu);
      auto git = groupNameByUuid.find(gu);
      if (git != groupNameByUuid.end()) a.groupNames.push_back(git->second);
    }
    a.selected = !a.uuid.empty() && a.uuid == r.selectedArrangementUuid;
    if (a.selected) r.selectedArrangementName = a.name;
    r.arrangements.push_back(a);
  }
  if (auto* tlB = pbFirst(root, 17)) {
    std::vector<PbField> tf;
    if (pbDecode(*tlB, &tf)) {
      r.timeline.present = true;
      double v;
      if (pbNum(tf, 5, &v)) r.timeline.duration = v;
      if (pbNum(tf, 6, &v)) r.timeline.loop = v != 0;
      if (pbNum(tf, 9, &v)) r.timeline.timecodeEnable = v != 0;
      if (pbNum(tf, 10, &v)) r.timeline.timecodeOffset = v;
      r.timeline.hasAudioAction = pbFirst(tf, 8) != nullptr;
      std::set<std::pair<double, std::string>> seen;
      for (int field : {1, 11})  // cues + cues_v2 两表合并去重
        for (auto* tcB : pbAll(tf, field)) {
          std::vector<PbField> cf;
          if (!pbDecode(*tcB, &cf)) continue;
          ProTimelineCueImport tc;
          if (pbNum(cf, 1, &v)) tc.triggerTime = v;
          tc.cueUuid = pbUuidStr(pbFirst(cf, 2));
          tc.name = pbStr(pbFirst(cf, 3));
          tc.hasAction = pbFirst(cf, 4) != nullptr;
          if (!seen.insert({tc.triggerTime, tc.cueUuid}).second) continue;
          for (size_t i = 0; i < cueOrder.size(); ++i)
            if (!tc.cueUuid.empty() && cueOrder[i] == tc.cueUuid)
              tc.pageIndex = (int)i;
          r.timeline.cues.push_back(tc);
        }
      std::sort(r.timeline.cues.begin(), r.timeline.cues.end(),
                [](const ProTimelineCueImport& a,
                   const ProTimelineCueImport& b) {
                  return a.triggerTime < b.triggerTime;
                });
    }
  }
  if (r.pages.empty()) {
    r.error = r.errors.empty() ? "未找到歌词页" : r.errors[0];
    return r;
  }
  r.ok = true;
  return r;
}

// ---------- zip 读取 ----------
bool zipRead(const std::vector<uint8_t>& b, std::vector<ZipReadEntry>* out,
             std::string* error) {
  // 批A 上限：条目数与总解压量封顶，防 zip 炸弹（条目数/总量任一超限整包拒）。
  constexpr size_t kMaxEntries = 1024;
  constexpr uint64_t kMaxTotalRaw = 128ull * 1024 * 1024;
  auto rd16 = [&](size_t p) { return (uint32_t)b[p] | ((uint32_t)b[p + 1] << 8); };
  auto rd32 = [&](size_t p) {
    return (uint32_t)b[p] | ((uint32_t)b[p + 1] << 8) |
           ((uint32_t)b[p + 2] << 16) | ((uint32_t)b[p + 3] << 24);
  };
  out->clear();
  uint64_t totalRaw = 0;
  size_t pos = 0;
  while (pos + 30 <= b.size()) {
    if (rd32(pos) != 0x04034b50) break;  // 本地文件头结束（中央目录起）
    if (out->size() >= kMaxEntries) {
      if (error) *error = "zip 条目过多（超过 1024 个）";
      out->clear();
      return false;
    }
    uint32_t method = rd16(pos + 8);
    uint64_t compSize = rd32(pos + 18), rawSize = rd32(pos + 22);
    uint32_t nameLen = rd16(pos + 26), extraLen = rd16(pos + 28);
    // 全程减法判界，不做 pos+30+nameLen+extraLen 一类可回绕的加法。
    if (nameLen > b.size() - pos - 30 ||
        extraLen > b.size() - pos - 30 - nameLen)
      break;
    std::string name(b.begin() + pos + 30, b.begin() + pos + 30 + nameLen);
    size_t extra = pos + 30 + nameLen;
    size_t extraEnd = extra + extraLen;
    // zip64 附加字段（0x0001）：raw/comp 依次为 8 字节（仅对应字段为
    // FFFFFFFF 时）。字段长度必须落在 extra 区内且足够容纳要读的 8 字节，
    // 否则整包拒（旧实现 rd64 只看 b.size()，可越过 extra 读进数据区，
    // 且 ep+=4+len 可越界/回绕）。
    size_t ep = extra;
    bool badExtra = false;
    while (ep + 4 <= extraEnd) {
      uint32_t tag = rd16(ep), len = rd16(ep + 2);
      if (len > extraEnd - ep - 4) { badExtra = true; break; }
      if (tag == 0x0001) {
        size_t q = ep + 4;
        size_t fieldEnd = q + len;
        auto rd64 = [&](uint64_t* v) {
          if (fieldEnd - q < 8) return false;
          uint64_t x = 0;
          for (int i = 0; i < 8; ++i) x |= (uint64_t)b[q++] << (8 * i);
          *v = x;
          return true;
        };
        if (rawSize == 0xFFFFFFFF && !rd64(&rawSize)) badExtra = true;
        if (!badExtra && compSize == 0xFFFFFFFF && !rd64(&compSize))
          badExtra = true;
        if (badExtra) break;
      }
      ep += 4 + len;
    }
    if (badExtra) {
      if (error) *error = "zip 附加字段损坏";
      out->clear();
      return false;
    }
    size_t dataPos = extraEnd;
    // compSize 可为接近 2^64 的 zip64 值：减法判界防 dataPos+compSize 回绕。
    if (compSize > b.size() - dataPos) {
      if (error) *error = "zip 条目越界";
      out->clear();
      return false;
    }
    // 声明解压量先行封顶（stored 时 raw==comp，以实际为准在下面复核）。
    if (rawSize != 0xFFFFFFFF && rawSize > kMaxTotalRaw - totalRaw) {
      if (error) *error = "zip 解压总量过大（超过 128MB）";
      out->clear();
      return false;
    }
    ZipReadEntry e;
    e.name = name;
    if (method == 0) {
      e.data.assign(b.begin() + dataPos, b.begin() + dataPos + (size_t)compSize);
    } else if (method == 8) {
      std::string raw;
      if (!inflateRaw(b.data() + dataPos, (size_t)compSize, &raw)) {
        if (error) *error = "zip deflate 解压失败";
        out->clear();
        return false;
      }
      e.data.assign(raw.begin(), raw.end());
    } else {
      if (error) *error = "zip 压缩方法不支持";
      out->clear();
      return false;
    }
    // 实际解压量复核（声明值可撒谎，如 rawSize 写小、deflate 实际膨胀）。
    if (e.data.size() > kMaxTotalRaw - totalRaw) {
      if (error) *error = "zip 解压总量过大（超过 128MB）";
      out->clear();
      return false;
    }
    totalRaw += e.data.size();
    out->push_back(std::move(e));
    pos = dataPos + (size_t)compSize;
  }
  if (out->empty()) {
    if (error) *error = "不是有效的 zip 包";
    return false;
  }
  return true;
}

namespace {
std::string colorHexOf(const std::vector<uint8_t>* colorB) {
  if (!colorB || colorB->empty()) return "";
  std::vector<PbField> f;
  if (!pbDecode(*colorB, &f)) return "";
  double r, g, bl;
  if (!pbNum(f, 1, &r) || !pbNum(f, 2, &g) || !pbNum(f, 3, &bl)) return "";
  if (!(r >= 0) || !(g >= 0) || !(bl >= 0)) return "";
  auto hx = [](double v) {
    int n = (int)std::llround(std::clamp(v, 0.0, 1.0) * 255);
    const char* d = "0123456789abcdef";
    return std::string{d[n / 16], d[n % 16]};
  };
  return "#" + hx(r) + hx(g) + hx(bl);
}
bool shadowOf(const std::vector<uint8_t>* shB, ThemeShadow* out) {
  if (!shB || shB->empty()) return false;
  std::vector<PbField> f;
  if (!pbDecode(*shB, &f)) return false;
  double angle, offset, radius, opacity;
  bool has = pbNum(f, 2, &angle) | pbNum(f, 3, &offset) |
             pbNum(f, 4, &radius) | pbNum(f, 6, &opacity);
  std::string color = colorHexOf(pbFirst(f, 5));
  if (!has && color.empty()) return false;
  auto rd2 = [](double v) { return std::round(v * 100) / 100; };
  out->angle = pbNum(f, 2, &angle) ? rd2(angle) : 315;
  out->offset = pbNum(f, 3, &offset) ? rd2(offset) : 5;
  out->radius = pbNum(f, 4, &radius) ? rd2(radius) : 5;
  out->opacity = pbNum(f, 6, &opacity) ? std::round(opacity * 10000) / 10000 : 0.75;
  out->colorHex = color.empty() ? "#000000" : color;
  return true;
}
// 元素文字样式（照 Electron impElementStyle）
bool elementStyle(const std::vector<uint8_t>& elBytes, ThemeStyle* out) {
  std::vector<PbField> elF;
  if (!pbDecode(elBytes, &elF)) return false;
  auto* attrB = pbFirst(elF, 13);
  if (!attrB) return false;
  std::vector<PbField> attrF;
  if (!pbDecode(*attrB, &attrF)) return false;
  auto* a3 = pbFirst(attrF, 3);
  if (!a3) return false;
  std::vector<PbField> a3F;
  if (!pbDecode(*a3, &a3F)) return false;
  auto* fontB = pbFirst(a3F, 1);
  if (!fontB) return false;
  std::vector<PbField> fontF;
  if (!pbDecode(*fontB, &fontF)) return false;
  std::string family = pbStr(pbFirst(fontF, 9));
  if (family.empty()) family = pbStr(pbFirst(fontF, 1));
  double size;
  if (family.empty() || !pbNum(fontF, 2, &size) || !(size > 0)) return false;
  out->fontName = family;
  out->fontFamily = family;
  out->psName = family;
  out->size = size;
  double v;
  out->bold = pbNum(fontF, 8, &v) && v == 1;
  out->italic = pbNum(fontF, 4, &v) && v == 1;
  out->align = TextAlign::Center;
  out->lineHeight = 1.0;
  if (auto* paraB = pbFirst(a3F, 6)) {
    std::vector<PbField> paraF;
    if (pbDecode(*paraB, &paraF)) {
      double al;
      if (pbNum(paraF, 1, &al))
        out->align = al == 1 ? TextAlign::Right
                     : al == 0 ? TextAlign::Left : TextAlign::Center;
      double lh;
      if (pbNum(paraF, 5, &lh) && lh > 0)
        out->lineHeight = std::round(lh * 100) / 100;
    }
  }
  std::string fill = colorHexOf(pbFirst(a3F, 3));
  if (fill.empty()) {  // 渐变首色
    if (auto* gradB = pbFirst(a3F, 14)) {
      std::vector<PbField> gradF;
      if (pbDecode(*gradB, &gradF)) {
        if (auto* innerB = pbFirst(gradF, 1)) {
          std::vector<PbField> innerF;
          if (pbDecode(*innerB, &innerF)) {
            auto stops = pbAll(innerF, 4);
            if (!stops.empty()) {
              std::vector<PbField> stopF;
              if (pbDecode(*stops[0], &stopF))
                fill = colorHexOf(pbFirst(stopF, 1));
            }
          }
        }
      }
    }
  }
  out->colorHex = fill.empty() ? "#ffffff" : fill;
  double elStrokeW = -1, attrStrokeW = -1;
  std::string elStrokeC, attrStrokeC;
  if (auto* f10B = pbFirst(elF, 10)) {
    std::vector<PbField> f10;
    if (pbDecode(*f10B, &f10)) {
      pbNum(f10, 2, &elStrokeW);
      elStrokeC = colorHexOf(pbFirst(f10, 3));
    }
  }
  pbNum(a3F, 11, &attrStrokeW);
  attrStrokeC = colorHexOf(pbFirst(a3F, 12));
  if (attrStrokeW > 0 && attrStrokeC.empty()) attrStrokeC = "#000000";
  if (elStrokeW > 0 && elStrokeC.empty()) elStrokeC = "#000000";
  out->strokeWidth = 0;
  out->strokeColorHex = "#000000";
  if (attrStrokeW > 0 && !attrStrokeC.empty()) {
    out->strokeWidth = std::round(attrStrokeW * 100) / 100;
    out->strokeColorHex = attrStrokeC;
  } else if (elStrokeW > 0 && !elStrokeC.empty()) {
    out->strokeWidth = std::round(elStrokeW * 100) / 100;
    out->strokeColorHex = elStrokeC;
  }
  ThemeShadow sh;
  if (shadowOf(pbFirst(attrF, 4), &sh) || shadowOf(pbFirst(elF, 11), &sh)) {
    out->shadow = sh;
    out->hasShadow = !(sh.offset == 0 && sh.radius == 0 && sh.opacity == 0);
  } else {
    out->shadow = ThemeShadow{315, 0, 0, 0, "#000000"};
    out->hasShadow = false;
  }
  return true;
}
void collectElements(const std::vector<uint8_t>& msg, int depth,
                     std::vector<std::vector<uint8_t>>* out) {
  std::vector<PbField> fs;
  if (!pbDecode(msg, &fs)) return;
  for (auto& f : fs) {
    if (f.wire != 2) continue;
    bool isEl = false;
    std::vector<PbField> pf;
    if (pbDecode(f.bytes, &pf)) {
      if (auto* attr = pbFirst(pf, 13)) {
        std::vector<PbField> af;
        if (pbDecode(*attr, &af) && pbFirst(af, 3)) isEl = true;
      }
    }
    if (isEl) out->push_back(f.bytes);
    else if (depth < 4) collectElements(f.bytes, depth + 1, out);
  }
}
}  // namespace

ProThemeImportResult parseProThemeImport(const std::vector<uint8_t>& bytes) {
  ProThemeImportResult r;
  std::vector<ZipReadEntry> entries;
  std::string err;
  if (!zipRead(bytes, &entries, &err)) { r.error = err; return r; }
  const ZipReadEntry* themeEntry = nullptr;
  for (auto& e : entries) {
    if (e.name.size() >= 6 &&
        e.name.compare(e.name.size() - 6, 6, "/Theme") == 0) {
      themeEntry = &e;
      r.themeName = e.name.substr(0, e.name.size() - 6);
      break;
    }
  }
  if (!themeEntry) { r.error = "包内没有 Theme 文档"; return r; }
  std::vector<PbField> topF;
  if (!pbDecode(themeEntry->data, &topF)) { r.error = "Theme 文档无法解析"; return r; }
  auto slides = pbAll(topF, 3);
  for (size_t i = 0; i < slides.size(); ++i) {
    std::vector<PbField> sF;
    if (!pbDecode(*slides[i], &sF)) continue;
    std::string name = pbStr(pbFirst(sF, 2));
    if (name.empty()) name = "Slide " + std::to_string(i + 1);
    std::vector<std::vector<uint8_t>> els;
    collectElements(*slides[i], 0, &els);
    ThemeStyle best;
    bool have = false;
    for (auto& el : els) {
      ThemeStyle st;
      if (!elementStyle(el, &st)) continue;
      if (!have || st.size > best.size ||
          (st.size == best.size && st.strokeWidth > best.strokeWidth)) {
        best = st; have = true;
      }
    }
    if (have) {
      best.name = name;
      best.src = "导入主题";
      r.styles.push_back(best);
    }
  }
  if (r.styles.empty()) { r.error = "主题里没有可导入的文字样式"; return r; }
  r.ok = true;
  return r;
}

std::vector<uint8_t> buildProBundle(
    const std::string& title, const std::vector<uint8_t>& proBytes,
    const std::string& mediaName, const std::vector<uint8_t>& mediaBytes,
    const std::string& posterName, const std::vector<uint8_t>& posterBytes) {
  // 内层 .pro 为空（无有效歌词页时 exportPro 返回空）不打包空壳
  // .probundle，调用方据空返回报错不写文件。
  if (proBytes.empty()) return {};
  std::string safe = title.empty() ? "Untitled" : title;
  // N4：title 与 media/poster 同口径净化控制字符（防 zip 条目名
  // 含 \r\n/\0 等控制符）；斜杠仍换 _，净化后为 ./.. 回退 Untitled。
  for (auto& c : safe)
    if (c == '/' || c == '\\' || (unsigned char)c < 0x20 || c == 0x7F)
      c = '_';
  if (safe == "." || safe == "..") safe = "Untitled";
  // media/poster 名净化：只取 basename（去 ../、绝对路径与子目录），
  // 防 zip 条目穿越到 Media/ 之外；净化后为空/./.. 则不打包该件。
  auto safeLeaf = [](const std::string& name) {
    size_t slash = name.find_last_of("/\\");
    std::string leaf =
        slash == std::string::npos ? name : name.substr(slash + 1);
    for (auto& c : leaf)
      if ((unsigned char)c < 0x20 || c == 0x7F) c = '_';
    if (leaf == "." || leaf == "..") return std::string();
    return leaf;
  };
  std::vector<ZipEntry> entries;
  entries.push_back({"Media/", {}, true});
  if (!mediaBytes.empty()) {
    std::string leaf = safeLeaf(mediaName);
    if (!leaf.empty()) entries.push_back({"Media/" + leaf, mediaBytes, false});
  }
  if (!posterBytes.empty()) {
    std::string leaf = safeLeaf(posterName);
    if (!leaf.empty())
      entries.push_back({"Media/" + leaf, posterBytes, false});
  }
  entries.push_back({"PDF/", {}, true});
  entries.push_back({safe + ".pro", proBytes, false});
  return zipStored(entries, true);
}

std::vector<ThemeShape> themeShapes(const std::string& themeId) {
  using V = std::vector<ThemeShape>;
  if (themeId == "gen-bottom-bar")
    return V{{"rect", "Bar", 0, 840, 1920, 240, "#000000", 0.5}};
  if (themeId == "gen-frame-line")
    return V{{"frame", "Frame", 90, 60, 1740, 960, "#ffffff", 0, true, 3, "#ffffff"}};
  if (themeId == "gen-side-bars")
    return V{{"vbar", "Bar", 30, 60, 36, 960, "#000000", 0.85},
             {"vbar", "Bar", 1854, 60, 36, 960, "#000000", 0.85}};
  if (themeId == "gen-circle-center")
    return V{{"circle", "Circle", 606, 186, 708, 708, "#000000", 0.5}};
  if (themeId == "gen-diamond-center")
    return V{{"diamond", "Diamond", 710, 290, 500, 500, "#000000", 0.5}};
  if (themeId == "gen-double-bars")
    return V{{"rect", "Bar", 0, 60, 1920, 48, "#000000", 0.85},
             {"rect", "Bar", 0, 972, 1920, 48, "#000000", 0.85}};
  if (themeId == "gen-translucent-box")
    return V{{"rect", "Box", 180, 120, 1560, 840, "#000000", 0.5}};
  if (themeId == "gen-top-bar")
    return V{{"rect", "Bar", 0, 0, 1920, 240, "#000000", 0.5}};
  if (themeId == "gen-title-frame")
    return V{{"frame", "Frame", 180, 120, 1560, 840, "#ffffff", 0, true, 3, "#ffffff"}};
  if (themeId == "gen-title-lines")
    return V{{"line", "Line", 660, 240, 600, 12, "#ffffff", 1},
             {"line", "Line", 660, 828, 600, 12, "#ffffff", 1}};
  return {};
}

ShapeRect shapeRectFor(const std::string& shapePos, double canvasW,
                       double canvasH, double blockW, double blockH,
                       double optW, double optH) {
  // shapePos: text=包住文本块（留边距）/ full=全幅 / bottom=底部条
  double w = optW > 0 ? optW : std::min(canvasW * 0.92, blockW + canvasH * 0.14);
  double h = optH > 0 ? optH : std::min(canvasH * 0.92, blockH + canvasH * 0.12);
  if (shapePos == "full") return {0, 0, canvasW, canvasH};
  if (shapePos == "bottom") return {0, canvasH - h, canvasW, h};
  if (shapePos == "top") return {0, 0, canvasW, h};
  return {(canvasW - w) / 2, (canvasH - h) / 2, w, h};
}

// ---------- 语义错字建议（semantic-check.js 移植） ----------
#include "semantic_wordlist.inc"
namespace {
const std::unordered_set<std::string>& semanticWords() {
  static const std::unordered_set<std::string> s(
      std::begin(kSemanticWords), std::end(kSemanticWords));
  return s;
}
bool isCjk(char32_t c) { return c >= 0x4E00 && c <= 0x9FFF; }
bool isSectionLabelLine040(const std::string& s0) {
  std::string t = trim(s0);
  if (t.empty()) return true;
  static const char* heads[] = {"主歌", "副歌", "桥段", "导歌", "前奏",
                                "尾声", "间奏", "结尾", "序曲", "过门"};
  for (auto* h : heads) if (t.rfind(h, 0) == 0) return true;
  if (t.rfind("【", 0) == 0 || t[0] == '[') return true;
  std::string low = t;
  for (auto& c : low) c = std::tolower((unsigned char)c);
  static const char* en[] = {"verse", "chorus", "bridge", "intro", "outro",
                             "pre-chorus", "prechorus", "interlude"};
  for (auto* h : en) if (low.rfind(h, 0) == 0) return true;
  return false;
}
}  // namespace
std::vector<SemanticSuggestion> semanticSuggestions(
    const std::vector<std::string>& lines) {
  static const std::map<std::string, std::vector<std::string>> kConfusable = {
      {"车", {"若"}}, {"己", {"已"}}, {"巳", {"已"}}, {"已", {"己"}},
      {"曵", {"曳"}}, {"曳", {"曵"}}, {"在", {"再"}}, {"再", {"在"}},
      {"做", {"作"}}, {"作", {"做"}}, {"像", {"象"}}, {"象", {"像"}},
      {"往", {"望"}}, {"望", {"往"}}, {"跟", {"根"}}, {"根", {"跟"}},
      {"那", {"哪"}}, {"哪", {"那"}}, {"他", {"她", "它"}},
      {"她", {"他", "它"}}, {"它", {"他", "她"}}, {"候", {"侯"}},
      {"侯", {"候"}}, {"练", {"炼"}}, {"炼", {"练"}}, {"哀", {"衰"}},
      {"园", {"圆"}}, {"圆", {"园"}}, {"原", {"源"}}, {"源", {"原"}},
      {"采", {"彩"}}, {"彩", {"采"}}, {"带", {"戴"}}, {"戴", {"带"}},
      {"幅", {"福"}}, {"福", {"幅"}}, {"漂", {"飘"}}, {"飘", {"漂"}},
      {"洒", {"酒"}}, {"梁", {"粱"}}, {"阵", {"陈"}}, {"振", {"震"}},
      {"密", {"蜜"}}, {"蜜", {"密"}}, {"秘", {"泌"}}, {"检", {"捡"}},
      {"蓝", {"篮"}}, {"幕", {"慕"}}, {"渴", {"喝"}}, {"治", {"冶"}},
      {"拔", {"拨"}}, {"拨", {"播", "拔"}}, {"漫", {"慢"}}, {"慢", {"漫"}},
      {"峰", {"锋"}}, {"缝", {"逢"}}, {"锋", {"峰"}}, {"崇", {"祟"}},
      {"辩", {"辨"}}, {"辨", {"辩"}}, {"意", {"义"}}, {"义", {"意"}},
      {"睛", {"晴"}}, {"晴", {"睛"}}, {"竟", {"竞"}}, {"竞", {"竟"}},
      {"代", {"待"}}, {"待", {"代"}}, {"厉", {"励"}}, {"励", {"厉"}}};
  const auto& words = semanticWords();
  std::set<std::string> singles;
  for (auto cp : decodeUtf8(kSemanticSingles)) singles.insert(encodeUtf8(cp));
  std::vector<SemanticSuggestion> out;
  for (size_t li = 0; li < lines.size(); ++li) {
    const std::string& s = lines[li];
    if (isSectionLabelLine040(s)) continue;
    auto cps = decodeUtf8(s);
    std::vector<std::string> ch;
    for (auto cp : cps) ch.push_back(encodeUtf8(cp));
    int total = 0, cjk = 0;
    for (size_t i = 0; i < cps.size(); ++i) {
      if (cps[i] == ' ' || cps[i] == 0x3000) continue;
      ++total;
      if (isCjk(cps[i])) ++cjk;
    }
    if (total < 2 || cjk < 2 || (double)cjk / total < 0.5) continue;
    // 分词：最长匹配 4..2
    struct Tok { size_t pos, len; bool known, latin; };
    std::vector<Tok> toks;
    for (size_t i = 0; i < cps.size();) {
      if (!isCjk(cps[i])) { toks.push_back({i, 1, false, true}); ++i; continue; }
      size_t matched = 0;
      for (size_t L = 4; L >= 2; --L) {
        if (i + L > cps.size()) continue;
        std::string w;
        for (size_t k = 0; k < L; ++k) w += ch[i + k];
        if (words.count(w)) { matched = L; break; }
        if (L == 2) break;
      }
      if (matched) { toks.push_back({i, matched, true, false}); i += matched; }
      else { toks.push_back({i, 1, false, false}); ++i; }
    }
    auto pairKnown = [&](size_t p) {
      if (p > 0 && isCjk(cps[p - 1]) && words.count(ch[p - 1] + ch[p])) return true;
      if (p + 1 < cps.size() && isCjk(cps[p + 1]) &&
          words.count(ch[p] + ch[p + 1])) return true;
      return false;
    };
    auto resolves = [&](size_t p, const std::string& y) {
      if ((y == "若" || y == "已") && singles.count(y)) return true;
      if (p > 0 && isCjk(cps[p - 1]) && words.count(ch[p - 1] + y)) return true;
      if (p + 1 < cps.size() && isCjk(cps[p + 1]) &&
          words.count(y + ch[p + 1])) return true;
      return false;
    };
    bool done = false;
    for (auto& tk : toks) {
      if (done) break;
      if (tk.known || tk.latin) continue;
      size_t p = tk.pos;
      const std::string& c = ch[p];
      if (singles.count(c)) continue;
      if (pairKnown(p)) continue;
      auto it = kConfusable.find(c);
      if (it == kConfusable.end()) continue;
      for (auto& y : it->second) {
        if (y == c || !resolves(p, y)) continue;
        std::string sug;
        for (size_t k = 0; k < ch.size(); ++k) sug += (k == p ? y : ch[k]);
        out.push_back({(int)li, s, sug,
                       "“" + c + "”不成词，换成“" + y + "”可成词"});
        done = true;
        break;
      }
    }
  }
  return out;
}
std::vector<SemanticSuggestion> semanticSuggestionsText(const std::string& text) {
  std::vector<std::string> lines;
  std::string cur;
  for (char c : text) {
    if (c == '\n') { lines.push_back(cur); cur.clear(); }
    else if (c != '\r') cur += c;
  }
  lines.push_back(cur);
  return semanticSuggestions(lines);
}
}  // namespace lyriccore
