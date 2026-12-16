// 1.0.0 core 测试：.pro 编排（arrangement/selected）+ 时间线
// （timeline duration/loop/timecode/cues_v2）写出与导入闭环。
// 字段依据 presentation.proto 实读 + 21.4.2 真实样件
// （timeline 只有 duration=300、selected 有而 arrangements 无）。
#include <algorithm>
#include <cstdio>
#include <string>
#include "lyriccore/extras040.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

int main() {
  Song song;
  song.title = "编排测试歌";
  Section v; v.name = "主歌";
  v.lines = {Line{"第一行歌词"}, Line{"第二行歌词"}};
  Section c; c.name = "副歌";
  c.lines = {Line{"副歌第一行"}, Line{"副歌第二行"}};
  song.sections = {v, c};
  PaginateOptions po; po.maxLinesPerPage = 1;
  auto pages = paginate(song, po);
  CHECK(pages.size() == 5);  // 歌名 + 主歌2 + 副歌2

  // 默认：单个 Master 编排（歌名/主歌/副歌全部分组）+ selected 指向它；
  // timeline duration=300、无触发点（21.4.2 样件同形）。
  {
    auto imp = parseProImport(exportPro(song, pages, ProOptions{}));
    CHECK(imp.ok);
    CHECK(imp.arrangements.size() == 1);
    CHECK(imp.arrangements[0].name == "Master");
    CHECK(imp.arrangements[0].selected);
    CHECK(imp.selectedArrangementName == "Master");
    CHECK(imp.selectedArrangementUuid == imp.arrangements[0].uuid);
    CHECK(imp.arrangements[0].groupNames ==
          std::vector<std::string>({"歌名", "主歌", "副歌"}));
    CHECK(imp.timeline.present);
    CHECK(imp.timeline.duration == 300);
    CHECK(!imp.timeline.loop);
    CHECK(imp.timeline.cues.empty());
  }

  // 多编排 + 按名选 selected + 分组子集/未知分组跳过；
  // timeline 触发点/loop/timecode 闭环，越界 pageIndex 跳过。
  {
    ProOptions opt;
    ArrangementSettings master;  // 全部分组
    ArrangementSettings shortArr;
    shortArr.name = "简版";
    shortArr.groupNames = {"副歌", "不存在的分组", "歌名"};
    opt.arrangements = {master, shortArr};
    opt.selectedArrangement = "简版";
    opt.timelineDuration = 187.5;
    opt.timelineLoop = true;
    opt.timelineTimecodeEnable = true;
    opt.timelineTimecodeOffset = 2.5;
    opt.timelineCues = {{30.0, 3, ""}, {0.0, 0, "开始"}, {999.0, 99, "越界"}};
    auto imp = parseProImport(exportPro(song, pages, opt));
    CHECK(imp.ok);
    CHECK(imp.arrangements.size() == 2);
    CHECK(!imp.arrangements[0].selected);
    CHECK(imp.arrangements[1].selected);
    CHECK(imp.selectedArrangementName == "简版");
    CHECK(imp.arrangements[1].groupNames ==
          std::vector<std::string>({"副歌", "歌名"}));
    CHECK(imp.timeline.duration == 187.5);
    CHECK(imp.timeline.loop);
    CHECK(imp.timeline.timecodeEnable);
    CHECK(imp.timeline.timecodeOffset == 2.5);
    // 触发点按时间排序、越界跳过、pageIndex 解析回导出 cue 序
    CHECK(imp.timeline.cues.size() == 2);
    CHECK(imp.timeline.cues[0].triggerTime == 0.0);
    CHECK(imp.timeline.cues[0].pageIndex == 0);
    CHECK(imp.timeline.cues[0].name == "开始");
    CHECK(imp.timeline.cues[1].triggerTime == 30.0);
    CHECK(imp.timeline.cues[1].pageIndex == 3);
    CHECK(imp.timeline.cues[1].name == "副歌");  // 空名用分组名
  }

  // 关掉两项 = 旧行为（字段不写，导入如实为空）。
  {
    ProOptions opt;
    opt.writeArrangement = false;
    opt.writeTimeline = false;
    auto imp = parseProImport(exportPro(song, pages, opt));
    CHECK(imp.ok);
    CHECK(imp.arrangements.empty());
    CHECK(imp.selectedArrangementUuid.empty());
    CHECK(!imp.timeline.present);
  }

  std::printf(failures ? "test_100 FAIL %d\n" : "test_100 OK\n", failures);
  return failures ? 1 : 0;
}
