# 第三方组件声明（Third-Party Notices）

Pro Pages tool 本身为专有软件（见 [LICENSE](LICENSE)）。软件包中随附或
链接的下列第三方组件分别受其各自许可证约束；本文件汇总组件、版本、
许可证、使用方式与源码获取方式。版本号为当前发布构建的钉版值（见
`.github/workflows/build.yml` 的 env 与 `tools/ci/` 下的获取/构建脚本，
均带 sha256 校验），升级时同步更新本文件。随包的许可证原文位于软件包
`ocr/` 目录下的 `LICENSE-*.txt` 文件中（如 `LICENSE-tesseract.txt`）。

| 组件 | 版本（钉版） | 许可证 | 使用方式 | 源码获取 |
|---|---|---|---|---|
| Qt（Widgets 等模块） | 6.8.3 | LGPL-3.0-only（Qt 开源版） | **动态链接**：Qt 库以独立共享库随包分发，未静态链接、未修改 Qt 本身；使用者可按 LGPL 替换为兼容版本的 Qt 库 | https://download.qt.io/official_releases/qt/6.8/6.8.3/ 及 https://code.qt.io/cgit/qt/ |
| FFmpeg（libavcodec/libavformat/libavutil/libswresample/libswscale） | 7.1（n7.1，libavcodec 61.19.100；随 Qt 6.8.3 的 Qt Multimedia 后端分发，beta.8 随包 DLL 内版本/配置字符串实证） | LGPL-2.1-or-later（构建配置无 `--enable-gpl`，DLL 内 license 字符串为 LGPL 2.1 or later） | **动态链接**：独立共享库随包（Windows 包根 `avcodec-61.dll` 等、macOS `Contents/Frameworks/libavcodec.61.dylib` 等），未修改 FFmpeg 本身；许可证原文暂未随包（仓库/Qt 前缀无来源，待补） | https://ffmpeg.org/download.html （7.1 版源码） |
| Poppler（pdftoppm） | 24.08.0 | GPL-2.0-or-later | **独立进程**：仅以随包的 `pdftoppm` 可执行文件形式被调用（扫描 PDF 转图片），未与本软件链接或合并代码；许可证原文 `ocr/LICENSE-poppler.txt` | https://poppler.freedesktop.org/releases.html （poppler-24.08.0 源码包）；Windows 预构建来自 https://github.com/oschwartz10612/poppler-windows ，macOS 由 `tools/ci/build_pdf_renderer_macos.sh` 以同版本源码构建 |
| FreeType | 2.13.3 | FreeType License（FTL，与 GPL 双许可，本包按 FTL 分发） | Poppler 的字体渲染依赖，随 pdftoppm 构建/分发；许可证原文 macOS 包内 `ocr/LICENSE-freetype.txt`；Windows 包内暂缺（Poppler 预构建包带 `freetype.dll` 但 CI 未生成该许可证文件，待补） | https://download.savannah.gnu.org/releases/freetype/ |
| Tesseract OCR | 5.5.3 | Apache-2.0 | 独立进程：随包 `tesseract` 可执行文件 + 同目录库；许可证原文 `ocr/LICENSE-tesseract.txt` | https://github.com/tesseract-ocr/tesseract/releases/tag/5.5.3 |
| Leptonica | 1.87.0 | BSD-2-Clause 风格（Leptonica License） | Tesseract 的图像处理依赖，随包分发；许可证原文 `ocr/LICENSE-leptonica.txt` | https://github.com/DanBloomberg/leptonica/releases/tag/1.87.0 |
| tessdata_fast 语言数据（chi_sim / eng 等） | commit `87416418657359cb625c412a48b6e1d6d41c29bd` | Apache-2.0 | 随包数据文件 `ocr/tessdata/*.traineddata`；许可证原文 `ocr/LICENSE-tessdata.txt` | https://github.com/tesseract-ocr/tessdata_fast/tree/87416418657359cb625c412a48b6e1d6d41c29bd |
| PaddleOCR（PP-OCRv4 mobile 模型权重 + 字典） | 模型取自 RapidOCR 发布的 ONNX 转换版；字典取自 PaddleOCR v2.7.0 | Apache-2.0 | 随包数据文件 `ocr/paddle/models/*.onnx`、`ppocr_keys_v1.txt`，由自研 `paddle_ocr` 工具离线推理（非完整 PaddlePaddle 运行时）；许可证原文 `ocr/LICENSE-paddleocr.txt` | https://github.com/PaddlePaddle/PaddleOCR/tree/v2.7.0 ；模型转换版 https://huggingface.co/SWHL/RapidOCR （PP-OCRv4 目录） |
| RapidOCR（模型转换） | 上行模型文件的发布方 | Apache-2.0 | 仅使用其发布的 ONNX 转换模型文件，未随包其代码；许可证原文 `ocr/LICENSE-rapidocr.txt` | https://github.com/RapidAI/RapidOCR |
| ONNX Runtime | 1.20.1 | MIT | 动态链接进自研 `paddle_ocr` 工具，随包分发其共享库；许可证原文 `ocr/LICENSE-onnxruntime.txt` | https://github.com/microsoft/onnxruntime/releases/tag/v1.20.1 |
| stb_image | 单头文件（sha256 钉版，见 `tools/ci/fetch_paddle_ocr.py`） | MIT / 公共领域双许可 | 编译进自研 `paddle_ocr` 工具（图片解码） | https://github.com/nothings/stb/blob/master/stb_image.h |
| libpng | 1.6.44 | PNG Reference Library License | Tesseract/Leptonica 图像依赖，随包分发；许可证原文 `ocr/LICENSE-libpng.txt` | https://github.com/pnggroup/libpng/tree/v1.6.44 |
| libjpeg-turbo | 3.0.4 | IJG / BSD-3-Clause / zlib 三重许可（按其 LICENSE.md） | 同上（JPEG 解码）；许可证原文 `ocr/LICENSE-libjpeg-turbo.txt` | https://github.com/libjpeg-turbo/libjpeg-turbo/tree/3.0.4 |
| libtiff / libwebp | 4.7.0 / 1.4.0 | BSD 风格（libtiff License）/ BSD-3-Clause | Windows 版 Tesseract 官方安装包内含的传递依赖，随包分发 | https://gitlab.com/libtiff/libtiff/-/tags ；https://github.com/webmproject/libwebp/releases |
| zlib | 系统/随包版本 | zlib License | 压缩库依赖（macOS 用系统 SDK 版，Windows 随 Tesseract/Poppler 预构建包） | https://zlib.net/ |
| OpenSSL（libcrypto） | 3.3.2（beta.8 Windows 包 `ocr/poppler/bin/libcrypto-3-x64.dll` 内版本字符串实证） | Apache-2.0 | Windows 版 Poppler 预构建包的传递依赖，随包分发；许可证原文暂未随包（待补） | https://github.com/openssl/openssl/releases/tag/openssl-3.3.2 |
| libcurl | 8.10.1（Windows `ocr/poppler/bin/libcurl.dll`，Poppler 预构建传递依赖）/ 8.21.0（Windows `ocr/libcurl-4.dll`，Tesseract 官方安装包传递依赖；均为 beta.8 随包 DLL 内版本字符串实证） | curl License（MIT 风格） | 随预构建包分发，本软件未直接链接；许可证原文暂未随包（待补） | https://curl.se/download.html |
| Brotli | 随预构建包版本（未钉版；Windows `ocr/libbrotlicommon.dll`、`ocr/libbrotlidec.dll`，Tesseract 官方安装包传递依赖） | MIT | 随预构建包分发；许可证原文暂未随包（待补） | https://github.com/google/brotli |
| Expat | 2.8.2（beta.8 Windows 包 `ocr/libexpat-1.dll` 内版本字符串实证，Tesseract 官方安装包传递依赖） | MIT | 随预构建包分发；许可证原文暂未随包（待补） | https://libexpat.github.io/ |
| OpenCC 词典数据（简繁转换表） | 经 opencc-js 完整版提取的数据表 | 词典数据 Apache-2.0（BYVoid/OpenCC）；opencc-js 代码 MIT（nk2028），其 JS 代码未随包，仅提取词典数据编入 `core/src/opencc_data.inc` | 数据表编入本软件 | https://github.com/BYVoid/OpenCC ；https://github.com/nk2028/opencc-js |

## 源码获取方式说明

- 上表每个组件均可从所列上游地址取得与随包版本对应的完整源码。
- 本仓库 `tools/ci/` 下的脚本（`fetch_ocr_data.py`、`fetch_paddle_ocr.py`、
  `fetch_pdf_renderer.py`、`build_ocr_*.sh/.ps1`、
  `build_pdf_renderer_macos.sh`、`build_paddle_*.sh/.ps1`）记录了每个组件
  的确切版本、下载地址与 sha256，可据此复现随包组件的获取与构建。
- 对 LGPL/GPL 组件（Qt、Poppler）：Qt 以动态链接的独立共享库分发，
  使用者可替换 Qt 库；Poppler 以独立进程的 `pdftoppm` 分发，其对应源码
  可从上表地址取得。若上游地址失效，可通过本仓库的 GitHub Issues 联系
  作者索取对应版本的源码获取方式。
- 本文件未列出的系统库（如操作系统自带库）依其系统许可使用，不随包分发。
