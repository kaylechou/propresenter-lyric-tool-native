# Pro Pages tool 1.2.0-beta.5（Qt 原生版验收版，pre-release）

真机验收版，不是正式版。在 beta.4 基础上按复审报告修 N1–N5 五项收口（架构优化 O1–O5 排后续）。pre-release，1.1.0 正式版用户不会被提示升级到验收版。

## 下载
- Windows 安装版：`ProPagesTool-1.2.0-beta.5-windows-x64.exe`（NSIS，未签名）
- Windows 便携版：`ProPagesTool-1.2.0-beta.5-windows-x64.zip`
- macOS：`ProPagesTool-1.2.0-beta.5-macos-universal.zip`（未签名）
每件附同名 `.sha256`。pluwen 第 9 分享由用户手动上传（docs/PLUWEN_UPLOAD_1.2.0-beta.5.md），发布时尚未同步。

## 未签名打开方式
- Windows：SmartScreen 点「更多信息」→「仍要运行」。
- macOS：拖到「应用程序」后右键打开；提示已损坏执行 `xattr -cr "/Applications/Pro Pages tool.app"` 后再右键打开。

## 本版内容（相对 beta.4）
- N1 密钥测试降级改编译宏隔离：生产包不含 obf 降级代码，环境变量不能再触发（CI 测试构建开宏、打包前重配关宏重编）。
- N2 更新下载落盘上限 512MB（小请求内存上限 16MB），超限中止丢弃；下载 reply 改 QPointer 防竞态悬垂指针。
- N3 https 基址校验合并共享头 secure_base.hpp，两处副本删除。
- N4 .probundle 标题同步净化控制字符（与媒体名同口径）。
- N5 腾讯云 OCR 响应形状不对显式报错，不再静默当空文本。
- 含 beta.4 全部内容：图标双处重建、深度审计 20 项、专有 LICENSE。

## 已知未验证
Win真机图标双处重建、DPAPI/Keychain旧密钥迁移、Mac真机、ProPresenter 21.4.2/PowerPoint渲染、真实搜索/中央库/翻译/云OCR、ja/ko母语校对均未验；本机/CI绿不等于真机可用。

## 真机验收清单
- [ ] Win覆盖安装后桌面/开始菜单图标为新图（浅青叠页大金音符），不用手动删旧快捷方式。
- [ ] 旧密钥（云OCR/同步）升级后仍可用，新存密钥重启后可读回。
- [ ] OCR语言包下载校验通过可识别；导入/分页/拼音译文/四导出与beta.4一致无回归。
- [ ] Mac右键打开启动退出；五语切换无残留。
