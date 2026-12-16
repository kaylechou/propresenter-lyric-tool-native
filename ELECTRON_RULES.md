# Electron 版规则实读提取（歌词校对/清理 · 歌库 JSON · 设置键）

> 来源：`files/desktop-lyric-tool/app/index.html`（32,202 行，实读时版本以文件现状为准）。
> 方法：grep 定位 + 逐段实读函数体；行号均为该文件行号。
> 示例说明：输入/输出示例是按代码规则构造的说明例，**未实机运行验证**（标「示例」者皆然）；阈值、正则、字段、默认值均抄自代码原文要点。
> 未核实项集中见文末 §5。找不到的明确写「找不到」，不编造。

---

## 1. 歌词校对/清理规则

校对步（第 2 步）三个整理入口 + 繁简互转 + 语义建议：

| 入口按钮 | 处理函数 | 绑定行 |
|---|---|---|
| 谱面过滤＋分组 `sheetBtn` | `organizeSheetLyrics(text)` L4569 | L16221 起（`sheetBtn` click） |
| 智能整理结构 `organizeBtn` | `organizeLyrics(text)` L4984 | L16242 起 |
| 智能清理 `cleanBtn` | `cleanLyrics(text)` L4077 | L16250 起 |
| 转简体/转繁体 | `convertLyricsScript(toTrad)` L16265 | L16298–16299 |
| 语义建议检查 `semanticBtn` | `renderSemantic()` L16139 → 外部 `window.SemanticCheck.checkLines` | L16207 |

六个清理开关（`aria-pressed` pill，HTML L1183–1188，默认值即初始 `aria-pressed`）：

| 开关 id | 文案 | 默认 | 被谁读 |
|---|---|---|---|
| `optNotation` | 删简谱数字行 | 开 `true` | `cleanLyrics` L4078 |
| `optChords` | 删和弦行与谱头信息 | 开 `true` | `cleanLyrics` L4079 |
| `optEdges` | 去行首尾数字符号 | **关 `false`** | `cleanLyrics` L4080 |
| `optSpaces` | 只去汉字间空格 | 开 `true` | `cleanLyrics` L4081、`applyPunctSetting` L3990 |
| `optPunct` | 去除标点符号 | 开 `true` | `cleanLyrics` L4082、`punctStripEnabled()` L3924 |
| `optStripPinyin` | 去括号拼音 | 开 `true` | `stripPinyinEnabled()` L3976（元素不存在时也视为开） |

注意：开关状态**不持久化**（`localStorage` 里找不到这六个键，见 §4）；刷新回 HTML 默认值。`organizeSheetLyrics`/`organizeLyrics`/字幕导入不改开关本身，只按当前开关执行标点/括号拼音处理（注释 L3922–3923、L16237–16238）。

### 1.1 智能清理 `cleanLyrics(text)` L4077–4155（逐条，执行顺序即代码顺序）

1. **先去括号拼音**（L4089 调 `stripBracketPinyinText(text)`，见 §1.2），必须在去标点之前，否则括号先删、拼音字母残留。
2. **先按标点断句**（L4091–4093）：`\r\n?` 统一为 `\n` 后，每行过 `splitLongLineByPunct`（§1.3）。
3. **逐行空白归一**（L4097）：`\t`、全角空格 `\u3000` → 半角空格；连续空格折成一个；`trim()`。
4. **删简谱数字行**（开关 `optNotation`，L4098）：`isNotationLine(line)` L3910——去空白后，汉字（`\u3400-\u9fff`）占比 `<0.35` 且记谱字符占比 `>=0.5`。记谱字符集 `NOTATION_RE` L3909：数字 `. · ・ '’ - _ — – = | / \ (): ： * × #`。
- 示例：`5 3 2 1 -` → 整行删；`奇异恩典 5` 汉字占比高 → 保留。
5. **删和弦行/谱头行**（开关 `optChords`，L4099–4104）：`isChordLine`（§1.5）或 `isSheetInfoLine`（§1.6）命中整行删。仅当「汉字 ≥4 且非和弦行且含拉丁字母且 `isGibberishLine`」时记入乱码清单（`noteGarble`），纯和弦/署名行不记。
6. **去行首尾数字符号**（开关 `optEdges`，默认关，L4105–4108）：行首/行尾连续的 `[\s0-9.·・'’\-_—–=|/\\():：*]` 整段去掉；去完为空行则丢弃该行。
- 示例（开时）：`1. 奇异恩典 *` → `奇异恩典`。
7. **去除标点**（开关 `optPunct`，L4109–4112）：`PUNCT_RE` L3921 全局删除，字符集含中英文标点：`，。、；：？！·・…—–「」『』（）《》〈〉“”‘’"'.,;:!?()[]{}<>/\|@#$%^&*+=~`_-`；删后连续空格折一、`trim`；变空则丢行。
- 注意：此步**不豁免段落名行**（与 `applyPunctSetting` 不同，见 §1.4）；段落名如 `` 在智能清理里括号会被删成 `副歌`（仍是段落名）。示例按代码推导，未实机验证。
- 示例：`奇异恩典，何等甘甜！` → `奇异恩典何等甘甜`。
8. **行内残渣清理**（开关 `optChords` 时，L4115–4142）：
- 汉字 ≥3 的行过 `stripInlineNoise`（§1.7）。
- 短碎行：汉字 ≤2 且含 `[A-Za-z0-9]`，且分词中有和弦 token 或含数字 → 整行删；含汉字时记乱码清单。示例：`万人 D` → 删（记清单）。
- 谱头清除：找第一行「真歌词」（汉字 ≥4、非谱头关键词、非谱头信息）为锚点，其之前的行若是谱头信息/乱码/谱头关键词/（汉字 ≤2 且含字母数字）→ 删；段落名行保留（L4126–4141）。
9. **去汉字间空格**（开关 `optSpaces`，L4144–4150）：只删三种位置的单个空格——汉字与汉字之间、汉字与 `，。；：！？、）】」』` 之间、`，。；：！？、（【「『` 与汉字之间。英文/韩文词间空格不动。
- 示例：`奇 异 恩 典 amazing grace` → `奇异恩典 amazing grace`。
10. **空行折叠**（L4151、4154）：连续 ≥3 个 `\n` 折成 `\n\n`（即最多一个空行）；首尾空行全去掉。**不删单个空行**（空行是分段依据）；**不删重复行**（见 §1.11）。
11. 乱码清单写入全局 `lastGarbleHits`，按钮处理里 `showGarbleNotice(lastGarbleHits)` L16254 在歌词框下方列出原行/删掉内容/结果（`showGarbleNotice` L4013）。

### 1.2 去括号拼音（L3927–3985）

- 判定核心：括号内容**全部由合法拼音音节组成**才连括号一起删；英文单词、段落名、说明一律保留（注释 L3927–3933）。
- 音节表 `PINYIN_SYLLABLES` L3936：内置约 410 个无调音节（含 `m n ng hm hng`、`lv/lve/nv/nve`）。
- `normalizePinyinToken` L3938：小写、去掉末尾声调数字 `[1-5]`、带调字母按 `PINYIN_TONE_MAP` L3934 归一（`ā→a … ǖ/ü→v、ń/ň/ǹ→n、ḿ→m`）。
- `isPinyinSyllable` L3947：长度 ≤7、只含拼音字母+可选末尾声调数字、归一后在音节表内。
- `isPinyinBracketContent` L3956：总长 ≤60；只含拼音字母/空白/撇号/连字符/数字；按空白/撇号/连字符切 token，1–24 个且**每个**都是合法音节。任一词不是音节（如 `love`、`grace`）整体不算。
- `stripBracketPinyinFromLine` L3965：段落名行（`isLabelLine`）整行不动；只处理「汉字 + 可选空格 + `（…）`/`(...)`」形态（括号内 1–60 字、无嵌套括号），命中音节判定才删括号段、保留汉字；删过之后再去掉汉字间残留空格。
- 示例：`奇（qi）异（yi）恩（en）典（dian）` → `奇异恩典`；`奇异恩典（amazing grace）` → 不变（`amazing/grace` 非音节）；`（副歌）` 单独行是段落名 → 不动。
- 边界（按代码）：括号前不是汉字（如行首 `(qi)`、英文词后括号）不处理。
- `stripBracketPinyinText(text, always)` L3982：`always=true` 无视开关（搜索候选固定清理，L5578）；否则按 `optStripPinyin` 开关。预览/拆页兜底也调用：`buildSlides` L10666、`parseLyricSections` L10707 每行先过它（按开关）。

### 1.3 按标点断句

- `splitLongLineByPunct(line)` L4040：空行/段落名行不切。先按句末强标点 `。；！？` 切（任何长度都切，标点保留在段尾）；每段再看弱标点 `，、,`：段内去标点空白后核心长度 `>=28` 且弱切出 ≥2 段才按弱标点切；短行内部逗号不切。
- 示例：`奇异恩典，何等甘甜`（核心 <28）→ 一行不变；两句以 `。` 相连 → 切成两行。
- `splitLineByStrongPunct(line)` L4065：只按 `。；！？` 切，逗号不断。谱面整理分段完成后段内收尾用（L4736）。

### 1.4 标点设置应用 `applyPunctSetting(text)` L3986–4001

谱面整理/智能整理结构/字幕导入的收尾统一走它：

1. 先 `stripBracketPinyinText`（按开关）。
2. `optPunct` 关 → 原样返回（只做了括号拼音）。
3. 开 → 逐行：空行、**段落名行原样保留**；其余行删 `PUNCT_RE`、折空格、trim。
4. `optSpaces` 开 → 同 §1.1 第 9 条三条去空格规则。
5. 连续 ≥3 换行折 `\n\n`，首尾空行去掉。

### 1.5 和弦识别

- `CHORD_TOKEN_RE` L4160：`^[A-G][#b♯♭]?(maj|min|m|dim|aug|sus|add)?[0-9]{0,2}(b5|#5|b9|#9|6/9|alt)?(/[A-G][#b♯♭]?[0-9]{0,2})?$`。
- `isChordToken(tok)` L4161：先去掉 token 内 `()（）,，、` 再匹配上式；另认 OCR 丢 `#`/`/` 的残词 `^[A-G][A-GM][A-G0-9]{0,3}$`（注释例 `ACH=A/C#、GmA=Gm/A、BD=B/D#、DA=D/A`）。
- `isChordLine(line)` L4170：括号类字符先换空格；汉字 >2 直接不是和弦行；分词后单 token 须是和弦且整行长 ≤7；多 token 须和弦数 ≥2 且占比 ≥0.7。
- 示例：`Bm7 D/A G` → 和弦行；`万人 D` 汉字 2、token 2 个和弦占比 0.5 → 不是和弦行（后被短碎行规则删）。

### 1.6 谱头/乱码行识别

- `cjkCount(s)` L4183：`[一-鿿]` 计数（注意与 §1.1 的 `\u3400-\u9fff` 范围略不同，代码如此）。
- `isGibberishLine(line)` L4189（拉丁乱码行）：无拉丁字母且无数字 → 否。汉字 0 时：含数字+拉丁且去空格长 ≤26 → 是；或全大写字母数字串、拉丁 ≥4、长 ≤22 → 是。汉字 ≤2 且拉丁 ≥4 且含数字 → 是。英文歌词行（有小写、无数字、非全大写）不命中。
- 示例：`SETA Im 4` → 是；`Amazing grace how sweet` → 否。
- `isSheetInfoLine(line)` L4204，任一命中即谱头信息行：
- 速度标记：`^[♩♪=\s]*[=＝]\s*[0-9]{2,3}\s*$`（如 `♩ = 75`）；
- 调号/拍号：`^1\s*[=＝]\s*[A-G]`（如 `1= D 4/4`）或单独 `^[0-9]/[0-9]$`；
- 署名：行尾 `词|曲|编曲|演唱` 且长 ≤24；或行首 `词|曲|编曲|演唱|作词|作曲|制作人?|出品` + `[:：]`；
- 出处：含 `《…》`、长 ≤30、无 `。！？`；含 `原曲`+`调`；含 `原曲|原唱|专辑|出自|收录|赞美之[泉果]` 且长 ≤36；
- 年份行：含 `(19|20)[0-9]{2}` 且（含 ≥2 拉丁字母或行尾署名）；
- 单独调名：含 `原调` 且汉字 ≤3；
- `isGibberishLine` 命中；
- 经文出处：含 `数字:数字` 引用，剥掉引用与标点后剩余 ≤3 字。
- `isHeaderKeywordLine(s)` L4235：含 `原曲|原唱|专辑|出自|收录|赞美之[泉果]|《…》|原调`，或行尾署名，或年份+拉丁字母。
- `isMergedHeaderNumberLine(s)` L4245：行首 2–3 位数字（40–240）粘连汉字、无句读标点（如注释例 `142宣告地信心地`）；只用于锚点跳过。
- `findLyricAnchor(lines)` L4255：第一行汉字 ≥4 且非谱头关键词/谱头信息/和弦/简谱/数字粘连谱头的行下标；无则 -1。

### 1.7 行内残渣 `stripInlineNoise(line)` L4267

- 汉字 <3 原样返回。按空白分词，删三类 token：全大写拉丁 ≥3 字母（白名单 `GIBBERISH_KEEP` L4265：`GOD/LORD/JESUS/AMEN/HOLY` 保留）；数字字母混合 token（年份 `(19|20)[0-9]{2}` 除外）；和弦 token。
- 拼回后去汉字间/汉字标点间空格；删过 token 记乱码清单（原行/删掉的 token/结果）。
- 示例：`万人歌唱 BER 哈利路亚` → `万人歌唱哈利路亚`（记清单）；`赞美 GOD` → 保留 `GOD`。

### 1.8 段落标记识别（主歌/副歌等）

三套口径并存，Qt 版须分别对应：

**(a) 整行段落名 `LABEL_RE` L10655 + `isLabelLine(line)` L10656**（拆页/预览/清理豁免用）：
整行须为：可选开括号 `（([` + 可选 `[:：]`，大小写不敏感。标记词表（原文）：中文 `主歌|副歌|导歌|桥段|桥|尾声|结尾|前奏|间奏|序曲|重复`；英文 `Verse|Chorus|Bridge|Pre[-\s]?Chorus|Intro|Outro|Tag|Refrain|Interlude|Hook|Coda`；日文 `間奏|バース|ヴァース|Aメロ|Bメロ|プリコーラス|サビ|コーラス|リフレイン|ブリッジ|Cメロ|イントロ|アウトロ`；韩文 `벌스|프리코러스|후렴구|후렴|코러스|브릿지|인트로|전주|간주|아웃트로|[0-9]+절`；及其他语言词（`couplet|Strophe|estrofa|estrofe|verso|strofa|куплет|zwrotka|vers|säkeistö|sloka|strofă|verze|στροφή|kıta|bait|المقطع|अंतरा|בית|pré-refrain|pre-estribillo|pré-refrão|estribillo|refrão|ritornello|припев|приспів|refrein|refren|refräng|refreng|kertosäe|refrén|ρεφρέν|nakarat|reff|korus|điệp khúc|ฮุก|اللازمة|मुखड़ा|פזמון|pont|ponte|puente|бридж|brug|brygga|γέφυρα|köprü|บริดจ์|גשר|giriş|dạo đầu|อินโทร|Zwischenspiel|interludio|interlúdio|проигрыш|tussenspel|mellomspill|gian tấu|çıkış|kết thúc|เอาท์โทร|خاتمة|аутро`）。
- 示例：`主歌一`、``、`Chorus 2:`、`（桥段）` → 段落名行；`副歌唱起来` → 不是（整行锚定）。

**(b) 标记分类 `markerClass(t)` L4303**（谱面分组/推断标签用）：长 >24 返回 null；子串匹配（非整行锚定），顺序固定：先 `prechorus`（`pre[-\s]?chorus|pré-refrain|pre-estribillo|pré-refrão|プリコーラス|Bメロ|프리코러스|导歌`，必须先于副歌），再 `chorus`、`verse`、`bridge`（含 `^桥$`）、`intro`、`interlude`、`outro`（含 `tag|coda|结尾` 等）；词表与 (a) 大体同源但不完全一致（如 (b) chorus 含 `hook`、verse 含 `[0-9]+절`，(a) 另有 `序曲|重复| 후렴구`）。逐词以 L4306–4312 原文为准，本文不逐字复抄整表以外的差异——**未逐词 diff 两表**（见 §5）。
- `markerLang(t)` L4315：按标记词判语言（ja/ko/zh/es/pt/it/ru/uk/nl/pl/sv/no/fi/cs/ro/hu/el/tr/id/ms/vi/th/ar/hi/he/fr/de…，同形词按注释 L4295–4302 的既定优先级近似），无命中默认 `en`。
- `LABEL_WORDS` L4352：28 种语言 × 7 类（verse/prechorus/chorus/bridge/intro/interlude/outro）标准标签词；`inferLabel(cls, verseNo)` L4383 按当前歌曲语言 `curSongLang` 生成标签：中文主歌编号用 `CN_NUM`（一…十，L4881）如 `主歌二`，英文 `Verse 2`，韩文 `2절`，其他语言不编号。
- `detectSongLang(text)` L4402：先看首个段落标记的语言；无标记按汉字/假名/谚文/拉丁计数多者定（zh/ja/ko/en，默认 zh）。
- `isBareVerseLabel(label)` L4394：verse 类且尾部无序号（中文数字/阿拉伯数字/`절`）。
- `cleanMarkerText(t)` L4399：trim 并去掉尾部 `[:：\s]+`。

**(c) 行内标记 `markerInLine(line)` L4430**（谱面整理用）：
1. 括号标记 `[）)]{1,20})\s*[】\]）)]` 且括号内 `markerClass` 非空 → `{label: cleanMarkerText(括号内), rest: 行内其余部分折空格 trim}`。
2. 无括号英文关键词 `pre[-\s]?chorus|chorus|refrain|verse|bridge|intro|outro` 混在行中：其余部分为空/和弦行/简谱行/谱头行 → `{label: 关键词, rest: ""}`；其余部分像歌词行（`looksLyricLine` L4456：非和弦/简谱/谱头）→ `{label, rest: 其余}`。
3. 整行 `isLabelLine` → label 为去掉 `:：` 后的文本，rest 空。
- 示例：`哈利路亚` → label `副歌`、rest `哈利路亚`；`D Chorus A/C#` → label `Chorus`、rest 空。

### 1.9 谱面整理 `organizeSheetLyrics(text)` L4569–4763

返回 `{text, title, changed, msg, garble}`。要点（顺序即代码）：

1. `setSongLang(text)` 定标签语言；逐原始行：空白归一（同 §1.1-3）；空行记 `break`。
2. 谱头歌名（前 6 个非空行内，L4588–4597）：`歌名（X调）` 或 `歌名 [A-G]?原调` 形态 → 取歌名（去掉首个汉字前的前缀）、该行删。示例：`谢谢你成为我的家（D原调）` → title `谢谢你成为我的家`。
3. `markerInLine` 命中 → marker 项；rest 像歌词则另成歌词行（过 `stripInlineNoise`）。
4. 谱头信息/和弦/简谱行整行删（乱码记清单条件同 §1.1-5）；短碎行（汉字 ≤2 且含字母数字）整行删、含汉字记清单；其余行过 `stripInlineNoise` 入列。**注意：此处短碎行不要求含和弦/数字 token，比 `cleanLyrics` 更严。**
5. 并短碎行（L4622–4657）：核心长（去空白）≤4 且不以 `。！？` 结尾为碎行；只在同段内并（空行/标记隔断不跨）；上一行以 `，。；！？、` 结尾 → 碎行暂存为下一行前缀（下一行核心长 >4 才拼上，否则继续攒）；上一行未收尾 → 并回上一行尾。不从行中抠字挪动。
6. 谱头整段清除（L4659–4682）：`findLyricAnchor` 之前的行整段删（紧邻锚点的 marker/break+marker 保留）；被删行中汉字 ≥4、含拉丁、非和弦的行记乱码清单。
7. 组段（L4684–4704）：marker 开新段；空行分段；无标签续段并回上一带标签段；空段（无行）丢弃。
8. 有标记时（L4705–4723）：副歌段过 `chorusPassOrder`（§1.10）并标签归一为 `inferLabel("chorus")`；裸主歌段、或（无标签且存在副歌段）过 `processVerseSection` L4552（切尾部副歌、上下两行拆主歌一/二）；其余段原样。多个裸主歌段依次编号。
9. 无标记时（L4724–4734）：先 `labelStructure`（重复段落找副歌，§1.10）；否则已有 ≥2 段（空行分段）→ 依次标主歌一、二…；否则单段过 `analyzeUnlabeledSections` L4534。
10. 段内每行 `splitLineByStrongPunct` 收尾断句（L4736–4740）。
11. `changed = removed>0 || markerCount>0 || title || fallbackUsed`；未变返回原文 `changed:false`（按钮层再单独 `applyPunctSetting` 一次，L16225–16229）。变了则输出 `applyPunctSetting(sectionsToText(sections))`：段落名单独一行、段间空行（`sectionsToText` L4922）。

### 1.10 重复段落/副歌推断与上下两行配对

- `sharedPrefixCount(a,b)` L4287：去掉空白与 `，。；：！？、,.!?;:'"“”‘’（）()` 后共同前缀长度。
- `tryPairLines(lines)` L4471（上下两行交替拆两遍，强证据才拆）：行数 ≥4 且偶数；每行去空白长 ≥6；每对相邻行长度比 ≥0.45；拆出的任一遍内有两行共同前缀 ≥6 → 放弃（反串段护栏）；两遍平均行长比 ≥0.6。返回 `{first: 偶数行, second: 奇数行}`。
- `chorusPassOrder(lines)` L4510：前两行共同前缀 ≥4 且 `tryPairLines` 通过才重排为第一遍整段+第二遍；否则保持原顺序。
- `splitByChorusStart(lines)` L4523：从第 5 行起找相邻两行共同前缀 ≥4、且尾部 ≥4 行偶数 → 切 `{head, tail}` 为主歌/副歌。
- `findChorus(flat)` L4856（精确重复连续段）：总行 ≥4；段长 L 从 `min(12, floor(n/2))` 往下找不重叠重复出现；要求出现 ≥2 次且（L≥2 或出现 ≥3 次）；先比出现次数、再比段长取最佳。**精确字符串相等**才算重复（行文本 join 比较）。
- `labelStructure(flat)` L4883：用 `findChorus` 结果切 runs；重复段标副歌；非重复段默认依次标主歌一、二…；例外：最后一段、前面有副歌、长 ≤4、且不是第一个 run → 尾声；非最后段且已见副歌 ≥2 次 → 桥段。找不到副歌返回 null。
- `analyzeUnlabeledSections(flat)` L4534：`labelStructure` → `splitByChorusStart`（头配对拆主歌一/二或整段主歌，尾副歌重排）→ 整段 `tryPairLines` 拆主歌一/二 → null。

### 1.11 重复行结论（重要）

- **校对清理不删重复行**：`cleanLyrics`/`organizeSheetLyrics`/`organizeLyrics` 全文找不到相邻/全局重复行去重逻辑；重复只用于**识别**副歌结构（`findChorus` 精确重复段、`sharedPrefixCount` 同开头），识别后行全部保留。
- `normLineForDedup(s)` L17441（trim、折空白、小写、去尾部标点）只用于翻译结果与原文相同则不显示译文行（L17578、17592），不是歌词清理。
- 歌库层去重是整首歌词哈希，见 §2.6。

### 1.12 智能整理结构 `organizeLyrics(text)` L4984–5051 + 字幕

- 字幕判定 `looksLikeSubtitles` L4766：含 `-->`、或 `WEBVTT` 开头、或 LRC 时间标签 `[mm:ss.xx]`、或 ASS（`Dialogue:` + `[Events]`）。
- `parseSubtitles(text)` L4790 返回 `{title, cues:[{start,end,text}]}`（秒）：
- ASS/SSA：按 `Format:` 行定位 start/end/text 列（缺省 1/2/9），只取 `Dialogue:` 行；
- LRC：`[ti:]` 取歌名、`[offset:]` 毫秒偏移、多时间标签每标签一 cue、按 start 排序、end=下一 start（末条 start+4）；
- SRT/VTT：空行分块、含 `-->` 行后为歌词、序号行忽略、按 start 排序。
- `cleanCueText` L4781：删 `{…}` 样式块、`<…>` 标签、`\N/\n` 转换行、`&nbsp;` 转空格、trim；多行 cue 拆成多条。
- `parseTimecode` L4774：`h:mm:ss.mmm` 或 `m:ss.mmm`（`.`/`,` 均可）。
- `organizeCues(cues)` L4928：先 `labelStructure` 找重复副歌；没有则按停顿分段——相邻 cue 间隔 `gap>=2.2` 秒或上一条持续 `held>=9` 秒处断段；分出 ≥2 段依次标主歌一、二…；单段无标签。
- 纯文本路径（L4996–5050）：逐行 trim；空行分段；含 `-->` 行丢弃；行首 LRC 时间标签（可多个）剥掉；段落名行开新段（标签去括号/冒号）；其余行先 `splitLongLineByPunct`。已有段落名 → 保留原名、只合并空行；无名 → `labelStructure` 找副歌；再无 → 空行段依次标主歌（单段标主歌一）。收尾 `applyPunctSetting(sectionsToText(...))`。
- `importSubtitleText(raw, filename)` L4964：字幕文件导入时追加到歌词框（已有内容以空行隔开）、歌名为空/哈希样时填 LRC 歌名或文件名歌名。

### 1.13 繁简互转

- 入口 `convertLyricsScript(toTrad)` L16265：只转歌词正文 `lyricText` 全文，歌名/歌手不动；换行空行不处理（结构自然保持）；转换前后相同则提示保持原样；恢复光标/滚动。
- 转换链 `wmToTrad` L5527 / `wmToSimp` L5533（同步函数，资源预加载）：
1. 短语表 + OpenCC 都就绪 → 两段合并 `wmMergeConvert` L5516：短语结果改过的字优先，未改处用 OpenCC 补；简→繁时裸「干」守卫不转（`guardDry`）；三方长度不一致退回短语结果。
2. 只有短语表 → `wmPhraseConvert` L5500：按首字最长短语（2–4 字）最长优先整段替换，短语命中不再过单字表；其余字过内置单字表。
3. 只有 OpenCC → `OpenCC.Converter({from:"cn",to:"tw"})` / `({from:"tw",to:"cn"})`（`wmEnsureOpenCC` L5426 按需加载 `vendor/opencc-full.js`）。
4. 都没有 → 内置字表 `WM_ST_PAIRS` L5417（简繁字对数组，含大量同字对、建表时跳过同字）逐字映射 `wmMapConvert` L5422；界面提示「已用内置字表转换，部分多音字可能不准」。
- 短语表 `wmEnsurePhraseTable` L5475：按需加载 `s2t-phrases.js`（`window.WM_S2T_PHRASES`，键值等长 2–4 字），2 秒超时/失败 resolve false 不阻塞。
- 自动转简（仅搜索候选）：`wmLooksTraditional` L5540 转简后差异字数 ≥2 才算繁体；`wmMaybeToSimplified` L5549 像繁体才整体转简。校对步手动转换不走此判定，用户点哪个方向转哪个。
- 示例：`祢的愛何等長闊高深` 转简 → `祢的爱何等长阔高深`（「祢」不在字表/短语表时保留，示例未实机验证）。

### 1.14 搜索候选文本过滤（只作用于网上候选，不作用于谱面原文）

- `wmFilterCandidateText(text, url)` L5575：先强制去括号拼音（`always=true`），逐行过滤杂项行，空行保留。
- `wmIsJunkLine(line, host)` L5560：空行算杂项（但上层先保留空行）；段落名行保留；强杂项词命中即删 `WM_JUNK_STRONG` L5554（扫一扫/立即安装/安卓版/苹果版/android/ios/客户端/帮助中心/意见反馈/copyright/©/all rights reserved/版权所有/版权声明/添砖加瓦/在线试听/免费试听/点击下载/app下载/下载app/扫码下载/安装app/ICP备/公网安备/备案号）；弱杂项整行匹配 `WM_JUNK_WEAK` L5555（首页/登录/注册/搜索/菜单/上一页…、关于我们/联系我们/用户协议…、下载/试听/播放/收藏/分享…、行首 `词|曲|编曲|演唱|歌手|专辑|发行|出品|制作|监制|录音|混音|母带|OP|SP|ISRC` + 冒号）；含候选站 host 的行删；长 ≤60 且含域名（com/cn/net/org/cc/ai/io/tw/hk/me/app）且汉字 ≤10 删；纯分隔装饰行 `^[-=_~*#|/\\\s·…]+$` 删。
- `wmParseCandidateText(text, url)` L5641：解 HTML 实体 → 杂项过滤 → 繁体转简 → 分段；段落名认 `[X]`/``/`(X)` 整行（1–24 字）或 `isLabelLine` 或 `verse|chorus|bridge|intro|outro|refrain|pre-chorus` + 可选数字 + 冒号整行；空行丢弃（不分段）。
- 候选进结果框前另有 `\n{3,}` 折叠与首尾空行去除（L9625）。

### 1.15 语义建议（错字）

- `index.html` 内只有 UI 与调用：`renderSemantic` L16139 调外部 `window.SemanticCheck.checkLines(lines)`，返回 `[{line, orig, suggestion, reason}]`；只标建议不自动改，用户点「接受」才替换该行（且校验该行仍等于 orig）、「忽略」按 `行号::原行` 记入内存 `semanticIgnored`、「全部接受」逐条同理。组件未加载时提示重开工具。
- 判定规则本体在 `app/semantic-check.js` + `vendor/semantic-wordlist.js`（L2015–2016 引入），**不在本次实读文件内，未核实**（见 §5）。

---

## 2. 歌库 JSON 完整字段表

### 2.1 库对象（本机存储形态）

`libEmptyLibrary()` L17866；`LIB_VERSION = 2` L17860。

| 字段 | 类型 | 默认值 | 来源行 |
|---|---|---|---|
| `version` | number | `2`（`LIB_VERSION`） | L17860、17866 |
| `categories` | string[]（分类名扁平表，由树派生） | `[]` | L17866；同步 `libSyncFlatCategories` L20020 |
| `categoryTree` | CategoryNode[]（见 §2.3） | `[]` | L17866 |
| `songs` | Song[]（见 §2.2） | `[]` | L17866 |

注释 L17855–17856 的旧数据模型只写了 `{version, categories, songs}`，`categoryTree` 是后加字段，空库与归一化都带它。

### 2.2 歌曲对象 Song

基础字段由 `libCleanSong(raw)` L17878 清洗产出；`themes`/`titlePage`/`titleStyles` 由后加的包装层在运行时重写 `libCleanSong`/`libUpsertSong` 注入（L24568、L25179），**不在基础函数里**，Qt 版必须一并实现否则丢字段。

| 字段 | 类型 | 默认/清洗规则 | 来源行 |
|---|---|---|---|
| `id` | string | `String(raw.id).trim()`；空 → 整首无效返回 null。新歌 id `libNewSongId()` L18235：`"song"+Date.now().toString(36)+随机6位36进制` | L17880–17882、18235 |
| `title` | string | trim；空 → 整首无效 | L17881–17882 |
| `artist` | string | trim，缺省 `""` | L17887 |
| `lyrics` | string | `String(raw.lyrics)`，**不 trim**（保留空行分段/段落名行），null/undefined → `""` | L17888、17867 |
| `categories` | string[] | 本机形态存**分类 id** 数组；清洗：逐项转字符串 trim、去空、去重（保序）；非数组 → `[]`。归一化/导入时把分类名映射为 id（见 §2.4） | L17868–17876、17889 |
| `updatedAt` | number（毫秒时间戳） | `Number(raw.updatedAt)`，有限且 >0 才保留，否则 `0` | L17883、17890 |
| `themes` | `{page:number, themeId:string, themeName:string}[]` | 包装层恒写（老记录补 `[]`）。清洗 `trilnagCleanThemes` L24518：非数组/空 → `[]`；逐项须对象、`themeId` trim 非空、`page` 有限 ≥0 取整；按 `page:themeId` 去重；`themeName` 缺省用 themeId；按 page 升序。保存时若 draft 未带 themes，自动捕获当前文档各页主题 `trilnagCaptureDocThemes` L24538（歌名页取 `titleThemeSel`、其余页取 slide.theme，page=页序） | L24518–24536、24568–24573、24577–24590 |
| `titlePage` | `{trans,py,lang,showTr,showPy}` 或**字段缺失** | `tpCleanTitlePage` L25106：非对象 → null；`trans/py/lang` 转字符串缺省 `""`；`trans` 与 `py` 都空 → null（不存字段）；`showTr/showPy` 仅 `===false` 为 false、否则 true。保存时 draft 未定义则捕获当前歌名页 `tpCaptureTitlePage` L25114（歌名须与当前一致否则 null）；清洗后 null 则**删除字段**（老记录保持无字段） | L25106–25120、25179–25188、25192–25216 |
| `titleStyles` | `{para?,trPara?,units?}` 或**字段缺失** | `tpCleanTitleStyles` L25130：非对象/数组 → null；`para`（歌名/歌手/拼音共用段落样式）、`trPara`（译文段落样式）为对象时 JSON 深拷贝保留（内部字段不清洗，**形状未核实**见 §5）；`units` 只保留四个键 `title:0`（歌名）、`title:1`（歌手）、`title:2:tr:0`（译文）、`title:3:py`（拼音）的数组值；三者全空 → null 不存字段。捕获 `tpCaptureTitleStyles` L25147 从 `state.secStyles["title"]`、`state.secLangStyles["title:0"]`、`state.lineStyles[四键]` 取 | L25121–25164、25185–25216 |

保存路径：`libSaveCurrent()` L18238 从界面取 `title/artist/lyrics`（歌名歌手 trim、歌词原文），draft 另带 `now: Date.now()`、`id: libNewSongId()`（draft 的 `now/id` 不是歌曲字段）；`libUpsertSong(songs, draft)` L17970：同歌名+同歌手（trim 后小写相等，`libSameSong` L17966）视为同一首 → 更新歌词与 `updatedAt=draft.now`、保留原 id 与原 categories（themes/titlePage/titleStyles 由包装层覆盖为当前值）；否则新建 `categories:[]`。歌名为空拒绝保存。

载入路径：`libLoadSong(id)` L18254 回填歌名/歌手/歌词，包装层 L25222 再回填 titlePage/titleStyles 到 state；`resetLocalPageSettings()` + `newSongSettingsApply()`（逐页设置不随歌走，见 §4 注）。

### 2.3 分类 CategoryNode

`libCleanTree(raw)` L18031 清洗产出，递归：

| 字段 | 类型 | 默认/清洗规则 | 来源行 |
|---|---|---|---|
| `id` | string | trim；空则新生成 `libTreeNewId()` L19842：`"cat"+Date.now().toString(36)+随机6位` | L18036、19842 |
| `name` | string | trim；空 → 整节点丢弃；同级同名（小写比较）只保留第一个 | L18035、18040–18042 |
| `children` | CategoryNode[] | 递归清洗，缺省 `[]` | L18039 |

分类操作规则：新建 `libTreeAddNode` L19901（同级同名拒绝、父不存在拒绝）；改名 `libTreeRenameNode` L19916（同级重名拒绝）；删除 `libTreeDeleteNode` L19929（该分类及子分类里还有歌则拒绝删除，歌不自动移出）；合并导入树 `libMergeTree` L19945（同级同名合并、id 冲突时换新 id 并记 idMap）；旧扁平分类名迁移 `libMigrateFlatToTree` L19885（逐名建顶层节点、同名去重）。歌曲的分类归属只存 id，筛选含子分类（`libFilterByCategory` L17956 用子树 id 集）；搜索可按分类名/路径命中整棵子树（`libSearchSongs` L17940，另匹配 title/lyrics 子串，小写比较；简繁变体搜索是后加层，未逐行核实见 §5）。

### 2.4 导出/导入 JSON（文件形态）

导出 `libSerializeLibrary(lib, now)` L17893，文件名 `歌库.json`（L18314），`JSON.stringify(payload, null, 2)`：

| 字段 | 类型 | 值 | 来源行 |
|---|---|---|---|
| `version` | number | `2` | L17900 |
| `exportedAt` | string（ISO 时间） | `new Date(now||Date.now()).toISOString()` | L17901 |
| `categoryTree` | CategoryNode[] | 原样 | L17902 |
| `categories` | string[] | 分类名扁平表原样 | L17903 |
| `songs` | Song[] | 原样（含 themes/titlePage/titleStyles，若有） | L17904 |
| `shareManifest` | `{count:number, songs:{title,artist,updatedAt}[], forwardNote:object}` | 分享清单；`forwardNote` 取 UI 文案 `ssShareCopyright3` 多语对象，缺省 `{"zh-CN":"公开链接一经转发即难以收回。"}` | L17895–17905 |

导入 `libParseImport(text)` L17909 校验：JSON 解析失败/顶层非对象/数组 → 报错；`version` 须为有限 number、`<1` 无效、`>2` 拒绝（比本工具新）；`songs` 须为数组；逐首 `libCleanSong`（含包装层字段），无效计数 `invalid` 忽略；`categoryTree` 是数组则清洗，否则由 `categories` 名表迁移建树；歌曲 `categories` 逐项：已是树中 id 保留，是分类名映射为 id，未知名字自动在顶层新建分类节点。合并 `libImportFile` L18317：先合并分类树（idMap 重映射歌曲分类），再 `libMergeById` L17989 按 id 合并（已有 id 跳过、不覆盖）。

本机归一化 `libNormalizeLibrary(raw)` L18004 与导入同口径（清洗歌曲、建树、分类名→id、回填扁平 `categories`），读存储时必走。

### 2.5 存储位置（歌库）

| 位置 | 键 | 内容 | 来源行 |
|---|---|---|---|
| IndexedDB（优先） | 库名 `tq-song-library`、store `kv`、键 `library`，版本 1 | 整个库对象（结构化克隆，非 JSON 字符串） | L17862–17864、18051–18084 |
| localStorage（回退） | `tqSongLibrary` | `JSON.stringify(libData)` | L17861、18085–18093 |

`libPersist()` L18099：后端为 local 直接写 localStorage；IDB 写失败则切 local 并提示。`libLoadLibrary()` L18107：先读 IDB，为空且 localStorage 有旧数据则迁移进 IDB；IDB 不可用回退 localStorage 并提示清除浏览器数据会丢失。

### 2.6 同步/分享形态（GitHub 同步与去重，非本机字段）

- 单歌文件 `ssSongFileObj(song)` L26472：`{id,title,artist,lyrics,categories,updatedAt,themes}` + 可选 `titleStyles/titlePage`；其中 `categories` 是**分类名**数组（`ssCatNamesForSong` L26448 把 id 换名），与本机 id 形态不同。远端读回 `ssSongFromRemote` L26485 把分类名换回 id（未知名字新建顶层分类）、themes 非数组补 `[]`、titleStyles/titlePage 清洗后才带。
- 同步索引条目（写索引时构造，L26575/26587/26595）：`{id,title,artist,lyrHash,categories(名),updatedAt,sha,lastDevice}`；`lastDevice` 为 `"desktop"`/`"web"`（`ssDeviceName` L26248）。
- 歌词去重哈希 `ssLyrHash` L26225：先 `ssNormLyrics` L26210 正规化（统一换行、逐行 trim、连续空行折一、去首尾空行），空歌词返回 null 不参与去重；FNV-1a + djb2 双 32 位拼 16 位十六进制。歌名歌手不参与判定。

---

## 3. 设置预设字段（`SETTINGS_FIELDS` 白名单）

预设只存全局设置，不含逐页指定/逐段样式/zoom/exportFormat（注释 L9923–9926）。白名单 `SETTINGS_FIELDS` L9927 共 67 个字段，快照 `snapshotSettings()` L9955、应用 `applySettingsSnapshot()` L9956（只应用快照中存在的字段）、默认值 `defaultSettings()` L9934。预设对象 `{id, name, settings, savedAt}`（L9989，id=`"p"+Date.now()+随机`），存 §4 的 `tqSettingsPresets`。

| 字段 | 类型 | 默认值 | 字段 | 类型 | 默认值 |
|---|---|---|---|---|---|
| `perSlide` | number | 2 | `shapeSides` | number | 6 |
| `pageBy` | string | `"lines"` | `shapeW` | number\|null | null |
| `maxChars` | number | 24 | `shapeH` | number\|null | null |
| `mode` | string | `"section"` | `revealMode` | string | `"none"` |
| `labelAsTag` | boolean | true | `bold` | boolean | true |
| `fontKey` | string | `"yahei"` | `italic` | boolean | false |
| `fontScale` | number | 1 | `align` | string | `"center"` |
| `fontPt` | number | 60 | `textColor` | string | `"#ffffff"` |
| `lineHeight` | number | 1 | `canvasSize` | string | `"1920x1080"` |
| `lineSpacingPct` | number | 100 | `textGradOn` | boolean | false |
| `paraSpacing` | number | 0 | `textGradFrom` | string | `"#00ff00"` |
| `charSpacing` | number | 0 | `textGradTo` | string | `"#ff0000"` |
| `marginL/T/R/B` | number | 0 | `textGradAngle` | number | 298 |
| `strokeOn` | boolean | false | `textTransform` | number | 0 |
| `strokeWidth` | number | 7 | `titleSlideOn` | boolean | true |
| `strokeColor` | string | `"#000000"` | `titleFontKey` | string | `"yahei"` |
| `shadowOn` | boolean | false | `titlePt` | number | 72 |
| `shadowAngle` | number | 315 | `titleColor` | string | `"#ffffff"` |
| `shadowOffset` | number | 5 | `titleBold` | boolean | true |
| `shadowRadius` | number | 5 | `titleItalic` | boolean | false |
| `shadowOpacity` | number | 0.75 | `titleAlign` | string | `"center"` |
| `shadowColor` | string | `"#000000"` | `labelColors` | object | `{}` |
| `strokeStyle` | number | 0 | `labelHotKeys` | object | `{}` |
| `shapeKind` | string | `"none"` | `useTranslate` | boolean | false |
| `shapeFill` | string | `"#000000"` | `usePinyin` | boolean | false |
| `shapeFillAlpha` | number | 0.5 | `transLangs` | `{code,name}[]` | `[{code:"en",name:"英语 English"}]` |
| `shapeStrokeOn` | boolean | true | `pyStyle` | string | `"below"` |
| `shapeStrokeW` | number | 3 | `pyTone` | string | `"none"` |
| `shapeStrokeColor` | string | `"#ffffff"` | `targetPlatform` | string | `"windows"` |
| `shapePos` | string | `"text"` | `nxSizeMode` | string | `"ratio"` |
| `shapeRound` | number | 0.2 | `nxRatioA`/`nxRatioB` | number | 1 / 1 |
| | | | `nxSizePt` | number\|null | null |

字段顺序以 L9927 原文为准（`nx*` 四字段在白名单末尾、默认值在 L9938）。`state` 运行时还有白名单外字段（slides/secStyles/lineStyles 等），不进预设，本文不展开。

---

## 4. localStorage 设置键完整表

grep `localStorage` 共 102 处命中；键来自三类：`*_KEY` 常量、字面量、`storageKey`/`ssLsGet|ssLsSet` 封装（L26184–26185）。下表按用途分组，值形态/默认值抄自读写代码。**密钥类只记键名不记值。**

### 4.1 界面与通用设置

| 键 | 值形态 | 默认（未存时） | 定义/读写行 |
|---|---|---|---|
| `tqUiLang` | string，五语之一 `zh-CN/zh-TW/en/ja/ko` | 非法/未存 → `zh-CN` | `UI_LANG_KEY` L18451；读 L19312–19316；写 L19336 |
| `tqTitleSlideOn` | `"1"`/`"0"` | 未存 → 开（true）；存过以存值为准 | `TITLE_SLIDE_ON_KEY` L9743；L9744–9756 |
| `tqAiFirst` | `"1"`/`"0"` | 未存/非 `"0"` → 开 | 读 L19651、22394；写 L22395 |
| `lyricBlockedSkipNext` | `"list"`/`"auto"` | `list` | `WM_BLOCKED_SKIP_NEXT_KEY` L6312；L6313–6314 |
| `tqNextLineOn` | `"1"`/`"0"` | 关 | `NX_ON_KEY` L29721；读 L29726；写 L30255 |

设置分享白名单 `ssExtSettingsWhitelist()` L28390 只允许导出/导入三键：`tqUiLang`、`tqTitleSlideOn`、`tqAiFirst`（校验：语言须五语之一，另两键须 `"1"`/`"0"`，L28406–28419）。

### 4.2 设置预设

| 键 | 值形态 | 默认 | 定义/读写行 |
|---|---|---|---|
| `tqSettingsPresets` | JSON 数组 `[{id,name,settings(§3),savedAt}]` | `[]` | `TQ_PRESETS_KEY` L9928；读 L9957 写 L9958 |
| `tqReusePrevSettings` | `"1"`/`"0"` 换新歌沿用上一首设置 | `"0"`（不沿用） | `TQ_REUSE_KEY` L9929；L10041、10176、10196 |
| `tqNewSongPreset` | string 预设 id，`""`=默认设置 | `""` | `TQ_NEWSONG_PRESET_KEY` L9930；L9961、9984 起多处 |

### 4.3 歌库与同步

| 键 | 值形态 | 默认 | 定义/读写行 |
|---|---|---|---|
| `tqSongLibrary` | JSON 库对象（§2.1），IDB 不可用时回退 | 无（空库） | `LIB_LS_KEY` L17861；L18085–18093 |
| `ssGhOwner` / `ssGhRepo` | string GitHub 同步仓库 | `""` | 读 L26188–26189；写 L26196–26197 |
| `ssGhPat` | string 密钥（只记键名） | `""` | L26190、26198 |
| `ssGhConsent` | `"1"`=已同意同步 | 未同意 | L26191、26335 |
| `ssGhLastSync` | string 毫秒时间戳 | `0` | L26192、26609、26690 |
| `ssCentralConsent` | `"1"`=已同意中央库 | 未同意 | L26906、26918、26946 |

断开同步 `ssGhClearAll` L26200–26203 删除上述五个 `ssGh*` 键（`ssLsSet(k,null)` 即 removeItem）。

### 4.4 样式/主题/布局（逐页状态，载入新歌时清）

| 键 | 值形态 | 默认 | 定义/读写行 |
|---|---|---|---|
| `tqImportedThemes` | JSON 数组，导入主题对象；读时校验每项 `id/fontName/color` 为 string、`size` 为 number、`shadow` 为 object，其余字段原样保留（形状见 §5） | `[]` | `IMP_THEME_KEY` L9818；读 L9820–9831 写 L9833 |
| `tqThemeAssign` | JSON `{version:1, title:歌名页主题id\|null, map:{"段号:块号":主题id}}` | `{version:1,title:null,map:{}}` | `THEME_ASSIGN_KEY` L9872；L9874–9891 |
| `tqStyleTemplates` | JSON 数组 `[{id,name,style:{font,size,color,bold,italic,align,lh,strokeW,strokeColor,shadow}}]`，style 各字段可为 null | `[]` | `TPL_STORAGE_KEY` L17157；L17160–17206 |
| `tqSlideLayouts17` | JSON object，键为 `title`/themeKey/`idx:N`/`imp:主题id`/`impdoc:…`，值为逐页排版布局（内部形状未核实，见 §5） | `{}` | `TQ17_LAYOUT_KEY` L20552；L20554–20590 |
| `tqNextCustom` | JSON object map（下一句自定义文本，按页/主题键） | `{}` | `NX_CUSTOM_KEY` L29722；`nxLoadMap/nxSaveMap` L29728–29729 |
| `tqNextStyle` | JSON object map，键=主题 id（无主题 `__default__`），值=下一句样式 | `{}` | `NX_STYLE_KEY` L29724；注释 L29715 |
| `tqNextPos` | JSON object map，键=themeKey，值=下一句位置 | `{}` | `NX_POS_KEY` L29723；注释 L29716 |

`resetLocalPageSettings()` L9917 载入新歌/应用预设时清：`tqThemeAssign` 的 map/title、`tqSlideLayouts17`、`tqNextStyle/tqNextCustom/tqNextPos`，及内存 `state.secStyles/secLangStyles/lineStyles/prevLineTexts`。`tqNextLineOn` 不在此清（开关保留）。

### 4.5 字体

| 键 | 值形态 | 默认 | 定义/读写行 |
|---|---|---|---|
| `tqFontCache` | JSON string[] 设备字体族名缓存 | 无缓存用内置字体表 | `FONT_CACHE_KEY` L10447；写 L10463 读 L10481 |
| `tqChurchFonts` | 纯文本，一行一个字体名（非 JSON） | 未存 → `Microsoft YaHei/SimHei/SimSun/KaiTi/Arial` 五个；存了空文本 → 空清单 | `FW_CHURCH_FONTS_KEY` L17700；L17716–17727 |

### 4.6 预览背景与演示窗

| 键 | 值形态 | 默认 | 定义/读写行 |
|---|---|---|---|
| `tqPreviewBg` | string JPEG dataURL（预览图片背景，不进导出） | 无 | `PVBG_KEY` L2169；L2181–2337 |
| `tqVideoBg` | JSON `{name,size,type,path,poster}`（path 仅桌面版有） | 无（null） | `PVBG_VIDEO_KEY` L2359；L2375–2390 |
| `tqDemoOutput` | JSON `{displayId,label,bounds,fullscreen,remember,configured}` | `{displayId:"",label:"",bounds:null,fullscreen:true,remember:false,configured:false}` | `DEMO_OUTPUT_KEY` L16613；L16623–16627 |
| `tqDemoPayload` | JSON `{pages,start,slides,settings,videoUrl}` 演示窗一次性载荷，读后即删 | 无 | `DEMO_PAYLOAD_KEY` L16614；写 L16755、16772；读删 L16795 |

### 4.7 导出文件夹

| 键 | 值形态 | 默认 | 定义/读写行 |
|---|---|---|---|
| `tqExportFolderPath` | string 桌面版导出文件夹路径 | `""` | `EB_FOLDER_KEY` L22660；L23231–23235 |
| `tqExportFolderName` | string 网页版目录名（句柄本身存 IndexedDB，见下） | 无 | `EB_FOLDER_NAME_KEY` L22661；L23237–23238 |

IndexedDB 另有：库 `tq-export-folder`（版本 1）、store `kv`、键 `dir` 存网页版目录句柄（L23240–23280）；歌库 IDB 见 §2.5。

### 4.8 账号/密钥/授权（只记键名）

| 键 | 用途 | 定义/读写行 |
|---|---|---|
| `lyricCloudToken` | Gemini API 密钥（无后缀） | `storageKey` L2874、19610 |
| `lyricCloudToken.openai` / `.claude` / `.zhipu` / `.qwen` / `.siliconflow` / `.deepseek` / `.kimi` / `.doubao` | 各 AI 提供方密钥 | L19612–19626（zhipu/qwen/siliconflow 另见 L2875–2877） |
| `lyricMxKey` | Musixmatch 密钥 | L7573–7574 |
| `lyricAuth` | JSON object，host → 授权时间戳（只记已授权，不存账号密码） | L6298–6305 |
| `ssGhPat` | GitHub 同步 PAT（见 §4.3） | L26190 |

密钥读写另有内存镜像 `cloudTokenMem`（L2907、2978、2990、19657、19664），localStorage 写失败时靠内存。删除密钥即 removeItem 对应键（L2992–2993、19663、7574）。

### 4.9 反馈与日志

| 键 | 值形态 | 默认 | 定义/读写行 |
|---|---|---|---|
| `fbkMyList` | JSON 数组，我的反馈编号与本地元数据（不存正文/截图；条目形状未核实见 §5） | `[]` | `FBK_LS_KEY` L30714；L30933–30943 |
| `fbkPendingV1` | JSON 数组，待提交反馈 | `[]` | `FBK_PENDING_KEY` L31214；L31218–31222 |
| `fbkLastKnownV1` | JSON object，反馈状态回执缓存 | `{}` | `FBK_LAST_KNOWN_KEY` L31215；L31350–31354 |
| `ppLogV1` | JSON 数组运行日志（不含密钥/歌词正文/搜索词；超 100 条时砍半保存） | `[]` | `LOG_KEY` L30947；L30952–30966 |

### 4.10 找不到的键（明确结论）

- 六个清理开关（`optNotation` 等）**不持久化**：localStorage 里找不到对应键。
- `sessionStorage` 全文 0 命中。
- 当前歌词/歌名/歌手、拆页与字体等 `state` 全局设置**不整包持久化**：只通过预设（§3）+ 上表零散键保存；刷新后回默认值（除 `tqTitleSlideOn`、`tqUiLang` 等已存键）。
- 动态拼键只有 `lyricCloudToken.<provider>` 一类（provider 枚举见 §4.8）；其余均为固定键。`ssExtApplySettings` L28424 按白名单键写入，无新键。

---

## 5. 未核实 / 找不到清单

1. 示例输入输出均为按代码构造，**未实机/未运行函数验证**；阈值与正则为实读原文。
2. 语义建议判定规则在 `app/semantic-check.js`、`vendor/semantic-wordlist.js`，不在 `index.html` 内，未读。
3. `LABEL_RE`（L10655）与 `markerClass`（L4303）两套标记词表未逐词 diff；已知差异见 §1.8，Qt 版应直接抄两处原文，不要合并成一套。
4. `PINYIN_SYLLABLES` 音节表未逐个计数/抄录（L3936 一行长表），Qt 版应整表搬运。
5. `WM_ST_PAIRS` 内置简繁字表未逐字抄录（L5417），且含同字对与疑似错位对（如「发髮/发發」并存），建表后写覆盖先写；Qt 版若搬运须连同建表逻辑一起搬，未核实其实际转换质量。
6. `titleStyles.para/trPara/units[]` 内部样式字段形状、`tqImportedThemes` 条目完整字段、`tqSlideLayouts17` 布局值形状、`tqNextCustom/Style/Pos` 值形状、`fbkMyList/fbkPendingV1/ppLogV1` 条目形状：只核实到外层容器与读写校验，内层未逐字段展开。
7. 歌库搜索的简繁变体命中（后加层，L18356 起注释）未逐行核实；`libSearchSongs` 本体只有小写子串匹配。
8. Electron 主进程/preload（`main.js`、`preload.js`）的落盘设置不在本次范围，未读；本文「文件存储」仅指歌库导出 JSON 与同步单歌文件形态。
9. 后加包装层是否还有其他重写 `libCleanSong/libUpsertSong/libLoadSong` 的注入点：grep `libCleanSong =` 只找到 themes（L24568）与 titlePage/titleStyles（L25179）两处；`libSaveCurrent` 包装（L23419，文件夹导出相关）未展开。
