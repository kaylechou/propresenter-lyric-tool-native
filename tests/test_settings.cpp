// 设置持久化测试（ELECTRON_RULES.md §3 67 字段 + §4 键表）。独立 main：
// g++ -std=c++17 -Wall -Wextra -Icore/include tests/test_settings.cpp
//     core/src/settings.cpp core/src/library.cpp core/src/utf8.cpp
//     -o /tmp/tsettings && /tmp/tsettings
#include "lyriccore/settings.hpp"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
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

static IdGen seqGen(const std::string& prefix) {
  auto n = std::make_shared<int>(0);
  return [prefix, n]() { return prefix + std::to_string(++*n); };
}
static JsonValue mustParse(const std::string& text) {
  std::string error;
  auto v = parseJson(text, &error);
  if (!v) std::printf("mustParse failed: %s\n", error.c_str());
  CHECK(v.has_value());
  return v ? *v : JsonValue();
}

int main() {
  // ---- 67 字段默认值逐项（§3 表） -----------------------------------------
  {
    Settings s = Settings::defaults();
    CHECK(settingsFieldNames().size() == 67);
    CHECK(s.perSlide == 2);
    CHECK_EQ(s.pageBy, std::string("lines"));
    CHECK(s.maxChars == 24);
    CHECK_EQ(s.mode, std::string("section"));
    CHECK(s.labelAsTag == true);
    CHECK_EQ(s.fontKey, std::string("yahei"));
    CHECK(s.fontScale == 1);
    CHECK(s.fontPt == 60);
    CHECK(s.lineHeight == 1);
    CHECK(s.lineSpacingPct == 100);
    CHECK(s.paraSpacing == 0);
    CHECK(s.charSpacing == 0);
    CHECK(s.marginL == 0 && s.marginT == 0 && s.marginR == 0 && s.marginB == 0);
    CHECK(s.strokeOn == false);
    CHECK(s.strokeWidth == 7);
    CHECK_EQ(s.strokeColor, std::string("#000000"));
    CHECK(s.shadowOn == false);
    CHECK(s.shadowAngle == 315);
    CHECK(s.shadowOffset == 5);
    CHECK(s.shadowRadius == 5);
    CHECK(s.shadowOpacity == 0.75);
    CHECK_EQ(s.shadowColor, std::string("#000000"));
    CHECK(s.strokeStyle == 0);
    CHECK_EQ(s.shapeKind, std::string("none"));
    CHECK_EQ(s.shapeFill, std::string("#000000"));
    CHECK(s.shapeFillAlpha == 0.5);
    CHECK(s.shapeStrokeOn == true);
    CHECK(s.shapeStrokeW == 3);
    CHECK_EQ(s.shapeStrokeColor, std::string("#ffffff"));
    CHECK_EQ(s.shapePos, std::string("text"));
    CHECK(s.shapeRound == 0.2);
    CHECK(s.shapeSides == 6);
    CHECK(!s.shapeW.has_value() && !s.shapeH.has_value());
    CHECK_EQ(s.revealMode, std::string("none"));
    CHECK(s.bold == true);
    CHECK(s.italic == false);
    CHECK_EQ(s.align, std::string("center"));
    CHECK_EQ(s.textColor, std::string("#ffffff"));
    CHECK_EQ(s.canvasSize, std::string("1920x1080"));
    CHECK(s.textGradOn == false);
    CHECK_EQ(s.textGradFrom, std::string("#00ff00"));
    CHECK_EQ(s.textGradTo, std::string("#ff0000"));
    CHECK(s.textGradAngle == 298);
    CHECK(s.textTransform == 0);
    CHECK(s.titleSlideOn == true);
    CHECK_EQ(s.titleFontKey, std::string("yahei"));
    CHECK(s.titlePt == 72);
    CHECK_EQ(s.titleColor, std::string("#ffffff"));
    CHECK(s.titleBold == true);
    CHECK(s.titleItalic == false);
    CHECK_EQ(s.titleAlign, std::string("center"));
    CHECK(s.labelColors.isObject() && s.labelColors.objectValue.empty());
    CHECK(s.labelHotKeys.isObject() && s.labelHotKeys.objectValue.empty());
    CHECK(s.useTranslate == false);
    CHECK(s.usePinyin == false);
    CHECK(s.transLangs.size() == 1 && s.transLangs[0].code == "en" &&
          s.transLangs[0].name == "英语 English");
    CHECK_EQ(s.pyStyle, std::string("below"));
    CHECK_EQ(s.pyTone, std::string("none"));
    CHECK_EQ(s.targetPlatform, std::string("windows"));
    CHECK_EQ(s.nxSizeMode, std::string("ratio"));
    CHECK(s.nxRatioA == 1 && s.nxRatioB == 1);
    CHECK(!s.nxSizePt.has_value());
    // snapshot = 67 白名单字段（顺序一致）+ tqQtVersion（Qt 前缀键，
    // 不进 Electron 67 字段白名单）
    JsonValue snap = s.snapshot();
    CHECK(snap.objectValue.size() == 68);
    CHECK(snap.find(kQtVersionKey) &&
          snap.find(kQtVersionKey)->numberValue == kQtDataVersion);
    CHECK(!isSettingsField(kQtVersionKey));
    for (size_t i = 0; i < settingsFieldNames().size(); ++i)
      CHECK(snap.objectValue[i].first == settingsFieldNames()[i]);
    CHECK(snap.find("shapeW")->isNull() && snap.find("nxSizePt")->isNull());
  }

  // ---- 往返：改遍各类字段 -> serialize -> parse 不丢 ------------------------
  {
    Settings s;
    s.perSlide = 3; s.pageBy = "chars"; s.maxChars = 18.5; s.mode = "flow";
    s.labelAsTag = false; s.fontKey = "songti"; s.fontScale = 1.25;
    s.fontPt = 84; s.lineHeight = 1.2; s.lineSpacingPct = 120;
    s.paraSpacing = 4; s.charSpacing = 2;
    s.marginL = 10; s.marginT = 20; s.marginR = 30; s.marginB = 40;
    s.strokeOn = true; s.strokeWidth = 12.6; s.strokeColor = "#006400";
    s.shadowOn = true; s.shadowAngle = 130; s.shadowOffset = 10;
    s.shadowRadius = 5; s.shadowOpacity = 0.5; s.shadowColor = "#9d44b8";
    s.strokeStyle = 1; s.shapeKind = "roundRect"; s.shapeFill = "#112233";
    s.shapeFillAlpha = 0.8; s.shapeStrokeOn = false; s.shapeStrokeW = 2;
    s.shapeStrokeColor = "#ffcc00"; s.shapePos = "canvas"; s.shapeRound = 0.35;
    s.shapeSides = 8; s.shapeW = 800; s.shapeH = 200.5;
    s.revealMode = "line"; s.bold = false; s.italic = true; s.align = "left";
    s.textColor = "#ffeecc"; s.canvasSize = "1280x720";
    s.textGradOn = true; s.textGradFrom = "#ffd700"; s.textGradTo = "#ff8c00";
    s.textGradAngle = 315; s.textTransform = 1;
    s.titleSlideOn = false; s.titleFontKey = "kaiti"; s.titlePt = 115;
    s.titleColor = "#cfe8ff"; s.titleBold = false; s.titleItalic = true;
    s.titleAlign = "right";
    s.labelColors = mustParse("{\"主歌\":\"#00ff00\",\"副歌\":\"#ff0000\"}");
    s.labelHotKeys = mustParse("{\"主歌\":\"A\",\"副歌\":\"C\"}");
    s.useTranslate = true; s.usePinyin = true;
    s.transLangs = {{"en", "英语 English"}, {"ja", "日语 日本語"}};
    s.pyStyle = "above"; s.pyTone = "symbol"; s.targetPlatform = "mac";
    s.nxSizeMode = "pt"; s.nxRatioA = 3; s.nxRatioB = 2; s.nxSizePt = 42;
    std::string text = s.serialize();
    auto back = Settings::parse(text);
    CHECK(back.has_value());
    CHECK(back && *back == s);
    CHECK_EQ(back ? back->serialize() : "", text);
    // 未知字段保留往返
    JsonValue withExtra = mustParse(
        "{\"perSlide\":4,\"futureField\":{\"x\":[1,2.50,null]},"
        "\"zoom\":1.5}");
    Settings s2 = Settings::fromJson(withExtra);
    CHECK(s2.perSlide == 4);
    JsonValue snap2 = s2.snapshot();
    CHECK(snap2.find("futureField") &&
          stringifyJson(*snap2.find("futureField"), -1) ==
              "{\"x\":[1,2.50,null]}");
    CHECK(snap2.find("zoom") && snap2.find("zoom")->numberValue == 1.5);
    Settings s3 = Settings::fromJson(snap2);
    CHECK(s3 == s2);
    // 类型不符的已知字段：typed 不动、原始值进 extra 并往返写回
    Settings s4 = Settings::fromJson(
        mustParse("{\"perSlide\":\"三\",\"bold\":1,\"shapeW\":\"宽\"}"));
    CHECK(s4.perSlide == 2 && s4.bold == true && !s4.shapeW.has_value());
    JsonValue snap4 = s4.snapshot();
    CHECK_EQ(snap4.find("perSlide")->stringValue, std::string("三"));
    CHECK(snap4.find("bold")->numberValue == 1);
    // 之后应用类型相符的值，extra 旧值被清掉
    CHECK(s4.applySnapshot(mustParse("{\"perSlide\":5}")) == 1);
    CHECK(s4.perSlide == 5);
    CHECK(s4.snapshot().find("perSlide")->numberValue == 5);
    // 非对象/坏 JSON
    CHECK(!Settings::parse("[1,2]").has_value());
    CHECK(!Settings::parse("{bad").has_value());
  }

  // ---- apply 部分字段：只覆盖存在的，缺失不动 ------------------------------
  {
    Settings s;
    s.perSlide = 9; s.fontPt = 99; s.align = "right"; s.shapeW = 500;
    int n = s.applySnapshot(mustParse(
        "{\"fontPt\":72,\"shapeW\":null,\"usePinyin\":true}"));
    CHECK(n == 3);
    CHECK(s.perSlide == 9);        // 缺失不动
    CHECK(s.fontPt == 72);
    CHECK_EQ(s.align, std::string("right"));
    CHECK(!s.shapeW.has_value());  // 显式 null 清空可空字段
    CHECK(s.usePinyin == true);
    CHECK(s.applySnapshot(mustParse("[1]")) == 0);  // 非对象无操作
    CHECK(s.applySnapshot(JsonValue()) == 0);
    // transLangs 项未知键保留
    Settings s2;
    s2.applySnapshot(mustParse(
        "{\"transLangs\":[{\"code\":\"ko\",\"name\":\"韩语\",\"flag\":\"kr\"}]}"));
    CHECK(s2.transLangs.size() == 1 && s2.transLangs[0].code == "ko");
    CHECK(stringifyJson(*s2.snapshot().find("transLangs"), -1) ==
          "[{\"code\":\"ko\",\"name\":\"韩语\",\"flag\":\"kr\"}]");
  }

  // ---- 预设：增删改名/同名覆盖/应用/往返 ----------------------------------
  {
    std::vector<SettingsPreset> list;
    Settings a; a.fontPt = 84; a.pyTone = "symbol";
    std::string id1 = savePresetAs(list, " 主日 ", a, "", 1735689600000.0,
                                   seqGen("p"));
    CHECK_EQ(id1, std::string("p1"));
    CHECK(list.size() == 1 && list[0].name == "主日");
    CHECK(list[0].savedAt == 1735689600000.0);
    CHECK(list[0].typedSettings().fontPt == 84);
    // 空名拒绝
    CHECK(savePresetAs(list, "  ", a).empty());
    CHECK(list.size() == 1);
    // 同名覆盖保留 id
    Settings b; b.fontPt = 60;
    CHECK_EQ(savePresetAs(list, "主日", b, "", 1735689700000.0, seqGen("x")),
             id1);
    CHECK(list.size() == 1 && list[0].typedSettings().fontPt == 60);
    // 选中保存 = 覆盖 + 改名（Electron 口径）
    Settings c; c.fontPt = 100; c.align = "left";
    CHECK_EQ(savePresetAs(list, "庆典", c, id1, 1735689800000.0), id1);
    CHECK(list.size() == 1 && list[0].name == "庆典");
    // 新建第二个 + 纯改名
    std::string id2 = savePresetAs(list, "团契", b, "", 1735689900000.0,
                                   seqGen("q"));
    CHECK(list.size() == 2);
    CHECK(renamePreset(list, id2, "青年团契"));
    CHECK(findPreset(list, id2)->name == "青年团契");
    CHECK(!renamePreset(list, id2, " "));
    CHECK(!renamePreset(list, "nope", "x"));
    // 应用预设：完整快照全覆盖
    Settings cur; cur.fontPt = 1; cur.align = "right";
    CHECK(applyPresetById(cur, list, id1));
    CHECK(cur.fontPt == 100 && cur.align == "left");
    CHECK(!applyPresetById(cur, list, "nope"));
    // 部分字段预设（旧版/手工）：只覆盖存在的
    SettingsPreset partial;
    partial.id = "old"; partial.name = "旧预设";
    partial.settings = mustParse("{\"fontPt\":66,\"unknownKey\":true}");
    Settings cur2; cur2.perSlide = 7;
    CHECK(applyPreset(cur2, partial) == 1);
    CHECK(cur2.fontPt == 66 && cur2.perSlide == 7);
    CHECK(cur2.snapshot().find("unknownKey") != nullptr);
    // 往返（含未知键）
    list[0].extra.set("note", JsonValue("保留"));
    std::string text = serializePresets(list);
    auto back = parsePresets(text);
    CHECK(back == list);
    CHECK_EQ(serializePresets(back), text);
    // 容错：坏 JSON/非数组/非对象项
    CHECK(parsePresets("{bad").empty());
    CHECK(parsePresets("{}").empty());
    auto tolerant = parsePresets(
        "[{\"id\":\"p9\",\"name\":\"x\"},42,null,"
        "{\"id\":\"p10\",\"name\":\"y\",\"settings\":{\"fontPt\":50},"
        "\"savedAt\":123}]");
    CHECK(tolerant.size() == 2);
    CHECK(tolerant[0].settings.isObject() && tolerant[0].savedAt == 0);
    CHECK(tolerant[1].typedSettings().fontPt == 50);
    // 删除
    CHECK(removePreset(list, id2));
    CHECK(list.size() == 1);
    CHECK(!removePreset(list, id2));
    // 默认 id 形态 "p"+时间+随机
    std::vector<SettingsPreset> auto1;
    std::string autoId = savePresetAs(auto1, "自动", a, "", 1735689600000.0);
    CHECK(autoId.rfind("p1735689600000", 0) == 0);
  }

  // ---- KV：内存后端 + helper 默认值 -----------------------------------------
  {
    MemoryKeyValueStore kv;
    CHECK_EQ(uiLang(kv), std::string("zh-CN"));
    CHECK(setUiLang(kv, "ja"));
    CHECK_EQ(uiLang(kv), std::string("ja"));
    CHECK(!setUiLang(kv, "fr"));  // 非五语拒绝
    kv.set(keys::kUiLang, "xx");  // 外部写坏值 -> 回退
    CHECK_EQ(uiLang(kv), std::string("zh-CN"));
    CHECK(titleSlideOn(kv) == true);
    CHECK(setTitleSlideOn(kv, false) && !titleSlideOn(kv));
    CHECK(aiFirst(kv) == true);
    kv.set(keys::kAiFirst, "yes");  // 非 "0" 为开（Electron 口径）
    CHECK(aiFirst(kv) == true);
    CHECK(setAiFirst(kv, false) && !aiFirst(kv));
    CHECK(reusePrevSettings(kv) == false);
    CHECK(setReusePrevSettings(kv, true) && reusePrevSettings(kv));
    CHECK_EQ(newSongPresetId(kv), std::string(""));
    CHECK(setNewSongPresetId(kv, "p1"));
    CHECK_EQ(exportFolderPath(kv), std::string(""));
    CHECK(setExportFolderPath(kv, "/tmp/导出"));
    CHECK_EQ(exportFolderPath(kv), std::string("/tmp/导出"));
    // Qt 新增项
    CHECK_EQ(libraryPath(kv), std::string(""));
    CHECK(setLibraryPath(kv, "/data/歌库.json"));
    CHECK_EQ(libraryPath(kv), std::string("/data/歌库.json"));
    CHECK(setUiThemeId(kv, "ice-blue"));
    CHECK_EQ(uiThemeId(kv), std::string("ice-blue"));
    CHECK(!uiFontSize(kv).has_value());
    CHECK(setUiFontSize(kv, 14.5));
    CHECK(uiFontSize(kv) && *uiFontSize(kv) == 14.5);
    CHECK(setUiFontSize(kv, 0));  // <=0 清除
    CHECK(!uiFontSize(kv).has_value());
    CHECK(pyToneOn(kv) == false);
    CHECK(setPyToneOn(kv, true) && pyToneOn(kv));
    Settings s;
    applyPyToneOn(s, true);
    CHECK_EQ(s.pyTone, std::string("symbol"));
    CHECK(pyToneOnOf(s));
    applyPyToneOn(s, false);
    CHECK_EQ(s.pyTone, std::string("none"));
    CHECK(!pyToneOnOf(s));
    CHECK(titleFollowSong(kv) == true);  // 默认跟随整首
    CHECK(setTitleFollowSong(kv, false) && !titleFollowSong(kv));
    // 密钥键拒绝存值
    CHECK(isSecretKey("ssGhPat") && isSecretKey("lyricCloudToken") &&
          isSecretKey("lyricCloudToken.openai") && isSecretKey("lyricMxKey") &&
          isSecretKey("lyricAuth"));
    CHECK(!isSecretKey("tqUiLang") && !isSecretKey("ssGhOwner"));
    CHECK_EQ(cloudTokenKey("openai"), std::string("lyricCloudToken.openai"));
    CHECK_EQ(cloudTokenKey(""), std::string("lyricCloudToken"));
    CHECK(!kv.set(keys::kGhPat, "secret"));
    CHECK(!kv.has(keys::kGhPat));
    // 预设/模板经 KV 往返 + 删预设清指向
    std::vector<SettingsPreset> presets;
    Settings ps; ps.fontPt = 88;
    std::string pid = savePresetAs(presets, "KV预设", ps, "", 1000, seqGen("p"));
    CHECK(storePresets(kv, presets));
    CHECK(loadPresets(kv) == presets);
    CHECK(setNewSongPresetId(kv, pid));
    CHECK(removePresetFromStore(kv, pid));
    CHECK(loadPresets(kv).empty());
    CHECK_EQ(newSongPresetId(kv), std::string(""));
    CHECK(!removePresetFromStore(kv, pid));
  }

  // ---- KV：文件后端往返/原子写/损坏保护 ------------------------------------
  {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / "tq-settings-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string path = (dir / "sub" / "settings.json").string();
    {
      FileKeyValueStore kv(path);  // 文件不存在 -> 空库，父目录自动建
      CHECK(kv.ok());
      CHECK(kv.keys().empty());
      CHECK(setUiLang(kv, "ko"));
      CHECK(setLibraryPath(kv, "/data/lib.json"));
      CHECK(kv.setMany({{"tqAiFirst", "0"}, {"tqExportFolderPath", "/x"}}));
      CHECK(!kv.setMany({{"ssGhPat", "s"}, {"tqUiLang", "en"}}));
      CHECK_EQ(uiLang(kv), std::string("ko"));  // 整批拒绝，无半写
      CHECK(!kv.set(keys::kCloudToken, "s"));
      CHECK(!fs::exists(path + ".tmp"));  // 临时文件已 rename 走
    }
    {
      FileKeyValueStore kv(path);  // 重开往返
      CHECK(kv.ok());
      CHECK_EQ(uiLang(kv), std::string("ko"));
      CHECK_EQ(libraryPath(kv), std::string("/data/lib.json"));
      CHECK(!aiFirst(kv));
      CHECK_EQ(exportFolderPath(kv), std::string("/x"));
      CHECK(kv.remove(keys::kExportFolderPath));
      CHECK_EQ(exportFolderPath(kv), std::string(""));
      CHECK(kv.remove(keys::kExportFolderPath));  // 不存在也成功
    }
    // 文件内容是 JSON object、值全字符串
    {
      std::ifstream in(path);
      std::string text((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
      JsonValue v = mustParse(text);
      CHECK(v.isObject());
      for (const auto& kv2 : v.objectValue) CHECK(kv2.second.isString());
      CHECK(v.find("ssGhPat") == nullptr);
    }
    // 混入密钥键的文件：加载丢弃且不回写
    {
      std::ofstream out(path, std::ios::trunc);
      out << "{\"tqUiLang\":\"en\",\"ssGhPat\":\"leak\","
             "\"lyricCloudToken.openai\":\"leak2\",\"num\":42}";
      out.close();
      FileKeyValueStore kv(path);
      CHECK(kv.ok());
      CHECK_EQ(uiLang(kv), std::string("en"));
      CHECK(!kv.has("ssGhPat") && !kv.has("lyricCloudToken.openai"));
      CHECK_EQ(kv.get("num").value_or(""), std::string("42"));
      CHECK(setUiLang(kv, "ja"));  // 触发回写
      std::ifstream in(path);
      std::string text((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
      CHECK(text.find("leak") == std::string::npos);
    }
    // 损坏文件：loadError 非空、拒绝写入、不覆盖原文件
    {
      std::ofstream out(path, std::ios::trunc);
      out << "{损坏";
      out.close();
      FileKeyValueStore kv(path);
      CHECK(!kv.ok());
      CHECK(!kv.loadError().empty());
      CHECK(!kv.set(keys::kUiLang, "en"));
      std::ifstream in(path);
      std::string text((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
      CHECK_EQ(text, std::string("{损坏"));
    }
    fs::remove_all(dir);
  }

  // ---- 样式模板：往返/增删/同名覆盖/应用 -----------------------------------
  {
    StyleTemplateStyle st;
    st.font = "Microsoft YaHei"; st.size = 84; st.color = "#ffd700";
    st.bold = true; st.italic = false; st.align = "left"; st.lh = 1.2;
    st.strokeW = 12.6; st.strokeColor = "#006400";
    st.shadow = mustParse(
        "{\"angle\":130,\"offset\":10,\"radius\":5,\"opacity\":0.75,"
        "\"color\":\"#9d44b8\"}");
    std::vector<StyleTemplate> list;
    std::string id1 = saveStyleTemplateAs(list, "金色大字", st, 1735689600000.0,
                                          seqGen("tpl"));
    CHECK_EQ(id1, std::string("tpl1"));
    CHECK(saveStyleTemplateAs(list, " ", st).empty());
    // 部分字段模板（其余 null）
    StyleTemplateStyle partial;
    partial.color = "#cfe8ff";
    std::string id2 = saveStyleTemplateAs(list, "只改颜色", partial,
                                          1735689700000.0, seqGen("u"));
    CHECK(list.size() == 2);
    // 同名覆盖保留 id
    StyleTemplateStyle st2 = st; st2.size = 100;
    CHECK_EQ(saveStyleTemplateAs(list, "金色大字", st2, 0, seqGen("z")), id1);
    CHECK(list.size() == 2 && findStyleTemplate(list, id1)->style.size == 100);
    // 往返：十字段全写、null 保真
    std::string text = serializeStyleTemplates(list);
    auto back = parseStyleTemplates(text);
    CHECK(back == list);
    CHECK_EQ(serializeStyleTemplates(back), text);
    CHECK(text.find("\"font\":null") != std::string::npos);
    // Electron 形状样本读入（含 shadow 字符串形态、未知键）
    auto sample = parseStyleTemplates(
        "[{\"id\":\"tpl1_1\",\"name\":\"样本\",\"style\":{\"font\":\"yahei\","
        "\"size\":60,\"color\":\"#ffffff\",\"bold\":true,\"italic\":null,"
        "\"align\":\"center\",\"lh\":null,\"strokeW\":null,"
        "\"strokeColor\":null,\"shadow\":\"2px 2px 4px #000\"},"
        "\"extraKey\":1}]");
    CHECK(sample.size() == 1);
    CHECK(sample[0].style.font && *sample[0].style.font == "yahei");
    CHECK(!sample[0].style.italic.has_value());
    CHECK(sample[0].style.shadow &&
          sample[0].style.shadow->stringValue == "2px 2px 4px #000");
    CHECK(sample[0].extra.find("extraKey") != nullptr);
    CHECK(parseStyleTemplates("{bad").empty());
    // 应用到 ThemeStyle：非 null 才写
    ThemeStyle theme;
    theme.fontName = "Old"; theme.fontFamily = "Old"; theme.size = 70;
    theme.colorHex = "#ffffff"; theme.bold = false; theme.italic = true;
    theme.align = TextAlign::Center; theme.lineHeight = 1;
    theme.strokeWidth = 0; theme.strokeColorHex = "#ffffff";
    theme.hasShadow = false;
    applyStyleTemplate(theme, *findStyleTemplate(list, id1));
    CHECK_EQ(theme.fontFamily, std::string("Microsoft YaHei"));
    CHECK(theme.size == 100);
    CHECK_EQ(theme.colorHex, std::string("#ffd700"));
    CHECK(theme.bold == true && theme.italic == false);
    CHECK(theme.align == TextAlign::Left);
    CHECK(theme.lineHeight == 1.2);
    CHECK(std::fabs(theme.strokeWidth - 12.6) < 1e-9);
    CHECK_EQ(theme.strokeColorHex, std::string("#006400"));
    CHECK(theme.hasShadow && theme.shadow.angle == 130 &&
          theme.shadow.colorHex == "#9d44b8");
    // 部分模板只改颜色，其余不动；shadow 字符串跳过不崩
    applyStyleTemplate(theme, *findStyleTemplate(list, id2));
    CHECK_EQ(theme.colorHex, std::string("#cfe8ff"));
    CHECK(theme.size == 100 && theme.bold == true);
    applyStyleTemplate(theme, sample[0]);
    CHECK_EQ(theme.fontFamily, std::string("yahei"));
    // 捕获往返
    StyleTemplateStyle captured = captureStyleTemplate(theme);
    ThemeStyle theme2;
    applyStyleTemplate(theme2, captured);
    CHECK_EQ(theme2.fontFamily, theme.fontFamily);
    CHECK(theme2.size == theme.size && theme2.colorHex == theme.colorHex);
    CHECK(theme2.hasShadow == theme.hasShadow);
    // 改名/删除 + KV 往返
    CHECK(renameStyleTemplate(list, id2, "浅蓝"));
    CHECK(!renameStyleTemplate(list, id2, ""));
    MemoryKeyValueStore kv;
    CHECK(storeStyleTemplates(kv, list));
    CHECK(loadStyleTemplates(kv) == list);
    CHECK(removeStyleTemplate(list, id2));
    CHECK(list.size() == 1);
    CHECK(!removeStyleTemplate(list, id2));
    // 默认 id 形态 tpl+时间_序号
    std::vector<StyleTemplate> auto1;
    std::string autoId = saveStyleTemplateAs(auto1, "自动", st, 1735689600000.0);
    CHECK_EQ(autoId, std::string("tpl1735689600000_1"));
  }


  // ---- 数据格式 version 迁移（tqQtVersion，ARCHITECTURE §4）--------------
  {
    // 旧无 version（Electron/旧 Qt）视为 v1 读入
    Settings old;
    CHECK(old.applySnapshot(mustParse("{\"fontPt\":66}")) == 1);
    CHECK(old.fontPt == 66);
    CHECK(old.snapshot().find(kQtVersionKey)->numberValue == 1);
    // 当前版 v1 读入；tqQtVersion 不进 extra、不算应用字段
    Settings cur;
    CHECK(cur.applySnapshot(
              mustParse("{\"tqQtVersion\":1,\"fontPt\":70}")) == 1);
    CHECK(cur.fontPt == 70);
    CHECK(cur.extra.find(kQtVersionKey) == nullptr);
    // 未来版拒绝：apply 返回 -1 不改动，parse 返回 nullopt+error
    Settings fut; fut.fontPt = 55;
    CHECK(fut.applySnapshot(
              mustParse("{\"tqQtVersion\":2,\"fontPt\":99}")) == -1);
    CHECK(fut.fontPt == 55);
    std::string err;
    CHECK(!Settings::parse("{\"tqQtVersion\":99,\"fontPt\":99}", &err)
               .has_value());
    CHECK(err.find("新") != std::string::npos);
    // 无效 version（非 number/<1）同样拒绝
    CHECK(fut.applySnapshot(mustParse("{\"tqQtVersion\":\"1\"}")) == -1);
    CHECK(fut.applySnapshot(mustParse("{\"tqQtVersion\":0}")) == -1);
    // extra 里混入的 tqQtVersion 不覆盖 snapshot 恒写的当前版
    Settings ex;
    ex.extra.set(kQtVersionKey, JsonValue(99));
    CHECK(ex.snapshot().find(kQtVersionKey)->numberValue == 1);
    // 预设：旧无 version 读入为 v1、写出带 tqQtVersion；未来版条目跳过
    auto presets = parsePresets(
        "[{\"id\":\"p1\",\"name\":\"旧\",\"settings\":{\"fontPt\":50},"
        "\"savedAt\":1},"
        "{\"id\":\"p2\",\"name\":\"未来\",\"settings\":{},\"savedAt\":2,"
        "\"tqQtVersion\":2},"
        "{\"id\":\"p3\",\"name\":\"现\",\"settings\":{},\"savedAt\":3,"
        "\"tqQtVersion\":1}]");
    CHECK(presets.size() == 2);
    CHECK(presets[0].version == 1 && presets[0].typedSettings().fontPt == 50);
    CHECK(presets[1].id == "p3" && presets[1].version == 1);
    JsonValue pj = presetsToJson(presets);
    CHECK(pj.arrayValue[0].find(kQtVersionKey)->numberValue == 1);
    CHECK(parsePresets(serializePresets(presets)) == presets);
    // 预设内层 settings 未来版：applyPreset 拒绝不改动
    SettingsPreset innerFut;
    innerFut.settings = mustParse("{\"tqQtVersion\":2,\"fontPt\":99}");
    Settings target; target.fontPt = 55;
    CHECK(applyPreset(target, innerFut) == -1 && target.fontPt == 55);
    // 样式模板：旧无 version 读入为 v1、写出带 tqQtVersion；未来版跳过
    auto tpls = parseStyleTemplates(
        "[{\"id\":\"t1\",\"name\":\"旧\",\"style\":{\"size\":80}},"
        "{\"id\":\"t2\",\"name\":\"未来\",\"style\":{},\"tqQtVersion\":2}]");
    CHECK(tpls.size() == 1 && tpls[0].version == 1);
    JsonValue tj = styleTemplatesToJson(tpls);
    CHECK(tj.arrayValue[0].find(kQtVersionKey)->numberValue == 1);
    CHECK(parseStyleTemplates(serializeStyleTemplates(tpls)) == tpls);
  }

  std::printf("%s: %d checks, %d failures\n",
              failures ? "FAILED" : "PASSED", checks, failures);
  return failures ? 1 : 0;
}
