# Pro Pages tool 0.1.2（pre-release 测试版补丁）

修复 0.1.0 真机反馈四项：

- **图标**：桌面图标加深蓝圆角底衬，LOGO 内嵌并增强对比，小尺寸下清晰可辨（0.1.0 浅色液态玻璃在白底桌面几乎看不见）。Win .ico / Mac .icns / 安装包 / 快捷方式统一新图标。
- **段落分组**：主歌/副歌/桥段一二三、预副歌/副歌预热、结尾/尾句等全结构识别，段落名不再当歌词、每页分组不再全是副歌，.pro 分组带颜色与快捷键。
- **字体列表**：显示中文名（微软雅黑、宋体、黑体、楷体、仿宋、等线等），过滤 standard 07_57 等怪名字与符号字体，中文常用字体置顶；导出仍用英文 family 名兼容 ProPresenter。
- **去 native 字样**：产品名统一 **Pro Pages tool**；exe 为 `Pro Pages tool.exe`，Mac 为 `Pro Pages tool.app`，快捷方式与安装显示名同名；下载资产改名 `ProPagesTool-0.1.2-*`（0.1.0 为 `ProPagesToolNative-0.1.0-*`，更新检查按平台后缀匹配、旧名兼容）。仓库名不变。升级时自动迁移 0.1.0 的设置/歌库/模板，旧快捷方式自动删除。

下载（每个产物附同名 `.sha256`）：

- Windows 安装版：`ProPagesTool-0.1.2-windows-x64.exe`（NSIS，未签名，SmartScreen 点「更多信息」→「仍要运行」）
- Windows 便携版：`ProPagesTool-0.1.2-windows-x64.zip`（解压即用）
- macOS：`ProPagesTool-0.1.2-macos-universal.zip`（Intel / Apple Silicon 通用；未签名，右键打开，提示已损坏执行 `xattr -cr` 后再右键打开）

已知未验证：Win/Mac 真机新图标与改名后安装/启动、ProPresenter 21.4.2 真机导入、PowerPoint/WPS 真机、搜索/翻译真实接口、OCR 真实歌谱。正式版号段 D3 待用户另定。
