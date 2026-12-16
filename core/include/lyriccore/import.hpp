#pragma once
// import.hpp — 导入模块 core 层（文本/字幕/图片 OCR/歌谱 PDF）。
//
// 可行性结论（2026-12-16 本机实测，证据见下；core 保持纯 C++17 零 Qt 依赖，
// 见 PREPARATION.md §5，故 OCR/PDF 都不链接 Qt/系统库）：
//
// OCR：本机未装 tesseract（which 无结果），apt 候选 tesseract-ocr
//   5.3.4-1build5 + tesseract-ocr-chi-sim/eng 1:4.1.0-2。已用 apt-get download
//   把 .deb 解压到 /tmp 本地目录（不污染系统）实跑验证：tesseract 5.3.4 +
//   leptonica 1.82，自制文字图（Noto CJK「奇异恩典何等甘甜」+ 英文）
//   -l chi_sim+eng 识别出中文行（个别字误读，如 甜→耐）与英文行，退出码 0。
//   结论：可行。core 提供 OcrEngine 接口 + TesseractCliOcrEngine（调外部
//   tesseract 命令行，Win/Mac 打包时随包分发或用系统已装的）；找不到可执行
//   文件时 available()=false、recognize/导入明确报错并给降级提示，绝不假装
//   可用。app 层后续可另接云端 OCR 实现同一接口（网络直连优先规则在 app 层）。
//
// PDF：工程 .qt/6.8.3/gcc_64 里没有 QtPdf（lib/cmake 无 Qt6Pdf、lib 无
//   libQt6Pdf）；Poppler 运行时库在（libpoppler.so.134）但无开发头文件
//   （/usr/include/poppler 不存在，libpoppler-cpp-dev 未装）；pdftotext
//   24.02.0 命令行可用。结论：core 不依赖三者，内置最小文本提取器
//   BuiltinPdfTextExtractor（自带 DEFLATE 解压、内容流 Tj/TJ、ToUnicode
//   CMap 映射），能提取常见文本型歌谱 PDF；加密/扫描图片型/无文本时明确
//   降级报错（提示转 OCR），不返回乱码假装成功。app 层后续可实现
//   PdfTextExtractor 接口接 QtPdf/Poppler 提升版式还原。
//
// 歌谱只取歌词：PDF/图片提取文本默认过 organizeSheetLyrics 谱面过滤管线
// （删简谱/和弦/谱头，见 clean.hpp / ELECTRON_RULES.md §1.9）；纯文本/字幕
// 默认过 organizeLyrics（§1.12 字幕解析在内）。ImportOptions.sheetFilter
// 可显式切换。
//
// 编码：UTF-8（含 BOM）、UTF-16 LE/BE（BOM）直接解码；非法 UTF-8 时尝试
// GBK/GB18030 转码（POSIX iconv / Windows CP936，系统自带转换器，core 不
// 内置码表）；转码也失败则明确报错，不把乱码当歌词返回。
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "lyriccore/clean.hpp"

namespace lyriccore {

enum class ImportSource {
  Unknown,
  PlainText,  // .txt 及无扩展名纯文本
  Markdown,   // .md/.markdown（剥 Markdown 标记后按纯文本整理）
  Srt,
  Vtt,
  Lrc,
  Ass,        // .ass/.ssa
  ImageOcr,   // 图片经 OCR
  Pdf,        // PDF 文本提取
};
const char* importSourceName(ImportSource s);

struct ImportOptions {
  CleanOptions clean{};     // 清理开关（默认同 Electron 初始值）
  bool sheetFilter = false; // true=谱面过滤 organizeSheetLyrics；PDF/图片导入
                            // 时调用方未显式设置也默认走谱面过滤（见下）
  bool sheetFilterSet = false;  // sheetFilter 是否被调用方显式指定
};

struct FileImportResult {
  bool ok = false;
  ImportSource source = ImportSource::Unknown;
  std::string text;      // 整理后的歌词文本（UTF-8）；ok=false 时为空
  std::string title;     // 认出的歌名（LRC [ti:]/谱头），可空
  std::string encoding;  // 文本来源编码：UTF-8/UTF-16LE/UTF-16BE/GBK，可空
  std::string notice;    // 非致命提示（如部分文字无映射、OCR 需人工校对）
  std::string error;     // ok=false 时的明确原因（含降级提示）
};

// ---- 编码解码 ----
struct DecodeResult {
  bool ok = false;
  std::string utf8;
  std::string encoding;
  std::string error;
};
DecodeResult decodeTextBytes(const std::vector<uint8_t>& bytes);
bool isValidUtf8(const std::string& s);

// ---- 文本/字幕导入 ----
// 按扩展名 + 内容识别：内容命中字幕特征（looksLikeSubtitles）时以内容为准
// （.txt 里装 SRT 也认 SRT）；否则按扩展名；都认不出按纯文本。
ImportSource detectImportSource(const std::string& filename,
                                const std::string& textUtf8);
std::string stripMarkdown(const std::string& text);
FileImportResult importTextBytes(const std::vector<uint8_t>& bytes,
                             const std::string& filename,
                             const ImportOptions& opt = {});
FileImportResult importTextFile(const std::string& path,
                            const ImportOptions& opt = {});

// ---- OCR ----
struct OcrResult {
  bool ok = false;
  std::string text;    // 原始识别文本（未清理）；ok=false 时为空
  std::string error;
  std::string notice;  // 非致命提示（如首选引擎不可用、已降级到快速识别）
  std::string engineUsed;  // 实际完成识别的引擎名（tesseract-cli/paddle-cli/cloud）
};
class OcrEngine {
 public:
  virtual ~OcrEngine() = default;
  virtual std::string name() const = 0;
  virtual bool available() const = 0;
  // available()=false 时的明确原因 + 降级提示文案。
  virtual std::string unavailableReason() const = 0;
  virtual OcrResult recognize(const std::string& imagePath) = 0;
};
// 恒不可用引擎：无 OCR 后端时的占位，导入走明确降级路径。
class UnavailableOcrEngine : public OcrEngine {
 public:
  explicit UnavailableOcrEngine(std::string reason = "");
  std::string name() const override { return "unavailable"; }
  bool available() const override { return false; }
  std::string unavailableReason() const override;
  OcrResult recognize(const std::string& imagePath) override;

 private:
  std::string reason_;
};
// ---- tesseract 随包分发与运行时路径解析（方案见 OCR_PACKAGING.md）----
// 目录结构（appDir = 含 ocr/ 的安装根目录；app 层传入，core 不猜自身位置）：
//   Windows: <appDir>/ocr/tesseract.exe + 同目录 *.dll + ocr/tessdata/*.traineddata
//   macOS:   <appDir>/ocr/bin/tesseract + ocr/lib/*.dylib + ocr/tessdata/*.traineddata
//            appDir 可为 .app/Contents/Resources，也可为 .app/Contents/MacOS
//            （此时自动试 ../Resources/ocr/...）。
//   Linux/开发: 同 macOS 布局（ocr/bin + ocr/lib + ocr/tessdata）。
// 解析顺序：随包 ocr/ → 系统 PATH → 降级（usable=false + Electron 口径文案）。
// 随包 exe 在但语言包缺失时不直接判死：继续试系统 PATH；系统也没有才降级，
// 且降级文案点名缺失的 *.traineddata。系统 PATH 命中的引擎不传
// --tessdata-dir（用其自身默认/TESSDATA_PREFIX），语言包无法预检，
// missingLanguages 为空表示「未预检」而非「已确认齐全」，运行时失败文案兜底。
enum class OcrPlatform { Windows, MacOS, Posix };
enum class OcrEngineSource { None, Bundled, SystemPath };
struct OcrResolution {
  bool found = false;   // 找到可执行文件（随包或 PATH）
  bool usable = false;  // found 且（随包时）所需语言包齐全
  OcrEngineSource source = OcrEngineSource::None;
  std::string exePath;
  std::string tessdataDir;  // 随包时为 ocr/tessdata；系统 PATH 时为空
  std::string libraryDir;   // 随包 dll/dylib 目录（Win=ocr/，Mac=ocr/lib）
  std::vector<std::string> missingLanguages;  // 缺失语言码，如 "chi_sim"
  std::string notice;  // usable=false 时的降级文案（Electron 原文打头）
};
OcrPlatform currentOcrPlatform();
// 随包必备语言包（Qt 版最小集；Electron 版另带多语言，见 OCR_PACKAGING.md）。
std::vector<std::string> requiredOcrLanguages();  // {"chi_sim", "eng"}
// tessdataDir 下缺失/为空文件的语言码；languages 形如 "chi_sim+eng"。
// tessdataDir 为空表示未预检，返回空。
std::vector<std::string> missingOcrLanguages(const std::string& tessdataDir,
                                             const std::string& languages);
// 纯解析（平台与 PATH 显式传入，可单测假引擎目录，不真跑 OCR）。
OcrResolution resolveTesseract(const std::string& appDir,
                               const std::string& pathEnv,
                               OcrPlatform platform,
                               const std::string& languages = "chi_sim+eng");
// 当前平台 + 进程 PATH 的便捷版（app 层启动时调一次）。
OcrResolution resolveTesseract(const std::string& appDir,
                               const std::string& languages = "chi_sim+eng");
// 降级文案（与 Electron 版原文对齐，app/index.html 实读）：
//   识别组件加载失败，请重试，或在第 2 步粘贴歌词。
//   没识别出文字。换更清晰的谱面，或在第 2 步粘贴歌词。
const char* ocrComponentLoadFailedNotice();
const char* ocrNoTextNotice();
// 语言包缺失文案：Electron 原文打头 + 括号内点名缺失的 *.traineddata。
std::string ocrLanguagePackMissingNotice(
    const std::vector<std::string>& missingLanguages);

// 外部 tesseract 命令行引擎。exePath 为空时在 PATH 里找 tesseract
// （Windows 找 tesseract.exe）；languages 形如 "chi_sim+eng"；
// tessdataDir 非空时传 --tessdata-dir（随包分发语言数据时用），且语言包
// 缺失时 available()=false 并给语言包缺失文案（不假装可用）。
// 推荐 app 层用 resolveTesseract(appDir) + 下面的 resolution 构造。
class TesseractCliOcrEngine : public OcrEngine {
 public:
  explicit TesseractCliOcrEngine(std::string exePath = "",
                                 std::string languages = "chi_sim+eng",
                                 std::string tessdataDir = "");
  TesseractCliOcrEngine(OcrResolution resolution, std::string languages);
  std::string name() const override { return "tesseract-cli"; }
  bool available() const override;
  std::string unavailableReason() const override;
  OcrResult recognize(const std::string& imagePath) override;
  std::string resolvedExePath() const;  // 找不到返回空串
  const OcrResolution& resolution() const { return resolution_; }

 private:
  std::string exePath_;
  std::string languages_;
  std::string tessdataDir_;
  OcrResolution resolution_{};
  bool hasResolution_ = false;
};
// app 层一行接法：makeTesseractEngine(程序所在目录) 后传给 importFile。
TesseractCliOcrEngine makeTesseractEngine(
    const std::string& appDir, const std::string& languages = "chi_sim+eng");
const char* ocrUnavailableNotice();
// 图片导入：engine 为空或不可用 -> ok=false + 降级提示；成功后识别文本
// 过谱面过滤（歌谱图片只取歌词），notice 提醒人工校对。
FileImportResult importImageFile(const std::string& path, OcrEngine* engine,
                             const ImportOptions& opt = {});


// ---- OCR 多引擎接入点（快速=tesseract 默认 / 增强=Paddle / 云端）----
// 口径对齐 Electron：默认本地快速识别；Paddle/云端只在用户手动选时用；
// 首选引擎找不到/未配置/执行失败时明确降级到 tesseract 并在
// OcrResult.notice 说明，绝不假装首选引擎已跑。core 不含 Paddle 模型与
// 云端生产端点：Paddle 走外部命令行契约，云端走 app 注入 transport
// （网络直连优先、备用线路、密钥存储都在 app 层，core 不写死端点）。
enum class OcrEngineKind { Tesseract, Paddle, Cloud };
const char* ocrEngineKindName(OcrEngineKind k);  // "tesseract"/"paddle"/"cloud"
// 解析设置字符串；认不出返回 Tesseract（默认快速识别，不因坏设置卡死）。
OcrEngineKind parseOcrEngineKind(const std::string& s);

struct CloudOcrConfig {
  std::string endpoint;  // 用户配置的云端识别端点；空=未配置
  std::string apiKey;    // app 层独立键保存后传入；core 不落盘、不记日志
  std::string model;     // 可空，透传给 transport
  std::string languages = "chi_sim+eng";
};
// 云端 transport：app 层实现（读图片、发请求、解析响应）。返回
// ok=false+error 表示失败，上层据此降级到本地快速识别。
using CloudOcrTransport =
    std::function<OcrResult(const std::string& imagePath,
                            const CloudOcrConfig& config)>;
class CloudOcrEngine : public OcrEngine {
 public:
  CloudOcrEngine(CloudOcrConfig config, CloudOcrTransport transport);
  std::string name() const override { return "cloud"; }
  bool available() const override;
  std::string unavailableReason() const override;
  OcrResult recognize(const std::string& imagePath) override;

 private:
  CloudOcrConfig config_;
  CloudOcrTransport transport_;
};

// Paddle 外部命令行契约（随包或用户自备，模型不入仓）：
//   <exe> --image <图片> --model-dir <模型目录> --lang <语言>
//   成功：退出码 0，stdout 为纯文本识别结果（UTF-8）；失败：非 0。
// 随包布局：Win ocr/paddle/paddle_ocr.exe + ocr/paddle/models/；
// Mac/Linux ocr/bin/paddle_ocr + ocr/paddle/models/（Mac 在
// Contents/Resources/ocr 下）。模型目录须含 Electron 同款三件：
// ch_PP-OCRv4_det_infer.onnx、ch_PP-OCRv4_rec_infer.onnx、
// ppocr_keys_v1.txt。显式配置 exe/modelDir 优先于随包与 PATH
// （PATH 候选名 paddle_ocr、paddleocr；PATH 引擎自带模型时
// modelDir 可空、不预检）。
struct PaddleResolution {
  bool found = false;
  bool usable = false;
  OcrEngineSource source = OcrEngineSource::None;
  std::string exePath;
  std::string modelDir;
  std::vector<std::string> missingModels;  // 缺失模型文件名
  std::string notice;  // usable=false 时的明确降级文案
};
std::vector<std::string> requiredPaddleModelFiles();
PaddleResolution resolvePaddleOcr(const std::string& appDir,
                                  const std::string& pathEnv,
                                  OcrPlatform platform,
                                  const std::string& explicitExe = "",
                                  const std::string& explicitModelDir = "");
class PaddleCliOcrEngine : public OcrEngine {
 public:
  PaddleCliOcrEngine(PaddleResolution resolution,
                     std::string languages = "chi_sim+eng");
  std::string name() const override { return "paddle-cli"; }
  bool available() const override;
  std::string unavailableReason() const override;
  OcrResult recognize(const std::string& imagePath) override;
  const PaddleResolution& resolution() const { return resolution_; }

 private:
  PaddleResolution resolution_;
  std::string languages_;
};

// 首选+兜底组合：首选可用先跑首选，失败/不可用改跑兜底，notice 点名
// 降级原因；两者都失败时 error 合并两边原因。兜底为空时等价首选。
class FallbackOcrEngine : public OcrEngine {
 public:
  FallbackOcrEngine(std::unique_ptr<OcrEngine> primary,
                    std::unique_ptr<OcrEngine> fallback);
  std::string name() const override;
  bool available() const override;
  std::string unavailableReason() const override;
  OcrResult recognize(const std::string& imagePath) override;

 private:
  std::unique_ptr<OcrEngine> primary_;
  std::unique_ptr<OcrEngine> fallback_;
};

struct OcrEngineConfig {
  OcrEngineKind kind = OcrEngineKind::Tesseract;  // 默认快速识别
  std::string languages = "chi_sim+eng";
  std::string paddleExe;       // 可空：随包/PATH 解析
  std::string paddleModelDir;  // 可空：随包模型目录
  CloudOcrConfig cloud;
  CloudOcrTransport cloudTransport;  // app 注入；空则云端不可用并降级
};
// 按配置造引擎：Tesseract 直接造；Paddle/Cloud 造首选+ tesseract 兜底。
std::unique_ptr<OcrEngine> makeOcrEngine(const std::string& appDir,
                                         const OcrEngineConfig& config);

// ---- PDF ----
struct PdfTextResult {
  bool ok = false;
  std::string text;    // 提取的原始文本（未过滤）；ok=false 时为空
  std::string notice;  // 非致命提示（如部分字形无 ToUnicode 映射）
  std::string error;
};
class PdfTextExtractor {
 public:
  virtual ~PdfTextExtractor() = default;
  virtual std::string name() const = 0;
  virtual bool available() const = 0;
  virtual std::string unavailableReason() const = 0;
  virtual PdfTextResult extract(const std::vector<uint8_t>& pdfBytes) = 0;
};
// 内置最小提取器：文本型 PDF（FlateDecode 内容流、Tj/TJ、ToUnicode）。
// 加密、扫描图片型、无文本层 -> ok=false 明确降级，不返回乱码。
class BuiltinPdfTextExtractor : public PdfTextExtractor {
 public:
  std::string name() const override { return "builtin-minimal"; }
  bool available() const override { return true; }
  std::string unavailableReason() const override { return ""; }
  PdfTextResult extract(const std::vector<uint8_t>& pdfBytes) override;
};
const char* pdfUnavailableNotice();
PdfTextResult extractPdfText(const std::vector<uint8_t>& pdfBytes);
// PDF 导入：提取文本过谱面过滤只取歌词（sheetFilter 未显式指定时默认开）。
FileImportResult importPdfBytes(const std::vector<uint8_t>& bytes,
                            const ImportOptions& opt = {});
FileImportResult importPdfFile(const std::string& path,
                           const ImportOptions& opt = {});


// ---- 扫描 PDF 渲染工具（pdftoppm 随包优先、系统 PATH 兜底）----
// 本机 Qt 6.8.3 与 CI install-qt（modules 仅 qtmultimedia）均无 QtPdf，
// 故不链接 QtPdf；务实方案是随包 Poppler pdftoppm 类工具：
//   Win: ocr/pdftoppm.exe + 同目录 *.dll
//   Mac: Contents/Resources/ocr/bin/pdftoppm + ocr/lib/*.dylib
//   Linux/开发: ocr/bin/pdftoppm
// 打包落点复用 ocr/ 整目录 install（app/CMakeLists.txt），暂存脚本
// tools/ci/stage_pdf_renderer.py；工具未随包时用系统 PATH 的 pdftoppm，
// 两者皆无明确降级报错（提示装 Poppler 或把页面导出为图片），不假装
// 已渲染。加密 PDF 不走渲染 OCR（pdfShouldFallbackToOcr 已挡）。
struct PdfRendererResolution {
  bool found = false;
  bool usable = false;
  OcrEngineSource source = OcrEngineSource::None;
  std::string exePath;
  std::string libraryDir;
  std::string notice;  // usable=false 时的明确降级文案
};
PdfRendererResolution resolvePdfRenderer(const std::string& appDir,
                                         const std::string& pathEnv,
                                         OcrPlatform platform);
PdfRendererResolution resolvePdfRenderer(const std::string& appDir);
// pdftoppm 参数（不含 exe 本身）：-png -r <dpi> <pdf> <输出前缀>；
// dpi 夹到 [72,400]，默认 200（歌谱小字与速度折中，Electron 约 3000px 宽）。
std::vector<std::string> pdfRendererArgs(const std::string& pdfPath,
                                         const std::string& outPrefix,
                                         int dpi = 200);

// ---- PDF 双栏基础还原（文本型 PDF 按 x 坐标分栏排序）----
// 坐标为 PDF 用户空间（原点左下，y 越大越靠上）。单栏：按 y 从上到下、
// 同行按 x 从左到右。双栏：找纵向空白带（gutter）分左右栏，先读完
// 左栏再读右栏；横跨双栏的标题/页脚按 y 分别排在栏前/栏后。
// 基础还原的边界：只认一条 gutter、只分两栏，不做表格/多栏/旋转页
// 版面分析；判不出双栏时回落单栏顺序，绝不丢文本。
struct PdfTextRun {
  std::string text;
  double x = 0;
  double y = 0;       // 基线 y（PDF 坐标）
  double width = 0;   // 估算宽度；0 表示未知（按 x 点处理）
  double fontSize = 0;
  int page = 0;
};
// 返回排好序的行文本（每行一条，已按行合并同行片段）。
std::vector<std::string> orderPdfTextRuns(const std::vector<PdfTextRun>& runs,
                                          double pageWidth = 0);
std::string orderPdfTextRunsToText(const std::vector<PdfTextRun>& runs,
                                   double pageWidth = 0);

// ---- 统一入口：按扩展名/文件头分发（pdf/图片/文本字幕）----
// 图片需传 engine（可空 -> 降级报错）；其余不依赖 engine。
FileImportResult importFile(const std::string& path, const ImportOptions& opt = {},
                        OcrEngine* ocrEngine = nullptr);


// ---- OCR 语言包目录（0.3.0 补包）----
// 随包必备 chi_sim+eng；其余 27 包为可选下载包（钉版 tessdata_fast
// commit 与 CI fetch_ocr_data.py 同一 commit，下载后放 ocr/tessdata/
// 或数据目录 ocr-tessdata/）。清单与 Electron 版 app/tessdata/ 实列
// 29 包逐一对齐（2026-12-17 核），不随包分发以免包体膨胀约 79MB。
struct OcrLanguagePack {
  std::string code;      // tesseract 语言码，如 chi_tra
  std::string nameZh;
  bool bundled = false;  // 随包（chi_sim/eng）
};
std::vector<OcrLanguagePack> ocrLanguagePacks();
// 可选包下载地址（钉版 commit raw 文件）；未知码返回空。
std::string ocrPackDownloadUrl(const std::string& code);
// 扫描型 PDF 判定：文本提取失败/无文本层时应自动转 OCR（app 层串联
// 渲染页图后 recognize）；加密 PDF 不转（明确报错）。
bool pdfShouldFallbackToOcr(const PdfTextResult& r);

// 裸 DEFLATE 解压（zip deflate 条目复用 PDF 的 inflate 实现，0.4.0）
bool inflateRaw(const uint8_t* data, size_t size, std::string* out);
}  // namespace lyriccore
