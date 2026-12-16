#include "lyriccore/services.hpp"
#include <algorithm>
#include <cctype>
#include "lyriccore/i18n.hpp"
namespace lyriccore {
namespace {
std::string trim(const std::string& s) {
  std::size_t b = 0, e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}
std::string stripTrailingSlash(std::string s) {
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}
std::string toLowerAscii(std::string s) {
  for (char& ch : s)
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return s;
}
// RFC 3986 百分号编码：unreserved 原样，其余 UTF-8 字节 %XX（空格 %20）。
std::string urlEncode(const std::string& s) {
  static const char* kHex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char ch : s) {
    if (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
      out += static_cast<char>(ch);
    } else {
      out += '%';
      out += kHex[ch >> 4];
      out += kHex[ch & 0xF];
    }
  }
  return out;
}
bool sameSongContent(const LibSong& a, const LibSong& b) {
  std::vector<std::string> ca = a.categories, cb = b.categories;
  std::sort(ca.begin(), ca.end());
  std::sort(cb.begin(), cb.end());
  return a.title == b.title && a.artist == b.artist && a.lyrics == b.lyrics &&
         ca == cb && a.themes == b.themes && a.titlePage == b.titlePage &&
         a.titleStyles == b.titleStyles;
}
}  // namespace

// ---- 版本比较 -------------------------------------------------------------
std::optional<std::vector<long long>> parseVersion(const std::string& v) {
  std::string s = trim(v);
  if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
  std::size_t cut = s.find_first_of("-+");  // 预发布/构建后缀不参与比较
  if (cut != std::string::npos) s = s.substr(0, cut);
  if (s.empty()) return std::nullopt;
  std::vector<long long> parts;
  std::size_t pos = 0;
  while (pos <= s.size()) {
    std::size_t dot = s.find('.', pos);
    std::string seg = s.substr(pos, dot == std::string::npos
                                        ? std::string::npos
                                        : dot - pos);
    if (seg.empty() ||
        !std::all_of(seg.begin(), seg.end(), [](unsigned char ch) {
          return std::isdigit(ch) != 0;
        }))
      return std::nullopt;
    try {
      parts.push_back(std::stoll(seg));
    } catch (...) {
      return std::nullopt;
    }
    if (dot == std::string::npos) break;
    pos = dot + 1;
  }
  return parts;
}
int compareVersions(const std::string& a, const std::string& b) {
  auto pa = parseVersion(a), pb = parseVersion(b);
  if (!pa || !pb) return 0;
  std::size_t n = std::max(pa->size(), pb->size());
  for (std::size_t i = 0; i < n; ++i) {
    long long x = i < pa->size() ? (*pa)[i] : 0;
    long long y = i < pb->size() ? (*pb)[i] : 0;
    if (x != y) return x < y ? -1 : 1;
  }
  return 0;
}
bool isNewerVersion(const std::string& candidate, const std::string& current) {
  return compareVersions(candidate, current) > 0;
}

// ---- 更新检查 -------------------------------------------------------------
std::string defaultUpdateRepo() {
  return "kaylechou/propresenter-lyric-tool-native";
}
UpdateConfig defaultUpdateConfig(const std::string& currentVersion,
                                 const std::string& platform,
                                 const std::string& backupApiBase) {
  UpdateConfig cfg;
  cfg.repo = defaultUpdateRepo();
  cfg.currentVersion = trim(currentVersion);
  cfg.platform = trim(platform);
  cfg.backupApiBase = trim(backupApiBase);
  return cfg;
}
std::string selectReleaseAssetUrl(const std::vector<ReleaseAsset>& assets,
                                  const std::string& platform) {
  auto isChecksum = [](const ReleaseAsset& a) {
    return toLowerAscii(a.name).size() >= 7 &&
           toLowerAscii(a.name).substr(toLowerAscii(a.name).size() - 7) ==
               ".sha256";
  };
  std::string first;
  for (const auto& a : assets)
    if (!a.downloadUrl.empty() && !isChecksum(a)) { first = a.downloadUrl; break; }
  std::string hint = toLowerAscii(trim(platform));
  if (hint.empty()) return first;
  std::vector<std::string> tokens;
  if (hint == "windows" || hint == "win")
    tokens = {"windows", "win64", "win32", "-win", "_win", ".exe"};
  else if (hint == "macos" || hint == "mac" || hint == "osx" ||
           hint == "darwin")
    tokens = {"macos", "mac", "osx", "darwin", ".dmg"};
  else if (hint == "linux")
    tokens = {"linux"};
  else
    tokens = {hint};  // 任意提示作子串匹配（如 "arm64"）
  for (const auto& a : assets) {
    if (a.downloadUrl.empty() || isChecksum(a)) continue;
    std::string hay = toLowerAscii(a.name + " " + a.downloadUrl);
    for (const auto& t : tokens)
      if (hay.find(t) != std::string::npos) return a.downloadUrl;
  }
  return first;  // 无平台匹配时不落空，退回首个附件
}
UpdateResult parseUpdateReleaseJson(const std::string& body,
                                    const std::string& currentVersion,
                                    const std::string& platform) {
  UpdateResult result;
  std::string err;
  auto json = parseJson(body, &err);
  const JsonValue* tag = json ? json->find("tag_name") : nullptr;
  if (!json || !tag || !tag->isString() || tag->stringValue.empty()) {
    result.error = "发布信息无法解析";
    return result;
  }
  result.ok = true;
  std::string latest = trim(tag->stringValue);
  if (!latest.empty() && (latest[0] == 'v' || latest[0] == 'V'))
    latest.erase(latest.begin());
  result.latestVersion = latest;
  result.updateAvailable = isNewerVersion(latest, currentVersion);
  if (const JsonValue* url = json->find("html_url"); url && url->isString())
    result.releaseUrl = url->stringValue;
  if (const JsonValue* assets = json->find("assets");
      assets && assets->isArray()) {
    std::vector<ReleaseAsset> list;
    for (const auto& asset : assets->arrayValue) {
      ReleaseAsset a;
      if (const JsonValue* n = asset.find("name"); n && n->isString())
        a.name = n->stringValue;
      if (const JsonValue* dl = asset.find("browser_download_url");
          dl && dl->isString())
        a.downloadUrl = dl->stringValue;
      list.push_back(a);
    }
    result.assets = list;
    result.downloadUrl = selectReleaseAssetUrl(list, platform);
    for (const auto& a : list)
      if (a.downloadUrl == result.downloadUrl) result.downloadName = a.name;
    for (const auto& a : list)
      if (!result.downloadName.empty() &&
          a.name == result.downloadName + ".sha256")
        result.sha256Url = a.downloadUrl;
  }
  return result;
}
UpdateResult checkForUpdate(const UpdateConfig& config,
                            const HttpTransport& transport) {
  UpdateResult result;
  if (trim(config.repo).empty()) {
    result.error = "repo 未配置";
    return result;
  }
  if (!transport) {
    result.error = "transport 未注入";
    return result;
  }
  struct Route { std::string name, base; };
  std::vector<Route> routes = {{"direct", stripTrailingSlash(config.directApiBase)}};
  if (!trim(config.backupApiBase).empty())
    routes.push_back({"backup", stripTrailingSlash(config.backupApiBase)});

  for (std::size_t i = 0; i < routes.size(); ++i) {
    HttpRequest req;
    req.method = "GET";
    req.url = routes[i].base + "/repos/" + trim(config.repo) +
              "/releases/latest";
    req.headers["Accept"] = "application/vnd.github+json";
    result.attemptedUrls.push_back(req.url);
    HttpResponse resp = transport(req);
    bool retryable = resp.status == 0 || resp.status >= 500;
    if (resp.status == 200) {
      UpdateResult parsed = parseUpdateReleaseJson(
          resp.body, config.currentVersion, config.platform);
      parsed.usedRoute = parsed.ok ? routes[i].name : "";
      parsed.attemptedUrls = result.attemptedUrls;
      return parsed;
    }
    // 401 等明确拒绝不回退；仅网络失败/5xx 走备用线路。
    if (!retryable || i + 1 == routes.size()) {
      result.error = resp.status == 0
                         ? (resp.error.empty() ? "网络失败" : resp.error)
                         : "HTTP " + std::to_string(resp.status);
      return result;
    }
  }
  return result;
}
std::vector<DownloadRoute> updateDownloadRoutes(const std::string& githubUrl,
                                                const std::string& backupUrl) {
  std::vector<DownloadRoute> routes;
  if (!trim(githubUrl).empty()) routes.push_back({"github", trim(githubUrl)});
  if (!trim(backupUrl).empty() &&
      (routes.empty() || routes.front().url != trim(backupUrl)))
    routes.push_back({"backup", trim(backupUrl)});
  return routes;
}

// ---- 反馈入口 -------------------------------------------------------------
std::string feedbackCategoryCode(FeedbackCategory c) {
  switch (c) {
    case FeedbackCategory::Bug: return "bug";
    case FeedbackCategory::Suggestion: return "suggestion";
    case FeedbackCategory::Question: return "question";
    case FeedbackCategory::Other: return "other";
  }
  return "other";
}
FeedbackCategory parseFeedbackCategory(const std::string& code) {
  if (code == "bug") return FeedbackCategory::Bug;
  if (code == "suggestion") return FeedbackCategory::Suggestion;
  if (code == "question") return FeedbackCategory::Question;
  return FeedbackCategory::Other;
}
std::vector<std::string> validateFeedback(const FeedbackForm& form) {
  std::vector<std::string> errors;
  std::string title = trim(form.title), body = trim(form.body);
  if (title.empty()) errors.push_back("title_empty");
  if (title.size() > 200) errors.push_back("title_too_long");
  if (body.empty()) errors.push_back("body_empty");
  if (body.size() > 20000) errors.push_back("body_too_long");
  std::string contact = trim(form.contact);
  if (!contact.empty()) {
    std::size_t at = contact.find('@');
    if (at == std::string::npos || at == 0 || at + 1 >= contact.size() ||
        contact.find(' ') != std::string::npos)
      errors.push_back("contact_invalid");
  }
  return errors;
}
JsonValue buildFeedbackPayload(const FeedbackForm& form) {
  return JsonValue::makeObject({
      {"category", JsonValue(feedbackCategoryCode(form.category))},
      {"title", JsonValue(trim(form.title))},
      {"body", JsonValue(trim(form.body))},
      {"contact", JsonValue(trim(form.contact))},
      {"appVersion", JsonValue(trim(form.appVersion))},
      {"uiLang", JsonValue(uiLangCode(parseUiLang(form.uiLangCode)))},
      {"platform", JsonValue(trim(form.platform))},
  });
}
namespace {
// Issue 标题/正文组装（URL 与 API 形状共用，保证两处口径一致）。
// contact 在此被有意丢弃：公开 Issue 不带联系方式（见头文件）。
std::string feedbackIssueTitle(const FeedbackForm& form) {
  return "[" + feedbackCategoryCode(form.category) + "] " + trim(form.title);
}
std::string feedbackIssueBody(const FeedbackForm& form) {
  std::string body = trim(form.body);
  std::string footer;
  if (!trim(form.appVersion).empty())
    footer += "\n- App version: " + trim(form.appVersion);
  if (!trim(form.platform).empty())
    footer += "\n- Platform: " + trim(form.platform);
  footer += "\n- UI language: " +
            uiLangCode(parseUiLang(form.uiLangCode));
  if (!body.empty()) body += "\n";
  return body + "\n---" + footer + "\n";
}
}  // namespace
JsonValue buildFeedbackIssuePayload(const FeedbackForm& form) {
  JsonValue labels = JsonValue::makeArray();
  labels.arrayValue.push_back(
      JsonValue(feedbackCategoryCode(form.category)));
  return JsonValue::makeObject({
      {"title", JsonValue(feedbackIssueTitle(form))},
      {"body", JsonValue(feedbackIssueBody(form))},
      {"labels", labels},
  });
}
std::string buildGithubIssueUrl(const std::string& repo,
                                const FeedbackForm& form) {
  std::string r = trim(repo);
  const std::string kPrefix = "https://github.com/";
  if (r.rfind(kPrefix, 0) == 0) r = r.substr(kPrefix.size());
  r = stripTrailingSlash(r);
  std::size_t slash = r.find('/');
  if (slash == std::string::npos || slash == 0 ||
      slash + 1 >= r.size() ||
      r.find('/', slash + 1) != std::string::npos ||
      r.find_first_of(" \t\r\n?#") != std::string::npos)
    return "";
  return kPrefix + r + "/issues/new?title=" +
         urlEncode(feedbackIssueTitle(form)) +
         "&body=" + urlEncode(feedbackIssueBody(form));
}
FeedbackResult submitFeedback(const FeedbackForm& form,
                              const std::string& endpoint,
                              const HttpTransport& transport) {
  FeedbackResult result;
  result.validationErrors = validateFeedback(form);
  if (!result.validationErrors.empty()) {
    result.error = "表单校验未通过";
    return result;
  }
  if (trim(endpoint).empty()) {
    result.error = "endpoint 未配置";
    return result;
  }
  if (!transport) {
    result.error = "transport 未注入";
    return result;
  }
  HttpRequest req;
  req.method = "POST";
  req.url = trim(endpoint);
  req.headers["Content-Type"] = "application/json";
  req.body = stringifyJson(buildFeedbackPayload(form), -1);
  HttpResponse resp = transport(req);
  result.status = resp.status;
  if (resp.status >= 200 && resp.status < 300) {
    result.ok = true;
  } else {
    result.error = resp.status == 0
                       ? (resp.error.empty() ? "网络失败" : resp.error)
                       : "HTTP " + std::to_string(resp.status);
  }
  return result;
}

// ---- 共享歌库手动同步 -----------------------------------------------------
SharedSyncResult mergeSharedLibrary(Library& local, const Library& remote,
                                    const IdGen& gen) {
  SharedSyncResult result;
  // 先合并分类树并重映射远端歌曲的分类 id（复用 library 接口）。
  std::map<std::string, std::string> idMap =
      mergeTree(local.categoryTree, remote.categoryTree, gen);
  auto idTaken = [&local](const std::string& id) {
    return std::any_of(local.songs.begin(), local.songs.end(),
                       [&id](const LibSong& s) { return s.id == id; });
  };
  for (const LibSong& raw : remote.songs) {
    auto cleaned = cleanSong(raw);
    if (!cleaned) {
      ++result.skipped;
      continue;
    }
    LibSong song = *cleaned;
    for (std::string& cat : song.categories) {
      auto it = idMap.find(cat);
      if (it != idMap.end()) cat = it->second;
    }
    auto existing = std::find_if(
        local.songs.begin(), local.songs.end(),
        [&song](const LibSong& s) { return s.id == song.id; });
    if (existing == local.songs.end()) {
      local.songs.push_back(song);  // 远端新增（含本地删过又回来的）
      ++result.added;
    } else if (sameSongContent(*existing, song)) {
      existing->updatedAt = std::max(existing->updatedAt, song.updatedAt);
      ++result.unchanged;
    } else {
      // 冲突保留双方：本地原样不动，远端副本换新 id 加入。
      LibSong copy = song;
      std::string newId = gen ? gen() : "";
      if (newId.empty() || idTaken(newId)) {
        newId = song.id + "-shared";
        int n = 2;
        while (idTaken(newId)) newId = song.id + "-shared-" + std::to_string(n++);
      }
      copy.id = newId;
      local.songs.push_back(copy);
      result.conflictSongIds.push_back(newId);
      ++result.conflicts;
    }
  }
  // 删除不同步：本地独有歌曲一律保留（上面从不删除）。
  local.categories = flattenCategories(local.categoryTree);
  return result;
}
}  // namespace lyriccore
