#include "lyriccore/model.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>
namespace lyriccore {
namespace {

// =====================================================================
// 段落标记单表（1.1.0 统一三层）：本表是全工程唯一别名来源。
//   主表 isSectionLabel / classifySectionLabel（整行锚定）
//   clean markerClass + isLabelLine(LABEL_RE)（经 classifySectionMarker）
//   .pro 分组快捷键/颜色（sectionHotKeyForLabel/sectionColorForLabel）
//   inferLabel 规范名（sectionCanonicalLabel，flags kCanon）
// 全部由下表生成。新增别名只加一行，三层自动同源，勿再在 clean/pro
// 里另写词表。审计清单来源：DECISIONS.md「下一版待办」2026-12-17
// （Rap 多语言、繁体全表、后副歌/Dメロ/ラスサビ等高频别名、中文/
// 英文/日韩别名、编号与修饰变体、快捷键补映射）。
//
// flags: kSub=子串可命中 markerClass（核心结构词；易与歌词混的词
//        如 Amen/高潮/Build 只整行认，不子串）；kCanon=该语言规范名；
//        kFinal/kBig=别名自带修饰（ラスサビ/大サビ）。
// hotKey: 1=A…26=Z。既有口径保留：主歌 A/主歌二 S/主歌三 D/副歌 C/
//        预副歌 P/桥 B/前奏 I/间奏 N/尾声 O/独唱 L/合唱 H/说唱 R；
//        主歌四起 F/G/H/J…（verse 编号序列，见 hotKeyFor）；
//        Post-Chorus 独立 T（旧版误落 C 再顺延，已修）；新类各给默认字母，
//        字母不够的同族共用（spoken/liturgy=K、chant/repeat/reprise=X），
//        .pro 导出时冲突再由分配器挑未用字母（不级联挤占他人默认键）。
// =====================================================================
constexpr unsigned kSub = 1, kCanon = 2, kFinal = 4, kBig = 8, kBracket = 16;
struct AliasDef {
  const char* alias;
  const char* lang = "en";
  unsigned flags = 0;
};
struct ClassDef {
  const char* id;
  int hotKey;
  double r, g, b;
  std::vector<AliasDef> aliases;
};
const ClassDef kSectionClasses[] = {
  {"verse", 1, 0.0, 0.47, 0.8, {  // A
    {"主歌", "zh", kSub | kCanon}, {"主歌", "zh-TW", kCanon},
    {"Verse", "en", kSub | kCanon}, {"Stanza", "en", 0},
    {"バース", "ja", kSub}, {"ヴァース", "ja", kSub},
    {"Aメロ", "ja", kSub | kCanon},
    {"벌스", "ko", kSub | kCanon},
    {"couplet", "fr", kSub | kCanon}, {"Strophe", "de", kSub | kCanon},
    {"estrofa", "es", kSub | kCanon}, {"estrofe", "pt", kSub},
    {"verso", "pt", kSub | kCanon}, {"strofa", "it", kSub | kCanon},
    {"куплет", "ru", kSub | kCanon}, {"куплет", "uk", kCanon},
    {"zwrotka", "pl", kSub | kCanon}, {"vers", "sv", kSub | kCanon},
    {"vers", "no", kCanon}, {"säkeistö", "fi", kSub | kCanon},
    {"sloka", "cs", kSub | kCanon}, {"strofă", "ro", kSub | kCanon},
    {"verze", "hu", kSub | kCanon}, {"στροφή", "el", kSub | kCanon},
    {"kıta", "tr", kSub | kCanon}, {"bait", "id", kSub | kCanon},
    {"bait", "ms", kCanon}, {"المقطع", "ar", kSub | kCanon},
    {"अंतरा", "hi", kSub | kCanon}, {"בית", "he", kSub | kCanon},
    {"Verse", "vi", kCanon}, {"Verse", "th", kCanon},
  }},
  {"prechorus", 16, 0.9, 0.5, 0.1, {  // P
    {"导歌", "zh", kSub | kCanon}, {"導歌", "zh-TW", kSub | kCanon},
    {"预副歌", "zh", kSub}, {"預副歌", "zh-TW", kSub},
    {"前副歌", "zh", kSub}, {"副歌预热", "zh", kSub},
    {"副歌預熱", "zh-TW", kSub}, {"小副歌", "zh", kSub},
    {"Pre-Chorus", "en", kSub | kCanon}, {"Prechorus", "en", kSub},
    {"Pre Chorus", "en", kSub},
    {"プリコーラス", "ja", kSub}, {"Bメロ", "ja", kSub | kCanon},
    {"프리코러스", "ko", kSub | kCanon},
    {"pré-refrain", "fr", kSub | kCanon},
    {"pre-estribillo", "es", kSub | kCanon},
    {"pré-refrão", "pt", kSub | kCanon},
  }},
  {"chorus", 3, 0.8, 0.0, 0.31, {  // C
    {"副歌", "zh", kSub | kCanon}, {"副歌", "zh-TW", kCanon},
    {"大副歌", "zh", kSub | kBig}, {"高潮", "zh", 0},
    {"Chorus", "en", kSub | kCanon}, {"Refrain", "en", kSub},
    {"Hook", "en", kSub},
    {"サビ", "ja", kSub | kCanon}, {"コーラス", "ja", kSub},
    {"リフレイン", "ja", kSub}, {"ラスサビ", "ja", kSub | kFinal},
    {"大サビ", "ja", kSub | kBig}, {"落ちサビ", "ja", 0},
    {"후렴", "ko", kSub | kCanon}, {"후렴구", "ko", kSub},
    {"코러스", "ko", kSub},
    {"refrain", "fr", kCanon}, {"Refrain", "de", kCanon},
    {"estribillo", "es", kSub | kCanon}, {"refrão", "pt", kSub | kCanon},
    {"ritornello", "it", kSub | kCanon}, {"припев", "ru", kSub | kCanon},
    {"приспів", "uk", kSub | kCanon}, {"refrein", "nl", kSub | kCanon},
    {"refren", "pl", kSub | kCanon}, {"refren", "ro", kCanon},
    {"refräng", "sv", kSub | kCanon}, {"refreng", "no", kSub | kCanon},
    {"kertosäe", "fi", kSub | kCanon}, {"refrén", "cs", kSub | kCanon},
    {"refrén", "hu", kCanon}, {"ρεφρέν", "el", kSub | kCanon},
    {"nakarat", "tr", kSub | kCanon}, {"reff", "id", kSub | kCanon},
    {"korus", "ms", kSub | kCanon}, {"điệp khúc", "vi", kSub | kCanon},
    {"ฮุก", "th", kSub | kCanon}, {"اللازمة", "ar", kSub | kCanon},
    {"मुखड़ा", "hi", kSub | kCanon}, {"פזמון", "he", kSub | kCanon},
  }},
  {"postchorus", 20, 0.85, 0.2, 0.45, {  // T（独立键，不再误落 C）
    {"后副歌", "zh", kSub | kCanon}, {"後副歌", "zh-TW", kSub | kCanon},
    {"后置副歌", "zh", kSub}, {"後置副歌", "zh-TW", kSub},
    {"Post-Chorus", "en", kSub | kCanon}, {"Postchorus", "en", kSub},
    {"Post Chorus", "en", kSub}, {"Post-Refrain", "en", 0},
    {"ポストコーラス", "ja", kSub | kCanon},
    {"포스트코러스", "ko", kSub | kCanon},
  }},
  {"bridge", 2, 0.2, 0.7, 0.3, {  // B
    {"桥段", "zh", kSub | kCanon}, {"橋段", "zh-TW", kSub | kCanon},
    {"桥", "zh", 0}, {"橋", "zh-TW", 0},  // 单字只整行（桥梁不命中）
    {"过渡段", "zh", kSub}, {"過渡段", "zh-TW", kSub},
    {"Bridge", "en", kSub | kCanon}, {"Middle 8", "en", 0},
    {"Middle Eight", "en", 0},
    {"ブリッジ", "ja", kSub}, {"Cメロ", "ja", kSub | kCanon},
    {"Dメロ", "ja", kSub},
    {"브릿지", "ko", kSub | kCanon},
    {"pont", "fr", kSub | kCanon}, {"ponte", "pt", kSub | kCanon},
    {"ponte", "it", kCanon}, {"puente", "es", kSub | kCanon},
    {"бридж", "ru", kSub | kCanon}, {"бридж", "uk", kCanon},
    {"brug", "nl", kSub | kCanon}, {"brygga", "sv", kSub | kCanon},
    {"brygga", "no", kCanon}, {"γέφυρα", "el", kSub | kCanon},
    {"köprü", "tr", kSub | kCanon}, {"บริดจ์", "th", kSub | kCanon},
    {"גשר", "he", kSub | kCanon},
  }},
  {"intro", 9, 0.4, 0.4, 0.9, {  // I
    {"前奏", "zh", kSub | kCanon}, {"前奏", "zh-TW", kCanon},
    {"序曲", "zh", kSub}, {"引子", "zh", kSub},
    {"过门", "zh", kSub}, {"過門", "zh-TW", kSub},
    {"Intro", "en", kSub | kCanon}, {"Introduction", "en", 0},
    {"Prelude", "en", 0},
    {"イントロ", "ja", kSub | kCanon},
    {"전주", "ko", kSub | kCanon}, {"인트로", "ko", kSub},
    {"интро", "ru", kSub | kCanon}, {"giriş", "tr", kSub | kCanon},
    {"dạo đầu", "vi", kSub | kCanon}, {"อินโทร", "th", kSub | kCanon},
  }},
  {"interlude", 14, 0.3, 0.6, 0.9, {  // N
    {"间奏", "zh", kSub | kCanon}, {"間奏", "zh-TW", kSub | kCanon},
    {"間奏", "ja", kCanon}, {"间奏段", "zh", kSub}, {"間奏段", "zh-TW", kSub},
    {"Interlude", "en", kSub | kCanon},
    {"간주", "ko", kSub | kCanon},
    {"Zwischenspiel", "de", kSub | kCanon},
    {"interludio", "it", kSub | kCanon}, {"interludio", "es", kCanon},
    {"interlúdio", "pt", kSub | kCanon}, {"проигрыш", "ru", kSub | kCanon},
    {"tussenspel", "nl", kSub | kCanon},
    {"mellomspill", "sv", kSub | kCanon}, {"mellomspill", "no", kCanon},
    {"gian tấu", "vi", kSub | kCanon},
  }},
  {"outro", 15, 0.6, 0.2, 0.7, {  // O
    {"尾声", "zh", kSub | kCanon}, {"尾聲", "zh-TW", kSub | kCanon},
    {"结尾", "zh", kSub}, {"結尾", "zh-TW", kSub},
    {"尾句", "zh", kSub}, {"尾奏", "zh", kSub},
    {"后奏", "zh", kSub}, {"後奏", "ja", kSub},
    {"Outro", "en", kSub | kCanon}, {"Tag", "en", 0},
    {"Ending", "en", 0}, {"Finale", "en", 0},
    {"Fade Out", "en", 0}, {"Fadeout", "en", 0}, {"Postlude", "en", 0},
    {"Coda", "it", kCanon},
    {"アウトロ", "ja", kSub | kCanon}, {"エンディング", "ja", kSub},
    {"아웃트로", "ko", kSub | kCanon}, {"엔딩", "ko", kSub},
    {"후주", "ko", kSub},
    {"аутро", "ru", kSub | kCanon}, {"çıkış", "tr", kSub | kCanon},
    {"kết thúc", "vi", kSub | kCanon}, {"เอาท์โทร", "th", kSub | kCanon},
    {"خاتمة", "ar", kSub | kCanon},
  }},
  {"rap", 18, 0.9, 0.3, 0.1, {  // R
    {"说唱", "zh", kSub | kCanon}, {"說唱", "zh-TW", kSub | kCanon},
    {"饶舌", "zh", kSub}, {"饒舌", "zh-TW", kSub},
    {"Rap", "en", kSub | kCanon}, {"Rapping", "en", 0},
    {"ラップ", "ja", kSub | kCanon}, {"랩", "ko", kSub | kCanon},
  }},
  {"solo", 12, 0.9, 0.7, 0.1, {  // L
    {"独唱", "zh", kSub | kCanon}, {"獨唱", "zh-TW", kSub | kCanon},
    {"独奏", "zh", kSub}, {"獨奏", "zh-TW", kSub},
    {"Solo", "en", kSub | kCanon}, {"Vocal Solo", "en", 0},
    {"ソロ", "ja", kSub | kCanon}, {"솔로", "ko", kSub | kCanon},
  }},
  {"instrumental", 10, 0.35, 0.65, 0.85, {  // J
    {"乐器独奏", "zh", kSub | kCanon}, {"樂器獨奏", "zh-TW", kSub | kCanon},
    {"吉他独奏", "zh", kSub}, {"吉他獨奏", "zh-TW", kSub},
    {"钢琴独奏", "zh", kSub}, {"鋼琴獨奏", "zh-TW", kSub},
    {"鼓独奏", "zh", kSub}, {"鼓獨奏", "zh-TW", kSub},
    {"伴奏", "zh", 0}, {"伴奏", "zh-TW", 0},
    {"Instrumental", "en", kSub | kCanon},
    {"Guitar Solo", "en", 0}, {"Piano Solo", "en", 0},
    {"Drum Solo", "en", 0},
    {"インスト", "ja", 0 | kCanon}, {"연주", "ko", 0 | kCanon},
  }},
  {"breakdown", 5, 0.75, 0.35, 0.15, {  // E
    {"弱奏段", "zh", kSub | kCanon}, {"弱奏段", "zh-TW", kCanon},
    {"Breakdown", "en", 0 | kCanon},
    {"ブレイクダウン", "ja", 0 | kCanon}, {"브레이크다운", "ko", 0 | kCanon},
  }},
  {"build", 21, 0.95, 0.6, 0.2, {  // U
    {"渐强段", "zh", kSub}, {"漸強段", "zh-TW", kSub},
    {"渐强", "zh", 0 | kCanon}, {"漸強", "zh-TW", 0 | kCanon},
    {"Build", "en", 0 | kCanon}, {"Build-up", "en", 0}, {"Buildup", "en", 0},
    {"ビルド", "ja", 0 | kCanon}, {"빌드", "ko", 0 | kCanon},
  }},
  {"drop", 25, 0.65, 0.25, 0.75, {  // Y
    {"Drop", "en", 0 | kCanon},
    {"ドロップ", "ja", 0 | kCanon}, {"드롭", "ko", 0 | kCanon},
  }},
  {"vamp", 22, 0.45, 0.7, 0.45, {  // V
    {"循环段", "zh", kSub | kCanon}, {"循環段", "zh-TW", kSub | kCanon},
    {"Vamp", "en", 0 | kCanon},
    {"ヴァンプ", "ja", 0 | kCanon}, {"뱀프", "ko", 0 | kCanon},
  }},
  {"turnaround", 17, 0.55, 0.65, 0.3, {  // Q
    {"回转段", "zh", kSub | kCanon}, {"迴轉段", "zh-TW", kSub | kCanon},
    {"Turnaround", "en", 0 | kCanon}, {"Turn-around", "en", 0},
    {"ターンアラウンド", "ja", 0 | kCanon},
    {"턴어라운드", "ko", 0 | kCanon},
  }},
  {"modulation", 13, 0.85, 0.5, 0.75, {  // M
    {"升调", "zh", kSub | kCanon}, {"升調", "zh-TW", kSub | kCanon},
    {"转调", "zh", kSub}, {"轉調", "zh-TW", kSub},
    {"升Key", "zh", kSub},
    {"Modulation", "en", 0 | kCanon}, {"Key Change", "en", 0},
    {"転調", "ja", kSub | kCanon}, {"전조", "ko", 0 | kCanon},
  }},
  {"chant", 24, 0.95, 0.55, 0.15, {  // X
    {"吟唱", "zh", kSub | kCanon}, {"吟唱", "zh-TW", kCanon}, {"呼喊", "zh", kSub},
    {"Chant", "en", 0 | kCanon}, {"Shout", "en", 0},
    {"シャウト", "ja", 0 | kCanon}, {"샤우트", "ko", 0 | kCanon},
  }},
  {"worship", 23, 0.55, 0.35, 0.85, {  // W
    {"敬拜段", "zh", kSub}, {"自由敬拜", "zh", kSub | kCanon},
    {"自由敬拜", "zh-TW", kCanon}, {"敬拜", "zh", 0},
    {"自由赞美", "zh", kSub}, {"自由讚美", "zh-TW", kSub},
    {"Worship", "en", 0}, {"Free Worship", "en", 0 | kCanon},
    {"フリーウォーシップ", "ja", 0 | kCanon},
    {"자유예배", "ko", 0 | kCanon},
  }},
  {"improv", 6, 0.9, 0.45, 0.65, {  // F
    {"即兴", "zh", kSub | kCanon}, {"即興", "zh-TW", kSub | kCanon},
    {"自由发挥", "zh", 0}, {"自由發揮", "zh-TW", 0},
    {"Ad-lib", "en", 0 | kCanon}, {"Adlib", "en", 0}, {"Ad Lib", "en", 0},
    {"Freestyle", "en", 0}, {"Spontaneous", "en", 0},
    {"アドリブ", "ja", 0 | kCanon}, {"애드리브", "ko", 0 | kCanon},
  }},
  {"declaration", 26, 0.8, 0.45, 0.2, {  // Z
    {"宣告", "zh", kSub | kCanon}, {"宣告", "zh-TW", kCanon},
    {"宣言", "zh", 0},
    {"Declaration", "en", 0 | kCanon},
    {"宣言", "ja", 0 | kCanon}, {"선포", "ko", 0 | kCanon},
  }},
  {"response", 26, 0.4, 0.75, 0.65, {  // Z（与 declaration 同族共用）
    {"回应", "zh", kSub | kCanon}, {"回應", "zh-TW", kSub | kCanon},
    {"应答", "zh", 0}, {"應答", "zh-TW", 0},
    {"Response", "en", 0 | kCanon},
    {"応答", "ja", 0 | kCanon}, {"응답", "ko", 0 | kCanon},
  }},
  {"repeat", 24, 0.6, 0.6, 0.35, {  // X
    {"重复", "zh", kSub | kCanon}, {"重複", "zh-TW", kSub | kCanon},
    {"Repeat", "en", 0 | kCanon},
    {"リピート", "ja", 0 | kCanon}, {"반복", "ko", 0 | kCanon},
  }},
  {"reprise", 24, 0.7, 0.4, 0.55, {  // X
    {"副歌再现", "zh", kSub}, {"副歌再現", "zh-TW", kSub},
    {"再现段", "zh", kSub}, {"再現段", "zh-TW", kSub},
    {"再现", "zh", 0 | kCanon}, {"再現", "zh-TW", 0 | kCanon},
    {"Reprise", "en", 0 | kCanon},
    {"リプライズ", "ja", 0 | kCanon}, {"리프라이즈", "ko", 0 | kCanon},
  }},
  {"ensemble", 8, 0.8, 0.3, 0.5, {  // H
    {"合唱", "zh", kSub | kCanon}, {"合唱", "zh-TW", kCanon},
    {"齐唱", "zh", kSub}, {"齊唱", "zh-TW", kSub},
    {"领唱", "zh", kSub}, {"領唱", "zh-TW", kSub},
    {"和声", "zh", kSub}, {"和聲", "zh-TW", kSub},
    {"人声", "zh", kSub}, {"人聲", "zh-TW", kSub},
    {"男声", "zh", kSub}, {"男聲", "zh-TW", kSub},
    {"女声", "zh", kSub}, {"女聲", "zh-TW", kSub},
    {"童声", "zh", kSub}, {"童聲", "zh-TW", kSub},
    {"二重唱", "zh", kSub}, {"对唱", "zh", kSub}, {"對唱", "zh-TW", kSub},
    {"轮唱", "zh", kSub}, {"輪唱", "zh-TW", kSub},
    {"会众", "zh", 0}, {"會眾", "zh-TW", 0},
    {"Choir", "en", 0 | kCanon}, {"Duet", "en", 0},
    {"Descant", "en", 0}, {"Trio", "en", 0}, {"Quartet", "en", 0},
    {"合唱", "ja", 0 | kCanon}, {"합창", "ko", 0 | kCanon},
  }},
  {"spoken", 11, 0.45, 0.55, 0.35, {  // K
    {"朗诵", "zh", kSub | kCanon}, {"朗誦", "zh-TW", kSub | kCanon},
    {"读经", "zh", kSub}, {"讀經", "zh-TW", kSub},
    {"圣经朗读", "zh", kSub}, {"聖經朗讀", "zh-TW", kSub},
    {"经文", "zh", 0}, {"經文", "zh-TW", 0},
    {"宣读", "zh", 0}, {"宣讀", "zh-TW", 0},
    {"Spoken Word", "en", 0 | kCanon}, {"Scripture", "en", 0},
    {"Bible Reading", "en", 0},
    {"朗読", "ja", 0 | kCanon},
    {"성경봉독", "ko", 0 | kCanon}, {"말씀", "ko", 0},
  }},
  {"liturgy", 11, 0.5, 0.45, 0.7, {  // K（与 spoken 同族共用）
    {"祷告", "zh", kSub | kCanon}, {"禱告", "zh-TW", kSub | kCanon},
    {"祈祷", "zh", kSub}, {"祈禱", "zh-TW", kSub},
    {"祝福", "zh", kSub}, {"呼召", "zh", 0}, {"敬拜呼召", "zh", kSub},
    {"献诗", "zh", kSub}, {"獻詩", "zh-TW", kSub},
    {"奉献", "zh", kSub}, {"奉獻", "zh-TW", kSub},
    {"圣餐", "zh", kSub}, {"聖餐", "zh-TW", kSub},
    {"宣召", "zh", kSub}, {"启应", "zh", kSub}, {"啟應", "zh-TW", kSub},
    {"默想", "zh", 0}, {"等候", "zh", 0},
    {"Prayer", "en", 0 | kCanon}, {"Benediction", "en", 0},
    {"Blessing", "en", 0}, {"Offering", "en", 0},
    {"Communion", "en", 0}, {"Call to Worship", "en", 0},
    {"祈り", "ja", 0 | kCanon},
    {"기도", "ko", 0 | kCanon}, {"축복", "ko", 0},
  }},
  {"doxology", 7, 0.85, 0.65, 0.2, {  // G
    {"荣耀颂", "zh", kSub | kCanon}, {"榮耀頌", "zh-TW", kSub | kCanon},
    {"阿们颂", "zh", kSub}, {"阿們頌", "zh-TW", kSub},
    {"阿们", "zh", kBracket}, {"阿們", "zh-TW", kBracket},
    {"Doxology", "en", 0 | kCanon}, {"Gloria", "en", kBracket},
    {"Alleluia", "en", kBracket}, {"Amen", "en", kBracket}, {"Selah", "en", kBracket},
    {"ドクソロジー", "ja", 0 | kCanon}, {"송영", "ko", 0 | kCanon},
  }},
  {"section", 0, 0.5, 0.5, 0.5, {  // 通用段：快捷键按 A段/B段 字母，无字母则无键
    {"段落", "zh", kSub | kCanon}, {"段落", "zh-TW", kCanon},
    {"副段", "zh", kSub}, {"中段", "zh", 0},
    {"前段", "zh", 0}, {"后段", "zh", 0}, {"後段", "zh-TW", 0},
    {"Section", "en", 0 | kCanon}, {"Part", "en", 0},
    {"セクション", "ja", 0 | kCanon}, {"섹션", "ko", 0 | kCanon},
  }},
};

// ---- 码点工具（本文件自备，不依赖 clean 的内部实现）----
using U = std::vector<char32_t>;
bool isWs(char32_t c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0x3000 ||
         c == 0x00A0 || c == 0xFEFF;
}
char32_t lowerCp(char32_t c) {
  if (c >= 'A' && c <= 'Z') return c + 32;
  if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
  if ((c >= 0x391 && c <= 0x3A1) || (c >= 0x3A3 && c <= 0x3AB)) return c + 32;
  if (c >= 0x410 && c <= 0x42F) return c + 32;
  if (c == 0x130) return 'i';
  if (c == 0x1E9E) return 0xDF;
  return c;
}
// 全角 ASCII 折半角（Ｖｅｒｓｅ２ / Ｒａｐ１），其余原样。
char32_t foldFw(char32_t c) {
  if (c >= 0xFF01 && c <= 0xFF5E) return c - 0xFEE0;
  if (c == 0x3000) return ' ';
  return c;
}
U normU(const std::string& s) {
  U u = decodeUtf8(s);
  for (auto& c : u) c = foldFw(c);
  return u;
}
U trimU(const U& u) {
  size_t b = 0, e = u.size();
  while (b < e && isWs(u[b])) ++b;
  while (e > b && isWs(u[e - 1])) --e;
  return U(u.begin() + b, u.begin() + e);
}
bool isLatinLetter(char32_t c) {
  c = lowerCp(c);
  return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFF && c != 0xF7);
}
bool isSep(char32_t c) {  // 别名内/尾部分隔符
  return isWs(c) || c == '-' || c == '_' || c == '.' || c == 0x00B7 ||
         c == '/' || c == 0x30FB;
}

// ---- 编号解析：阿拉伯/全角(已折)/①-⑳/罗马(ASCII+Unicode)/中文/英文拼写 ----
int circledVal(char32_t c) {
  if (c >= 0x2460 && c <= 0x2473) return int(c - 0x2460) + 1;  // ①-⑳
  if (c == 0x24EA) return 0;                                    // ⓪
  if (c >= 0x2474 && c <= 0x2487) return int(c - 0x2474) + 1;  // ⑴-⒇
  if (c >= 0x2488 && c <= 0x249B) return int(c - 0x2488) + 1;  // ⒈-⒛
  return -1;
}
int romanUnicodeVal(char32_t c) {
  if (c >= 0x2160 && c <= 0x216B) return int(c - 0x2160) + 1;  // Ⅰ-Ⅻ
  if (c >= 0x2170 && c <= 0x217B) return int(c - 0x2170) + 1;  // ⅰ-ⅻ
  return -1;
}
int zhDigitVal(char32_t c) {
  switch (c) {
    case 0x4E00: case 0x58F9: return 1;   // 一 壹
    case 0x4E8C: case 0x8D30: case 0x4E24: case 0x5169: return 2;  // 二 贰 两 兩
    case 0x4E09: case 0x53C1: return 3;   // 三 叁
    case 0x56DB: case 0x8086: return 4;   // 四 肆
    case 0x4E94: case 0x4F0D: return 5;   // 五 伍
    case 0x516D: case 0x9678: return 6;   // 六 陆
    case 0x4E03: case 0x67D2: return 7;   // 七 柒
    case 0x516B: case 0x634C: return 8;   // 八 捌
    case 0x4E5D: case 0x7396: return 9;   // 九 玖
    default: return -1;
  }
}
bool isZhTen(char32_t c) { return c == 0x5341 || c == 0x62FE; }  // 十 拾
// 中文数字串（一/十/十一/二十/二十一/两）；消费码点数经 used 回传。
bool parseZhNumber(const U& u, size_t pos, int* val, size_t* used) {
  if (pos >= u.size()) return false;
  int d = zhDigitVal(u[pos]);
  if (isZhTen(u[pos])) {
    int v = 10; size_t n = 1;
    if (pos + 1 < u.size() && zhDigitVal(u[pos + 1]) > 0) {
      v += zhDigitVal(u[pos + 1]); n = 2;
    }
    *val = v; *used = n; return true;
  }
  if (d < 0) return false;
  if (pos + 1 < u.size() && isZhTen(u[pos + 1])) {
    int v = d * 10; size_t n = 2;
    if (pos + 2 < u.size() && zhDigitVal(u[pos + 2]) > 0) {
      v += zhDigitVal(u[pos + 2]); n = 3;
    }
    *val = v; *used = n; return true;
  }
  *val = d; *used = 1; return true;
}
const std::pair<const char*, int> kEnNumbers[] = {
  {"one", 1}, {"two", 2}, {"three", 3}, {"four", 4}, {"five", 5},
  {"six", 6}, {"seven", 7}, {"eight", 8}, {"nine", 9}, {"ten", 10},
  {"eleven", 11}, {"twelve", 12},
  {"first", 1}, {"second", 2}, {"third", 3}, {"fourth", 4}, {"fifth", 5},
  {"sixth", 6}, {"seventh", 7}, {"eighth", 8}, {"ninth", 9}, {"tenth", 10},
  {"eleventh", 11}, {"twelfth", 12},
};
// 在 pos 处按别名匹配规则比对 ASCII 词（大小写不敏感、词界由调用方保证）。
bool matchAsciiWord(const U& u, size_t pos, const char* w, size_t* used) {
  size_t n = 0;
  while (w[n]) {
    if (pos + n >= u.size() || lowerCp(u[pos + n]) != (char32_t)w[n])
      return false;
    ++n;
  }
  if (pos + n < u.size() && isLatinLetter(u[pos + n])) return false;
  *used = n;
  return true;
}
int romanAsciiVal(const U& u, size_t pos, size_t len) {
  // 只认 1-12 的规范罗马拼写，避免把普通字母尾巴误认编号。
  static const char* kRoman[] = {"i", "ii", "iii", "iv", "v", "vi",
                                 "vii", "viii", "ix", "x", "xi", "xii"};
  for (int i = 0; i < 12; ++i) {
    const char* r = kRoman[i];
    size_t n = 0;
    while (r[n]) ++n;
    if (n != len) continue;
    bool ok = true;
    for (size_t k = 0; k < len; ++k)
      if (lowerCp(u[pos + k]) != (char32_t)r[k]) ok = false;
    if (ok) return i + 1;
  }
  return -1;
}
// 通用编号 token（pos 处）：成功回填 val/used。allowRomanAscii 仅在
// 有分隔符或 CJK 别名后开启（VerseII 不认、Verse II / 主歌II 认）。
bool parseNumberToken(const U& u, size_t pos, bool allowRomanAscii,
                      int* val, size_t* used) {
  if (pos >= u.size()) return false;
  char32_t c = u[pos];
  if (c >= '0' && c <= '9') {
    int v = 0; size_t n = 0;
    while (pos + n < u.size() && u[pos + n] >= '0' && u[pos + n] <= '9') {
      v = v * 10 + int(u[pos + n] - '0'); ++n;
      if (v > 999) return false;
    }
    // 序数后缀 1st/2nd/3rd/4th…
    static const char* kOrd[] = {"st", "nd", "rd", "th"};
    for (const char* o : kOrd) {
      size_t ou = 0;
      if (matchAsciiWord(u, pos + n, o, &ou)) { n += ou; break; }
    }
    *val = v; *used = n; return true;
  }
  int cv = circledVal(c);
  if (cv > 0) { *val = cv; *used = 1; return true; }
  int rv = romanUnicodeVal(c);
  if (rv > 0) { *val = rv; *used = 1; return true; }
  if (parseZhNumber(u, pos, val, used)) return true;
  for (auto& en : kEnNumbers) {
    size_t eu = 0;
    if (matchAsciiWord(u, pos, en.first, &eu)) {
      *val = en.second; *used = eu; return true;
    }
  }
  if (allowRomanAscii && isLatinLetter(c)) {
    size_t n = 0;
    while (pos + n < u.size() && isLatinLetter(u[pos + n])) ++n;
    int v = romanAsciiVal(u, pos, n);
    if (v > 0) { *val = v; *used = n; return true; }
  }
  return false;
}
bool startsWithCps(const U& u, size_t pos, const char* s, size_t* used) {
  U w = normU(s);
  if (pos + w.size() > u.size()) return false;
  for (size_t k = 0; k < w.size(); ++k) {
    char32_t a = u[pos + k], b = w[k];
    if (isLatinLetter(b)) { a = lowerCp(a); b = lowerCp(b); }
    if (a != b) return false;
  }
  *used = w.size();
  return true;
}

// 别名在 pos 处匹配：别名内空格/连字符与文本中空格/连字符互通且可省
// （Pre-Chorus = Pre Chorus = Prechorus）；拉丁字母大小写不敏感。
bool matchAliasAt(const U& u, size_t pos, const U& alias, size_t* used) {
size_t i = pos;
for (size_t k = 0; k < alias.size(); ++k) {
char32_t a = alias[k];
if (a == ' ' || a == '-') {
while (i < u.size() && (u[i] == ' ' || u[i] == '-' || u[i] == '_')) ++i;
continue;
}
if (i >= u.size()) return false;
char32_t t = u[i];
if (isLatinLetter(a)) { a = lowerCp(a); t = lowerCp(t);}
if (a!= t) return false;
++i;
}
*used = i - pos;
return true;
}
bool isOpenBracket(char32_t c) {
return c == '[' || c == '(' || c == '<' || c == 0x3010 || c == 0xFF08 ||
c == 0x300A || c == 0x300C || c == 0x300E;
}
bool isCloseBracket(char32_t c) {
return c == ']' || c == ')' || c == '>' || c == 0x3011 || c == 0xFF09 ||
c == 0x300B || c == 0x300D || c == 0x300F;
}
// 去装饰：首尾空白、包裹括号（/[Chorus] x2）、行首项目符号、
// 行尾冒号/句号。返回规范化码点（全角已折半角）。
U stripDecorU(const std::string& line, bool fold = true) {
U u = trimU(fold ? normU(line) : decodeUtf8(line));
if (!u.empty() && isOpenBracket(u[0])) {
for (size_t i = 1; i < u.size(); ++i) {
if (isCloseBracket(u[i])) {
U v(u.begin() + 1, u.begin() + i);
v.insert(v.end(), u.begin() + i + 1, u.end());
u = trimU(v);
break;
}
}
}
while (!u.empty() && (u[0] == '-' || u[0] == 0x2022 || u[0] == 0x00B7 ||
u[0] == '#'))
u = trimU(U(u.begin() + 1, u.end()));
while (!u.empty() && (u.back() == ':' || u.back() == 0xFF1A ||
u.back() == 0x3001 || u.back() == 0x3002 ||
u.back() == '.' || u.back() == '!' ||
u.back() == 0xFF01))
u.pop_back();
return trimU(u);
}

struct PrefixOpt {
size_t used = 0;
int number = 0;
std::string modifier;
};
const std::pair<const char*, const char*> kModifiers[] = {
{"final", "final"}, {"last", "final"}, {"big", "big"}, {"small", "small"},
{"最后", "final"}, {"最後", "final"}, {"最终", "final"}, {"最終", "final"},
{"마지막", "final"}, {"ラスト", "final"}, {"大", "big"}, {"小", "small"},
};
std::vector<PrefixOpt> prefixOptions(const U& u) {
std::vector<PrefixOpt> out;
out.push_back({});
for (auto& m: kModifiers) {
size_t used = 0;
if (!startsWithCps(u, 0, m.first, &used)) continue;
// 英文修饰词后须分隔符或直接接大写别名（FinalChorus 亦认）；
// 单字大/小后须还有内容（避免把「大」本身当修饰吞掉）。
if (used >= u.size()) continue;
size_t p = used;
while (p < u.size() && isSep(u[p])) ++p;
if (p >= u.size()) continue;
out.push_back({p, 0, m.second});
}
// 第X（段）+ 别名：第一主歌 / 第2副歌
if (!u.empty() && u[0] == 0x7B2C) { // 第
int v = 0; size_t used = 0;
if (parseNumberToken(u, 1, false, &v, &used)) {
size_t p = 1 + used;
size_t su = 0;
if (startsWithCps(u, p, "段", &su) || startsWithCps(u, p, "部分", &su))
p += su;
while (p < u.size() && isSep(u[p])) ++p;
if (p < u.size()) out.push_back({p, v, ""});
}
}
// 编号前缀：1st Ending / Second Verse / 2. 主歌（须有分隔或序数后缀，
// 避免把 2절 这类特殊式与歌词数字吞掉；2절 由特殊式先行处理）
{
int v = 0; size_t used = 0;
if (parseNumberToken(u, 0, true, &v, &used) && used < u.size()) {
size_t p = used;
bool sep = false;
while (p < u.size() && isSep(u[p])) { ++p; sep = true;}
// 英文拼写/序数本身即词界；阿拉伯数字须分隔符（1Chorus 不认）
bool wordNum =!(u[0] >= '0' && u[0] <= '9') || sep;
if (wordNum && p < u.size() && p > used - 0 && (sep || used >= 3))
out.push_back({p, v, ""});
}
}
return out;
}

// 尾巴解析：编号/段/重复/修饰 token 串，须消费到行尾。
bool parseTail(const U& u, size_t pos, bool aliasLatinEnd,
int* number, int* repeat, std::string* modifier) {
size_t p = pos;
while (true) {
bool sepSeen = false;
while (p < u.size() && (isSep(u[p]) || u[p] == ':' || u[p] == 0xFF1A)) { ++p; sepSeen = true;}
if (p >= u.size()) return true;
if (isOpenBracket(u[p])) { // （x2）/（两遍）/（最后）
int n0 = *number, r0 = *repeat;
std::string m0 = *modifier;
// 找对应闭括号，内部按尾巴递归解析
size_t close = p + 1;
while (close < u.size() &&!isCloseBracket(u[close])) ++close;
if (close >= u.size()) return false;
U inner(u.begin() + p + 1, u.begin() + close);
if (!parseTail(inner, 0, aliasLatinEnd, number, repeat, modifier)) {
*number = n0; *repeat = r0; *modifier = m0;
return false;
}
p = close + 1;
continue;
}
if (isCloseBracket(u[p])) { ++p; continue;}
size_t used = 0;
// 重复：x2 / ×2 / *2；单独 x 结尾亦作重复标记
if ((u[p] == 'x' || u[p] == 'X' || u[p] == 0x00D7) && p + 1 >= u.size()) {
if (*repeat == 0) *repeat = 2;
++p; continue;
}
if ((u[p] == 'x' || u[p] == 'X' || u[p] == 0x00D7 || u[p] == '*') &&
p + 1 < u.size()) {
size_t q = p + 1;
while (q < u.size() && isWs(u[q])) ++q;
int v = 0; size_t nu = 0;
if (parseNumberToken(u, q, false, &v, &nu) && v > 0) {
*repeat = v; p = q + nu; continue;
}
}
// 重复：重复/重複/Repeat（可带次数）、twice
if (startsWithCps(u, p, "重复", &used) ||
startsWithCps(u, p, "重複", &used) ||
matchAsciiWord(u, p, "repeat", &used)) {
size_t q = p + used;
while (q < u.size() && isSep(u[q])) ++q;
int v = 0; size_t nu = 0;
if (parseNumberToken(u, q, false, &v, &nu) && v > 0) {
q += nu;
size_t su = 0;
if (startsWithCps(u, q, "遍", &su) || startsWithCps(u, q, "次", &su) ||
startsWithCps(u, q, "回", &su))
q += su;
*repeat = v;
} else if (*repeat == 0) {
*repeat = 2;
}
p = q; continue;
}
if (matchAsciiWord(u, p, "twice", &used)) {
*repeat = 2; p += used; continue;
}
// 修饰尾巴：Chorus Final / 副歌最后
bool modHit = false;
for (auto& m: kModifiers) {
if (startsWithCps(u, p, m.first, &used) &&
(p + used >= u.size() || isSep(u[p + used]) ||
isOpenBracket(u[p + used]))) {
*modifier = m.second; p += used; modHit = true; break;
}
}
if (modHit) continue;
// 第X段/第X部分
if (u[p] == 0x7B2C) {
int v = 0; size_t nu = 0;
if (!parseNumberToken(u, p + 1, false, &v, &nu)) return false;
size_t q = p + 1 + nu;
size_t su = 0;
if (startsWithCps(u, q, "段", &su) ||
startsWithCps(u, q, "部分", &su) ||
startsWithCps(u, q, "节", &su) || startsWithCps(u, q, "節", &su))
q += su;
if (*number && *number!= v) return false;
*number = v; p = q; continue;
}
// 编号（可带 遍/次=重复、段/部分/节/番/절 后缀、times）
{
int v = 0; size_t nu = 0;
bool allowRoman = sepSeen ||!aliasLatinEnd;
if (parseNumberToken(u, p, allowRoman, &v, &nu)) {
size_t q = p + nu;
size_t su = 0;
if (q < u.size() && (u[q] == 'x' || u[q] == 'X' || u[q] == 0x00D7) &&
(q + 1 >= u.size() || isSep(u[q + 1]) || isOpenBracket(u[q + 1]))) {
*repeat = v; p = q + 1; continue;  // Chorus 2x
}
if (startsWithCps(u, q, "遍", &su) ||
startsWithCps(u, q, "次", &su) ||
startsWithCps(u, q, "回", &su)) {
*repeat = v; p = q + su; continue;
}
if (matchAsciiWord(u, q, "times", &su) ||
(q < u.size() && isWs(u[q]) &&
matchAsciiWord(u, q + 1, "times", &su))) {
*repeat = v;
p = (q < u.size() && isWs(u[q])? q + 1: q) + su;
continue;
}
if (startsWithCps(u, q, "段", &su) ||
startsWithCps(u, q, "部分", &su) ||
startsWithCps(u, q, "节", &su) ||
startsWithCps(u, q, "節", &su) ||
startsWithCps(u, q, "番", &su) ||
startsWithCps(u, q, "절", &su))
q += su;
if (*number && *number!= v) return false;
*number = v; p = q; continue;
}
}
// 段/部分/节 单独后缀：副歌段 / Chorus Part
if (startsWithCps(u, p, "段", &used) ||
startsWithCps(u, p, "部分", &used) ||
matchAsciiWord(u, p, "part", &used)) {
p += used; continue;
}
// 单字母变体：Verse A / 主歌B（x 已在重复分支处理带数字情形）
if (isLatinLetter(u[p]) &&
(p + 1 >= u.size() || isSep(u[p + 1]) || isOpenBracket(u[p + 1]))) {
int v = int(lowerCp(u[p]) - 'a') + 1;
if (*number && *number!= v) return false;
*number = v; ++p; continue;
}
return false;
}
}

int verseHotKey(int number) {
// 主歌 A、主歌二 S、主歌三 D（真实样件），四起沿键盘行 F/G/H/J/K/L…
static const int kSeq[] = {1, 19, 4, 6, 7, 8, 10, 11, 12, 13,
14, 15, 16, 17, 18, 20, 21, 22, 23, 24, 25, 26};
if (number <= 1) return 1;
if (number - 1 < int(sizeof(kSeq) / sizeof(kSeq[0]))) return kSeq[number - 1];
return 0;
}
int hotKeyFor(const ClassDef& cls, int number, int hotKeyOverride) {
if (hotKeyOverride) return hotKeyOverride;
if (std::string(cls.id) == "verse") return verseHotKey(number);
return cls.hotKey;
}
SectionLabelInfo makeInfo(const ClassDef& cls, const AliasDef& al,
const std::string& normalized, int number,
int repeat, const std::string& modifier,
int hotKeyOverride = 0) {
SectionLabelInfo info;
info.found = true;
info.normalized = normalized;
info.classId = cls.id;
info.lang = al.lang;
info.number = number;
info.repeat = repeat;
info.modifier = modifier;
if (info.modifier.empty() && (al.flags & kFinal)) info.modifier = "final";
if (info.modifier.empty() && (al.flags & kBig)) info.modifier = "big";
info.hotKey = hotKeyFor(cls, number, hotKeyOverride);
info.r = cls.r; info.g = cls.g; info.b = cls.b;
return info;
}
const ClassDef* classById(const char* id) {
for (auto& c: kSectionClasses)
if (std::string(c.id) == id) return &c;
return nullptr;
}
// 别名预解码 + 首码点索引（isLabelLine 逐行调用，免每行扫全表解码）
struct CachedAlias { const ClassDef* cls; const AliasDef* al; U alias; };
const std::vector<CachedAlias>& aliasCache() {
static const std::vector<CachedAlias> cache = [] {
std::vector<CachedAlias> v;
for (auto& cls : kSectionClasses)
for (auto& al : cls.aliases) v.push_back({&cls, &al, normU(al.alias)});
return v;
}();
return cache;
}
const std::unordered_map<char32_t, std::vector<int>>& aliasFirstIndex() {
static const std::unordered_map<char32_t, std::vector<int>> idx = [] {
std::unordered_map<char32_t, std::vector<int>> m;
auto& cache = aliasCache();
for (int i = 0; i < int(cache.size()); ++i)
if (!cache[i].alias.empty()) m[lowerCp(cache[i].alias[0])].push_back(i);
return m;
}();
return idx;
}

// 特殊式：2절（韩主歌）/ 1番（日主歌）/ A段·B段（通用段，键=字母）/
// 第一段·1段（通用段）。命中后尾巴仍可带 x2 等。
bool classifySpecial(const U& u, const std::string& normalized,
SectionLabelInfo* out) {
// A段 / B部分
if (u.size() >= 2 && isLatinLetter(u[0])) {
size_t used = 0;
if (startsWithCps(u, 1, "段", &used) ||
startsWithCps(u, 1, "部分", &used)) {
int letter = int(lowerCp(u[0]) - 'a') + 1;
int number = letter, repeat = 0;
std::string modifier;
if (!parseTail(u, 1 + used, false, &number, &repeat, &modifier))
return false;
const ClassDef* cls = classById("section");
*out = makeInfo(*cls, {"段落", "zh", 0}, normalized, letter, repeat,
modifier, letter);
return true;
}
}
int v = 0; size_t used = 0;
size_t p = 0;
bool di = false;
if (!u.empty() && u[0] == 0x7B2C) { di = true; p = 1;} // 第
if (!parseNumberToken(u, p, false, &v, &used) || v <= 0) return false;
size_t q = p + used;
size_t su = 0;
const ClassDef* cls = nullptr;
const char* lang = "zh";
int hotOverride = 0;
if (!di && startsWithCps(u, q, "절", &su)) {
cls = classById("verse"); lang = "ko";
} else if (!di && startsWithCps(u, q, "番", &su)) {
cls = classById("verse"); lang = "ja";
} else if (startsWithCps(u, q, "段", &su) ||
startsWithCps(u, q, "部分", &su)) {
cls = classById("section");
} else {
return false;
}
int number = v, repeat = 0;
std::string modifier;
if (!parseTail(u, q + su, false, &number, &repeat, &modifier))
return false;
*out = makeInfo(*cls, {"", lang, 0}, normalized, v, repeat, modifier,
hotOverride);
return true;
}
} // namespace

const std::vector<SectionAlias>& sectionAliases() {
static const std::vector<SectionAlias> flat = [] {
std::vector<SectionAlias> v;
for (auto& cls: kSectionClasses)
for (auto& al: cls.aliases) {
SectionAlias sa;
sa.alias = al.alias;
sa.classId = cls.id;
sa.lang = al.lang;
sa.hotKey = cls.hotKey;
sa.r = cls.r; sa.g = cls.g; sa.b = cls.b;
sa.flags = al.flags;
v.push_back(std::move(sa));
}
return v;
}();
return flat;
}

SectionLabelInfo classifySectionLabel(const std::string& line) {
U rawTrim = trimU(normU(line));
bool decorated = !rawTrim.empty() &&
(isOpenBracket(rawTrim[0]) || rawTrim.back() == ':' ||
rawTrim.back() == 0xFF1A);
U u = stripDecorU(line);
if (u.empty() || u.size() > 40) return {};
std::string normalized = encodeUtf8(stripDecorU(line, false));
SectionLabelInfo special;
if (classifySpecial(u, normalized, &special)) return special;
// 候选评分：别名越长越优先（后副歌>副歌、预副歌>副歌、小副歌>副歌），
// 同长取前缀修饰更长者（最后副歌的 final 前缀）。
SectionLabelInfo best;
size_t bestAliasLen = 0, bestPrefixLen = 0;
auto prefixes = prefixOptions(u);
auto& cache = aliasCache();
auto& index = aliasFirstIndex();
for (auto& pre : prefixes) {
if (pre.used >= u.size()) continue;
auto it = index.find(lowerCp(u[pre.used]));
if (it == index.end()) continue;
for (int idx : it->second) {
auto& ca = cache[idx];
// Amen/阿们/Alleluia/Selah/Gloria 是歌词常用词：只认括号/冒号装饰式，
// 裸行当歌词（尾句下单独「阿们」不上屏回归，test_main 实证）
if ((ca.al->flags & kBracket) && !decorated) continue;
size_t used = 0;
if (!matchAliasAt(u, pre.used, ca.alias, &used)) continue;
int number = pre.number, repeat = 0;
std::string modifier = pre.modifier;
bool latinEnd = !ca.alias.empty() && isLatinLetter(ca.alias.back());
if (!parseTail(u, pre.used + used, latinEnd, &number, &repeat, &modifier))
continue;
if (ca.alias.size() > bestAliasLen ||
(ca.alias.size() == bestAliasLen && pre.used > bestPrefixLen)) {
best = makeInfo(*ca.cls, *ca.al, normalized, number, repeat, modifier);
bestAliasLen = ca.alias.size();
bestPrefixLen = pre.used;
}
}
}
return best;
}

SectionLabelInfo classifySectionMarker(const std::string& text) {
SectionLabelInfo exact = classifySectionLabel(text);
if (exact.found) return exact;
U u = trimU(normU(text));
if (u.empty() || u.size() > 24) return {}; // 旧 markerClass 长上限
auto priority = [](const std::string& id) {
static const char* kOrder[] = {
"postchorus", "prechorus", "chorus", "rap", "verse", "bridge",
"intro", "interlude", "outro", "solo", "instrumental", "ensemble",
"spoken", "liturgy", "doxology", "worship", "improv", "chant",
"declaration", "response", "repeat", "reprise", "modulation",
"breakdown", "build", "drop", "vamp", "turnaround", "section"};
for (int i = 0; i < int(sizeof(kOrder) / sizeof(kOrder[0])); ++i)
if (id == kOrder[i]) return i;
return 99;
};
SectionLabelInfo best;
size_t bestLen = 0;
int bestPri = 99;
size_t bestPos = u.size();
auto& cache = aliasCache();
auto& index = aliasFirstIndex();
for (size_t pos = 0; pos < u.size(); ++pos) {
auto it = index.find(lowerCp(u[pos]));
if (it == index.end()) continue;
for (int idx : it->second) {
auto& ca = cache[idx];
if (!(ca.al->flags & kSub)) continue;
const U& alias = ca.alias;
if (alias.empty() || alias.size() > u.size()) continue;
size_t used = 0;
if (!matchAliasAt(u, pos, alias, &used)) continue;
// 拉丁别名须词界（rap 不命中 grape、tag 类已 exact-only；
// 后接数字/CJK 允许，如 Rap1唱）
if (isLatinLetter(alias[0]) && pos > 0 && isLatinLetter(u[pos - 1]))
continue;
size_t end = pos + used;
if (isLatinLetter(alias.back()) && end < u.size() &&
isLatinLetter(u[end]))
continue;
// 前缀修饰紧贴时计入有效长度：最后副歌唱 -> chorus/final，
// 不被其中包含的后副歌（postchorus）抢走。
size_t effLen = alias.size();
std::string modifier;
for (auto& m: kModifiers) {
U mw = normU(m.first);
if (pos < mw.size()) continue;
size_t mpos = pos - mw.size();
size_t mu = 0;
bool hit = startsWithCps(u, mpos, m.first, &mu) && mu == mw.size();
if (!hit && pos > mw.size() && isSep(u[pos - 1])) {
mpos = pos - 1 - mw.size();
hit = startsWithCps(u, mpos, m.first, &mu) && mu == mw.size();
}
if (hit) {
effLen += mw.size();
modifier = m.second;
break;
}
}
int pri = priority(ca.cls->id);
if (effLen > bestLen ||
(effLen == bestLen &&
(pri < bestPri || (pri == bestPri && pos < bestPos)))) {
int number = 0, repeat = 0;
size_t q = end;
while (q < u.size() && isSep(u[q])) ++q;
int v = 0; size_t nu = 0;
if (parseNumberToken(u, q, false, &v, &nu)) number = v;
best = makeInfo(*ca.cls, *ca.al, encodeUtf8(u), number, repeat, modifier);
bestLen = effLen;
bestPri = pri;
bestPos = pos;
}
}
}
return best;
}

int sectionHotKeyForLabel(const std::string& label) {
SectionLabelInfo info = classifySectionLabel(label);
if (!info.found) info = classifySectionMarker(label);
return info.found? info.hotKey: 0;
}
bool sectionColorForLabel(const std::string& label, double* r, double* g,
double* b) {
SectionLabelInfo info = classifySectionLabel(label);
if (!info.found) info = classifySectionMarker(label);
if (!info.found) return false;
if (r) *r = info.r;
if (g) *g = info.g;
if (b) *b = info.b;
return true;
}
std::vector<SectionLabelClassColor> sectionLabelClassDefaults() {
  // 界面 11 类：前 10 类取单表类色，other 为旧单一背景默认 #335577。
  static const char* kIds[] = {"verse", "prechorus", "chorus",
                               "postchorus", "bridge", "intro",
                               "interlude", "outro", "rap", "solo"};
  std::vector<SectionLabelClassColor> out;
  for (const char* id : kIds) {
    SectionLabelClassColor c;
    c.classId = id;
    for (const auto& cls : kSectionClasses)
      if (std::string(cls.id) == id) { c.r = cls.r; c.g = cls.g; c.b = cls.b; }
    out.push_back(c);
  }
  out.push_back({"other", 0x33 / 255.0, 0x55 / 255.0, 0x77 / 255.0});
  return out;
}
bool resolveSectionLabelColor(
    const std::string& label,
    const std::map<std::string, std::array<double, 3>>& classOverrides,
    double* r, double* g, double* b) {
  SectionLabelInfo info = classifySectionLabel(label);
  if (!info.found) info = classifySectionMarker(label);
  std::array<double, 3> c;
  if (info.found) {
    auto it = classOverrides.find(info.classId);
    c = it != classOverrides.end()
            ? it->second
            : std::array<double, 3>{info.r, info.g, info.b};
    if (info.classId == "verse" && info.number >= 2) {
      const double f = info.number == 2 ? 0.74 : info.number == 3 ? 0.51 : 0.45;
      c = {c[0] * f, c[1] * f, c[2] * f};
    }
  } else {
    auto it = classOverrides.find("other");
    c = it != classOverrides.end()
            ? it->second
            : std::array<double, 3>{0x33 / 255.0, 0x55 / 255.0, 0x77 / 255.0};
  }
  if (r) *r = c[0];
  if (g) *g = c[1];
  if (b) *b = c[2];
  return true;
}
std::array<double, 3> readableLabelTextColor(
    const std::array<double, 3>& bg,
    const std::array<double, 3>& preferred) {
  auto lum = [](const std::array<double, 3>& c) {
    auto lin = [](double v) {
      v = v < 0 ? 0 : v > 1 ? 1 : v;
      return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2]);
  };
  const double lb = lum(bg);
  auto contrast = [&](const std::array<double, 3>& c) {
    const double lc = lum(c);
    const double hi = lb > lc ? lb : lc, lo = lb > lc ? lc : lb;
    return (hi + 0.05) / (lo + 0.05);
  };
  if (contrast(preferred) >= 3.0) return preferred;
  const std::array<double, 3> black{0, 0, 0}, white{1, 1, 1};
  return contrast(black) >= contrast(white) ? black : white;
}
std::string sectionCanonicalLabel(const std::string& classId,
const std::string& lang) {
// canonical 表简体标 "zh"，调用方（界面/导出标签语言）传 "zh-CN"：
// 归一后匹配，否则 zh-CN 落空回退英文（主歌->Verse，批2收口修复）。
const std::string want = (lang == "zh-CN" || lang == "zh-Hans") ? "zh" : lang;
std::string en;
for (auto& sa: sectionAliases()) {
if (sa.classId!= classId ||!(sa.flags & 2)) continue;
if (sa.lang == want) return sa.alias;
if (sa.lang == "en" && en.empty()) en = sa.alias;
}
return en;
}

std::string localizedSectionLabel(const std::string& label,
                                  const std::string& lang) {
if (lang.empty() || label.empty()) return label;
SectionLabelInfo info = classifySectionLabel(label);
if (!info.found) return label;
std::string base;
if (info.classId == "verse" && info.number > 0) {
  if (lang == "zh-CN" || lang == "zh-TW") {
    static const char* cn[] = {"一","二","三","四","五","六","七","八","九","十"};
    base = std::string("主歌") +
           (info.number <= 10 ? cn[info.number - 1]
                              : std::to_string(info.number));
  } else if (lang == "ko") {
    base = std::to_string(info.number) + "절";
  } else if (lang == "ja") {
    base = sectionCanonicalLabel(info.classId, lang) +
           std::to_string(info.number);
  } else {
    base = "Verse " + std::to_string(info.number);
  }
} else {
  base = sectionCanonicalLabel(info.classId, lang);
  if (base.empty()) return label;
  if (info.number > 0 && info.classId != "verse")
    base += (lang == "en" ? " " : "") + std::to_string(info.number);
}
if (info.modifier == "final") {
  if (lang == "en") base = "Final " + base;
  else if (lang == "zh-CN") base = "最后" + base;
  else if (lang == "zh-TW") base = "最後" + base;
  else if (lang == "ja") base = "最終" + base;
  else if (lang == "ko") base = "마지막 " + base;
}
return base;
}

bool hasExportableLyricPages(const std::vector<Page>& pages) {
  for (const auto& page : pages) {
    if (page.isTitlePage) continue;
    for (size_t i = 0; i < page.lines.size(); ++i) {
      // labelAsTag=false 的段落名正文行不算歌词（paginate 标记 -2）。
      if (i < page.sourceSections.size() && page.sourceSections[i] == -2)
        continue;
      if (!trim(page.lines[i]).empty()) return true;
    }
  }
  return false;
}
bool isSectionLabel(const std::string& line, std::string* normalized) {
SectionLabelInfo info = classifySectionLabel(line);
if (!info.found) return false;
if (normalized) *normalized = info.normalized;
return true;
}

Song parsePlainText(const std::string& text) {
Song song;
Section cur;
bool haveCur = false;
auto flush = [&] {
if (haveCur && (!cur.lines.empty() ||!cur.name.empty()))
song.sections.push_back(cur);
cur = Section{};
haveCur = false;
};
size_t pos = 0;
while (pos <= text.size()) {
size_t nl = text.find('\n', pos);
std::string raw =
text.substr(pos, nl == std::string::npos? std::string::npos
: nl - pos);
pos = (nl == std::string::npos)? text.size() + 1: nl + 1;
std::string line = trim(raw);
if (line.empty()) { flush(); continue;}
std::string label;
if (isSectionLabel(line, &label)) {
flush();
cur.name = label; // 段落名只进分组名，不进歌词行（不上屏）
haveCur = true;
continue;
}
// 行首括号标记 + 歌词：歌词… -> 段落名拆出，歌词上屏。
{
U u = normU(line);
if (!u.empty() && isOpenBracket(u[0])) {
size_t close = 1;
while (close < u.size() &&!isCloseBracket(u[close])) ++close;
if (close < u.size() && close + 1 < u.size()) {
std::string inner =
encodeUtf8(U(u.begin() + 1, u.begin() + close));
std::string rest =
trim(encodeUtf8(U(u.begin() + close + 1, u.end())));
std::string innerLabel;
if (!rest.empty() && isSectionLabel(inner, &innerLabel)) {
flush();
cur.name = innerLabel;
haveCur = true;
cur.lines.push_back({rest});
continue;
}
}
}
}
if (!haveCur) { cur = Section{}; haveCur = true;}
cur.lines.push_back({line});
}
flush();
return song;
}
} // namespace lyriccore
