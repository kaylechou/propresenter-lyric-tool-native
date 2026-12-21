# DECISIONS — Qt 版用户决策清单

> 汇总于 2026-12-16。来源：RELEASE_CHECKLIST.md 待决定项 +
> ARCHITECTURE.md §4 待补、§8 耦合清单（C1–C11 及 C3 评估）。
> 用法：已决定项只留依据备查；未决定项逐项拍板即可，
> 「建议」只是建议，不拍板不执行。真机验证包见 VERIFY_PACKAGE.md。

## 已决定（备查，不用再拍）

| # | 事项 | 决定与依据 |
|---|---|---|
| A1 | 仓库名 | `kaylechou/propresenter-lyric-tool-native`（公开仓）。2026-12-16 用户批准建仓并已推送，推送前查密钥/隐私通过、远端逐字节核对一致（RELEASE_CHECKLIST §1）。 |
| A2 | 仓库形态 | 独立仓，qt-native/ 即仓库根，不并入 Electron 仓库 `propresenter-lyric-tool`（同上）。 |
| A3 | ocr/ 是否入仓 | 不入仓。ocr/ 由 CI 生成、已 gitignore；tesseract 本体与语言包不进仓库（RELEASE_CHECKLIST §5）。 |
| A4 | 生成脚本入仓 | 已入仓。s2t 生成器 tools/gen_wm_st_pairs.py、i18n 生成器迁 tools/gen/，全链重跑数据字节不变（ARCHITECTURE §8-C7，补丁 C7）。 |
| A5 | tesseract 来源/版本 | 已定版：tesseract 5.5.3、leptonica 1.87.0、tessdata_fast 钉 commit 8741641…，语言包 chi_sim + eng，LICENSE 随包；CI 接线双绿（run 49770991743，包内副本真 OCR 读 HELLO）。扩包与否见未决 4。 |
| A6 | 反馈渠道 | GitHub Issues（本仓库）：app 内对话框组装预填 URL、浏览器确认提交，app 内无 token、联系方式不进公开页（[services] 2026-12-16）。真机打开形态待确认，不依赖发版渠道决定。 |
| A7 | 设置数据版本化 | 已落地：snapshot/预设/样式模板加 `tqQtVersion: 1`（Qt 前缀键，不污染 Electron 67 字段白名单），未来版拒绝/逐项跳过（ARCHITECTURE §4，补丁 A）。原 §4 待补项 1 已关闭。 |
| A8 | 耦合 C1/C2/C4/C6 | 已落地（补丁 A）：theme 不再反向依赖导出层、search 统一调 library_ops 简繁、json.hpp 独立、布局基准常量单一来源。 |
| A9 | 耦合 C3 分文件 | 已落地（补丁 C）：mainwindow 外壳 176L + 9 模块/i18n/settings 共 12 个 .cpp。页面类拆分与否见未决 7。 |
| A11 | 首发版本号 | 0.1.0 测试版 pre-release（用户 2026-12-16 决定）；D3 正式号段待用户另定，发版说明已注明。 |
| A12 | 首发时机 | Phase 0–5 全部完成即发 0.1.0 pre-release（用户 2026-12-16 决定），真机项在说明中如实标待验。 |
| A13 | 使用说明四语 | 已补齐：zh-TW/en/ja/ko 与 zh-CN 章节一一对应（各 18 标题/107 要点，机器翻译自查、未经母语校对），拆 USER_GUIDE.<lang>.md。 |
| A14 | 仓库改名计划（后续） | Qt 版确定可用后：本仓库去掉 native（改名）、网页版仓库名后加「网页嵌入版」标识；现在不改名（2026-12-16 用户定）。改名时同步更新检查/反馈/Release 链接与 app 内仓库地址，并核对 GitHub 旧链接重定向。Qt 为主线，Electron/网页版仅作功能补缺参考。 |
| A15 | 正式版本号 1.0.0 | 2026-12-17 用户决定升 1.0.0 正式版（取代 A11 的 D3 待定；0.1.x–0.4.0 pre-release 号段结束）。版本号单一来源根 CMakeLists.txt，关于/更新检查/产物名/Mac bundle 由此注入；发版说明 release-notes/RELEASE_NOTES_1.0.0.md。真机未验项在说明中如实标，不因 1.0.0 假装已验。 |
| A16 | 分发渠道 | GitHub Releases 为准 + file.pluwen.com 第 9 分享镜像（用户手动上传，清单 PLUWEN_UPLOAD_1.0.0.md：先同步新包验过再删旧版，传完通知助手核对）+ TG 每件只发一份、只 push 不 dispatch。更新检查只认 GitHub，pluwen 只是下载镜像。原未决 3 关闭。 |
| A17 | 未签名维持 | 不购证书（原未决 16 关闭）：Win SmartScreen「更多信息→仍要运行」、Mac 右键打开/提示已损坏 `xattr -cr` 后右键打开，写清在 release-notes/RELEASE_NOTES_1.0.0.md、README、使用说明与关于对话框。 |
| A18 | 仓库改名后续 | 见 A14 并细化：Qt 版确定可用后本仓库去掉 native、网页版仓库名后加「网页嵌入版」标识；现在不改名。改名时同步：app 内更新检查/反馈/关于的仓库地址、README/说明链接、Release 链接，核对 GitHub 旧链接重定向是否覆盖 Releases 附件与 Issues；改名与发版不要同日做，先发版验稳再改名。 |
| A19 | 1.0.0 功能补齐项 | 五语回退链复刻 Electron（请求语→en→zh-CN→key）、液态玻璃真模糊（QGraphicsBlurEffect+半透明 chrome 层）、.pro timeline/arrangement 写出与导入（实读 presentation.proto 与 21.4.2 样件字段）纳入 1.0.0。 |
| A20 | 主线定位 | Qt 版为主要版本，Electron/网页嵌入版仅作功能补缺对照参考；软件显示名统一 Pro Pages tool，仓库名暂保留 native（改名见 A18）。 |
| A21 | 文件 CDN / 更新选线（2026-12-17 用户追加） | 选线定案：GitHub Releases 主 → Enzonic 备用镜像 → pluwen 手动镜像 → 备用模板；Enzonic 用量 80/90/95% 提醒、>=100% 自动跳过镜像切其它线路。镜像 URL 走配置（setter/env `LYRICTOOL_ENZONIC_MIRROR_URL`/QSettings `tqQtEnzonicMirrorUrl`，模板 `{name}`/`%1`/`{url}`、`/download` 单包端点、或基址拼 `/download/<附件名>`）；2026-12-17 占位应用部署 jksearch-express 实测 `/download/<附件名>`（带扩展名）与 `/usage-summary` 路由通后，默认值写为 `https://jksearch-express.enzonic.dev`（配置 `off` 关闭）；1.0.0 三件包随发版重部署进镜像并下载 sha256 核对，旧版随重部署删除。对比见下「文件 CDN 对比」。 |
| A22 | Enzonic 用量显示口径 | 官方接口存在：`GET /v1/usage`（panel.enzonic.com/api/cloud/v1，openapi 核实，`products.deploy.metrics[]` 含 bandwidth 指标 used/limit/unit/percent），但须账号 Bearer token，公开分发包绝不内嵌。故工具内双口径：① 服务端可选汇总端点（镜像应用公开 `/usage-summary`，token 只放服务端环境变量代查 `/v1/usage`；客户端也认官方形状原样转发），显示全账号本月已用/150GB；② 无汇总端点/失败时本地估算（本机经 Enzonic 线路下载字节累计、自然月重置），界面明注「仅本机、不含其它设备/用途」。有效百分比取服务端/本地高者定提醒与切线。帮助菜单「备用线路流量」+ 关于对话框显示；下载走镜像前自动查一次。服务端 `/usage-summary` 已随镜像应用部署（tools/enzonic-mirror-app）：账号 token 不能经连接器 surrogate 导出明文注入服务端环境变量，故当前未配置 token，端点如实回 `local-estimate` 形状（无 used_bytes），工具显示本地估算口径并明注仅本机；将来用户在 Enzonic 面板给该项目加 `ENZONIC_API_TOKEN` 环境变量后，端点自动代查官方用量回全账号汇总，客户端无需改。 |

### 文件 CDN 对比（2026-12-17 探索结论，A21 依据）

| 方案 | 结论 | 理由 |
|---|---|---|
| GitHub Releases | **主线路** | 已是更新检查权威源、附件+同名 .sha256 现成、无流量上限顾虑；缺点大陆直连不稳，故需备用镜像兜底。 |
| Enzonic Node 应用流式发包 | **备用镜像（已接入选线，配置启用）** | 实测通：jksearch-express.enzonic.dev/download 35MB 下载 sha256 一致、热约 2.86MB/s、冷启动数秒；部署包随应用、更新重部署即删旧版（无旧包残留）；150GB/月约可下 2600–3400 次（35–58MB 包）；缺点免费档流量上限+冷启动，故只作备用且用量提示/超额切线（A22）。 |
| file.pluwen.com 第 9 分享 | 手动镜像（保留） | 用户手动上传、无自动同步；分享协议已接入选线（配置 share id），作 Enzonic 超额/未部署时的再兜底。 |
| Cloudflare R2 | 不选 | 需绑卡开通，与目前无可用信用卡约束冲突；免费额度本身够用，有卡后再议。 |
| jsDelivr | 不适合大包 | 面向小静态文件 CDN，大安装包（35MB+）超其单文件/仓库体积惯例且经 GitHub 仓库中转无收益。 |
| 数据库存包（D1/Enzonic DB 分片存 blob） | 备选不选 | 分片/重组/校验复杂度高、读写额度与行大小限制、发包速度不如应用流式直发；Enzonic 应用发包已验通，无必要。 |

| A10 | 导出边界 | 不做 .pro6、不考虑 ProPresenter 7.16、以 21.4.2 真实样件为准；画布随输出屏幕；祢繁简一致不转禰（用户 2026-12-16 决定）。 |

## 未决定（原 1/2/5 已于 2026-12-16 决定见 A11–A13；3/16 已于 2026-12-17 决定见 A16/A17；其余逐项拍板）

### 1. 首发版本号（已决定，见 A11）
- 现状：代码版本 0.1.0、README 记 0.1.0-dev，未发版；release-notes/RELEASE_NOTES_0.1.0.md 草稿提案 0.1.0 测试版（pre-release），含版本号方案（0.1.x 修复 / 0.2.0 功能 / 真机齐备再定 1.0.0）。
- 选项：① 按草稿发 0.1.0 pre-release；② 直接 1.0.0；③ 沿用 Electron 版号线（如 1.9.0）与桌面版对齐。
- 建议：①。真机（Win/Mac/ProPresenter/PowerPoint）全未验，1.0.0 信号过强；独立仓独立版号也便于更新检查区分。
- 影响：版本号单一来源是根 CMakeLists.txt，改一处；决定后发版说明草稿、README 版本行、CHANGELOG 发版条目同步定版。

### 2. 首发时机：真机验证前还是后（已决定，见 A12）
- 现状：CI 双绿、样件 15 份本机回验全过，但 Win/Mac 安装渲染、ProPresenter 导入、PowerPoint 打开、真实 OCR/搜索/翻译全未真机验（VERIFY_PACKAGE.md）。
- 选项：① 先按验证包真机验一轮、修完再发首版；② 先发 0.1.0 pre-release 给教会电脑装着验，问题走 0.1.x 修。
- 建议：① 至少教会电脑一轮（.pro 导入 + Win 安装）再发；字节一致不等于 ProPresenter 渲染正确，首版口碑靠这一轮。
- 影响：选②则发版说明必须明写未验证项（草稿已含）；选①则 artifact 14 天保留期内要完成下载验证，过期需重跑 CI。

### 3. 发版渠道与同步范围（已决定，见 A16）
- 现状：Electron 版路线是 GitHub + file.pluwen.com 第 9 分享 + TG；Qt 版未定。更新检查默认直连 GitHub Releases（本仓库），反馈已走 Issues（A6）。
- 选项：① 只发 GitHub Releases；② GitHub + pluwen 第 9 分享同步；③ GitHub + pluwen + TG（每件只发一份、只 push 不 dispatch）。
- 建议：首发先①，渠道跑顺、真机稳定后再决定是否扩到②③；pluwen 分享位现是 Electron 版在用，混放易拿错包。
- 影响：选②③须定同步顺序（先同步新包验过再删旧版）与命名区分（Qt 包名 ProPagesToolNative-* 已与 Electron 区分）；更新检查只认 GitHub，另两处只是下载镜像。

### 4. OCR 语言包扩包（繁体/日韩）
- 现状：随包只带 chi_sim + eng（约 2.47MB + 4.11MB）；界面五语（简/繁/英/日/韩），繁体歌谱、日韩歌谱 OCR 目前无对应语言包。
- 选项：① 维持 chi_sim+eng；② 加 chi_tra；③ chi_tra + jpn + kor 全加。
- 建议：②。繁体歌谱是现实场景（赞美之泉等繁体谱），日韩需求未出现；全加只涨包体积。
- 影响：每加一个语言包包体积涨数 MB、CI 抓取与冒烟多一份；识别质量须真实歌谱真机验，不能只看冒烟 HELLO。

### 5. 使用说明四语补齐时机（已决定，见 A13）
- 现状：USER_GUIDE.md zh-CN 全文（快速上手/九模块/菜单/导出/歌名页两档/持久化/网络/未签名）；zh-TW/en/ja/ko 只有骨架+核心段落（快速上手、导出已译，九模块逐项待补）。
- 选项：① 先发，说明标注四语缺译待补；② 等四语补齐再发；③ 首发只附 zh-CN，其余语言后补。
- 建议：①。界面本身五语文案已齐（1420 条），说明缺译不挡使用；等补齐会拖首发。
- 影响：选①须在发版说明写清说明完整度；补译工作量约四语各一份九模块逐项，后续版本补。

### 6. 更新备用线路基址（下载镜像部分已定案见 A21/A22；更新检查 API 备用基址仍未定）
- 现状：更新检查直连 GitHub Releases，备用线路基址默认空、经环境变量 LYRICTOOL_UPDATE_BACKUP_API / QSettings 键 tqQtUpdateBackupApi 注入；生产路由未定案，不写死（直连优先、401/403 不回退）。
- 选项：① 维持默认空、只直连；② 定案一个备用基址写进默认值；③ 维持注入方式、发版说明里给配置方法。
- 建议：①。生产路由未定案前写死基址易返工；直连可用，备用是兜底不是必需。
- 影响：与未决 12（C11）联动：路由定案时一并处理端点默认值归属；选②须先定路由且三处端点口径（search/services/translate）同步。

### 7. C3 页面类拆分
- 现状：分文件已落地（A9）；2026-12-16 实查评估结论「现在不拆」：62 个成员 37 个跨文件、610 处引用 30% 不在主文件，硬拆只能把成员改 public/友元或全塞构造参数，耦合不减反增；且真机渲染未验。
- 选项：① 维持现状，触发条件到再拆；② 真机验证完成后按评估分步拆（proof→split→font→para→translate→style→preview→library→import）；③ 现在就拆（不建议）。
- 建议：①。触发条件：单页文件涨过约 600L、新增跨页互写、或无并行大补丁且真机已验；拆前先抽 SharedState + PageContext 回调、connection 测试补 objectName 清单。
- 影响：拆分是纯重构、用户无感，收益在并行补丁冲突面；时机不对回归面最大。

### 8. C5 decoration.hpp 拆 .cpp
- 现状：装饰几何 188L 全 inline 在头文件，被 pro/pptx 头与 mainwindow.hpp include；改公式全部下游重编（单库本就全重链，代价只是重编面）。
- 选项：① 缓，公式稳定一版无改或编译成痛点再拆；② 现在拆。
- 建议：①。装饰公式还在铁律迭代期（2026-12-15/16 多次调整），现在拆只多一层文件。
- 影响：纯构建面，无行为变化；对外发布 core 头文件时必须拆。

### 9. C8 大文件拆分（clean/import/search）
- 现状：clean.cpp 2110L、import.cpp 1779L、search.cpp 约 1606L，单文件多职责；测试已按模块分套件，内部靠注释定位。
- 选项：① 缓，某文件再增约 300L 新职责或并行冲突实际发生再拆；② 现在按子职责拆（接口不变）。
- 建议：①。并行补丁期拆文件只制造冲突；拆序已定：import_pdf（DEFLATE 自包含）→search_parse→clean 最后。
- 影响：纯定位/冲突面，无行为变化。

### 10. C9 全局状态线程安全
- 现状：library.cpp static counter（id 生成，非原子）、zip.cpp static bool init（CRC 表）；当前单线程 UI + IdGen 注入，未爆。builtinThemes 的 static const 按 C++11 线程安全，不在问题内。
- 选项：① 缓，但定为硬性触发：搜索/翻译/导出改后台线程或 core 被多线程调用之前必须先做（counter 改 atomic、CRC 表改 constexpr/once_flag）；② 现在顺手做。
- 建议：① 的硬触发口径。这是 P2 里唯一带正确性风险的，先做候选；现在改要跑 library+export 标签验证，收益等真上多线程才兑现。
- 影响：不做则多线程化被此项卡住；做了无用户可见变化。

### 11. C10 拆库与 pro 专属测试套件
- 现状：core 单静态库；pro 导出无专属套件，靠 5 个连带套件 + verify_pro.py + samples 覆盖；ctest 标签已补粒度（18/18）。
- 选项：① 不拆库、pro 套件缓（现覆盖够）；② 拆每模块一库；③ 只补 pro 专属套件不拆库。
- 建议：①。CMake/链接维护成本大于收益；触发：pro 导出出现漏跑回归、或发版前全量对齐套件数时评估③。
- 影响：维持现状则改任一 core .cpp 全库重链，但只跑相关标签验证（ARCHITECTURE §6）。

### 12. C11 端点默认值归属与线路口径共享
- 现状：services.hpp 默认 directApiBase 写死 https://api.github.com（可注入覆盖）；直连优先/401 不回退口径在 search/services/translate_client 三处各写一份注释。
- 选项：① 缓，生产路由定案时一并做（端点默认值移 app 注入、口径抽共享头）；② 现在抽。
- 建议：①，与未决 6 同步拍。路由未定案时抽共享口径易返工。
- 影响：改线路口径漏一处是现风险，靠三处互引注释兜底；不动生产路由的边界内只改默认值归属与注释。

### 13. .proTheme 包内 application_version 口径
- 现状：.proTheme 写 application_version 7.11 / build 111816149、platform_version 12.3（照 Electron，未真机验）；.pro 以 21.4.2 样件为准，两处口径不一致（ARCHITECTURE §4 待补项 2）。
- 选项：① 真机导入确认 ProPresenter 不看此字段则保持；② 对齐改 21.4.2 口径；③ 真机看结果再定。
- 建议：③，验证包 09a–09g 导入时一并观察（VERIFY_PACKAGE.md 已列）；没证据不改格式。
- 影响：若 ProPresenter 按此字段做兼容分支，写错可能影响主题套用；改值须重跑 verify_protheme + 样件重生成。

### 14. .proTheme「各页」口径是否符合期望
- 现状：09a–09g 各页分别文件，但每份内部含 15 张 slide（2 张歌词 slide 为该页内容、13 张中性默认），不是每份只有 1 张；内部主题名已逐份唯一。
- 选项：① 认可现口径（各页文件、每份 15 slide）；② 期望每份只含该页 slide，改实现。
- 建议：真机套用后拍（验证包已列观察点）；ProPresenter 主题本身就是 15 slide 结构，①大概率是对的，但以真机套用观感为准。
- 影响：选②是导出实现改动，须先确认 ProPresenter 能否导入非 15 slide 的主题包。

### 15. 生成数据 .inc 版本戳
- 现状：.inc 无内容哈希/源版本戳，源（Electron index.html 等）变更后无自动过期检测，靠人工重跑生成器；.inc 头已记来源/条数/重跑命令（ARCHITECTURE §4 待补项 3、§5）。
- 选项：① 缓，靠人工；② 生成器在 .inc 头加生成日期+源文件行数/条数戳。
- 建议：①。C7 全链重跑已验可复现；加戳是小改，等下次生成链改动顺手做。
- 影响：不做则源变更后数据过期无人自动发现，靠改 Electron 时记得重跑（§5 表已列重跑时机）。

### 16. 是否购证书签名（已决定，见 A17）
- 现状：无证书、未签名分发；Win 可能弹 SmartScreen（更多信息→仍要运行），Mac 需右键打开、提示已损坏执行 xattr -cr。说明文案已备（PACKAGING.md / USER_GUIDE.md）。
- 选项：① 维持未签名+说明文案；② 购 Win 代码签名证书 + Apple Developer ID 签名公证。
- 建议：①。付费证书需绑卡，与目前无可用信用卡的约束冲突；教会内部使用，未签名打开方法一次教会即可。
- 影响：选②是持续年费+公证流程；有证书后 Win 签 exe+NSIS、Mac 签名+公证，未签名文案同步撤下。

## 下一版待办（2026-12-17 用户定）
- 歌曲结构段落识别标记加入 Rap（说唱段），注意多语言识别：Rap/说唱/饶舌/ラップ/랩 等各语言写法与编号（Rap1/Rap2、说唱一/二），段落名不上屏、.pro 分组快捷键同其它段落。下个版本更新时一并做。
- 段落识别审计缺口（2026-12-17 审计，建议下一版与 Rap 一并补，待用户点头）：三层口径统一（主表 model.cpp / 清理层 clean.cpp markerClass+LABEL_RE / .pro 分组快捷键，现 Rap、Post-Chorus、Solo、Breakdown、Build、Drop、Vamp 等只在主表，清理层可能当歌词行）；繁体中文全表（橋段、結尾、尾聲、導歌、預副歌、說唱、饒舌、後副歌、升調、轉調、樂器獨奏、齊唱、領唱、朗誦、讀經、禱告等，台湾敬拜谱刚需）；中文别名（后副歌、小副歌、大副歌、引子、A/B/C段、男声/女声/童声、二重唱/对唱/轮唱、默想/等候/呼召、献诗/奉献/圣餐、宣召/启应、荣耀颂/阿们颂、高潮）；英文别名（Ad-lib、Freestyle、Spoken Word、Reprise、Finale、Fade Out、Prelude/Postlude、Doxology、Gloria、Alleluia、Amen、Selah、Scripture/Prayer/Benediction、Choir/Duet、Descant、1st/2nd Ending）；日韩别名（Dメロ、ラスサビ、大サビ、後奏、エンディング、ソロ、ラップ；랩、솔로、포스트코러스、엔딩、후주、기도/축복/성경봉독）；编号/修饰变体（罗马数字、全角数字、①②、英文拼写数字、前缀修饰如 Final Chorus/最后副歌、重复标记 Chorus x2/副歌两遍）；快捷键补映射（主歌四以后、Post-Chorus 现误落 C 再顺延、新段类默认字母）。
- 四项待定已向用户解释（2026-12-17）：Paddle OCR 随包/可选、云端 OCR 用哪家、说明母语校对找谁、.proTheme 每份 15 页/1 页（见上未决 14）。助手建议：Paddle 可选、云端不用、校对先放着、.proTheme 保持 15 页；用户未表态，勿当已决定。

## 1.1.0 定案（2026-12-17 用户）
- Paddle OCR 随包（ONNX 版 PP-OCRv4，包变大接受）；云端 OCR 教程+接口+测试+真实状态，用户自设 API 多家可选；说明校对优先 AI（本机无凭据未调用，术语统一+注明）；.proTheme 尽可能详细 15 页；全工具 ❓ 悬浮教程五语。段落审计缺口一并补齐。

## Enzonic 镜像结合 CF CDN/自定义域评估（2026-12-17，只评估未改 DNS）
- 现状实测：jksearch-express.enzonic.dev 本身已在 Cloudflare 后（响应 Server: cloudflare、CF-Ray、Cache-Control: public, max-age=14400、CF-Cache-Status: MISS、x-enzonic-cache: BYPASS），即 Enzonic 平台层已用 CF，但包文件未被边缘缓存命中，流量仍计 Enzonic 150GB/月，冷启动仍在（根路径实测曾 12.8s）。
- 方案一 CF 代理缓存（dl.ckaylechou.de5.net CNAME→jksearch-express.enzonic.dev 开橙云+Cache Rule 缓存 /download/*）：技术可行，单文件 512MB 上限内（包 63-91MB），命中后省 Enzonic 流量、掩盖冷启动；但①CF 条款明确 CDN 免费/Pro/Business 不得主要用于大文件/软件分发，须用 R2 等专用产品，违规可限/停 CDN——B 账号还有 jt/cn 在跑，为省备用镜像流量冒 B 账号风险不值；②缓存按机房逐个、冷门文件易淘汰，教会低频下载命中率有限；③大陆无 CF 边缘（走港/日/美），速度未必优于直连 Enzonic；④自定义域 Host 需 Enzonic 侧认（CNAME 后源站按 Host 路由，未验，可能 404）。
- 方案二 DNS-only 自定义域（灰云 CNAME）：只换品牌域名，不省流量不改善冷启动，且同样有 Host 识别问题，收益小。
- 结论建议：不结合 CF CDN 代理缓存，不改 DNS；维持 GitHub 主→Enzonic 镜像→pluwen→备用选线+流量提醒。将来有卡可评估 R2（专用产品合规）。B 账号 DNS 改动需用户确认，本次未动。
- 2026-12-17 用户实测：关 VPN 大陆直连 Enzonic 镜像下载还行。结论定案：暂不套 CF CDN、直连够用，不改 DNS；将来直连变差或有卡评估 R2 时再议。

## 真机问题清单（2026-12-17 用户 Win 真机，全面审计后统一修，先停）
- 搜索垃圾结果/正文抓不到、长操作无实时状态动态反馈、菜单混乱、中央库无上传同步、字体页无标签、样式无缩略预览、拆页无实时预览、字号标签数值同框、预览装饰黑条压字、拼音拆字声调错位未逐字对齐、段落标签每页重复（只标一次，参考样件）、标签语言可选（简/繁/英/日/韩）且背景可改、下一句提示及配套编辑核查、字体只剩微软雅黑、界面与网页版完全不一样（审计主线对齐网页版）。
- 拼音导入 ProPresenter 后调整字体大小时拼音位置错乱：拼音与原文须成组联动、展开以适应文本、逐字锚点随字号等比，审计必查。
- UI 主题适配（2026-12-17 用户发参考图）：工具本身主题须与整个工具 UI 适配兼容，参考液态玻璃深色质感（半透明深色浮层、圆角、渐变、毛玻璃），5 界面主题与 34 歌词主题切换时界面外壳与内容协调、深浅色都好看，审计主线含此项。
