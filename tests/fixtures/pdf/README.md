# PDF 歌谱样本（交叉验证）

生成：`python3 generate_fixtures.py`（纯标准库，确定性字节；形态仿常见
生成器：正确 xref、FlateDecode 内容流、中文 CID + ToUnicode、英文
Helvetica WinAnsi）。交叉对照工具：本机 `pdftotext`（Poppler 24.02.0，
`-layout` 与默认模式各跑一遍，2026-12-16）。断言在
`tests/test_import.cpp` 的 PDF 样本段（`import_tests`）。

| 样本 | 形态 | 内置提取 | 谱面过滤后（只取歌词） |
|---|---|---|---|
| `chinese_sheet.pdf` | 中文歌谱：谱头（G原调）、和弦行、简谱行、主歌/副歌、页脚 | 与 pdftotext 行内容一致 | 歌名认出「奇异恩典」；和弦/简谱/页脚删净；主歌 4 行被配对分组为「主歌一（1、3 行）/主歌二（2、4 行）」——organizeSheetLyrics 的上下行配对逻辑，与 Electron 同源，属预期内行为但行序与原谱不同，校对时需留意 |
| `english_chord_sheet.pdf` | 英文和弦谱：TJ 字距数组、Verse/Chorus、页脚 | TJ `-260` 补词间空格、`-40` 不补，得 `Amazing gracehow sweet`，与 pdftotext 逐字一致 | 歌词全保留；**差异**：谱头 `Amazing Grace` 与页脚 `Public domain hymn page 1` 未去掉、歌名未认出（谱面过滤以中文谱头规则为主） |
| `mixed_bilingual.pdf` | 中英对照：中文行拆两个 Tj、英文行独立字体 | 中英行全提取、拆分 Tj 拼回整行；标题行 `奇异恩典 Amazing Grace` 完整（pdftotext 默认模式把标题拆散、Grace 落到末尾，本提取器反而更完整） | **差异**：纯英文歌词行被谱面过滤丢弃（Electron 现行规则：汉字 ≤2 且含拉丁字母判短碎行，实读 app/index.html organizeSheetLyrics 同款）。中英对照谱导入后只剩中文，英文需靠翻译模块补或改 clean 规则（不在本子任务范围） |
| `multipage_sheet.pdf` | 两页中文谱，第 2 页页脚先写入内容流 | 两页歌词都在；页脚按版面位置（y 坐标）排在本页最后，与 pdftotext 视觉序一致 | 主歌/副歌完整，页脚删净 |
| `scanned_image_only.pdf` | 扫描图片型（只有 Image XObject） | 无文本层，pdftotext 同样为空 | 明确降级报错并提示改用 OCR，不返回空歌词 |

## 交叉验证中发现并已修（import 模块内）

- 多字体混排时旧提取器把全部 ToUnicode 合并成一张表套所有字符串：
  英文和弦行 `G C D G` 因空格 0x20 恰是某 CID 码被误解成「眼眼眼…」
  且被当歌词保留，英文歌词行误解后被过滤丢弃。已改按页资源字典
  绑定字体名 → 各自 ToUnicode，内容流 `Tf` 切换；字体对象解析不到
  （如在 ObjStm 里）时回落合并表 + ASCII 启发（可打印 ASCII 占比
  ≥80% 的串直读，不套中文表）。

## 未覆盖 / 已知限制

- 真实生成器样本（Word/WPS/Chrome 打印、赞美之泉类矢量谱 PDF）未入
  仓：本批为构造样本，覆盖 CID/ToUnicode、TJ、Flate、多页、图片型
  五种形态；ObjStm/XRef 流、Form XObject 内嵌文本、Type3 字体、
  无 ToUnicode 的子集字体仍走回落路径，可能缺字（notice 会提示校对）。
- 版面顺序做基础几何排序：单栏按 y、双栏按 x 分栏先左后右
  （orderPdfTextRuns，单测含交错双栏内容流）；多栏/表格/旋转页
  与 cm 变换矩阵不做，仍靠谱面过滤兜底。
