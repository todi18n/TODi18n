#!/usr/bin/env python3
"""Make lang/en-US.* and lang/en-GB.* from the two English editions of the original word lists; never needed by the game.

Usage: python tools/import_typing_english.py TODI18N_DIR WORD_DIR CODE MENU OUTDIR [PORT_INC]
  TODI18N_DIR  checkout that has tools/todwords.py (decoder of the encrypted Z*.bin)
  WORD_DIR     directory of Z*.bin (US: the installed game's word/, UK: the unmodified rip's ttotd/word)
  CODE         en-US or en-GB;  MENU the English name shown in Options / Configuration Mode
Writes OUTDIR/CODE.bank and OUTDIR/CODE.lang (same formats as import_typing_language.py; no letters: English has none).
Banks of the edition are matched to the port's by name. Like the other importer, banks whose record count differs from the
port's (order-sensitive modes: quiz pairs, stories) are kept only for the main pools (Z000) and boss lines (ZB); the others are
listed on stderr and fall back to the built-in English. The built-in lists (KEYS, SHORT, ...) come from the port's own data.
"""
import re, sys
from pathlib import Path


def main():
    todi, words, code, menu, out = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4], Path(sys.argv[5])
    inc = Path(sys.argv[6]) if len(sys.argv) > 6 else Path(__file__).resolve().parents[1] / "src/game/typing_word_data.inc"
    sys.path.insert(0, str(todi / "tools"))
    import todwords
    text = inc.read_text()
    port = {n: int(c) for n, _g, _l, _f, c in re.findall(r'\{"(Z[A-Z0-9]+)", (\d+), (\d+), (\d+), (\d+)\}', text)}
    # The port's own records, for the built-in lists: {measure, flags, "text", "glyphs"} in kWords order.
    rec_re = re.compile(r'^\s*\{(\d+), (\d+), "((?:[^"\\]|\\.)*)", "(?:[^"\\]|\\.)*"\},$')
    recs = [m.groups() for m in map(rec_re.match, text[text.index("kWords[]"):text.index("kBanks[]")].splitlines()) if m]
    lines, kept, skipped = [], 0, []
    for f in sorted(words.glob("Z*.bin")):
        name = f.stem.upper()
        if name not in port:
            skipped.append(name + " (not in port)"); continue
        got = todwords.decode(f.read_bytes())
        if not name.startswith(("Z000", "ZB")) and len(got) != port[name]:
            skipped.append(f"{name} ({len(got)} vs {port[name]})"); continue
        lines.append(f"bank {name} {len(got)}")
        lines += [f"{v & 0xffff} {v >> 16} {t}" for v, t, _g in got]
        kept += 1
    for name, start, count in re.findall(r'\{"([A-Z_]+)", (\d+), (\d+)\},', text[text.index("kBuiltinBanks[]"):]):
        start, count = int(start), int(count)
        lines.append(f"bank {name} {count}")
        for m, fl, t in recs[start:start + count]:
            lines.append(f"{m} {fl} {bytes(t, 'ascii').decode('unicode_escape')}")
        kept += 1
    out.mkdir(parents=True, exist_ok=True)
    (out / f"{code}.bank").write_text("\n".join(lines) + "\n", encoding="utf-8")
    (out / f"{code}.lang").write_text(f"name {menu}\nmenu {menu}\n", encoding="utf-8")
    print(f"{code}: {kept} banks kept, {len(skipped)} skipped", file=sys.stderr)
    for s in skipped:
        print("  skipped", s, file=sys.stderr)


if __name__ == "__main__":
    main()
