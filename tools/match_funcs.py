"""Find a function of one recompiled program in another by its instructions with every number blanked.

  python tools/match_funcs.py <src generated dir> <dst generated dir> sub_X [sub_Y ...]

Reads the PPC comment lines ("// addi r4,r11,17848") of DEFINE_REX_FUNC bodies, keeps mnemonic and
registers, blanks numbers, and prints the destination functions with the same pattern (exact), else the
closest by length-normalised difflib ratio (top 3 among functions of similar size).
"""
import difflib
import glob
import os
import re
import sys

FUNC = re.compile(r'^DEFINE_REX_FUNC\((sub_[0-9A-F]+)\)')
INSN = re.compile(r'^\t// ([a-z][a-z0-9.+-]*)(.*)$')


def load(gen_dir):
    funcs = {}
    for path in glob.glob(os.path.join(gen_dir, '*recomp*.cpp')):
        name, body = None, []
        with open(path, encoding='utf-8', errors='replace') as f:
            for line in f:
                m = FUNC.match(line)
                if m:
                    if name:
                        funcs[name] = tuple(body)
                    name, body = m.group(1), []
                    continue
                if name:
                    m = INSN.match(line)
                    if m:
                        ops = re.sub(r'-?(0x)?[0-9a-fA-F]{2,}|-?\d+', '#', m.group(2).strip())
                        body.append(m.group(1) + ' ' + ops)
        if name:
            funcs[name] = tuple(body)
    return funcs


def main():
    src, dst, names = sys.argv[1], sys.argv[2], sys.argv[3:]
    a, b = load(src), load(dst)
    index = {}
    for n, body in b.items():
        index.setdefault(body, []).append(n)
    for name in names:
        body = a.get(name)
        if body is None:
            print(name, 'not in source')
            continue
        exact = index.get(body, [])
        if exact:
            print(f'{name} ({len(body)} insns): exact {" ".join(exact)}')
            continue
        cands = [(n, bb) for n, bb in b.items() if 0.8 * len(body) <= len(bb) <= 1.25 * len(body)]
        scored = sorted(((difflib.SequenceMatcher(None, body, bb, autojunk=False).ratio(), n) for n, bb in cands),
                        reverse=True)[:3]
        print(f'{name} ({len(body)} insns): closest ' + ', '.join(f'{n} {r:.2f}' for r, n in scored))


if __name__ == '__main__':
    main()
