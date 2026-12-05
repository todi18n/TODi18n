"""Find the camera-id constants that Todus.exe changed against Hod2.exe.

The two executables are the same code base: most task functions are identical up to constants and addresses. Every function of
Hod2.exe that reads the running camera id (global 0x009A2D78) is matched to the Todus.exe function with the same instruction shape
(mnemonics and operand kinds, immediates / displacements masked), and the immediates at the same instruction are compared.

Usage: camdiff.py <Hod2.exe> <Todus.exe>   (run with a python that has capstone + pefile)
Prints one block per function: its two addresses and every instruction pair whose immediate or displacement differs.
"""
import sys
from collections import defaultdict
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_OP_REG

CAM_ID = 0x009A2D78


def load(path):
    pe = pefile.PE(path)
    text = next(s for s in pe.sections if s.Name.startswith(b".text"))
    base = pe.OPTIONAL_HEADER.ImageBase + text.VirtualAddress
    load.pe[path] = pe
    return base, text.get_data()


load.pe = {}


def functions(base, code):
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    md.skipdata = True
    ins = list(md.disasm(code, base))
    funcs, cur = [], []
    prev_end = False
    for i in ins:
        pad = i.mnemonic in ("int3", "nop") or i.mnemonic == ".byte" and i.bytes == b"\xcc"
        if pad:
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
        return ("data",)
    ops = []
    for o in i.operands:
        if o.type == X86_OP_REG:
            ops.append(("r", o.reg))
        elif o.type == X86_OP_IMM:
            ops.append(("i",))
        elif o.type == X86_OP_MEM:
            ops.append(("m", o.mem.base, o.mem.index, o.mem.scale, o.mem.disp != 0))
    return (i.mnemonic, tuple(ops))


def consts(i):
    out = []
    if i.id == 0:
        return out
    for o in i.operands:
        if o.type == X86_OP_IMM:
            out.append(("imm", o.imm & 0xFFFFFFFF))
        elif o.type == X86_OP_MEM and o.mem.disp:
            out.append(("disp", o.mem.disp & 0xFFFFFFFF))
    return out


def camera_consts(f, g_addr):
    """(index, imm) of immediates compared with / subtracted from the running camera id in function f."""
    from capstone.x86 import X86_OP_MEM, X86_OP_REG, X86_OP_IMM
    live, out = set(), []
    for n, i in enumerate(f):
        if i.id == 0:
            continue
        direct = any(o.type == X86_OP_MEM and (o.mem.disp & 0xFFFFFFFF) == g_addr and o.mem.base == 0 for o in i.operands)
        regs_read = {o.reg for o in i.operands if o.type == X86_OP_REG}
        if i.mnemonic in ("mov", "movsx", "movzx") and direct and i.operands[0].type == X86_OP_REG:
            live.add(i.operands[0].reg)
            continue
        imm = [o.imm & 0xFFFFFFFF for o in i.operands if o.type == X86_OP_IMM]
        mn = i.mnemonic
        if mn == "add" and imm and imm[0] >= 0xFFFF0000:  # add eax, -base  == sub eax, base
            mn, imm = "sub", [(-imm[0]) & 0xFFFFFFFF]
        if mn in ("cmp", "sub", "test", "add", "and") and imm and imm[0] < 0x10000 and (direct or (regs_read & live)):
            out.append((n, mn, imm[0]))
        if i.mnemonic == "call":
            live.clear()
        elif i.operands and i.operands[0].type == X86_OP_REG and i.mnemonic in ("mov", "xor", "lea", "pop", "movsx", "movzx") and not direct:
            live.discard(i.operands[0].reg)
    return out


def switches(f, g_addr, pe, base_img):
    """Camera-id switches in f: [(base, count, {case value: handler address})] for `mov eax,[G]; add/sub eax,base; cmp eax,N; ja; jmp [..]`."""
    from capstone.x86 import X86_OP_MEM, X86_OP_REG, X86_OP_IMM
    out = []
    def rd(va, n):
        return pe.get_data(va - base_img, n)
    for n, i in enumerate(f):
        if i.id == 0 or i.mnemonic != "jmp" or not i.operands or i.operands[0].type != X86_OP_MEM:
            continue
        m = i.operands[0].mem
        if m.scale != 4 or m.index == 0:
            continue
        # look back for the cmp eax, N ; and the add/sub base, within 12 instructions, with G read before
        cnt = base = None
        byte_tab = None
        found_g = False
        for j in range(n - 1, max(-1, n - 14), -1):
            k = f[j]
            if k.id == 0:
                continue
            ims = [o.imm & 0xFFFFFFFF for o in k.operands if o.type == X86_OP_IMM]
            if k.mnemonic == "cmp" and ims and cnt is None and ims[0] < 0x400:
                cnt = ims[0] + 1
            if k.mnemonic in ("mov", "movzx") and any(o.type == X86_OP_MEM and o.mem.scale == 1 and (o.mem.base != 0 or o.mem.index != 0) and o.mem.disp > 0x400000 for o in k.operands):
                byte_tab = [o.mem.disp & 0xFFFFFFFF for o in k.operands if o.type == X86_OP_MEM and (o.mem.base != 0 or o.mem.index != 0)][0]
            if k.mnemonic in ("add", "sub") and ims and base is None and cnt is not None:
                base = ims[0] if k.mnemonic == "sub" else (-ims[0]) & 0xFFFFFFFF
            if any(c == ("disp", g_addr) for c in consts(k)):
                found_g = True
                break
        if cnt is None or base is None or not found_g:
            continue
        table = m.disp & 0xFFFFFFFF
        cases = {}
        try:
            if byte_tab:
                idx = list(rd(byte_tab, cnt))
                top = max(idx) + 1
                tg = [int.from_bytes(rd(table + 4 * x, 4), "little") for x in range(top)]
                for c in range(cnt):
                    cases[base + c] = tg[idx[c]]
            else:
                for c in range(cnt):
                    cases[base + c] = int.from_bytes(rd(table + 4 * c, 4), "little")
        except Exception as e:
            print('   (switch table unreadable:', e, ')')
            continue
        out.append((base, cnt, cases))
    return out


def main():
    from difflib import SequenceMatcher
    hb, hc = load(sys.argv[1])
    tb, tc = load(sys.argv[2])
    hf, tf = functions(hb, hc), functions(tb, tc)
    CAM_T = 0x00A0FD98
    UNMATCHED_WIDE = len(sys.argv) > 3  # third arg: search every Todus function for the ones the narrow search missed  # found from the exact matches (same instruction, other global address)

    def reads(f, g):
        return any(c == ("disp", g) for i in f for c in consts(i))

    hshape = lambda f: [shape(i) for i in f]
    tcam = [f for f in tf if reads(f, CAM_T)]
    by_shape = defaultdict(list)
    for f in tf:
        by_shape[hash(tuple(hshape(f)))].append(f)
    total = 0
    for f in hf:
        if not reads(f, CAM_ID):
            continue
        total += 1
        sf = hshape(f)
        cands = by_shape.get(hash(tuple(sf)), [])
        how = "exact"
        if len(cands) == 1:
            g, ratio = cands[0], 1.0
        else:
            best, ratio = None, 0.0
            mn = [s[0] for s in sf]
            for c in (tcam if not UNMATCHED_WIDE else tf):
                if not 0.5 < len(c) / len(f) < 2:
                    continue
                r = SequenceMatcher(None, mn, [shape(i)[0] for i in c], autojunk=False).ratio()
                if r > ratio:
                    best, ratio = c, r
            g, how = best, "fuzzy"
        head = f"Hod2 {f[0].address:08X} ({len(f)} ins)"
        if g is None or ratio < 0.6:
            print(f"{head}: NO MATCH (best ratio {ratio:.2f})")
            for n, mn, v in camera_consts(f, CAM_ID):
                print(f"   CAM {f[n].address:08X} {mn} {v:#x} -> Todus ? (unmatched)")
            continue
        print(f"{head} = Todus {g[0].address:08X} ({len(g)} ins) {how} {ratio:.2f}")
        sm = SequenceMatcher(None, sf, hshape(g), autojunk=False)
        amap = {}
        for tag, a0, a1, b0, b1 in sm.get_opcodes():
            if tag == "equal":
                for k in range(a1 - a0):
                    amap[a0 + k] = b0 + k
        addr_map = {f[a].address: g[b].address for a, b in amap.items()}
        hsw = switches(f, CAM_ID, load.pe[sys.argv[1]], 0x400000)
        tsw = switches(g, CAM_T, load.pe[sys.argv[2]], 0x400000)
        for base_h, cnt_h, cases_h in hsw:
            best = None
            for tb_, tc_, cases_t in tsw:
                hits = sum(1 for h in set(cases_h.values()) if addr_map.get(h) in set(cases_t.values()))
                if best is None or hits > best[0]:
                    best = (hits, tb_, tc_, cases_t)
            if best is None or best[0] == 0:
                print(f"   SWITCH Hod2 {base_h:#x}..{base_h + cnt_h - 1:#x} ({cnt_h}): no Todus switch with the same handlers")
                continue
            _, tb_, tc_, cases_t = best
            by_handler = defaultdict(list)
            for v, h in cases_t.items():
                by_handler[h].append(v)
            print(f"   SWITCH Hod2 {base_h:#x}..{base_h + cnt_h - 1:#x} ({cnt_h}) / Todus {tb_:#x}..{tb_ + tc_ - 1:#x} ({tc_})")
            seen = defaultdict(list)
            for v, h in cases_h.items():
                seen[h].append(v)
            for h, vs in sorted(seen.items(), key=lambda kv: kv[1][0]):
                th = addr_map.get(h)
                tv = by_handler.get(th, []) if th else []
                print(f"      Hod2 {','.join(format(x, '#x') for x in vs)} -> {h:08X}  Todus {th and format(th, '08X')} cases {','.join(format(x, '#x') for x in tv) or '-'}")
        tcc = {n: v for n, _, v in camera_consts(g, CAM_T)}
        for n, mn, v in camera_consts(f, CAM_ID):
            t = tcc.get(amap.get(n, -1))
            print(f"   CAM {f[n].address:08X} {mn} {v:#x} -> Todus {'?' if t is None else format(t, '#x')}")
        for tag, a0, a1, b0, b1 in sm.get_opcodes():
            if tag == "equal":
                for a, b in zip(f[a0:a1], g[b0:b1]):
                    if a.mnemonic.startswith("j") or a.mnemonic == "call":
                        continue
                    ca = [v for k, v in consts(a) if k == "imm" and v < 0x10000]
                    cb = [v for k, v in consts(b) if k == "imm" and v < 0x10000]
                    if ca != cb:
                        print(f"   {a.address:08X} {a.mnemonic} {a.op_str} | {b.address:08X} {b.mnemonic} {b.op_str}")
            elif tag != "insert":
                for a in f[a0:a1]:
                    pass
        # camera-id loads that fall in changed regions
    print(f"{total} camera-reading functions")


main()
