// help_tip.cpp — ❓ 悬浮教程组件 + 五语文案表（1.1.0 子任务 C）。
// 文案口径：短句、说清「做什么 + 怎么用 + 注意什么」；中文用过审叫法
// （备用线路/网络工具）。key = 目标控件 objectName，注册表即覆盖清单。
#include "help_tip.hpp"

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QFrame>
#include <QBoxLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <array>

namespace helptip {
namespace {

struct Entry {
  const char* key;
  std::array<const char*, 5> title;  // zh-CN/zh-TW/en/ja/ko
  std::array<const char*, 5> body;
};

// clang-format off
const Entry kEntries[] = {
    // ---- 九模块导航 ----
    {"nav0", {"导入", "匯入", "Import", "インポート", "가져오기"},
     {"粘贴或导入歌词、搜索歌词、导出文件都在这一页。先填歌名/歌手，再粘贴歌词，点「清理并分页预览」。",
      "貼上或匯入歌詞、搜尋歌詞、匯出檔案都在這一頁。先填歌名/歌手，再貼上歌詞，點「清理並分頁預覽」。",
      "Paste or import lyrics, search the web and export files here. Fill in title/artist, paste lyrics, then Clean & paginate.",
      "歌詞の貼り付け・インポート・検索・書き出しのページ。曲名/歌手名を入れ、歌詞を貼って「整理してページ分割」。",
      "가사 붙여넣기·가져오기·검색·내보내기 페이지. 제목/가수를 넣고 가사를 붙인 뒤 정리 후 페이지 나누기를 누르세요."}},
    {"nav1", {"校对", "校對", "Proofread", "校正", "교정"},
     {"清理歌谱杂质：删简谱数字、和弦行、标点等，另有简繁转换与疑似错字检查。勾选开关后点对应按钮。",
      "清理歌譜雜質：刪簡譜數字、和弦行、標點等，另有簡繁轉換與疑似錯字檢查。勾選開關後點對應按鈕。",
      "Clean sheet-music clutter (notation numbers, chord lines, punctuation), convert Simplified/Traditional, and check suspected typos.",
      "楽譜の不要行（数字・コード・句読点など）を整理。簡繁変換と誤字チェックもここ。",
      "악보 잡음(숫자·코드·구두점 등) 정리, 간체/번체 변환, 오타 의심 검사가 여기 있습니다."}},
    {"nav2", {"拆页", "拆頁", "Split pages", "ページ分割", "페이지 나누기"},
     {"设置每页最多字数/行数与分页方式。整行装页不拆行，原文+拼音+译文整块入画布，放不下自动缩字号。",
      "設定每頁最多字數/行數與分頁方式。整行裝頁不拆行，原文+拼音+譯文整塊入畫布，放不下自動縮字號。",
      "Set max characters/lines per page and paging mode. Whole lines stay intact; original+pinyin+translation fit as one block, shrinking if needed.",
      "1ページの最大文字数/行数と分割方式。行は割らず、原文+ピンイン+訳文を一括で収め、入らなければ自動縮小。",
      "페이지당 최대 글자/행 수와 나누기 방식. 행을 쪼개지 않고 원문+병음+번역을 한 블록으로 맞추며, 안 들어가면 자동 축소합니다."}},
    {"nav3", {"字体", "字體", "Font", "フォント", "글꼴"},
     {"选字体、歌词字号、颜色、粗斜体、对齐与行距。字号以 720 高画布为基准，换屏幕自动按比例缩放。",
      "選字體、歌詞字號、顏色、粗斜體、對齊與行距。字號以 720 高畫布為基準，換螢幕自動按比例縮放。",
      "Font, lyric size, color, bold/italic, alignment and line spacing. Size is based on a 720p canvas and scales with the output screen.",
      "フォント・歌詞サイズ・色・太字/斜体・配置・行間。サイズは720基準で画面に合わせて拡大縮小。",
      "글꼴·가사 크기·색상·굵게/기울임·정렬·줄 간격. 크기는 720 기준이며 화면에 맞춰 비례 조정됩니다."}},
    {"nav4", {"段落", "段落", "Sections", "段落", "단락"},
     {"管理主歌/副歌等段落：改名、移动、删除、新增，并可逐段、逐句、逐字设置格式。",
      "管理主歌/副歌等段落：改名、移動、刪除、新增，並可逐段、逐句、逐字設定格式。",
      "Manage sections (verse/chorus): rename, move, delete, add, and format per section, line or character.",
      "主歌/副歌などの段落を管理：名前変更・移動・削除・追加。段落/行/文字単位の書式もここ。",
      "절/후렴 등 단락 관리: 이름 변경·이동·삭제·추가, 단락/행/글자별 서식도 여기."}},
    {"nav5", {"样式", "樣式", "Style", "スタイル", "스타일"},
     {"选内置主题与装饰（横线/竖线/四角「」/边框），导出 .proTheme，或把当前样式存为模板复用。",
      "選內置主題與裝飾（橫線/豎線/四角「」/邊框），匯出 .proTheme，或把目前樣式存為範本複用。",
      "Pick a built-in theme and decoration (lines/brackets/frame), export .proTheme, or save the style as a reusable template.",
      "内蔵テーマと装飾（線/四隅「」/枠）を選び、.proTheme書き出しやテンプレート保存ができます。",
      "내장 테마와 장식(선/모서리 「」/테두리) 선택, .proTheme 내보내기, 스타일 템플릿 저장."}},
    {"nav6", {"翻译·拼音", "翻譯·拼音", "Translate · Pinyin", "翻訳・ピンイン", "번역·병음"},
     {"把歌词译成目标语言并填入译文行；拼音在导入页开关，逐字一一对应，带音调可选。译文先预览确认，不直接覆盖原文。",
      "把歌詞譯成目標語言並填入譯文行；拼音在匯入頁開關，逐字一一對應，帶聲調可選。譯文先預覽確認，不直接覆蓋原文。",
      "Translate lyrics into the target language and apply to translation lines. Pinyin (per character, tones optional) toggles on Import. Review before applying; the original is never overwritten directly.",
      "歌詞を対象言語に翻訳して訳文行へ。ピンインはインポート画面で切替（1文字ごと、声調任意）。確認後に反映し、原文は上書きしません。",
      "가사를 대상 언어로 번역해 번역 행에 적용. 병음은 가져오기 화면 토글(글자별, 성조 선택). 확인 후 적용하며 원문을 덮지 않습니다."}},
    {"nav7", {"分页预览", "分頁預覽", "Page preview", "ページプレビュー", "페이지 미리보기"},
     {"所见即所得查看每一页：翻页、放大、换预览背景、设置画布屏幕。装饰与字号随整首最长行统一缩放。",
      "所見即所得查看每一頁：翻頁、放大、換預覽背景、設定畫布螢幕。裝飾與字號隨整首最長行統一縮放。",
      "WYSIWYG page view: flip pages, zoom, set preview background and canvas screen. Decoration and size scale with the longest line of the whole song.",
      "見たまま確認：ページ送り・拡大・背景・キャンバス画面設定。装飾とサイズは曲全体の最長行に合わせて統一。",
      "보이는 그대로 확인: 페이지 넘기기·확대·배경·캔버스 화면 설정. 장식과 크기는 곡 전체 최장 행에 맞춰 통일됩니다."}},
    {"nav8", {"歌库", "歌庫", "Library", "ライブラリ", "라이브러리"},
     {"按分类保存、搜索、载入歌曲，导入/导出歌库文件或按文件夹导出，也可同步到 GitHub 与中央共享歌库。",
      "按分類儲存、搜尋、載入歌曲，匯入/匯出歌庫檔案或按資料夾匯出，也可同步到 GitHub 與中央共享歌庫。",
      "Save, search and load songs by category; import/export the library or export by folder; sync with GitHub and the central shared library.",
      "カテゴリ別に保存・検索・読み込み。ライブラリの入出力、フォルダ書き出し、GitHub/中央共有ライブラリ同期もここ。",
      "분류별 저장·검색·불러오기, 라이브러리 가져오기/내보내기, 폴더 내보내기, GitHub·중앙 공유 라이브러리 동기화."}},
    // ---- 导入页 ----
    {"titleEdit", {"歌名", "歌名", "Song title", "曲名", "곡 제목"},
     {"填歌名，用于歌名页、导出文件名与歌库保存。留空则不能保存到歌库。",
      "填歌名，用於歌名頁、匯出檔名與歌庫儲存。留空則不能儲存到歌庫。",
      "Song title for the title slide, export file name and library. Required to save to the library.",
      "曲名。タイトルスライド・書き出しファイル名・ライブラリ保存に使用。空だと保存できません。",
      "곡 제목. 제목 슬라이드·내보내기 파일명·라이브러리 저장에 쓰이며 비우면 저장할 수 없습니다."}},
    {"artistEdit", {"歌手", "歌手", "Artist", "歌手", "가수"},
     {"填歌手/作者，显示在歌名页；没有可留空。",
      "填歌手/作者，顯示在歌名頁；沒有可留空。",
      "Artist/author shown on the title slide; may be left empty.",
      "歌手/作者名。タイトルスライドに表示。空でも可。",
      "가수/작자. 제목 슬라이드에 표시되며 비워도 됩니다."}},
    {"lyricInput", {"歌词输入", "歌詞輸入", "Lyric input", "歌詞入力", "가사 입력"},
     {"粘贴歌词到这里，或用「导入文件」/全网搜索填入。段落名（如 主歌一、副歌）单独一行写，工具会自动分组。",
      "貼上歌詞到這裡，或用「匯入檔案」/全網搜尋填入。段落名（如 主歌一、副歌）單獨一行寫，工具會自動分組。",
      "Paste lyrics here, or fill via Import file / web search. Put section names (Verse 1, Chorus) on their own line for automatic grouping.",
      "歌詞を貼るか、ファイル/ウェブ検索で入力。段落名（主歌/副歌など）は1行に書くと自動でグループ化。",
      "가사를 붙여넣거나 파일/웹 검색으로 채우세요. 단락 이름(절/후렴)은 한 줄에 쓰면 자동 그룹화됩니다."}},
    {"pinyinCheck", {"逐字拼音", "逐字拼音", "Pinyin per character", "1文字ごとのピンイン", "글자별 병음"},
     {"开启后每个汉字上方显示对应拼音，逐字一一对应、紧贴原文。关掉则不生成拼音行。",
      "開啟後每個漢字上方顯示對應拼音，逐字一一對應、緊貼原文。關掉則不產生拼音行。",
      "Shows pinyin above each Chinese character, one-to-one and tight against the original. Off = no pinyin line.",
      "各漢字の上にピンインを1対1で密着表示。オフでピンイン行なし。",
      "각 한자 위에 병음을 1대1로 바짝 붙여 표시합니다. 끄면 병음 행이 없습니다."}},
    {"toneCheck", {"拼音带音调", "拼音帶聲調", "Pinyin with tones", "声調付きピンイン", "성조 포함 병음"},
     {"开启后拼音带声调符号（如 nǐ）；关掉为无调拼音。默认带调。",
      "開啟後拼音帶聲調符號（如 nǐ）；關掉為無調拼音。預設帶調。",
      "Pinyin with tone marks (e.g. nǐ); off = toneless pinyin. On by default.",
      "声調記号付きピンイン（例 nǐ）。オフは無声調。既定オン。",
      "성조 기호 포함 병음(예 nǐ). 끄면 성조 없음. 기본 켜짐."}},
    {"titleFollowCheck", {"歌名页跟随最长行规则", "歌名頁跟隨最長行規則", "Title follows longest-line rule", "タイトルは最長行ルールに従う", "제목 슬라이드 최장 행 규칙"},
     {"开启：歌名页装饰尺寸与整首最长行一致，全歌视觉统一；关掉：按歌名页自身文本算。两种都防溢出、样式同步。",
      "開啟：歌名頁裝飾尺寸與整首最長行一致，全歌視覺統一；關掉：按歌名頁自身文字算。兩種都防溢出、樣式同步。",
      "On: title-slide decoration matches the longest line of the whole song. Off: sized by the title text itself. Anti-overflow and styling always apply.",
      "オン：タイトルの装飾を曲全体の最長行に統一。オフ：タイトル文字基準。どちらも溢れ防止とスタイル同期は有効。",
      "켜면 제목 장식이 곡 전체 최장 행과 통일되고, 끄면 제목 텍스트 기준으로 계산합니다. 넘침 방지와 스타일 동기화는 항상 적용."}},
    {"importFile", {"导入文件", "匯入檔案", "Import file", "ファイルをインポート", "파일 가져오기"},
     {"导入文本/字幕/歌谱 PDF/图片：文本直接读入，图片与扫描 PDF 自动 OCR 只取歌词，识别后请人工校对。也可把文件拖进窗口。",
      "匯入文字/字幕/歌譜 PDF/圖片：文字直接讀入，圖片與掃描 PDF 自動 OCR 只取歌詞，識別後請人工校對。也可把檔案拖進視窗。",
      "Import text/subtitles/sheet PDF/images. Images and scanned PDFs go through OCR (lyrics only); proofread afterwards. Drag-and-drop also works.",
      "テキスト/字幕/楽譜PDF/画像を読み込み。画像とスキャンPDFはOCRで歌詞のみ抽出、後で校正を。ドラッグ＆ドロップ可。",
      "텍스트/자막/악보 PDF/이미지 가져오기. 이미지와 스캔 PDF는 OCR로 가사만 추출하니 이후 교정하세요. 드래그 앤 드롭 가능."}},
    {"runPipeline", {"清理并分页预览", "清理並分頁預覽", "Clean & paginate", "整理してページ分割", "정리 후 페이지 나누기"},
     {"主流程：按校对页开关清理歌词，再按拆页设置分页并生成预览。改了歌词或设置后点它刷新。",
      "主流程：按校對頁開關清理歌詞，再按拆頁設定分頁並產生預覽。改了歌詞或設定後點它刷新。",
      "Main flow: clean lyrics per Proofread options, paginate per Split settings, refresh preview. Click after editing lyrics or settings.",
      "主流程：校正設定で整理し、分割設定でページ分けしてプレビュー更新。編集後はこれを押す。",
      "주 흐름: 교정 옵션으로 정리하고 나누기 설정으로 페이지를 나눠 미리보기를 갱신합니다. 수정 후 누르세요."}},
    {"exportTxt", {"导出 .txt", "匯出 .txt", "Export .txt", ".txt を書き出し", ".txt 내보내기"},
     {"导出纯文本歌词：每页开头一行段落名（不加冒号），空白页不导出。ProPresenter 内分组请用 .pro 导出。",
      "匯出純文字歌詞：每頁開頭一行段落名（不加冒號），空白頁不匯出。ProPresenter 內分組請用 .pro 匯出。",
      "Plain-text lyrics: section name line at each page start (no colon), blank pages skipped. For grouping inside ProPresenter use .pro.",
      "プレーンテキスト書き出し。各ページ冒頭に段落名（コロンなし）、空白ページは除外。ProPresenter内グループは .pro で。",
      "일반 텍스트 내보내기. 각 페이지 첫 줄에 단락 이름(콜론 없음), 빈 페이지 제외. ProPresenter 그룹은 .pro 사용."}},
    {"exportPro", {"导出 .pro", "匯出 .pro", "Export .pro", ".pro を書き出し", ".pro 내보내기"},
     {"导出 ProPresenter 文件（7 及以后版本）：含分组、主题样式、拼音/译文与装饰。先在预览页确认版式再导出。",
      "匯出 ProPresenter 檔案（7 及以後版本）：含分組、主題樣式、拼音/譯文與裝飾。先在預覽頁確認版式再匯出。",
      "ProPresenter file (v7+): groups, theme styling, pinyin/translation and decoration. Check the preview first.",
      "ProPresenterファイル（7以降）：グループ・テーマ・ピンイン/訳文・装飾入り。先にプレビュー確認を。",
      "ProPresenter 파일(v7+): 그룹·테마·병음/번역·장식 포함. 먼저 미리보기를 확인하세요."}},
    {"exportPptx", {"导出 .pptx", "匯出 .pptx", "Export .pptx", ".pptx を書き出し", ".pptx 내보내기"},
     {"导出真实 PowerPoint 文件，每页一张幻灯片，样式与预览一致。",
      "匯出真實 PowerPoint 檔案，每頁一張投影片，樣式與預覽一致。",
      "Real PowerPoint file, one slide per page, styled like the preview.",
      "本物のPowerPointファイル。1ページ1スライド、プレビュー通りのスタイル。",
      "실제 PowerPoint 파일, 페이지당 슬라이드 1장, 미리보기와 같은 스타일."}},
    {"fromClipboard", {"从剪贴板粘贴", "從剪貼簿貼上", "Paste from clipboard", "クリップボードから貼り付け", "클립보드에서 붙여넣기"},
     {"把剪贴板文本填入歌词输入框（覆盖现有内容）。",
      "把剪貼簿文字填入歌詞輸入框（覆蓋現有內容）。",
      "Fill the lyric input from the clipboard (replaces current text).",
      "クリップボードのテキストを入力欄へ（現在の内容を置換）。",
      "클립보드 텍스트를 입력란에 채웁니다(기존 내용 교체)."}},
    {"clearInput", {"清空", "清空", "Clear", "クリア", "지우기"},
     {"清空歌词输入与当前分页结果。歌库里已保存的歌不受影响。",
      "清空歌詞輸入與目前分頁結果。歌庫裡已儲存的歌不受影響。",
      "Clear the lyric input and current pages. Songs saved in the library are unaffected.",
      "入力と現在のページ結果を消去。ライブラリ保存済みの曲は影響なし。",
      "입력과 현재 페이지 결과를 지웁니다. 라이브러리에 저장된 곡은 영향 없습니다."}},
    {"webSearch", {"全网搜索歌词", "全網搜尋歌詞", "Search lyrics on the web", "ウェブで歌詞を検索", "웹에서 가사 검색"},
     {"按歌名/歌手全网搜索歌词：直连优先、备用线路兜底。多来源比对后给出推荐文本，只推荐不自动覆盖原文，点选才填入。",
      "按歌名/歌手全網搜尋歌詞：直連優先、備用線路兜底。多來源比對後給出推薦文字，只推薦不自動覆蓋原文，點選才填入。",
      "Search the web by title/artist (direct first, backup route fallback). Sources are compared and a recommendation offered; nothing overwrites your text until you pick it.",
      "曲名/歌手名でウェブ検索（直接接続優先、予備回線で補完）。複数出典を比較して推奨を提示、選ぶまで原文は上書きしません。",
      "제목/가수로 웹 검색(직접 연결 우선, 예비 회선 보완). 여러 출처를 비교해 추천만 제시하며 선택 전에는 원문을 덮지 않습니다."}},
    {"searchPause", {"暂停/继续搜索", "暫停/繼續搜尋", "Pause/resume search", "検索の一時停止/再開", "검색 일시정지/계속"},
     {"在阶段边界暂停或继续全网搜索，不打断正在进行的请求。",
      "在階段邊界暫停或繼續全網搜尋，不打斷正在進行的請求。",
      "Pause or resume the web search at stage boundaries without aborting in-flight requests.",
      "段階の区切りで検索を一時停止/再開。進行中のリクエストは中断しません。",
      "단계 경계에서 검색을 일시정지/계속합니다. 진행 중 요청은 중단하지 않습니다."}},
    {"searchStop", {"停止搜索", "停止搜尋", "Stop search", "検索を停止", "검색 중지"},
     {"停止全网搜索，已拿到的候选保留在结果列表。",
      "停止全網搜尋，已拿到的候選保留在結果列表。",
      "Stop the web search; candidates already found stay in the list.",
      "ウェブ検索を停止。取得済み候補はリストに残ります。",
      "웹 검색을 중지합니다. 이미 찾은 후보는 목록에 남습니다."}},
    {"searchResults", {"搜索结果", "搜尋結果", "Search results", "検索結果", "검색 결과"},
     {"候选列表：来源 · 标题 · 片段。双击有正文的候选填入输入框；只有片段的候选不会填入。",
      "候選列表：來源 · 標題 · 片段。雙擊有正文的候選填入輸入框；只有片段的候選不會填入。",
      "Candidates: source · title · snippet. Double-click one with full text to fill it in; snippet-only candidates are not filled.",
      "候補リスト：出典・タイトル・抜粋。本文のある候補をダブルクリックで入力。抜粋のみは入力しません。",
      "후보 목록: 출처·제목·발췌. 본문이 있는 후보를 더블클릭하면 채워지고, 발췌만 있는 후보는 채우지 않습니다."}},
    {"searchApplyCandidate", {"填入所选候选", "填入所選候選", "Fill in selected candidate", "選択した候補を入力", "선택한 후보 채우기"},
     {"把结果列表中选中的候选正文填入输入框，填入后请核对再清理分页。",
      "把結果列表中選中的候選正文填入輸入框，填入後請核對再清理分頁。",
      "Fill the selected candidate text into the input; check it before cleaning/paginating.",
      "選択候補の本文を入力欄へ。確認してから整理・分割を。",
      "선택한 후보 본문을 입력란에 채웁니다. 확인 후 정리/나누기를 하세요."}},
    {"searchApplyRecommend", {"填入推荐文本", "填入推薦文字", "Fill in recommended text", "おすすめテキストを入力", "추천 텍스트 채우기"},
     {"把多来源比对出的共识推荐文本填入输入框；高亮行表示仅推荐来源有此行，需人工核对。",
      "把多來源比對出的共識推薦文字填入輸入框；高亮行表示僅推薦來源有此行，需人工核對。",
      "Fill in the consensus recommendation from comparing sources; highlighted lines appear only in the recommended source and need checking.",
      "複数出典の比較による推奨テキストを入力。ハイライト行は推奨出典のみにある行で要確認。",
      "여러 출처 비교로 만든 합의 추천 텍스트를 채웁니다. 강조 행은 추천 출처에만 있어 확인이 필요합니다."}},
    {"searchLoginFetch", {"登录后抓取", "登入後抓取", "Fetch after login", "ログイン後に取得", "로그인 후 가져오기"},
     {"仅当技术手段都抓不到正文时才启用：用系统浏览器登录该站后抓取，登录信息只在内存、不落盘。",
      "僅當技術手段都抓不到正文時才啟用：用系統瀏覽器登入該站後抓取，登入資訊只在記憶體、不落盤。",
      "Enabled only when technical means cannot fetch the text: log in via the system browser; credentials stay in memory only.",
      "技術的に取得できない場合のみ有効。システムブラウザでログインして取得、認証情報はメモリのみ。",
      "기술적 방법으로 본문을 못 가져올 때만 활성화됩니다. 시스템 브라우저로 로그인해 가져오며 정보는 메모리에만 둡니다."}},
    // ---- 校对页 ----
    {"optNotation", {"删简谱数字行", "刪簡譜數字行", "Remove notation number lines", "簡譜数字行を削除", "숫자 악보 행 삭제"},
     {"清理时删掉简谱数字/小节线一类谱面行，只留歌词。",
      "清理時刪掉簡譜數字/小節線一類譜面行，只留歌詞。",
      "During cleanup, drop numbered-notation/bar lines, keeping lyrics only.",
      "整理時に簡譜数字・小節線などの行を削除し歌詞のみ残す。",
      "정리 시 숫자 악보/마디선 행을 지우고 가사만 남깁니다."}},
    {"optChords", {"删和弦行与谱头信息", "刪和弦行與譜頭資訊", "Remove chord lines & sheet headers", "コード行と楽譜ヘッダーを削除", "코드 행과 악보 머리 정보 삭제"},
     {"清理时删掉和弦行（如 C G Am）与谱头信息行。",
      "清理時刪掉和弦行（如 C G Am）與譜頭資訊行。",
      "During cleanup, drop chord lines (e.g. C G Am) and sheet header lines.",
      "整理時にコード行（C G Amなど）と楽譜ヘッダー行を削除。",
      "정리 시 코드 행(C G Am 등)과 악보 머리 행을 지웁니다."}},
    {"optEdges", {"去行首尾数字符号", "去行首尾數字符號", "Trim edge numbers/symbols", "行頭・行末の数字記号を除去", "행 앞뒤 숫자·기호 제거"},
     {"去掉每行首尾的数字与符号（如序号、星号）。",
      "去掉每行首尾的數字與符號（如序號、星號）。",
      "Strip numbers and symbols at line starts/ends (numbering, asterisks).",
      "各行の頭と末尾の数字・記号（番号、アスタリスクなど）を除去。",
      "각 행 앞뒤의 숫자와 기호(번호, 별표 등)를 제거합니다."}},
    {"optSpaces", {"只去汉字间空格", "只去漢字間空格", "Remove spaces between Han characters", "漢字間の空白のみ除去", "한자 사이 공백만 제거"},
     {"只删汉字与汉字之间的空格，英文单词间空格保留。",
      "只刪漢字與漢字之間的空格，英文單詞間空格保留。",
      "Remove only spaces between Han characters; spaces between English words stay.",
      "漢字と漢字の間の空白だけ削除。英単語間の空白は保持。",
      "한자와 한자 사이 공백만 지우고 영어 단어 사이 공백은 유지합니다."}},
    {"optPunct", {"去除标点符号", "去除標點符號", "Remove punctuation", "句読点を除去", "구두점 제거"},
     {"清理时去掉歌词中的标点符号，上屏更干净。",
      "清理時去掉歌詞中的標點符號，上屏更乾淨。",
      "Remove punctuation from lyrics for a cleaner on-screen look.",
      "整理時に歌詞の句読点を除去し、画面をすっきりさせる。",
      "정리 시 가사의 구두점을 제거해 화면을 깔끔하게 합니다."}},
    {"optStripPinyin", {"去括号拼音", "去括號拼音", "Remove parenthesized pinyin", "括弧内ピンインを除去", "괄호 병음 제거"},
     {"删掉歌词里括号标注的拼音（如 （ni）），拼音由工具逐字生成。",
      "刪掉歌詞裡括號標註的拼音（如 （ni）），拼音由工具逐字產生。",
      "Remove pinyin written in parentheses in the source; pinyin is generated per character instead.",
      "原文の括弧内ピンイン（例（ni））を削除。ピンインは文字ごとに生成。",
      "원문에 괄호로 적힌 병음(예 (ni))을 지웁니다. 병음은 글자별로 생성됩니다."}},
    {"sheetBtn", {"谱面过滤＋分组", "譜面過濾＋分組", "Sheet filter & grouping", "楽譜フィルタ＋グループ化", "악보 필터 + 그룹화"},
     {"按开关过滤谱面杂质并识别段落分组，适合从歌谱复制/OCR 的文本。",
      "按開關過濾譜面雜質並識別段落分組，適合從歌譜複製/OCR 的文字。",
      "Filter sheet clutter per the toggles and detect section grouping; good for copied/OCR sheet text.",
      "トグルに従い楽譜の不要部分を除き段落を識別。コピー/OCRした楽譜テキスト向け。",
      "토글에 따라 악보 잡음을 거르고 단락 그룹을 인식합니다. 복사/OCR 악보 텍스트에 적합."}},
    {"organizeBtn", {"智能整理结构", "智慧整理結構", "Smart structure", "スマート構造整理", "스마트 구조 정리"},
     {"自动整理段落结构：识别主歌/副歌/桥段等并归位，整理后请核对段落顺序。",
      "自動整理段落結構：識別主歌/副歌/橋段等並歸位，整理後請核對段落順序。",
      "Auto-organize section structure (verse/chorus/bridge); check the order afterwards.",
      "段落構造を自動整理（主歌/副歌/ブリッジ識別）。後は順序を確認。",
      "단락 구조를 자동 정리합니다(절/후렴/브리지 인식). 이후 순서를 확인하세요."}},
    {"cleanBtn", {"智能清理", "智慧清理", "Smart cleanup", "スマート整理", "스마트 정리"},
     {"按上方开关清理歌词并删除乱码，清理明细可在「乱码清单明细」查看。",
      "按上方開關清理歌詞並刪除亂碼，清理明細可在「亂碼清單明細」查看。",
      "Clean lyrics per the toggles and remove garbled text; details under the garble list.",
      "上のトグルで整理し文字化けを削除。明細は文字化けリストで確認。",
      "위 토글대로 정리하고 깨진 문자를 지웁니다. 상세는 깨진 문자 목록에서 확인."}},
    {"toSimp", {"转简体", "轉簡體", "To Simplified", "簡体字へ", "간체로"},
     {"把输入框歌词转成简体中文（「祢」保持不变）。",
      "把輸入框歌詞轉成簡體中文（「祢」保持不變）。",
      "Convert the input lyrics to Simplified Chinese (祢 stays unchanged).",
      "入力歌詞を簡体字に変換（「祢」は不変）。",
      "입력 가사를 간체로 변환합니다(祢는 그대로)."}},
    {"toTrad", {"转繁体", "轉繁體", "To Traditional", "繁体字へ", "번체로"},
     {"把输入框歌词转成繁体中文（「祢」保持不变，不转「禰」）。",
      "把輸入框歌詞轉成繁體中文（「祢」保持不變，不轉「禰」）。",
      "Convert the input lyrics to Traditional Chinese (祢 stays 祢, never 禰).",
      "入力歌詞を繁体字に変換（「祢」は「禰」にしない）。",
      "입력 가사를 번체로 변환합니다(祢는 禰로 바꾸지 않음)."}},
    {"semanticBtn", {"疑似错字检查", "疑似錯字檢查", "Suspected typo check", "誤字チェック", "오타 의심 검사"},
     {"按语义词表标出疑似错字，逐条接受或忽略，不自动改原文。",
      "按語義詞表標出疑似錯字，逐條接受或忽略，不自動改原文。",
      "Flag suspected typos from a semantic word list; accept or ignore each, nothing auto-changes.",
      "意味語彙表で疑わしい誤字を提示。1件ずつ承認/無視、自動変更なし。",
      "의미 단어 목록으로 오타 의심을 표시합니다. 건별로 수락/무시하며 자동 변경은 없습니다."}},
    {"garbleBtn", {"乱码清单明细", "亂碼清單明細", "Garbled-text details", "文字化け明細", "깨진 문자 상세"},
     {"查看最近一次智能清理删掉的乱码明细（原行/删掉/结果）。",
      "查看最近一次智慧清理刪掉的亂碼明細（原行/刪掉/結果）。",
      "See what the last smart cleanup removed as garbled text (original/removed/result).",
      "直近のスマート整理で削除した文字化けの明細（原文/削除/結果）。",
      "최근 스마트 정리에서 지운 깨진 문자 상세(원행/삭제/결과)를 봅니다."}},
    // ---- 拆页页 ----
    {"maxCharsSpin", {"每页最多字数", "每頁最多字數", "Max characters per page", "1ページ最大文字数", "페이지당 최대 글자 수"},
     {"一页歌词总字数上限（默认 24）。整行装页不拆行，超了整行移到下一页。",
      "一頁歌詞總字數上限（預設 24）。整行裝頁不拆行，超了整行移到下一頁。",
      "Character cap per page (default 24). Lines are never split; overflow moves whole lines to the next page.",
      "1ページの文字数上限（既定24）。行は割らず、超えたら行ごと次ページへ。",
      "페이지당 글자 수 상한(기본 24). 행을 쪼개지 않고 넘치면 행째 다음 페이지로."}},
    {"maxLinesSpin", {"每页最多行数", "每頁最多行數", "Max lines per page", "1ページ最大行数", "페이지당 최대 행 수"},
     {"一页最多几行歌词。原文+拼音+译文算一整块，放不下自动缩字号。",
      "一頁最多幾行歌詞。原文+拼音+譯文算一整塊，放不下自動縮字號。",
      "Maximum lyric lines per page. Original+pinyin+translation count as one block and shrink to fit.",
      "1ページの最大行数。原文+ピンイン+訳文は一括で、入らなければ自動縮小。",
      "페이지당 최대 행 수. 원문+병음+번역은 한 블록으로 계산해 안 들어가면 축소합니다."}},
    {"titlePageCheck", {"生成歌名页", "產生歌名頁", "Generate title slide", "タイトルスライドを生成", "제목 슬라이드 생성"},
     {"开启后第一页为歌名页（歌名+歌手），之后是歌词页。",
      "開啟後第一頁為歌名頁（歌名+歌手），之後是歌詞頁。",
      "First page becomes the title slide (title + artist), then lyric pages.",
      "最初のページがタイトル（曲名+歌手）、その後が歌詞ページ。",
      "첫 페이지가 제목 슬라이드(제목+가수)가 되고 이후 가사 페이지가 이어집니다."}},
    {"pageByCombo", {"分页依据", "分頁依據", "Paging basis", "分割基準", "나누기 기준"},
     {"按字数+行数（默认）、只按行数或只按字数决定一页装多少。",
      "按字數+行數（預設）、只按行數或只按字數決定一頁裝多少。",
      "Page capacity by characters+lines (default), lines only, or characters only.",
      "文字数+行数（既定）、行数のみ、文字数のみで1ページ量を決定。",
      "글자+행(기본), 행만, 글자만 중 하나로 페이지 용량을 정합니다."}},
    {"paginateModeCombo", {"分页方式", "分頁方式", "Paging mode", "分割方式", "나누기 방식"},
     {"按段落分页：每段单独起页；连续排满：跨段连续装满一页。",
      "按段落分頁：每段單獨起頁；連續排滿：跨段連續裝滿一頁。",
      "By section: each section starts a new page. Flow: fill pages continuously across sections.",
      "段落ごと：各段落が新ページ。連続：段落をまたいで詰める。",
      "단락별: 각 단락이 새 페이지. 연속: 단락을 넘어 페이지를 채웁니다."}},
    {"labelAsTagCheck", {"段落名作分组标签", "段落名作分組標籤", "Section name as group label", "段落名をグループラベルに", "단락 이름을 그룹 라벨로"},
     {"开启后段落名只作 ProPresenter 分组标签、不上屏；关掉则段落名显示在页面上。",
      "開啟後段落名只作 ProPresenter 分組標籤、不上屏；關掉則段落名顯示在頁面上。",
      "On: section names are ProPresenter group labels only, not shown on screen. Off: shown on the page.",
      "オン：段落名はProPresenterのグループラベルのみで画面に出ない。オフ：ページに表示。",
      "켜면 단락 이름은 ProPresenter 그룹 라벨로만 쓰이고 화면에 안 나옵니다. 끄면 페이지에 표시."}},
    // ---- 字体页 ----
    {"fontCombo", {"字体", "字體", "Font", "フォント", "글꼴"},
     {"从系统字体里选（可输入）。优先用 Windows/WPS 自带字体，换电脑不易被替换；不在清单内会给出提示。",
      "從系統字體裡選（可輸入）。優先用 Windows/WPS 自帶字體，換電腦不易被替換；不在清單內會給出提示。",
      "Pick from system fonts (type to search). Prefer Windows/WPS bundled fonts to avoid substitution on other PCs; a hint warns otherwise.",
      "システムフォントから選択（入力可）。Windows/WPS標準フォント推奨、他PCで代替されにくい。",
      "시스템 글꼴에서 선택(입력 가능). Windows/WPS 기본 글꼴을 권장하며 목록 밖이면 힌트가 뜹니다."}},
    {"zhSizeSpin", {"歌词字号", "歌詞字號", "Lyric size", "歌詞サイズ", "가사 크기"},
     {"以 720 高画布为基准的字号（标准 100），1080 高自动放大到 150。原文调字号后框高随字号走、不裁字。",
      "以 720 高畫布為基準的字號（標準 100），1080 高自動放大到 150。原文調字號後框高隨字號走、不裁字。",
      "Size on a 720p canvas baseline (standard 100; 150 at 1080p). Box height follows size, no clipped glyphs.",
      "720基準のサイズ（標準100、1080で150）。枠高さはサイズに追随し文字は切れません。",
      "720 캔버스 기준 크기(표준 100, 1080에서 150). 상자 높이가 크기를 따라 글자가 잘리지 않습니다."}},
    {"textColorEdit", {"文字颜色", "文字顏色", "Text color", "文字色", "글자 색상"},
     {"填 #rrggbb 颜色值，如 #ffffff 为白色。主题自带颜色时改这里会覆盖主题文字色。",
      "填 #rrggbb 顏色值，如 #ffffff 為白色。主題自帶顏色時改這裡會覆蓋主題文字色。",
      "Hex color #rrggbb, e.g. #ffffff for white. Editing overrides the theme text color.",
      "#rrggbb形式（例 #ffffff は白）。変更するとテーマの文字色を上書き。",
      "#rrggbb 색상값(예 #ffffff 흰색). 바꾸면 테마 글자 색을 덮어씁니다."}},
    {"boldCheck", {"粗体", "粗體", "Bold", "太字", "굵게"},
     {"歌词文字加粗。拼音/英文默认也用粗体更醒目。",
      "歌詞文字加粗。拼音/英文預設也用粗體更醒目。",
      "Bold lyric text. Pinyin/English are bold by default for legibility.",
      "歌詞を太字に。ピンイン/英語も既定で太字。",
      "가사를 굵게. 병음/영어도 기본 굵게 표시됩니다."}},
    {"italicCheck", {"斜体", "斜體", "Italic", "斜体", "기울임"},
     {"歌词文字斜体。中文斜体多为合成倾斜，慎用。",
      "歌詞文字斜體。中文斜體多為合成傾斜，慎用。",
      "Italic lyric text. Chinese italics are usually synthesized oblique; use with care.",
      "歌詞を斜体に。中国語の斜体は合成傾斜が多いので注意。",
      "가사 기울임. 중국어 기울임은 합성 기울기가 많아 주의하세요."}},
    {"alignCombo", {"对齐", "對齊", "Alignment", "配置", "정렬"},
     {"歌词左对齐/右对齐/居中（默认居中）。逐段对齐在段落页单独设。",
      "歌詞左對齊/右對齊/居中（預設居中）。逐段對齊在段落頁單獨設。",
      "Left/right/center alignment (center by default). Per-section alignment lives on the Sections page.",
      "左/右/中央揃え（既定は中央）。段落ごとの配置は段落ページで。",
      "왼쪽/오른쪽/가운데 정렬(기본 가운데). 단락별 정렬은 단락 페이지에서."}},
    {"lineHeightSpin", {"行距倍数", "行距倍數", "Line spacing", "行間倍率", "줄 간격 배율"},
     {"行距 = 字号 × 倍数。拼音/译文与原文紧贴，行距只影响行与行之间。",
      "行距 = 字號 × 倍數。拼音/譯文與原文緊貼，行距只影響行與行之間。",
      "Line spacing = size × factor. Pinyin/translation stay tight to the original; spacing affects line gaps only.",
      "行間 = サイズ × 倍率。ピンイン/訳文は原文に密着し、行間は行同士のみ。",
      "줄 간격 = 크기 × 배율. 병음/번역은 원문에 바짝 붙고 간격은 행 사이에만 적용됩니다."}},
    // ---- 段落页 ----
    {"sectionList", {"段落列表", "段落列表", "Section list", "段落リスト", "단락 목록"},
     {"当前歌曲的段落（主歌/副歌…）与行数。先选中一段，再改名/移动/设格式。",
      "目前歌曲的段落（主歌/副歌…）與行數。先選中一段，再改名/移動/設格式。",
      "Sections of the current song with line counts. Select one, then rename/move/format it.",
      "現在の曲の段落と行数。選択してから名前変更・移動・書式設定。",
      "현재 곡의 단락과 행 수. 먼저 선택한 뒤 이름 변경·이동·서식을 적용하세요."}},
    {"sectionNameEdit", {"段落名", "段落名", "Section name", "段落名", "단락 이름"},
     {"填段落名（如 主歌一、副歌），配合「改名」或「新增段落」使用。",
      "填段落名（如 主歌一、副歌），配合「改名」或「新增段落」使用。",
      "Section name (e.g. Verse 1, Chorus) used with Rename or Add section.",
      "段落名（例 主歌、副歌）。「名前を変更」「段落を追加」と併用。",
      "단락 이름(예 절 1, 후렴). 이름 변경/단락 추가와 함께 사용."}},
    {"sectionAlign", {"段落对齐", "段落對齊", "Section alignment", "段落の配置", "단락 정렬"},
     {"所选段落的对齐方式，点「应用对齐/行距」生效。",
      "所選段落的對齊方式，點「套用對齊/行距」生效。",
      "Alignment for the selected section; apply with Apply alignment/spacing.",
      "選択段落の配置。「配置/行間を適用」で反映。",
      "선택한 단락의 정렬. 정렬/줄 간격 적용을 눌러 반영."}},
    {"sectionLineHeight", {"段落行距", "段落行距", "Section line spacing", "段落の行間", "단락 줄 간격"},
     {"所选段落的行距倍数，点「应用对齐/行距」生效。",
      "所選段落的行距倍數，點「套用對齊/行距」生效。",
      "Line-spacing factor for the selected section; apply with Apply alignment/spacing.",
      "選択段落の行間倍率。「配置/行間を適用」で反映。",
      "선택한 단락의 줄 간격 배율. 정렬/줄 간격 적용을 눌러 반영."}},
    {"sectionRename", {"段落改名", "段落改名", "Rename section", "段落名を変更", "단락 이름 변경"},
     {"把选中段落改成上方输入框里的名字。",
      "把選中段落改成上方輸入框裡的名字。",
      "Rename the selected section to the name in the box above.",
      "選択段落を上の入力欄の名前に変更。",
      "선택한 단락 이름을 위 입력란 이름으로 바꿉니다."}},
    {"sectionUp", {"段落上移", "段落上移", "Move section up", "段落を上へ", "단락 위로"},
     {"选中段落与上一段交换顺序（播放顺序随之改变）。",
      "選中段落與上一段交換順序（播放順序隨之改變）。",
      "Swap the selected section with the one above (play order follows).",
      "選択段落を一つ上と入れ替え（再生順も連動）。",
      "선택한 단락을 위 단락과 바꿉니다(재생 순서도 연동)."}},
    {"sectionDown", {"段落下移", "段落下移", "Move section down", "段落を下へ", "단락 아래로"},
     {"选中段落与下一段交换顺序。",
      "選中段落與下一段交換順序。",
      "Swap the selected section with the one below.",
      "選択段落を一つ下と入れ替え。",
      "선택한 단락을 아래 단락과 바꿉니다."}},
    {"sectionRemove", {"删除段落", "刪除段落", "Delete section", "段落を削除", "단락 삭제"},
     {"删除选中段落及其歌词行。删错可用编辑菜单撤销输入框内容，但段落删除请谨慎。",
      "刪除選中段落及其歌詞行。刪錯可用編輯選單復原輸入框內容，但段落刪除請謹慎。",
      "Delete the selected section and its lines. Use with care.",
      "選択段落とその行を削除。慎重に。",
      "선택한 단락과 그 행을 삭제합니다. 신중히 사용하세요."}},
    {"sectionAdd", {"新增段落", "新增段落", "Add section", "段落を追加", "단락 추가"},
     {"按上方输入框的名字新增一个空段落，再到导入页补歌词或移动行。",
      "按上方輸入框的名字新增一個空段落，再到匯入頁補歌詞或移動行。",
      "Add an empty section with the name above; fill lyrics on the Import page.",
      "上の名前で空の段落を追加し、インポート画面で歌詞を補う。",
      "위 이름으로 빈 단락을 추가하고 가져오기 페이지에서 가사를 채우세요."}},
    {"sectionFormatApply", {"应用对齐/行距", "套用對齊/行距", "Apply alignment/spacing", "配置/行間を適用", "정렬/줄 간격 적용"},
     {"把所选对齐与行距应用到选中段落，预览随即刷新。",
      "把所選對齊與行距套用到選中段落，預覽隨即刷新。",
      "Apply the chosen alignment and spacing to the selected section; preview refreshes.",
      "選択した配置と行間を選択段落に適用しプレビュー更新。",
      "선택한 정렬과 줄 간격을 단락에 적용하고 미리보기를 갱신합니다."}},
    {"applyCharFormat", {"应用逐字格式", "套用逐字格式", "Apply per-character format", "文字単位の書式を適用", "글자별 서식 적용"},
     {"按行号/起字/止字/颜色，给选中段落某行某几个字单独上色加粗。",
      "按行號/起字/止字/顏色，給選中段落某行某幾個字單獨上色加粗。",
      "Color/bolden specific characters by line number and character range in the selected section.",
      "行番号・開始/終了文字・色で、選択段落の特定文字だけ色付け・太字。",
      "행 번호·시작/끝 글자·색상으로 선택 단락의 특정 글자만 색상/굵게 적용."}},
    {"applyLineFormat", {"应用逐句格式", "套用逐句格式", "Apply per-line format", "行単位の書式を適用", "행별 서식 적용"},
     {"给选中段落的整行（按行号）上色加粗。",
      "給選中段落的整行（按行號）上色加粗。",
      "Color/bolden a whole line (by line number) in the selected section.",
      "選択段落の行全体（行番号指定）に色付け・太字。",
      "선택 단락의 한 행 전체(행 번호 지정)에 색상/굵게 적용."}},
    {"applyTitleCharFormat", {"歌名逐字格式", "歌名逐字格式", "Title per-character format", "タイトル文字単位の書式", "제목 글자별 서식"},
     {"给歌名页歌名的某几个字（起字/止字）单独上色加粗。",
      "給歌名頁歌名的某幾個字（起字/止字）單獨上色加粗。",
      "Color/bolden specific characters of the title on the title slide.",
      "タイトルスライドの曲名の特定文字に色付け・太字。",
      "제목 슬라이드 제목의 특정 글자에 색상/굵게 적용."}},
    {"applyArtistCharFormat", {"歌手逐字格式", "歌手逐字格式", "Artist per-character format", "歌手文字単位の書式", "가수 글자별 서식"},
     {"给歌名页歌手的某几个字单独上色加粗。",
      "給歌名頁歌手的某幾個字單獨上色加粗。",
      "Color/bolden specific characters of the artist name on the title slide.",
      "タイトルスライドの歌手名の特定文字に色付け・太字。",
      "제목 슬라이드 가수 이름의 특정 글자에 색상/굵게 적용."}},
    {"applyCharFormatFull", {"应用逐字全格式", "套用逐字全格式", "Apply full per-character format", "文字単位の全書式を適用", "글자별 전체 서식 적용"},
     {"一次应用颜色/粗体/斜体/字号倍率/字体到指定字区间，字体留空为继承。",
      "一次套用顏色/粗體/斜體/字號倍率/字體到指定字區間，字體留空為繼承。",
      "Apply color/bold/italic/size scale/font to the character range at once; empty font inherits.",
      "色・太字・斜体・サイズ倍率・フォントを文字範囲に一括適用。フォント空欄は継承。",
      "색상·굵게·기울임·크기 배율·글꼴을 글자 범위에 한 번에 적용. 글꼴 비우면 상속."}},
    // ---- 样式页 ----
    {"themeList", {"主题列表", "主題列表", "Theme list", "テーマリスト", "테마 목록"},
     {"内置主题样式，选中后点「应用所选主题」。装饰尺寸随整首最长行与字号统一缩放，各页一致。",
      "內置主題樣式，選中後點「套用所選主題」。裝飾尺寸隨整首最長行與字號統一縮放，各頁一致。",
      "Built-in themes; select then Apply. Decoration scales with the longest line and font size, consistent on every page.",
      "内蔵テーマ。選択して適用。装飾は最長行とサイズに合わせて全ページ統一。",
      "내장 테마. 선택 후 적용하세요. 장식은 최장 행과 글자 크기에 맞춰 모든 페이지 통일됩니다."}},
    {"decorationCombo", {"装饰", "裝飾", "Decoration", "装飾", "장식"},
     {"选装饰样式：无/上下横线/左侧竖线/四角「」/边框。括号会动态外扩包住文本，包不住自动缩字号，绝不溢出。",
      "選裝飾樣式：無/上下橫線/左側豎線/四角「」/邊框。括號會動態外擴包住文字，包不住自動縮字號，絕不溢出。",
      "Decoration: none/top-bottom lines/left line/corner brackets/frame. Brackets expand to wrap the text and shrink type if needed; never overflow.",
      "装飾：なし/上下線/左線/四隅「」/枠。括弧は文字を包むよう広がり、入らなければ縮小、溢れません。",
      "장식: 없음/위아래 선/왼쪽 선/모서리 「」/테두리. 괄호가 텍스트를 감싸도록 넓어지고 안 들어가면 축소해 넘치지 않습니다."}},
    {"themeApply", {"应用所选主题", "套用所選主題", "Apply selected theme", "選択テーマを適用", "선택한 테마 적용"},
     {"把主题列表中选中的主题应用到整首歌并刷新预览。",
      "把主題列表中選中的主題套用到整首歌並刷新預覽。",
      "Apply the selected theme to the whole song and refresh the preview.",
      "選択テーマを曲全体に適用しプレビュー更新。",
      "선택한 테마를 곡 전체에 적용하고 미리보기를 갱신합니다."}},
    {"exportProTheme", {"导出 .proTheme", "匯出 .proTheme", "Export .proTheme", ".proTheme を書き出し", ".proTheme 내보내기"},
     {"每页导出一个 .proTheme 文件（分别下载、不打包 zip），到所选文件夹。",
      "每頁匯出一個 .proTheme 檔案（分別下載、不打包 zip），到所選資料夾。",
      "One .proTheme file per page into the chosen folder (separate files, no zip).",
      "ページごとに .proTheme を1ファイルずつ選択フォルダへ（zipにしない）。",
      "페이지마다 .proTheme 파일 1개씩 선택 폴더로 내보냅니다(zip 아님)."}},
    {"templateList", {"样式模板", "樣式範本", "Style templates", "スタイルテンプレート", "스타일 템플릿"},
     {"已保存的样式模板，选中后可应用或删除。",
      "已儲存的樣式範本，選中後可套用或刪除。",
      "Saved style templates; select to apply or delete.",
      "保存済みスタイルテンプレート。選択して適用/削除。",
      "저장된 스타일 템플릿. 선택해 적용하거나 삭제하세요."}},
    {"templateNameEdit", {"模板名", "範本名", "Template name", "テンプレート名", "템플릿 이름"},
     {"填模板名，配合「保存为模板」把当前字体/主题/装饰存下来复用。",
      "填範本名，配合「儲存為範本」把目前字體/主題/裝飾存下來複用。",
      "Template name for Save as template, storing current font/theme/decoration for reuse.",
      "テンプレート名。「テンプレートとして保存」で現在のフォント/テーマ/装飾を保存。",
      "템플릿 이름. 템플릿으로 저장과 함께 현재 글꼴/테마/장식을 저장해 재사용."}},
    {"saveTemplate", {"保存为模板", "儲存為範本", "Save as template", "テンプレートとして保存", "템플릿으로 저장"},
     {"把当前样式按上方模板名保存，之后一键应用到别的歌。",
      "把目前樣式按上方範本名儲存，之後一鍵套用到別的歌。",
      "Save the current style under the name above for one-click reuse on other songs.",
      "現在のスタイルを上の名前で保存し、他の曲にワンクリック適用。",
      "현재 스타일을 위 이름으로 저장해 다른 곡에 한 번에 적용."}},
    {"applyTemplate", {"应用模板", "套用範本", "Apply template", "テンプレートを適用", "템플릿 적용"},
     {"把选中的样式模板应用到当前歌。",
      "把選中的樣式範本套用到目前歌。",
      "Apply the selected style template to the current song.",
      "選択テンプレートを現在の曲に適用。",
      "선택한 스타일 템플릿을 현재 곡에 적용."}},
    {"deleteTemplate", {"删除模板", "刪除範本", "Delete template", "テンプレートを削除", "템플릿 삭제"},
     {"删除选中的样式模板，不影响已导出的文件。",
      "刪除選中的樣式範本，不影響已匯出的檔案。",
      "Delete the selected template; exported files are unaffected.",
      "選択テンプレートを削除。書き出し済みファイルに影響なし。",
      "선택한 템플릿 삭제. 이미 내보낸 파일은 영향 없습니다."}},
    // ---- 翻译·拼音页 ----
    {"englishCheck", {"英文译文行", "英文譯文行", "English translation line", "英語訳の行", "영어 번역 행"},
     {"开启后每行原文下方显示英文译文行，与原文紧贴、首字母大写。",
      "開啟後每行原文下方顯示英文譯文行，與原文緊貼、首字母大寫。",
      "Show an English line under each original line, tight against it, first letter capitalized.",
      "各原文行の下に英語訳を密着表示、先頭は大文字。",
      "각 원문 행 아래 영어 번역 행을 바짝 붙여 표시, 첫 글자 대문자."}},
    {"targetLangCombo", {"目标语言", "目標語言", "Target language", "対象言語", "대상 언어"},
     {"选翻译目标语言，点「翻译当前歌词」生成译文。",
      "選翻譯目標語言，點「翻譯目前歌詞」產生譯文。",
      "Choose the target language, then Translate current lyrics.",
      "対象言語を選び「現在の歌詞を翻訳」。",
      "대상 언어를 고르고 현재 가사 번역을 누르세요."}},
    {"translateBtn", {"翻译当前歌词", "翻譯目前歌詞", "Translate current lyrics", "現在の歌詞を翻訳", "현재 가사 번역"},
     {"直连优先、备用线路兜底翻译；译文先到译文区预览编辑，确认后再填入，不直接覆盖原文。",
      "直連優先、備用線路兜底翻譯；譯文先到譯文區預覽編輯，確認後再填入，不直接覆蓋原文。",
      "Translate direct-first with backup fallback. The result lands in the editable area first; apply only after review.",
      "直接接続優先、予備回線で補完。訳文は編集欄で確認してから反映、原文は上書きしません。",
      "직접 연결 우선, 예비 회선 보완. 번역문은 편집 영역에서 확인 후 적용하며 원문을 덮지 않습니다."}},
    {"translateResult", {"译文区", "譯文區", "Translation area", "訳文欄", "번역 영역"},
     {"译文在这里预览和修改，行数须与歌词行数一致才能填入。",
      "譯文在這裡預覽和修改，行數須與歌詞行數一致才能填入。",
      "Preview and edit the translation here; line count must match the lyrics to apply.",
      "訳文のプレビューと編集。行数が歌詞と一致しないと反映できません。",
      "번역문 미리보기와 편집. 행 수가 가사와 같아야 적용됩니다."}},
    {"applyTranslationBtn", {"填入译文行", "填入譯文行", "Apply to translation lines", "訳文行に反映", "번역 행에 적용"},
     {"把译文区内容逐行填入译文行，原文不动；行数不一致时会提示先改齐。",
      "把譯文區內容逐行填入譯文行，原文不動；行數不一致時會提示先改齊。",
      "Apply the translation line by line; original unchanged. Mismatched line counts are rejected with a hint.",
      "訳文を行ごとに反映、原文は不変。行数不一致は警告して未反映。",
      "번역문을 행별로 적용, 원문은 그대로. 행 수가 다르면 안내 후 적용하지 않습니다."}},
    {"aiProviderCombo", {"AI 提供方", "AI 提供方", "AI provider", "AIプロバイダー", "AI 제공자"},
     {"选翻译 AI 提供方；未配置密钥时自动走无密钥机翻。密钥按提供方分开保存。",
      "選翻譯 AI 提供方；未設定金鑰時自動走無金鑰機翻。金鑰按提供方分開儲存。",
      "Translation AI provider; without a key it falls back to keyless machine translation. Keys are stored per provider.",
      "翻訳AIプロバイダー。キー未設定時はキー不要の機械翻訳へ。キーはプロバイダー別保存。",
      "번역 AI 제공자. 키가 없으면 키 없는 기계 번역으로 대체. 키는 제공자별로 저장."}},
    {"aiModelCombo", {"AI 模型", "AI 模型", "AI model", "AIモデル", "AI 모델"},
     {"选或输入模型名（可自定义，如豆包接入点）。",
      "選或輸入模型名（可自訂，如豆包接入點）。",
      "Pick or type a model name (custom names allowed).",
      "モデル名を選択または入力（カスタム可）。",
      "모델 이름을 선택하거나 입력(사용자 지정 가능)."}},
    {"aiEndpointEdit", {"AI 端点", "AI 端點", "AI endpoint", "AIエンドポイント", "AI 엔드포인트"},
     {"留空用提供方默认端点；填了则用你填的地址（直连优先）。",
      "留空用提供方預設端點；填了則用你填的位址（直連優先）。",
      "Empty = provider default endpoint; filled = your address (direct first).",
      "空欄はプロバイダー既定。入力するとそのアドレスを使用（直接接続優先）。",
      "비우면 제공자 기본 엔드포인트, 채우면 입력 주소 사용(직접 연결 우선)."}},
    {"translateApiKeyEdit", {"翻译 API 密钥", "翻譯 API 金鑰", "Translation API key", "翻訳APIキー", "번역 API 키"},
     {"输入后点「保存密钥」，只存本机、不回显明文；留空则走无密钥机翻。",
      "輸入後點「儲存金鑰」，只存本機、不回顯明文；留空則走無金鑰機翻。",
      "Enter then Save key; stored locally only, never shown back. Empty = keyless machine translation.",
      "入力して「キーを保存」。ローカルのみに保存し再表示なし。空欄はキー不要の機械翻訳。",
      "입력 후 키 저장. 로컬에만 저장하고 다시 표시하지 않습니다. 비우면 키 없는 기계 번역."}},
    {"saveTranslateKeyBtn", {"保存密钥", "儲存金鑰", "Save key", "キーを保存", "키 저장"},
     {"保存上方输入的翻译密钥到本机（按当前提供方分开存）。",
      "儲存上方輸入的翻譯金鑰到本機（按目前提供方分開存）。",
      "Save the entered translation key locally (per current provider).",
      "入力した翻訳キーをローカル保存（現在のプロバイダー別）。",
      "입력한 번역 키를 로컬에 저장(현재 제공자별)."}},
    {"clearTranslateKeyBtn", {"清除密钥", "清除金鑰", "Clear key", "キーを消去", "키 지우기"},
     {"清除当前提供方的翻译密钥，之后走无密钥机翻。",
      "清除目前提供方的翻譯金鑰，之後走無金鑰機翻。",
      "Clear the current provider key; keyless machine translation afterwards.",
      "現在のプロバイダーのキーを消去。以後はキー不要の機械翻訳。",
      "현재 제공자 키를 지웁니다. 이후 키 없는 기계 번역 사용."}},
    // ---- 分页预览页 ----
    {"pagePreview", {"页列表", "頁列表", "Page list", "ページリスト", "페이지 목록"},
     {"分页后的每一页，点选在右侧画布预览，双击放大查看。",
      "分頁後的每一頁，點選在右側畫布預覽，雙擊放大查看。",
      "Every paginated page; click to preview on the canvas, double-click to zoom.",
      "分割後の各ページ。クリックで右キャンバスに表示、ダブルクリックで拡大。",
      "나눈 각 페이지. 클릭하면 오른쪽 캔버스 미리보기, 더블클릭하면 확대."}},
    {"prevPage", {"上一页", "上一頁", "Previous page", "前のページ", "이전 페이지"},
     {"预览切到上一页。", "預覽切到上一頁。", "Preview the previous page.",
      "前のページを表示。", "이전 페이지를 미리 봅니다."}},
    {"nextPage", {"下一页", "下一頁", "Next page", "次のページ", "다음 페이지"},
     {"预览切到下一页。", "預覽切到下一頁。", "Preview the next page.",
      "次のページを表示。", "다음 페이지를 미리 봅니다."}},
    {"previewZoomBtn", {"放大查看", "放大查看", "Zoom view", "拡大表示", "확대 보기"},
     {"弹窗放大查看当前页，核对拼音/译文/装饰细节。",
      "彈窗放大查看目前頁，核對拼音/譯文/裝飾細節。",
      "Open a zoomed view of the current page to check pinyin/translation/decoration details.",
      "現在のページを拡大表示し、ピンイン/訳文/装飾の細部を確認。",
      "현재 페이지를 확대해 병음/번역/장식 세부 사항을 확인."}},
    {"previewZoom", {"预览缩放", "預覽縮放", "Preview zoom", "プレビュー拡大率", "미리보기 확대"},
     {"调整预览画布显示比例，只影响查看、不影响导出尺寸。",
      "調整預覽畫布顯示比例，只影響查看、不影響匯出尺寸。",
      "Preview display scale only; export size is unaffected.",
      "プレビュー表示倍率のみ。書き出しサイズに影響なし。",
      "미리보기 표시 배율만 조정, 내보내기 크기에는 영향 없습니다."}},
    {"previewBgBtn", {"预览背景图", "預覽背景圖", "Preview background image", "プレビュー背景画像", "미리보기 배경 이미지"},
     {"选一张图作预览背景，检查文字在真实背景上是否看得清；只影响预览。",
      "選一張圖作預覽背景，檢查文字在真實背景上是否看得清；只影響預覽。",
      "Pick a background image to check legibility; preview only.",
      "背景画像を選んで文字の見やすさ確認。プレビューのみ。",
      "배경 이미지를 골라 글자 가독성을 확인. 미리보기에만 적용."}},
    {"previewBgClearBtn", {"清除背景", "清除背景", "Clear background", "背景を消去", "배경 지우기"},
     {"去掉预览背景图，回到主题背景。",
      "去掉預覽背景圖，回到主題背景。",
      "Remove the preview background image, back to the theme background.",
      "プレビュー背景画像を外しテーマ背景へ。",
      "미리보기 배경 이미지를 제거하고 테마 배경으로."}},
    {"canvasSettingsBtn", {"画布屏幕设置", "畫布螢幕設定", "Canvas screen settings", "キャンバス画面設定", "캔버스 화면 설정"},
     {"选输出屏幕规格（720p/1080p/4K/自定义等）。画布跟输出屏幕走，字号按高度比例，改后预览与导出按新画布重算。",
      "選輸出螢幕規格（720p/1080p/4K/自訂等）。畫布跟輸出螢幕走，字號按高度比例，改後預覽與匯出按新畫布重算。",
      "Choose the output screen (720p/1080p/4K/custom). Canvas follows the screen; size scales by height; preview/export recompute.",
      "出力画面（720p/1080p/4K/カスタム）を選択。キャンバスは画面に追随しサイズは高さ比例、プレビュー/書き出し再計算。",
      "출력 화면(720p/1080p/4K/사용자 지정) 선택. 캔버스는 화면을 따르고 크기는 높이 비례, 미리보기/내보내기 재계산."}},
    // ---- 歌库页 ----
    {"librarySearch", {"歌库搜索", "歌庫搜尋", "Library search", "ライブラリ検索", "라이브러리 검색"},
     {"按歌名与歌词内容搜索（含简繁变体），输入即过滤。",
      "按歌名與歌詞內容搜尋（含簡繁變體），輸入即過濾。",
      "Search by title and lyric content (Simplified/Traditional variants included); filters as you type.",
      "曲名と歌詞内容で検索（簡繁バリアント含む）。入力しながら絞り込み。",
      "제목과 가사 내용으로 검색(간체/번체 변형 포함), 입력 즉시 필터."}},
    {"libraryCatFilter", {"分类过滤", "分類過濾", "Category filter", "カテゴリ絞り込み", "분류 필터"},
     {"只显示所选分类下的歌；选「全部」看所有歌。",
      "只顯示所選分類下的歌；選「全部」看所有歌。",
      "Show only songs in the chosen category; All shows everything.",
      "選択カテゴリの曲のみ表示。「すべて」で全曲。",
      "선택한 분류의 곡만 표시. 전체를 고르면 모든 곡."}},
    {"categoryTree", {"分类树", "分類樹", "Category tree", "カテゴリツリー", "분류 트리"},
     {"多级分类树。选中分类后可新增子分类、改名、删除，或把歌归类到该分类。",
      "多級分類樹。選中分類後可新增子分類、改名、刪除，或把歌歸類到該分類。",
      "Multi-level categories. Select one to add subcategories, rename, delete, or file songs under it.",
      "多階層カテゴリ。選択して子カテゴリ追加・名前変更・削除・曲の分類。",
      "다단계 분류 트리. 선택 후 하위 분류 추가·이름 변경·삭제·곡 분류."}},
    {"libraryList", {"歌曲列表", "歌曲列表", "Song list", "曲リスト", "곡 목록"},
     {"歌库中的歌。选中后可载入编辑、删除或归类。",
      "歌庫中的歌。選中後可載入編輯、刪除或歸類。",
      "Songs in the library; select to load, delete or categorize.",
      "ライブラリの曲。選択して読み込み・削除・分類。",
      "라이브러리 곡 목록. 선택해 불러오기·삭제·분류."}},
    {"categoryNameEdit", {"分类名", "分類名", "Category name", "カテゴリ名", "분류 이름"},
     {"填分类名，配合「新增分类」或「分类改名」使用。",
      "填分類名，配合「新增分類」或「分類改名」使用。",
      "Category name used with Add category or Rename category.",
      "カテゴリ名。「カテゴリ追加」「名前を変更」と併用。",
      "분류 이름. 분류 추가/이름 변경과 함께 사용."}},
    {"saveToLibrary", {"保存当前歌到歌库", "儲存目前歌到歌庫", "Save current song to library", "現在の曲をライブラリに保存", "현재 곡을 라이브러리에 저장"},
     {"把当前歌名/歌手/歌词与逐页主题等存进歌库。歌名不能为空。",
      "把目前歌名/歌手/歌詞與逐頁主題等存進歌庫。歌名不能為空。",
      "Save title/artist/lyrics and per-page themes to the library. Title must not be empty.",
      "曲名/歌手/歌詞とページ別テーマをライブラリへ。曲名必須。",
      "제목/가수/가사와 페이지별 테마를 라이브러리에 저장. 제목 필수."}},
    {"loadLibrarySong", {"载入所选歌", "載入所選歌", "Load selected song", "選択した曲を読み込む", "선택한 곡 불러오기"},
     {"把歌库选中的歌载入编辑区（覆盖当前输入），之后可清理分页与导出。",
      "把歌庫選中的歌載入編輯區（覆蓋目前輸入），之後可清理分頁與匯出。",
      "Load the selected library song into the editor (replaces current input).",
      "選択した曲を編集欄へ読み込み（現在の入力を置換）。",
      "선택한 곡을 편집 영역에 불러옵니다(현재 입력 교체)."}},
    {"deleteLibrarySong", {"删除所选歌", "刪除所選歌", "Delete selected song", "選択した曲を削除", "선택한 곡 삭제"},
     {"从歌库删除选中的歌。已导出的文件不受影响。",
      "從歌庫刪除選中的歌。已匯出的檔案不受影響。",
      "Delete the selected song from the library; exported files unaffected.",
      "選択した曲をライブラリから削除。書き出し済みファイルに影響なし。",
      "선택한 곡을 라이브러리에서 삭제. 내보낸 파일은 영향 없습니다."}},
    {"addCategory", {"新增分类", "新增分類", "Add category", "カテゴリを追加", "분류 추가"},
     {"按上方分类名新增分类；选中了父分类则建在其下。",
      "按上方分類名新增分類；選中了父分類則建在其下。",
      "Add a category with the name above, under the selected parent if any.",
      "上の名前でカテゴリ追加。親を選択していればその下に作成。",
      "위 이름으로 분류 추가. 부모를 선택했으면 그 아래에 생성."}},
    {"renameCategory", {"分类改名", "分類改名", "Rename category", "カテゴリ名を変更", "분류 이름 변경"},
     {"把选中的分类改成上方输入框里的名字。",
      "把選中的分類改成上方輸入框裡的名字。",
      "Rename the selected category to the name above.",
      "選択カテゴリを上の名前に変更。",
      "선택한 분류 이름을 위 이름으로 변경."}},
    {"deleteCategory", {"删除分类", "刪除分類", "Delete category", "カテゴリを削除", "분류 삭제"},
     {"删除选中的分类。分类下的歌请先归类到别处确认。",
      "刪除選中的分類。分類下的歌請先歸類到別處確認。",
      "Delete the selected category; check songs under it first.",
      "選択カテゴリを削除。配下の曲を先に確認。",
      "선택한 분류 삭제. 아래 곡을 먼저 확인하세요."}},
    {"exportLibrary", {"导出歌库 .json", "匯出歌庫 .json", "Export library .json", "ライブラリ .json を書き出し", "라이브러리 .json 내보내기"},
     {"把整个歌库导出为 .json 备份文件，可在另一台电脑导入。",
      "把整個歌庫匯出為 .json 備份檔案，可在另一台電腦匯入。",
      "Export the whole library as a .json backup to import on another computer.",
      "ライブラリ全体を .json バックアップとして書き出し、別PCで読み込み可能。",
      "라이브러리 전체를 .json 백업으로 내보내 다른 컴퓨터에서 가져올 수 있습니다."}},
    {"importLibrary", {"导入歌库 .json", "匯入歌庫 .json", "Import library .json", "ライブラリ .json を読み込み", "라이브러리 .json 가져오기"},
     {"从 .json 文件导入歌库，与现有歌库合并去重。",
      "從 .json 檔案匯入歌庫，與現有歌庫合併去重。",
      "Import a library .json and merge with de-duplication.",
      ".json からライブラリを読み込み、重複を除いて統合。",
      ".json에서 라이브러리를 가져와 중복 제거 후 병합."}},
    {"libraryFolderFormat", {"文件夹导出格式", "資料夾匯出格式", "Folder export format", "フォルダ書き出し形式", "폴더 내보내기 형식"},
     {"选「导出到文件夹」时每首歌导出的格式：.txt/.pro/.pptx。",
      "選「匯出到資料夾」時每首歌匯出的格式：.txt/.pro/.pptx。",
      "Per-song format for folder export: .txt/.pro/.pptx.",
      "フォルダ書き出し時の曲ごとの形式：.txt/.pro/.pptx。",
      "폴더 내보내기 시 곡별 형식: .txt/.pro/.pptx."}},
    {"exportLibraryFolder", {"导出到文件夹", "匯出到資料夾", "Export to folder", "フォルダへ書き出し", "폴더로 내보내기"},
     {"按分类层级把歌库导出到文件夹，每首歌一个文件（格式看左侧选择）。",
      "按分類層級把歌庫匯出到資料夾，每首歌一個檔案（格式看左側選擇）。",
      "Export the library by category hierarchy, one file per song in the chosen format.",
      "カテゴリ階層でライブラリをフォルダへ、曲ごとに1ファイル（形式は左で選択）。",
      "분류 계층대로 라이브러리를 폴더로 내보내기, 곡당 파일 1개(형식은 왼쪽 선택)."}},
    {"categorizeSong", {"归类到所选分类", "歸類到所選分類", "File under selected category", "選択カテゴリに分類", "선택한 분류로 분류"},
     {"把歌曲列表选中的歌归到分类树选中的分类下（一首歌可属多分类）。",
      "把歌曲列表選中的歌歸到分類樹選中的分類下（一首歌可屬多分類）。",
      "File the selected song under the selected category (a song may belong to several).",
      "選択した曲を選択カテゴリへ分類（複数カテゴリ可）。",
      "선택한 곡을 선택한 분류에 넣습니다(여러 분류 가능)."}},
    {"githubSyncBtn", {"GitHub 同步", "GitHub 同步", "GitHub sync", "GitHub 同期", "GitHub 동기화"},
     {"手动同步歌库到你自己的 GitHub 仓库：填用户名/仓库/令牌后推送或拉取，冲突保留双方、删除不同步。",
      "手動同步歌庫到你自己的 GitHub 倉庫：填使用者名稱/倉庫/令牌後推送或拉取，衝突保留雙方、刪除不同步。",
      "Manually sync the library with your own GitHub repo: owner/repo/token, then push or pull. Conflicts keep both sides; deletions do not sync.",
      "自分のGitHubリポジトリへ手動同期：ユーザー/リポジトリ/トークンを入れて push/pull。競合は両方保持、削除は同期しません。",
      "내 GitHub 저장소와 수동 동기화: 사용자/저장소/토큰 입력 후 push/pull. 충돌 시 양쪽 유지, 삭제는 동기화 안 함."}},
    {"centralLibraryBtn", {"中央共享歌库", "中央共享歌庫", "Central shared library", "中央共有ライブラリ", "중앙 공유 라이브러리"},
     {"搜索中央共享歌库并把歌拉到本地歌库；端点可在设置里改。",
      "搜尋中央共享歌庫並把歌拉到本地歌庫；端點可在設定裡改。",
      "Search the central shared library and pull songs into your local library; endpoint is configurable.",
      "中央共有ライブラリを検索して曲をローカルへ。エンドポイントは設定で変更可。",
      "중앙 공유 라이브러리를 검색해 곡을 로컬로 가져옵니다. 엔드포인트는 설정에서 변경 가능."}},
    // ---- 对话框 / 设置（全局监听自动接入）----
    {"ocrEngineCombo", {"识别引擎", "識別引擎", "OCR engine", "OCRエンジン", "OCR 엔진"},
     {"默认快速识别（tesseract 本地）；增强识别（PaddleOCR 本地）；云端识别只在手动选时上传图片。所选引擎不可用时自动改用快速识别并提示。",
      "預設快速識別（tesseract 本地）；增強識別（PaddleOCR 本地）；雲端識別只在手動選時上傳圖片。所選引擎不可用時自動改用快速識別並提示。",
      "Default fast local OCR (tesseract); enhanced local PaddleOCR; cloud only uploads when you select it. Unavailable choices fall back to fast OCR with a notice.",
      "既定は高速ローカル（tesseract）、拡張はPaddleOCR（ローカル）、クラウドは手動選択時のみ画像送信。使えない場合は高速へ自動切替し通知。",
      "기본 빠른 로컬(tesseract), 향상된 로컬 PaddleOCR, 클라우드는 직접 선택할 때만 이미지 업로드. 사용 불가 시 빠른 OCR로 자동 전환하고 알립니다."}},
    {"ocrLanguagesEdit", {"识别语言", "識別語言", "OCR languages", "OCR言語", "OCR 언어"},
     {"如 chi_sim+eng（简体中文+英文）。其它语言先在「OCR 语言包」下载再填代码，多个用 + 连接。",
      "如 chi_sim+eng（簡體中文+英文）。其它語言先在「OCR 語言包」下載再填代碼，多個用 + 連接。",
      "E.g. chi_sim+eng. Download other language packs first, then join codes with +.",
      "例 chi_sim+eng。他言語は先に言語パックをダウンロードし、コードを + で連結。",
      "예 chi_sim+eng. 다른 언어는 언어 팩을 먼저 다운로드한 뒤 코드를 +로 연결."}},
    {"ocrPaddleExeEdit", {"Paddle 程序", "Paddle 程式", "Paddle program", "Paddleプログラム", "Paddle 프로그램"},
     {"留空用随包 ocr/paddle 或系统 PATH 的 paddle_ocr；自备程序时填它的完整路径。",
      "留空用隨包 ocr/paddle 或系統 PATH 的 paddle_ocr；自備程式時填它的完整路徑。",
      "Empty = bundled ocr/paddle or paddle_ocr on PATH; otherwise the full path to your program.",
      "空欄は同梱 ocr/paddle またはPATHの paddle_ocr。自前ならフルパスを入力。",
      "비우면 번들 ocr/paddle 또는 PATH의 paddle_ocr, 직접 준비했으면 전체 경로 입력."}},
    {"ocrPaddleModelEdit", {"Paddle 模型目录", "Paddle 模型目錄", "Paddle model folder", "Paddleモデルフォルダ", "Paddle 모델 폴더"},
     {"留空用随包 ocr/paddle/models；自备模型时填含检测/识别模型与字典的目录。",
      "留空用隨包 ocr/paddle/models；自備模型時填含檢測/識別模型與字典的目錄。",
      "Empty = bundled ocr/paddle/models; otherwise the folder with detection/recognition models and dictionary.",
      "空欄は同梱 ocr/paddle/models。自前モデルなら検出/認識モデルと辞書のあるフォルダ。",
      "비우면 번들 ocr/paddle/models, 직접 준비한 모델이면 검출/인식 모델과 사전이 있는 폴더."}},
    {"ocrCloudProviderCombo", {"云端提供方", "雲端提供方", "Cloud provider", "クラウドプロバイダー", "클라우드 제공자"},
     {"选你自己的云端 OCR 服务：预设会自动填端点与模型，你只需填自己的 API 密钥；也可改端点/模型。密钥按提供方分开保存、不明文落盘。",
      "選你自己的雲端 OCR 服務：預設會自動填端點與模型，你只需填自己的 API 金鑰；也可改端點/模型。金鑰按提供方分開儲存、不明文落盤。",
      "Pick your own cloud OCR service: presets fill endpoint/model, you add your API key (endpoint/model editable). Keys are stored per provider, never as plaintext on disk.",
      "自分のクラウドOCRを選択：プリセットがエンドポイント/モデルを入力、APIキーを入れるだけ。キーはプロバイダー別保存、平文で保存しません。",
      "내 클라우드 OCR 서비스를 선택하세요. 프리셋이 엔드포인트/모델을 채우고 API 키만 넣으면 됩니다. 키는 제공자별 저장, 평문으로 저장하지 않습니다."}},
    {"ocrCloudEndpointEdit", {"云端端点", "雲端端點", "Cloud endpoint", "クラウドエンドポイント", "클라우드 엔드포인트"},
     {"云端识别接口地址（https）。选提供方会自动填默认端点，可改成你的网关/代理地址。",
      "雲端識別介面位址（https）。選提供方會自動填預設端點，可改成你的閘道/代理位址。",
      "Cloud OCR API URL (https). Provider presets fill the default; replace with your gateway if needed.",
      "クラウドOCRのAPIアドレス（https）。プリセットで既定が入り、自分のゲートウェイに変更可。",
      "클라우드 OCR API 주소(https). 프리셋이 기본값을 채우며 내 게이트웨이로 바꿀 수 있습니다."}},
    {"ocrCloudModelEdit", {"云端模型", "雲端模型", "Cloud model", "クラウドモデル", "클라우드 모델"},
     {"云端视觉/OCR 模型名。选提供方会自动填常用模型，可改成你账号开通的模型。",
      "雲端視覺/OCR 模型名。選提供方會自動填常用模型，可改成你帳號開通的模型。",
      "Cloud vision/OCR model name. Presets fill a common model; change to one enabled on your account.",
      "クラウド視覚/OCRモデル名。プリセットで一般的なモデルが入り、アカウントで有効なものに変更可。",
      "클라우드 비전/OCR 모델 이름. 프리셋이 흔한 모델을 채우며 내 계정에서 활성화된 모델로 바꿀 수 있습니다."}},
    {"ocrCloudKeyEdit", {"云端密钥", "雲端金鑰", "Cloud API key", "クラウドAPIキー", "클라우드 API 키"},
     {"填你自己的 API 密钥：只存本机、加密保存、不回显、不进日志。已保存时留空表示不改；测试连接可用未保存的输入先测。",
      "填你自己的 API 金鑰：只存本機、加密儲存、不回顯、不進日誌。已儲存時留空表示不改；測試連接可用未儲存的輸入先測。",
      "Your own API key: stored locally encrypted, never shown back or logged. Leave empty to keep the saved key; test before saving if you like.",
      "自分のAPIキー：ローカルに暗号化保存、再表示・ログなし。保存済みなら空欄で不変。保存前に接続テスト可。",
      "내 API 키: 로컬에 암호화 저장, 다시 표시하거나 로그에 남기지 않습니다. 저장된 키가 있으면 비우면 유지, 저장 전 연결 테스트 가능."}},
    {"ocrCloudTestBtn", {"测试连接", "測試連接", "Test connection", "接続テスト", "연결 테스트"},
     {"用当前填写的端点/模型/密钥发一张极小测试图做真实请求，显示成功/失败原因、耗时与服务端返回的额度信息。会消耗极少量额度。",
      "用目前填寫的端點/模型/金鑰發一張極小測試圖做真實請求，顯示成功/失敗原因、耗時與服務端回傳的額度資訊。會消耗極少量額度。",
      "Sends a tiny test image with the current endpoint/model/key and shows success/failure reason, latency and any quota info returned. Uses a tiny amount of quota.",
      "現在のエンドポイント/モデル/キーで極小テスト画像を実送信し、成否・理由・時間・返却されたクォータ情報を表示。ごく少量消費します。",
      "현재 엔드포인트/모델/키로 아주 작은 테스트 이미지를 실제 전송해 성공/실패 사유·시간·반환된 할당량 정보를 표시합니다. 극소량 소모됩니다."}},
    {"ocrEngineSaveBtn", {"保存 OCR 设置", "儲存 OCR 設定", "Save OCR settings", "OCR設定を保存", "OCR 설정 저장"},
     {"保存引擎/语言/Paddle 路径与云端提供方、端点、模型；密钥填了才更新，留空不改已保存密钥。",
      "儲存引擎/語言/Paddle 路徑與雲端提供方、端點、模型；金鑰填了才更新，留空不改已儲存金鑰。",
      "Save engine/languages/Paddle paths and cloud provider/endpoint/model. The key updates only when entered.",
      "エンジン/言語/Paddleパスとクラウドのプロバイダー/エンドポイント/モデルを保存。キーは入力時のみ更新。",
      "엔진/언어/Paddle 경로와 클라우드 제공자/엔드포인트/모델 저장. 키는 입력했을 때만 갱신."}},
    {"ocrCloudClearKeyBtn", {"清除云端密钥", "清除雲端金鑰", "Clear cloud key", "クラウドキーを消去", "클라우드 키 지우기"},
     {"删除当前提供方已保存的云端密钥。云端识别之后需重新填密钥，或改用本地识别。",
      "刪除目前提供方已儲存的雲端金鑰。雲端識別之後需重新填金鑰，或改用本地識別。",
      "Delete the saved key for the current provider. Cloud OCR then needs a new key or local OCR.",
      "現在のプロバイダーの保存キーを削除。以後クラウドOCRはキー再入力かローカルOCR。",
      "현재 제공자의 저장된 키 삭제. 이후 클라우드 OCR은 키 재입력 또는 로컬 OCR 필요."}},
    {"ocrPackList", {"OCR 语言包列表", "OCR 語言包列表", "OCR language packs", "OCR言語パック", "OCR 언어 팩"},
     {"随包简体中文+英文，其余为可选下载包。选中未安装的包点下载，装好后在引擎设置里填语言代码。",
      "隨包簡體中文+英文，其餘為可選下載包。選中未安裝的包點下載，裝好後在引擎設定裡填語言代碼。",
      "Simplified Chinese+English are bundled; others are optional downloads. Install, then enter the code in engine settings.",
      "簡体中国語+英語は同梱、他は任意ダウンロード。入れたらエンジン設定にコードを入力。",
      "간체 중국어+영어는 번들, 나머지는 선택 다운로드. 설치 후 엔진 설정에 코드를 입력."}},
    {"ocrPackDownloadBtn", {"下载所选语言包", "下載所選語言包", "Download selected pack", "選択パックをダウンロード", "선택한 팩 다운로드"},
     {"下载列表中选中的 OCR 语言包到本机，下载后自动可用。",
      "下載清單中選中的 OCR 語言包到本機，下載後自動可用。",
      "Download the selected OCR language pack; usable immediately afterwards.",
      "選択したOCR言語パックをダウンロード、直後から使用可。",
      "선택한 OCR 언어 팩을 다운로드하면 바로 사용할 수 있습니다."}},
    {"canvasOk", {"确定画布", "確定畫布", "Confirm canvas", "キャンバスを確定", "캔버스 확인"},
     {"按所选屏幕规格应用画布，预览与导出随即按新画布重算。",
      "按所選螢幕規格套用畫布，預覽與匯出隨即按新畫布重算。",
      "Apply the chosen screen size; preview and export recompute for the new canvas.",
      "選択画面サイズでキャンバスを適用し、プレビュー/書き出しを再計算。",
      "선택한 화면 크기로 캔버스를 적용하고 미리보기/내보내기를 재계산."}},
    {"advOk", {"确定高级设置", "確定進階設定", "Confirm advanced settings", "詳細設定を確定", "고급 설정 확인"},
     {"应用描边/阴影/渐变/字距/段距/边距/转场等高级设置到预览与导出。",
      "套用描邊/陰影/漸變/字距/段距/邊距/轉場等進階設定到預覽與匯出。",
      "Apply stroke/shadow/gradient/spacing/margin/transition advanced settings to preview and export.",
      "縁取り/影/グラデーション/字間/段落間/余白/トランジション等の詳細設定を適用。",
      "윤곽선/그림자/그라데이션/자간/단락 간격/여백/전환 등 고급 설정을 적용."}},
    {"ghOwnerEdit", {"GitHub 用户名", "GitHub 使用者名稱", "GitHub owner", "GitHubユーザー名", "GitHub 사용자 이름"},
     {"你自己的 GitHub 用户名或组织名，歌库同步仓库在它名下。",
      "你自己的 GitHub 使用者名稱或組織名，歌庫同步倉庫在它名下。",
      "Your GitHub user or organization that owns the sync repo.",
      "同期リポジトリ所有者のGitHubユーザー/組織名。",
      "동기화 저장소 소유자의 GitHub 사용자/조직 이름."}},
    {"ghRepoEdit", {"GitHub 仓库名", "GitHub 倉庫名", "GitHub repo", "GitHubリポジトリ名", "GitHub 저장소 이름"},
     {"歌库同步用的仓库名，可用「建仓」新建。",
      "歌庫同步用的倉庫名，可用「建倉」新建。",
      "Repo name for library sync; create it with Create repo if needed.",
      "ライブラリ同期用リポジトリ名。必要なら「リポジトリ作成」。",
      "라이브러리 동기화용 저장소 이름. 필요하면 저장소 만들기로 생성."}},
    {"ghPatEdit", {"GitHub 令牌", "GitHub 令牌", "GitHub token", "GitHubトークン", "GitHub 토큰"},
     {"GitHub 个人访问令牌，只存本机、不回显。建议只给该仓库的内容读写权限。",
      "GitHub 個人存取令牌，只存本機、不回顯。建議只給該倉庫的內容讀寫權限。",
      "GitHub personal access token, stored locally only. Scope it to this repo contents read/write.",
      "GitHub個人アクセストークン。ローカルのみ保存。そのリポジトリの内容読み書きだけに限定推奨。",
      "GitHub 개인 액세스 토큰, 로컬에만 저장. 해당 저장소 콘텐츠 읽기/쓰기로 제한 권장."}},
    {"ghCreateRepoBtn", {"建仓", "建倉", "Create repo", "リポジトリ作成", "저장소 만들기"},
     {"在你的 GitHub 账号下新建歌库同步仓库。",
      "在你的 GitHub 帳號下新建歌庫同步倉庫。",
      "Create the library sync repo under your GitHub account.",
      "あなたのGitHubアカウントに同期リポジトリを作成。",
      "내 GitHub 계정에 동기화 저장소를 만듭니다."}},
    {"ghPushBtn", {"推送歌库", "推送歌庫", "Push library", "ライブラリをpush", "라이브러리 push"},
     {"把本地歌库推送到 GitHub 仓库。冲突时保留双方版本。",
      "把本地歌庫推送到 GitHub 倉庫。衝突時保留雙方版本。",
      "Push the local library to GitHub; conflicts keep both versions.",
      "ローカルライブラリをGitHubへpush。競合時は両方保持。",
      "로컬 라이브러리를 GitHub로 push. 충돌 시 양쪽 버전 유지."}},
    {"ghPullBtn", {"拉取歌库", "拉取歌庫", "Pull library", "ライブラリをpull", "라이브러리 pull"},
     {"从 GitHub 仓库拉取歌库并合并到本地，删除不同步。",
      "從 GitHub 倉庫拉取歌庫並合併到本地，刪除不同步。",
      "Pull the library from GitHub and merge locally; deletions do not sync.",
      "GitHubからライブラリをpullして統合。削除は同期しません。",
      "GitHub에서 라이브러리를 pull해 병합. 삭제는 동기화되지 않습니다."}},
    {"centralSearchBtn", {"搜索中央歌库", "搜尋中央歌庫", "Search central library", "中央ライブラリを検索", "중앙 라이브러리 검색"},
     {"按歌名/歌手在中央共享歌库搜索，结果可拉到本地歌库。",
      "按歌名/歌手在中央共享歌庫搜尋，結果可拉到本地歌庫。",
      "Search the central shared library by title/artist and pull results locally.",
      "曲名/歌手名で中央共有ライブラリを検索し、結果をローカルへ。",
      "제목/가수로 중앙 공유 라이브러리를 검색해 결과를 로컬로 가져옵니다."}},
    {"feedbackOpenBtn", {"提交反馈", "提交回饋", "Submit feedback", "フィードバックを送信", "의견 제출"},
     {"提交意见反馈；提交后可在「我的反馈/回执」看处理状态。",
      "提交意見回饋；提交後可在「我的回饋/回執」看處理狀態。",
      "Submit feedback; track its status under My feedback / receipts.",
      "フィードバックを送信。状態は「マイフィードバック/受付」で確認。",
      "의견을 제출합니다. 상태는 내 의견/접수에서 확인."}},
};
// clang-format on

int langIndex(const QString& code) {
  if (code == QStringLiteral("zh-TW")) return 1;
  if (code == QStringLiteral("en")) return 2;
  if (code == QStringLiteral("ja")) return 3;
  if (code == QStringLiteral("ko")) return 4;
  return 0;  // zh-CN 及未知代码
}

const Entry* findEntry(const QString& key) {
  for (const Entry& e : kEntries)
    if (key == QLatin1String(e.key)) return &e;
  return nullptr;
}

// ---- 悬浮说明窗（单例）：钉住/悬浮/自动收起三态 ----
class HelpPopup : public QFrame {
 public:
  static HelpPopup* instance() {
    static QPointer<HelpPopup> inst;
    if (!inst) inst = new HelpPopup();
    return inst;
  }

  // anchor=❓ 或功能按钮；pinned=点击钉住；autoHideMs>0 时到时收起。
  void showFor(QWidget* anchor, const QString& key, const LangGetter& lang,
               bool pinned, int autoHideMs) {
    if (!anchor || !anchor->isVisible()) return;
    // 点击打开模态对话框时不叠加（锚点不在该模态框内则跳过）。
    if (QWidget* modal = QApplication::activeModalWidget())
      if (modal != anchor->window()) return;
    anchor_ = anchor;
    key_ = key;
    lang_ = lang;
    pinned_ = pinned;
    refreshText();
    adjustSize();
    const QPoint below = anchor->mapToGlobal(QPoint(0, anchor->height() + 4));
    const QRect screen = anchor->screen()
                             ? anchor->screen()->availableGeometry()
                             : QGuiApplication::primaryScreen()
                                   ->availableGeometry();
    QPoint pos = below;
    if (pos.x() + width() > screen.right())
      pos.setX(qMax(screen.left(), screen.right() - width()));
    if (pos.y() + height() > screen.bottom())
      pos.setY(anchor->mapToGlobal(QPoint(0, -height() - 4)).y());
    move(pos);
    show();
    raise();
    if (autoHideMs > 0)
      hideTimer_->start(autoHideMs);
    else
      hideTimer_->stop();
  }

  void hidePopup() {
    pinned_ = false;
    hideTimer_->stop();
    hide();
  }
  bool isPinnedFor(const QString& key) const {
    return isVisible() && pinned_ && key_ == key;
  }
  // 鼠标离开锚点/说明窗：未钉住时延迟收起（给鼠标移到说明窗的时间）。
  void scheduleHideIfUnpinned() {
    if (!pinned_ && isVisible()) hideTimer_->start(300);
  }
  void cancelScheduledHide() {
    if (!pinned_) hideTimer_->stop();
  }

 protected:
  void enterEvent(QEnterEvent*) override { cancelScheduledHide(); }
  void leaveEvent(QEvent*) override { scheduleHideIfUnpinned(); }

 private:
  HelpPopup() : QFrame(nullptr, Qt::ToolTip | Qt::FramelessWindowHint) {
    setObjectName(QStringLiteral("helpTipPopup"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFrameShape(QFrame::StyledPanel);
    setStyleSheet(QStringLiteral(
        "QFrame#helpTipPopup{background:#2b2f36;color:#f2f4f8;"
        "border:1px solid #565d68;border-radius:10px;}"
        "QLabel{color:#f2f4f8;background:transparent;}"
        "QToolButton{color:#f2f4f8;background:transparent;border:none;"
        "font-size:14px;}"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 8, 10);
    layout->setSpacing(4);
    auto* top = new QHBoxLayout();
    title_ = new QLabel(this);
    title_->setObjectName(QStringLiteral("helpTipTitle"));
    QFont f = title_->font();
    f.setBold(true);
    f.setPointSize(f.pointSize() + 1);
    title_->setFont(f);
    closeBtn_ = new QToolButton(this);
    closeBtn_->setObjectName(QStringLiteral("helpTipClose"));
    closeBtn_->setText(QStringLiteral("✕"));
    closeBtn_->setCursor(Qt::PointingHandCursor);
    connect(closeBtn_, &QToolButton::clicked, this,
            [this] { hidePopup(); });
    top->addWidget(title_, 1);
    top->addWidget(closeBtn_);
    body_ = new QLabel(this);
    body_->setObjectName(QStringLiteral("helpTipBody"));
    body_->setWordWrap(true);
    body_->setMaximumWidth(340);
    body_->setMinimumWidth(220);
    layout->addLayout(top);
    layout->addWidget(body_);
    hideTimer_ = new QTimer(this);
    hideTimer_->setSingleShot(true);
    connect(hideTimer_, &QTimer::timeout, this, [this] {
      if (!pinned_) hidePopup();
    });
  }

  void refreshText() {
    const QString code = lang_ ? lang_() : QStringLiteral("zh-CN");
    title_->setText(titleFor(key_, code));
    body_->setText(bodyFor(key_, code));
    closeBtn_->setToolTip(closeText(code));
    closeBtn_->setAccessibleName(closeText(code));
  }

  QLabel* title_ = nullptr;
  QLabel* body_ = nullptr;
  QToolButton* closeBtn_ = nullptr;
  QTimer* hideTimer_ = nullptr;
  QPointer<QWidget> anchor_;
  QString key_;
  LangGetter lang_;
  bool pinned_ = false;
};

// ❓ 按钮：悬浮显示、离开收起、点击钉住/再点收起。
class HelpButton : public QToolButton {
 public:
  HelpButton(const QString& key, LangGetter lang, QWidget* parent)
      : QToolButton(parent), key_(key), lang_(std::move(lang)) {
    setObjectName(QStringLiteral("helpTip_") + key);
    setText(QStringLiteral("❓"));
    // 无 emoji 字体的环境 ❓ 会退化为普通 ?，加粗+强调色保证可辨认。
    setStyleSheet(QStringLiteral(
        "QToolButton{font-size:11px;font-weight:bold;color:#c2255c;"
        "background:transparent;border:none;}"));
    setAutoRaise(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setFixedSize(16, 24);
    const QString code = lang_ ? lang_() : QStringLiteral("zh-CN");
    setAccessibleName(titleFor(key_, code));
    setAccessibleDescription(bodyFor(key_, code));
    connect(this, &QToolButton::clicked, this, [this] {
      auto* popup = HelpPopup::instance();
      if (popup->isPinnedFor(key_))
        popup->hidePopup();
      else
        popup->showFor(this, key_, lang_, /*pinned=*/true, 0);
    });
  }

 protected:
  void enterEvent(QEnterEvent* e) override {
    QToolButton::enterEvent(e);
    auto* popup = HelpPopup::instance();
    if (!popup->isPinnedFor(key_))
      popup->showFor(this, key_, lang_, /*pinned=*/false, 0);
    else
      popup->cancelScheduledHide();
  }
  void leaveEvent(QEvent* e) override {
    QToolButton::leaveEvent(e);
    HelpPopup::instance()->scheduleHideIfUnpinned();
  }

 private:
  QString key_;
  LangGetter lang_;
};

// 给目标控件接「点击后悬浮提示」（仅按钮类控件）。
void attachClickTip(QWidget* target, const QString& key,
                    const LangGetter& lang) {
  auto* btn = qobject_cast<QAbstractButton*>(target);
  if (!btn || btn->property("helpTipClickAttached").toBool()) return;
  btn->setProperty("helpTipClickAttached", true);
  QObject::connect(btn, &QAbstractButton::clicked, btn,
                   [btn, key, lang] {
                     // 等点击处理完（含可能打开的模态框判定）再显示。
                     QTimer::singleShot(350, btn, [btn, key, lang] {
                       HelpPopup::instance()->showFor(
                           btn, key, lang, /*pinned=*/false, 4500);
                     });
                   });
}

QWidget* wrapWithHelp(QWidget* target, const QString& key,
                      const LangGetter& lang) {
  auto* wrapper = new QWidget(target->parentWidget());
  wrapper->setObjectName(QStringLiteral("helpTipWrap_") + key);
  auto* row = new QHBoxLayout(wrapper);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(2);
  // 目标控件保持原有伸展策略；❓ 固定小尺寸、顶部对齐（大控件如列表）。
  row->addWidget(target, 1);
  row->addWidget(new HelpButton(key, lang, wrapper), 0, Qt::AlignVCenter);
  target->setProperty("helpTipInstalled", true);
  attachClickTip(target, key, lang);
  return wrapper;
}

// 全局对话框监听：QDialog 显示时自动接入（幂等）。
class GlobalWatcher : public QObject {
 public:
  LangGetter lang;
 protected:
  bool eventFilter(QObject* obj, QEvent* event) override {
    if (event->type() == QEvent::Show) {
      if (auto* dialog = qobject_cast<QDialog*>(obj))
        installAll(dialog, lang);
    }
    return QObject::eventFilter(obj, event);
  }
};

}  // namespace

QStringList registeredKeys() {
  QStringList keys;
  for (const Entry& e : kEntries) keys << QLatin1String(e.key);
  return keys;
}

QString titleFor(const QString& key, const QString& langCode) {
  const Entry* e = findEntry(key);
  return e ? QString::fromUtf8(e->title[langIndex(langCode)]) : QString();
}

QString bodyFor(const QString& key, const QString& langCode) {
  const Entry* e = findEntry(key);
  return e ? QString::fromUtf8(e->body[langIndex(langCode)]) : QString();
}

QString closeText(const QString& langCode) {
  static const char* kClose[5] = {"关闭", "關閉", "Close", "閉じる", "닫기"};
  return QString::fromUtf8(kClose[langIndex(langCode)]);
}

int installAll(QWidget* root, LangGetter langCode) {
  if (!root) return 0;
  int installed = 0;
  // 先收集目标再逐个包装，避免边遍历边改父子关系。
  QList<QWidget*> targets;
  for (const QString& key : registeredKeys()) {
    if (auto* w = root->findChild<QWidget*>(key)) targets << w;
  }
  if (registeredKeys().contains(root->objectName())) targets << root;
  for (QWidget* target : targets) {
    if (!target || target->property("helpTipInstalled").toBool()) continue;
    QWidget* parent = target->parentWidget();
    QLayout* layout = parent ? parent->layout() : nullptr;
    if (!layout) continue;  // 无布局承载（如绝对定位）跳过，不强行改结构
    // 先建空包装并原位替换，成功后再把目标挂进包装：替换失败时
    // 目标控件原封不动，不会丢失或被改父级。
    const QString key = target->objectName();
    auto* wrapper = new QWidget(parent);
    wrapper->setObjectName(QStringLiteral("helpTipWrap_") + key);
    wrapper->setSizePolicy(target->sizePolicy());
    auto* box = qobject_cast<QBoxLayout*>(layout);
    const int stretch = box ? box->stretch(box->indexOf(target)) : 0;
    auto* row = new QHBoxLayout(wrapper);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    if (QLayoutItem* old = layout->replaceWidget(target, wrapper)) {
      delete old;
      if (box) box->setStretch(box->indexOf(wrapper), stretch);
      if (qobject_cast<QAbstractButton*>(target) &&
          !target->property("keepMinWidth").toBool()) {
        // 默认允许按钮收缩防撑宽窗口；keepMinWidth 的长文案控件
        // （如歌名页跟随规则）保留最小宽，防文字截断（1.1.1）。
        target->setMinimumWidth(0);
        auto pol = target->sizePolicy();
        if (!target->objectName().startsWith(QStringLiteral("nav")))
          pol.setHorizontalPolicy(QSizePolicy::Ignored);
        target->setSizePolicy(pol);
      }
      // 问号紧跟控件（1.1.1）：只有本就拉伸的控件占满行宽，
      // 其余按自身宽度、问号紧随其后，不再全挤到最右。
      const auto hpol = target->sizePolicy().horizontalPolicy();
      const bool expand = hpol == QSizePolicy::Expanding ||
                          hpol == QSizePolicy::MinimumExpanding;
      row->addWidget(target, expand ? 1 : 0);
      row->addWidget(new HelpButton(key, langCode, wrapper), 0, Qt::AlignVCenter);
      if (!expand) row->addStretch();
      target->setProperty("helpTipInstalled", true);
      attachClickTip(target, key, langCode);
      ++installed;
    } else {
      wrapper->deleteLater();
    }
  }
  return installed;
}

void installGlobal(LangGetter langCode) {
  static GlobalWatcher* watcher = nullptr;
  if (!watcher) {
    watcher = new GlobalWatcher();
    watcher->setParent(qApp);
    qApp->installEventFilter(watcher);
  }
  watcher->lang = std::move(langCode);
}

QWidget* withHelp(QWidget* widget, const QString& key, LangGetter langCode) {
  if (!widget || !findEntry(key)) return widget;
  if (widget->property("helpTipInstalled").toBool()) return widget;
  return wrapWithHelp(widget, key, langCode);
}

int installedCount(const QWidget* root) {
  if (!root) return 0;
  int n = 0;
  for (const QToolButton* b : root->findChildren<QToolButton*>())
    if (b->objectName().startsWith(QStringLiteral("helpTip_"))) ++n;
  return n;
}

}  // namespace helptip
