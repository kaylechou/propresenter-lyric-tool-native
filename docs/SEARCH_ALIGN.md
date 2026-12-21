# Qt 版搜索解析对齐报告（子任务2，2026-12-16）

## 结论

做完。Qt core 此前**没有搜索引擎结果页 HTML 解析器**（只有线路状态机与
简化版比对），本次新增四引擎解析 + 拦截/空结果判定，并把多来源比对
从「平均 Dice 选最高」改成 Electron 共识聚类口径。样本为按真实结构
手工构造（未联网抓取），`search_tests` 全过，全量 ctest 14/14
（translate_tests 首跑遇并行构建冲突启动被拒，重跑通过）。

## 口径来源（实读）

- Electron 客户端 `files/desktop-lyric-tool/app/index.html`：
  `wmParseDDGHtml` L5821、`wmIsGoogleBlockedHtml` L5882、
  `wmParseGoogleHtml` L5903、`wmBlockedPageInfo` L6278、
  共识 `wmConsensus*` L7922 起（`wmConsensusKey` L7951、
  `wmConsensusBuildPool` L8007、`wmConsensusPickRep` L8038、
  `wmConsensusCluster` L8097、`wmConsensusPick` L8272）、
  `wmNorm` L5238、`wmLineSim` L5256、`wmParseCandidateText` L5641、
  `wmResultDisplayText` L9623；规则文档 ELECTRON_RULES.md §1.14。
- 备用线路中转 `files/lyric-search-relay/worker.js`（Electron 客户端
  无 Bing/百度直连解析器，这两家只经中转解析）：
  `MAX_RESULTS=10` L44、`stripTags` L141、`looksBlocked` L228、
  `parseGoogle` L246、`parseBing` L266、`parseBaidu` L287、
  `parseDuckDuckGo` L317。

## 新增 API（core/include/lyriccore/search.hpp）

- `parseSearchHtml(engine, html, statusCode=0, maxResults=0)` →
  `SearchParseResult{verdict, blockedKind, candidates}`；
  verdict 四态：`Results / Empty（干净 0 条）/ Blocked / HttpError`。
  候选 `needsFetch=true、text` 空（点开才抓正文，同 Electron）。
- `searchBlockedKind(engine, html, statusCode)` 供传输层复用。
- `decodeSearchHtmlEntities`（单遍解码）、`searchConsensusLineKey`。
- `SearchCandidate` 新增 `needsFetch`、`relScore`；
  `SearchComparison` 新增共识组/第二组/独立来源数/单源标记/
  入池统计/排除原因（旧字段保留，语义见下）。

## 四引擎解析口径

| 引擎 | 依据 | 结果块 | 标题/链接/摘要 | 封顶 | 去重 |
|---|---|---|---|---|---|
| Bing | 中转 parseBing | `li.b_algo` | `h2>a`；摘要 `div.b_caption` 全文，无则首个 `p`；来源「网页搜索 · Bing」 | 10 | 不去重（同中转） |
| 百度 | 中转 parseBaidu | 全页 `h3>a` | 链接原样保留 `baidu.com/link?url=` 跳转；摘要 `div.c-abstract` **按下标配对** | 10 | 不去重 |
| DuckDuckGo | Electron wmParseDDGHtml | `a.result__a` | `uddg=` 百分号解码还原真实链接，非 http 跳过；摘要同 `.result` 容器内 `.result__snippet`；来源「网页搜索 · 主机名」 | 5 | 不去重 |
| Google | Electron wmParseGoogleHtml | `div.g` 内首个 `a[href^='/url?q=']` | `q=` 解码、站内链接跳过、无 `h3` 用链接文字；摘要 `.VwiC3b` 否则 `.IsZvec`；无 `div.g` 结果时回落 `#search` 内 `/url?q=http`（无摘要） | 5 | 按 URL 去重 |

`maxResults=0` 用上表封顶；中转口径四引擎均为 10，调用方显式传 10。
标题/摘要文本处理分两套并已注明：Bing/百度按中转 `stripTags`
（标签换空格，如 `<em>如鹿</em>切慕` →「如鹿 切慕」），DDG/Google
按 Electron DOM `textContent`（标签直接拼接）；两者都解实体。
与 Electron 的小差异：标题/摘要统一折叠内部空白（DOM 原样保留），
DDG 空标题回落「搜索结果」（Electron 回落判断在 trim 之前，空白
标题会得到空串）。

## 拦截 / 空结果判定

先判拦截、命中不返回候选（Electron `wmSearchHtmlToList` 与中转
`fetchEngine` 共同口径），再解析；解析 0 条且未命中拦截记 `Empty`
（干净 0 条，不算受限，同 `wmNoteEngine` 口径）。

- 状态码 429/403/503 → `Blocked/http`（中转 looksBlocked）。
- Electron 硬信号（wmBlockedPageInfo）：`consent.google/youtube.com`
  →consent、`enablejs`、captcha+(verify|challenge|not a robot)、
  sorry+unusual traffic、attention required、
  `accounts.google.com/signin`→login。
- 引擎专有：Google 裸 captcha / `sorry/index`（wmIsGoogleBlockedHtml
  + 中转）；Bing `challenge.aspx`；百度「百度安全验证」；
  DDG `anomaly`。
- **有意偏离中转**：中转对 Bing/百度/DDG 裸 `captcha` 一词即判拦截，
  本实现按 Electron 客户端口径要求组合信号（裸词只在 Google 计），
  防正常页脚本含 captcha 误判；样本与单测已覆盖此差异。
- 非 2xx 且非拦截状态码（如 404）→ `HttpError`，候选不采信
  （中转 `!resp.ok` 同样丢弃）。

## 共识高亮推荐（对齐 wmConsensus*）

旧实现是「两两 Dice 平均分最高者推荐、单源也推、摘要可充正文」，
与 Electron 不符，已整体替换：

- **入池**：须有正文（只有摘要记 `notext` 待抓取）、解析后歌词行
  ≥4（段落名/杂项行不计，杂项过滤按 §1.14 强/弱词表+域名行+
  装饰行，括号拼音强制去除）、行键 ≥4；每源最多前 300 行键；
  入池 >50 按 `relScore` 保留 30，其余记 `cap` 排除。
- **行键**：全角转半角→繁转简→去 PUNCT_RE 标点与空白→小写
  （`searchConsensusLineKey`）。繁转简用 Electron 内置字表
  WM_ST_PAIRS（739 对，机械抽取内嵌，后写覆盖先写同原建表）；
  OpenCC/短语表不在 core 内，见未核实项。
- **聚类**：同语言（逐行 guessSrc 投票）两两比对，行键多重集
  Jaccard ≥0.9 记 same、≥0.6 记 sim、≥0.3 且对称整体相似
  （wmOverallSim 双向平均）≥0.75 记 sim、短边 ≥4 行且被长边
  包含 ≥0.9 记 sim；并查集合并，组号按成组先后。
- **选组**：≥2 个独立来源（不同域名；无域名用来源名）才成共识组；
  主组按独立来源数→行键总数→组号选；第二组独立来源数 ≥主组−1
  才给出（`secondGroup`）。多来源未成组 → 不推荐
  （`recommendedIndex=-1`，同 csRecNoConsensus）；仅一个来源入池
  → 给出文本但 `singleSource=true、confidence=0`（未交叉验证）。
- **代表**：片段（行数 <组内最多 60%，或 Musixmatch 且非最长）
  靠后，其余行数多者胜，平局来源序 LRCLIB<Musixmatch<网页<中央库。
- **推荐文本**：代表的展示文本（解实体→滤杂项→繁转简（差异≥2 字
  才转）→折空行），是副本，只供复制/查看，入参与用户文本不动
  （只推荐、不覆盖，单测已验）。
- **逐行高亮**：`lineMarks` 中该行在主组内 ≥2 个独立来源出现记
  一致，仅代表有此行记待核对（界面高亮）；段落名行不标，单源
  全部待核对。Electron 本身无逐行标记（只有整组推荐卡高亮），
  此为 Qt 侧细化，口径已注明。
- **差异**：每入池候选相对代表的行级 only/missing（按行键比，
  繁简/标点差异不计）。`similarity` 改为行键 Jaccard 矩阵，
  `scores` 为与其它入池候选的最高 Jaccard，`confidence` 为
  主组独立来源数/入池数（单源 0）。
- **单行相似度** `searchTextSimilarity` 改 wmLineSim 口径：
  相等 1、包含（短边 ≥4）0.92、其余二元组集合 Dice 与编辑距离
  比平均，任一为空 0（旧实现双空为 1，已改并更新单测）。

未搬的 Electron 共识外围（属界面/异步流程，非 core 比对）：
增量到达/批次、译文对跨语言比对（csRecTransPair）、中央库纳入、
进度日志。跨语言文本在 core 内不聚类（同 Electron 同语聚类）。

## 继承的已知脆弱行为（对齐保留，已用样本锁定）

1. 百度摘要按下标配对：某条缺 `c-abstract` 时后续摘要整体错位
   一位（`baidu_results.html` 第 3/4 条专门覆盖）。
2. 百度全页 `h3>a` 都算结果，右栏等非结果区 `h3` 链接会混入。
3. Google 只认 `/url?q=` 跳转链接，直链结果不取（样本覆盖）；
   纯 fetch 多半回 enablejs 拦截页（Electron 注释实测）。
4. Bing 链接原样保留（含 `bing.com/ck/a` 跳转形态时不还原）；
   百度链接保留 `baidu.com/link?url=` 跳转，抓正文时靠重定向。
5. Bing 块定位比中转正则放宽（class 含 `b_algo` 的 li 即可，
   属性顺序/附加类名不限）：中转会漏 `class="b_algo b_algoBorder"`
   变体，本实现能取，样本覆盖。此为有意放宽而非严格对齐。

## 样本与测试

- 样本 `tests/fixtures/search/` 共 13 个 HTML + README（构造依据）：
  四引擎结果页、百度安全验证码页、Google enablejs 拦截页、
  DDG anomaly 页、Bing challenge 页、各引擎空/无结果页、
  Google 回落页。**构造样本，未联网抓取**，标题/链接均为虚构。
- `tests/test_search.cpp` 新增：四引擎条数/标题/链接/摘要/来源/
  needsFetch、拦截与空判定、裸 captcha 分引擎、状态码判定、
  四引擎封顶与显式 10、实体单遍解码；共识 same/sim/包含聚类、
  代表挑选（行数/LRCLIB 序/Musixmatch 片段）、同域名不成组、
  单源未验证、入池门槛与排除原因、繁简全角归一、两组与第二组、
  跨语言不聚类、展示清理（杂项/括号拼音）、入池上限 50→30、
  wmLineSim 口径。旧线路状态机测试全部保留。
- `tests/CMakeLists.txt` 仅改 search_tests 登记行：传入样本目录。
- 构建验证：`cmake --build build-qt -j4` 通过；offscreen ctest
  （LD_LIBRARY_PATH=.qt/6.8.3 + .sysroot）14 项中首跑 13 过、
  translate_tests 启动被拒（并行构建冲突），重跑该项通过，
  合计 14/14。search_tests 单跑输出 `SEARCH TESTS PASSED`。

## 未核实项

1. **真实页面未联网核对**：样本按解析器标记与已知 DOM 结构构造，
   四引擎当前真实结果页结构（类名/层级/跳转形态）可能已变化，
   须联网实测（直连与备用线路各抓一页）后才能确认解析命中率。
2. 繁转简只有内置字表兜底：Electron 实际优先 OpenCC+短语表，
   字表覆盖不到的繁体字（如「裡」异体）行键不一致，可能把
   本应 same 的组降为 sim 或不成组；core 繁简转换器落地后应
   替换 `search.cpp` 内嵌字表。
3. 拦截信号为子串匹配，真实拦截页文案变化（如百度验证页改版）
   可能漏判，此时会落到 Empty 而非 Blocked；受限提示
   （候选 <3 且有引擎受限）依赖传输层把 verdict 映射为
   `restricted`，该接线在 app 层，本次未做。
4. 共识聚类为同步全量计算，Electron 的增量/分帧与 15 秒等待
   口径未搬；候选量大时（入池上限 30 后两两比对）性能未实测。
5. Bing/Baidu 来源名不带「（备用线路）」后缀（线路后缀属传输腿，
   由 app 层加）；与 Electron 候选卡文案的最终一致性待界面接线时核。
