# Pro Pages tool 0.3.0（pre-release 服务批）

搜索正文与多来源、AI 多提供方、GitHub 同步、更新下载、反馈回执、OCR 补包：

- **搜索正文抓取**：候选点选/双击抓正文填入（直连优先、备用线路兜底、明确拒绝不回退、受限来源提示）；LRCLIB / Musixmatch（有密钥）/ 中央共享歌库（配置端点后）多来源一起共识推荐，只推荐不覆盖。
- **AI 翻译多提供方**：九家提供方与模型选择、默认端点可改、密钥按提供方存在本机；无密钥自动降级机翻。
- **GitHub 歌库同步**：手动建私有仓、推送/拉取、冲突保留双方、删除不同步，只同步歌库；中央共享歌库入口。
- **OCR 补包**：繁体/日文/韩文等语言包可选下载；扫描 PDF 自动转 OCR；Mac gif 图片转码识别。
- **更新与反馈**：检查更新后自动下载并校验 sha256；反馈本地回执与 Issues 状态列表。
- **文件/草稿/打印**：双击歌词文件打开、未保存草稿自动恢复、打印歌词。

下载（每个产物附同名 `.sha256`）：

- Windows 安装版：`ProPagesTool-0.3.0-windows-x64.exe`（NSIS，未签名，SmartScreen 点「更多信息」→「仍要运行」）
- Windows 便携版：`ProPagesTool-0.3.0-windows-x64.zip`（解压即用）
- macOS：`ProPagesTool-0.3.0-macos-universal.zip`（Intel / Apple Silicon 通用；未签名，右键打开，提示已损坏执行 `xattr -cr` 后再右键打开）

已知未验证：Win/Mac 真机安装与界面渲染、ProPresenter 21.4.2 真机导入、PowerPoint/WPS 真机、搜索/翻译/GitHub/中央库真实接口（离线假服务端验通，备用线路默认空、生产路由未定案）、OCR 真实歌谱、预览背景视频与演示窗仍无。正式版号段 D3 待用户另定。
