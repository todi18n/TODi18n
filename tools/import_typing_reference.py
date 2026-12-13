#!/usr/bin/env python3
"""Build `typing_reference.bank` (format TOTDREF1, version 6) from the pristine TOD game folder, offline.

    python tools/import_typing_reference.py TOD_DIR OUT.bank [--report report.json]

TOD_DIR is a copy of the pristine English TOD folder (Tod_e.exe, cam/ coli/ evt/ mot/ pol/ tex/ sound/ word/).  Nothing else
is read: no HOTD2 executable, no HOTD2 data, no model map.  The executable is input to this tool only; the bank holds data,
never code.  Run it with an interpreter that has Pillow and numpy if tex_export needs them (the wordmark decode), e.g.
~/tod-work/xvenv/bin/python -I.

Phase 3 identity rule: every id in the bank is the Tod id.  Event programs are copied byte for byte from evt/*.bin (the old
conversion only rewrote ids: camera + 0x4000, file ids + 0x10000, model / motion / pol / tex / motion-file ids to HOTD2
numbers), cameras, motions, resources, sprites, rewards, sound ids and civilian programs all carry Tod numbering.  The sections
that only existed to translate between the two numberings are written with identity content or empty, see
docs/tod-parity/phase3/BANK-FORMAT-CHANGES.md.
"""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).parent))
import typing_layouts as L
from typing_civilian import prepare_civilian_bank
from typing_name_font import prepare_name_font

SOURCE_COMMON = 0x0CEB5800
SOURCE_STAGE = 0x0CEB5A00
VERSION = 6
WORDMARK_FILE = 0x10301  # generated resources: not TOD files, ids above every TOD file index

# event programs: bank mode -> evt file; VM mode indexing the route table (0..5 = st1..6, 6 tra, 7 trn, 8 les, 11 end, 12 adv, 13 adv2)
STAGES = [(0, "st1evtbl.bin", 0), (1, "st2evtbl.bin", 1), (2, "st3evtbl.bin", 2), (3, "st4evtbl.bin", 3),
          (4, "st5evtbl.bin", 4), (5, "st6evtbl.bin", 5), (7, "trnevtbl.bin", 7), (9, "endevtbl.bin", 11),
          (6, "traevtbl.bin", 6), (8, "lesevtbl.bin", 8), (10, "advevtbl.bin", 12), (11, "adv2evtbl.bin", 13)]

HERE = Path(__file__).parent
MANIFEST = HERE / "typing_bank_resources.txt"


class Executable:
    """Memory image of a PE file (sections at their virtual addresses), read only."""

    def __init__(self, path: Path):
        raw = path.read_bytes()
        L.check_executable(raw)
        pe = struct.unpack_from("<I", raw, 0x3C)[0]
        sections, optional = struct.unpack_from("<H", raw, pe + 6)[0], struct.unpack_from("<H", raw, pe + 20)[0]
        self.base = struct.unpack_from("<I", raw, pe + 24 + 28)[0]
        size = struct.unpack_from("<I", raw, pe + 24 + 56)[0]
        headers = struct.unpack_from("<I", raw, pe + 24 + 60)[0]
        image = bytearray(size)
        image[:headers] = raw[:headers]
        for i in range(sections):
            o = pe + 24 + optional + i * 40
            virtual_size, va, raw_size, raw_at = struct.unpack_from("<IIII", raw, o + 8)
            n = min(raw_size, virtual_size) if virtual_size else raw_size
            image[va:va + n] = raw[raw_at:raw_at + n]
        self.image = bytes(image)
        self.sha256 = hashlib.sha256(raw).hexdigest()

    def read(self, va: int, fmt: str):
        return struct.unpack_from(fmt, self.image, va - self.base)

    def u32(self, va: int) -> int:
        return self.read(va, "<I")[0]

    def i16(self, va: int) -> int:
        return self.read(va, "<h")[0]

    def string(self, va: int) -> str:
        if not self.base <= va < self.base + len(self.image):
            return ""
        raw = self.image[va-self.base:va-self.base+128].split(b"\0", 1)[0]
        return raw.decode("ascii", errors="replace")

    def names(self, table: int, maximum=1024):
        out = {}
        misses = 0
        for i in range(1, maximum):
            name = self.string(self.u32(table + i*4))
            if name.endswith(".bin"):
                out[i] = name
                misses = 0
            else:
                misses += 1
                if misses == 8:
                    break
        return out


def source_palette(exe, file, index):
    """Prepare the uploaded palette index, including the PC loader's bank offset."""
    # Model texture files 1..355 use 0x4BEAF0 (callers 0x487D84/0x48816C/
    # 0x4882B0), without a selected bank: 0x4BE668 uses default bank 0.
    # Sprite files begin with scr_common.bin at 356. Their loader calls
    # 0x492B20, which adds one to the inner 0x492B40 selection rule.
    return 0 if file < 0x164 else source_palette_rule(exe, file, index) + 1


def source_palette_rule(exe, file, index):
    """Inner 0x492B40 rule; its return is not itself the uploaded bank index."""
    if not 0x164 <= file <= 0x222:
        return 0
    category = exe.image[L.PALETTE_CATEGORY-exe.base+file-0x164]
    rule = exe.u32(L.PALETTE_RULES+category*4)
    constants = {0x492B63:1,0x492B69:33,0x492B7C:10,0x492B82:11,
                 0x492C4E:20,0x492C54:27,0x492C67:26,0x492CE1:48,
                 0x492CE7:52,0x492CED:53,0x492CF3:54,0x492CF9:55,
                 0x492CFF:56,0x492D05:57,0x492D0B:0,0x492CC7:45}
    if rule in constants:
        return constants[rule]
    tables = L.PALETTE_TABLES
    if rule in tables:
        return exe.image[tables[rule]-exe.base+index]
    if rule == 0x492B88: return 13 if index > 109 else 43
    if rule == 0x492B9C: return 16 if index == 17 else 0
    if rule == 0x492BBA: return 16 if index == 23 else 0
    if rule == 0x492BCB: return 19 if index <= 13 else 0
    if rule == 0x492BDC: return 16 if index <= 6 else 0
    if rule == 0x492BED: return 18 if index in (3,5,6) else 0
    if rule == 0x492C17:
        return 49 if index == 1 else 50 if 44 <= index <= 56 else 51 if 3 <= index <= 15 else 0
    if rule == 0x492C6D: return min(32,28+index//75)
    if rule == 0x492CCD: return 47 if 43 <= index <= 56 else 0
    raise ValueError(f"unsupported palette rule {rule:08X}")


def prepare_wordmark(source, root):
    """Keep the original title lettering while removing its separate character.

    The five title strips are stored bottom-up. The character's body is a
    separate alpha component; its hand touches the wordmark's shadow. Remove
    that component and the verified hand-only alpha rectangles. Every retained
    ARGB4444 texel is unchanged from scr_title.bin.
    """
    from prs import decompress
    from tex_export import decode_texture

    file = L.TITLE_FILE
    if source.string(source.u32(L.TEX_NAMES+file*4)) != "scr_title.bin":
        raise ValueError("unexpected English PC title resource")
    packed = (root/"tex"/"scr_title.bin").read_bytes()
    raw = decompress(packed[4:])
    if len(raw) != struct.unpack_from("<I", packed)[0]:
        raise ValueError("invalid original title texture stream")
    descriptors = source.u32(L.TEXTURE_DESCRIPTORS+file*4)
    pixels = [0] * (640*512)
    for strip in range(5):
        width, height, fmt, offset, texture = source.read(descriptors+(86+strip)*16, "<hhIII")
        if (width, height, fmt, texture) != (128, 512, 0x902, 5236+strip):
            raise ValueError("unexpected English PC logo strip descriptor")
        _, _, texels = decode_texture(raw, {"w":width, "h":height, "fmt":fmt, "offset":offset})
        for y in range(512):
            at = y*640+strip*128
            pixels[at:at+128] = texels[(511-y)*128:(512-y)*128]

    # A source character pixel lies beyond the right edge of the wordmark.
    # Flood its alpha component instead of erasing an arbitrary rectangle,
    # which would also cut the trademark and lettering's drop shadow.
    seed = next((y*640+x for y in range(512) for x in range(512,640)
                 if pixels[y*640+x] >> 12), None)
    if seed is None:
        raise ValueError("original title character component not found")
    pending = [seed]
    removed = {seed}
    for pixel in pending:
        x, y = pixel%640, pixel//640
        for dx, dy in ((-1,0),(1,0),(0,-1),(0,1),(-1,-1),(1,-1),(-1,1),(1,1)):
            nx, ny = x+dx, y+dy
            index = ny*640+nx
            if 0 <= nx < 640 and 0 <= ny < 512 and index not in removed and pixels[index] >> 12:
                removed.add(index)
                pending.append(index)
    bounds = (min(i%640 for i in removed), min(i//640 for i in removed),
              max(i%640 for i in removed)+1, max(i//640 for i in removed)+1)
    if len(removed) != 19619 or bounds != (434,1,589,317):
        raise ValueError("unexpected English PC character alpha component")
    for pixel in removed:
        pixels[pixel] = 0
    hand_pixels = 0
    hand_rectangles = ((386,55,487,85),(428,85,487,94),(464,94,487,101))
    for left, top, right, bottom in hand_rectangles:
        for y in range(top,bottom):
            for x in range(left,right):
                index=y*640+x
                hand_pixels+=bool(pixels[index]>>12)
                pixels[index]=0
    if hand_pixels != 1489:
        raise ValueError("unexpected English PC attached-hand alpha pixels")
    visible = [i for i, pixel in enumerate(pixels) if pixel >> 12]
    bounds = (min(i%640 for i in visible), min(i//640 for i in visible),
              max(i%640 for i in visible)+1, max(i//640 for i in visible)+1)
    if bounds != (9,17,498,321):
        raise ValueError("unexpected English PC wordmark bounds")
    width, height = 512, 320
    output = bytearray(width*height*2)
    for pixel in visible:
        x, y = pixel%640-9, pixel//640-17
        struct.pack_into("<H", output, ((height-1-y)*width+x)*2, pixels[pixel])
    encoded = struct.pack("<I", len(output)) + b"".join(
        b"\xff"+output[i:i+8] for i in range(0,len(output),8)) + b"\x02\x00\x00"
    descriptor = struct.pack("<hhIII", width, height, 0x902, 0, 0x70000001)
    resource = (1,WORDMARK_FILE,"typing_wordmark.bin",encoded,(),descriptor,b"\0",b"")
    metadata = {"sprite":0xFD4,"file":WORDMARK_FILE,"texture":0x70000001,
                "width":width,"height":height,"source_file":"scr_title.bin",
                "source_textures":[5236,5237,5238,5239,5240],
                "source_wordmark_bounds":list(bounds),"removed_character_pixels":len(removed),
                "removed_attached_hand_pixels":hand_pixels,"hand_mask_rectangles":hand_rectangles,
                "prepared_texels_sha256":hashlib.sha256(output).hexdigest()}
    return resource, (WORDMARK_FILE,0x70000001), metadata



def prepare_audio(source, root):
    """Sound ids -> path relative to the game folder, `sound/` + the table's name lowercased ('\\' -> '/', empty parts dropped).

    No payloads are carried: every file is in the TOD folder.  A name that ends in `_off.wav` may be absent (the stop command
    still runs before the absent OFF file); any other missing file is an error.
    """
    def clean(path):
        return "/".join(part for part in path.replace("\\", "/").lower().split("/") if part)

    def text(address, size):
        return source.image[address-source.base:address-source.base+size].split(b"\0", 1)[0].decode("ascii")

    present = {clean(str(p.relative_to(root/"sound"))) for p in (root/"sound").rglob("*") if p.is_file()}
    loops, offs = [], []
    for base, values in ((L.SOUND_LOOPS, loops), (L.SOUND_OFFS, offs)):
        for i in range(128):
            value = source.u32(base+i*4)
            if value == 0xFFFFFFFF:
                break
            values.append(value)
        else:
            raise ValueError("unterminated original sound loop table")
    entries = []

    def entry(sound, name, flags):
        name = clean(name)
        if not name:
            entries.append((sound, flags, ""))
            return
        if name not in present and not name.endswith("_off.wav"):
            raise ValueError(f"missing original sound payload: {name}")
        entries.append((sound, flags, "sound/" + name))

    # 332 authored file records. The following data is the loop table, not a sound record.
    for i in range(332):
        address = L.SE_TABLE+i*52
        sound = source.u32(address)
        entry(sound, "SE/"+text(address+4, 48), (1 if sound in loops else 0) | (2 if sound in offs else 0))
    for i in range(744):
        address = L.VOICE_TABLE+i*36
        entry(0x20000000+i, "" if source.i16(address+2) == -1 else "Voice/"+text(address+4, 32), 0)
    for base, count, alternate in ((L.BGM_TABLE, 42, False), (L.BGM_ALT_TABLE, 20, True)):
        for i in range(count):
            sound = 0x10000000+i
            pointer = source.u32(base+i*4)
            entry(sound | (0x80000000 if alternate else 0), "" if not pointer else "BGM/"+source.string(pointer),
                  0 if sound in (0x10000009, 0x10000025) else 1)
    # Snd_PlayVoiceLine 0x004234C0 uses this independent group/player selector.
    def span(start, end):
        return source.image[start-source.base:end-source.base]
    dialogue = (span(L.DIALOGUE_CHOICES, L.DIALOGUE_RECORDS), span(L.DIALOGUE, L.DIALOGUE_CHOICES),
                span(L.DIALOGUE_RECORDS, L.DIALOGUE_SEGMENTS), span(L.DIALOGUE_SEGMENTS, L.DIALOGUE_SEGMENTS+402*8),
                span(L.GLYPH_MAP, L.GLYPH_MAP+128*2))
    return entries, dialogue


class EventFile:
    """Scene directory of a stage program (the table at SOURCE_STAGE that points at the variant tables)."""

    def __init__(self, common: bytes, stage: bytes):
        self.common, self.stage = common, stage

    def u32(self, address: int):
        data, base = (self.stage, SOURCE_STAGE) if address >= SOURCE_STAGE else (self.common, SOURCE_COMMON)
        offset = address-base
        if offset < 0 or offset+4 > len(data):
            return None
        return struct.unpack_from("<I", data, offset)[0]

    def scene_count(self) -> int:
        count = 0
        for scene in range(256):
            variants = self.u32(SOURCE_STAGE+scene*4)
            if variants in (None, 0xFFFFFFFE):
                break
            if variants == 0xFFFFFFFF:
                continue  # chapter boundary; only -2 ends the directory
            if not SOURCE_COMMON <= variants < SOURCE_STAGE+len(self.stage):
                raise ValueError(f"invalid scene {scene} variant table {variants:08X}")
            for variant in range(128):
                script = self.u32(variants+variant*4)
                if script in (None, 0xFFFFFFFF):
                    break
                if script:
                    count = scene + 1
        return count


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source", type=Path, help="pristine TOD game folder (Tod_e.exe, cam coli evt mot pol tex sound word)")
    parser.add_argument("output", type=Path, help="prepared bank to write; never an executable")
    parser.add_argument("--report", type=Path, help="JSON report of what the bank holds")
    parser.add_argument("--all-resources", action="store_true",
                        help="carry every pol and tex file (default: the set listed in tools/typing_bank_resources.txt)")
    args = parser.parse_args()
    source = Executable(args.source/"Tod_e.exe")
    issues = []

    def issue(kind, **fields):
        row = {"kind": kind, **fields}
        if row not in issues:
            issues.append(row)

    pol_names = source.names(L.POL_NAMES, (L.TEX_NAMES-L.POL_NAMES)//4)
    tex_names = source.names(L.TEX_NAMES, (L.MOTION_NAMES-L.TEX_NAMES)//4)
    tex_by_name = {name: index for index, name in tex_names.items()}

    # Motions: every Tod motion id of every mot file maps to itself; the clips stay in mot/ (no extra clips).
    motion_ids = set()
    for index in source.names(L.MOTION_NAMES, (L.CAMERA_NAMES-L.MOTION_NAMES)//4):
        count = source.i16(L.MOTION_COUNTS+index*2)
        motion_ids.update(source.read(source.u32(L.MOTION_IDS+index*4), "<"+"h"*count))
    motions = sorted(motion_ids)

    # Models: every id of every pol file's list maps to itself.
    models = {0}
    for index in pol_names:
        count = source.i16(L.MODEL_COUNTS+index*2)
        if not 0 <= count < 4096:
            raise ValueError("invalid model id table count")
        models.update(i for i in source.read(source.u32(L.MODEL_IDS+index*4), "<"+"h"*count) if i > 0)

    civilian_data, civilian_scripts = prepare_civilian_bank(source, motion_ids, issue)

    # Event programs, byte for byte.
    common = (args.source/"evt/comevtbl.bin").read_bytes()
    stages = []
    for mode, event_file, vm_mode in STAGES:
        stage = (args.source/"evt"/event_file).read_bytes()
        scenes = EventFile(common, stage).scene_count()
        route_address = source.u32(L.ROUTES+vm_mode*4)-source.base
        routes = source.image[route_address:route_address+(scenes+1)*8]
        stages.append((mode, common, stage, routes))

    cameras = []
    for index, name in source.names(L.CAMERA_NAMES, 24).items():
        count = source.i16(L.CAMERA_COUNTS+index*2)
        ids = source.read(source.u32(L.CAMERA_IDS+index*4), "<"+"h"*count)
        cameras.append((list(ids), (args.source/"cam"/name).read_bytes()))

    # Sprites: Tod sprite id -> (tex file index, texture id).
    sprites, sprite_files = [], set()
    for sprite in range(L.SPRITE_COUNT):
        file = source.u32(L.SPRITE_FILES+sprite*4)
        texture = source.u32(L.SPRITE_TEXTURES+sprite*4)
        if file not in tex_names:
            raise ValueError(f"sprite {sprite} references unknown texture file {file}")
        count = source.i16(L.TEXTURE_COUNTS+file*2)
        start = source.u32(L.TEXTURE_DESCRIPTORS+file*4)
        if not any(source.u32(start+i*16+12) == (texture & 0x7FFFFFFF) for i in range(count)):
            raise ValueError(f"sprite {sprite} has no matching texture descriptor")
        sprite_files.add(file)
        sprites.append((file, texture))

    # Resources (pol / tex files with their Tod tables). Same set as the shipped bank unless --all-resources.
    manifest = {line.strip() for line in MANIFEST.read_text().splitlines() if line.strip() and not line.startswith("#")}
    wanted_pol = set(pol_names) if args.all_resources else {
        index for index, name in pol_names.items() if name in manifest}
    wanted_tex = set(tex_names) if args.all_resources else set(sprite_files)
    for index in wanted_pol:
        name = pol_names[index]
        texture = name[4:] if name.startswith("pol_") else name
        if texture in tex_by_name:
            wanted_tex.add(tex_by_name[texture])
    resources = []
    for kind, wanted, names in ((0, wanted_pol, pol_names), (1, wanted_tex, tex_names)):
        for index in sorted(wanted):
            name = names[index]
            texture_table, texture_palettes, canonical, model_list = b"", b"", b"", ()
            if kind == 0:
                count = source.i16(L.MODEL_COUNTS+index*2)
                ids = source.read(source.u32(L.MODEL_IDS+index*4), "<"+"h"*count)
                model_list = tuple(mid if mid > 0 else 0 for mid in ids)
                canonical = bytes(source.i16(L.MODEL_CANONICAL+mid*2) == index for mid in ids)
            else:
                count = source.i16(L.TEXTURE_COUNTS+index*2)
                start = source.u32(L.TEXTURE_DESCRIPTORS+index*4)-source.base
                texture_table = source.image[start:start+count*16]
                if count < 0 or len(texture_table) != count*16:
                    raise ValueError(f"invalid texture metadata: {name}")
                texture_palettes = bytes(source_palette(source, index, i) for i in range(count))
            resources.append((kind, index, name, (args.source/("pol" if kind == 0 else "tex")/name).read_bytes(),
                              model_list, texture_table, texture_palettes, canonical))
    name_font, name_glyphs = prepare_name_font(source, args.source)
    resources.append(name_font)
    sprites.extend(name_glyphs)
    if len(sprites) != 0xFD4:
        raise ValueError("prepared wordmark sprite identity changed")
    wordmark, wordmark_sprite, branding = prepare_wordmark(source, args.source)
    resources.append(wordmark)
    sprites.append(wordmark_sprite)

    palettes = []
    address = L.PALETTES
    while source.i16(address+2) == 16 and source.u32(address+8) > 0:
        start = source.u32(address+4)-source.base
        palettes.append(source.image[start:start+32])
        address += 12
    audio, dialogue = prepare_audio(source, args.source)

    # Challenge rewards use the same three item presentations as 0x0040ADA0.
    rewards = []
    for item in (1, 9, 4):
        rewards.append((item, source.u32(L.REWARD_MODELS+item*4), source.u32(L.REWARD_SPRITES+item*4),
                        source.image[L.REWARD_RECORDS+item*12-source.base:L.REWARD_RECORDS+(item+1)*12-source.base]))

    report = {
        "format": "TOTDREF1", "version": VERSION, "complete": not issues,
        "source_executable_sha256": source.sha256,
        "chapters": 6, "stages": [mode for mode, *_ in stages],
        "cameras": len(cameras), "motion_ids": len(motions), "model_ids": len(models),
        "resources": len(resources), "pol": sum(1 for r in resources if r[0] == 0), "tex": sum(1 for r in resources if r[0] == 1),
        "palette_banks": len(palettes), "sprites": len(sprites), "branding": branding,
        "sound_ids": len(audio), "rewards": len(rewards), "civilian_scripts": len(civilian_scripts),
        "issues": issues,
    }
    out = bytearray(b"TOTDREF1")

    def word(value):
        out.extend(struct.pack("<I", value & 0xFFFFFFFF))

    def blob(data):
        word(len(data)); out.extend(data)
    word(VERSION); word(not issues)
    word(len(issues)); word(len(stages)); word(len(cameras)); word(len(motions)); word(0)  # no extra motion clips
    word(len(resources)); word(len(palettes))
    for row in issues:
        blob(json.dumps(row, sort_keys=True).encode("utf-8"))
    blob(common)
    for mode, stage_common, data, routes in stages:
        word(mode); blob(stage_common); blob(data); blob(routes)
    for ids, data in cameras:
        word(len(ids))
        for mid in ids:
            word(mid)
        blob(data)
    for mid in motions:
        word(mid); word(mid)  # identity
    for kind, file_id, name, data, model_list, textures, texture_palettes, canonical in resources:
        word(kind); word(file_id); blob(name.encode("ascii")); blob(data)
        word(len(model_list))
        for model in model_list:
            word(model)
        blob(textures)
        blob(texture_palettes)
        blob(canonical)
    for palette in palettes:
        out.extend(palette)
    word(0x02000000); blob(civilian_data); word(len(civilian_scripts))
    for address in civilian_scripts:
        word(address)
    word(len(sprites))
    for file, texture in sprites:
        word(file); word(texture)
    word(len(rewards))
    for item, model, sprite, record in rewards:
        word(item); word(model); word(sprite)
        out.extend(record)
    word(len(models))
    for model in sorted(models):
        word(model); word(model)  # identity
    word(len(audio))
    for sound, flags, path in audio:
        word(sound); word(flags); blob(path.encode("ascii"))
    word(0)  # native_audio: no HOTD2 sound ids any more
    word(0)  # audio_files: payloads stay in sound/
    for data in dialogue:
        blob(data)
    word(0)  # bindings: no native-id -> prepared-id model bindings any more
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(out)
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items() if key != "issues"}, indent=2))
    print("Unresolved conversions:", dict(Counter(row["kind"] for row in issues)))
    return 0 if not issues else 1


if __name__ == "__main__":
    raise SystemExit(main())
