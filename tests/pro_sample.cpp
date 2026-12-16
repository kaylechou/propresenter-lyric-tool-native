#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include <cstdio>
// Sample .pro exercising all four PRO_EXPORT_GAPS items: title-page Fly In
// transition + background-video media reference + corner decorations +
// per-character tone pinyin + English translation lines.
// Verify with: python3 tools/verify_pro.py sample.pro --expect-full
int main(int argc, char** argv) {
  using namespace lyriccore;
  Song song;
  song.title = "祢使一切都更新";
  song.titleTranslation = "You Make All Things New";
  song.artist = "约书亚乐团";
  song.artistTranslation = "Joshua Band";
  song.sections = {
    {"主歌一", {
      {"当我睁开我双眼", "When I open up my eyes"},
      {"祢的复活盼望在我里面", "Your resurrection hope is in me"},
    }},
    {"副歌", {
      {"祢使一切都更新", "You make all things new"},
      {"祢使一切都更新了 是新的", "You make all things new, brand new"},
    }},
  };
  ProOptions opt;
  opt.withPinyin = true;       // 带调（pinyinWithTone 默认 true）
  opt.withEnglish = true;
  opt.transition = TransitionKind::FlyIn;
  opt.transitionDuration = 1.0;
  opt.decoration = DecorationKind::Corners;
  MediaRef media;
  media.kind = MediaRef::Kind::Video;
  media.absolutePath = "D:\\Media\\Assets\\background.mp4";
  media.relativePath = "Media/Assets/background.mp4";
  media.durationSec = 10.0;
  media.frameRate = 30.0;
  media.naturalW = 1920; media.naturalH = 1080;
  media.format = "h264";
  media.displayName = "background";
  opt.media = media;
  auto pro = exportPro(song, paginate(song), opt);
  const char* path = argc > 1 ? argv[1] : "sample.pro";
  FILE* f = std::fopen(path, "wb");
  if (!f) return 1;
  std::fwrite(pro.data(), 1, pro.size(), f); std::fclose(f);
  std::printf("wrote %s %zu bytes\n", path, pro.size());
  return 0;
}
