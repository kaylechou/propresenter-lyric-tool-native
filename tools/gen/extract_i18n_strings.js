// 实读解析 Electron UI_STRINGS (index.html) 与 menu.js T 表，导出 JSON 供生成 i18n.cpp。
// 用法：node tools/gen/extract_i18n_strings.js（在 qt-native 目录下；
// 产物 tools/gen/strings.json，再跑 gen_i18n_cpp.py，见其文件头）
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

const qtDir = path.resolve(__dirname, '..', '..');
const base = path.join(qtDir, '..', 'files/desktop-lyric-tool/app') + '/';
const html = fs.readFileSync(base + 'index.html', 'utf8');
const start = html.indexOf('var UI_STRINGS = {');
if (start < 0) throw new Error('UI_STRINGS not found');
const objStart = html.indexOf('{', start);
const endMarker = '\n};\nfunction uiLangCurrent()';
const end = html.indexOf(endMarker, objStart);
if (end < 0) throw new Error('UI_STRINGS end not found');
const literal = html.slice(objStart, end + 2); // 含结尾 }
const UI_STRINGS = runSandboxed('JSON.stringify((' + literal + '))');
const menu = require(base + 'menu.js');
const out = { ui: UI_STRINGS, menu: menu.MENU_TEXTS };
fs.writeFileSync(__dirname + '/strings.json', JSON.stringify(out, null, 1));
const uiKeys = Object.keys(UI_STRINGS), menuKeys = Object.keys(menu.MENU_TEXTS);
console.log('ui', uiKeys.length, 'menu', menuKeys.length);
const langs = ['zh-CN','zh-TW','en','ja','ko'];
let empties = [], badLangs = [];
for (const k of uiKeys) {
  const ks = Object.keys(UI_STRINGS[k]);
  if (JSON.stringify(ks) !== JSON.stringify(langs)) badLangs.push(k + ':' + ks.join(','));
  for (const l of langs) if (!UI_STRINGS[k][l]) empties.push(k + '@' + l);
}
console.log('badLangs', badLangs.length, badLangs.slice(0,5));
console.log('empties', empties);
let menuEmpties = [];
for (const k of menuKeys) for (const l of ['zh','en','ja','ko']) if (!menu.MENU_TEXTS[k][l]) menuEmpties.push(k+'@'+l);
console.log('menuEmpties', menuEmpties);
console.log(uiKeys.map((k,i)=>i+':'+k).join(' '));
