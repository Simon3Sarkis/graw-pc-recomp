import re,sys
d=open(sys.argv[1],'rb').read()
pat=re.compile(sys.argv[2].encode(),re.I)
seen=set()
for m in re.finditer(rb'[\x20-\x7e]{5,}',d):
    s=m.group()
    if pat.search(s) and s not in seen:
        seen.add(s); print(hex(0x82000000+m.start()), s.decode())
