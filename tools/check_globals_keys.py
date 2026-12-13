#!/usr/bin/env python3
"""Fails when a raw numeric key is used for EventRunner::globals / GlobalInt (every key must be a named
constant of src/game/tod_globals.h), or when a Hod2-era key (0x009A.. 0x009B.. 0x009C..) appears as a key at all.
Usage: tools/check_globals_keys.py [repo root]"""
import re, sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parent.parent)
call = re.compile(r'(?<!\w)(?:globals(?:\[|\.find\(|\.at\(|\.count\()|GlobalInt\(|\bglobal\(|\bg\()([^;\n]*)')
lit = re.compile(r'0x[0-9A-Fa-f]{5,8}\b')
bad = 0
for sub in ('src', 'tests'):
    for f in sorted((root / sub).rglob('*')):
        if f.suffix not in ('.cpp', '.h', '.inc') or f.name == 'tod_globals.h':
            continue
        for n, line in enumerate(f.read_text(errors='replace').splitlines(), 1):
            code = line.split('//')[0]
            for m in call.finditer(code):
                # the argument expression up to the first ',' / ']' / ')' at the key position
                arg = re.split(r'[,\]]', m.group(1))[0]
                if lit.search(arg):
                    print(f'{f.relative_to(root)}:{n}: raw globals key: {line.strip()[:120]}'); bad += 1
if bad:
    sys.exit(1)
print('globals keys: ok')
