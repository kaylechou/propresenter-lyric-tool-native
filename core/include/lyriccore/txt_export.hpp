#pragma once
#include "lyriccore/model.hpp"
namespace lyriccore {
// H7 定案（2026-11-08 用户定）：每页开头段落名行，只写段落名本身、无冒号；
// 空白页不进导出；无段落名页不加；页间空行分隔；结尾无多余空行。
// .txt 不含尺寸：画布屏幕设置不影响本导出（2026-12-16 画布向导口径）。
// 无有效歌词（净化后为空）返回空串=失败信号，调用方报错且不得
// 覆盖/删除原文件。
std::string exportTxt(const std::vector<Page>& pages,
                      const std::string& labelLang = "");
}
