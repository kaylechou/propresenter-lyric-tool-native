# jksearch-hono 搜索网页应用（升级版已部署）

普通搜索网页应用：收到请求才去四引擎查歌词搜索结果并返回链接，
不做通用转发、不做监控。现部署版（2026-12-16 实测）只有
`GET /health`、`GET /egress`、`GET /search-check?q=`（只回引擎
状态元数据）。本目录是升级源：`/search-check` 在原字段基础上
增加每引擎 `links:[{title,url,snippet}]`，Qt 客户端已兼容两种
响应（无 links 时确认引擎可达后直连重试一次，有 links 直接采信）。

2026-12-17 已部署 jksearch-hono（部署 #7）：两首歌实测 Bing/DDG
links 各 10 条非空（Google 0、百度验证码）。Bing 只认 b_algo 块内
h2 标题链接并解码 ck/a 的 u=a1 参数，DDG 认 result__a 任意属性序。
