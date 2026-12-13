"""Addresses of the data tables of the pristine English PC `Tod_e.exe` that the bank importer reads.

Phase 3 (2026-12): the importer reads exactly one executable, the pristine one that ships in the TOD game folder
(sha256 5ae36473..., PE TimeDateStamp 0x3B5B8887, image base 0x400000), at its own addresses.  There is no per-build
relocation any more (the old `LAYOUTS` / `Layout.addr` machinery for the 2000 RIP build is gone: that build is not a
supported input) and no HOTD2 executable: every address below is a Tod_e VA, every id read through them is a Tod id.

`check_executable` refuses any other binary, so a wrong exe fails loudly instead of reading garbage.
"""
import hashlib
import struct

TOD_E_SHA256 = "5ae3647395e9be6fe2a38ec0014ef75a4ff379f5c0fb7563177b4b4eac656082"
TOD_E_TIMESTAMP = 0x3B5B8887
IMAGE_BASE = 0x400000

# name tables: char* [index], null at 0, one table after another (the end of one is the start of the next)
POL_NAMES = 0x4EFB78          # 355 pol files, index 1..355
TEX_NAMES = 0x4F0108          # 548 tex files
MOTION_NAMES = 0x4F09A0       # 49 mot files
CAMERA_NAMES = 0x4F0A68       # 23 cam files
EVT_NAMES = 0x4F0B08          # 13 evt files
COLI_NAMES = 0x4F0B4C         # 9 coli files
WORD_NAMES = 0x4F0B78         # 488 word banks (0-based)

# per-file tables
MOTION_IDS = 0x500B78         # u32 -> s16 ids of file i
MOTION_COUNTS = 0x500C40      # s16
MOTION_TICKS = 0x4FE640       # s16 per motion id
CAMERA_IDS = 0x4DAC40         # u32 -> s16 ids
CAMERA_COUNTS = 0x4DACA0      # s16
MODEL_IDS = 0x508688          # u32 -> s16 model ids of pol file i
MODEL_COUNTS = 0x508F20       # s16
MODEL_CANONICAL = 0x509370    # s16 per model id: the pol file that owns it
TEXTURE_DESCRIPTORS = 0x5872C8  # u32 -> 16-byte descriptors
TEXTURE_COUNTS = 0x587B60       # s16
PALETTES = 0x5B48E0           # 12-byte records until count != 16
ROUTES = 0x5E45B0             # u32 per VM mode -> rows of 8 bytes

# sprites (Spr_Draw 0x004930B0 bounds ids at SPRITE_COUNT)
SPRITE_FILES = 0x5BC050
SPRITE_TEXTURES = 0x5BFE20
SPRITE_COUNT = 0xF74

# palette selection of sprite texture files (0x492B20 / 0x492B40)
PALETTE_CATEGORY = 0x492D84   # byte per file 0x164..0x222
PALETTE_RULES = 0x492D10      # u32 per category -> rule code address
PALETTE_TABLES = {0x492B6F: 0x5BC008, 0x492BAD: 0x5BBFEC, 0x492C0A: 0x5BBFE4, 0x492C5A: 0x5BBF88}

# rewards (Challenge item presentations 0x0040ADA0)
REWARD_MODELS = 0x592770
REWARD_SPRITES = 0x592718
REWARD_RECORDS = 0x5927C8

# audio
SE_TABLE = 0x5CA658           # 332 x 52 B: u32 id + name[48]
VOICE_TABLE = 0x5C3DB8        # 744 x 36 B: +2 s16 == -1 -> empty, name[32] at +4
BGM_TABLE = 0x5C3CC0          # 42 char*
BGM_ALT_TABLE = 0x5C3D68      # 20 char*
SOUND_LOOPS = 0x5CE9C8        # u32 ids, 0xFFFFFFFF terminated
SOUND_OFFS = 0x5CEA80
DIALOGUE_CHOICES = 0x5958F8   # .. 0x595EB0
DIALOGUE = 0x593FD8           # .. 0x5958F8
DIALOGUE_RECORDS = 0x595EB0   # .. 0x59BC70
DIALOGUE_SEGMENTS = 0x59BC70  # 402 x 8
GLYPH_MAP = 0x4DBCF8          # 128 x s16

# name-entry font
NAME_GLYPH_INDEX = 0x592878   # s16 per Shift-JIS code
PUNCTUATION = 0x5AFDD8        # 26 ASCII bytes
PUNCTUATION_CODES = 0x5AFDF4  # 26 big-endian Shift-JIS codes
OUTLINE_DX = 0x4F13C4         # 8 signed bytes
OUTLINE_DY = 0x4F13CC         # 8 signed bytes

# civilian programs: 67 programs in [CIVILIAN_BASE, CIVILIAN_END), root table at CIVILIAN_END
CIVILIAN_BASE = 0x50E400
CIVILIAN_END = 0x512F30
CIVILIAN_COUNT = 68
# the four native callbacks civilian command 0x10 can name (Tod_e VAs, kept as they are)
CIVILIAN_CALLBACKS = (0x482520, 0x4825C0, 0x4826A0, 0x4826E0)

TITLE_FILE = 428              # tex/scr_title.bin


def check_executable(raw: bytes) -> None:
    if hashlib.sha256(raw).hexdigest() != TOD_E_SHA256:
        raise ValueError("Tod_e.exe is not the pristine English PC build (sha256 5ae36473...) this importer's tables describe")
    pe = struct.unpack_from("<I", raw, 0x3C)[0]
    if struct.unpack_from("<I", raw, pe + 8)[0] != TOD_E_TIMESTAMP:
        raise ValueError("unexpected Tod_e.exe PE timestamp")
