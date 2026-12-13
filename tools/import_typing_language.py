#!/usr/bin/env python3
"""Turn a todi18n language into the port's runtime files; never needed by the game itself.

Usage: python tools/import_typing_language.py TODI18N_DIR LANG OUTDIR [PORT_INC]
  1. builds the word banks (tools/builddict.py build dict/LANG ... --lang LANG)
  2. writes OUTDIR/LANG.bank (text) and OUTDIR/LANG.lang (letters)

LANG.bank: "bank NAME COUNT" then COUNT lines "MEASURE FLAGS TEXT". The text uses todi18n's cell codes:
a letter outside ASCII is stored as the ASCII character it takes over (de: a-umlaut = '#', ...).
LANG.lang: "name N", "menu N", "letter CODEPOINT CELL BASE CASE UPPER MARKS|render:CP" lines, "alias CP CP", "ascii CP STRING".
Banks whose record count differs from the port's (order-sensitive modes) are kept only for the main pools.
"""
import os, re, shutil, subprocess, sys, tempfile, tomllib, unicodedata
from pathlib import Path

GLYPH_SIZE, GLYPH_BASELINE, GLYPH_HEIGHT, GLYPH_PAD = 56, 64, 96, 4


def decode_blocks(todwords, data, to_char, runs):
    """Records of a word list whose text is followed by a hidden block (marker, count, count x (start, end, 2-byte code)):
    returns the usual (value, text, glyphs) and puts the characters shown above the text in `runs`[text].
    A text that two records share with different blocks keeps the first (the game finds a word's glyphs by its text)."""
    d = todwords.xor(data)
    recs, i = [], 0
    import struct
    while True:
        value, o_text, o_glyph = struct.unpack_from("<III", d, i)
        if value == 0xffffffff:
            return recs
        i += 12
        text = todwords.cstr(d, o_text)
        block = o_text + len(text) + 1
        items = []
        if d[block] in (1, 3):
            for k in range(d[block + 1]):
                at = block + 2 + 4 * k
                items.append((to_char(bytes(d[at + 2:at + 4])), d[at], d[at + 1]))
        text = text.decode("ascii")
        if text in runs and runs[text] != items:
            continue
        runs[text] = items
        recs.append((value, text, b""))


def rle(raw):
    """Zero runs and literals: a token t < 128 is t+1 literal bytes, t >= 128 is t-127 zero bytes (1..128)."""
    out, i, n = bytearray(), 0, len(raw)
    while i < n:
        if raw[i] == 0:
            j = i
            while j < n and raw[j] == 0 and j - i < 128: j += 1
            out.append(127 + (j - i)); i = j
        else:
            j = i
            while j < n and raw[j] != 0 and j - i < 128: j += 1
            out.append(j - i - 1); out += raw[i:j]; i = j
    return bytes(out)


class Atlas:
    """Shelf-packed alpha atlas of rendered text; glyph id = index."""
    WIDTH = 1024

    def __init__(self, font_path, lang, rtl=False, box=(GLYPH_HEIGHT, GLYPH_BASELINE, GLYPH_PAD)):
        self.height, self.base, self.pad = box
        self.direction = "rtl" if rtl else None
        from PIL import Image, ImageDraw, ImageFont
        self.Image, self.Draw = Image, ImageDraw
        self.font = ImageFont.truetype(font_path, GLYPH_SIZE)
        self.lang = lang
        self.rects, self.ids, self.images = [], {}, []

    def add(self, text, bare=False):
        key = (text, bare)
        if key in self.ids:
            return self.ids[key]
        width = int(self.font.getlength(text, language=self.lang, direction=self.direction)) + 2 * self.pad + 8
        img = self.Image.new("L", (width, self.height), 0)
        draw = self.Draw.Draw(img)
        if bare:
            # a sign on its own: unshaped (the shaper would add a dotted circle), centred in a letter-wide box
            from PIL import ImageFont
            basic = ImageFont.truetype(self.font.path, GLYPH_SIZE, layout_engine=ImageFont.Layout.BASIC)
            canvas = self.Image.new("L", (4 * GLYPH_SIZE, self.height), 0)
            self.Draw.Draw(canvas).text((2 * GLYPH_SIZE, self.base), text, font=basic, fill=255, anchor="ls")
            box = canvas.getbbox()
            if box:
                width = max(GLYPH_SIZE * 2 // 3, box[2] - box[0] + 2 * self.pad)
                img = self.Image.new("L", (width, self.height), 0)
                img.paste(canvas.crop((box[0], 0, box[2], self.height)), ((width - (box[2] - box[0])) // 2, 0))
        else:
            draw.text((self.pad, self.base), text, font=self.font, fill=255, anchor="ls", language=self.lang, direction=self.direction)
        self.ids[key] = len(self.images)
        self.images.append(img)
        return self.ids[key]

    def add_joined(self, ch, joins_prev, joins_next):
        """A letter of a joined script in the form its neighbours give it, in a cell as wide as the font size: the
        advance of the shaped letter is stretched (joining shapes touch the cell edges, so neighbours meet) and a
        letter that joins only one side sits against that side."""
        key = (ch, joins_prev, joins_next)
        if key in self.ids:
            return self.ids[key]
        text = ("\u200d" if joins_prev else "") + ch + ("\u200d" if joins_next else "")
        advance = max(1, int(round(self.font.getlength(text, language=self.lang, direction="rtl"))))
        canvas = self.Image.new("L", (advance + 2 * self.pad, self.height), 0)
        self.Draw.Draw(canvas).text((self.pad, self.base), text, font=self.font, fill=255, anchor="ls",
                                    language=self.lang, direction="rtl")
        glyph = canvas.crop((self.pad, 0, self.pad + advance, self.height))
        cell = GLYPH_SIZE
        if joins_prev and joins_next: target = cell
        elif joins_prev or joins_next: target = min(cell, int(advance * 1.5))
        else: target = min(cell, int(advance * 1.15))
        glyph = glyph.resize((max(1, target), self.height), self.Image.LANCZOS)
        img = self.Image.new("L", (cell, self.height), 0)
        if joins_prev and not joins_next: x = cell - target          # RTL: the previous letter is on the right
        elif joins_next and not joins_prev: x = 0
        else: x = (cell - target) // 2
        img.paste(glyph, (x, 0))
        self.ids[key] = len(self.images)
        self.images.append(img)
        return self.ids[key]

    def pack(self):
        import struct
        x = y = row = 0
        placed = []
        for img in self.images:
            w, h = img.size
            if x + w > self.WIDTH:
                x, y, row = 0, y + row, 0
            placed.append((x, y, w, h)); x += w; row = max(row, h)
        height = 1
        while height < y + row: height *= 2
        sheet = self.Image.new("L", (self.WIDTH, height), 0)
        for img, (px, py, _w, _h) in zip(self.images, placed):
            sheet.paste(img, (px, py))
        data = b"HGL2" + struct.pack("<III", self.WIDTH, height, len(placed))
        data += b"".join(struct.pack("<HHHH", *r) for r in placed) + rle(sheet.tobytes())
        return data


def add_ascii(atlas, prof, extra):
    """Printable ASCII that is not a letter cell (the punctuation that stays) gets its own glyph from the same font."""
    cells = {d["cell"] for d in prof.get("letters", {}).values()}
    if prof.get("joins") is None and any(d.get("joins") for d in prof.get("letters", {}).values()):
        cells |= {c.lower() for c in cells}
    for c in range(33, 127):
        if chr(c) not in cells and not any(line.startswith(f"glyphcell {c} ") for line in extra):
            extra.append(f"glyphcell {c} {atlas.add_joined(chr(c), False, False) if atlas.direction else atlas.add(chr(c))}")


CELL_SCALE, CELL_PAD = 1, 1   # the 13x16 cells stay at their own size: the GPU filters them bilinearly like the game does; 1 transparent row/column around


def latin_cells(todi, lang, out, extra):
    """Latin script: the language's extra letters exactly as todi18n's font tool draws them into the word-font sheet
    (tools/todfont.py: base letter + marks, narrowed sharp s, ...), as an alpha atlas lang/LANG.cells. The game lays these over
    the model text instead of composing the letters from models (which made the sharp s a narrowed B).
    The sheet is the original game's tex/tod_boxetc.bin (env TOD_BOXETC, default: the RIP copy in ~/tod-work)."""
    sys.path.insert(0, str(todi / "tools"))
    import todfont, todlang, todtex
    from PIL import Image
    src = Path(os.environ.get("TOD_BOXETC", Path.home() / "tod-work/The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd/tex/tod_boxetc.bin"))
    profile = todlang.load(lang)
    if not profile.letters:
        return
    sheet = todfont.Sheet(todtex.unpack(src.read_bytes()))
    glyphs = todfont.build(sheet, profile)
    rows, cols = todfont.CELL_H, 13
    atlas = Atlas("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", None)
    for cell, alpha in glyphs.items():
        img = Image.new("L", (cols + 2 * CELL_PAD, rows + 2 * CELL_PAD), 0)
        for y, row in enumerate(alpha):
            for x, v in enumerate(row):
                img.putpixel((x + CELL_PAD, y + CELL_PAD), v * 17)
        img = img.resize((img.width * CELL_SCALE, img.height * CELL_SCALE), Image.BILINEAR)
        atlas.ids[(cell, False)] = len(atlas.images)
        atlas.images.append(img)
        extra.append(f"glyphcell {ord(cell)} {atlas.ids[(cell, False)]}")
    atlas.height = (rows + 2 * CELL_PAD) * CELL_SCALE
    (out / f"{lang}.cells").write_bytes(atlas.pack())
    extra.append(f"overlay {atlas.height} {atlas.height} {rows + 2 * CELL_PAD} {CELL_PAD}")


# Classes of the akshara patterns in todi18n's tools/todakshara.py (hex ranges), written to LANG.lang so the game can split and shape a word
# the importer never saw (a word the player typed in Configuration Mode). `style` selects the pattern: default, tamil, javanese.
SHAPE_CLASSES = {
    "devanagari": ("default", {"cons": "0915-0939 0958-095F", "nukta": "093C", "virama": "094D", "signs": "093E-094C 0962-0963 0955-0957",
                               "marks": "0900-0903", "vowels": "0904-0914 0960-0961"}),
    "bengali": ("default", {"cons": "0995-09B9 09DC-09DF", "nukta": "09BC", "virama": "09CD", "signs": "09BE-09CC 09D7 09E2-09E3",
                            "marks": "0981-0983", "vowels": "0985-0994 09CE 09E0-09E1"}),
    "telugu": ("default", {"cons": "0C15-0C39 0C58-0C59", "nukta": "0C3C", "virama": "0C4D", "signs": "0C3E-0C4C 0C55-0C56 0C62-0C63",
                           "marks": "0C00-0C03", "vowels": "0C05-0C14 0C60-0C61"}),
    "tamil": ("tamil", {"cons": "0B95-0BB9", "virama": "0BCD", "signs": "0BBE-0BCC 0BD7", "marks": "0B82-0B83", "vowels": "0B85-0B94"}),
    "javanese": ("javanese", {"cons": "A98F-A9B2", "virama": "A9C0", "signs": "A9B4-A9BF", "marks": "A980-A983", "vowels": "A984-A98E"}),
}
SHAPE_CLASSES["marathi"] = SHAPE_CLASSES["devanagari"]
# Korean: compatibility jamo as typed; the game composes the syllable block of a cluster (tools/todakshara.py hangul_show)
SHAPE_CLASSES["korean"] = ("korean", {"cons": "3131-314E", "vowels": "314F-3163"})


def shape_lines(sc, out):
    """Copies the script's font to OUT/fonts and returns the `shape_*` lines of LANG.lang (none for scripts without rules, e.g. Korean)."""
    if sc.name not in SHAPE_CLASSES:
        return []
    style, classes = SHAPE_CLASSES[sc.name]
    (out / "fonts").mkdir(exist_ok=True)
    font = Path(sc.font)
    shutil.copyfile(font, out / "fonts" / font.name)
    return [f"shape_font fonts/{font.name}", f"shape_lang {sc.lang}", f"shape_style {style}"] + [f"shape_class {k} {v}" for k, v in classes.items()]


def main():
    todi, lang, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
    inc = Path(sys.argv[4]) if len(sys.argv) > 4 else Path(__file__).resolve().parents[1] / "src/game/typing_word_data.inc"
    sys.path.insert(0, str(todi / "tools"))
    import todwords
    port = {n: int(c) for n, _g, _l, _f, c in
            re.findall(r'\{"(Z[A-Z0-9]+)", (\d+), (\d+), (\d+), (\d+)\}', inc.read_text())}
    out.mkdir(parents=True, exist_ok=True)
    prof = tomllib.loads((todi / "lang" / f"{lang}.toml").read_text(encoding="utf-8"))
    hidden, runs, atlas_h = None, {}, None
    if prof.get("hanzi") or prof.get("vietnamese"):
        # The word is the reading typed on the Latin keys; the characters shown above it are in a hidden block after its text.
        sys.path.insert(0, str(todi / "tools"))
        import todhanzi, todviet
        if prof.get("japanese"):
            hidden = lambda code: code.decode("cp932")
        elif prof.get("vietnamese"):
            table = {v.to_bytes(2, "big"): k for k, v in todviet.sjis_table().items()}
            hidden = lambda code: table[code]
        else:
            table = {v.to_bytes(2, "big"): k for k, v in todhanzi.sjis_table(prof.get("hanzi_set", "gb")).items()}
            hidden = lambda code: table.get(code) or code.decode("shift_jis")
        atlas_h = Atlas("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf" if prof.get("vietnamese")
                        else "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf", "vi" if prof.get("vietnamese") else "zh",
                        box=(GLYPH_HEIGHT, GLYPH_BASELINE, GLYPH_PAD) if prof.get("vietnamese") else (64, 52, 1))
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, "-I", str(todi / "tools/builddict.py"), "build", str(todi / "dict" / lang), tmp,
                        "--lang", lang], check=True, stdout=subprocess.DEVNULL)
        lines, kept, skipped = [], 0, []
        for f in sorted(Path(tmp).glob("*.bin")):
            name = f.stem.upper()
            if name not in port:
                skipped.append(name); continue
            recs = todwords.decode(f.read_bytes())
            if hidden:
                recs = decode_blocks(todwords, f.read_bytes(), hidden, runs)
            # Only the main pools and boss lines are picked at random; the others pair records up or index them.
            if not name.startswith(("Z000", "ZB")) and len(recs) != port[name]:
                skipped.append(name); continue
            lines.append(f"bank {name} {len(recs)}")
            for value, text, _g in recs:
                lines.append(f"{value & 0xffff} {value >> 16} {text}")
                if hidden and text in runs:
                    lines.append("@ " + " ".join(f"{atlas_h.add(ch)}:{a}:{b}" for ch, a, b in runs[text]))
            kept += 1
    extra = []
    glyph_mode = prof.get("akshara") or prof.get("rtl") or prof.get("scale") == "font"
    if glyph_mode:
        # The built-in word banks (single keys, short words, abbreviations) are English and use ASCII letters this
        # language has taken over: make them from the language's own pool.
        pool, seen = [], set()
        for line in lines:
            m = re.match(r"(\d+) (\d+) (.+)$", line)
            if m and m.group(3) not in seen and 2 <= len(m.group(3)) <= 3 and " " not in m.group(3):
                seen.add(m.group(3)); pool.append((int(m.group(1)), m.group(3)))
        pool.sort(key=lambda r: (len(r[1]), r[0], r[1]))
        letters = [d["cell"] for ch, d in prof["letters"].items()][:26]  # the first (consonant) letters
        builtin = [("KEYS", [(5, c) for c in letters]), ("SHORT", pool[:41]), ("ABBREVIATIONS", pool[41:101])]
        for name, records in builtin:
            lines.append(f"bank {name} {len(records)}")
            lines += [f"{v} 0 {t}" for v, t in records]
    if prof.get("rtl"):
        # Right to left, joined letters (Arabic, Persian, Urdu ...): a glyph per letter in the form its neighbours give it
        # (typed line) and the shaped word (reference line). Cells are drawn from the right edge by the game.
        tag = {"ar": "ar", "arz": "ar", "apc": "ar", "fa": "fa", "ur": "ur", "pa": "pa-Arab"}.get(lang, lang)
        atlas = Atlas(prof["font"], tag, rtl=True)
        by_cell, dual = {}, set()
        for ch, d in prof["letters"].items():
            by_cell[d["cell"]] = ch
            if d.get("joins"):
                by_cell[d["cell"].lower()] = ch  # the lower-case cell is the shape joined to the next letter
                dual.add(ch)
            extra.append(f"glyphcell {ord(d['cell'])} {atlas.add_joined(ch, False, False)}")
        letters_set = set(by_cell.values()) - {"\u0621"}  # hamza joins nothing
        out_lines, cache = [], {}
        for line in lines:
            out_lines.append(line)
            if not re.match(r"\d+ \d+ ", line):
                continue
            text = line.split(" ", 2)[2]
            if text not in cache:
                ar = "".join(by_cell.get(c, c) for c in text)
                forms = []
                for i, ch in enumerate(ar):
                    if ch not in by_cell.values():
                        forms.append(-1); continue
                    before = i > 0 and ar[i - 1] in dual and ch in letters_set
                    after = ch in dual and i + 1 < len(ar) and ar[i + 1] in letters_set
                    forms.append(atlas.add_joined(ch, before, after))
                cache[text] = ["& " + " ".join(map(str, forms))]
            out_lines += cache[text]
        lines = out_lines
        # Every shape of every letter, so the game can join a word the importer never saw (one the player typed in Configuration Mode):
        # `rtl_letter CODEPOINT DUAL JOINABLE` (hamza joins nothing) and `form CODEPOINT AFTER_PREVIOUS BEFORE_NEXT GLYPH`.
        for ch in prof["letters"]:
            joinable, is_dual = ch in letters_set, ch in dual
            extra.append(f"rtl_letter {ord(ch)} {int(is_dual)} {int(joinable)}")
            for before in ((False, True) if joinable else (False,)):
                for after in ((False, True) if is_dual else (False,)):
                    extra.append(f"form {ord(ch)} {int(before)} {int(after)} {atlas.add_joined(ch, before, after)}")
        add_ascii(atlas, prof, extra)
        (out / f"{lang}.atlas").write_bytes(atlas.pack())
        extra += [f"glyphs {GLYPH_BASELINE} {GLYPH_HEIGHT} {GLYPH_SIZE} {GLYPH_PAD}", "rtl 1"]
    elif prof.get("scale") == "font":
        # Cyrillic, Georgian: every letter cell is one glyph of a TrueType font (no shaping)
        atlas = Atlas("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", lang.split("-")[0])
        by_cell = {d["cell"]: ch for ch, d in prof["letters"].items()}
        for ch, d in prof["letters"].items():
            extra.append(f"glyphcell {ord(d['cell'])} {atlas.add(ch)}")
        add_ascii(atlas, prof, extra)
        (out / f"{lang}.atlas").write_bytes(atlas.pack())
        extra += [f"glyphs {GLYPH_BASELINE} {GLYPH_HEIGHT} {GLYPH_SIZE} {GLYPH_PAD}"]
    elif prof.get("akshara"):
        sys.path.insert(0, str(todi / "tools"))
        import todakshara
        sc = todakshara.SCRIPTS[prof.get("script", "devanagari")]
        atlas = Atlas(sc.font, sc.lang)
        by_cell = {d["cell"]: ch for ch, d in prof["letters"].items()}
        for ch, d in prof["letters"].items():
            gid = atlas.add(ch, bare=not sc.akshara.fullmatch(ch) or unicodedata.category(ch).startswith("M"))
            extra.append(f"glyphcell {ord(d['cell'])} {gid}")
        out_lines, cache = [], {}
        for line in lines:
            out_lines.append(line)
            if not re.match(r"\d+ \d+ ", line):
                continue
            text = line.split(" ", 2)[2]
            if text not in cache:
                deva = "".join(by_cell.get(c, c) for c in text)
                runs, pos = [], 0
                for m in sc.akshara.finditer(deva):
                    piece = m.group(0)
                    if not piece.isspace():
                        runs.append(f"{atlas.add(sc.show(piece) if sc.show else piece)}:{pos}")
                    pos += len(piece)
                cache[text] = "@ " + " ".join(runs)
            out_lines.append(cache[text])
        lines = out_lines
        add_ascii(atlas, prof, extra)
        (out / f"{lang}.atlas").write_bytes(atlas.pack())
        extra += [f"glyphs {GLYPH_BASELINE} {GLYPH_HEIGHT} {GLYPH_SIZE} {GLYPH_PAD}"] + shape_lines(sc, out)
    if hidden:
        # Complete sets (appended after the glyphs the word lists use, so no existing id moves): lets users write new words.
        if prof.get("japanese"):
            for c in list(range(0x3041, 0x3097)) + list(range(0x30a1, 0x30fb)) + [0x30fc, 0x3001, 0x3002, 0x30fb, 0x300c, 0x300d, 0xff01, 0xff1f]:
                atlas_h.add(chr(c))
        elif prof.get("vietnamese"):
            for ch in todviet.letters():   # ASCII letters, every Vietnamese letter with every tone, digits, the typed punctuation
                atlas_h.add(ch)
        # LANG.map: code point -> glyph id of every single-character glyph (same format as ui.map / names.map)
        ml = [f"glyphs {atlas_h.base} {atlas_h.height} {GLYPH_SIZE} {atlas_h.pad}"]
        ml += [f"{ord(t)} {i}" for (t, bare), i in sorted(atlas_h.ids.items(), key=lambda kv: kv[1]) if len(t) == 1]
        (out / f"{lang}.map").write_text("\n".join(ml) + "\n", encoding="utf-8")
        (out / f"{lang}.atlas").write_bytes(atlas_h.pack())
        extra += [f"glyphs {atlas_h.base} {atlas_h.height} {GLYPH_SIZE} {atlas_h.pad}", "reference_only 1"]
        if prof.get("vietnamese"):
            extra.append("telex 1")   # the typed line is Telex: the tone key ends a syllable and belongs to no letter (see typing_dictionary.cpp)
    if not (glyph_mode or hidden):
        latin_cells(todi, lang, out, extra)
    (out / f"{lang}.bank").write_text("\n".join(lines) + "\n", encoding="utf-8")
    cp = lambda s: ord(s) if s else 0
    l = [f"name {prof['name']}", f"menu {prof['menu']}"] + extra
    for ch, d in prof.get("letters", {}).items():
        if "marks" in d: how = ",".join(d["marks"])
        elif "parts" in d: how = "parts:" + d["parts"]
        elif prof.get("akshara") or prof.get("rtl"): how = "glyph"  # drawn from the atlas
        else: how = "narrow"  # drawn from the `like` letter's model, narrowed (sharp s)
        base = d.get("base") or d.get("like")
        l.append(f"letter {cp(ch)} {cp(d['cell'])} {cp(base)} {cp(d.get('case'))} {int(ch.isupper())} {how}")
    for k, target in prof.get("keys", {}).items():  # Latin keys that type this language's letters (Korean 2-set on a US keyboard)
        l.append(f"key {ord(k)} {cp(target)}")
    for a, b in prof.get("aliases", {}).items():
        l.append(f"alias {cp(a)} {cp(b)}")
    for ch, s in prof.get("ascii", {}).items():
        l.append(f"ascii {cp(ch)} {s}")
    (out / f"{lang}.lang").write_text("\n".join(l) + "\n", encoding="utf-8")
    print(f"{lang}: {kept} banks kept, {len(skipped)} dropped ({' '.join(skipped[:8])}...)")

if __name__ == "__main__":
    main()
