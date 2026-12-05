"""Where the reference tables live in other builds of the English PC `Tod_e.exe`.

import_typing_reference.py hardcodes the addresses of the build the shipped bank was made from (here called LEGACY, no
shift).  Other builds hold the same tables elsewhere; a layout maps a table's LEGACY address to its address in that build
(`delta` is added).  Verified against the shipped bank and Hod2.exe, see docs/tod-parity/importer-layout.md.

Only tables listed here are known for a build; `Layout.addr` raises for anything else instead of guessing.
"""

# PE TimeDateStamp -> {table: (legacy address, delta)}
LAYOUTS = {
    # English retail, 23 Nov 2000 (the "RIP" release, the build TOTD_Launcher targets), size 2,048,000.
    0x3A1CF9B4: {
        "pol_names": (0x4EFB78, 0x3058),
        "tex_names": (0x4F0108, 0x3058),
        "motion_names": (0x4F09A0, 0x3058),
        "camera_names": (0x4F0A68, 0x3058),
        "camera_counts": (0x4DACA0, 0x3004),
        "glyph_map": (0x4DBCF8, 0x2FFC),
        "wound_models": (0x4E4888, 0x3010),
        "model_counts": (0x508F20, 0x4E2C),
        "texture_counts": (0x587B60, 0x4E14),
        "texture_descriptors": (0x5872C8, 0x4E18),
        "skeletons": (0x4FE298, 0x4ED8),
        "skeleton_slots": (0x4FE590, 0x4ED4),
        "attachments": (0x555E58, 0x4E38),
        "reward_records": (0x5927C8, 0x5368),
        "dialogue": (0x593FD8, 0x5360),
        "camera_poses": (0x593158, 0x5368),
        "palette_descriptors": (0x5B48E0, 0x51A0),
        "sprite_files": (0x5BC050, 0x5208),
        "sprite_textures": (0x5BFE20, 0x5208),
        "bgm_main": (0x5C3CC0, 0x51FC),
        "bgm_alternate": (0x5C3D68, 0x5200),
        "voices": (0x5C3DB8, 0x5200),
        "effects": (0x5CA658, 0x5200),
        "sound_loops": (0x5CE9C8, 0x5208),
        "sound_offs": (0x5CEA80, 0x5208),
        "routes": (0x5E45B0, 0x5308),
        # the order of dx / dy is swapped in this build
        "outline_dx": (0x4F13C4, 0x3058),
        "outline_dy": (0x4F13CC, 0x3048),
    },
}


class Layout:
    def __init__(self, timestamp: int):
        if timestamp not in LAYOUTS:
            raise ValueError(f"no table layout for a Tod_e.exe with PE timestamp {timestamp:08X}")
        self.timestamp = timestamp
        self.tables = LAYOUTS[timestamp]

    def addr(self, table: str) -> int:
        legacy, delta = self.tables[table]
        return legacy + delta

    def at(self, legacy_address: int) -> int:
        """Translate a LEGACY constant that lies inside one of the known tables' clusters (exact table starts only)."""
        for legacy, delta in self.tables.values():
            if legacy == legacy_address:
                return legacy + delta
        raise KeyError(f"{legacy_address:08X} is not a known table start")
