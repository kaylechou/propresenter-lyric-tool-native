# 搜索结果页样本（构造样本，非联网抓取）

2026-12-16 为 Qt 版搜索解析对齐构造。**未联网抓取真实页面**：结构依据
Electron 客户端解析器（`files/desktop-lyric-tool/app/index.html` 的
`wmParseDDGHtml` / `wmParseGoogleHtml` / `wmBlockedPageInfo`）与备用线路
中转解析器（`files/lyric-search-relay/worker.js` 的 `parseBing` /
`parseBaidu` / `looksBlocked`）实读的标记，以及各引擎结果页的已知
DOM 结构（类名/层级）手工构造；标题、摘要、链接均为虚构示例
（example 域名），不含真实歌词站内容。真实页面结构可能已变化，
须联网实测后才能确认（见 ../../../docs/SEARCH_ALIGN.md 未核实项）。

| 文件 | 构造依据 |
|---|---|
| `bing_results.html` | `ol#b_results > li.b_algo > h2>a` + `div.b_attribution>cite` + `div.b_caption>p`；含 `li.b_ad` 广告块、无标题链接块、重复 URL、`class="b_algo b_algoBorder"` 变体 |
| `bing_blocked.html` | 中转 `looksBlocked` 的 `challenge.aspx` + 验证码组合信号 |
| `bing_empty.html` | 无 `b_algo` 的空壳/无结果页（中转注释的 15KB 空壳形态） |
| `duckduckgo_results.html` | html.duckduckgo.com 的 `div.result > h2.result__title>a.result__a`（`uddg=` 跳转）+ `a.result__snippet`；含直链、非 http 跳转、实体 |
| `duckduckgo_blocked.html` | 中转 DDG 拦截信号 `anomaly`（异常流量页） |
| `duckduckgo_empty.html` | `div.no-results` 无结果页 |
| `baidu_results.html` | `div.result.c-container > h3.t>a`（`baidu.com/link?url=` 跳转）+ `div.c-abstract`；含一条无 `c-abstract` 的结果（验证中转按下标配摘要的错位行为） |
| `baidu_captcha.html` | 百度安全验证页（`百度安全验证` 硬信号） |
| `baidu_empty.html` | 无 `h3>a` 结果的页面 |
| `google_results.html` | `div#search div.g > a[href^='/url?q=']>h3` + `div.VwiC3b`/`div.IsZvec` 摘要；含重复 URL、站内链接、无 h3、直链（非 `/url?q=`） |
| `google_fallback.html` | 无 `div.g` 时 `#search` 内 `/url?q=http` 通用回落（Electron 备选路径） |
| `google_blocked.html` | `enablejs` 拦截页（Electron 注释的纯 fetch 常见回包） |
| `google_no_results.html` | 未找到相关结果页（干净 0 条，非拦截） |
| `junk_results.html` | 批3-C 垃圾过滤：Bing 结果混百度首页/汉典单字/歌词合集/正常歌词页/视频页 |
| `body_polluted.html` | 批3-C 正文去污染：歌词容器 + 导航/侧栏相关/评论/页脚 + 裸 captcha 脚本词 |
| `body_no_container.html` | 批3-C 正文去污染：无容器整页，歌名定位 + 相关/评论尾部截断 |
| `extra_lrclib_mixed.json` | 批3-C 额外来源相关性：LRCLIB 回错歌+对歌，错歌须过滤 |
| `extra_central_list.json` | 批3-C 额外来源相关性：中央库列表错歌+对歌，取正文前过滤 |
