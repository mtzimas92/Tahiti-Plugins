# Builds data/master_skills.bin: power prototype id -> the name the damage meter shows.
#   python -I tools/skills.py <names.tsv> <game folder> [report.tsv]
# names.tsv comes from the sip build tool (set NAMES=<file> when building the sip, see sipbuild/PowerNames.cs).
# A power with its own in-game name keeps it. Hidden effect powers (missiles, hotspots, combos, procs) take the name of the power, talent or item
# that starts them, found by following the references backward; when nothing starts them, their prototype's name is written out.
import sys, os, re, struct, glob, collections
src, game = sys.argv[1], sys.argv[2]
S = {}
for f in sorted(glob.glob(os.path.join(game, 'Data/Game/Loco/eng.all/eng.all_*.string'))):
    for g in (f + '.original', f):                       # the game's own file first, when a changed copy is installed
        if not os.path.exists(g): continue
        d = open(g, 'rb').read(); n = struct.unpack_from('<H', d, 4)[0]; p = 6
        for _ in range(n):
            i, c, fl, off = struct.unpack_from('<QHHI', d, p); S.setdefault(i, d[off:d.find(b'\0', off)].decode('utf-8', 'replace')); p += 16 + 14 * (max(c, 1) - 1)
def clean(t):
    t = re.sub(r'^(\[PH\]\s*)?Away (?=[A-Z])|^\[PH\]\s*|#[A-Za-z/]+#', '', t.replace('&', ' and ').replace('<', '').replace('>', '')); t = re.sub(r'\$[A-Za-z0-9_.]+\$', '', t)
    t = t.translate({0x2019: 39, 0x2018: 39, 0x201c: 34, 0x201d: 34, 0x2013: 45, 0x2014: 45})
    return re.sub(r'\s+', ' ', ''.join(ch for ch in t if 32 <= ord(ch) < 127)).strip()
BAD = re.compile(r'^(test|do not|dnt|placeholder|deprecated|unused|todo|power name|summon teamup$|health over time$|shield$|damage$|hotspot$|debuff$)|\btest\b', re.I)
class Node: pass
N = {}
for l in open(src, encoding='utf-8'):
    c = l.rstrip('\n').split('\t')
    if c[0] == 'T': continue
    x = Node(); x.kind, x.id, x.path = c[0], int(c[1]), c[2]; x.own = clean(S.get(int(c[3]), '')); x.inh = clean(S.get(int(c[4]), '')); x.refs = [int(r) for r in c[6].split(',') if r]
    if BAD.search(x.own): x.own = ''
    if BAD.search(x.inh): x.inh = ''
    x.base = x.path.split('/')[-1][:-10]; x.talent = '/Talents/' in x.path or 'Talent' in x.base; N[x.id] = x
back = collections.defaultdict(list)
for x in N.values():
    for r in x.refs:
        if r in N and r != x.id: back[r].append(x)
def words(s): return set(w.lower() for w in re.findall(r'[A-Z]?[a-z]+|[A-Z]+(?![a-z])|\d+', s)) - {'effect', 'proc', 'combo', 'hotspot', 'missile', 'end', 'power', 'damage', 'summon', 'hit', 'the', 'of'}
def folder(x): return '/'.join(x.path.split('/')[:3])
def pick(x, cand):
    """of the named things one step up, the one that fits best: same hero, real power before talent, most words in common"""
    w = words(x.base)
    def score(c): return (folder(c) == folder(x), len(w & (words(c.base) | words(c.own or c.inh))), c.kind == 'power' and not c.talent, -len(c.path))
    return max(cand, key=score)
def trace(x):
    seen = {x.id}; level = [x]
    for _ in range(6):
        nxt = []; named = []
        for y in level:
            for c in back[y.id]:
                if c.id in seen: continue
                seen.add(c.id)
                if c.kind in ('power', 'item') and (c.own or c.inh): named.append(c)
                elif c.kind in ('power', 'affix', 'cond'): nxt.append(c)
        pw = [c for c in named if c.kind == 'power' and not c.path.startswith('Powers/EnemyPowers')]
        if pw:
            same = [c for c in pw if folder(c) == folder(x)]
            c = pick(x, same or pw); return c.own or c.inh, 'power'
        it = {(c.own or c.inh) for c in named if c.kind == 'item'}
        if len(it) == 1: return it.pop(), 'item'
        if it: return None, 'items'
        level = nxt
        if not level: break
    return None, 'none'
PATH = {x.path: x for x in N.values()}
SUF = re.compile(r'(End|Effect|Hotspot|Missile|Proc|Bleed|Cooldown|Spec|Combo|Debuff|Buff|Dot|DoT|Condition|Tick|Pulse|Burst|Aura|Hit|Impact|Explosion|Final|Start|Loop|Cast|Damage|Stun|Slow|Passive|Hidden|Pet|Summon|Spawn|Energy|Gain|Splash|Visual|Left|Right|Center|[A-D]|\d+)$')
def sibling(x):
    """the named power beside it whose prototype name is the start of this one's: WebSplatVulnerabilityEffect -> WebSplat"""
    dirs = [x.path.rsplit('/', 1)[0]]; dirs += [dirs[0] + '/Talents', dirs[0].rsplit('/', 1)[0]]; stem = re.sub(r'^Away', '', x.base)        # Away...: a team-up's skill while another hero is played
    if 'Player/' not in x.path and not x.base.startswith('Away'): return None
    w = re.findall(r'[A-Z]?[a-z]+|[A-Z]+(?![a-z])|\d+', stem)
    while len(w) > 1:
        w.pop()
        if len(w) == 1 and not SUF.search(x.base): break
        for d in dirs:
            y = PATH.get(d + '/' + ''.join(w) + '.prototype')
            if y and y.own: return y.own
    return None
def spell(s):
    s = re.sub(r'^Away(?=[A-Z])', '', s).replace('DoT', '')
    s = re.sub(r'^(Unique|Art|Artifact|Insignia|Legendary|Medal|Leg|RunewordAffix|Runeword)\d*(?=[A-Z])', '', s)
    s = re.sub(r'([a-z0-9])([A-Z])', r'\1 \2', s); s = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1 \2', s)
    s = re.sub(r'(?<=[a-z])(\d)', r' \1', s)
    t = re.sub(r'\b(Effect|Proc|Hotspot|Missile|Combo|Power|Hidden|Passive|Mechanics|Loot20|T[123]|Mechanic|Trigger|Visual|Toggle|OLD|Template)\b', '', s); t = re.sub(r'(?<=\w) Attack\s*$', '', t); return clean(t if t.strip() else s)
def cut(t, n=30):
    if len(t) <= n: return t
    return t[:n + 1].rsplit(' ', 1)[0] if ' ' in t[:n + 1] else t[:n]
names = {}; how = {}
for x in N.values():
    if x.kind != 'power': continue
    enemy = x.path.startswith('Powers/EnemyPowers')
    if x.own: t, h = x.own, 'own'
    else:
        t, h = trace(x) if not enemy else (None, 'none')
        if not t and not enemy:
            t = None if x.inh and x.base.startswith('Away') else sibling(x)
            if t: h = 'sibling'
        if not t and x.inh: t, h = x.inh, 'parent'
        if not t:
            if enemy: continue
            t, h = spell(x.base), 'spelled'
    names[x.id] = cut(t); how[x.id] = h
print(len(names), 'powers', collections.Counter(how.values()))
ids = sorted(names); pool = bytearray(); offs = {}
for i in ids:
    if names[i] not in offs: offs[names[i]] = len(pool); pool += names[i].encode() + b'\0'
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'data', 'master_skills.bin')
open(out, 'wb').write(struct.pack('<II', len(ids), len(pool)) + b''.join(struct.pack('<QI', i, offs[names[i]]) for i in ids) + bytes(pool))
if len(sys.argv) > 3:
    with open(sys.argv[3], 'w', encoding='utf-8') as f:
        for i in ids: f.write('%s\t%s\t%s\n' % (how[i], names[i], N[i].path))
