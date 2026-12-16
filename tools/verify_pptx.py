#!/usr/bin/env python3
"""三重验证 .pptx（真实 OOXML，非 HTML 改后缀）：

(1) zipfile 查部件清单 + xml.etree 解析全部 XML 合法 +
    [Content_Types].xml 覆盖每个部件 + 全部 .rels 关系 id 唯一、目标存在；
(2) soffice 无头转 PDF：pdfinfo 页数 = 幻灯片数，pdftoppm 渲染 PNG 留档，
    pdftotext 抽文本断言期望文本（歌名/歌词/拼音/英文）都在；
(3) python-pptx 打开读回每页文本逐项断言，含备注（notesSlide）段落名。

缺工具时明确报 MISSING 并以非零退出，绝不假装通过。
用法：verify_pptx.py FILE.pptx [--render-dir DIR] [--slides N]
       [--expect TEXT]... [--expect-notes TEXT]...
不给 --expect 时，(2) 改为交叉核对：幻灯片 XML 里每段 a:t 文本都须出现在
PDF 抽取文本中；不给 --expect-notes 时断言每页备注含「段落：」。
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import unicodedata
import zipfile
import xml.etree.ElementTree as ET

NS = {
    "a": "http://schemas.openxmlformats.org/drawingml/2006/main",
    "p": "http://schemas.openxmlformats.org/presentationml/2006/main",
    "ct": "http://schemas.openxmlformats.org/package/2006/content-types",
    "rel": "http://schemas.openxmlformats.org/package/2006/relationships",
}
failures = []


def report(ok, label, detail=""):
    print(("PASS " if ok else "FAIL ") + label + (f" — {detail}" if detail else ""))
    if not ok:
        failures.append(label)
    return ok


def norm(s):
    """NFC + 去全部空白，供 PDF 抽取文本比对（逐字拼音框会被插入空格/换行）。"""
    return re.sub(r"\s+", "", unicodedata.normalize("NFC", s))


def check_zip(path):
    print("== (1) zip / XML / Content_Types / rels ==")
    try:
        zf = zipfile.ZipFile(path)
    except Exception as e:
        report(False, "zip 打开", str(e))
        return None, []
    bad = zf.testzip()
    report(bad is None, "zip CRC 校验", f"损坏条目: {bad}" if bad else f"{len(zf.namelist())} 个部件")
    names = zf.namelist()
    slides = sorted(
        (n for n in names if re.fullmatch(r"ppt/slides/slide\d+\.xml", n)),
        key=lambda n: int(re.search(r"(\d+)", n).group(1)),
    )
    required = [
        "[Content_Types].xml", "_rels/.rels", "ppt/presentation.xml",
        "ppt/_rels/presentation.xml.rels", "ppt/slideMasters/slideMaster1.xml",
        "ppt/slideLayouts/slideLayout1.xml", "ppt/theme/theme1.xml",
        "docProps/core.xml", "docProps/app.xml",
    ]
    for i in range(1, len(slides) + 1):
        required += [
            f"ppt/slides/slide{i}.xml", f"ppt/slides/_rels/slide{i}.xml.rels",
            f"ppt/notesSlides/notesSlide{i}.xml",
            f"ppt/notesSlides/_rels/notesSlide{i}.xml.rels",
        ]
    missing = [r for r in required if r not in names]
    report(not missing and len(slides) > 0, "部件清单齐全",
           f"幻灯片 {len(slides)} 页" + (f"，缺: {missing}" if missing else ""))

    roots = {}
    xml_bad = []
    for n in names:
        if n.endswith((".xml", ".rels")):
            try:
                roots[n] = ET.fromstring(zf.read(n))
            except Exception as e:
                xml_bad.append(f"{n}: {e}")
    report(not xml_bad, "全部 XML 合法", "; ".join(xml_bad) if xml_bad else f"{len(roots)} 个 XML")

    # Content_Types 覆盖每个部件（Default 按扩展名 / Override 按部件名）
    ct = roots.get("[Content_Types].xml")
    if ct is not None:
        defaults = {d.get("Extension", "").lower() for d in ct.findall("ct:Default", NS)}
        overrides = {o.get("PartName", "").lstrip("/") for o in ct.findall("ct:Override", NS)}
        uncovered = [
            n for n in names
            if n != "[Content_Types].xml" and n not in overrides
            and n.rsplit(".", 1)[-1].lower() not in defaults
        ]
        report(not uncovered, "Content_Types 覆盖每个部件",
               f"未覆盖: {uncovered}" if uncovered else "")
    else:
        report(False, "Content_Types 覆盖每个部件", "[Content_Types].xml 不可解析")

    # 关系：id 唯一、内部目标存在
    rel_problems = []
    for n, root in roots.items():
        if not n.endswith(".rels"):
            continue
        src_dir = "" if n == "_rels/.rels" else n.split("/_rels/")[0]
        ids = [r.get("Id") for r in root.findall("rel:Relationship", NS)]
        if len(ids) != len(set(ids)):
            rel_problems.append(f"{n}: 关系 id 重复 {ids}")
        for r in root.findall("rel:Relationship", NS):
            if r.get("TargetMode") == "External":
                continue
            target = r.get("Target", "")
            resolved = target.lstrip("/") if target.startswith("/") else \
                os.path.normpath(os.path.join(src_dir, target)).replace(os.sep, "/")
            if resolved not in names:
                rel_problems.append(f"{n}: {r.get('Id')} -> {target} 解析为 {resolved}，不存在")
    report(not rel_problems, "关系 id 一致且目标存在", "; ".join(rel_problems))

    slide_texts = []
    for n in slides:
        root = roots.get(n)
        slide_texts.append(
            [t.text or "" for t in root.iter(f"{{{NS['a']}}}t")] if root is not None else [])
    return zf, slide_texts


def check_render(path, render_dir, n_slides, expects):
    print("== (2) LibreOffice 转 PDF / 渲染 / pdftotext ==")
    tools = {t: shutil.which(t) for t in ("soffice", "pdfinfo", "pdftoppm", "pdftotext")}
    missing = [t for t, p in tools.items() if not p]
    if missing:
        report(False, "渲染工具齐全", "MISSING: " + ", ".join(missing))
        return
    os.makedirs(render_dir, exist_ok=True)
    stem = os.path.splitext(os.path.basename(path))[0]
    pdf = os.path.join(render_dir, stem + ".pdf")
    if os.path.exists(pdf):
        os.remove(pdf)  # 防旧 PDF 假装通过
    profile = "file://" + os.path.join(render_dir, ".lo-profile")
    r = subprocess.run(
        [tools["soffice"], f"-env:UserInstallation={profile}", "--headless",
         "--convert-to", "pdf", "--outdir", render_dir, os.path.abspath(path)],
        capture_output=True, text=True, timeout=300)
    if not report(os.path.exists(pdf), "soffice 转 PDF",
                  (r.stdout + r.stderr).strip().splitlines()[-1] if (r.stdout + r.stderr).strip() else ""):
        return
    info = subprocess.run([tools["pdfinfo"], pdf], capture_output=True, text=True).stdout
    m = re.search(r"^Pages:\s+(\d+)", info, re.M)
    pages = int(m.group(1)) if m else -1
    report(pages == n_slides, "PDF 页数 = 幻灯片数", f"PDF {pages} 页 / 幻灯片 {n_slides} 页")
    subprocess.run([tools["pdftoppm"], "-png", "-r", "100", pdf,
                    os.path.join(render_dir, stem)], check=True, timeout=300)
    pngs = sorted(f for f in os.listdir(render_dir) if f.endswith(".png"))
    report(len(pngs) == n_slides, "pdftoppm 渲染 PNG 留档",
           f"{render_dir}: {pngs}")
    text = subprocess.run([tools["pdftotext"], pdf, "-"],
                          capture_output=True, text=True).stdout
    haystack = norm(text)
    absent = [e for e in expects if norm(e) not in haystack]
    report(not absent, "pdftotext 含期望文本（歌名/歌词/拼音/英文）",
           f"缺: {absent}" if absent else f"{len(expects)} 项全在")


def check_pptx_lib(path, expects, expect_notes):
    print("== (3) python-pptx 读回 ==")
    try:
        from pptx import Presentation
    except ImportError:
        report(False, "python-pptx 可用",
               "MISSING: python-pptx（pip install python-pptx 后重跑）")
        return
    try:
        prs = Presentation(path)
    except Exception as e:
        report(False, "python-pptx 打开", str(e))
        return
    print(f"     幻灯片尺寸 {prs.slide_width} x {prs.slide_height} EMU"
          f"（{prs.slide_width / 914400:.3f} x {prs.slide_height / 914400:.3f} inch）")
    all_text, all_notes = [], []
    for i, slide in enumerate(prs.slides, 1):
        texts = [sh.text_frame.text for sh in slide.shapes
                 if sh.has_text_frame and sh.text_frame.text.strip()]
        notes = ""
        if slide.has_notes_slide:
            ns = slide.notes_slide
            try:
                notes = ns.placeholders[1].text_frame.text
            except Exception:
                notes = "\n".join(sh.text_frame.text for sh in ns.shapes
                                  if sh.has_text_frame and sh.text_frame.text.strip())
        notes = notes.replace("\v", "\n")
        all_text += texts
        all_notes.append(notes)
        print(f"     第{i}页文本: {texts}")
        print(f"     第{i}页备注: {notes!r}")
    joined = "\n".join(all_text)
    absent = [e for e in expects if e not in joined]
    report(not absent, "python-pptx 每页文本含期望项",
           f"缺: {absent}" if absent else f"{len(expects)} 项全在")
    if expect_notes:
        absent_n = [e for e in expect_notes if not any(e in n for n in all_notes)]
        report(not absent_n, "备注含段落名", f"缺: {absent_n}" if absent_n
               else f"{expect_notes} 全在")
    else:
        report(all("段落：" in n for n in all_notes), "每页备注含「段落：」",
               f"{len(all_notes)} 页备注")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("pptx")
    ap.add_argument("--render-dir", default=None)
    ap.add_argument("--slides", type=int, default=None, help="期望幻灯片数")
    ap.add_argument("--expect", action="append", default=[],
                    help="期望出现在幻灯片与 PDF 中的文本，可重复")
    ap.add_argument("--expect-notes", action="append", default=[],
                    help="期望出现在备注中的文本（段落名），可重复")
    args = ap.parse_args()
    if not os.path.isfile(args.pptx):
        print(f"FAIL 文件不存在: {args.pptx}")
        return 1
    render_dir = args.render_dir or os.path.splitext(os.path.abspath(args.pptx))[0] + "_render"

    _, slide_texts = check_zip(args.pptx)
    n_slides = len(slide_texts)
    if args.slides is not None:
        report(n_slides == args.slides, "幻灯片数符合期望",
               f"{n_slides} / 期望 {args.slides}")
    expects = args.expect
    if not expects:
        expects = [t for texts in slide_texts for t in texts if t.strip()]
        print(f"     （未给 --expect：交叉核对幻灯片 XML 全部 {len(expects)} 段文本）")
    check_render(args.pptx, render_dir, n_slides, expects)
    check_pptx_lib(args.pptx, args.expect, args.expect_notes)

    print("== 结论 ==")
    if failures:
        print(f"FAIL 共 {len(failures)} 项: {failures}")
        return 1
    print("ALL CHECKS PASSED（三重验证全过）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
