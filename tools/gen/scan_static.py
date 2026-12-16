# 静态文本/属性覆盖扫描（辅助分析，不直接生成产物；MANUAL 补译表在
# gen_i18n_dynamic.js，扫描口径见 UI_ALIGN.md §6）。
# 用法：I18N_DUMP_RUNTIME=/tmp/runtime_ui.json \
#         node tools/gen/gen_i18n_dynamic.js
#       python3 tools/gen/scan_static.py [runtime_ui.json] [输出 json]
import json,re,collections,os,sys
from html.parser import HTMLParser
QT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
base=os.path.dirname(QT)+"/"
html=open(base+"files/desktop-lyric-tool/app/index.html",encoding="utf-8").read()
data=json.load(open(sys.argv[1] if len(sys.argv)>1 else "/tmp/runtime_ui.json")); runtime=data["runtime"]; pools=data["pools"]
zh2key={}
for k,v in runtime.items(): zh2key[v["zh-CN"]]=k  # last wins, as JS rebuild
zh2key_initial={}
for k,v in pools["UI_STRINGS"].items(): zh2key_initial[v["zh-CN"]]=k
# Qt zh values parse: entries {"key", {"zh", "tw",...}} string literals may span lines
cpp=open(base+"qt-native/core/src/i18n.cpp",encoding="utf-8").read()
qt={}
for m in re.finditer(r'\{"([A-Za-z0-9_.]+)",\s*\{((?:\s*"(?:[^"\\]|\\.)*"\s*,?)+)\}\}',cpp):
    strs=re.findall(r'"((?:[^"\\]|\\.)*)"',m.group(2))
    strs=[bytes(s,"utf-8").decode("unicode_escape") if "\\" in s else s for s in strs]
    if len(strs)>=1: qt[m.group(1)]=strs
print("qt parsed entries",len(qt),"lens",collections.Counter(len(v) for v in qt.values()))
qt_zh={v[0]:k for k,v in qt.items() if v}

class P(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.stack=[]; self.texts=[]; self.attrs=[]
    def handle_starttag(self,tag,attrs):
        d=dict(attrs); self.stack.append((tag,d))
        for a in ("placeholder","aria-label","title","alt","value"):
            if d.get(a): self.attrs.append((a,d[a],tag,d.get("id","")))
    def handle_startendtag(self,tag,attrs):
        d=dict(attrs)
        for a in ("placeholder","aria-label","title","alt","value"):
            if d.get(a): self.attrs.append((a,d[a],tag,d.get("id","")))
    def handle_endtag(self,tag):
        for i in range(len(self.stack)-1,-1,-1):
            if self.stack[i][0]==tag: del self.stack[i:]; break
    def handle_data(self,data):
        tags=[t for t,_ in self.stack]
        if any(t in ("script","style") for t in tags): return
        t=data.strip(" \t\r\n\u00a0")
        if t: self.texts.append((t,tags[-1] if tags else "",self.stack[-1][1].get("id","") if self.stack else "",self.stack[-1][1].get("class","") if self.stack else ""))
p=P(); p.feed(html)
CJK=re.compile(r'[\u4e00-\u9fff]')
texts=[x for x in p.texts if CJK.search(x[0])]
uniq={}
for t,tag,i,cls in texts: uniq.setdefault(t,[]).append((tag,i,cls))
print("static text nodes w/CJK:",len(texts),"unique:",len(uniq))
for name,mp in [("initial845",zh2key_initial),("runtime1218",zh2key),("qt938 zh",qt_zh)]:
    hit=[t for t in uniq if t in mp]
    print(name,"unique covered",len(hit),"/",len(uniq),f"{len(hit)/len(uniq):.1%}","node covered",sum(len(uniq[t]) for t in hit),"/",len(texts))
uncovered=[t for t in uniq if t not in zh2key]
print("\nUNCOVERED by runtime (unique %d):"%len(uncovered))
for t in uncovered: print(repr(t),uniq[t][:3],"qt:",qt_zh.get(t))
# attributes
attrs=[a for a in p.attrs if CJK.search(a[1])]
auniq={}
for a in attrs: auniq.setdefault((a[0],a[1]),[]).append(a)
print("\nattrs w/CJK:",len(attrs),"unique(attr,val):",len(auniq))
ph={v["zh-CN"]:k for k,v in pools["TRILANG_PLACEHOLDERS"].items()}
for (a,v),occ in auniq.items():
    cov = zh2key.get(v) or ("placeholder:"+ph[v] if v in ph else None) or qt_zh.get(v)
    print(a,repr(v),occ[0][2],occ[0][3],"->",cov)
json.dump({"uniq":{t:uniq[t] for t in uniq},"uncovered":uncovered},open(sys.argv[2] if len(sys.argv)>2 else "/tmp/static_scan.json","w"),ensure_ascii=False)

print("\n--- attr uncovered unique values")
seen=set()
for (a,v),occ in auniq.items():
    cov = zh2key.get(v) or ("placeholder:"+ph[v] if v in ph else None) or qt_zh.get(v)
    if not cov and v not in seen:
        seen.add(v); print(a,repr(v),occ[0][3])
print("count",len(seen))
# duplicate zh in runtime
from collections import defaultdict
d=defaultdict(list)
for k,v in runtime.items(): d[v["zh-CN"]].append(k)
dups={z:ks for z,ks in d.items() if len(ks)>1}
print("runtime duplicate zh values:",len(dups))
for z,ks in list(dups.items())[:30]: print(repr(z),ks)
# static covered but ambiguous
amb=[t for t in uniq if t in dups]
print("static unique with ambiguous zh:",len(amb),amb[:20])
# placeholders static presence
print("placeholders pool",list(pools["TRILANG_PLACEHOLDERS"].keys()))

# --- after i18n_extra_data.inc ---
extra_src=open(base+"qt-native/core/src/i18n_extra_data.inc",encoding="utf-8").read()
extra={}
for m in re.finditer(r'\{"([A-Za-z0-9_.]+)", \{((?:\s*"(?:[^"\\]|\\.)*"\s*,?)+)\}\}',extra_src):
    strs=re.findall(r'"((?:[^"\\]|\\.)*)"',m.group(2))
    extra[m.group(1)]=strs
print("\nextra entries parsed",len(extra))
all_zh=dict(qt_zh)
for k,v in extra.items(): all_zh.setdefault(v[0],k)
hit=[t for t in uniq if t in all_zh]
print("Qt after extra: unique covered",len(hit),"/",len(uniq),
      "node covered",sum(len(uniq[t]) for t in hit),"/",len(texts))
print("still uncovered:",[t for t in uniq if t not in all_zh])
seen2=set(); still=[]
for (a,v),occ in auniq.items():
    if v not in all_zh and v not in ph and v not in seen2:
        seen2.add(v); still.append((a,v))
print("attrs still uncovered unique values:",still)
