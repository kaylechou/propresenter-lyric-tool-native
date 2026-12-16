#pragma once
#include "lyriccore/theme.hpp"
#include "lyriccore/zip.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace lyriccore {
// 0.4.0 收尾批 core：语义错字建议 / 导入 .pro / 导入 .proTheme 文字样式 /
// .proBundle 打包 / 主题形状几何 / zip 读取。依据 Electron index.html
// proParsePro（约 L13027）、impElementStyle（约 L25575）、buildProBundle
// （L14397）、TQ17_BUILTIN_SHAPES（L22159）、semantic-check.js 全文。

struct SemanticSuggestion {
  int line = 0;             // 0 基行号
  std::string orig;
  std::string suggestion;   // 整行建议文本
  std::string reason;
};
// 只标建议、不自动改（Electron 口径）：汉字占比过半行、段落标签跳过、
// 形近字换后成词才建议。词表 semantic_wordlist.inc（生成物）。
std::vector<SemanticSuggestion> semanticSuggestions(
    const std::vector<std::string>& lines);
std::vector<SemanticSuggestion> semanticSuggestionsText(const std::string& text);

struct ProImportPage {
  std::string label;
  std::vector<std::string> lines;
  std::string font;
  double size = 0;
  int align = 2;  // 0左 1右 2居中
  std::string notes;
};
struct CcliInfo {
  std::string author, artist, songTitle, publisher;
  int year = 0, number = 0;
  bool empty() const {
    return author.empty() && artist.empty() && songTitle.empty() &&
           publisher.empty() && year == 0 && number == 0;
  }
};
struct ProImportResult {
  bool ok = false;
  std::string error;
  std::string name, artist, notes;
  CcliInfo ccli;
  std::vector<ProImportPage> pages;
  std::vector<std::string> errors;
  std::map<std::string, std::string> hotKeys;  // 分组名 -> 字母
};
// 每页只取字号最大段（拼音/译文小字不进歌词）；零页 ok=false。
ProImportResult parseProImport(const std::vector<uint8_t>& bytes);

struct ProThemeImportResult {
  bool ok = false;
  std::string error;
  std::string themeName;                 // 包内目录名
  std::vector<ThemeStyle> styles;        // 每 slide 一项（name=slide 名）
};
// zip stored/deflate 均可；只导入文字样式（字体/字号/颜色/粗斜/对齐/
// 行距/描边/阴影），不导入位置/背景/形状（Electron 口径）。
ProThemeImportResult parseProThemeImport(const std::vector<uint8_t>& bytes);

// zip 读取（本地文件头顺序解析，stored+deflate，zip64 附加字段取真实大小）
struct ZipReadEntry { std::string name; std::vector<uint8_t> data; };
bool zipRead(const std::vector<uint8_t>& bytes,
             std::vector<ZipReadEntry>* out, std::string* error = nullptr);

// .proBundle：Media/ + PDF/ 空目录 + <歌名>.pro（+ 可选 Media/<视频> 与
// 首帧图），照 Electron buildProBundle。proBytes 为已生成 .pro。
std::vector<uint8_t> buildProBundle(
    const std::string& title, const std::vector<uint8_t>& proBytes,
    const std::string& mediaName = "",
    const std::vector<uint8_t>& mediaBytes = {},
    const std::string& posterName = "",
    const std::vector<uint8_t>& posterBytes = {});

// 主题形状几何（gen-* 10 主题，1920x1080 设计坐标，照 TQ17_BUILTIN_SHAPES）
struct ThemeShape {
  std::string kind;  // rect/frame/vbar/circle/diamond/line
  std::string name;
  double x = 0, y = 0, w = 0, h = 0;  // 1920x1080 设计坐标
  std::string fillHex = "#000000";
  double fillAlpha = 0.5;
  bool strokeOn = false;
  double strokeW = 3;
  std::string strokeHex = "#ffffff";
};
std::vector<ThemeShape> themeShapes(const std::string& themeId);
// 通用背景形状（shapeKind 设置）：按文本块包住（全歌统一基准由调用方给
// blockW/blockH/中心），返回设计坐标无关的实际画布坐标矩形。
struct ShapeRect { double x, y, w, h; };
ShapeRect shapeRectFor(const std::string& shapePos, double canvasW,
                       double canvasH, double blockW, double blockH,
                       double optW, double optH);
}  // namespace lyriccore
