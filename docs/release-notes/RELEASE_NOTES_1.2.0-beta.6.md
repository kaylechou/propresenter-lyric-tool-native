# Pro Pages tool 1.2.0-beta.6（Qt 原生版验收版，pre-release）

真机验收版，不是正式版。beta.5 真机反馈「安装完打不开、桌面无图标」后确认是启动慢无反馈（稍后能启动）；本版加启动动画反馈并优化启动速度。pre-release，1.1.0 正式版用户不会被提示升级到验收版。

## 下载
- Windows 安装版：`ProPagesTool-1.2.0-beta.6-windows-x64.exe`（NSIS，未签名）
- Windows 便携版：`ProPagesTool-1.2.0-beta.6-windows-x64.zip`
- macOS：`ProPagesTool-1.2.0-beta.6-macos-universal.zip`（未签名）
每件附同名 `.sha256`。pluwen 第 9 分享由用户手动上传（docs/PLUWEN_UPLOAD_1.2.0-beta.6.md），发布时尚未同步。

## 未签名打开方式
- Windows：SmartScreen 点「更多信息」→「仍要运行」。
- macOS：拖到「应用程序」后右键打开；提示已损坏执行 `xattr -cr "/Applications/Pro Pages tool.app"` 后再右键打开。

## 本版内容（相对 beta.5）
- 任务栏图标：修真机任务栏显示通用图标——图标资源显式注册（Q_INIT_RESOURCE）、随包 ProPagesTool.ico 兜底、主窗口显式 setWindowIcon、固定 AppUserModelID 分组。
- 启动屏：双击后立即显示图标+转圈动画+阶段文案（正在加载导入/字体/样式…）+进度条，主窗口出来自动关闭；不再对着桌面猜有没有打开。
- 启动提速：字体全量枚举与下拉填充、34 张主题缩略图与大预览渲染延到主窗口显示后空闲执行；网络切换监听不挡首屏。字体页/样式页打开时内容已补齐（搜索先触发也会同步补齐，不空）。
- 桌面图标根源修复：CI NSIS 真安装冒烟实证静默安装零快捷方式（CREATE_ICONS_EXTRA 不执行），快捷方式命令改走安装段恒执行的 EXTRA_INSTALL_COMMANDS。CI 新增 NSIS 真安装冒烟：静默安装→断言 exe/图标/桌面与开始菜单快捷方式→启动已安装程序断言存活→静默卸载。此前 CI 只验便携 zip 内容，安装路径零验证。
- 下一句格式「下一句 → XXXXX」+防溢出：长句自动缩字号、超长省略号截断，边距再大也不出画布（预览/.pro/.pptx 一致）。
- 拼音可选开关：逐字拼音开/关、带音调可选（拼音关时带调置灰、状态保留），预览与导出同步。
- 单行歌词垂直居中：整块中心对齐画布中心（预览/.pro/.pptx 一致，上下边距口径统一）。
- 含 beta.5 全部内容：复审 N1–N5、图标双处重建、深度审计 20 项、专有 LICENSE。

## 已知未验证
Win真机启动屏观感与实际启动时长、覆盖安装桌面图标、DPAPI/Keychain旧密钥迁移、Mac真机、ProPresenter 21.4.2/PowerPoint渲染、真实搜索/中央库/翻译/云OCR、ja/ko母语校对均未验；本机/CI绿不等于真机可用。

## 真机验收清单
- [ ] 双击后启动屏立即出现、动画在转、阶段文案在变，主窗口出来启动屏消失。
- [ ] 启动明显比 beta.5 快（或至少不再像没打开）；字体页下拉字体全量、样式页 34 主题缩略图都在。
- [ ] 覆盖安装后桌面/开始菜单图标为新图（浅青叠页大金音符）。
- [ ] 导入/分页/拼音译文/四导出与 beta.5 一致无回归；Mac 右键打开启动退出。
