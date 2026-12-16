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
};
struct UpdateResult {
  bool ok = false;               // 是否拿到可解析的发布信息
  bool updateAvailable = false;  // 最新版 > 当前版
  std::string latestVersion;     // 去掉 v 前缀的 tag
  std::string releaseUrl;        // html_url
  std::string downloadUrl;       // 首个附件 browser_download_url（无则空）
  std::string usedRoute;         // "direct" / "backup" / ""（未成功）
  std::string error;
  std::vector<std::string> attemptedUrls;  // 实际尝试顺序（测试/日志用）
};
// GET {base}/repos/{repo}/releases/latest：先直连；仅网络失败/5xx 时
// 走备用线路；401 等明确拒绝不回退。repo/transport 缺失直接报错不发请求。
UpdateResult checkForUpdate(const UpdateConfig& config,
                            const HttpTransport& transport);

struct DownloadRoute {
  std::string name;  // "github" / "backup"
  std::string url;
};
// 下载线路顺序：GitHub 直连 -> 备用线路；空地址跳过、重复地址去重。
std::vector<DownloadRoute> updateDownloadRoutes(
    const std::string& githubUrl, const std::string& backupUrl);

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
JsonValue buildFeedbackPayload(const FeedbackForm& form);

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
}  // namespace lyriccore
