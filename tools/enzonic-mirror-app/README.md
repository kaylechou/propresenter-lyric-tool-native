# Enzonic 更新包备用镜像（jksearch-express）

Node 应用（无依赖）：`GET /download/<附件名>` 流式发 `files/` 下最新版
三件包与同名 `.sha256`（支持 Range/HEAD）；`GET /download` 与 `/health`
列文件清单；`GET /usage-summary` 在服务端环境变量 `ENZONIC_API_TOKEN`
配置时代查官方用量只回带宽汇总，未配置时回 `local-estimate` 形状
（无 used_bytes），客户端显示本地估算口径。

发新版 = 把三件包+sha256 放进 `files/` 重新部署（旧版随重部署删除，
不残留）。客户端默认基址 `https://jksearch-express.enzonic.dev`
（配置/env/QSettings 可改，`off` 关闭），选线 GitHub 主、此镜像备用。
