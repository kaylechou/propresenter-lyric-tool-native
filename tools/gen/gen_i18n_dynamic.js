// i18n 收尾数据生成器（2026-12-16）：从 Electron 基线实读提取，生成
//   core/src/i18n_dynamic_data.inc  动态模板 336 条
//   core/src/i18n_extra_data.inc    文案表补入条目（运行时池 373 + 占位 13
//                                   + 界面主题名 5 + 静态/属性手工补译）
//   tests/i18n_dynamic_cases.inc    每条模板一例，期望值由 Electron 原函数算
// 用法：node tools/gen/gen_i18n_dynamic.js（在 qt-native 目录下）
// 覆盖扫描辅助：I18N_DUMP_RUNTIME=/tmp/runtime_ui.json node 本脚本，
// 再跑 python3 tools/gen/scan_static.py（见该文件头）。
// 基线：files/desktop-lyric-tool/app/index.html、app/theme-manager.js
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');
// 基线片段（数据表字面量/原函数）一律在 vm 沙箱里跑，不用 eval/new Function：
// 沙箱无 require/process/module 等宿主对象，codeGeneration 禁止片段内再
// eval/Function；进出沙箱的只有 JSON 字符串（原始类型，无宿主对象引用，
// 堵 constructor 逃逸），且带超时。片段仍是本仓库基线代码，此为纵深防御。
function runSandboxed(code, vars) {
  const ctx = vm.createContext(Object.create(null),
    { codeGeneration: { strings: false, wasm: false } });
  for (const [k, v] of Object.entries(vars || {})) {
    if (typeof v !== 'string') throw new Error('sandbox var must be string: ' + k);
    ctx[k] = v;
  }
  const out = vm.runInContext(code, ctx, { timeout: 5000 });
  if (typeof out !== 'string') throw new Error('sandbox must return JSON string');
  return JSON.parse(out);
}
// 原函数（fixb2Translate/trilnagTranslate*）沙箱版：表与参数以 JSON
// 字符串进、结果 JSON 字符串出，调用签名与原函数一致。
function sandboxedFn(tableName, table, fnSrc, fnName) {
  const tableJson = JSON.stringify(table);
  return (...args) => runSandboxed(
    'var ' + tableName + ' = JSON.parse(__table);\n' + fnSrc +
    '\nJSON.stringify(' + fnName + '(...JSON.parse(__args)));',
    { __table: tableJson, __args: JSON.stringify(args) });
}

const qtDir = path.resolve(__dirname, '..', '..');
const base = path.resolve(qtDir, '..');
const html = fs.readFileSync(
  path.join(base, 'files/desktop-lyric-tool/app/index.html'), 'utf8');
const lines = html.split('\n');
const LANGS = ['zh-CN', 'zh-TW', 'en', 'ja', 'ko'];

// ---- 提取工具：按行号定位 var 声明，括号配平取完整字面量后沙箱求值 ----
// （行号为 2026-12-16 基线实测；提取后有条数断言，基线漂移会直接报错。）
function extractVar(name, startLine) {
  let depth = 0, started = false, src = '';
  for (let i = startLine - 1; i < lines.length; i++) {
    src += lines[i] + '\n';
    // 跳过字符串内的括号
    let inStr = null;
    for (let j = 0; j < lines[i].length; j++) {
      const ch = lines[i][j];
      if (inStr) {
        if (ch === '\\') j++;
        else if (ch === inStr) inStr = null;
      } else if (ch === '"' || ch === "'") inStr = ch;
      else if (ch === '{' || ch === '[') { depth++; started = true; }
      else if (ch === '}' || ch === ']') depth--;
    }
    if (started && depth <= 0) break;
  }
  return runSandboxed(src + '\nJSON.stringify(' + name + ');');
}
function assertEq(actual, expected, what) {
  if (actual !== expected)
    throw new Error(what + ': got ' + actual + ', want ' + expected);
}

// ---- 1. FIXB2_TABLE 初表 296 + TITLEPAGE push 9 -------------------------
let FIXB2_TABLE = runSandboxed(
  lines[24724] + '\nJSON.stringify(FIXB2_TABLE);');
assertEq(FIXB2_TABLE.length, 296, 'FIXB2 initial');
FIXB2_TABLE = runSandboxed(
  'var FIXB2_TABLE = JSON.parse(__table);\n' +
  lines.slice(24841, 24852).join('\n') +  // FIXB2_TABLE.push(9 条)
  '\nJSON.stringify(FIXB2_TABLE);',
  { __table: JSON.stringify(FIXB2_TABLE) });
assertEq(FIXB2_TABLE.length, 305, 'FIXB2 runtime');
// Electron 原匹配/渲染函数（L24726-24756），生成测试期望值用
const fixb2Translate = sandboxedFn('FIXB2_TABLE', FIXB2_TABLE,
  lines.slice(24725, 24756).join('\n'), 'fixb2Translate');

// ---- 2. TRILANG_TOASTS 24 + TRILANG_LIVEPROG 7 --------------------------
const TRILANG_TOASTS = extractVar('TRILANG_TOASTS', 24235);
const TRILANG_LIVEPROG = extractVar('TRILANG_LIVEPROG', 24275);
assertEq(TRILANG_TOASTS.length, 24, 'TRILANG_TOASTS');
assertEq(TRILANG_LIVEPROG.length, 7, 'TRILANG_LIVEPROG');
const trilnagTranslateToast = sandboxedFn('TRILANG_TOASTS', TRILANG_TOASTS,
  lines.slice(24260, 24274).join('\n'), 'trilnagTranslateToast');
const trilnagTranslateLive = sandboxedFn('TRILANG_LIVEPROG', TRILANG_LIVEPROG,
  lines.slice(24283, 24298).join('\n'), 'trilnagTranslateLive');

// TRILANG 条目转统一段格式：s=[a] 或 [a,b]，译文按 {X} 切两段，
// suffixMatch=true（前缀+后缀，变量为中间整体，语义见 i18n_dynamic.hpp）。
function trilangToPattern(p) {
  const hasB = typeof p.b === 'string' && p.b !== '';
  const segs = { s: hasB ? [p.a, p.b] : [p.a] };
  for (const k of ['tw', 'en', 'ja', 'ko']) {
    const v = p[k === 'tw' ? 'zh-TW' : k];
    if (hasB) {
      const parts = v.split('{X}');
      assertEq(parts.length, 2, 'trilang {X} in ' + p.a + ' ' + k);
      segs[k] = parts;
    } else {
      segs[k] = [v];
    }
  }
  return { ...segs, t: 0, suffix: true };
}

// ---- 3. 运行时 UI_STRINGS 池 ---------------------------------------------
const pools = {
  UI_STRINGS: extractVar('UI_STRINGS', 18452),
  TRILANG_STRINGS: extractVar('TRILANG_STRINGS', 23554),
  TRILANG_GUIDE: extractVar('TRILANG_GUIDE', 23772),
  TRILANG_EXTRA: extractVar('TRILANG_EXTRA', 23892),
  TRILANG_PLACEHOLDERS: extractVar('TRILANG_PLACEHOLDERS', 23901),
  TITLEPAGE_STRINGS: extractVar('TITLEPAGE_STRINGS', 24821),
  NETPOLL_DICT: extractVar('NETPOLL_DICT', 27420),
};
assertEq(Object.keys(pools.UI_STRINGS).length, 845, 'UI_STRINGS');
assertEq(Object.keys(pools.TRILANG_STRINGS).length, 215, 'TRILANG_STRINGS');
assertEq(Object.keys(pools.TRILANG_GUIDE).length, 116, 'TRILANG_GUIDE');
assertEq(Object.keys(pools.TRILANG_EXTRA).length, 7, 'TRILANG_EXTRA');
assertEq(Object.keys(pools.TRILANG_PLACEHOLDERS).length, 13, 'PLACEHOLDERS');
assertEq(Object.keys(pools.TITLEPAGE_STRINGS).length, 5, 'TITLEPAGE');
assertEq(Object.keys(pools.NETPOLL_DICT).length, 30, 'NETPOLL');
// 运行时并入顺序（L24337 / L24832 / L27456），无键覆盖（实测）
const runtime = {}, origin = {};
for (const name of ['UI_STRINGS', 'TRILANG_STRINGS', 'TRILANG_GUIDE',
                    'TRILANG_EXTRA', 'TITLEPAGE_STRINGS', 'NETPOLL_DICT']) {
  for (const k of Object.keys(pools[name])) {
    if (runtime[k]) throw new Error('key overwrite: ' + k);
    runtime[k] = pools[name][k];
    origin[k] = name;
  }
}
assertEq(Object.keys(runtime).length, 1218, 'runtime UI_STRINGS');
// scan_static.py 的运行时池输入（可选导出，不影响生成产物）
if (process.env.I18N_DUMP_RUNTIME)
  fs.writeFileSync(process.env.I18N_DUMP_RUNTIME,
                   JSON.stringify({ runtime, pools }));

// Qt 现有键（i18n.cpp 938 条）
const cpp = fs.readFileSync(path.join(qtDir, 'core/src/i18n.cpp'), 'utf8');
const qtKeys = new Set(
  [...cpp.matchAll(/\{"([A-Za-z0-9_.]+)",\s*\{/g)].map(m => m[1]));
assertEq(qtKeys.size, 938, 'qt existing keys');
const runtimeMissing = Object.keys(runtime).filter(k => !qtKeys.has(k));
assertEq(runtimeMissing.length, 373, 'runtime keys missing in Qt');

// ---- 4. 界面主题名 5（theme-manager.js 四语 + zh-TW 补译）----------------
const tm = require(path.join(
  base, 'files/desktop-lyric-tool/app/theme-manager.js'));
assertEq(tm.THEMES.length, 5, 'interface themes');
const THEME_TW = {
  vibrant: '活力粉青', 'ice-blue': '科技冰藍', 'warm-paper': '經典暖紙',
  violet: '時尚紫羅蘭', glass: '液態玻璃',
};

// ---- 5. 静态文本/属性手工补译 ---------------------------------------------
// 扫描口径见 tools/gen/scan_static.py / UI_ALIGN.md §6：静态中文文本节点唯一 490 条，
// 运行时表覆盖 420；未覆盖 70 条中「构建标识…」为版本标识不译、
// 「导入 .pro 文件」Qt 已有 menu.importPro，其余 68 条在此补齐；
// 属性（aria-label/title/placeholder）未覆盖唯一值 28 个，其中 5 个与
// 静态条目同文（逐行显示/文本变换/形状背景/画布尺寸/目标平台）复用，
// 其余 23 条在此补齐。五语：zh-CN 原文 + zh-TW/en/ja/ko 补译。
// [key, zh-CN, zh-TW, en, ja, ko]
const MANUAL = [
  ['static.notes', '备注', '備註', 'Notes', '備考', '비고'],
  ['static.copyrightInfo', '版权信息（可选，写入 .pro／.txt）', '版權資訊（可選，寫入 .pro／.txt）', 'Copyright info (optional, written to .pro/.txt)', '著作権情報（任意、.pro／.txtに書き込み）', '저작권 정보(선택, .pro/.txt에 기록)'],
  ['static.author', '作者', '作者', 'Author', '著者', '저자'],
  ['static.copyrightYear', '版权年份', '版權年份', 'Copyright year', '著作権年', '저작권 연도'],
  ['static.songId', '曲目号', '曲目號', 'Song ID', '曲ID', '곡 ID'],
  ['static.publisher', '出版方', '出版方', 'Publisher', '出版社', '출판사'],
  ['static.semanticTitle', '语义建议', '語義建議', 'Semantic suggestions', '意味の提案', '의미 제안'],
  ['static.semanticSub', '只标建议、不自动改原文，点“接受”才改歌词框对应行', '只標建議、不自動改原文，點「接受」才改歌詞框對應行', 'Suggestions only; the original text is not changed automatically. Tap “Accept” to change the matching line in the lyric box.', '提案のみ表示し、原文は自動で変更しません。「受け入れる」を押すと歌詞欄の該当行が変わります。', '제안만 표시하고 원문은 자동 변경하지 않습니다. “수락”을 눌러야 가사 상자의 해당 행이 바뀝니다.'],
  ['static.acceptAll', '全部接受', '全部接受', 'Accept all', 'すべて受け入れる', '모두 수락'],
  ['static.recheck', '重新检查', '重新檢查', 'Recheck', '再チェック', '다시 검사'],
  ['static.semanticCheck', '语义建议检查', '語義建議檢查', 'Semantic suggestion check', '意味の提案チェック', '의미 제안 검사'],
  ['static.revealMode', '逐行显示', '逐行顯示', 'Line reveal', '行ごとの表示', '행별 표시'],
  ['static.revealLine', '逐行', '逐行', 'Line by line', '1行ずつ', '행 단위'],
  ['static.revealWord', '逐词', '逐詞', 'Word by word', '1語ずつ', '단어 단위'],
  ['static.textTransform', '文本变换', '文字變換', 'Text transform', 'テキスト変換', '텍스트 변환'],
  ['static.transformNone', '无变换', '無變換', 'No transform', '変換なし', '변환 없음'],
  ['static.transformSingleLine', '单行', '單行', 'Single line', '1行', '한 줄'],
  ['static.transformWordPerLine', '每词一行', '每詞一行', 'One word per line', '1語ごとに改行', '단어마다 한 줄'],
  ['static.transformCharPerLine', '每字一行', '每字一行', 'One character per line', '1文字ごとに改行', '글자마다 한 줄'],
  ['static.transformBreakToSpace', '换行变空格', '換行變空格', 'Line breaks to spaces', '改行をスペースに', '줄바꿈을 공백으로'],
  ['static.fontYaHei', '微软雅黑（无衬线）', '微軟雅黑（無襯線）', 'Microsoft YaHei (sans-serif)', 'Microsoft YaHei（サンセリフ）', 'Microsoft YaHei(고딕)'],
  ['static.fontSimHei', '黑体', '黑體', 'SimHei', '黒体（SimHei）', '흑체(SimHei)'],
  ['static.fontSimSun', '宋体', '宋體', 'SimSun', '宋朝体（SimSun）', '송체(SimSun)'],
  ['static.fontKaiTi', '楷体', '楷體', 'KaiTi', '楷書体（KaiTi）', '해서(KaiTi)'],
  ['static.fontGradient', '字体渐变', '字體漸層', 'Font gradient', 'フォントグラデーション', '글꼴 그라데이션'],
  ['static.strokeSolid', '实线', '實線', 'Solid', '実線', '실선'],
  ['static.strokeSquareDash', '方虚线', '方虛線', 'Square dashed', '四角破線', '사각 점선'],
  ['static.strokeShortDash', '短虚线', '短虛線', 'Short dashed', '短い破線', '짧은 점선'],
  ['static.strokeLongDash', '长虚线', '長虛線', 'Long dashed', '長い破線', '긴 점선'],
  ['static.shapeBackground', '形状背景', '形狀背景', 'Shape background', '図形背景', '도형 배경'],
  ['static.shapeNone', '不加形状', '不加形狀', 'No shape', '図形なし', '도형 없음'],
  ['static.shapeRoundedRect', '圆角矩形', '圓角矩形', 'Rounded rectangle', '角丸長方形', '둥근 직사각형'],
  ['static.shapeEllipse', '椭圆', '橢圓', 'Ellipse', '楕円', '타원'],
  ['static.shapeTriangle', '三角形', '三角形', 'Triangle', '三角形', '삼각형'],
  ['static.shapeRightTriangle', '直角三角形', '直角三角形', 'Right triangle', '直角三角形', '직각삼각형'],
  ['static.shapeStar', '星形', '星形', 'Star', '星形', '별 모양'],
  ['static.shapePolygon', '多边形', '多邊形', 'Polygon', '多角形', '다각형'],
  ['static.shapeArrow', '箭头', '箭頭', 'Arrow', '矢印', '화살표'],
  ['static.shapeSameFrame', '与文本框同框', '與文字框同框', 'Same frame as text box', 'テキストボックスと同じ枠', '텍스트 상자와 같은 틀'],
  ['static.shapeFullFrame', '满幅', '滿幅', 'Full frame', '全面', '가득 채우기'],
  ['static.fillOpacity', '填充透明度', '填充不透明度', 'Fill opacity', '塗りの不透明度', '채우기 불투명도'],
  ['static.strokeWidth', '描边宽度', '描邊寬度', 'Stroke width', '線の太さ', '외곽선 너비'],
  ['static.sides', '边数', '邊數', 'Sides', '辺の数', '변 수'],
  ['static.width', '宽', '寬', 'Width', '幅', '너비'],
  ['static.height', '高', '高', 'Height', '高さ', '높이'],
  ['static.shapeStroke', '形状描边', '形狀描邊', 'Shape stroke', '図形の線', '도형 외곽선'],
  ['static.restoreAuto', '恢复自动', '恢復自動', 'Restore auto', '自動に戻す', '자동으로 복원'],
  ['static.clearAllPageThemes', '清除全部页面主题样式', '清除全部頁面主題樣式', 'Clear all slide theme styles', 'すべてのスライドのテーマスタイルを消去', '모든 슬라이드 테마 스타일 지우기'],
  ['static.canvasSize', '画布尺寸', '畫布尺寸', 'Canvas size', 'キャンバスサイズ', '캔버스 크기'],
  ['static.targetPlatform', '目标平台', '目標平台', 'Target platform', '対象プラットフォーム', '대상 플랫폼'],
  ['static.checkPro', '检查 .pro 文件', '檢查 .pro 檔案', 'Check .pro file', '.proファイルを確認', '.pro 파일 검사'],
  ['static.batchCheckPro', '批量检查 .pro 文件', '批量檢查 .pro 檔案', 'Batch-check .pro files', '.proファイルを一括確認', '.pro 파일 일괄 검사'],
  ['static.guideImportProHead', '「导入 .pro 文件」：', '「匯入 .pro 檔案」：', '“Import .pro file”: ', '「.proファイルをインポート」：', '“.pro 파일 가져오기”: '],
  ['static.guideImportProBody', '在第 6 步主题样式区下方，打开已有的 .pro 文件，歌名、分组、每页歌词、字体、字号、对齐填回校对页，可继续编辑再导出；原文件不改动。', '在第 6 步主題樣式區下方，開啟已有的 .pro 檔案，歌名、分組、每頁歌詞、字體、字號、對齊填回校對頁，可繼續編輯再匯出；原檔案不改動。', 'Below the theme styles in step 6, open an existing .pro file; title, groups, lyrics per slide, font, size and alignment are filled back into the proofread step for further editing and export. The original file is not changed.', '第6歩のテーマスタイルの下で既存の.proファイルを開くと、曲名・グループ・各スライドの歌詞・フォント・サイズ・配置が校正ステップに戻され、編集して再書き出しできます。元ファイルは変更されません。', '6단계 테마 스타일 아래에서 기존 .pro 파일을 열면 곡명, 그룹, 슬라이드별 가사, 글꼴, 크기, 정렬이 교정 단계로 다시 채워져 편집 후 다시 내보낼 수 있습니다. 원본 파일은 변경되지 않습니다.'],
  ['static.guideCopyrightHead', '「版权信息」：', '「版權資訊」：', '“Copyright info”: ', '「著作権情報」：', '“저작권 정보”: '],
  ['static.guideCopyrightBody', '歌名、歌手框下方可填作者、版权年份、曲目号、出版方（可选，不填不影响导出）；填了就写入 .pro 与 .txt 的版权信息，歌名同步写一份；.txt 开头按 Title／Author／Copyright／Song ID／PlayOrder 的写法排，空着的字段不写。', '歌名、歌手框下方可填作者、版權年份、曲目號、出版方（可選，不填不影響匯出）；填了就寫入 .pro 與 .txt 的版權資訊，歌名同步寫一份；.txt 開頭按 Title／Author／Copyright／Song ID／PlayOrder 的寫法排，空著的欄位不寫。', 'Below the title/artist boxes you can fill in author, copyright year, song ID and publisher (optional; leaving them blank does not affect export). Filled values are written into the copyright info of .pro and .txt, with the title written as well. The .txt header follows Title/Author/Copyright/Song ID/PlayOrder, skipping empty fields.', '曲名・歌手欄の下に著者・著作権年・曲ID・出版社を入力できます（任意、空欄でも書き出しに影響しません）。入力すると.proと.txtの著作権情報に書き込まれ、曲名も併記されます。.txtの冒頭はTitle／Author／Copyright／Song ID／PlayOrderの順で、空欄は省略されます。', '곡명·가수 상자 아래에 저자, 저작권 연도, 곡 ID, 출판사를 입력할 수 있습니다(선택, 비워도 내보내기에 영향 없음). 입력하면 .pro와 .txt의 저작권 정보에 기록되고 곡명도 함께 기록됩니다. .txt 머리말은 Title/Author/Copyright/Song ID/PlayOrder 순서를 따르며 빈 항목은 생략됩니다.'],
  ['static.guideNotesHead', '「备注」：', '「備註」：', '“Notes”: ', '「備考」：', '“비고”: '],
  ['static.guideNotesBody', '歌名框下方可填备注（可选，不填留空）；填了就写进 .pro 的备注。', '歌名框下方可填備註（可選，不填留空）；填了就寫進 .pro 的備註。', 'Below the title box you can fill in notes (optional; leave blank if none). Filled notes are written into the .pro notes.', '曲名欄の下に備考を入力できます（任意、空欄可）。入力すると.proの備考に書き込まれます。', '곡명 상자 아래에 비고를 입력할 수 있습니다(선택, 비워도 됨). 입력하면 .pro 비고에 기록됩니다.'],
  ['static.guideGroupKeyHead', '「分组快捷键」：', '「分組快捷鍵」：', '“Group shortcut keys”: ', '「グループショートカット」：', '“그룹 단축키”: '],
  ['static.guideGroupKeyBody', '第 6 步段落标签颜色区可给每组填快捷键（字母、数字或 F1–F12，可选）；填了就写进 .pro 的分组快捷键。', '第 6 步段落標籤顏色區可給每組填快捷鍵（字母、數字或 F1–F12，可選）；填了就寫進 .pro 的分組快捷鍵。', 'In the section-label color area of step 6 you can assign a shortcut key to each group (letter, digit or F1–F12, optional). Assigned keys are written into the .pro group shortcuts.', '第6歩の段落ラベル色のエリアで各グループにショートカットキー（文字・数字・F1–F12、任意）を割り当てられます。割り当てると.proのグループショートカットに書き込まれます。', '6단계 문단 라벨 색상 영역에서 각 그룹에 단축키(문자, 숫자 또는 F1–F12, 선택)를 지정할 수 있습니다. 지정하면 .pro 그룹 단축키에 기록됩니다.'],
  ['static.guideRevealBody', '逐行显示：无为整页显示；逐行为逐行显示；逐词为逐词滚动显示；只影响 .pro 导出。', '逐行顯示：無為整頁顯示；逐行為逐行顯示；逐詞為逐詞滾動顯示；只影響 .pro 匯出。', 'Line reveal: none shows the whole slide; line-by-line reveals per line; word-by-word scrolls per word. Affects .pro export only.', '行ごとの表示：なしはスライド全体表示、1行ずつは行ごとに表示、1語ずつは語ごとにスクロール表示。.pro書き出しのみに影響します。', '행별 표시: 없음은 슬라이드 전체 표시, 행 단위는 행마다 표시, 단어 단위는 단어마다 스크롤 표시. .pro 내보내기에만 영향을 줍니다.'],
  ['static.guideCheckProHead', '检查 .pro 文件：', '檢查 .pro 檔案：', 'Check .pro file: ', '.proファイルを確認：', '.pro 파일 검사: '],
  ['static.guideCheckProBody', '在上方点「检查 .pro 文件」选一个已有的 .pro 文件逐项检查，或点「批量检查 .pro 文件」一次选多个，汇总成表，还能下载检查报告。', '在上方點「檢查 .pro 檔案」選一個已有的 .pro 檔案逐項檢查，或點「批量檢查 .pro 檔案」一次選多個，彙總成表，還能下載檢查報告。', 'Above, tap “Check .pro file” to inspect one existing .pro file item by item, or “Batch-check .pro files” to pick several at once, summarize them in a table, and download a check report.', '上部で「.proファイルを確認」を押して既存の.proファイルを1つ選び項目ごとに確認するか、「.proファイルを一括確認」で複数選び、表にまとめて確認レポートをダウンロードできます。', '위에서 “.pro 파일 검사”를 눌러 기존 .pro 파일 하나를 항목별로 검사하거나, “.pro 파일 일괄 검사”로 여러 개를 한 번에 선택해 표로 요약하고 검사 보고서를 다운로드할 수 있습니다.'],
  ['static.guideSlideNotesHead', '「本页备注」：', '「本頁備註」：', '“Slide notes”: ', '「このスライドの備考」：', '“이 슬라이드 비고”: '],
  ['static.guideSlideNotesBody', '大预览每页下方可填备注（可选，不填留空）；填了就写进 .pro 该页的备注。', '大預覽每頁下方可填備註（可選，不填留空）；填了就寫進 .pro 該頁的備註。', 'Below each slide in the large preview you can fill in notes (optional; leave blank if none). Filled notes are written into that slide’s notes in the .pro.', '大きなプレビューの各スライドの下に備考を入力できます（任意、空欄可）。入力すると.proのそのスライドの備考に書き込まれます。', '큰 미리보기의 각 슬라이드 아래에 비고를 입력할 수 있습니다(선택, 비워도 됨). 입력하면 .pro 해당 슬라이드의 비고에 기록됩니다.'],
  ['static.guidePlatformHead', '「目标平台」：', '「目標平台」：', '“Target platform”: ', '「対象プラットフォーム」：', '“대상 플랫폼”: '],
  ['static.guidePlatformBody', '导出栏可选 Windows／Mac（默认 Windows），写进 .pro 的运行平台。', '匯出欄可選 Windows／Mac（預設 Windows），寫進 .pro 的運行平台。', 'In the export bar you can choose Windows/Mac (Windows by default); it is written into the .pro target platform.', '書き出しバーでWindows／Macを選べます（既定はWindows）。.proの対象プラットフォームに書き込まれます。', '내보내기 바에서 Windows/Mac을 선택할 수 있습니다(기본 Windows). .pro 대상 플랫폼에 기록됩니다.'],
  ['static.guidePlatformNote', '目标平台（Windows／Mac）只缩小预览与导出差异，不能做到逐像素一致。', '目標平台（Windows／Mac）只縮小預覽與匯出差異，不能做到逐像素一致。', 'The target platform (Windows/Mac) only reduces preview/export differences; it cannot guarantee pixel-perfect match.', '対象プラットフォーム（Windows／Mac）はプレビューと書き出しの差を小さくするだけで、ピクセル単位の一致は保証できません。', '대상 플랫폼(Windows/Mac)은 미리보기와 내보내기 차이를 줄일 뿐, 픽셀 단위 일치를 보장하지는 않습니다.'],
  // 属性未覆盖（aria-label / title / placeholder）
  ['title.convertSimplified', '把歌词正文全文转成简体（歌名、歌手不转）', '把歌詞正文全文轉成簡體（歌名、歌手不轉）', 'Convert all lyric text to Simplified (title/artist unchanged)', '歌詞本文全体を簡体字に変換（曲名・歌手は変換しません）', '가사 본문 전체를 간체자로 변환(곡명·가수는 변환하지 않음)'],
  ['title.convertTraditional', '把歌词正文全文转成繁体（歌名、歌手不转）', '把歌詞正文全文轉成繁體（歌名、歌手不轉）', 'Convert all lyric text to Traditional (title/artist unchanged)', '歌詞本文全体を繁体字に変換（曲名・歌手は変換しません）', '가사 본문 전체를 번체자로 변환(곡명·가수는 변환하지 않음)'],
  ['aria.presetName', '预设名字', '預設名稱', 'Preset name', 'プリセット名', '프리셋 이름'],
  ['aria.gradientFrom', '渐变起始颜色', '漸層起始顏色', 'Gradient start color', 'グラデーション開始色', '그라데이션 시작 색상'],
  ['aria.gradientTo', '渐变结束颜色', '漸層結束顏色', 'Gradient end color', 'グラデーション終了色', '그라데이션 종료 색상'],
  ['aria.gradientAngle', '渐变角度', '漸層角度', 'Gradient angle', 'グラデーション角度', '그라데이션 각도'],
  ['aria.strokeStyle', '描边样式', '描邊樣式', 'Stroke style', '線のスタイル', '외곽선 스타일'],
  ['aria.shapePosition', '形状位置', '形狀位置', 'Shape position', '図形の位置', '도형 위치'],
  ['aria.shapeFillColor', '形状填充颜色', '形狀填充顏色', 'Shape fill color', '図形の塗り色', '도형 채우기 색상'],
  ['aria.shapeFillOpacityPct', '形状填充透明度（百分比）', '形狀填充不透明度（百分比）', 'Shape fill opacity (%)', '図形の塗りの不透明度（%）', '도형 채우기 불투명도(%)'],
  ['aria.shapeStrokeWidthPt', '形状描边宽度（磅）', '形狀描邊寬度（磅）', 'Shape stroke width (pt)', '図形の線の太さ（pt）', '도형 외곽선 너비(pt)'],
  ['aria.shapeCornerPct', '圆角矩形圆角（百分比）', '圓角矩形圓角（百分比）', 'Rounded rectangle corner radius (%)', '角丸長方形の角丸（%）', '둥근 직사각형 모서리 반경(%)'],
  ['aria.polygonSides', '多边形边数', '多邊形邊數', 'Polygon sides', '多角形の辺の数', '다각형 변 수'],
  ['placeholder.shapeWAuto', '自动', '自動', 'Auto', '自動', '자동'],
  ['aria.shapeWidth', '形状宽度', '形狀寬度', 'Shape width', '図形の幅', '도형 너비'],
  ['aria.shapeHeight', '形状高度', '形狀高度', 'Shape height', '図形の高さ', '도형 높이'],
  ['aria.shapeStrokeColor', '形状描边颜色', '形狀描邊顏色', 'Shape stroke color', '図形の線の色', '도형 외곽선 색상'],
  ['title.renameSlide', '点按重命名本页标题', '點按重新命名本頁標題', 'Tap to rename this slide title', 'タップしてこのスライドのタイトルを変更', '눌러서 이 슬라이드 제목 이름 바꾸기'],
  ['aria.batchThemeAssign', '批量指定主题样式', '批量指定主題樣式', 'Batch-assign theme style', 'テーマスタイルを一括指定', '테마 스타일 일괄 지정'],
  ['aria.repoOwner', '仓库所有者', '儲存庫擁有者', 'Repository owner', 'リポジトリ所有者', '저장소 소유자'],
  ['aria.repoName', '仓库名', '儲存庫名稱', 'Repository name', 'リポジトリ名', '저장소 이름'],
  ['aria.personalAccessToken', '个人访问令牌', '個人存取權杖', 'Personal access token', '個人アクセストークン', '개인 액세스 토큰'],
  ['aria.centralCategory', '共享歌库分类', '共享歌庫分類', 'Shared library category', '共有ライブラリのカテゴリ', '공유 곡 라이브러리 분류'],
];
assertEq(MANUAL.length, 91, 'manual entries (68 static + 23 attr)');

// ---- C++ 字符串转义 -------------------------------------------------------
function cppStr(s) {
  let out = '"';
  for (const ch of s) {
    const c = ch.codePointAt(0);
    if (ch === '"') out += '\\"';
    else if (ch === '\\') out += '\\\\';
    else if (ch === '\n') out += '\\n';
    else if (ch === '\r') out += '\\r';
    else if (ch === '\t') out += '\\t';
    else if (c < 0x20) out += '\\' + c.toString(8).padStart(3, '0');
    else out += ch;
  }
  return out + '"';
}
const cppList = arr => '{' + arr.map(cppStr).join(', ') + '}';

// ---- 生成 i18n_dynamic_data.inc -------------------------------------------
const patterns = [];
FIXB2_TABLE.forEach((p, i) => patterns.push(
  { source: 'Fixb2', sourceIndex: i, pat: p }));
TRILANG_TOASTS.forEach((p, i) => patterns.push(
  { source: 'TrilangToast', sourceIndex: i, pat: trilangToPattern(p) }));
TRILANG_LIVEPROG.forEach((p, i) => patterns.push(
  { source: 'TrilangLive', sourceIndex: i, pat: trilangToPattern(p) }));
assertEq(patterns.length, 336, 'dynamic patterns');

let dyn = '// 由 tools/gen/gen_i18n_dynamic.js 从 Electron index.html 生成，勿手改。\n' +
  '// 重跑：node tools/gen/gen_i18n_dynamic.js（在 qt-native 目录下）\n' +
  '// FIXB2_TABLE 初表 296（L24725）+ TITLEPAGE push 9（L24842）+\n' +
  '// TRILANG_TOASTS 24（L24235）+ TRILANG_LIVEPROG 7（L24275）= 336 条。\n';
for (const { source, sourceIndex, pat } of patterns) {
  const segs = [pat.s, pat.tw, pat.en, pat.ja, pat.ko];
  segs.forEach((s, li) => assertEq(s.length, pat.s.length,
    source + ' ' + sourceIndex + ' seg count ' + LANGS[li]));
  const opt = pat.o || [];
  const tpl = ['', (pat.tpl && (pat.tpl['zh-TW'] || pat.tpl.tw)) || '',
               (pat.tpl && pat.tpl.en) || '', (pat.tpl && pat.tpl.ja) || '',
               (pat.tpl && pat.tpl.ko) || ''];
  dyn += '{DynamicSource::' + source + ', ' + sourceIndex + ', ' +
    (pat.t ? 'true' : 'false') + ', ' + (pat.suffix ? 'true' : 'false') +
    ', {{' + segs.map(cppList).join(', ') + '}}, {' +
    opt.map(v => v ? 'true' : 'false').join(', ') + '}, {' +
    cppList(tpl) + '}},\n';
}
fs.writeFileSync(path.join(qtDir, 'core/src/i18n_dynamic_data.inc'), dyn);

// ---- 生成 i18n_extra_data.inc ---------------------------------------------
const extra = [];
for (const k of runtimeMissing) {
  const v = runtime[k];
  extra.push({ key: k, texts: LANGS.map(l => v[l] || ''),
               note: origin[k] });
}
for (const k of Object.keys(pools.TRILANG_PLACEHOLDERS)) {
  const v = pools.TRILANG_PLACEHOLDERS[k];
  extra.push({ key: 'placeholder.' + k, texts: LANGS.map(l => v[l] || ''),
               note: 'TRILANG_PLACEHOLDERS' });
}
for (const t of tm.THEMES) {
  extra.push({ key: 'uiTheme.' + t.key,
               texts: [t.zh, THEME_TW[t.key], t.en, t.ja, t.ko],
               note: 'theme-manager.js + zh-TW 补译' });
}
for (const m of MANUAL)
  extra.push({ key: m[0], texts: m.slice(1), note: 'static/attr 补译' });

const seen = new Set();
for (const e of extra) {
  if (seen.has(e.key) || qtKeys.has(e.key))
    throw new Error('duplicate key: ' + e.key);
  seen.add(e.key);
  e.texts.forEach((t, i) => {
    if (!t) throw new Error('empty cell ' + e.key + '@' + LANGS[i]);
  });
}
let ext = '// 由 tools/gen/gen_i18n_dynamic.js 生成，勿手改（手工补译在该脚本 MANUAL）。\n' +
  '// 重跑：node tools/gen/gen_i18n_dynamic.js（在 qt-native 目录下）\n' +
  '// 运行时 UI_STRINGS 并入池未收 373（TRILANG_STRINGS 215 + TRILANG_GUIDE 116 +\n' +
  '// TRILANG_EXTRA 7 + TITLEPAGE_STRINGS 5 + NETPOLL_DICT 30）+ 占位文 13 +\n' +
  '// 界面主题名 5 + 静态文本/属性补译 91 = ' + extra.length + ' 条。\n';
let lastNote = '';
for (const e of extra) {
  if (e.note !== lastNote) { ext += '// ---- ' + e.note + ' ----\n'; lastNote = e.note; }
  ext += '{' + cppStr(e.key) + ', ' + cppList(e.texts) + '},\n';
}
fs.writeFileSync(path.join(qtDir, 'core/src/i18n_extra_data.inc'), ext);

// ---- 生成 tests/i18n_dynamic_cases.inc ------------------------------------
// 每条模板一例：变量用 \x01V<i>\x02 标记（段间）/ \x01TAIL\x02（尾巴），
// 可选段另出一例（可选段缺席）。期望值由 Electron 原函数直接算出。
function sampleInput(pat, omitOptional) {
  let s = pat.s[0], vi = 0;
  for (let i = 1; i < pat.s.length; i++) {
    if (omitOptional && pat.o && pat.o[i]) continue;
    s += '\u0001V' + (vi++) + '\u0002' + pat.s[i];
  }
  if (pat.t) s += '\u0001TAIL\u0002';
  return s;
}
const cases = [], optCases = [];
patterns.forEach(({ source, pat }, idx) => {
  let input, expected;
  if (source === 'Fixb2') {
    input = sampleInput(pat, false);
    expected = LANGS.map(l => fixb2Translate(input, l).text);
    const hitIdx = fixb2Translate(input, 'en').idx;
    assertEq(hitIdx, idx, 'fixb2 sample shadowed at ' + idx);
    if (pat.o) {
      const inp2 = sampleInput(pat, true);
      const r = fixb2Translate(inp2, 'en');
      assertEq(r.idx, idx, 'fixb2 opt-absent shadowed at ' + idx);
      optCases.push({ idx, hitIdx: idx, input: inp2,
                      expected: LANGS.map(l => fixb2Translate(inp2, l).text) });
    }
  } else {
    const fn = source === 'TrilangToast' ? trilnagTranslateToast
                                         : trilnagTranslateLive;
    input = pat.s.length > 1
      ? pat.s[0] + '\u0001V0\u0002' + pat.s[1] : pat.s[0];
    // Electron 调用链 FIXB2 在外层：样本若被 FIXB2 先命中，期望即 FIXB2
    // 结果、hitIdx 为 FIXB2 下标（该 TRILANG 条目实际被遮蔽，照实记录）。
    const fb = fixb2Translate(input, 'en');
    if (fb.hit) {
      expected = LANGS.map(l => fixb2Translate(input, l).text);
      cases.push({ idx, hitIdx: fb.idx, input, expected });
      return;
    }
    expected = LANGS.map(l => fn(input, l));
  }
  cases.push({ idx, hitIdx: idx, input, expected });
});
assertEq(cases.length, 336, 'cases');
let tc = '// 由 tools/gen/gen_i18n_dynamic.js 生成，勿手改。\n' +
  '// 重跑：node tools/gen/gen_i18n_dynamic.js（在 qt-native 目录下）\n' +
  '// 每条动态模板一例（变量标记 \\001V<i>\\002，尾巴 \\001TAIL\\002），\n' +
  '// 期望五语由 Electron 原函数 fixb2Translate/trilnagTranslate* 算出。\n';
const caseLine = c => '{' + c.idx + ', ' + c.hitIdx + ', ' + cppStr(c.input) + ', ' +
  cppList(c.expected) + '},\n';
tc += 'static const DynCase kDynCases[] = {\n' + cases.map(caseLine).join('') + '};\n';
tc += '// 可选段缺席例（FIXB2 o 表 ' + optCases.length + ' 条）\n';
tc += 'static const DynCase kDynOptCases[] = {\n' +
  optCases.map(caseLine).join('') + '};\n';
fs.writeFileSync(path.join(qtDir, 'tests/i18n_dynamic_cases.inc'), tc);

console.log('dynamic patterns', patterns.length,
            '(fixb2 305 = 296+9, toast 24, live 7)');
console.log('extra entries', extra.length,
            '(runtime 373 + placeholder 13 + uiTheme 5 + manual 91)');
console.log('total ui entries', 938 + extra.length);
console.log('test cases', cases.length, '+ opt-absent', optCases.length);
console.log('trilang shadowed by fixb2:',
  cases.filter(c => c.idx >= 305 && c.hitIdx !== c.idx).map(c => c.idx));
