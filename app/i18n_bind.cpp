#include "i18n_bind.hpp"
#include <QRegularExpression>
#include <array>
namespace qti18n {
namespace {
struct Entry { const char* key; std::array<const char*, 5> texts; };
// 五语顺序同 core：zh-CN/zh-TW/en/ja/ko。Qt 独有文案补充表。
const Entry kEntries[] = {
    {"qt.runPipeline", {"清理并分页预览", "清理並分頁預覽", "Clean & paginate", "整理してページ分割", "정리 후 페이지 나누기"}},
    {"qt.importFileBtn", {"导入文件", "匯入檔案", "Import file", "ファイルをインポート", "파일 가져오기"}},
    {"qt.exportTxtBtn", {"导出.txt", "匯出.txt", "Export .txt", ".txt を書き出し", ".txt 내보내기"}},
    {"qt.exportProBtn", {"导出.pro", "匯出.pro", "Export .pro", ".pro を書き出し", ".pro 내보내기"}},
    {"qt.exportPptxBtn", {"导出.pptx", "匯出.pptx", "Export .pptx", ".pptx を書き出し", ".pptx 내보내기"}},
    {"qt.webSearch", {"全网搜索歌词", "全網搜尋歌詞", "Search lyrics on the web", "ウェブで歌詞を検索", "웹에서 가사 검색"}},
    {"qt.pasteLyricsPh", {"粘贴歌词…", "貼上歌詞…", "Paste lyrics…", "歌詞を貼り付け…", "가사 붙여넣기…"}},
    {"qt.pinyinPerChar", {"逐字拼音", "逐字拼音", "Pinyin per character", "1文字ごとのピンイン", "글자별 병음"}},
    {"qt.pinyinTone", {"拼音带音调", "拼音帶聲調", "Pinyin with tones", "声調付きピンイン", "성조 포함 병음"}},
    {"qt.titleFollow", {"歌名页跟随整首最长行规则", "歌名頁跟隨整首最長行規則", "Title slide follows longest-line rule", "タイトルは最長行ルールに従う", "제목 슬라이드 최장 행 규칙 따르기"}},
    {"qt.maxCharsPrefix", {"每页最多字数 ", "每頁最多字數 ", "Max characters per page ", "1ページ最大文字数 ", "페이지당 최대 글자 수 "}},
    {"qt.maxLinesPrefix", {"每页最多行数 ", "每頁最多行數 ", "Max lines per page ", "1ページ最大行数 ", "페이지당 최대 행 수 "}},
    {"qt.fontSystem", {"字体（系统枚举）", "字體（系統列舉）", "Font (system list)", "フォント（システム一覧）", "글꼴 (시스템 목록)"}},
    {"qt.zhSizePrefix", {"歌词字号（720 高基准）", "歌詞字號（720 高基準）", "Lyric size (720p baseline)", "歌詞サイズ（720基準）", "가사 크기 (720 기준)"}},
    {"qt.textColorPh", {"文字颜色 #rrggbb", "文字顏色 #rrggbb", "Text color #rrggbb", "文字色 #rrggbb", "글자 색상 #rrggbb"}},
    {"qt.lineHeightPrefix", {"行距倍数 ", "行距倍數 ", "Line spacing × ", "行間倍率 ", "줄 간격 배율 "}},
    {"qt.sectionNamePh", {"段落名", "段落名", "Section name", "段落名", "단락 이름"}},
    {"qt.rename", {"改名", "更名", "Rename", "名前を変更", "이름 바꾸기"}},
    {"qt.moveUp", {"上移", "上移", "Move up", "上へ", "위로"}},
    {"qt.moveDown", {"下移", "下移", "Move down", "下へ", "아래로"}},
    {"qt.removeSection", {"删除段落", "刪除段落", "Delete section", "段落を削除", "단락 삭제"}},
    {"qt.addSection", {"新增段落", "新增段落", "Add section", "段落を追加", "단락 추가"}},
    {"qt.applyAlignLh", {"应用对齐/行距", "套用對齊/行距", "Apply alignment/spacing", "配置/行間を適用", "정렬/줄 간격 적용"}},
    {"qt.lineNoPrefix", {"行号 ", "行號 ", "Line ", "行番号 ", "행 번호 "}},
    {"qt.startCharPrefix", {"起字 ", "起字 ", "From char ", "開始文字 ", "시작 글자 "}},
    {"qt.endCharPrefix", {"止字 ", "止字 ", "To char ", "終了文字 ", "끝 글자 "}},
    {"qt.applyCharFormat", {"应用逐字格式", "套用逐字格式", "Apply per-character format", "文字単位の書式を適用", "글자별 서식 적용"}},
    {"qt.applyLineFormat", {"应用逐句格式", "套用逐句格式", "Apply per-line format", "行単位の書式を適用", "행별 서식 적용"}},
    {"qt.applyTitleCharFormat", {"歌名逐字格式", "歌名逐字格式", "Title per-character format", "タイトル文字単位の書式", "제목 글자별 서식"}},
    {"qt.applyArtistCharFormat", {"歌手逐字格式", "歌手逐字格式", "Artist per-character format", "歌手文字単位の書式", "가수 글자별 서식"}},
    {"qt.decoNone", {"无装饰", "無裝飾", "No decoration", "装飾なし", "장식 없음"}},
    {"qt.decoH", {"上下横线", "上下橫線", "Top/bottom lines", "上下の横線", "위아래 가로선"}},
    {"qt.decoV", {"左侧竖线", "左側豎線", "Left vertical line", "左の縦線", "왼쪽 세로선"}},
    {"qt.decoCorners", {"四角「」", "四角「」", "Corner brackets", "四隅「」", "네 모서리 「」"}},
    {"qt.decoFrame", {"边框", "邊框", "Frame", "枠", "테두리"}},
    {"qt.applyThemeBtn", {"应用所选主题", "套用所選主題", "Apply selected theme", "選択テーマを適用", "선택한 테마 적용"}},
    {"qt.exportProThemeEach", {"导出 .proTheme（各页分别文件）", "匯出 .proTheme（各頁分別檔案）", "Export .proTheme (one file per page)", ".proTheme を書き出し（ページ別）", ".proTheme 내보내기 (페이지별 파일)"}},
    {"qt.saveTemplate", {"保存为模板", "儲存為範本", "Save as template", "テンプレートとして保存", "템플릿으로 저장"}},
    {"qt.deleteTemplate", {"删除模板", "刪除範本", "Delete template", "テンプレートを削除", "템플릿 삭제"}},
    {"qt.englishLine", {"英文译文行", "英文譯文行", "English translation line", "英語訳の行", "영어 번역 행"}},
    {"qt.translateNote", {"拼音逐字一一对应（必须），带音调可选（导入页开关，默认带调）；翻译直连优先、备用线路兜底，未配置密钥时走无密钥机翻。", "拼音逐字一一對應（必須），帶聲調可選（匯入頁開關，預設帶調）；翻譯直連優先、備用線路兜底，未設定金鑰時走無金鑰機翻。", "Pinyin is per character (required), tones optional (toggle on Import, on by default); translation is direct first with the backup route as fallback, and uses keyless machine translation without a key.", "ピンインは1文字ごとに対応（必須）、声調は任意（インポート画面で切替、既定オン）。翻訳は直接接続を優先し予備回線で補完、キー未設定時はキー不要の機械翻訳を使います。", "병음은 글자별로 대응(필수), 성조는 선택(가져오기 화면 토글, 기본 켜짐). 번역은 직접 연결 우선, 예비 회선으로 보완하며 키가 없으면 키 없는 기계 번역을 사용합니다."}},
    {"qt.translateCurrentBtn", {"翻译当前歌词", "翻譯目前歌詞", "Translate current lyrics", "現在の歌詞を翻訳", "현재 가사 번역"}},
    {"qt.targetLangLabel", {"目标语言", "目標語言", "Target language", "対象言語", "대상 언어"}},
    {"qt.translateResultLabel", {"译文（可编辑，确认后再填入）", "譯文（可編輯，確認後再填入）", "Translation (editable; apply when ready)", "訳文（編集可能、確認後に反映）", "번역문 (편집 가능, 확인 후 적용)"}},
    {"qt.translateResultPh", {"译文将显示在这里，不会直接覆盖原文", "譯文將顯示在這裡，不會直接覆蓋原文", "The translation appears here and never overwrites the original directly", "訳文はここに表示され、原文を直接上書きしません", "번역문이 여기에 표시되며 원문을 직접 덮어쓰지 않습니다"}},
    {"qt.applyTranslationBtn", {"填入译文行", "填入譯文行", "Apply to translation lines", "訳文行に反映", "번역 행에 적용"}},
    {"qt.translateKeyLabel", {"可选 API 密钥（留空走无密钥机翻）", "可選 API 金鑰（留空走無金鑰機翻）", "Optional API key (leave empty for keyless machine translation)", "任意のAPIキー（空欄ならキー不要の機械翻訳）", "선택 API 키 (비우면 키 없는 기계 번역)"}},
    {"qt.translateKeyPh", {"输入后保存到本地，不回显", "輸入後儲存到本地，不回顯", "Saved locally after entry; never shown back", "入力後にローカル保存し、再表示しません", "입력 후 로컬에 저장하며 다시 표시하지 않습니다"}},
    {"qt.saveTranslateKeyBtn", {"保存密钥", "儲存金鑰", "Save key", "キーを保存", "키 저장"}},
    {"qt.clearTranslateKeyBtn", {"清除密钥", "清除金鑰", "Clear key", "キーを消去", "키 지우기"}},
    {"qt.translateKeySet", {"密钥已配置（不回显）", "金鑰已設定（不回顯）", "Key configured (not shown)", "キー設定済み（非表示）", "키 설정됨 (표시 안 함)"}},
    {"qt.translateKeyUnset", {"未配置密钥，走无密钥机翻", "未設定金鑰，走無金鑰機翻", "No key; keyless machine translation", "キー未設定。キー不要の機械翻訳", "키 없음. 키 없는 기계 번역"}},
    {"qt.translateKeySaved", {"密钥已保存到本地（不回显）", "金鑰已儲存到本地（不回顯）", "Key saved locally (not shown back)", "キーをローカル保存しました（非表示）", "키를 로컬에 저장했습니다 (표시 안 함)"}},
    {"qt.translateKeySaveFailed", {"密钥保存失败", "金鑰儲存失敗", "Failed to save key", "キーの保存に失敗", "키 저장 실패"}},
    {"qt.translateKeyCleared", {"密钥已清除，走无密钥机翻", "金鑰已清除，走無金鑰機翻", "Key cleared; keyless machine translation", "キーを消去。キー不要の機械翻訳", "키 지움. 키 없는 기계 번역"}},
    {"qt.translateKeyEmpty", {"请先输入密钥再保存（留空走无密钥机翻）", "請先輸入金鑰再儲存（留空走無金鑰機翻）", "Enter a key first (or leave empty for keyless machine translation)", "先にキーを入力してください（空欄ならキー不要の機械翻訳）", "먼저 키를 입력하세요 (비우면 키 없는 기계 번역)"}},
    {"qt.translateWorking", {"正在翻译为%1…", "正在翻譯為%1…", "Translating into %1…", "%1へ翻訳中…", "%1(으)로 번역 중…"}},
    {"qt.translateDoneLang", {"翻译完成（%1），请确认后填入译文行", "翻譯完成（%1），請確認後填入譯文行", "Translation done (%1); review, then apply to translation lines", "翻訳完了（%1）。確認後に訳文行へ反映してください", "번역 완료 (%1). 확인 후 번역 행에 적용하세요"}},
    {"qt.translateBusy", {"翻译正在进行，请稍候", "翻譯正在進行，請稍候", "Translation in progress; please wait", "翻訳中です。お待ちください", "번역 중입니다. 기다려 주세요"}},
    {"qt.translateApplied", {"已填入译文行（%1 行），原文未改动", "已填入譯文行（%1 行），原文未改動", "Applied to translation lines (%1 lines); original unchanged", "訳文行に反映しました（%1行）。原文は変更なし", "번역 행에 적용했습니다 (%1행). 원문 변경 없음"}},
    {"qt.translateApplyMismatch", {"译文 %1 行与歌词 %2 行不一致，未填入；请在译文区改齐行数再填", "譯文 %1 行與歌詞 %2 行不一致，未填入；請在譯文區改齊行數再填", "Translation has %1 lines but lyrics have %2; not applied. Fix the line count in the translation area first", "訳文%1行と歌詞%2行が一致しないため未反映。訳文欄で行数を合わせてください", "번역 %1행과 가사 %2행이 달라 적용하지 않았습니다. 번역 영역에서 행 수를 맞추세요"}},
    {"qt.loadSelected", {"载入所选歌", "載入所選歌", "Load selected song", "選択した曲を読み込む", "선택한 곡 불러오기"}},
    {"qt.deleteSelectedSong", {"删除所选歌", "刪除所選歌", "Delete selected song", "選択した曲を削除", "선택한 곡 삭제"}},
    {"qt.deleteCategory", {"删除分类", "刪除分類", "Delete category", "カテゴリを削除", "분류 삭제"}},
    {"qt.exportLibraryJson", {"导出歌库.json", "匯出歌庫.json", "Export library .json", "ライブラリ .json を書き出し", "라이브러리 .json 내보내기"}},
    {"qt.importLibraryJson", {"导入歌库.json", "匯入歌庫.json", "Import library .json", "ライブラリ .json を読み込み", "라이브러리 .json 가져오기"}},
    {"qt.feedback", {"意见反馈", "意見回饋", "Feedback", "フィードバック", "의견 보내기"}},
    {"qt.fontHintOk", {"在 Windows/WPS 自带字体清单内，换电脑不易 fallback。", "在 Windows/WPS 自帶字體清單內，換電腦不易 fallback。", "In the Windows/WPS bundled font list; unlikely to fall back on another PC.", "Windows/WPS 標準フォント一覧内。他のPCでも代替されにくいです。", "Windows/WPS 기본 글꼴 목록에 있어 다른 PC에서도 대체될 가능성이 낮습니다."}},
    {"qt.fontHintWarn", {"不在 Windows/WPS 自带清单内：教会电脑未装此字体时会 fallback，建议改用清单内字体。", "不在 Windows/WPS 自帶清單內：教會電腦未裝此字體時會 fallback，建議改用清單內字體。", "Not in the Windows/WPS bundled list: it will fall back if the church PC lacks this font; prefer a listed font.", "Windows/WPS 標準一覧外：教会PCに無い場合は代替されます。一覧内のフォント推奨。", "Windows/WPS 기본 목록에 없습니다. 교회 PC에 없으면 대체되므로 목록 내 글꼴을 권장합니다."}},
    {"qt.noSectionName", {"（无段落名）", "（無段落名）", "(no section name)", "（段落名なし）", "(단락 이름 없음)"}},
    {"qt.sectionLines", {" · %1 行", " · %1 行", " · %1 lines", " · %1 行", " · %1행"}},
    {"qt.pending", {"（待实现）", "（待實現）", " (coming soon)", "（未実装）", " (준비 중)"}},
    {"qt.importLyricsFile", {"导入歌词文件", "匯入歌詞檔案", "Import lyric file", "歌詞ファイルをインポート", "가사 파일 가져오기"}},
    {"qt.filterLyrics", {"歌词/字幕/歌谱 (*.txt *.md *.lrc *.srt *.vtt *.ass *.pdf *.png *.jpg *.jpeg);;所有文件 (*)", "歌詞/字幕/歌譜 (*.txt *.md *.lrc *.srt *.vtt *.ass *.pdf *.png *.jpg *.jpeg);;所有檔案 (*)", "Lyrics/subtitles/sheets (*.txt *.md *.lrc *.srt *.vtt *.ass *.pdf *.png *.jpg *.jpeg);;All files (*)", "歌詞/字幕/楽譜 (*.txt *.md *.lrc *.srt *.vtt *.ass *.pdf *.png *.jpg *.jpeg);;すべてのファイル (*)", "가사/자막/악보 (*.txt *.md *.lrc *.srt *.vtt *.ass *.pdf *.png *.jpg *.jpeg);;모든 파일 (*)"}},
    {"qt.filterText", {"文本 (*.txt)", "文字 (*.txt)", "Text (*.txt)", "テキスト (*.txt)", "텍스트 (*.txt)"}},
    {"qt.chooseExportFolder", {"选择导出文件夹", "選擇匯出資料夾", "Choose export folder", "書き出しフォルダを選択", "내보내기 폴더 선택"}},
    {"qt.chooseExportDir", {"选择导出目录", "選擇匯出目錄", "Choose export directory", "書き出し先を選択", "내보내기 폴더 선택"}},
    {"qt.libraryJsonName", {"歌库.json", "歌庫.json", "library.json", "ライブラリ.json", "라이브러리.json"}},
    {"qt.emptyLyrics", {"歌词为空，请先输入歌词", "歌詞為空，請先輸入歌詞", "Lyrics are empty; enter lyrics first", "歌詞が空です。先に入力してください", "가사가 비어 있습니다. 먼저 입력하세요"}},
    {"qt.noLyricLines", {"没有识别到歌词行", "沒有識別到歌詞行", "No lyric lines recognized", "歌詞行を認識できませんでした", "가사 행을 인식하지 못했습니다"}},
    {"qt.paginateDone", {"分页完成：共 %1 页", "分頁完成：共 %1 頁", "Pagination done: %1 pages", "ページ分割完了：全 %1 ページ", "페이지 나누기 완료: 총 %1페이지"}},
    {"qt.cannotWrite", {"无法写入文件：%1", "無法寫入檔案：%1", "Cannot write file: %1", "ファイルに書き込めません：%1", "파일에 쓸 수 없습니다: %1"}},
    {"qt.writeFailed", {"写入失败：%1", "寫入失敗：%1", "Write failed: %1", "書き込みに失敗：%1", "쓰기 실패: %1"}},
    {"qt.cannotWriteName", {"无法写入 %1", "無法寫入 %1", "Cannot write %1", "%1 に書き込めません", "%1 에 쓸 수 없습니다"}},
    {"qt.cannotRead", {"无法读取文件：%1", "無法讀取檔案：%1", "Cannot read file: %1", "ファイルを読み込めません：%1", "파일을 읽을 수 없습니다: %1"}},
    {"qt.exported", {"已导出 %1", "已匯出 %1", "Exported %1", "%1 を書き出しました", "%1 내보냈습니다"}},
    {"qt.imported", {"已导入 %1", "已匯入 %1", "Imported %1", "%1 を読み込みました", "%1 가져왔습니다"}},
    {"qt.importedNotice", {"已导入 %1（%2）", "已匯入 %1（%2）", "Imported %1 (%2)", "%1 を読み込みました（%2）", "%1 가져왔습니다 (%2)"}},
    {"qt.proGenFailed", {".pro 生成失败", ".pro 產生失敗", ".pro generation failed", ".pro 生成に失敗", ".pro 생성 실패"}},
    {"qt.pptxGenFailed", {".pptx 生成失败", ".pptx 產生失敗", ".pptx generation failed", ".pptx 生成に失敗", ".pptx 생성 실패"}},
    {"qt.proThemeExported", {".proTheme 已导出 %1 个文件", ".proTheme 已匯出 %1 個檔案", "Exported %1 .proTheme files", ".proTheme を %1 件書き出しました", ".proTheme 파일 %1개 내보냈습니다"}},
    {"qt.cleanDoneGarble", {"智能清理完成，删除乱码 %1 处", "智慧清理完成，刪除亂碼 %1 處", "Smart cleanup done; removed %1 garbled spots", "スマート整理完了。文字化け %1 件を削除", "스마트 정리 완료, 깨진 문자 %1곳 삭제"}},
    {"qt.sheetDone", {"谱面过滤＋分组完成", "譜面過濾＋分組完成", "Sheet filter & grouping done", "楽譜フィルタ＋グループ化完了", "악보 필터 + 그룹화 완료"}},
    {"qt.organizeDone", {"智能整理结构完成", "智慧整理結構完成", "Smart structure done", "スマート構造整理完了", "스마트 구조 정리 완료"}},
    {"qt.titleEmptyLibrary", {"歌名为空，不能保存到歌库", "歌名為空，不能儲存到歌庫", "Title is empty; cannot save to library", "曲名が空のためライブラリに保存できません", "제목이 비어 있어 라이브러리에 저장할 수 없습니다"}},
    {"qt.saveLibraryFailed", {"保存到歌库失败", "儲存到歌庫失敗", "Failed to save to library", "ライブラリへの保存に失敗", "라이브러리 저장 실패"}},
    {"qt.savedLibrary", {"已保存到歌库，共 %1 首", "已儲存到歌庫，共 %1 首", "Saved to library; %1 songs total", "ライブラリに保存。全 %1 曲", "라이브러리에 저장, 총 %1곡"}},
    {"qt.libraryImported", {"歌库导入完成，共 %1 首", "歌庫匯入完成，共 %1 首", "Library import done; %1 songs total", "ライブラリ読み込み完了。全 %1 曲", "라이브러리 가져오기 완료, 총 %1곡"}},
    {"qt.selectSection", {"请先选择段落", "請先選擇段落", "Select a section first", "先に段落を選択してください", "먼저 단락을 선택하세요"}},
    {"qt.selectTheme", {"请先选择主题", "請先選擇主題", "Select a theme first", "先にテーマを選択してください", "먼저 테마를 선택하세요"}},
    {"qt.noPages", {"尚无分页内容", "尚無分頁內容", "No paginated content yet", "ページ分割済み内容がまだありません", "아직 페이지 내용이 없습니다"}},
    {"qt.targetDirMissing", {"目标目录不存在", "目標目錄不存在", "Target directory does not exist", "対象フォルダが存在しません", "대상 폴더가 없습니다"}},
    {"qt.translateDone", {"翻译完成", "翻譯完成", "Translation done", "翻訳完了", "번역 완료"}},
    {"qt.translateNoKey", {"翻译未配置密钥，已走无密钥机翻或保留原文", "翻譯未設定金鑰，已走無金鑰機翻或保留原文", "No translation key configured; keyless machine translation used or original kept", "翻訳キー未設定。キー不要の機械翻訳を使用、または原文保持", "번역 키가 없어 키 없는 기계 번역을 사용하거나 원문 유지"}},
    {"qt.noLyricsTranslate", {"尚无歌词可翻译", "尚無歌詞可翻譯", "No lyrics to translate yet", "翻訳する歌詞がまだありません", "아직 번역할 가사가 없습니다"}},
    {"qt.searchRestricted", {"搜索受限：部分引擎被限流/验证码拦截，结果可能不全，可稍后再试或换备用线路。", "搜尋受限：部分引擎被限流/驗證碼攔截，結果可能不全，可稍後再試或換備用線路。", "Search restricted: some engines are rate-limited or captcha-blocked; results may be incomplete. Retry later or use the backup route.", "検索制限：一部エンジンがレート制限/認証で遮断され結果が不完全な場合があります。後で再試行するか予備回線を使ってください。", "검색 제한: 일부 엔진이 속도 제한/캡차로 차단되어 결과가 불완전할 수 있습니다. 나중에 다시 시도하거나 예비 회선을 사용하세요."}},
    {"qt.searchDone", {"全网搜索完成：%1 条候选（比对推荐只供复制，不覆盖原文）", "全網搜尋完成：%1 條候選（比對推薦只供複製，不覆蓋原文）", "Web search done: %1 candidates (recommendation is for copying only; original not overwritten)", "ウェブ検索完了：候補 %1 件（推奨はコピー用、原文は上書きしません）", "웹 검색 완료: 후보 %1개 (추천은 복사용, 원문 덮어쓰지 않음)"}},
    {"qt.searchError", {"全网搜索：%1", "全網搜尋：%1", "Web search: %1", "ウェブ検索：%1", "웹 검색: %1"}},
    {"qt.searchNone", {"全网搜索：无结果", "全網搜尋：無結果", "Web search: no results", "ウェブ検索：結果なし", "웹 검색: 결과 없음"}},
    {"qt.searchIdle", {"全网搜索：直连优先、备用线路兜底", "全網搜尋：直連優先、備用線路兜底", "Web search: direct first, backup route as fallback", "ウェブ検索：直接接続優先、予備回線で補完", "웹 검색: 직접 연결 우선, 예비 회선 보완"}},
    {"qt.searchResultsTitle", {"搜索结果（来源 · 标题 · 片段；双击有正文的候选填入）", "搜尋結果（來源 · 標題 · 片段；雙擊有正文的候選填入）", "Search results (source · title · snippet; double-click a candidate with text to fill in)", "検索結果（出典 · タイトル · 抜粋。本文のある候補をダブルクリックで入力）", "검색 결과 (출처 · 제목 · 발췌; 본문이 있는 후보를 더블클릭해 채우기)"}},
    {"qt.searchApplyCandidate", {"填入所选候选", "填入所選候選", "Fill in selected candidate", "選択した候補を入力", "선택한 후보 채우기"}},
    {"qt.searchApplyRecommend", {"填入推荐文本", "填入推薦文本", "Fill in recommended text", "おすすめテキストを入力", "추천 텍스트 채우기"}},
    {"qt.searchRecommendNone", {"暂无共识推荐（多来源未成共识时不硬推；高亮行 = 仅推荐来源有此行，待核对）", "暫無共識推薦（多來源未成共識時不硬推；高亮行 = 僅推薦來源有此行，待核對）", "No consensus recommendation yet (not forced when sources disagree; highlighted lines appear only in the recommended source)", "コンセンサス推奨はまだありません（不一致時は無理に推奨しません。ハイライト行は推奨出典のみ）", "아직 합의 추천 없음 (출처가 일치하지 않으면 강제 추천하지 않음; 강조 행은 추천 출처에만 있음)"}},
    {"qt.searchNeedsFetch", {"该候选只有标题/片段、正文未抓取，未填入；可先看片段或换一条有正文的候选。", "該候選只有標題/片段、正文未抓取，未填入；可先看片段或換一條有正文的候選。", "This candidate has only a title/snippet and no fetched text, so nothing was filled in.", "この候補はタイトル/抜粋のみで本文未取得のため入力していません。", "이 후보는 제목/발췌만 있고 본문이 없어 채우지 않았습니다."}},
    {"qt.searchApplied", {"已填入输入框，请核对后再清理分页。", "已填入輸入框，請核對後再清理分頁。", "Filled into the input box; please check before cleaning/paginating.", "入力欄に入れました。確認してから整理・分割してください。", "입력란에 채웠습니다. 확인 후 정리/나누기를 하세요."}},
    {"qt.searchRunning", {"全网搜索中…（直连优先，备用线路兜底）", "全網搜尋中…（直連優先，備用線路兜底）", "Searching the web… (direct first, backup route as fallback)", "ウェブ検索中…（直接接続優先、予備回線で補完）", "웹 검색 중… (직접 연결 우선, 예비 회선 보완)"}},
    {"qt.ocrAvailable", {"OCR 识别组件可用（随包优先）", "OCR 識別元件可用（隨包優先）", "OCR component available (bundled first)", "OCR コンポーネント利用可能（同梱優先）", "OCR 구성 요소 사용 가능 (번들 우선)"}},
    {"qt.selectLibrarySong", {"请先选择歌库中的歌", "請先選擇歌庫中的歌", "Select a song in the library first", "先にライブラリの曲を選択してください", "먼저 라이브러리 곡을 선택하세요"}},
    {"qt.librarySongNotFound", {"歌库中找不到所选歌", "歌庫中找不到所選歌", "Selected song not found in library", "選択した曲がライブラリにありません", "선택한 곡을 라이브러리에서 찾을 수 없습니다"}},
    {"qt.loadedLibrarySong", {"已载入歌库歌曲：%1", "已載入歌庫歌曲：%1", "Loaded library song: %1", "ライブラリの曲を読み込みました：%1", "라이브러리 곡 불러옴: %1"}},
    {"qt.deletedLibrarySong", {"已删除歌库歌曲", "已刪除歌庫歌曲", "Library song deleted", "ライブラリの曲を削除しました", "라이브러리 곡 삭제됨"}},
    {"qt.categoryNameEmpty", {"分类名为空", "分類名為空", "Category name is empty", "カテゴリ名が空です", "분류 이름이 비어 있습니다"}},
    {"qt.parentCategoryNotFound", {"找不到父分类", "找不到父分類", "Parent category not found", "親カテゴリが見つかりません", "상위 분류를 찾을 수 없습니다"}},
    {"qt.renameCategoryFailed", {"分类改名失败", "分類更名失敗", "Failed to rename category", "カテゴリ名の変更に失敗", "분류 이름 바꾸기 실패"}},
    {"qt.categoryNotFound", {"找不到分类", "找不到分類", "Category not found", "カテゴリが見つかりません", "분류를 찾을 수 없습니다"}},
    {"qt.libraryEmptyExport", {"歌库还是空的，没有可导出的歌", "歌庫還是空的，沒有可匯出的歌", "Library is empty; nothing to export", "ライブラリが空で書き出す曲がありません", "라이브러리가 비어 있어 내보낼 곡이 없습니다"}},
    {"qt.folderExportCancelled", {"已取消文件夹导出", "已取消資料夾匯出", "Folder export cancelled", "フォルダ書き出しをキャンセルしました", "폴더 내보내기 취소됨"}},
    {"qt.cannotCreateFolder", {"无法创建导出文件夹", "無法建立匯出資料夾", "Cannot create export folder", "書き出しフォルダを作成できません", "내보내기 폴더를 만들 수 없습니다"}},
    {"qt.exportedFolder", {"已导出到文件夹（%1 个文件）", "已匯出到資料夾（%1 個檔案）", "Exported to folder (%1 files)", "フォルダへ書き出しました（%1 件）", "폴더로 내보냈습니다 (%1개 파일)"}},
    {"qt.templateNameEmpty", {"模板名为空", "範本名為空", "Template name is empty", "テンプレート名が空です", "템플릿 이름이 비어 있습니다"}},
    {"qt.templateSaved", {"已保存样式模板：%1", "已儲存樣式範本：%1", "Style template saved: %1", "スタイルテンプレートを保存：%1", "스타일 템플릿 저장: %1"}},
    {"qt.templateApplied", {"已应用样式模板：%1", "已套用樣式範本：%1", "Style template applied: %1", "スタイルテンプレートを適用：%1", "스타일 템플릿 적용: %1"}},
    {"qt.templateNotFound", {"找不到样式模板", "找不到樣式範本", "Style template not found", "スタイルテンプレートが見つかりません", "스타일 템플릿을 찾을 수 없습니다"}},
    {"qt.charFormatApplied", {"逐字格式已应用", "逐字格式已套用", "Per-character format applied", "文字単位の書式を適用しました", "글자별 서식 적용됨"}},
    {"qt.charFormatFailed", {"逐字格式应用失败（段/行/区间无效）", "逐字格式套用失敗（段/行/區間無效）", "Per-character format failed (invalid section/line/range)", "文字単位の書式に失敗（段落/行/範囲が無効）", "글자별 서식 실패 (단락/행/범위 무효)"}},
    {"qt.lineFormatApplied", {"逐句格式已应用", "逐句格式已套用", "Per-line format applied", "行単位の書式を適用しました", "행별 서식 적용됨"}},
    {"qt.lineFormatFailed", {"逐句格式应用失败（段/行无效）", "逐句格式套用失敗（段/行無效）", "Per-line format failed (invalid section/line)", "行単位の書式に失敗（段落/行が無効）", "행별 서식 실패 (단락/행 무효)"}},
    {"qt.appliedTheme", {"已应用主题 %1", "已套用主題 %1", "Theme applied: %1", "テーマを適用：%1", "테마 적용: %1"}},
    {"qt.updateCheck", {"更新检查：%1", "更新檢查：%1", "Update check: %1", "アップデート確認：%1", "업데이트 확인: %1"}},
    {"qt.updateLatest", {"已是最新或未配置线路", "已是最新或未設定線路", "Up to date or route not configured", "最新版、または回線未設定", "최신 버전이거나 회선 미설정"}},
    {"qt.updateChecking", {"正在检查更新…", "正在檢查更新…", "Checking for updates…", "アップデートを確認中…", "업데이트 확인 중…"}},
    {"qt.updateAvailable", {"发现新版本 %1：%2", "發現新版本 %1：%2", "New version %1 available: %2", "新しいバージョン %1 があります：%2", "새 버전 %1 사용 가능: %2"}},
    {"qt.updateLatestVersion", {"已是最新版本（%1）", "已是最新版本（%1）", "Up to date (%1)", "最新版です（%1）", "최신 버전입니다 (%1)"}},
    {"qt.updateFailed", {"检查更新失败：%1", "檢查更新失敗：%1", "Update check failed: %1", "アップデート確認に失敗：%1", "업데이트 확인 실패: %1"}},
    {"qt.enzonicUsageTitle", {"备用线路流量", "備用線路流量", "Backup route data usage", "予備回線のデータ使用量", "예비 회선 데이터 사용량"}},
    {"qt.enzonicUsageBody", {"备用线路本月已用 %1 GB / %2 GB（%3%）", "備用線路本月已用 %1 GB / %2 GB（%3%）", "Backup route used this month: %1 GB / %2 GB (%3%)", "予備回線の今月の使用量: %1 GB / %2 GB（%3%）", "예비 회선 이번 달 사용량: %1 GB / %2 GB (%3%)"}},
    {"qt.enzonicUsageServerNote", {"口径：服务端汇总（全账号本月用量）。", "口徑：服務端彙總（全帳號本月用量）。", "Basis: server summary (whole account, this month).", "基準: サーバー集計（アカウント全体の今月分）。", "기준: 서버 집계(전체 계정 이번 달)."}},
    {"qt.enzonicUsageLocalNote", {"口径：本地估算（仅本机经备用线路下载累计，自然月重置，不含其它设备/用途）。", "口徑：本地估算（僅本機經備用線路下載累計，自然月重置，不含其它裝置/用途）。", "Basis: local estimate (this device's backup-route downloads only, resets monthly; excludes other devices/uses).", "基準: ローカル推定（この端末の予備回線ダウンロードのみ、月次リセット、他端末・他用途は含まない）。", "기준: 로컬 추정(이 기기의 예비 회선 다운로드만, 매월 초기화, 다른 기기/용도 제외)."}},
    {"qt.enzonicUsageLocalPart", {"其中本机累计 %1 GB。", "其中本機累計 %1 GB。", "Of which this device: %1 GB.", "うちこの端末分: %1 GB。", "이 중 이 기기: %1 GB."}},
    {"qt.enzonicUsagePeriod", {"计费周期至 %1。", "計費週期至 %1。", "Billing period ends %1.", "請求期間終了: %1。", "청구 기간 종료: %1."}},
    {"qt.enzonicUsageAlert", {"提醒：备用线路流量已达 %1%，请留意本月用量。", "提醒：備用線路流量已達 %1%，請留意本月用量。", "Notice: backup route data has reached %1% this month.", "お知らせ: 予備回線のデータが今月 %1% に達しました。", "알림: 예비 회선 데이터가 이번 달 %1%에 도달했습니다."}},
    {"qt.enzonicUsageExhausted", {"备用线路本月流量已用满，已自动切换到其它线路下载。", "備用線路本月流量已用滿，已自動切換到其它線路下載。", "Backup route data is used up this month; downloads switched to other routes automatically.", "予備回線の今月のデータを使い切りました。ダウンロードは他の回線へ自動切替済みです。", "예비 회선 이번 달 데이터를 모두 사용해 다운로드를 다른 회선으로 자동 전환했습니다."}},
    {"qt.enzonicUsageRefresh", {"刷新", "重新整理", "Refresh", "更新", "새로고침"}},
    {"qt.feedbackTitlePh", {"标题（简要说明问题）", "標題（簡要說明問題）", "Title (brief summary)", "タイトル（概要）", "제목 (간단한 요약)"}},
    {"qt.feedbackBodyPh", {"详细描述：发生了什么、期望怎样、复现步骤…", "詳細描述：發生了什麼、期望怎樣、重現步驟…", "Details: what happened, what you expected, steps to reproduce…", "詳細：何が起きたか、期待する動作、再現手順…", "자세히: 무슨 일이 있었는지, 기대한 결과, 재현 단계…"}},
    {"qt.feedbackContactPh", {"联系方式（可选，不会公开）", "聯絡方式（可選，不會公開）", "Contact (optional, not published)", "連絡先（任意、公開されません）", "연락처 (선택, 공개되지 않음)"}},
    {"qt.feedbackContactNote", {"提交将在浏览器打开 GitHub 预填页面，由你确认后发送；联系方式不会写入公开页面。", "提交將在瀏覽器開啟 GitHub 預填頁面，由你確認後傳送；聯絡方式不會寫入公開頁面。", "Submitting opens a prefilled GitHub page in your browser for you to confirm; your contact is not written to the public page.", "送信するとブラウザで GitHub の入力済みページが開き、確認後に送信できます。連絡先は公開ページに書かれません。", "제출하면 브라우저에 미리 채워진 GitHub 페이지가 열리며 확인 후 보낼 수 있습니다. 연락처는 공개 페이지에 기록되지 않습니다."}},
    {"qt.feedbackCatBug", {"问题报告", "問題回報", "Bug report", "不具合報告", "버그 신고"}},
    {"qt.feedbackCatSuggestion", {"功能建议", "功能建議", "Suggestion", "機能提案", "기능 제안"}},
    {"qt.feedbackCatQuestion", {"使用疑问", "使用疑問", "Question", "質問", "질문"}},
    {"qt.feedbackCatOther", {"其他", "其他", "Other", "その他", "기타"}},
    {"qt.feedbackOpen", {"在浏览器打开并提交", "在瀏覽器開啟並提交", "Open in browser to submit", "ブラウザで開いて送信", "브라우저에서 열어 제출"}},
    {"qt.feedbackInvalid", {"请填写标题和详细描述（联系方式如填须为邮箱）。", "請填寫標題和詳細描述（聯絡方式如填須為信箱）。", "Please fill in the title and details (contact, if given, must be an email).", "タイトルと詳細を入力してください（連絡先はメール形式）。", "제목과 자세한 내용을 입력하세요 (연락처는 이메일 형식)."}},
    {"qt.feedbackOpened", {"已在浏览器打开反馈页面，请确认后提交。", "已在瀏覽器開啟回饋頁面，請確認後提交。", "Feedback page opened in your browser; please confirm and submit.", "ブラウザでフィードバックページを開きました。確認して送信してください。", "브라우저에서 의견 페이지가 열렸습니다. 확인 후 제출하세요."}},
    {"qt.feedbackOpenFailed", {"无法打开浏览器，请稍后再试。", "無法開啟瀏覽器，請稍後再試。", "Could not open the browser; please try again later.", "ブラウザを開けませんでした。後で再試行してください。", "브라우저를 열 수 없습니다. 나중에 다시 시도하세요."}},
    {"qt.feedbackReady", {"意见反馈入口已就绪（骨架，未发送）", "意見回饋入口已就緒（骨架，未傳送）", "Feedback entry ready (skeleton, not sent)", "フィードバック入口準備完了（骨格、未送信）", "의견 보내기 입구 준비됨 (골격, 미전송)"}},
    {"qt.previewFitOk", {"整块入画布 ✓（块高 %1 / 可用 %2）", "整塊入畫布 ✓（塊高 %1 / 可用 %2）", "Block fits canvas ✓ (height %1 / available %2)", "ブロックがキャンバス内 ✓（高さ %1 / 利用可能 %2）", "블록이 캔버스 안에 들어감 ✓ (높이 %1 / 사용 가능 %2)"}},
    {"qt.previewFitShrink", {"整块超出画布，已自动缩字号到 %1", "整塊超出畫布，已自動縮字號到 %1", "Block exceeds canvas; font auto-shrunk to %1", "ブロックがキャンバス超過、フォントを %1 に自動縮小", "블록이 캔버스 초과, 글자 크기 %1로 자동 축소"}},
    {"qt.canvasWizardTitle", {"首次使用：设置画布屏幕", "首次使用：設定畫布螢幕", "First use: set the canvas screen", "初回使用：キャンバス画面を設定", "첫 사용: 캔버스 화면 설정"}},
    {"qt.canvasSettingsTitle", {"画布屏幕设置", "畫布螢幕設定", "Canvas screen settings", "キャンバス画面の設定", "캔버스 화면 설정"}},
    {"qt.canvasDesc", {"画布跟输出屏幕走：请选择输出屏幕（投影/LED）的分辨率。预览、分页校验、装饰与 .pro/.pptx/.proTheme 导出都按所选画布计算，字号按画布高缩放（720 高时歌词基准字号 %1，1080 高时 %2）。之后可在分页预览页修改。", "畫布跟輸出螢幕走：請選擇輸出螢幕（投影/LED）的解析度。預覽、分頁校驗、裝飾與 .pro/.pptx/.proTheme 匯出都按所選畫布計算，字號按畫布高縮放（720 高時歌詞基準字號 %1，1080 高時 %2）。之後可在分頁預覽頁修改。", "The canvas follows the output screen: choose the resolution of the output screen (projector/LED). Preview, pagination checks, decorations and .pro/.pptx/.proTheme exports all use the chosen canvas, and font size scales with canvas height (lyric base size %1 at 720 high, %2 at 1080 high). You can change it later on the Preview page.", "キャンバスは出力画面に合わせます：出力画面（プロジェクター/LED）の解像度を選んでください。プレビュー、ページ分割チェック、装飾、.pro/.pptx/.proTheme 書き出しはすべて選択したキャンバスで計算され、文字サイズはキャンバスの高さで拡大縮小します（高さ720で歌詞基準サイズ %1、1080で %2）。後からプレビューページで変更できます。", "캔버스는 출력 화면을 따릅니다: 출력 화면(프로젝터/LED)의 해상도를 선택하세요. 미리보기, 페이지 검사, 장식, .pro/.pptx/.proTheme 내보내기는 모두 선택한 캔버스로 계산되며 글자 크기는 캔버스 높이에 따라 조정됩니다(높이 720에서 가사 기준 크기 %1, 1080에서 %2). 나중에 미리보기 페이지에서 바꿀 수 있습니다."}},
    {"qt.canvasPresetLabel", {"预设分辨率", "預設解析度", "Preset resolutions", "プリセット解像度", "프리셋 해상도"}},
    {"qt.canvasCustom", {"自定义", "自訂", "Custom", "カスタム", "사용자 지정"}},
    {"qt.canvasWidth", {"宽（像素）", "寬（像素）", "Width (px)", "幅（ピクセル）", "너비(픽셀)"}},
    {"qt.canvasHeight", {"高（像素）", "高（像素）", "Height (px)", "高さ（ピクセル）", "높이(픽셀)"}},
    {"qt.canvasInvalid", {"自定义宽高不合理：宽须在 %1–%2、高须在 %3–%4 之间，宽高比须在 1:4 到 4:1 之间。", "自訂寬高不合理：寬須在 %1–%2、高須在 %3–%4 之間，寬高比須在 1:4 到 4:1 之間。", "Custom size out of range: width must be %1-%2, height %3-%4, and the aspect ratio between 1:4 and 4:1.", "カスタムサイズが範囲外です：幅は %1–%2、高さは %3–%4、縦横比は 1:4 から 4:1 の間にしてください。", "사용자 지정 크기가 범위를 벗어났습니다: 너비는 %1–%2, 높이는 %3–%4, 가로세로 비율은 1:4에서 4:1 사이여야 합니다."}},
    {"qt.canvasOk", {"保存并使用", "儲存並使用", "Save and use", "保存して使用", "저장하고 사용"}},
    {"qt.canvasCancel", {"取消", "取消", "Cancel", "キャンセル", "취소"}},
    {"qt.canvasSettingsBtn", {"画布屏幕设置…", "畫布螢幕設定…", "Canvas screen settings…", "キャンバス画面の設定…", "캔버스 화면 설정…"}},
    {"qt.canvasCurrent", {"当前画布：%1 × %2", "目前畫布：%1 × %2", "Current canvas: %1 × %2", "現在のキャンバス：%1 × %2", "현재 캔버스: %1 × %2"}},
    {"qt.canvasUnset", {"画布未设置（暂用 1280 × 720）", "畫布未設定（暫用 1280 × 720）", "Canvas not set (using 1280 × 720 for now)", "キャンバス未設定（当面 1280 × 720）", "캔버스 미설정 (당분간 1280 × 720 사용)"}},
    {"qt.canvasSaved", {"画布已设为 %1 × %2，预览与导出按此画布计算", "畫布已設為 %1 × %2，預覽與匯出按此畫布計算", "Canvas set to %1 × %2; preview and exports now use it", "キャンバスを %1 × %2 に設定しました。プレビューと書き出しに反映されます", "캔버스를 %1 × %2 로 설정했습니다. 미리보기와 내보내기에 반영됩니다"}},
    {"qt.decoInfo", {"；装饰臂长 %1 线宽 %2 间距 %3（随字号）", "；裝飾臂長 %1 線寬 %2 間距 %3（隨字號）", "; decoration arm %1, line %2, gap %3 (scales with size)", "；装飾アーム %1、線幅 %2、間隔 %3（サイズ連動）", "; 장식 팔 %1, 선 굵기 %2, 간격 %3 (크기 연동)"}},
    {"qt.recentFiles", {"最近文件", "最近檔案", "Recent files", "最近のファイル", "최근 파일"}},
    {"qt.recentEmpty", {"（无最近文件）", "（無最近檔案）", "(No recent files)", "（最近のファイルなし）", "(최근 파일 없음)"}},
    {"qt.recentClear", {"清除最近文件", "清除最近檔案", "Clear recent files", "最近のファイルを消去", "최근 파일 지우기"}},
    {"qt.menuExportProTheme", {"导出.proTheme（各页分别文件）…", "匯出.proTheme（各頁分別檔案）…", "Export .proTheme (one file per page)…", ".proThemeを書き出し（ページごとに別ファイル）…", ".proTheme 내보내기(페이지별 파일)…"}},
    {"qt.menuCopyPaged", {"复制分页文本", "複製分頁文字", "Copy paged text", "ページ分割テキストをコピー", "페이지 텍스트 복사"}},
    {"qt.copiedPaged", {"已复制分页文本（共 %1 页）", "已複製分頁文字（共 %1 頁）", "Paged text copied (%1 pages)", "ページ分割テキストをコピーしました（%1ページ）", "페이지 텍스트를 복사했습니다(%1페이지)"}},
    {"qt.menuDemo", {"载入示例", "載入範例", "Load demo song", "サンプルを読み込む", "예제 불러오기"}},
    {"qt.menuUndo", {"撤销", "復原", "Undo", "元に戻す", "실행 취소"}},
    {"qt.menuRedo", {"重做", "重做", "Redo", "やり直し", "다시 실행"}},
    {"qt.menuCut", {"剪切", "剪下", "Cut", "切り取り", "잘라내기"}},
    {"qt.menuCopy", {"复制", "複製", "Copy", "コピー", "복사"}},
    {"qt.menuPaste", {"粘贴", "貼上", "Paste", "貼り付け", "붙여넣기"}},
    {"qt.menuSelectAll", {"全选", "全選", "Select all", "すべて選択", "모두 선택"}},
    {"qt.menuFind", {"查找…", "尋找…", "Find…", "検索…", "찾기…"}},
    {"qt.menuReplace", {"查找替换…", "尋找取代…", "Find and replace…", "検索と置換…", "찾기 및 바꾸기…"}},
    {"qt.findReplaceTitle", {"查找替换", "尋找取代", "Find and replace", "検索と置換", "찾기 및 바꾸기"}},
    {"qt.findPh", {"查找", "尋找", "Find", "検索", "찾기"}},
    {"qt.replacePh", {"替换为", "取代為", "Replace with", "置換後", "바꿀 내용"}},
    {"qt.findNext", {"查找下一个", "尋找下一個", "Find next", "次を検索", "다음 찾기"}},
    {"qt.replaceOne", {"替换", "取代", "Replace", "置換", "바꾸기"}},
    {"qt.replaceAll", {"全部替换", "全部取代", "Replace all", "すべて置換", "모두 바꾸기"}},
    {"qt.replacedCount", {"已替换 %1 处", "已取代 %1 處", "Replaced %1 occurrence(s)", "%1 か所を置換しました", "%1곳을 바꿨습니다"}},
    {"qt.menuZoomIn", {"预览放大", "預覽放大", "Zoom preview in", "プレビューを拡大", "미리보기 확대"}},
    {"qt.menuZoomOut", {"预览缩小", "預覽縮小", "Zoom preview out", "プレビューを縮小", "미리보기 축소"}},
    {"qt.menuZoomReset", {"预览缩放重置", "預覽縮放重設", "Reset preview zoom", "プレビュー倍率をリセット", "미리보기 배율 초기화"}},
    {"qt.menuFullScreen", {"全屏", "全螢幕", "Full screen", "全画面", "전체 화면"}},
    {"qt.usageTitle", {"使用说明", "使用說明", "User guide", "使い方", "사용 설명"}},
    {"qt.runLogTitle", {"运行日志", "執行日誌", "Run log", "実行ログ", "실행 로그"}},
    {"qt.runLogEmpty", {"（暂无日志）", "（暫無日誌）", "(No log entries yet)", "（ログはまだありません）", "(아직 로그가 없습니다)"}},
    {"qt.aboutTitle", {"关于", "關於", "About", "このアプリについて", "정보"}},
    {"qt.closeBtn", {"关闭", "關閉", "Close", "閉じる", "닫기"}},
    {"qt.previewZoomBtn", {"放大查看", "放大檢視", "Enlarge", "拡大表示", "크게 보기"}},
    {"qt.previewZoomTitle", {"第 %1 页（放大）", "第 %1 頁（放大）", "Page %1 (enlarged)", "%1ページ（拡大）", "%1페이지(확대)"}},
    {"qt.previewZoomPrefix", {"预览缩放 ", "預覽縮放 ", "Preview zoom ", "プレビュー倍率 ", "미리보기 배율 "}},
    {"qt.previewBgBtn", {"预览背景图…", "預覽背景圖…", "Preview background…", "プレビュー背景画像…", "미리보기 배경…"}},
    {"qt.previewBgClearBtn", {"清除背景", "清除背景", "Clear background", "背景を消去", "배경 지우기"}},
    {"qt.previewBgTitle", {"选择预览背景图", "選擇預覽背景圖", "Choose preview background", "プレビュー背景画像を選択", "미리보기 배경 선택"}},
    {"qt.bgLoadFailed", {"背景图读不到：%1", "背景圖讀不到：%1", "Cannot read background image: %1", "背景画像を読み込めません：%1", "배경 이미지를 읽을 수 없습니다: %1"}},
    {"qt.previewEmpty", {"暂无预览：先在导入页粘贴歌词并清理分页", "暫無預覽：先在匯入頁貼上歌詞並清理分頁", "No preview yet: paste lyrics on the Import page and paginate", "プレビューはまだありません：インポートページに歌詞を貼り付けてページ分割してください", "아직 미리보기가 없습니다: 가져오기 페이지에 가사를 붙여넣고 페이지를 나누세요"}},
    {"qt.aboutBody", {"Pro Pages tool %1\nQt 原生桌面版（Windows + macOS）\n把歌词整理、分页，导出 ProPresenter / PowerPoint 可用的文件。\n只要歌词，不要谱面。\n未签名分发，首次打开放行法：Windows 弹 SmartScreen 时点「更多信息」→「仍要运行」；Mac 右键点 app→「打开」，提示已损坏时终端执行 xattr -cr 加 app 路径后右键打开。", "Pro Pages tool %1\nQt 原生桌面版（Windows + macOS）\n把歌詞整理、分頁，匯出 ProPresenter / PowerPoint 可用的檔案。\n只要歌詞，不要譜面。\n未簽名分發，首次開啟放行法：Windows 彈 SmartScreen 時點「更多資訊」→「仍要執行」；Mac 右鍵點 app→「打開」，提示已損壞時終端執行 xattr -cr 加 app 路徑後右鍵打開。", "Pro Pages tool %1\nNative Qt desktop app (Windows + macOS)\nClean up and paginate lyrics, export files for ProPresenter / PowerPoint.\nLyrics only, no notation.\nUnsigned build. First launch: on Windows click More info -> Run anyway in SmartScreen; on Mac right-click the app -> Open, and if it says damaged run xattr -cr on the app path in Terminal, then right-click Open again.", "Pro Pages tool %1\nQtネイティブデスクトップ版（Windows + macOS）\n歌詞を整理してページ分割し、ProPresenter / PowerPoint 用ファイルを書き出します。\n歌詞のみ、楽譜は扱いません。\n未署名配布。初回起動時：Windows は SmartScreen で「詳細情報」→「実行」；Mac は app を右クリック→「開く」、破損表示時はターミナルで xattr -cr を app パスに実行して再度右クリックで開いてください。", "Pro Pages tool %1\nQt 네이티브 데스크톱 앱(Windows + macOS)\n가사를 정리하고 페이지를 나누어 ProPresenter / PowerPoint용 파일을 내보냅니다.\n가사만 다루고 악보는 다루지 않습니다.\n서명되지 않은 빌드입니다. 처음 실행할 때: Windows는 SmartScreen에서 추가 정보 -> 실행; Mac은 앱을 마우스 오른쪽 버튼으로 클릭 -> 열기, 손상 표시 시 터미널에서 앱 경로에 xattr -cr 실행 후 다시 오른쪽 클릭으로 여세요."}},
    {"qt.usageBody", {"1. 导入：粘贴歌词，或导入文件（文本/字幕/图片/PDF），也可把文件拖进窗口；全网搜索歌词后点选填入。\n2. 校对：清理开关与三入口整理谱面杂质，转简体/转繁体。\n3. 拆页：每页字数/行数、是否生成歌名页。\n4. 字体/段落/样式：字体字号颜色、逐段逐句逐字格式、34 个主题与装饰、样式模板。\n5. 翻译·拼音：逐字拼音（带调可选）、译文填入后紧贴原文。\n6. 分页预览：所见即所得画布，双击页列表放大；可设预览背景图与画布屏幕。\n7. 歌库：分类、搜索、保存与文件夹导出。\n导出：.txt / .pro / .pptx / .proTheme（各页分别文件）。\n设置、歌库与模板会自动保存，关窗也会保存。完整说明见仓库 USER_GUIDE 文件。", "1. 匯入：貼上歌詞，或匯入檔案（文字/字幕/圖片/PDF），也可把檔案拖進視窗；全網搜尋歌詞後點選填入。\n2. 校對：清理開關與三入口整理譜面雜質，轉簡體/轉繁體。\n3. 拆頁：每頁字數/行數、是否生成歌名頁。\n4. 字體/段落/樣式：字體字號顏色、逐段逐句逐字格式、34 個主題與裝飾、樣式範本。\n5. 翻譯·拼音：逐字拼音（帶調可選）、譯文填入後緊貼原文。\n6. 分頁預覽：所見即所得畫布，雙擊頁清單放大；可設預覽背景圖與畫布螢幕。\n7. 歌庫：分類、搜尋、儲存與資料夾匯出。\n匯出：.txt / .pro / .pptx / .proTheme（各頁分別檔案）。\n設定、歌庫與範本會自動儲存，關窗也會儲存。完整說明見倉庫 USER_GUIDE 檔案。", "1. Import: paste lyrics, import a file (text/subtitles/image/PDF), or drop files into the window; web search results fill in on click.\n2. Proof: cleanup switches and three organizers, convert Simplified/Traditional.\n3. Split: characters/lines per page and the title page toggle.\n4. Font/Paragraph/Style: font, size, color, per-section/line/character formats, 34 themes, decorations, templates.\n5. Translate/Pinyin: per-character pinyin (tones optional); translations sit tight under the original.\n6. Preview: WYSIWYG canvas; double-click the page list to enlarge; set a background image and canvas screen.\n7. Library: categories, search, save and folder export.\nExport: .txt / .pro / .pptx / .proTheme (one file per page).\nSettings, library and templates save automatically and on close. See USER_GUIDE files in the repository for the full guide.", "1. インポート：歌詞を貼り付ける、ファイル（テキスト/字幕/画像/PDF）を読み込む、またはウィンドウにドラッグ＆ドロップ。ウェブ検索結果はクリックで入力されます。\n2. 校正：クリーンアップスイッチと3つの整理入口、簡体/繁体変換。\n3. 分割：1ページの文字数/行数、タイトルページの有無。\n4. フォント/段落/スタイル：フォント・サイズ・色、段落/行/文字単位の書式、34テーマ、装飾、テンプレート。\n5. 翻訳・ピンイン：文字ごとのピンイン（声調は任意）、訳文は原文に密着。\n6. プレビュー：WYSIWYGキャンバス、ページリストをダブルクリックで拡大。背景画像とキャンバス画面を設定できます。\n7. ライブラリ：カテゴリ、検索、保存、フォルダ書き出し。\n書き出し：.txt / .pro / .pptx / .proTheme（ページごとに別ファイル）。\n設定・ライブラリ・テンプレートは自動保存され、終了時にも保存されます。詳しくはリポジトリの USER_GUIDE をご覧ください。", "1. 가져오기: 가사를 붙여넣거나 파일(텍스트/자막/이미지/PDF)을 가져오거나 창에 끌어다 놓으세요. 웹 검색 결과는 클릭하면 입력됩니다.\n2. 교정: 정리 스위치와 세 가지 정리入口, 간체/번체 변환.\n3. 나누기: 페이지당 글자 수/줄 수, 제목 페이지 여부.\n4. 글꼴/단락/스타일: 글꼴·크기·색상, 단락/줄/글자별 서식, 34개 테마, 장식, 템플릿.\n5. 번역·병음: 글자별 병음(성조 선택), 번역은 원문에 바짝 붙습니다.\n6. 미리보기: WYSIWYG 캔버스, 페이지 목록을 두 번 클릭하면 확대됩니다. 배경 이미지와 캔버스 화면을 설정할 수 있습니다.\n7. 라이브러리: 분류, 검색, 저장, 폴더 내보내기.\n내보내기: .txt / .pro / .pptx / .proTheme(페이지별 파일).\n설정·라이브러리·템플릿은 자동 저장되며 창을 닫을 때도 저장됩니다. 자세한 내용은 저장소의 USER_GUIDE 파일을 보세요."}},
    // ---- 云端 OCR 设置（1.1.0）：教程/提供方/连接测试五语 ----
    {"qt.ocrEngineTitle", {"OCR 引擎设置", "OCR 引擎設定", "OCR engine settings", "OCRエンジン設定", "OCR 엔진 설정"}},
    {"qt.ocrEngineNote", {"默认快速识别（tesseract，随包简体中文+英文，本地运行）。增强识别（PaddleOCR）本地运行，须随包或自备程序与模型；云端识别只在手动选时上传图片。所选引擎找不到或未配置时自动改用快速识别并提示。每个选项旁的 ❓ 有详细说明。",
      "預設快速識別（tesseract，隨包簡體中文+英文，本地運行）。增強識別（PaddleOCR）本地運行，須隨包或自備程式與模型；雲端識別只在手動選時上傳圖片。所選引擎找不到或未設定時自動改用快速識別並提示。每個選項旁的 ❓ 有詳細說明。",
      "Default fast OCR (tesseract, bundled Simplified Chinese+English, local). Enhanced PaddleOCR runs locally with bundled or your own program/models; cloud OCR uploads images only when you select it. Unavailable choices fall back to fast OCR with a notice. Tap ❓ next to any option for details.",
      "既定は高速OCR（tesseract、簡体中国語+英語同梱、ローカル）。拡張PaddleOCRはローカル実行（同梱または自前）。クラウドOCRは手動選択時のみ画像送信。使えない場合は高速へ自動切替し通知。各項目の ❓ に詳細があります。",
      "기본 빠른 OCR(tesseract, 간체 중국어+영어 번들, 로컬). 향상된 PaddleOCR은 로컬 실행(번들 또는 직접 준비). 클라우드 OCR은 직접 선택할 때만 이미지 업로드. 사용 불가 시 빠른 OCR로 자동 전환하고 알립니다. 각 항목 옆 ❓에 상세 설명이 있습니다."}},
    {"qt.ocrEngineLabel", {"识别引擎", "識別引擎", "OCR engine", "OCRエンジン", "OCR 엔진"}},
    {"qt.ocrEngineFast", {"快速识别 · tesseract（默认）", "快速識別 · tesseract（預設）", "Fast · tesseract (default)", "高速 · tesseract（既定）", "빠른 · tesseract (기본)"}},
    {"qt.ocrEnginePaddle", {"增强识别 · PaddleOCR（本地）", "增強識別 · PaddleOCR（本地）", "Enhanced · PaddleOCR (local)", "拡張 · PaddleOCR（ローカル）", "향상 · PaddleOCR (로컬)"}},
    {"qt.ocrEngineCloud", {"云端识别（上传图片）", "雲端識別（上傳圖片）", "Cloud OCR (uploads images)", "クラウドOCR（画像送信）", "클라우드 OCR (이미지 업로드)"}},
    {"qt.ocrLanguagesLabel", {"识别语言", "識別語言", "OCR languages", "OCR言語", "OCR 언어"}},
    {"qt.ocrLanguagesPh", {"如 chi_sim+eng；其它语言先在「OCR 语言包」下载", "如 chi_sim+eng；其它語言先在「OCR 語言包」下載", "E.g. chi_sim+eng; download other packs first", "例 chi_sim+eng。他言語は先に言語パックをダウンロード", "예 chi_sim+eng. 다른 언어는 언어 팩 먼저 다운로드"}},
    {"qt.ocrPaddleExeLabel", {"Paddle 程序", "Paddle 程式", "Paddle program", "Paddleプログラム", "Paddle 프로그램"}},
    {"qt.ocrPaddleExePh", {"留空用随包 ocr/paddle 或 PATH 的 paddle_ocr", "留空用隨包 ocr/paddle 或 PATH 的 paddle_ocr", "Empty = bundled ocr/paddle or paddle_ocr on PATH", "空欄は同梱 ocr/paddle またはPATHの paddle_ocr", "비우면 번들 ocr/paddle 또는 PATH의 paddle_ocr"}},
    {"qt.ocrPaddleModelLabel", {"Paddle 模型目录", "Paddle 模型目錄", "Paddle model folder", "Paddleモデルフォルダ", "Paddle 모델 폴더"}},
    {"qt.ocrPaddleModelPh", {"留空用随包 ocr/paddle/models", "留空用隨包 ocr/paddle/models", "Empty = bundled ocr/paddle/models", "空欄は同梱 ocr/paddle/models", "비우면 번들 ocr/paddle/models"}},
    {"qt.ocrCloudProviderLabel", {"云端提供方", "雲端提供方", "Cloud provider", "クラウドプロバイダー", "클라우드 제공자"}},
    {"qt.ocrCloudCustom", {"自定义端点（通用 JSON 契约）", "自訂端點（通用 JSON 契約）", "Custom endpoint (generic JSON contract)", "カスタムエンドポイント（汎用JSON）", "사용자 지정 엔드포인트 (범용 JSON)"}},
    {"qt.ocrCloudTutorial", {"云端教程：① 选提供方（端点/模型自动填，可改）；② 填你自己的 API 密钥（只存本机、加密保存、不回显）；③ 点「测试连接」确认成功后再保存；④ 引擎选「云端识别」后导入图片才会上传。密钥按提供方分开存，换提供方不用重填旧的。",
      "雲端教程：① 選提供方（端點/模型自動填，可改）；② 填你自己的 API 金鑰（只存本機、加密儲存、不回顯）；③ 點「測試連接」確認成功後再儲存；④ 引擎選「雲端識別」後匯入圖片才會上傳。金鑰按提供方分開存，換提供方不用重填舊的。",
      "Cloud guide: 1) Pick a provider (endpoint/model auto-filled, editable). 2) Enter your own API key (local only, encrypted, never shown back). 3) Test connection, then Save. 4) Images upload only when the engine is set to Cloud. Keys are stored per provider.",
      "クラウド手順：①プロバイダー選択（エンドポイント/モデル自動入力、変更可）②自分のAPIキー入力（ローカルのみ暗号化保存、再表示なし）③接続テスト成功後に保存 ④エンジンをクラウドにした時だけ画像送信。キーはプロバイダー別保存。",
      "클라우드 안내: ① 제공자 선택(엔드포인트/모델 자동 입력, 수정 가능) ② 내 API 키 입력(로컬에만 암호화 저장, 다시 표시 안 함) ③ 연결 테스트 성공 후 저장 ④ 엔진을 클라우드로 설정했을 때만 이미지 업로드. 키는 제공자별 저장."}},
    {"qt.ocrCloudEndpointLabel", {"云端端点", "雲端端點", "Cloud endpoint", "クラウドエンドポイント", "클라우드 엔드포인트"}},
    {"qt.ocrCloudEndpointPh", {"https://…（选提供方自动填，可改）", "https://…（選提供方自動填，可改）", "https://… (auto-filled by provider, editable)", "https://…（プロバイダーで自動入力、変更可）", "https://… (제공자 선택 시 자동 입력, 수정 가능)"}},
    {"qt.ocrCloudModelLabel", {"云端模型", "雲端模型", "Cloud model", "クラウドモデル", "클라우드 모델"}},
    {"qt.ocrCloudModelPh", {"选提供方自动填，可改成你账号开通的模型", "選提供方自動填，可改成你帳號開通的模型", "Auto-filled by provider; change to a model enabled on your account", "プロバイダーで自動入力。アカウントで有効なモデルに変更可", "제공자 선택 시 자동 입력. 내 계정에서 활성화된 모델로 변경 가능"}},
    {"qt.ocrCloudKeyLabel", {"云端密钥", "雲端金鑰", "Cloud API key", "クラウドAPIキー", "클라우드 API 키"}},
    {"qt.ocrCloudKeySavedPh", {"密钥已保存，留空不改", "金鑰已儲存，留空不改", "Key saved; leave empty to keep it", "キー保存済み。空欄で不変", "키 저장됨. 비우면 유지"}},
    {"qt.ocrCloudKeyPh", {"你自己的 API 密钥（只存本机，加密保存，不回显）", "你自己的 API 金鑰（只存本機，加密儲存，不回顯）", "Your API key (local only, encrypted, never shown back)", "自分のAPIキー（ローカルのみ暗号化保存、再表示なし）", "내 API 키 (로컬에만 암호화 저장, 다시 표시 안 함)"}},
    {"qt.ocrCloudTestBtn", {"测试连接", "測試連接", "Test connection", "接続テスト", "연결 테스트"}},
    {"qt.ocrCloudTestIdle", {"尚未测试。填好端点/模型/密钥后点「测试连接」（发极小测试图，耗极少量额度）。",
      "尚未測試。填好端點/模型/金鑰後點「測試連接」（發極小測試圖，耗極少量額度）。",
      "Not tested yet. Fill endpoint/model/key and Test connection (tiny test image, negligible quota).",
      "未テスト。エンドポイント/モデル/キーを入れて接続テスト（極小画像、消費はごく少量）。",
      "아직 테스트 안 함. 엔드포인트/모델/키를 넣고 연결 테스트(아주 작은 이미지, 소모 극소량)."}},
    {"qt.ocrCloudTestRunning", {"正在测试连接…", "正在測試連接…", "Testing connection…", "接続テスト中…", "연결 테스트 중…"}},
    {"qt.ocrTestOk", {"连接成功（HTTP %1，%2 ms）。%3", "連接成功（HTTP %1，%2 ms）。%3", "Connected (HTTP %1, %2 ms). %3", "接続成功（HTTP %1、%2 ms）。%3", "연결 성공(HTTP %1, %2 ms). %3"}},
    {"qt.ocrTestOkNoText", {"服务端已响应但测试图无文字返回（小图正常）；真实歌谱图再验识别效果。", "服務端已回應但測試圖無文字回傳（小圖正常）；真實歌譜圖再驗識別效果。", "Server responded but returned no text for the tiny test image (normal); verify with a real sheet image.", "サーバー応答あり、テスト画像は文字なし（正常）。実物の楽譜で認識を確認してください。", "서버가 응답했지만 테스트 이미지에서 텍스트가 없습니다(정상). 실제 악보 이미지로 확인하세요."}},
    {"qt.ocrTestKeyBad", {"密钥无效或无权限（HTTP %1）。请核对密钥与提供方是否对应、账号是否开通该模型。%2", "金鑰無效或無權限（HTTP %1）。請核對金鑰與提供方是否對應、帳號是否開通該模型。%2", "Invalid key or no permission (HTTP %1). Check the key matches the provider and the model is enabled. %2", "キー無効または権限なし（HTTP %1）。キーとプロバイダーの対応、モデルの有効化を確認。%2", "키가 유효하지 않거나 권한 없음(HTTP %1). 키와 제공자 일치, 모델 활성화 여부를 확인하세요. %2"}},
    {"qt.ocrTestNotFound", {"端点或模型不存在（HTTP %1）。请核对端点地址与模型名。%2", "端點或模型不存在（HTTP %1）。請核對端點位址與模型名。%2", "Endpoint or model not found (HTTP %1). Check the URL and model name. %2", "エンドポイントまたはモデルがありません（HTTP %1）。URLとモデル名を確認。%2", "엔드포인트 또는 모델 없음(HTTP %1). 주소와 모델 이름을 확인하세요. %2"}},
    {"qt.ocrTestQuota", {"额度不足或请求过频（HTTP %1）。请查账号额度/余额，稍后再试。%2", "額度不足或請求過頻（HTTP %1）。請查帳號額度/餘額，稍後再試。%2", "Quota exhausted or rate limited (HTTP %1). Check account quota/balance and retry later. %2", "クォータ不足またはレート制限（HTTP %1）。アカウント残高を確認し後で再試行。%2", "할당량 부족 또는 요청 과다(HTTP %1). 계정 할당량/잔액을 확인하고 나중에 다시 시도하세요. %2"}},
    {"qt.ocrTestServer", {"服务端错误（HTTP %1），稍后再试或换提供方。%2", "服務端錯誤（HTTP %1），稍後再試或換提供方。%2", "Server error (HTTP %1); retry later or switch provider. %2", "サーバーエラー（HTTP %1）。後で再試行するかプロバイダー変更。%2", "서버 오류(HTTP %1). 나중에 다시 시도하거나 제공자를 바꾸세요. %2"}},
    {"qt.ocrTestNetwork", {"网络不通或超时，未收到服务端响应。请查网络/端点地址后重试。", "網路不通或逾時，未收到服務端回應。請查網路/端點位址後重試。", "Network unreachable or timed out; no server response. Check network/endpoint and retry.", "ネットワーク不通またはタイムアウト。ネットワーク/エンドポイントを確認して再試行。", "네트워크 연결 불가 또는 시간 초과. 네트워크/엔드포인트를 확인하고 다시 시도하세요."}},
    {"qt.ocrTestHttp", {"请求失败（HTTP %1）。%2", "請求失敗（HTTP %1）。%2", "Request failed (HTTP %1). %2", "リクエスト失敗（HTTP %1）。%2", "요청 실패(HTTP %1). %2"}},
    {"qt.ocrTestNoEndpoint", {"请先填云端端点再测试。", "請先填雲端端點再測試。", "Enter the cloud endpoint first.", "先にクラウドエンドポイントを入力してください。", "먼저 클라우드 엔드포인트를 입력하세요."}},
    {"qt.ocrTestNoKey", {"请先填 API 密钥（或先保存密钥）再测试。", "請先填 API 金鑰（或先儲存金鑰）再測試。", "Enter an API key (or save one first) before testing.", "APIキーを入力（または先に保存）してからテストしてください。", "API 키를 입력(또는 먼저 저장)한 뒤 테스트하세요."}},
    {"qt.ocrTestQuotaInfo", {"额度信息：%1", "額度資訊：%1", "Quota info: %1", "クォータ情報：%1", "할당량 정보: %1"}},
    {"qt.ocrTestQuotaUnknown", {"服务端未返回额度信息，额度以提供方控制台为准。", "服務端未回傳額度資訊，額度以提供方控制台為準。", "Server returned no quota info; check the provider console.", "サーバーからクォータ情報なし。プロバイダーのコンソールで確認してください。", "서버가 할당량 정보를 반환하지 않았습니다. 제공자 콘솔에서 확인하세요."}},
    {"qt.ocrSaveBtn", {"保存", "儲存", "Save", "保存", "저장"}},
    {"qt.ocrClearKeyBtn", {"清除云端密钥", "清除雲端金鑰", "Clear cloud key", "クラウドキーを消去", "클라우드 키 지우기"}},
    {"qt.ocrSavedStatus", {"OCR 引擎设置已保存。", "OCR 引擎設定已儲存。", "OCR engine settings saved.", "OCRエンジン設定を保存しました。", "OCR 엔진 설정을 저장했습니다."}},
    {"qt.ocrKeyClearedStatus", {"云端密钥已清除。", "雲端金鑰已清除。", "Cloud key cleared.", "クラウドキーを消去しました。", "클라우드 키를 지웠습니다."}},

};

const Entry* findEntry(const QString& key) {
  for (const auto& e : kEntries)
    if (key == QLatin1String(e.key)) return &e;
  return nullptr;
}
QString renderTemplate(QString tpl, const QStringList& args) {
  for (int i = 0; i < args.size(); ++i)
    tpl.replace(QStringLiteral("%%1").arg(i + 1), args[i]);
  return tpl;
}
}  // namespace

int supplementCount() {
  return static_cast<int>(sizeof(kEntries) / sizeof(kEntries[0]));
}
bool has(const QString& key) { return findEntry(key) != nullptr; }

namespace {
// 补充表同样走回退链 请求语 -> en -> zh-CN（复刻 Electron uiT），
// 空串视为缺译，不把空文案绑到控件上。
QString entryText(const Entry& e, lyriccore::UiLang lang) {
  for (lyriccore::UiLang step :
       {lang, lyriccore::UiLang::En, lyriccore::UiLang::ZhCN}) {
    const char* t = e.texts[static_cast<size_t>(step)];
    if (t && *t) return QString::fromUtf8(t);
  }
  return QString();
}
}  // namespace

QString text(const QString& key, lyriccore::UiLang lang) {
  // core 表优先（Electron 对齐文案），补充表兜底 Qt 独有文案；
  // 两表内部回退链一致：请求语 -> en -> zh-CN -> key。
  const std::string core = lyriccore::uiText(key.toStdString(), lang);
  if (core != key.toStdString()) return QString::fromUtf8(core);
  if (const Entry* e = findEntry(key)) {
    const QString t = entryText(*e, lang);
    if (!t.isEmpty()) return t;
  }
  return key;
}

QString dynamic(const QString& zhText, lyriccore::UiLang lang,
                lyriccore::DynamicChannel channel) {
  if (lang == lyriccore::UiLang::ZhCN || zhText.isEmpty()) return zhText;
  // 1) core 动态模板（FIXB2/TRILANG 336 条）优先，变量原样保留。
  const auto r = lyriccore::translateDynamic(
      zhText.toUtf8().toStdString(), lang, channel);
  if (r.hit) return QString::fromUtf8(r.text);
  // 2) 补充表 zh 模板匹配：%1/%2 占位转捕获组，整句锚定。
  for (const auto& e : kEntries) {
    const QString zh = QString::fromUtf8(e.texts[0]);
    if (!zh.contains(QLatin1Char('%'))) {
      if (zh == zhText) return entryText(e, lang);
      continue;
    }
    QString pattern = QRegularExpression::escape(zh);
    pattern.replace(QStringLiteral("\\%1"), QStringLiteral("(.+)"));
    pattern.replace(QStringLiteral("\\%2"), QStringLiteral("(.+)"));
    pattern.replace(QStringLiteral("\\%3"), QStringLiteral("(.+)"));
    const QRegularExpression re(QStringLiteral("^") + pattern +
                                QStringLiteral("$"),
                                QRegularExpression::DotMatchesEverythingOption);
    const auto m = re.match(zhText);
    if (!m.hasMatch()) continue;
    QStringList args;
    for (int i = 1; i <= m.lastCapturedIndex(); ++i) args << m.captured(i);
    return renderTemplate(entryText(e, lang), args);
  }
  return zhText;  // 未命中原样返回（与 core 语义一致，不改写未知文本）
}
}  // namespace qti18n

