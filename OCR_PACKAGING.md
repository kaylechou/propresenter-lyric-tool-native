# OCR 打包方案（tesseract 随包分发）

状态：路径解析与降级已落地为代码 + 单测（2026-12-16）；**真机
tesseract 二进制未随包实测**（本子任务不下载大体积二进制进工程），
Win/Mac 打包时按本文目录放入官方构建后须在真机各验一次（见未验证项）。

代码：`core/include/lyriccore/import.hpp` 的 `resolveTesseract` /
`OcrResolution` / `makeTesseractEngine`，实现 `core/src/import.cpp`
OCR 段；单测 `tests/test_import.cpp`「OCR 随包解析顺序」段（临时目录
构造假引擎文件，不真跑 OCR）。app 层接法一行：
`auto ocr = lyriccore::makeTesseractEngine(程序所在目录);` 再把
`&ocr` 传给 `importFile`（app/mainwindow.cpp 现仍用默认构造只找
PATH，切换到随包解析属 app 层改动，未在本子任务范围）。

## 目录结构

Windows（安装根目录 = exe 所在目录）：

```
<appDir>/
  ProPagesToolNative.exe
  ocr/
    tesseract.exe
    *.dll              （leptonica 及图片格式等依赖，与 exe 同目录，
                        Windows 加载器按 exe 目录找 DLL，无需改 PATH）
    tessdata/
      chi_sim.traineddata
      eng.traineddata
```

macOS（.app 包内）：

```
ProPagesToolNative.app/Contents/
  MacOS/ProPagesToolNative
  Resources/ocr/
    bin/tesseract      （须可执行位；签名/公证时一并签，见差异节）
    lib/*.dylib        （leptonica 等；tesseract 的 rpath 须指向
                        @executable_path/../lib，构建/打包时用
                        install_name_tool 修正，代码不改 DYLD 环境）
    tessdata/
      chi_sim.traineddata
      eng.traineddata
```

Linux/开发机同 macOS 布局（`ocr/bin` + `ocr/lib` + `ocr/tessdata`），
方便本机联调。`appDir` 语义 = 含 `ocr/` 的目录：Win 传 exe 目录，
Mac 传 `Contents/Resources`；传 `Contents/MacOS` 也认（代码词法去
末段再拼 `Resources/ocr`，不依赖 `../` 遍历）。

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

\* 体积为 Electron 版 `app/tessdata/` 实测（tessdata_fast 口径）；
随包时用与 tesseract 版本匹配的官方 tessdata，勿混版本。
Electron 版另带 chi_tra/jpn/kor 等 29 个语言包（共约 79 MB）与
PaddleOCR 增强模型；Qt 版先只带 chi_sim+eng，繁体/日韩谱面暂走
系统引擎或后续扩包——扩包只需往 `tessdata/` 加文件并改
`languages` 参数，解析逻辑不变。注意繁体歌谱用 chi_sim 识别
错字率更高，校对提示已覆盖。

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

- 可执行名与布局：Win `ocr/tesseract.exe` + DLL 同目录；Mac
  `ocr/bin/tesseract` + `ocr/lib/*.dylib`（rpath
  `@executable_path/../lib`）。
- PATH 分隔符 `;` vs `:`；Win 候选名 `tesseract.exe` 优先。
- 可执行判定：Win 看文件存在，POSIX 看执行位——Mac 打包须保留
  `bin/tesseract` 执行位，zip/tar 往返易丢，入包后校验。
- Mac 未签名/隔离标记：随包二进制与主程序同命运，右键打开、
  `xattr -cr`（见 NOTES.md）；若日后签名公证，`ocr/bin/tesseract`
  与 `ocr/lib/*.dylib` 须逐个签名（hardened runtime 下未签 dylib
  会被拒载）。Win SmartScreen 同主程序。
- 架构：Win x64 一份；Mac 须 arm64 与 x64 各一份或 universal
  binary（与主程序架构矩阵一致），`ocr/` 目录结构不变。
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

- **真机 tesseract 未随包实测**：Win `tesseract.exe`+DLL、Mac
  `bin/tesseract`+dylib 均未放入工程、未在 Win/Mac 真机跑过；
  本机仅以假引擎文件验解析顺序/降级，以既有 /tmp 解压的 Linux
  tesseract 5.3.4 验过 CLI 调用形态（import.hpp 头注释）。
- 随包二进制来源/版本/许可证文件（Apache-2.0，须随包附 LICENSE）
  未定版，打包时选官方构建并记录版本与校验和。
- Mac rpath 修正、签名/公证、universal binary 未做。
- app 层尚未切换到 `makeTesseractEngine(appDir)`（现默认构造只找
  PATH）；切换后随包优先才在 UI 路径生效。
- 真实歌谱 PDF（Word/WPS/Chrome 导出、矢量谱）未入样本，见
  fixtures README 未覆盖节。
