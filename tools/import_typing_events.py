"""Add event stages of the English PC Typing of the Dead (lessons, tutorial, intro) to an existing prepared bank.

Needs only the shipped bank, the install (`evt/`, `coli/`, `Tod_e.exe` for the name tables and the route table) and the
original HOD2 data directory.  Resource, model and motion maps are taken from the bank, so the executable the bank was
made from is not required; the install's `Tod_e.exe` build must be listed in typing_layouts.py.

    python tools/import_typing_events.py BANK_IN SOURCE_DIR NATIVE_DIR BANK_OUT [--report report.json]

Unsupported commands do not mark the bank incomplete: the new stages are only requested by the lesson / intro code that
implements them.  They are listed in the report.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import import_typing_reference as base
from typing_actor_schemas import convert_actor
from typing_bank_io import read_bank, write_bank
from typing_layouts import Layout

FILE_NAMESPACE = base.FILE_NAMESPACE
CAMERA_NAMESPACE = base.CAMERA_NAMESPACE

# bank stage mode -> (event file, VM mode that indexes the route table, collision files)
STAGES = {
    6: ("traevtbl.bin", 6, ("coli0.bin", "coli1.bin")),
    8: ("lesevtbl.bin", 8, ("coli0.bin", "coli1.bin")),
    10: ("advevtbl.bin", 12, ("coli0.bin",)),
    11: ("adv2evtbl.bin", 13, ("coli0.bin",)),
}
# Lesson ops are converted here (operands checked against the install's handlers); they carry no resource ids to remap:
# 0x69 lesson / marker sub-command (Todus 0x420C50), 0x6A and 0x74 wait on scalars (0x44FBB0, 0x44FDF0),
# 0x72 lists 24-byte lesson object records {sprite, x, y, depth, life, persist} (0x49ED90).  Sprite ids are the bank's own
# (the shipped sprite table matches the install), the 3D objects (sprite 0) use fixed models 0x1BC0 / 0x1BC1.
LESSON_OPS = {0x69, 0x6A, 0x72, 0x74}
LESSON_RECORD_SIZE = 24
LESSON_MARKER_MODELS = (0x1B7, 0x1BF, 0x1BC0, 0x1BC1)
COLLISION_BASES = {"coli0.bin": 0x0CECD800, "coli1.bin": 0x0CECF000}


def name_maps(source, native, layout, bank):
    """pol / tex / motion_file: source file index -> native file index or a prepared (namespaced) file."""
    maps = {}
    for kind, table, native_table, limit_to, native_limit in (
            ("pol", "pol_names", 0x4D0EF4, "tex_names", 0x4D1410),
            ("tex", "tex_names", 0x4D1410, "motion_names", 0x4D1B00),
            ("motion_file", "motion_names", 0x4D1B00, "camera_names", 0x4D1BC8)):
        start, end = layout.addr(table), layout.addr(limit_to)
        source_names = source.names(start, (end - start) // 4)
        native_names = native.names(native_table, (native_limit - native_table) // 4)
        reverse = {value: key for key, value in native_names.items()}
        maps[kind] = {key: reverse[value] for key, value in source_names.items() if value in reverse}
        if kind in ("pol", "tex"):
            for key in source_names:
                maps[kind].setdefault(key, FILE_NAMESPACE + key)
        maps[kind][0] = 0
        if kind == "motion_file":
            # Null table slots (Tod_e/Todus index 49; the lesson scripts' `load_mot 0x31` / `request_type9 0x31`) load nothing
            # in the original.  They map to a null slot of the native table (Hod2 index 50), so the queue entry stays a no-op.
            count = (native_limit - native_table) // 4
            null_native = [i for i in range(count) if native.u32(native_table + i * 4) == 0]
            for i in range((end - start) // 4):
                if source.u32(start + i * 4) == 0 and i not in maps[kind] and null_native:
                    maps[kind][i] = null_native[0]
    # files the bank carries itself (prepared geometry / textures) are addressed by their namespaced id
    for kind_id, file_id, *_ in bank["resources"]:
        if file_id >= FILE_NAMESPACE and file_id < FILE_NAMESPACE + 0x1000:
            maps["pol" if kind_id == 0 else "tex"][file_id - FILE_NAMESPACE] = file_id
    return maps


def civilian_child_behaviors(bank):
    """The first behaviour a civilian script spawns its children with (command 0x1A), from the bank's converted programs."""
    data, base_address = bank["civilian"], base.CIVILIAN_NAMESPACE if hasattr(base, "CIVILIAN_NAMESPACE") else 0x02000000

    def u32(offset):
        return struct.unpack_from("<I", data, offset)[0] if 0 <= offset <= len(data) - 4 else None

    three = {0, 5, 0xD, 0x13, 0x16, 0x1A, 0x1F, 0x21, 0x24, 0x25, 0x26}
    result = {}
    for index, root in enumerate(bank["civilian_scripts"]):
        offset, choices = root - base_address, set()
        for _ in range(4096):
            op = u32(offset)
            if op is None or op > 0x2D:
                break
            if op == 0x2D:
                break
            if op == 0x1A:
                choices.add(u32(offset + 4))
            length = 16 if op == 1 else 12 if op in three else 8
            if op == 0x10:
                callback = u32(offset + 4)
                length = 12 if callback == 0x48DB90 else 20 if callback == 0x48DBD0 else 8
            elif op == 0x2B:
                length = 24
            offset += length
        if len(choices) == 1:
            result[index] = choices.pop()
    return result


CIVILIAN_BASE = 0x50E400  # address of bank["civilian"][0] in the build the shipped bank was made from
CIVILIAN_NAMESPACE = 0x02000000
TRAINING_CIVILIAN_SCRIPT = (67, 0x512E68)  # builtin script the base import stops short of (Training Mode's last civilian)


def add_training_civilian(bank, motions, issue):
    """Append builtin civilian script 67 (used by traevtbl scene 0) to the bank's civilian programs.

    The shipped bank holds 67 programs although the table has 68; the 68th's bytes are already in the data blob,
    unconverted.  Convert its operands in place with the same rules as prepare_civilian_bank (motion ids -> bank motions,
    camera ids -> camera namespace, jump targets -> namespaced pointers) and append its root."""
    index, root = TRAINING_CIVILIAN_SCRIPT
    if len(bank["civilian_scripts"]) != index:
        return
    data = bytearray(bank["civilian"])
    end = CIVILIAN_BASE + len(data)

    def u32(address):
        return struct.unpack_from("<I", data, address - CIVILIAN_BASE)[0]

    def put(address, value):
        struct.pack_into("<I", data, address - CIVILIAN_BASE, value & 0xFFFFFFFF)

    if (u32(root), u32(root + 4)) != (0x2C, 0x300080):
        issue("civilian_script_bytes", index=index, address=f"{root:08X}")
        return
    three = {0, 5, 0xD, 0x13, 0x16, 0x1A, 0x1F, 0x21, 0x24, 0x25, 0x26}
    pending, seen = [root], set()
    while pending:
        address = pending.pop()
        for _ in range(256):
            if address in seen or not CIVILIAN_BASE <= address <= end - 8:
                break
            seen.add(address)
            op = u32(address)
            length = 16 if op == 1 else 12 if op in three else 8
            if op in (0, 1):
                motion = u32(address + 4)
                if motion in motions:
                    put(address + 4, motions[motion])
                else:
                    issue("civilian_program_motion", index=index, address=f"{address + 4:08X}", value=motion)
            elif op == 0xD:
                if u32(address + 4) != 0xFFFFFFFF:
                    put(address + 4, CAMERA_NAMESPACE + u32(address + 4))
            elif op in (0xE, 0xF, 0x1E):
                target = u32(address + 4)
                if CIVILIAN_BASE <= target < end:
                    pending.append(target)  # (read before the operand is rewritten below)
                    put(address + 4, CIVILIAN_NAMESPACE + target - CIVILIAN_BASE)
                elif target:
                    issue("civilian_data_pointer", index=index, address=f"{address + 4:08X}", value=target)
            elif op in (0x10, 0x1F, 0x24, 0x2B, 5, 6, 0x18, 0x22, 0x26):
                issue("civilian_program_opcode", index=index, address=f"{address:08X}", opcode=op)
                return
            if op == 0x2D:
                break
            address += length
    bank["civilian"] = bytes(data)
    bank["civilian_scripts"] = list(bank["civilian_scripts"]) + [CIVILIAN_NAMESPACE + root - CIVILIAN_BASE]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("bank_in", type=Path)
    parser.add_argument("source", type=Path, help="English PC install (Tod_e.exe, evt/, coli/)")
    parser.add_argument("native", type=Path, help="original HOD2 data directory (Hod2.exe)")
    parser.add_argument("bank_out", type=Path)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--modes", default=",".join(str(m) for m in STAGES))
    args = parser.parse_args()

    bank = read_bank(args.bank_in.read_bytes())
    source = base.Executable(args.source / "Tod_e.exe")
    native = base.Executable(args.native / "Hod2.exe")
    layout = Layout(source.pe.FILE_HEADER.TimeDateStamp)
    maps = name_maps(source, native, layout, bank)
    maps["model"] = dict(bank["models"])
    motions = dict(bank["motions"])

    issues, issue_keys = [], set()

    def issue(kind, **fields):
        row = {"kind": kind, **fields}
        key = json.dumps(row, sort_keys=True)
        if key not in issue_keys:
            issue_keys.add(key)
            issues.append(row)

    if 6 in (int(m) for m in args.modes.split(",")):
        add_training_civilian(bank, motions, issue)
    maps["civilian_child_behavior"] = civilian_child_behaviors(bank)
    maps["civilian_script"] = {i: i for i in range(len(bank["civilian_scripts"]))}

    def remap(mem, address, mapping, description, location):
        old = mem.u32(address)
        if old in (0xFFFFFFFF, 0xFFFFFFFE):
            return
        if old in mapping:
            mem.write(address, mapping[old])
        else:
            issue("unmapped_resource", **location, field=description, value=old, address=f"{address:08X}")

    sprite_count = len(bank["sprites"])
    lesson_records = set()

    def check_lesson_op(mem, address, length, op, location):
        where = {**location, "address": f"{address:08X}", "opcode": f"{op:02X}"}
        if op == 0x69:
            first = mem.u32(address + 4)
            if first == 0:
                if mem.u32(address + 8) not in (0, 1, 2, 3):
                    issue("lesson_command", **where, command=mem.u32(address + 8))
            elif first > 0xFF:
                issue("lesson_id", **where, value=first)
        elif op == 0x6A:
            if mem.u32(address + 4) > 0xFF:
                issue("lesson_id", **where, value=mem.u32(address + 4))
        elif op == 0x74:
            if mem.u32(address + 4) > 3:
                issue("lesson_result_slot", **where, value=mem.u32(address + 4))
        else:
            for p in range(address + 4, address + length - 4, 4):
                record = mem.u32(p)
                if record in lesson_records:
                    continue
                lesson_records.add(record)
                try:
                    sprite, persist = mem.u32(record), mem.u32(record + 20)
                    mem.region(record, LESSON_RECORD_SIZE)
                except (ValueError, TypeError):
                    issue("lesson_object_bounds", **where, record=f"{record:08X}")
                    continue
                if sprite >= sprite_count or (sprite == 0 and persist != 0):
                    issue("lesson_object_sprite", **where, record=f"{record:08X}", sprite=sprite)
                for field, name in ((4, "x"), (8, "y"), (12, "depth")):
                    value = struct.unpack("<f", struct.pack("<I", mem.u32(record + field)))[0]
                    if not -4096.0 <= value <= 4096.0:
                        issue("lesson_object_position", **where, record=f"{record:08X}", field=name, value=value)

    models = dict(bank["models"])
    for model in LESSON_MARKER_MODELS:
        if model not in models:
            issue("lesson_model_missing", model=f"{model:04X}")

    common = (args.source / "evt/comevtbl.bin").read_bytes()
    existing = {mode for mode, *_ in bank["stages"]}
    opcode_counts = Counter()
    stages = [stage for stage in bank["stages"]]
    summary = {}
    for mode in (int(m) for m in args.modes.split(",")):
        event_file, vm_mode, collision_files = STAGES[mode]
        if mode in existing:
            raise SystemExit(f"stage {mode} already in the bank")
        mem = base.EventFile(common, (args.source / "evt" / event_file).read_bytes())
        ranges = []
        for name in collision_files:
            data = (args.source / "coli" / name).read_bytes()
            if data != (args.native / "coli" / name).read_bytes():
                issue("collision_file_changed", mode=mode, file=name)
            else:
                ranges.append((COLLISION_BASES[name], COLLISION_BASES[name] + len(data)))
        maps["collision"] = {}
        for blob in (mem.common, mem.stage):
            for (value,) in struct.iter_unpack("<I", blob[:len(blob) // 4 * 4]):
                if any(a <= value < b for a, b in ranges):
                    maps["collision"][value] = value
        visited, records, scripts, ops = set(), {}, 0, Counter()
        for scene, variant, start in mem.scripts():
            scripts += 1
            location = {"event": event_file, "scene": scene, "variant": variant}
            pending = [start]
            while pending:
                address = pending.pop()
                for _ in range(4096):
                    if address in visited:
                        break
                    visited.add(address)
                    op = mem.u32(address)
                    length = mem.length(address)
                    if length is None:
                        issue("undecodable_opcode", **location, opcode=op, address=f"{address:08X}")
                        break
                    ops[op] += 1
                    if op in LESSON_OPS:
                        check_lesson_op(mem, address, length, op, location)
                    elif op >= 0x60 and op not in base.SUPPORTED_EXTRA:
                        issue("unsupported_opcode", event=event_file, opcode=f"{op:02X}", name=base.EXTRA_OPS[op][0])
                    if op in (0x52, 0x53, 0x54, 0x55, 0x56, 0x57):
                        kind = "pol" if op < 0x54 else "tex" if op < 0x56 else "motion_file"
                        remap(mem, address + 4, maps[kind], kind, location)
                    elif op in (0x50, 0x51):
                        remap(mem, address + 4, maps["model"], "model", location)
                    elif op in (0x49, 0x4A):
                        for p in range(address + 4, address + length, 4):
                            remap(mem, p, maps["pol"], "pol", location)
                    elif op in (0x30, 0x6C, 0x6D):
                        block = mem.u32(address + 4)
                        if block == 0x40:
                            p = address + 16
                            mem.write(p, CAMERA_NAMESPACE + mem.u32(p))
                        elif block == 0x60:
                            for p in range(address + 12, address + length, 8):
                                mem.write(p, CAMERA_NAMESPACE + mem.u32(p))
                        elif block == 0x20:
                            pose = mem.u32(address + 12)
                            source_pose = layout.addr("camera_poses") - source.base + pose * 24
                            native_pose = 0x576CF0 - native.base + pose * 24
                            if source.image[source_pose:source_pose + 24] != native.image[native_pose:native_pose + 24]:
                                issue("camera_preset_schema", **location, address=f"{address:08X}", pose=pose)
                    elif op == 0x73:
                        pending.append(mem.u32(address + 8))
                    if op == 0x60:
                        for p in range(address + 20, address + length - 4, 8):
                            records.setdefault(mem.u32(p + 4), location)
                    if op in (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0x4B):
                        for p in range(address + 4, address + length, 4):
                            record = mem.u32(p)
                            if record not in (0xFFFFFFFF, 0xFFFFFFFE):
                                records.setdefault(record, location)
                    if op in (0x4E, 0x4F):
                        break
                    address += length
        generic_motion_fields = {18: (4,), 23: (8,), 24: (20, 24)}
        generic_no_motion = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 33, 49}
        actors = Counter()
        for record, location in records.items():
            actor = mem.u32(record)
            actors[actor] += 1
            try:
                if convert_actor(mem, record, actor, location, remap, maps, motions, issue):
                    continue
            except (ValueError, TypeError, struct.error) as error:
                issue("actor_record_bounds", **location, actor=f"{actor:02X}", address=f"{record:08X}", detail=str(error))
                continue
            if actor == 0x30:
                data, offset = mem.region(record + 36, 4)
                behavior = data[offset + 2]
                for field in generic_motion_fields.get(behavior, ()):
                    remap(mem, record + 36 + field, motions, "enemy_motion", location)
                if behavior not in generic_no_motion and behavior not in generic_motion_fields:
                    issue("enemy_parameter_schema", **location, actor=f"{actor:02X}", behavior=behavior, address=f"{record:08X}")
            else:
                issue("actor_parameter_schema", **location, actor=f"{actor:02X}", address=f"{record:08X}",
                      parameters=[mem.u32(record + 36 + i * 4) for i in range(12)])
        scene_count = 1 + max(scene for scene, _, _ in mem.scripts())
        route_address = source.u32(layout.addr("routes") + vm_mode * 4) - source.base
        routes = source.image[route_address:route_address + (scene_count + 1) * 8]
        stages.append((mode, bytes(mem.common), bytes(mem.stage), routes))
        opcode_counts.update(ops)
        summary[mode] = {"event": event_file, "scripts": scripts, "records": len(records), "scenes": scene_count,
                         "actors": {f"{k:02X}": v for k, v in sorted(actors.items())},
                         "opcodes": {f"{k:02X}": v for k, v in sorted(ops.items())},
                         "lesson_ops": {f"{k:02X}": v for k, v in sorted(ops.items()) if k in LESSON_OPS},
                         "lesson_object_records": len(lesson_records)}
        lesson_records.clear()
    bank["stages"] = stages
    args.bank_out.write_bytes(write_bank(bank))
    report = {"source_pe_timestamp": f"{source.pe.FILE_HEADER.TimeDateStamp:08X}", "stages": summary,
              "issue_kinds": dict(Counter(row["kind"] for row in issues)), "issues": issues}
    if args.report:
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k != "issues"}, indent=1)[:3000])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
