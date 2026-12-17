#pragma once
#include <QMainWindow>
#include <QString>
#include "lyriccore/model.hpp"
#include "lyriccore/library.hpp"
#include "lyriccore/clean.hpp"
#include "lyriccore/decoration.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/search.hpp"
#include "lyriccore/char_format.hpp"
#include "lyriccore/services.hpp"
#include "lyriccore/log.hpp"
#include "lyriccore/settings.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/export_options.hpp"
#include "lyriccore/import.hpp"
#include <map>
#include <functional>
#include <QMap>
#include <QStringList>
#include <QElapsedTimer>
class QPlainTextEdit;
class QListWidget;
class QLabel;
class QCheckBox;
class QLineEdit;
class QPushButton;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QTreeWidget;
class QTreeWidgetItem;
class TranslateClient;
class SearchNetClient;
class QPushButton;
class QTextEdit;
class QDialog;
class QNetworkAccessManager;
class QTimer;
class QProgressBar;
class QMenu;
class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class PreviewCanvas;
// 前后端连接层：界面只经本类调 core（清理/分页/拼音/导出），core 结果回填预览，
// 错误经 statusMessage 信号 + 状态栏提示。集成测试直接驱动本类控件验证全链路。
// 补丁 C（2026-12-16）：实现按 9 模块分文件（app/mainwindow_<模块>.cpp +
// mainwindow_internal.hpp 模块地图），同一类、公开接口/objectName 不变；
// 共享状态集中在本头 private 区按模块分组，模块文件只经方法接口互调。
class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  explicit MainWindow(QWidget* parent = nullptr);
  // 供集成测试/自动化：等价于用户在界面操作
  void setInputText(const QString& text);
  void setTitleArtist(const QString& title, const QString& artist);
  bool runPipeline();                       // 清理→解析→分页→拼音→预览
  bool exportTxtTo(const QString& path);
  bool exportProTo(const QString& path);
  bool importFile(const QString& path);
  bool exportPptxTo(const QString& path);
  // 校对页：六开关 + 三入口（作用于输入框文本）
  bool applyCleanEntry(const QString& which);  // sheet/organize/clean
  lyriccore::CleanOptions cleanOptions() const;
  // 歌库页
  bool saveCurrentToLibrary();
  bool exportLibraryTo(const QString& path);
  bool importLibraryFrom(const QString& path);
  int librarySongCount() const { return static_cast<int>(library_.songs.size()); }
  // 字体/拆页/段落/样式/翻译·拼音/分页预览模块（连接测试驱动）
  QStringList systemFontFamilies() const;
  bool isRecommendedFont(const QString& family) const;
  void setFontFamily(const QString& family);
  void setZhBaseSize(double sizeAt720);
  double zhBaseSize() const { return zhBaseSize_; }
  QString fontFamily() const { return fontFamily_; }
  void setPaginateOptions(int maxChars, int maxLines, bool titlePage);
  int sectionCount() const { return static_cast<int>(song_.sections.size()); }
  bool renameSection(int idx, const QString& name);
  bool moveSection(int idx, int delta);
  bool removeSection(int idx);
  bool addSection(const QString& name);
  bool setSectionFormat(int idx, int alignment, double lineHeight);
  void selectPreviewPage(int idx);
  QString previewDetailText() const;
  QString previewFitText() const;
  bool exportProThemeTo(const QString& dirPath);  // 各页分别文件（主题页用）
  void setThemeId(const QString& id);
  void setDecorationKind(int kind);  // 0无 1横线 2竖线 3四角 4边框
  int decorationKind() const { return static_cast<int>(decoration_); }
  QString themeId() const { return themeId_; }
  int themeCount() const;
  bool translateCurrent();  // 按所选目标语言翻译（无密钥走无密钥机翻）
  QString translateStatus() const { return translateStatus_; }
  // 目标语言（Electron AI_LANG_NAMES 14 种，单一来源 translate_client）
  QString targetLangCode() const { return targetLang_; }
  bool setTargetLangCode(const QString& code);  // 非法代码拒绝
  // 译文呈现与填入：结果先显示在译文区（可编辑），用户点填入才写
  // Line.translation，原文永不静默覆盖；行数不一致拒绝填入。
  QString translatedText() const { return lastTranslatedText_; }
  bool applyTranslationToLines();
  // 可选 API 密钥：密码框输入、只存 QSettings 独立键
  // tqQtTranslateApiKey（不进 settings snapshot/KV 白名单、不回显）；
  // hasTranslateApiKey 只报有无，永不返回明文给界面/日志。
  bool hasTranslateApiKey() const { return !translateApiKey_.isEmpty(); }
  bool saveTranslateApiKey(const QString& key);  // 空=清除
  // 备用线路基址注入点（env LYRICTOOL_TRANSLATE_BACKUP_API 优先，
  // 其次 QSettings tqQtTranslateBackupApi；默认空，生产路由未定案不填）
  QString translateBackupBase() const;
  // 歌名页跟随整首最长行规则（默认一致，可选不一致）
  void setTitleFollowsSongRule(bool on);
  bool titleFollowsSongRule() const { return titleFollows_; }
  // 界面五语 / 5 界面主题（液态玻璃仅 chrome 层）
  void setUiLangCode(const QString& code);
  QString uiLangCode() const { return uiLang_; }
  void setUiThemeId(const QString& id);
  QString uiThemeId() const { return uiTheme_; }
  QString searchStatusText() const;  // 搜索状态（含受限提示接线结果）
  // 搜索/翻译真实 transport 可配置注入点（默认不启用生产端点，
  // 生产路由定案后由配置注入；测试注入离线假服务端）。
  void setSearchConfig(lyriccore::SearchClient::Config cfg);
  void setSearchTransport(lyriccore::SearchTransport transport);
  bool runSearch(const QString& title, const QString& artist);
  void applySearchOutcome(const lyriccore::SearchOutcome& outcome);
  QString searchHintText() const { return searchHint_; }
  // 实时进度（1.1.1）：阶段/百分比/用时/每来源状态，测试可读
  QString opProgressText() const { return opStageText_; }
  int opProgressValue() const { return opDone_; }
  bool opProgressVisible() const;
  QString searchSourceStatusText() const {
    return searchSourceStatuses_.join(QStringLiteral(" · "));
  }
  // 搜索结果呈现（只推荐不覆盖：点选才填入输入框）
  int searchCandidateCount() const {
    return static_cast<int>(lastSearchOutcome_.candidates.size());
  }
  QString searchRecommendText() const;
  bool applySearchCandidate(int idx);       // 填入所选候选正文
  bool applySearchRecommendation();         // 填入共识推荐文本
  bool requestSearchPause();                // 接 core 状态机（阶段边界）
  bool requestSearchStop();
  bool resumeSearch();                      // 暂停后继续
  lyriccore::SearchState searchState() const { return searchClient_.state(); }
  void setTranslateEndpoints(const QString& directUrl,
                             const QString& fallbackUrl,
                             const QString& apiKey, const QString& model);
  // 无密钥机翻两腿基址注入（离线测试假服务端；空=官方地址）
  void setTranslateMachineEndpoints(const QString& directUrl,
                                    const QString& fallbackUrl);
  QString ocrStatusText() const;  // OCR 随包解析状态/降级文案
  // 帮助菜单：检查更新（异步直连优先/备用线路兜底）+ 意见反馈
  // （对话框收集后打开 GitHub Issue 预填页，app 内无 token 不直发）。
  QString appVersion() const;  // 单一来源：CMake PROJECT_VERSION 注入
  void checkForUpdates();      // 异步，不阻塞 UI；结果进状态栏
  bool updateCheckInFlight() const { return updateInFlight_; }
  QDialog* createFeedbackDialog();  // 调用方持有；测试只构造不打开浏览器
  void openFeedbackDialog();
  QString previewText() const;
  // 歌库全量：分类树/搜索/编辑/文件夹导出（版权确认包装）
  void refreshLibraryUi();
  int libraryVisibleCount() const;
  bool loadLibrarySong(int visibleIdx);
  bool deleteLibrarySong(int visibleIdx);
  bool addCategory(const QString& name, const QString& parentId);
  bool renameCategory(const QString& id, const QString& name);
  bool deleteCategory(const QString& id);
  bool setSongCategories(int visibleIdx, const QStringList& catIds);
  // confirmed=false 时先弹版权确认（测试传 true 跳过对话框）
  bool exportLibraryFolderTo(const QString& dirPath, const QString& fmt,
                             bool confirmed);
  QStringList libraryCategoryPaths() const;
  // 样式模板保存复用 + 逐段/逐句/逐字格式入口
  bool saveStyleTemplate(const QString& name);
  bool applyStyleTemplateByName(const QString& name);
  bool deleteStyleTemplate(const QString& name);
  QStringList styleTemplateNames() const;
  bool applyCharFormatUi(int sectionIdx, int lineIdx, int start, int end,
                         const QString& colorHex, bool bold);
  bool applyLineFormatUi(int sectionIdx, int lineIdx,
                         const QString& colorHex, bool bold);
  // 歌名页逐字格式入口（补丁 B，段落页逐字行内按钮）：artist=false
  // 歌名、true 歌手，共用起止字/颜色控件；应用后重分页刷新预览。
  bool applyTitleCharFormatUi(bool artist, int start, int end,
                              const QString& colorHex, bool bold);
  QString charFormatSummary() const;
  // 设置持久化（QSettings+本地 JSON，键名照 Electron，见 settings core）
  // 画布屏幕（2026-12-16 首次设置向导）：无 tqQtCanvasW/H 记录时
  // maybeShowCanvasSetup 弹向导选输出屏幕；已设置不弹，之后经分页
  // 预览页「画布屏幕设置」改。改后预览/分页校验/装饰/四导出
  // （.txt 不涉尺寸）全按所选画布重算，字号按画布高缩放。
  bool setCanvasSize(int width, int height);  // 非法宽高拒绝、不改动
  int canvasWidth() const { return canvas_.width; }
  int canvasHeight() const { return canvas_.height; }
  bool canvasConfigured() const { return canvasConfigured_; }
  bool needsCanvasSetup() const { return !canvasConfigured_; }
  QDialog* createCanvasSetupDialog();  // 调用方持有；测试只构造/点选
  bool maybeShowCanvasSetup();  // 未设置才弹（模态），返回是否已设置
  void openCanvasSettings();    // 设置入口：无条件弹同一对话框
  void setSettingsDir(const QString& dirPath);
  bool saveSettingsNow();
  bool loadSettingsNow();
  QString settingsDir() const { return settingsDir_; }
  QString lastError() const { return lastError_; }
  QString statusText() const;  // 状态栏当前文案（随界面语言）
  void retranslateUi();        // 9 模块+菜单+控件+状态文案按 uiLang_ 全量刷新
  int pageCount() const { return static_cast<int>(pages_.size()); }

  // ---- 0.2.0 界面批：自动落盘/最近文件/拖放/查找替换/菜单补齐 ----
  void setAutoSaveEnabled(bool on) { autoSaveEnabled_ = on; }
  bool autoSaveEnabled() const { return autoSaveEnabled_; }
  void scheduleAutoSave();  // 变更后防抖自动保存（未启用时无操作）
  QStringList recentFiles() const { return recentFiles_; }
  void recordRecentFile(const QString& path);
  bool handleDroppedFiles(const QStringList& paths);  // 拖放导入入口
  int findReplaceInInput(const QString& find, const QString& repl,
                         bool replaceAll);  // 返回替换处数；all=false 替一处
  bool findNextInInput(const QString& find);
  QDialog* createFindReplaceDialog();
  QDialog* createUsageDialog();
  QDialog* createRunLogDialog();
  QDialog* createAboutDialog();
  QDialog* createPreviewZoomDialog(int pageIdx);  // 页列表放大弹层
  bool copyPagedText();       // 复制分页文本到剪贴板
  bool loadDemoSong();        // 载入示例
  bool setPreviewBackground(const QString& path);  // 空=清除背景图
  QString previewBackground() const { return previewBgPath_; }
  void setPreviewZoom(double zoom);
  double previewZoom() const { return previewZoom_; }
  void toggleFullScreen();
  QString runLogText() const;

  // ---- 0.3.0 服务批 ----
  // 搜索正文抓取/多来源（LRCLIB/Musixmatch/中央库入共识）
  void setExtraSourcesEnabled(bool on) { extraSourcesEnabled_ = on; }
  bool extraSourcesEnabled() const { return extraSourcesEnabled_; }
  void setSearchNetConfig(const QString& fallbackBase,
                          const QString& lrclibBase,
                          const QString& centralBase,
                          const QString& musixmatchKey,
                          const QString& musixmatchBase = QString());
  bool fetchSearchCandidateBody(int idx);  // 抓正文入候选+重算共识
  QString searchBodyError() const { return searchBodyError_; }
  QString searchFetchSummary() const { return searchFetchSummary_; }
  // 登录后抓取：穷尽直连+备用后才出现入口；系统浏览器登录 +
  // 手动粘贴 Cookie（仅内存、不落盘），无 QWebEngine 时的务实方案。
  bool searchNeedsLogin() const { return pendingLoginIdx_ >= 0; }
  QDialog* createLoginFetchDialog(int idx);
  bool submitLoginCookieAndFetch(int idx, const QString& cookieHeader);
  int crossLanguagePairCount() const {
    return lastSearchOutcome_.comparison
               ? (int)lastSearchOutcome_.comparison->crossLanguagePairs.size()
               : 0;
  }
  // AI 翻译多提供方/模型（密钥按提供方本地存，端点可配置）
  bool setAiProvider(const QString& id);
  QString aiProviderId() const { return aiProviderId_; }
  bool setAiModel(const QString& model);
  QString aiModel() const { return aiModel_; }
  void setAiEndpointOverride(const QString& endpoint);
  QString aiEndpoint() const;  // 覆盖优先，否则注册表默认
  // GitHub 同步（只歌库）+ 中央共享歌库入口
  void setGithubSyncConfig(const QString& owner, const QString& repo,
                           const QString& pat, const QString& apiBase,
                           const QString& backupApiBase = QString());
  bool saveGithubSyncSettings(const QString& owner, const QString& repo,
                              const QString& pat);
  bool githubCreateRepo();   // 手动建仓（私有）
  bool githubSyncPush();     // 索引+单歌文件推送（删除不同步）
  bool githubSyncPull();     // 索引拉取（冲突保留双方）
  QString githubSyncStatus() const { return githubSyncStatus_; }
  QDialog* createGithubSyncDialog();
  QDialog* createCentralLibraryDialog();
  // 更新自动下载（GitHub 线路+sha256 校验，备用注入点默认空）
  bool downloadUpdateTo(const QString& dirPath);
  bool downloadUpdateFile(const QString& url, const QString& sha256Url,
                          const QString& destPath);
  QString lastDownloadedUpdate() const { return lastDownloadedUpdate_; }
  bool updateAvailableKnown() const { return lastUpdate_.updateAvailable; }
  void setUpdateApiBases(const QString& directBase,
                         const QString& backupBase);
  // 普鲁文腿配置（分享 id 未配置则跳过该腿）；反馈 Worker 基址配置
  // （空=默认 feedback Worker，off=只走 Issues 预填）。
  void setPluwenConfig(const QString& base, const QString& shareId);
  void setFeedbackWorkerBase(const QString& base);
  QString lastDownloadRoute() const { return lastDownloadRoute_; }
  // Enzonic 备用镜像 + 用量（150 GB/月）：镜像配置 setter 优先，其次
  // env LYRICTOOL_ENZONIC_MIRROR_URL / LYRICTOOL_ENZONIC_USAGE_URL，
  // 其次 QSettings tqQtEnzonicMirrorUrl / tqQtEnzonicUsageUrl；镜像默认
  // https://jksearch-express.enzonic.dev（off 关闭），用量按源推导
  // = 该腿关闭（镜像包未部署核验前不写死，见 DECISIONS A21）。用量
  // 服务端汇总端点可选（token 只在服务端）；无/失败用本地估算（本机
  // 经 Enzonic 线路下载累计，自然月重置）。80/90/95 提醒、>=100 切线。
  void setEnzonicMirrorConfig(const QString& mirrorUrl,
                              const QString& usageUrl = QString());
  QString enzonicMirrorConfig() const;
  QString enzonicUsageUrl() const;
  lyriccore::EnzonicUsage enzonicUsage(bool refreshServer = false);
  QString enzonicUsageSummaryText(bool refreshServer = false);
  QDialog* createEnzonicUsageDialog();
  void recordEnzonicLocalBytes(qint64 bytes);
  qint64 enzonicLocalBytes() const;
  int lastEnzonicAlertLevel() const { return lastEnzonicAlert_; }
  // 反馈回执/列表（Issues 状态查询+本地待提交回执）
  QDialog* createFeedbackListDialog();
  bool refreshFeedbackIssues();
  int feedbackIssueCount() const {
    return static_cast<int>(feedbackIssues_.size());
  }
  QStringList feedbackReceipts() const;
  void recordFeedbackReceipt(const QString& title);
  // OCR 多引擎（默认快速 tesseract；Paddle/云端可选，找不到明确降级）
  // 设置键：tqQtOcrEngine/tqQtOcrLanguages/tqQtPaddleExe/
  // tqQtPaddleModelDir/tqQtCloudOcrProvider，云端端点/模型/密钥按提供方
  // 分键 tqQtCloudOcr{Endpoint,Model,ApiKey}.<provider>（旧无后缀键为
  // 当前生效值兼容层）。密钥经 secret_store 保护后落盘（Win DPAPI/
  // Mac Keychain/其它本机绑定混淆），不明文、不回显、不进日志。
  // 待集成契约（core/import 子任务）：CloudOcrConfig 尚无 provider/
  // protocol 字段，现由 app 层读 tqQtCloudOcrProvider 决定请求协议
  // （generic/openai/gemini）；core 加字段后 loadOcrEngineConfig 透传
  // 即可，UI 与设置键不变。
  QDialog* createOcrEngineDialog();
  QString ocrEngineKind() const;  // "tesseract"/"paddle"/"cloud"
  QString cloudOcrProvider() const;  // custom/openai/qwen/doubao/gemini/...
  bool saveOcrEngineSettings(const QString& kind, const QString& languages,
                             const QString& paddleExe,
                             const QString& paddleModelDir,
                             const QString& cloudEndpoint,
                             const QString& cloudModel,
                             const QString& cloudApiKey,  // 密钥空=不改
                             const QString& cloudProvider = QString());
  bool clearOcrCloudKey();  // 清当前提供方密钥（含旧兼容键）
  bool hasOcrCloudKey() const;
  // 云端连接测试结果：真实极小图请求的状态反馈（成功/失败原因/额度）。
  struct CloudOcrTestResult {
    bool ok = false;
    int httpStatus = 0;
    qint64 latencyMs = 0;
    QString message;  // 五语状态文案（按当前界面语言）
    QString quota;    // 服务端返回的额度信息；无则为未返回说明
  };
  // key 空时用已保存密钥；不保存任何输入。
  CloudOcrTestResult testCloudOcrConnection(const QString& provider,
                                            const QString& endpoint,
                                            const QString& model,
                                            const QString& apiKey);
  QString pdfRendererStatusText() const;  // pdftoppm 随包/PATH/缺失
  // OCR 补包（29 语言包可选下载/随包清单）
  QDialog* createOcrPacksDialog();
  bool downloadOcrPack(const QString& code);
  bool ocrPackInstalled(const QString& code) const;
  QString ocrTessdataDir() const;
  void setOcrPackBaseUrl(const QString& base) { ocrPackBaseUrl_ = base; }
  // 文件关联/双击打开（命令行参数）
  bool openCommandLineFile(const QString& path);
  // 崩溃恢复/草稿
  bool saveDraftNow();
  bool restoreDraft();
  bool hasDraft() const;
  void clearDraft();
  // 打印（分页文本；Pdf 版供离线验证）
  bool printLyricsToPdf(const QString& path);
  bool printLyrics();
  void gotoModule(int idx);
  // ---- 0.4.0 收尾批 ----
  QDialog* createAdvancedSettingsDialog();  // 描边/阴影/渐变/字距/段距/边距/大小写/歌名页单独/形状/逐行/下一句/段落名/转场媒体滚动/CCLI
  lyriccore::Settings& advSettings() { return adv_; }
  void applyAdvancedToExports();  // 标记高级设置已改（导出/预览刷新）
  bool setPageTheme(int pageIdx, const QString& themeId);  // 空=清除逐页主题
  QString pageThemeId(int pageIdx) const;
  bool importProFile(const QString& path);
  bool importProThemeFile(const QString& path);
  int importedThemeCount() const { return (int)importedThemes_.size(); }
  bool exportProBundleTo(const QString& path);
  int runSemanticCheck();  // 返回建议数；只建议不自动改
  int semanticSuggestionCount() const { return (int)semantic_.size(); }
  bool acceptSemanticSuggestion(int idx);
  bool ignoreSemanticSuggestion(int idx);
  QDialog* createSemanticDialog();
  QDialog* createPresetsDialog();
  bool saveSettingsPreset(const QString& name);
  bool applySettingsPreset(const QString& name);
  bool deleteSettingsPreset(const QString& name);
  QStringList settingsPresetNames() const;
  bool setNewSongPreset(const QString& name);  // 空=默认设置
  QString newSongPresetName() const { return newSongPreset_; }
  bool setPreviewBackgroundVideo(const QString& path);  // 空=清除
  QString previewBackgroundVideo() const { return previewBgVideoPath_; }
  bool backgroundVideoPlaying() const;
  void toggleBackgroundVideo();
  QDialog* createPresentDialog();  // 演示窗（选输出屏幕/翻页同步）
  bool presentToScreen(int screenIdx);
  void presentSetPage(int idx);
  int presentPage() const { return presentPage_; }
  void closePresentWindow();
  QStringList garbleDetailLines() const { return garbleLines_; }
  void setupContextMenusAndAccessibility();
 signals:
  void statusMessage(const QString& msg);
  void pipelineFinished(int pageCount);
 protected:
  void resizeEvent(QResizeEvent* event) override;
  void closeEvent(QCloseEvent* event) override;  // 关窗保存（设置/歌库/模板/窗口状态）
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dropEvent(QDropEvent* event) override;
 private:
  // ---- 9 模块页构建（各在 mainwindow_<模块>.cpp，ctor 按索引序入栈）----
  QWidget* buildImportPage(QWidget* stack);
  QWidget* buildProofPage(QWidget* stack);
  QWidget* buildSplitPage(QWidget* stack);
  QWidget* buildFontPage(QWidget* stack);
  QWidget* buildParaPage(QWidget* stack);
  QWidget* buildStylePage(QWidget* stack);
  QWidget* buildTranslatePage(QWidget* stack);
  QWidget* buildPreviewPage(QWidget* stack);
  QWidget* buildLibraryPage(QWidget* stack);
  // ---- 状态文案来源（i18n 模块）：key+args（静态模板）或 zh 原文
  // （core/动态文案，经 translateDynamic 翻译）；切语言按来源重译。----
  struct StatusSource {
    QString key;
    QStringList args;
    QString zh;
    bool isEmpty() const { return key.isEmpty() && zh.isEmpty(); }
  };
  QString uiTr(const QString& key) const;
  QString dynTr(const QString& zh) const;
  QString renderSource(const StatusSource& src) const;
  void showStatus(const QString& zh);  // 动态文案（core 返回/拼句）
  void showStatusKey(const QString& key, const QStringList& args = {});
  void setError(const QString& msg);
  void setErrorKey(const QString& key, const QStringList& args = {});
  void fitNavText();
  void setStatusLabel(const QString& msg);  // 省略显示+tooltip 全文（1.1.1）
  // 长操作实时反馈：begin/update/end + 用时定时器 + 成败变色。
  // done<0 或 total<=0 为忙碌动画（不确定进度）；否则百分比。
  void beginOpProgress(const QString& stageText, int done = -1,
                       int total = 0);
  void updateOpProgress(const QString& stageText, int done = -1,
                        int total = 0);
  void endOpProgress(bool ok, const QString& finalText = QString());
  struct OpProgressGuard {
    MainWindow* w = nullptr;
    bool ok = false;
    QString finalText;
    ~OpProgressGuard();
  };
  QString opElapsedSuffix() const;
  void refreshOpProgressLabel();
  // 每来源抓正文状态行（来源/域名/失败分类/下一步），界面与日志一致。
  QString bodyFetchStatusLine(const QString& source, const QString& host,
                              const QString& failureKind, int statusCode,
                              bool ok, bool needsLogin);
  StatusSource lastStatusSrc_;
  StatusSource lastErrorSrc_;
  StatusSource searchHintSrc_;
  StatusSource translateStatusSrc_;
  QString lastError_;
  QString searchHint_;
  QString translateStatus_;
  // ---- 外壳/界面（语言/主题/状态栏）----
  QLabel* status_ = nullptr;
  QString statusFullText_;
  QProgressBar* opProgress_ = nullptr;
  QTimer* opTimer_ = nullptr;
  QElapsedTimer opElapsed_;
  bool opActive_ = false;
  QString opStageText_;
  QString opSpeedText_;
  int opDone_ = -1;
  int opTotal_ = 0;
  QStringList searchSourceStatuses_;  // 每来源差异化状态行
  QLabel* searchProgressLabel_ = nullptr;
  QString uiLang_ = QStringLiteral("zh-CN");
  QString uiTheme_ = QStringLiteral("theme-vibrant");
  // ---- 导入模块（输入/歌名歌手/拼音开关/搜索）----
  QPlainTextEdit* input_ = nullptr;
  QLineEdit* titleEdit_ = nullptr;
  QLineEdit* artistEdit_ = nullptr;
  QCheckBox* pinyinCheck_ = nullptr;
  QCheckBox* toneCheck_ = nullptr;
  QCheckBox* titleFollowCheck_ = nullptr;
  bool titleFollows_ = true;
  lyriccore::SearchClient searchClient_;
  SearchNetClient* searchNet_ = nullptr;  // 真实 transport（默认直连四引擎）
  QListWidget* searchResults_ = nullptr;
  QTextEdit* searchRecommend_ = nullptr;
  QLabel* searchRecommendTitle_ = nullptr;
  QPushButton* searchStopBtn_ = nullptr;
  QPushButton* searchPauseBtn_ = nullptr;
  QPushButton* searchApplyBtn_ = nullptr;
  QPushButton* searchApplyRecBtn_ = nullptr;
  lyriccore::SearchOutcome lastSearchOutcome_;
  bool searchRunning_ = false;  // 同步 transport 嵌套事件循环防重入
  void refreshSearchUi();       // 结果列表/共识高亮/按钮状态按 outcome 刷新
  // ---- 校对模块（六开关）----
  QCheckBox* optNotation_ = nullptr; QCheckBox* optChords_ = nullptr;
  QCheckBox* optEdges_ = nullptr; QCheckBox* optSpaces_ = nullptr;
  QCheckBox* optPunct_ = nullptr; QCheckBox* optStripPinyin_ = nullptr;
  // ---- 拆页模块 + 共享歌曲/分页结果（预览/导出/段落共读）----
  int maxChars_ = 24; int maxLines_ = 2; bool titlePage_ = true;
  lyriccore::Song song_;
  std::vector<lyriccore::Page> pages_;
  bool repaginate();
  // ---- 字体模块 ----
  QString fontFamily_ = QStringLiteral("Microsoft YaHei");
  double zhBaseSize_ = 84.0;  // 720 高基准中文歌词字号
  QComboBox* fontCombo_ = nullptr;
  QDoubleSpinBox* zhSizeSpin_ = nullptr;
  QLabel* fontHint_ = nullptr;
  QLabel* fontPreview_ = nullptr;
  void refreshFontPreview();
  QString textColorHex_ = QStringLiteral("#ffffff");
  bool bold_ = true; bool italic_ = false;
  double lineHeight_ = 1.0; double charSpacing_ = 0;
  int align_ = 2;
  // ---- 段落模块 ----
  QListWidget* sectionList_ = nullptr;
  void refreshSectionList();
  // ---- 样式模块（主题/装饰/样式模板）----
  QLabel* splitPreview_ = nullptr;
  QLabel* splitZhRef_ = nullptr;
  void refreshSplitPreview();
  QListWidget* themeList_ = nullptr;
  QLabel* themePreview_ = nullptr;
  void refreshThemeCards();
  void refreshThemePreview();
  QString themeId_;
  lyriccore::DecorationKind decoration_ = lyriccore::DecorationKind::Corners;
  QListWidget* templateList_ = nullptr;
  std::vector<lyriccore::SectionStyleTemplate> templates_;
  // ---- 翻译·拼音模块 ----
  QCheckBox* englishCheck_ = nullptr;
  QComboBox* targetLangCombo_ = nullptr;
  QPlainTextEdit* translateResult_ = nullptr;
  QLineEdit* translateApiKeyEdit_ = nullptr;
  QLabel* translateKeyState_ = nullptr;
  QPushButton* translateBtn_ = nullptr;
  QPushButton* applyTranslationBtn_ = nullptr;
  QString targetLang_ = QStringLiteral("en");
  QString pendingTargetLang_;       // 在途请求的目标语言（填入时判大写）
  QString lastTranslatedText_;      // 最近一次译文（与译文区同步）
  bool translateInFlight_ = false;
  QString translateApiKey_;         // 内存镜像；落盘只走独立 QSettings 键
  bool translateKeyLoaded_ = false;
  QString translateDirectUrl_;      // AI 端点注入（空=未注入，走机翻）
  QString translateFallbackUrl_;    // 注入的备用线路基址（默认空）
  QString translateModel_;
  QString translateMachineDirectUrl_;
  QString translateMachineFallbackUrl_;
  TranslateClient* translateClient_ = nullptr;
  void ensureTranslateClient();
  void loadTranslateApiKeyOnce();
  void refreshTranslateKeyState();
  QString translateSettingsIniPath() const;
  // ---- 分页预览模块 ----
  QListWidget* preview_ = nullptr;
  QLabel* previewDetail_ = nullptr;
  QLabel* previewFit_ = nullptr;
  QString previewFitKey_;
  QStringList previewFitArgs_;
  QStringList decoArgs_;
  void refreshPreview();
  void renderPreviewFit();
  // ---- 歌库模块 ----
  lyriccore::Library library_;
  QListWidget* libraryList_ = nullptr;
  QTreeWidget* categoryTree_ = nullptr;
  QLineEdit* librarySearch_ = nullptr;
  QComboBox* libraryCatFilter_ = nullptr;
  std::vector<std::string> visibleSongIds_;
  // ---- 帮助（更新/反馈，mainwindow_services.cpp）----
  QNetworkAccessManager* updateNam_ = nullptr;
  bool updateInFlight_ = false;
  QString updateBackupApiBase() const;  // env 优先，其次 QSettings，空=无
  void startUpdateLeg(const lyriccore::UpdateConfig& cfg, bool useBackup);
  // ---- 设置持久化 + 画布屏幕 ----
  QString settingsDir_;
  lyriccore::CanvasSize canvas_{};  // 默认 1280x720 占位，未设置时不落盘
  bool canvasConfigured_ = false;
  QLabel* canvasLabel_ = nullptr;

  // ---- 0.2.0 外壳（自动落盘/最近/日志/预览画布）----
  bool autoSaveEnabled_ = false;
  QTimer* autoSaveTimer_ = nullptr;
  QStringList recentFiles_;
  QMenu* recentMenu_ = nullptr;
  void rebuildRecentMenu();
  lyriccore::Logger logger_;
  PreviewCanvas* previewCanvas_ = nullptr;
  QString previewBgPath_;
  double previewZoom_ = 1.0;
  int currentPreviewPage_ = -1;
  void refreshPreviewCanvas();
  QWidget* stackWidget_ = nullptr;
  void refreshCanvasUi();

  // ---- 0.3.0 服务批状态 ----
  bool extraSourcesEnabled_ = false;  // main 启用；测试注入假基址后启用
  QString searchBodyError_;
  QString searchFetchSummary_;  // 自动抓正文结果（成功/尝试，如实状态）
  int pendingLoginIdx_ = -1;
  QString pendingLoginUrl_, pendingLoginName_;
  QPushButton* searchLoginBtn_ = nullptr;
  lyriccore::SearchConsensusSession consensusSession_;
  QString aiProviderId_ = QStringLiteral("gemini");
  QString aiModel_;
  QString aiEndpointOverride_;
  QComboBox* aiProviderCombo_ = nullptr;
  QComboBox* aiModelCombo_ = nullptr;
  QLineEdit* aiEndpointEdit_ = nullptr;
  QString ghOwner_, ghRepo_, ghPat_, ghApiBase_, ghBackupApiBase_;
  QString githubSyncStatus_;
  lyriccore::UpdateResult lastUpdate_;
  QString updateDirectBase_, updateBackupBase_;
  QString lastDownloadedUpdate_;
  QString pluwenBase_, pluwenShareId_, feedbackWorkerBase_;
  QString lastDownloadRoute_;
  QString enzonicMirrorUrl_, enzonicUsageUrl_;
  lyriccore::EnzonicUsage enzonicServerUsage_;  // 最近一次服务端汇总
  int lastEnzonicAlert_ = 0;
  std::vector<lyriccore::FeedbackIssue> feedbackIssues_;
  QString ocrPackBaseUrl_;  // 空=core 钉版地址；测试注入假服务端
  lyriccore::OcrEngineConfig loadOcrEngineConfig();
  lyriccore::OcrResult cloudOcrTransport(
      const std::string& imagePath,
      const lyriccore::CloudOcrConfig& config);
  QTimer* draftTimer_ = nullptr;
  QString draftFilePath() const;
  void scheduleDraftSave();
  struct SyncHttpResult { int status = 0; QByteArray body; bool networkError = false; bool timeout = false; QMap<QString, QString> headers; };
  SyncHttpResult syncHttp(
      const QString& method, const QString& url, const QByteArray& body,
      const QString& bearerToken = QString(),
      const std::map<QString, QString>& extraHeaders = {});
  SyncHttpResult githubApi(const QString& method, const QString& path,
                           const QByteArray& body = QByteArray());
  QString githubApiBase() const;
  QStringList categoryNamesForSong(const lyriccore::LibSong& song) const;
  // ---- 0.4.0 状态 ----
  lyriccore::Settings adv_;  // 高级设置（67 字段口径，预设共用）
  bool fontPageTouched_ = false;  // 字体页改动后优先于主题
  std::map<int, QString> pageThemes_;  // 页序->主题 id（逐页主题）
  std::vector<lyriccore::ThemeStyle> importedThemes_;
  QString previewBgVideoPath_;
  void* bgPlayer_ = nullptr;      // QMediaPlayer（040 文件内管理）
  void* bgVideoSink_ = nullptr;   // QVideoSink
  QStringList garbleLines_;
  std::vector<lyriccore::SemanticSuggestion> semantic_;
  std::vector<lyriccore::SettingsPreset> presets_;
  QString newSongPreset_;
  QWidget* presentWindow_ = nullptr;
  int presentPage_ = -1;
  void refreshPresentWindow();
  const lyriccore::ThemeStyle* resolveTheme(const QString& id) const;
  void applyAdvToProOptions(lyriccore::ProOptions& opt) const;
  void applyAdvToPptxOptions(lyriccore::PptxOptions& opt) const;
};
