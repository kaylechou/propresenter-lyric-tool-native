# Qt 版界面主题 + 五语对齐报告（2026-12-16）

对齐基线（实读，非记忆）：Electron 桌面版
`files/desktop-lyric-tool/app/theme-{vibrant,ice-blue,warm-paper,violet,glass}.css`、
`app/index.html`（基础液态玻璃层 L790-815、UI_STRINGS L18452-19311、
FIXB2_TABLE L24725）、`app/menu.js`、`app/theme-manager.js`。
Qt 侧改动：`core/include/lyriccore/ui_theme.hpp`、`core/src/ui_theme.cpp`、
`core/src/i18n.cpp`、`tests/test_ui_align.cpp`（+ tests/CMakeLists.txt 登记三行）。
不动 app/mainwindow.cpp（其样式表仍只用旧字段，见 §5 未核实/待跟进）。

## 1. 界面主题：核对结果

原 Qt 色值系占位估值，与 Electron 逐值比对：13 个既有色字段 × 5 主题 = 65 格，
**49 格不同、16 格相同**（相同多为白色 surface/onAccent）。主题名 5 个全为简称
（活力/冰蓝/暖纸/紫罗兰/玻璃），与 Electron 全名全不同；默认主题 id
`theme-vibrant` 与 Electron key `vibrant` 不同（其余 4 个相同）；
chrome 参数（blur/opacity/高光）14 格不同，且暖纸被误标无液态玻璃。
以上已全部修正（id 保留 Qt 存值兼容既有设置，新增 `electronKey` 字段且
`uiThemeById` 两者都认；主题名补 zh/en/ja/ko 四语，Electron 无 zh-TW 主题名）。

扩充：每主题 27 个 CSS 变量全收进 `UiTheme`（原只有 8 个变量对应字段），
新增 accentStrong/blue/gold/goldSoft/statusInk/statusOk/statusErr/statusWarn/
statusRun/lpBg/lpInk/stripBg/stripInk/ok/err/warn/slideBg/slideInk/shadow，
及 pillSelectedBg/Fg、capsule/pill/button/buttonHover 渐变原文、leadTitle、
bodyBackground。`#fff` 展开为 `#ffffff`，其余色值保持 CSS 原文小写。

### 1.1 逐主题色值表（Electron CSS 变量原文，Qt 数据与此逐值一致）

| CSS 变量 | 活力粉青 vibrant | 科技冰蓝 ice-blue | 经典暖纸 warm-paper | 时尚紫罗兰 violet | 液态玻璃 glass |
|---|---|---|---|---|---|
| `--bg` | #fbfcff | #eef3f8 | #f5f1e8 | #f7f5ff | #eef4ff |
| `--surface` | #ffffff | #ffffff | #fffdf7 | #ffffff | #ffffff |
| `--surface-2` | #f2f5ff | #e4edf5 | #efe9db | #efeaff | #f2f6ff |
| `--ink` | #1d2438 | #0f2440 | #262017 | #2a2140 | #1e293b |
| `--muted` | #667085 | #5b7190 | #6f6450 | #6f6590 | #64748b |
| `--line` | #e3e8f5 | #c9d8e8 | #ddd3bd | #ddd6f5 | #dbe4f0 |
| `--accent` | #ff4d8d | #0066ff | #a0271e | #7c3aed | #3b82f6 |
| `--accent-strong` | #f02e7a | #0052cc | #8c1f18 | #6d28d9 | #2563eb |
| `--accent-ink` | #ffffff | #ffffff | #fff8ec | #ffffff | #ffffff |
| `--blue` | #ff4d8d | #0066ff | #a0271e | #7c3aed | #3b82f6 |
| `--gold` | #06b6d4 | #00b8d9 | #a97e14 | #d63384 | #a855f7 |
| `--gold-soft` | #e0f7fb | #e0f5fa | #f3e7c3 | #fde7f3 | #f3e8ff |
| `--st-ink` | #475069 | #42586f | #57503f | #51486e | #334155 |
| `--st-ok` | #166534 | #0b7a55 | #256b3a | #166534 | #166534 |
| `--st-err` | #b91c1c | #b91c1c | #b3261e | #b91c1c | #b91c1c |
| `--st-warn` | #92400e | #7a4d00 | #7a4a00 | #7c4a03 | #92400e |
| `--st-run` | #c2185b | #0052cc | #8c1f18 | #6d28d9 | #2563eb |
| `--lp-bg` | #1d2438 | #0f2440 | #262017 | #2a2140 | #1e293b |
| `--lp-ink` | #fbfcff | #eef3f8 | #f5f1e8 | #f7f5ff | #ffffff |
| `--strip-bg` | #1d2438 | #0a2a5e | #262017 | #2a2140 | #1e293b |
| `--strip-ink` | #fff | #fff | #fff8ec | #fff | #fff |
| `--ok` | #16a34a | #0e9f6e | #2e7d46 | #16a34a | #16a34a |
| `--err` | #dc2626 | #dc2626 | #b3261e | #dc2626 | #dc2626 |
| `--warn` | #a33d00 | #8a5a00 | #7a4a00 | #7c4a03 | #92400e |
| `--slide-bg` | #0b0b12 | #0b0b12 | #0b0b0e | #0b0b12 | #0b0b12 |
| `--slide-ink` | #ffffff | #ffffff | #ffffff | #ffffff | #ffffff |
| `--shadow` | 0 1px 2px rgba(30,40,90,.06),0 10px 28px rgba(30,40,90,.08) | 0 1px 2px rgba(0,60,140,.08),0 8px 22px rgba(0,60,140,.08) | 0 1px 2px rgba(60,45,10,.06),0 8px 24px rgba(60,45,10,.07) | 0 1px 2px rgba(80,50,160,.07),0 10px 28px rgba(80,50,160,.09) | 0 12px 32px rgba(30,64,175,.14),0 2px 8px rgba(30,64,175,.08) |

### 1.2 胶囊 / 小胶囊 / 主按钮配套色（基础规则 + 主题覆盖合成）

| 主题 | 模块胶囊选中 .modtab | 小胶囊选中 .pill | 主按钮 .btn.primary | 主按钮 hover |
|---|---|---|---|---|
| 活力粉青 | #ff4d8d 纯色 / #ffffff 字（--blue） | 渐变 135deg #ff4d8d→#7c5cff 60%→#06b6d4 130% / #ffffff | 渐变 135deg #ff4d8d 0%→#7c5cff 55%→#06b6d4 130% / #ffffff | 渐变 #f02e7a→#6d4dff 55%→#00a8c8 130% |
| 科技冰蓝 | #0066ff / #ffffff | #0066ff / #ffffff | #0066ff / #ffffff | #0052cc |
| 经典暖纸 | #a0271e / #ffffff（--blue，主题文件已覆盖） | #262017（--ink）/ #f5f1e8（--bg） | #a0271e / #fff8ec（--accent-ink） | #8c1f18 |
| 时尚紫罗兰 | #7c3aed / #ffffff | 渐变 135deg #7c3aed→#d63384 130% / #ffffff | 渐变 135deg #7c3aed 0%→#d63384 130% / #ffffff | 渐变 #6d28d9 0%→#c2257a 130% |
| 液态玻璃 | 渐变 rgba(59,130,246,.32)→rgba(168,85,247,.32) / #1e3a8a | 同左 | 渐变 rgba(59,130,246,.3)→rgba(168,85,247,.3) / #1e3a8a | 渐变 rgba(59,130,246,.45)→rgba(168,85,247,.45) |

Qt 字段口径：capsuleSelectedBg/buttonBg 存首色（glass 带 alpha .32/.30），
渐变全文存 capsuleGradient/pillGradient/buttonGradient/buttonHoverGradient，
app 层渲染渐变时用全文、纯色回退用首色。原 Qt 数据把胶囊/按钮一律写成
accent 纯色 + 白字，glass 的深蓝字与半透明、暖纸 pill 的墨底米字、
活力/紫罗兰的渐变均缺失，已修正。

### 1.3 液态玻璃 chrome 层

Electron 基础层（index.html L790-815）对**全部 5 主题**启用：卡片
blur(16px) saturate(1.6)、surface 72% 混合；底栏 blur16/saturate1.6/78%；
非主按钮/小胶囊 surface 92% 无模糊；高光边 inset 上 rgba(255,255,255,.85)、
下 .55。glass 主题加强：卡片 blur24/saturate1.8/72%、底栏 blur28/
saturate1.9/62%、非主按钮 blur16/saturate1.7/66%、卡片边框白 .7、
按钮边框白 .75、body 背景渐变 160deg #eef4ff→#fdf2f8 45%→#ecfeff。
Qt `ChromeStyle` 已扩充 saturate/cardAlpha/actionbar*/button*/
highlightBottom/cardBorder/buttonBorder 逐值承载；原数据
（活力 blur18/opacity.82、冰蓝 16/.85、暖纸无玻璃、紫罗兰 18/.84、
glass 24/.68）已修正。玻璃只在 chrome 层，歌词内容区不带玻璃参数，
与既有口径一致。

## 2. 五语文案：核对结果

Electron 文案来源三处，语种覆盖不一致（实测）：
- 页面 `UI_STRINGS`（index.html L18452-19311）：**845 条**，五语
  zh-CN/zh-TW/en/ja/ko；仅 themeSuffix 的 zh-CN/zh-TW 为空串（有意，
  英/日/韩为带前导空格的后缀），其余五语齐全。
- 原生菜单 `menu.js` T 表：**46 条**，只有 zh/en/ja/ko 四语（无 zh-TW）。
- 主题名 `theme-manager.js` THEMES：5 条，zh/en/ja/ko 四语（无 zh-TW）。
- 动态文案 `FIXB2_TABLE`（index.html L24725）：**296 条**模板段匹配表
  （s/tw/en/ja/ko 分段 + 变量尾巴/调序模板），不是 key 文案表，Qt 尚无对应机制。
- 回退链不同：Electron uiT 为 请求语→en→zh-CN→key；Qt 为 请求语→zh-CN→key
  （既有测试锁定后者，本次不改，差异在此标注）。

Qt 原有 33 条逐条比对：**修正 24 格**——模块名 18 格（导入→导入歌词、
校对→校对歌词/가사 교정、Split pages→Paginate、단락→문단、
Translation · Pinyin→Translate & Pinyin、预览→分页预览/Slide Preview、
Library→Song Library/ライブラリ→曲ライブラリ等，按 UI_STRINGS mod* 逐值）；
检查更新 en/ja 2 格（Check for Updates / アップデートを確認，menu.js）；
备用线路 ja/ko 2 格（予備回線 / 예비 회선，nettestRelay）；
settings.directFirst ja/ko 术语随之统一 2 格。其余既有条目与 Electron
同义条目逐值一致（菜单六项 zh/en/ja/ko、确定/取消/保存/搜索/删除/关闭、
界面语言）。菜单 zh-TW（檔案/檢視/說明等）Electron 无对应，为 Qt 补译保留。

补齐 21 条（9 模块入口/主操作，UI_STRINGS 逐值，五语齐全）：
import.pasteText/sheetTab/searchTab/loadSplit/fromClipboard/openFile/clear、
proof.filterGroup/smartStructure/smartClean/toSimp/toTrad/loadExample、
style.themeBuiltIn/myTemplates、extra.multiTranslate/addPinyin/addLang/
targetLang、button.feedback（fbkBtn 反馈）、settings.theme（livelyLbTheme 主题）。
Qt 文案表现 54 条，missingUiTexts 为空。

Qt 有而 Electron 无同义条目（保留，标注）：app.title（转歌词…；Electron
页标题为「Pro Pages tool（歌词分页）」、菜单关于为「关于 Pro Pages tool」）、
button.open（打开；Electron 只有 openFile 打开歌词 / 字幕文件）、
button.export（导出；只有 exportFmt 导出格式）、button.add（添加；只有
addLang 添加语言）、button.sendFeedback（发送反馈；Electron 为反馈 fbkBtn，
已另补 button.feedback）、button.syncNow（立即同步；无同义条目）、
settings.uiTheme（界面主题；只有主题 livelyLbTheme，已另补 settings.theme）、
settings.networkTool（网络工具；无同义条目，过审叫法保留）、
settings.directFirst（整句无同义条目）。

## 3. 缺失清单（2026-12-16 已全量补入，下名单为补入前存档）

UI_STRINGS 845 条中已覆盖 38 条（mod* 9 + 同义按钮/设置 8 + 本次补齐 21），
**已补入 884 条（UI_STRINGS 845 全收 + 菜单未收 39，Node 实读提取，全表 938 条，ui_align 8046 checks 通过）；仍未收 FIXB2_TABLE 296 条动态模板（需 Qt 侧先有模板匹配机制，非文案表可直搬）。**
未收不等于界面缺字：Qt app 层目前尚未把文案表绑到全部控件，
后续逐模块接线时按 Electron key 逐条补入 i18n.cpp 即可（key 名单如下）。

menu.js 未收（39）：newClear, pasteClipboard, openTextFile, importSheet, importPro, exportTxt, exportPro, exportPro6, exportProbundle, copyPaged, undo, redo, cut, copy, paste, pasteAndMatchStyle, del, selectAll, quit, loadPaste, organize, score, clean, toSimplified, toTraditional, demo, translateToggle, pinyinToggle, generate, theme, zoomIn, zoomOut, zoomReset, fullscreen, reload, usage, feedback, runlog, about

UI_STRINGS 未收（807）：
```
loadPasteAppend, setPresetLabel, setPresetDefaultOpt, setPresetNamePh, setPresetSave
setPresetDelete, reusePrevSettings, presetScopeHint, clearMenuContentOnly, clearMenuResetAll
clearMenuApplyPreset, clearDoneContent, clearDoneResetAll, presetSaved, presetOverwritten
presetApplied, presetDeleted, presetRenamed, presetNameEmpty, presetNone, presetDeleteTitle
presetDeleteBody, dropHint, dropSub, engineLabel, engFast, engPaddle, engCloud, cloudModel, saveKey
testKey, clearKey, delNumLines, delChordLines, trimNumSym, trimHanSpace, delPunct, delParenPinyin
pageCap, byLines, byChars, splitMode, bySection, flowSplit, labelHandling, asTag, asText
previewSize, lyricFont, lyricSize, directInput, textColor, weightLabel, boldLabel, regularLabel
italicLabel, uprightLabel, charSpacing, alignLeft, alignCenter, alignRight, lineGap, lineHeight
lineSpacing, paraSpacing, margins, marginL, marginT, marginR, marginB, strokeLabel, widthLabel
shadowLabel, angleLabel, offsetLabel, blurLabel, opacityLabel, labelColor, resetLabelColor
titleChip, genTitlePage, titleFont, titleSize, weightAlign, titleColor, pinyinPos, pyBelow, pyAbove
pyParen, toneLabel, toneNo, toneYes, genCompare, saveCurrent, exportLib, importLib, delSelCat
newCat, exportFmt, fmtTxt, fmtPro, fmtPro6, fmtProbundle, pro6ShapeNote, fmtProLatest, copyPagedText
downloadFile, usageGuide, procGuideTitle, procMain, procRenderer, procGpu, procUtility
procHowToMatch, procNameNote, procNormal, procDoNotKillOne, paraStyle, applyToPara, tplLabel
applyTpl, clearStyle, applyBtn, clearParaStyle, doneBtn, prevPage, nextPage, installApp
defaultStyle, defaultTitleStyle, sourceLabel, allCats, themeSuffix, themeAppliedPrefix
themeAppliedMain, themeAppliedTrans, themeAppliedPinyin, themeScaledNote, themeTagLabel, pvZoom
pvDemo, pvDemoSetup, demoSetupTitle, demoDisplay, demoDisplayMain, demoDisplayPrimary, demoWebSingle
demoFullscreen, demoRememberLabel, demoRemember, demoSetupHintDesk, demoSetupHintWeb, demoStart
demoCancel, demoOpenFailed, demoPopupBlocked, pvEdit, pvDup, pvDel, pvRename, pvBatchApply
pvBatchClear, pvBatchSelPre, pvBatchSelPost, pvAddPage, pvNewPage, pvBlankPh, pageThemeAria
themeLegendMain, themeLegendTrans, themeLegendPinyin, themeLegendAria, aiFirst, aiModel
aiCustomModel, aiKeyRow, aiTutorial, aiWebMatch, aiApplyMatch, exportProTheme, paraScope, scopeAll
scopeLang, catParent, renameCat, treeTitle, addChild, impThemeTitle, impThemeHint, impThemePickFile
impThemeCandidates, impThemeNameLabel, impThemeSave, impThemeSaved, impThemeDeleted, impThemeNoDoc
impThemeBadFile, impThemeNoLyrics, impThemeNoDecompress, impThemeImported, impThemeDefaultMain
tq17LayoutBtn, tq17LayoutTitle, tq17ShapeList, tq17BoxList, tq17AddShape, tq17AddBox, tq17Del
tq17Dup, tq17MoveUp, tq17MoveDown, tq17Preset, tq17ApplyPreset, tq17SaveLayout, tq17Cancel
tq17Capacity, tq17CapLine, tq17CapChar, tq17RoleOrig, tq17RoleTrans, tq17RolePy, tq17RoleTitle
tq17GroupLyric, tq17GroupTitle, tq17GroupOrig, tq17GroupOrigTrans, tq17GroupOrigTransPy
tq17KindRect, tq17KindLine, tq17KindVbar, tq17KindCircle, tq17KindDiamond, tq17KindFrame
tq17DragHint, tq17LayoutSaved, tq17NoLayout, tq17ImportLayout, tq17ImportLayoutHint
tq17SizeFloorNote, tq17FillScreen, tq17FldRole, tq17FldName, tq17FldX, tq17FldY, tq17FldW, tq17FldH
tq17FldRot, tq17FldFill, tq17FldAlpha, tq17FldFillOn, tq17FldStrokeOn, tq17FldStrokeW
tq17FldStrokeColor, tq17FldCorner, tq17FldSize, tq17FldLh, tq17FldAlign, tq17FldPad, tq17FldSep
tq17FldSecond, tq17AlignLeft, tq17AlignCenter, tq17AlignRight, tq17AlignJustify, dlgRenameTitle
dlgAddChildPre, dlgAddChildPost, dlgCatName, aiMatchDlgTitle, aiMatchDlgPre, aiMatchDlgMid
aiMatchDlgPost, libNoCat, libCatParentAria, libNoLabel, libNoTpl, sylEditHint, libMetaLine
libMetaUpdated, libEmptyHint, libEmptyNoMatch, libDelConfirm, ssConflictSuffix, ssImpDone
ssImpDupBody, ssImpDupCount, ssImpDupKeepBoth, ssImpDupOverwrite, ssImpDupTitle, ssImpInvalid
ssImpMore, ssImpSummary, ssShareCopyright1, ssShareCopyright2, ssShareCopyright3
ssShareCopyrightConfirm, ssShareCopyrightTitle, ssShareListTitle, ssShareRevoke, ssShareSkipSame
ssShareSkipSameDiff, ssShareSkipSameDiffArtist, ssShareSkipLine, ssShareAllSkipped, ssSyncAuthBad
ssSyncConflictKept, ssSyncConsentBody1, ssSyncConsentBody2, ssSyncConsentBody3, ssSyncConsentBody4
ssSyncConsentConfirm, ssSyncConsentTarget, ssSyncConsentTitle, ssCentralTitle, ssCentralBoxHint
ssCentralConsentTitle, ssCentralConsentTarget, ssCentralConsentNote, ssCentralConsentConfirm
ssCentralConsented, ssCentralNotConsented, ssCentralRevoke, ssCentralRevoked, ssCentralSearchBtn
ssCentralSearchPlaceholder, ssCentralCatPlaceholder, ssCentralSubmitBtn, ssCentralSearching
ssCentralFound, ssCentralNone, ssCentralFailed, ssCentralViaRelay, ssCentralLegFound
ssCentralLegFailed, ssCentralEmptyLyrics, ssCentralTooLong, ssCentralTooBig, ssCentralAlready
ssCentralSubmitted, ssCentralSubmitFailed, ssCentralSubmitting, ssCentralNeedTitle
ssCentralNeedQuery, ssCentralLoadBtn, ssCentralLoading, ssCentralLoadFailed, ssCentralEmptySong
ssSyncDisconnect, ssSyncHint, ssSyncImportPreviewTitle, ssSyncLastNever, ssSyncLastPre
ssSyncNeedPat, ssSyncNeedRepo, ssSyncNetFail, ssSyncNoIndex, ssSyncNoNew, ssSyncOwner, ssSyncPat
ssSyncPatHint, ssSyncPrivateTag, ssSyncPull, ssSyncPullDone, ssSyncPullDedup, ssSyncPullOne
ssSyncPullOneHint, ssSyncPullOneItem, ssSyncPullOneNotFound, ssSyncPullOneTitle, ssSyncPush
ssSyncPushDone, ssSyncPushDedup, ssSyncPushEmptySkipped, ssSyncMetaUpdated, ssSyncRelayBadPath
ssSyncRelayNoAuth, ssSyncRelayNotReady, ssSyncRelayRejected, ssSyncRelayTooLarge
ssSyncRelayUpstream, ssSyncRepo, ssSyncRevoked, ssSyncSave, ssSyncSaved, ssSyncScopeOnly
ssSyncTargetLabel, ssSyncTargetNone, ssSyncTitle, ssExtTitle, ssExtScopeHint, ssExtShareDoc
ssExtShareTpl, ssExtShareTheme, ssExtShareSettings, ssExtPullCloud, ssExtDownloadFile
ssExtPushCloud, ssExtDocPreviewTitle, ssExtTplPreviewTitle, ssExtThemePreviewTitle
ssExtSettingsPreviewTitle, ssExtDocSame, ssExtDocSameTitle, ssExtDocLibSame, ssExtDocEmpty
ssExtDocOverwritten, ssExtDocSavedAsSong, ssExtTplSameStyle, ssExtTplSameName, ssExtTplBlocked
ssExtTplWarn, ssExtTplConfirm, ssExtThemeThird, ssExtThemeSame, ssExtThemeUnknown, ssExtSetLang
ssExtSetTitleSlide, ssExtSetAiFirst, ssExtUnknownKind, ssExtUnknownVersion, ssExtEmpty
ssExtNoSelection, ssExtImported, ssExtExported, ssExtBlocked, ssExtPushed, ssExtGhIndexEmpty
ssExtOverwriteDoc, ssExtSaveAsSong, ssExtDocSections, ssExtSetIgnored, s2tFallbackNote, nettestBtn
nettestTitle, nettestRun, nettestRunning, nettestCopy, nettestCopied, nettestOk, nettestFail
nettestUnset, nettestLimited, nettestColRoute, nettestColResult, nettestColStatus, nettestColTtfb
nettestColTotal, nettestColSpeed, nettestColNote, nettestEnvLabel, nettestEnvWeb, nettestEnvDesktop
nettestDirect, nettestProxy, nettestSecRelay, nettestSecFetch, nettestSecLrclib, nettestSecGh
nettestErrTimeout, nettestErrCors, nettestErrNet, nettestErrHttp, nettestErrPage, nettestErrEmpty
nettestErrKey, nettestErrPageStatus, ytNoDescStatus, ytOpenPageHint, wmBlockedManual
wmBlockedKindConsent, wmBlockedKindCaptcha, wmBlockedKindEnableJs, wmBlockedKindLogin
wmBlockedKindAttention, wmBlockedRetryAsk, wmBlockedStopped, wmBlockedSkippedList
wmBlockedSkippedNext, wmBlockedSkipLabel, wmBlockedSkipList, wmBlockedSkipAuto, cdnAllFailed
streamDeniedStatus, streamMetaNoMatchStatus, tier2LoginBtn, tier2WebNote, tier2NoPopupNote
tier2PromptTitle, tier2PromptWhy, tier2PromptDomain, tier2PromptPassword, tier2PromptAfter
tier2PromptSession, tier2AcctCcli, tier2AcctYtmusic, tier2AcctMelon, tier2AcctBugs, tier2AcctGenie
tier2AcctUtanet, mxKeyLabel, mxKeyHint, mxKeySave, mxKeySaved, mxKeyInvalid, mxKeyNeeded
mxTestDirectOk, mxTestDirectFail, mxTestRelayOk, mxTestRelayFail, mxTestAuthFail, mxTestTimeout
mxTestOk, mxTestFail, mxSearching, mxSkip, mxSkipped, wmSearchStop, wmSearchPause, wmSearchResume
wmSearchPaused, wmSearchStopped, wmSearchStopping, wmEngineHintOverall, wmEngineTimeout
wmEngineBlocked, wmEngineUnavailable, tier2PromptOpen, tier2PromptCancel, tier2PopupOpened
tier2PopupClosedRetry, tier2Skipped, tier2LoginWallHint, tier2BlockedApple, tier2BlockedLyricFind
tier2GoOfficial, nettestDirectNote, nettestDesktopHint, nettestDesktopAuthNote, nettestSkippedAuth
nettestNoConsent, nettestNoGhSync, nettestModels, nettestResults, nettestReachOnly
nettestReportTitle, nettestFooterNote, tq17bGroupFilter, tq17bGroupAll, tq17bGroupNote
tq17bShapeLabel, tq17ThemeGenBottomBar, tq17ThemeGenFrameLine, tq17ThemeGenSideBars
tq17ThemeGenCircle, tq17ThemeGenDiamond, tq17ThemeGenDoubleBars, tq17ThemeGenTransBox
tq17ThemeGenTopBar, tq17ThemeGenTitleFrame, tq17ThemeGenTitleLines, tqThemeTopograph
tqThemeDigitalGrid, tqThemeFamily, tqThemeTheCove, tqThemeSearch, tqThemeChristmasLights
tqThemeClarityChaos, tqThemeDarkDistortion, tqThemeGoAndTell, tqThemeGradientMoves
tqThemeGradientWaves, tqThemeGrainyentsLight, tqThemeFaithIrl, tqThemeWatercolorSeasons
tqThemeWeAreTheChurch, tqThemeNpcc, tqThemeCmgW1Medium, tqThemeCmgW1Bold, tqThemeCmgW1Heavy
tqThemeCmgStreamBold, tqThemeCmgStreamCaps, tqThemeCmgW2Bar, tqThemeCmgW2Frame, tqThemeCmgW2Top
livelyDemoPlay, livelyDemoStop, livelyOver, livelyLineOver, livelyLineOverSolo, livelyLineOverRows
livelyStDone, livelyStCur, livelyStTodo, livelyStSkip, livelyProgDone, livelyProgItem, livelyLbTitle
livelyLbArtist, livelyLbCat, livelyLbLines, livelyLbChars, livelyLbTransPy, livelyLbSync
livelyLbGroup, livelyLbCap, livelyLbSize, livelyLbPages, livelyLbFmt, livelyLbThemes, livelyLbTarget
livelyLbLast, livelyLbPend, livelyLbConflict, livelyLbOk, livelyLbPos, livelyLbSizeW, livelyLbEffect
livelyLbName, livelyLbSlide, livelyLbDefault, csRecTitle, csRecSingle, csRecSnippet, csRecCapped
csRecCopy, csRecCopied, csRecCopyFail, csRecView, csRecExpand, csRecCollapse, csRecOther
csRecInProgress, csRecDone, csRecBasedOn, csRecCompareTrans, csRecTransVerified
csRecTransNotVerified, csRecTransUnavailable, csRecIncludeCentral, csRecCentralIncluded
csRecRefresh, csRecNoConsensus, csRecMixed, csRecSources, csRecTransPair, csRecTransRunning
csRecMerged, csRecTitleLabel, cspCollect, cspS2tOk, cspS2tPhrase, cspS2tFallback, cspCluster
cspProcessing, cspCount, cspDone, cspFail, cspEmpty, cspOnlyOne, cspExcludedShort, cspExcludedCap
cspUpdated, cspBatch, cspGroupSources, cspGroupLabel, cspSim, cspRows, cspTextArrived, cspKindSame
cspKindSim, cspNotGrouped, cspArrivedLabel, cspPendingLabel, cspSubSim, cspNone, nxToggle
nxNextLabel, nxAddNext, nxEditText, nxEditStyle, nxStyleTitle, nxCustomHint, nxSaved, nxStyleSaved
nxFont, nxSize, nxSizeMode, nxSizeModeRatio, nxSizeModePt, nxRatio, nxRatioA, nxRatioB, nxColor
nxBold, nxItalic, nxAlign, nxAlignLeft, nxAlignCenter, nxAlignRight, nxCancel, fbFailTitle
fbStagePush, fbStagePull, fbStageWrite, fbStageRead, fbStageParse, fbStageMerge, fbStageDownload
fbStageSubmit, fbStageGenerate, fbStagePreview, logTitle, logFilterAll, logFilterAllStatus
logStatusOk, logStatusFail, logStatusInfo, logExportJson, logExportTxt, logClear, logClearConfirm
logEmpty, logStats, logMore, fbkLogAttachLabel, fbkLogAttachEmpty, fbkPendingTitle, fbkPendingGo
fbkReplyTitle, fbkReplyView, fbkReplyOk, toastFail, toastStage, toastCode, toastReason, toastTime
toastReport, toastLater, toastCancel, toastMore, fbkContentLabel, fbkContentPh, fbkTypeLabel
fbkTypeIssue, fbkTypeSuggestion, fbkTypeOther, fbkContactLabel, fbkContactPh, fbkPrivacy
fbkPublicNote, fbkVersionLabel, fbkAttachLabel, fbkAttachBtn, fbkAttachHint, fbkAttachNote
fbkMyList, fbkWriteForm, fbkRefresh, fbkEmptyList, fbkIdLabel, fbkReplyLabel, fbkSubmitOk
fbkSubmitFail, fbkErrEmpty, fbkErrTooLong, fbkErrImageOnly, fbkErrTooMany, fbkErrFileTooBig
fbkErrBadType, fbkErrTotalTooBig, fbkErrStatus, fbkSending, fbkLoadingStatus, fbkCount, fbkStPending
fbkStSeen, fbkStDoing, fbkStWont, fbkStDone, fbkIssueLink, fwListLabel, fwListHint, fwWarnTitle
fwWarnBody, fwWarnTip, fwExportAnyway, pvBgLabel, pvBgPickImage, pvBgPickVideo, pvBgClear, pvBgNote
pvBgSetOk, pvBgCleared, pvBgErrDecode, pvBgErrTooBig, pvBgErrSave, pvBgErrType, pvBgVideoSet
pvBgVideoMissing, pvBgVideoTooBig, pvBgVideoTooBigRestore, pvBgVideoNotReady, pvBgVideoExportNote
pvBgVideoPptxFormat, pvBgVideoFormatOnly, pvBgPause, pvBgPlay
```

## 4. 测试

新增 tests/test_ui_align.cpp（登记 ui_align_tests）：5 主题 26 色变量 +
shadow 逐值、electronKey 别名、主题名四语、胶囊/pill/按钮配套色与渐变、
chrome 参数、模块/菜单/设置/补齐文案抽查、五语齐全与过审叫法。
625 checks 全过。既有 services_tests（i18n/主题骨架）仍过。

## 5. 未核实 / 待跟进

- app/mainwindow.cpp 样式表仍只用 background/text/buttonBg/buttonFg/border/
  buttonHoverBg/capsuleSelected* 旧字段，且把全部 QPushButton 涂成主按钮色
  （Electron 非主按钮为 surface 92% 半透明）；渐变与 chrome 模糊未在 Qt
  渲染层实现——数据已备齐，渲染对齐不在本子任务范围，未动 mainwindow。
- 主题切换的实际视觉（截图比对）、Win/Mac 真机渲染未验。
- UI_STRINGS 845 条已全量补入（逐格回读比对 0 不一致），翻译质量沿用 Electron 未审；FIXB2 296 条未收；
  themeSuffix 空 zh 的回退行为差异（Electron 回退 en）未在 Qt 复刻。
- Electron 页面另有硬编码中文（HTML 静态文本靠 UI_ZH_TO_KEY 反查翻译），
  本次只对齐文案表，未逐条核 HTML 静态文本覆盖率。

## 6. i18n 收尾（2026-12-16，动态模板 + 静态覆盖 + 主题名）

本节取代 §2/§3/§5 中「FIXB2 296 条未收」「未逐条核 HTML 静态文本」
「Electron 无 zh-TW 主题名」三处旧结论。生成器与扫描脚本在
`tools/gen/`（gen_i18n_dynamic.js 实读提取、scan_static.py 覆盖扫描，C7 已入仓），
数据文件勿手改，改基线后重跑生成器。

### 6.1 动态模板机制（core i18n_dynamic.hpp/cpp）

实读修正条数：FIXB2_TABLE 初表字面量 296 条（L24725），TITLEPAGE 块
运行时再 push 9 条（L24842），**运行时共 305 条**；另有 TRILANG_TOASTS
24 条（L24235，toast 专用）与 TRILANG_LIVEPROG 7 条（L24275，liveProg
专用）两张同类模式表。Qt 全部收进 `dynamicTextPatterns()` 共 336 条，
顺序即 Electron 匹配优先级（FIXB2 在外层先译、未命中才落 TRILANG，
故 API 带 channel：Toast/Live/Status/Any）。实测 31 条 TRILANG 样本
均被 FIXB2 先命中（同文已在 FIXB2 表内），TRILANG 仅在变量内含后缀
文本、FIXB2「首次出现」匹配失败时才真正命中（其为前缀+后缀匹配）。

语义逐条对齐 fixb2Match/RenderParallel/RenderTpl/Translate：首段须为
句首前缀（空首段无要求）；其余段按序首次出现、段间变量原样保留；
optional 段（12 条）缺席跳过；tail（16 条）末段后变量尾巴原样保留、
非 tail 多尾巴不命中；tpl 调序模板（7 条，仅 ja/ko）{v:i} 替换第 i 段
后变量、未知序号为空串；zh-CN 原样返回但报告 hit；未命中原样返回
hit=false。API：`translateDynamic(text, lang, channel)` 返回
{text, hit, index}；`missingDynamicTexts()` 完整性自检为空。

### 6.2 静态文本覆盖率核查

口径：index.html 全部静态中文文本节点（去 script/style，trim 后含汉字；
含 select/option——Electron walk 跳过 select 靠 TRILANG 补，Qt 一并核）。
共 533 节点 / 唯一 490 条。覆盖（唯一条）：初始 UI_STRINGS 845 表
198 条（40.4%）；运行时 UI_STRINGS 实为 1218 条（初表 845 + TRILANG_
STRINGS 215 + TRILANG_GUIDE 116 + TRILANG_EXTRA 7 + TITLEPAGE 5 +
NETPOLL 30 并入，无键覆盖），覆盖 420 条（85.7%）；Qt 原表 938 条
覆盖 199 条（40.6%，多「导入 .pro 文件」一条 menu.*）。
属性（placeholder/aria-label/title 等含汉字）108 处 / 唯一 104 组，
运行时表+占位池覆盖后未覆盖唯一值 28 个。

补齐（i18n_extra_data.inc，共 482 条，文案表 938 → 1420 条）：
运行时并入池未收 373 条原 key 全收；占位文 TRILANG_PLACEHOLDERS 13 条
（placeholder.* 前缀）；界面主题名 5 条（见 6.3）；静态未覆盖 68 条 +
属性未覆盖 23 条手工补译五语（static.*/aria.*/title.*，属性另 5 值与
静态同文复用）。补齐后覆盖 489/490 唯一条、532/533 节点，属性
104/104 组。唯一未覆盖为页脚「构建标识 · v1.8 · … · 工件预览」——
版本/构建标识非界面文案，不译（Qt 侧应显示自身构建标识）。
注：运行时表有 39 个 zh 值对应多个 key（UI_ZH_TO_KEY 后写覆盖），
静态唯一条中 25 条属此类歧义，Qt 按 key 取文案不受影响，仅 Electron
反查翻译时可能串条，已知不处理。

### 6.3 主题名五语

样式主题 34 个（tqTheme* 24 + tq17ThemeGen* 10）原已在表内五语齐全，
核对无缺。界面主题 5 个进表为 uiTheme.<electronKey>：zh/en/ja/ko 逐值
同 theme-manager.js（与 ui_theme 数据一致，测试锁定），zh-TW 补译
活力粉青/科技冰藍/經典暖紙/時尚紫羅蘭/液態玻璃。

### 6.4 测试

tests/test_i18n_dynamic.cpp（i18n_dynamic_tests）：336 条模板逐条一例
五语比对（期望由 Electron 原函数生成期算出）+ 可选段缺席 12 例 +
未命中/zh-CN/tail/tpl/channel 语义 + 表构成与 missing 检查 +
1420 条文案五语无缺失 + 主题名核对，11610 checks 全过。
test_ui_align 条数断言同步更新（938→1420、electronKeys 845→1218）。
