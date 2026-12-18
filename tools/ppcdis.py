"""Disassemble a dumped image: ppcdis.py <addr> [count] [bin] (default: default.xex)

Marks .pdata function starts with '==>' so function boundaries are visible.
"""
import struct
import sys

import capstone

BASE = 0x82000000
BIN = sys.argv[3] if len(sys.argv) > 3 else 'work/xexdump/default/default_82000000_009C0000.bin'

data = open(BIN, 'rb').read()
import os; sys.path.insert(0, os.path.dirname(__file__)); import img
starts = img.pdata_starts(data)

addr = int(sys.argv[1], 16)
count = int(sys.argv[2]) if len(sys.argv) > 2 else 24
md = capstone.Cs(capstone.CS_ARCH_PPC, capstone.CS_MODE_32 | capstone.CS_MODE_BIG_ENDIAN)
for i in range(count):
    a = addr + 4 * i
    word = data[a - BASE:a - BASE + 4]
    mark = f'==> pdata size 0x{starts[a]:X}' if a in starts else ''
    ins = next(md.disasm(word, a), None)
    text = f'{ins.mnemonic} {ins.op_str}' if ins else '.long'
    print(f'{a:08X}  {word.hex().upper()}  {text:40} {mark}')
