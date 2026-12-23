// test_ocr110.cpp — 1.1.0 OCR 后端测试：云端多家契约解析/状态/额度、
// 连接测试编排（假 transport）、密钥混淆存储、PDF 多栏/表格/旋转、
// Paddle/pdftoppm 随包布局解析。不联网、不真跑模型（CI 冒烟另验）。
#include "lyriccore/import.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static int failures = 0;
static int checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);        \
      ++failures;                                                       \
    }                                                                   \
  } while (0)
#define CHECK_CONTAINS(hay, needle)                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (std::string(hay).find(needle) == std::string::npos) {           \
      std::printf("FAIL %s:%d [%s] missing [%s]\n", __FILE__, __LINE__, \
                  std::string(hay).c_str(), std::string(needle).c_str()); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

using namespace lyriccore;

static CloudHttpResponse resp(int status, std::string body,
                              std::vector<std::pair<std::string, std::string>>
                                  headers = {}) {
  CloudHttpResponse r;
  r.status = status;
  r.body = std::move(body);
  r.headers = std::move(headers);
  return r;
}
static bool hasHeader(const CloudHttpRequest& r, const std::string& name,
                      const std::string& needle) {
  for (auto& kv : r.headers)
    if (kv.first == name && kv.second.find(needle) != std::string::npos)
      return true;
  return false;
}

int main() {
  // ---- 服务商目录与配置校验 ----
  auto providers = cloudOcrProviders();
  CHECK(providers.size() >= 5);
  CHECK(cloudOcrProviderInfo("baidu") != nullptr);
  CHECK(cloudOcrProviderInfo("tencent")->needsSecretKey);
  CHECK(cloudOcrProviderInfo("openai")->needsModel);
  CHECK(cloudOcrProviderInfo("nope") == nullptr);
  {
    CloudOcrConfig c;  // generic 空配置
    CHECK(!cloudOcrConfigError(c).empty());
    c.endpoint = "https://example.com/ocr";
    c.apiKey = "k";
    CHECK(cloudOcrConfigError(c).empty());
  }
  {
    CloudOcrConfig c;
    c.provider = "baidu";
    c.apiKey = "ak";
    CHECK_CONTAINS(cloudOcrConfigError(c), "Secret");
    c.secretKey = "sk";
    CHECK(cloudOcrConfigError(c).empty());  // 端点可空用默认
  }

  // ---- 百度：token 请求/解析 + 识别请求/解析/额度错误码 ----
  {
    CloudOcrConfig c;
    c.provider = "baidu"; c.apiKey = "AK 1"; c.secretKey = "SK/2";
    auto tokReq = buildBaiduTokenRequest(c);
    // 批A：凭证进 POST body，不进 URL
    CHECK(tokReq.url.find("client_id") == std::string::npos);
    CHECK_CONTAINS(tokReq.body, "client_id=AK%201");
    CHECK_CONTAINS(tokReq.body, "client_secret=SK%2F2");
    CloudOcrStatus st;
    std::string token = parseBaiduTokenResponse(
        resp(200, R"({"access_token":"tok123","expires_in":2592000})"), &st);
    CHECK(token == "tok123" && st.ok);
    token = parseBaiduTokenResponse(
        resp(401, R"({"error":"invalid_client","error_description":"unknown client id"})"),
        &st);
    CHECK(token.empty() && st.state == CloudOcrState::AuthFailed);
    CHECK(st.errorCode == "invalid_client");

    auto req = buildCloudOcrRequest(c, "QUJD", "image/png", "tok123");
    CHECK_CONTAINS(req.url, "general_basic?access_token=tok123");
    CHECK_CONTAINS(req.body, "image=QUJD");
    CHECK(hasHeader(req, "Content-Type", "x-www-form-urlencoded"));

    auto ok = parseCloudOcrResponse(c, resp(200,
        R"({"log_id":123,"words_result_num":2,"words_result":[{"words":"奇异恩典"},{"words":"何等甘甜"}]})"));
    CHECK(ok.ok && ok.text == "奇异恩典\n何等甘甜");
    CHECK(ok.requestId == "123");
    CHECK(ok.quotaRemaining == -1);  // 接口没给额度就不编造
    auto quota = parseCloudOcrResponse(c, resp(200,
        R"({"error_code":17,"error_msg":"Open api daily request limit reached"})"));
    CHECK(quota.state == CloudOcrState::QuotaExceeded);
    CHECK(quota.errorCode == "17");
    auto qps = parseCloudOcrResponse(c, resp(200,
        R"({"error_code":18,"error_msg":"Open api qps request limit reached"})"));
    CHECK(qps.state == CloudOcrState::RateLimited);
  }

  // ---- 腾讯：TC3 签名形状 + 解析 ----
  {
    CloudOcrConfig c;
    c.provider = "tencent"; c.apiKey = "AKIDtest"; c.secretKey = "secret";
    auto req = buildCloudOcrRequest(c, "QUJD", "image/png", "", 1700000000);
    CHECK(hasHeader(req, "X-TC-Action", "GeneralBasicOCR"));
    CHECK(hasHeader(req, "Authorization", "TC3-HMAC-SHA256 Credential=AKIDtest/2023-11-14/ocr/tc3_request"));
    CHECK(hasHeader(req, "Authorization", "Signature="));
    // 同输入签名确定（可复现），换密钥签名必变。
    auto req2 = buildCloudOcrRequest(c, "QUJD", "image/png", "", 1700000000);
    CHECK(req.headers.back().second == req2.headers.back().second);
    c.secretKey = "other";
    auto req3 = buildCloudOcrRequest(c, "QUJD", "image/png", "", 1700000000);
    CHECK(req.headers.back().second != req3.headers.back().second);
    c.secretKey = "secret";

    auto ok = parseCloudOcrResponse(c, resp(200,
        R"({"Response":{"TextDetections":[{"DetectedText":"主歌一"},{"DetectedText":"副歌"}],"RequestId":"req-1"}})"));
    CHECK(ok.ok && ok.text == "主歌一\n副歌" && ok.requestId == "req-1");
    auto auth = parseCloudOcrResponse(c, resp(200,
        R"({"Response":{"Error":{"Code":"AuthFailure.SignatureFailure","Message":"bad sign"},"RequestId":"r2"}})"));
    CHECK(auth.state == CloudOcrState::AuthFailed);
    auto limit = parseCloudOcrResponse(c, resp(200,
        R"({"Response":{"Error":{"Code":"RequestLimitExceeded","Message":"too fast"},"RequestId":"r3"}})"));
    CHECK(limit.state == CloudOcrState::RateLimited);
  }

  // ---- Google Vision ----
  {
    CloudOcrConfig c;
    c.provider = "google"; c.apiKey = "gkey";
    auto req = buildCloudOcrRequest(c, "QUJD", "image/png");
    CHECK(hasHeader(req, "X-Goog-Api-Key", "gkey"));
    CHECK_CONTAINS(req.body, "DOCUMENT_TEXT_DETECTION");
    auto ok = parseCloudOcrResponse(c, resp(200,
        R"({"responses":[{"fullTextAnnotation":{"text":"奇异恩典\nAmazing grace\n"}}]})"));
    CHECK(ok.ok);
    CHECK_CONTAINS(ok.text, "奇异恩典");
    auto quota = parseCloudOcrResponse(c, resp(429,
        R"({"error":{"code":429,"message":"quota","status":"RESOURCE_EXHAUSTED"}})",
        {{"Retry-After", "30"}}));
    CHECK(quota.state == CloudOcrState::QuotaExceeded);
    CHECK(quota.retryAfterSec == 30);
  }

  // ---- OpenAI 兼容 + 通用：请求形状、额度头、错误分类 ----
  {
    CloudOcrConfig c;
    c.provider = "openai"; c.apiKey = "sk-x"; c.model = "gpt-4o-mini";
    auto req = buildCloudOcrRequest(c, "QUJD", "image/jpeg");
    CHECK(hasHeader(req, "Authorization", "Bearer sk-x"));
    CHECK_CONTAINS(req.body, "data:image/jpeg;base64,QUJD");
    CHECK_CONTAINS(req.body, "gpt-4o-mini");
    auto ok = parseCloudOcrResponse(c, resp(200,
        R"({"choices":[{"message":{"content":"歌词一行"}}]})",
        {{"x-ratelimit-remaining", "42"}, {"x-ratelimit-limit", "100"}}));
    CHECK(ok.ok && ok.text == "歌词一行");
    CHECK(ok.quotaRemaining == 42 && ok.quotaTotal == 100);
    auto quota = parseCloudOcrResponse(c, resp(429,
        R"({"error":{"message":"You exceeded your current quota","code":"insufficient_quota"}})"));
    CHECK(quota.state == CloudOcrState::QuotaExceeded);
    auto auth = parseCloudOcrResponse(c, resp(401,
        R"({"error":{"message":"Incorrect API key","code":"invalid_api_key"}})"));
    CHECK(auth.state == CloudOcrState::AuthFailed);
    // 连接测试走 GET /models，不耗识别额度。
    auto testReq = buildCloudOcrTestRequest(c);
    CHECK(testReq.method == "GET");
    CHECK_CONTAINS(testReq.url, "/v1/models");
  }
  {
    CloudOcrConfig c;
    c.endpoint = "https://example.com/ocr"; c.apiKey = "k";
    auto ok = parseCloudOcrResponse(c, resp(200,
        R"({"text":"通用文本","quota_remaining":7})"));
    CHECK(ok.ok && ok.quotaRemaining == 7);
    auto net = parseCloudOcrResponse(c, [] {
      CloudHttpResponse r; r.status = 0; r.error = "timeout"; return r;
    }());
    CHECK(net.state == CloudOcrState::NetworkError);
    CHECK_CONTAINS(net.messageZh, "timeout");
    auto empty = parseCloudOcrResponse(c, resp(200, R"({"text":""})"));
    CHECK(empty.state == CloudOcrState::EmptyText && !empty.ok);
  }

  // ---- 连接测试/识别编排（假 transport，含百度两段）----
  {
    CloudOcrConfig c;
    c.provider = "baidu"; c.apiKey = "ak"; c.secretKey = "sk";
    int calls = 0;
    CloudHttpTransport fake = [&](const CloudHttpRequest& r) {
      ++calls;
      if (r.url.find("/oauth/") != std::string::npos)
        return resp(200, R"({"access_token":"tok"})");
      CHECK_CONTAINS(r.url, "access_token=tok");
      return resp(200, R"({"words_result":[]})");  // 测试图无文字
    };
    auto st = testCloudOcrConnection(c, fake, 1700000000);
    CHECK(st.ok && calls == 2);
    CHECK_CONTAINS(st.messageZh, "连接成功");
    // 鉴权失败时不发识别请求。
    calls = 0;
    CloudHttpTransport badAuth = [&](const CloudHttpRequest&) {
      ++calls;
      return resp(401, R"({"error":"invalid_client"})");
    };
    st = testCloudOcrConnection(c, badAuth, 1700000000);
    CHECK(!st.ok && st.state == CloudOcrState::AuthFailed && calls == 1);
    // 未配置不发请求。
    CloudOcrConfig empty;
    st = testCloudOcrConnection(empty, fake, 0);
    CHECK(st.state == CloudOcrState::NotConfigured);
    // 识别编排。
    CloudHttpTransport fakeOcr = [&](const CloudHttpRequest& r) {
      if (r.url.find("/oauth/") != std::string::npos)
        return resp(200, R"({"access_token":"tok"})");
      return resp(200, R"({"words_result":[{"words":"识别行"}]})");
    };
    std::vector<uint8_t> img = {1, 2, 3};
    st = recognizeCloudOcr(c, img, "image/png", fakeOcr, 1700000000);
    CHECK(st.ok && st.text == "识别行");
  }
  {
    CloudOcrConfig c;
    c.provider = "openai"; c.apiKey = "sk"; c.model = "m";
    CloudHttpTransport fake = [](const CloudHttpRequest& r) {
      CHECK(r.method == "GET");
      return resp(200, R"({"data":[{"id":"m"}]})",
                  {{"x-ratelimit-remaining", "9"}});
    };
    auto st = testCloudOcrConnection(c, fake, 0);
    CHECK(st.ok && st.quotaRemaining == 9);
  }

  // ---- 密钥混淆存储：不落明文、往返、换盐解不出原文、脱敏 ----
  {
    const std::string secret = "sk-live-1234567890abcdef";
    std::string stored = encodeStoredSecret(secret, "machine-salt-a");
    CHECK(isStoredSecretEncoded(stored));
    CHECK(stored.find(secret) == std::string::npos);
    CHECK(stored.find("1234567890") == std::string::npos);
    CHECK(decodeStoredSecret(stored, "machine-salt-a") == secret);
    CHECK(decodeStoredSecret(stored, "machine-salt-b") != secret);
    CHECK(decodeStoredSecret("plaintext", "s").empty());
    CHECK(encodeStoredSecret("", "s").empty());
    CHECK(redactSecretForLog(secret) == "sk***ef");
    CHECK(redactSecretForLog("abc") == "***");
  }

  // ---- PDF 多栏（3 栏）/表格/旋转 ----
  {
    auto run = [](const char* t, double x, double y, double w = 80,
                  int rot = 0) {
      PdfTextRun r;
      r.text = t; r.x = x; r.y = y; r.width = w; r.fontSize = 12;
      r.rotation = rot;
      return r;
    };
    // 三栏歌词：栏 x=40/300/560，每栏 3 行长行，内容流交错给出。
    std::vector<PdfTextRun> runs;
    const char* colText[3][3] = {
        {"第一栏第一行歌词内容啊啊啊啊", "第一栏第二行歌词内容啊啊啊啊", "第一栏第三行歌词内容啊啊啊啊"},
        {"第二栏第一行歌词内容啊啊啊啊", "第二栏第二行歌词内容啊啊啊啊", "第二栏第三行歌词内容啊啊啊啊"},
        {"第三栏第一行歌词内容啊啊啊啊", "第三栏第二行歌词内容啊啊啊啊", "第三栏第三行歌词内容啊啊啊啊"}};
    for (int row = 0; row < 3; ++row) {
      double y = 700 - row * 30;
      runs.push_back(run(colText[2][row], 560, y, 180));
      runs.push_back(run(colText[0][row], 40, y, 180));
      runs.push_back(run(colText[1][row], 300, y, 180));
    }
    auto lines = orderPdfTextRuns(runs, 800);
    CHECK(lines.size() == 9);
    if (lines.size() == 9) {
      CHECK(lines[0] == colText[0][0] && lines[2] == colText[0][2]);
      CHECK(lines[3] == colText[1][0] && lines[6] == colText[2][0] &&
            lines[8] == colText[2][2]);
    }
    // 表格：3 列 x 3 行，列对齐 -> 制表符连接。
    std::vector<PdfTextRun> table;
    const char* cells[3][3] = {{"歌名", "调性", "速度"},
                               {"奇异恩典", "G", "72"},
                               {"圣灵请祢来", "D", "68"}};
    for (int row = 0; row < 3; ++row)
      for (int col = 0; col < 3; ++col)
        table.push_back(run(cells[row][col], 40 + col * 150, 700 - row * 30,
                            60));
    lines = orderPdfTextRuns(table, 595);
    CHECK(lines.size() == 3);
    if (lines.size() == 3) {
      CHECK(lines[0] == "歌名\t调性\t速度");
      CHECK(lines[1] == "奇异恩典\tG\t72");
    }
    // 旋转 90 度（Tm 逆时针）：文本沿 +y 方向，行向 +x 推进
    // （pdftotext 对照实证：第一行 x 小、第二行 x 大）。
    std::vector<PdfTextRun> rot;
    rot.push_back(run("第二行", 200, 100, 80, 90));
    rot.push_back(run("第一行", 100, 100, 80, 90));
    lines = orderPdfTextRuns(rot, 595);
    CHECK(lines.size() == 2);
    if (lines.size() == 2) CHECK(lines[0] == "第一行" && lines[1] == "第二行");
    // 旋转 180：u=-x、v=-y。
    std::vector<PdfTextRun> rot180;
    rot180.push_back(run("下行", 100, 700, 80, 180));
    rot180.push_back(run("上行", 100, 100, 80, 180));
    lines = orderPdfTextRuns(rot180, 595);
    CHECK(lines.size() == 2);
    if (lines.size() == 2) CHECK(lines[0] == "上行" && lines[1] == "下行");
  }

  // ---- Paddle / pdftoppm 随包布局解析（临时目录假文件）----
  {
    namespace fs = std::filesystem;
    fs::path root = fs::temp_directory_path() / "ocr110-test-layout";
    std::error_code ec;
    fs::remove_all(root, ec);
    auto touch = [&](const fs::path& p) {
      fs::create_directories(p.parent_path());
      std::ofstream(p, std::ios::binary) << "x";
      fs::permissions(p, fs::perms::owner_all, ec);
    };
    // Windows 布局
    touch(root / "ocr/paddle/paddle_ocr.exe");
    for (auto& f : requiredPaddleModelFiles())
      touch(root / "ocr/paddle/models" / f);
    touch(root / "ocr/pdftoppm.exe");
    auto pr = resolvePaddleOcr(root.string(), "", OcrPlatform::Windows);
    CHECK(pr.usable && pr.source == OcrEngineSource::Bundled);
    auto pdf = resolvePdfRenderer(root.string(), "", OcrPlatform::Windows);
    CHECK(pdf.usable && pdf.source == OcrEngineSource::Bundled);
    // Mac 布局
    touch(root / "ocr/bin/paddle_ocr");
    touch(root / "ocr/bin/pdftoppm");
    pr = resolvePaddleOcr(root.string(), "", OcrPlatform::MacOS);
    CHECK(pr.usable);
    pdf = resolvePdfRenderer(root.string(), "", OcrPlatform::MacOS);
    CHECK(pdf.usable);
    // 模型缺失明确降级点名
    fs::remove(root / "ocr/paddle/models/ppocr_keys_v1.txt");
    pr = resolvePaddleOcr(root.string(), "", OcrPlatform::Windows);
    CHECK(!pr.usable);
    CHECK_CONTAINS(pr.notice, "ppocr_keys_v1.txt");
    fs::remove_all(root, ec);
  }

  std::printf("test_ocr110: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
