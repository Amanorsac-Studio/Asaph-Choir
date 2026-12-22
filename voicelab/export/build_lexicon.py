#!/usr/bin/env python3
"""build_lexicon.py - CMUdict -> data/lexicon/en_lexicon.txt (one syllabified
file shared by the Python reference and the C++ engine).

  python voicelab/export/build_lexicon.py path/to/cmudict.dict

Line format:  word<TAB>PH PH|PH PH      ('|' separates syllables)
The hand-checked worship words in asaphlab/g2p/english.py override CMUdict.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1]))
from asaphlab.g2p.english import LEXICON
from asaphlab.g2p.inventory import INVENTORY, is_vowel

OUT = Path(__file__).parents[2] / "data" / "lexicon" / "en_lexicon.txt"

# Consonant clusters that can begin an English syllable.
ONSETS = {tuple(o.split()) for o in (
    "P L,P R,P Y,B L,B R,B Y,T R,T W,D R,D W,K L,K R,K W,K Y,G L,G R,G W,F L,F R,F Y,"
    "V Y,TH R,TH W,SH R,S L,S W,S P,S T,S K,S M,S N,S F,HH Y,HH W,M Y,"
    "S P L,S P R,S P Y,S T R,S K R,S K W,S K Y").split(",")}


def syllabify(phones):
    nuclei = [i for i, p in enumerate(phones) if is_vowel(p)]
    if not nuclei:
        return [phones]
    out, start = [], 0
    for a, b in zip(nuclei, nuclei[1:]):
        cluster = phones[a + 1:b]
        take = 0
        for k in range(len(cluster), 0, -1):       # longest legal onset wins
            c = tuple(cluster[-k:])
            if (k == 1 and c[0] != "NG") or c in ONSETS:
                take = k
                break
        cut = b - take
        out.append(phones[start:cut])
        start = cut
    out.append(phones[start:])
    return out


def main():
    words = {}
    for line in Path(sys.argv[1]).read_text(encoding="utf-8").splitlines():
        fields = line.split("#")[0].split()
        if len(fields) < 2 or not re.fullmatch(r"[a-z][a-z']*", fields[0]):
            continue                               # skips "(2)" variants, digits, symbols
        phones = [re.sub(r"\d", "", p) for p in fields[1:]]
        assert all(p in INVENTORY for p in phones), line
        words[fields[0]] = syllabify(phones)
    words.update(LEXICON)
    OUT.write_text("".join(f"{w}\t{'|'.join(' '.join(s) for s in words[w])}\n"
                           for w in sorted(words)), encoding="utf-8", newline="\n")
    print(f"wrote {OUT} ({len(words)} words)")


if __name__ == "__main__":
    main()
