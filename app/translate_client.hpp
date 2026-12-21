#pragma once
// 翻译网络层骨架（app 层）：直连优先、备用线路兜底。
//
// 网络总原则（与现有 Electron 版一致）：
//   1. 先直连；只有网络错误 / 超时 / 服务端 5xx 才改走备用线路；
//   2. 提供方明确拒绝（401 / 403，密钥无效或无权限）立即失败、不回退；
//   3. 无密钥且接口需要密钥时优雅降级：发 finished 信号说明未配置，
//      不发请求、不死等、不崩溃（调用方可据此改用本地方式或提示填密钥）。
// 日志只记线路、状态码、耗时、文本长度与目标语言；
// 绝不记歌词正文、译文正文与密钥。
//
// 接口形状核实来源（2026-12-16 实读
// ../files/desktop-lyric-tool/app/index.html，未联调真实接口）：
//   - AI 翻译（aiTranslateText / aiChatText，约 19645–19772 行）：9 家提供方
//     中 8 家为 OpenAI 兼容 POST {endpoint}（…/chat/completions），请求头
//     Authorization: Bearer <密钥>，请求体
//     {"model":…,"messages":[{"role":"system","content":…},
//      {"role":"user","content":歌词}],"temperature":0,"max_tokens":4096}，
//     响应取 choices[0].message.content（字符串或 [{text}] 数组）；
//     Claude 为 POST /v1/messages、x-api-key 头，响应取 content[].text。
//     系统提示词与语言名表照 Electron 版原文（见 .cpp）。
//   - 机器翻译（googleTranslate / mymemoryTranslate，约 17388–17426 行）：
//     Google GET translate_a/single?client=gtx&sl=auto&tl=…&dt=t&q=…，
//     响应为数组，译文 = d[0] 各段 [0] 拼接；MyMemory GET
//     api.mymemory.translated.net/get?q=…&langpair=源|目标，响应取
//     responseData.translatedText。两者均无密钥、15 秒超时。
//   - 备用线路（wmFetchRelayText，约 6157 行）：Electron 现有备用线路是
//     GET {RELAY_BASE}/fetch?url=<编码后的目标 URL>，响应
//     {ok,kind,url,title,text,truncated}，只用于抓取页面；AI 翻译的 POST
//     在 Electron 里没有走备用线路的通道（aiPost 只直连）。
// 线路选择（[translate] 2026-12-16 补齐）：
//   - 已注入 AI 直连地址且有密钥：AI 直连优先；网络错误/超时/5xx 且
//     fallbackBaseUrl（备用线路基址注入点，默认空、生产路由未定案不填）
//     非空时，同一请求形状 POST 到备用线路（待与备用线路服务端对齐，
//     未核实前不要假设线上备用线路已支持该 POST）。
//   - 无密钥或未注入 AI 地址：优雅降级走无密钥机翻——Google gtx 直连
//     优先，网络错误/超时/5xx 改走 MyMemory 兜底；401/403 等明确
//     拒绝不回退。allowMachineFallback=false 时无密钥只报未配置、
//     不发请求（离线测试/显式禁用用）。
// 解析函数兼容 OpenAI / Claude / Google / MyMemory 四种已核实形状。
// 请求构造与响应解析均为可替换函数（setRequestBuilder /
// setResponseParser），接线时按最终选定的提供方替换即可，不必改本类逻辑。
//
// 并发：可同时发多个 translate()，各自独立走线路；finished 信号不带
// 请求编号，按完成先后发出，调用方若需一一对应请串行调用。
#include <QByteArray>
#include <QNetworkRequest>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QStringList>
#include <QVector>
#include <functional>
#include <memory>
#include <utility>

class QNetworkAccessManager;
class QNetworkReply;

class TranslateClient : public QObject {
  Q_OBJECT
 public:
  struct Config {
    // 直连地址：提供方接口根地址或完整 …/chat/completions 地址均可
    // （默认构造器对前者自动补 /chat/completions）。
    QUrl directBaseUrl;
    // 备用线路地址：可空（空 = 不兜底）；形状同上，见文件头待对齐说明。
    QUrl fallbackBaseUrl;
    QString apiKey;                 // 可空（无密钥接口或未配置）
    QString model;                  // AI 翻译模型名；默认构造器需要
    QString authStyle;              // bearer（默认）/ anthropic（Claude）
    bool requiresApiKey = true;     // AI 接口是否需要密钥
    int timeoutMs = 15000;          // 每腿超时（Electron 机翻 15s、AI 30s）
    // 无密钥机翻两腿的基址注入点（离线测试注入假服务端用）；空 =
    // Electron 已核实的 Google gtx / MyMemory 官方地址（见 .cpp）。
    // 与 fallbackBaseUrl 不同：那是备用线路（生产路由）注入点，默认空。
    QUrl machineDirectBaseUrl;
    QUrl machineFallbackBaseUrl;
    bool allowMachineFallback = true;  // 无密钥时走无密钥机翻线路
  };

  // 一次请求的完整产物：请求头/地址 + 请求体（GET 类接口 body 可空，
  // 此时 .cpp 改用 GET 发送）。
  struct BuiltRequest {
    QNetworkRequest request;
    QByteArray body;
  };
  using RequestBuilder = std::function<BuiltRequest(
      const QUrl& baseUrl, const QString& text, const QString& targetLang,
      const Config& config)>;
  // 解析成功返回 true 并填 outTranslated；失败返回 false 并填 outError。
  using ResponseParser = std::function<bool(const QByteArray& body,
                                            QString* outTranslated,
                                            QString* outError)>;

  explicit TranslateClient(QObject* parent = nullptr);
  ~TranslateClient() override;

  void setConfig(const Config& config) { config_ = config; }
  Config config() const { return config_; }
  void setDirectBaseUrl(const QUrl& url) { config_.directBaseUrl = url; }
  void setFallbackBaseUrl(const QUrl& url) { config_.fallbackBaseUrl = url; }
  void setApiKey(const QString& key) { config_.apiKey = key; }
  void setModel(const QString& model) { config_.model = model; }
  void setRequiresApiKey(bool required) { config_.requiresApiKey = required; }
  // 超时下限 100ms，防止误配 0 导致立即超时。
  void setTimeoutMs(int ms) { config_.timeoutMs = ms < 100 ? 100 : ms; }

  // 替换请求/响应形状；传空 std::function 恢复默认形状。
  void setRequestBuilder(RequestBuilder builder);
  void setResponseParser(ResponseParser parser);

  // 异步翻译：结果一律经 finished 信号回传（含未配置等降级情况，
  // 降级信号经事件循环异步发出，调用方无需区分同步/异步）。
  void translate(const QString& text, const QString& targetLang);
  // 取消全部在途请求（不发 finished 信号）。
  void cancelAll();


  // AI 提供方注册表（0.3.0）：9 家照 Electron AI_PROVIDERS（端点/模型/
  // 鉴权/密钥存储键），顺序照 AI_PROVIDER_ORDER。默认端点可配置：
  // 界面端点框覆盖 endpoint，留空用注册表默认。
  struct AiProvider {
    QString id, name, endpoint, authStyle, storageKey;
    QStringList models;
  };
  static QVector<AiProvider> aiProviders();
  static const AiProvider* aiProviderById(const QString& id);

  // 目标语言集：照 Electron AI_LANG_NAMES（index.html 约 19626 行）
  // 14 种（code, 原生名）；界面下拉与校验共用此单一来源。
  static QVector<std::pair<QString, QString>> targetLanguages();
  static bool isSupportedTargetLang(const QString& code);
  static QString targetLangName(const QString& code);

  // 默认形状（公开以便单测与接线时复用/对照）。
  static BuiltRequest defaultBuildRequest(const QUrl& baseUrl,
                                          const QString& text,
                                          const QString& targetLang,
                                          const Config& config);
  // 无密钥机翻形状：Google gtx GET（baseUrl 空用官方地址；注入基址
  // 时在其路径后补 /translate_a/single，已以该路径结尾则原样用）。
  static BuiltRequest googleBuildRequest(const QUrl& baseUrl,
                                         const QString& text,
                                         const QString& targetLang,
                                         const Config& config);
  // MyMemory GET（baseUrl 空用官方地址；注入基址时补 /get）。
  static BuiltRequest myMemoryBuildRequest(const QUrl& baseUrl,
                                           const QString& text,
                                           const QString& targetLang,
                                           const Config& config);
  static bool defaultParseResponse(const QByteArray& body,
                                   QString* outTranslated, QString* outError);

 signals:
  void finished(bool ok, const QString& translated,
                const QString& errorMessage);
  // 批3-A 实时阶段：每腿开始发线路代码（ai-direct/ai-backup/
  // machine-direct/machine-backup），界面据此更新阶段文案，
  // 直连换备用不再无声（审计 L5）。
  void legChanged(const QString& legCode);

 private:
  struct Job;  // 一次 translate() 的状态（.cpp 内定义）
  enum class Leg { AiDirect, AiFallback, MachineDirect, MachineFallback };
  void startLeg(const std::shared_ptr<Job>& job, Leg leg);
  void onReplyFinished(const std::shared_ptr<Job>& job, QNetworkReply* reply,
                       Leg leg, bool timedOut);
  void failAsync(const QString& message);  // 降级：异步发失败信号

  Config config_;
  QNetworkAccessManager* nam_ = nullptr;
  RequestBuilder builder_;
  bool customBuilder_ = false;  // 注入的 builder 覆盖全部腿的形状
  ResponseParser parser_;
};
