// Pro Pages tool 更新包备用镜像（Enzonic Node 应用，jksearch-express）。
// 普通文件下载应用：/download/<附件名> 流式发 files/ 下的最新版三件包
// （+同名 .sha256），重部署即替换、旧版不残留。/usage-summary：服务端
// 环境变量 ENZONIC_API_TOKEN 配置时才代查官方 /v1/usage 并只回带宽汇总
// （token 绝不下发客户端）；未配置时如实回 local-estimate 形状（无
// used_bytes），客户端据此显示本地估算口径，不冒充全账号用量。
const http = require('http');
const fs = require('fs');
const path = require('path');
const port = process.env.PORT || 3000;
const filesDir = path.join(__dirname, 'files');
const LIMIT = 150000000000;
function listFiles() {
  try {
    return fs.readdirSync(filesDir).filter(n => !n.startsWith('.')).sort()
      .map(n => ({ name: n, size: fs.statSync(path.join(filesDir, n)).size }));
  } catch (e) { return []; }
}
function json(res, code, obj) {
  const b = Buffer.from(JSON.stringify(obj));
  res.writeHead(code, { 'Content-Type': 'application/json; charset=utf-8', 'Content-Length': b.length });
  res.end(b);
}
async function usageSummary(res) {
  const token = process.env.ENZONIC_API_TOKEN || '';
  if (!token) {
    return json(res, 200, { ok: false, source: 'local-estimate', limit_bytes: LIMIT,
      note: 'server token not configured; client local estimate only' });
  }
  try {
    const r = await fetch('https://panel.enzonic.com/api/cloud/v1/usage', {
      headers: { Authorization: 'Bearer ' + token, Accept: 'application/json' },
      signal: AbortSignal.timeout(15000) });
    if (!r.ok) throw new Error('usage http ' + r.status);
    const d = await r.json();
    const metrics = (((d.products || {}).deploy || {}).metrics) || [];
    const bw = metrics.find(m => /bandwidth|traffic|transfer/i.test((m.key || '') + ' ' + (m.label || '')));
    if (!bw || typeof bw.used !== 'number') throw new Error('bandwidth metric missing');
    return json(res, 200, { ok: true, source: 'server', used_bytes: bw.used,
      limit_bytes: bw.limit || LIMIT, period_start: d.period_start || '',
      period_end: d.period_end || '' });
  } catch (e) {
    return json(res, 200, { ok: false, source: 'local-estimate', limit_bytes: LIMIT,
      note: 'usage lookup failed; client local estimate only' });
  }
}
function serveFile(req, res, name) {
  let decoded;
  try { decoded = decodeURIComponent(name || ''); }
  catch (e) { return json(res, 400, { ok: false, error: 'bad encoding' }); }
  const base = path.basename(decoded);
  if (!base || base !== decoded ||
      !/^[A-Za-z0-9._-]+$/.test(base)) return json(res, 400, { ok: false, error: 'bad name' });
  const f = path.join(filesDir, base);
  let st;
  try { st = fs.statSync(f); } catch (e) { return json(res, 404, { ok: false, error: 'not found', name: base }); }
  if (!st.isFile()) return json(res, 404, { ok: false, error: 'not found', name: base });
  const headers = { 'Content-Type': 'application/octet-stream',
    'Content-Disposition': 'attachment; filename="' + base + '"',
    'Accept-Ranges': 'bytes' };
  const range = /^bytes=(\d*)-(\d*)$/.exec(req.headers.range || '');
  if (range && (range[1] || range[2])) {
    let start = range[1] ? parseInt(range[1], 10) : 0;
    let end = range[2] ? parseInt(range[2], 10) : st.size - 1;
    if (!range[1]) { start = Math.max(0, st.size - parseInt(range[2], 10)); end = st.size - 1; }
    if (start > end || start >= st.size) {
      res.writeHead(416, { 'Content-Range': 'bytes */' + st.size }); return res.end();
    }
    end = Math.min(end, st.size - 1);
    headers['Content-Range'] = 'bytes ' + start + '-' + end + '/' + st.size;
    headers['Content-Length'] = end - start + 1;
    res.writeHead(206, headers);
    if (req.method === 'HEAD') return res.end();
    return fs.createReadStream(f, { start, end }).pipe(res);
  }
  headers['Content-Length'] = st.size;
  res.writeHead(200, headers);
  if (req.method === 'HEAD') return res.end();
  return fs.createReadStream(f).pipe(res);
}
http.createServer((req, res) => {
  const u = new URL(req.url, 'http://localhost');
  const p = u.pathname;
  if (p === '/' || p === '/health')
    return json(res, 200, { ok: true, app: 'propagestool-mirror', files: listFiles() });
  if (p === '/usage-summary') return usageSummary(res);
  if (p === '/download') return json(res, 200, { ok: true, files: listFiles() });
  if (p.startsWith('/download/')) return serveFile(req, res, p.slice('/download/'.length));
  return json(res, 404, { ok: false, error: 'not found' });
}).listen(port, () => console.log('mirror listening', port, listFiles()));
