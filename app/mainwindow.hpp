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
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>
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
#include "preview_canvas.hpp"
// 前后端连接层：界面只经本类调 core（清理/分页/拼音/导出），core 结果回填预览，
// 错误经 statusMessage 信号 + 状态栏提示。集成测试直接驱动本类控件验证全链路。
// 补丁 C（2026-12-16）：实现按 9 模块分文件（app/mainwindow_<模块>.cpp +
// mainwindow_internal.hpp 模块地图），同一类、公开接口/objectName 不变；
// 共享状态集中在本头 private 区按模块分组，模块文件只经方法接口互调。
class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  explicit MainWindow(QWidget* parent = nullptr);
  // beta.6 启动反馈：main 在构造前装钩子，构造各段回报阶段/百分比给
  // 启动屏；钩子在场同时表示真实启动，字体全量填充/主题缩略图等重活
  // 延到主窗口显示后空闲执行（测试无钩子走同步旧路，断言不变）。
  using StartupProgressFn = std::function<void(const QString&, int)>;
  static void setStartupProgressHook(StartupProgressFn fn);
  static bool startupDeferHeavyWork();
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
  // 字体重枚举（审计15）：失效缓存并立即重枚举，新装字体不重启可认；
  // 打开字体下拉/主题页时自动调用，也可手动调。返回族数。
  int refreshSystemFontFamilies();
  int currentPreviewPage() const { return currentPreviewPage_; }
  bool auxStrokeOn() const;
  void setAuxStrokeOn(bool on);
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
  struct ManualStyleOverrides {
    bool font = false, color = false, bold = false, italic = false;
    bool align = false, lineHeight = false;
    bool any() const { return font || color || bold || italic || align ||
                              lineHeight; }
  };
  ManualStyleOverrides manualStyleOverrides() const { return manual_; }
  QString textColorHex() const { return textColorHex_; }
  // 分页预览点选编辑：line/char 为当前页行/码点；wholeLine=true 逐句。
  bool selectPreviewText(int lineIdx, int charIdx, bool wholeLine = false);
  bool applyPreviewTextEdit(const QString& text,
                            const lyriccore::CharFormat& fmt,
                            bool wholeLine);
  bool clearPreviewTextFormat(bool wholeLine);
  QString previewSelectionText() const;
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
  // 批3-D 译文落盘：当前歌译文写 sidecar；按原文行恢复空译文行
  // （重跑清理/管线完成时自动接线，见 040 pipelineFinished 钩子）。
  bool persistCurrentTranslations();
  int restorePersistedTranslations();
  // 可选 API 密钥：密码框输入、经 secret_store 保护后存 QSettings
  // 独立键 tqQtTranslateApiKey[.<provider>]（Win DPAPI/Mac Keychain/
  // 其它本机绑定混淆；不进 settings snapshot/KV 白名单、不回显）；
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
  // Google 验证码手动过：搜索收尾若 Google 受限弹对话框，用户在
  // 系统浏览器完成人机验证后可重试一次（同 IP 解封，不保证）。
  QDialog* createGoogleCaptchaDialog(const QString& title,
                                     const QString& artist);
  void applySearchOutcome(const lyriccore::SearchOutcome& outcome);
  QString searchHintText() const { return searchHint_; }
  // 实时进度（1.1.1）：阶段/百分比/用时/每来源状态，测试可读
  QString opProgressText() const { return opStageText_; }
  int opProgressValue() const { return opDone_; }
  int opProgressTotal() const { return opTotal_; }
  bool opProgressVisible() const;
  // 批3-A 长操作统一取消：状态栏取消按钮与各模态对话框内取消按钮
  // 共用入口；opRunning/opCancellable 供界面禁用与测试读状态。
  bool opRunning() const { return !opStack_.empty(); }
  bool opCancellable() const;
  bool requestOpCancel();
  bool lastOpCancelled() const { return lastOpCancelled_; }
  QString lastOpOutcome() const { return lastOpOutcome_; }
  QString searchSourceStatusText() const {
    // 中文源状态行显示时动态译，切语言重译不残留上一语言（批4-B）。
    QStringList out;
    for (const QString& line : searchSourceStatuses_) out << dynTr(line);
    return out.join(QStringLiteral(" · "));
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
  // 批4-A 删除/覆盖确认（审计 E07）：用户点击层调用，函数 API 本身
  // 不弹（测试/程序路径不变）。property tqSuppressConfirm=true 时
  // 直接放行（自动化/截图 harness 用，生产默认确认）。
  bool confirmDestructive(const QString& body);
  // 批4-A 禁用态/空状态统一刷新（E07/E08）：预览翻页、段落移动、
  // 歌库/模板/搜索空占位与相关按钮可用性。幂等，可反复调用。
  void refreshControlStates();
  int findReplaceInInput(const QString& find, const QString& repl,
                         bool replaceAll);  // 返回替换处数；all=false 替一处
  bool findNextInInput(const QString& find);
  QDialog* createFindReplaceDialog();
  QDialog* createUsageDialog();
  // 批3-E 顶栏网络测试：直连四引擎+备用线路分阶段真实请求，
  // 每阶段结果/用时/失败原因，可取消（实现 mainwindow_shell.cpp）。
  QDialog* createNetworkTestDialog();
  // 离线测试注入点：非空时直连/备用各只测该 URL（假服务端），
  // timeoutMs 为单阶段超时；生产默认空走真实线路、10 秒。
  void setNetworkTestEndpoints(const QString& directUrl,
                               const QString& backupUrl,
                               int timeoutMs = 10000) {
    netTestDirectUrl_ = directUrl;
    netTestBackupUrl_ = backupUrl;
    netTestTimeoutMs_ = timeoutMs < 100 ? 100 : timeoutMs;
  }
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
  void refreshSearchNetConfigFromSettings();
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
  bool maybePromptGoogleCaptcha(const lyriccore::SearchOutcome& outcome,
                                const QString& title,
                                const QString& artist);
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
  bool clearGithubPat();  // 显式清除 PAT（保存时留空=不改，审计 G11）
  bool hasGithubPat() const { return !ghPat_.isEmpty(); }
  bool githubCreateRepo();   // 手动建仓（私有）
  bool githubSyncPush();     // 索引+单歌文件推送（删除不同步）
  bool githubSyncPull();     // 索引拉取（冲突保留双方）
  QString githubSyncStatus() const { return githubSyncStatus_; }
  QDialog* createGithubSyncDialog();
  // 中央共享歌库对话框（唯一版，mainwindow_library.cpp）：多槽同步
  // 状态、查重查全且失败不上传、同意撤回落盘复核、空正文不载入；
  // 批3集成接批3-A 取消令牌/防重入/阶段状态（对话框内取消钮）。
  // 歌库页与菜单入口均指此函数；services030 旧版已删，不双存。
  QDialog* createCentralLibraryDialogFixed();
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
  // submitted=true 为 Worker 已提交成功回执；false 为 Issues 预填待确认
  void recordFeedbackReceipt(const QString& title, bool submitted = false);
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
  // 下载/有效语言包目录：恒为可写设置目录 ocr-tessdata（批3B 审计
  // F22：旧实现优先随包只读目录，下载写不进或装了识别不认）。
  // 识别前 prepareOcrTessdataDir 把随包包合并进该目录，tesseract
  // --tessdata-dir 只认这一个目录，下载包与随包包同目录共存。
  QString ocrTessdataDir() const;
  QStringList ocrBundledTessdataDirs() const;
  bool prepareOcrTessdataDir() const;  // 合并随包包到可写目录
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
  // 逐页滚动（用户定）：mode -1=跟随全歌 0=本页不滚 1=本页滚
  bool setPageScroll(int pageIdx, int mode);
  int pageScrollMode(int pageIdx) const;
  // 在 afterRow 页后添加滚动文本分页（歌名歌词不滚、只有该页滚；
  // 不打开全歌滚动开关）。文本压成单行，空返回 false。
  bool addScrollTextPage(int afterRow, const QString& text);
  QStringList scrollPageMarkersAfter(int row) const;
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
  // ---- 批3-A 长操作真后台/取消令牌/实时反馈（审计 A L1/L2/L13）----
  // 取消令牌：UI 线程点取消置位并触发 abort 钩子（网络 reply abort/
  // 搜索停止/翻译 cancelAll）；后台线程与阶段边界轮询 isCancelled。
  // 钩子只许做线程安全动作（abort 经 queued 投递、原子置位），
  // 不许直接碰控件。setAbort 时若已取消立即触发，防竞态漏 abort。
  struct OpCancelToken {
    std::atomic<bool> cancelled{false};
    std::mutex mutex;
    std::function<void()> abortHook;
    bool isCancelled() const { return cancelled.load(); }
    void setAbort(std::function<void()> hook) {
      {
        std::lock_guard<std::mutex> lock(mutex);
        abortHook = std::move(hook);
      }
      if (isCancelled()) fireAbort();
    }
    void clearAbort() {
      std::lock_guard<std::mutex> lock(mutex);
      abortHook = nullptr;
    }
    void fireAbort() {
      std::function<void()> hook;
      {
        std::lock_guard<std::mutex> lock(mutex);
        hook = abortHook;
      }
      if (hook) hook();
    }
    void cancel() {
      if (!cancelled.exchange(true)) fireAbort();
    }
  };
  using OpToken = std::shared_ptr<OpCancelToken>;
  // 后台线程进度汇报：只写共享结构，主线程等待循环轮询后上屏，
  // 后台永不直接碰控件。done/total 只报真实分母，无分母报 -1/0。
  struct OpReporter {
    std::mutex mutex;
    QString stage;
    int done = -1;
    int total = 0;
    bool dirty = false;
    void report(const QString& s, int d = -1, int t = 0) {
      std::lock_guard<std::mutex> lock(mutex);
      stage = s; done = d; total = t; dirty = true;
    }
  };
  using OpReporterPtr = std::shared_ptr<OpReporter>;
  enum class OpOutcome { Ok, Fail, Cancelled };
  // 长操作实时反馈：begin/update/end + 用时定时器 + 成败/取消变色。
  // op 栈：嵌套操作（导出内管线、上传内查重、继续搜索内抓正文）
  // 各有帧，内层 end 恢复外层阶段/进度/用时，不再互相覆盖（L1）。
  // done<0 或 total<=0 为忙碌动画（不确定进度）；否则真实百分比，
  // 禁止写死估算百分比（假百分比已清，见批3-A 报告）。
  OpToken beginOpProgress(const QString& stageText, int done = -1,
                          int total = 0, bool cancellable = true);
  void updateOpProgress(const QString& stageText, int done = -1,
                        int total = 0);
  // 异步完成（翻译/更新检查）按令牌结束自己那帧，不误关栈顶。
  void updateOpFrame(const OpToken& token, const QString& stageText,
                     int done = -1, int total = 0);
  void endOpProgress(bool ok, const QString& finalText = QString());
  void endOpFrame(const OpToken& token, OpOutcome outcome,
                  const QString& finalText = QString());
  void endOpCancelled(const QString& finalText = QString());
  OpToken currentOpToken() const;
  // 后台线程的当前令牌（thread_local）：syncHttp 在 worker 线程
  // 取令牌不读 UI 线程的 opStack_，避免数据竞争。
  static OpToken& tlsOpToken() {
    static thread_local OpToken token;
    return token;
  }
  bool currentOpCancelled() const;
  // 真后台执行：work 在 QThread 跑（有事件分发器，云端 OCR 的
  // syncHttp 在本线程自建 NAM 合法），主线程嵌套事件循环等待，
  // 界面/用时/取消按钮全程可响应；reporter 轮询上屏。
  // work 只许碰拷贝数据与 core，不许碰控件/成员共享状态。
  void runOpInBackground(
      const std::function<void(const OpToken&)>& work,
      const OpReporterPtr& reporter = nullptr);
  struct OpProgressGuard {
    MainWindow* w = nullptr;
    bool ok = false;
    QString finalText;
    OpToken token;      // begin 后赋值；空则结束栈顶（旧口径）
    bool cancelled = false;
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
  QPushButton* opCancelBtn_ = nullptr;  // 状态栏取消（模态时对话框内另有）
  // 长操作弹窗反馈（beta.7）：非模态对话框显示开始/阶段/进度/用时，
  // 结束显示成功/失败/取消+原因；成功自动关闭，失败保留待用户关。
  QDialog* opDialog_ = nullptr;
  QLabel* opDialogStage_ = nullptr;
  QProgressBar* opDialogBar_ = nullptr;
  QPushButton* opDialogCancel_ = nullptr;
  QPushButton* opDialogClose_ = nullptr;
  QTimer* opDialogAutoClose_ = nullptr;
  // 审计8：用户关掉长操作弹窗后本轮不再因进度更新重弹（进度转状态栏）；
  // 嵌套失败持久记录，外层结束时合并弹窗，不被外层阶段覆盖。
  bool opDialogDismissed_ = false;
  bool opFailureShowing_ = false;
  QStringList pendingOpFailures_;
  void ensureOpFeedbackDialog();
  void syncOpFeedbackDialog();
  QTimer* opTimer_ = nullptr;
  struct OpFrame {
    QString stage;
    QString speed;
    int done = -1;
    int total = 0;
    bool cancellable = true;
    QElapsedTimer elapsed;
    OpToken token;
  };
  std::vector<OpFrame> opStack_;
  bool lastOpCancelled_ = false;
  QString lastOpOutcome_;  // ok/fail/cancelled（最近结束帧）
  // 旧成员口径保留为栈顶镜像（测试/既有读点不变）。
  QElapsedTimer opElapsed_;
  bool opActive_ = false;
  QString opStageText_;
  QString opSpeedText_;
  int opDone_ = -1;
  int opTotal_ = 0;
  void syncOpMirror();
  void applyOpFrameToUi();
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
  // 输出段落标签（1.1.1 语言；beta.7 差异化配色）：每段落类不同
  // 背景色（主歌/副歌/桥段/预副歌/前奏/间奏/尾声…），labelClassHex_
  // 只存用户按类改过的覆盖（键=classId/other），未改类用 core 单表
  // 类色；labelBgHex_ 保留为 other（未知段落）回退色，旧单一背景色
  // 设置迁移到此。文字色单设，对比不足时自动黑/白保可读。
  QString labelLang_ = QStringLiteral("follow");
  QString labelBgHex_ = QStringLiteral("#335577");
  QString labelTextHex_ = QStringLiteral("#ffffff");
  std::map<QString, QString> labelClassHex_;
  QString effectiveLabelLang() const {
    return labelLang_ == QStringLiteral("follow") ? uiLang_ : labelLang_;
  }
  std::map<std::string, std::array<double, 3>> labelClassOverrides() const {
    std::map<std::string, std::array<double, 3>> out;
    for (const auto& [k, v] : labelClassHex_) {
      const lyriccore::Rgb c = lyriccore::hexToRgb(v.toStdString());
      out[k.toStdString()] = {c.r, c.g, c.b};
    }
    if (!out.count("other")) {
      const lyriccore::Rgb c = lyriccore::hexToRgb(labelBgHex_.toStdString());
      out["other"] = {c.r, c.g, c.b};
    }
    return out;
  }
  // 某段落名的标签背景/文字色（预览色块/列表/详情与导出同源解析）。
  std::pair<QString, QString> labelColorsFor(
      const std::string& sectionName) const {
    double r = 0, g = 0, b = 0;
    lyriccore::resolveSectionLabelColor(
        sectionName.empty() ? std::string("主歌一") : sectionName,
        labelClassOverrides(), &r, &g, &b);
    const lyriccore::Rgb pref =
        lyriccore::hexToRgb(labelTextHex_.toStdString());
    const auto fg = lyriccore::readableLabelTextColor(
        {r, g, b}, {pref.r, pref.g, pref.b});
    auto hex = [](double x, double y, double z) {
      return QStringLiteral("#") +
             QString::fromUtf8(lyriccore::rgbToHex(lyriccore::Rgb{x, y, z}))
                 .toLower();
    };
    return {hex(r, g, b), hex(fg[0], fg[1], fg[2])};
  }
  // 某类的当前色（覆盖优先，否则 core 默认），设置区色块回填用。
  QString labelClassHexFor(const QString& classId) const {
    auto it = labelClassHex_.find(classId);
    if (it != labelClassHex_.end()) return it->second;
    if (classId == QStringLiteral("other")) return labelBgHex_;
    for (const auto& d : lyriccore::sectionLabelClassDefaults())
      if (QString::fromUtf8(d.classId) == classId)
        return QStringLiteral("#") +
               QString::fromUtf8(
                   lyriccore::rgbToHex(lyriccore::Rgb{d.r, d.g, d.b}))
                   .toLower();
    return labelBgHex_;
  }
  template <typename Opt> void applyLabelOptions(Opt& opt) const {
    opt.labelLang = effectiveLabelLang().toStdString();
    opt.labelBgColor =
        lyriccore::hexToRgb(labelBgHex_.toStdString());
    opt.labelTextColor =
        lyriccore::hexToRgb(labelTextHex_.toStdString());
    for (const auto& [k, v] : labelClassOverrides())
      opt.labelClassColors[k] = lyriccore::Rgb{v[0], v[1], v[2]};
  }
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
  int searchEnginesDone_ = 0;   // 每来源真实完成数（进度分母=引擎数）
  lyriccore::SearchQuery lastSearchQuery_;  // 继续搜索复用同一查询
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
  double zhBaseSize_ = lyriccore::kBaseZhSizeAt720;  // 默认100@720（2026-12-31 用户定）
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
  bool themeCardsDeferred_ = false;  // beta.6：构造期延后主题缩略图渲染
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
  OpToken translateOpToken_;    // 翻译帧令牌（取消/换腿阶段按帧更新）
  bool translateCancelled_ = false;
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
  // expand-to-fit 超限提示（beta.7）：全歌评估，空串=无问题。
  QString textFitWarning() const;
  // 审计14：Tiny/Unreadable 导出前弹窗确认（重分页/拆行），取消不导出。
  bool confirmTextFitExport();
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
  OpToken updateOpToken_;       // 更新检查帧令牌
  bool updateCheckCancelled_ = false;
  class QNetworkReply* updateReply_ = nullptr;  // 在途检查 reply（取消 abort）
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
  QString netTestDirectUrl_, netTestBackupUrl_;  // 批3-E 测试注入（默认空）
  int netTestTimeoutMs_ = 10000;
  lyriccore::EnzonicUsage enzonicServerUsage_;  // 最近一次服务端汇总
  int lastEnzonicAlert_ = 0;
  std::vector<lyriccore::FeedbackIssue> feedbackIssues_;
  QString ocrPackBaseUrl_;  // 空=core 钉版地址；测试注入假服务端
  // 服务类长操作防重入（对话框连点/嵌套事件循环期间重复触发）
  bool githubOpInFlight_ = false;
  bool downloadInFlight_ = false;
  bool ocrPackInFlight_ = false;
  bool feedbackListInFlight_ = false;
  lyriccore::OcrEngineConfig loadOcrEngineConfig();
  lyriccore::OcrResult cloudOcrTransport(
      const std::string& imagePath,
      const lyriccore::CloudOcrConfig& config);
  QTimer* draftTimer_ = nullptr;
  QString draftFilePath() const;
  void scheduleDraftSave();
  struct SyncHttpResult { int status = 0; QByteArray body; bool networkError = false; bool timeout = false; QMap<QString, QString> headers; bool cancelled = false; };
  SyncHttpResult syncHttp(
      const QString& method, const QString& url, const QByteArray& body,
      const QString& bearerToken = QString(),
      const std::map<QString, QString>& extraHeaders = {});
  SyncHttpResult githubApi(const QString& method, const QString& path,
                           const QByteArray& body = QByteArray());
  QString githubApiBase() const;
  QStringList categoryNamesForSong(const lyriccore::LibSong& song) const;
  // ---- 0.4.0 状态 ----
  // 批3B 单一来源：adv_ 是 67 字段唯一权威；fontFamily_/zhBaseSize_/
  // maxChars_ 等 UI 成员只是镜像。保存/存预设前 syncAdvFromUi 把
  // UI 镜像写回 adv_ 全字段；载入/应用预设后 syncUiFromAdv 把
  // adv_ 全字段推回 UI（含此前 16 个双轨字段）。presentFields 非空
  // 时只同步预设中实际存在的字段（部分预设不重置未写字段，审计 G6）。
  void syncAdvFromUi();
  void syncUiFromAdv(const QStringList& presentFields = {});
  // 翻译九家密钥 + GitHub PAT 旧明文迁移（loadSettingsNow 调用；
  // 逐键 secret_store 迁移，失败键保留原文件并在状态栏点名）。
  void migratePlaintextSecrets(const QString& iniPath);
  lyriccore::Settings adv_;  // 高级设置（67 字段口径，预设共用）
  ManualStyleOverrides manual_;  // 逐字段手选覆盖主题（beta.2）
  int previewSelLine_ = -1, previewSelChar_ = -1;
  bool previewSelWholeLine_ = false;
  void markManualStyle(const QString& field);
  QString manualStyleSummary() const;
  void fillManualPreviewOpt(PreviewCanvas::Options& opt) const;
  void refreshPreviewEditPanel();
  bool syncSongTextToInput();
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
  void fillNextLinePreviewOpt(int pageIdx, PreviewCanvas::Options& opt) const;
  // 批4集成 C⑥ caller：全歌装饰基准（整首最长行/最大块，与 .pro
  // 导出同一 fitBlock/估宽口径）+ 歌名跟随档 + 字距填入预览选项；
  // 主预览与放大查看共用，翻页装饰不跳动。实现 mainwindow_preview。
  void fillSongBasisPreviewOpt(PreviewCanvas::Options& opt) const;
  const lyriccore::ThemeStyle* resolveTheme(const QString& id) const;
  void applyAdvToProOptions(lyriccore::ProOptions& opt) const;
  void applyAdvToPptxOptions(lyriccore::PptxOptions& opt) const;
  // 批3-D 文件夹批量同源：高级设置同一套组装，但逐页主题/标签分组
  // 页取被导出歌曲自身的（不串当前歌的 pageThemes_/pages_），且不
  // 触发当前输入保鲜重跑（保鲜由文件夹导出入口统一做一次）。
  void applyAdvToProOptionsFor(lyriccore::ProOptions& opt,
                               const std::map<int, QString>& pageThemes,
                               const std::vector<lyriccore::Page>& labelPages) const;
  void applyAdvToPptxOptionsFor(lyriccore::PptxOptions& opt,
                                const std::map<int, QString>& pageThemes) const;
  // 批3集成：组装所需成员的值快照。文件夹批量真后台在后台线程
  // 用入口快照组装每首选项，与单首同一套逻辑且不与主线程改
  // 设置竞态；For 版 = 取当前快照委托快照版，单首行为不变。
  struct AdvExportSnapshot {
    lyriccore::Settings adv;
    QString labelLang;       // effectiveLabelLang() 入口值
    QString labelBgHex;
    QString labelTextHex;
    std::map<QString, QString> labelClassHex;  // 差异化类色覆盖
    QString previewBgPath;        // pptx 背景图
    QString previewBgVideoPath;   // pro 背景视频引用
    std::vector<lyriccore::ThemeStyle> importedThemes;
    ManualStyleOverrides manual;
    QString fontFamily, textColorHex;
    bool bold = true, italic = false;
    int align = 2;
    double lineHeight = 1.0;
  };
  AdvExportSnapshot advExportSnapshot() const;
  static const lyriccore::ThemeStyle* resolveThemeIn(
      const QString& id,
      const std::vector<lyriccore::ThemeStyle>& importedThemes);
  static void applyAdvToProOptionsFor(
      lyriccore::ProOptions& opt,
      const std::map<int, QString>& pageThemes,
      const std::vector<lyriccore::Page>& labelPages,
      const AdvExportSnapshot& snap, bool applyManual = true);
  static void applyAdvToPptxOptionsFor(
      lyriccore::PptxOptions& opt,
      const std::map<int, QString>& pageThemes,
      const AdvExportSnapshot& snap, bool applyManual = true);
};
