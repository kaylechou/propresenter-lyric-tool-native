import {Hono} from 'hono';
import {serve} from '@hono/node-server';
const app=new Hono();
const H={'User-Agent':'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36','Accept':'text/html,application/xhtml+xml','Accept-Language':'zh-CN,zh;q=0.9,en;q=0.8'};
const strip=s=>s.replace(/<[^>]+>/g,'').replace(/&amp;/g,'&').replace(/&quot;/g,'"').replace(/&#39;/g,"'").trim();
function decodeBing(u){
  const m=u.match(/[?&]u=a1([^&]+)/);if(!m)return u;
  try{const b=m[1].replace(/-/g,'+').replace(/_/g,'/');
    const d=Buffer.from(b,'base64').toString('utf8');
    if(/^https?:\/\//.test(d))return d;}catch(e){}
  return u;
}
function anchors(html){
  const out=[];
  for(const m of html.matchAll(/<a\s+([^>]*)>([\s\S]*?)<\/a>/g)){
    const attrs=m[1];
    const href=(attrs.match(/href="([^"]*)"/)||attrs.match(/href='([^']*)'/)||[])[1]||'';
    const cls=(attrs.match(/class="([^"]*)"/)||attrs.match(/class='([^']*)'/)||[])[1]||'';
    out.push({href:href.replace(/&amp;/g,'&'),cls,title:m[2]});
  }
  return out;
}
function linksFor(engine,html){
  const out=[];const seen=new Set();
  const push=(title,url,snippet='')=>{title=strip(title||'');url=(url||'').replace(/&amp;/g,'&');
    if(url.startsWith('//'))url='https:'+url;
    if(!title||!/^https?:\/\//.test(url)||seen.has(url))return;seen.add(url);
    out.push({title,url,snippet:strip(snippet).slice(0,200)});};
  if(engine==='ddg'){
    for(const a of anchors(html)){
      if(!a.cls.includes('result__a'))continue;
      let u=a.href;const ud=u.match(/uddg=([^&]+)/);if(ud)u=decodeURIComponent(ud[1]);
      push(a.title,u);}
  }else if(engine==='bing'){
    // 只认 b_algo 结果块内的 h2 标题链接（页眉导航 h2 不算结果）。
    const segs=html.split(/<li[^>]*class="[^"]*\bb_algo\b[^"]*"[^>]*>/).slice(1);
    for(const seg of segs){
      const m=seg.match(/<h2[^>]*>[\s\S]*?<a\s+([^>]*)>([\s\S]*?)<\/a>/);
      if(!m)continue;
      const href=((m[1].match(/href="([^"]*)"/)||[])[1]||'').replace(/&amp;/g,'&');
      const url=decodeBing(href);
      if(url.includes('bing.com'))continue;
      push(m[2],url);}
  }else if(engine==='baidu'){
    for(const m of html.matchAll(/<h3[^>]*>[\s\S]*?<a\s+([^>]*)>([\s\S]*?)<\/a>/g)){
      const href=((m[1].match(/href="([^"]*)"/)||[])[1]||'');
      push(m[2],href);}
  }else if(engine==='google'){
    for(const a of anchors(html)){
      const m=a.href.match(/^\/url\?q=([^&]+)/);
      if(m)push(a.title,decodeURIComponent(m[1]));}
  }
  return out.slice(0,10);
}
async function checkEngine(name,url){
  const t0=Date.now();
  try{
    const r=await fetch(url,{headers:H,redirect:'follow',signal:AbortSignal.timeout(15000)});
    const txt=await r.text();
    const count=re=>(txt.match(re)||[]).length;
    const captcha=/captcha|unusual traffic|are you a robot|verify you are human|安全验证码/i.test(txt);
    return {engine:name,status:r.status,ms:Date.now()-t0,bytes:txt.length,final_url:r.url,
      b_algo:count(/b_algo/g),h3:count(/<h3/g),result_links:count(/result__a/g),
      captcha,title:(txt.match(/<title[^>]*>([^<]{0,120})/i)||[])[1]||null,
      links:captcha?[]:linksFor(name,txt)};
  }catch(e){return {engine:name,error:String(e),ms:Date.now()-t0,links:[]};}
}
app.get('/',c=>c.json({ok:true}));
app.get('/health',c=>c.json({ok:true}));
app.get('/egress',async c=>{
  try{
    const r=await fetch('https://api.ipify.org?format=json',
      {signal:AbortSignal.timeout(10000)});
    if(!r.ok)throw new Error('egress http '+r.status);
    return c.json(await r.json());
  }catch(e){return c.json({ok:false,error:String(e)},502);}
});
app.get('/search-check',async c=>{
  const q=encodeURIComponent(c.req.query('q')||'如鹿切慕溪水 歌词');
  const engines=[['bing',`https://www.bing.com/search?q=${q}&count=10`],['google',`https://www.google.com/search?q=${q}&num=10&hl=zh-CN`],['ddg',`https://html.duckduckgo.com/html/?q=${q}`],['baidu',`https://www.baidu.com/s?wd=${q}`]];
  const out=[];for(const [n,url] of engines)out.push(await checkEngine(n,url));
  return c.json({query:decodeURIComponent(q),results:out});
});
serve({fetch:app.fetch,port:Number(process.env.PORT||3000)},i=>console.log('listening',i.port));
export default app;
