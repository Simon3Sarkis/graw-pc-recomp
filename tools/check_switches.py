"""Check every recompiled jump-table switch against the table in the executable.

check_switches.py <dumped image .bin> <generated dir>

For each `switch` the codegen emitted for a `bctr`, the bctr's address is found from the generated
code (block label + one comment line per guest instruction), the table address and kind are worked
out again from the guest instructions before the bctr (independent of the codegen's analyzer: a small
constant tracker over lis/addi/ori/rlwinm/add and the indexed load), and the case -> label mapping is
compared with the table's entries. Also compares the case count with the bound check (cmplwi) when
one is found. Prints mismatches; exit code 1 if any.
"""
import glob
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
import img  # noqa: E402

data = open(sys.argv[1], 'rb').read()
B = img.BASE


def w(a):
    return struct.unpack_from('>I', data, a - B)[0]


def u8(a):
    return data[a - B]


def u16(a):
    return struct.unpack_from('>H', data, a - B)[0]


def s16(x):
    x &= 0xFFFF
    return x - 0x10000 if x & 0x8000 else x


def analyse(bctr):
    """Returns (kind, table, base, idx_reg, bound) or None."""
    lo = bctr - 4 * 24
    regs = {}  # reg -> ('c', value) | ('idx', reg, shift) | ('ld', kind, table, idxreg, shift) | ('off', ...)
    ctr = None
    bound = None
    for a in range(lo, bctr, 4):
        x = w(a)
        op = x >> 26
        rd, ra, rb = (x >> 21) & 31, (x >> 16) & 31, (x >> 11) & 31
        if op == 15 and ra == 0:  # lis
            regs[rd] = ('c', (x & 0xFFFF) << 16)
        elif op == 14:  # addi
            v = regs.get(ra)
            regs[rd] = ('c', (v[1] + s16(x)) & 0xFFFFFFFF) if (v and v[0] == 'c') else ('?',)
            if ra == 0:
                regs[rd] = ('c', s16(x) & 0xFFFFFFFF)
        elif op == 24:  # ori rA,rS,UIMM (rd field is rS, ra is rA)
            v = regs.get(rd)
            regs[ra] = ('c', v[1] | (x & 0xFFFF)) if (v and v[0] == 'c') else ('?',)
        elif op == 21:  # rlwinm rA,rS,SH,MB,ME
            sh, mb, me = (x >> 11) & 31, (x >> 6) & 31, (x >> 1) & 31
            v = regs.get(rd)
            if v and v[0] == 'ld':
                regs[ra] = ('ld',) + v[1:4] + (v[4] + sh,)  # loaded offset shifted
            else:
                regs[ra] = ('idx', rd, sh)
        elif op == 10 and (x >> 21) & 1 == 0:  # cmpli crD,0,rA,UIMM (32-bit)
            bound = (ra, x & 0xFFFF)
        elif op == 31:
            xo = (x >> 1) & 0x3FF
            if xo in (23, 87, 279):  # lwzx, lbzx, lhzx
                kind = {23: 'abs', 87: 'byte', 279: 'half'}[xo]
                ta, tb = regs.get(ra), regs.get(rb)
                if ta and ta[0] == 'c':
                    table, idx = ta[1], tb
                    idxreg = rb
                elif tb and tb[0] == 'c':
                    table, idx = tb[1], ta
                    idxreg = ra
                else:
                    regs[rd] = ('?',)
                    continue
                src = idx[1] if (idx and idx[0] == 'idx') else idxreg
                regs[rd] = ('ld', kind, table, src, 0)
            elif xo == 266:  # add
                va, vb = regs.get(ra), regs.get(rb)
                if va and vb and va[0] == 'c' and vb[0] == 'ld':
                    regs[rd] = ('tgt', vb[1], vb[2], va[1], vb[3], vb[4])
                elif va and vb and vb[0] == 'c' and va[0] == 'ld':
                    regs[rd] = ('tgt', va[1], va[2], vb[1], va[3], va[4])
                else:
                    regs[rd] = ('?',)
            elif xo == 467 and ((x >> 11) & 0x3FF) == 0x120:  # mtspr CTR
                ctr = regs.get(rd)
            elif xo == 444 and rd == rb:  # mr (or rA,rS,rS)
                regs[ra] = regs.get(rd, ('?',))
            else:
                if op == 31 and rd not in (0,) and xo not in (0, 32):
                    pass
        elif op in (32, 34, 40, 42):  # lwz/lbz/lhz/lha into rd kill it
            regs[rd] = ('?',)
    if not ctr:
        return None
    if ctr[0] == 'ld' and ctr[1] == 'abs':
        return ('abs', ctr[2], 0, ctr[3], bound)
    if ctr[0] == 'tgt':
        return (ctr[1], ctr[2], ctr[3], ctr[4], bound, ctr[5])
    return None


def entry(kind, table, base, i, shift=0):
    if kind == 'abs':
        return w(table + 4 * i)
    if kind == 'byte':
        return base + (u8(table + i) << shift)
    if kind == 'half':
        return base + (u16(table + 2 * i) << shift)
    raise ValueError(kind)


bad = 0
checked = 0
unknown = 0
for f in sorted(glob.glob(os.path.join(sys.argv[2], '*_recomp.*.cpp'))):
    lines = open(f, encoding='utf-8', errors='replace').read().split('\n')
    addr = None
    for n, line in enumerate(lines):
        m = re.match(r'(?:DEFINE_REX_FUNC|REX_FUNC)\((?:__imp__)?sub_([0-9A-F]{8})\)', line)
        if m:
            addr = int(m.group(1), 16)
            continue
        m = re.match(r'loc_([0-9A-F]{8}):', line)
        if m:
            addr = int(m.group(1), 16)
            continue
        if addr is None:
            continue
        if re.match(r'\t// [a-z]', line):
            this = addr
            addr += 4
            if line.strip() == '// bctr' and n + 1 < len(lines) and lines[n + 1].startswith('\tswitch ('):
                bctr = this
                cases = {}
                k = n + 2
                while not lines[k].startswith('\tdefault:') and not lines[k].startswith('\t}'):
                    mc = re.match(r'\tcase (\d+):', lines[k])
                    if mc:
                        mg = re.match(r'\t\tgoto loc_([0-9A-F]{8});', lines[k + 1])
                        if mg:
                            cases[int(mc.group(1))] = int(mg.group(1), 16)
                    k += 1
                if w(bctr) != 0x4E800420:
                    print(f'{os.path.basename(f)}: address tracking lost before {bctr:08X} (not a bctr)')
                    unknown += 1
                    continue
                r = analyse(bctr)
                if not r:
                    unknown += 1
                    print(f'{bctr:08X}: pattern not recognised by the checker ({len(cases)} cases)')
                    continue
                kind, table, base_, idxreg, bound = r[:5]
                shift = r[5] if len(r) > 5 else 0
                checked += 1
                wrong = [(c, t, entry(kind, table, base_, c, shift)) for c, t in sorted(cases.items())
                         if entry(kind, table, base_, c, shift) != t]
                bnote = ''
                if bound and bound[0] == idxreg and bound[1] + 1 != len(cases):
                    bnote = f' bound {bound[1] + 1} != {len(cases)} cases'
                if wrong or bnote:
                    bad += 1
                    print(f'{bctr:08X}: {kind} table {table:08X} base {base_:08X}: {len(wrong)}/{len(cases)} '
                          f'cases wrong{bnote}; first {[(c, hex(t), hex(e)) for c, t, e in wrong[:4]]}')
print(f'checked {checked} switches, {bad} wrong, {unknown} not checked')
sys.exit(1 if bad else 0)
