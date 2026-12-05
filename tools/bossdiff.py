"""Pair the stage-4 boss functions of Hod2.exe with their Todus.exe counterparts and print an instruction-level diff.

Usage: bossdiff.py <Hod2.exe> <Todus.exe> [lo hi]    (run with a python that has capstone + pefile)
lo..hi = the Hod2 code range to pair (default 0x4917E0..0x496400, the boss task, states, helpers).

A pair is the Todus function with the same instruction shape (exact), else the one with the best mnemonic-sequence ratio inside the
Todus boss band. Per pair: the two addresses and every opcode that is not equal after masking addresses: inserted / deleted /
replaced instructions, and equal-shape instructions whose immediate or data displacement differs (data addresses are compared after
the constant shift between the two data sections, `DATA_SHIFT`, found from the boss tables).
"""
import sys
from difflib import SequenceMatcher
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_OP_REG

DATA_SHIFT = 0x58A08  # Hod2 boss data VA - Todus boss data VA (tables 0x570490.. / 0x517A88..)


def load(path):
    pe = pefile.PE(path)
    text = next(s for s in pe.sections if s.Name.startswith(b".text"))
    base = pe.OPTIONAL_HEADER.ImageBase + text.VirtualAddress
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    md.skipdata = True
    return list(md.disasm(text.get_data(), base))


def functions(ins):
    funcs, cur = [], []
    for i in ins:
        if i.mnemonic in ("int3", "nop") or (i.mnemonic == ".byte" and i.bytes == b"\xcc"):
            if cur:
                funcs.append(cur)
                cur = []
            continue
        cur.append(i)
    if cur:
        funcs.append(cur)
    return funcs


def shape(i):
    if i.id == 0:
        return ("data", bytes(i.bytes))
    ops = []
    for o in i.operands:
        if o.type == X86_OP_REG:
            ops.append(("r", o.reg))
        elif o.type == X86_OP_IMM:
            ops.append(("i",))
        elif o.type == X86_OP_MEM:
            ops.append(("m", o.mem.base, o.mem.index, o.mem.scale, o.mem.disp != 0))
    return (i.mnemonic, tuple(ops))


def values(i, tod):
    out = []
    if i.id == 0:
        return out
    for o in i.operands:
        if o.type == X86_OP_IMM:
            out.append(o.imm & 0xFFFFFFFF)
        elif o.type == X86_OP_MEM and o.mem.disp:
            out.append(o.mem.disp & 0xFFFFFFFF)
    return out


GMAP = {}


def same_values(a, b):
    """Hod2 instruction a, Todus instruction b: equal operands, allowing data addresses shifted by DATA_SHIFT and code addresses moved."""
    va, vb = values(a, False), values(b, True)
    if len(va) != len(vb):
        return False
    for x, y in zip(va, vb):
        if x == y or x - DATA_SHIFT == y or GMAP.get(x) == y:
            continue
        if 0x400000 <= x < 0x500000 and 0x400000 <= y < 0x500000:  # a code address (call / jump target): compared by the pairing, not here
            continue
        return False
    return True


def global_map(pairs):
    """Hod2 data / global address -> the Todus address it is most often aligned with (shape-equal instructions of the pairs)."""
    from collections import Counter, defaultdict
    cnt = defaultdict(Counter)
    for f, g, sm in pairs:
        for tag, a0, a1, b0, b1 in sm.get_opcodes():
            if tag != "equal":
                continue
            for k in range(a1 - a0):
                va, vb = values(f[a0 + k], False), values(g[b0 + k], True)
                if len(va) == len(vb):
                    for x, y in zip(va, vb):
                        if x >= 0x500000 and y >= 0x500000:
                            cnt[x][y] += 1
    return {x: c.most_common(1)[0][0] for x, c in cnt.items()}


def text(i):
    return f"{i.address:08X}  {i.mnemonic} {i.op_str}"


def main():
    hod, tod = sys.argv[1], sys.argv[2]
    lo = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x4917E0
    hi = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0x496400
    hf, tf = functions(load(hod)), functions(load(tod))
    band = [f for f in tf if 0x48A000 <= f[0].address < 0x499000]
    by_shape = {}
    for f in tf:
        by_shape.setdefault(hash(tuple(shape(i) for i in f)), []).append(f)
    used = set()
    pairs, none = [], []
    for f in hf:
        if not lo <= f[0].address < hi or len(f) < 3:
            continue
        sf = [shape(i) for i in f]
        cands = by_shape.get(hash(tuple(sf)), [])
        cands = [c for c in cands if 0x48A000 <= c[0].address < 0x499000] or cands
        how = "exact"
        if cands:
            g, ratio = cands[0], 1.0
        else:
            how, g, ratio = "fuzzy", None, 0.0
            mn = [s_[0] for s_ in sf]
            for c in band:
                if not 0.4 < len(c) / len(f) < 2.5:
                    continue
                r = SequenceMatcher(None, mn, [shape(i)[0] for i in c], autojunk=False).ratio()
                if r > ratio:
                    g, ratio = c, r
        if g is None or ratio < 0.5:
            none.append(f)
            pairs.append((f, None, None, how, ratio))
            continue
        pairs.append((f, g, SequenceMatcher(None, sf, [shape(i) for i in g], autojunk=False), how, ratio))
    GMAP.update(global_map([(f, g, sm) for f, g, sm, _, _ in pairs if g]))
    prev_t = 0
    for f, g, sm, how, ratio in pairs:
        head = f"Hod2 {f[0].address:08X} ({len(f)} ins)"
        if g is None:
            print(f"{head}: NO MATCH (best {ratio:.2f}); Todus band functions after the previous pair:")
            nxt = [c for c in band if c[0].address > prev_t][:6]
            print("   " + ", ".join(f"{c[0].address:08X}({len(c)})" for c in nxt) + "\n")
            continue
        dup = "  [Todus function also paired earlier]" if g[0].address in used else ""
        print(f"{head} = Todus {g[0].address:08X} ({len(g)} ins) {how} {ratio:.2f}{dup}")
        used.add(g[0].address)
        prev_t = max(prev_t, g[0].address)
        n = 0
        for tag, a0, a1, b0, b1 in sm.get_opcodes():
            if tag == "equal":
                for k in range(a1 - a0):
                    if not same_values(f[a0 + k], g[b0 + k]):
                        print(f"   const  H {text(f[a0 + k])}\n          T {text(g[b0 + k])}")
                        n += 1
            else:
                for i in f[a0:a1]:
                    print(f"   -  H {text(i)}")
                for i in g[b0:b1]:
                    print(f"   +  T {text(i)}")
                n += 1
        if n == 0:
            print("   identical")
        print()


if __name__ == "__main__":
    main()
