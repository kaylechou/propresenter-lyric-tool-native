// i18n / 界面主题 / 更新·反馈·共享歌库同步骨架测试（离线，假 transport）。
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "lyriccore/i18n.hpp"
#include "lyriccore/services.hpp"
#include "lyriccore/ui_theme.hpp"
using namespace lyriccore;
static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { ++checks; if (!((a) == (b))) { \
  std::printf("FAIL %s:%d %s != %s\n", __FILE__, __LINE__, #a, #b); ++failures; } } while (0)

static LibSong song(const std::string& id, const std::string& title,
                    const std::string& lyrics) {
  LibSong s; s.id = id; s.title = title; s.artist = "歌手"; s.lyrics = lyrics;
  return s;
}

int main() {
  // ---- i18n：五语校验/回退/文案表完整/过审叫法 --------------------------
  CHECK_EQ(std::string(kUiLangSettingKey), std::string("tqUiLang"));
  CHECK(allUiLangs().size() == 5);
  CHECK(parseUiLang("zh-CN") == UiLang::ZhCN);
  CHECK(parseUiLang("zh-TW") == UiLang::ZhTW);
  CHECK(parseUiLang("en") == UiLang::En);
  CHECK(parseUiLang("ja") == UiLang::Ja);
  CHECK(parseUiLang("ko") == UiLang::Ko);
  CHECK(parseUiLang("") == UiLang::ZhCN);
  CHECK(parseUiLang("fr") == UiLang::ZhCN);
  CHECK(parseUiLang("ZH-cn") == UiLang::ZhCN);  // 精确匹配，非法回退
  CHECK(isValidUiLangCode("ja") && !isValidUiLangCode("jp"));
  for (UiLang l : allUiLangs()) CHECK(parseUiLang(uiLangCode(l)) == l);
  CHECK(missingUiTexts().empty());  // 五语齐全
  for (const char* key : {"module.import", "module.proof", "module.split",
                          "module.font", "module.para", "module.style",
                          "module.extra", "module.preview", "module.library",
                          "menu.file", "menu.lyrics", "menu.edit", "menu.view",
                          "menu.language", "menu.help", "button.ok",
                          "button.cancel", "button.save", "button.export"})
    for (UiLang l : allUiLangs()) CHECK(uiText(key, l) != key);
  CHECK_EQ(uiText("settings.backupLine", UiLang::ZhCN), std::string("备用线路"));
  CHECK_EQ(uiText("settings.networkTool", UiLang::ZhCN), std::string("网络工具"));
  for (const auto& e : uiTextEntries())  // 中文文案不出现未过审叫法
    for (int i : {0, 1}) {
      CHECK(e.texts[i].find("中转") == std::string::npos);
      CHECK(e.texts[i].find("VPN") == std::string::npos);
    }
  // 缺译回退链复刻 Electron uiT：请求语 -> en -> zh-CN -> key
  std::vector<UiTextEntry> partial = {
      {"k1", {"中文", "", "", "", ""}},
      {"k2", {"", "", "English", "", ""}},
      {"k3", {"中文三", "", "English three", "", ""}},
  };
  CHECK_EQ(uiTextIn(partial, "k1", UiLang::Ko), std::string("中文"));
  CHECK_EQ(uiTextIn(partial, "k2", UiLang::En), std::string("English"));
  // en 先于 zh-CN：ja 缺译回退 en，不回退中文
  CHECK_EQ(uiTextIn(partial, "k2", UiLang::Ja), std::string("English"));
  CHECK_EQ(uiTextIn(partial, "k3", UiLang::Ja), std::string("English three"));
  // zh-TW 缺译先回退 zh-CN（G28），不先看英文
  CHECK_EQ(uiTextIn(partial, "k3", UiLang::ZhTW), std::string("中文三"));
  CHECK_EQ(uiTextIn(partial, "k3", UiLang::ZhCN), std::string("中文三"));
  // themeSuffix zh 空串为有意值（中文主题名不加后缀），不回退 en（G28）
  CHECK_EQ(uiText("themeSuffix", UiLang::ZhCN), std::string(""));
  CHECK_EQ(uiText("themeSuffix", UiLang::ZhTW), std::string(""));
  CHECK_EQ(uiText("themeSuffix", UiLang::En), std::string(" Theme"));
  CHECK_EQ(uiTextIn(partial, "nope", UiLang::En), std::string("nope"));
  CHECK(missingUiTexts(partial).size() == 11);

  // ---- 界面主题：5 id / 色板齐全 / 液态玻璃仅 chrome --------------------
  CHECK(builtinUiThemes().size() == 5);
  std::vector<std::string> ids;
  for (const auto& t : builtinUiThemes()) ids.push_back(t.id);
  CHECK(ids == std::vector<std::string>({"theme-vibrant", "ice-blue",
                                         "warm-paper", "violet", "glass"}));
  for (const auto& t : builtinUiThemes()) {
    for (const UiColor* col :
         {&t.background, &t.surface, &t.surfaceMuted, &t.text, &t.textMuted,
          &t.border, &t.accent, &t.onAccent, &t.capsuleSelectedBg,
          &t.capsuleSelectedFg, &t.buttonBg, &t.buttonFg, &t.buttonHoverBg}) {
      CHECK(col->hex.size() == 7 && col->hex[0] == '#');
      CHECK(col->alpha >= 0 && col->alpha <= 1);
    }
    CHECK(t.capsuleSelectedBg.hex == t.accent.hex);  // 胶囊/按钮随主题配套
    CHECK(t.buttonBg.hex == t.accent.hex);
    if (t.chrome.liquidGlass) CHECK(t.chrome.blurRadius > 0);
  }
  CHECK(uiThemeById("glass") && uiThemeById("glass")->chrome.liquidGlass);
  CHECK(uiThemeById("nope") == nullptr);
  CHECK_EQ(uiThemeOrDefault("nope").id, defaultUiTheme().id);
  CHECK_EQ(uiThemeOrDefault("violet").id, std::string("violet"));

  // ---- 版本比较 ----------------------------------------------------------
  CHECK(compareVersions("1.8.1", "1.8.0") > 0);
  CHECK(compareVersions("v1.8", "1.8.0") == 0);
  CHECK(compareVersions("1.10.0", "1.9.9") > 0);
  CHECK(compareVersions("2.0.0-beta.1", "1.9.9") > 0);
  // 检查更新含预览版 beta（用户定）：semver 预发布排序
  CHECK(compareVersions("1.2.0-beta.1", "1.1.0") > 0);
  CHECK(compareVersions("v1.2.0-beta.1", "1.2.0") < 0);   // 正式 > 预览
  CHECK(compareVersions("1.2.0-beta.8", "1.2.0-beta.7") > 0);
  CHECK(compareVersions("1.2.0-beta.10", "1.2.0-beta.9") > 0);
  CHECK(compareVersions("1.2.0-beta.1", "1.2.1") < 0);
  CHECK(isNewerVersion("v1.2.0-beta.8", "1.2.0-beta.7"));
  CHECK(isNewerVersion("1.2.0", "1.2.0-beta.8"));
  CHECK(!isNewerVersion("1.2.0-beta.8", "1.2.0"));
  CHECK(compareVersions("1.2.0+build5", "1.2.0") == 0);
  CHECK(compareVersions("bad", "1.0") == 0);
  CHECK(isNewerVersion("1.9.0", "1.8.1") && !isNewerVersion("1.8.1", "1.8.1"));

  // ---- 更新检查：直连优先 / 5xx·网络失败走备用 / 401 不回退 -------------
  const std::string releaseJson =
      R"({"tag_name":"v1.9.0","html_url":"https://example.invalid/r",)"
      R"("assets":[{"browser_download_url":"https://example.invalid/app.zip"}]})";
  UpdateConfig cfg;
  cfg.repo = "owner/repo"; cfg.currentVersion = "1.8.1";
  cfg.backupApiBase = "https://backup.example.invalid/";
  {
    std::vector<std::string> seen;
    auto r = checkForUpdate(cfg, [&](const HttpRequest& req) {
      seen.push_back(req.url);
      return HttpResponse{200, releaseJson, ""};
    });
    CHECK(r.ok && r.updateAvailable);
    CHECK_EQ(r.latestVersion, std::string("1.9.0"));
    CHECK_EQ(r.usedRoute, std::string("direct"));
    CHECK(seen.size() == 1);
    CHECK_EQ(seen[0], std::string("https://api.github.com/repos/owner/repo/releases?per_page=30"));
    CHECK_EQ(r.downloadUrl, std::string("https://example.invalid/app.zip"));
  }
  {
    int n = 0;
    auto r = checkForUpdate(cfg, [&](const HttpRequest&) {
      return ++n == 1 ? HttpResponse{503, "", ""}
                      : HttpResponse{200, releaseJson, ""};
    });
    CHECK(r.ok && r.usedRoute == "backup" && r.attemptedUrls.size() == 2);
    CHECK(r.attemptedUrls[1].find("backup.example.invalid/repos/") == 8);
  }
  {
    int n = 0;
    auto r = checkForUpdate(cfg, [&](const HttpRequest&) {
      ++n; return HttpResponse{401, "", ""};
    });
    CHECK(!r.ok && n == 1);  // 明确拒绝不回退备用线路
  }
  {
    int n = 0;
    auto r = checkForUpdate(cfg, [&](const HttpRequest&) {
      ++n; return HttpResponse{0, "", "timeout"};
    });
    CHECK(!r.ok && n == 2 && r.error == "timeout");  // 网络失败试备用后报错
  }
  {
    UpdateConfig noRepo = cfg; noRepo.repo = "";
    int n = 0;
    auto r = checkForUpdate(noRepo, [&](const HttpRequest&) {
      ++n; return HttpResponse{200, releaseJson, ""};
    });
    CHECK(!r.ok && n == 0);  // 未配置不发请求
  }
  {
    cfg.currentVersion = "1.9.0";
    auto r = checkForUpdate(cfg, [](const HttpRequest&) {
      return HttpResponse{200, R"({"tag_name":"v1.9.0"})", ""};
    });
    CHECK(r.ok && !r.updateAvailable && r.downloadUrl.empty());
    cfg.currentVersion = "1.8.1";
  }
  // 下载线路顺序 GitHub -> 备用，空/重复跳过
  auto routes = updateDownloadRoutes("https://gh.example/a.zip",
                                     "https://bk.example/a.zip");
  CHECK(routes.size() == 2 && routes[0].name == "github" &&
        routes[1].name == "backup");
  CHECK(updateDownloadRoutes("https://gh.example/a.zip", "").size() == 1);
  CHECK(updateDownloadRoutes("", "https://bk.example/a.zip").size() == 1);
  CHECK(updateDownloadRoutes("x", "x").size() == 1);

  // ---- 反馈：校验 / 组装 / 假服务端断言 ----------------------------------
  FeedbackForm form;
  form.category = FeedbackCategory::Bug;
  form.title = "  导出失败  "; form.body = "点导出没反应";
  form.contact = "a@example.com"; form.appVersion = "1.8.1";
  form.uiLangCode = "xx"; form.platform = "windows";
  CHECK(validateFeedback(form).empty());
  CHECK(parseFeedbackCategory("bug") == FeedbackCategory::Bug);
  CHECK(parseFeedbackCategory("???") == FeedbackCategory::Other);
  {
    FeedbackForm bad;
    auto errs = validateFeedback(bad);
    CHECK(errs.size() == 2);  // title_empty + body_empty
    bad.title = "t"; bad.body = "b"; bad.contact = "not-an-email";
    CHECK(validateFeedback(bad) ==
          std::vector<std::string>({"contact_invalid"}));
  }
  {
    HttpRequest captured; int n = 0;
    auto r = submitFeedback(form, "https://feedback.example.invalid/submit",
                            [&](const HttpRequest& req) {
                              captured = req; ++n;
                              return HttpResponse{201, "{}", ""};
                            });
    CHECK(r.ok && r.status == 201 && n == 1);
    CHECK_EQ(captured.method, std::string("POST"));
    auto payload = parseJson(captured.body);
    CHECK(payload.has_value());
    CHECK_EQ(payload->find("category")->stringValue, std::string("bug"));
    CHECK_EQ(payload->find("title")->stringValue, std::string("导出失败"));
    CHECK_EQ(payload->find("uiLang")->stringValue, std::string("zh-CN"));
    CHECK_EQ(payload->find("appVersion")->stringValue, std::string("1.8.1"));
  }
  {
    int n = 0;
    FeedbackForm bad;  // 校验不过不发
    auto r = submitFeedback(bad, "https://x.invalid", [&](const HttpRequest&) {
      ++n; return HttpResponse{200, "", ""};
    });
    CHECK(!r.ok && n == 0 && !r.validationErrors.empty());
    auto r2 = submitFeedback(form, "", [&](const HttpRequest&) {
      ++n; return HttpResponse{200, "", ""};
    });
    CHECK(!r2.ok && n == 0);  // 端点未配置不发
  }

  // ---- 默认更新配置 / 平台附件选择 / 发布 JSON 解析 ----------------------
  {
    auto d = defaultUpdateConfig(" 0.1.0 ", "windows");
    CHECK_EQ(d.repo, std::string("kaylechou/propresenter-lyric-tool-native"));
    CHECK_EQ(defaultUpdateRepo(), d.repo);
    CHECK_EQ(d.currentVersion, std::string("0.1.0"));
    CHECK_EQ(d.directApiBase, std::string("https://api.github.com"));
    CHECK(d.backupApiBase.empty());  // 备用线路默认不配置，app 注入
    CHECK_EQ(d.platform, std::string("windows"));
    auto d2 = defaultUpdateConfig("0.1.0", "macos",
                                  " https://backup.example.invalid ");
    CHECK_EQ(d2.backupApiBase,
             std::string("https://backup.example.invalid"));
  }
  {
    std::vector<ReleaseAsset> assets = {
        {"ProPagesTool-0.2.0-macos-universal.zip",
         "https://example.invalid/mac.zip"},
        {"ProPagesTool-0.2.0-windows-x64.exe",
         "https://example.invalid/win.exe"},
        {"checksums.txt", "https://example.invalid/sums.txt"}};
    // 平台匹配优先于顺序；无提示/无匹配退回首个（兼容旧行为）
    CHECK_EQ(selectReleaseAssetUrl(assets, "windows"),
             std::string("https://example.invalid/win.exe"));
    CHECK_EQ(selectReleaseAssetUrl(assets, "macos"),
             std::string("https://example.invalid/mac.zip"));
    CHECK_EQ(selectReleaseAssetUrl(assets, "MacOS"),
             std::string("https://example.invalid/mac.zip"));
    CHECK_EQ(selectReleaseAssetUrl(assets, ""),
             std::string("https://example.invalid/mac.zip"));
    CHECK_EQ(selectReleaseAssetUrl(assets, "linux"),
             std::string("https://example.invalid/mac.zip"));
    CHECK_EQ(selectReleaseAssetUrl(assets, "checksums"),
             std::string("https://example.invalid/sums.txt"));
    CHECK(selectReleaseAssetUrl({}, "windows").empty());
    CHECK(selectReleaseAssetUrl({{"x", ""}}, "windows").empty());
  }
  {
    const std::string multi =
        R"({"tag_name":"v0.2.0","html_url":"https://example.invalid/r2",)"
        R"("assets":[{"name":"a-macos.zip",)"
        R"("browser_download_url":"https://example.invalid/mac.zip"},)"
        R"({"name":"a-windows.exe",)"
        R"("browser_download_url":"https://example.invalid/win.exe"}]})";
    auto r = parseUpdateReleaseJson(multi, "0.1.0", "windows");
    CHECK(r.ok && r.updateAvailable);
    CHECK_EQ(r.downloadUrl, std::string("https://example.invalid/win.exe"));
    CHECK_EQ(r.releaseUrl, std::string("https://example.invalid/r2"));
    auto bad = parseUpdateReleaseJson("not json", "0.1.0");
    CHECK(!bad.ok && !bad.error.empty());
    // releases 列表含 beta：跳 draft、取最高版（beta.9 > 正式 1.1.0
    // 与 beta.8），当前 beta.8 应报有更新
    const std::string list =
        R"([{"tag_name":"v1.2.0-beta.8","prerelease":true,"assets":[]},)"
        R"({"tag_name":"v9.9.9","draft":true,"assets":[]},)"
        R"({"tag_name":"v1.1.0","assets":[]},)"
        R"({"tag_name":"v1.2.0-beta.9","prerelease":true,)"
        R"("html_url":"https://example.invalid/b9","assets":[)"
        R"({"name":"a-windows.exe",)"
        R"("browser_download_url":"https://example.invalid/b9.exe"}]}])";
    auto lr = parseUpdateReleaseJson(list, "1.2.0-beta.8", "windows");
    CHECK(lr.ok && lr.updateAvailable);
    CHECK_EQ(lr.latestVersion, std::string("1.2.0-beta.9"));
    CHECK_EQ(lr.downloadUrl, std::string("https://example.invalid/b9.exe"));
    auto lr2 = parseUpdateReleaseJson(list, "1.2.0-beta.9", "windows");
    CHECK(lr2.ok && !lr2.updateAvailable);
    CHECK(!parseUpdateReleaseJson("[]", "1.0.0").ok);
    // checkForUpdate 同口径选平台附件
    UpdateConfig pc = defaultUpdateConfig("0.1.0", "macos");
    auto r2 = checkForUpdate(pc, [&](const HttpRequest& req) {
      CHECK(req.url.find("/repos/kaylechou/"
                         "propresenter-lyric-tool-native/releases?per_page=30") !=
            std::string::npos);
      return HttpResponse{200, multi, ""};
    });
    CHECK(r2.ok && r2.downloadUrl == "https://example.invalid/mac.zip");
  }

  // ---- 反馈 -> GitHub Issue URL（离线组装，不真打开/不提交）--------------
  {
    FeedbackForm f;
    f.category = FeedbackCategory::Bug;
    f.title = "导出 & 失败 #1";
    f.body = "第一行\n第二行 a&b#c";
    f.contact = "secret@example.com";
    f.appVersion = "0.1.0";
    f.uiLangCode = "zh-TW";
    f.platform = "windows";
    CHECK(validateFeedback(f).empty());  // 校验门先过才组装（app 同口径）
    std::string url = buildGithubIssueUrl(defaultUpdateRepo(), f);
    CHECK(url.rfind("https://github.com/kaylechou/"
                    "propresenter-lyric-tool-native/issues/new?title=",
                    0) == 0);
    // 分类前缀 + 中文 UTF-8 百分号编码 + &/# 不裸露（防截断参数）
    CHECK(url.find("%5Bbug%5D%20") != std::string::npos);
    CHECK(url.find("%E5%AF%BC%E5%87%BA") != std::string::npos);  // 导出
    CHECK(url.find("%26") != std::string::npos);   // &
    CHECK(url.find("%23") != std::string::npos);   // #
    CHECK(url.find("%0A") != std::string::npos);   // 换行
    CHECK(url.find('#') == std::string::npos);
    CHECK(url.find("&body=") != std::string::npos);
    // 页脚：版本/平台/语言在，联系方式绝不在（公开 Issue 隐私）
    CHECK(url.find("0.1.0") != std::string::npos);
    CHECK(url.find("windows") != std::string::npos);
    CHECK(url.find("zh-TW") != std::string::npos);
    CHECK(url.find("secret") == std::string::npos);
    CHECK(url.find("example.com") == std::string::npos);
    // 完整 URL 形式的 repo 也接受；无效 repo 返回空
    CHECK_EQ(buildGithubIssueUrl(
                 "https://github.com/kaylechou/"
                 "propresenter-lyric-tool-native/",
                 f),
             url);
    CHECK(buildGithubIssueUrl("", f).empty());
    CHECK(buildGithubIssueUrl("noslash", f).empty());
    CHECK(buildGithubIssueUrl("a/b/c", f).empty());
    CHECK(buildGithubIssueUrl("a b/c", f).empty());
    // API 形状：title 前缀/body 页脚/labels，无 contact 字段
    auto payload = buildFeedbackIssuePayload(f);
    CHECK_EQ(payload.find("title")->stringValue,
             std::string("[bug] 导出 & 失败 #1"));
    CHECK(payload.find("body")->stringValue.find("App version: 0.1.0") !=
          std::string::npos);
    CHECK(payload.find("body")->stringValue.find("secret") ==
          std::string::npos);
    CHECK(payload.find("contact") == nullptr);
    CHECK(payload.find("labels")->arrayValue.size() == 1);
    CHECK_EQ(payload.find("labels")->arrayValue[0].stringValue,
             std::string("bug"));
    // 校验门：空标题/空正文不过，app 不应打开浏览器
    FeedbackForm empty;
    CHECK(!validateFeedback(empty).empty());
  }

  // ---- 共享歌库同步：新增 / 冲突保留双方 / 删除不传播 --------------------
  {
    Library local, remote;
    local.songs = {song("s1", "歌一", "本地词"), song("s2", "歌二", "词二"),
                   song("s3", "本地独有", "词三")};
    remote.songs = {song("s1", "歌一", "远端改过的词"),  // 冲突
                    song("s2", "歌二", "词二"),          // 相同
                    song("s4", "远端新增", "词四"),      // 新增
                    song("", "", "")};                   // 无效跳过
    // remote 没有 s3（远端已删）-> 删除不同步，本地保留
    auto counter = std::make_shared<int>(0);
    auto r = mergeSharedLibrary(local, remote, [counter] {
      return "copy-" + std::to_string(++*counter);
    });
    CHECK(r.added == 1 && r.conflicts == 1 && r.unchanged == 1 &&
          r.skipped == 1);
    CHECK(local.songs.size() == 5);
    bool hasLocal = false, hasRemoteCopy = false, hasS3 = false, hasS4 = false;
    for (const auto& s : local.songs) {
      if (s.id == "s1" && s.lyrics == "本地词") hasLocal = true;
      if (s.id == "copy-1" && s.lyrics == "远端改过的词") hasRemoteCopy = true;
      if (s.id == "s3") hasS3 = true;
      if (s.id == "s4") hasS4 = true;
    }
    CHECK(hasLocal && hasRemoteCopy && hasS3 && hasS4);  // 双方都在、删除未传播
    CHECK(r.conflictSongIds == std::vector<std::string>({"copy-1"}));
    // 再次同步同一远端：s1 仍冲突再留一份（手动同步的既定行为），
    // s4 已存在且相同 -> unchanged，不重复新增。
    auto r2 = mergeSharedLibrary(local, remote);
    CHECK(r2.added == 0 && r2.unchanged == 2 && r2.conflicts == 1);
  }
  {
    // 分类树合并 + 远端分类 id 重映射到本地同名分类
    Library local, remote;
    local.categoryTree = {CategoryNode{"cat-a", "敬拜", {}}};
    remote.categoryTree = {CategoryNode{"cat-x", "敬拜", {}},
                           CategoryNode{"cat-y", "新分类", {}}};
    LibSong s = song("s9", "新歌", "词");
    s.categories = {"cat-x", "cat-y"};
    remote.songs = {s};
    auto r = mergeSharedLibrary(local, remote);
    CHECK(r.added == 1 && local.songs.size() == 1);
    CHECK(local.songs[0].categories.size() == 2);
    CHECK_EQ(local.songs[0].categories[0], std::string("cat-a"));
    CHECK(local.categories ==
          std::vector<std::string>({"敬拜", "新分类"}));
  }

  std::printf("test_services: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
