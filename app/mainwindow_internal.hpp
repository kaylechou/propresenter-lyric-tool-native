#pragma once
// mainwindow 内部头（补丁 C，2026-12-16）：只给 app/mainwindow_*.cpp 用，
// 不进公开接口。模块文件划分（同一 MainWindow 类分文件实现，行为不变）：
//   mainwindow.cpp            外壳：导航/页栈/菜单/状态栏/界面主题/缩放
//   mainwindow_import.cpp     导入页 + 清理分页主链路 + 导出 txt/pro/pptx
//                             + 全网搜索/OCR 状态（按钮在导入页）
//   mainwindow_proof.cpp      校对页（六开关+三入口）
//   mainwindow_split.cpp      拆页页 + repaginate
//   mainwindow_font.cpp       字体页（字体/字号/颜色/粗斜/对齐/行距）
//   mainwindow_para.cpp       段落页 + 逐段/逐句/逐字/歌名歌手逐字格式
//   mainwindow_style.cpp      样式页（主题/装饰/.proTheme/样式模板）
//   mainwindow_translate.cpp  翻译·拼音页 + 翻译客户端接线
//   mainwindow_preview.cpp    分页预览页 + 预览刷新/整块入画布校验文案
//   mainwindow_library.cpp    歌库页（分类/搜索/编辑/文件夹导出）
//   mainwindow_i18n.cpp       五语文案绑定/状态文案来源/切语言
//   mainwindow_settings.cpp   设置持久化（QSettings+本地 JSON）
//   mainwindow_services.cpp   帮助菜单更新检查（异步）/意见反馈对话框
// 共享状态集中在 mainwindow.hpp（按模块分组注释）；模块文件之间只经
// MainWindow 公开/私有方法接口互调（如 refreshPreview/repaginate/
// refreshLibraryUi/showStatusKey），不直接碰别模块的控件成员——
// 例外是既有跨页读开关（pinyinCheck_/englishCheck_ 等），拆分前即如此，
// 本次不改口径，后续拆页面类时再收。
#include "mainwindow.hpp"
#include "network_watch.hpp"
#include <QFile>
#include <QString>
#include <vector>

namespace mwdetail {
// 导出写盘统一口径（原 4 处重复的 open/write 块）：
// 0=成功，1=打不开（cannotWrite），2=写失败（writeFailed）。
// 调用方按原 key 报文案，行为与拆分前一致。
inline int writeFileBytes(const QString& path, const void* data, qint64 size) {
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 1;
  // 复审计 G41：短写（write 返回 <size，如磁盘满）此前只查 <0，
  // 半截文件被报成功。循环写完 + flush/close 错误一律报写失败；
  // 调用方多写 .part 后改名，失败不冒充完整导出。
  const char* cur = reinterpret_cast<const char*>(data);
  qint64 left = size;
  while (left > 0) {
    const qint64 n = f.write(cur, left);
    if (n <= 0) return 2;
    cur += n;
    left -= n;
  }
  if (!f.flush()) return 2;
  f.close();
  return f.error() == QFileDevice::NoError ? 0 : 2;
}
// 批3-A 导出取消安全落盘：先写 <path>.part，确认未取消后再改名
// 覆盖目标；取消/失败只删 .part，原文件不被截断冒充新导出。
inline QString exportPartPath(const QString& path) {
  return path + QStringLiteral(".part");
}
inline int renameExportPart(const QString& path) {
  const QString part = exportPartPath(path);
  if (QFile::exists(path) && !QFile::remove(path)) {
    QFile::remove(part);
    return 2;
  }
  if (!QFile::rename(part, path)) {
    QFile::remove(part);
    return 2;
  }
  return 0;
}
// ---- 批3-D：中央库同步状态/查重 + 译文落盘（实现 mainwindow_040.cpp）----
// 中央同步状态多槽：按歌内容哈希存多条（central-sync.json），换歌不再
// 失效；旧单槽 tqQtCentralLastHash 只读迁移判定，不再写入。
QString centralSongHash(const QString& title, const QString& artist,
                        const QString& lyrics);
// 标题/歌手归一化：繁转简、你->祢、去空白与标点，供查重比对。
QString normalizeCentralName(const QString& s);
bool centralMarkSynced(const QString& settingsDir, const QString& title,
                       const QString& artist, const QString& lyrics);
bool centralIsSynced(const QString& settingsDir, const QString& title,
                     const QString& artist, const QString& lyrics);
struct CentralExisting {
  QString title;
  QString artist;
  QString lyrics;
  bool fetchOk = false;  // 该条正文是否成功取回
};
enum class CentralDedup {
  NotFound,     // 无同名同歌手条目，可上传新增
  AlreadySame,  // 已有相同歌词，不重复上传
  Conflict,     // 同名同歌手但歌词不同，上传新增一条不覆盖
  CheckFailed,  // 查重搜索/取正文失败：不许上传（防重复污染）
};
// 查完全部同名条目再判定（不因第一条冲突就漏掉后面相同的条目）；
// 歌手两边都非空且归一化不同视为不同歌，不算冲突。
CentralDedup centralDedupDecision(const QString& title,
                                  const QString& artist,
                                  const QString& lyrics,
                                  const std::vector<CentralExisting>& existing,
                                  bool searchOk);
// 译文落盘 sidecar（translations.json）：按歌名+歌手+原文行存译文，
// 重跑清理/存入歌库再载入后按原文行（同文多行按出现序）恢复，
// 不改 core LibSong 结构、不污染歌库 JSON 互通格式。
QString translationsSidecarPath(const QString& settingsDir);
bool persistTranslations(const QString& settingsDir,
                         const lyriccore::Song& song, const QString& lang);
// 只填空译文行，返回填入行数；无匹配/文件损坏返回 0 不抛错。
int applyPersistedTranslations(const QString& settingsDir,
                               lyriccore::Song& song);
}  // namespace mwdetail
