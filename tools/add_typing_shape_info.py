#!/usr/bin/env python3
"""Adds the run-time shaping lines (shape_font / shape_lang / shape_style / shape_class) to already imported akshara languages and copies
their fonts to OUTDIR/fonts, without re-importing the words. The importer writes the same lines for new imports.

Usage: python3 -I tools/add_typing_shape_info.py TODI18N_DIR OUTDIR LANG [LANG ...]"""
import sys, tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_typing_language as imp


def main():
    todi, out, langs = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:]
    sys.path.insert(0, str(todi / "tools"))
    import todakshara
    for lang in langs:
        prof = tomllib.loads((todi / "lang" / f"{lang}.toml").read_text(encoding="utf-8"))
        if not prof.get("akshara"):
            print(f"{lang}: not an akshara language, skipped"); continue
        lines = imp.shape_lines(todakshara.SCRIPTS[prof.get("script", "devanagari")], out)
        if not lines:
            print(f"{lang}: script has no shaping rules, skipped"); continue
        path = out / f"{lang}.lang"
        kept = [l for l in path.read_text(encoding="utf-8").splitlines() if not l.startswith("shape_")]
        path.write_text("\n".join(kept + lines) + "\n", encoding="utf-8")
        print(f"{lang}: {lines[0]}")


if __name__ == "__main__":
    main()
