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
  std::size_t cut = s.find_first_of("-+");  // 核心数字部分（后缀另比）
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
namespace {
// 预发布标识串（-beta.8 的 beta.8）；无后缀返回空 + has=false。
// 构建元数据（+build）按 semver 不参与比较，先剥掉。
std::vector<std::string> prereleaseIds(const std::string& v, bool* has) {
  std::string s = trim(v);
  if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
  if (auto plus = s.find('+'); plus != std::string::npos)
    s = s.substr(0, plus);
  auto dash = s.find('-');
  *has = dash != std::string::npos;
  if (!*has) return {};
  std::vector<std::string> ids;
  std::size_t pos = dash + 1;
  while (pos <= s.size()) {
    std::size_t dot = s.find('.', pos);
    ids.push_back(s.substr(pos, dot == std::string::npos
                                    ? std::string::npos : dot - pos));
    if (dot == std::string::npos) break;
    pos = dot + 1;
  }
  return ids;
}
bool allDigits(const std::string& s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) {
    return std::isdigit(c) != 0;
  });
}
}  // namespace
int compareVersions(const std::string& a, const std::string& b) {
  auto pa = parseVersion(a), pb = parseVersion(b);
  if (!pa || !pb) return 0;
  std::size_t n = std::max(pa->size(), pb->size());
  for (std::size_t i = 0; i < n; ++i) {
    long long x = i < pa->size() ? (*pa)[i] : 0;
    long long y = i < pb->size() ? (*pb)[i] : 0;
    if (x != y) return x < y ? -1 : 1;
  }
  // semver 预发布排序（检查更新含 beta，用户定）：正式版 >
  // 同核心预发布版；beta.8 > beta.7；数字标识按数值、数字 <
  // 非数字、逐段比、前缀相同短者小。此前后缀被剥掉，beta.7
  // 查不到 beta.8（且 /releases/latest 本就不含 prerelease）。
  bool ha = false, hb = false;
  auto ia = prereleaseIds(a, &ha), ib = prereleaseIds(b, &hb);
  if (!ha && !hb) return 0;
  if (!ha) return 1;
  if (!hb) return -1;
  for (std::size_t i = 0; i < std::max(ia.size(), ib.size()); ++i) {
    if (i >= ia.size()) return -1;
    if (i >= ib.size()) return 1;
    const bool da = allDigits(ia[i]), db = allDigits(ib[i]);
    if (da && db) {
      long long x = 0, y = 0;
      try { x = std::stoll(ia[i]); y = std::stoll(ib[i]); } catch (...) {}
      if (x != y) return x < y ? -1 : 1;
    } else if (da != db) {
      return da ? -1 : 1;
    } else if (ia[i] != ib[i]) {
      return ia[i] < ib[i] ? -1 : 1;
    }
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
  // releases 列表（含 prerelease beta，用户定）：跳 draft，取
  // 版本最高者（semver 预发布排序）；单对象（旧 latest 形状）
  // 兼容。/releases/latest 不含 prerelease，故检查更新改查列表。
  const JsonValue* picked = nullptr;
  if (json && json->isArray()) {
    std::string bestTag;
    for (const auto& item : json->arrayValue) {
      if (!item.isObject()) continue;
      if (const JsonValue* d = item.find("draft");
          d && d->isBool() && d->boolValue) continue;
      const JsonValue* t = item.find("tag_name");
      if (!t || !t->isString() || t->stringValue.empty()) continue;
      if (!parseVersion(t->stringValue)) continue;
      if (!picked || compareVersions(t->stringValue, bestTag) > 0) {
        picked = &item; bestTag = t->stringValue;
      }
    }
    if (!picked) { result.error = "发布信息无法解析"; return result; }
  }
  const JsonValue& root = picked ? *picked : (json ? *json : JsonValue{});
  const JsonValue* tag = json ? root.find("tag_name") : nullptr;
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
  if (const JsonValue* url = root.find("html_url"); url && url->isString())
    result.releaseUrl = url->stringValue;
  if (const JsonValue* assets = root.find("assets");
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
              "/releases?per_page=30";  // 含 prerelease beta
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
std::vector<DownloadRoute> updateDownloadRoutes(
    const std::string& githubUrl, const std::string& enzonicUrl,
    const std::string& pluwenUrl, const std::string& backupUrl,
    bool enzonicExhausted) {
  std::vector<DownloadRoute> routes;
  auto add = [&routes](const char* name, const std::string& url) {
    const std::string u = trim(url);
    if (u.empty()) return;
    for (const auto& r : routes) if (r.url == u) return;
    routes.push_back({name, u});
  };
  add("github", githubUrl);
  if (!enzonicExhausted) add("enzonic", enzonicUrl);  // 超额自动切其它线路
  add("pluwen", pluwenUrl);
  add("backup", backupUrl);
  return routes;
}
std::vector<DownloadRoute> updateDownloadRoutes(
    const std::string& githubUrl, const std::string& pluwenUrl,
    const std::string& backupUrl) {
  return updateDownloadRoutes(githubUrl, "", pluwenUrl, backupUrl, false);
}
std::vector<DownloadRoute> updateDownloadRoutes(const std::string& githubUrl,
                                                const std::string& backupUrl) {
  return updateDownloadRoutes(githubUrl, "", "", backupUrl, false);
}

// ---- Enzonic 线路用量 -----------------------------------------------------
int enzonicUsageAlertLevel(double percent) {
  if (percent >= 100) return 100;
  if (percent >= 95) return 95;
  if (percent >= 90) return 90;
  if (percent >= 80) return 80;
  return 0;
}
namespace {
void finalizeUsage(EnzonicUsage& u) {
  if (u.limitBytes <= 0) u.limitBytes = kEnzonicMonthlyLimitBytes;
  if (u.usedBytes < 0) u.usedBytes = 0;
  const double byBytes =
      100.0 * static_cast<double>(u.usedBytes) /
      static_cast<double>(u.limitBytes);
  if (u.percent < byBytes) u.percent = byBytes;
  u.alertLevel = enzonicUsageAlertLevel(u.percent);
  u.exhausted = u.percent >= 100;
}
double unitMultiplier(const std::string& unitRaw, double limit) {
  const std::string u = toLowerAscii(trim(unitRaw));
  if (u == "tb" || u == "tib") return 1e12;
  if (u == "gb" || u == "gib" || u == "g") return 1e9;
  if (u == "mb" || u == "mib" || u == "m") return 1e6;
  if (u == "kb" || u == "kib" || u == "k") return 1e3;
  if (u == "b" || u == "byte" || u == "bytes") return 1;
  // 无 unit：limit 约 150 即 150GB 档，按 GB；其余按字节。
  if (limit > 100 && limit < 200) return 1e9;
  return 1;
}
const JsonValue* numField(const JsonValue& o, const char* key) {
  const JsonValue* v = o.find(key);
  return v && v->isNumber() ? v : nullptr;
}
std::string strField(const JsonValue& o, const char* key) {
  const JsonValue* v = o.find(key);
  return v && v->isString() ? v->stringValue : "";
}
}  // namespace
EnzonicUsage parseEnzonicUsageJson(const std::string& body) {
  EnzonicUsage u;
  std::string err;
  auto root = parseJson(body, &err);
  if (!root || !root->isObject()) return u;
  // ① 服务端汇总端点形状
  const JsonValue* used = numField(*root, "used_bytes");
  if (!used) used = numField(*root, "bandwidth_bytes");
  if (!used) used = numField(*root, "usedBytes");
  if (used) {
    u.ok = true;
    u.source = "server";
    u.usedBytes = static_cast<long long>(used->numberValue);
    if (const JsonValue* lim = numField(*root, "limit_bytes"))
      u.limitBytes = static_cast<long long>(lim->numberValue);
    else if (const JsonValue* lim = numField(*root, "limitBytes"))
      u.limitBytes = static_cast<long long>(lim->numberValue);
    u.periodStart = strField(*root, "period_start");
    u.periodEnd = strField(*root, "period_end");
    finalizeUsage(u);
    return u;
  }
  // ② 官方 /v1/usage 形状（服务端代查后原样转发时也能认）
  const JsonValue* products = root->find("products");
  if (!products || !products->isObject()) return u;
  u.periodStart = strField(*root, "period_start");
  u.periodEnd = strField(*root, "period_end");
  for (const char* prod : {"deploy", "cloud"}) {
    const JsonValue* p = products->find(prod);
    if (!p || !p->isObject()) continue;
    const JsonValue* metrics = p->find("metrics");
    if (!metrics || !metrics->isArray()) continue;
    for (const auto& m : metrics->arrayValue) {
      if (!m.isObject()) continue;
      const std::string hay = toLowerAscii(strField(m, "key") + " " +
                                           strField(m, "label") + " " +
                                           strField(m, "unit"));
      if (hay.find("bandwidth") == std::string::npos &&
          hay.find("traffic") == std::string::npos &&
          hay.find("transfer") == std::string::npos)
        continue;
      const JsonValue* mu = numField(m, "used");
      if (!mu) continue;
      const JsonValue* ml = numField(m, "limit");
      const double limit = ml ? ml->numberValue : 0;
      const double mult = unitMultiplier(strField(m, "unit"), limit);
      u.ok = true;
      u.source = "server";
      u.usedBytes = static_cast<long long>(mu->numberValue * mult);
      if (limit > 0)
        u.limitBytes = static_cast<long long>(limit * mult);
      if (const JsonValue* pct = numField(m, "percent"))
        u.percent = pct->numberValue;
      finalizeUsage(u);
      return u;
    }
  }
  return u;
}
EnzonicUsage mergeEnzonicUsage(const EnzonicUsage& server,
                               long long localBytes) {
  EnzonicUsage u = server;
  u.localBytes = localBytes < 0 ? 0 : localBytes;
  if (!u.ok) {
    u.ok = true;  // 本地估算口径始终可用（0 也如实显示）
    u.source = "local-estimate";
    u.usedBytes = u.localBytes;
    u.limitBytes = kEnzonicMonthlyLimitBytes;
    u.percent = 0;
  }
  finalizeUsage(u);
  // 本地单独超额必然全账号超额：有效百分比取高者，提醒/切线据此。
  const double localPct = 100.0 * static_cast<double>(u.localBytes) /
                          static_cast<double>(kEnzonicMonthlyLimitBytes);
  if (localPct > u.percent) {
    u.percent = localPct;
    u.alertLevel = enzonicUsageAlertLevel(u.percent);
    u.exhausted = u.percent >= 100;
  }
  return u;
}
std::string enzonicMirrorUrl(const std::string& mirrorConfig,
                             const std::string& assetName,
                             const std::string& githubUrl) {
  std::string cfg = trim(mirrorConfig);
  if (cfg.empty() || cfg == "off") return "";
  auto replaceAll = [](std::string s, const std::string& from,
                       const std::string& to) {
    std::size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
      s.replace(pos, from.size(), to);
      pos += to.size();
    }
    return s;
  };
  if (cfg.find("{name}") != std::string::npos ||
      cfg.find("%1") != std::string::npos ||
      cfg.find("{url}") != std::string::npos) {
    cfg = replaceAll(cfg, "{name}", urlEncode(trim(assetName)));
    cfg = replaceAll(cfg, "%1", urlEncode(trim(assetName)));
    cfg = replaceAll(cfg, "{url}", urlEncode(trim(githubUrl)));
    return cfg;
  }
  cfg = stripTrailingSlash(cfg);
  const std::string tail = "/download";
  if (cfg.size() >= tail.size() &&
      cfg.compare(cfg.size() - tail.size(), tail.size(), tail) == 0)
    return cfg;  // 单包端点（实测形状），原样用
  if (trim(assetName).empty()) return "";
  return cfg + "/download/" + urlEncode(trim(assetName));
}
std::string pluwenTokenUrl(const PluwenConfig& cfg) {
  if (trim(cfg.shareId).empty()) return "";
  return stripTrailingSlash(trim(cfg.base)) + "/api/shares/" +
         urlEncode(trim(cfg.shareId)) + "/token";
}
std::string pluwenShareUrl(const PluwenConfig& cfg) {
  if (trim(cfg.shareId).empty()) return "";
  return stripTrailingSlash(trim(cfg.base)) + "/api/shares/" +
         urlEncode(trim(cfg.shareId));
}
std::string pluwenCookieHeader(const PluwenConfig& cfg,
                               const std::string& token) {
  if (trim(cfg.shareId).empty() || trim(token).empty()) return "";
  return "share_" + trim(cfg.shareId) + "_token=" + trim(token);
}
std::string parsePluwenToken(const std::string& json) {
  std::string err;
  auto root = parseJson(json, &err);
  if (!root) return "";
  const JsonValue* t = root->find("token");
  return t && t->isString() ? t->stringValue : "";
}
std::string parsePluwenFileId(const std::string& shareJson,
                              const std::string& assetName) {
  std::string err;
  auto root = parseJson(shareJson, &err);
  if (!root) return "";
  const JsonValue* files = root->find("files");
  if (!files || !files->isArray()) return "";
  for (const auto& f : files->arrayValue) {
    const JsonValue* n = f.find("name");
    const JsonValue* id = f.find("id");
    if (n && n->isString() && n->stringValue == assetName && id) {
      if (id->isString() && !id->stringValue.empty()) return id->stringValue;
      if (id->isNumber()) return std::to_string((long long)id->numberValue);
    }
  }
  return "";
}
std::string pluwenFileUrl(const PluwenConfig& cfg,
                          const std::string& fileId) {
  if (trim(cfg.shareId).empty() || trim(fileId).empty()) return "";
  return pluwenShareUrl(cfg) + "/files/" + urlEncode(trim(fileId));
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


FeedbackRoutesConfig defaultFeedbackRoutes() {
  FeedbackRoutesConfig cfg;
  cfg.issuesRepo = defaultUpdateRepo();
  cfg.tgLegEnabled = true;
  cfg.emailLegEnabled = false;  // 邮件腿关（Resend 未配置，不发、不假装）
  return cfg;
}
JsonValue buildFeedbackWorkerPayload(const FeedbackForm& form) {
  std::string content = trim(form.title);
  if (!trim(form.body).empty()) content += "\n\n" + trim(form.body);
  const char* type = form.category == FeedbackCategory::Bug
                         ? "问题"
                         : form.category == FeedbackCategory::Suggestion
                               ? "建议"
                               : "其他";
  std::vector<std::pair<std::string, JsonValue>> fields = {
      {"content", JsonValue(content)},
      {"type", JsonValue(std::string(type))},
      {"version", JsonValue(trim(form.appVersion))},
  };
  if (!trim(form.contact).empty())
    fields.push_back({"contact", JsonValue(trim(form.contact))});
  return JsonValue::makeObject(fields);
}
std::string parseFeedbackWorkerId(const std::string& json) {
  std::string err;
  auto root = parseJson(json, &err);
  if (!root || !root->isObject()) return "";
  if (const JsonValue* ok = root->find("ok");
      ok && ok->isBool() && !ok->boolValue)
    return "";
  for (const char* key : {"id", "feedbackId", "number"}) {
    const JsonValue* v = root->find(key);
    if (!v) continue;
    if (v->isString() && !v->stringValue.empty()) return v->stringValue;
    if (v->isNumber()) return std::to_string((long long)v->numberValue);
  }
  return "";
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
