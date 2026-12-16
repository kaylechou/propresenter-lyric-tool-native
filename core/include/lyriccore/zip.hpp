#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace lyriccore {
// stored 方法（method 0，不压缩）的最小 zip 写入，pptx_export 与
// protheme_export 共用（原为 pptx_export.cpp 内部实现，2026-12-16 抽公共）。
// 合法 zip，PowerPoint/WPS/LibreOffice/ProPresenter 均可打开；文件比
// deflate 大，换取零依赖与可审计。CRC32 自写（IEEE 多项式）。
struct ZipEntry {
  std::string name;              // UTF-8 路径；目录条目以 '/' 结尾
  std::vector<uint8_t> data;     // 目录条目为空
  bool isDirectory = false;      // 中央目录 external attr 写 0x10（目录位，
                                 // 照 Electron prothemeZip）
};
// fixedTimestamp=true 时 DOS 时间写 1980-01-01 00:00（照 Electron
// prothemeZip 的 time=0/date=0x21，输出可复现）；false 时用当前本地时间
// （.pptx 旧行为）。
std::vector<uint8_t> zipStored(const std::vector<ZipEntry>& entries,
                               bool fixedTimestamp = false);
}  // namespace lyriccore
