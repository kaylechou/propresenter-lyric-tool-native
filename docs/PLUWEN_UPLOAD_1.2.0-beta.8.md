# pluwen 第 9 分享手动上传清单 — Pro Pages tool 1.2.0-beta.8

> 决定（DECISIONS A16）：pluwen（file.pluwen.com 第 9 分享）由
> 用户手动上传，助手不自动传；传完通知助手核对+删旧版。
> 顺序铁律：先同步新包、验过，再删旧版；新旧包名带版本号，
> 不要同名覆盖后才发现传错。

## 上传前（助手/CI 产出后核对）

- [ ] GitHub Releases v1.2.0-beta.8 已发布，附件名与下表一致
- [ ] 每个产物 `.sha256` 与本地计算一致（`sha256sum <文件>` 对照）
- [ ] 包名是 Qt 版 `ProPagesTool-1.2.0-beta.8-*`，与 Electron 版旧包
      （转歌词/lyric-tool 命名）不混淆

## 要传的文件（共 6 件：3 包 + 3 校验）

| 文件 | 大小（字节） | 说明 |
|---|---|---|
| `ProPagesTool-1.2.0-beta.8-windows-x64.exe` | 待发布后补 | Windows 安装版（NSIS，未签名） |
| `ProPagesTool-1.2.0-beta.8-windows-x64.exe.sha256` | — | 上行校验 |
| `ProPagesTool-1.2.0-beta.8-windows-x64.zip` | 待发布后补 | Windows 便携版 |
| `ProPagesTool-1.2.0-beta.8-windows-x64.zip.sha256` | — | 上行校验 |
| `ProPagesTool-1.2.0-beta.8-macos-universal.zip` | 待发布后补 | Mac universal（Intel+Apple Silicon） |
| `ProPagesTool-1.2.0-beta.8-macos-universal.zip.sha256` | — | 上行校验 |

可选一并传：`release-notes/RELEASE_NOTES_1.2.0-beta.8.md`（含未签名打开方式），
教会电脑下载时能直接看到放行步骤。

## 上传后

- [ ] 在第 9 分享里逐个确认 6 件都在、大小与 GitHub 附件一致
- [ ] 试下载任意一件，sha256 与校验文件一致
- [ ] 通知助手核对；核对通过后删分享里的旧版 Qt 包
      （1.2.0-beta.7 及更早的旧包），Electron 版文件
      去留按用户当时决定，不默认删
- [ ] 更新检查仍只认 GitHub Releases；pluwen 只是下载镜像，
      不影响 app 内更新提示
