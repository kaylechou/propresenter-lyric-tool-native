#pragma once
#include "lyriccore/library.hpp"
#include <string>
#include <vector>
namespace lyriccore {
// 歌库搜索/分类过滤/文件夹导出计划（对齐 Electron ssSearchSongsUpgraded、
// libFilterByCategory、ebLibFolderPlan）。
// 简繁转换与 Electron wmToTrad/wmToSimp 同序：WM_S2T_PHRASES 短语层
// （717 条，最长优先）+ WM_ST_PAIRS 单字兜底（转繁裸「干」守卫），再与
// OpenCC cn<->tw（台湾口径）两段词表按 wmMergeConvert 合并补齐；
// 数据见 core/src/opencc_data.inc（tools/gen_s2t_table.py 生成，含来源/
// 许可标注）。搜索变体与转简/转繁按钮同走下面两个函数。
// 祢守卫（用户 2026-12-16 决定，覆盖 Electron）：祢繁简一致，
// 转繁不变成禰、转简也不变（Electron OpenCC 会转禰，有意差异）。
std::string toSimplified(const std::string& text);   // 繁->简（短语+OpenCC）
std::string toTraditional(const std::string& text);  // 简->繁（短语+OpenCC）
// 查询变体：[简体, 原文, 繁体] 去重保序（ssSearchVariants）。
std::vector<std::string> searchVariants(const std::string& query);
// 评分搜索：歌名100/歌手85/分类75/额外文本70/歌词50，变体序惩罚 vi*5，
// 同分按 updatedAt 降序；空查询返回全部（原序）。
std::vector<LibSong> searchSongs(const std::vector<LibSong>& songs,
                                 const std::string& query,
                                 const std::vector<CategoryNode>& tree);
// 按分类过滤：含子树；cat 空返回全部；找不到节点按 id 本身匹配。
std::vector<LibSong> filterByCategory(const std::vector<LibSong>& songs,
                                      const std::string& catId,
                                      const std::vector<CategoryNode>& tree);
// 分类树扁平化（id/name/path，path 以 " / " 连接）。
struct FlatCategory { std::string id, name, path; };
std::vector<FlatCategory> flattenCategoryTree(
    const std::vector<CategoryNode>& tree);
// 文件名安全段（ebSafeSegment）：非法字符与控制符换 _，去尾点/空格，
// 空/.. -> 未命名。
std::string safeFileSegment(const std::string& s);
// 歌曲所属分类路径段（ebLibCategoryPaths）：无分类->[[]]（根目录），
// 未知 id 用 id 本身作一段，去重保序。
std::vector<std::vector<std::string>> songCategoryPaths(
    const std::vector<CategoryNode>& tree, const LibSong& song);
struct FolderPlanFile { std::string relPath; std::string songId; };
// 文件夹导出计划（ebLibFolderPlan）：按分类层级 relPath，同名加 (2)(3)。
// fmt: txt/pro/pptx（pro6 不做，传入按 txt 兜底并在调用方提示）。
std::vector<FolderPlanFile> libraryFolderPlan(const Library& lib,
                                              const std::string& fmt);
std::string folderExtForFormat(const std::string& fmt);
}  // namespace lyriccore
