#pragma once
#include "lyriccore/json.hpp"  // JsonValue / parseJson / stringifyJson / IdGen（不再拖入歌库/导出头）
#include "lyriccore/layout_const.hpp"  // CanvasSize/画布预设与校验
#include "lyriccore/theme.hpp"    // ThemeStyle（样式模板应用目标）
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace lyriccore {
// 设置持久化（ELECTRON_RULES.md §3 设置预设 67 字段 + §4 localStorage 键表）。
// 纯 C++17 零 Qt 依赖；JSON 复用 json.hpp 的 JsonValue（保序、数字保真）。
//
// 与 Electron 的口径对照：
// - snapshotSettings() 只写 SETTINGS_FIELDS 白名单 67 字段；
//   applySettingsSnapshot(snap) 只应用快照中存在的字段（hasOwnProperty）。
// - 预设 {id,name,settings,savedAt} 存 tqSettingsPresets；同名保存覆盖、
//   改名即覆盖保存时换 name（saveSettingsPreset 语义，见 savePresetAs）。
// - 样式模板 {id,name,style:{font,size,color,bold,italic,align,lh,strokeW,
//   strokeColor,shadow}} 存 tqStyleTemplates，style 各字段可为 null，
//   应用时只写非 null 字段；同名保存覆盖 style、保留原 id。
// 已知差异（Qt 侧有意为之，逐项标注在各 API 注释）：
// - 未知字段 / 类型不符的已知字段不丢弃，保存在 extra 里往返写回
//   （Electron 快照会直接把任意类型写进 state，Qt typed 结构做不到，
//   故原样保留在 extra，snapshot 时 extra 覆盖同名 typed 值）。
// - Qt 新增键一律 tqQt 前缀（歌库路径/界面主题/界面字号/带调开关/
//   歌名页跟随开关），Electron 无对应键，见 keys 命名空间注释。

// ---- 数据格式 version（ARCHITECTURE.md §4 待补项落地） ---------------------
// snapshot/预设/样式模板统一带 Qt 前缀键 tqQtVersion（不进 Electron
// 67 字段白名单，Electron 读到未知键忽略、Qt 读 Electron 旧数据无此键
// 视为 v1 向后兼容）。当前版 = 1；未来版 >1 拒绝（仿歌库 >2 拒绝口径）：
// applySnapshot 返回 -1 且不改动、Settings::parse 返回 nullopt+error、
// 预设/模板列表逐项跳过未来版条目（其余条目照常读入）。
inline constexpr const char* kQtVersionKey = "tqQtVersion";
inline constexpr int kQtDataVersion = 1;

// ---- §3 设置结构（67 字段，顺序与 SETTINGS_FIELDS 原文一致） --------------
struct TransLang {  // transLangs[] 项 {code,name}；extra 保未知键
  std::string code;
  std::string name;
  JsonValue extra = JsonValue::makeObject();
};
bool operator==(const TransLang& a, const TransLang& b);
bool operator!=(const TransLang& a, const TransLang& b);

struct Settings {
  // 数值字段统一 double（JS number 口径，往返不丢小数；app 层按需取整）。
  double perSlide = 2;
  std::string pageBy = "lines";
  double maxChars = 24;
  std::string mode = "section";
  bool labelAsTag = true;
  std::string fontKey = "yahei";
  double fontScale = 1;
  double fontPt = 60;
  double lineHeight = 1;
  double lineSpacingPct = 100;
  double paraSpacing = 0;
  double charSpacing = 0;
  double marginL = 0;
  double marginT = 0;
  double marginR = 0;
  double marginB = 0;
  bool strokeOn = false;
  double strokeWidth = 7;
  std::string strokeColor = "#000000";
  bool shadowOn = false;
  double shadowAngle = 315;
  double shadowOffset = 5;
  double shadowRadius = 5;
  double shadowOpacity = 0.75;
  std::string shadowColor = "#000000";
  double strokeStyle = 0;
  std::string shapeKind = "none";
  std::string shapeFill = "#000000";
  double shapeFillAlpha = 0.5;
  bool shapeStrokeOn = true;
  double shapeStrokeW = 3;
  std::string shapeStrokeColor = "#ffffff";
  std::string shapePos = "text";
  double shapeRound = 0.2;
  double shapeSides = 6;
  std::optional<double> shapeW;  // null = 未指定（随文本块）
  std::optional<double> shapeH;
  std::string revealMode = "none";
  bool bold = true;
  bool italic = false;
  std::string align = "center";
  std::string textColor = "#ffffff";
  std::string canvasSize = "1920x1080";
  bool textGradOn = false;
  std::string textGradFrom = "#00ff00";
  std::string textGradTo = "#ff0000";
  double textGradAngle = 298;
  double textTransform = 0;
  bool titleSlideOn = true;
  std::string titleFontKey = "yahei";
  double titlePt = 72;
  std::string titleColor = "#ffffff";
  bool titleBold = true;
  bool titleItalic = false;
  std::string titleAlign = "center";
  JsonValue labelColors = JsonValue::makeObject();   // object，原样保留内容
  JsonValue labelHotKeys = JsonValue::makeObject();  // object，原样保留内容
  bool useTranslate = false;
  bool usePinyin = false;
  std::vector<TransLang> transLangs = {{"en", "英语 English"}};
  std::string pyStyle = "below";
  std::string pyTone = "none";  // "none" 不带调 / "symbol" 带调（实读核实）
  std::string targetPlatform = "windows";
  std::string nxSizeMode = "ratio";
  double nxRatioA = 1;
  double nxRatioB = 1;
  std::optional<double> nxSizePt;  // null = 按比例（nxSizeMode=ratio）

  // 未知字段 + 类型不符的已知字段原始值（object）。snapshot() 时合并写回，
  // 同名键以 extra 原始值为准（保真优先）；改了对应 typed 字段后应
  // eraseExtra(key)，否则写回的仍是旧原始值。
  JsonValue extra = JsonValue::makeObject();

  static Settings defaults() { return Settings(); }  // defaultSettings()
  // snapshotSettings()：67 字段按白名单顺序 + tqQtVersion + extra 合并
  // （extra 在后，但 tqQtVersion 恒写当前版、不被 extra 覆盖）。
  JsonValue snapshot() const;
  // applySettingsSnapshot(snap)：只应用 snap 中存在的字段，缺失字段不动。
  // 类型相符才写 typed 字段；类型不符/未知字段进 extra 原样保留
  // （tqQtVersion 除外：消费为版本判定，不进 extra）。
  // snap 非 object 返回 0 且不改动；tqQtVersion 存在但非有限 number/<1
  // 或 >kQtDataVersion（比本工具新）返回 -1 且不改动。无 tqQtVersion
  // 视为 v1（Electron/旧 Qt 数据）。返回实际应用的已知字段数。
  int applySnapshot(const JsonValue& snap);
  // 从 JSON 对象构造：defaults() 后 applySnapshot（部分字段即部分覆盖）。
  static Settings fromJson(const JsonValue& obj);
  // 解析 JSON 文本（须为 object）；失败返回 nullopt 并写中文 error。
  static std::optional<Settings> parse(const std::string& text,
                                       std::string* error = nullptr);
  std::string serialize(int indent = 2) const;  // stringifyJson(snapshot())
  bool eraseExtra(const std::string& key);      // 删 extra 中一键，删到返回 true
};
bool operator==(const Settings& a, const Settings& b);
bool operator!=(const Settings& a, const Settings& b);
// SETTINGS_FIELDS 白名单（67 个，顺序与 Electron 原文一致）。
const std::vector<std::string>& settingsFieldNames();
bool isSettingsField(const std::string& key);

// ---- 设置预设（tqSettingsPresets 形状） ------------------------------------
// settings 存原始 JSON 对象（可为部分字段，应用时只覆盖存在的字段，
// 同 Electron）；typedSettings() 给 defaults+apply 后的完整视图。
struct SettingsPreset {
  std::string id;    // Electron 形态 "p"+Date.now()+随机数
  std::string name;
  int version = kQtDataVersion;  // tqQtVersion；旧数据无键读入为 1
  JsonValue settings = JsonValue::makeObject();
  double savedAt = 0;  // 毫秒时间戳
  JsonValue extra = JsonValue::makeObject();  // 未知键保真
  Settings typedSettings() const { return Settings::fromJson(settings); }
};
bool operator==(const SettingsPreset& a, const SettingsPreset& b);
bool operator!=(const SettingsPreset& a, const SettingsPreset& b);

// 数组 <-> JSON：parse 容错同 Electron loadSettingsPresets（解析失败/非数组
// -> 空表）；逐项非 object 跳过，id/name 转字符串（缺失为空串），
// settings 非 object 置 {}，savedAt 非 number 置 0，未知键进 extra。
std::vector<SettingsPreset> parsePresets(const std::string& text);
std::vector<SettingsPreset> presetsFromJson(const JsonValue& arr);
JsonValue presetsToJson(const std::vector<SettingsPreset>& list);
std::string serializePresets(const std::vector<SettingsPreset>& list,
                             int indent = -1);  // Electron 存紧凑 JSON

const SettingsPreset* findPreset(const std::vector<SettingsPreset>& list,
                                 const std::string& id);
SettingsPreset* findPreset(std::vector<SettingsPreset>& list,
                           const std::string& id);
// 保存预设（saveSettingsPreset 口径）：name trim 后为空返回 "" 不保存；
// selectedId 指向已有预设时覆盖它（name 不同即改名，id 不变）；
// 否则同名已有则覆盖同名者（id 不变）；再否则新建（id 由 gen 注入，
// 不注入按 "p"+nowMs+随机 0..9999 生成，冲突时加后缀保唯一）。
// 返回保存后的预设 id。nowMs<=0 时取当前时间。
std::string savePresetAs(std::vector<SettingsPreset>& list,
                         const std::string& name, const Settings& settings,
                         const std::string& selectedId = "",
                         double nowMs = 0, const IdGen& gen = {});
// 纯改名（不覆盖 settings/savedAt；Electron 无此独立操作，改名走覆盖保存，
// 此为 Qt 列表 UI 便利 API）：name trim 后为空或 id 不存在返回 false。
bool renamePreset(std::vector<SettingsPreset>& list, const std::string& id,
                  const std::string& newName);
// 删除（deleteSettingsPreset 口径：按 id 过滤）；删到返回 true。
// 注意：Electron 删后若 tqNewSongPreset 指向它则清该键，KV 层见
// removePresetFromStore。
bool removePreset(std::vector<SettingsPreset>& list, const std::string& id);
// 应用预设：applySnapshot(preset.settings)，只覆盖预设中存在的字段。
int applyPreset(Settings& target, const SettingsPreset& preset);
bool applyPresetById(Settings& target,
                     const std::vector<SettingsPreset>& list,
                     const std::string& id);

// ---- 样式模板（tqStyleTemplates 形状） ------------------------------------
// style 十字段可为 null（nullopt = 不指定，应用时跳过，同 Electron patch）。
// shadow 原始值保留：object 形 {angle,offset,radius,opacity,color}
// （与主题 shadow 同形，实读核实），也可能是 CSS 字符串，原样保真。
struct StyleTemplateStyle {
  std::optional<std::string> font;        // 字体名或 fontKey（原样）
  std::optional<double> size;
  std::optional<std::string> color;
  std::optional<bool> bold;
  std::optional<bool> italic;
  std::optional<std::string> align;       // "left"/"center"/"right"
  std::optional<double> lh;               // 行距倍数
  std::optional<double> strokeW;
  std::optional<std::string> strokeColor;
  std::optional<JsonValue> shadow;        // object 或 string，null=不指定
  JsonValue extra = JsonValue::makeObject();  // 未知键/类型不符原始值
  JsonValue toJson() const;  // 十字段全写（未指定写 null，同 Electron 存形）
  static StyleTemplateStyle fromJson(const JsonValue& obj);
};
bool operator==(const StyleTemplateStyle& a, const StyleTemplateStyle& b);
bool operator!=(const StyleTemplateStyle& a, const StyleTemplateStyle& b);

struct StyleTemplate {
  std::string id;  // Electron 形态 "tpl"+Date.now()+"_"+计数
  std::string name;
  int version = kQtDataVersion;  // tqQtVersion；旧数据无键读入为 1
  StyleTemplateStyle style;
  JsonValue extra = JsonValue::makeObject();
};
bool operator==(const StyleTemplate& a, const StyleTemplate& b);
bool operator!=(const StyleTemplate& a, const StyleTemplate& b);

std::vector<StyleTemplate> parseStyleTemplates(const std::string& text);
std::vector<StyleTemplate> styleTemplatesFromJson(const JsonValue& arr);
JsonValue styleTemplatesToJson(const std::vector<StyleTemplate>& list);
std::string serializeStyleTemplates(const std::vector<StyleTemplate>& list,
                                    int indent = -1);
const StyleTemplate* findStyleTemplate(const std::vector<StyleTemplate>& list,
                                       const std::string& id);
// 保存模板（saveTemplate 口径）：name trim 后为空返回 ""；同名覆盖 style
// 保留原 id；否则新建（gen 注入 id，不注入按 "tpl"+nowMs+"_"+序号生成）。
std::string saveStyleTemplateAs(std::vector<StyleTemplate>& list,
                                const std::string& name,
                                const StyleTemplateStyle& style,
                                double nowMs = 0, const IdGen& gen = {});
bool renameStyleTemplate(std::vector<StyleTemplate>& list,
                         const std::string& id, const std::string& newName);
bool removeStyleTemplate(std::vector<StyleTemplate>& list,
                         const std::string& id);
// 应用到样式结构（ThemeStyle，与 theme.hpp 对照）：只写非 null 字段。
// font->fontName+fontFamily（psName 同步为 font，原映射表不在 core 模板层）；
// size->size，color->colorHex，bold/italic，align->TextAlign（left/right/
// center，其余值不动），lh->lineHeight，strokeW->strokeWidth，
// strokeColor->strokeColorHex；shadow 为 object 时逐键写 ThemeShadow 并置
// hasShadow=true，shadow 为 string 时无法映射到结构、跳过（原始值仍在模板里）。
void applyStyleTemplate(ThemeStyle& target, const StyleTemplateStyle& style);
void applyStyleTemplate(ThemeStyle& target, const StyleTemplate& tpl);
// 从 ThemeStyle 捕获模板样式（resolveParaTemplateStyle 的结构版）：
// font 取 fontFamily（空则 fontName），shadow 在 hasShadow 时写 object。
StyleTemplateStyle captureStyleTemplate(const ThemeStyle& theme);

// ---- 本地键值存储层（Electron localStorage 键名口径） ----------------------
// 值一律字符串（同 localStorage）：JSON 值存 JSON 文本，"1"/"0" 存开关。
// app 层二选一接入：FileKeyValueStore（JSON 文件落盘）或自写 QSettings
// 适配器实现本接口（键名不变，值形态不变）。
namespace keys {
// §4.1 界面与通用
inline constexpr const char* kUiLang = "tqUiLang";  // 五语，非法回退 zh-CN
inline constexpr const char* kTitleSlideOn = "tqTitleSlideOn";  // "1"/"0"，默认开
inline constexpr const char* kAiFirst = "tqAiFirst";            // "1"/"0"，默认开
inline constexpr const char* kBlockedSkipNext = "lyricBlockedSkipNext";
inline constexpr const char* kNextLineOn = "tqNextLineOn";      // "1"/"0"，默认关
// §4.2 设置预设
inline constexpr const char* kSettingsPresets = "tqSettingsPresets";
inline constexpr const char* kReusePrevSettings = "tqReusePrevSettings";
inline constexpr const char* kNewSongPreset = "tqNewSongPreset";
// §4.3 歌库与同步（ssGhPat 为密钥，见下）
inline constexpr const char* kSongLibrary = "tqSongLibrary";
inline constexpr const char* kGhOwner = "ssGhOwner";
inline constexpr const char* kGhRepo = "ssGhRepo";
inline constexpr const char* kGhConsent = "ssGhConsent";
inline constexpr const char* kGhLastSync = "ssGhLastSync";
inline constexpr const char* kCentralConsent = "ssCentralConsent";
// §4.4 样式/主题/布局
inline constexpr const char* kImportedThemes = "tqImportedThemes";
inline constexpr const char* kThemeAssign = "tqThemeAssign";
inline constexpr const char* kStyleTemplates = "tqStyleTemplates";
inline constexpr const char* kSlideLayouts17 = "tqSlideLayouts17";
inline constexpr const char* kNextCustom = "tqNextCustom";
inline constexpr const char* kNextStyle = "tqNextStyle";
inline constexpr const char* kNextPos = "tqNextPos";
// §4.5 字体
inline constexpr const char* kFontCache = "tqFontCache";
inline constexpr const char* kChurchFonts = "tqChurchFonts";  // 纯文本，非 JSON
// §4.6 预览背景与演示窗
inline constexpr const char* kPreviewBg = "tqPreviewBg";
inline constexpr const char* kVideoBg = "tqVideoBg";
inline constexpr const char* kDemoOutput = "tqDemoOutput";
inline constexpr const char* kDemoPayload = "tqDemoPayload";
// §4.7 导出文件夹
inline constexpr const char* kExportFolderPath = "tqExportFolderPath";
inline constexpr const char* kExportFolderName = "tqExportFolderName";
// §4.9 反馈与日志
inline constexpr const char* kFeedbackMyList = "fbkMyList";
inline constexpr const char* kFeedbackPending = "fbkPendingV1";
inline constexpr const char* kFeedbackLastKnown = "fbkLastKnownV1";
inline constexpr const char* kLog = "ppLogV1";
// §4.8 密钥/授权键：只留键名接口，KV 层拒绝落盘存值（见 isSecretKey）。
// 密钥实际存放由 app 层走系统钥匙串/安全存储，不进本文件后端。
inline constexpr const char* kGhPat = "ssGhPat";
inline constexpr const char* kCloudToken = "lyricCloudToken";  // +"."+provider
inline constexpr const char* kMusixmatchKey = "lyricMxKey";
inline constexpr const char* kAuthHosts = "lyricAuth";
// Qt 新增键（Electron 无对应，tqQt 前缀标注差异）：
// 歌库在 Electron 存 IndexedDB、无路径概念；Qt 存文件路径。
inline constexpr const char* kQtLibraryPath = "tqQtLibraryPath";
// 界面主题在 Electron 由 theme-manager 另管（不在 §4 表内）；Qt 存 ui_theme id。
inline constexpr const char* kQtUiTheme = "tqQtUiTheme";
// 界面字号 Electron 无持久键；Qt 存 pt 数值字符串。
inline constexpr const char* kQtUiFontSize = "tqQtUiFontSize";
// 带调开关 Electron 是 Settings.pyTone（进预设、无独立键）；Qt 另存
// 独立开关便于界面记忆，应用时同步回 Settings.pyTone（symbol/none）。
inline constexpr const char* kQtPyToneOn = "tqQtPyToneOn";
// 歌名页跟随整首最长行开关为 Qt 新增（Electron 无此档），"1"/"0"，默认开
// （默认与整首一致，见多语排版铁律）。
inline constexpr const char* kQtTitleFollowSong = "tqQtTitleFollowSong";
// 画布屏幕（2026-12-16 用户追加首次设置）：宽高各存像素整数字符串。
// 两键齐全且过 isValidCanvasSize 才算已设置；无记录/损坏 -> 首次启动
// 向导（needsCanvasSetup）。Electron 的画布在 Settings.canvasSize
// （"1920x1080" 形、进 67 字段白名单），Qt 另存独立键作「已设置」
// 判定，应用时同步回 Settings.canvasSize（applyCanvasSize）。
inline constexpr const char* kQtCanvasW = "tqQtCanvasW";
inline constexpr const char* kQtCanvasH = "tqQtCanvasH";
}  // namespace keys

// 密钥键判定：ssGhPat / lyricCloudToken(.provider) / lyricMxKey / lyricAuth。
bool isSecretKey(const std::string& key);
// AI 提供方密钥键名 lyricCloudToken.<provider>（provider 空返回无后缀键）。
std::string cloudTokenKey(const std::string& provider);

class KeyValueStore {
 public:
  virtual ~KeyValueStore() = default;
  virtual std::optional<std::string> get(const std::string& key) const = 0;
  // 写值；密钥键拒绝（返回 false 不存），其余返回是否落盘/生效成功。
  virtual bool set(const std::string& key, const std::string& value) = 0;
  virtual bool remove(const std::string& key) = 0;  // 原本不存在也算成功
  virtual std::vector<std::string> keys() const = 0;  // 字典序
  bool has(const std::string& key) const { return get(key).has_value(); }
};

// 内存后端（测试/临时会话；同样拒绝密钥键）。
class MemoryKeyValueStore : public KeyValueStore {
 public:
  std::optional<std::string> get(const std::string& key) const override;
  bool set(const std::string& key, const std::string& value) override;
  bool remove(const std::string& key) override;
  std::vector<std::string> keys() const override;

 private:
  std::map<std::string, std::string> data_;
};

// 文件后端：整个 KV 存一个 JSON object 文件 {键: 字符串值}，每次变更
// 原子落盘（同目录临时文件 + rename；Windows 上 rename 不能覆盖时退化为
// 先删后改名）。文件不存在视为空库；文件损坏/非 object 时 loadError()
// 非空、库为空且拒绝写入（防覆盖损坏文件，app 层应提示并另存）。
// 文件中若混入密钥键，加载时丢弃、不回写。
class FileKeyValueStore : public KeyValueStore {
 public:
  explicit FileKeyValueStore(std::string path);
  const std::string& path() const { return path_; }
  const std::string& loadError() const { return loadError_; }
  bool ok() const { return loadError_.empty(); }
  std::optional<std::string> get(const std::string& key) const override;
  bool set(const std::string& key, const std::string& value) override;
  bool remove(const std::string& key) override;
  std::vector<std::string> keys() const override;
  // 批量写（一次落盘）：任一密钥键整批拒绝；返回是否成功。
  bool setMany(const std::map<std::string, std::string>& entries);
  bool reload();  // 从磁盘重读（外部改过文件时）

 private:
  bool persist() const;
  std::string path_;
  std::string loadError_;
  std::map<std::string, std::string> data_;
};

// ---- KV 类型化 helper（默认值照 §4 表） -----------------------------------
// "1"/"0" 开关：未存返回 defaultOn；存值仅 "1" 为开（tqAiFirst 例外见下）。
bool kvBool(const KeyValueStore& store, const std::string& key, bool defaultOn);
bool kvSetBool(KeyValueStore& store, const std::string& key, bool on);
// JSON 值：未存/解析失败返回 nullopt。
std::optional<JsonValue> kvJson(const KeyValueStore& store,
                                const std::string& key);
bool kvSetJson(KeyValueStore& store, const std::string& key,
               const JsonValue& value);

std::string uiLang(const KeyValueStore& store);  // 非法/未存 -> "zh-CN"
bool setUiLang(KeyValueStore& store, const std::string& code);  // 非五语拒绝
bool titleSlideOn(const KeyValueStore& store);   // tqTitleSlideOn，默认开
bool setTitleSlideOn(KeyValueStore& store, bool on);
bool aiFirst(const KeyValueStore& store);  // tqAiFirst：未存/非 "0" 为开
bool setAiFirst(KeyValueStore& store, bool on);
bool reusePrevSettings(const KeyValueStore& store);  // 默认关（不沿用）
bool setReusePrevSettings(KeyValueStore& store, bool on);
std::string newSongPresetId(const KeyValueStore& store);  // "" = 默认设置
bool setNewSongPresetId(KeyValueStore& store, const std::string& id);
std::string exportFolderPath(const KeyValueStore& store);
bool setExportFolderPath(KeyValueStore& store, const std::string& path);

// 预设/模板与 KV 的组合读写（键 tqSettingsPresets / tqStyleTemplates）。
std::vector<SettingsPreset> loadPresets(const KeyValueStore& store);
bool storePresets(KeyValueStore& store,
                  const std::vector<SettingsPreset>& list);
// 删预设并同步清 tqNewSongPreset 指向（Electron deleteSettingsPreset 口径）。
bool removePresetFromStore(KeyValueStore& store, const std::string& id);
std::vector<StyleTemplate> loadStyleTemplates(const KeyValueStore& store);
bool storeStyleTemplates(KeyValueStore& store,
                         const std::vector<StyleTemplate>& list);

// Qt 新增项 helper（tqQt 键，差异见 keys 注释）。
std::string libraryPath(const KeyValueStore& store);  // 歌库文件路径，默认 ""
bool setLibraryPath(KeyValueStore& store, const std::string& path);
std::string uiThemeId(const KeyValueStore& store);  // ui_theme id，默认 ""
bool setUiThemeId(KeyValueStore& store, const std::string& id);
std::optional<double> uiFontSize(const KeyValueStore& store);  // pt，未存 nullopt
bool setUiFontSize(KeyValueStore& store, double pt);  // pt<=0 清除
bool pyToneOn(const KeyValueStore& store);            // 带调开关，默认关
bool setPyToneOn(KeyValueStore& store, bool on);
// 带调开关 <-> Settings.pyTone 同步（"symbol"/"none"，实读核实）。
void applyPyToneOn(Settings& settings, bool on);
bool pyToneOnOf(const Settings& settings);
bool titleFollowSong(const KeyValueStore& store);  // 歌名页跟随，默认开
bool setTitleFollowSong(KeyValueStore& store, bool on);
// 画布屏幕：未存/任一键缺失/非整数/超范围 -> nullopt（= 须首次设置）。
std::optional<CanvasSize> canvasSize(const KeyValueStore& store);
bool needsCanvasSetup(const KeyValueStore& store);  // !canvasSize(store)
bool setCanvasSize(KeyValueStore& store, const CanvasSize& size);  // 非法拒绝
// 与 Settings.canvasSize（"1920x1080" 形）互转同步。
void applyCanvasSize(Settings& settings, const CanvasSize& size);
std::optional<CanvasSize> canvasSizeOf(const Settings& settings);
}  // namespace lyriccore
