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
#include <QFile>
#include <QString>

namespace mwdetail {
// 导出写盘统一口径（原 4 处重复的 open/write 块）：
// 0=成功，1=打不开（cannotWrite），2=写失败（writeFailed）。
// 调用方按原 key 报文案，行为与拆分前一致。
inline int writeFileBytes(const QString& path, const void* data, qint64 size) {
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 1;
  if (f.write(reinterpret_cast<const char*>(data), size) < 0) return 2;
  return 0;
}
}  // namespace mwdetail
