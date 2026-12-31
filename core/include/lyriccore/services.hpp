#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "lyriccore/json.hpp"     // JsonValue / IdGen
#include "lyriccore/library.hpp"  // Library/LibSong（共享歌库同步）
namespace lyriccore {
// 更新检查 / 反馈入口 / 共享歌库手动同步的 core 骨架。
// 全部网络经可注入 transport，core 不真发请求、不写死生产密钥/端点；
// app 层注入真实 HTTP 实现与配置。线路口径：直连优先、备用线路兜底，
// 明确拒绝（401）不回退（项目网络总原则）。

// ---- 可注入传输 -----------------------------------------------------------
struct HttpRequest {
  std::string method = "GET";
  std::string url;
  std::map<std::string, std::string> headers;
  std::string body;
};
struct HttpResponse {
  int status = 0;        // 0 = 未拿到 HTTP 响应（网络层失败）
  std::string body;
  std::string error;     // 网络层错误说明（status==0 时）
};
using HttpTransport = std::function<HttpResponse(const HttpRequest&)>;

// ---- 版本比较 -------------------------------------------------------------
// 解析 "1.8.1" / "v1.8" / "1.8.1-beta.2"（预发布后缀忽略，只比数字段）；
// 无效（空/非数字段）返回 nullopt。
std::optional<std::vector<long long>> parseVersion(const std::string& v);
// -1/0/1；任一无效返回 0（不误报有更新）。缺段按 0 补（1.8 == 1.8.0）。
int compareVersions(const std::string& a, const std::string& b);
bool isNewerVersion(const std::string& candidate, const std::string& current);

// ---- 更新检查 -------------------------------------------------------------
struct UpdateConfig {
  std::string repo;            // "owner/repo"，注入（不写死）
  std::string currentVersion;  // 如 "1.8.1"
  std::string directApiBase = "https://api.github.com";  // GitHub API 直连
  std::string backupApiBase;   // 备用线路 API 基址；空 = 无备用
  // 平台提示（"windows"/"macos"/"linux"，也可为任意子串）：选附件时
  // 优先名称/地址匹配该平台的附件；空 = 首个附件（兼容旧行为）。
  std::string platform;
};
// 本工具默认更新/反馈仓库（Qt 原生版独立仓，2026-12-16 建仓）。
// 这是产品默认值而非生产密钥/线路端点：备用线路基址仍由 app 注入。
std::string defaultUpdateRepo();
// 默认更新配置：repo=defaultUpdateRepo()、直连 GitHub API、
// backupApiBase/platform 由调用方注入（空 = 无备用/不挑附件）。
UpdateConfig defaultUpdateConfig(const std::string& currentVersion,
                                 const std::string& platform = "",
                                 const std::string& backupApiBase = "");
struct ReleaseAsset {
  std::string name;
  std::string downloadUrl;
};
struct UpdateResult {
  bool ok = false;               // 是否拿到可解析的发布信息
  bool updateAvailable = false;  // 最新版 > 当前版
  std::string latestVersion;     // 去掉 v 前缀的 tag
  std::string releaseUrl;        // html_url
  std::string downloadUrl;       // 选中附件 browser_download_url（无则空）
  std::string downloadName;      // 选中附件名
  std::string sha256Url;         // 同名 .sha256 附件地址（无则空）
  std::vector<ReleaseAsset> assets;  // 全部附件（自动下载选线/校验用）
  std::string usedRoute;         // "direct" / "backup" / ""（未成功）
  std::string error;
  std::vector<std::string> attemptedUrls;  // 实际尝试顺序（测试/日志用）
};
// GET {base}/repos/{repo}/releases?per_page=30（含 prerelease
// beta，/releases/latest 不含预览版）：先直连；仅网络失败/5xx 时
// 走备用线路；401 等明确拒绝不回退。repo/transport 缺失直接报错不发请求。
UpdateResult checkForUpdate(const UpdateConfig& config,
                            const HttpTransport& transport);

// 发布附件（名称 + 下载地址）；平台附件选择与发布 JSON 解析抽为纯函数，
// app 层异步网络拿到响应体后复用同一口径，不必阻塞 UI 走同步 transport。
// 选附件：platform 非空时先找名称/地址匹配平台的（windows/win/.exe、
// macos/mac/osx/darwin/.dmg、linux，或提示本身作子串，大小写不敏感），
// 无匹配或 platform 为空时取首个非空地址；全空返回空串。
std::string selectReleaseAssetUrl(const std::vector<ReleaseAsset>& assets,
                                  const std::string& platform);
// 解析 releases 列表（跳 draft、取最高版含 beta）或单对象响应体；
// usedRoute/attemptedUrls 由调用方填。解析失败 ok=false + error。
UpdateResult parseUpdateReleaseJson(const std::string& body,
                                    const std::string& currentVersion,
                                    const std::string& platform = "");

struct DownloadRoute {
  std::string name;  // "github" / "enzonic" / "pluwen" / "backup"
  std::string url;
};
// 下载线路顺序：GitHub 直连（主）-> Enzonic 备用镜像（配置才启用，
// 用量 >=100% 自动跳过切其它线路）-> 普鲁文（配置分享）-> 备用线路；
// 空地址跳过、重复地址去重。普鲁文分享 id 须配置（Qt 包与 Electron
// 包不混放同一分享，未配置时该腿自动跳过、不报错）。
std::vector<DownloadRoute> updateDownloadRoutes(
    const std::string& githubUrl, const std::string& enzonicUrl,
    const std::string& pluwenUrl, const std::string& backupUrl,
    bool enzonicExhausted);
std::vector<DownloadRoute> updateDownloadRoutes(
    const std::string& githubUrl, const std::string& pluwenUrl,
    const std::string& backupUrl);
std::vector<DownloadRoute> updateDownloadRoutes(
    const std::string& githubUrl, const std::string& backupUrl);

// ---- Enzonic 线路用量（150 GB/月）---------------------------------------
// 官方接口 GET /v1/usage（panel.enzonic.com/api/cloud/v1）存在，但须
// 账号 Bearer token——公开分发包绝不内嵌 token。故客户端只认两种口径：
// ① 服务端可选汇总端点（镜像应用公开 /usage-summary，token 只放服务端
// 环境变量，响应形状见 parseEnzonicUsageJson）；② 本地估算（本机经
// Enzonic 线路下载字节累计，按自然月重置，只代表本机、非全账号）。
// 80/90/95% 提醒，>=100% 自动切 GitHub/普鲁文等其它线路。
inline constexpr long long kEnzonicMonthlyLimitBytes = 150LL * 1000 * 1000 * 1000;
struct EnzonicUsage {
  bool ok = false;                    // 是否有可用口径（服务端或本地）
  long long usedBytes = 0;            // 显示口径已用字节
  long long limitBytes = kEnzonicMonthlyLimitBytes;
  long long localBytes = 0;           // 本机累计（本地估算口径）
  double percent = 0;                 // 有效百分比（服务端/本地取高，保安全）
  int alertLevel = 0;                 // 0 / 80 / 90 / 95 / 100
  bool exhausted = false;             // percent >= 100
  std::string source;                 // "server" / "local-estimate" / ""
  std::string periodStart, periodEnd; // 服务端给的计费周期（可空）
};
int enzonicUsageAlertLevel(double percent);
// 解析用量响应：① 汇总端点 {used_bytes|bandwidth_bytes|usedBytes,
// limit_bytes?, period_start?, period_end?}；② 官方 /v1/usage 形状
// {products:{deploy:{metrics:[{key,label,used,limit,unit,percent}]}}}
// （挑 bandwidth/traffic/transfer 指标，unit 支持 B/KB/MB/GB/TB，
// 无 unit 且 limit 约 150 按 GB）。解析不出带宽指标 ok=false，不编造。
EnzonicUsage parseEnzonicUsageJson(const std::string& body);
// 合并服务端（可为 !ok）与本地累计：显示取服务端（无则本地估算），
// 有效百分比取两者高者（本地单独超额也必然超额），据此定提醒/切线。
EnzonicUsage mergeEnzonicUsage(const EnzonicUsage& server,
                               long long localBytes);
// Enzonic 镜像地址组装：配置可为模板（含 {name}/%1 占位，替换为附件名；
// {url} 替换为 GitHub 原地址编码）、以 /download 结尾的单包端点（原样，
// 2026-12-17 实测 jksearch-express.enzonic.dev/download 形状）、或基址
// （拼 /download/<附件名>）。空配置/空附件名（模板外）返回空。
std::string enzonicMirrorUrl(const std::string& mirrorConfig,
                             const std::string& assetName,
                             const std::string& githubUrl = "");
// 普鲁文协议（Electron main.js pluwen* 口径）：POST
// {base}/api/shares/{id}/token {password:""} -> {token}；GET
// {base}/api/shares/{id}（Cookie share_{id}_token=...）-> {files:[{id,name}]}；
// 下载 {base}/api/shares/{id}/files/{fileId}（带同一 Cookie）。
struct PluwenConfig {
  std::string base = "https://file.pluwen.com";
  std::string shareId;  // 配置注入，默认空 = 该腿关闭
};
std::string pluwenTokenUrl(const PluwenConfig& cfg);
std::string pluwenShareUrl(const PluwenConfig& cfg);
std::string pluwenCookieHeader(const PluwenConfig& cfg,
                               const std::string& token);
std::string parsePluwenToken(const std::string& json);
// 按文件名精确找文件 id，找不到返回空（静默跳过该腿）。
std::string parsePluwenFileId(const std::string& shareJson,
                              const std::string& assetName);
std::string pluwenFileUrl(const PluwenConfig& cfg,
                          const std::string& fileId);

// ---- 反馈入口 -------------------------------------------------------------
enum class FeedbackCategory { Bug, Suggestion, Question, Other };
std::string feedbackCategoryCode(FeedbackCategory c);  // bug/suggestion/...
FeedbackCategory parseFeedbackCategory(const std::string& code);  // 非法->Other

struct FeedbackForm {
  FeedbackCategory category = FeedbackCategory::Other;
  std::string title;
  std::string body;
  std::string contact;      // 可选；填了须像邮箱（含 @ 且两侧非空）
  std::string appVersion;
  std::string uiLangCode;   // 五语代码，非法组装时回退 zh-CN
  std::string platform;     // 如 "windows" / "macos"，注入
};
// 校验：返回错误码列表（title_empty/title_too_long/body_empty/body_too_long/
// contact_invalid），空 = 通过。长度按字节计（上限宽松，只防误填整篇日志）。
std::vector<std::string> validateFeedback(const FeedbackForm& form);
// 组装请求体 JSON（字段 trim、语言回退）；不校验，调用方先 validate。
// 这是私有反馈端点的形状，含 contact；公开 GitHub Issue 形状见下，
// 两者不要混用（公开渠道绝不带联系方式）。
JsonValue buildFeedbackPayload(const FeedbackForm& form);

// ---- 反馈 -> GitHub Issues（公开渠道，无 token 也能用）---------------------
// app 内不放任何 token，故不能 POST Issues API；改为组装预填 URL，
// 由系统浏览器打开，用户在 GitHub 页面确认后自行提交。
// 标题带分类前缀 "[bug] ..."；正文末尾附版本/平台/界面语言页脚；
// contact 默认不进 URL/正文（公开 Issue 会暴露邮箱，隐私优先），
// 需要联系方式时由用户在 GitHub 页面自行决定是否填写。
// repo 可为 "owner/repo" 或完整 https://github.com/owner/repo；
// repo 无效（空/含空白/段数不对）返回空串。纯组装、不校验表单、
// 不发请求；调用方先 validateFeedback。
std::string buildGithubIssueUrl(const std::string& repo,
                                const FeedbackForm& form);
// Issues API 形状 {title, body, labels:[分类]}（将来有服务端代发时用）；
// 同样不含 contact。纯组装、不发请求。
JsonValue buildFeedbackIssuePayload(const FeedbackForm& form);

struct FeedbackResult {
  bool ok = false;
  int status = 0;
  std::string error;
  std::vector<std::string> validationErrors;
};
// 提交反馈：校验不过/端点为空/无 transport 时不发请求；2xx 视为成功。
// endpoint 注入（不写死生产地址）；本骨架不真发，测试用假服务端断言。
FeedbackResult submitFeedback(const FeedbackForm& form,
                              const std::string& endpoint,
                              const HttpTransport& transport);

// ---- 反馈 Worker 腿（Issues 镜像 + TG 推送由服务端触发，邮件腿关）----
// 现有反馈 Worker（Electron FBK_DIRECT）POST {base}/submit
// {content,type,contact?,version} -> {ok,id}；服务端存 D1、镜像
// GitHub Issues、推送 TG。邮件腿未启用（Resend 未配置），本工具
// 不发邮件、也不假装已发。Worker 不通时 app 层回退 Issues 预填页。
struct FeedbackRoutesConfig {
  std::string workerBase = "https://feedback.ckaylechou.de5.net";
  std::string issuesRepo;       // 空 = defaultUpdateRepo()
  bool tgLegEnabled = true;     // 服务端触发（尽力推送）
  bool emailLegEnabled = false; // 邮件关：恒 false，配置也不能打开
};
FeedbackRoutesConfig defaultFeedbackRoutes();
// Worker 形状 payload：content=标题+正文，type=问题/建议/其他
// （Electron fbkTypeStd 口径），contact 仅进私有 Worker、不进 Issues。
JsonValue buildFeedbackWorkerPayload(const FeedbackForm& form);
// 解析 Worker 响应 id（id/feedbackId/number）；ok=false 或无 id 返回空。
std::string parseFeedbackWorkerId(const std::string& json);

// ---- 共享歌库手动同步 -----------------------------------------------------
// 只同步歌库（歌曲 + 分类树），不碰设置/主题/学员数据。
// 合并口径：远端新增 -> 加入本地；同 id 内容相同 -> 不变；
// 同 id 内容不同（冲突）-> 保留双方（本地原样，远端副本换新 id 加入）；
// 删除不同步：远端没有的本地歌曲保留，本地没有而远端有的按新增加入
// （即本地删过的歌同步后会回来，这是“删除不同步”的既定代价）。
struct SharedSyncResult {
  int added = 0;      // 远端新增加入
  int conflicts = 0;  // 冲突保留双方（远端副本数）
  int unchanged = 0;  // 同 id 同内容
  int skipped = 0;    // 远端无效歌曲（清洗后丢弃）
  std::vector<std::string> conflictSongIds;  // 冲突副本的新 id
};
SharedSyncResult mergeSharedLibrary(Library& local, const Library& remote,
                                    const IdGen& gen = {});

// ---- 更新自动下载校验（0.3.0）----
// 解析 .sha256 文件内容（"<hex>  <name>" 或纯 hex）取期望哈希；
// assetName 非空且文件含多行时按名匹配。取不到返回空。
std::string parseSha256File(const std::string& text,
                            const std::string& assetName = "");
bool isSha256Hex(const std::string& s);

// ---- base64（GitHub Contents API 用）----
std::string base64Encode(const std::string& data);
std::string base64Decode(const std::string& data);  // 忽略空白，非法返回空

// ---- GitHub 歌库同步（0.3.0，只歌库）----
// 形状对齐 Electron ssGh*：仓库内 library-index.json（{version:1,
// updatedAt,songs:[{id,title,artist,lyrHash,categories,updatedAt,sha,
// lastDevice}]}）+ songs/<id>.json 单歌文件（categories 存分类名）。
// 删除不同步、冲突保留双方（mergeSharedLibrary）、去重以歌词哈希为主。
std::string lyricHash(const std::string& lyrics);  // ssLyrHash 双32位，空歌词空串
struct GithubSyncEntry {
  std::string id, title, artist, lyrHash, sha, lastDevice;
  std::vector<std::string> categories;
  double updatedAt = 0;
};
JsonValue buildLibraryIndex(const Library& lib, double updatedAtMs,
                            const std::string& lastDevice = "");
std::vector<GithubSyncEntry> parseLibraryIndex(const std::string& json);
// 单歌同步文件 JSON 文本（categories 为分类名）；解析回 LibSong
// （categories 原样为名，normalizeLibrary 时映射回 id）。
std::string serializeSongSyncFile(const LibSong& song,
                                  const std::vector<std::string>& catNames);
std::optional<LibSong> parseSongSyncFile(const std::string& json);
// Contents API：路径/建仓/写文件 payload 与响应解析（纯组装不发请求）。
std::string githubContentsPath(const std::string& owner,
                               const std::string& repo,
                               const std::string& path);
JsonValue buildGithubCreateRepoPayload(const std::string& name,
                                       bool isPrivate = true);
JsonValue buildGithubPutFilePayload(const std::string& message,
                                    const std::string& contentUtf8,
                                    const std::string& sha = "");
struct GithubFile { bool ok = false; std::string sha; std::string content; };
GithubFile parseGithubContentsFile(const std::string& json);
bool validGithubOwnerRepo(const std::string& owner, const std::string& repo);

// ---- 反馈回执/列表（0.3.0，Issues 状态查询）----
struct FeedbackIssue {
  long long number = 0;
  std::string title, state, htmlUrl, createdAt, updatedAt;
  bool isPullRequest = false;
};
std::vector<FeedbackIssue> parseFeedbackIssues(const std::string& json);

}  // namespace lyriccore
