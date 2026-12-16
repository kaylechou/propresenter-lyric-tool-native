# OCR 打包方案（tesseract 随包分发）

状态：路径解析与降级已落地为代码 + 单测，app 层已切换随包优先
（`app/mainwindow_import.cpp` 以 `applicationDirPath` 调
`makeTesseractEngine`）；**CI 随包生成已双绿（2026-12-16，[ocr-ci]，run 49770991743：
Win/Mac artifact 内置 tesseract 5.5.3+chi_sim/eng，包内副本真 OCR
读出 HELLO、Mac ocr/bin/tesseract 双架构 x86_64+arm64；Win zip
45,784,125 B、NSIS 35,301,230 B、ocr 未压缩 55,317,868 B；Mac
zip 38,302,608 B、ocr 未压缩 19,375,114 B），待 Win/Mac 真机实测**
（见未验证项）。
`ocr/` 由 CI 按钉版生成、已 gitignore，**二进制与语言包不入仓**。

代码：`core/include/lyriccore/import.hpp` 的 `resolveTesseract` /
`OcrResolution` / `makeTesseractEngine`，实现 `core/src/import.cpp`
OCR 段；单测 `tests/test_import.cpp`「OCR 随包解析顺序」段（临时目录
构造假引擎文件，不真跑 OCR）。CI 生成脚本在 `tools/ci/`
（`build_ocr_windows.ps1` / `build_ocr_macos.sh` /
`fetch_ocr_data.py` / `make_ocr_smoke_image.py`），钉版集中在
`.github/workflows/build.yml` 的 `env.OCR_*`。

## 目录结构

Windows（安装根目录 = exe 所在目录）：

```
<appDir>/
  Pro Pages tool.exe
  ocr/
    tesseract.exe
    *.dll              （leptonica 及图片格式等依赖，与 exe 同目录，
                        Windows 加载器按 exe 目录找 DLL，无需改 PATH）
    tessdata/
      chi_sim.traineddata
      eng.traineddata
    LICENSE-tesseract.txt / LICENSE-leptonica.txt / LICENSE-tessdata.txt
    LICENSE-lib*.txt   （图片编解码库许可证，best-effort 抓取）
```

macOS（.app 包内，打包目的地 `Contents/Resources/ocr`）：

```
Pro Pages tool.app/Contents/
  MacOS/ProPagesTool
  Resources/ocr/
    bin/tesseract      （universal arm64+x86_64，静态链接，须可执行位；
                        ad-hoc 签名，见 CI 生成节与差异节）
    tessdata/
      chi_sim.traineddata
      eng.traineddata
    LICENSE-*.txt      （同 Windows）
```

Mac 静态链接 leptonica + 图片编解码库，故**没有 `ocr/lib/*.dylib`、
不需要 rpath 修正**（解析器 `libraryDir` 指向 `ocr/lib` 只是记录，
不做存在性判定）。若将来改动态链接，dylib 放 `ocr/lib/`、rpath
须为 `@executable_path/../lib`，且打包签名步已覆盖 `lib/*.dylib`。

Linux/开发机同 macOS 布局（`ocr/bin` + `ocr/lib` + `ocr/tessdata`），
方便本机联调。`appDir` 语义 = 含 `ocr/` 的目录：Win 传 exe 目录，
Mac 传 `Contents/Resources`；传 `Contents/MacOS` 也认（代码词法去
末段再拼 `Resources/ocr`，不依赖 `../` 遍历）。

## CI 生成（钉版，[ocr-ci] 2026-12-16 接线并双绿，run 49770991743）

钉版集中在 workflow `env.OCR_*`，改版同步改本文；`ocr/` 缓存 key
含 workflow 与脚本哈希，改钉版自动失效旧缓存。生成在 CMake
configure **之前**（configure 时决定 `install(DIRECTORY ocr/)`
规则，之后生成进不了包）。两 job 生成后都跑冒烟：
`--version`、`--list-langs --tessdata-dir`（断言 chi_sim+eng）、
对生成的 PGM 图（`tools/ci/make_ocr_smoke_image.py`，无 PIL 依赖）
真 OCR 断言读出 HELLO；打包后再从解压出的包内副本复跑一遍，
并打印产物与 `ocr/` 体积。

| 件 | 钉版 | 来源 |
|---|---|---|
| tesseract | 5.5.3 | Win 官方 release 资产 / Mac 源码 tag |
| Win 安装包 | `tesseract-ocr-w64-setup-5.5.3.20260724.exe`，26,573,224 B（大小断言） | github.com/tesseract-ocr/tesseract releases |
| leptonica（Mac 静态） | 1.87.0 | DanBloomberg/leptonica tag |
| libpng / libjpeg-turbo / libtiff / libwebp（Mac 静态） | 1.6.44 / 3.0.4 / 4.7.0 / 1.4.0 | 各上游官方发布 |
| tessdata_fast chi_sim+eng | commit `87416418657359cb625c412a48b6e1d6d41c29bd` | tesseract-ocr/tessdata_fast |

- **Windows**（`tools/ci/build_ocr_windows.ps1`）：下载官方安装包
  （断言字节数、打印 sha256），7z 解压（镜像自带，缺失 choco 补；
  解不出 `tesseract.exe` 时 NSIS 静默安装到暂存目录兜底），只拷
  `tesseract.exe` + 同目录全部 `*.dll` 进 `ocr/`，训练工具等不入包。
  安装包自带 tessdata 不用，语言包统一走下条钉版抓取。
- **macOS**（`tools/ci/build_ocr_macos.sh`）：Homebrew bottle 是
  arm64-only，喂不了 universal 包的 Intel 切片，故源码构建。
  逐架构（arm64 原生、x86_64 交叉）静态编译
  libpng/libjpeg-turbo/libtiff/libwebp（SIMD 关，编解码正确性优先）
  → leptonica（png/jpeg/tiff/webp 开，gif/jp2k 关）→ tesseract
  （训练工具/OpenMP/curl 关），`lipo` 合 universal，strip 后
  ad-hoc 签名；断言双架构、动态依赖只有 macOS 系统库（`otool -L`，
  Homebrew 路径靠 `CMAKE_IGNORE_PREFIX_PATH` + pkg-config 路径
  隔离挡在门外，zlib 用 SDK 的 universal 版）。最低系统 12.0
  （与 Qt 6.8 一致）。x86_64 切片在构建步以 Rosetta best-effort
  实跑 `--version`（无 Rosetta 只警告），架构存在性靠 `lipo` 断言。
  Mac 随包 tesseract 本身不支持 gif（leptonica 未编 giflib），
  app 层已先用 QImage 把 gif 转码 png 再识别（全平台统一）。
- **语言包与许可证**（`tools/ci/fetch_ocr_data.py`，双平台共用）：
  chi_sim/eng 按上表 commit 从 tessdata_fast 抓取，逐文件打印
  大小与 **sha256 到 CI 日志**（首跑后把哈希回填本文语言包节）；
  `LICENSE-tesseract.txt`（Apache-2.0，tesseract 5.5.3 tag）、
  `LICENSE-leptonica.txt`（BSD-2-Clause 式，leptonica 1.87.0 tag
  的 `leptonica-license.txt`）、`LICENSE-tessdata.txt`
  （Apache-2.0，tessdata_fast 钉版 commit）为必备，抓不到或内容
  不符即失败；图片编解码库许可证 best-effort 抓取，失败只警告。
  注：Win 包内 leptonica/编解码库的实际版本以 `--version` 输出
  为准（官方安装包自带），许可证文本按 Mac 钉版抓取。
- **打包落点与签名顺序**（`app/CMakeLists.txt`）：Mac
  `ocr/` → `Contents/Resources/ocr`（旧 `Contents/MacOS/ocr`
  已改，CI 校验断言旧布局不残留），`USE_SOURCE_PERMISSIONS`
  保 `bin/tesseract` 执行位；install 顺序为 ocr 目录 →
  对 `bin/tesseract`（及将来 `lib/*.dylib`）ad-hoc 签名 →
  `macdeployqt -codesign=-` 签整个 bundle 封存。macdeployqt
  不签 Resources 里的嵌套可执行文件，且 bundle 签名后再改
  ocr 文件会破封，故此顺序不可换。Win `ocr/` 在包根（exe 同级）。
- **包校验**（workflow Verify 步）：zip 内逐个断言
  exe/双语言包/三份必备许可证存在且非空；Mac 另断言
  `bin/tesseract` zip 内执行位、双架构（打包后冒烟步 `lipo`）、
  签名可验（`codesign --verify` 本体与 bundle）；打印
  zip/NSIS/ocr 未压缩体积供体积记录。

## 运行时路径解析顺序

`resolveTesseract(appDir, pathEnv, platform, languages)` 纯函数
（平台与 PATH 显式传入，可单测）；无参版取当前平台 + 进程 PATH。

1. **随包** `ocr/`：exe 存在且可执行、且所需语言包齐全（文件存在
   且非空）→ `source=Bundled, usable=true`，引擎带
   `--tessdata-dir <ocr/tessdata>` 调用，永不依赖系统安装。
2. 随包 exe 在但**语言包缺失/为空文件** → 不直接判死，记下缺失
   清单，继续试系统 PATH 救援。
3. **系统 PATH**：Win 找 `tesseract.exe`（其次 `tesseract`，`;`
   分隔），Mac/Linux 找 `tesseract`（`:` 分隔）→
   `source=SystemPath, usable=true`，不传 `--tessdata-dir`（用系统
   引擎自带语言包/`TESSDATA_PREFIX`，无法预检，
   `missingLanguages` 为空表示未预检而非已确认齐全；运行时缺包
   由执行失败文案兜底）。
4. **降级**：`usable=false` + 降级文案（下节）。随包缺包时点名
   缺失的 `*.traineddata`；两者皆无时给通用不可用文案。
   `available()=false`，导入图片明确报错，绝不假装可用。

显式构造 `TesseractCliOcrEngine(exePath, languages, tessdataDir)`
同样预检：给了 `tessdataDir` 且缺包 → `available()=false`。

调用参数沿用既有：`tesseract <图片> stdout -l chi_sim+eng --psm 6
[--tessdata-dir ...]`（PSM 6 与 Electron 版整块识别一致）。

## 语言包清单

Qt 版最小集（`requiredOcrLanguages()`）：

| 文件 | 用途 | 参考体积* |
|---|---|---|
| `chi_sim.traineddata` | 简体中文（歌谱主体） | 约 2.4 MB |
| `eng.traineddata` | 英文/拼音/和弦残字 | 约 4.0 MB |

\* 体积为 Electron 版 `app/tessdata/` 实测（tessdata_fast 口径）。
随包语言包钉 tessdata_fast commit
`87416418657359cb625c412a48b6e1d6d41c29bd`（CI 生成节），
sha256 由 CI 首跑日志记录后回填此处：
chi_sim `待首跑回填`，eng `待首跑回填`。
可选下载清单已扩到与 Electron 版 `app/tessdata/` 实列对齐的
**29 包**（随包 chi_sim/eng + 可选 27：chi_tra、jpn、kor、ara、
ces、dan、deu、ell、fin、fra、heb、hin、hun、ind、ita、msa、
nld、nor、pol、por、rus、spa、swe、tha、tur、ukr、vie），
core `ocrLanguagePacks()` 为单一来源，帮助→OCR 语言包按钉版
commit 下载到 `ocr/tessdata/` 或数据目录 `ocr-tessdata/`；不随包
分发全部 29 包（约 79 MB）。下载后在帮助→OCR 引擎设置改识别
语言（如 `chi_tra+eng`）。注意繁体歌谱用 chi_sim 识别错字率
更高，校对提示已覆盖。

## 多引擎接入点（快速默认 / Paddle / 云端）

core `OcrEngine` 接口三实现 + 降级组合（`makeOcrEngine`）：
默认快速识别 tesseract；帮助→OCR 引擎设置可选增强
PaddleOCR 或云端，首选找不到/未配置/执行失败时自动降级快速
识别，降级原因写进导入 notice，不假装首选已跑。

- **Paddle**：外部命令行契约
  `paddle_ocr --image <图> --model-dir <目录> --lang <语言>`，
  stdout 纯文本。随包布局 Win `ocr/paddle/paddle_ocr.exe` +
  `ocr/paddle/models/`，Mac `ocr/bin/paddle_ocr` +
  `ocr/paddle/models/`（模型三件
  `ch_PP-OCRv4_det_infer.onnx`/`ch_PP-OCRv4_rec_infer.onnx`/
  `ppocr_keys_v1.txt`）；显式配置程序/模型目录优先，其次随包，
  再系统 PATH（`paddle_ocr`/`paddleocr`）。模型不入仓、未随包
  分发，用户自备或后续打包批次放入 `ocr/` 即自动可用。
- **云端**：只在用户手动选时上传图片。设置端点+模型+密钥
  （密钥独立键 `tqQtCloudOcrApiKey`，不回显、不进日志）；
  契约 POST JSON `{model,languages,image_base64,mime_type}` +
  Bearer 密钥，响应取 `text` 或
  `choices[0].message.content`。直连优先，网络错误/超时/5xx
  且配了备用端点才走备用，401/403 不回退。无生产端点写死。

## 扫描 PDF 渲染与双栏还原

本机 Qt 6.8.3 与 CI install-qt（modules 仅 qtmultimedia）均无
QtPdf，故不链接 QtPdf。扫描型 PDF 用 pdftoppm 类工具渲染页图
逐页 OCR：随包布局 Win `ocr/pdftoppm.exe`+DLL、Mac
`ocr/bin/pdftoppm`+`ocr/lib/*.dylib`（打包复用 `ocr/` 整目录
install，Mac 签名步已覆盖 `bin/pdftoppm`），运行时
`resolvePdfRenderer` 随包优先、系统 PATH 兜底，皆无明确报错
（装 Poppler 或导出页面图片）；加密 PDF 不转。预构建 Poppler
用 `tools/ci/stage_pdf_renderer.py --src <目录> --dest ocr`
暂存（许可证必备、只收 exe/DLL/dylib/许可证，打印 sha256）；
CI 钉版占位 `PDF_RENDERER_VERSION/SOURCE` 未定案前不随包，
包校验对缺失警告、入包则断言许可证与执行位。

文本型 PDF 双栏基础还原：内容流追踪 Td/TD/Tm/T* 位置，
`orderPdfTextRuns` 找纵向空白带分左右栏，先左后右，横跨
标题在前、页脚在后；单栏按 y 序。边界：只分两栏，不做
表格/多栏/旋转页与 cm 变换矩阵版面分析。

## 降级文案（与 Electron 版对齐）

实读 Electron 源码 `files/desktop-lyric-tool/app/index.html` 原文，
Qt 版逐字对齐打头，括号内附诊断细节：

| 情形 | 文案 |
|---|---|
| 引擎未找到 / 组件起不来 / 执行失败 | `识别组件加载失败，请重试，或在第 2 步粘贴歌词。` + 括号细节（未找到 tesseract 及 chi_sim / 退出码与语言包名等） |
| 语言包缺失 | 同上打头 + `（缺少识别语言包：eng.traineddata，请重新安装完整版，或手动粘贴歌词。）`（逐个点名） |
| 识别出空文本 | `没识别出文字。换更清晰的谱面，或在第 2 步粘贴歌词。` |
| 识别成功（谱面过滤） | `识别成功，已过滤谱头、按段落分组。请在第 2 步校对。` |
| 识别成功（未过滤） | `识别成功，请在第 2 步校对。` |

常量/函数：`ocrComponentLoadFailedNotice()`、`ocrNoTextNotice()`、
`ocrLanguagePackMissingNotice(missing)`、`ocrUnavailableNotice()`。

## Win / Mac 差异

- 可执行名与布局：Win 包根 `ocr/tesseract.exe` + DLL 同目录；
  Mac `Contents/Resources/ocr/bin/tesseract` 静态 universal，
  无 dylib、无 rpath。图片格式：双平台 png/jpg/tiff/webp/bmp
  均可；gif 在 app 层先转码 png（Mac 未编 giflib 也不受影响）。
- PATH 分隔符 `;` vs `:`；Win 候选名 `tesseract.exe` 优先。
- 可执行判定：Win 看文件存在，POSIX 看执行位——Mac 打包以
  `USE_SOURCE_PERMISSIONS` 保执行位，CI 校验 zip 内 mode。
- Mac 未签名/隔离标记：随包二进制与主程序同命运，右键打开、
  `xattr -cr`（见 NOTES.md）；现为 ad-hoc 签名（构建时签 +
  install 时在 bundle 内重签、macdeployqt 最后封存）。若日后
  Developer ID 签名公证，`ocr/bin/tesseract` 须以正式身份重签
  （hardened runtime 下未签嵌套代码会被拒）。Win SmartScreen
  同主程序。
- 架构：Win x64 一份；Mac universal（arm64+x86_64）与主程序一致。
- 路径含中文/空格：调用已做引号转义（Win 双引号、POSIX 单引号）；
  Win 路径含双引号直接报错降级。core 全 UTF-8，Win 宽字符转换
  在 app 层（NOTES.md 编码节）——`appDir` 传入前由 app 层转 UTF-8。

## PDF 样本交叉验证（附带结论）

样本与对照细节见 `tests/fixtures/pdf/README.md`。要点：构造 5 份
歌谱式 PDF（中文 CID/英文 TJ/中英对照/多页/扫描图片型），与
`pdftotext`（Poppler）交叉核对；发现并修复多字体 ToUnicode 串表
误解英文行的问题（按页绑定字体表 + ASCII 启发兜底）；记录差异：
英文谱头/页脚未过滤、中英对照谱英文行被谱面过滤丢弃（Electron
现行规则 parity）、页脚顺序按内容流而非版面。

## 未验证项（明说）

- CI 随包生成已双绿（见文首 run 记录）；语言包 sha256 仍待
  从 CI 日志回填本文语言包节。
- **真机未实测**：Win/Mac 真机装包后 app 内图片导入走随包引擎、
  Intel Mac 上 x86_64 切片实跑（CI 只在 arm64 runner 实跑 arm64
  切片 + Rosetta best-effort）、Gatekeeper/SmartScreen 实际形态。
- Paddle 程序与模型、云端生产端点、pdftoppm 预构建包均未
  随包分发：接口/解析/降级/打包暂存已落地并单测，真实
  Paddle 模型识别、云端接口联调、随包 pdftoppm 真机渲染
  均未验证。
- 图片编解码库许可证为 best-effort 抓取，首跑须看日志确认
  是否齐全；Win 包内 giflib/openjpeg 等 DLL 的许可证未单独附。
- 真实歌谱图片/PDF（Word/WPS/Chrome 导出、矢量谱）识别效果
  未入样本，见 fixtures README 未覆盖节。
