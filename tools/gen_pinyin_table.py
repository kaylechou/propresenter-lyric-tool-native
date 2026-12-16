#!/usr/bin/env python3
"""Generate core/src/pinyin_table.inc: per-char tone-marked pinyin, first reading.

Charset (union, Han range U+3400-U+4DBF / U+4E00-U+9FFF only, matching
lyriccore::isHan in core/src/utf8.cpp):
  - GB2312 hanzi (simplified common set)
  - Big5 hanzi (traditional common + secondary set, ~13k chars)
  - Worship/Bible extras below (incl. variants outside Big5, e.g. 裏/爲/祢/祂)

Readings: pypinyin Style.TONE, heteronym=False (first reading).
Heteronyms are NOT resolved here; see overrides in core/src/pinyin.cpp
(char-level: 祢 nǐ, 麼/麽 me, 為 wèi, 裡/裏 lǐ; word-level: 樂歌/音樂/樂團,
耶穌/耶和華, 成為, 看著/跟著..., 一宿, 更新; tone sandhi: 一/不).

Chars pypinyin has no reading for are skipped and reported (count + list),
never emitted with a bogus reading.

Usage: python3 tools/gen_pinyin_table.py
       (pip install --break-system-packages pypinyin  if missing)
"""
import os
import sys

from pypinyin import pinyin, Style

# 敬拜/圣经常用繁体字（多数字已在 Big5 内，列出是为防字符集变动时丢失；
# 裏 U+88CF、爲 U+7232、祢 U+7962、祂 U+7942 不在 Big5，靠这里补入）。
WORSHIP_EXTRAS = (
    "祢祂們這裡裏為爲著麼麽讚美詩歌聖靈恩惠慈愛約書亞樂團榮耀寶座復活盼望"
    "十字架耶穌基督哈利路亞哭泣擁抱過去限制當時候裡面什麼怎麼因為為了成為"
    "看著跟著活著帶著陪著抱著守著等著望著音樂樂器樂歌快樂喜樂歡樂"
    "主耶和華上帝天父救主救恩救贖赦免罪惡悔改洗淨潔淨聖潔公義憐憫恩典"
    "信望愛信心盼望愛心禱告祈求敬拜頌讚稱頌歌唱歡呼跳舞擊掌揚聲"
    "以色列猶大錫安耶路撒冷伯利恆拿撒勒加利利約旦伯大尼客西馬尼各各他"
    "摩西亞倫約書亞迦勒大衛所羅門以利亞以利沙但以理約拿彼得保羅約翰"
    "馬太馬可路加使徒先知祭司君王羔羊新郎新婦教會團契弟兄姊妹"
    "創世記出埃及利未民數申命詩篇箴言傳道以賽亞耶利米以西結啟示錄"
    "福音真理道路生命光鹽葡萄樹枝子活水靈糧嗎哪嗎哪"
    "永生永恆永遠天國天堂地獄審判復活升天降臨再來末世新天新地"
    "平安喜樂仁愛忍耐恩慈良善信實溫柔節制果子恩賜醫治釋放捆綁鎖鏈"
    "黑暗光明晨星太陽月亮星辰海洋高山深谷曠野沙漠江河溪水泉源"
    "翅膀蔭下避難所盾牌磐石堡壘高臺力量幫助依靠投靠等候仰望尋求"
    "親愛寶貴奇妙策士全能和平之君萬王之王萬主之主阿拉法俄梅戛"
    "阿們阿們哈利路亞和散那以馬內利彌賽亞基督耶穌"
    "雙眼睜開雙手舉起膝蓋跪下俯伏敬拜心靈誠實獻上祭壇燔祭馨香"
    "更新變化改變恢復醫治安慰扶持引導保守看顧眷顧記念垂聽應允應許"
    "應許成就實現應驗預言異象異夢啟示感動充滿澆灌降下吹氣運行"
    "跟隨順服信靠交託獻上擺上捨己背起十字架窄路窄門天路歷程"
    "爭戰得勝凱旋仇敵魔鬼撒但試探引誘跌倒軟弱剛強壯膽不要懼怕"
    "哭泣眼淚哀哭變跳舞喜笑歡樂歌聲琴瑟鼓號角號筒擊鼓跳舞"
    "清晨夜晚黎明黃昏日出日落春夏秋冬年歲歲月一生一世直到永遠"
    "父母兒女兒子女兒丈夫妻子家庭婚姻祝福子孫後代世世代代"
    "這裡那裡哪裡裡面外面上面下面前面後面中間之間旁邊身邊懷裡"
    "我們你們他們她們它們自己彼此互相一起一同同心合一合而為一"
    "什麼怎麼為什麼怎樣如何哪裡誰的多少幾時何時何等何其"
    "讚嘆驚嘆感嘆感恩感謝感激感動感觸感受感覺"
)


def is_han(c):
    return "\u4e00" <= c <= "\u9fff" or "\u3400" <= c <= "\u4dbf"


def enum_codec(codec, lead_range, trail_values):
    chars = set()
    for hi in lead_range:
        for lo in trail_values:
            try:
                c = bytes([hi, lo]).decode(codec)
            except (UnicodeDecodeError, ValueError):
                continue
            if len(c) == 1 and is_han(c):
                chars.add(c)
    return chars


def main():
    gb2312 = enum_codec("gb2312", range(0xA1, 0xF8), range(0xA1, 0xFF))
    big5 = enum_codec(
        "big5", range(0x81, 0xFF),
        list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)),
    )
    extras = {c for c in WORSHIP_EXTRAS if is_han(c)}
    chars = sorted(gb2312 | big5 | extras)

    entries, missing = [], []
    for c in chars:
        py = pinyin(c, style=Style.TONE, heteronym=False)[0][0]
        if py == c:
            missing.append(c)
        else:
            entries.append((c, py))

    out = [
        "// Generated pinyin table (GB2312 + Big5 hanzi + worship/Bible extras),",
        "// tone-marked, first reading. Do not edit by hand.",
        "// Regenerate: python3 tools/gen_pinyin_table.py",
        "// Heteronyms resolved by overrides in pinyin.cpp (祢 nǐ, 麼 me, 樂歌 yuè gē, ...).",
        f"// Entries: {len(entries)}",
        "#pragma once",
        "#include <cstdint>",
        "#include <string_view>",
        "namespace lyriccore::detail {",
        "struct PinyinEntry { char32_t ch; const char* py; };",
        "inline constexpr PinyinEntry kPinyinTable[] = {",
    ]
    out += [f'{{0x{ord(c):04X}, "{py}"}},' for c, py in entries]
    out += ["};", "} // namespace lyriccore::detail"]

    here = os.path.dirname(os.path.abspath(__file__))
    dst = os.path.normpath(os.path.join(here, "..", "core", "src", "pinyin_table.inc"))
    tmp = dst + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")
    os.rename(tmp, dst)

    print(f"GB2312={len(gb2312)} Big5={len(big5)} extras={len(extras)} "
          f"union={len(chars)} entries={len(entries)} missing={len(missing)}")
    if missing:
        print("no pypinyin reading (skipped):", "".join(missing),
              [f"U+{ord(c):04X}" for c in missing])
    print("wrote", dst)
    return 0


if __name__ == "__main__":
    sys.exit(main())
