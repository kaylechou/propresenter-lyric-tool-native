// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QAction>
#include <QLabel>
#include <QPointer>
#include <QCheckBox>
#include <QClipboard>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QListWidget>
#include <QImage>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QDir>
#include <QTextEdit>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QUrl>
#include <set>
#include <future>
#include <chrono>
#include <QApplication>
#include <QButtonGroup>
#include <QFrame>
#include <QGroupBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include "search_client.hpp"
#include "lyriccore/import.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/txt_export.hpp"

namespace {
// ---- 批1b P0-E：txt 导出保鲜 + 长操作重入守卫 ----
// .pro/.pptx 经 040 applyAdv* 的 ensureFreshPagesForExport 保鲜，
// .txt 不经 applyAdv*、此前直读旧 pages_（改歌词不重跑管线导出
// 旧分页）。此处等价复刻 040 口径：同一脏标记 property
// tqInputDirty040（040 接线置脏/清脏）、同一 inputMatchesSong
// 判定、重跑保全译文、重跑失败清空分页且不写文件（宁可不导出，
// 不静默导出旧歌词）。段落页改名等只改 song_ 不置脏，不误重跑。
constexpr const char* kInputDirtyPropP0E = "tqInputDirty040";
bool inputMatchesSongP0E(QPlainTextEdit* input, QLineEdit* titleEdit,
                         QLineEdit* artistEdit,
                         const lyriccore::Song& song,
                         const lyriccore::CleanOptions& clean) {
  if (!input) return true;
  if (titleEdit &&
      titleEdit->text().toUtf8().toStdString() != song.title)
    return false;
  if (artistEdit &&
      artistEdit->text().toUtf8().toStdString() != song.artist)
    return false;
  const std::string rawText = input->toPlainText().toUtf8().toStdString();
  const std::string cleaned = lyriccore::looksLikeSubtitles(rawText)
      ? lyriccore::organizeLyrics(rawText, clean).text
      : lyriccore::cleanLyrics(rawText, clean);
  const lyriccore::Song parsed = lyriccore::parsePlainText(cleaned);
  if (parsed.sections.size() != song.sections.size()) return false;
  for (size_t i = 0; i < parsed.sections.size(); ++i) {
    const auto& a = parsed.sections[i];
    const auto& b = song.sections[i];
    if (a.name != b.name || a.lines.size() != b.lines.size())
      return false;
    for (size_t j = 0; j < a.lines.size(); ++j)
      if (a.lines[j].text != b.lines[j].text) return false;
  }
  return true;
}
// 返回 false = 输入已改但重跑失败，调用方不得导出（旧分页已清）。
bool ensureFreshPagesForTxtExport(
    MainWindow* self, QPlainTextEdit* input, QLineEdit* titleEdit,
    QLineEdit* artistEdit, const lyriccore::Song& song,
    std::vector<lyriccore::Page>& pages,
    const lyriccore::CleanOptions& clean,
    const std::function<bool()>& runPipeline) {
  if (!self->property(kInputDirtyPropP0E).toBool()) return true;
  if (inputMatchesSongP0E(input, titleEdit, artistEdit, song, clean)) {
    self->setProperty(kInputDirtyPropP0E, false);
    return true;
  }
  struct SavedTr {
    std::string sectionName;
    std::vector<std::string> lines;
    std::vector<std::string> translations;
    bool used = false;
  };
  std::vector<SavedTr> saved;
  for (const auto& pg : pages)
    if (!pg.translations.empty())
      saved.push_back({pg.sectionName, pg.lines, pg.translations, false});
  if (!runPipeline()) {
    pages.clear();  // 与 040 同口径：不许拿旧分页冒充导出
    return false;   // 脏标记保留，修好输入后下次导出再重跑
  }
  for (auto& pg : pages) {
    if (!pg.translations.empty()) continue;
    for (auto& sv : saved) {
      if (!sv.used && sv.sectionName == pg.sectionName &&
          sv.lines == pg.lines) {
        pg.translations = sv.translations;
        sv.used = true;
        break;
      }
    }
  }
  self->setProperty(kInputDirtyPropP0E, false);
  return true;
}

// 长操作重入守卫：同步长操作期间 updateOpProgress/importFile/search
// 会 processEvents 泵送事件，连点导出/管线/导入或关窗可重入同一
// 状态。守卫在入口禁用导出/管线/导入按钮与对应菜单动作、置
// tqShellOpRunning（shell closeEvent 据此拦截关窗），析构按原
// enabled 状态恢复。导出内部直调 runPipeline/applyAdv* 属合法嵌套：
// 调用方先置 tqShellOpNestedAllow，守卫构造时即消费（清掉），
// 故嵌套管线泵事件期间用户再点仍被拦截。搜索暂停/停止不禁用。
constexpr const char* kShellOpRunningProp = "tqShellOpRunning";
constexpr const char* kShellOpNestedAllowProp = "tqShellOpNestedAllow";
struct ShellOpGuard {
  MainWindow* w = nullptr;
  bool owner = false;
  bool blocked = false;
  QList<QPointer<QPushButton>> btns;
  QList<bool> btnPrev;
  QList<QPointer<QAction>> acts;
  QList<bool> actPrev;
  explicit ShellOpGuard(MainWindow* win) : w(win) {
    if (w->property(kShellOpRunningProp).toBool()) {
      if (w->property(kShellOpNestedAllowProp).toBool()) {
        w->setProperty(kShellOpNestedAllowProp, false);  // 消费嵌套许可
        return;  // 合法嵌套：外层守卫已禁用控件，本层不重复
      }
      blocked = true;
      return;
    }
    owner = true;
    w->setProperty(kShellOpRunningProp, true);
    static const char* kBtns[] = {
        "runPipeline", "importFile", "exportTxt", "exportPro",
        "exportPptx", "webSearch", "fromClipboard", "clearInput",
        // 批3-A：底部导出栏与翻译按钮同禁（此前长操作期间可连点
        // 底部导出重入，审计 L2）；搜索暂停/停止不在此列。
        "exportBarCopy", "exportBarTxt", "exportBarPro",
        "exportBarPptx", "exportBarProTheme", "translateBtn"};
    for (const char* name : kBtns) {
      if (auto* b = w->findChild<QPushButton*>(QLatin1String(name))) {
        btns << QPointer<QPushButton>(b);
        btnPrev << b->isEnabled();
        b->setEnabled(false);
      }
    }
    static const char* kActs[] = {
        "menuImport",    "menuImportPro",  "menuImportProTheme",
        "menuExportTxt", "menuExportPro",  "menuExportPptx",
        "menuExportProTheme", "menuExportProBundle", "menuPrint",
        "menuQuit",      "menuRunPipeline", "menuCopyPaged"};
    for (const char* name : kActs) {
      if (auto* a = w->findChild<QAction*>(QLatin1String(name))) {
        acts << QPointer<QAction>(a);
        actPrev << a->isEnabled();
        a->setEnabled(false);
      }
    }
  }
  ~ShellOpGuard() {
    if (!owner) return;
    // 只恢复仍被本守卫禁用的控件：异步操作（翻译）完成时自行
    // 重新启用的按钮不被旧 prev 值打回禁用。
    for (int i = 0; i < btns.size(); ++i)
      if (btns[i] && !btns[i]->isEnabled()) btns[i]->setEnabled(btnPrev[i]);
    for (int i = 0; i < acts.size(); ++i)
      if (acts[i] && !acts[i]->isEnabled()) acts[i]->setEnabled(actPrev[i]);
    w->setProperty(kShellOpRunningProp, false);
    w->setProperty(kShellOpNestedAllowProp, false);
  }
  ShellOpGuard(const ShellOpGuard&) = delete;
  ShellOpGuard& operator=(const ShellOpGuard&) = delete;
};
// 导出内部合法嵌套跑管线（见 ShellOpGuard 注释）。
bool runPipelineNestedP0E(MainWindow* w) {
  w->setProperty(kShellOpNestedAllowProp, true);
  const bool ok = w->runPipeline();
  w->setProperty(kShellOpNestedAllowProp, false);
  return ok;
}

// 批2-B 三段切换：搜索/导入/填入完成后自动切到对应段，用户不用
// 自己找结果在哪一段（控件按 objectName 找，不新增成员）。
void showImportSegment(MainWindow* w, int idx) {
  static const char* kSegNames[3] = {"importSegPaste", "importSegSheet",
                                     "importSegSearch"};
  if (idx < 0 || idx > 2) return;
  if (auto* seg = w->findChild<QPushButton*>(QLatin1String(kSegNames[idx])))
    seg->click();  // 选中态与 segStack 同步（builder 内接线）
  else if (auto* st =
               w->findChild<QStackedWidget*>(QStringLiteral("importSegStack")))
    st->setCurrentIndex(idx);
  // 切段后滚回顶部：填入/导入/搜索完成时用户直接看到对应段内容，
  // 不停留在上一段的滚动位置（A路审计 A43 双击无响应根因）。
  if (auto* scroll =
          w->findChild<QScrollArea*>(QStringLiteral("importScroll")))
    if (auto* bar = scroll->verticalScrollBar()) bar->setValue(0);
}

// ---- 批3-C：搜索收尾共享逻辑（runSearch/resumeSearch 同一份，
// 修审计 S6 两处复制实现结果不一致）----
// 垃圾过滤 -> 额外来源（逐来源状态）-> 自动抓正文（同域失败试
// 下一条、视频站跳过、凑满 4 份停、可取消）-> 共识重算。
// 只推荐不覆盖：本函数只动 outcome 候选与推荐副本，不碰输入框。
void appendSearchStatusLine(QStringList& statuses, const QString& line) {
  statuses << line;
  // 状态行封顶（审计 S11）：变体轮/多来源会无限追加，折叠旧行。
  constexpr int kMaxStatusLines = 40;
  if (statuses.size() > kMaxStatusLines) {
    const int folded = statuses.size() - kMaxStatusLines + 1;
    QStringList kept;
    kept << QStringLiteral("…前 %1 条来源状态已折叠").arg(folded);
    kept += statuses.mid(folded);
    statuses = kept;
  }
}
struct SearchCompletionHooks {
  std::function<void(const QString&)> appendStatus;
  std::function<void(const QString&, int, int)> progress;
  std::function<QString(const QString&)> tr;
  std::function<QString(const QString&, const QString&, const QString&, int,
                        bool, bool)>
      bodyLine;
};
struct SearchCompletionResult {
  QString summary;
  QString bodyError;
  int pendingLoginIdx = -1;
  QString pendingLoginUrl;
  QString pendingLoginName;
  bool cancelled = false;
};
SearchCompletionResult completeSearchOutcome(
    SearchNetClient* net, bool extraEnabled,
    const lyriccore::SearchQuery& query, lyriccore::SearchOutcome& outcome,
    lyriccore::SearchConsensusSession& session,
    const SearchCompletionHooks& hooks) {
  SearchCompletionResult res;
  // 垃圾过滤（core 相关性之外的首页/词典/合集/列表页）。
  {
    int junk = 0;
    outcome.candidates =
        SearchNetClient::filterJunkCandidates(outcome.candidates, &junk);
    if (junk > 0) {
      outcome.filteredCandidates += junk;
      hooks.appendStatus(
          QStringLiteral("已过滤垃圾结果 %1 条（搜索引擎首页/词典/百科/合集页等）")
              .arg(junk));
    }
  }
  // 额外来源：完成一个来源即报一行状态（成功/无结果/超时/验证码/
  // 失败原因/未查询原因），不再静默（审计 S9）。
  if (extraEnabled && net) {
    int doneSources = 0;
    hooks.progress(hooks.tr(QStringLiteral("qt.progressExtraSources")), 0, 3);
    auto extra = net->fetchExtraSourcesDetailed(
        query, [&](const SearchNetClient::SourceStatus& st) {
          ++doneSources;
          hooks.appendStatus(SearchNetClient::sourceStatusLine(st));
          hooks.progress(hooks.tr(QStringLiteral("qt.progressExtraSources")),
                         doneSources, 3);
        });
    for (auto& c : extra.candidates) outcome.candidates.push_back(std::move(c));
    if (extra.cancelled) res.cancelled = true;
  }
  // 自动抓正文：相关候选前 8 次尝试、凑满 4 份正文停；同域名
  // 成功后不再抓（保独立来源），失败可试同站下一条（最多 2 次）。
  QString pendingCandidateUrl;
  if (net && !res.cancelled) {
    int textCount = 0;
    int eligible = 0;
    for (const auto& c : outcome.candidates) {
      if (!c.text.empty()) ++textCount;
      else if (c.needsFetch) ++eligible;
    }
    const int planned = qMin(8, eligible);
    int attempted = 0, fetched = 0;
    std::set<QString> hostSucceeded;
    std::map<QString, int> hostAttempts;
    for (int i = 0; i < (int)outcome.candidates.size() && attempted < 8 &&
                    textCount < 4;
         ++i) {
      if (net->cancelRequested()) {
        res.cancelled = true;
        hooks.appendStatus(QStringLiteral("自动抓正文已取消，保留已到结果"));
        break;
      }
      auto& c = outcome.candidates[(size_t)i];
      if (!c.text.empty() || !c.needsFetch) continue;
      const QString host = QUrl(QString::fromUtf8(c.url)).host().toLower();
      if (host.contains(QStringLiteral("youtube")) ||
          host.contains(QStringLiteral("bilibili")) ||
          host.contains(QStringLiteral("vimeo")))
        continue;  // 视频站无歌词正文，自动抓取跳过（手动仍可点）
      if (!host.isEmpty() &&
          (hostSucceeded.count(host) || hostAttempts[host] >= 2))
        continue;
      if (!host.isEmpty()) ++hostAttempts[host];
      ++attempted;
      hooks.progress(
          hooks.tr(QStringLiteral("qt.progressFetchingBody"))
              .arg(attempted)
              .arg(qMax(planned, 1))
              .arg(QString::fromUtf8(c.title)),
          attempted, qMax(planned, 1));
      auto r = net->fetchCandidateBody(
          c, QString::fromUtf8(query.title),
          QString::fromUtf8(query.artist));
      QString line = hooks.bodyLine(
          QString::fromUtf8(c.source), r.host, r.failureKind, r.statusCode,
          r.ok && !r.text.trimmed().isEmpty(), r.needsLogin);
      if (!r.detail.isEmpty() && !r.ok)
        line += QStringLiteral("（%1）").arg(r.detail);
      hooks.appendStatus(line);
      if (r.cancelled) {
        res.cancelled = true;
        break;
      }
      if (r.ok && !r.text.trimmed().isEmpty()) {
        c.text = r.text.toUtf8().toStdString();
        c.needsFetch = false;
        ++fetched;
        ++textCount;
        if (!host.isEmpty()) hostSucceeded.insert(host);
      } else if (r.needsLogin && res.pendingLoginIdx < 0) {
        res.pendingLoginIdx = i;
        res.pendingLoginUrl = r.loginUrl;
        res.pendingLoginName = r.loginName;
        pendingCandidateUrl = QString::fromUtf8(c.url);
        res.bodyError = r.error;
      } else if (!r.error.isEmpty() && res.bodyError.isEmpty()) {
        res.bodyError = r.error;
      }
    }
    if (attempted > 0)
      res.summary = hooks.tr(QStringLiteral("qt.progressFetchSummary"))
                        .arg(fetched)
                        .arg(attempted) +
                    (fetched < attempted
                         ? hooks.tr(QStringLiteral("qt.progressFetchPartial"))
                         : QString());
  }
  if (outcome.filteredCandidates > 0)
    res.summary +=
        (res.summary.isEmpty() ? QString() : QStringLiteral("；")) +
        hooks.tr(QStringLiteral("qt.progressFiltered"))
            .arg(outcome.filteredCandidates);
  if (outcome.variantRounds > 0)
    res.summary +=
        (res.summary.isEmpty() ? QString() : QStringLiteral("；")) +
        hooks.tr(QStringLiteral("qt.progressVariantRounds"))
            .arg(outcome.variantRounds);
  if (res.cancelled)
    res.summary +=
        (res.summary.isEmpty() ? QString() : QStringLiteral("；")) +
        QStringLiteral("已取消，保留已到结果");
  // 共识会话：全部候选入池重算（取消时也算已到部分，只推荐）。
  hooks.progress(hooks.tr(QStringLiteral("qt.progressComparing")), -1, 0);
  session.reset();
  auto delta = session.addCandidates(outcome.candidates);
  outcome.candidates = session.candidates();
  outcome.comparison = delta.comparison;
  outcome.restrictedHint = lyriccore::shouldShowSearchRestrictedHint(
      outcome.candidates.size(), outcome.anyEngineRestricted);
  if (res.pendingLoginIdx >= 0 && !pendingCandidateUrl.isEmpty()) {
    int found = -1;
    for (int i = 0; i < (int)outcome.candidates.size(); ++i)
      if (QString::fromUtf8(outcome.candidates[(size_t)i].url) ==
          pendingCandidateUrl)
        found = i;
    res.pendingLoginIdx = found;
  }
  return res;
}
}  // namespace


QWidget* MainWindow::buildImportPage(QWidget* stack) {
// 导入页（批2-B 对齐网页版三段）：歌曲信息常驻顶部；粘贴歌词文本 /
// 歌谱图片·PDF / 全网搜索三段切换互斥（与网页版 tabPaste/tabSheet/
// tabSearch 同结构）；分页选项与导出常驻底部栏，任何一段都能导出。
// 全部既有控件 objectName/连接不变（❓与五语重译按名绑定）；新增
// 分段按钮/分组/标签 objectName 见汇报待注册清单。整页套滚动区，
// 小窗口不压缩截断（审计 B18/B34）。
auto* scroll = new QScrollArea(stack);
scroll->setObjectName("importScroll");
scroll->setWidgetResizable(true);
scroll->setFrameShape(QFrame::NoFrame);
auto* importPage = new QWidget(scroll);
importPage->setObjectName("importPage");
auto* il = new QVBoxLayout(importPage);
il->setContentsMargins(10, 8, 10, 8);
il->setSpacing(8);

// ---- 歌曲信息（歌名/歌手带标签；搜索与导出共用）----
titleEdit_ = new QLineEdit(importPage); titleEdit_->setObjectName("titleEdit");
titleEdit_->setPlaceholderText(QStringLiteral("歌名"));
artistEdit_ = new QLineEdit(importPage); artistEdit_->setObjectName("artistEdit");
artistEdit_->setPlaceholderText(QStringLiteral("歌手"));
auto* songGroup = new QGroupBox(QStringLiteral("歌曲信息"), importPage);
songGroup->setObjectName("importSongGroup");
auto* songRow = new QHBoxLayout(songGroup);
songRow->setSpacing(8);
auto* titleLabel = new QLabel(QStringLiteral("歌名"), importPage);
titleLabel->setObjectName("importTitleLabel");
auto* artistLabel = new QLabel(QStringLiteral("歌手"), importPage);
artistLabel->setObjectName("importArtistLabel");
titleLabel->setBuddy(titleEdit_);
artistLabel->setBuddy(artistEdit_);
songRow->addWidget(titleLabel); songRow->addWidget(titleEdit_, 2);
songRow->addWidget(artistLabel); songRow->addWidget(artistEdit_, 1);
il->addWidget(songGroup);

// ---- 三段切换（网页版 .seg 分段控件形态：胶囊、选中渐变）----
auto* segRow = new QHBoxLayout();
segRow->setSpacing(8);
auto* segGroup = new QButtonGroup(importPage);
segGroup->setExclusive(true);
auto* segStack = new QStackedWidget(importPage);
segStack->setObjectName("importSegStack");
const struct { const char* name; const char* text; } kSegs[3] = {
    {"importSegPaste", "粘贴歌词文本"},
    {"importSegSheet", "歌谱图片 / PDF"},
    {"importSegSearch", "全网搜索"}};
for (int i = 0; i < 3; ++i) {
  auto* seg = new QPushButton(QString::fromUtf8(kSegs[i].text), importPage);
  seg->setObjectName(QLatin1String(kSegs[i].name));
  seg->setProperty("class", "modtab");
  seg->setCheckable(true);
  seg->setMinimumHeight(38);
  seg->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  if (i == 0) seg->setChecked(true);
  segGroup->addButton(seg, i);
  segRow->addWidget(seg, 1);
  connect(seg, &QPushButton::clicked, segStack,
          [segStack, i] { segStack->setCurrentIndex(i); });
}
il->addLayout(segRow);

// ---- 第一段：粘贴歌词文本 ----
auto* pastePanel = new QWidget(segStack);
pastePanel->setObjectName("importPastePanel");
auto* pasteLayout = new QVBoxLayout(pastePanel);
pasteLayout->setContentsMargins(2, 4, 2, 2);
pasteLayout->setSpacing(8);
auto* pasteHint = new QLabel(
    QStringLiteral("把现成的歌词粘贴到下面，一行一句，段落间空一行，"
                   "段落名单独一行；字幕文件打开或粘贴后点「清理并分页"
                   "预览」，自动去时间轴、整理段落。"),
    pastePanel);
pasteHint->setObjectName("importPasteHint");
pasteHint->setWordWrap(true);
pasteLayout->addWidget(pasteHint);
input_ = new QPlainTextEdit(pastePanel); input_->setObjectName("lyricInput");
input_->setPlaceholderText(QStringLiteral("粘贴歌词…"));
// 垂直 Ignored：高度由布局 stretch 分配，不让 sizeHint 把滚动区
// 内容撑过视口（底部栏被挤到折叠线下）。
input_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
pasteLayout->addWidget(input_, 1);
auto* runBtn = new QPushButton(QStringLiteral("清理并分页预览"), pastePanel);
runBtn->setObjectName("runPipeline");
runBtn->setProperty("class", "primary");
connect(runBtn, &QPushButton::clicked, this, [this] { runPipeline(); });
auto* clipBtn = new QPushButton(QStringLiteral("从剪贴板粘贴"), pastePanel);
clipBtn->setObjectName("fromClipboard");
connect(clipBtn, &QPushButton::clicked, this, [this]{
  // 批4-A/E07 剪贴板覆盖非空输入先确认。
  if (!input_->toPlainText().trimmed().isEmpty() &&
      !confirmDestructive(uiTr(QStringLiteral("qt.confirmOverwriteInput"))))
    return;
  input_->setPlainText(QGuiApplication::clipboard()->text());
  // 整份替换：旧歌分页/预览/段落一并清，不残留上一首（A路审计）
  song_ = lyriccore::Song{}; pages_.clear();
  refreshPreview(); refreshSectionList(); refreshSplitPreview();
  refreshControlStates(); });
auto* importBtn = new QPushButton(QStringLiteral("打开歌词 / 字幕文件"), pastePanel);
importBtn->setObjectName("importFile");
connect(importBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.importLyricsFile")), QString(),
      uiTr(QStringLiteral("qt.filterLyrics")));
  if (!path.isEmpty()) importFile(path);
});
auto* clearBtn = new QPushButton(QStringLiteral("清空"), pastePanel);
clearBtn->setObjectName("clearInput");
connect(clearBtn, &QPushButton::clicked, this, [this]{
  if (!input_->toPlainText().trimmed().isEmpty() &&
      !confirmDestructive(uiTr(QStringLiteral("qt.confirmClearInput"))))
    return;
  input_->clear(); song_ = lyriccore::Song{}; pages_.clear();
  refreshPreview(); refreshSectionList(); refreshSplitPreview();
  refreshControlStates(); });
auto* pasteBar = new QHBoxLayout();
pasteBar->setSpacing(8);
pasteBar->addWidget(runBtn); pasteBar->addWidget(clipBtn);
pasteBar->addWidget(importBtn); pasteBar->addWidget(clearBtn);
pasteBar->addStretch();
pasteLayout->addLayout(pasteBar);
segStack->addWidget(pastePanel);

// ---- 第二段：歌谱图片 / PDF（只取歌词，OCR 识别）----
auto* sheetPanel = new QWidget(segStack);
sheetPanel->setObjectName("importSheetPanel");
auto* sheetLayout = new QVBoxLayout(sheetPanel);
sheetLayout->setContentsMargins(2, 4, 2, 2);
sheetLayout->setSpacing(8);
auto* sheetHint = new QLabel(
    QStringLiteral("只有谱面时用这一段：选择歌谱图片或 PDF，或把文件"
                   "直接拖进窗口。识别只取歌词、不要谱面；扫描型 PDF "
                   "自动转识别。识别结果填入第一段，请到「校对」页对照"
                   "原谱检查。"),
    sheetPanel);
sheetHint->setObjectName("importSheetHint");
sheetHint->setWordWrap(true);
sheetLayout->addWidget(sheetHint);
auto* sheetBtn = new QPushButton(QStringLiteral("选择歌谱图片 / PDF"), sheetPanel);
sheetBtn->setObjectName("importSheetFile");
sheetBtn->setProperty("class", "primary");
sheetBtn->setMinimumHeight(44);
connect(sheetBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.importLyricsFile")), QString(),
      uiTr(QStringLiteral("qt.filterLyrics")));
  if (!path.isEmpty()) importFile(path);
});
auto* sheetBar = new QHBoxLayout();
sheetBar->addWidget(sheetBtn); sheetBar->addStretch();
sheetLayout->addLayout(sheetBar);
auto* ocrLabel = new QLabel(QStringLiteral("识别引擎"), sheetPanel);
ocrLabel->setObjectName("importOcrLabel");
auto* ocrStatus = new QLabel(ocrStatusText(), sheetPanel);
ocrStatus->setObjectName("importOcrStatus");
ocrStatus->setWordWrap(true);
auto* ocrRow = new QHBoxLayout();
ocrRow->setSpacing(8);
ocrRow->addWidget(ocrLabel); ocrRow->addWidget(ocrStatus, 1);
sheetLayout->addLayout(ocrRow);
auto* sheetNote = new QLabel(
    QStringLiteral("支持图片（png/jpg/gif/bmp/webp）、PDF 与字幕/文本"
                   "文件；识别引擎可在「帮助 → OCR 识别」里切换快速/"
                   "增强/云端。"),
    sheetPanel);
sheetNote->setObjectName("importSheetNote");
sheetNote->setWordWrap(true);
sheetLayout->addWidget(sheetNote);
// 拖放区：整窗拖放导入已接线（外壳 dropEvent），此处明示落点，
// 吸收剩余高度，不留大片空白。
auto* dropZone = new QLabel(
    QStringLiteral("把歌谱图片 / PDF 拖进窗口即可识别"), sheetPanel);
dropZone->setObjectName("importSheetDropZone");
dropZone->setAlignment(Qt::AlignCenter);
dropZone->setFrameShape(QFrame::StyledPanel);
dropZone->setMinimumHeight(120);
sheetLayout->addWidget(dropZone, 1);
segStack->addWidget(sheetPanel);

// ---- 第三段：全网搜索（结果/共识推荐只推荐，点选才填入）----
auto* searchPanel = new QWidget(segStack);
searchPanel->setObjectName("importSearchPanel");
auto* searchLayout = new QVBoxLayout(searchPanel);
searchLayout->setContentsMargins(2, 4, 2, 2);
searchLayout->setSpacing(8);
auto* searchHint = new QLabel(
    QStringLiteral("按上面的歌名/歌手全网搜索；结果比对后给出共识推荐，"
                   "只推荐不覆盖，点选填入后请核对再清理分页。"),
    searchPanel);
searchHint->setObjectName("importSearchHint");
searchHint->setWordWrap(true);
searchLayout->addWidget(searchHint);
auto* searchBtn = new QPushButton(QStringLiteral("全网搜索歌词"), searchPanel);
searchBtn->setObjectName("webSearch");
searchBtn->setProperty("class", "primary");
connect(searchBtn, &QPushButton::clicked, this, [this]{
  runSearch(titleEdit_->text(), artistEdit_->text()); });
// 停止/暂停/继续接 core 状态机（阶段边界生效，不打断在途请求）
searchPauseBtn_ = new QPushButton(QStringLiteral("暂停"), searchPanel);
searchPauseBtn_->setObjectName("searchPause");
connect(searchPauseBtn_, &QPushButton::clicked, this, [this] {
  if (searchClient_.state() == lyriccore::SearchState::Paused) resumeSearch();
  else requestSearchPause();
});
searchStopBtn_ = new QPushButton(QStringLiteral("停止"), searchPanel);
searchStopBtn_->setObjectName("searchStop");
connect(searchStopBtn_, &QPushButton::clicked, this,
        [this] { requestSearchStop(); });
auto* searchBar = new QHBoxLayout();
searchBar->setSpacing(8);
searchBar->addWidget(searchBtn); searchBar->addWidget(searchPauseBtn_);
searchBar->addWidget(searchStopBtn_); searchBar->addStretch();
searchLayout->addLayout(searchBar);
searchProgressLabel_ = new QLabel(searchPanel);
searchProgressLabel_->setObjectName("searchProgress");
searchProgressLabel_->setWordWrap(true);
searchLayout->addWidget(searchProgressLabel_);
auto* searchResultsTitle = new QLabel(
    QStringLiteral("搜索结果（来源 · 标题 · 片段；双击有正文的候选填入）"),
    searchPanel);
searchResultsTitle->setObjectName("searchResultsTitle");
searchLayout->addWidget(searchResultsTitle);
searchResults_ = new QListWidget(searchPanel);
searchResults_->setObjectName("searchResults");
searchResults_->setMinimumHeight(90);
searchResults_->setSizePolicy(QSizePolicy::Expanding,
                              QSizePolicy::Ignored);
connect(searchResults_, &QListWidget::itemDoubleClicked, this,
        [this](QListWidgetItem* item) {
          if (!item) return;
          if (input_ && !input_->toPlainText().trimmed().isEmpty() &&
              !confirmDestructive(
                  uiTr(QStringLiteral("qt.confirmOverwriteInput"))))
            return;
          applySearchCandidate(searchResults_->row(item));
        });
searchLayout->addWidget(searchResults_, 1);
searchRecommendTitle_ = new QLabel(searchPanel);
searchRecommendTitle_->setObjectName("searchRecommendTitle");
searchRecommendTitle_->setWordWrap(true);
searchLayout->addWidget(searchRecommendTitle_);
searchRecommend_ = new QTextEdit(searchPanel);
searchRecommend_->setObjectName("searchRecommend");
searchRecommend_->setReadOnly(true);
searchRecommend_->setMinimumHeight(80);
searchRecommend_->setSizePolicy(QSizePolicy::Expanding,
                                QSizePolicy::Ignored);
searchLayout->addWidget(searchRecommend_, 1);
auto* searchApplyRow = new QHBoxLayout();
searchApplyRow->setSpacing(8);
searchApplyBtn_ = new QPushButton(QStringLiteral("填入所选候选"), searchPanel);
searchApplyBtn_->setObjectName("searchApplyCandidate");
connect(searchApplyBtn_, &QPushButton::clicked, this, [this] {
  if (!searchResults_ || searchResults_->currentRow() < 0) {
    showStatusKey(QStringLiteral("qt.viewSourceNone"));
    return;
  }
  if (input_ && !input_->toPlainText().trimmed().isEmpty() &&
      !confirmDestructive(uiTr(QStringLiteral("qt.confirmOverwriteInput"))))
    return;
  applySearchCandidate(searchResults_ ? searchResults_->currentRow() : -1);
});
searchApplyRecBtn_ = new QPushButton(QStringLiteral("填入推荐文本"), searchPanel);
searchApplyRecBtn_->setObjectName("searchApplyRecommend");
connect(searchApplyRecBtn_, &QPushButton::clicked, this, [this] {
  if (input_ && !input_->toPlainText().trimmed().isEmpty() &&
      !confirmDestructive(uiTr(QStringLiteral("qt.confirmOverwriteInput"))))
    return;
  applySearchRecommendation();
});
searchApplyRow->addWidget(searchApplyBtn_);
searchApplyRow->addWidget(searchApplyRecBtn_);
searchLoginBtn_ = new QPushButton(uiTr(QStringLiteral("qt.searchLoginFetchBtn")), searchPanel);
searchLoginBtn_->setObjectName("searchLoginFetch");
searchLoginBtn_->setEnabled(false);  // 穷尽技术手段后才启用
connect(searchLoginBtn_, &QPushButton::clicked, this, [this] {
  if (pendingLoginIdx_ >= 0) createLoginFetchDialog(pendingLoginIdx_)->exec();
});
searchApplyRow->addWidget(searchLoginBtn_);
auto* viewSourceBtn = new QPushButton(QStringLiteral("查看来源"), searchPanel);
viewSourceBtn->setObjectName("searchViewSource");
connect(viewSourceBtn, &QPushButton::clicked, this, [this] {
  const int row = searchResults_ ? searchResults_->currentRow() : -1;
  if (row < 0 || row >= (int)lastSearchOutcome_.candidates.size()) {
    showStatus(uiTr(QStringLiteral("qt.viewSourceNone")));
    return;
  }
  const QString url =
      QString::fromUtf8(lastSearchOutcome_.candidates[(size_t)row].url);
  if (url.startsWith(QStringLiteral("http")))
    QDesktopServices::openUrl(QUrl(url));
  else
    showStatus(uiTr(QStringLiteral("qt.viewSourceNoUrl")));
});
searchApplyRow->addWidget(viewSourceBtn);
searchApplyRow->addStretch();
searchLayout->addLayout(searchApplyRow);
segStack->addWidget(searchPanel);
il->addWidget(segStack, 1);

// ---- 底部栏：分页选项 + 导出（三段常驻，形态对齐网页版底部导出栏）----
pinyinCheck_ = new QCheckBox(QStringLiteral("逐字拼音"), importPage);
pinyinCheck_->setObjectName("pinyinCheck"); pinyinCheck_->setProperty("class", "pill"); pinyinCheck_->setChecked(true);
toneCheck_ = new QCheckBox(QStringLiteral("拼音带音调"), importPage);
toneCheck_->setObjectName("toneCheck"); toneCheck_->setProperty("class", "pill"); toneCheck_->setChecked(true); // 带调可选，默认带调
// 拼音开关（开/关）+带调可选联动：拼音关时带调置灰不可点（状态保留，
// 重开拼音恢复原带调选择）；菜单开关同走这两个 checkbox 自动同步。
connect(pinyinCheck_, &QCheckBox::toggled, this,
        [this](bool on) { if (toneCheck_) toneCheck_->setEnabled(on); });
titleFollowCheck_ = new QCheckBox(QStringLiteral("歌名页跟随整首最长行规则"), importPage);
titleFollowCheck_->setObjectName("titleFollowCheck"); titleFollowCheck_->setProperty("class", "pill"); titleFollowCheck_->setChecked(true);
titleFollowCheck_->setToolTip(titleFollowCheck_->text());
titleFollowCheck_->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
titleFollowCheck_->setProperty("keepMinWidth", true);
{  // 按选中粗体度量保底（pill:checked 为粗体）
  QFont boldFont = titleFollowCheck_->font();
  boldFont.setBold(true);
  titleFollowCheck_->setMinimumWidth(
      QFontMetrics(boldFont).horizontalAdvance(titleFollowCheck_->text()) +
      56);
}
connect(titleFollowCheck_, &QCheckBox::toggled, this, [this](bool on){ titleFollows_ = on; });
auto* exportTxtBtn = new QPushButton(QStringLiteral("导出.txt"), importPage);
exportTxtBtn->setObjectName("exportTxt");
exportTxtBtn->setProperty("class", "primary");
connect(exportTxtBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportTxtBtn")), titleEdit_->text() + QStringLiteral(".txt"),
      uiTr(QStringLiteral("qt.filterText")));
  if (!path.isEmpty()) exportTxtTo(path);
});
auto* exportProBtn = new QPushButton(QStringLiteral("导出.pro"), importPage);
exportProBtn->setObjectName("exportPro");
exportProBtn->setProperty("class", "primary");
connect(exportProBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportProBtn")), titleEdit_->text() + QStringLiteral(".pro"),
      QStringLiteral("ProPresenter (*.pro)"));
  if (!path.isEmpty()) exportProTo(path);
});
auto* exportPptxBtn = new QPushButton(QStringLiteral("导出.pptx"), importPage);
exportPptxBtn->setObjectName("exportPptx");
exportPptxBtn->setProperty("class", "primary");
connect(exportPptxBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportPptxBtn")), titleEdit_->text() + QStringLiteral(".pptx"),
      QStringLiteral("PowerPoint (*.pptx)"));
  if (!path.isEmpty()) exportPptxTo(path);
});
auto* bottomGroup = new QGroupBox(QStringLiteral("分页选项与导出"), importPage);
bottomGroup->setObjectName("importBottomGroup");
auto* bottomLayout = new QVBoxLayout(bottomGroup);
bottomLayout->setSpacing(8);
auto* optRow = new QHBoxLayout();
optRow->setSpacing(8);
auto* optLabel = new QLabel(QStringLiteral("分页选项"), importPage);
optLabel->setObjectName("importOptLabel");
optRow->addWidget(optLabel);
optRow->addWidget(pinyinCheck_); optRow->addWidget(toneCheck_);
optRow->addWidget(titleFollowCheck_);
optRow->addStretch();
bottomLayout->addLayout(optRow);
auto* exportRow = new QHBoxLayout();
exportRow->setSpacing(8);
auto* exportLabel = new QLabel(QStringLiteral("导出"), importPage);
exportLabel->setObjectName("importExportLabel");
exportRow->addWidget(exportLabel);
exportRow->addWidget(exportTxtBtn); exportRow->addWidget(exportProBtn);
exportRow->addWidget(exportPptxBtn); exportRow->addStretch();
bottomLayout->addLayout(exportRow);
il->addWidget(bottomGroup);
// 按钮/胶囊水平 Fixed：❓包装行内含 stretch，Minimum 策略会被
// 父布局判为可扩张、整行按钮被拉散（改前截图同病）；Fixed 按
// sizeHint 定宽，切语言文案变长自动重算，不截断。分段按钮除外。
for (auto* b : importPage->findChildren<QAbstractButton*>())
  if (!b->objectName().startsWith(QStringLiteral("importSeg")))
    b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
scroll->setWidget(importPage);
// 真实 transport 默认接线：直连四引擎优先，备用线路默认 Enzonic
// 搜索网页应用 jksearch-hono、中央库默认现有 Worker，均可经
// 环境变量/QSettings 改（填 off 关闭）。
searchNet_ = new SearchNetClient(this);
{
  SearchNetClient::Config cfg;
  cfg.fallbackBaseUrl =
      SearchNetClient::fallbackBaseFromEnvOrSettings(settingsDir_);
  cfg.centralBaseUrl =
      SearchNetClient::centralBaseFromEnvOrSettings(settingsDir_);
  cfg.musixmatchKey =
      SearchNetClient::musixmatchKeyFromEnvOrSettings(settingsDir_);
  searchNet_->setConfig(cfg);
}
searchClient_.setConfig(SearchNetClient::defaultSearchConfig(
    searchNet_->config().fallbackBaseUrl));
searchClient_.setTransport(searchNet_->transport());
// 实时进度回调：每引擎阶段/完成、变体、共识比对。进度只报真实
// 分母（引擎序号/总数），无分母阶段用忙碌动画，不报假百分比。
searchClient_.setProgressCallback(
    [this](lyriccore::SearchStage stage, std::size_t engineIndex,
           const std::string& engineName) {
      const int total = (int)searchClient_.config().engines.size();
      if (stage == lyriccore::SearchStage::Comparing) {
        updateOpProgress(uiTr(QStringLiteral("qt.progressComparing")));
      } else {
        updateOpProgress(
            uiTr(QStringLiteral("qt.progressQueryingEngine"))
                .arg((int)engineIndex + 1)
                .arg(qMax(total, 1))
                .arg(QString::fromUtf8(engineName)),
            (int)engineIndex + 1, qMax(total, 1));
      }
    });
searchClient_.setEngineDoneCallback(
    [this](const lyriccore::SearchEngineResult& r,
           std::size_t merged, int variantRounds) {
      (void)merged;
      const QString engine = QString::fromUtf8(r.engine);
      const QString err = QString::fromUtf8(r.error);
      QString line;
      // 批4集成 S11：按 core 结构化 failureKind 分档（旧口径靠
      // 中文 error 子串猜取消/超时）；kind 为空（旧数据）回退子串。
      const QString kind = QString::fromUtf8(r.failureKind);
      if (kind == QStringLiteral("cancelled") ||
          (kind.isEmpty() && err.contains(QStringLiteral("已取消"))))
        line = uiTr(QStringLiteral("qt.engineCancelledLine")).arg(engine);
      else if (r.restricted || kind == QStringLiteral("restricted"))
        line = uiTr(QStringLiteral("qt.progressEngineRestricted")).arg(engine) +
               uiTr(QStringLiteral("qt.engineNextStep"));
      else if (!r.ok && (kind == QStringLiteral("timeout") ||
               (kind.isEmpty() && err.contains(QStringLiteral("超时")))))
        line = uiTr(QStringLiteral("qt.progressEngineTimeout")).arg(engine) +
               uiTr(QStringLiteral("qt.engineNextStep"));
      else if (!r.ok)
        line = uiTr(QStringLiteral("qt.progressEngineFailed"))
                   .arg(engine, QString::number(r.statusCode)) +
               (err.isEmpty() ? QString()
                              : QStringLiteral("：") + err) +
               uiTr(QStringLiteral("qt.engineNextStep"));
      else if (r.candidates.empty())
        line = uiTr(QStringLiteral("qt.progressEngineEmpty")).arg(engine) +
               (r.filteredCandidates > 0
                    ? uiTr(QStringLiteral("qt.engineAllJunk"))
                    : QString()) +
               uiTr(QStringLiteral("qt.engineNextStep"));
      else
        line = uiTr(QStringLiteral("qt.progressEngineOk"))
                   .arg(engine)
                   .arg((int)r.candidates.size());
      // 线路与过滤数如实附上（审计 S11）。
      if (r.routeUsed) {
        line += QStringLiteral("（%1）")
                    .arg(*r.routeUsed == lyriccore::SearchRoute::Fallback
                             ? uiTr(QStringLiteral("qt.routeBackup"))
                             : uiTr(QStringLiteral("qt.routeDirect")));
        if (r.attemptedRoutes.size() > 1)
          line += uiTr(QStringLiteral("qt.engineRoutesTried"))
                      .arg((int)r.attemptedRoutes.size());
      }
      if (r.filteredCandidates > 0)
        line += uiTr(QStringLiteral("qt.engineJunkFilteredPart"))
                    .arg(r.filteredCandidates);
      if (variantRounds > 0)
        line += uiTr(QStringLiteral("qt.engineVariantRound")).arg(variantRounds);
      appendSearchStatusLine(searchSourceStatuses_, line);
      logger_.log(r.ok && !r.restricted ? lyriccore::LogLevel::Info
                                        : lyriccore::LogLevel::Warn,
                  "search-engine", line.toUtf8().toStdString());
      if (variantRounds > 0)
        updateOpProgress(uiTr(QStringLiteral("qt.progressVariant"))
                             .arg(variantRounds));
      else
        updateOpProgress(line);
      if (searchProgressLabel_)
        searchProgressLabel_->setText(searchSourceStatusText());
    });
refreshSearchUi();
return scroll;
}

void MainWindow::setInputText(const QString& text) { input_->setPlainText(text);}
void MainWindow::setTitleArtist(const QString& title, const QString& artist) {
titleEdit_->setText(title); artistEdit_->setText(artist);
}

bool MainWindow::runPipeline() {
ShellOpGuard opGuard(this);
if (opGuard.blocked) {
  showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
  return false;
}
lastError_.clear();
// 批3-A 真后台：清理→解析→分页（拼音在预览/导出生成）在后台
// 线程跑，界面不冻结；三步真实步数进度（非估算百分比）；取消
// 在步间生效且丢弃结果，不覆盖现有 song_/pages_。
const OpToken token = beginOpProgress(
    uiTr(QStringLiteral("qt.progressPipeline")), 0, 3);
const std::string raw = input_->toPlainText().toUtf8().toStdString();
const lyriccore::CleanOptions clean = cleanOptions();
const std::string title = titleEdit_->text().toUtf8().toStdString();
const std::string artist = artistEdit_->text().toUtf8().toStdString();
lyriccore::PaginateOptions po; po.maxCharsPerPage = maxChars_;
po.maxLinesPerPage = maxLines_; po.titlePage = titlePage_;
po.pageBy = adv_.pageBy; po.mode = adv_.mode; po.labelAsTag = adv_.labelAsTag;
struct PipelineResult {
  std::string cleaned;
  std::vector<lyriccore::GarbleHit> garble;
  lyriccore::Song song;
  std::vector<lyriccore::Page> pages;
};
auto result = std::make_shared<PipelineResult>();
auto reporter = std::make_shared<OpReporter>();
const QString stageText = uiTr(QStringLiteral("qt.progressPipeline"));
runOpInBackground(
    [result, reporter, raw, clean, title, artist, po, stageText](
        const OpToken& tok) {
      // 粘贴字幕（SRT/LRC/VTT/ASS）点管线：按界面提示去时间轴并
      // 整理段落（organizeLyrics 分组），不再每条字幕自成一段、
      // 每行一页（A路审计 A04）。
      result->cleaned = lyriccore::looksLikeSubtitles(raw)
          ? lyriccore::organizeLyrics(raw, clean).text
          : lyriccore::cleanLyrics(raw, clean, &result->garble);
      reporter->report(stageText, 1, 3);
      if ((tok && tok->isCancelled()) || result->cleaned.empty()) return;
      result->song = lyriccore::parsePlainText(result->cleaned);
      result->song.title = title;
      result->song.artist = artist;
      reporter->report(stageText, 2, 3);
      if ((tok && tok->isCancelled()) || result->song.sections.empty())
        return;
      result->pages = lyriccore::paginate(result->song, po);
      reporter->report(stageText, 3, 3);
    },
    reporter);
if (token->isCancelled()) {
  showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
  endOpFrame(token, OpOutcome::Cancelled, statusText());
  return false;
}
garbleLines_.clear();
for (const auto& g : result->garble)
  garbleLines_ << QStringLiteral("原行：%1｜删掉：%2｜结果：%3")
      .arg(QString::fromUtf8(g.orig), QString::fromUtf8(g.removed),
           QString::fromUtf8(g.result));
if (result->cleaned.empty()) {
  setErrorKey(QStringLiteral("qt.emptyLyrics"));
  endOpFrame(token, OpOutcome::Fail, statusText());
  return false;
}
auto prevTitleFmts = song_.titleCharFormats;
auto prevArtistFmts = song_.artistCharFormats;
const std::string prevTitle = song_.title, prevArtist = song_.artist;
song_ = result->song;
// 歌名/歌手未改时保留已设逐字格式（改名则格式失效，不错位套用）
if (song_.title == prevTitle) song_.titleCharFormats = prevTitleFmts;
if (song_.artist == prevArtist) song_.artistCharFormats = prevArtistFmts;
bool hasLyricLine = false;
for (const auto& sec : song_.sections)
  if (!sec.lines.empty()) hasLyricLine = true;
if (song_.sections.empty() || !hasLyricLine) {
  // 只有段落名没有歌词行：明确失败，不生成只有歌名页的假分页
  pages_.clear();
  refreshPreview(); refreshSectionList(); refreshSplitPreview();
  refreshControlStates();
  setErrorKey(QStringLiteral("qt.noLyricLines"));
  endOpFrame(token, OpOutcome::Fail, statusText());
  return false;
}
pages_ = result->pages;
refreshPreview();
refreshSectionList();
showStatusKey(QStringLiteral("qt.paginateDone"),
              {QString::number(static_cast<int>(pages_.size()))});
endOpFrame(token, OpOutcome::Ok, statusText());
emit pipelineFinished(static_cast<int>(pages_.size()));
return true;
}


bool MainWindow::exportTxtTo(const QString& path) {
ShellOpGuard opGuard(this);
if (opGuard.blocked) {
  showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
  return false;
}
// 导出前保鲜（与 040 ensureFresh 同口径）：改歌词/歌名/歌手未重跑
// 管线时先重跑，失败不写文件，绝不导出旧分页。
if (!ensureFreshPagesForTxtExport(
        this, input_, titleEdit_, artistEdit_, song_, pages_,
        cleanOptions(), [this] { return runPipelineNestedP0E(this); }))
  return false;
if (pages_.empty() &&!runPipelineNestedP0E(this)) return false;
// P1 空歌词拦截：保鲜后仍无有效歌词页（如改成空白/只有段落名）
// 报错不写文件、不覆盖原文件，不报导出成功。
if (!lyriccore::hasExportableLyricPages(pages_)) {
  setErrorKey(QStringLiteral("qt.emptyLyrics"));
  return false;
}
if (!confirmTextFitExport()) {  // 审计14
  showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
  return false;
}
const OpToken token = beginOpProgress(
    uiTr(QStringLiteral("qt.progressExporting"))
        .arg(QStringLiteral(".txt")),
    0, 2);
const auto pagesCopy = pages_;
const std::string labelLang = effectiveLabelLang().toStdString();
auto wrBox = std::make_shared<int>(-1);  // -1未写 3空结果（审计13）
auto reporter = std::make_shared<OpReporter>();
const QString exportStage = uiTr(QStringLiteral("qt.progressExporting"))
                                .arg(QStringLiteral(".txt"));
const QString partPath = mwdetail::exportPartPath(path);
QFile::remove(partPath);  // 清陈旧 .part，空结果不误改名旧文件
runOpInBackground(
    [wrBox, reporter, pagesCopy, labelLang, exportStage, partPath](
        const OpToken& tok) {
      const std::string txt = lyriccore::exportTxt(pagesCopy, labelLang);
      reporter->report(exportStage, 1, 2);
      if (tok && tok->isCancelled()) return;
      if (txt.empty()) { *wrBox = 3; return; }  // 净化后为空=失败
      *wrBox = mwdetail::writeFileBytes(partPath, txt.data(),
                                        (qint64)txt.size());
      reporter->report(exportStage, 2, 2);
    },
    reporter);
if (token->isCancelled()) {
  QFile::remove(partPath);
  showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
  endOpFrame(token, OpOutcome::Cancelled, statusText());
  return false;
}
if (*wrBox == 3 || *wrBox < 0 ||
    !lyriccore::hasExportableLyricPages(pagesCopy)) {
  // 审计13：空结果弹窗报错，绝不写新文件/覆盖/删除原文件。
  QFile::remove(partPath);
  setErrorKey(QStringLiteral("qt.emptyLyrics"));
  endOpFrame(token, OpOutcome::Fail, statusText());
  return false;
}
const int wr = *wrBox == 0 ? mwdetail::renameExportPart(path) : *wrBox;
if (wr == 1) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); endOpFrame(token, OpOutcome::Fail, statusText()); return false; }
if (wr == 2) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.writeFailed"), {path}); endOpFrame(token, OpOutcome::Fail, statusText()); return false; }
recordRecentFile(path);
{
  const QString fitWarn = textFitWarning();
  if (fitWarn.isEmpty())
    showStatusKey(QStringLiteral("qt.exported"), {path});
  else
    showStatus(uiTr(QStringLiteral("qt.exported")).arg(path) +
               QStringLiteral(" ") + fitWarn);
}
endOpFrame(token, OpOutcome::Ok, statusText());
return true;
}

bool MainWindow::exportProTo(const QString& path) {
ShellOpGuard opGuard(this);
if (opGuard.blocked) {
  showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
  return false;
}
if (pages_.empty() &&!runPipelineNestedP0E(this)) return false;
const OpToken token = beginOpProgress(
    uiTr(QStringLiteral("qt.progressExporting"))
        .arg(QStringLiteral(".pro")),
    0, 2);
lyriccore::ProOptions opt; applyLabelOptions(opt);
opt.setCanvas(canvas_);  // 画布随所选输出屏幕，字号按高缩放
opt.fontName = fontFamily_.toUtf8().toStdString();
opt.fontFamily = opt.fontName;
opt.baseZhSizeAt720 = zhBaseSize_;
opt.decoration = decoration_;
opt.titleFollowsSongRule = titleFollows_;
opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
opt.color = lyriccore::hexToRgb(textColorHex_.toUtf8().toStdString());
opt.bold = bold_; opt.italic = italic_;
opt.align = static_cast<lyriccore::TextAlign>(align_);
opt.lineHeight = lineHeight_;
if (auto* t = resolveTheme(themeId_))
  lyriccore::applyTheme(*t, opt);
setProperty(kShellOpNestedAllowProp, true);  // applyAdv 保鲜可嵌套重跑
applyAdvToProOptions(opt);
setProperty(kShellOpNestedAllowProp, false);
// P1 空歌词拦截：applyAdv 保鲜重跑失败会清空 pages_，此前仍继续
// 生成只有歌名页的 .pro 并报成功。无有效歌词页报错不写文件。
if (!lyriccore::hasExportableLyricPages(pages_)) {
  setErrorKey(QStringLiteral("qt.emptyLyrics"));
  endOpFrame(token, OpOutcome::Fail, statusText());
  return false;
}
opt.withPinyin = pinyinCheck_->isChecked();
opt.pinyinWithTone = toneCheck_->isChecked();
if (!confirmTextFitExport()) {  // 审计14
  showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
  endOpFrame(token, OpOutcome::Cancelled, statusText());
  return false;
}
// 批3-A：.pro 生成（含拼音逐字）在后台，取消不落盘（.part 改名）。
const auto songCopy = song_;
const auto pagesCopy = pages_;
auto bytesBox = std::make_shared<std::vector<uint8_t>>();
auto wrBox = std::make_shared<int>(0);
auto reporter = std::make_shared<OpReporter>();
const QString exportStage = uiTr(QStringLiteral("qt.progressExporting"))
                                .arg(QStringLiteral(".pro"));
const QString partPath = mwdetail::exportPartPath(path);
QFile::remove(partPath);  // 清陈旧 .part（审计13）
runOpInBackground(
    [bytesBox, wrBox, reporter, songCopy, pagesCopy, opt, exportStage,
     partPath](const OpToken& tok) {
      *bytesBox = lyriccore::exportPro(songCopy, pagesCopy, opt);
      reporter->report(exportStage, 1, 2);
      if ((tok && tok->isCancelled()) || bytesBox->empty()) return;
      *wrBox = mwdetail::writeFileBytes(partPath, bytesBox->data(),
                                        (qint64)bytesBox->size());
      reporter->report(exportStage, 2, 2);
    },
    reporter);
if (token->isCancelled()) {
  QFile::remove(partPath);
  showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
  endOpFrame(token, OpOutcome::Cancelled, statusText());
  return false;
}
if (bytesBox->empty()) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.proGenFailed")); endOpFrame(token, OpOutcome::Fail, statusText()); return false;}
const int wr = *wrBox == 0 ? mwdetail::renameExportPart(path) : *wrBox;
if (wr == 1) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); endOpFrame(token, OpOutcome::Fail, statusText()); return false; }
if (wr == 2) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.writeFailed"), {path}); endOpFrame(token, OpOutcome::Fail, statusText()); return false; }
recordRecentFile(path);
{
  const QString fitWarn = textFitWarning();
  if (fitWarn.isEmpty())
    showStatusKey(QStringLiteral("qt.exported"), {path});
  else
    showStatus(uiTr(QStringLiteral("qt.exported")).arg(path) +
               QStringLiteral(" ") + fitWarn);
}
endOpFrame(token, OpOutcome::Ok, statusText());
return true;
}

bool MainWindow::importFile(const QString& path) {
  ShellOpGuard opGuard(this);
  if (opGuard.blocked) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  const QString lowerExt = QFileInfo(path).suffix().toLower();
  const bool isImage = lowerExt == QStringLiteral("png") ||
                       lowerExt == QStringLiteral("jpg") ||
                       lowerExt == QStringLiteral("jpeg") ||
                       lowerExt == QStringLiteral("gif") ||
                       lowerExt == QStringLiteral("bmp") ||
                       lowerExt == QStringLiteral("webp");
  // 审计12：PDF 先判大小/魔数/尾标记，坏/超限直接明确报错，
  // 不转 OCR、不整份读内存（core pdfShouldFallbackToOcr 对坏
  // 文件也返回 true，app 调用侧拦截；core 残留见报告）。
  if (lowerExt == QStringLiteral("pdf")) {
    const QFileInfo fi(path);
    QString pdfErr;
    if (!fi.exists() || !fi.isFile())
      pdfErr = uiTr(QStringLiteral("qt.pdfNotFound"));
    else if (fi.size() > 128LL * 1024 * 1024)
      pdfErr = uiTr(QStringLiteral("qt.pdfTooLarge"))
                   .arg(QString::number(fi.size() / 1048576.0, 'f', 1));
    else if (fi.size() < 64)
      pdfErr = uiTr(QStringLiteral("qt.pdfBad"));
    else {
      QFile pf(path);
      if (!pf.open(QIODevice::ReadOnly)) {
        pdfErr = uiTr(QStringLiteral("qt.pdfNotFound"));
      } else {
        const QByteArray head = pf.read(1024);
        pf.seek(qMax<qint64>(0, fi.size() - 2048));
        const QByteArray tail = pf.read(2048);
        if (!head.contains("%PDF-") || !tail.contains("%%EOF"))
          pdfErr = uiTr(QStringLiteral("qt.pdfBad"));
      }
    }
    if (!pdfErr.isEmpty()) {
      lastError_ = pdfErr;
      showStatus(pdfErr);
      return false;
    }
  }
  const OpToken token = beginOpProgress(
      uiTr(isImage ? QStringLiteral("qt.progressOcrFile")
                   : QStringLiteral("qt.progressImporting"))
          .arg(QFileInfo(path).fileName()));
  if (lowerExt == QStringLiteral("pro") ||
      lowerExt == QStringLiteral("protheme")) {
    const bool ok = lowerExt == QStringLiteral("pro")
                        ? importProFile(path)
                        : importProThemeFile(path);
    endOpFrame(token, ok ? OpOutcome::Ok : OpOutcome::Fail, statusText());
    return ok;
  }
  // OCR 多引擎：默认快速 tesseract；帮助→OCR 引擎设置可选
  // Paddle/云端，找不到/未配置时 core 自动降级快速识别并在
  // notice 说明（makeOcrEngine 的 FallbackOcrEngine）。
  // 引擎 shared_ptr 拷贝进后台 lambda（旧 [&] 引用捕获有关窗/
  // 重入悬空风险，审计 L2）；云端 transport 经 syncHttp 线程安全版。
  lyriccore::OcrEngineConfig ocrConfig = loadOcrEngineConfig();
  // P1：取消令牌直达 core 子进程运行器，取消即杀 tesseract/Paddle
  // 子进程（此前只能等识别自己结束，卡死时取消无效）；超时默认
  // 120s 在 core 统一执行，Windows 亦然。
  ocrConfig.cancelCheck = [token] { return token->isCancelled(); };
  std::shared_ptr<lyriccore::OcrEngine> ocrEngine =
      lyriccore::makeOcrEngine(
          QCoreApplication::applicationDirPath().toUtf8().toStdString(),
          ocrConfig);
  lyriccore::OcrEngine& ocr = *ocrEngine;
  QString effectivePath = path;
  QTemporaryDir tmpDir;
  const QString ext = QFileInfo(path).suffix().toLower();
  // Mac 随包 tesseract 未编 giflib：gif 先经 QImage 转码 png 再 OCR
  // （全平台统一，Win 亦无害）。
  if (ext == QStringLiteral("gif")) {
    QImage img(path);
    if (!img.isNull() && tmpDir.isValid()) {
      const QString png = tmpDir.path() + QStringLiteral("/page.png");
      if (img.save(png, "PNG")) effectivePath = png;
    }
  }
  lyriccore::ImportOptions importOpt;
  importOpt.clean = cleanOptions();  // 文件导入读校对六开关
  // 真后台跑导入/OCR（QThread），主线程事件循环等待：界面/用时/
  // 取消全程响应。取消经 cancelCheck 杀 OCR 子进程后丢弃结果不
  // 填入；PDF 逐页在页间即时停、页内识别同样可杀。
  auto rBox = std::make_shared<lyriccore::FileImportResult>();
  {
    const std::string effPath = effectivePath.toUtf8().toStdString();
    const lyriccore::ImportOptions optCopy = importOpt;
    runOpInBackground([rBox, effPath, optCopy, ocrEngine](const OpToken&) {
      *rBox = lyriccore::importFile(effPath, optCopy, ocrEngine.get());
    });
  }
  auto& r = *rBox;
  if (token->isCancelled()) {
    showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
    endOpFrame(token, OpOutcome::Cancelled, statusText());
    return false;
  }
  // PDF 自动转 OCR：无文本层（扫描型）或文本层乱码（子集字体无
  // ToUnicode，core 质量门判定）时用随包优先的 pdftoppm 渲染
  // 页图逐页识别；加密 PDF 不转。渲染工具/OCR 引擎/渲染失败三类
  // 原因分别报错，不假装已识别。
  if (!r.ok && ext == QStringLiteral("pdf")) {
    // 审计12：预校验已过（魔数/尾标记/大小），core 首次解析已
    // 判无文本层/ToUnicode 乱码才转 OCR；不再整份 readAll 重复
    // 解析，坏文件已被拦截、不误报扫描型，加密不转。
    const QString coreErr = QString::fromUtf8(r.error);
    const bool shouldOcr =
        coreErr.contains(QStringLiteral("没有文本层")) ||
        coreErr.contains(QStringLiteral("ToUnicode"));
    if (shouldOcr) {
      {
        const auto renderer = lyriccore::resolvePdfRenderer(
            QCoreApplication::applicationDirPath()
                .toUtf8()
                .toStdString());
        if (!renderer.usable) {
          r.error = renderer.notice;
        } else if (!ocr.available()) {
          r.error = "这是扫描型 PDF（无文本层），渲染工具可用但 OCR "
                    "引擎不可用：" +
                    ocr.unavailableReason();
        } else if (!tmpDir.isValid()) {
          r.error = "PDF 渲染临时目录创建失败，请重试或把页面"
                    "导出为图片后导入。";
        } else {
          QStringList args;
          for (const std::string& a : lyriccore::pdfRendererArgs(
                   path.toUtf8().toStdString(),
                   (tmpDir.path() + QStringLiteral("/page"))
                       .toUtf8()
                       .toStdString(),
                   200))
            args << QString::fromUtf8(a);
          updateOpProgress(uiTr(QStringLiteral("qt.progressOcrRender")));
          QProcess proc;
          proc.start(QString::fromUtf8(renderer.exePath), args);
          bool renderDone = false;
          bool renderTimedOut = false;
          // 启动失败（exe 损坏/缺 DLL）立即失败，不空等 120s：
          // waitForStarted 超时或 error=FailedToStart 都算没起来。
          bool renderStarted = false;
          for (int waited = 0; waited < 5000; waited += 100) {
            if (proc.waitForStarted(100)) { renderStarted = true; break; }
            if (proc.error() == QProcess::FailedToStart ||
                proc.state() == QProcess::NotRunning ||
                token->isCancelled())
              break;
            refreshOpProgressLabel();
            QApplication::processEvents();
          }
          if (proc.error() == QProcess::FailedToStart)
            renderStarted = false;
          // 极快渲染完的进程 waitForStarted 可能已错过 Running 态：
          // 正常退出码 0 视为已启动并完成，不误报启动失败。
          if (!renderStarted &&
              proc.state() == QProcess::NotRunning &&
              proc.exitStatus() == QProcess::NormalExit &&
              proc.exitCode() == 0 &&
              proc.error() != QProcess::FailedToStart)
            renderStarted = renderDone = true;
          if (renderStarted) {
            for (int waited = 0; waited < 120000; waited += 100) {
              if (proc.waitForFinished(100)) { renderDone = true; break; }
              if (proc.state() == QProcess::NotRunning) break;
              if (token->isCancelled()) {
                proc.kill();  // 取消即杀渲染进程，不等 120s
                proc.waitForFinished(3000);
                break;
              }
              refreshOpProgressLabel();
              QApplication::processEvents();
            }
          }
          if (!renderDone && proc.state() != QProcess::NotRunning) {
            renderTimedOut = !token->isCancelled();
            proc.kill();  // 渲染超时同样杀进程，不留僵尸子进程
            proc.waitForFinished(3000);
          }
          if (token->isCancelled()) {
            showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
            endOpFrame(token, OpOutcome::Cancelled, statusText());
            return false;
          }
          if (!renderDone || proc.exitCode() != 0) {
            r.error = renderTimedOut
                ? "PDF 页面渲染超时（120 秒），已停止；请把页面"
                  "导出为图片后导入。"
                : "扫描型 PDF 渲染失败（pdftoppm 退出码 " +
                      std::to_string(proc.exitCode()) +
                      "），请把页面导出为图片后导入。";
          } else {
            QStringList pages = QDir(tmpDir.path())
                                    .entryList({QStringLiteral("page*.png")},
                                               QDir::Files, QDir::Name);
            QStringList texts;
            QString pageNotice;
            QStringList failedPages;  // 失败页如实上报（审计 F）
            int pageIndex = 0;
            for (const QString& pg : pages) {
              if (token->isCancelled()) break;  // 页间即时停
              ++pageIndex;
              updateOpProgress(
                  uiTr(QStringLiteral("qt.progressOcrPage"))
                      .arg(pageIndex)
                      .arg((int)pages.size()),
                  pageIndex - 1, (int)pages.size());
              auto pageBox = std::make_shared<lyriccore::FileImportResult>();
              const std::string pagePath =
                  (tmpDir.path() + QLatin1Char('/') + pg)
                      .toUtf8()
                      .toStdString();
              const lyriccore::ImportOptions optCopy = importOpt;
              runOpInBackground(
                  [pageBox, pagePath, optCopy, ocrEngine](const OpToken&) {
                    *pageBox = lyriccore::importImageFile(
                        pagePath, ocrEngine.get(), optCopy);
                  });
              if (token->isCancelled()) break;
              updateOpProgress(
                  uiTr(QStringLiteral("qt.progressOcrPage"))
                      .arg(pageIndex)
                      .arg((int)pages.size()),
                  pageIndex, (int)pages.size());
              const auto& page = *pageBox;
              if (page.ok) {
                texts << QString::fromUtf8(page.text);
                if (pageNotice.isEmpty() && !page.notice.empty())
                  pageNotice = QString::fromUtf8(page.notice);
              } else {
                failedPages << QString::number(pageIndex);
              }
            }
            if (token->isCancelled()) {
              showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
              endOpFrame(token, OpOutcome::Cancelled, statusText());
              return false;
            }
            if (!failedPages.isEmpty() && !texts.isEmpty())
              pageNotice += QStringLiteral("第 %1 页没识别出来，已跳过。")
                                .arg(failedPages.join(QStringLiteral("、")));
            if (!texts.isEmpty()) {
              r.ok = true;
              r.source = lyriccore::ImportSource::Pdf;
              r.text = texts.join(QStringLiteral("\n\n"))
                           .toUtf8()
                           .toStdString();
              r.notice =
                  r.error.find("ToUnicode") != std::string::npos
                      ? "PDF 字体没有 ToUnicode 映射，文本层是乱码，"
                        "已自动转 OCR 识别，请人工校对。"
                      : "扫描型 PDF 已自动转 OCR 识别，请人工校对。";
              if (!pageNotice.isEmpty())
                r.notice += " " + pageNotice.toUtf8().toStdString();
              r.error.clear();
            } else {
              r.error = "扫描型 PDF 已渲染但没识别出文字。换更清晰的"
                        "谱面，或在第 2 步粘贴歌词。";
            }
          }
        }
      }
    }
  }
  if (!r.ok) { setError(QString::fromUtf8(r.error)); endOpFrame(token, OpOutcome::Fail, statusText()); return false; }
  input_->setPlainText(QString::fromUtf8(r.text));
  showImportSegment(this, 0);
  // 新文件整份替换：歌名取文件认出的、否则文件名；歌手清掉上一首
  // 的残留（文件未认出歌手时不冒充，A路审计 A17/A18）。
  titleEdit_->setText(!r.title.empty()
                          ? QString::fromUtf8(r.title)
                          : QFileInfo(path).completeBaseName());
  artistEdit_->clear();
  song_ = lyriccore::Song{}; pages_.clear();
  refreshPreview(); refreshSectionList(); refreshSplitPreview();
  refreshControlStates();
  recordRecentFile(path);
  if (r.notice.empty()) {
    showStatusKey(QStringLiteral("qt.imported"), {QFileInfo(path).fileName()});
  } else {
    showStatusKey(QStringLiteral("qt.importedNotice"),
                  {QFileInfo(path).fileName(),
                   dynTr(QString::fromUtf8(r.notice))});
  }
  endOpFrame(token, OpOutcome::Ok, statusText());
  return true;
}

bool MainWindow::exportPptxTo(const QString& path) {
ShellOpGuard opGuard(this);
if (opGuard.blocked) {
  showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
  return false;
}
if (pages_.empty() &&!runPipelineNestedP0E(this)) return false;
const OpToken token = beginOpProgress(
    uiTr(QStringLiteral("qt.progressExporting"))
        .arg(QStringLiteral(".pptx")),
    0, 2);
lyriccore::PptxOptions opt; applyLabelOptions(opt);
opt.setCanvas(canvas_);  // 幻灯片比例随所选画布
opt.fontName = fontFamily_.toUtf8().toStdString();
opt.baseZhSizeAt720 = zhBaseSize_;
opt.decoration = decoration_;
opt.titleFollowsSongRule = titleFollows_;
if (auto* t = resolveTheme(themeId_))
  lyriccore::applyTheme(*t, opt);
setProperty(kShellOpNestedAllowProp, true);  // applyAdv 保鲜可嵌套重跑
applyAdvToPptxOptions(opt);
setProperty(kShellOpNestedAllowProp, false);
// P1 空歌词拦截：同 .pro，保鲜失败清空分页后不生成空壳 .pptx。
if (!lyriccore::hasExportableLyricPages(pages_)) {
  setErrorKey(QStringLiteral("qt.emptyLyrics"));
  endOpFrame(token, OpOutcome::Fail, statusText());
  return false;
}
opt.withPinyin = pinyinCheck_->isChecked();
opt.pinyinWithTone = toneCheck_->isChecked();
opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
if (!confirmTextFitExport()) {  // 审计14
  showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
  endOpFrame(token, OpOutcome::Cancelled, statusText());
  return false;
}
for (const auto& page : pages_) opt.translations.push_back(page.translations);
const auto songCopy = song_;
const auto pagesCopy = pages_;
auto bytesBox = std::make_shared<std::vector<uint8_t>>();
auto wrBox = std::make_shared<int>(0);
auto reporter = std::make_shared<OpReporter>();
const QString exportStage = uiTr(QStringLiteral("qt.progressExporting"))
                                .arg(QStringLiteral(".pptx"));
const QString partPath = mwdetail::exportPartPath(path);
QFile::remove(partPath);  // 清陈旧 .part（审计13）
runOpInBackground(
    [bytesBox, wrBox, reporter, songCopy, pagesCopy, opt, exportStage,
     partPath](const OpToken& tok) {
      *bytesBox = lyriccore::exportPptx(songCopy, pagesCopy, opt);
      reporter->report(exportStage, 1, 2);
      if ((tok && tok->isCancelled()) || bytesBox->empty()) return;
      *wrBox = mwdetail::writeFileBytes(partPath, bytesBox->data(),
                                        (qint64)bytesBox->size());
      reporter->report(exportStage, 2, 2);
    },
    reporter);
if (token->isCancelled()) {
  QFile::remove(partPath);
  showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
  endOpFrame(token, OpOutcome::Cancelled, statusText());
  return false;
}
if (bytesBox->empty()) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.pptxGenFailed")); endOpFrame(token, OpOutcome::Fail, statusText()); return false;}
const int wr = *wrBox == 0 ? mwdetail::renameExportPart(path) : *wrBox;
if (wr == 1) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); endOpFrame(token, OpOutcome::Fail, statusText()); return false; }
if (wr == 2) { QFile::remove(partPath); setErrorKey(QStringLiteral("qt.writeFailed"), {path}); endOpFrame(token, OpOutcome::Fail, statusText()); return false; }
recordRecentFile(path);
{
  const QString fitWarn = textFitWarning();
  if (fitWarn.isEmpty())
    showStatusKey(QStringLiteral("qt.exported"), {path});
  else
    showStatus(uiTr(QStringLiteral("qt.exported")).arg(path) +
               QStringLiteral(" ") + fitWarn);
}
endOpFrame(token, OpOutcome::Ok, statusText());
return true;
}

void MainWindow::setTitleFollowsSongRule(bool on) {
  titleFollows_ = on;
  if (titleFollowCheck_) titleFollowCheck_->setChecked(on);
}

void MainWindow::setSearchConfig(lyriccore::SearchClient::Config cfg) {
  setProperty("tqSearchNetInjected", true);  // 注入配置不被磁盘刷新覆盖
  searchClient_.setConfig(std::move(cfg));
}
void MainWindow::setSearchTransport(lyriccore::SearchTransport transport) {
  setProperty("tqSearchNetInjected", true);
  searchClient_.setTransport(std::move(transport));
}
QString MainWindow::bodyFetchStatusLine(const QString& source,
                                        const QString& host,
                                        const QString& failureKind,
                                        int statusCode, bool ok,
                                        bool needsLogin) {
  const QString src = source.isEmpty() ? host : source;
  if (ok)
    return uiTr(QStringLiteral("qt.fetchOkLine")).arg(src, host);
  QString reason;
  if (failureKind == QStringLiteral("http"))
    reason = uiTr(QStringLiteral("qt.fetchFailHttp")).arg(statusCode);
  else if (failureKind == QStringLiteral("timeout"))
    reason = uiTr(QStringLiteral("qt.fetchFailTimeout"));
  else if (failureKind == QStringLiteral("network"))
    reason = uiTr(QStringLiteral("qt.fetchFailNetwork"));
  else if (failureKind == QStringLiteral("captcha"))
    reason = uiTr(QStringLiteral("qt.fetchFailCaptcha"));
  else if (failureKind == QStringLiteral("login-wall"))
    reason = uiTr(QStringLiteral("qt.fetchFailLoginWall"));
  else if (failureKind == QStringLiteral("restricted"))
    reason = uiTr(QStringLiteral("qt.fetchFailRestricted"));
  else if (failureKind == QStringLiteral("no-url"))
    reason = uiTr(QStringLiteral("qt.fetchFailNoUrl"));
  else if (failureKind == QStringLiteral("cancelled"))
    reason = QStringLiteral("已取消");
  else
    reason = uiTr(QStringLiteral("qt.fetchFailParseEmpty"));
  const QString next =
      failureKind == QStringLiteral("cancelled")
          ? uiTr(QStringLiteral("qt.searchNextResearch"))
      : needsLogin ? uiTr(QStringLiteral("qt.fetchNextLogin"))
      : (failureKind == QStringLiteral("restricted") ||
         failureKind == QStringLiteral("captcha") ||
         failureKind == QStringLiteral("parse-empty"))
            ? uiTr(QStringLiteral("qt.fetchNextManual"))
            : uiTr(QStringLiteral("qt.fetchNextSwitch"));
  return uiTr(QStringLiteral("qt.fetchFailLine")).arg(src, host, reason) +
         QStringLiteral("。") + next;
}
bool MainWindow::runSearch(const QString& title, const QString& artist) {
  if (searchRunning_) return false;  // 嵌套事件循环防重入
  refreshSearchNetConfigFromSettings();
  ShellOpGuard opGuard(this);
  if (opGuard.blocked) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  lyriccore::SearchQuery q;
  q.title = title.toUtf8().toStdString();
  q.artist = artist.toUtf8().toStdString();
  setProperty("tqSearchTitle", title);
  setProperty("tqSearchArtist", artist);
  searchRunning_ = true;
  showImportSegment(this, 2);
  searchFetchSummary_.clear();
  searchSourceStatuses_.clear();
  searchBodyError_.clear();
  pendingLoginIdx_ = -1;
  if (searchProgressLabel_) searchProgressLabel_->clear();
  if (searchNet_) searchNet_->resetCancel();
  // 批3-A 取消令牌协调：状态栏取消 -> abort 钩子 -> core 阶段边界
  // 停止 + searchNet 在途请求中止（额外来源/抓正文段也可取消）。
  const auto token = beginOpProgress(uiTr(QStringLiteral("qt.searchRunning")));
  if (token)
    token->setAbort([this] {
      searchClient_.requestStop();
      if (searchNet_) searchNet_->requestCancel();
    });
  refreshSearchUi();
  auto outcome = searchClient_.search(q);
  const bool finished =
      outcome.state != lyriccore::SearchState::Paused &&
      outcome.state != lyriccore::SearchState::Stopped;
  bool cancelled = outcome.state == lyriccore::SearchState::Stopped ||
                   (token && token->isCancelled());
  if (finished) {
    SearchCompletionHooks hooks;
    hooks.appendStatus = [this](const QString& line) {
      appendSearchStatusLine(searchSourceStatuses_, line);
      logger_.log(lyriccore::LogLevel::Info, "search-source",
                  line.toUtf8().toStdString());
      if (searchProgressLabel_)
        searchProgressLabel_->setText(searchSourceStatusText());
    };
    hooks.progress = [this](const QString& stage, int done, int total) {
      updateOpProgress(stage, done, total);
    };
    hooks.tr = [this](const QString& key) { return uiTr(key); };
    hooks.bodyLine = [this](const QString& source, const QString& host,
                            const QString& kind, int status, bool ok,
                            bool needsLogin) {
      return bodyFetchStatusLine(source, host, kind, status, ok, needsLogin);
    };
    const auto done = completeSearchOutcome(
        searchNet_, extraSourcesEnabled_, q, outcome, consensusSession_,
        hooks);
    searchFetchSummary_ = done.summary;
    if (!done.bodyError.isEmpty()) searchBodyError_ = done.bodyError;
    pendingLoginIdx_ = done.pendingLoginIdx;
    pendingLoginUrl_ = done.pendingLoginUrl;
    pendingLoginName_ = done.pendingLoginName;
    cancelled = cancelled || done.cancelled;
  }
  searchRunning_ = false;
  applySearchOutcome(outcome);
  if (cancelled ||
      outcome.state == lyriccore::SearchState::Paused)
    endOpCancelled(searchHint_);  // 暂停/停止中性色，不报失败
  else
    endOpProgress(outcome.state == lyriccore::SearchState::Completed,
                  searchHint_);
  if (finished && !cancelled &&
      maybePromptGoogleCaptcha(outcome, title, artist))
    return runSearch(title, artist);  // 验证后重试（只一次，见下）
  return outcome.state == lyriccore::SearchState::Completed ||
         !outcome.candidates.empty();
}
bool MainWindow::requestSearchPause() {
  const bool ok = searchClient_.requestPause();
  if (ok)  // 即时反馈：不等阶段边界才变文案
    updateOpProgress(uiTr(QStringLiteral("qt.progressPauseRequested")));
  else if (searchRunning_)
    // 额外来源/抓正文段无可续的暂停点，如实说明，不假装暂停。
    updateOpProgress(uiTr(QStringLiteral("qt.searchPauseStage")));
  refreshSearchUi();
  return ok;
}
bool MainWindow::requestSearchStop() {
  bool ok = searchClient_.requestStop();
  if (searchNet_) searchNet_->requestCancel();
  if (searchRunning_) ok = true;  // 额外来源/抓正文段同样可停
  if (ok) {
    updateOpProgress(uiTr(QStringLiteral("qt.progressStopRequested")));
    // 与批3-A 状态栏取消同帧结算；abort 钩子重入本函数时令牌已
    // 取消，requestOpCancel 直接返回 false，不递归。
    requestOpCancel();
  }
  refreshSearchUi();
  return ok;
}
bool MainWindow::resumeSearch() {
  if (searchRunning_) return false;
  refreshSearchNetConfigFromSettings();
  ShellOpGuard opGuard(this);
  if (opGuard.blocked) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  if (searchClient_.state() != lyriccore::SearchState::Paused) return false;
  lyriccore::SearchQuery q;
  q.title = property("tqSearchTitle").toString().toUtf8().toStdString();
  q.artist = property("tqSearchArtist").toString().toUtf8().toStdString();
  if (q.title.empty() && titleEdit_)
    q.title = titleEdit_->text().toUtf8().toStdString();
  if (q.artist.empty() && artistEdit_)
    q.artist = artistEdit_->text().toUtf8().toStdString();
  searchRunning_ = true;
  if (searchNet_) searchNet_->resetCancel();
  const auto token = beginOpProgress(uiTr(QStringLiteral("qt.searchRunning")));
  if (token)
    token->setAbort([this] {
      searchClient_.requestStop();
      if (searchNet_) searchNet_->requestCancel();
    });
  refreshSearchUi();
  auto outcome = searchClient_.resume();
  bool cancelled = outcome.state == lyriccore::SearchState::Stopped ||
                   (token && token->isCancelled());
  // 继续完成与一次跑完同一收尾：额外来源+自动抓正文+共识（S6）。
  if (outcome.state == lyriccore::SearchState::Completed ||
      outcome.state == lyriccore::SearchState::Failed) {
    SearchCompletionHooks hooks;
    hooks.appendStatus = [this](const QString& line) {
      appendSearchStatusLine(searchSourceStatuses_, line);
      logger_.log(lyriccore::LogLevel::Info, "search-source",
                  line.toUtf8().toStdString());
      if (searchProgressLabel_)
        searchProgressLabel_->setText(searchSourceStatusText());
    };
    hooks.progress = [this](const QString& stage, int done, int total) {
      updateOpProgress(stage, done, total);
    };
    hooks.tr = [this](const QString& key) { return uiTr(key); };
    hooks.bodyLine = [this](const QString& source, const QString& host,
                            const QString& kind, int status, bool ok,
                            bool needsLogin) {
      return bodyFetchStatusLine(source, host, kind, status, ok, needsLogin);
    };
    const auto done = completeSearchOutcome(
        searchNet_, extraSourcesEnabled_, q, outcome, consensusSession_,
        hooks);
    searchFetchSummary_ = done.summary;
    if (!done.bodyError.isEmpty()) searchBodyError_ = done.bodyError;
    pendingLoginIdx_ = done.pendingLoginIdx;
    pendingLoginUrl_ = done.pendingLoginUrl;
    pendingLoginName_ = done.pendingLoginName;
    cancelled = cancelled || done.cancelled;
  }
  searchRunning_ = false;
  applySearchOutcome(outcome);
  if (cancelled ||
      outcome.state == lyriccore::SearchState::Paused)
    endOpCancelled(searchHint_);  // 暂停/停止中性色，不报失败
  else
    endOpProgress(outcome.state == lyriccore::SearchState::Completed,
                  searchHint_);
  if (!cancelled &&
      outcome.state != lyriccore::SearchState::Paused &&
      maybePromptGoogleCaptcha(
          outcome, QString::fromUtf8(q.title),
          QString::fromUtf8(q.artist)))
    return runSearch(QString::fromUtf8(q.title),
                     QString::fromUtf8(q.artist));
  return outcome.state == lyriccore::SearchState::Completed ||
         !outcome.candidates.empty();
}
QString MainWindow::searchRecommendText() const {
  if (lastSearchOutcome_.comparison)
    return QString::fromUtf8(lastSearchOutcome_.comparison->recommendedText);
  return QString();
}
void MainWindow::refreshSearchNetConfigFromSettings() {
  // 设置以当前为准：备用/中央基址与 Musixmatch 密钥每次搜索前
  // 重读 env/settings.ini，改完设置不用重启。测试注入的配置
  // （setSearchNetConfig）优先，不被磁盘值覆盖。
  if (!searchNet_ || property("tqSearchNetInjected").toBool()) return;
  auto cfg = searchNet_->config();
  cfg.fallbackBaseUrl =
      SearchNetClient::fallbackBaseFromEnvOrSettings(settingsDir_);
  cfg.centralBaseUrl =
      SearchNetClient::centralBaseFromEnvOrSettings(settingsDir_);
  cfg.musixmatchKey =
      SearchNetClient::musixmatchKeyFromEnvOrSettings(settingsDir_);
  searchNet_->setConfig(cfg);
  searchClient_.setConfig(
      SearchNetClient::defaultSearchConfig(cfg.fallbackBaseUrl));
  searchClient_.setTransport(searchNet_->transport());
}
void MainWindow::setSearchNetConfig(const QString& fallbackBase,
                                    const QString& lrclibBase,
                                    const QString& centralBase,
                                    const QString& musixmatchKey,
                                    const QString& musixmatchBase) {
  if (!searchNet_) return;
  auto cfg = searchNet_->config();
  cfg.fallbackBaseUrl = fallbackBase;
  if (!lrclibBase.isEmpty()) cfg.lrclibBaseUrl = lrclibBase;
  cfg.centralBaseUrl = centralBase;
  cfg.musixmatchKey = musixmatchKey;
  if (!musixmatchBase.isEmpty()) cfg.musixmatchBaseUrl = musixmatchBase;
  searchNet_->setConfig(cfg);
  setProperty("tqSearchNetInjected", true);
  searchClient_.setConfig(
      SearchNetClient::defaultSearchConfig(fallbackBase));
  searchClient_.setTransport(searchNet_->transport());
}
bool MainWindow::fetchSearchCandidateBody(int idx) {
  if (idx < 0 || idx >= (int)lastSearchOutcome_.candidates.size() ||
      !searchNet_)
    return false;
  auto& c = lastSearchOutcome_.candidates[(size_t)idx];
  if (!c.text.empty()) return true;
  const bool ownOp = !searchRunning_;
  if (ownOp) {
    searchNet_->resetCancel();
    const auto token = beginOpProgress(
        uiTr(QStringLiteral("qt.progressFetchingBody"))
            .arg(1)
            .arg(1)
            .arg(QString::fromUtf8(c.title)),
        1, 1);
    if (token)
      token->setAbort([this] {
        if (searchNet_) searchNet_->requestCancel();
      });
  }
  auto r = searchNet_->fetchCandidateBody(
      c, property("tqSearchTitle").toString(),
      property("tqSearchArtist").toString());
  {
    QString line = bodyFetchStatusLine(
        QString::fromUtf8(c.source), r.host, r.failureKind, r.statusCode,
        r.ok, r.needsLogin);
    if (!r.detail.isEmpty() && !r.ok)
      line += QStringLiteral("（%1）").arg(r.detail);
    appendSearchStatusLine(searchSourceStatuses_, line);
    logger_.log(r.ok ? lyriccore::LogLevel::Info
                     : lyriccore::LogLevel::Warn,
                "search-body", line.toUtf8().toStdString());
    if (searchProgressLabel_)
      searchProgressLabel_->setText(searchSourceStatusText());
    if (!r.ok) searchBodyError_ = line;
  }
  if (!r.ok) {
    if (r.needsLogin) {
      pendingLoginIdx_ = idx;
      pendingLoginUrl_ = r.loginUrl;
      pendingLoginName_ = r.loginName;
    }
    showStatus(searchBodyError_);
    if (ownOp) {
      if (r.cancelled)
        endOpCancelled(searchBodyError_);
      else
        endOpProgress(false, searchBodyError_);
    }
    refreshSearchUi();
    return false;
  }
  c.text = r.text.toUtf8().toStdString();
  c.needsFetch = false;
  searchBodyError_.clear();
  if (pendingLoginIdx_ == idx) pendingLoginIdx_ = -1;
  // 正文到达增量重算共识（抓取->入池->推荐更新，只推荐不填入）
  if (consensusSession_.candidates().size() ==
      lastSearchOutcome_.candidates.size()) {
    auto delta = consensusSession_.replaceText(
        (size_t)idx, c.text);
    lastSearchOutcome_.comparison = delta.comparison;
  } else {
    consensusSession_.reset();
    lastSearchOutcome_.comparison =
        consensusSession_.addCandidates(lastSearchOutcome_.candidates)
            .comparison;
  }
  if (ownOp)
    endOpProgress(true, uiTr(QStringLiteral("qt.progressComparing")));
  refreshSearchUi();
  return true;
}
bool MainWindow::applySearchCandidate(int idx) {
  // 只推荐不覆盖：用户点选才填入；无正文候选先抓正文，抓不到
  // 如实提示（受限/需登录/全部线路失败），不拿片段冒充歌词。
  if (idx < 0 || idx >= (int)lastSearchOutcome_.candidates.size())
    return false;
  const auto& cand0 = lastSearchOutcome_.candidates[(size_t)idx];
  if (cand0.text.empty() && cand0.url.empty()) {
    showStatusKey(QStringLiteral("qt.searchNeedsFetch"));
    return false;
  }
  if (cand0.text.empty() && !fetchSearchCandidateBody(idx)) return false;
  const auto& c = lastSearchOutcome_.candidates[(size_t)idx];
  input_->setPlainText(QString::fromUtf8(c.text));
  song_ = lyriccore::Song{}; pages_.clear();
  refreshPreview(); refreshSectionList(); refreshSplitPreview();
  refreshControlStates();
  showImportSegment(this, 0);
  showStatusKey(QStringLiteral("qt.searchApplied"));
  return true;
}
bool MainWindow::applySearchRecommendation() {
  const QString text = searchRecommendText();
  if (text.trimmed().isEmpty()) {
    showStatusKey(QStringLiteral("qt.searchRecommendNone"));
    return false;
  }
  input_->setPlainText(text);
  song_ = lyriccore::Song{}; pages_.clear();
  refreshPreview(); refreshSectionList(); refreshSplitPreview();
  refreshControlStates();
  showImportSegment(this, 0);
  showStatusKey(QStringLiteral("qt.searchApplied"));
  return true;
}
void MainWindow::refreshSearchUi() {
  if (!searchResults_) return;  // 构建期/retranslate 早期控件未齐
  const auto state = searchClient_.state();
  const bool paused = state == lyriccore::SearchState::Paused;
  if (searchPauseBtn_) {
    searchPauseBtn_->setText(uiTr(paused ? QStringLiteral("wmSearchResume")
                                         : QStringLiteral("wmSearchPause")));
    searchPauseBtn_->setEnabled(searchRunning_ || paused);
  }
  if (searchStopBtn_)
    searchStopBtn_->setEnabled(searchRunning_ || paused);
  // 结果列表：来源 · 标题 / 片段（推荐候选加 ★；未入共识的标注
  // 原因：无正文待抓/正文过短/超池上限，每来源状态一目了然）。
  searchResults_->clear();
  const int recIdx = lastSearchOutcome_.comparison
                         ? lastSearchOutcome_.comparison->recommendedIndex
                         : -1;
  std::map<int, QString> excludedWhy;
  if (lastSearchOutcome_.comparison)
    for (const auto& ex : lastSearchOutcome_.comparison->excluded)
      excludedWhy[ex.index] =
          ex.reason == "notext" ? uiTr(QStringLiteral("qt.excludedNoText"))
          : ex.reason == "short" ? uiTr(QStringLiteral("qt.excludedShort"))
          : ex.reason == "cap" ? uiTr(QStringLiteral("qt.excludedCap"))
                               : QString::fromUtf8(ex.reason);
  for (int i = 0; i < (int)lastSearchOutcome_.candidates.size(); ++i) {
    const auto& c = lastSearchOutcome_.candidates[(size_t)i];
    QString line = (i == recIdx ? QStringLiteral("★ ") : QString()) +
                   dynTr(QString::fromUtf8(c.source)) +
                   QStringLiteral(" · ") +
                   QString::fromUtf8(c.title);
    if (auto it = excludedWhy.find(i); it != excludedWhy.end())
      line += QStringLiteral("（%1）").arg(it->second);
    else if (!c.text.empty())
      line += uiTr(QStringLiteral("qt.candidateHasBody"));
    if (!c.snippet.empty())
      line += QStringLiteral("\n") + QString::fromUtf8(c.snippet);
    auto* item = new QListWidgetItem(line, searchResults_);
    item->setToolTip(QString::fromUtf8(c.url));
  }
  // 共识高亮推荐：标题走 core csRec* 文案；逐行高亮待核对行
  // （lineMarks consensus=false，黄底），只呈现不填入，用户点
  // 「填入推荐文本」才写输入框（只推荐不静默覆盖）。
  if (searchRecommendTitle_ && searchRecommend_) {
    const auto& cmp = lastSearchOutcome_.comparison;
    if (cmp && !cmp->recommendedText.empty()) {
      QString title;
      if (cmp->singleSource) {
        title = uiTr(QStringLiteral("csRecSingle"));
      } else {
        title = uiTr(QStringLiteral("csRecTitle"));
        title.replace(QStringLiteral("{n}"),
                      QString::number(cmp->independentSources));
        title.replace(QStringLiteral("{m}"),
                      QString::number((int)cmp->totalCandidates));
      }
      // 代表来源明示，用户知道推荐文本出自哪一源。
      if (recIdx >= 0 &&
          recIdx < (int)lastSearchOutcome_.candidates.size()) {
        const auto& rep = lastSearchOutcome_.candidates[(size_t)recIdx];
        title += uiTr(QStringLiteral("qt.consensusRepresentative"))
                     .arg(QString::fromUtf8(rep.source),
                          QString::fromUtf8(rep.title));
        // 繁转简明示（审计 S10）：代表原文含繁体字而推荐文本已
        // 转简时说明，不静默改字。
        const QString repText = QString::fromUtf8(rep.text);
        static const char* kTrad[] = {"這", "裡", "麼", "們", "國",
                                      "時", "會", "來", "祢", "讚",
                                      "榮", "聖", "靈", "愛", "頌"};
        bool hasTrad = false;
        for (const char* t : kTrad)
          if (repText.contains(QString::fromUtf8(t))) hasTrad = true;
        if (hasTrad &&
            QString::fromUtf8(cmp->recommendedText) != repText.trimmed())
          title += uiTr(QStringLiteral("qt.consensusTradConverted"));
      }
      // 第二组规模相近时提示对比，不只推一组装作唯一答案。
      if (cmp->secondGroup >= 0 &&
          cmp->secondGroup < (int)cmp->groups.size()) {
        const auto& second = cmp->groups[(size_t)cmp->secondGroup];
        QString other = uiTr(QStringLiteral("csRecOther"));
        other.replace(QStringLiteral("{n}"),
                      QString::number((int)second.domains.size()));
        title += QStringLiteral(" · ") + other;
        if (second.representativeIndex >= 0 &&
            second.representativeIndex <
                (int)lastSearchOutcome_.candidates.size())
          title += uiTr(QStringLiteral("qt.consensusOtherRep"))
                       .arg(QString::fromUtf8(
                           lastSearchOutcome_
                               .candidates[(size_t)second.representativeIndex]
                               .source));
      }
      // 相同文本转载提示：主组成员正文逐字相同时独立来源数虚高。
      if (cmp->recommendedGroup >= 0 &&
          cmp->recommendedGroup < (int)cmp->groups.size()) {
        const auto& group = cmp->groups[(size_t)cmp->recommendedGroup];
        bool identical = group.memberIndices.size() >= 2;
        std::string firstText;
        for (int mi : group.memberIndices) {
          if (mi < 0 || mi >= (int)lastSearchOutcome_.candidates.size()) {
            identical = false;
            break;
          }
          const std::string t =
              lastSearchOutcome_.candidates[(size_t)mi].text;
          if (firstText.empty()) firstText = t;
          else if (t != firstText) identical = false;
        }
        if (identical)
          title += uiTr(QStringLiteral("qt.consensusIdenticalCopies"));
      }
      if (!cmp->excluded.empty()) {
        int notext = 0, shortCount = 0, cap = 0;
        for (const auto& ex : cmp->excluded) {
          if (ex.reason == "notext") ++notext;
          else if (ex.reason == "short") ++shortCount;
          else if (ex.reason == "cap") ++cap;
        }
        QStringList parts;
        if (notext) parts << uiTr(QStringLiteral("qt.excludedNoTextCount")).arg(notext);
        if (shortCount)
          parts << uiTr(QStringLiteral("qt.excludedShortCount")).arg(shortCount);
        if (cap) parts << uiTr(QStringLiteral("qt.excludedCapCount")).arg(cap);
        if (!parts.isEmpty())
          title += uiTr(QStringLiteral("qt.excludedPrefix")) +
                   parts.join(QStringLiteral("、"));
      }
      bool anyMark = false;
      for (const auto& mark : cmp->lineMarks)
        if (!mark.consensus) anyMark = true;
      if (anyMark)
        title += uiTr(QStringLiteral("qt.consensusYellowNote"));
      if (!cmp->crossLanguagePairs.empty())
        title += uiTr(QStringLiteral("qt.consensusCrossLang"))
                     .arg((int)cmp->crossLanguagePairs.size());
      searchRecommendTitle_->setText(title);
      QString html;
      if (!cmp->lineMarks.empty()) {
        for (const auto& mark : cmp->lineMarks) {
          const QString esc =
              QString::fromUtf8(mark.text).toHtmlEscaped();
          html += mark.consensus
                      ? esc + QStringLiteral("<br>")
                      : QStringLiteral(
                            "<span style=\"background:#ffe58a;color:#333\">") +
                            esc + QStringLiteral("</span><br>");
        }
      } else {
        html = QString::fromUtf8(cmp->recommendedText)
                   .toHtmlEscaped()
                   .replace(QLatin1Char('\n'), QStringLiteral("<br>"));
      }
      searchRecommend_->setHtml(html);
    } else if (cmp && cmp->poolCandidates >= 2) {
      // 多来源未成共识：不硬推，说明入池数与下一步。
      QString title = uiTr(QStringLiteral("csRecNoConsensus"));
      title += uiTr(QStringLiteral("qt.consensusNoConsensusDetail"))
                   .arg((int)cmp->poolCandidates)
                   .arg((int)cmp->textCandidates);
      searchRecommendTitle_->setText(title);
      searchRecommend_->clear();
    } else if (cmp && cmp->pendingCandidates > 0) {
      searchRecommendTitle_->setText(
          uiTr(QStringLiteral("qt.searchRecommendNone")) +
          uiTr(QStringLiteral("qt.consensusPendingDetail"))
              .arg((int)cmp->pendingCandidates));
      searchRecommend_->clear();
    } else {
      searchRecommendTitle_->setText(
          uiTr(QStringLiteral("qt.searchRecommendNone")));
      searchRecommend_->clear();
    }
  }
  // 预选推荐候选（无推荐选首个有正文、再无选首项）：用户搜完直接
  // 点「填入所选候选」有明确所选，不静默无事发生（A路审计 A38）。
  if (searchResults_->count() > 0 &&
      searchResults_->currentRow() < 0) {
    int sel = recIdx;
    if (sel < 0 || sel >= searchResults_->count()) {
      sel = 0;
      for (int i = 0; i < (int)lastSearchOutcome_.candidates.size(); ++i)
        if (!lastSearchOutcome_.candidates[(size_t)i].text.empty()) {
          sel = i;
          break;
        }
    }
    searchResults_->setCurrentRow(sel);
  }
  if (searchApplyBtn_)
    searchApplyBtn_->setEnabled(!lastSearchOutcome_.candidates.empty());
  if (searchApplyRecBtn_)
    searchApplyRecBtn_->setEnabled(!searchRecommendText().trimmed().isEmpty());
  if (searchLoginBtn_)
    searchLoginBtn_->setEnabled(pendingLoginIdx_ >= 0);
}
void MainWindow::applySearchOutcome(const lyriccore::SearchOutcome& outcome) {
  lastSearchOutcome_ = outcome;
  // 受限提示接线：候选<3 且确有引擎受限才提示（core 判定 restrictedHint）
  if (outcome.state == lyriccore::SearchState::Paused) {
    searchHintSrc_ = StatusSource{QStringLiteral("wmSearchPaused"), {}, QString()};
  } else if (outcome.state == lyriccore::SearchState::Stopped) {
    searchHintSrc_ = StatusSource{QStringLiteral("wmSearchStopped"), {}, QString()};
  } else if (outcome.restrictedHint) {
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchRestricted"), {}, QString()};
  } else if (!outcome.candidates.empty()) {
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchDone"),
        {QString::number((int)outcome.candidates.size())}, QString()};
  } else if (!outcome.error.empty()) {
    // core 错误为中文动态文案：先 translateDynamic，再套模板
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchError"),
        {dynTr(QString::fromUtf8(outcome.error))}, QString()};
  } else {
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchNone"), {}, QString()};
  }
  searchHint_ = renderSource(searchHintSrc_);
  if (!searchFetchSummary_.isEmpty() &&
      outcome.state != lyriccore::SearchState::Paused &&
      outcome.state != lyriccore::SearchState::Stopped)
    searchHint_ += QStringLiteral("（") + searchFetchSummary_ +
                   QStringLiteral("）");
  lastStatusSrc_ = searchHintSrc_;
  if (status_) setStatusLabel(searchHint_);
  emit statusMessage(searchHint_);
  refreshSearchUi();
}

QString MainWindow::ocrStatusText() const {
  prepareOcrTessdataDir();
  auto ocr = lyriccore::makeTesseractEngine(
      QCoreApplication::applicationDirPath().toUtf8().toStdString(),
      "chi_sim+eng", ocrTessdataDir().toUtf8().toStdString());
  const QString base = ocr.available()
                           ? uiTr(QStringLiteral("qt.ocrAvailable"))
                           : dynTr(QString::fromUtf8(
                                 lyriccore::ocrUnavailableNotice()));
  const QString kind = ocrEngineKind();
  if (kind == QStringLiteral("tesseract")) return base;
  return (kind == QStringLiteral("paddle")
              ? uiTr(QStringLiteral("qt.ocrPaddleSelected"))
              : uiTr(QStringLiteral("qt.ocrCloudSelected"))) +
         base;
}
QString MainWindow::searchStatusText() const {
  if (!searchHint_.isEmpty()) return searchHint_;
  return uiTr(QStringLiteral("qt.searchIdle"));
}


QDialog* MainWindow::createGoogleCaptchaDialog(const QString& title,
                                               const QString& artist) {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("googleCaptchaDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.googleCaptchaTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* note = new QLabel(uiTr(QStringLiteral("qt.googleCaptchaNote")),
                          dialog);
  note->setWordWrap(true);
  note->setObjectName(QStringLiteral("googleCaptchaNote"));
  layout->addWidget(note);
  auto* openBtn = new QPushButton(
      uiTr(QStringLiteral("qt.googleCaptchaOpen")), dialog);
  openBtn->setObjectName(QStringLiteral("googleCaptchaOpenBtn"));
  lyriccore::SearchQuery q;
  q.title = title.toUtf8().toStdString();
  q.artist = artist.toUtf8().toStdString();
  const QString url = SearchNetClient::buildUrl(
      SearchNetClient::directUrlTemplate(lyriccore::SearchEngineKind::Google), q,
      lyriccore::SearchEngineKind::Google);
  connect(openBtn, &QPushButton::clicked, dialog, [url] {
    if (!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
  });
  layout->addWidget(openBtn);
  auto* buttons = new QDialogButtonBox(dialog);
  auto* retryBtn = buttons->addButton(
      uiTr(QStringLiteral("qt.googleCaptchaRetry")),
      QDialogButtonBox::AcceptRole);
  retryBtn->setObjectName(QStringLiteral("googleCaptchaRetryBtn"));
  auto* skipBtn = buttons->addButton(
      uiTr(QStringLiteral("qt.googleCaptchaSkip")),
      QDialogButtonBox::RejectRole);
  skipBtn->setObjectName(QStringLiteral("googleCaptchaSkipBtn"));
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, dialog,
          &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, dialog,
          &QDialog::reject);
  dialog->resize(540, 320);
  return dialog;
}
bool MainWindow::maybePromptGoogleCaptcha(
    const lyriccore::SearchOutcome& outcome, const QString& title,
    const QString& artist) {
  bool googleCaptcha = false;
  for (const auto& er : outcome.engineResults) {
    // 不只认中文 error 文案：restricted/failureKind 任一成立即弹
    // （beta.8 P0：200 拦截 error 曾在 core accept 丢失）。
    if (er.engine == "Google" &&
        (er.restricted || er.failureKind == "restricted"))
      googleCaptcha = true;
  }
  if (!googleCaptcha) {
    setProperty("tqGoogleCaptchaRetried", false);
    return false;
  }
  // 只弹一次：验证后重试仍受限不再弹，避免循环打扰；用户下次
  // 手动搜索若 Google 恢复，上面会清掉标记。
  if (property("tqGoogleCaptchaRetried").toBool()) {
    setProperty("tqGoogleCaptchaRetried", false);
    return false;
  }
  // offscreen/无显示环境（CI 测试）不弹模态框防挂死。
  if (QGuiApplication::platformName() == QStringLiteral("offscreen"))
    return false;
  QDialog* dialog = createGoogleCaptchaDialog(title, artist);
  const bool retry = dialog->exec() == QDialog::Accepted;
  dialog->deleteLater();
  if (retry) setProperty("tqGoogleCaptchaRetried", true);
  return retry;
}
QDialog* MainWindow::createLoginFetchDialog(int idx) {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("loginFetchDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.loginFetchTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  const QString name = pendingLoginName_.isEmpty()
                           ? uiTr(QStringLiteral("qt.loginThisSource"))
                           : pendingLoginName_;
  auto* note = new QLabel(
      uiTr(QStringLiteral("qt.loginFetchNote")).arg(name), dialog);
  note->setWordWrap(true);
  note->setObjectName(QStringLiteral("loginFetchNote"));
  layout->addWidget(note);
  auto* openBtn = new QPushButton(uiTr(QStringLiteral("qt.loginOpenBrowser")), dialog);
  openBtn->setObjectName(QStringLiteral("loginOpenBrowserBtn"));
  const QString loginUrl = pendingLoginUrl_;
  connect(openBtn, &QPushButton::clicked, dialog, [loginUrl] {
    if (!loginUrl.isEmpty()) QDesktopServices::openUrl(QUrl(loginUrl));
  });
  layout->addWidget(openBtn);
  auto* cookieEdit = new QLineEdit(dialog);
  cookieEdit->setObjectName(QStringLiteral("loginCookieEdit"));
  cookieEdit->setEchoMode(QLineEdit::Password);
  cookieEdit->setPlaceholderText(
      uiTr(QStringLiteral("qt.loginCookiePh")));
  layout->addWidget(cookieEdit);
  auto* error = new QLabel(dialog);
  error->setObjectName(QStringLiteral("loginFetchError"));
  error->setWordWrap(true);
  layout->addWidget(error);
  auto* buttons = new QDialogButtonBox(dialog);
  auto* retryBtn = buttons->addButton(
      uiTr(QStringLiteral("qt.loginRetryFetch")), QDialogButtonBox::AcceptRole);
  retryBtn->setObjectName(QStringLiteral("loginRetryBtn"));
  auto* skipBtn = buttons->addButton(uiTr(QStringLiteral("qt.loginSkip")),
                                     QDialogButtonBox::RejectRole);
  skipBtn->setObjectName(QStringLiteral("loginSkipBtn"));
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, dialog, [this, dialog] {
    pendingLoginIdx_ = -1;  // 跳过：隐藏登录入口，不卡搜索流水线
    refreshSearchUi();
    dialog->reject();
  });
  connect(retryBtn, &QPushButton::clicked, dialog,
          [this, dialog, idx, cookieEdit, error] {
            if (!submitLoginCookieAndFetch(idx, cookieEdit->text())) {
              error->setText(dynTr(searchBodyError_.isEmpty()
                                       ? QStringLiteral("仍抓不到正文，已如实保留原状态。")
                                       : searchBodyError_));
              return;
            }
            dialog->accept();
          });
  dialog->resize(540, 360);
  return dialog;
}
bool MainWindow::submitLoginCookieAndFetch(int idx,
                                           const QString& cookieHeader) {
  if (idx < 0 || idx >= (int)lastSearchOutcome_.candidates.size() ||
      !searchNet_)
    return false;
  const QString url =
      QString::fromUtf8(lastSearchOutcome_.candidates[(size_t)idx].url);
  if (!searchNet_->setSessionCookie(url, cookieHeader)) {
    searchBodyError_ = QStringLiteral(
        "Cookie 格式不对（应为 name=value; ...），未保存。");
    return false;
  }
  return fetchSearchCandidateBody(idx);
}
