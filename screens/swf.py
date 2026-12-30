"""Reads a .gfx movie: tags, exported names, sprites and what is placed in them. usage: python -I swf.py <movie or dumped export> [sprite name or id ...]"""
import struct, sys, re
def load(path):
    b = open(path, 'rb').read()
    if b[:3] != b'GFX': b = b[b.index(b'GFX'):]
    return b[:struct.unpack_from('<I', b, 4)[0]]
def start(b): return 8 + ((5 + 4 * (b[8] >> 3)) + 7) // 8 + 4
def tags(b, p):
    while p < len(b):
        v = struct.unpack_from('<H', b, p)[0]; t, l = v >> 6, v & 63; q = p + 2
        if l == 63: l = struct.unpack_from('<I', b, q)[0]; q += 4
        yield t, b[q:q + l], b[p:q + l]; p = q + l
        if t == 0: return
def tag(t, d): return struct.pack('<HI', t << 6 | 63, len(d)) + d
def names(b):
    r = {}
    for t, d, _ in tags(b, start(b)):
        if t in (56, 57, 71):
            k = 0
            if t != 56: k = d.index(b'\0') + 1 + (2 if t == 71 else 0)
            n = struct.unpack_from('<H', d, k)[0]; k += 2
            for _ in range(n): i = struct.unpack_from('<H', d, k)[0]; e = d.index(b'\0', k + 2); r[i] = d[k + 2:e].decode(); k = e + 1
    return r
class Bits:
    def __init__(s, d, p): s.d, s.p = d, p * 8
    def u(s, n):
        v = 0
        for _ in range(n): v = v << 1 | s.d[s.p >> 3] >> (7 - (s.p & 7)) & 1; s.p += 1
        return v
    def s(s, n): v = s.u(n); return v - (1 << n) if n and v >> (n - 1) else v
    def end(s): return (s.p + 7) >> 3
def matrix(d, p):
    b = Bits(d, p); sx = sy = 1.0
    if b.u(1): n = b.u(5); sx, sy = b.s(n) / 65536, b.s(n) / 65536
    if b.u(1): n = b.u(5); b.s(n), b.s(n)
    n = b.u(5); x, y = b.s(n) / 20, b.s(n) / 20; return (x, y, round(sx, 3), round(sy, 3)), b.end()
def place(t, d):
    f = d[0]; p = 1; f3 = 0
    if t == 70: f3 = d[1]; p = 2
    dep = struct.unpack_from('<H', d, p)[0]; p += 2; c = m = nm = None
    if f3 & 8 or (f3 & 16 and f & 2): p = d.index(b'\0', p) + 1
    if f & 2: c = struct.unpack_from('<H', d, p)[0]; p += 2
    if f & 4: m, p = matrix(d, p)
    if f & 8:
        b = Bits(d, p); add, mul = b.u(1), b.u(1); n = b.u(4)
        for _ in range(4 * (add + mul)): b.s(n)
        p = b.end()
    if f & 16: p += 2
    if f & 32: nm = d[p:d.index(b'\0', p)].decode()
    return dep, c, m, nm
def sprites(b): return {struct.unpack_from('<H', d)[0]: d for t, d, _ in tags(b, start(b)) if t == 39}
def show(b, tg, nm, ind=1):
    fr = 1
    for t, d, _ in tg:
        if t in (26, 70): dep, c, m, n = place(t, d); print('  ' * ind, 'place', dep, 'id', c, nm.get(c, ''), m, n)
        elif t == 28: print('  ' * ind, 'remove', struct.unpack_from('<H', d)[0])
        elif t == 1: print('  ' * ind, '-- frame', fr); fr += 1
        elif t == 43: print('  ' * ind, 'label', d[:-1])
        elif t in (12, 59): print('  ' * ind, 'action', t, len(d), nm.get(struct.unpack_from('<H', d)[0], '') if t == 59 else '')
if __name__ == '__main__':
    b = load(sys.argv[1]); nm = names(b); sp = sprites(b); inv = {v: k for k, v in nm.items()}
    if len(sys.argv) == 2: print('main', b[8:start(b)].hex()); show(b, (x for x in tags(b, start(b)) if x[0] in (1, 12, 26, 43, 70)), nm)
    for a in sys.argv[2:]:
        i = inv.get(a, None) if not a.isdigit() else int(a); print(a, i)
        if i in sp: show(b, tags(sp[i], 4), nm)
