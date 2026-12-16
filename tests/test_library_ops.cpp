#include "lyriccore/char_format.hpp"
#include "lyriccore/library_ops.hpp"
#include <cstdio>
#include <string>
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace lyriccore;
int main() {
  // 简繁转换：短语层+单字兜底与 OpenCC cn<->tw 合并（对齐 Electron
  // wmToTrad/wmToSimp；期望值由 Node 实跑 Electron vendor/opencc-full.js
  // + s2t-phrases.js + WM_ST_PAIRS 同序流水线取得，见 NOTES 简繁条目）
  CHECK(toTraditional("圣灵来") == "聖靈來");
  CHECK(toSimplified("聖靈來") == "圣灵来");
  // 字表缺字由 OpenCC 补齐（旧兜底口径转不了）
  CHECK(toTraditional("请") == "請");
  CHECK(toTraditional("诞") == "誕");
  CHECK(toTraditional("圣灵请你来") == "聖靈請你來");
  CHECK(toTraditional("耶稣诞生") == "耶穌誕生");
  CHECK(toTraditional("圣诞快乐") == "聖誕快樂");
  CHECK(toSimplified("請") == "请");
  CHECK(toSimplified("誕") == "诞");
  CHECK(toSimplified("聖誕快樂") == "圣诞快乐");
  // 短语歧义：最长优先，短语命中整段发出、不再过单字表
  CHECK(toTraditional("头发") == "頭髮");
  CHECK(toTraditional("出发") == "出發");
  CHECK(toTraditional("头发和出发") == "頭髮和出發");
  CHECK(toTraditional("干杯") == "乾杯");
  CHECK(toTraditional("干净") == "乾淨");
  CHECK(toTraditional("干干净净") == "乾乾淨淨");
  CHECK(toTraditional("骨干") == "骨幹");
  CHECK(toTraditional("干") == "干");  // 裸干守卫：不单字转幹/乾
  CHECK(toTraditional("公里") == "公里");  // 短语保里，不转裏/裡
  CHECK(toTraditional("皇后") == "皇后");
  CHECK(toTraditional("后面") == "後面");
  CHECK(toTraditional("钟表") == "鐘錶");
  CHECK(toTraditional("钟情") == "鍾情");
  CHECK(toTraditional("面条") == "麵條");
  CHECK(toTraditional("表面") == "表面");
  CHECK(toTraditional("一只") == "一隻");
  CHECK(toTraditional("只有") == "只有");
  CHECK(toTraditional("台湾") == "臺灣");
  CHECK(toTraditional("舞台") == "舞臺");
  // 短语/单字层改过的位置优先于 OpenCC 台湾变体（里->裏，非裡）
  CHECK(toTraditional("里") == "裏");
  CHECK(toTraditional("里面") == "裏面");
  // 敬拜/圣经常用词样本（Electron 真值）
  const struct { const char* simp; const char* trad; } kSamples[] = {
      {"圣经", "聖經"}, {"圣灵", "聖靈"}, {"祷告", "禱告"},
      {"赞美", "讚美"}, {"敬拜", "敬拜"}, {"十字架", "十字架"},
      {"复活", "復活"}, {"救恩", "救恩"}, {"恩典", "恩典"},
      {"怜悯", "憐憫"}, {"荣耀", "榮耀"}, {"哈利路亚", "哈利路亞"},
      {"以马内利", "以馬內利"}, {"伯利恒", "伯利恆"},
      {"约书亚", "約書亞"}, {"诗篇", "詩篇"}, {"启示录", "啟示錄"},
      {"马太福音", "馬太福音"}, {"哥林多前书", "哥林多前書"},
      {"圣灵充满我", "聖靈充滿我"}, {"耶稣基督", "耶穌基督"},
      {"万王之王", "萬王之王"}, {"宝座", "寶座"}, {"羔羊", "羔羊"},
      {"教会", "教會"}, {"团契", "團契"}, {"查经", "查經"},
      {"读经", "讀經"}, {"主日崇拜", "主日崇拜"}, {"圣餐", "聖餐"},
      {"洗礼", "洗禮"}, {"奉献", "奉獻"}, {"感恩节", "感恩節"},
      {"复活节", "復活節"}, {"圣诞节", "聖誕節"}, {"受难日", "受難日"},
      {"三位一体", "三位一體"}, {"圣父圣子圣灵", "聖父聖子聖靈"},
      {"阿们", "阿們"},
      {"我们日用的饮食今日赐给我们", "我們日用的飲食今日賜給我們"},
      {"免我们的债如同我们免了人的债", "免我們的債如同我們免了人的債"},
      {"不叫我们遇见试探救我们脱离凶恶", "不叫我們遇見試探救我們脫離兇惡"},
  };
  for (auto& s : kSamples) {
    CHECK(toTraditional(s.simp) == s.trad);
    CHECK(toSimplified(s.trad) == s.simp);
  }
  // 反向短语层（首写胜）+ OpenCC tw->cn
  CHECK(toSimplified("頭髮") == "头发");
  CHECK(toSimplified("出發") == "出发");
  CHECK(toSimplified("乾杯") == "干杯");
  CHECK(toSimplified("乾淨") == "干净");
  CHECK(toSimplified("骨幹") == "骨干");
  CHECK(toSimplified("裏面") == "里面");
  CHECK(toSimplified("裡面") == "里面");
  CHECK(toSimplified("鐘錶") == "钟表");
  CHECK(toSimplified("鍾情") == "钟情");
  CHECK(toSimplified("麵條") == "面条");
  CHECK(toSimplified("一隻") == "一只");
  CHECK(toSimplified("臺灣") == "台湾");
  CHECK(toSimplified("聖靈請祢來") == "圣灵请祢来");
  // 祢守卫（用户 2026-12-16 决定，覆盖 Electron OpenCC 祢->禰）：
  // 祢繁简一致，转繁不变成禰、转简也不变，邻字照常转换。
  CHECK(toTraditional("圣灵请祢来") == "聖靈請祢來");
  CHECK(toTraditional("所有的荣耀归于祢") == "所有的榮耀歸於祢");
  CHECK(toTraditional("祢") == "祢");
  CHECK(toSimplified("祢") == "祢");
  CHECK(toSimplified("聖靈請祢來") == "圣灵请祢来");
  CHECK(toTraditional("唯有祢是我心所爱").find("禰") == std::string::npos);
  // 非中文/空串不动
  CHECK(toTraditional("") == "");
  CHECK(toSimplified("Hello 123") == "Hello 123");
  CHECK(toTraditional("Hello 圣灵") == "Hello 聖靈");
  auto vars = searchVariants("圣灵");
  CHECK(vars.size() == 2 && vars[0] == "圣灵" && vars[1] == "聖靈");
  // 搜索变体与转换同源：含请/诞/短语歧义的变体
  vars = searchVariants("圣灵请你来");
  CHECK(vars.size() == 2 && vars[1] == "聖靈請你來");
  vars = searchVariants("聖誕");
  CHECK(vars.size() == 2 && vars[0] == "圣诞" && vars[1] == "聖誕");
  vars = searchVariants("头发");
  CHECK(vars.size() == 2 && vars[1] == "頭髮");
  // 搜索变体不产生禰变体（祢守卫同源）
  vars = searchVariants("圣灵请祢来");
  for (const auto& v : vars) CHECK(v.find("禰") == std::string::npos);
  CHECK(vars.size() == 2 && vars[1] == "聖靈請祢來");
  vars = searchVariants("祢");
  CHECK(vars.size() == 1 && vars[0] == "祢");
  // 歌库搜索评分+简繁变体+分类
  Library lib;
  lib.categoryTree = {{"c1", "敬拜", {{"c2", "圣诞", {}}}}, {"c3", "读经", {}}};
  LibSong a; a.id = "s1"; a.title = "聖靈請祢來"; a.artist = "約書亞";
  a.lyrics = "圣灵请你来"; a.categories = {"c2"}; a.updatedAt = 100;
  LibSong b; b.id = "s2"; b.title = "所有的荣耀"; b.lyrics = "圣灵充满";
  b.categories = {"c1"}; b.updatedAt = 200;
  LibSong c; c.id = "s3"; c.title = "诗篇"; c.lyrics = "耶和华是我的牧者";
  c.categories = {"c3"}; c.updatedAt = 300;
  lib.songs = {a, b, c};
  auto hits = searchSongs(lib.songs, "圣灵", lib.categoryTree);
  CHECK(hits.size() == 2 && hits[0].id == "s1");  // 繁体歌名命中且分高
  hits = searchSongs(lib.songs, "讀經", lib.categoryTree);
  CHECK(hits.size() == 1 && hits[0].id == "s3");  // 分类名简繁命中
  hits = searchSongs(lib.songs, "聖誕", lib.categoryTree);
  CHECK(hits.size() == 1 && hits[0].id == "s1");  // 繁查询变体命中简分类
  hits = searchSongs(lib.songs, "請你來", lib.categoryTree);
  CHECK(hits.size() == 1 && hits[0].id == "s1");  // 请字变体命中简歌词
  CHECK(searchSongs(lib.songs, "", lib.categoryTree).size() == 3);
  auto f = filterByCategory(lib.songs, "c1", lib.categoryTree);
  CHECK(f.size() == 2);  // 含子树 c2
  // 文件夹导出计划按分类层级+同名去重
  LibSong d = a; d.id = "s4"; d.categories = {};
  lib.songs.push_back(d);
  auto plan = libraryFolderPlan(lib, "txt");
  CHECK(plan.size() == 4);
  CHECK(plan[0].relPath == "敬拜/圣诞/聖靈請祢來.txt");
  CHECK(plan[3].relPath == "聖靈請祢來.txt");
  CHECK(safeFileSegment("a/b:c?") == "a_b_c_");
  CHECK(safeFileSegment("  ") == "未命名");
  CHECK(folderExtForFormat("pro") == ".pro");
  CHECK(folderExtForFormat("pro6") == ".txt");  // pro6 不做
  // 逐字/逐句格式
  Song song; song.title = "t";
  Section sec; sec.name = "主歌";
  Line ln; ln.text = "圣灵请你来"; sec.lines = {ln}; song.sections = {sec};
  CharFormat cf; cf.colorHex = "#ffd54f"; cf.bold = true;
  CHECK(applyCharFormat(song, 0, 0, 0, 2, cf));
  auto runs = formatRuns(song.sections[0].lines[0]);
  CHECK(runs.size() == 2 && runs[0].text == "圣灵" &&
        runs[0].format && runs[0].format->colorHex == "#ffd54f" &&
        runs[1].text == "请你来" && !runs[1].format);
  CHECK(!applyCharFormat(song, 0, 0, 3, 3, cf));
  CharFormat lf; lf.sizeScale = 1.2;
  CHECK(applyLineFormat(song, 0, 0, lf));
  runs = formatRuns(song.sections[0].lines[0]);
  CHECK(runs.size() == 2 && runs[1].format &&
        runs[1].format->sizeScale == 1.2);
  CHECK(clearCharFormats(song, 0, 0));
  CHECK(formatRuns(song.sections[0].lines[0]).size() == 1);
  // 样式模板应用
  SectionStyleTemplate tpl; tpl.name = "金色"; tpl.color = "#ffd54f";
  tpl.align = "left"; tpl.lh = 1.3;
  CHECK(applySectionStyleTemplate(song, 0, tpl));
  CHECK(song.sections[0].format.customized &&
        song.sections[0].format.alignment == 0);
  runs = formatRuns(song.sections[0].lines[0]);
  CHECK(runs.size() == 1 && runs[0].format &&
        runs[0].format->colorHex == "#ffd54f");
  std::printf("library_ops: %d checks, %d fails\n", checks, fails);
  return fails ? 1 : 0;
}
