#pragma once
#include "lyriccore/json.hpp"  // JsonValue/parseJson/stringifyJson/IdGen
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace lyriccore {
// 歌库 JSON 读写（ELECTRON_RULES.md §2，与 Electron 版互通）。
// 最小 JSON 值/解析/序列化在 json.hpp 基础设施模块（§8-C4）。
// 本机形态歌曲 categories 存分类 id；单歌同步文件形态存分类名（§2.6）。

// ---- 歌库数据结构（§2.1–2.3） -------------------------------------------
struct CategoryNode {
  std::string id;
  std::string name;
  std::vector<CategoryNode> children;
};
struct ThemeAssign {  // §2.2 themes[]：逐页主题指派
  long long page = 0;
  std::string themeId;
  std::string themeName;  // 缺省用 themeId
};
struct TitlePage {  // §2.2 titlePage；trans/py 都空则整字段缺失（nullopt）
  std::string trans;
  std::string py;
  std::string lang;
  bool showTr = true;  // 仅显式 false 为 false，其余（含缺失）为 true
  bool showPy = true;
};
struct TitleStyles {  // §2.2 titleStyles；三者全空则整字段缺失（nullopt）
  std::optional<JsonValue> para;    // 歌名/歌手/拼音段落样式，原始子树
  std::optional<JsonValue> trPara;  // 译文段落样式，原始子树
  // units 只保留 title:0/title:1/title:2:tr:0/title:3:py 四键的数组值，
  // 按此固定键序排列；值是原始 JSON 数组子树。
  std::vector<std::pair<std::string, JsonValue>> units;
  bool empty() const { return !para && !trPara && units.empty(); }
};
struct LibSong {
  std::string id;
  std::string title;
  std::string artist;
  std::string lyrics;  // 不 trim，保留空行分段/段落名行
  std::vector<std::string> categories;  // 本机形态：分类 id 数组
  double updatedAt = 0;  // 毫秒时间戳；无效/<=0 清洗为 0
  std::vector<ThemeAssign> themes;             // 恒有（老记录补 []）
  std::optional<TitlePage> titlePage;          // 清洗为 null 时字段缺失
  std::optional<TitleStyles> titleStyles;      // 同上
};
struct Library {
  int version = 2;                             // LIB_VERSION（§2.1）
  std::vector<std::string> categories;         // 分类名扁平表，由树派生
  std::vector<CategoryNode> categoryTree;
  std::vector<LibSong> songs;
};
bool operator==(const CategoryNode& a, const CategoryNode& b);
bool operator==(const ThemeAssign& a, const ThemeAssign& b);
bool operator==(const TitlePage& a, const TitlePage& b);
bool operator==(const TitleStyles& a, const TitleStyles& b);
bool operator==(const LibSong& a, const LibSong& b);
bool operator==(const Library& a, const Library& b);

// ---- 清洗（§2.2/2.3，raw 为 JSON 子树，typed 为已建模值） ------------------
// themes：非数组/空→[]；逐项须对象、themeId trim 非空、page 有限>=0 取整；
// 按 page:themeId 去重（留首个）；themeName trim 后空则用 themeId；page 升序稳定排。
std::vector<ThemeAssign> cleanThemes(const JsonValue& raw);
std::vector<ThemeAssign> cleanThemes(std::vector<ThemeAssign> themes);
// titlePage：非对象→nullopt；trans/py/lang 转字符串缺省 ""（不 trim）；
// trans 与 py 都空→nullopt；showTr/showPy 仅 ===false 为 false。
std::optional<TitlePage> cleanTitlePage(const JsonValue& raw);
std::optional<TitlePage> cleanTitlePage(const TitlePage& page);
// titleStyles：非对象/数组→nullopt；para/trPara 为（非数组）对象时深拷贝保留；
// units 只留四键的数组值；三者全空→nullopt。空对象 para/空数组 units 值
// 视为“有”（按存在与否判全空，内部形状未核实，见 §5）。
std::optional<TitleStyles> cleanTitleStyles(const JsonValue& raw);
std::optional<TitleStyles> cleanTitleStyles(const TitleStyles& styles);
// 歌曲：id/title trim 后空→nullopt（整首无效）；artist trim；lyrics 不 trim、
// null/缺失→""；categories 逐项转字符串 trim、去空去重保序、非数组→[]；
// updatedAt 有限且>0 才保留否则 0；themes/titlePage/titleStyles 按上清洗；
// 未知额外字段丢弃（同 Electron libCleanSong 包装层）。
std::optional<LibSong> cleanSong(const JsonValue& raw);
std::optional<LibSong> cleanSong(const LibSong& song);
// 分类树：递归清洗；name trim 空→整节点（含子树）丢弃；同级同名（小写比较）
// 只留首个；id trim，空则 gen 生成。非数组 raw→空树。
std::vector<CategoryNode> cleanTree(const JsonValue& raw, const IdGen& gen = {});
std::vector<CategoryNode> cleanTree(std::vector<CategoryNode> tree,
                                    const IdGen& gen = {});
// 旧扁平分类名迁移为顶层节点（§2.3 libMigrateFlatToTree）：trim、去空、
// 同名（小写）去重留首个。
std::vector<CategoryNode> migrateFlatCategories(
    const std::vector<std::string>& names, const IdGen& gen = {});
// 扁平分类名表：树 DFS 先序展开，精确同名去重保序（回填 categories 用）。
std::vector<std::string> flattenCategories(
    const std::vector<CategoryNode>& tree);

// ---- 归一化 / 导入 / 导出（§2.4） ----------------------------------------
// 归一化：清洗树与歌曲（无效歌曲丢弃）；歌曲 categories 逐项：已是树中 id
// 保留、是分类名映射为 id（精确名优先，其次小写名；同名多节点取 DFS 首个）、
// 未知名字在顶层新建节点；映射后去重；回填扁平 categories；version 置 2。
// raw 版另按导入口径建树：categoryTree 是数组则清洗，否则由 categories
// 名表迁移。typed 版不迁移扁平表（categories 视为派生值，整体回填覆盖）。
Library normalizeLibrary(Library lib, const IdGen& gen = {});
Library normalizeLibrary(const JsonValue& raw, const IdGen& gen = {});

struct ImportResult {
  bool ok = false;
  std::string error;  // ok=false 时的中文原因（可直接提示用户）
  int invalid = 0;    // 被忽略的无效歌曲数（id/title 空等）
  Library library;    // ok 时为归一化后的库
};
// 导入解析（libParseImport）：JSON 失败/顶层非对象或数组→报错；version
// 存在时须为有限 number，<1 无效、>2 拒绝（比本工具新），无 version
// 视为 v1 宽容读入（导出恒写 2）；songs 须数组；逐首清洗、
// 无效计数；建树与分类名→id 同 normalizeLibrary(raw)。
ImportResult parseImport(const std::string& text, const IdGen& gen = {});

// shareManifest.forwardNote 缺省值 {"zh-CN":"公开链接一经转发即难以收回。"}
//（§2.4，UI 多语文案缺失时的缺省对象）。
JsonValue defaultForwardNote();
// 导出 JSON（libSerializeLibrary，字段序 version/exportedAt/categoryTree/
// categories/songs/shareManifest，2 空格缩进）：原样写 lib（调用方应先
// normalizeLibrary；本函数不建分类、不丢歌曲），仅 themes/titlePage/
// titleStyles 按清洗规则决定写出与否；version 恒写 2。exportedAtIso 为空
// 时取当前 UTC ISO 时间（同 JS toISOString 形态）。shareManifest 含
// count、songs[{title,artist,updatedAt}]、forwardNote。
std::string serializeLibrary(const Library& lib,
                             const std::string& exportedAtIso = "",
                             const JsonValue& forwardNote = defaultForwardNote());

// ---- 合并 / 保存（§2.3/2.4/2.2） ------------------------------------------
struct MergeByIdResult {
  int added = 0;
  int skipped = 0;  // 已有 id 跳过、不覆盖
};
// 按 id 合并歌曲（libMergeById）：dst 已有 id 跳过不覆盖；src 内部重复 id
// 也只加首个。返回新增/跳过计数。
MergeByIdResult mergeById(std::vector<LibSong>& dst,
                          const std::vector<LibSong>& src);
// 合并分类树（libMergeTree）：同级同名（小写）合并并递归合并子级；
// incoming id 与现有任意节点 id 冲突（且非同名合并）时换新 id。
// 返回 idMap：仅记录发生变化的映射（同名合并 oldId->现有 id、冲突换新
// oldId->newId），供重映射 incoming 歌曲 categories。空名节点跳过。
std::map<std::string, std::string> mergeTree(std::vector<CategoryNode>& dst,
                                             const std::vector<CategoryNode>& src,
                                             const IdGen& gen = {});
struct ImportMergeResult {
  int added = 0;
  int skipped = 0;
  std::map<std::string, std::string> idMap;
};
// 导入合并全流程（libImportFile 口径）：先 mergeTree 并按 idMap 重映射
// src 歌曲 categories，再 mergeById，最后 normalizeLibrary 回填扁平表。
ImportMergeResult mergeImport(Library& dst, const Library& src,
                              const IdGen& gen = {});
// 保存一首（libUpsertSong）：同歌名+同歌手（trim 后小写相等）视为同一首→
// 更新 lyrics/updatedAt/themes/titlePage/titleStyles（draft 须带当前值，
// 清空 titlePage/titleStyles 即删除字段），保留原 id、原 categories 与原
// title/artist 写法；否则新建（id 取 draft.id，空或与现有冲突则 gen 生成；
// categories 置 []，同 Electron 新歌）。歌名 trim 后空→不保存返回 ""；
// 否则返回该歌 id。draft.updatedAt 即保存时刻（调用方填 now 毫秒）。
std::string upsertSong(std::vector<LibSong>& songs, const LibSong& draft,
                       const IdGen& gen = {});

// ---- 同步/分享形态与去重哈希（§2.6） --------------------------------------
// 歌词正规化（ssNormLyrics）：统一换行、逐行 trim、连续空行折一、去首尾空行。
std::string normLyrics(const std::string& lyrics);
// 去重哈希（ssLyrHash）：正规化后空→""（不参与去重）；否则 FNV-1a 与 djb2
// 双 32 位拼 16 位小写 hex（FNV 在前）。按 JS charCodeAt 口径逐 UTF-16
// 码元计算；歌名/歌手不参与。参数已实读 Electron 源核实（ssLyrHash
// L26225-26237）：h1 初值 2166136261、imul(h1^c,16777619)；h2 初值 5381、
// ((h2*33)^c)>>>0（异或非相加）；输出 hex(h1)+hex(h2)。
std::string lyricsHash(const std::string& lyrics);
// 单歌文件对象（ssSongFileObj）：{id,title,artist,lyrics,categories,updatedAt,
// themes[,titleStyles][,titlePage]}，categories 为分类名数组（id 查不到的
// 项丢弃，同名去重保序）。
JsonValue songFileObj(const LibSong& song,
                      const std::vector<CategoryNode>& tree);
JsonValue songFileObj(const LibSong& song, const Library& lib);
// 远端单歌读回（ssSongFromRemote）：先 cleanSong，再把 categories 分类名
// 换回 id（精确名优先、其次小写名），未知名字在 tree 顶层新建节点
// （就地修改 tree）；themes 非数组补 []、titleStyles/titlePage 清洗后才带
// （均由 cleanSong 完成）。歌曲无效→nullopt 且 tree 不变。
std::optional<LibSong> songFromRemote(const JsonValue& raw,
                                     std::vector<CategoryNode>& tree,
                                     const IdGen& gen = {});
std::optional<LibSong> songFromRemote(const JsonValue& raw, Library& lib,
                                     const IdGen& gen = {});
}  // namespace lyriccore
