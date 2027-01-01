/* ---- the loot filter window (/lootfilter) and the command list (F6): drawn in the game's Flash movie, clicks on them never reach the game ----
   Every frame draws the window and notes what can be clicked where (zone); a click is looked up in the notes of the last frame.
   Places are given in units of a 1080-line screen from the window's corner. */
typedef MS int (*fPeek)(MSG *, void *, u32, u32, u32);
extern int lx_prepare(float cw, float ch);
extern void lx_show(int on);
extern void lx_text(int i, float px, float py, float pw, float em, const char *rgb, const unsigned short *w);
extern void lx_bg(const struct lrect *r, int n);
#define pn (st.pn)
#define PW 700.0f
#define PH 640.0f
#define CX 16.0f                                      /* left edge and width of a page */
#define CW 668.0f
enum { Z_CLOSE = 1, Z_KEY, Z_TAB, Z_COPY, Z_ONOFF, Z_CELL, Z_COL, Z_ROW, Z_TICK, Z_SEARCH, Z_PICK, Z_HIDEALL, Z_CLEARALL, Z_REMOVE, Z_SLOTDD, Z_SLOT, Z_STATDD, Z_STAT,
       Z_AND, Z_SHOW, Z_OP, Z_VAL, Z_DEL, Z_CGRP, Z_RUN, Z_BAR };
enum { DD_NONE, DD_SEARCH, DD_SLOT, DD_STAT };
#define CYAN 0x00DCF0
#define WHITE 0xFFFFFF
#define GREY 0x9DB0BD

static void pn_reset(void) { pn.drag = -1; pn.swallow = 0; pn.sfocus = pn.vfocus = pn.dd = pn.slen = 0; pn.stext[0] = 0; pn.sc_list = pn.sc_dd = pn.sc_rule = pn.sc_cmd = pn.copy = 0; }
void pn_toggle(int *now_open) { pn.open = !(pn.open && !pn.cmds); pn.cmds = 0; pn_reset(); *now_open = pn.open; }

/* ---- drawing ---- */
static void sh(int kind, float x, float y, float w, float h, float c, u32 col) {
    if (pn.nr >= PN_NR) return;
    struct lrect *q = &pn.rr[pn.nr++]; float s = pn.s;
    q->x = pn.rx + x * s; q->y = pn.ry + y * s; q->w = w * s; q->h = h * s; q->col = col; q->alpha = 100; q->kind = kind; q->c = c * s;
}
static void box(float x, float y, float w, float h, u32 edge, u32 fill) { sh(LK_RECT, x, y, w, h, 0, edge); sh(LK_RECT, x + 1, y + 1, w - 2, h - 2, 0, fill); }
/* text in a box: align 0 left, 1 centred. The game reads it as HTML, so < and & are written out */
static void txw(float x, float y, float w, float h, float em, u32 col, int align, const wc *t) {
    if (pn.lxn >= 190) return;
    static const char HX[] = "0123456789ABCDEF"; char c[7]; for (int i = 0; i < 6; i++) c[i] = HX[col >> (20 - 4 * i) & 15]; c[6] = 0;
    wc b[260]; int n = 0; for (; *t && n < 250; t++) { const char *e = *t == '<' ? "&lt;" : *t == '&' ? "&amp;" : 0; if (!e) b[n++] = *t; else while (*e) b[n++] = (wc)*e++; } b[n] = 0;
    float s = pn.s; lx_text(pn.lxn++, pn.rx + x * s, pn.ry + (y + (h - em * 1.25f) * 0.5f) * s, align ? w * s : 0, em * s, c, b);
}
static int wput(wc *t, int q, const char *a) { while (*a) t[q++] = (wc)(unsigned char)*a++; t[q] = 0; return q; }
static int wnum(wc *t, int q, int v) { char b[12]; *putn(b, (u32)v) = 0; return wput(t, q, b); }
static void tx(float x, float y, float w, float h, float em, u32 col, int align, const char *a) {
    wc t[200]; int n = 0; while (a[n] && n < 198) { t[n] = (wc)(unsigned char)a[n]; n++; } t[n] = 0; txw(x, y, w, h, em, col, align, t); }
/* like tx, cut off with dots when it has more than max letters */
static void txcut(float x, float y, float h, float em, u32 col, int max, const char *a) {
    wc t[200]; int n = 0; while (a[n] && n < max) { t[n] = (wc)(unsigned char)a[n]; n++; } if (a[n]) t[n - 1] = t[n - 2] = '.'; t[n] = 0; txw(x, y, 0, h, em, col, 0, t); }
static int inside(float mx, float my, float x, float y, float w, float h) { return mx >= x && mx < x + w && my >= y && my < y + h; }
static int hover(float x, float y, float w, float h) { float s = pn.s; return inside((float)pn.mx, (float)pn.my, pn.rx + x * s, pn.ry + y * s, w * s, h * s); }
/* something to click; returns whether the mouse is on it */
static int zone(float x, float y, float w, float h, int id, int arg) {
    if (pn.nz < PN_NZ) { int i = pn.nz++; pn.z[i].x = x; pn.z[i].y = y; pn.z[i].w = w; pn.z[i].h = h; pn.z[i].id = id; pn.z[i].arg = arg; }
    return hover(x, y, w, h);
}
static void btn(float x, float y, float w, float h, int id, int arg, const char *t) { int hot = zone(x, y, w, h, id, arg); box(x, y, w, h, hot ? WHITE : 0x00B4D2, hot ? 0x183044 : 0x0E141E); tx(x, y, w, h, 12.5f, hot ? WHITE : CYAN, 1, t); }
static void xbtn(float x, float y, float w, float h, int id, int arg) { int hot = zone(x, y, w, h, id, arg); sh(LK_RECT, x, y, w, h, 0, hot ? 0xB4321E : 0x641E12); tx(x, y, w, h, 12.5f, WHITE, 1, "X"); }
static void tickbox(float x, float y, float d, int on, int hot) {
    box(x, y, d, d, on ? 0xFFB27A : hot ? 0x00DCFF : 0xD2DAE4, on ? 0xA8401A : 0x080A0E);
    if (on) { sh(LK_LINE, x + d * 0.22f, y + d * 0.52f, d * 0.20f, d * 0.24f, 2, WHITE); sh(LK_LINE, x + d * 0.42f, y + d * 0.76f, d * 0.38f, -d * 0.52f, 2, WHITE); }
}
/* a heading with a line after it */
static void head(float x, float y, float w, const wc *t) { int n = 0; while (t[n]) n++; float tw = (float)n * 7.6f + 14; txw(x, y, 0, 18, 12.5f, CYAN, 0, t); if (tw < w) sh(LK_RECT, x + tw, y + 9, w - tw, 1, 0, 0x0A7C92); }
static void heada(float x, float y, float w, const char *a) { wc t[80]; wput(t, 0, a); head(x, y, w, t); }
/* a list of n rows with room for vis of them in the area: the wheel moves *pos, the bar at the right shows where it is */
static void scroller(float x, float y, float w, float h, int *pos, int n, int vis) {
    int max = n > vis ? n - vis : 0; if (*pos > max) *pos = max; if (*pos < 0) *pos = 0;
    if (pn.nb >= PN_NB) return;
    int k = pn.nb++; float th = max ? h * vis / n : h; if (th < 24) th = 24;
    pn.bar[k].x = x; pn.bar[k].y = y; pn.bar[k].w = w; pn.bar[k].h = h; pn.bar[k].pos = pos; pn.bar[k].max = max; pn.bar[k].th = th;
    if (!max) return;
    float bx = x + w - 9; int hot = zone(bx - 2, y, 11, h, Z_BAR, k);
    sh(LK_RECT, bx, y, 8, h, 0, 0x080A0E); sh(LK_RECT, bx, y + (h - th) * *pos / max, 8, th, 0, hot || pn.drag == 100 + k ? 0x00D2F5 : 0x0A94B4);
}
static int match(const char *name) {
    if (!pn.slen) return 1;
    for (int i = 0; name[i]; i++) { int k = 0; while (k < pn.slen && name[i + k] && low(name[i + k]) == pn.stext[k]) k++; if (k == pn.slen) return 1; }
    return 0;
}
static void searchbox(float x, float y, float w, const char *hint) {
    int hot = zone(x, y, w, 30, Z_SEARCH, 0);
    box(x, y, w, 30, pn.sfocus ? 0x00D2F5 : hot ? WHITE : 0xA0AAB9, 0x0C1018);
    if (pn.slen || pn.sfocus) { char t[40]; int n = 0; for (; n < pn.slen; n++) t[n] = pn.stext[n]; if (pn.sfocus && (pn.frames >> 4 & 1)) t[n++] = '_'; t[n] = 0; tx(x + 10, y, 0, 30, 13, CYAN, 0, t); }
    else tx(x + 10, y, 0, 30, 13, 0x7F9AA8, 0, hint);
}
/* the box of a list that is dropped down, and one of its rows */
static void ddbox(float x, float y, float w, int vis, int n) { box(x, y, w, vis * 26.0f + 2, 0x00AFD7, 0x0C1018); scroller(x + 1, y + 1, w - 2, vis * 26.0f, &pn.sc_dd, n, vis); }
static int ddrow(float x, float y, float w, int r, int id, int arg) { float ry = y + 1 + r * 26.0f; int hot = zone(x + 1, ry, w - 13, 26, id, arg); if (hot) sh(LK_RECT, x + 1, ry, w - 13, 26, 0, 0x1D2A3A); return hot; }

/* ---- hold-to-show key ---- */
static int hk_ok(u32 vk) { return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= 0x70 && vk <= 0x7b && vk != 0x75) || vk == 0x20; }
static void hk_name(char *t, u32 vk) {
    if (vk >= 0x70 && vk <= 0x7b) { *t++ = 'F'; t = putn(t, vk - 0x6f); *t = 0; }
    else if (vk == 0x20) *put(t, "Space") = 0;
    else { t[0] = (char)vk; t[1] = 0; }
}

/* ---- pages ---- */
static const char ROWL[NROW][16] = { "Medals", "Team-Ups", "Rings", "Catalysts", "Insignias", "Faction Tokens", "Danger Room", "Gear slot 1", "Gear slot 2", "Gear slot 3", "Gear slot 4", "Gear slot 5" };
static const char COLL[7][9] = { "Common", "Uncommon", "Rare", "Epic", "Cosmic", "Unique", "Omega" };
static const u32 COLC[7] = { 0xD9D9D9, 0x59D959, 0x5999FF, 0xBF73FF, 0xFFD24A, 0xD99A4A, 0xFF6A3C };
#define PY 82.0f                                      /* top of a page */
static void page_cells(void) {
    for (int c = 0; c < 7; c++) { float x = CX + 130 + c * 77.0f; int hot = zone(x, PY, 75, 30, Z_COL, c); box(x, PY, 75, 30, hot ? 0x00DCFF : 0x5A6473, hot ? 0x182634 : 0x101620); tx(x, PY, 75, 30, 12.5f, COLC[c], 1, COLL[c]); }
    for (int r = 0; r < NROW; r++) {
        float y = PY + 34 + r * 33.0f + (r >= 7 ? 8 : 0); int hr = zone(CX, y, 126, 31, Z_ROW, r);
        tx(CX + 4, y, 0, 31, 13, hr ? CYAN : 0xD3DAE2, 0, ROWL[r]);
        for (int c = 0; c < 7; c++) { if (!cell_ok(r, c)) continue; float x = CX + 130 + c * 77.0f; int hot = zone(x, y, 75, 31, Z_CELL, r * 8 + c); box(x, y, 75, 31, hot ? 0x00DCFF : 0x1B2633, 0x0F1620); tickbox(x + 29, y + 7, 17, st.cells[r] >> c & 1, hot); }
    }
    tx(CX + 4, PY + 444, 0, 18, 12, GREY, 0, "Ticked = hidden. Click a rarity or a name to tick the whole column or row.");
}
/* rows of the Other page: headings and lines of ticks, in one list that scrolls */
static const struct { short sec, n; const char *name; } OSEC[3] = { { LS_RELIC, 5, "RELICS" }, { LS_OTHER, 4, "OTHERS" }, { LS_RUNE, 4, "RUNES" } };
static void page_other(void) {
    int row = 0, tot = 0; for (int k = 0; k < 3; k++) { int n = li_start[OSEC[k].sec + 1] - li_start[OSEC[k].sec]; tot += 1 + (n + OSEC[k].n - 1) / OSEC[k].n; }
    scroller(CX, PY, CW, 15 * 30.0f, &pn.sc_other, tot, 15);
    for (int k = 0; k < 3; k++) {
        int a = li_start[OSEC[k].sec], n = li_start[OSEC[k].sec + 1] - a, per = OSEC[k].n; float cw = (CW - 16) / per;
        int v = row++ - pn.sc_other; if (v >= 0 && v < 15) heada(CX, PY + v * 30 + 8, CW - 16, OSEC[k].name);
        for (int i = 0; i < n; i++) {
            v = row + i / per - pn.sc_other; if (v < 0 || v >= 15) continue;
            float x = CX + (i % per) * cw, y = PY + v * 30; int hot = zone(x, y, cw - 4, 28, Z_TICK, a + i);
            tickbox(x + 2, y + 6, 16, li_on(a + i), hot); tx(x + 26, y, 0, 28, 13, hot ? CYAN : 0xE8EEF4, 0, li[a + i].name);
        }
        row += (n + per - 1) / per;
    }
    tx(CX + 4, PY + 460, 0, 18, 12, GREY, 0, "Ticked = hidden.");
}
static void li_text(float x, float y, float h, int i, u32 col) {
    char t[160]; char *d = put(t, li[i].name); if (*li[i].tag) { d = put(d, "  ("); d = put(d, li[i].tag); d = put(d, ")"); } *d = 0; txcut(x, y, h, 13, col, 92, t); }
static void page_named(int sec, const char *title, const char *hint) {
    int a = li_start[sec], b = li_start[sec + 1], nh = 0; float y = PY;
    heada(CX, y, CW, title); searchbox(CX, y + 22, CW, hint); y += 58;
    if (pn.dd == DD_SEARCH) {
        pn.pln = 0; for (int i = a; i < b; i++) if (!li_on(i) && (match(li[i].name) || match(li[i].tag) || match(li[i].heroes))) pn.pl[pn.pln++] = (unsigned short)i;
        int vis = pn.pln < 7 ? pn.pln ? pn.pln : 1 : 7; ddbox(CX, y - 4, CW, vis, pn.pln);
        if (!pn.pln) tx(CX + 10, y - 3, 0, 26, 13, GREY, 0, "Nothing found");
        for (int r = 0; r < vis && r + pn.sc_dd < pn.pln; r++) { int i = pn.pl[r + pn.sc_dd]; int hot = ddrow(CX, y - 4, CW, r, Z_PICK, i); li_text(CX + 10, y - 3 + r * 26.0f, 26, i, hot ? WHITE : CYAN); }
        y += vis * 26.0f + 4;
    }
    pn.pln = 0; for (int i = a; i < b; i++) if (li_on(i)) { pn.pl[pn.pln++] = (unsigned short)i; nh++; }
    { wc t[40]; int q = wput(t, 0, "HIDDEN ("); q = wnum(t, q, nh); wput(t, q, ")"); head(CX, y + 2, CW, t); }
    btn(CX, y + 24, 86, 25, Z_HIDEALL, sec, "Hide all"); btn(CX + 92, y + 24, 86, 25, Z_CLEARALL, sec, "Clear all"); y += 56;
    int vis = (int)((PY + 478 - y) / 33); scroller(CX, y, CW, vis * 33.0f, &pn.sc_list, pn.pln, vis);
    if (!pn.pln) tx(CX + 4, y, 0, 24, 13, GREY, 0, "(none)");
    for (int r = 0; r < vis && r + pn.sc_list < pn.pln; r++) { int i = pn.pl[r + pn.sc_list]; float ry = y + r * 33.0f; sh(LK_RECT, CX, ry, CW - 14, 31, 0, 0x131A25); li_text(CX + 10, ry, 31, i, 0xDFEAF0); xbtn(CX + CW - 44, ry + 3, 26, 25, Z_REMOVE, i); }
}
static int has_rule(int k, int j) { for (int i = 0; i < st.nrule[k]; i++) if (st.rule[k][i].stat == j) return 1; return 0; }
static void page_rules(void) {
    int k = pn.slot; float y = PY, hw = (CW - 10) / 2, x2 = CX + hw + 10; struct rule *R = st.rule[k];
    heada(CX, y, hw, "ITEM"); heada(x2, y, hw, "ADD A STAT"); y += 22;
    { int hot = zone(CX, y, hw, 30, Z_SLOTDD, 0); box(CX, y, hw, 30, pn.dd == DD_SLOT ? 0x00D2F5 : hot ? WHITE : 0xA0AAB9, 0x0C1018); char t[100]; char *d = put(t, SLOTL[k]);
      if (k >= 3 && k <= 7 && st.hid > 0) { d = put(d, " ("); d = put(d, hero_names[st.hid - 1]); d = put(d, ")"); } *d = 0; tx(CX + 10, y, 0, 30, 13, CYAN, 0, t);
      int full = st.nrule[k] >= NRULE; hot = zone(x2, y, hw, 30, Z_STATDD, 0); box(x2, y, hw, 30, pn.dd == DD_STAT ? 0x00D2F5 : hot && !full ? WHITE : 0xA0AAB9, 0x0C1018); tx(x2 + 10, y, 0, 30, 13, full ? GREY : CYAN, 0, full ? "No more than 10 stats" : "Add attribute..."); }
    y += 32;
    if (pn.dd == DD_SLOT) {
        ddbox(CX, y, hw, 7, NSLOT);
        for (int r = 0; r < 7; r++) { int i = r + pn.sc_dd, hot = ddrow(CX, y, hw, r, Z_SLOT, i); wc t[60]; int q = wput(t, 0, SLOTL[i]); if (st.nrule[i]) { q = wput(t, q, "  ("); q = wnum(t, q, st.nrule[i]); wput(t, q, ")"); } txw(CX + 10, y + 1 + r * 26.0f, 0, 26, 13, hot ? WHITE : i == k ? 0xFF912D : CYAN, 0, t); }
        y += 186;
    } else if (pn.dd == DD_STAT) {
        pn.pln = 0; for (int j = 0; j < nstat(k); j++) if (can_stat(k, j) && !has_rule(k, j)) pn.pl[pn.pln++] = (unsigned short)j;
        ddbox(x2, y, hw, 7, pn.pln);
        for (int r = 0; r < 7 && r + pn.sc_dd < pn.pln; r++) { int j = pn.pl[r + pn.sc_dd], hot = ddrow(x2, y, hw, r, Z_STAT, j); tx(x2 + 10, y + 1 + r * 26.0f, 0, 26, 13, hot ? WHITE : CYAN, 0, slabel(k, j)); }
        y += 186;
    }
    { wc t[70]; int q = wput(t, 0, "RULES FOR "); for (const char *a = SLOTL[k]; *a; a++) t[q++] = (wc)(*a >= 'a' && *a <= 'z' ? *a - 32 : *a); t[q] = 0; head(CX, y + 4, CW, t); } y += 28;
    int vis = (int)((PY + 424 - y) / 34), open = 0; scroller(CX, y, CW, vis * 34.0f, &pn.sc_rule, st.nrule[k], vis);
    if (!st.nrule[k]) tx(CX + 4, y, 0, 24, 13, GREY, 0, "No rules yet: these items are always shown.");
    for (int i = 0; i < st.nrule[k]; i++) {
        struct rule *q = &R[i]; int link = !q->hide && open; if (!q->hide) open = 1;
        int r = i - pn.sc_rule; if (r < 0 || r >= vis) continue;
        float ry = y + r * 34.0f; int hot; sh(LK_RECT, CX, ry, CW - 14, 32, 0, 0x131A25);
        if (link) { hot = zone(CX + 6, ry + 4, 50, 24, Z_AND, i); box(CX + 6, ry + 4, 50, 24, hot ? WHITE : 0x00B4D2, 0x0E141E); tx(CX + 6, ry + 4, 50, 24, 12, q->or_ ? 0xFFC878 : CYAN, 1, q->or_ ? "OR" : "AND"); }
        hot = zone(CX + 62, ry + 4, 54, 24, Z_SHOW, i); box(CX + 62, ry + 4, 54, 24, hot ? WHITE : q->hide ? 0xE65A46 : 0x00B4D2, q->hide ? 0x601A14 : 0x0E141E); tx(CX + 62, ry + 4, 54, 24, 12, q->hide ? 0xFFD2C8 : CYAN, 1, q->hide ? "HIDE" : "SHOW");
        tx(CX + 128, ry, 0, 32, 13, 0xDFEAF0, 0, slabel(k, q->stat));
        float ox = CX + CW - 166; btn(ox, ry + 4, 46, 24, Z_OP, i, q->op == OP_MORE ? ">" : q->op == OP_LESS ? "<" : "any");
        hot = zone(ox + 52, ry + 4, 62, 24, Z_VAL, i); { int ed = pn.vfocus == i + 1; box(ox + 52, ry + 4, 62, 24, ed ? 0x00D2F5 : hot ? WHITE : q->op ? 0x78829A : 0x333D4A, 0x0C1018); wc t[12]; int n = 0; t[0] = 0; if (q->val) n = wnum(t, 0, q->val); if (ed && (pn.frames >> 4 & 1)) { t[n++] = '_'; t[n] = 0; } else if (!q->val && !ed) { t[0] = '-'; t[1] = 0; } txw(ox + 52, ry + 4, 62, 24, 12.5f, q->op ? WHITE : 0x6B7683, 1, t); }
        xbtn(ox + 121, ry + 4, 26, 24, Z_DEL, i);
    }
    tx(CX + 4, PY + 428, 0, 17, 12, GREY, 0, "SHOW: only items with this stat are shown. HIDE: items with this stat are hidden.");
    tx(CX + 4, PY + 445, 0, 17, 12, GREY, 0, "AND: the item needs both. OR: one of them is enough. Numbers are the ones on the item: 6 for 6%.");
    if (k >= 3 && k <= 7) tx(CX + 4, PY + 462, 0, 17, 12, GREY, 0, "Unique rules only check uniques made for this hero. Any-hero uniques and other heroes' uniques stay visible.");
}
#include "cmd_data.h"
#define CROWS 17
#define CM_SENT 90      /* frames a command stays "Sent": a double click must not run it twice */
#define CM_ASK 360      /* frames the second click may take */
static int cm_state(int j) { int t = pn.frames - pn.crun_t; return pn.crun != j + 1 || t < 0 ? 0 : pn.cask ? (t < CM_ASK ? 2 : 0) : t < CM_SENT ? 1 : 0; }   /* 1 sent, 2 waits for the second click */
static void page_commands(void) {
    if (pn.cgrp < 0 || pn.cgrp > 4) pn.cgrp = 0;
    int g = pn.cgrp, at = -1; pn.pln = 0; for (int i = cmd_start[g]; i < cmd_start[g + 1]; i++) if (match(cmd_use[i]) || match(cmd_desc[i])) pn.pl[pn.pln++] = (unsigned short)i;
    searchbox(CX, PY, CW, "Search commands...");
    float y = PY + 38; scroller(CX, y, CW, CROWS * 26.0f, &pn.sc_cmd, pn.pln, CROWS);
    if (!pn.pln) tx(CX + 4, y, 0, 24, 13, GREY, 0, "Nothing found");
    for (int r = 0; r < CROWS && r + pn.sc_cmd < pn.pln; r++) {
        int j = pn.pl[r + pn.sc_cmd]; float ry = y + r * 26.0f; int hot = hover(CX, ry, CW - 14, 25); if (hot) at = j;
        sh(LK_RECT, CX, ry, CW - 14, 25, 0, hot ? 0x1D2A3A : 0x131A25);
        txcut(CX + 8, ry, 25, 12, 0xFFD682, 46, cmd_use[j]); txcut(CX + 290, ry, 25, 12, 0xCDD6E0, g ? 62 : 46, cmd_desc[j]);
        if (!g) { int s = cm_state(j), hb = zone(CX + CW - 82, ry + 2, 62, 21, Z_RUN, j); box(CX + CW - 82, ry + 2, 62, 21, s == 2 ? 0xE65A46 : hb && !s ? WHITE : 0x00B4D2, s == 2 ? 0x601A14 : 0x0E141E); tx(CX + CW - 82, ry + 2, 62, 21, 12, s == 1 ? GREY : CYAN, 1, s == 2 ? "Sure?" : s ? "Sent" : "Run"); }
    }
    tx(CX + 4, PY + 486, 0, 18, 12, at >= 0 ? WHITE : GREY, 0, at >= 0 ? cmd_desc[at] : g ? "Type these in the chat box. You only get the ones your account level allows." : "Press Run to use a command. The answer shows in the chat.");
}
static void tabs(int n, const char *const *name, int cur, int id) {
    float w = CW / n; for (int i = 0; i < n; i++) { float x = CX + i * w; int on = i == cur, hot = zone(x, 42, w - 2, 28, id, i);
        sh(LK_TAB, x, 42, w - 2, 28, 9, on ? 0x00D2F5 : hot ? 0xCDD4DE : 0x6B7683); sh(LK_TAB, x + 1, 43, w - 4.4f, on ? 28 : 27, 8.6f, on ? 0x1F2C3D : 0x0C1018); tx(x, 42, w - 8, 28, 12.5f, on ? 0xFF912D : hot ? WHITE : 0xAFB6C0, 1, name[i]); } }
static void pn_draw(u8 *cv) {
    pn.frames++;
    if (pn.vsave && (pn.frames >= pn.vsave || !pn.open)) { pn.vsave = 0; save_settings(); }
    float cw = cv ? *(float *)(cv + 0x70) : 0, ch = cv ? *(float *)(cv + 0x74) : 0;
    if (!pn.open || !(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000) || !lx_prepare(cw, ch)) { pn.rect_ok = 0; if (pn.lxvis) { lx_show(0); pn.lxvis = 0; } return; }
    load_settings();
    float s = (float)(int)(ch / 1080.0f + 0.5f); if (s < 1.0f) s = 1.0f; if (s > 3.0f) s = 3.0f; if (ch < PH * s) s = ch / PH;
    float w = PW * s, h = PH * s, x = (cw - w) * 0.5f + pn.ox, y = (ch - h) * 0.5f + pn.oy;
    if (x > cw - w) x = cw - w; if (y > ch - h) y = ch - h; if (x < 0) x = 0; if (y < 0) y = 0;
    pn.rx = x; pn.ry = y; pn.rw = w; pn.rh = h; pn.s = s; pn.rect_ok = 1; pn.nr = pn.lxn = pn.nz = pn.nb = 0;
    sh(LK_RECT | LK_STATIC, 0, 0, PW, PH, 0, 0x00D2F5); sh(LK_RECT | LK_STATIC, 2, 2, PW - 4, PH - 4, 0, 0x0D131C); sh(LK_RECT | LK_STATIC, 2, 2, PW - 4, 33, 0, 0xA8401A); sh(LK_RECT | LK_STATIC, 2, 35, PW - 4, 1, 0, 0x00D2F5);
    sh(LK_RECT | LK_STATIC, 2, 71, PW - 4, 1, 0, 0x00A0BE);
    tx(16, 2, 0, 33, 16, WHITE, 0, pn.cmds ? "COMMANDS" : "LOOT FILTER"); xbtn(PW - 32, 6, 25, 25, Z_CLOSE, 0);
    if (pn.cmds) {
        static const char *G[5]; for (int i = 0; i < 5; i++) G[i] = cmd_glabels[i];
        tabs(5, G, pn.cgrp, Z_CGRP); page_commands(); tx(CX + 4, PH - 30, 0, 18, 12, GREY, 0, "F6 closes this list.");
    } else {
        static const char *const T[5] = { "CATEGORIES", "OTHER", "ARTIFACTS", "UNIQUES", "ADVANCED" };
        if (!st.hkok) hk_load();
        { char t[24]; if (st.holdwait) *put(t, "Press a key") = 0; else hk_name(t, st.holdkey); int hot = zone(PW - 138, 7, 96, 23, Z_KEY, 0);
          tx(PW - 302, 2, 0, 33, 13, WHITE, 0, "Hold to show hidden loot"); box(PW - 138, 7, 96, 23, hot || st.holdwait ? WHITE : 0x587483, 0x101721); tx(PW - 138, 7, 96, 23, 12.5f, st.holdwait ? 0xFFC878 : WHITE, 1, t); }
        tabs(5, T, pn.view, Z_TAB);
        if (pn.view == 1) page_other(); else if (pn.view == 2) page_named(LS_ARTIFACT, "HIDE AN ARTIFACT", "Search artifacts..."); else if (pn.view == 3) page_named(LS_UNIQUE, "HIDE A UNIQUE", "Search uniques, slots or heroes...");
        else if (pn.view == 4) page_rules(); else page_cells();
        sh(LK_RECT, 2, PH - 44, PW - 4, 1, 0, 0x23506A);
        { char t[80]; char *d = put(t, st.peek ? "Hidden loot is shown (/loot hide)" : st.hid > 0 ? "Hero: " : "No hero in play yet"); if (!st.peek && st.hid > 0) d = put(d, hero_names[st.hid - 1]); *d = 0; tx(CX, PH - 43, 0, 41, 13, CYAN, 0, t); }
        if (pn.copy && pn.frames - pn.copy_t > 300) pn.copy = 0;
        btn(PW - 322, PH - 35, 190, 26, Z_COPY, 0, pn.copy == 1 ? "Replace every filter? Click" : pn.copy == 2 ? "Copied to all heroes" : "Copy to all heroes");
        btn(PW - 126, PH - 35, 110, 26, Z_ONOFF, 0, st.enabled ? "Filter: ON" : "Filter: OFF");
    }
    static const wc none[1] = { 0 };
    for (int i = pn.lxn; i < pn.lxprev; i++) lx_text(i, 0, 0, 0, 13, "FFFFFF", none);     /* fields the last frame used and this one does not */
    pn.lxprev = pn.lxn; lx_bg(pn.rr, pn.nr); lx_show(1); pn.lxvis = 1;
}

/* ---- clicks and keys ---- */
static void bar_to(int k) { float s = pn.s, t = ((float)pn.my - pn.ry) / s - pn.bar[k].y - pn.bar[k].th * 0.5f, r = pn.bar[k].h - pn.bar[k].th; int v = r > 1 ? (int)(t / r * pn.bar[k].max + 0.5f) : 0; *pn.bar[k].pos = v < 0 ? 0 : v > pn.bar[k].max ? pn.bar[k].max : v; }
static void act(int id, int a) {
    int k = pn.slot; struct rule *r = &st.rule[k][a < NRULE ? a : 0]; int save = 1, dd = pn.dd;
    if (id != Z_BAR) { pn.dd = DD_NONE; if (id != Z_SEARCH) pn.sfocus = 0; if (id != Z_VAL) pn.vfocus = 0; }
    switch (id) {
    case Z_CELL: st.cells[a >> 3] ^= (u8)(1 << (a & 7)); break;
    case Z_COL: { int all = 1; for (int i = 0; i < NROW; i++) if (cell_ok(i, a) && !(st.cells[i] >> a & 1)) all = 0; for (int i = 0; i < NROW; i++) if (cell_ok(i, a)) st.cells[i] = (u8)((st.cells[i] & ~(1 << a)) | (all ? 0 : 1 << a)); break; }
    case Z_ROW: { u8 m = 0; for (int c = 0; c < 7; c++) if (cell_ok(a, c)) m |= (u8)(1 << c); st.cells[a] = st.cells[a] == m ? 0 : m; break; }
    case Z_TICK: li_set(a, !li_on(a)); break;
    case Z_PICK: li_set(a, 1); pn.slen = 0; pn.stext[0] = 0; break;
    case Z_REMOVE: li_set(a, 0); break;
    case Z_HIDEALL: case Z_CLEARALL: for (int i = li_start[a]; i < li_start[a + 1]; i++) li_set(i, id == Z_HIDEALL); pn.sc_list = 0; break;
    case Z_STAT: if (st.nrule[k] < NRULE) { struct rule n = { (u8)a, 0, 0, OP_ANY, 0 }; st.rule[k][st.nrule[k]++] = n; pn.sc_rule = NRULE; } break;
    case Z_AND: r->or_ ^= 1; break;
    case Z_SHOW: r->hide ^= 1; break;
    case Z_OP: r->op = (u8)((r->op + 1) % 3); break;
    case Z_DEL: for (int i = a; i + 1 < st.nrule[k]; i++) st.rule[k][i] = st.rule[k][i + 1]; if (st.nrule[k]) st.nrule[k]--; break;
    case Z_ONOFF: st.enabled = !st.enabled; st.peek = 0; break;
    default: save = 0;
    }
    if (save) { pn.vsave = 0; save_settings(); return; }
    switch (id) {
    case Z_CLOSE: pn.open = 0; break;
    case Z_KEY: st.holdwait = !st.holdwait; break;
    case Z_TAB: if (a != pn.view) { pn_reset(); pn.view = a; } break;
    case Z_CGRP: if (a != pn.cgrp) { pn_reset(); pn.cgrp = a; } break;
    case Z_COPY: if (pn.copy == 1 && pn.frames - pn.copy_t > 20) { copy_to_all(); pn.copy = 2; pn.copy_t = pn.frames; } else if (pn.copy != 1) { pn.copy = 1; pn.copy_t = pn.frames; } break;
    case Z_SEARCH: pn.sfocus = 1; if (!pn.cmds) { pn.dd = DD_SEARCH; if (dd != DD_SEARCH) pn.sc_dd = 0; } break;
    case Z_SLOTDD: if (dd != DD_SLOT) { pn.dd = DD_SLOT; pn.sc_dd = k > 3 ? k - 3 : 0; } break;
    case Z_STATDD: if (dd != DD_STAT && st.nrule[k] < NRULE) { pn.dd = DD_STAT; pn.sc_dd = 0; } break;
    case Z_SLOT: pn.slot = a; pn.sc_rule = 0; break;
    case Z_VAL: if (r->op == OP_ANY) { r->op = OP_MORE; save_settings(); } pn.vfocus = a + 1; break;
    case Z_BAR: pn.drag = 100 + a; bar_to(a); break;
    case Z_RUN: { int s = cm_state(a); if (s != 1) { if (cmd_ask[a] && s != 2) { pn.crun = a + 1; pn.crun_t = pn.frames; pn.cask = 1; } else if (run_command(cmd_use[a])) { pn.crun = a + 1; pn.crun_t = pn.frames; pn.cask = 0; } } break; }
    }
}
static int key_digit(u32 vk) { return vk >= '0' && vk <= '9' ? (int)(vk - '0') : vk >= 0x60 && vk <= 0x69 ? (int)(vk - 0x60) : -1; }
static void pn_key(u32 vk) {
    if (pn.vfocus) {
        int k = pn.slot, i = pn.vfocus - 1, d = key_digit(vk); if (i >= st.nrule[k]) { pn.vfocus = 0; return; }
        int *v = &st.rule[k][i].val, was = *v;
        if (vk == 0x1b || vk == 0x0d) pn.vfocus = 0; else if (vk == 0x08) *v /= 10; else if (d >= 0 && *v < 10000) *v = *v * 10 + d;
        if (*v != was) pn.vsave = pn.frames + 20;      /* saved a moment after the last key, not on every one */
        return;
    }
    char ch = 0; int d = key_digit(vk);
    if (vk == 0x1b || vk == 0x0d) { pn.sfocus = 0; pn.dd = DD_NONE; return; }
    if (vk == 0x08) { if (pn.slen) pn.slen--; pn.stext[pn.slen] = 0; }
    else if (vk >= 'A' && vk <= 'Z') ch = (char)(vk + 32);
    else if (d >= 0) ch = (char)('0' + d);
    else if (vk == 0x20) ch = ' ';
    else if (vk == 0xbd || vk == 0x6d) ch = '-';
    else if (vk == 0xbe || vk == 0x6e) ch = '.';
    else if (vk == 0xde) ch = '\'';
    else return;
    if (ch && pn.slen < 30) { pn.stext[pn.slen++] = ch; pn.stext[pn.slen] = 0; }
    pn.sc_dd = pn.sc_cmd = 0; if (!pn.cmds) pn.dd = DD_SEARCH;
}
static void pn_message(MSG *m) {
    u32 id = m->message;
    int over = pn.open && pn.rect_ok && inside((float)pn.mx, (float)pn.my, pn.rx, pn.ry, pn.rw, pn.rh);
    if (id == 0x20a && over) {                                  /* mouse wheel: the list under the mouse */
        int dl = (short)(m->wParam >> 16) / 60; if (!dl) dl = (m->wParam >> 31 & 1) ? -1 : 1;     /* two rows for each click of the wheel */
        for (int i = pn.nb - 1; i >= 0; i--) if (hover(pn.bar[i].x, pn.bar[i].y, pn.bar[i].w, pn.bar[i].h)) { int v = *pn.bar[i].pos - dl; *pn.bar[i].pos = v < 0 ? 0 : v > pn.bar[i].max ? pn.bar[i].max : v; break; }
        m->message = 0; return;
    }
    /* hold-to-show key: shows the loot the filter hides while it is down. Not swallowed, so typing the letter in chat still works */
    if (id == 0x8 || (id == 0x1c && !m->wParam)) { if (st.hold) { st.hold = 0; st.refresh = 1; } st.holdwait = 0; }
    int typing = pn.open && pn.rect_ok && (pn.sfocus || pn.vfocus);
    if (id == 0x100 || id == 0x101) {
        if (!st.hkok) hk_load();
        u32 vk = (u32)m->wParam;
        if (st.holdwait && id == 0x100) { if (vk == 0x1b) st.holdwait = 0; else if (hk_ok(vk)) { st.holdkey = vk; st.holdwait = 0; hk_save(); } m->message = 0; return; }
        if (vk == st.holdkey) {
            if (id == 0x100 && !(m->lParam & (1 << 30)) && !typing) { if (!st.hold) { st.hold = 1; st.refresh = 1; } }
            else if (id == 0x101 && st.hold) { st.hold = 0; st.refresh = 1; }
        }
    }
    /* F6 opens and closes the command list (a key press only, not auto-repeat) */
    if (id == 0x100 && m->wParam == 0x75 && !(m->lParam & (1 << 30))) { pn.open = !(pn.open && pn.cmds); pn.cmds = 1; pn_reset(); m->message = 0; return; }
    if ((id == 0x100 || id == 0x101 || id == 0x102) && typing) { if (id == 0x100) pn_key((u32)m->wParam); m->message = 0; return; }     /* nothing typed here reaches the game */
    if (id < 0x200 || id > 0x209) return;
    pn.mx = (short)(m->lParam & 0xffff); pn.my = (short)((m->lParam >> 16) & 0xffff);
    if (!pn.open || !pn.rect_ok) return;
    int in = inside((float)pn.mx, (float)pn.my, pn.rx, pn.ry, pn.rw, pn.rh);
    if (id == 0x200) {
        if (pn.drag < 0) return;
        if (!(m->wParam & 1)) { pn.drag = -1; return; }
        if (pn.drag >= 100) { if (pn.drag - 100 < pn.nb) bar_to(pn.drag - 100); }
        else { pn.ox = pn.gx + pn.mx - pn.ox0; pn.oy = pn.gy + pn.my - pn.oy0; }
        return;
    }
    { static int other;                                         /* right and middle clicks on the window stay on it: under it they would be the hero's powers */
      if (id == 0x204 || id == 0x206 || id == 0x207 || id == 0x209) { other = in; if (in) m->message = 0; return; }
      if (id == 0x205 || id == 0x208) { if (other) { other = 0; m->message = 0; } return; } }
    if (id == 0x202) { pn.drag = -1; if (pn.swallow) { pn.swallow = 0; m->message = 0; } return; }
    if (!in) { pn.sfocus = pn.vfocus = 0; pn.dd = DD_NONE; return; }                 /* a click next to the window: the keyboard is the game's again */
    pn.swallow = 1; m->message = 0;
    for (int i = pn.nz - 1; i >= 0; i--) if (hover(pn.z[i].x, pn.z[i].y, pn.z[i].w, pn.z[i].h)) { act(pn.z[i].id, pn.z[i].arg); return; }
    pn.sfocus = pn.vfocus = 0; pn.dd = DD_NONE;
    if ((float)pn.my < pn.ry + 35 * pn.s) { pn.drag = 1; pn.gx = pn.ox; pn.gy = pn.oy; pn.ox0 = pn.mx; pn.oy0 = pn.my; }
}

/* ---- hooks ---- */
int G_cw, G_ch;   /* canvas size in pixels (the mouse arrives in window pixels; Jarvis scales it to this) */
MS void loot_render(u8 *obj, u8 *canvas) {
    dps_render(obj, canvas);
    { float cw0 = *(float *)(canvas + 0x70), ch0 = *(float *)(canvas + 0x74);
      if (cw0 >= 320 && ch0 >= 240 && cw0 < 20000 && ch0 < 20000) { G_cw = (int)cw0; G_ch = (int)ch0; } }
    if (!FOFF(F_LOOT)) pn_draw(canvas);
}
MS int loot_peek(MSG *m, void *hwnd, u32 lo, u32 hi, u32 remove) {
    int r = hk_peek(m, hwnd, lo, hi, remove);
    if (r && (remove & 1) && m->message && !FOFF(F_LOOT)) pn_message(m);
    if (!r && st.refresh) { st.refresh = 0; if (!FOFF(F_LOOT)) loot_refresh(); }     /* between frames, on the game's own thread */
    return r;
}
