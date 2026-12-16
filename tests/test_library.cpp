// 歌库 JSON 读写测试（ELECTRON_RULES.md §2）。独立 main，不依赖 CMake 集成：
// g++ -std=c++17 -Icore/include tests/test_library.cpp core/src/library.cpp
//     core/src/utf8.cpp -o /tmp/tlib && /tmp/tlib
#include "lyriccore/library.hpp"
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
using namespace lyriccore;
static int failures = 0;
static int checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { ++checks; auto va = (a); auto vb = (b); \
  if (!(va == vb)) { std::printf("FAIL %s:%d [%s] != [%s]\n", __FILE__, __LINE__, \
  std::string(va).c_str(), std::string(vb).c_str()); ++failures; } } while (0)
#define CHECK_VEC(a, ...) do { ++checks; \
  std::vector<std::string> va = (a); std::vector<std::string> vb = __VA_ARGS__; \
  if (va != vb) { std::printf("FAIL %s:%d vec size %zu != %zu\n", __FILE__, \
  __LINE__, va.size(), vb.size()); ++failures; } } while (0)

// 确定性 id 生成：prefix+1, prefix+2, …（共享计数，跨多次调用连续）
static IdGen seqGen(const std::string& prefix) {
  auto n = std::make_shared<int>(0);
  return [prefix, n]() { return prefix + std::to_string(++*n); };
}
static LibSong makeSong(const std::string& id, const std::string& title,
                        const std::string& lyrics = "") {
  LibSong song;
  song.id = id; song.title = title; song.lyrics = lyrics;
  return song;
}
static JsonValue mustParse(const std::string& text) {
  std::string error;
  auto v = parseJson(text, &error);
  if (!v) std::printf("mustParse failed: %s\n", error.c_str());
  CHECK(v.has_value());
  return v ? *v : JsonValue();
}

int main() {
  // ---- JSON 基础：转义/代理对/数字保真/重复 key/错误 ----------------------
  {
    JsonValue v = mustParse("\"A\\u0042\\ud83d\\ude00\\n\\\"\\\\\\/\"");
    CHECK_EQ(v.stringValue, std::string("AB\xF0\x9F\x98\x80\n\"\\/"));
    JsonValue lone = mustParse("\"\\ud83dX\"");
    CHECK_EQ(lone.stringValue, std::string("\xEF\xBF\xBDX"));  // 孤立代理→FFFD
    JsonValue nums = mustParse("[1.50,1E+3,-0,0.1]");
    CHECK_EQ(stringifyJson(nums, -1), std::string("[1.50,1E+3,-0,0.1]"));
    CHECK(nums.arrayValue[0].numberValue == 1.5);
    CHECK_EQ(stringifyJson(JsonValue(0.1), -1), std::string("0.1"));
    CHECK_EQ(stringifyJson(JsonValue(1e21), -1), std::string("1e+21"));
    CHECK_EQ(stringifyJson(JsonValue(0.00001), -1), std::string("0.00001"));
    CHECK_EQ(stringifyJson(JsonValue(1e-7), -1), std::string("1e-7"));
    CHECK_EQ(stringifyJson(JsonValue(-0.0), -1), std::string("0"));
    CHECK_EQ(stringifyJson(JsonValue(std::nan("")), -1), std::string("null"));
    JsonValue dup = mustParse("{\"a\":1,\"b\":2,\"a\":3}");
    CHECK_EQ(stringifyJson(dup, -1), std::string("{\"a\":3,\"b\":2}"));
    JsonValue pretty = JsonValue::makeObject(
        {{"a", JsonValue::makeArray()}, {"b", JsonValue::makeObject()}});
    CHECK_EQ(stringifyJson(pretty, 2),
             std::string("{\n  \"a\": [],\n  \"b\": {}\n}"));
    JsonValue esc = JsonValue(std::string("a\"b\\c\nd\x01\x1f"));
    CHECK_EQ(stringifyJson(esc, -1),
             std::string("\"a\\\"b\\\\c\\nd\\u0001\\u001f\""));
    CHECK(parseJson("\xEF\xBB\xBF{\"a\":1}").has_value());  // BOM 容忍
    for (const char* bad : {"", "{", "[1,]", "{\"a\":01}", "\"\\x\"",
                            "{} x", "[1 2]", "nul", "{\"a\" 1}"}) {
      std::string error;
      CHECK(!parseJson(bad, &error).has_value());
      CHECK(!error.empty());
    }
    std::string ctrl = "\"a";
    ctrl += '\x01';
    ctrl += "\"";
    CHECK(!parseJson(ctrl).has_value());
    JsonValue obj = JsonValue::makeObject({{"x", JsonValue(1)}});
    obj.set("y", JsonValue(2));
    obj.set("x", JsonValue(3));
    CHECK_EQ(stringifyJson(obj, -1), std::string("{\"x\":3,\"y\":2}"));
    CHECK(obj.find("y") && obj.find("y")->numberValue == 2);
    CHECK(obj.find("z") == nullptr);
  }

  // ---- Electron 格式样本（§2.4）：读入→写出→再读，字段不丢 ----------------
  const std::string sample = R"JSON({
  "version": 2,
  "exportedAt": "2026-12-16T05:00:00.000Z",
  "categoryTree": [
    {"id": "cat-worship", "name": "敬拜", "children": [
      {"id": "cat-sunday", "name": "主日敬拜", "children": []},
      {"id": "cat-praise", "name": "赞美", "children": []}
    ]},
    {"id": "cat-fellow", "name": "团契", "children": []}
  ],
  "categories": ["敬拜", "主日敬拜", "赞美", "团契"],
  "songs": [
    {
      "id": "song-1", "title": "奇异恩典", "artist": "赞美之泉",
      "lyrics": "主歌一\n奇异恩典 何等甘甜\n\n副歌\n我罪已得赦免 \"恩典\" \\ 路",
      "categories": ["cat-sunday", "赞美", "新分类"],
      "updatedAt": 1735689600000,
      "themes": [
        {"page": 2, "themeId": "dark", "themeName": "深色"},
        {"page": 0, "themeId": "title-theme"},
        {"page": 2, "themeId": "dark", "themeName": "重复应去"},
        {"page": 1.9, "themeId": " blue ", "themeName": "  "},
        {"page": -1, "themeId": "bad"},
        {"page": 3, "themeId": "  "}
      ],
      "titlePage": {"trans": "Amazing Grace", "py": "qi yi en dian",
                    "lang": "en", "showTr": true, "showPy": false},
      "titleStyles": {
        "para": {"font": "Microsoft YaHei", "size": 72, "bold": true,
                 "ratio": 1.50, "nested": {"a": [1, 2, {"x": null}]}},
        "trPara": {"size": 36, "color": "#cfe8ff"},
        "units": {
          "title:1": [{"text": "赞美之泉", "size": 40}],
          "title:0": [{"text": "奇异恩典", "runs": [{"t": "奇", "c": "#fff"}]}],
          "unknown:key": [{"drop": true}],
          "title:3:py": "not-array",
          "title:2:tr:0": [{"text": "Amazing Grace"}]
        }
      }
    },
    {"id": "song-2", "title": "祢使一切都更新", "artist": "",
     "lyrics": "", "categories": [], "updatedAt": 0, "themes": []}
  ],
  "shareManifest": {"count": 2, "songs": [], "forwardNote": {"zh-CN": "x"}}
})JSON";
  Library lib;
  {
    ImportResult r = parseImport(sample, seqGen("cat-new-"));
    CHECK(r.ok);
    CHECK(r.error.empty());
    CHECK(r.invalid == 0);
    lib = r.library;
    CHECK(lib.version == 2);
    CHECK(lib.categoryTree.size() == 3);  // 敬拜/团契 + 未知「新分类」顶层新建
    CHECK_EQ(lib.categoryTree[0].name, std::string("敬拜"));
    CHECK(lib.categoryTree[0].children.size() == 2);
    CHECK_EQ(lib.categoryTree[2].name, std::string("新分类"));
    CHECK_EQ(lib.categoryTree[2].id, std::string("cat-new-1"));
    CHECK_VEC(lib.categories,
              (std::vector<std::string>{"敬拜", "主日敬拜", "赞美", "团契",
                                        "新分类"}));
    CHECK(lib.songs.size() == 2);
    const LibSong& s = lib.songs[0];
    CHECK_EQ(s.id, std::string("song-1"));
    CHECK_EQ(s.title, std::string("奇异恩典"));
    CHECK_EQ(s.artist, std::string("赞美之泉"));
    CHECK(s.lyrics.find("我罪已得赦免 \"恩典\" \\ 路") != std::string::npos);
    // id 保留、分类名「赞美」映射为 id、未知「新分类」新建后引用其 id
    CHECK_VEC(s.categories, (std::vector<std::string>{"cat-sunday",
                                                      "cat-praise",
                                                      "cat-new-1"}));
    CHECK(s.updatedAt == 1735689600000.0);
    CHECK(s.themes.size() == 3);  // 去重 + 丢负页/空 themeId，page 升序
    CHECK(s.themes[0].page == 0 && s.themes[0].themeId == "title-theme" &&
          s.themes[0].themeName == "title-theme");  // themeName 缺省用 themeId
    CHECK(s.themes[1].page == 1 && s.themes[1].themeId == "blue" &&
          s.themes[1].themeName == "blue");  // 1.9 取整、空白名回退
    CHECK(s.themes[2].page == 2 && s.themes[2].themeName == "深色");
    CHECK(s.titlePage.has_value());
    CHECK_EQ(s.titlePage->trans, std::string("Amazing Grace"));
    CHECK_EQ(s.titlePage->py, std::string("qi yi en dian"));
    CHECK_EQ(s.titlePage->lang, std::string("en"));
    CHECK(s.titlePage->showTr && !s.titlePage->showPy);
    CHECK(s.titleStyles.has_value());
    CHECK(s.titleStyles->para && s.titleStyles->para->find("size") &&
          s.titleStyles->para->find("size")->numberValue == 72);
    CHECK(s.titleStyles->para->find("ratio") &&
          s.titleStyles->para->find("ratio")->numberRaw == "1.50");
    CHECK(s.titleStyles->trPara &&
          s.titleStyles->trPara->find("color")->stringValue == "#cfe8ff");
    CHECK(s.titleStyles->units.size() == 3);  // 未知键/非数组值丢弃
    CHECK_EQ(s.titleStyles->units[0].first, std::string("title:0"));
    CHECK_EQ(s.titleStyles->units[1].first, std::string("title:1"));
    CHECK_EQ(s.titleStyles->units[2].first, std::string("title:2:tr:0"));
    const LibSong& s2 = lib.songs[1];
    CHECK_EQ(s2.title, std::string("祢使一切都更新"));  // \u7952 已解码
    CHECK(s2.themes.empty() && !s2.titlePage && !s2.titleStyles);
  }
  {
    std::string out = serializeLibrary(lib, "2026-12-16T06:00:00.000Z");
    // 字段序 version/exportedAt/categoryTree/categories/songs/shareManifest
    auto pos = [&](const char* key) { return out.find(key); };
    CHECK(pos("\"version\"") < pos("\"exportedAt\""));
    CHECK(pos("\"exportedAt\"") < pos("\"categoryTree\""));
    CHECK(pos("\"categoryTree\"") < pos("\"categories\""));
    CHECK(pos("\"categories\"") < pos("\"songs\""));
    CHECK(pos("\"songs\"") < pos("\"shareManifest\""));
    CHECK(out.find("1.50") != std::string::npos);  // titleStyles 数字词面保真
    CHECK(out.find("unknown:key") == std::string::npos);
    JsonValue payload = mustParse(out);
    CHECK(payload.find("version")->numberValue == 2);
    CHECK_EQ(payload.find("exportedAt")->stringValue,
             std::string("2026-12-16T06:00:00.000Z"));
    const JsonValue* manifest = payload.find("shareManifest");
    CHECK(manifest && manifest->find("count")->numberValue == 2);
    CHECK(manifest->find("songs")->arrayValue.size() == 2);
    CHECK_EQ(manifest->find("songs")->arrayValue[0].find("title")->stringValue,
             std::string("奇异恩典"));
    CHECK(manifest->find("songs")->arrayValue[0].find("updatedAt")
              ->numberValue == 1735689600000.0);
    CHECK_EQ(manifest->find("forwardNote")->find("zh-CN")->stringValue,
             std::string("公开链接一经转发即难以收回。"));
    // 再读：整库逐字段相等（themes/titlePage/titleStyles/嵌套分类不丢）
    ImportResult r2 = parseImport(out, seqGen("cat-should-not-use-"));
    CHECK(r2.ok && r2.invalid == 0);
    CHECK(r2.library == lib);
    // 自定义 forwardNote + 缺省 exportedAt 形态
    std::string out2 = serializeLibrary(
        lib, "", JsonValue::makeObject({{"en", JsonValue("note")}}));
    JsonValue p2 = mustParse(out2);
    CHECK_EQ(p2.find("shareManifest")->find("forwardNote")->find("en")
                 ->stringValue,
             std::string("note"));
    std::string iso = p2.find("exportedAt")->stringValue;
    CHECK(iso.size() == 24 && iso[10] == 'T' && iso.back() == 'Z');
    // 空库导出
    JsonValue empty = mustParse(serializeLibrary(Library{}, "2026-01-01T00:00:00.000Z"));
    CHECK(empty.find("shareManifest")->find("count")->numberValue == 0);
    CHECK(empty.find("songs")->arrayValue.empty());
  }

  // ---- cleanSong / titlePage / titleStyles 清洗细则 ------------------------
  {
    CHECK(!cleanSong(mustParse("{}")));
    CHECK(!cleanSong(mustParse("{\"id\":\" \",\"title\":\"x\"}")));
    CHECK(!cleanSong(mustParse("{\"id\":\"a\"}")));
    CHECK(!cleanSong(mustParse("[]")));
    auto s = cleanSong(mustParse(
        "{\"id\":\" a \",\"title\":\" T \",\"artist\":\" A \","
        "\"lyrics\":\"  line \\n\\n\",\"categories\":[\" x \",\"x\",\"\",123,null,true],"
        "\"updatedAt\":\"1735\",\"themes\":\"bad\",\"extra\":1}"));
    CHECK(s.has_value());
    CHECK_EQ(s->id, std::string("a"));
    CHECK_EQ(s->title, std::string("T"));
    CHECK_EQ(s->artist, std::string("A"));
    CHECK_EQ(s->lyrics, std::string("  line \n\n"));  // 歌词不 trim
    CHECK_VEC(s->categories,
              (std::vector<std::string>{"x", "123", "true"}));
    CHECK(s->updatedAt == 1735);
    CHECK(s->themes.empty() && !s->titlePage && !s->titleStyles);
    auto badTime = cleanSong(mustParse(
        "{\"id\":\"a\",\"title\":\"t\",\"updatedAt\":-5,\"lyrics\":null}"));
    CHECK(badTime && badTime->updatedAt == 0 && badTime->lyrics.empty());
    // titlePage：trans/py 都空→字段缺失；show 仅 ===false 为 false；不 trim
    auto tp0 = cleanSong(mustParse(
        "{\"id\":\"a\",\"title\":\"t\",\"titlePage\":{\"trans\":\"\",\"py\":\"\"}}"));
    CHECK(tp0 && !tp0->titlePage);
    auto tp1 = cleanSong(mustParse(
        "{\"id\":\"a\",\"title\":\"t\",\"titlePage\":{\"trans\":\" \","
        "\"showTr\":0,\"showPy\":false}}"));
    CHECK(tp1 && tp1->titlePage && tp1->titlePage->trans == " " &&
          tp1->titlePage->showTr && !tp1->titlePage->showPy);
    // titleStyles：全空→缺失；para 数组丢弃；空对象 para/空数组 units 视为有
    auto ts0 = cleanSong(mustParse(
        "{\"id\":\"a\",\"title\":\"t\",\"titleStyles\":{\"units\":{\"no\":[]}}}"));
    CHECK(ts0 && !ts0->titleStyles);
    auto ts1 = cleanSong(mustParse(
        "{\"id\":\"a\",\"title\":\"t\",\"titleStyles\":{\"para\":[1]}}"));
    CHECK(ts1 && !ts1->titleStyles);
    auto ts2 = cleanSong(mustParse(
        "{\"id\":\"a\",\"title\":\"t\",\"titleStyles\":{\"para\":{}}}"));
    CHECK(ts2 && ts2->titleStyles && ts2->titleStyles->para);
    auto ts3 = cleanSong(mustParse(
        "{\"id\":\"a\",\"title\":\"t\",\"titleStyles\":{\"units\":{\"title:0\":[]}}}"));
    CHECK(ts3 && ts3->titleStyles && ts3->titleStyles->units.size() == 1);
    // themes：page 字符串数字可收、缺 page 丢弃
    auto th = cleanThemes(mustParse(
        "[{\"page\":\"2\",\"themeId\":\"a\"},{\"themeId\":\"b\"},"
        "{\"page\":0,\"themeId\":\"c\",\"themeName\":\"C\"},\"junk\"]"));
    CHECK(th.size() == 2 && th[0].themeId == "c" && th[1].page == 2);
  }

  // ---- cleanTree：同级同名留首个、空名丢弃、空 id 生成 ---------------------
  {
    auto tree = cleanTree(mustParse(
        "[{\"id\":\"\",\"name\":\" Worship \",\"children\":["
        "{\"id\":\"c1\",\"name\":\"Sunday\"},{\"id\":\"c2\",\"name\":\"sunday\"},"
        "{\"id\":\"c3\",\"name\":\" \"}]},"
        "{\"id\":\"x\",\"name\":\"worship\"},{\"name\":\"团契\"}]"),
        seqGen("cat-gen-"));
    CHECK(tree.size() == 2);
    CHECK_EQ(tree[0].name, std::string("Worship"));
    CHECK_EQ(tree[0].id, std::string("cat-gen-1"));
    CHECK(tree[0].children.size() == 1);
    CHECK_EQ(tree[0].children[0].id, std::string("c1"));
    CHECK_EQ(tree[1].name, std::string("团契"));
    CHECK_EQ(tree[1].id, std::string("cat-gen-2"));
    CHECK(cleanTree(mustParse("{}")).empty());
    // 不注入 gen：默认 id 为 cat 前缀
    auto defTree = cleanTree(std::vector<CategoryNode>{{"", "敬拜", {}}});
    CHECK(defTree.size() == 1 && defTree[0].id.rfind("cat", 0) == 0 &&
          defTree[0].id.size() > 10);
    auto flat = migrateFlatCategories({"敬拜", " 敬拜 ", "", "团契"},
                                      seqGen("cat-m-"));
    CHECK(flat.size() == 2 && flat[1].id == "cat-m-2");
  }

  // ---- normalizeLibrary：名→id 映射、未知新建、扁平回填 --------------------
  {
    Library in;
    in.version = 1;
    in.categories = {"过期扁平表"};
    in.categoryTree = {{"cat1", "敬拜", {{"cat2", "主日", {}}}},
                       {"catW", "Worship", {}}};
    LibSong song;
    song.id = "s1"; song.title = "歌";
    song.categories = {"cat2", "敬拜", "主日", "worship", "未知", "未知"};
    in.songs = {song, LibSong{}};  // 第二首无效，应丢弃
    Library out = normalizeLibrary(in, seqGen("cat-n-"));
    CHECK(out.version == 2);
    CHECK(out.songs.size() == 1);
    CHECK_VEC(out.songs[0].categories,
              (std::vector<std::string>{"cat2", "cat1", "catW", "cat-n-1"}));
    CHECK(out.categoryTree.size() == 3);
    CHECK_EQ(out.categoryTree[2].name, std::string("未知"));
    CHECK_VEC(out.categories, (std::vector<std::string>{
                                  "敬拜", "主日", "Worship", "未知"}));
    // raw 版：无 categoryTree 时由 categories 名表迁移建树
    Library raw = normalizeLibrary(mustParse(
        "{\"version\":1,\"categories\":[\"敬拜\",\"敬拜\",\"团契\"],"
        "\"songs\":[{\"id\":\"s\",\"title\":\"t\",\"categories\":[\"团契\"]}]}"),
        seqGen("cat-r-"));
    CHECK(raw.categoryTree.size() == 2);
    CHECK_VEC(raw.songs[0].categories, (std::vector<std::string>{"cat-r-2"}));
    CHECK_VEC(raw.categories,
              (std::vector<std::string>{"敬拜", "团契"}));
    // categoryTree 是（空）数组则不迁移扁平名表（§2.4 字面口径）
    Library raw2 = normalizeLibrary(mustParse(
        "{\"version\":2,\"categoryTree\":[],\"categories\":[\"敬拜\"],"
        "\"songs\":[]}"));
    CHECK(raw2.categoryTree.empty() && raw2.categories.empty());
    CHECK(normalizeLibrary(mustParse("[]")).songs.empty());
  }

  // ---- parseImport：版本校验 / songs 须数组 / invalid 计数 -----------------
  {
    for (const char* bad :
         {"", "[]", "{}", "{\"version\":0,\"songs\":[]}",
          "{\"version\":0.5,\"songs\":[]}", "{\"version\":\"2\",\"songs\":[]}",
          "{\"version\":2}", "{\"version\":2,\"songs\":{}}"}) {
      ImportResult r = parseImport(bad);
      CHECK(!r.ok);
      CHECK(!r.error.empty());
    }
    ImportResult newer = parseImport("{\"version\":3,\"songs\":[]}");
    CHECK(!newer.ok);
    CHECK(newer.error.find("新") != std::string::npos);
    ImportResult v1 = parseImport("{\"version\":1,\"songs\":[]}");
    CHECK(v1.ok && v1.library.version == 2);
    // 无 version 视为 v1 宽容读入（迁移口径，导出恒写 2）
    ImportResult noVer = parseImport(
        "{\"categories\":[\"敬拜\"],\"songs\":[{\"id\":\"a\","
        "\"title\":\"甲\",\"categories\":[\"敬拜\"]}]}");
    CHECK(noVer.ok && noVer.library.version == 2);
    CHECK(noVer.library.songs.size() == 1);
    ImportResult mixed = parseImport(
        "{\"version\":2,\"songs\":["
        "{\"id\":\"a\",\"title\":\"甲\"},{\"id\":\"b\"},{\"title\":\"乙\"},"
        "\"junk\",{\"id\":\"c\",\"title\":\"丙\"}]}");
    CHECK(mixed.ok);
    CHECK(mixed.invalid == 3);
    CHECK(mixed.library.songs.size() == 2);
  }

  // ---- mergeById / mergeTree / mergeImport --------------------------------
  {
    std::vector<LibSong> dst = {makeSong("a", "甲", "原歌词")};
    std::vector<LibSong> src = {makeSong("a", "甲改", "新歌词"),
                                makeSong("b", "乙"),
                                makeSong("b", "乙重复")};
    MergeByIdResult r = mergeById(dst, src);
    CHECK(r.added == 1 && r.skipped == 2);
    CHECK(dst.size() == 2);
    CHECK_EQ(dst[0].lyrics, std::string("原歌词"));  // 已有 id 不覆盖

    std::vector<CategoryNode> dtree = {
        {"cat1", "敬拜", {{"cat2", "主日", {}}}}, {"cat9", "团契", {}}};
    std::vector<CategoryNode> stree = {
        {"other1", "敬拜", {{"other2", "主日", {}}, {"cat9", "青年", {}}}},
        {"cat1", "新名", {}}};
    auto idMap = mergeTree(dtree, stree, seqGen("cat-new-"));
    CHECK(dtree.size() == 3);
    CHECK(dtree[0].children.size() == 2);  // 主日合并、青年新增
    CHECK_EQ(dtree[0].children[1].name, std::string("青年"));
    CHECK_EQ(dtree[0].children[1].id, std::string("cat-new-1"));  // id 冲突换新
    CHECK_EQ(dtree[2].name, std::string("新名"));
    CHECK_EQ(dtree[2].id, std::string("cat-new-2"));
    CHECK(idMap.size() == 4);
    CHECK_EQ(idMap["other1"], std::string("cat1"));
    CHECK_EQ(idMap["other2"], std::string("cat2"));
    CHECK_EQ(idMap["cat9"], std::string("cat-new-1"));
    CHECK_EQ(idMap["cat1"], std::string("cat-new-2"));

    Library dstLib;
    dstLib.categoryTree = {{"cat1", "敬拜", {}}};
    dstLib.categories = {"敬拜"};
    dstLib.songs = {makeSong("a", "甲", "原歌词")};
    Library srcLib;
    srcLib.categoryTree = {{"other1", "敬拜", {}}, {"other2", "团契", {}}};
    LibSong dup = makeSong("a", "甲", "不应覆盖");
    LibSong fresh = makeSong("b", "乙", "歌词");
    fresh.categories = {"other1", "other2"};
    srcLib.songs = {dup, fresh};
    ImportMergeResult mr = mergeImport(dstLib, srcLib, seqGen("cat-x-"));
    CHECK(mr.added == 1 && mr.skipped == 1);
    CHECK_EQ(dstLib.songs[0].lyrics, std::string("原歌词"));
    CHECK_VEC(dstLib.songs[1].categories,
              (std::vector<std::string>{"cat1", "other2"}));
    CHECK_VEC(dstLib.categories,
              (std::vector<std::string>{"敬拜", "团契"}));
  }

  // ---- upsertSong：同名同歌手更新保留 id/categories；新建 categories 空 -----
  {
    std::vector<LibSong> songs;
    LibSong first;
    first.id = "song1"; first.title = "Amazing Grace"; first.artist = "John";
    first.lyrics = "旧歌词"; first.categories = {"cat1"};
    first.updatedAt = 1000;
    first.themes = {{0, "dark", "深色"}};
    first.titlePage = TitlePage{"译", "", "en", true, true};
    songs.push_back(first);
    IdGen gen = seqGen("song-new-");
    LibSong draft;
    draft.title = " amazing grace ";
    draft.artist = " JOHN ";
    draft.lyrics = "新歌词";
    draft.updatedAt = 2000;
    // themes/titlePage/titleStyles 未带 = 当前值为空，覆盖清除
    CHECK_EQ(upsertSong(songs, draft, gen), std::string("song1"));
    CHECK(songs.size() == 1);
    CHECK_EQ(songs[0].title, std::string("Amazing Grace"));  // 保留原写法
    CHECK_EQ(songs[0].lyrics, std::string("新歌词"));
    CHECK(songs[0].updatedAt == 2000);
    CHECK_VEC(songs[0].categories, (std::vector<std::string>{"cat1"}));
    CHECK(songs[0].themes.empty() && !songs[0].titlePage);
    // updatedAt 未填（0）时保留原值
    draft.updatedAt = 0;
    draft.lyrics = "更新歌词";
    CHECK_EQ(upsertSong(songs, draft, gen), std::string("song1"));
    CHECK(songs[0].updatedAt == 2000);
    // 新建：id 生成、categories 置空（draft 带的分类不带入，同 Electron）
    LibSong fresh;
    fresh.title = "新歌"; fresh.lyrics = "词"; fresh.updatedAt = 3000;
    fresh.categories = {"catX"};
    CHECK_EQ(upsertSong(songs, fresh, gen), std::string("song-new-1"));
    CHECK(songs.size() == 2 && songs[1].categories.empty());
    // draft.id 与现有冲突（不同歌）→ 换生成 id
    LibSong collide;
    collide.id = "song1"; collide.title = "另一首"; collide.updatedAt = 4000;
    CHECK_EQ(upsertSong(songs, collide, gen), std::string("song-new-2"));
    // 歌名空拒绝
    LibSong noTitle;
    noTitle.title = "  ";
    CHECK_EQ(upsertSong(songs, noTitle, gen), std::string(""));
    CHECK(songs.size() == 3);
    // 不注入 gen：默认 id 为 song 前缀
    std::vector<LibSong> empty;
    LibSong autoId;
    autoId.title = "自动";
    std::string id = upsertSong(empty, autoId);
    CHECK(id.rfind("song", 0) == 0 && id.size() > 10);
  }

  // ---- lyricsHash：正规化 + 双哈希稳定性 ------------------------------------
  {
    CHECK_EQ(normLyrics("  a \r\n\r\n\r\n b\t\n\n"), std::string("a\n\nb"));
    CHECK_EQ(normLyrics(" \n\n"), std::string(""));
    CHECK_EQ(lyricsHash(""), std::string(""));
    CHECK_EQ(lyricsHash("  \n\n "), std::string(""));
    // 期望值按 Electron 源 ssNormLyrics/ssLyrHash 原文独立算出
    // （files/desktop-lyric-tool/app/index.html L26210-L26237）：
    // h1 初值 2166136261、h1=imul(h1^c,16777619)（L26228/L26232）；
    // h2 初值 5381、h2=(h2*33)^c 异或版（L26229/L26233，非旧实现的 h*33+c）；
    // c=charCodeAt 逐 UTF-16 码元（L26231）；输出 hex(h1)+hex(h2)（L26236）。
    // 故前 8 位（FNV 半）与旧值相同、后 8 位（djb2 半）不同。
    CHECK_EQ(lyricsHash("奇异恩典\n何等甘甜"),
             std::string("3aa77ec74ff48683"));
    CHECK_EQ(lyricsHash("\xF0\x9F\x98\x80"),
             std::string("cb31c4b80050fe98"));  // 星平面字符走代理对两码元
    CHECK_EQ(normLyrics("\xEF\xBB\xBF\xE2\x80\x83奇异恩典\xE2\x80\x83\n"),
             std::string("奇异恩典"));  // JS trim 全集：U+FEFF/U+2003（L26217）
    CHECK_EQ(lyricsHash(" 奇异恩典 \r\n 何等甘甜 \n"),
             lyricsHash("奇异恩典\n何等甘甜"));
    CHECK_EQ(lyricsHash("奇异恩典\n\n\n何等甘甜"),
             lyricsHash("奇异恩典\n\n何等甘甜"));  // 连续空行折一
    CHECK(lyricsHash("奇异恩典\n何等甘甜") !=
          lyricsHash("奇异恩典\n\n何等甘甜"));  // 单个空行保留、哈希不同
    CHECK(lyricsHash("甲") != lyricsHash("乙"));
    std::string h = lyricsHash("任意歌词");
    CHECK(h.size() == 16);
    CHECK(h.find_first_not_of("0123456789abcdef") == std::string::npos);
  }

  // ---- songFileObj / songFromRemote（§2.6 单歌文件，categories 用名） -------
  {
    std::vector<CategoryNode> tree = {
        {"cat1", "敬拜", {{"cat2", "主日", {}}}}};
    LibSong song;
    song.id = "s1"; song.title = "歌"; song.artist = "歌手";
    song.lyrics = "词"; song.updatedAt = 1234;
    song.categories = {"cat2", "cat1", "missing", "cat2"};
    song.themes = {{0, "dark", "深色"}};
    song.titlePage = TitlePage{"Trans", "py", "en", true, false};
    TitleStyles styles;
    styles.para = mustParse("{\"size\":72}");
    song.titleStyles = styles;
    JsonValue obj = songFileObj(song, tree);
    CHECK_EQ(stringifyJson(*obj.find("categories"), -1),
             std::string("[\"主日\",\"敬拜\"]"));  // 名形态、查不到丢弃、去重
    CHECK_EQ(obj.find("title")->stringValue, std::string("歌"));
    CHECK(obj.find("themes") && obj.find("titleStyles") &&
          obj.find("titlePage"));
    std::string compact = stringifyJson(obj, -1);
    CHECK(compact.find("\"themes\"") < compact.find("\"titleStyles\""));
    CHECK(compact.find("\"titleStyles\"") < compact.find("\"titlePage\""));

    Library remoteLib;
    remoteLib.categoryTree = tree;
    auto remote = songFromRemote(mustParse(
        "{\"id\":\"s2\",\"title\":\"远端歌\",\"categories\":[\"主日\",\"新团契\",\"敬拜\"],"
        "\"themes\":\"bad\",\"titlePage\":{\"trans\":\"\",\"py\":\"\"},"
        "\"titleStyles\":{\"units\":{\"title:0\":[{\"t\":1}],\"no\":[]}}}"),
        remoteLib, seqGen("cat-new-"));
    CHECK(remote.has_value());
    CHECK_VEC(remote->categories,
              (std::vector<std::string>{"cat2", "cat-new-1", "cat1"}));
    CHECK(remote->themes.empty());       // 非数组补 []
    CHECK(!remote->titlePage);           // 清洗后才带
    CHECK(remote->titleStyles && remote->titleStyles->units.size() == 1);
    CHECK(remoteLib.categoryTree.size() == 2);  // 未知名字顶层新建
    CHECK_VEC(remoteLib.categories,
              (std::vector<std::string>{"敬拜", "主日", "新团契"}));
    // 无效远端歌不触碰分类树
    size_t before = remoteLib.categoryTree.size();
    CHECK(!songFromRemote(mustParse("{\"title\":\"无 id\"}"), remoteLib));
    CHECK(remoteLib.categoryTree.size() == before);
    // 单歌文件写出→读回：分类名往返不丢
    std::vector<CategoryNode> tree2 = tree;
    auto back = songFromRemote(obj, tree2, seqGen("cat-z-"));
    CHECK(back.has_value());
    CHECK_VEC(back->categories, (std::vector<std::string>{"cat2", "cat1"}));
    CHECK(back->titlePage && back->titleStyles);
    CHECK(tree2.size() == 1);  // 名字都已知，不新建
  }

  std::printf("%d checks, %d failures\n", checks, failures);
  if (failures == 0) std::printf("ALL TESTS PASSED\n");
  return failures ? 1 : 0;
}
