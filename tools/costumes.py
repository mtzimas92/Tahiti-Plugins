"""Every costume, for the costume closet: sipbuild's costume list -> data/costumes.bin. Run it again after a patch.sip build that adds costumes.
    ../sipbuild/bin/Release/net10.0/SipBuild.exe costumes ../Calligraphy.sip ../sipbuild/out/costumes.tsv
    python -I tools/costumes.py
File: u32 count, u32 heroes; count of {u64 costume, u64 hero, u64 name text, u64 released, char icon[56], char store[72]}, sorted by hero then by path; then heroes of {u64 hero, u64 name text}."""
import struct, os
here = os.path.dirname(os.path.abspath(__file__)); rows = []; heroes = {}
for line in open(os.path.join(here, '../../sipbuild/out/costumes.tsv'), encoding='utf-8'):
    f = line.rstrip('\r\n').split('\t')
    rows.append((f[3], f[0], struct.pack('<4Q56s72s', int(f[1]), int(f[2]), int(f[4]), f[5] == 'Live', f[7].encode('ascii'), f[9].encode('ascii'))))
    assert len(f[7]) < 56 and len(f[9]) < 72
    if f[5] == 'Live': heroes[int(f[2])] = int(f[14])
rows.sort()
open(os.path.join(here, '../data/costumes.bin'), 'wb').write(struct.pack('<II', len(rows), len(heroes)) + b''.join(r[2] for r in rows) + b''.join(struct.pack('<QQ', *h) for h in sorted(heroes.items())))
print(len(rows), 'costumes', len(heroes), 'heroes', [h for h, n in heroes.items() if not n])
