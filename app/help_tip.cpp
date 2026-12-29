// help_tip.cpp — ❓ 悬浮教程组件 + 五语文案表（1.1.0 子任务 C）。
// 文案口径：短句、说清「做什么 + 怎么用 + 注意什么」；中文用过审叫法
// （备用线路/网络工具）。key = 目标控件 objectName，注册表即覆盖清单。
#include "help_tip.hpp"
#include "ui_style.hpp"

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
#include <QWidget>
#include <QHash>
#include <algorithm>
#include <array>
#include <vector>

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
     {"从系统字体下拉里选（不可输入，用上方搜索框过滤）。每项以该字体本身显示并附「歌词赞美」样字看中文字形。优先用 Windows/WPS 自带字体，换电脑不易被替换；不在清单内会给出提示。",
      "從系統字體裡選（可輸入）。優先用 Windows/WPS 自帶字體，換電腦不易被替換；不在清單內會給出提示。",
      "Pick from the system-font dropdown (not editable; filter with the search box above). Each item renders in its own font with sample glyphs. Prefer Windows/WPS bundled fonts to avoid substitution on other PCs; a hint warns otherwise.",
      "システムフォントから選択（入力可）。Windows/WPS標準フォント推奨、他PCで代替されにくい。",
      "시스템 글꼴에서 선택(입력 가능). Windows/WPS 기본 글꼴을 권장하며 목록 밖이면 힌트가 뜹니다."}},
    {"zhSizeSpin", {"歌词字号", "歌詞字號", "Lyric size", "歌詞サイズ", "가사 크기"},
     {"以 720 高画布为基准的字号（默认 84，教会样件 720 高用 100），1080 高按比例放大（84→126）。原文调字号后框高随字号走、不裁字。",
      "以 720 高畫布為基準的字號（標準 100），1080 高自動放大到 150。原文調字號後框高隨字號走、不裁字。",
      "Size on a 720p canvas baseline (default 84; church samples use 100 at 720p), scaling proportionally at 1080p (84→126). Box height follows size, no clipped glyphs.",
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
     {"删除选中段落及其歌词行，删除前会确认；删后不能撤销（编辑菜单撤销救不回段落）。",
      "刪除選中段落及其歌詞行。刪錯可用編輯選單復原輸入框內容，但段落刪除請謹慎。",
      "Delete the selected section and its lines. Use with care.",
      "選択段落とその行を削除。慎重に。",
      "선택한 단락과 그 행을 삭제합니다. 신중히 사용하세요."}},
    {"sectionAdd", {"新增段落", "新增段落", "Add section", "段落を追加", "단락 추가"},
     {"按上方输入框的名字新增一个空段落，再到导入/校对页在该段落名下补歌词并重新清理分页。",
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
     {"内置主题样式，单击预览、双击或点「应用所选主题」应用，当前主题卡有选中高亮。装饰尺寸随整首最长行与字号统一缩放，各页一致。",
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
     {"开启后每行原文下方显示所选目标语言的译文行（默认英文），与原文紧贴、首字母大写。",
      "開啟後每行原文下方顯示英文譯文行，與原文緊貼、首字母大寫。",
      "Show a translation line in the selected target language (English by default) under each original line, tight against it.",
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
     {"删除选中的分类，删除前会确认；分类下还有歌时会拒绝删除，请先把歌归类到别处。",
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
     {"把选中的歌归到分类树选中的分类下；注意这是单选覆盖，会清掉该歌原有的其它分类。",
      "把歌曲列表選中的歌歸到分類樹選中的分類下（一首歌可屬多分類）。",
      "File the selected song under the selected category; this replaces its other categories.",
      "選択した曲を選択カテゴリへ分類（複数カテゴリ可）。",
      "선택한 곡을 선택한 분류에 넣습니다(여러 분류 가능)."}},
    {"githubSyncBtn", {"GitHub 同步", "GitHub 同步", "GitHub sync", "GitHub 同期", "GitHub 동기화"},
     {"手动同步歌库到你自己的 GitHub 仓库：填用户名/仓库/令牌后推送或拉取，冲突保留双方、删除不同步。",
      "手動同步歌庫到你自己的 GitHub 倉庫：填使用者名稱/倉庫/令牌後推送或拉取，衝突保留雙方、刪除不同步。",
      "Manually sync the library with your own GitHub repo: owner/repo/token, then push or pull. Conflicts keep both sides; deletions do not sync.",
      "自分のGitHubリポジトリへ手動同期：ユーザー/リポジトリ/トークンを入れて push/pull。競合は両方保持、削除は同期しません。",
      "내 GitHub 저장소와 수동 동기화: 사용자/저장소/토큰 입력 후 push/pull. 충돌 시 양쪽 유지, 삭제는 동기화 안 함."}},
    {"centralLibraryBtn", {"中央共享歌库", "中央共享歌庫", "Central shared library", "中央共有ライブラリ", "중앙 공유 라이브러리"},
     {"搜索中央共享歌库并把选中的歌载入编辑区（覆盖前确认）；也可上传当前歌共享。",
      "搜尋中央共享歌庫並把歌拉到本地歌庫；端點可在設定裡改。",
      "Search the central shared library and load a song into the editor (confirm before overwriting), or upload the current song.",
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
     {"下载选中的 OCR 语言包到本机；装好后在 OCR 引擎设置里填语言代码启用。",
      "下載清單中選中的 OCR 語言包到本機，下載後自動可用。",
      "Download the selected OCR language pack; then enter its language code in OCR engine settings to enable it.",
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
    // ---- 批2收口 B 新增功能控件（7；标签/分组/提示本身不加 ❓）----
    {"importSegPaste", {"粘贴歌词文本", "貼上歌詞文字", "Paste lyric text", "歌詞テキストを貼り付け", "가사 텍스트 붙여넣기"},
     {"把现成的歌词粘贴进来清理分页；字幕文件也可打开或粘贴，自动去时间轴。",
      "把現成的歌詞貼上進來清理分頁；字幕檔案也可開啟或貼上，自動去時間軸。",
      "Paste ready lyrics to clean and paginate. Subtitle files can be opened or pasted; timestamps are stripped automatically.",
      "歌詞を貼り付けて整理・分割。字幕ファイルも開く/貼り付け可でタイムスタンプは自動除去。",
      "가사를 붙여넣어 정리하고 페이지를 나눕니다. 자막 파일도 열거나 붙여넣을 수 있으며 시간축은 자동 제거됩니다."}},
    {"importSegSheet", {"歌谱图片 / PDF", "歌譜圖片 / PDF", "Sheet image / PDF", "楽譜画像 / PDF", "악보 이미지 / PDF"},
     {"只有谱面时用：选歌谱图片/PDF 或拖进窗口，识别只取歌词，结果到校对页对照原谱检查。",
      "只有譜面時用：選歌譜圖片/PDF 或拖進視窗，識別只取歌詞，結果到校對頁對照原譜檢查。",
      "For sheet music: choose a sheet image/PDF or drag it in. OCR keeps lyrics only; check the result against the sheet on Proofread.",
      "楽譜用：画像/PDFを選ぶかドラッグ。OCRは歌詞のみ、結果は校正ページで原譜と照合。",
      "악보용: 이미지/PDF를 선택하거나 끌어오세요. OCR은 가사만 추출하며 결과는 교정 페이지에서 대조합니다."}},
    {"importSegSearch", {"全网搜索", "全網搜尋", "Web search", "ウェブ検索", "웹 검색"},
     {"按歌名/歌手全网搜索，结果比对给共识推荐，只推荐不覆盖，点选填入后核对再清理分页。",
      "按歌名/歌手全網搜尋，結果比對給共識推薦，只推薦不覆蓋，點選填入後核對再清理分頁。",
      "Search by title/artist. Results are compared for a consensus recommendation (never overwrites); check after filling in.",
      "曲名/歌手名でウェブ検索。比較して合意推奨を提示（上書きなし）、入力後は確認を。",
      "제목/가수로 웹 검색합니다. 비교해 합의 추천을 제시하며 덮어쓰지 않습니다. 채운 뒤 확인하세요."}},
    {"importSheetFile", {"选择歌谱图片 / PDF", "選擇歌譜圖片 / PDF", "Choose sheet image / PDF", "楽譜画像 / PDF を選択", "악보 이미지 / PDF 선택"},
     {"选图片（png/jpg/gif/bmp/webp）或 PDF 识别歌词；扫描型 PDF 自动转识别。引擎在帮助 → OCR 识别切换。",
      "選圖片（png/jpg/gif/bmp/webp）或 PDF 識別歌詞；掃描型 PDF 自動轉識別。引擎在幫助 → OCR 識別切換。",
      "Pick an image (png/jpg/gif/bmp/webp) or PDF to recognize lyrics; scanned PDFs are handled automatically. Switch engines under Help → OCR.",
      "画像（png/jpg/gif/bmp/webp）/PDFを選んで歌詞認識。スキャンPDFも自動。エンジンはヘルプ → OCRで切替。",
      "이미지(png/jpg/gif/bmp/webp)나 PDF를 골라 가사를 인식합니다. 스캔 PDF도 자동 처리되며 엔진은 도움말 → OCR에서 바꿉니다."}},
    {"proofTitleEdit", {"歌名", "歌名", "Song title", "曲名", "곡 제목"},
     {"与导入页歌名同一份，双向同步；用于歌名页、导出文件名与歌库保存。",
      "與匯入頁歌名同一份，雙向同步；用於歌名頁、匯出檔名與歌庫儲存。",
      "Same title as on Import, synced both ways; used for the title slide, export file name and library.",
      "インポート画面の曲名と同一で双方向同期。タイトル・ファイル名・ライブラリに使用。",
      "가져오기 페이지 제목과 같으며 양방향 동기화됩니다. 제목 슬라이드·파일명·라이브러리에 쓰입니다."}},
    {"proofArtistEdit", {"歌手", "歌手", "Artist", "歌手", "가수"},
     {"与导入页歌手同一份，双向同步；显示在歌名页，没有可留空。",
      "與匯入頁歌手同一份，雙向同步；顯示在歌名頁，沒有可留空。",
      "Same artist as on Import, synced both ways; shown on the title slide, may be empty.",
      "インポート画面の歌手名と同一で双方向同期。タイトルに表示、空でも可。",
      "가져오기 페이지 가수와 같으며 양방향 동기화됩니다. 제목 슬라이드에 표시되고 비워도 됩니다."}},
    {"proofLyricInput", {"歌词校对", "歌詞校對", "Lyric proofreading", "歌詞校正", "가사 교정"},
     {"与导入页同一份歌词，改哪边都同步。一行一句，空行分段，段落名单独一行；清理结果直接显示在这里。",
      "與匯入頁同一份歌詞，改哪邊都同步。一行一句，空行分段，段落名單獨一行；清理結果直接顯示在這裡。",
      "Same lyrics as Import, synced both ways. One line each, blank line between sections, section names on their own line; cleanup results appear here.",
      "インポート画面と同一歌詞で双方向同期。1行1フレーズ、空行で段落分け、段落名は独立行。整理結果もここに表示。",
      "가져오기 페이지와 같은 가사로 양방향 동기화됩니다. 한 줄에 한 구절, 빈 줄로 단락 구분, 단락 이름은 별도 줄이며 정리 결과도 여기 표시됩니다."}},
    // ---- 批3-E 顶栏网络测试 ----
    {"topNetTest", {"网络测试", "網路測試", "Network test", "ネットワークテスト", "네트워크 테스트"},
     {"依次真实测试四引擎直连与备用线路，每阶段显示结果、用时与失败原因，可取消。用固定测试词，不发送你的歌词。",
      "依序真實測試四引擎直連與備用線路，每階段顯示結果、用時與失敗原因，可取消。用固定測試詞，不傳送你的歌詞。",
      "Really tests the four engines directly, then the backup route, stage by stage with result, elapsed time and failure reason; cancellable. Uses a fixed test query, never your lyrics.",
      "4エンジンへの直接接続と予備回線を段階ごとに実測し、結果・経過・失敗理由を表示。取消可。固定のテスト語のみで歌詞は送信しません。",
      "네 엔진 직접 연결과 예비 회선을 단계별로 실제 테스트해 결과·소요 시간·실패 이유를 표시합니다. 취소 가능. 고정 테스트어만 사용하고 가사는 보내지 않습니다."}},
    {"netTestStart", {"开始测试", "開始測試", "Start test", "テスト開始", "테스트 시작"},
     {"开始分阶段测试：百度/Bing/DuckDuckGo/Google 直连，再测备用线路。直连每阶段超时 10 秒、备用线路 30 秒（服务端串行查四引擎），测试中可取消。",
      "開始分階段測試：百度/Bing/DuckDuckGo/Google 直連，再測備用線路。直連每階段逾時 10 秒、備用線路 30 秒，測試中可取消。",
      "Start the staged test: Baidu/Bing/DuckDuckGo/Google direct, then the backup route. 10s per stage; cancellable while running.",
      "段階テスト開始：百度/Bing/DuckDuckGo/Google 直接接続の後、予備回線。1段階10秒、実行中取消可。",
      "단계 테스트 시작: 바이두/Bing/DuckDuckGo/Google 직접 연결 후 예비 회선. 단계당 10초, 실행 중 취소 가능."}},
    // ---- 批4-A 控件扩围：页内缺口/顶底栏/对话框/高级设置 ----
    {"searchRecommend", {"共识推荐", "共識推薦", "Consensus recommendation", "合意のおすすめ", "합의 추천"},
     {"多个来源比对后推荐的歌词文本，只推荐不自动覆盖。核对无误后点「填入推荐」才会写入输入框。",
      "在此調整「共識推薦」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Lyrics recommended after comparing sources. It never overwrites automatically; use Apply recommendation after checking.",
      "「合意のおすすめ」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「합의 추천」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"searchViewSource", {"查看来源", "查看來源", "View source", "出典を見る", "출처 보기"},
     {"在浏览器打开所选搜索结果的来源页面核对原文。未选结果或无链接时会提示原因。",
      "在此調整「查看來源」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Open the selected result's source page in the browser. If nothing is selected or no link exists, the reason is shown.",
      "「出典を見る」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「출처 보기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"splitZhJumpBtn", {"去字体页调整字号", "去字體頁調整字號", "Adjust size on Font page", "フォント画面でサイズ調整", "글꼴 페이지에서 크기 조정"},
     {"歌词字号只有一个来源（字体页）。点此跳到字体页改字号，拆页引用值随之更新。",
      "在此調整「去字體頁調整字號」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Lyric size has one source (Font page). Jump there to change it; the reference here updates.",
      "「フォント画面でサイズ調整」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글꼴 페이지에서 크기 조정」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"fontSearch", {"搜索字体", "搜尋字體", "Search fonts", "フォント検索", "글꼴 검색"},
     {"按中文名或英文名过滤系统字体下拉。清空搜索恢复全部字体，当前字体不会被过滤掉。",
      "在此調整「搜尋字體」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Filter system fonts by Chinese or English name. Clear to restore all; the current font is kept.",
      "「フォント検索」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글꼴 검색」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"textColorSwatch", {"文字颜色色块", "文字顏色色塊", "Text color swatch", "文字色スウォッチ", "글자 색상 견본"},
     {"点色块用取色器选歌词文字颜色，也可直接改旁边的 hex 值。非法 hex 会提示并保留原色。",
      "在此調整「文字顏色色塊」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Click to pick lyric text color, or edit the hex value beside it. Invalid hex is reported and the old color kept.",
      "「文字色スウォッチ」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 색상 견본」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatLine", {"逐字行号", "逐字行號", "Character-format line", "文字書式の行", "글자 서식 행"},
     {"逐字格式作用于当前段落的第几行（从 1 起）。先在段落列表选中段落。",
      "在此調整「逐字行號」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Which line of the current section character formatting applies to (from 1). Select a section first.",
      "「文字書式の行」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 서식 행」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatStart", {"起始字", "起始字", "Start character", "開始文字", "시작 글자"},
     {"逐字格式的起始字位置（从 1 起，含该字）。",
      "在此調整「起始字」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "First character of the range (from 1, inclusive).",
      "「開始文字」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「시작 글자」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatEnd", {"结束字", "結束字", "End character", "終了文字", "끝 글자"},
     {"逐字格式的结束字位置（含该字），不能小于起始字。",
      "在此調整「結束字」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Last character of the range (inclusive); must not be before the start.",
      "「終了文字」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「끝 글자」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatColor", {"逐字颜色", "逐字顏色", "Character color", "文字色", "글자 색상"},
     {"选中字范围的颜色 #rrggbb。留空表示不改颜色。",
      "在此調整「逐字顏色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Color #rrggbb for the selected characters. Empty keeps the color.",
      "「文字色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 색상」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatBold", {"逐字粗体", "逐字粗體", "Character bold", "文字太字", "글자 굵게"},
     {"让选中字范围加粗，应用后只影响该范围。",
      "在此調整「逐字粗體」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Bold only the selected character range.",
      "「文字太字」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 굵게」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatItalic", {"逐字斜体", "逐字斜體", "Character italic", "文字斜体", "글자 기울임"},
     {"让选中字范围倾斜，应用后只影响该范围。",
      "在此調整「逐字斜體」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Italicize only the selected character range.",
      "「文字斜体」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 기울임」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatScale", {"逐字字号倍率", "逐字字號倍率", "Character size scale", "文字サイズ倍率", "글자 크기 배율"},
     {"选中字范围相对歌词字号的倍率，如 1.2 为放大两成。",
      "在此調整「逐字字號倍率」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Size multiplier for the selected range relative to lyric size, e.g. 1.2.",
      "「文字サイズ倍率」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 크기 배율」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"charFormatFont", {"逐字字体", "逐字字體", "Character font", "文字フォント", "글자 글꼴"},
     {"选中字范围的字体名。留空不改；请填已安装字体名。",
      "在此調整「逐字字體」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Font name for the selected range. Empty keeps it; use an installed font.",
      "「文字フォント」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 글꼴」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"labelLangCombo", {"段落标签语言", "段落標籤語言", "Section label language", "段落ラベル言語", "단락 라벨 언어"},
     {"主歌/副歌等段落标签的显示语言，可跟随界面或固定一种。只标一次在每段首个分组。",
      "在此調整「段落標籤語言」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Display language for section labels (Verse/Chorus), follow UI or fixed. Shown once per section.",
      "「段落ラベル言語」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「단락 라벨 언어」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"labelBgSwatch", {"其他标签背景色", "其他標籤背景色", "Other label background", "その他ラベル背景色", "기타 라벨 배경색"},
     {"未知段落（不属于主歌/副歌/桥段等已知类型）的标签背景色，点色块选取。旧版单一标签背景色迁移到这里；已知类型各有自己的颜色。",
      "在此調整「標籤背景色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Label background for unknown sections (not verse/chorus/bridge etc.); click the swatch. The old single label background migrates here; known types have their own colors.",
      "「ラベル背景色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「라벨 배경색」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"labelClassVerseSwatch", {"主歌标签色", "主歌標籤色", "Verse label color", "Aメロラベル色", "벌스 라벨 색상"},
     {"主歌段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "主歌段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Verse section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "Aメロラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "벌스 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassVerseSwatchHexEdit", {"主歌标签色值", "主歌標籤色值", "Verse label color hex", "Aメロラベル色コード", "벌스 라벨 색상 코드"},
     {"直接输入主歌标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入主歌標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Verse label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "Aメロラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "벌스 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassPrechorusSwatch", {"预副歌标签色", "預副歌標籤色", "Pre-Chorus label color", "Bメロラベル色", "프리코러스 라벨 색상"},
     {"预副歌段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "預副歌段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Pre-Chorus section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "Bメロラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "프리코러스 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassPrechorusSwatchHexEdit", {"预副歌标签色值", "預副歌標籤色值", "Pre-Chorus label color hex", "Bメロラベル色コード", "프리코러스 라벨 색상 코드"},
     {"直接输入预副歌标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入預副歌標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Pre-Chorus label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "Bメロラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "프리코러스 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassChorusSwatch", {"副歌标签色", "副歌標籤色", "Chorus label color", "サビラベル色", "후렴 라벨 색상"},
     {"副歌段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "副歌段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Chorus section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "サビラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "후렴 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassChorusSwatchHexEdit", {"副歌标签色值", "副歌標籤色值", "Chorus label color hex", "サビラベル色コード", "후렴 라벨 색상 코드"},
     {"直接输入副歌标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入副歌標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Chorus label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "サビラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "후렴 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassPostchorusSwatch", {"后副歌标签色", "後副歌標籤色", "Post-Chorus label color", "ポストコーラスラベル色", "포스트코러스 라벨 색상"},
     {"后副歌段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "後副歌段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Post-Chorus section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "ポストコーラスラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "포스트코러스 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassPostchorusSwatchHexEdit", {"后副歌标签色值", "後副歌標籤色值", "Post-Chorus label color hex", "ポストコーラスラベル色コード", "포스트코러스 라벨 색상 코드"},
     {"直接输入后副歌标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入後副歌標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Post-Chorus label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "ポストコーラスラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "포스트코러스 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassBridgeSwatch", {"桥段标签色", "橋段標籤色", "Bridge label color", "Cメロラベル色", "브릿지 라벨 색상"},
     {"桥段段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "橋段段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Bridge section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "Cメロラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "브릿지 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassBridgeSwatchHexEdit", {"桥段标签色值", "橋段標籤色值", "Bridge label color hex", "Cメロラベル色コード", "브릿지 라벨 색상 코드"},
     {"直接输入桥段标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入橋段標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Bridge label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "Cメロラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "브릿지 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassIntroSwatch", {"前奏标签色", "前奏標籤色", "Intro label color", "イントロラベル色", "전주 라벨 색상"},
     {"前奏段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "前奏段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Intro section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "イントロラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "전주 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassIntroSwatchHexEdit", {"前奏标签色值", "前奏標籤色值", "Intro label color hex", "イントロラベル色コード", "전주 라벨 색상 코드"},
     {"直接输入前奏标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入前奏標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Intro label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "イントロラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "전주 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassInterludeSwatch", {"间奏标签色", "間奏標籤色", "Interlude label color", "間奏ラベル色", "간주 라벨 색상"},
     {"间奏段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "間奏段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Interlude section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "間奏ラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "간주 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassInterludeSwatchHexEdit", {"间奏标签色值", "間奏標籤色值", "Interlude label color hex", "間奏ラベル色コード", "간주 라벨 색상 코드"},
     {"直接输入间奏标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入間奏標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Interlude label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "間奏ラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "간주 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassOutroSwatch", {"尾声标签色", "尾聲標籤色", "Outro label color", "アウトロラベル色", "아웃트로 라벨 색상"},
     {"尾声段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "尾聲段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Outro section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "アウトロラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "아웃트로 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassOutroSwatchHexEdit", {"尾声标签色值", "尾聲標籤色值", "Outro label color hex", "アウトロラベル色コード", "아웃트로 라벨 색상 코드"},
     {"直接输入尾声标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入尾聲標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Outro label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "アウトロラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "아웃트로 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassRapSwatch", {"说唱标签色", "說唱標籤色", "Rap label color", "ラップラベル色", "랩 라벨 색상"},
     {"说唱段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "說唱段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Rap section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "ラップラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "랩 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassRapSwatchHexEdit", {"说唱标签色值", "說唱標籤色值", "Rap label color hex", "ラップラベル色コード", "랩 라벨 색상 코드"},
     {"直接输入说唱标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入說唱標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Rap label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "ラップラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "랩 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassSoloSwatch", {"独唱标签色", "獨唱標籤色", "Solo label color", "ソロラベル色", "솔로 라벨 색상"},
     {"独唱段落标签的背景色，点色块选取。主歌/副歌/桥段等每类颜色不同，预览、.pro 分组色与 .pptx 页角标签一致。", "獨唱段落標籤的背景色，點色塊選取。主歌/副歌/橋段等每類顏色不同，預覽、.pro 分組色與 .pptx 頁角標籤一致。", "Background color of the Solo section label; click the swatch. Each section type has its own color; preview, .pro group color and .pptx corner label match.", "ソロラベルの背景色。色見本をクリックして選択。各段落タイプで色が異なり、プレビュー/.pro グループ色/.pptx ラベルで一致します。", "솔로 라벨 배경색. 색상 칩을 눌러 선택하세요. 단락 유형마다 색이 다르며 미리보기/.pro 그룹 색상/.pptx 라벨이 일치합니다."}},
    {"labelClassSoloSwatchHexEdit", {"独唱标签色值", "獨唱標籤色值", "Solo label color hex", "ソロラベル色コード", "솔로 라벨 색상 코드"},
     {"直接输入独唱标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。", "直接輸入獨唱標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。", "Type the Solo label background as #rrggbb; synced with the swatch. Invalid values show a red border and do not apply.", "ソロラベル背景色を #rrggbb で直接入力。色見本と同期し、不正な値は赤枠で無効です。", "솔로 라벨 배경색을 #rrggbb로 직접 입력하세요. 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 표시되고 적용되지 않습니다."}},
    {"labelClassVersePalette", {"主歌标签色板", "主歌標籤色板", "Verse label palette", "Aメロラベルパレット", "벌스 라벨 팔레트"},
     {"下拉点选主歌标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選主歌標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Verse label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "Aメロラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "벌스 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassVerseHotKey", {"主歌分组快捷键", "主歌分組快捷鍵", "Verse group hotkey", "Aメログループショートカット", "벌스 그룹 단축키"},
     {"下拉选主歌分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選主歌分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Verse group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "Aメログループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "벌스 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassPrechorusPalette", {"预副歌标签色板", "預副歌標籤色板", "Pre-Chorus label palette", "Bメロラベルパレット", "프리코러스 라벨 팔레트"},
     {"下拉点选预副歌标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選預副歌標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Pre-Chorus label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "Bメロラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "프리코러스 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassPrechorusHotKey", {"预副歌分组快捷键", "預副歌分組快捷鍵", "Pre-Chorus group hotkey", "Bメログループショートカット", "프리코러스 그룹 단축키"},
     {"下拉选预副歌分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選預副歌分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Pre-Chorus group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "Bメログループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "프리코러스 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassChorusPalette", {"副歌标签色板", "副歌標籤色板", "Chorus label palette", "サビラベルパレット", "후렴 라벨 팔레트"},
     {"下拉点选副歌标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選副歌標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Chorus label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "サビラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "후렴 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassChorusHotKey", {"副歌分组快捷键", "副歌分組快捷鍵", "Chorus group hotkey", "サビグループショートカット", "후렴 그룹 단축키"},
     {"下拉选副歌分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選副歌分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Chorus group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "サビグループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "후렴 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassPostchorusPalette", {"后副歌标签色板", "後副歌標籤色板", "Post-Chorus label palette", "ポストコーラスラベルパレット", "포스트코러스 라벨 팔레트"},
     {"下拉点选后副歌标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選後副歌標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Post-Chorus label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "ポストコーラスラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "포스트코러스 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassPostchorusHotKey", {"后副歌分组快捷键", "後副歌分組快捷鍵", "Post-Chorus group hotkey", "ポストコーラスグループショートカット", "포스트코러스 그룹 단축키"},
     {"下拉选后副歌分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選後副歌分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Post-Chorus group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "ポストコーラスグループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "포스트코러스 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassBridgePalette", {"桥段标签色板", "橋段標籤色板", "Bridge label palette", "Cメロラベルパレット", "브릿지 라벨 팔레트"},
     {"下拉点选桥段标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選橋段標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Bridge label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "Cメロラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "브릿지 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassBridgeHotKey", {"桥段分组快捷键", "橋段分組快捷鍵", "Bridge group hotkey", "Cメログループショートカット", "브릿지 그룹 단축키"},
     {"下拉选桥段分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選橋段分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Bridge group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "Cメログループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "브릿지 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassIntroPalette", {"前奏标签色板", "前奏標籤色板", "Intro label palette", "イントロラベルパレット", "전주 라벨 팔레트"},
     {"下拉点选前奏标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選前奏標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Intro label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "イントロラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "전주 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassIntroHotKey", {"前奏分组快捷键", "前奏分組快捷鍵", "Intro group hotkey", "イントログループショートカット", "전주 그룹 단축키"},
     {"下拉选前奏分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選前奏分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Intro group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "イントログループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "전주 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassInterludePalette", {"间奏标签色板", "間奏標籤色板", "Interlude label palette", "間奏ラベルパレット", "간주 라벨 팔레트"},
     {"下拉点选间奏标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選間奏標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Interlude label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "間奏ラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "간주 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassInterludeHotKey", {"间奏分组快捷键", "間奏分組快捷鍵", "Interlude group hotkey", "間奏グループショートカット", "간주 그룹 단축키"},
     {"下拉选间奏分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選間奏分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Interlude group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "間奏グループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "간주 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassOutroPalette", {"尾声标签色板", "尾聲標籤色板", "Outro label palette", "アウトロラベルパレット", "아웃트로 라벨 팔레트"},
     {"下拉点选尾声标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選尾聲標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Outro label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "アウトロラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "아웃트로 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassOutroHotKey", {"尾声分组快捷键", "尾聲分組快捷鍵", "Outro group hotkey", "アウトログループショートカット", "아웃트로 그룹 단축키"},
     {"下拉选尾声分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選尾聲分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Outro group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "アウトログループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "아웃트로 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassRapPalette", {"说唱标签色板", "說唱標籤色板", "Rap label palette", "ラップラベルパレット", "랩 라벨 팔레트"},
     {"下拉点选说唱标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選說唱標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Rap label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "ラップラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "랩 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassRapHotKey", {"说唱分组快捷键", "說唱分組快捷鍵", "Rap group hotkey", "ラップグループショートカット", "랩 그룹 단축키"},
     {"下拉选说唱分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選說唱分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Rap group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "ラップグループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "랩 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelClassSoloPalette", {"独唱标签色板", "獨唱標籤色板", "Solo label palette", "ソロラベルパレット", "솔로 라벨 팔레트"},
     {"下拉点选独唱标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選獨唱標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Solo label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "ソロラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "솔로 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelClassSoloHotKey", {"独唱分组快捷键", "獨唱分組快捷鍵", "Solo group hotkey", "ソログループショートカット", "솔로 그룹 단축키"},
     {"下拉选独唱分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選獨唱分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Solo group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "ソログループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "솔로 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelBgPalette", {"其他标签色板", "其他標籤色板", "Other label palette", "その他ラベルパレット", "기타 라벨 팔레트"},
     {"下拉点选其他标签的预设颜色，或选「自定义…」打开取色器。选好立即生效，预览与导出一致。", "下拉點選其他標籤的預設顏色，或選「自訂…」開啟取色器。選好立即生效，預覽與匯出一致。", "Pick a preset Other label color from the dropdown, or choose Custom… for the color picker. Applies immediately; preview and export match.", "その他ラベルのプリセット色をドロップダウンで選択、「カスタム…」でカラーピッカー。すぐに反映され、プレビューと書き出しが一致します。", "기타 라벨 프리셋 색상을 드롭다운에서 고르거나 사용자 지정으로 색상 선택기를 여세요. 즉시 적용되며 미리보기와 내보내기가 일치합니다."}},
    {"labelBgHotKey", {"其他分组快捷键", "其他分組快捷鍵", "Other group hotkey", "その他グループショートカット", "기타 그룹 단축키"},
     {"下拉选其他分组在 ProPresenter 里的快捷键：默认、无快捷键或 A–Z 任一字母。冲突时导出自动避让。", "下拉選其他分組在 ProPresenter 裡的快捷鍵：預設、無快捷鍵或 A–Z 任一字母。衝突時匯出自動避讓。", "Choose the Other group hotkey in ProPresenter from the dropdown: default, none, or any letter A–Z. Conflicts are resolved on export.", "その他グループの ProPresenter ショートカットをドロップダウンで選択：既定・なし・A–Z。競合は書き出し時に自動回避。", "기타 그룹의 ProPresenter 단축키를 드롭다운에서 선택: 기본값, 없음, 또는 A–Z. 충돌은 내보낼 때 자동 조정됩니다."}},
    {"labelTextSwatchPalette", {"标签文字色板", "標籤文字色板", "Label text palette", "ラベル文字パレット", "라벨 글자 팔레트"},
     {"下拉点选标签文字的预设颜色，或选「自定义…」打开取色器。对比不足时自动转黑/白保证可读。", "下拉點選標籤文字的預設顏色，或選「自訂…」開啟取色器。對比不足時自動轉黑/白保證可讀。", "Pick a preset label text color, or Custom… for the picker. Low contrast flips to black/white automatically.", "ラベル文字のプリセット色を選択、「カスタム…」でピッカー。コントラスト不足時は自動で黒/白に。", "라벨 글자 프리셋 색상을 고르거나 사용자 지정으로 선택기를 여세요. 대비가 낮으면 자동으로 흑/백 전환됩니다."}},
    {"labelTextSwatch", {"标签文字色", "標籤文字色", "Label text color", "ラベル文字色", "라벨 글자색"},
     {"段落标签的文字颜色，点色块选取。与某类背景色对比不足时自动转黑/白保证可读。",
      "在此調整「標籤文字色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Section label text color; click the swatch. If contrast against a type background is too low it flips to black/white automatically.",
      "「ラベル文字色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「라벨 글자색」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"nextLineCheck", {"显示下一句", "顯示下一句", "Show next line", "次の行を表示", "다음 줄 표시"},
     {"在每页显示下一句提示，方便领唱衔接。内容、字号、颜色、位置在同一行设置。",
      "在此調整「顯示下一句」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Show the next line on each page for leading. Text, size, color and position are set in this row.",
      "「次の行を表示」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「다음 줄 표시」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"nextLineEdit", {"下一句内容", "下一句內容", "Next-line text", "次の行の内容", "다음 줄 내용"},
     {"自定义下一句文字；留空时自动取下一页第一行。",
      "在此調整「下一句內容」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Custom next-line text; empty uses the first line of the next page.",
      "「次の行の内容」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「다음 줄 내용」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"nextLineSizeSpin", {"下一句字号", "下一句字號", "Next-line size", "次の行サイズ", "다음 줄 크기"},
     {"下一句提示的字号，按画布比例缩放并保证入画。",
      "在此調整「下一句字號」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Next-line font size, scaled with the canvas and kept inside it.",
      "「次の行サイズ」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「다음 줄 크기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"nextLineColorSwatch", {"下一句颜色", "下一句顏色", "Next-line color", "次の行の色", "다음 줄 색상"},
     {"下一句提示的文字颜色，点色块选取。",
      "在此調整「下一句顏色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Next-line text color; click the swatch.",
      "「次の行の色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「다음 줄 색상」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"nextLinePosCombo", {"下一句位置", "下一句位置", "Next-line position", "次の行の位置", "다음 줄 위치"},
     {"下一句提示可放底部/顶部居中或左下、右下、左上、右上，预览与导出一致。",
      "在此調整「下一句位置」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Place the next-line hint at bottom/top center or any corner; preview and export match.",
      "「次の行の位置」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「다음 줄 위치」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"previewEditWholeLine", {"整句编辑", "整句编辑", "Whole-line edit", "Whole-line edit", "Whole-line edit"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditText", {"选中文本", "选中文本", "Selected text", "Selected text", "Selected text"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditFont", {"选中字体", "选中字体", "Selected font", "Selected font", "Selected font"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditColor", {"选中颜色", "选中颜色", "Selected color", "Selected color", "Selected color"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditScale", {"字号倍率", "字号倍率", "Size scale", "Size scale", "Size scale"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditOffsetX", {"横向偏移", "横向偏移", "Horizontal offset", "Horizontal offset", "Horizontal offset"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditOffsetY", {"纵向偏移", "纵向偏移", "Vertical offset", "Vertical offset", "Vertical offset"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditBold", {"选中粗体", "选中粗体", "Selected bold", "Selected bold", "Selected bold"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditItalic", {"选中斜体", "选中斜体", "Selected italic", "Selected italic", "Selected italic"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditStrokeColor", {"描边色", "描边色", "Stroke color", "Stroke color", "Stroke color"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditStrokeWidth", {"描边宽", "描边宽", "Stroke width", "Stroke width", "Stroke width"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditShadowOn", {"阴影开关", "阴影开关", "Shadow", "Shadow", "Shadow"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditShadowColor", {"阴影色", "阴影色", "Shadow color", "Shadow color", "Shadow color"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditShadowAngle", {"阴影角度", "阴影角度", "Shadow angle", "Shadow angle", "Shadow angle"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditShadowOffset", {"阴影偏移", "阴影偏移", "Shadow offset", "Shadow offset", "Shadow offset"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditShadowRadius", {"阴影模糊", "阴影模糊", "Shadow blur", "Shadow blur", "Shadow blur"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditShadowOpacity", {"阴影不透明度", "阴影不透明度", "Shadow opacity", "Shadow opacity", "Shadow opacity"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditGradientOn", {"渐变填充", "渐变填充", "Gradient fill", "Gradient fill", "Gradient fill"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditGradientFrom", {"渐变起色", "渐变起色", "Gradient start", "Gradient start", "Gradient start"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditGradientTo", {"渐变止色", "渐变止色", "Gradient end", "Gradient end", "Gradient end"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditGradientAngle", {"渐变角度", "渐变角度", "Gradient angle", "Gradient angle", "Gradient angle"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditTransform", {"大小写", "大小写", "Case", "Case", "Case"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditCharSpacing", {"字距", "字距", "Character spacing", "Character spacing", "Character spacing"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditLineHeight", {"行距", "行距", "Line spacing", "Line spacing", "Line spacing"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditApply", {"应用预览编辑", "应用预览编辑", "Apply preview edit", "Apply preview edit", "Apply preview edit"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"previewEditClear", {"清除选中格式", "清除选中格式", "Clear selected format", "Clear selected format", "Clear selected format"},
     {"点预览中的字选中，Shift+点选整句；在此修改后点「应用到选中」，预览与 .pro/.pptx 导出一致。",
      "點預覽中的字選中，Shift+點選整句；在此修改後點「應用到選中」，預覽與 .pro/.pptx 匯出一致。",
      "Click a character in preview, Shift-click for the whole line; apply here and preview/.pro/.pptx match.",
      "プレビューで文字をクリック、Shift+クリックで行全体。適用するとプレビューと書き出しが一致します。",
      "미리보기 글자를 클릭하고 Shift+클릭으로 행 전체를 선택하세요. 적용하면 미리보기와 내보내기가 일치합니다."}},
    {"topUsage", {"使用说明", "使用說明", "User guide", "使い方", "사용 설명"},
     {"打开使用说明，含各模块功能与操作顺序。",
      "在此調整「使用說明」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Open the user guide for every module and the workflow order.",
      "「使い方」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「사용 설명」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"topFeedback", {"意见反馈", "意見回饋", "Feedback", "フィードバック", "의견 보내기"},
     {"提交意见或问题，可查看回执。联系方式不会写入公开页面。",
      "在此調整「意見回饋」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Send feedback or report a problem and check replies. Contact details are not published.",
      "「フィードバック」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「의견 보내기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"topThemeBtn", {"界面主题", "介面主題", "Interface theme", "インターフェーステーマ", "인터페이스 테마"},
     {"切换界面外壳主题（含深色液态玻璃），选中项有勾选标记并记住。",
      "在此調整「介面主題」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Switch the interface theme (including dark liquid glass); the choice is checked and remembered.",
      "「インターフェーステーマ」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「인터페이스 테마」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"topLangBtn", {"界面语言", "介面語言", "Interface language", "表示言語", "인터페이스 언어"},
     {"切换界面语言：简体/繁體/English/日本語/한국어，选中项有勾选标记。",
      "在此調整「介面語言」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Switch UI language: Simplified/Traditional/English/Japanese/Korean; the choice is checked.",
      "「表示言語」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「인터페이스 언어」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"exportBarCopy", {"复制分页文本", "複製分頁文本", "Copy paged text", "ページ分割テキストをコピー", "페이지 텍스트 복사"},
     {"把当前分页结果复制到剪贴板，任何模块都能用。输入改过会先重新分页。",
      "在此調整「複製分頁文本」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Copy the current paged result from any module. Edited input is re-paginated first.",
      "「ページ分割テキストをコピー」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「페이지 텍스트 복사」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"exportBarTxt", {"导出 .txt", "匯出 .txt", "Export .txt", ".txt 書き出し", ".txt 내보내기"},
     {"导出纯文本分页，每页开头是段落名。任何模块都能导出。",
      "在此調整「匯出 .txt」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Export paged plain text with section names. Available from any module.",
      "「.txt 書き出し」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「.txt 내보내기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"exportBarPro", {"导出 .pro", "匯出 .pro", "Export .pro", ".pro 書き出し", ".pro 내보내기"},
     {"导出 ProPresenter 文件，按当前画布、主题、拼音与译文生成。",
      "在此調整「匯出 .pro」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Export a ProPresenter file with current canvas, theme, pinyin and translation.",
      "「.pro 書き出し」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「.pro 내보내기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"exportBarPptx", {"导出 .pptx", "匯出 .pptx", "Export .pptx", ".pptx 書き出し", ".pptx 내보내기"},
     {"导出 PowerPoint 文件，版式与预览一致。",
      "在此調整「匯出 .pptx」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Export a PowerPoint file matching the preview layout.",
      "「.pptx 書き出し」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「.pptx 내보내기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"exportBarProTheme", {"导出 .proTheme", "匯出 .proTheme", "Export .proTheme", ".proTheme 書き出し", ".proTheme 내보내기"},
     {"按页分别导出主题文件，不打包成 zip。",
      "在此調整「匯出 .proTheme」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Export theme files per page, not zipped.",
      "「.proTheme 書き出し」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「.proTheme 내보내기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"findEdit", {"查找内容", "尋找內容", "Find text", "検索文字列", "찾을 내용"},
     {"输入要在歌词中查找的文字，点「查找下一个」定位并选中。",
      "在此調整「尋找內容」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Text to find in the lyrics; Find next locates and selects it.",
      "「検索文字列」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「찾을 내용」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"replaceEdit", {"替换为", "取代為", "Replace with", "置換文字列", "바꿀 내용"},
     {"替换后的文字。替换单个只换当前选中处，全部替换会报告处数。",
      "在此調整「取代為」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Replacement text. Replace one changes the current match; Replace all reports the count.",
      "「置換文字列」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「바꿀 내용」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"findNextBtn", {"查找下一个", "尋找下一個", "Find next", "次を検索", "다음 찾기"},
     {"定位下一处匹配并选中；找不到会明确提示。",
      "在此調整「尋找下一個」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Locate and select the next match; not-found is reported.",
      "「次を検索」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「다음 찾기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"replaceOneBtn", {"替换单个", "取代單個", "Replace one", "1件置換", "하나 바꾸기"},
     {"替换当前选中的一处并跳到下一处；未命中会提示。",
      "在此調整「取代單個」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Replace the current match and move to the next; no-match is reported.",
      "「1件置換」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「하나 바꾸기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"replaceAllBtn", {"全部替换", "全部取代", "Replace all", "すべて置換", "모두 바꾸기"},
     {"替换全部匹配并报告处数，可用编辑菜单撤销。",
      "在此調整「全部取代」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Replace every match and report the count; undo is available.",
      "「すべて置換」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「모두 바꾸기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralTitleEdit", {"中央库歌名", "中央庫歌名", "Central title", "中央ライブラリ曲名", "중앙 라이브러리 제목"},
     {"在中央共享歌库中搜索/上传用的歌名。",
      "在此調整「中央庫歌名」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Title used to search/upload in the central shared library.",
      "「中央ライブラリ曲名」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「중앙 라이브러리 제목」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralArtistEdit", {"中央库歌手", "中央庫歌手", "Central artist", "中央ライブラリ歌手", "중앙 라이브러리 가수"},
     {"中央库搜索/上传用的歌手名，没有可留空。",
      "在此調整「中央庫歌手」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Artist for central search/upload; may be empty.",
      "「中央ライブラリ歌手」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「중앙 라이브러리 가수」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralCategoryEdit", {"中央库分类", "中央庫分類", "Central category", "中央ライブラリ分類", "중앙 라이브러리 분류"},
     {"上传到中央库时归入的分类。",
      "在此調整「中央庫分類」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Category when uploading to the central library.",
      "「中央ライブラリ分類」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「중앙 라이브러리 분류」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralConsentCheck", {"同意共享", "同意共享", "Consent to share", "共有に同意", "공유 동의"},
     {"勾选后才能上传到中央共享歌库；撤回同意会落盘保存。",
      "在此調整「同意共享」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Required before uploading to the central library; withdrawing consent is saved.",
      "「共有に同意」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「공유 동의」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralResults", {"中央库结果", "中央庫結果", "Central results", "中央ライブラリ結果", "중앙 라이브러리 결과"},
     {"中央库搜索结果列表，选中后可载入编辑区。空列表表示未搜或无结果，状态行会说明。",
      "在此調整「中央庫結果」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Central search results; select one to load. Empty means not searched or no hits; see the status line.",
      "「中央ライブラリ結果」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「중앙 라이브러리 결과」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralLoadBtn", {"载入中央库歌曲", "載入中央庫歌曲", "Load central song", "中央の曲を読み込む", "중앙 곡 불러오기"},
     {"把选中的中央库歌曲载入编辑区。当前输入非空时会先确认覆盖。",
      "在此調整「載入中央庫歌曲」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Load the selected central song into the editor. Non-empty input asks before overwriting.",
      "「中央の曲を読み込む」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「중앙 곡 불러오기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralUploadBtn", {"上传到中央库", "上傳到中央庫", "Upload to central", "中央へアップロード", "중앙에 업로드"},
     {"把当前歌上传中央共享歌库，上传前查重，取消后如实提示可能已到达服务端。",
      "在此調整「上傳到中央庫」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Upload the current song after duplicate check; cancelling warns it may have reached the server.",
      "「中央へアップロード」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「중앙에 업로드」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"centralCloseBtn", {"关闭中央库", "關閉中央庫", "Close central library", "中央ライブラリを閉じる", "중앙 라이브러리 닫기"},
     {"关闭中央共享歌库对话框，操作进行中不可关闭。",
      "在此調整「關閉中央庫」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Close the central library dialog; disabled while an operation runs.",
      "「中央ライブラリを閉じる」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「중앙 라이브러리 닫기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"feedbackTitle", {"反馈标题", "回饋標題", "Feedback title", "フィードバック件名", "의견 제목"},
     {"一句话概括问题或建议。",
      "在此調整「回饋標題」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Summarize the problem or suggestion in one line.",
      "「フィードバック件名」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「의견 제목」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"feedbackCategory", {"反馈类别", "回饋類別", "Feedback category", "フィードバック分類", "의견 분류"},
     {"选择反馈类别，便于分类处理。",
      "在此調整「回饋類別」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Pick a feedback category for triage.",
      "「フィードバック分類」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「의견 분류」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"feedbackBody", {"反馈内容", "回饋內容", "Feedback details", "フィードバック内容", "의견 내용"},
     {"写清操作步骤、期望与实际结果；不要粘贴密钥等敏感信息。",
      "在此調整「回饋內容」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Describe steps, expected and actual results; never paste keys or secrets.",
      "「フィードバック内容」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「의견 내용」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"feedbackContact", {"联系方式", "聯絡方式", "Contact", "連絡先", "연락처"},
     {"可选联系方式，不会写入公开页面。",
      "在此調整「聯絡方式」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Optional contact; never written to the public page.",
      "「連絡先」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「연락처」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"feedbackCancelBtn", {"取消反馈", "取消回饋", "Cancel feedback", "フィードバック取消", "의견 취소"},
     {"关闭反馈对话框，不提交。",
      "在此調整「取消回饋」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Close without submitting.",
      "「フィードバック取消」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「의견 취소」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"feedbackList", {"我的反馈列表", "我的回饋列表", "My feedback list", "自分のフィードバック一覧", "내 의견 목록"},
     {"已提交反馈与回执列表；为空时表示暂无记录或未刷新。",
      "在此調整「我的回饋列表」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Submitted feedback and replies; empty means none yet or not refreshed.",
      "「自分のフィードバック一覧」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「내 의견 목록」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"feedbackRefreshBtn", {"刷新反馈", "重新整理回饋", "Refresh feedback", "フィードバック更新", "의견 새로고침"},
     {"重新拉取反馈回执，失败会说明原因。",
      "在此調整「重新整理回饋」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Reload feedback replies; failures explain why.",
      "「フィードバック更新」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「의견 새로고침」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"canvasCustomRadio", {"自定义画布", "自訂畫布", "Custom canvas", "カスタムキャンバス", "사용자 지정 캔버스"},
     {"不用预设，手动填输出屏幕宽高。字号按高度比例缩放。",
      "在此調整「自訂畫布」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Enter output width/height manually. Font size scales with height.",
      "「カスタムキャンバス」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「사용자 지정 캔버스」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"canvasCustomW", {"画布宽度", "畫布寬度", "Canvas width", "キャンバス幅", "캔버스 너비"},
     {"输出屏幕宽度（像素），选预设时禁用。非法值会在对话框内报错且不关闭。",
      "在此調整「畫布寬度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Output width in pixels; disabled for presets. Invalid values error in-dialog.",
      "「キャンバス幅」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「캔버스 너비」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"canvasCustomH", {"画布高度", "畫布高度", "Canvas height", "キャンバス高さ", "캔버스 높이"},
     {"输出屏幕高度（像素），歌词字号以 720 高为基准按比例缩放。",
      "在此調整「畫布高度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Output height in pixels; lyric size scales from the 720 baseline.",
      "「キャンバス高さ」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「캔버스 높이」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"canvasCancel", {"取消画布设置", "取消畫布設定", "Cancel canvas setup", "キャンバス設定取消", "캔버스 설정 취소"},
     {"不保存画布改动并关闭。",
      "在此調整「取消畫布設定」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Close without saving canvas changes.",
      "「キャンバス設定取消」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「캔버스 설정 취소」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"semanticList", {"疑似错字列表", "疑似錯字列表", "Suspected typos", "誤字候補一覧", "오타 의심 목록"},
     {"语义检查发现的疑似错字；为空表示没有发现。逐条接受或忽略。",
      "在此調整「疑似錯字列表」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Suspected typos from the semantic check; empty means none found. Accept or ignore each.",
      "「誤字候補一覧」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「오타 의심 목록」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"semanticAccept", {"接受所选修正", "接受所選修正", "Accept fix", "修正を適用", "수정 적용"},
     {"把选中疑似错字的建议修正写入歌词。",
      "在此調整「接受所選修正」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Apply the selected typo fix to the lyrics.",
      "「修正を適用」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「수정 적용」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"semanticIgnore", {"忽略所选", "忽略所選", "Ignore selected", "選択を無視", "선택 무시"},
     {"保留原文，忽略这一条疑似错字。",
      "在此調整「忽略所選」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Keep the original text and ignore this item.",
      "「選択を無視」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「선택 무시」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"semanticAcceptAll", {"全部接受修正", "全部接受修正", "Accept all fixes", "すべて適用", "모두 적용"},
     {"接受全部疑似错字修正，执行前会确认。",
      "在此調整「全部接受修正」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Accept every typo fix; asks for confirmation first.",
      "「すべて適用」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「모두 적용」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"presetList", {"设置预设列表", "設定預設列表", "Settings presets", "設定プリセット一覧", "설정 프리셋 목록"},
     {"已保存的设置预设；为空表示还没有预设，先命名再保存。",
      "在此調整「設定預設列表」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Saved settings presets; empty means none yet—name and save one.",
      "「設定プリセット一覧」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「설정 프리셋 목록」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"presetNameEdit", {"预设名称", "預設名稱", "Preset name", "プリセット名", "프리셋 이름"},
     {"新预设的名称，保存时不能为空。",
      "在此調整「預設名稱」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Name for a new preset; required to save.",
      "「プリセット名」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「프리셋 이름」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"presentScreens", {"演示屏幕", "演示螢幕", "Presentation screens", "表示画面", "발표 화면"},
     {"选择演示输出屏幕。开始后方向键/空格翻页，Esc 退出。",
      "在此調整「演示螢幕」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Choose the presentation screen. Arrow keys/space change pages, Esc exits.",
      "「表示画面」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「발표 화면」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"presentStart", {"开始演示", "開始演示", "Start presentation", "表示開始", "발표 시작"},
     {"在所选屏幕开始演示当前分页。",
      "在此調整「開始演示」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Start presenting the current pages on the chosen screen.",
      "「表示開始」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「발표 시작」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"loginCookieEdit", {"登录 Cookie", "登入 Cookie", "Login cookie", "ログイン Cookie", "로그인 쿠키"},
     {"粘贴登录后取得的 Cookie 抓取正文；只在内存使用，不落盘。",
      "在此調整「登入 Cookie」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Paste the login cookie to fetch the body; memory only, never saved.",
      "「ログイン Cookie」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「로그인 쿠키」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"loginOpenBrowserBtn", {"打开浏览器登录", "開啟瀏覽器登入", "Open browser to log in", "ブラウザでログイン", "브라우저로 로그인"},
     {"在系统浏览器打开来源站登录页，登录后把 Cookie 粘回。",
      "在此調整「開啟瀏覽器登入」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Open the source login page in your browser, then paste the cookie back.",
      "「ブラウザでログイン」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「브라우저로 로그인」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"googleCaptchaOpenBtn", {"打开浏览器手动验证", "開啟瀏覽器手動驗證", "Open browser to verify", "ブラウザで手動確認", "브라우저에서 직접 확인"},
     {"在系统浏览器打开 Google 搜索页，手动完成验证码/人机验证。",
      "在系統瀏覽器開啟 Google 搜尋頁，手動完成驗證碼/人機驗證。",
      "Open the Google search page in your browser and finish the captcha/human check manually.",
      "ブラウザでGoogle検索ページを開き、キャプチャ／本人確認を手動で終えます。",
      "브라우저에서 Google 검색 페이지를 열어 보안문자/사람 확인을 직접 마칩니다."}},
    {"googleCaptchaRetryBtn", {"验证后重试", "驗證後重試", "Retry after verifying", "確認後に再試行", "확인 후 다시 시도"},
     {"浏览器里验证完成后重新搜索一次；靠同网络地址解封，不保证成功。",
      "瀏覽器裡驗證完成後重新搜尋一次；靠同網路位址解封，不保證成功。",
      "Search once more after verifying in the browser; relies on the same network address being unblocked, not guaranteed.",
      "ブラウザで確認後に一度だけ再検索します。同じアドレスの解除に依存し、成功は保証されません。",
      "브라우저 확인 후 한 번 다시 검색합니다. 같은 주소 차단 해제에 의존하며 성공이 보장되지 않습니다."}},
    {"googleCaptchaSkipBtn", {"跳过", "跳過", "Skip", "スキップ", "건너뛰기"},
     {"不处理 Google 验证码，直接用其它引擎的结果。",
      "不處理 Google 驗證碼，直接用其它引擎的結果。",
      "Ignore the Google captcha and use the other engines' results.",
      "Googleのキャプチャを処理せず、他の結果を使います。",
      "Google 보안문자를 처리하지 않고 다른 엔진 결과를 사용합니다."}},
    {"loginRetryBtn", {"重试抓取", "重試抓取", "Retry fetch", "再取得", "다시 가져오기"},
     {"用当前 Cookie 重新抓取正文，失败会说明原因。",
      "在此調整「重試抓取」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Retry fetching with the current cookie; failures explain why.",
      "「再取得」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「다시 가져오기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"loginSkipBtn", {"跳过登录抓取", "跳過登入抓取", "Skip login fetch", "ログイン取得をスキップ", "로그인 가져오기 건너뛰기"},
     {"放弃这次登录抓取，保留已有搜索结果。",
      "在此調整「跳過登入抓取」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Give up this login fetch and keep existing results.",
      "「ログイン取得をスキップ」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「로그인 가져오기 건너뛰기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"ghClearPatBtn", {"清除 GitHub 令牌", "清除 GitHub 權杖", "Clear GitHub token", "GitHub トークン消去", "GitHub 토큰 지우기"},
     {"清除已保存的 GitHub 令牌（安全存储），之后同步需重新填写。",
      "在此調整「清除 GitHub 權杖」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Clear the saved GitHub token from secure storage; sync will need it again.",
      "「GitHub トークン消去」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「GitHub 토큰 지우기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"enzonicUsageRefreshBtn", {"刷新流量", "重新整理流量", "Refresh usage", "使用量更新", "사용량 새로고침"},
     {"刷新备用线路本月已用流量，临近额度会提醒。",
      "在此調整「重新整理流量」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Refresh backup-route usage this month; near-quota warns.",
      "「使用量更新」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「사용량 새로고침」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"netTestCancel", {"取消网络测试", "取消網路測試", "Cancel network test", "ネットワークテスト取消", "네트워크 테스트 취소"},
     {"停止剩余阶段测试，已测结果保留，不报汇总。",
      "在此調整「取消網路測試」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Stop remaining stages; finished results stay, no summary.",
      "「ネットワークテスト取消」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「네트워크 테스트 취소」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"dialogClose", {"关闭", "關閉", "Close", "閉じる", "닫기"},
     {"关闭此对话框。",
      "在此調整「關閉」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Close this dialog.",
      "「閉じる」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「닫기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advStrokeOn", {"启用描边", "啟用描邊", "Stroke on", "縁取り有効", "윤곽선 켜기"},
     {"高级设置「启用描边」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「啟用描邊」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Stroke on”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「縁取り有効」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「윤곽선 켜기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advStrokeW", {"描边宽度", "描邊寬度", "Stroke width", "縁取り幅", "윤곽선 너비"},
     {"高级设置「描边宽度」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「描邊寬度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Stroke width”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「縁取り幅」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「윤곽선 너비」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advStrokeColor", {"描边颜色", "描邊顏色", "Stroke color", "縁取り色", "윤곽선 색상"},
     {"高级设置「描边颜色」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「描邊顏色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Stroke color”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「縁取り色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「윤곽선 색상」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShadowOn", {"启用阴影", "啟用陰影", "Shadow on", "影有効", "그림자 켜기"},
     {"高级设置「启用阴影」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「啟用陰影」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shadow on”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「影有効」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그림자 켜기」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShadowAngle", {"阴影角度", "陰影角度", "Shadow angle", "影の角度", "그림자 각도"},
     {"高级设置「阴影角度」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「陰影角度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shadow angle”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「影の角度」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그림자 각도」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShadowOffset", {"阴影偏移", "陰影偏移", "Shadow offset", "影オフセット", "그림자 오프셋"},
     {"高级设置「阴影偏移」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「陰影偏移」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shadow offset”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「影オフセット」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그림자 오프셋」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShadowRadius", {"阴影半径", "陰影半徑", "Shadow radius", "影半径", "그림자 반경"},
     {"高级设置「阴影半径」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「陰影半徑」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shadow radius”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「影半径」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그림자 반경」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShadowOpacity", {"阴影不透明度", "陰影不透明度", "Shadow opacity", "影不透明度", "그림자 불투명도"},
     {"高级设置「阴影不透明度」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「陰影不透明度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shadow opacity”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「影不透明度」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그림자 불투명도」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShadowColor", {"阴影颜色", "陰影顏色", "Shadow color", "影の色", "그림자 색상"},
     {"高级设置「阴影颜色」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「陰影顏色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shadow color”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「影の色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그림자 색상」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advGradOn", {"文字渐变", "文字漸變", "Text gradient", "文字グラデーション", "글자 그라데이션"},
     {"高级设置「文字渐变」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「文字漸變」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Text gradient”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「文字グラデーション」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「글자 그라데이션」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advGradFrom", {"渐变起色", "漸變起色", "Gradient start", "グラデーション開始色", "그라데이션 시작색"},
     {"高级设置「渐变起色」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「漸變起色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Gradient start”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「グラデーション開始色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그라데이션 시작색」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advGradTo", {"渐变止色", "漸變止色", "Gradient end", "グラデーション終了色", "그라데이션 끝색"},
     {"高级设置「渐变止色」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「漸變止色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Gradient end”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「グラデーション終了色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그라데이션 끝색」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advGradAngle", {"渐变角度", "漸變角度", "Gradient angle", "グラデーション角度", "그라데이션 각도"},
     {"高级设置「渐变角度」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「漸變角度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Gradient angle”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「グラデーション角度」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「그라데이션 각도」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advCharSpacing", {"字距", "字距", "Character spacing", "文字間隔", "자간"},
     {"高级设置「字距」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「字距」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Character spacing”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「文字間隔」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「자간」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advParaSpacing", {"段距", "段距", "Paragraph spacing", "段落間隔", "단락 간격"},
     {"高级设置「段距」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「段距」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Paragraph spacing”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「段落間隔」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「단락 간격」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advMarginL", {"左边距", "左邊距", "Left margin", "左余白", "왼쪽 여백"},
     {"高级设置「左边距」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「左邊距」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Left margin”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「左余白」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「왼쪽 여백」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advMarginT", {"上边距", "上邊距", "Top margin", "上余白", "위 여백"},
     {"高级设置「上边距」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「上邊距」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Top margin”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「上余白」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「위 여백」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advMarginR", {"右边距", "右邊距", "Right margin", "右余白", "오른쪽 여백"},
     {"高级设置「右边距」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「右邊距」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Right margin”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「右余白」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「오른쪽 여백」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advMarginB", {"下边距", "下邊距", "Bottom margin", "下余白", "아래 여백"},
     {"高级设置「下边距」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「下邊距」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Bottom margin”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「下余白」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「아래 여백」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTextTransform", {"大小写转换", "大小寫轉換", "Case transform", "大文字小文字変換", "대소문자 변환"},
     {"高级设置「大小写转换」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「大小寫轉換」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Case transform”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「大文字小文字変換」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「대소문자 변환」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTitleSeparate", {"歌名页单独样式", "歌名頁單獨樣式", "Separate title style", "タイトル個別スタイル", "제목 별도 스타일"},
     {"高级设置「歌名页单独样式」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名頁單獨樣式」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Separate title style”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトル個別スタイル」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 별도 스타일」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTitleScale", {"歌名字号倍率", "歌名字號倍率", "Title size scale", "タイトルサイズ倍率", "제목 크기 배율"},
     {"高级设置「歌名字号倍率」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名字號倍率」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Title size scale”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトルサイズ倍率」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 크기 배율」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTitleFont", {"歌名字体", "歌名字體", "Title font", "タイトルフォント", "제목 글꼴"},
     {"高级设置「歌名字体」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名字體」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Title font”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトルフォント」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 글꼴」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTitleColor", {"歌名颜色", "歌名顏色", "Title color", "タイトル色", "제목 색상"},
     {"高级设置「歌名颜色」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名顏色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Title color”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトル色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 색상」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTitleBold", {"歌名粗体", "歌名粗體", "Title bold", "タイトル太字", "제목 굵게"},
     {"高级设置「歌名粗体」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名粗體」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Title bold”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトル太字」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 굵게」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTitleItalic", {"歌名斜体", "歌名斜體", "Title italic", "タイトル斜体", "제목 기울임"},
     {"高级设置「歌名斜体」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名斜體」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Title italic”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトル斜体」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 기울임」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapeKind", {"背景形状", "背景形狀", "Background shape", "背景図形", "배경 도형"},
     {"高级设置「背景形状」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「背景形狀」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Background shape”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「背景図形」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「배경 도형」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapeFill", {"形状填充色", "形狀填充色", "Shape fill", "図形塗り色", "도형 채우기색"},
     {"高级设置「形状填充色」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「形狀填充色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shape fill”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「図形塗り色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「도형 채우기색」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapeAlpha", {"形状不透明度", "形狀不透明度", "Shape opacity", "図形不透明度", "도형 불투명도"},
     {"高级设置「形状不透明度」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「形狀不透明度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shape opacity”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「図形不透明度」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「도형 불투명도」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapeStrokeOn", {"形状描边", "形狀描邊", "Shape stroke", "図形縁取り", "도형 윤곽선"},
     {"高级设置「形状描边」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「形狀描邊」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shape stroke”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「図形縁取り」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「도형 윤곽선」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapeStrokeW", {"形状描边宽", "形狀描邊寬", "Shape stroke width", "図形縁取り幅", "도형 윤곽선 너비"},
     {"高级设置「形状描边宽」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「形狀描邊寬」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shape stroke width”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「図形縁取り幅」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「도형 윤곽선 너비」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapeStrokeColor", {"形状描边色", "形狀描邊色", "Shape stroke color", "図形縁取り色", "도형 윤곽선 색상"},
     {"高级设置「形状描边色」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「形狀描邊色」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shape stroke color”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「図形縁取り色」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「도형 윤곽선 색상」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapeStyle", {"形状线型", "形狀線型", "Shape line style", "図形線種", "도형 선 스타일"},
     {"高级设置「形状线型」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「形狀線型」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shape line style”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「図形線種」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「도형 선 스타일」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advShapePos", {"形状位置", "形狀位置", "Shape position", "図形位置", "도형 위치"},
     {"高级设置「形状位置」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「形狀位置」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Shape position”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「図形位置」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「도형 위치」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advRevealMode", {"逐行显示", "逐行顯示", "Reveal mode", "行表示モード", "줄 표시 모드"},
     {"高级设置「逐行显示」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「逐行顯示」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Reveal mode”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「行表示モード」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「줄 표시 모드」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advNextLine", {"页底下一句", "頁底下一句", "Next line at bottom", "下部に次の行", "하단 다음 줄"},
     {"高级设置「页底下一句」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「頁底下一句」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Next line at bottom”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「下部に次の行」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「하단 다음 줄」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advLabelColors", {"段落名颜色表", "段落名顏色表", "Label colors", "ラベル色表", "라벨 색상표"},
     {"高级设置「段落名颜色表」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「段落名顏色表」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Label colors”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「ラベル色表」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「라벨 색상표」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advLabelHotKeys", {"段落名快捷键表", "段落名快捷鍵表", "Label hotkeys", "ラベルショートカット表", "라벨 단축키표"},
     {"高级设置「段落名快捷键表」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「段落名快捷鍵表」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Label hotkeys”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「ラベルショートカット表」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「라벨 단축키표」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTransition", {"歌名页转场", "歌名頁轉場", "Title transition", "タイトル遷移", "제목 전환"},
     {"高级设置「歌名页转场」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名頁轉場」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Title transition”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトル遷移」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 전환」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTransitionDur", {"转场时长", "轉場時長", "Transition duration", "遷移時間", "전환 시간"},
     {"高级设置「转场时长」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「轉場時長」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Transition duration”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「遷移時間」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「전환 시간」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advTitleMedia", {"歌名页媒体路径", "歌名頁媒體路徑", "Title media path", "タイトルメディアパス", "제목 미디어 경로"},
     {"高级设置「歌名页媒体路径」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「歌名頁媒體路徑」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Title media path”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「タイトルメディアパス」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「제목 미디어 경로」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advScrollerOn", {"滚动文本", "捲動文字", "Scrolling text", "スクロール文字", "스크롤 텍스트"},
     {"高级设置「滚动文本」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「捲動文字」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Scrolling text”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「スクロール文字」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「스크롤 텍스트」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advScrollerRate", {"滚动速度", "捲動速度", "Scroll rate", "スクロール速度", "스크롤 속도"},
     {"高级设置「滚动速度」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「捲動速度」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Scroll rate”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「スクロール速度」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「스크롤 속도」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advArrangementOn", {"写出编排", "寫出編排", "Write arrangement", "アレンジメント書き出し", "편곡 쓰기"},
     {"导出 .pro 时写出编排（Arrangement，分组播放顺序）。关掉则不写编排与选中编排。点保存后生效。",
      "匯出 .pro 時寫出編排（Arrangement，分組播放順序）。關掉則不寫編排與選中編排。點儲存後生效。",
      "Write arrangements (group play order) into the .pro export. Off writes neither arrangements nor the selection. Applies after Save.",
      ".pro 書き出し時にアレンジメント（グループ再生順）を書きます。オフでは書きません。保存後に反映。",
      ".pro 내보낼 때 편곡(그룹 재생 순서)을 씁니다. 끄면 쓰지 않습니다. 저장 후 적용."}},
    {"advArrangements", {"编排列表", "編排清單", "Arrangements", "アレンジメント一覧", "편곡 목록"},
     {"每行一个编排：名称=分组1,分组2（分组名须与段落名一致）。留空用默认 Master 全分组。点保存后生效。",
      "每行一個編排：名稱=分組1,分組2（分組名須與段落名一致）。留空用預設 Master 全分組。點儲存後生效。",
      "One arrangement per line: Name=Group1,Group2 (group names must match section names). Empty uses default Master with all groups. Applies after Save.",
      "1行に1つ：名前=グループ1,グループ2（グループ名は段落名と一致）。空欄は既定 Master。保存後に反映。",
      "한 줄에 하나: 이름=그룹1,그룹2(그룹명은 단락명과 일치). 비우면 기본 Master. 저장 후 적용."}},
    {"advSelectedArrangement", {"选中编排", "選中編排", "Selected arrangement", "選択中アレンジメント", "선택된 편곡"},
     {"导出时默认选中的编排名，须与编排列表中的名称一致；留空选第一个。点保存后生效。",
      "匯出時預設選中的編排名，須與編排清單中的名稱一致；留空選第一個。點儲存後生效。",
      "Arrangement selected by default on export; must match a name in the list. Empty selects the first. Applies after Save.",
      "書き出し時に既定で選択される名前。一覧の名前と一致させる。空欄は先頭。保存後に反映。",
      "내보낼 때 기본 선택되는 편곡 이름. 목록의 이름과 일치해야 합니다. 비우면 첫 번째. 저장 후 적용."}},
    {"advTimelineOn", {"写出时间线", "寫出時間線", "Write timeline", "タイムライン書き出し", "타임라인 쓰기"},
     {"导出 .pro 时写出时间线（Timeline）。关掉则不写时长/触发点/循环/时间码。点保存后生效。",
      "匯出 .pro 時寫出時間線（Timeline）。關掉則不寫時長/觸發點/循環/時間碼。點儲存後生效。",
      "Write the timeline into the .pro export. Off writes no duration, cues, loop or timecode. Applies after Save.",
      ".pro 書き出し時にタイムラインを書きます。オフでは書きません。保存後に反映。",
      ".pro 내보낼 때 타임라인을 씁니다. 끄면 쓰지 않습니다. 저장 후 적용."}},
    {"advTimelineDuration", {"时间线时长", "時間線時長", "Timeline duration", "タイムライン長さ", "타임라인 길이"},
     {"时间线总时长（秒），默认 300 与真实样件一致；填 0 不写该字段。点保存后生效。",
      "時間線總時長（秒），預設 300 與真實樣件一致；填 0 不寫該欄位。點儲存後生效。",
      "Total timeline duration in seconds; default 300 matches real samples. 0 omits the field. Applies after Save.",
      "タイムライン総時間（秒）。既定 300 は実サンプルと一致。0 で省略。保存後に反映。",
      "타임라인 총 길이(초). 기본 300은 실제 샘플과 일치. 0이면 생략. 저장 후 적용."}},
    {"advTimelineLoop", {"时间线循环", "時間線循環", "Timeline loop", "タイムラインループ", "타임라인 반복"},
     {"时间线播放到结尾后循环。点保存后生效。",
      "時間線播放到結尾後循環。點儲存後生效。",
      "Loop the timeline at the end. Applies after Save.",
      "タイムライン終了後にループします。保存後に反映。",
      "타임라인이 끝나면 반복합니다. 저장 후 적용."}},
    {"advTimelineTimecode", {"启用时间码", "啟用時間碼", "Enable timecode", "タイムコード有効", "타임코드 사용"},
     {"时间线跟随外部时间码触发。点保存后生效。",
      "時間線跟隨外部時間碼觸發。點儲存後生效。",
      "Drive the timeline from external timecode. Applies after Save.",
      "外部タイムコードでタイムラインを駆動します。保存後に反映。",
      "외부 타임코드로 타임라인을 구동합니다. 저장 후 적용."}},
    {"advTimelineOffset", {"时间码偏移", "時間碼偏移", "Timecode offset", "タイムコードオフセット", "타임코드 오프셋"},
     {"时间码偏移（秒），可为负。点保存后生效。",
      "時間碼偏移（秒），可為負。點儲存後生效。",
      "Timecode offset in seconds; may be negative. Applies after Save.",
      "タイムコードオフセット（秒）。負も可。保存後に反映。",
      "타임코드 오프셋(초). 음수 가능. 저장 후 적용."}},
    {"advTimelineCues", {"时间线触发点", "時間線觸發點", "Timeline cues", "タイムラインキュー", "타임라인 큐"},
     {"每行一个触发点：秒,页序,名称。页序从 1 数、含歌名页；到时自动跳到该页。点保存后生效。",
      "每行一個觸發點：秒,頁序,名稱。頁序從 1 數、含歌名頁；到時自動跳到該頁。點儲存後生效。",
      "One cue per line: seconds,page,name. Pages count from 1 including the title slide; playback jumps there at that time. Applies after Save.",
      "1行に1キュー：秒,ページ,名前。ページはタイトル含め1から。その時刻に自動で移動。保存後に反映。",
      "한 줄에 하나: 초,페이지,이름. 페이지는 제목 포함 1부터. 해당 시간에 자동 이동. 저장 후 적용."}},
    {"advCcliAuthor", {"CCLI 作者", "CCLI 作者", "CCLI author", "CCLI 作者", "CCLI 저자"},
     {"高级设置「CCLI 作者」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「CCLI 作者」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “CCLI author”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「CCLI 作者」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「CCLI 저자」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advCcliArtist", {"CCLI 艺人", "CCLI 藝人", "CCLI artist", "CCLI アーティスト", "CCLI 아티스트"},
     {"高级设置「CCLI 艺人」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「CCLI 藝人」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “CCLI artist”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「CCLI アーティスト」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「CCLI 아티스트」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advCcliTitle", {"CCLI 歌名", "CCLI 歌名", "CCLI title", "CCLI 曲名", "CCLI 제목"},
     {"高级设置「CCLI 歌名」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「CCLI 歌名」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “CCLI title”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「CCLI 曲名」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「CCLI 제목」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advCcliPublisher", {"CCLI 出版方", "CCLI 出版方", "CCLI publisher", "CCLI 出版社", "CCLI 출판사"},
     {"高级设置「CCLI 出版方」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「CCLI 出版方」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “CCLI publisher”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「CCLI 出版社」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「CCLI 출판사」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advCcliYear", {"CCLI 年份", "CCLI 年份", "CCLI year", "CCLI 年", "CCLI 연도"},
     {"高级设置「CCLI 年份」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「CCLI 年份」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “CCLI year”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「CCLI 年」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「CCLI 연도」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advCcliNumber", {"CCLI 编号", "CCLI 編號", "CCLI number", "CCLI 番号", "CCLI 번호"},
     {"高级设置「CCLI 编号」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「CCLI 編號」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “CCLI number”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「CCLI 番号」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「CCLI 번호」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"advCancel", {"取消高级设置", "取消進階設定", "Cancel advanced settings", "詳細設定取消", "고급 설정 취소"},
     {"高级设置「取消高级设置」：改动点「保存高级设置」后才应用到预览与导出，取消不保存。颜色填 #rrggbb，数值按画布比例缩放。",
      "在此調整「取消進階設定」；對話框控件按保存才生效，頁面控件即時生效，取消或關閉不儲存未保存改動。",
      "Advanced setting “Cancel advanced settings”: applied to preview/export only after Save; Cancel discards. Colors are #rrggbb; values scale with the canvas.",
      "「詳細設定取消」を調整します。ダイアログは保存で反映、画面内は即時反映。取消・閉じるでは未保存分は破棄されます。",
      "「고급 설정 취소」 조정. 대화상자는 저장 시, 페이지 컨트롤은 즉시 적용되며 취소·닫기 시 저장 안 된 변경은 버려집니다."}},
    {"presetSave", {"保存当前为预设", "保存目前為預設", "Save as preset", "プリセット保存", "프리셋으로 저장"},
     {"把当前全部设置存为命名预设，之后一键应用。", "把目前全部設定存為命名預設，之後一鍵套用。", "Save all current settings as a named preset to apply later.", "現在の設定を名前付きプリセットとして保存します。", "현재 설정을 이름 있는 프리셋으로 저장합니다."}},
    {"presetApply", {"应用所选预设", "套用所選預設", "Apply preset", "プリセット適用", "프리셋 적용"},
     {"把选中预设的设置应用到当前界面与导出。", "把選中預設的設定套用到目前介面與匯出。", "Apply the selected preset to the UI and exports.", "選択したプリセットを設定に適用します。", "선택한 프리셋을 설정에 적용합니다."}},
    {"presetDelete", {"删除所选预设", "刪除所選預設", "Delete preset", "プリセット削除", "프리셋 삭제"},
     {"删除选中预设，删除前会确认，不能撤销。", "刪除選中預設，刪除前會確認，不能復原。", "Delete the selected preset; confirms first, cannot be undone.", "選択したプリセットを削除します。確認あり、元に戻せません。", "선택한 프리셋을 삭제합니다. 확인 후 삭제되며 되돌릴 수 없습니다."}},
    {"presetNewSong", {"设为新歌默认", "設為新歌預設", "Default for new songs", "新規曲の既定", "새 곡 기본값"},
     {"新歌时自动套用这个预设。", "新歌時自動套用這個預設。", "Apply this preset automatically for new songs.", "新規曲でこのプリセットを自動適用します。", "새 곡에서 이 프리셋을 자동 적용합니다."}},
    {"zoomPrev", {"放大查看上一页", "放大查看上一頁", "Zoom previous page", "拡大で前のページ", "확대 이전 페이지"},
     {"放大查看上一页；第一页时禁用。", "放大查看上一頁；第一頁時停用。", "Zoom the previous page; disabled on the first page.", "前のページを拡大表示。最初のページでは無効。", "이전 페이지를 확대합니다. 첫 페이지에서는 비활성."}},
    {"zoomNext", {"放大查看下一页", "放大查看下一頁", "Zoom next page", "拡大で次のページ", "확대 다음 페이지"},
     {"放大查看下一页；最后一页时禁用。", "放大查看下一頁；最後一頁時停用。", "Zoom the next page; disabled on the last page.", "次のページを拡大表示。最後のページでは無効。", "다음 페이지를 확대합니다. 마지막 페이지에서는 비활성."}},
    // ---- ❓残留补测（2026-12-21 逐控件审计补齐）----
    {"labelBgSwatchHexEdit", {"其他标签背景色值", "其他標籤背景色值", "Other label background hex", "その他ラベル背景色コード", "기타 라벨 배경 색상 코드"},
     {"直接输入未知段落标签背景色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。",
      "直接輸入段落標籤背景色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。分組色優先於統一背景。",
      "Type the section-label background as #rrggbb; synced with the swatch. Invalid values get a red border and are ignored. Per-section colors take priority.",
      "段落ラベル背景色を #rrggbb で直接入力。左の色見本と同期し、不正な値は赤枠で無効。グループ色が優先されます。",
      "단락 라벨 배경색을 #rrggbb로 직접 입력. 왼쪽 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 무시됩니다. 그룹 색상이 우선합니다."}},
    {"labelTextSwatchHexEdit", {"标签文字色值", "標籤文字色值", "Label text hex", "ラベル文字色コード", "라벨 글자 색상 코드"},
     {"直接输入段落标签文字颜色的 #rrggbb 色值，与左侧色块同步；非法色值红框提示且不生效。",
      "直接輸入段落標籤文字顏色的 #rrggbb 色值，與左側色塊同步；非法色值紅框提示且不生效。",
      "Type the section-label text color as #rrggbb; synced with the swatch. Invalid values get a red border and are ignored.",
      "段落ラベル文字色を #rrggbb で直接入力。左の色見本と同期し、不正な値は赤枠で無効です。",
      "단락 라벨 글자색을 #rrggbb로 직접 입력. 왼쪽 색상 칩과 동기화되며 잘못된 값은 빨간 테두리로 무시됩니다."}},
    {"canvasPreset0", {"画布 1280 × 720", "畫布 1280 × 720", "Canvas 1280 × 720", "キャンバス 1280 × 720", "캔버스 1280 × 720"},
     {"输出屏幕为 1280×720 时选此预设。歌词字号以 720 高为基准（默认 100 号口径），装饰随整首最长行缩放。",
      "輸出螢幕為 1280×720 時選此預設。歌詞字號以 720 高為基準，裝飾隨整首最長行縮放。",
      "For a 1280×720 output screen. Lyric size is based on 720 height; decoration scales with the longest line.",
      "1280×720 の出力画面用。歌詞サイズは高さ720基準、装飾は最長行に合わせて拡大縮小。",
      "1280×720 출력 화면용. 가사 크기는 높이 720 기준이며 장식은 최장 행에 맞춰 조정됩니다."}},
    {"canvasPreset1", {"画布 1920 × 1080", "畫布 1920 × 1080", "Canvas 1920 × 1080", "キャンバス 1920 × 1080", "캔버스 1920 × 1080"},
     {"输出屏幕为 1920×1080 时选此预设。字号按高度比例自动放大（720 高 100 号对应 1080 高 150 号）。",
      "輸出螢幕為 1920×1080 時選此預設。字號按高度比例自動放大（720 高 100 號對應 1080 高 150 號）。",
      "For a 1920×1080 output screen. Font size scales by height (100 at 720 → 150 at 1080).",
      "1920×1080 の出力画面用。フォントは高さ比で拡大（720で100 → 1080で150）。",
      "1920×1080 출력 화면용. 글자 크기는 높이 비율로 확대됩니다(720에서 100 → 1080에서 150)."}},
    {"canvasPreset2", {"画布 2560 × 1440", "畫布 2560 × 1440", "Canvas 2560 × 1440", "キャンバス 2560 × 1440", "캔버스 2560 × 1440"},
     {"输出屏幕为 2560×1440 时选此预设。字号与装饰按高度比例自动缩放，版式与预览一致。",
      "輸出螢幕為 2560×1440 時選此預設。字號與裝飾按高度比例自動縮放，版式與預覽一致。",
      "For a 2560×1440 output screen. Font and decoration scale by height, matching the preview.",
      "2560×1440 の出力画面用。フォントと装飾は高さ比で拡大縮小し、プレビュー通りになります。",
      "2560×1440 출력 화면용. 글자와 장식이 높이 비율로 조정되어 미리보기와 같습니다."}},
    {"canvasPreset3", {"画布 3840 × 2160", "畫布 3840 × 2160", "Canvas 3840 × 2160", "キャンバス 3840 × 2160", "캔버스 3840 × 2160"},
     {"输出屏幕为 3840×2160（4K）时选此预设。字号与装饰按高度比例自动缩放，导出文件体积不变。",
      "輸出螢幕為 3840×2160（4K）時選此預設。字號與裝飾按高度比例自動縮放，匯出檔案體積不變。",
      "For a 3840×2160 (4K) output screen. Font and decoration scale by height; export file size is unchanged.",
      "3840×2160（4K）の出力画面用。フォントと装飾は高さ比で拡大縮小、書き出し容量は不変。",
      "3840×2160(4K) 출력 화면용. 글자와 장식이 높이 비율로 조정되며 내보내기 파일 크기는 변하지 않습니다."}},
    {"canvasPreset4", {"画布 1024 × 768 (4:3)", "畫布 1024 × 768 (4:3)", "Canvas 1024 × 768 (4:3)", "キャンバス 1024 × 768 (4:3)", "캔버스 1024 × 768 (4:3)"},
     {"输出为 4:3 老投影/屏幕（1024×768）时选此预设。画布更窄，长行会自动缩字号整块入画，不溢出。",
      "輸出為 4:3 老投影/螢幕（1024×768）時選此預設。畫布更窄，長行會自動縮字號整塊入畫，不溢出。",
      "For a 4:3 projector/screen (1024×768). The narrower canvas auto-shrinks long lines so the whole block fits without overflow.",
      "4:3 の旧プロジェクター/画面（1024×768）用。狭いキャンバスでも長行は自動縮小して全体が収まります。",
      "4:3 구형 프로젝터/화면(1024×768)용. 좁은 캔버스에서도 긴 행은 자동 축소되어 전체가 넘치지 않습니다."}},
    {"enzonicUsageCloseBtn", {"关闭", "關閉", "Close", "閉じる", "닫기"},
     {"关闭备用线路用量对话框，不影响正在进行的搜索或下载。",
      "關閉備用線路用量對話框，不影響正在進行的搜尋或下載。",
      "Close the backup-route usage dialog; ongoing search or downloads are unaffected.",
      "予備回線の使用量ダイアログを閉じます。進行中の検索やダウンロードには影響しません。",
      "백업 회선 사용량 대화상자를 닫습니다. 진행 중인 검색이나 다운로드에는 영향이 없습니다."}},
    {"presentCancel", {"取消演示", "取消演示", "Cancel presentation", "プレゼン取消", "프레젠테이션 취소"},
     {"不打开演示窗，回到主界面；当前分页与设置不变。",
      "不開啟演示窗，回到主介面；目前分頁與設定不變。",
      "Do not open the presentation window; paging and settings stay unchanged.",
      "プレゼンウィンドウを開かずに戻ります。ページ分割と設定は変わりません。",
      "프레젠테이션 창을 열지 않고 돌아갑니다. 페이지 나누기와 설정은 그대로입니다."}},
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
  // 批4集成性能：274 条注册表哈希索引（❓ 安装/菜单说明热点）。
  static const QHash<QString, const Entry*> kIndex = [] {
    QHash<QString, const Entry*> m;
    for (const Entry& e : kEntries) m.insert(QLatin1String(e.key), &e);
    return m;
  }();
  return kIndex.value(key, nullptr);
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

// ❓ 明暗色（批4集成对比度）：浅色档深粉、深色档浅粉，均 AA。
bool& helpDarkFlag() { static bool dark = false; return dark; }
class HelpButton;
std::vector<QPointer<HelpButton>>& helpButtonRegistry() {
  static std::vector<QPointer<HelpButton>> reg;
  return reg;
}

// ❓ 按钮：悬浮显示、离开收起、点击钉住/再点收起。
class HelpButton : public QToolButton {
 public:
  void applyAccentColor() {
    setStyleSheet(QStringLiteral(
        "QToolButton{font-size:11px;font-weight:bold;color:%1;"
        "background:transparent;border:none;padding:0;margin:0;}")
        .arg(helpDarkFlag() ? QStringLiteral("#ff9eb8")
                            : QStringLiteral("#c2255c")));
  }
 public:
  HelpButton(const QString& key, LangGetter lang, QWidget* parent)
      : QToolButton(parent), key_(key), lang_(std::move(lang)) {
    setObjectName(QStringLiteral("helpTip_") + key);
    setText(QStringLiteral("❓"));
    // 无 emoji 字体的环境 ❓ 会退化为普通 ?，加粗+强调色保证可辨认。
    // padding/margin 必须清零：整窗 QToolButton 规则带 padding 4px 8px
    // 时，16 宽固定尺寸的内容区被挤没、❓ 不可见（批2-D 玻璃推广
    // 后截图实证，批2收口修复）。
    applyAccentColor();
    setAutoRaise(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    // ❓ 固定小尺寸且策略 Fixed：只占自身 16 宽，不挤压目标控件，
    // 也不被包装行拉伸/压缩（审计 B31）。
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setFixedSize(16, 24);
    const QString code = lang_ ? lang_() : QStringLiteral("zh-CN");
    setAccessibleName(titleFor(key_, code));
    setAccessibleDescription(bodyFor(key_, code));
    helpButtonRegistry().push_back(this);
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

bool isNavCapsule(const QWidget* w) {
  const QString name = w->objectName();
  return name.size() == 4 && name.startsWith(QStringLiteral("nav")) &&
         name.at(3).isDigit();
}

// 包装前修正目标控件尺寸策略（审计 B31 根因修复）：
// 旧实现给按钮 setMinimumWidth(0) + 水平策略 Ignored，再以
// stretch=0 入包装行、其后加 stretch——Ignored 使 sizeHint 被
// 忽略、最小宽为 0，按钮被压成零宽不可见，只剩一排 ❓。
// 新口径：按钮水平策略恢复 Minimum（sizeHint 即最小宽，布局
// 不得压到 sizeHint 以下），不清显式 minimumWidth（长文案控件
// 的 keepMinWidth 最小宽原样保留，无需例外分支），不留零宽
// 上限；本就 Expanding/MinimumExpanding/Fixed 的按钮（如导航
// 胶囊 Expanding、由 fitNavText 缩字号适配）保持原策略。
// 非按钮控件只把 Ignored 纠回 Preferred，其余策略不动。
void prepareWrappedTarget(QWidget* target) {
  auto pol = target->sizePolicy();
  if (qobject_cast<QAbstractButton*>(target) && !isNavCapsule(target)) {
    const auto hpol = pol.horizontalPolicy();
    if (hpol != QSizePolicy::Expanding &&
        hpol != QSizePolicy::MinimumExpanding &&
        hpol != QSizePolicy::Fixed)
      pol.setHorizontalPolicy(QSizePolicy::Minimum);
    target->setSizePolicy(pol);
    if (target->maximumWidth() == 0)
      target->setMaximumWidth(QWIDGETSIZE_MAX);
  } else if (pol.horizontalPolicy() == QSizePolicy::Ignored) {
    pol.setHorizontalPolicy(QSizePolicy::Preferred);
    target->setSizePolicy(pol);
  }
}

// 包装行布局：只有本就拉伸的控件占满行宽（stretch=1，❓ 在行尾）；
// 其余控件按自身 sizeHint 宽（Minimum 策略保证不被压小），❓ 固定
// 16 宽紧跟其后，剩余空间由尾部 stretch 吸收——❓ 不挤压目标，
// 目标也不被行尾空白拉长。包装本身的 sizePolicy 由调用方按修正后
// 的目标策略设置，使父布局给包装的最小宽 = 目标最小宽 + 2 + 16。
void fillWrapRow(QHBoxLayout* row, QWidget* target, QWidget* helpBtn) {
  prepareWrappedTarget(target);
  const auto hpol = target->sizePolicy().horizontalPolicy();
  const bool expand = hpol == QSizePolicy::Expanding ||
                      hpol == QSizePolicy::MinimumExpanding;
  row->addWidget(target, expand ? 1 : 0);
  row->addWidget(helpBtn, 0, Qt::AlignVCenter);
  if (!expand) row->addStretch();
}

QWidget* wrapWithHelp(QWidget* target, const QString& key,
                      const LangGetter& lang) {
  auto* wrapper = new QWidget(target->parentWidget());
  wrapper->setObjectName(QStringLiteral("helpTipWrap_") + key);
  auto* row = new QHBoxLayout(wrapper);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(2);
  fillWrapRow(row, target, new HelpButton(key, lang, wrapper));
  wrapper->setSizePolicy(target->sizePolicy());
  if (target->minimumHeight() > 0)
    wrapper->setMinimumHeight(target->minimumHeight());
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

QString menuTipFor(const QString& actionName, const QString& langCode) {
  // 菜单动作 -> ❓ 注册表 key（同功能控件正文，五语随语言刷新）。
  static const struct { const char* action; const char* key; } kMap[] = {
      {"menuImport", "importFile"}, {"menuImportPro", "importFile"},
      {"menuImportProTheme", "themeList"}, {"menuOcrPacks", "ocrPackList"},
      {"menuOcrEngine", "ocrEngineCombo"}, {"menuExportTxt", "exportBarTxt"},
      {"menuExportPro", "exportBarPro"}, {"menuExportPptx", "exportBarPptx"},
      {"menuExportProTheme", "exportBarProTheme"},
      {"menuExportProBundle", "exportBarProTheme"},
      {"menuPrint", "pagePreview"}, {"menuQuit", "dialogClose"},
      {"menuNewClear", "clearInput"}, {"menuRunPipeline", "runPipeline"},
      {"menuClean", "cleanBtn"}, {"menuSheet", "sheetBtn"},
      {"menuOrganize", "organizeBtn"}, {"menuCopyPaged", "exportBarCopy"},
      {"menuSaveLibrary", "saveToLibrary"}, {"menuSemantic", "semanticBtn"},
      {"menuGithubSync", "githubSyncBtn"},
      {"menuCentralLibrary", "centralLibraryBtn"},
      {"menuAdvanced", "advOk"}, {"menuPresets", "presetList"},
      {"menuDemo", "lyricInput"}, {"menuToSimp", "toSimp"},
      {"menuToTrad", "toTrad"}, {"menuPinyinToggle", "pinyinCheck"},
      {"menuToneToggle", "toneCheck"}, {"menuEnglishToggle", "englishCheck"},
      {"menuTranslatePage", "nav6"}, {"menuUndo", "findEdit"},
      {"menuRedo", "findEdit"}, {"menuCut", "lyricInput"},
      {"menuCopy", "lyricInput"}, {"menuPaste", "fromClipboard"},
      {"menuSelectAll", "lyricInput"}, {"menuFind", "findEdit"},
      {"menuReplace", "replaceEdit"}, {"menuZoomIn", "previewZoom"},
      {"menuZoomOut", "previewZoom"}, {"menuZoomReset", "previewZoom"},
      {"menuPresent", "presentStart"}, {"menuBgVideo", "previewBgBtn"},
      {"menuBgVideoToggle", "previewBgBtn"},
      {"menuBgVideoClear", "previewBgClearBtn"},
      {"menuPrevPage", "prevPage"}, {"menuNextPage", "nextPage"},
      {"menuFullScreen", "nav7"}, {"menuUsage", "topUsage"},
      {"menuRunLog", "topUsage"}, {"feedbackAction", "topFeedback"},
      {"menuFeedbackList", "feedbackList"},
      {"checkUpdateAction", "topUsage"}, {"menuDownloadUpdate", "topUsage"},
      {"menuEnzonicUsage", "enzonicUsageRefreshBtn"},
      {"menuAbout", "topUsage"},
  };
  for (const auto& m : kMap)
    if (actionName == QLatin1String(m.action))
      return bodyFor(QString::fromUtf8(m.key), langCode);
  return QString();
}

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
  // 整窗打磨（mainwindow 构造）在本函数之前执行并覆盖了各页尺寸
  // 设计（审计 E03）；包装前先回补宽度上限/最小高/嵌套边距，
  // 否则包装行拿到的目标尺寸口径本身就是错的。对话框子树未经
  // 打磨时回补只收紧、不放宽，同样安全。重复调用幂等。
  uistyle::repairControlSizing(root);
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
    auto* box = qobject_cast<QBoxLayout*>(layout);
    const int stretch = box ? box->stretch(box->indexOf(target)) : 0;
    auto* row = new QHBoxLayout(wrapper);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    if (QLayoutItem* old = layout->replaceWidget(target, wrapper)) {
      delete old;
      if (box) box->setStretch(box->indexOf(wrapper), stretch);
      // 按钮恢复 Minimum 策略/正常 sizeHint，❓ 紧跟不挤压（B31）；
      // 包装策略按修正后的目标策略，父布局据此给足最小宽。
      fillWrapRow(row, target, new HelpButton(key, langCode, wrapper));
      wrapper->setSizePolicy(target->sizePolicy());
      // 保留目标最小高：否则滚动页压缩包装层、目标溢出分组框
      // （校对歌词框 minH 180 被压到 48，批2收口截图实证）。
      if (target->minimumHeight() > 0)
        wrapper->setMinimumHeight(target->minimumHeight());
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

void setDarkTheme(bool dark) {
  if (helpDarkFlag() == dark) return;
  helpDarkFlag() = dark;
  auto& reg = helpButtonRegistry();
  reg.erase(std::remove_if(reg.begin(), reg.end(),
                           [](const QPointer<HelpButton>& p) {
                             return p.isNull();
                           }),
            reg.end());
  for (auto& p : reg) p->applyAccentColor();
}

int installedCount(const QWidget* root) {
  if (!root) return 0;
  int n = 0;
  for (const QToolButton* b : root->findChildren<QToolButton*>())
    if (b->objectName().startsWith(QStringLiteral("helpTip_"))) ++n;
  return n;
}

QStringList wrappedWidthViolations(const QWidget* root) {
  QStringList violations;
  if (!root) return violations;
  for (const QWidget* wrapper : root->findChildren<QWidget*>()) {
    if (!wrapper->objectName().startsWith(QStringLiteral("helpTipWrap_")))
      continue;
    const QWidget* target = nullptr;
    const QWidget* helpBtn = nullptr;
    for (const QObject* obj : wrapper->children()) {
      const auto* child = qobject_cast<const QWidget*>(obj);
      if (!child) continue;
      if (child->objectName().startsWith(QStringLiteral("helpTip_")))
        helpBtn = child;
      else if (!target)
        target = child;
    }
    const QString key = wrapper->objectName().mid(12);
    if (!target || !helpBtn) {
      violations << QStringLiteral("%1 wrapper missing target/help button")
                        .arg(key);
      continue;
    }
    if (helpBtn->minimumWidth() != 16 || helpBtn->maximumWidth() != 16)
      violations << QStringLiteral("%1 help button width %2..%3 != 16")
                        .arg(key)
                        .arg(helpBtn->minimumWidth())
                        .arg(helpBtn->maximumWidth());
    const bool isButton =
        qobject_cast<const QAbstractButton*>(target) != nullptr;
    if (isButton && !isNavCapsule(target)) {
      const auto hpol = target->sizePolicy().horizontalPolicy();
      if (hpol != QSizePolicy::Minimum &&
          hpol != QSizePolicy::MinimumExpanding &&
          hpol != QSizePolicy::Expanding && hpol != QSizePolicy::Fixed)
        violations << QStringLiteral(
                          "%1 button horizontal policy %2 (want Minimum, "
                          "Ignored/Preferred squeezes to zero width)")
                          .arg(key)
                          .arg(int(hpol));
      if (target->maximumWidth() == 0)
        violations << QStringLiteral("%1 button maximumWidth is 0").arg(key);
      // 包装最小宽须装下目标（sizeHint，拉伸/固定型用
      // minimumSizeHint）+ 间距 2 + ❓ 16。
      const bool flexible = hpol == QSizePolicy::Expanding ||
                            hpol == QSizePolicy::MinimumExpanding ||
                            hpol == QSizePolicy::Fixed;
      const int need = (flexible ? target->minimumSizeHint().width()
                                 : target->sizeHint().width()) +
                       2 + 16;
      if (wrapper->minimumSizeHint().width() < need)
        violations << QStringLiteral(
                          "%1 wrapper minimumSizeHint width %2 < need %3")
                          .arg(key)
                          .arg(wrapper->minimumSizeHint().width())
                          .arg(need);
    }
    // 实际宽度：仅可见且已布局时判定（隐藏页/未显示对话框不算）。
    if (root->isVisible() && target->isVisible()) {
      if (target->width() == 0)
        violations << QStringLiteral("%1 target width is 0 (invisible)")
                          .arg(key);
      else if (isButton && !isNavCapsule(target) &&
               target->width() < target->minimumSizeHint().width())
        violations << QStringLiteral(
                          "%1 button width %2 < minimumSizeHint %3")
                          .arg(key)
                          .arg(target->width())
                          .arg(target->minimumSizeHint().width());
    }
  }
  return violations;
}

}  // namespace helptip
