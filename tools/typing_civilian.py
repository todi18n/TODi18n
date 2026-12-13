"""The civilian actor programs of the pristine Tod_e.exe, as data for the bank.

Tod_e.exe keeps the 68 programs the civilians (event actor 0x10) run in one block, [CIVILIAN_BASE, CIVILIAN_END),
with a root table of 67 program addresses behind it.  The importer copies the block and moves every address into a
private namespace (0x02000000 + offset) so the engine can tell them from event-memory pointers; pointers into the
Dreamcast event table (0x0CE8xxxx) get the same relocation the engine applies to stage tables (+0xF3AC1A00).

Ids are Tod ids and stay as they are (motion ids, camera ids, callback addresses): nothing is translated to HOTD2
ids any more.  The four callbacks command 0x10 can name are the Tod_e VAs 0x482520 / 0x4825C0 / 0x4826A0 / 0x4826E0.
"""
import struct

import typing_layouts as L

CIVILIAN_NAMESPACE = 0x02000000


def prepare_civilian_bank(source, motion_ids, issue):
    """Return (block bytes, [root address in the namespace] x 68).  `motion_ids` = the set of Tod motion ids."""
    base, end, count = L.CIVILIAN_BASE, L.CIVILIAN_END, L.CIVILIAN_COUNT
    data = bytearray(source.image[base-source.base:end-source.base])
    roots = [source.u32(end + index * 4) for index in range(count)]
    three = {0, 5, 0xD, 0x13, 0x16, 0x1A, 0x1F, 0x21, 0x24, 0x25, 0x26}
    seen = set()

    def put(address, value):
        if not base <= address <= end - 4:
            raise ValueError(f"civilian program operand outside bank: {address:08X}")
        struct.pack_into("<I", data, address-base, value & 0xFFFFFFFF)

    def pointer(address):
        value = source.u32(address)
        if base <= value < end:
            put(address, CIVILIAN_NAMESPACE + value - base)
        elif (value & 0xFFF80000) == 0x0CE80000:
            put(address, value + 0xF3AC1A00)
        elif value not in (0, 1, 0xFFFFFFFE, 0xFFFFFFFF):
            issue("civilian_data_pointer", address=f"{address:08X}", value=value)

    # Alternate and jump programs are not entries in the root table. They contain the same motion/camera/pointer
    # operands as the main program.
    pending = list(enumerate(roots))
    pending_at = 0
    while pending_at < len(pending):
        index, root = pending[pending_at]
        pending_at += 1
        address = root
        for _ in range(4096):
            if address in seen:
                break
            if not base <= address <= end - 8:
                issue("civilian_program_bounds", index=index, address=f"{address:08X}")
                break
            seen.add(address)
            op = source.u32(address)
            if op > 0x2D:
                issue("civilian_program_opcode", index=index, address=f"{address:08X}", opcode=op)
                break
            length = 16 if op == 1 else 12 if op in three else 8
            if op in (0, 1):
                motion = source.u32(address + 4)
                if motion not in motion_ids:
                    issue("civilian_program_motion", index=index, address=f"{address+4:08X}", value=motion)
            elif op == 0x10:
                callback = source.u32(address + 4)
                if callback not in L.CIVILIAN_CALLBACKS and callback != 0:
                    issue("civilian_program_callback", index=index, address=f"{address+4:08X}", value=callback)
                length = 12 if callback == 0x4826A0 else 20 if callback == 0x4826E0 else 8
            elif op in (5, 6, 0xE, 0xF, 0x18, 0x1E, 0x22, 0x26):
                if op in (0xE, 0xF, 0x1E):
                    target = source.u32(address + 4)
                    if target:
                        pending.append((index, target))
                pointer(address + 4)
            elif op == 0x1F:
                for operand in (4, 8):
                    target = source.u32(address + operand)
                    if target:
                        pending.append((index, target))
                pointer(address + 4)
                pointer(address + 8)
            elif op == 0x24:
                pointer(address + 8)
            elif op == 0x2B:
                length = 24
            if address + length > end:
                issue("civilian_program_bounds", index=index, address=f"{address:08X}", length=length)
                break
            if op == 0x2D:
                break
            address += length
        else:
            issue("civilian_program_limit", index=index)
    return bytes(data), [CIVILIAN_NAMESPACE + address - base for address in roots]
