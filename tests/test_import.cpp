// test_import.cpp — 导入模块 core 测试（文本/字幕/OCR/PDF/歌谱过滤）。
// OCR 实跑：环境变量 LYRIC_TESSERACT_EXE 指向 tesseract 可执行文件时
// （可选 LYRIC_TESSDATA_DIR）生成自制文字图实跑识别；未设置且 PATH 无
// tesseract 时断言明确降级路径，绝不假装可用。2026-12-16 已用 apt-get
// download 解压到 /tmp 的 tesseract 5.3.4 + chi_sim/eng 实跑验证（见
// core/include/lyriccore/import.hpp 头注释）。
#include "lyriccore/import.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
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
                  std::string(hay).c_str(), std::string(needle).c_str());                    \
      ++failures;                                                       \
    }                                                                   \
  } while (0)
#define CHECK_NOT_CONTAINS(hay, needle)                                 \
  do {                                                                  \
    ++checks;                                                           \
    if (std::string(hay).find(needle) != std::string::npos) {           \
      std::printf("FAIL %s:%d [%s] should not contain [%s]\n",          \
                  __FILE__, __LINE__, std::string(hay).c_str(), std::string(needle).c_str()); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

using namespace lyriccore;
using Bytes = std::vector<uint8_t>;
static Bytes toBytes(const std::string& s) { return Bytes(s.begin(), s.end()); }

// 最小 PDF 拼装（xref 偏移不求精确，内置提取器按 stream 扫描；
// 真实 PDF 由生成器写正确 xref，提取路径相同）。
static Bytes makePdf(const std::vector<std::pair<std::string, std::string>>& streams,
                     const std::string& extra = "") {
  std::string pdf = "%PDF-1.4\n";
  int obj = 1;
  for (auto& [dict, data] : streams) {
    pdf += std::to_string(obj++) + " 0 obj\n<< " + dict + " /Length " +
           std::to_string(data.size()) + " >>\nstream\n" + data +
           "\nendstream\nendobj\n";
  }
  pdf += extra;
  pdf += "trailer\n<< /Root 1 0 R >>\n%%EOF\n";
  return toBytes(pdf);
}

// 5x7 点阵字生成 PGM 文字图（自制图，供 tesseract 实跑）。
static bool writeBlockTextPgm(const std::string& path, const std::string& text) {
  static const std::map<char, std::vector<std::string>> kFont = {
      {'A', {"01110","10001","10001","11111","10001","10001","10001"}},
      {'M', {"10001","11011","10101","10101","10001","10001","10001"}},
      {'Z', {"11111","00001","00010","00100","01000","10000","11111"}},
      {'I', {"01110","00100","00100","00100","00100","00100","01110"}},
      {'N', {"10001","11001","10101","10011","10001","10001","10001"}},
      {'G', {"01110","10001","10000","10111","10001","10001","01111"}},
      {'R', {"11110","10001","10001","11110","10100","10010","10001"}},
      {'C', {"01110","10001","10000","10000","10000","10001","01110"}},
      {'E', {"11111","10000","10000","11110","10000","10000","11111"}},
      {' ', {"00000","00000","00000","00000","00000","00000","00000"}},
  };
  const int scale = 14, pad = 40;
  int w = pad * 2 + static_cast<int>(text.size()) * 6 * scale;
  int h = pad * 2 + 7 * scale;
  std::vector<uint8_t> px(static_cast<size_t>(w * h), 255);
  for (size_t i = 0; i < text.size(); ++i) {
    auto it = kFont.find(text[i]);
    if (it == kFont.end()) return false;
    for (int r = 0; r < 7; ++r)
      for (int c = 0; c < 5; ++c)
        if (it->second[r][c] == '1')
          for (int dy = 0; dy < scale; ++dy)
            for (int dx = 0; dx < scale; ++dx)
              px[static_cast<size_t>((pad + r * scale + dy) * w + pad +
                                     (static_cast<int>(i) * 6 + c) * scale +
                                     dx)] = 0;
  }
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out << "P5\n" << w << " " << h << "\n255\n";
  out.write(reinterpret_cast<const char*>(px.data()),
            static_cast<std::streamsize>(px.size()));
  return static_cast<bool>(out);
}

int main() {
  // ---- txt：BOM + 段落 ----
  {
    std::string txt = "\xEF\xBB\xBF主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n\n副歌\n赞美主恩典\n";
    auto r = importTextBytes(toBytes(txt), "song.txt");
    CHECK(r.ok && r.source == ImportSource::PlainText);
    CHECK(r.encoding == "UTF-8");
    CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");
    CHECK_CONTAINS(r.text, "副歌");
  }
  // ---- md：剥标记 ----
  {
    std::string md = "# 奇异恩典\n\n**主歌一**\n奇异恩典[何等](https://example.com)甘甜\n- 我罪已得赦免\n\n---\n> 赞美主\n";
    auto r = importTextBytes(toBytes(md), "song.md");
    CHECK(r.ok && r.source == ImportSource::Markdown);
    CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");
    CHECK_NOT_CONTAINS(r.text, "**");
    CHECK_NOT_CONTAINS(r.text, "example.com");
    CHECK_NOT_CONTAINS(r.text, "#");
  }
  // ---- srt（扩展名）与 .txt 装 srt（内容识别）----
  {
    std::string srt =
        "1\n00:00:01,000 --> 00:00:04,000\n奇异恩典何等甘甜\n\n"
        "2\n00:00:05,000 --> 00:00:08,000\n我罪已得赦免\n";
    auto r = importTextBytes(toBytes(srt), "song.srt");
    CHECK(r.ok && r.source == ImportSource::Srt);
    CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");
    CHECK_NOT_CONTAINS(r.text, "-->");
    auto r2 = importTextBytes(toBytes(srt), "song.txt");
    CHECK(r2.ok && r2.source == ImportSource::Srt);
  }
  // ---- vtt ----
  {
    std::string vtt =
        "WEBVTT\n\n00:01.000 --> 00:04.000\nAmazing grace how sweet\n\n"
        "00:05.000 --> 00:08.000\nThat saved a wretch like me\n";
    auto r = importTextBytes(toBytes(vtt), "song.vtt");
    CHECK(r.ok && r.source == ImportSource::Vtt);
    CHECK_CONTAINS(r.text, "Amazing grace");
    CHECK_NOT_CONTAINS(r.text, "WEBVTT");
  }
  // ---- lrc：歌名 + 时间标签剥离 ----
  {
    std::string lrc =
        "[ti:奇异恩典]\n[ar:佚名]\n[00:01.00]奇异恩典何等甘甜\n"
        "[00:05.50]我罪已得赦免\n[00:10.00]前瞎今得看见\n";
    auto r = importTextBytes(toBytes(lrc), "song.lrc");
    CHECK(r.ok && r.source == ImportSource::Lrc);
    CHECK(r.title == "奇异恩典");
    CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");
    CHECK_NOT_CONTAINS(r.text, "[00:");
  }
  // ---- ass ----
  {
    std::string ass =
        "[Script Info]\nTitle: test\n\n[Events]\n"
        "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, "
        "Effect, Text\n"
        "Dialogue: 0,0:00:01.00,0:00:04.00,Default,,0,0,0,,奇异恩典何等甘甜\n"
        "Dialogue: 0,0:00:05.00,0:00:08.00,Default,,0,0,0,,我罪已得赦免\n";
    auto r = importTextBytes(toBytes(ass), "song.ass");
    CHECK(r.ok && r.source == ImportSource::Ass);
    CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");
    CHECK_NOT_CONTAINS(r.text, "Dialogue");
  }
  // ---- 编码：GBK 转码 / 坏字节明确报错 / UTF-16LE ----
  {
    // 「奇异恩典何等甘甜\n主歌一\n」GBK 字节
    Bytes gbk = {0xC6,0xE6,0xD2,0xEC,0xB6,0xF7,0xB5,0xE4,0xBA,0xCE,0xB5,0xC8,
                 0xB8,0xCA,0xCC,0xF0,'\n',0xD6,0xF7,0xB8,0xE8,0xD2,0xBB,'\n'};
    auto r = importTextBytes(gbk, "song.txt");
    CHECK(r.ok);
    CHECK(r.encoding == "GBK/GB18030");
    CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");

    Bytes bad = {0xFF, 0xFE, 0x41};  // UTF-16LE BOM + 半个单元后无内容
    auto decBad = decodeTextBytes(Bytes{0x80, 0x80, 0x80, 'a'});
    CHECK(!decBad.ok && !decBad.error.empty());  // 不乱码假装
    (void)bad;

    // UTF-16LE「主歌」+ BOM
    Bytes u16 = {0xFF, 0xFE, 0x3B, 0x4E, 0x4C, 0x6B, 0x0A, 0x00,
                 0x47, 0x59, 0x02, 0x5F, 0x60, 0x60, 0x65, 0x51};
    auto dec = decodeTextBytes(u16);
    CHECK(dec.ok && dec.encoding == "UTF-16LE");
    CHECK_CONTAINS(dec.utf8, "主歌");
  }
  // ---- 歌谱文本过滤：简谱/和弦/谱头删、歌词留 ----
  {
    std::string sheet =
        "谢谢你成为我的家（D原调）\nBm7 D/A G\n5 3 2 1 - 5 -\n"
        "【主歌】\n奇异恩典何等甘甜\n我罪已得赦免\n"
        "【副歌】\n哈利路亚赞美祢\n哈利路亚歌唱祢\n";
    ImportOptions opt;
    opt.sheetFilter = true;
    opt.sheetFilterSet = true;
    auto r = importTextBytes(toBytes(sheet), "sheet.txt", opt);
    CHECK(r.ok);
    CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");
    CHECK_CONTAINS(r.text, "我罪已得赦免");
    CHECK_NOT_CONTAINS(r.text, "5 3 2 1");
    CHECK_NOT_CONTAINS(r.text, "Bm7");
    CHECK(r.title == "谢谢你成为我的家");
  }
  // ---- OCR 降级路径 ----
  {
    UnavailableOcrEngine unavail;
    CHECK(!unavail.available());
    CHECK_CONTAINS(unavail.unavailableReason(), "OCR");
    auto r = importImageFile("whatever.png", &unavail);
    CHECK(!r.ok && r.source == ImportSource::ImageOcr);
    CHECK_CONTAINS(r.error, "手动粘贴");
    auto r2 = importImageFile("whatever.png", nullptr);
    CHECK(!r2.ok && !r2.error.empty());
    TesseractCliOcrEngine bogus("/nonexistent/tesseract-xyz");
    CHECK(!bogus.available());
    CHECK_CONTAINS(bogus.unavailableReason(), "tesseract");
    CHECK(!bogus.recognize("whatever.png").ok);
  }
  // ---- OCR 实跑（有 tesseract 时）----
  {
    const char* exeEnv = std::getenv("LYRIC_TESSERACT_EXE");
    const char* tessEnv = std::getenv("LYRIC_TESSDATA_DIR");
    TesseractCliOcrEngine engine(exeEnv ? exeEnv : "", "eng",
                                 tessEnv ? tessEnv : "");
    if (engine.available()) {
      const std::string img = "import_test_ocr.pgm";
      CHECK(writeBlockTextPgm(img, "AMAZING GRACE"));
      auto ocr = engine.recognize(img);
      CHECK(ocr.ok);
      CHECK_CONTAINS(ocr.text, "AMAZING");
      CHECK_CONTAINS(ocr.text, "GRACE");
      auto r = importImageFile(img, &engine);
      CHECK(r.ok && r.source == ImportSource::ImageOcr);
      CHECK_CONTAINS(r.text, "AMAZING");
      CHECK_CONTAINS(r.notice, "校对");
      std::remove(img.c_str());
      std::printf("OCR real run: %s -> [%s]\n",
                  engine.resolvedExePath().c_str(), ocr.text.c_str());
    } else {
      // 无引擎环境：降级断言已在上一段覆盖，这里只记录
      std::printf("OCR engine unavailable in this env; degradation asserted\n");
      CHECK(!engine.unavailableReason().empty());
    }
  }
  // ---- PDF：未压缩内容流 + 谱面过滤只取歌词 ----
  {
    std::string content =
        "BT /F1 24 Tf 72 720 Td (G  C  D  G) Tj 0 -30 Td "
        "(5 3 2 1 -) Tj 0 -30 Td (Amazing grace how sweet) Tj 0 -30 Td "
        "(That saved a wretch like me) Tj ET";
    auto pdf = makePdf({{"/Type /Page", content}});
    auto raw = extractPdfText(pdf);
    CHECK(raw.ok);
    CHECK_CONTAINS(raw.text, "Amazing grace");
    auto r = importPdfBytes(pdf);
    CHECK(r.ok && r.source == ImportSource::Pdf);
    CHECK_CONTAINS(r.text, "Amazing grace how sweet");
    CHECK_NOT_CONTAINS(r.text, "5 3 2 1");
  }
  // ---- PDF：FlateDecode（zlib 实压数据，动态/固定 Huffman 路径）----
  {
    static const uint8_t kFlate[] = {
        120,218,115,10,81,208,119,51,84,48,50,81,8,73,83,48,55,2,34,3,133,
        144,20,5,13,199,220,196,170,204,188,116,133,244,162,196,228,84,133,
        140,252,114,133,226,242,212,212,18,77,133,144,44,5,3,5,93,99,136,
        170,144,140,196,18,133,226,196,178,212,20,133,68,133,242,162,212,
        146,228,12,133,156,204,236,84,133,220,84,176,74,215,16,0,20,56,28,78};
    std::string comp(reinterpret_cast<const char*>(kFlate), sizeof(kFlate));
    auto pdf = makePdf({{"/Filter /FlateDecode", comp}});
    auto r = importPdfBytes(pdf);
    CHECK(r.ok);
    CHECK_CONTAINS(r.text, "Amazing grace how sweet");
    CHECK_CONTAINS(r.text, "wretch");
  }
  // ---- PDF：ToUnicode CID 中文 ----
  {
    std::string cmap =
        "/CIDInit /ProcSet findresource begin\n12 dict begin\n"
        "begincmap\n1 begincodespacerange\n<0000> <FFFF>\n"
        "endcodespacerange\n4 beginbfchar\n"
        "<0001> <5947>\n<0002> <5F02>\n<0003> <6069>\n<0004> <5178>\n"
        "endbfchar\nendcmap\nend\nend";
    std::string content = "BT /F1 24 Tf 72 720 Td <0001000200030004> Tj ET";
    auto pdf = makePdf({{"/Type /Page", content}, {"", cmap}});
    auto raw = extractPdfText(pdf);
    CHECK(raw.ok);
    CHECK_CONTAINS(raw.text, "奇异恩典");
  }
  // ---- PDF：子集字体无 ToUnicode（Illustrator 歌谱）乱码转 OCR ----
  {
    // 中文 CID 双字节 + 英文 gid 单字节小码，形如《Let's Praise》
    // AdobeMingStd/Minion 子集无 ToUnicode：不得 ok 把方框填给用户，
    // 须 ok=false 且 pdfShouldFallbackToOcr 走渲染 OCR。
    std::string content =
        "BT /C0_0 21 Tf 72 720 Td <0253039D0538175407D5> Tj "
        "0 -30 Td <0D5A03DC006A0891036D1345> Tj "
        "0 -30 Td (\037\037\036\037\035\034\033\032) Tj "
        "0 -30 Td <0065077311431634006507EA08121180> Tj ET";
    auto pdf = makePdf({{"/Type /Page", content}});
    auto raw = extractPdfText(pdf);
    CHECK(!raw.ok);
    CHECK_CONTAINS(raw.error, "ToUnicode");
    CHECK(pdfShouldFallbackToOcr(raw));
    CHECK(!importPdfBytes(pdf).ok);
  }
  // ---- PDF 降级：无文本层转 OCR；加密/坏/截断/超限不转（清单12/B3）----
  {
    auto noText = makePdf({{"/Type /Page", "q 1 0 0 1 0 0 cm /Im1 Do Q"}});
    auto r = importPdfBytes(noText);
    CHECK(!r.ok);
    CHECK_CONTAINS(r.error, "OCR");
    CHECK(pdfShouldFallbackToOcr(extractPdfText(noText)));  // 真扫描型
    auto enc = makePdf({{"/Type /Page", "BT (x) Tj ET"}},
                       "9 0 obj\n<< /Filter /Standard >>\nendobj\n"
                       "trailer2 << /Encrypt 9 0 R >>\n");
    auto encRaw = extractPdfText(enc);
    CHECK(!encRaw.ok);
    CHECK_CONTAINS(encRaw.error, "加密");
    CHECK_NOT_CONTAINS(encRaw.error, "没有文本层");  // 不误判扫描型
    CHECK(!pdfShouldFallbackToOcr(encRaw));
    CHECK(!importPdfBytes(enc).ok);
    // 坏文件：非 PDF / 空 / 头不在前 1024 字节
    for (auto bad : {toBytes("not a pdf"), Bytes{},
                     toBytes(std::string(2000, 'x') + "%PDF-1.4\n%%EOF")}) {
      auto raw = extractPdfText(bad);
      CHECK(!raw.ok);
      CHECK_CONTAINS(raw.error, "不转 OCR");
      CHECK(!pdfShouldFallbackToOcr(raw));
      CHECK(!importPdfBytes(bad).ok);
    }
    // 截断：有头无 %%EOF（尾部 2048 内）、完整 PDF 砍掉尾巴
    auto trunc = toBytes("%PDF-1.4\n" + std::string(200, 'x'));
    auto truncRaw = extractPdfText(trunc);
    CHECK(!truncRaw.ok);
    CHECK_CONTAINS(truncRaw.error, "截断");
    CHECK(!pdfShouldFallbackToOcr(truncRaw));
    auto whole = makePdf({{"/Type /Page",
                           "BT /F1 24 Tf 72 720 Td (Amazing grace) Tj ET"}});
    CHECK(extractPdfText(whole).ok);
    whole.resize(whole.size() - 10);  // 砍掉 %%EOF
    auto cutRaw = extractPdfText(whole);
    CHECK(!cutRaw.ok);
    CHECK(!pdfShouldFallbackToOcr(cutRaw));
    // 超限：>128MB 在整份拷贝前拒绝（向量本身即入参，只验判定）
    Bytes big(128u * 1024 * 1024 + 1, 0);
    auto bigRaw = extractPdfText(big);
    CHECK(!bigRaw.ok);
    CHECK_CONTAINS(bigRaw.error, "128MB");
    CHECK(!pdfShouldFallbackToOcr(bigRaw));
    // 未知错误/空错误不转 OCR（白名单）
    PdfTextResult unknown; unknown.ok = false; unknown.error = "未知失败";
    CHECK(!pdfShouldFallbackToOcr(unknown));
    PdfTextResult empty; empty.ok = false;
    CHECK(!pdfShouldFallbackToOcr(empty));
    PdfTextResult okRes; okRes.ok = true; okRes.error = "没有文本层";
    CHECK(!pdfShouldFallbackToOcr(okRes));
    CHECK(BuiltinPdfTextExtractor().available());
  }
  // ---- PDF 质量门（decodeUtf8 口径）：少量乱码不误转、占比高转 OCR ----
  {
    auto few = makePdf({{"/Type /Page",
                         "BT /F1 24 Tf 72 720 Td "
                         "(Amazing grace how sweet the sound) Tj ET"}});
    CHECK(extractPdfText(few).ok);
    auto many = makePdf({{"/Type /Page",
                          "BT /F1 24 Tf 72 720 Td "
                          "(\\001\\001\\001\\001ab) Tj ET"}});
    auto manyRaw = extractPdfText(many);
    CHECK(!manyRaw.ok);
    CHECK(pdfShouldFallbackToOcr(manyRaw));
  }
  // ---- importFile 分发 ----
  {
    const std::string txtPath = "import_test_song.txt";
    {
      std::ofstream out(txtPath, std::ios::binary);
      out << "主歌一\n奇异恩典何等甘甜\n";
    }
    auto r = importFile(txtPath);
    CHECK(r.ok && r.source == ImportSource::PlainText);
    std::remove(txtPath.c_str());
    auto img = importFile("nope.png");  // 无 OCR 引擎 -> 降级
    CHECK(!img.ok && img.source == ImportSource::ImageOcr);
    auto missing = importFile("definitely_missing_file_xyz.txt");
    CHECK(!missing.ok && !missing.error.empty());
  }

  // ---- OCR 随包解析顺序（假引擎文件，不真跑 OCR；见 OCR_PACKAGING.md）----
  {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path root = fs::temp_directory_path(ec) / "lyric_ocr_resolve_test";
    fs::remove_all(root, ec);
    auto fakeExe = [](const fs::path& p) {
      fs::create_directories(p.parent_path());
      std::ofstream out(p, std::ios::binary);
      out << "fake";
      out.close();
      std::error_code e2;
      fs::permissions(p, fs::perms::owner_exec | fs::perms::group_exec |
                             fs::perms::others_exec,
                      fs::perm_options::add, e2);
    };
    auto fakeLang = [](const fs::path& tessdata, const char* lang) {
      fs::create_directories(tessdata);
      std::ofstream out(tessdata / (std::string(lang) + ".traineddata"),
                        std::ios::binary);
      out << "fake-traineddata";
    };
    CHECK(requiredOcrLanguages().size() == 2);
    CHECK(requiredOcrLanguages()[0] == "chi_sim");
    CHECK(requiredOcrLanguages()[1] == "eng");
    // 文案与 Electron 原文逐字对齐
    CHECK(std::string(ocrComponentLoadFailedNotice()) ==
          "识别组件加载失败，请重试，或在第 2 步粘贴歌词。");
    CHECK(std::string(ocrNoTextNotice()) ==
          "没识别出文字。换更清晰的谱面，或在第 2 步粘贴歌词。");

    // Win 随包齐全 -> 胜过 PATH 里的系统引擎
    fs::path winApp = root / "winapp";
    fakeExe(winApp / "ocr" / "tesseract.exe");
    fakeLang(winApp / "ocr" / "tessdata", "chi_sim");
    fakeLang(winApp / "ocr" / "tessdata", "eng");
    fs::path sysDir = root / "sysbin";
    fakeExe(sysDir / "tesseract.exe");
    fakeExe(sysDir / "tesseract");
    auto winRes = resolveTesseract(winApp.string(), sysDir.string(),
                                   OcrPlatform::Windows);
    CHECK(winRes.found && winRes.usable);
    CHECK(winRes.source == OcrEngineSource::Bundled);
    CHECK_CONTAINS(winRes.exePath, "ocr/tesseract.exe");
    CHECK_CONTAINS(winRes.tessdataDir, "ocr/tessdata");
    CHECK(winRes.missingLanguages.empty());
    TesseractCliOcrEngine winEngine(winRes, "chi_sim+eng");
    CHECK(winEngine.available());

    // Mac 随包布局 ocr/bin + ocr/lib + ocr/tessdata；appDir=Contents/MacOS
    fs::path macContents = root / "App.app" / "Contents";
    fakeExe(macContents / "Resources" / "ocr" / "bin" / "tesseract");
    fakeLang(macContents / "Resources" / "ocr" / "tessdata", "chi_sim");
    fakeLang(macContents / "Resources" / "ocr" / "tessdata", "eng");
    auto macRes = resolveTesseract((macContents / "MacOS").string(), "",
                                   OcrPlatform::MacOS);
    CHECK(macRes.usable && macRes.source == OcrEngineSource::Bundled);
    CHECK_CONTAINS(macRes.exePath, "Resources/ocr/bin/tesseract");
    CHECK_CONTAINS(macRes.libraryDir, "ocr/lib");
    // appDir 直接给 Resources 也认
    auto macRes2 = resolveTesseract((macContents / "Resources").string(), "",
                                    OcrPlatform::MacOS);
    CHECK(macRes2.usable && macRes2.source == OcrEngineSource::Bundled);

    // 随包缺 eng + PATH 有系统引擎 -> 系统救援（tessdata 不预检）
    fs::path missApp = root / "missapp";
    fakeExe(missApp / "ocr" / "bin" / "tesseract");
    fakeLang(missApp / "ocr" / "tessdata", "chi_sim");
    auto rescued = resolveTesseract(missApp.string(), sysDir.string(),
                                    OcrPlatform::Posix);
    CHECK(rescued.usable && rescued.source == OcrEngineSource::SystemPath);
    CHECK(rescued.tessdataDir.empty());

    // 随包缺 eng + PATH 无引擎 -> 降级，文案点名 eng.traineddata
    auto degraded = resolveTesseract(missApp.string(), "", OcrPlatform::Posix);
    CHECK(degraded.found && !degraded.usable);
    CHECK(degraded.missingLanguages.size() == 1 &&
          degraded.missingLanguages[0] == "eng");
    CHECK_CONTAINS(degraded.notice, "识别组件加载失败，请重试，或在第 2 步粘贴歌词。");
    CHECK_CONTAINS(degraded.notice, "eng.traineddata");
    TesseractCliOcrEngine degradedEngine(degraded, "chi_sim+eng");
    CHECK(!degradedEngine.available());
    auto imgRes = importImageFile("whatever.png", &degradedEngine);
    CHECK(!imgRes.ok);
    CHECK_CONTAINS(imgRes.error, "eng.traineddata");

    // 空语言包文件（0 字节）视为缺失
    fs::path emptyApp = root / "emptyapp";
    fakeExe(emptyApp / "ocr" / "bin" / "tesseract");
    fakeLang(emptyApp / "ocr" / "tessdata", "chi_sim");
    fs::create_directories(emptyApp / "ocr" / "tessdata");
    { std::ofstream out(emptyApp / "ocr" / "tessdata" / "eng.traineddata"); }
    auto emptyRes =
        resolveTesseract(emptyApp.string(), "", OcrPlatform::Posix);
    CHECK(!emptyRes.usable && emptyRes.missingLanguages.size() == 1);

    // 无随包 + PATH 有 -> 系统；两者皆无 -> 降级通用文案
    auto sysOnly = resolveTesseract((root / "noapp").string(),
                                    sysDir.string(), OcrPlatform::Posix);
    CHECK(sysOnly.usable && sysOnly.source == OcrEngineSource::SystemPath);
    auto none = resolveTesseract((root / "noapp").string(), "",
                                 OcrPlatform::Posix);
    CHECK(!none.found && !none.usable);
    CHECK(none.source == OcrEngineSource::None);
    CHECK_CONTAINS(none.notice, "识别组件加载失败");
    CHECK_CONTAINS(none.notice, "chi_sim");
    // PATH 多段分隔（Win ';' / Posix ':'）与空段
    auto winPath = resolveTesseract(
        "", (root / "nope").string() + ";" + sysDir.string(),
        OcrPlatform::Windows);
    CHECK(winPath.usable && winPath.source == OcrEngineSource::SystemPath);
    // missingOcrLanguages：空目录=未预检返回空；显式目录逐个核
    CHECK(missingOcrLanguages("", "chi_sim+eng").empty());
    CHECK(missingOcrLanguages((missApp / "ocr" / "tessdata").string(),
                              "chi_sim+eng")
              .size() == 1);
    // 显式 exe + tessdataDir 缺包 -> available=false（不假装可用）
    TesseractCliOcrEngine explicitMiss(
        (missApp / "ocr" / "bin" / "tesseract").string(), "chi_sim+eng",
        (missApp / "ocr" / "tessdata").string());
    CHECK(!explicitMiss.available());
    CHECK_CONTAINS(explicitMiss.unavailableReason(), "eng.traineddata");
    CHECK(!explicitMiss.recognize("whatever.png").ok);
    fs::remove_all(root, ec);
  }
  // ---- PDF 歌谱样本交叉验证（fixtures/pdf，pdftotext 对照见 README）----
  {
#ifndef LYRIC_FIXTURES_DIR
#define LYRIC_FIXTURES_DIR "tests/fixtures"
#endif
    const std::string dir = std::string(LYRIC_FIXTURES_DIR) + "/pdf/";
    // 中文歌谱：CID+ToUnicode 提取 -> 谱面过滤（和弦/简谱/页脚删、歌名认）
    auto cn = importPdfFile(dir + "chinese_sheet.pdf");
    CHECK(cn.ok && cn.source == ImportSource::Pdf);
    CHECK_CONTAINS(cn.text, "奇异恩典何等甘甜");
    CHECK_CONTAINS(cn.text, "瞎眼今得看见");
    CHECK_CONTAINS(cn.text, "哈利路亚赞美祢");
    CHECK_NOT_CONTAINS(cn.text, "5 3 2 1");
    CHECK_NOT_CONTAINS(cn.text, "第 1 页");
    std::printf("chinese_sheet title=[%s] text=[%s]\n", cn.title.c_str(),
                cn.text.c_str());
    // 英文和弦谱：TJ 词距 -260 补空格、字距 -40 不补（与 pdftotext 一致）
    auto enRaw = extractPdfText([&] {
      std::ifstream in(dir + "english_chord_sheet.pdf", std::ios::binary);
      return Bytes(std::istreambuf_iterator<char>(in),
                   std::istreambuf_iterator<char>());
    }());
    CHECK(enRaw.ok);
    CHECK_CONTAINS(enRaw.text, "Amazing gracehow sweet");
    auto en = importPdfFile(dir + "english_chord_sheet.pdf");
    CHECK(en.ok);
    CHECK_CONTAINS(en.text, "That saved a wretch like me");
    CHECK_CONTAINS(en.text, "Was blind but now I see");
    // 已知差异：英文谱头/页脚未被谱面过滤去掉（见 fixtures README）
    CHECK_CONTAINS(en.text, "Public domain hymn page 1");
    std::printf("english title=[%s] text=[%s]\n", en.title.c_str(),
                en.text.c_str());
    // 中英对照：拆分 Tj 拼回整行；提取层中英都在（按字体 ToUnicode，
    // 不串表），但谱面过滤按 Electron 现行规则丢纯英文行（cjk<=2 且
    // 含拉丁字母判短碎行）——与预期差异，记录于 fixtures/pdf/README.md，
    // clean 模块不在本子任务范围，不在此改规则。
    auto mixRaw = extractPdfText([&] {
      std::ifstream in(dir + "mixed_bilingual.pdf", std::ios::binary);
      return Bytes(std::istreambuf_iterator<char>(in),
                   std::istreambuf_iterator<char>());
    }());
    CHECK(mixRaw.ok);
    CHECK_CONTAINS(mixRaw.text, "奇异恩典何等甘甜");
    CHECK_CONTAINS(mixRaw.text, "Amazing grace how sweet the sound");
    CHECK_CONTAINS(mixRaw.text, "Hallelujah praise You Lord");
    auto mix = importPdfFile(dir + "mixed_bilingual.pdf");
    CHECK(mix.ok);
    CHECK_CONTAINS(mix.text, "奇异恩典何等甘甜");
    CHECK_NOT_CONTAINS(mix.text, "Amazing grace how sweet the sound");
    std::printf("mixed title=[%s] text=[%s]\n", mix.title.c_str(),
                mix.text.c_str());
    // 多页：两页歌词都在；页脚按版面位置（y=40）排到本页最后，
    // 与 pdftotext 视觉序一致（内容流里页脚写在歌词之前）
    auto multiRaw = extractPdfText([&] {
      std::ifstream in(dir + "multipage_sheet.pdf", std::ios::binary);
      return Bytes(std::istreambuf_iterator<char>(in),
                   std::istreambuf_iterator<char>());
    }());
    CHECK(multiRaw.ok);
    CHECK(multiRaw.text.find("第 2 页") >
          multiRaw.text.find("哈利路亚赞美祢"));
    auto multi = importPdfFile(dir + "multipage_sheet.pdf");
    CHECK(multi.ok);
    CHECK_CONTAINS(multi.text, "奇异恩典何等甘甜");
    CHECK_CONTAINS(multi.text, "哈利路亚歌唱祢");
    CHECK_NOT_CONTAINS(multi.text, "第 2 页");
    std::printf("multipage title=[%s] text=[%s]\n", multi.title.c_str(),
                multi.text.c_str());
    // 扫描图片型：无文本层 -> 明确降级提示 OCR，不返回空歌词
    auto scan = importPdfFile(dir + "scanned_image_only.pdf");
    CHECK(!scan.ok);
    CHECK_CONTAINS(scan.error, "OCR");
  }

  // ---- OCR 多引擎：29 包清单 / Paddle 解析 / 云端 / 降级组合 ----
  {
    // 29 包与 Electron app/tessdata/ 实列对齐：随包 2 + 可选 27，
    // 代码无重复、每包都有钉版下载地址、未知码无地址。
    auto packs = ocrLanguagePacks();
    CHECK(packs.size() == 29);
    std::map<std::string, int> seen;
    int bundled = 0;
    for (const auto& pack : packs) {
      seen[pack.code]++;
      if (pack.bundled) ++bundled;
      CHECK(!pack.nameZh.empty());
      CHECK_CONTAINS(ocrPackDownloadUrl(pack.code),
                     pack.code + ".traineddata");
    }
    CHECK(bundled == 2);
    CHECK(seen.size() == 29);
    for (const char* code :
         {"chi_sim", "eng", "chi_tra", "jpn", "kor", "ara", "ces", "dan",
          "deu", "ell", "fin", "fra", "heb", "hin", "hun", "ind", "ita",
          "msa", "nld", "nor", "pol", "por", "rus", "spa", "swe", "tha",
          "tur", "ukr", "vie"})
      CHECK(seen.count(code) == 1);
    CHECK(parseOcrEngineKind("paddle") == OcrEngineKind::Paddle);
    CHECK(parseOcrEngineKind("cloud") == OcrEngineKind::Cloud);
    CHECK(parseOcrEngineKind("fast") == OcrEngineKind::Tesseract);
    CHECK(parseOcrEngineKind("nonsense") == OcrEngineKind::Tesseract);
    CHECK(std::string(ocrEngineKindName(OcrEngineKind::Tesseract)) ==
          "tesseract");

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path root = fs::temp_directory_path(ec) / "lyric_ocr_multi_test";
    fs::remove_all(root, ec);
    auto fakeExe = [](const fs::path& p) {
      fs::create_directories(p.parent_path());
      std::ofstream out(p, std::ios::binary);
      out << "fake";
      out.close();
      std::error_code e2;
      fs::permissions(p, fs::perms::owner_exec | fs::perms::group_exec |
                             fs::perms::others_exec,
                      fs::perm_options::add, e2);
    };
    auto fakeFile = [](const fs::path& p, const std::string& body) {
      fs::create_directories(p.parent_path());
      std::ofstream out(p, std::ios::binary);
      out << body;
    };
    // Paddle 随包齐全（Mac 布局）-> usable；缺模型 -> 点名降级
    fs::path macContents = root / "App.app" / "Contents";
    fakeExe(macContents / "Resources" / "ocr" / "bin" / "paddle_ocr");
    for (const std::string& f : requiredPaddleModelFiles())
      fakeFile(macContents / "Resources" / "ocr" / "paddle" / "models" / f,
               "model");
    auto paddleOk = resolvePaddleOcr((macContents / "MacOS").string(), "",
                                     OcrPlatform::MacOS);
    CHECK(paddleOk.usable && paddleOk.source == OcrEngineSource::Bundled);
    CHECK_CONTAINS(paddleOk.exePath, "Resources/ocr/bin/paddle_ocr");
    fs::remove(macContents / "Resources" / "ocr" / "paddle" / "models" /
               "ppocr_keys_v1.txt");
    auto paddleMiss = resolvePaddleOcr((macContents / "MacOS").string(), "",
                                       OcrPlatform::MacOS);
    CHECK(paddleMiss.found && !paddleMiss.usable);
    CHECK(paddleMiss.missingModels.size() == 1);
    CHECK_CONTAINS(paddleMiss.notice, "ppocr_keys_v1.txt");
    CHECK_CONTAINS(paddleMiss.notice, "改用本地快速识别");
    // 两处皆无 -> 明确降级；显式配错 -> 点名路径
    auto paddleNone = resolvePaddleOcr((root / "noapp").string(), "",
                                       OcrPlatform::Posix);
    CHECK(!paddleNone.found && !paddleNone.usable);
    CHECK_CONTAINS(paddleNone.notice, "PaddleOCR");
    auto paddleBad = resolvePaddleOcr("", "", OcrPlatform::Posix,
                                      "/nonexistent/paddle_ocr", "");
    CHECK(!paddleBad.usable);
    CHECK_CONTAINS(paddleBad.notice, "/nonexistent/paddle_ocr");
    // PATH 救援（自带模型不预检）
    fs::path sysDir = root / "sysbin";
    fakeExe(sysDir / "paddleocr");
    auto paddleSys = resolvePaddleOcr((root / "noapp").string(),
                                      sysDir.string(), OcrPlatform::Posix);
    CHECK(paddleSys.usable &&
          paddleSys.source == OcrEngineSource::SystemPath);

    // 云端：未配置端点/密钥/transport 分别明确不可用
    CloudOcrEngine cloudEmpty({}, nullptr);
    CHECK(!cloudEmpty.available());
    CHECK_CONTAINS(cloudEmpty.unavailableReason(), "未配置端点");
    CloudOcrConfig cloudCfg;
    cloudCfg.endpoint = "https://example.invalid/ocr";
    CloudOcrEngine cloudNoKey(cloudCfg, nullptr);
    CHECK_CONTAINS(cloudNoKey.unavailableReason(), "未填写密钥");
    cloudCfg.apiKey = "test-key";
    CloudOcrEngine cloudNoTransport(cloudCfg, nullptr);
    CHECK_CONTAINS(cloudNoTransport.unavailableReason(), "传输未接线");
    // 云端 transport 成功/失败透传
    const std::string imgPath = (root / "page.png").string();
    fakeFile(root / "page.png", "png-bytes");
    CloudOcrEngine cloudOk(cloudCfg,
                           [](const std::string&,
                              const CloudOcrConfig& c) {
                             OcrResult r;
                             r.ok = c.apiKey == "test-key";
                             r.text = "奇异恩典何等甘甜";
                             return r;
                           });
    CHECK(cloudOk.available());
    auto cloudRes = cloudOk.recognize(imgPath);
    CHECK(cloudRes.ok && cloudRes.engineUsed == "cloud");

    // 降级组合：首选不可用 -> 兜底跑，notice 点名降级
    struct StubEngine : OcrEngine {
      bool avail;
      std::string label;
      StubEngine(bool a, std::string l) : avail(a), label(std::move(l)) {}
      std::string name() const override { return label; }
      bool available() const override { return avail; }
      std::string unavailableReason() const override {
        return avail ? "" : label + " 不可用，已改用本地快速识别。";
      }
      OcrResult recognize(const std::string&) override {
        OcrResult r;
        r.ok = avail;
        r.text = "奇异恩典何等甘甜";
        r.engineUsed = label;
        if (!avail) r.error = unavailableReason();
        return r;
      }
    };
    FallbackOcrEngine fb(std::make_unique<StubEngine>(false, "paddle-cli"),
                         std::make_unique<StubEngine>(true,
                                                      "tesseract-cli"));
    CHECK(fb.available());
    auto fbRes = fb.recognize(imgPath);
    CHECK(fbRes.ok && fbRes.engineUsed == "tesseract-cli");
    CHECK_CONTAINS(fbRes.notice, "paddle-cli 不可用");
    // 首选可用不降级；两者皆不可用合并原因
    FallbackOcrEngine fb2(std::make_unique<StubEngine>(true, "cloud"),
                          std::make_unique<StubEngine>(true,
                                                       "tesseract-cli"));
    auto fb2Res = fb2.recognize(imgPath);
    CHECK(fb2Res.ok && fb2Res.engineUsed == "cloud" &&
          fb2Res.notice.empty());
    FallbackOcrEngine fb3(std::make_unique<StubEngine>(false, "cloud"),
                          std::make_unique<StubEngine>(false,
                                                       "tesseract-cli"));
    CHECK(!fb3.available());
    CHECK_CONTAINS(fb3.unavailableReason(), "cloud 不可用");
    CHECK_CONTAINS(fb3.unavailableReason(), "tesseract-cli 不可用");
    // makeOcrEngine：默认 tesseract；选 paddle 但无引擎时降级组合
    OcrEngineConfig defCfg;
    auto defEngine = makeOcrEngine((root / "noapp").string(), defCfg);
    CHECK(defEngine->name() == "tesseract-cli");
    OcrEngineConfig paddleCfg;
    paddleCfg.kind = OcrEngineKind::Paddle;
    auto paddleEngine =
        makeOcrEngine((root / "noapp").string(), paddleCfg);
    CHECK(paddleEngine->name() == "paddle-cli");
    fs::remove_all(root, ec);
  }
  // ---- 扫描 PDF 渲染工具解析 + 双栏基础还原 ----
  {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path root = fs::temp_directory_path(ec) / "lyric_pdf_render_test";
    fs::remove_all(root, ec);
    auto fakeExe = [](const fs::path& p) {
      fs::create_directories(p.parent_path());
      std::ofstream out(p, std::ios::binary);
      out << "fake";
      out.close();
      std::error_code e2;
      fs::permissions(p, fs::perms::owner_exec | fs::perms::group_exec |
                             fs::perms::others_exec,
                      fs::perm_options::add, e2);
    };
    // Win 随包优先于 PATH；Mac Resources 布局；皆无明确降级
    fakeExe(root / "winapp" / "ocr" / "pdftoppm.exe");
    fakeExe(root / "sysbin" / "pdftoppm.exe");
    auto winR = resolvePdfRenderer((root / "winapp").string(),
                                   (root / "sysbin").string(),
                                   OcrPlatform::Windows);
    CHECK(winR.usable && winR.source == OcrEngineSource::Bundled);
    CHECK_CONTAINS(winR.exePath, "ocr/pdftoppm.exe");
    fakeExe(root / "App.app" / "Contents" / "Resources" / "ocr" / "bin" /
            "pdftoppm");
    auto macR = resolvePdfRenderer(
        (root / "App.app" / "Contents" / "MacOS").string(), "",
        OcrPlatform::MacOS);
    CHECK(macR.usable && macR.source == OcrEngineSource::Bundled);
    CHECK_CONTAINS(macR.libraryDir, "ocr/lib");
    auto sysR = resolvePdfRenderer((root / "noapp").string(),
                                   (root / "sysbin").string(),
                                   OcrPlatform::Windows);
    CHECK(sysR.usable && sysR.source == OcrEngineSource::SystemPath);
    auto noneR = resolvePdfRenderer((root / "noapp").string(), "",
                                    OcrPlatform::Posix);
    CHECK(!noneR.usable);
    CHECK_CONTAINS(noneR.notice, "pdftoppm");
    CHECK_CONTAINS(noneR.notice, "导出为图片");
    auto args = pdfRendererArgs("a b.pdf", "/tmp/page", 200);
    CHECK(args.size() == 5 && args[0] == "-png" && args[2] == "200" &&
          args[3] == "a b.pdf");
    CHECK(pdfRendererArgs("x.pdf", "p", 10)[2] == "72");
    CHECK(pdfRendererArgs("x.pdf", "p", 9999)[2] == "400");
    fs::remove_all(root, ec);

    // 双栏：内容流交错（左1右1左2右2）应还原先左栏后右栏，
    // 横跨标题在前、页脚在后
    std::vector<PdfTextRun> runs = {
        {"右栏第一行", 330, 700, 140, 16, 0},
        {"左栏第一行", 60, 700, 140, 16, 0},
        {"右栏第二行", 330, 670, 140, 16, 0},
        {"左栏第二行", 60, 670, 140, 16, 0},
        {"双栏歌谱标题横跨整页宽度", 150, 750, 320, 22, 0},
        {"第 1 页", 280, 40, 60, 10, 0},
    };
    auto lines = orderPdfTextRuns(runs, 612);
    CHECK(lines.size() == 6);
    if (lines.size() == 6) {
      CHECK(lines[0] == "双栏歌谱标题横跨整页宽度");
      CHECK(lines[1] == "左栏第一行" && lines[2] == "左栏第二行");
      CHECK(lines[3] == "右栏第一行" && lines[4] == "右栏第二行");
      CHECK(lines[5] == "第 1 页");
    }
    // 单栏不误判双栏：居中标题 + 左对齐正文按 y 序
    std::vector<PdfTextRun> single = {
        {"正文第二行", 72, 670, 200, 16, 0},
        {"标题", 280, 750, 60, 22, 0},
        {"正文第一行", 72, 700, 200, 16, 0},
    };
    auto singleLines = orderPdfTextRuns(single, 612);
    CHECK(singleLines.size() == 3 && singleLines[0] == "标题" &&
          singleLines[1] == "正文第一行" &&
          singleLines[2] == "正文第二行");
    // 双栏 PDF 内容流端到端：交错 Tj + MediaBox -> 先左后右
    std::string content =
        "BT /F1 16 Tf 60 700 Td (Left one) Tj ET "
        "BT /F1 16 Tf 330 700 Td (Right one) Tj ET "
        "BT /F1 16 Tf 60 670 Td (Left two) Tj ET "
        "BT /F1 16 Tf 330 670 Td (Right two) Tj ET";
    auto pdf = makePdf(
        {{"/Type /Page /MediaBox [0 0 612 792] /Contents 2 0 R", ""},
         {"", content}});
    auto raw = extractPdfText(pdf);
    CHECK(raw.ok);
    CHECK(raw.text.find("Left one") < raw.text.find("Left two"));
    CHECK(raw.text.find("Left two") < raw.text.find("Right one"));
    CHECK(raw.text.find("Right one") < raw.text.find("Right two"));
  }

  std::printf("%d checks, %d failures\n", checks, failures);
  if (failures == 0) std::printf("ALL IMPORT TESTS PASSED\n");
  return failures ? 1 : 0;
}
