#include "lyriccore/settings.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <system_error>
namespace lyriccore {
namespace {

std::string trimStr(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\n' || s[b] == '\r'))
    ++b;
  while (e > b &&
         (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\n' ||
          s[e - 1] == '\r'))
    --e;
  return s.substr(b, e - b);
}

// tqQtVersion 判定：无键 -> v1（兼容）；有限 number 且 1<=v<=当前 -> 该版；
// 其余（非 number/<1/>当前未来版）-> -1 拒绝。仿歌库 version 口径。
int qtVersionOf(const JsonValue& obj) {
  const JsonValue* v = obj.find(kQtVersionKey);
  if (!v) return 1;
  if (!v->isNumber() || !std::isfinite(v->numberValue) ||
      v->numberValue < 1 || v->numberValue > kQtDataVersion)
    return -1;
  return static_cast<int>(v->numberValue);
}

double nowMsDefault() {
  return static_cast<double>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

unsigned randomBelow(unsigned n) {
  static thread_local std::mt19937 rng(
      static_cast<unsigned>(std::random_device{}() ^
                            std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
  return std::uniform_int_distribution<unsigned>(0, n - 1)(rng);
}

// id 生成：gen 注入优先（空串回退默认）；与已有 id 冲突加后缀保唯一。
template <typename List>
std::string makeUniqueId(const List& list, const IdGen& gen,
                         const std::string& fallback) {
  std::string id = gen ? gen() : "";
  if (id.empty()) id = fallback;
  auto exists = [&](const std::string& v) {
    for (const auto& item : list)
      if (item.id == v) return true;
    return false;
  };
  if (!exists(id)) return id;
  for (int i = 2;; ++i) {
    std::string cand = id + "-" + std::to_string(i);
    if (!exists(cand)) return cand;
  }
}

std::string jsString(const JsonValue* v) {
  return (v && v->isString()) ? v->stringValue : std::string();
}

}  // namespace

// ---- Settings -------------------------------------------------------------
const std::vector<std::string>& settingsFieldNames() {
  static const std::vector<std::string> kFields = {
      "perSlide",     "pageBy",       "maxChars",     "mode",
      "labelAsTag",   "fontKey",      "fontScale",    "fontPt",
      "lineHeight",   "lineSpacingPct", "paraSpacing", "charSpacing",
      "marginL",      "marginT",      "marginR",      "marginB",
      "strokeOn",     "strokeWidth",  "strokeColor",  "shadowOn",
      "shadowAngle",  "shadowOffset", "shadowRadius", "shadowOpacity",
      "shadowColor",  "strokeStyle",  "shapeKind",    "shapeFill",
      "shapeFillAlpha", "shapeStrokeOn", "shapeStrokeW", "shapeStrokeColor",
      "shapePos",     "shapeRound",   "shapeSides",   "shapeW",
      "shapeH",       "revealMode",   "bold",         "italic",
      "align",        "textColor",    "canvasSize",   "textGradOn",
      "textGradFrom", "textGradTo",   "textGradAngle", "textTransform",
      "titleSlideOn", "titleFontKey", "titlePt",      "titleColor",
      "titleBold",    "titleItalic",  "titleAlign",   "labelColors",
      "labelHotKeys", "useTranslate", "usePinyin",    "transLangs",
      "pyStyle",      "pyTone",       "targetPlatform", "nxSizeMode",
      "nxRatioA",     "nxRatioB",     "nxSizePt"};
  return kFields;
}
bool isSettingsField(const std::string& key) {
  const auto& f = settingsFieldNames();
  return std::find(f.begin(), f.end(), key) != f.end();
}

bool operator==(const TransLang& a, const TransLang& b) {
  return a.code == b.code && a.name == b.name && a.extra == b.extra;
}
bool operator!=(const TransLang& a, const TransLang& b) { return !(a == b); }

JsonValue Settings::snapshot() const {
  JsonValue o = JsonValue::makeObject();
  o.set("perSlide", JsonValue(perSlide));
  o.set("pageBy", JsonValue(pageBy));
  o.set("maxChars", JsonValue(maxChars));
  o.set("mode", JsonValue(mode));
  o.set("labelAsTag", JsonValue(labelAsTag));
  o.set("fontKey", JsonValue(fontKey));
  o.set("fontScale", JsonValue(fontScale));
  o.set("fontPt", JsonValue(fontPt));
  o.set("lineHeight", JsonValue(lineHeight));
  o.set("lineSpacingPct", JsonValue(lineSpacingPct));
  o.set("paraSpacing", JsonValue(paraSpacing));
  o.set("charSpacing", JsonValue(charSpacing));
  o.set("marginL", JsonValue(marginL));
  o.set("marginT", JsonValue(marginT));
  o.set("marginR", JsonValue(marginR));
  o.set("marginB", JsonValue(marginB));
  o.set("strokeOn", JsonValue(strokeOn));
  o.set("strokeWidth", JsonValue(strokeWidth));
  o.set("strokeColor", JsonValue(strokeColor));
  o.set("shadowOn", JsonValue(shadowOn));
  o.set("shadowAngle", JsonValue(shadowAngle));
  o.set("shadowOffset", JsonValue(shadowOffset));
  o.set("shadowRadius", JsonValue(shadowRadius));
  o.set("shadowOpacity", JsonValue(shadowOpacity));
  o.set("shadowColor", JsonValue(shadowColor));
  o.set("strokeStyle", JsonValue(strokeStyle));
  o.set("shapeKind", JsonValue(shapeKind));
  o.set("shapeFill", JsonValue(shapeFill));
  o.set("shapeFillAlpha", JsonValue(shapeFillAlpha));
  o.set("shapeStrokeOn", JsonValue(shapeStrokeOn));
  o.set("shapeStrokeW", JsonValue(shapeStrokeW));
  o.set("shapeStrokeColor", JsonValue(shapeStrokeColor));
  o.set("shapePos", JsonValue(shapePos));
  o.set("shapeRound", JsonValue(shapeRound));
  o.set("shapeSides", JsonValue(shapeSides));
  o.set("shapeW", shapeW ? JsonValue(*shapeW) : JsonValue());
  o.set("shapeH", shapeH ? JsonValue(*shapeH) : JsonValue());
  o.set("revealMode", JsonValue(revealMode));
  o.set("bold", JsonValue(bold));
  o.set("italic", JsonValue(italic));
  o.set("align", JsonValue(align));
  o.set("textColor", JsonValue(textColor));
  o.set("canvasSize", JsonValue(canvasSize));
  o.set("textGradOn", JsonValue(textGradOn));
  o.set("textGradFrom", JsonValue(textGradFrom));
  o.set("textGradTo", JsonValue(textGradTo));
  o.set("textGradAngle", JsonValue(textGradAngle));
  o.set("textTransform", JsonValue(textTransform));
  o.set("titleSlideOn", JsonValue(titleSlideOn));
  o.set("titleFontKey", JsonValue(titleFontKey));
  o.set("titlePt", JsonValue(titlePt));
  o.set("titleColor", JsonValue(titleColor));
  o.set("titleBold", JsonValue(titleBold));
  o.set("titleItalic", JsonValue(titleItalic));
  o.set("titleAlign", JsonValue(titleAlign));
  o.set("labelColors", labelColors);
  o.set("labelHotKeys", labelHotKeys);
  o.set("useTranslate", JsonValue(useTranslate));
  o.set("usePinyin", JsonValue(usePinyin));
  JsonValue langs = JsonValue::makeArray();
  for (const auto& l : transLangs) {
    JsonValue item = JsonValue::makeObject(
        {{"code", JsonValue(l.code)}, {"name", JsonValue(l.name)}});
    if (l.extra.isObject())
      for (const auto& kv : l.extra.objectValue) item.set(kv.first, kv.second);
    langs.arrayValue.push_back(std::move(item));
  }
  o.set("transLangs", std::move(langs));
  o.set("pyStyle", JsonValue(pyStyle));
  o.set("pyTone", JsonValue(pyTone));
  o.set("targetPlatform", JsonValue(targetPlatform));
  o.set("nxSizeMode", JsonValue(nxSizeMode));
  o.set("nxRatioA", JsonValue(nxRatioA));
  o.set("nxRatioB", JsonValue(nxRatioB));
  o.set("nxSizePt", nxSizePt ? JsonValue(*nxSizePt) : JsonValue());
  o.set(kQtVersionKey, JsonValue(kQtDataVersion));
  if (extra.isObject())
    for (const auto& kv : extra.objectValue)
      if (kv.first != kQtVersionKey) o.set(kv.first, kv.second);
  return o;
}

int Settings::applySnapshot(const JsonValue& snap) {
  if (!snap.isObject()) return 0;
  if (qtVersionOf(snap) < 0) return -1;  // 未来版/无效 version：拒绝不改动
  int applied = 0;
  auto num = [&](const char* key, double& dst) {
    const JsonValue* v = snap.find(key);
    if (!v) return;
    if (v->isNumber() && std::isfinite(v->numberValue)) {
      dst = v->numberValue;
      eraseExtra(key);
      ++applied;
    } else {
      extra.set(key, *v);  // 类型不符：原样保留，不动 typed 值
    }
  };
  auto optNum = [&](const char* key, std::optional<double>& dst) {
    const JsonValue* v = snap.find(key);
    if (!v) return;
    if (v->isNull()) {
      dst.reset();
      eraseExtra(key);
      ++applied;
    } else if (v->isNumber() && std::isfinite(v->numberValue)) {
      dst = v->numberValue;
      eraseExtra(key);
      ++applied;
    } else {
      extra.set(key, *v);
    }
  };
  auto str = [&](const char* key, std::string& dst) {
    const JsonValue* v = snap.find(key);
    if (!v) return;
    if (v->isString()) {
      dst = v->stringValue;
      eraseExtra(key);
      ++applied;
    } else {
      extra.set(key, *v);
    }
  };
  auto boolean = [&](const char* key, bool& dst) {
    const JsonValue* v = snap.find(key);
    if (!v) return;
    if (v->isBool()) {
      dst = v->boolValue;
      eraseExtra(key);
      ++applied;
    } else {
      extra.set(key, *v);
    }
  };
  auto obj = [&](const char* key, JsonValue& dst) {
    const JsonValue* v = snap.find(key);
    if (!v) return;
    if (v->isObject()) {
      dst = *v;
      eraseExtra(key);
      ++applied;
    } else {
      extra.set(key, *v);
    }
  };
  num("perSlide", perSlide);
  str("pageBy", pageBy);
  num("maxChars", maxChars);
  str("mode", mode);
  boolean("labelAsTag", labelAsTag);
  str("fontKey", fontKey);
  num("fontScale", fontScale);
  num("fontPt", fontPt);
  num("lineHeight", lineHeight);
  num("lineSpacingPct", lineSpacingPct);
  num("paraSpacing", paraSpacing);
  num("charSpacing", charSpacing);
  num("marginL", marginL);
  num("marginT", marginT);
  num("marginR", marginR);
  num("marginB", marginB);
  boolean("strokeOn", strokeOn);
  num("strokeWidth", strokeWidth);
  str("strokeColor", strokeColor);
  boolean("shadowOn", shadowOn);
  num("shadowAngle", shadowAngle);
  num("shadowOffset", shadowOffset);
  num("shadowRadius", shadowRadius);
  num("shadowOpacity", shadowOpacity);
  str("shadowColor", shadowColor);
  num("strokeStyle", strokeStyle);
  str("shapeKind", shapeKind);
  str("shapeFill", shapeFill);
  num("shapeFillAlpha", shapeFillAlpha);
  boolean("shapeStrokeOn", shapeStrokeOn);
  num("shapeStrokeW", shapeStrokeW);
  str("shapeStrokeColor", shapeStrokeColor);
  str("shapePos", shapePos);
  num("shapeRound", shapeRound);
  num("shapeSides", shapeSides);
  optNum("shapeW", shapeW);
  optNum("shapeH", shapeH);
  str("revealMode", revealMode);
  boolean("bold", bold);
  boolean("italic", italic);
  str("align", align);
  str("textColor", textColor);
  str("canvasSize", canvasSize);
  boolean("textGradOn", textGradOn);
  str("textGradFrom", textGradFrom);
  str("textGradTo", textGradTo);
  num("textGradAngle", textGradAngle);
  num("textTransform", textTransform);
  boolean("titleSlideOn", titleSlideOn);
  str("titleFontKey", titleFontKey);
  num("titlePt", titlePt);
  str("titleColor", titleColor);
  boolean("titleBold", titleBold);
  boolean("titleItalic", titleItalic);
  str("titleAlign", titleAlign);
  obj("labelColors", labelColors);
  obj("labelHotKeys", labelHotKeys);
  boolean("useTranslate", useTranslate);
  boolean("usePinyin", usePinyin);
  if (const JsonValue* v = snap.find("transLangs")) {
    bool ok = v->isArray();
    std::vector<TransLang> langs;
    if (ok) {
      for (const auto& item : v->arrayValue) {
        if (!item.isObject()) { ok = false; break; }
        TransLang l;
        l.code = jsString(item.find("code"));
        l.name = jsString(item.find("name"));
        for (const auto& kv : item.objectValue)
          if (kv.first != "code" && kv.first != "name")
            l.extra.set(kv.first, kv.second);
        langs.push_back(std::move(l));
      }
    }
    if (ok) {
      transLangs = std::move(langs);
      eraseExtra("transLangs");
      ++applied;
    } else {
      extra.set("transLangs", *v);
    }
  }
  str("pyStyle", pyStyle);
  str("pyTone", pyTone);
  str("targetPlatform", targetPlatform);
  str("nxSizeMode", nxSizeMode);
  num("nxRatioA", nxRatioA);
  num("nxRatioB", nxRatioB);
  optNum("nxSizePt", nxSizePt);
  for (const auto& kv : snap.objectValue)
    if (!isSettingsField(kv.first) && kv.first != kQtVersionKey)
      extra.set(kv.first, kv.second);
  return applied;
}

Settings Settings::fromJson(const JsonValue& obj) {
  Settings s;
  s.applySnapshot(obj);
  return s;
}
std::optional<Settings> Settings::parse(const std::string& text,
                                        std::string* error) {
  auto v = parseJson(text, error);
  if (!v) return std::nullopt;
  if (!v->isObject()) {
    if (error) *error = "设置 JSON 顶层须为对象";
    return std::nullopt;
  }
  if (qtVersionOf(*v) < 0) {
    if (error) *error = "设置版本比本工具新，请升级工具后导入";
    return std::nullopt;
  }
  return fromJson(*v);
}
std::string Settings::serialize(int indent) const {
  return stringifyJson(snapshot(), indent);
}
bool Settings::eraseExtra(const std::string& key) {
  if (!extra.isObject()) return false;
  auto& o = extra.objectValue;
  for (auto it = o.begin(); it != o.end(); ++it)
    if (it->first == key) { o.erase(it); return true; }
  return false;
}
bool operator==(const Settings& a, const Settings& b) {
  return a.snapshot() == b.snapshot();
}
bool operator!=(const Settings& a, const Settings& b) { return !(a == b); }

// ---- 预设 -----------------------------------------------------------------
bool operator==(const SettingsPreset& a, const SettingsPreset& b) {
  return a.id == b.id && a.name == b.name && a.version == b.version &&
         a.settings == b.settings && a.savedAt == b.savedAt &&
         a.extra == b.extra;
}
bool operator!=(const SettingsPreset& a, const SettingsPreset& b) {
  return !(a == b);
}

std::vector<SettingsPreset> presetsFromJson(const JsonValue& arr) {
  std::vector<SettingsPreset> out;
  if (!arr.isArray()) return out;
  for (const auto& item : arr.arrayValue) {
    if (!item.isObject()) continue;
    if (qtVersionOf(item) < 0) continue;  // 未来版条目跳过，其余照常
    SettingsPreset p;
    p.version = qtVersionOf(item);
    p.id = jsString(item.find("id"));
    p.name = jsString(item.find("name"));
    if (const JsonValue* s = item.find("settings"); s && s->isObject())
      p.settings = *s;
    if (const JsonValue* t = item.find("savedAt");
        t && t->isNumber() && std::isfinite(t->numberValue))
      p.savedAt = t->numberValue;
    for (const auto& kv : item.objectValue)
      if (kv.first != "id" && kv.first != "name" && kv.first != "settings" &&
          kv.first != "savedAt" && kv.first != kQtVersionKey)
        p.extra.set(kv.first, kv.second);
    out.push_back(std::move(p));
  }
  return out;
}
std::vector<SettingsPreset> parsePresets(const std::string& text) {
  auto v = parseJson(text);
  return v ? presetsFromJson(*v) : std::vector<SettingsPreset>();
}
JsonValue presetsToJson(const std::vector<SettingsPreset>& list) {
  JsonValue arr = JsonValue::makeArray();
  for (const auto& p : list) {
    JsonValue o = JsonValue::makeObject({{"id", JsonValue(p.id)},
                                         {"name", JsonValue(p.name)},
                                         {"settings", p.settings},
                                         {"savedAt", JsonValue(p.savedAt)},
                                         {kQtVersionKey,
                                          JsonValue(kQtDataVersion)}});
    if (p.extra.isObject())
      for (const auto& kv : p.extra.objectValue)
        if (kv.first != kQtVersionKey) o.set(kv.first, kv.second);
    arr.arrayValue.push_back(std::move(o));
  }
  return arr;
}
std::string serializePresets(const std::vector<SettingsPreset>& list,
                             int indent) {
  return stringifyJson(presetsToJson(list), indent);
}
const SettingsPreset* findPreset(const std::vector<SettingsPreset>& list,
                                 const std::string& id) {
  if (id.empty()) return nullptr;
  for (const auto& p : list)
    if (p.id == id) return &p;
  return nullptr;
}
SettingsPreset* findPreset(std::vector<SettingsPreset>& list,
                           const std::string& id) {
  if (id.empty()) return nullptr;
  for (auto& p : list)
    if (p.id == id) return &p;
  return nullptr;
}
std::string savePresetAs(std::vector<SettingsPreset>& list,
                         const std::string& name, const Settings& settings,
                         const std::string& selectedId, double nowMs,
                         const IdGen& gen) {
  std::string nm = trimStr(name);
  if (nm.empty()) return "";
  double now = nowMs > 0 ? nowMs : nowMsDefault();
  if (SettingsPreset* target = findPreset(list, selectedId)) {
    target->name = nm;  // 同 Electron：选中保存即覆盖，改名一并生效
    target->settings = settings.snapshot();
    target->savedAt = now;
    target->version = kQtDataVersion;
    return target->id;
  }
  for (auto& p : list)
    if (p.name == nm) {  // 同名覆盖，保留原 id
      p.settings = settings.snapshot();
      p.savedAt = now;
      p.version = kQtDataVersion;
      return p.id;
    }
  SettingsPreset p;
  p.id = makeUniqueId(list, gen,
                      "p" + std::to_string(static_cast<long long>(now)) +
                          std::to_string(randomBelow(10000)));
  p.name = nm;
  p.settings = settings.snapshot();
  p.savedAt = now;
  list.push_back(p);
  return p.id;
}
bool renamePreset(std::vector<SettingsPreset>& list, const std::string& id,
                  const std::string& newName) {
  std::string nm = trimStr(newName);
  SettingsPreset* p = findPreset(list, id);
  if (!p || nm.empty()) return false;
  p->name = nm;
  return true;
}
bool removePreset(std::vector<SettingsPreset>& list, const std::string& id) {
  size_t before = list.size();
  list.erase(std::remove_if(list.begin(), list.end(),
                            [&](const SettingsPreset& p) { return p.id == id; }),
             list.end());
  return list.size() != before;
}
int applyPreset(Settings& target, const SettingsPreset& preset) {
  return target.applySnapshot(preset.settings);
}
bool applyPresetById(Settings& target,
                     const std::vector<SettingsPreset>& list,
                     const std::string& id) {
  const SettingsPreset* p = findPreset(list, id);
  if (!p) return false;
  applyPreset(target, *p);
  return true;
}

// ---- 样式模板 ---------------------------------------------------------------
bool operator==(const StyleTemplateStyle& a, const StyleTemplateStyle& b) {
  return a.font == b.font && a.size == b.size && a.color == b.color &&
         a.bold == b.bold && a.italic == b.italic && a.align == b.align &&
         a.lh == b.lh && a.strokeW == b.strokeW &&
         a.strokeColor == b.strokeColor && a.shadow == b.shadow &&
         a.extra == b.extra;
}
bool operator!=(const StyleTemplateStyle& a, const StyleTemplateStyle& b) {
  return !(a == b);
}
bool operator==(const StyleTemplate& a, const StyleTemplate& b) {
  return a.id == b.id && a.name == b.name && a.version == b.version &&
         a.style == b.style && a.extra == b.extra;
}
bool operator!=(const StyleTemplate& a, const StyleTemplate& b) {
  return !(a == b);
}

JsonValue StyleTemplateStyle::toJson() const {
  auto strOrNull = [](const std::optional<std::string>& v) {
    return v ? JsonValue(*v) : JsonValue();
  };
  auto numOrNull = [](const std::optional<double>& v) {
    return v ? JsonValue(*v) : JsonValue();
  };
  auto boolOrNull = [](const std::optional<bool>& v) {
    return v ? JsonValue(*v) : JsonValue();
  };
  JsonValue o = JsonValue::makeObject({
      {"font", strOrNull(font)},     {"size", numOrNull(size)},
      {"color", strOrNull(color)},   {"bold", boolOrNull(bold)},
      {"italic", boolOrNull(italic)}, {"align", strOrNull(align)},
      {"lh", numOrNull(lh)},         {"strokeW", numOrNull(strokeW)},
      {"strokeColor", strOrNull(strokeColor)},
      {"shadow", shadow ? *shadow : JsonValue()},
  });
  if (extra.isObject())
    for (const auto& kv : extra.objectValue) o.set(kv.first, kv.second);
  return o;
}
StyleTemplateStyle StyleTemplateStyle::fromJson(const JsonValue& obj) {
  StyleTemplateStyle s;
  if (!obj.isObject()) return s;
  auto str = [&](const char* key, std::optional<std::string>& dst) {
    const JsonValue* v = obj.find(key);
    if (!v || v->isNull()) return;
    if (v->isString()) dst = v->stringValue;
    else s.extra.set(key, *v);
  };
  auto num = [&](const char* key, std::optional<double>& dst) {
    const JsonValue* v = obj.find(key);
    if (!v || v->isNull()) return;
    if (v->isNumber() && std::isfinite(v->numberValue)) dst = v->numberValue;
    else s.extra.set(key, *v);
  };
  auto boolean = [&](const char* key, std::optional<bool>& dst) {
    const JsonValue* v = obj.find(key);
    if (!v || v->isNull()) return;
    if (v->isBool()) dst = v->boolValue;
    else s.extra.set(key, *v);
  };
  str("font", s.font);
  num("size", s.size);
  str("color", s.color);
  boolean("bold", s.bold);
  boolean("italic", s.italic);
  str("align", s.align);
  num("lh", s.lh);
  num("strokeW", s.strokeW);
  str("strokeColor", s.strokeColor);
  if (const JsonValue* v = obj.find("shadow"); v && !v->isNull())
    s.shadow = *v;
  static const char* kKnown[] = {"font", "size", "color", "bold", "italic",
                                 "align", "lh", "strokeW", "strokeColor",
                                 "shadow"};
  for (const auto& kv : obj.objectValue) {
    bool known = false;
    for (const char* k : kKnown) known = known || kv.first == k;
    if (!known) s.extra.set(kv.first, kv.second);
  }
  return s;
}

std::vector<StyleTemplate> styleTemplatesFromJson(const JsonValue& arr) {
  std::vector<StyleTemplate> out;
  if (!arr.isArray()) return out;
  for (const auto& item : arr.arrayValue) {
    if (!item.isObject()) continue;
    if (qtVersionOf(item) < 0) continue;  // 未来版条目跳过，其余照常
    StyleTemplate t;
    t.version = qtVersionOf(item);
    t.id = jsString(item.find("id"));
    t.name = jsString(item.find("name"));
    if (const JsonValue* s = item.find("style"); s && s->isObject())
      t.style = StyleTemplateStyle::fromJson(*s);
    for (const auto& kv : item.objectValue)
      if (kv.first != "id" && kv.first != "name" && kv.first != "style" &&
          kv.first != kQtVersionKey)
        t.extra.set(kv.first, kv.second);
    out.push_back(std::move(t));
  }
  return out;
}
std::vector<StyleTemplate> parseStyleTemplates(const std::string& text) {
  auto v = parseJson(text);
  return v ? styleTemplatesFromJson(*v) : std::vector<StyleTemplate>();
}
JsonValue styleTemplatesToJson(const std::vector<StyleTemplate>& list) {
  JsonValue arr = JsonValue::makeArray();
  for (const auto& t : list) {
    JsonValue o = JsonValue::makeObject(
        {{"id", JsonValue(t.id)},
         {"name", JsonValue(t.name)},
         {"style", t.style.toJson()},
         {kQtVersionKey, JsonValue(kQtDataVersion)}});
    if (t.extra.isObject())
      for (const auto& kv : t.extra.objectValue)
        if (kv.first != kQtVersionKey) o.set(kv.first, kv.second);
    arr.arrayValue.push_back(std::move(o));
  }
  return arr;
}
std::string serializeStyleTemplates(const std::vector<StyleTemplate>& list,
                                    int indent) {
  return stringifyJson(styleTemplatesToJson(list), indent);
}
const StyleTemplate* findStyleTemplate(const std::vector<StyleTemplate>& list,
                                       const std::string& id) {
  if (id.empty()) return nullptr;
  for (const auto& t : list)
    if (t.id == id) return &t;
  return nullptr;
}
std::string saveStyleTemplateAs(std::vector<StyleTemplate>& list,
                                const std::string& name,
                                const StyleTemplateStyle& style, double nowMs,
                                const IdGen& gen) {
  std::string nm = trimStr(name);
  if (nm.empty()) return "";
  for (auto& t : list)
    if (t.name == nm) {  // 同名覆盖 style，保留原 id（saveTemplate 口径）
      t.style = style;
      t.version = kQtDataVersion;
      return t.id;
    }
  double now = nowMs > 0 ? nowMs : nowMsDefault();
  StyleTemplate t;
  t.id = makeUniqueId(list, gen,
                      "tpl" + std::to_string(static_cast<long long>(now)) +
                          "_" + std::to_string(list.size() + 1));
  t.name = nm;
  t.style = style;
  list.push_back(t);
  return t.id;
}
bool renameStyleTemplate(std::vector<StyleTemplate>& list,
                         const std::string& id, const std::string& newName) {
  std::string nm = trimStr(newName);
  if (nm.empty() || id.empty()) return false;
  for (auto& t : list)
    if (t.id == id) { t.name = nm; return true; }
  return false;
}
bool removeStyleTemplate(std::vector<StyleTemplate>& list,
                         const std::string& id) {
  size_t before = list.size();
  list.erase(std::remove_if(list.begin(), list.end(),
                            [&](const StyleTemplate& t) { return t.id == id; }),
             list.end());
  return list.size() != before;
}
void applyStyleTemplate(ThemeStyle& target, const StyleTemplateStyle& style) {
  if (style.font) {
    target.fontName = *style.font;
    target.fontFamily = *style.font;
    target.psName = *style.font;
  }
  if (style.size) target.size = *style.size;
  if (style.color) target.colorHex = *style.color;
  if (style.bold) target.bold = *style.bold;
  if (style.italic) target.italic = *style.italic;
  if (style.align) {
    if (*style.align == "left") target.align = TextAlign::Left;
    else if (*style.align == "right") target.align = TextAlign::Right;
    else if (*style.align == "center") target.align = TextAlign::Center;
  }
  if (style.lh) target.lineHeight = *style.lh;
  if (style.strokeW) target.strokeWidth = *style.strokeW;
  if (style.strokeColor) target.strokeColorHex = *style.strokeColor;
  if (style.shadow && style.shadow->isObject()) {
    const JsonValue& sh = *style.shadow;
    auto num = [&](const char* key, double& dst) {
      if (const JsonValue* v = sh.find(key);
          v && v->isNumber() && std::isfinite(v->numberValue))
        dst = v->numberValue;
    };
    num("angle", target.shadow.angle);
    num("offset", target.shadow.offset);
    num("radius", target.shadow.radius);
    num("opacity", target.shadow.opacity);
    if (const JsonValue* v = sh.find("color"); v && v->isString())
      target.shadow.colorHex = v->stringValue;
    target.hasShadow = true;
  }
}
void applyStyleTemplate(ThemeStyle& target, const StyleTemplate& tpl) {
  applyStyleTemplate(target, tpl.style);
}
StyleTemplateStyle captureStyleTemplate(const ThemeStyle& theme) {
  StyleTemplateStyle s;
  s.font = theme.fontFamily.empty() ? theme.fontName : theme.fontFamily;
  s.size = theme.size;
  s.color = theme.colorHex;
  s.bold = theme.bold;
  s.italic = theme.italic;
  s.align = theme.align == TextAlign::Left    ? "left"
            : theme.align == TextAlign::Right ? "right"
                                              : "center";
  s.lh = theme.lineHeight;
  s.strokeW = theme.strokeWidth;
  s.strokeColor = theme.strokeColorHex;
  if (theme.hasShadow) {
    s.shadow = JsonValue::makeObject({
        {"angle", JsonValue(theme.shadow.angle)},
        {"offset", JsonValue(theme.shadow.offset)},
        {"radius", JsonValue(theme.shadow.radius)},
        {"opacity", JsonValue(theme.shadow.opacity)},
        {"color", JsonValue(theme.shadow.colorHex)},
    });
  }
  return s;
}

// ---- KV 层 ------------------------------------------------------------------
bool isSecretKey(const std::string& key) {
  return key == keys::kGhPat || key == keys::kMusixmatchKey ||
         key == keys::kAuthHosts || key == keys::kCloudToken ||
         key.rfind(std::string(keys::kCloudToken) + ".", 0) == 0;
}
std::string cloudTokenKey(const std::string& provider) {
  return provider.empty() ? std::string(keys::kCloudToken)
                          : std::string(keys::kCloudToken) + "." + provider;
}

std::optional<std::string> MemoryKeyValueStore::get(
    const std::string& key) const {
  auto it = data_.find(key);
  return it == data_.end() ? std::nullopt
                           : std::optional<std::string>(it->second);
}
bool MemoryKeyValueStore::set(const std::string& key,
                              const std::string& value) {
  if (isSecretKey(key)) return false;
  data_[key] = value;
  return true;
}
bool MemoryKeyValueStore::remove(const std::string& key) {
  data_.erase(key);
  return true;
}
std::vector<std::string> MemoryKeyValueStore::keys() const {
  std::vector<std::string> out;
  for (const auto& kv : data_) out.push_back(kv.first);
  return out;
}

FileKeyValueStore::FileKeyValueStore(std::string path)
    : path_(std::move(path)) {
  reload();
}
bool FileKeyValueStore::reload() {
  data_.clear();
  loadError_.clear();
  std::ifstream in(path_, std::ios::binary);
  if (!in) {
    std::error_code ec;
    if (std::filesystem::exists(path_, ec))
      loadError_ = "设置文件无法打开: " + path_;
    return loadError_.empty();  // 不存在视为空库
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  std::string text = ss.str();
  if (trimStr(text).empty()) return true;  // 空文件视为空库
  std::string error;
  auto v = parseJson(text, &error);
  if (!v || !v->isObject()) {
    loadError_ = "设置文件损坏（" + (error.empty() ? "顶层非对象" : error) +
                 "），已拒绝写入以防覆盖: " + path_;
    return false;
  }
  for (const auto& kv : v->objectValue) {
    if (isSecretKey(kv.first)) continue;  // 密钥键不读入、不回写
    if (kv.second.isString()) data_[kv.first] = kv.second.stringValue;
    else data_[kv.first] = stringifyJson(kv.second, -1);  // 非字符串保真转文本
  }
  return true;
}
bool FileKeyValueStore::persist() const {
  if (!loadError_.empty()) return false;
  JsonValue o = JsonValue::makeObject();
  for (const auto& kv : data_) o.set(kv.first, JsonValue(kv.second));
  std::string text = stringifyJson(o, 2) + "\n";
  std::filesystem::path dst(path_);
  std::error_code ec;
  if (dst.has_parent_path())
    std::filesystem::create_directories(dst.parent_path(), ec);
  std::filesystem::path tmp = dst;
  tmp += ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << text;
    out.flush();
    if (!out) return false;
  }
  std::filesystem::rename(tmp, dst, ec);
  if (ec) {  // Windows 上 rename 不能覆盖已有文件：退化为先删后改名
    std::filesystem::remove(dst, ec);
    ec.clear();
    std::filesystem::rename(tmp, dst, ec);
    if (ec) return false;
  }
  return true;
}
std::optional<std::string> FileKeyValueStore::get(
    const std::string& key) const {
  auto it = data_.find(key);
  return it == data_.end() ? std::nullopt
                           : std::optional<std::string>(it->second);
}
bool FileKeyValueStore::set(const std::string& key,
                            const std::string& value) {
  if (isSecretKey(key) || !loadError_.empty()) return false;
  auto old = get(key);
  data_[key] = value;
  if (persist()) return true;
  if (old) data_[key] = *old;
  else data_.erase(key);
  return false;
}
bool FileKeyValueStore::setMany(
    const std::map<std::string, std::string>& entries) {
  if (!loadError_.empty()) return false;
  for (const auto& kv : entries)
    if (isSecretKey(kv.first)) return false;
  auto backup = data_;
  for (const auto& kv : entries) data_[kv.first] = kv.second;
  if (persist()) return true;
  data_ = std::move(backup);
  return false;
}
bool FileKeyValueStore::remove(const std::string& key) {
  if (!loadError_.empty()) return false;
  auto it = data_.find(key);
  if (it == data_.end()) return true;
  std::string old = it->second;
  data_.erase(it);
  if (persist()) return true;
  data_[key] = old;
  return false;
}
std::vector<std::string> FileKeyValueStore::keys() const {
  std::vector<std::string> out;
  for (const auto& kv : data_) out.push_back(kv.first);
  return out;
}

// ---- KV helper --------------------------------------------------------------
bool kvBool(const KeyValueStore& store, const std::string& key,
            bool defaultOn) {
  auto v = store.get(key);
  return v ? *v == "1" : defaultOn;
}
bool kvSetBool(KeyValueStore& store, const std::string& key, bool on) {
  return store.set(key, on ? "1" : "0");
}
std::optional<JsonValue> kvJson(const KeyValueStore& store,
                                const std::string& key) {
  auto v = store.get(key);
  if (!v) return std::nullopt;
  return parseJson(*v);
}
bool kvSetJson(KeyValueStore& store, const std::string& key,
               const JsonValue& value) {
  return store.set(key, stringifyJson(value, -1));
}

std::string uiLang(const KeyValueStore& store) {
  auto v = store.get(keys::kUiLang);
  if (v && (*v == "zh-CN" || *v == "zh-TW" || *v == "en" || *v == "ja" ||
            *v == "ko"))
    return *v;
  return "zh-CN";
}
bool setUiLang(KeyValueStore& store, const std::string& code) {
  if (code != "zh-CN" && code != "zh-TW" && code != "en" && code != "ja" &&
      code != "ko")
    return false;
  return store.set(keys::kUiLang, code);
}
bool titleSlideOn(const KeyValueStore& store) {
  return kvBool(store, keys::kTitleSlideOn, true);
}
bool setTitleSlideOn(KeyValueStore& store, bool on) {
  return kvSetBool(store, keys::kTitleSlideOn, on);
}
bool aiFirst(const KeyValueStore& store) {
  auto v = store.get(keys::kAiFirst);
  return !v || *v != "0";  // Electron：未存/非 "0" 为开
}
bool setAiFirst(KeyValueStore& store, bool on) {
  return kvSetBool(store, keys::kAiFirst, on);
}
bool reusePrevSettings(const KeyValueStore& store) {
  return kvBool(store, keys::kReusePrevSettings, false);
}
bool setReusePrevSettings(KeyValueStore& store, bool on) {
  return kvSetBool(store, keys::kReusePrevSettings, on);
}
std::string newSongPresetId(const KeyValueStore& store) {
  return store.get(keys::kNewSongPreset).value_or("");
}
bool setNewSongPresetId(KeyValueStore& store, const std::string& id) {
  return store.set(keys::kNewSongPreset, id);
}
std::string exportFolderPath(const KeyValueStore& store) {
  return store.get(keys::kExportFolderPath).value_or("");
}
bool setExportFolderPath(KeyValueStore& store, const std::string& path) {
  return store.set(keys::kExportFolderPath, path);
}
std::vector<SettingsPreset> loadPresets(const KeyValueStore& store) {
  auto v = store.get(keys::kSettingsPresets);
  return v ? parsePresets(*v) : std::vector<SettingsPreset>();
}
bool storePresets(KeyValueStore& store,
                  const std::vector<SettingsPreset>& list) {
  return store.set(keys::kSettingsPresets, serializePresets(list));
}
bool removePresetFromStore(KeyValueStore& store, const std::string& id) {
  auto list = loadPresets(store);
  if (!removePreset(list, id)) return false;
  if (!storePresets(store, list)) return false;
  if (newSongPresetId(store) == id) setNewSongPresetId(store, "");
  return true;
}
std::vector<StyleTemplate> loadStyleTemplates(const KeyValueStore& store) {
  auto v = store.get(keys::kStyleTemplates);
  return v ? parseStyleTemplates(*v) : std::vector<StyleTemplate>();
}
bool storeStyleTemplates(KeyValueStore& store,
                         const std::vector<StyleTemplate>& list) {
  return store.set(keys::kStyleTemplates, serializeStyleTemplates(list));
}
std::string libraryPath(const KeyValueStore& store) {
  return store.get(keys::kQtLibraryPath).value_or("");
}
bool setLibraryPath(KeyValueStore& store, const std::string& path) {
  return store.set(keys::kQtLibraryPath, path);
}
std::string uiThemeId(const KeyValueStore& store) {
  return store.get(keys::kQtUiTheme).value_or("");
}
bool setUiThemeId(KeyValueStore& store, const std::string& id) {
  return store.set(keys::kQtUiTheme, id);
}
std::optional<double> uiFontSize(const KeyValueStore& store) {
  auto v = store.get(keys::kQtUiFontSize);
  if (!v) return std::nullopt;
  char* end = nullptr;
  double d = std::strtod(v->c_str(), &end);
  if (end == v->c_str() || d <= 0 || !std::isfinite(d)) return std::nullopt;
  return d;
}
bool setUiFontSize(KeyValueStore& store, double pt) {
  if (pt <= 0 || !std::isfinite(pt)) return store.remove(keys::kQtUiFontSize);
  return store.set(keys::kQtUiFontSize,
                   stringifyJson(JsonValue(pt), -1));
}
bool pyToneOn(const KeyValueStore& store) {
  return kvBool(store, keys::kQtPyToneOn, false);
}
bool setPyToneOn(KeyValueStore& store, bool on) {
  return kvSetBool(store, keys::kQtPyToneOn, on);
}
void applyPyToneOn(Settings& settings, bool on) {
  settings.pyTone = on ? "symbol" : "none";
}
bool pyToneOnOf(const Settings& settings) {
  return settings.pyTone != "none";  // Electron 判定：非 none 即带调
}
bool titleFollowSong(const KeyValueStore& store) {
  return kvBool(store, keys::kQtTitleFollowSong, true);
}
bool setTitleFollowSong(KeyValueStore& store, bool on) {
  return kvSetBool(store, keys::kQtTitleFollowSong, on);
}
std::optional<CanvasSize> canvasSize(const KeyValueStore& store) {
  const auto w = store.get(keys::kQtCanvasW);
  const auto h = store.get(keys::kQtCanvasH);
  if (!w || !h) return std::nullopt;
  // 复用 "WxH" 解析做整数+范围校验，存值损坏即视为未设置（重走向导）。
  return parseCanvasSize(*w + "x" + *h);
}
bool needsCanvasSetup(const KeyValueStore& store) {
  return !canvasSize(store).has_value();
}
bool setCanvasSize(KeyValueStore& store, const CanvasSize& size) {
  if (!isValidCanvasSize(size)) return false;
  return store.set(keys::kQtCanvasW, std::to_string(size.width)) &&
         store.set(keys::kQtCanvasH, std::to_string(size.height));
}
void applyCanvasSize(Settings& settings, const CanvasSize& size) {
  settings.canvasSize = formatCanvasSize(size);
  settings.eraseExtra("canvasSize");  // 防 extra 旧原始值覆盖 snapshot
}
std::optional<CanvasSize> canvasSizeOf(const Settings& settings) {
  return parseCanvasSize(settings.canvasSize);
}
}  // namespace lyriccore
