# Pro Pages tool 1.2.0-beta.4（Qt 原生版验收版，pre-release）

真机验收版，不是正式版。在 beta.3 基础上修桌面图标遮蔽，并按深度审计报告一次修完高/中/低 20 项（5 项架构优化排 beta.5）。pre-release，1.1.0 正式版用户不会被提示升级到验收版。

## 下载
- Windows 安装版：`ProPagesTool-1.2.0-beta.4-windows-x64.exe`（NSIS，未签名）
- Windows 便携版：`ProPagesTool-1.2.0-beta.4-windows-x64.zip`
- macOS：`ProPagesTool-1.2.0-beta.4-macos-universal.zip`（未签名）
每件附同名 `.sha256`。pluwen 第 9 分享由用户手动上传（docs/PLUWEN_UPLOAD_1.2.0-beta.4.md），发布时尚未同步。

## 未签名打开方式
- Windows：SmartScreen 点「更多信息」→「仍要运行」。
- macOS：拖到「应用程序」后右键打开；提示已损坏执行 `xattr -cr "/Applications/Pro Pages tool.app"` 后再右键打开。

## 本版内容（相对 beta.3）
- 图标：公共桌面与当前用户桌面/开始菜单两处都删旧快捷方式再以显式 ProPagesTool.ico 重建，卸载同步（修旧 .lnk 遮蔽新图标）。
- 解析安全（高4）：Protobuf/ZIP64 溢出判界、zip 条目≤1024/总解压≤128MB、RTF 无异常解析、导入文件上限（文本32MB/包128MB）、更新包流式落盘增量校验；新增负向边界测试（共41套）。
- 凭证与传输（中8）：DPAPI entropy/Keychain accessible/失败不再静默混淆落盘（旧数据仍可读）；云OCR/备用更新/反馈/语言包强制 https（localhost放行）；OCR 29语言包钉版 SHA-256 强校验；百度凭证改 POST body；inflate 无压缩块上限；镜像服务坏编码回400；probundle 媒体名净化；补专有 LICENSE 与 THIRD_PARTY_NOTICES.md。
- 低8：crc32 constexpr、thread_local/atomic、RTF代理对、严格UTF-8、腾讯OCR host动态解析、Actions钉SHA/package-lock/egress超时、解压filter/eval沙箱、README测试数。
- 5项架构优化（QEventLoop异步化/句柄继承/const_cast/拆大文件/clang-format+ASan）排 beta.5。

## 已知未验证
Win真机图标双处重建、DPAPI/Keychain旧密钥迁移、Mac真机、ProPresenter 21.4.2/PowerPoint渲染、真实搜索/中央库/翻译/云OCR、ja/ko母语校对均未验；本机/CI绿不等于真机可用。

## 真机验收清单
- [ ] Win覆盖安装后桌面/开始菜单图标为新图（浅青叠页大金音符），不用手动删旧快捷方式。
- [ ] 旧密钥（云OCR/同步）升级后仍可用，新存密钥重启后可读回。
- [ ] OCR语言包下载校验通过可识别；导入/分页/拼音译文/四导出与beta.3一致无回归。
- [ ] Mac右键打开启动退出；五语切换无残留。
