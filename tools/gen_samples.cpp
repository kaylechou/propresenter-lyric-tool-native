// 真机验证样件攒批生成程序（2026-12-16 子任务5）。
// 只调用 core 导出接口，不改 core 业务代码。歌词取 2026-12-15 真实样件
// 《所有的荣耀归于祢》《圣灵请祢来》原文（hidden_files/pro-samples-20261215
// 转储核对），英文取同批中英拼音对照版译文（duizhao-20261215/build.py）。
//
// 可复现命令（在 qt-native/ 下；build-qt 为现有 Qt 构建目录，core 库在其中）：
//   cmake --build build-qt -j4
//   g++ -std=c++17 -O2 -Icore/include tools/gen_samples.cpp
//       build-qt/core/liblyriccore.a -o /tmp/gen_samples
//   /tmp/gen_samples samples
// .pro/.proTheme 注入确定性 UUID，重复生成逐字节一致；.pptx 内含生成时间
// （core zip/docProps 时间戳），内容一致但字节不保证一致。
// 回验命令见 samples/验证清单.md。
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace lyriccore;

static std::string g_outDir = "samples";
static int g_failures = 0;

static std::vector<std::string> fixedUuids(int seed) {
  std::vector<std::string> u;
  for (int i = 0; i < 4000; ++i) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "00000000-0000-4000-8000-%012d",
                  seed * 100000 + i);
    u.emplace_back(buf);
  }
  return u;
}

static void writeSample(const std::string& name,
                        const std::vector<uint8_t>& bytes) {
  const std::string path = g_outDir + "/" + name;
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f || std::fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) {
    std::printf("FAIL write %s\n", path.c_str());
    ++g_failures;
    if (f) std::fclose(f);
    return;
  }
  std::fclose(f);
  std::printf("wrote %s %zu bytes\n", path.c_str(), bytes.size());
}

// 《所有的荣耀归于祢》真实样件歌词（7 cue：歌名+主歌4页+副歌2页）。
static Song songGlory() {
  Song s;
  s.title = "所有的荣耀归于祢";
  s.titleTranslation = "All glory belongs to You";
  s.sections = {
      {"主歌",
       {{"荣耀归于祢", "Glory belongs to You"},
        {"权柄归于祢", "Authority belongs to You"},
        {"羔羊已作王", "The Lamb reigns as King"},
        {"从今时到永远", "From now and forevermore"},
        {"荣耀归于祢", "Glory belongs to You"},
        {"权柄归于祢", "Authority belongs to You"},
        {"愿颂赞永远不停息", "May praise never cease"}}},
      {"副歌",
       {{"所有的荣耀归于祢", "All glory belongs to You"},
        {"万民敬拜祢座前", "All peoples worship before Your throne"},
        {"所有的荣耀归于祢", "All glory belongs to You"},
        {"荣耀 荣耀主耶稣", "Glory, glory to Lord Jesus"}}},
  };
  return s;
}

// 《圣灵请祢来》真实样件歌词（7 cue：歌名+主歌4页+副歌2页；
// 长短行并存，最长行「我尊崇祢荣耀 荣耀」10 字含空格）。
static Song songSpirit() {
  Song s;
  s.title = "圣灵请祢来";
  s.titleTranslation = "Holy Spirit, please come";
  s.sections = {
      {"主歌",
       {{"圣灵请祢来", "Holy Spirit, please come"},
        {"充满在这地", "Fill this place"},
        {"我渴望更认识祢", "I long to know You more"},
        {"更深的经历", "And experience You more deeply"},
        {"圣灵请祢来", "Holy Spirit, please come"},
        {"改变我心意", "Change my heart and mind"},
        {"开我眼睛开我耳", "Open my eyes and my ears"},
        {"让我更多认识祢", "Let me know You more"}}},
      {"副歌",
       {{"我呼求圣洁 圣洁", "I cry out: Holy, holy"},
        {"圣洁归我主", "Holiness belongs to my Lord"},
        {"我尊崇祢荣耀 荣耀", "I honor Your glory, glory"},
        {"荣耀归我主", "Glory belongs to my Lord"}}},
  };
  return s;
}

static ProOptions basePro(DecorationKind deco, double zh) {
  ProOptions o;
  o.canvasW = 1280;  // 教会输出屏（画布随输出屏幕，这批 1280x720）
  o.canvasH = 720;
  o.decoration = deco;
  o.baseZhSizeAt720 = zh;
  o.withPinyin = true;
  o.pinyinWithTone = true;
  o.withEnglish = true;
  return o;
}

int main(int argc, char** argv) {
  if (argc > 1) g_outDir = argv[1];
  const Song glory = songGlory();
  const Song spirit = songSpirit();
  const auto gloryPages = paginate(glory);
  const auto spiritPages = paginate(spirit);
  std::printf("glory pages=%zu spirit pages=%zu\n", gloryPages.size(),
              spiritPages.size());

  // (1) 装饰防溢出两档：四角「」+逐字带调拼音（无英文，隔离字号变量，
  //     与 tests/test_decoration.cpp 防溢出用例同口径）。
  for (double zh : {100.0, 160.0}) {
    ProOptions o = basePro(DecorationKind::Corners, zh);
    o.withEnglish = false;
    char name[128];
    std::snprintf(name, sizeof(name),
                  "01-所有的荣耀归于祢-四角装饰-字号%d.pro", (int)zh);
    if (zh == 160.0)
      std::snprintf(name, sizeof(name),
                    "02-所有的荣耀归于祢-四角装饰-字号%d.pro", (int)zh);
    writeSample(name, exportPro(glory, gloryPages, o, fixedUuids((int)zh)));
  }

  // (2) 歌名页跟随/不跟随整首最长行：圣灵（歌名 5 字 vs 最长行 10 字，
  //     差异最明显）+四角装饰，其余参数两档完全一致。
  {
    ProOptions on = basePro(DecorationKind::Corners, 84);
    on.titleFollowsSongRule = true;
    writeSample("03-圣灵请祢来-歌名页跟随最长行-四角装饰.pro",
                exportPro(spirit, spiritPages, on, fixedUuids(3)));
    ProOptions off = on;
    off.titleFollowsSongRule = false;
    writeSample("04-圣灵请祢来-歌名页不跟随最长行-四角装饰.pro",
                exportPro(spirit, spiritPages, off, fixedUuids(4)));
  }

  // (3) 双直线最长行统一：圣灵多页长短行，默认跟随整首最长行。
  {
    ProOptions o = basePro(DecorationKind::HorizontalLines, 84);
    writeSample("05-圣灵请祢来-双直线最长行统一.pro",
                exportPro(spirit, spiritPages, o, fixedUuids(5)));
  }

  // (4) 逐字拼音带调/不带调：所有的荣耀+四角+英文，仅带调开关不同。
  {
    ProOptions tone = basePro(DecorationKind::Corners, 84);
    tone.pinyinWithTone = true;
    writeSample("06-所有的荣耀归于祢-逐字拼音带调.pro",
                exportPro(glory, gloryPages, tone, fixedUuids(6)));
    ProOptions plain = tone;
    plain.pinyinWithTone = false;
    writeSample("07-所有的荣耀归于祢-逐字拼音不带调.pro",
                exportPro(glory, gloryPages, plain, fixedUuids(7)));
  }

  // (5) 同内容 .pptx：与 06 带调版同歌、同分页、同装饰/拼音/英文设置。
  {
    PptxOptions o;
    o.canvasW = 1280;
    o.canvasH = 720;
    o.decoration = DecorationKind::Corners;
    o.baseZhSizeAt720 = 84;
    o.withPinyin = true;
    o.pinyinWithTone = true;
    o.withEnglish = true;
    for (const auto& p : gloryPages) o.translations.push_back(p.translations);
    writeSample("08-所有的荣耀归于祢-同06带调版.pptx",
                exportPptx(glory, gloryPages, o));
  }

  // (6) .proTheme 各页分别文件：照 app exportProThemeTo 口径——每页一个
  //     .proTheme，生效层文本取该页首行、字体 Microsoft YaHei、字号 84，
  //     画布 1280x720。主题取 gen-frame-line（Full Line Frame，Georgia
  //     为 Windows 自带字体，基准层字体在教会电脑可达）。
  {
    const ThemeStyle* t = themeById("gen-frame-line");
    if (!t) {
      std::printf("FAIL theme gen-frame-line not found\n");
      return 1;
    }
    const char* pageTag[] = {"歌名页", "主歌第1页", "主歌第2页", "主歌第3页",
                             "主歌单行页", "副歌第1页", "副歌第2页"};
    for (size_t i = 0; i < gloryPages.size(); ++i) {
      ProThemeEffectiveStyle eff;
      eff.text = gloryPages[i].lines.empty() ? glory.title
                                            : gloryPages[i].lines[0];
      eff.fontFamily = "Microsoft YaHei";
      eff.size = 84;
      eff.nameSuffix = " p" + std::to_string(i + 1) + " " +
                       (i < 7 ? pageTag[i] : "歌词页");  // 内部名唯一防导入冲突
      char name[192];
      std::snprintf(name, sizeof(name), "09%c-proTheme各页-第%zu页-%s.proTheme",
                    (char)('a' + i), i + 1,
                    i < 7 ? pageTag[i] : "歌词页");
      writeSample(name, exportProTheme(*t, 1280, 720, eff,
                                       fixedUuids(90 + (int)i)));
    }
  }

  if (g_failures) std::printf("GEN FAILED %d\n", g_failures);
  return g_failures ? 1 : 0;
}
