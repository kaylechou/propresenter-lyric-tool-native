# 转歌词工具 — Qt 原生版（Pro Pages Tool Native）

把歌词整理、分页，导出 ProPresenter / PowerPoint 可用的文件。
Qt 6 / C++17 原生桌面版，Windows + macOS，与 Electron 版功能对齐（基线 1.8.1）。

**当前版本：0.1.0-dev（开发中，未正式发版）**

## 下载

正式版发布后在 [Releases](../../releases) 下载：

- Windows：`ProPagesToolNative-*-windows-x64.exe`（安装版）或同名 `.zip`（便携版）
- macOS：`ProPagesToolNative-*-macos-*.zip`（解压后右键打开，未签名）

开发构建在 [Actions](../../actions) 的每次运行产物（artifact）里，保留 14 天。

## 界面

| 活力粉青 | 液态玻璃 | 科技冰蓝 |
|---|---|---|
| ![活力粉青](docs/screenshots/theme-vibrant.png) | ![液态玻璃](docs/screenshots/theme-glass.png) | ![科技冰蓝](docs/screenshots/theme-ice-blue.png) |

5 个界面主题、五语界面（简体/繁体/English/日本語/한국어）。

## 当前版本功能

- **导入**：文本/字幕（txt/md/srt/vtt/lrc/ass，多编码）、图片 OCR 接口、PDF 文本提取，歌谱只取歌词；剪贴板粘贴；全网搜索歌词（直连优先、备用线路兜底，比对推荐只推荐不覆盖）。
- **校对**：谱面清理六开关+三入口、转简体/转繁体（祢繁简一致）。
- **拆页**：自动分页，整块入画布；段落标记分组。
- **字体/段落**：系统字体枚举、字号/颜色/粗斜/对齐/行距；逐段/逐句/逐字格式，含歌名/歌手逐字。
- **样式**：34 个幻灯片主题、装饰随字号与整首最长行统一缩放、防溢出自动缩字号；样式模板保存复用；歌名页可选择跟随/不跟随最长行规则，字体/渐变/描边/阴影/滚动与歌词页同步。
- **翻译·拼音**：逐字拼音一一对应（带调可选，默认带调；繁体字表 15440 字）；翻译直连优先、备用线路兜底。
- **分页预览**：逐页预览、翻页、字号缩放，整块入画布校验。
- **歌库**：多级分类、简繁变体搜索、文件夹按分类层级导出（版权确认包装）；与 Electron 版歌库 JSON 互通。
- **导出**：`.txt`（段落名行）、`.pro`（ProPresenter 21.4.2 口径）、`.pptx`（真实 OOXML）、`.proTheme`（各页分别文件）。
- **持久化**：设置/样式模板/歌库本地保存，密钥不落盘。

使用说明见 [USER_GUIDE.md](USER_GUIDE.md)；版本历史见 [CHANGELOG.md](CHANGELOG.md)。

## 构建

需要 CMake ≥ 3.21、C++17 编译器、Qt 6.8.3（Widgets）。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

无 Qt 时自动只编 core+tests 并警告。打包（Win NSIS+便携 zip / Mac .app zip）见 [PACKAGING.md](PACKAGING.md)。

## 结构

- `core/` 纯 C++17 业务库（零 Qt 依赖，可独立单测，为将来 Flutter FFI 共用）
- `app/` Qt6 Widgets 界面（9 模块）
- `tests/` 模块测试套件（ctest 标签按模块，补丁只跑相关套件）
- `tools/` 导出回验与数据生成脚本
- `samples/` 真机验证样件与清单
- [ARCHITECTURE.md](ARCHITECTURE.md) 模块架构/补丁机制；[RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md) 发版清单

## 边界

- 不做 .pro6；导出不考虑 ProPresenter 7.16，以 21.4.2 真实样件为准。
- 只要歌词，不要谱面。
- macOS 未签名分发（右键打开，或 `xattr -cr` 后打开）；Windows 未签名可能触发 SmartScreen 提示。
- Qt 以 LGPL 动态链接方式使用。
