"""Which item each buff comes from, for the buff list: the build's buffsources.tsv -> data/buff_items.bin. Run it again after a patch.sip build that adds or renames items.
    python -I tools/buffitems.py [../sipbuild/out/balance/buffsources.tsv]
File: u32 powers, u32 items; items {u64 prototype, name text, description text, flavour text, icon}; powers sorted by id {u64 id, u32 first, u16 count, u16 flags}; u16 item indexes.
Flag 1: a hero's own power that an item also starts, so the item only counts when the hero wears it."""
import sys, struct, os
here = os.path.dirname(os.path.abspath(__file__))
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '../../sipbuild/out/balance/buffsources.tsv')
items, powers, buffs = {}, {}, set()
for line in open(src, encoding='utf-8'):
    f = line.rstrip('\r\n').split('\t')
    if f[0] == 'ITEM': items[int(f[1])] = tuple(int(x) for x in f[3:7])
    elif f[0] == 'POWER': powers[int(f[1])] = (f[2], [int(x) for x in f[5].split(',')])
    elif f[0] == 'COND': buffs.add(int(f[1]))
powers = {p: v for p, v in powers.items() if p in buffs}
used = sorted({i for _, l in powers.values() for i in l}); at = {i: k for k, i in enumerate(used)}
assert len(used) < 65536
ip, pp, ix = b'', b'', []
for i in used: ip += struct.pack('<5Q', i, *items[i])
for p in sorted(powers):
    name, l = powers[p]
    own = not (name.startswith('Powers/ItemPowers/') or name.startswith('Entity/Items/'))
    pp += struct.pack('<QIHH', p, len(ix), len(l), 1 if own else 0); ix += [at[i] for i in sorted(l)]
out = struct.pack('<II', len(powers), len(used)) + ip + pp + struct.pack('<%dH' % len(ix), *ix)
open(os.path.join(here, '../data/buff_items.bin'), 'wb').write(out)
print(len(powers), 'buff powers', len(used), 'items', len(out), 'bytes')
