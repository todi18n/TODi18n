#!/usr/bin/env python3
"""Fill the banks a glyph-script language pack does not ship with placeholder words, so the game never draws English text through the
language's cell table (which shows as garbage letters: "Fruit Fly Salad" in Russian cells).

Usage: python tools/make_placeholder_banks.py [LANG_DIR] LANG [LANG ...]      (default LANG_DIR: lang/ next to tools/)

For every bank of the families the game draws at random (ZE01 quiz questions, ZE03, ZE04, ZE05, ZE06; see FAMILIES) that LANG.bank lacks, the
bank is appended with the same record count, measures and flags as lang/en-GB.bank; each text is a real word of the language's own pools
(the Z000 banks, with its glyph lines) of about the English length. The header is `bank NAME COUNT placeholder`: the game plays the words, the
editor lists the bank as "not translated" (0 %, English source shown). Run again after changing the pools: older placeholder banks are
dropped first, banks the pack really ships are never touched. Deterministic (seeded by language and bank).
"""
import random
import re
import sys
from pathlib import Path

FAMILIES = ("ZE01", "ZE03", "ZE04", "ZE05", "ZE06")
MARK = " placeholder"


def read_banks(path):
    """[(name, header_extra, [(record_line, [extra lines])])] in file order."""
    banks = []
    for line in path.read_text(encoding="latin-1").split("\n"):
        if not line:
            continue
        if line.startswith("bank "):
            parts = line.split(" ", 3)
            banks.append((parts[1], parts[3] if len(parts) > 3 else "", []))
        elif line[:2] in ("@ ", "& "):
            banks[-1][2][-1][1].append(line)
        else:
            banks[-1][2].append((line, []))
    return banks


def text_of(record_line):
    measure, flags, text = record_line.split(" ", 2) if record_line.count(" ") >= 2 else (*record_line.split(" "), "")
    return text


def main(argv):
    root = Path(__file__).resolve().parent.parent / "lang"
    if argv and Path(argv[0]).is_dir():
        root, argv = Path(argv[0]), argv[1:]
    english = {name: records for name, _, records in read_banks(root / "en-GB.bank")}
    for code in argv:
        path = root / f"{code}.bank"
        banks = [b for b in read_banks(path) if b[1] != MARK.strip()]   # drop the previous placeholders
        have = {name for name, _, _ in banks}
        pool = []
        for name, _, records in banks:
            if name.startswith("Z000"):
                pool += [(len(text_of(line)), line.split(" ", 2)[2], extra) for line, extra in records if line.count(" ") >= 2]
        if not pool:
            sys.exit(f"{code}: no Z000 pool words")
        out = []
        made = 0
        for name in sorted(english):
            if not name.startswith(FAMILIES) or name in have:
                continue
            rng = random.Random(f"{code}:{name}")
            used = set()
            out.append(f"bank {name} {len(english[name])}{MARK}")
            for line, _ in english[name]:
                measure, flags = line.split(" ")[:2]
                want = len(text_of(line))
                fits = [p for p in pool if p[0] <= want and p[1] not in used]
                if not fits:
                    fits = [p for p in pool if p[1] not in used]
                if not fits:   # a pool smaller than the bank: words repeat (never inside a quiz bank, which has 19 records)
                    used.clear()
                    fits = [p for p in pool if p[0] <= want] or pool
                best = max(p[0] for p in fits)
                # near the wanted length (within 2 of the longest that fits), random among those
                choice = rng.choice([p for p in fits if p[0] >= best - 2])
                used.add(choice[1])
                out.append(f"{measure} {flags} {choice[1]}")
                out.extend(choice[2])
            made += 1
        base = "\n".join(
            "\n".join([f"bank {n} {len(r)}" + (" " + h if h else "")] + [x for line, extra in r for x in [line, *extra]])
            for n, h, r in banks)
        path.write_text(base + "\n" + "\n".join(out) + "\n", encoding="latin-1")
        print(f"{code}: {made} placeholder banks added ({len(have)} shipped kept)")


if __name__ == "__main__":
    main(sys.argv[1:])
