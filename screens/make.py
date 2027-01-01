"""Adds our own controls to seven of the game's screens and writes them as loose movies, which Jarvis loads instead of the packaged ones:
  craftingPanel.gfx  the amount row of the crafter window  (clip tbueAmount: amount, setAmount(n), leave())
  stashPanel.gfx     the search field of the inventory and stash window  (clip tbueSearch: query, clear(), leave())
                     the list of tabs is four wide in place of three
  vendorPanel.gfx    SELL ALL and DONATE ALL, with the highest rarity they take  (clip tbueBulk: limit, go, ask, setCounts(sell, donate))
  characterSheet.gfx the COSTUMES button in the title bar of the hero window  (clip tbueCostumes: clicked, on, setOn(n))
                     and the SORT button beside it, with its list  (clip tbueSort: pick, the row clicked, from 1; down, set by the plugin at a click). The hero's title box under the list is
                     folded while the list is open and a few frames longer, or it takes the same clicks
  rosterPanel.gfx    the Favorites tab of the hero roster  (movie root: tbueFavs = ",id,id," of prototype ids, tbueSetFavs(s))
                     and the UNASSIGN button of its team-up tab, in place of Select while the picked team-up is the hero's own: asks the server for team-up "1"
  partyHudPanel.gfx  the DPS METER bar at the top left  (clip tbueDps: open, setOpen(n), point() fills x, y with the meter's place on the stage),
                     and the latency text beside it, which the stock movie never updates
  mapWaypointPanel.gfx  picks the difficulty by itself for a place that allows only one
All but the tab, UNASSIGN and the latency stay hidden until the plugin shows them, so a player without the plugin sees the stock window. Everything else in the movies is unchanged.
The stock movies are in stock/, which is not in the repository because they are game files (from the 1.52 MarvelHUD_SF.upk: MHO_UPK_Mod --dump-export, then swf.load).
usage: python -I screens/make.py"""
import math, os, struct, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, here)
import swf, as2c
ROSTER_FONT = 122                                                                                          # $Strat2Medium in rosterPanel
class W:
    def __init__(s): s.b = ''
    def u(s, v, n): s.b += format(v, '0%db' % n) if n else ''; return s
    def s(s, v, n): return s.u(v & ((1 << n) - 1), n)
    def out(s): b = s.b + '0' * (-len(s.b) % 8); return bytes(int(b[i:i + 8], 2) for i in range(0, len(b), 8))
def nb(*v): return max(max(x, ~x).bit_length() + 1 for x in v)
def tw(x): return round(x * 20)
def rect(x, y, w, h): v = tw(x), tw(x + w), tw(y), tw(y + h); n = nb(*v); r = W().u(n, 5); [r.s(k, n) for k in v]; return r.out()
def matrix(sx, sy, x, y):
    a, b = round(sx * 65536), round(sy * 65536); n = nb(a, b); x, y = tw(x), tw(y); m = nb(x, y) if x or y else 0
    return W().u(1, 1).u(n, 5).s(a, n).s(b, n).u(0, 1).u(m, 5).s(x, m).s(y, m).out()
def shape(i, w, h, parts):
    """parts: (x, y, w, h, fill), fill either 'rrggbbaa' or (bitmap id, scale x, scale y, x, y)"""
    f = b''
    for *_, c in parts: f += b'\0' + bytes.fromhex(c) if isinstance(c, str) else b'\x41' + struct.pack('<H', c[0]) + matrix(c[1] * 20, c[2] * 20, c[3], c[4])
    n = len(parts).bit_length(); r = W().u(n, 4).u(0, 4)
    for k, (x, y, a, b, _) in enumerate(parts):
        X, Y = tw(x), tw(y); m = nb(X, Y)
        r.u(0, 1).u(0b00011, 5).u(m, 5).s(X, m).s(Y, m).u(k + 1, n)                                             # move there, this part's fill on the left
        for dx, dy in ((0, tw(b)), (tw(a), 0), (0, -tw(b)), (-tw(a), 0)):
            d = dx or dy; q = max(nb(d), 2); r.u(0b11, 2).u(q - 2, 4).u(0, 1).u(1 if dy else 0, 1).s(d, q)
    r.u(0, 6)
    return swf.tag(32, struct.pack('<H', i) + rect(0, 0, w, h) + bytes([len(parts)]) + f + b'\0' + r.out())
def star(i, w, r, color):
    """a five-pointed star of radius r in the middle of a w x w square"""
    c = w / 2; return poly(i, w, w, [(c + (r if k % 2 == 0 else r * .45) * math.sin(k * math.pi / 5), c - (r if k % 2 == 0 else r * .45) * math.cos(k * math.pi / 5)) for k in range(10)], color)
def poly(i, w, h, points, color):
    P = [(tw(x), tw(y)) for x, y in points]
    m = nb(*P[0]); b = W().u(1, 4).u(0, 4).u(0, 1).u(0b00011, 5).u(m, 5).s(P[0][0], m).s(P[0][1], m).u(1, 1)
    for (x0, y0), (x1, y1) in zip(P, P[1:] + P[:1]): q = max(nb(x1 - x0, y1 - y0), 2); b.u(0b11, 2).u(q - 2, 4).u(1, 1).s(x1 - x0, q).s(y1 - y0, q)
    return swf.tag(32, struct.pack('<H', i) + rect(0, 0, w, h) + b'\1\0' + bytes.fromhex(color) + b'\0' + b.u(0, 6).out())
STOP = swf.tag(12, b'\x07\0')                                                                              # without it a button's up, over and down frames play in a loop
def button(i, bmp, bw, bh, w, h, cap=12):
    k = h / bh; c = cap * k; m = (w - 2 * c) / (bw - 2 * cap)                                              # the art's ends keep their form, the middle is stretched
    return shape(i, w, h, [(0, 0, c, h, (bmp, k, k, 0, 0)), (c, 0, w - 2 * c, h, (bmp, m, k, c - cap * m, 0)), (w - c, 0, c, h, (bmp, k, k, w - bw * k, 0))])
def box(i, w, h): return shape(i, w, h, [(0, 0, w, 1, '4f86a5ff'), (0, h - 1, w, 1, '4f86a5ff'), (0, 1, 1, h - 2, '4f86a5ff'), (w - 1, 1, 1, h - 2, '4f86a5ff'), (1, 1, w - 2, 3, '080b0eff'), (1, 4, w - 2, h - 5, '10161cff')])
def edit(i, w, h, font, size, color, align, text='', maxlen=0, typed=False):
    f1 = 0x05 | (0x80 if text else 0) | (0x02 if maxlen else 0) | (0 if typed else 0x08); f2 = 0x21 | (0 if typed else 0x10)
    return swf.tag(37, struct.pack('<H', i) + rect(0, 0, w, h) + bytes([f1, f2]) + struct.pack('<HH', font, tw(size)) + bytes.fromhex(color) + (struct.pack('<H', maxlen) if maxlen else b'')
                   + bytes([align]) + struct.pack('<HHHh', 0, 0, 0, 0) + b'\0' + (text.encode() + b'\0' if text else b''))
def place(depth, i, x, y, name=''): return swf.tag(26, bytes([0x06 | (0x20 if name else 0)]) + struct.pack('<HH', depth, i) + matrix(1, 1, x, y) + (name.encode() + b'\0' if name else b''))
def swap(depth, i): return swf.tag(26, b'\3' + struct.pack('<HH', depth, i))
SHOW = b'\x40\0'
def sprite(i, frames): return swf.tag(39, struct.pack('<HH', i, len(frames)) + b''.join(f + SHOW for f in frames) + b'\0\0')
class Build:
    def __init__(s, path, first=400): s.b = swf.load(path); s.id = first; s.defs = b''; s.inside = {}; s.moved = {}
    def add(s, make, *a, **k): s.id += 1; s.defs += make(s.id, *a, **k); return s.id
    def btn(s, art, bw, bh, w, h, font, text, size=14, color='ffffffff', cap=12):
        up, over, down = (s.add(button, a, bw, bh, w, h, cap) for a in art); t = s.add(edit, w, h, font, size, color, 2, text)
        return s.add(sprite, [place(1, up, 0, 0) + place(2, t, 0, (h - size * 1.25) / 2 - 2) + STOP, swap(1, over), swap(1, down)])
    def put(s, sprite_id, first, code):
        """adds tags and script to the first frame of one of the movie's own sprites; the clips made so far are defined before it"""
        s.inside[sprite_id] = s.defs, first + swf.tag(12, as2c.compile(code) + b'\0'); s.defs = b''
    def move(s, depth, dx=0, wider=1, clip=None):
        """moves one of the clips on the movie's own timeline to the right, makes it wider, or puts another in its place"""
        s.moved[depth] = dx, wider, clip
    def shifted(s, t, d):
        depth, c, m, _ = swf.place(t, d)
        if t != 26 or not m or depth not in s.moved: return None
        dx, wider, clip = s.moved.pop(depth); p = 3
        if d[0] & 2: d = d[:3] + struct.pack('<H', clip or c) + d[5:]; p = 5
        end = swf.matrix(d, p)[1]; return s.defs_once() + swf.tag(26, d[:p] + matrix(m[2] * wider, m[3], m[0] + dx, m[1]) + d[end:])
    def defs_once(s): d, s.defs = s.defs, b''; return d
    def write(s, out, clip, x, y, name, code, more=b'', depth=90):
        out_, end = [s.b[8:swf.start(s.b)]], 0
        for t, d, raw in swf.tags(s.b, swf.start(s.b)):
            if t == 1:
                assert not end; end = 1; out_ += [s.defs, (place(depth, clip, x, y, name) if clip else b'') + more, swf.tag(12, as2c.compile(code) + b'\0')]
            if t in (26, 70): raw = s.shifted(t, d) or raw
            i = struct.unpack_from('<H', d)[0] if t == 39 else 0
            if i in s.inside:
                defs, first = s.inside.pop(i); body, done = d[:4], 0
                for t2, _, raw2 in swf.tags(d, 4):
                    if t2 == 1 and not done: body += first; done = 1
                    body += raw2
                raw = defs + swf.tag(39, body)
            out_.append(raw)
        assert not s.moved and not s.inside
        body = b''.join(out_); os.makedirs(os.path.dirname(out), exist_ok=True)
        open(out, 'wb').write(s.b[:4] + struct.pack('<I', 8 + len(body)) + body); print(os.path.basename(out), len(s.b), '->', 8 + len(body))
OUT = os.path.join(here, 'GFx', 'MarvelHUD')
# shared: leave the field when Enter or Esc is pressed or something else is clicked; the game hears no hotkeys while typing
FIELD = '''
def focused(): this._parent._parent.tbueFocus(True)
def lost(): this._parent._parent.tbueFocus(False)
def tbueFocus(on):
    this.typing = on
    flash.external.ExternalInterface.call("SetCaptureInput", on)
    this.refresh()
def leave():
    if this.typing: Selection.setFocus(None)
def onKeyDown():
    if this.typing:
        k = Key.getCode()
        if k == 27: this.escape()
        if k == 13 or k == 27: this.leave()
def onMouseDown():
    if this.typing and not this.field.hitTest(_root._xmouse, _root._ymouse, False): this.leave()
row.typing = False
row.tbueFocus = tbueFocus
row.leave = leave
row.onKeyDown = onKeyDown
row.onMouseDown = onMouseDown
row.field.tf.onSetFocus = focused
row.field.tf.onKillFocus = lost
Key.addListener(row)
row._visible = False
row.refresh()
'''
def indent(s): return ''.join('    ' + l + '\n' for l in s.strip('\n').split('\n'))
def wrap(clip, code): return 'def tbueInit():\n    row = this.%s\n' % clip + indent(code) + indent(FIELD) + 'this.tbueInit = tbueInit\nthis.tbueInit()\n'
def crafting(src):
    m = Build(src); med, bold = 57, 80; H = 24; art = (48, 45, 46)
    kids = [place(1, m.add(edit, 64, H, med, 15, 'e6ebf0ff', 1, 'AMOUNT'), 0, 1, 'label')]
    for n, (name, w, x, text) in enumerate((('minus', 22, 66, '-'), ('plus', 22, 128, '+'), ('one', 22, 154, '1'), ('ten', 28, 178, '10'), ('most', 40, 208, 'MAX'))):
        kids.append(place(2 + n, m.btn(art, 124, 36, w, H, med, text), x, 0, name))
    f = m.add(sprite, [place(1, m.add(box, 36, H), 0, 0) + place(2, m.add(edit, 36, H, med, 15, 'ffffffff', 2, '1', 3, True), 0, 1, 'tf')])
    row = m.add(sprite, [b''.join(kids) + place(10, f, 90, 0, 'field')])
    m.write(os.path.join(OUT, 'craftingPanel.gfx'), row, 126, 592, 'tbueAmount', wrap('tbueAmount', '''
row.amount = 1
row.recipe = None
row.field.tf.restrict = "0-9"
def setAmount(n):
    if n < 1: n = 1
    if n > 100 and n != 65535: n = 100
    this.amount = n
    this.refresh()
def refresh():
    if not this.typing:
        if this.amount == 65535: this.field.tf.text = "MAX"
        else: this.field.tf.text = "" + this.amount
    if this.amount > 1: this.field.tf.textColor = 16760410
    else: this.field.tf.textColor = 16777215
def typed():
    row = this._parent._parent
    n = Number(this.text)
    if not (n > 0): n = 1
    if n > 100: n = 100
    row.amount = n
def escape(): this.amount = 1
def onEnterFrame():
    p = this._parent
    if p.toggleStashButton_mc._visible:
        this._x = 190
        this._y = 31
        this.label._visible = True
    else:
        this._x = 126
        this._y = 592
        this.label._visible = not p.recraftButton_mc._visible
    r = p.__get__selectedCraftingRecipeEntityId()
    if r != this.recipe:
        this.recipe = r
        this.leave()
        this.setAmount(1)
def over(): this.gotoAndStop(2)
def out(): this.gotoAndStop(1)
def press():
    this.gotoAndStop(3)
    this._parent.leave()
def click():
    this.gotoAndStop(2)
    row = this._parent
    n = row.amount
    if this.step != 0:
        if n == 65535: n = 100
        row.setAmount(n + this.step)
    else: row.setAmount(this.value)
def arm(b, step, value):
    b.step = step
    b.value = value
    b.onRollOver = this.over
    b.onRollOut = this.out
    b.onDragOut = this.out
    b.onReleaseOutside = this.out
    b.onPress = this.press
    b.onRelease = this.click
row.setAmount = setAmount
row.refresh = refresh
row.escape = escape
row.onEnterFrame = onEnterFrame
row.over = over
row.out = out
row.press = press
row.click = click
row.arm = arm
row.arm(row.minus, -1, 0)
row.arm(row.plus, 1, 0)
row.arm(row.one, 0, 1)
row.arm(row.ten, 0, 10)
row.arm(row.most, 0, 65535)
row.field.tf.onChanged = typed
'''))
TAB, WINDOW = 52, 520                                                                                      # how wide a tab's button is, and the stock window
def stash(src):
    m = Build(src); med = 57; H = 24; WD = 216
    f = m.add(sprite, [place(1, m.add(box, WD, H), 0, 0) + place(2, m.add(edit, WD - 30, H, med, 14, '8c98a4ff', 0, 'Search items'), 6, 1, 'hint') + place(3, m.add(edit, WD - 30, H, med, 14, 'ffffffff', 0, '', 26, True), 6, 1, 'tf')])
    row = m.add(sprite, [place(1, f, 0, 0, 'field') + place(2, m.btn((50, 51, 52), 160, 30, 22, 20, med, 'X', 12, cap=6), WD - 24, 2, 'x')])
    # the list of tabs is four wide in place of three: it and the window grow, and what is right of it moves. Five would put the window under the team-up window, which opens beside it
    D = TAB; k = (WINDOW + D) / WINDOW
    def frame(x, w): return [(x, 62, w, 392, 'ffffffff'), (x + 1, 63, w - 2, 390, '0b0f13ff')]
    m.move(5, 0, 1, m.add(shape, 514 + D, 462, frame(48, 179 + D) + frame(241 + D, 272)))
    m.move(1, 0, k); m.move(3, 0, k); m.move(4, 0, k); m.move(14, 0, k); m.move(6, 0, (175 + D) / 175)
    for depth in (8, 9, 10, 12, 13, 16): m.move(depth, D)
    m.move(18, D / 2)
    m.write(os.path.join(OUT, 'stashPanel.gfx'), row, 238 + D, 30, 'tbueSearch', wrap('tbueSearch', '''
row.query = ""
def refresh():
    this.field.hint._visible = this.query == "" and not this.typing
    this.x._visible = this.query != ""
def typed():
    row = this._parent._parent
    row.query = this.text
    row.refresh()
def clear():
    this.query = ""
    this.field.tf.text = ""
    this.refresh()
def escape(): this.clear()
def over(): this.gotoAndStop(2)
def out(): this.gotoAndStop(1)
def press(): this.gotoAndStop(3)
def click():
    this.gotoAndStop(1)
    this._parent.clear()
row.refresh = refresh
row.clear = clear
row.escape = escape
row.x.onRollOver = over
row.x.onRollOut = out
row.x.onReleaseOutside = out
row.x.onPress = press
row.x.onRelease = click
row.field.tf.onChanged = typed
'''), depth=15)                                                                                 # under the window's own dialogs
def vendor(src):
    m = Build(src, 600); med, H = 181, 22
    def face(w, edge, top, low): return m.add(shape, w, H, [(0, 0, w, 1, edge), (0, H - 1, w, 1, edge), (0, 1, 1, H - 2, edge), (w - 1, 1, 1, H - 2, edge), (1, 1, w - 2, H / 2 - 1, top), (1, H / 2, w - 2, H / 2 - 1, low)])
    def btn(w, text, colors): return m.add(sprite, [place(1, face(w, *colors[0]), 0, 0) + place(2, m.add(edit, w, H, med, 13, 'ffffffff', 2, text), 0, 1.5, 'tf') + STOP] + [swap(1, face(w, *c)) for c in colors[1:]])
    blue = ('70b5dbff', '2b6b9cff', '1b4362ff'), ('ffffffff', '4a8fc4ff', '2f658dff'), ('70b5dbff', '1b4362ff', '14324aff')
    dark = ('4f86a5ff', '141c24ff', '0b0f13ff'), ('ffffffff', '24323fff', '141c24ff'), ('4f86a5ff', '0b0f13ff', '0b0f13ff')
    row = m.add(sprite, [place(1, btn(98, 'EPIC', dark), 0, 0, 'rarity') + place(2, btn(74, 'SELL ALL', blue), 101, 0, 'sell') + place(3, btn(90, 'DONATE ALL', blue), 178, 0, 'donate')])
    m.write(os.path.join(OUT, 'vendorPanel.gfx'), row, 232, 187, 'tbueBulk', '''
row = this.tbueBulk
row.limit = 4
row.go = 0
row.ask = 0
row.asked = 0
row.left = 0
row.counts = [0, 0, 0]
row.names = ["", "COMMON", "UNCOMMON", "RARE", "EPIC", "COSMIC"]
row.colors = [0, 14737632, 8056680, 7061759, 13077759, 16769356]
def show(b, kind, text):
    n = this.counts[kind]
    b._alpha = 100
    b.tf.textColor = 16777215
    if n == 0: b._alpha = 45
    if this.asked == kind:
        b.tf.text = "SURE? " + n
        b.tf.textColor = 16760410
    else:
        if n == 0: b.tf.text = text
        else: b.tf.text = text + " " + n
def refresh():
    this.rarity.tf.text = "MAX " + this.names[this.limit]
    this.rarity.tf.textColor = this.colors[this.limit]
    this.show(this.sell, 1, "SELL ALL")
    this.show(this.donate, 2, "DONATE ALL")
def setCounts(s, d):
    if this.asked > 0 and (s != this.counts[1] or d != this.counts[2]): this.asked = 0
    this.counts = [0, s, d]
    this.refresh()
def tick():
    if this.left > 0:
        this.left = this.left - 1
        if this.left == 0:
            this.asked = 0
            this.refresh()
def over(): this.gotoAndStop(2)
def out(): this.gotoAndStop(1)
def press(): this.gotoAndStop(3)
def pickRarity():
    this.gotoAndStop(2)
    p = this._parent
    p.asked = 0
    p.limit = p.limit + 1
    if p.limit > 5: p.limit = 1
    p.counts = [0, 0, 0]
    p.ask = 1
    p.refresh()
def click():
    this.gotoAndStop(2)
    p = this._parent
    if p.counts[this.kind] > 0:
        if p.asked == this.kind:
            p.asked = 0
            p.go = this.kind
        else:
            p.asked = this.kind
            p.left = 150
        p.refresh()
def arm(b, kind):
    b.kind = kind
    b.onRollOver = this.over
    b.onRollOut = this.out
    b.onDragOut = this.out
    b.onReleaseOutside = this.out
    b.onPress = this.press
    b.onRelease = this.click
row.show = show
row.refresh = refresh
row.setCounts = setCounts
row.onEnterFrame = tick
row.over = over
row.out = out
row.press = press
row.click = click
row.arm = arm
row.arm(row.rarity, 0)
row.arm(row.sell, 1)
row.arm(row.donate, 2)
row.rarity.onRelease = pickRarity
row._visible = False
row.refresh()
''')
SORTS = ('Usable By', 'Rarity', 'Item Type', 'Gear Slot', 'Item Grade', 'Alphabetical', 'Rarity (Low to High)', 'Item Grade (Low to High)', 'Alphabetical (Z to A)')   # as in the stash; sort_bag in closet.c has the same order
def sheet(src):
    m = Build(src); med = 57; w, h = 104, 20
    def face(edge, top, low): return m.add(shape, w, h, [(0, 0, w, 1, edge), (0, h - 1, w, 1, edge), (0, 1, 1, h - 2, edge), (w - 1, 1, 1, h - 2, edge), (1, 1, w - 2, h / 2 - 1, top), (1, h / 2, w - 2, h / 2 - 1, low)])
    up, over, down, on, onover = face('70b5dbff', '2b6b9cff', '1b4362ff'), face('ffffffff', '4a8fc4ff', '2f658dff'), face('70b5dbff', '1b4362ff', '14324aff'), face('ffd9b0ff', 'e8731fff', '8f4512ff'), face('ffffffff', 'ff8c3aff', 'b35a1cff')
    t = m.add(edit, w, h, med, 14, 'ffffffff', 2, 'COSTUMES')
    row = m.add(sprite, [place(1, up, 0, 0) + place(2, t, 0, -.5) + STOP] + [swap(1, i) for i in (over, down, on, onover)])
    SW, RW, RH = 46, 176, 22
    def small(edge, top, low): return m.add(shape, SW, h, [(0, 0, SW, 1, edge), (0, h - 1, SW, 1, edge), (0, 1, 1, h - 2, edge), (SW - 1, 1, 1, h - 2, edge), (1, 1, SW - 2, h / 2 - 1, top), (1, h / 2, SW - 2, h / 2 - 1, low)])
    s1, s2, s3 = small('70b5dbff', '2b6b9cff', '1b4362ff'), small('ffffffff', '4a8fc4ff', '2f658dff'), small('70b5dbff', '1b4362ff', '14324aff')
    sb = m.add(sprite, [place(1, s1, 0, 0) + place(2, m.add(edit, SW, h, med, 14, 'ffffffff', 2, 'SORT'), 0, -.5) + STOP, swap(1, s2), swap(1, s3)])
    plain, lit = m.add(shape, RW - 2, RH, [(0, 0, RW - 2, RH, '10161cff')]), m.add(shape, RW - 2, RH, [(0, 0, RW - 2, RH, '2b6b9cff')])
    rows = [m.add(sprite, [place(1, plain, 0, 0) + place(2, m.add(edit, RW - 14, RH, med, 14, 'ffffffff', 0, t), 8, 0) + STOP, swap(1, lit)]) for t in SORTS]
    LH = RH * len(rows) + 2
    frame = m.add(shape, RW, LH, [(0, 0, RW, 1, '70b5dbff'), (0, LH - 1, RW, 1, '70b5dbff'), (0, 1, 1, LH - 2, '70b5dbff'), (RW - 1, 1, 1, LH - 2, '70b5dbff'), (1, 1, RW - 2, LH - 2, '10161cff')])
    lst = m.add(sprite, [place(1, frame, 0, 0) + b''.join(place(2 + i, r, 1, 1 + i * RH, 'r%d' % (i + 1)) for i, r in enumerate(rows))])
    srt = m.add(sprite, [place(1, lst, SW - RW, h + 2, 'list') + place(2, sb, 0, 0, 'b')])
    m.write(os.path.join(OUT, 'characterSheet.gfx'), row, 296, 34, 'tbueCostumes', '''
row = this.tbueCostumes
row.clicked = 0
row.on = 0
row.hot = 0
def refresh():
    n = 1 + this.hot
    if this.on > 0: n = 4 + this.hot
    this.gotoAndStop(n)
def setOn(n):
    this.on = n
    this.refresh()
def over():
    this.hot = 1
    this.refresh()
def out():
    this.hot = 0
    this.refresh()
def press(): this.gotoAndStop(3)
def click():
    this.clicked = 1
    this.refresh()
row.refresh = refresh
row.setOn = setOn
row.onRollOver = over
row.onRollOut = out
row.onDragOut = out
row.onReleaseOutside = out
row.onPress = press
row.onRelease = click
row._visible = False
def rowOver(): this.gotoAndStop(2)
def rowOut(): this.gotoAndStop(1)
def rowClick():
    this.gotoAndStop(1)
    p = this._parent
    if p.shut == 0:
        p.shut = 6
        p._alpha = 0
        p._parent.pick = this.n
def tick():
    l = this.list
    t = this._parent.titlesDropdown_mc
    if l.shut > 0:
        l.shut = l.shut - 1
        if l.shut == 0:
            l._visible = False
            l._alpha = 100
    if this.down > 0: this.outside()
    if l._visible:
        if this.held == 0:
            this.size = t._yscale
            t._yscale = 0
        this.held = 6
    else:
        if this.held > 0:
            this.held = this.held - 1
            if this.held == 0: t._yscale = this.size
def btnPress(): this.gotoAndStop(3)
def btnClick():
    this.gotoAndStop(2)
    if this._parent.list.shut == 0: this._parent.list._visible = not this._parent.list._visible
def outside():
    l = this.list
    this.down = 0
    if l._visible and l.shut == 0:
        x = l._xmouse
        y = l._ymouse
        if x < 0 or x > WIDE or y > HIGH or y < -24: l._visible = False
        if y < 0 and x < WIDE - 46: l._visible = False
s = this.tbueSort
s.pick = 0
s.list.shut = 0
s.held = 0
s.onEnterFrame = tick
s.b.onRollOver = rowOver
s.b.onRollOut = rowOut
s.b.onDragOut = rowOut
s.b.onReleaseOutside = rowOut
s.b.onPress = btnPress
s.b.onRelease = btnClick
s.down = 0
s.outside = outside
i = 1
while i < ROWS:
    r = s.list["r" + i]
    r.n = i
    r.onRollOver = rowOver
    r.onRollOut = rowOut
    r.onDragOut = rowOut
    r.onReleaseOutside = rowOut
    r.onRelease = rowClick
    i = i + 1
s.list._visible = False
s._visible = False
'''.replace('ROWS', str(len(SORTS) + 1)).replace('WIDE', str(RW)).replace('HIGH', str(LH)), place(700, srt, 406, 34, 'tbueSort'))
def roster(src, sample=''):
    # The movie still has the art of a third tab (RosterTabRight). The new tab shows the hero list with only the favorites in it.
    # A star on each hero's picture (clip 172, MarvelRosterListItemRenderer) marks a favorite: gold when it is one, else only a dark star under the mouse.
    m = Build(src); SW = 30
    edge, none, nonehot, full, fullhot = (m.add(star, SW, r, c) for r, c in ((14, '000000d0'), (11, '5a6672ff'), (11, 'c8d2dcff'), (11.5, 'ffb400ff'), (11.5, 'ffe27aff')))
    mark = m.add(sprite, [place(1, edge, 0, 0) + place(2, none, 0, 0) + STOP, swap(2, nonehot), swap(2, full), swap(2, fullhot)])
    m.put(172, place(30, mark, 8, 8, 'tbueStar'), '''
def onStar(): return this.data.displayName != None and this.tbueStar.hitTest(_root._xmouse, _root._ymouse, False)
def press(a, b, c):
    this.tbueDown = this.tbueOnStar()
    if not this.tbueDown: this.tbuePress(a, b, c)
def release(a, b, c):
    if this.tbueDown:
        this.tbueDown = False
        if this.tbueOnStar(): this.owner.ownerPanel.tbueToggle(this.data.prototypeIdStr)
    else: this.tbueRelease(a, b, c)
def look():
    t = this._parent
    fav = t.owner.ownerPanel.tbueIsFav(t.data.prototypeIdStr)
    this._visible = t.data.displayName != None and (fav or t.hitTest(_root._xmouse, _root._ymouse, False))
    n = 1
    if fav: n = 3
    if t.tbueOnStar(): n = n + 1
    if this._currentframe != n: this.gotoAndStop(n)
if this.tbueReady != True:
    this.tbueReady = True
    this.tbueOnStar = onStar
    this.tbuePress = this.handleMousePress
    this.tbueRelease = this.handleMouseRelease
    this.handleMousePress = press
    this.handleMouseRelease = release
    if this.onPress != None:
        this.onPress = press
        this.onRelease = release
this.tbueStar.onEnterFrame = look
''')
    hint = m.add(sprite, [place(1, m.add(edit, 380, 60, ROSTER_FONT, 16, 'a8b4c0ff', 2, 'No favorite heroes yet'), 0, 0, 'tf')])
    m.write(os.path.join(OUT, 'rosterPanel.gfx'), hint, 64, 300, 'tbueHint', '''
this.tbueFavs = "SAMPLE"
this.tbueHint._visible = False
this.tbueCreateTabs = this.CreateTabs
this.tbueListVisible = this.setCurrentListVisible
this.tbueRosterUpdate = this.handleEvent_HeroRosterUpdate
this.tbueUpdateCurrent = this.handleEvent_HeroRosterUpdateCurrent
this.tbueUpdateAvatar = this.handleEvent_HeroRosterUpdateAvatar
def createTabs(info):
    this.tbueCreateTabs(info)
    h = this.tabAttachment_mc
    tab = h.attachMovie("RosterTabRight", "tab2_mc", h.getNextHighestDepth())
    tab._x = this.TAB_X_DIFF * 2
    tab.mc = this.heroRosterList_mc
    tab.tbueFavorites = True
    tab.forceAllCaps = True
    tab.ForceSetDisplayText("Favorites")
    this.m_TabArray.push(tab)
    tab.addEventListener("click", this, "OnTabButton")
def listVisible():
    l = this.heroRosterList_mc
    fav = this.m_currentTab.tbueFavorites == True
    all = this.tbueAll
    want = all
    if fav:
        want = []
        i = 0
        while i < all.length:
            if this.tbueIsFav(all[i].prototypeIdStr): want.push(all[i])
            i = i + 1
    if all != None and (fav or this.tbueWasFav):
        l.__set__selectedIndex(-1)
        l.__set__dataProvider(want)
        l.invalidateData()
        this.switchButton_mc._visible = False
        this.tryButton_mc._visible = False
        this.unlockButton_mc._visible = False
        this.teamUpSelectButton_mc._visible = False
        this.teamUpViewButton_mc._visible = False
    this.tbueWasFav = fav
    this.tbueHint._visible = fav and want.length == 0
    this.tbueListVisible()
def rosterUpdate(e):
    this.tbueAll = e.characterList
    this.tbueRosterUpdate(e)
def updateOne(e):
    i = 0
    while i < this.tbueAll.length:
        if this.tbueAll[i].prototypeIdStr == e.prototypeIdStr: this.tbueAll[i] = e
        i = i + 1
def updateCurrent(e):
    this.tbueUpdateOne(e)
    this.tbueUpdateCurrent(e)
def updateAvatar(e):
    this.tbueUpdateOne(e)
    this.tbueUpdateAvatar(e)
def step(d):
    i = 0
    n = this.m_TabArray.length
    while i < n and this.m_TabArray[i] != this.m_currentTab: i = i + 1
    i = i + d
    if i > n - 1: i = 0
    if i < 0: i = n - 1
    this.SelectTab(this.m_TabArray[i])
def nextTab(): this.tbueStep(1)
def previousTab(): this.tbueStep(-1)
def isFav(id): return this.tbueFavs.indexOf("," + id + ",") > -1
def toggle(id):
    f = this.tbueFavs
    if this.tbueIsFav(id): f = f.split("," + id + ",").join(",")
    elif f.length > 1: f = f + id + ","
    else: f = "," + id + ","
    this.tbueSetFavs(f)
def setFavs(s):
    this.tbueFavs = s
    if this.m_currentTab.tbueFavorites == True: this.setCurrentListVisible()
this.CreateTabs = createTabs
this.setCurrentListVisible = listVisible
this.handleEvent_HeroRosterUpdate = rosterUpdate
this.handleEvent_HeroRosterUpdateCurrent = updateCurrent
this.handleEvent_HeroRosterUpdateAvatar = updateAvatar
this.tbueUpdateOne = updateOne
this.tbueStep = step
this.SwitchToNextTab = nextTab
this.SwitchToPreviousTab = previousTab
this.tbueSetFavs = setFavs
this.tbueIsFav = isFav
this.tbueToggle = toggle
def unassign(): flash.external.ExternalInterface.call("TeamUpSelect", "1")
def lookTeamUp():
    p = this._parent
    l = p.teamUpRosterList_mc
    b = p.tbueUnassign_mc
    on = p.teamUpViewButton_mc._visible
    i = l.__get__selectedIndex()
    act = False
    if on and i > -1: act = l.__get__dataProvider()[i].bIsActive == True
    if on: p.teamUpSelectButton_mc._visible = not act
    b._visible = act
    if act and b.tbueText != True:
        b.tbueText = True
        b.ForceSetDisplayText("Unassign")
b = this.attachMovie("TeamUpSelectButton", "tbueUnassign_mc", 95)
b._x = this.teamUpSelectButton_mc._x
b._y = this.teamUpSelectButton_mc._y
b._visible = False
b.addEventListener("click", this, "tbueUnassign")
this.tbueUnassign = unassign
this.tbueHint.onEnterFrame = lookTeamUp
'''.replace('SAMPLE', sample))
def party(src):
    # The network bars at the top left: the game measures the latency and hands the finished tooltip to networkPerformance_mc.UpdateTooltip,
    # which the stock movie does not have, so the first text ("Calculating Latency...") stayed for good.
    # The empty bar above them gets the switch of the plugin's damage meter.
    m = Build(src, 500); w, h = 190, 30
    hit = m.add(poly, w, h, [(0, 0), (w, 0), (w - 24, h), (0, h)], 'ffffff00')
    t, thot = (m.add(edit, 110, 24, 38, 17, c, 0, 'DPS METER') for c in ('c4d8e6ff', 'ffffffff'))
    R, D = [(0, 0), (9, 6), (0, 12)], [(0, 0), (13, 0), (6.5, 9)]
    right, righthot, down, downhot = (m.add(poly, 13, 12, P, c) for P, c in ((R, '78c8ffff'), (R, 'ffffffff'), (D, 'ffb400ff'), (D, 'ffe27aff')))
    def face(text, arrow): return swap(2, text) + swap(3, arrow)
    row = m.add(sprite, [place(1, hit, 0, 0) + place(2, t, 8, 2) + place(3, right, 112, 9) + STOP, face(thot, righthot), face(t, down), face(thot, downhot)])
    m.write(os.path.join(OUT, 'partyHudPanel.gfx'), row, 48, 11, 'tbueDps', '''
def updateTooltip(d):
    this.tbueTip = d
    this.UpdateTooltipData(this.getTooltipData())
def tipData():
    if this.tbueTip == None: return this.constructLocalizedObjectTooltipData()
    t = new_MarvelTooltipData()
    t.Assign(this.tbueTip)
    return t
net = this.networkPerformance_mc
net.tbueTip = None
net.UpdateTooltip = updateTooltip
net.getTooltipData = tipData
row = this.tbueDps
row.open = 0
row.hot = 0
row.x = 0
row.y = 0
def refresh(): this.gotoAndStop(1 + this.hot + 2 * this.open)
def setOpen(n):
    this.open = n
    this.refresh()
def point():
    p = new_Object()
    p.x = 42
    p.y = 48
    if this._parent.m_PartyMembers.length > 1: p.x = 92
    this._parent.localToGlobal(p)
    this.x = p.x
    this.y = p.y
def over():
    this.hot = 1
    this.refresh()
def out():
    this.hot = 0
    this.refresh()
def click(): this.setOpen(1 - this.open)
def press(): this.hot = 1
row.refresh = refresh
row.setOpen = setOpen
row.point = point
row.onRollOver = over
row.onRollOut = out
row.onDragOut = out
row.onReleaseOutside = out
row.onPress = press
row.onRelease = click
row._visible = False
''')
def waypoints(src):
    # A place that allows only one difficulty gets it picked by itself; the player's own pick comes back at the next place that has it.
    m = Build(src)
    m.write(os.path.join(OUT, 'mapWaypointPanel.gfx'), 0, 0, 0, '', '''
s = this.difficultySlider_mc
s.tbueByMask = s.updateByMask
s.tbueSetData = s.SetData
s.tbueClick = s.onClickDifficultySlider
def byMask(mask):
    if mask > 0 and not this.tbueLoading:
        only = -1
        i = 0
        bit = 1
        while i < this.m_activeDifficultiesCount:
            if mask == bit: only = i
            bit = bit + bit
            i = i + 1
        if this.m_inParty and not this.m_isLeader: only = -1
        if only < 0:
            if this.tbueOwn != None and this.m_currentPreference == this.tbueAuto: this.UpdateSelectionState(this.tbueOwn)
        elif this.m_currentPreference != only:
            if this.tbueOwn == None or this.m_currentPreference != this.tbueAuto: this.tbueOwn = this.m_currentPreference
            this.tbueAuto = only
            this.UpdateSelectionState(only)
    this.tbueByMask(mask)
def setData(d):
    if d.prefferedDifficulty != this.tbueAuto: this.tbueOwn = None
    this.tbueLoading = True
    this.tbueSetData(d)
    this.tbueLoading = False
    this.updateByMask(d.difficultyAccessMask)
def click(e):
    this.tbueOwn = None
    this.tbueClick(e)
s.updateByMask = byMask
s.SetData = setData
s.onClickDifficultySlider = click
''')
if __name__ == '__main__':
    waypoints(os.path.join(here, 'stock', 'mapWaypointPanel.gfx'))
    party(os.path.join(here, 'stock', 'partyHudPanel.gfx'))
    crafting(os.path.join(here, 'stock', 'craftingPanel.gfx'))
    stash(os.path.join(here, 'stock', 'stashPanel.gfx'))
    vendor(os.path.join(here, 'stock', 'vendorPanel.gfx'))
    sheet(os.path.join(here, 'stock', 'characterSheet.gfx'))
    roster(os.path.join(here, 'stock', 'rosterPanel.gfx'), sys.argv[1] if len(sys.argv) > 1 else '')  # argument: test favorites
