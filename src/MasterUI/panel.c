/* ---- the /lootfilter panel: drawn on the game canvas, clicks never reach the game ---- */
#define H
typedef MS void (*fTile)(u8 *cv, u8 *tex, float x, float y, float z, float xl, float yl, float u, float v, float ul, float vl, const float *col, u32 blend);
typedef MS void (*fPrint)(u8 *cv, int draw, int *xl, int *yl, u8 *font, float sx, float sy, u32 flag, const wc *text, const void *info);
typedef MS void (*fColor)(u8 *cv, u32 r, u32 g, u32 b, u32 a);
typedef MS int (*fPeek)(MSG *, void *, u32, u32, u32);
typedef MS void (*fVirt)(u8 *obj, u8 *canvas);
#if HAS_API   /* the meter module's Flash layer (text and fills the game's own movie draws): only when it is in this exe */
extern int lx_prepare(float cw, float ch);
extern void lx_show(int on);
extern void lx_text(int i, float px, float py, float pw, float em, const char *rgb, const unsigned short *w);
extern void lx_bg(const struct lrect *r, int n);
typedef MS int (*fLxPrep)(float cw, float ch);
typedef MS void (*fLxShow)(int on);
typedef MS void (*fLxText)(int i, float px, float py, float pw, float em, const char *rgb, const wc *w);
typedef MS void (*fLxBg)(const struct lrect *r, int n);
#endif
#define pn (st.pn)

static void plog(const char *s) { if (pn.loglen > (int)sizeof pn.log - 200) return; while (*s && pn.loglen < (int)sizeof pn.log - 2) pn.log[pn.loglen++] = *s++; pn.log[pn.loglen++] = '\n'; pn.log[pn.loglen] = 0; }
static void plog_write(void) {
    if (!file_path()) return;
    /* same folder, different name */
    int n = 0; while (st.path[n]) n++;
    while (n && st.path[n - 1] != '\\') n--;
    const char *f = "loot_panel_log.txt"; while (*f) st.path[n++] = *f++; st.path[n] = 0;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x40000000u, 0, 0, 2, 0x80, 0);
    if (h == (void *)-1) return;
    u32 done = 0; ((fIO)imp_WriteFile)(h, pn.log, (u32)pn.loglen, &done, 0); ((fClose)imp_CloseHandle)(h);
}
void pn_toggle(int *now_open) { pn.open = !pn.open; pn.drag = -1; pn.swallow = 0; pn.sfocus = 0; *now_open = pn.open; }

/* ---- finding a font and a plain white texture among the engine objects ---- */
static int pn_class_kind(u8 *cls) {
    FStr s = { 0, 0, 0 };
    get_path_name(cls, &s, 0);
    if (!s.data || s.num < 2 || s.num > 200) { if (s.data) app_free((void *)s.data); return 0; }
    int from = 0; for (int i = 0; i < s.num - 1; i++) if (s.data[i] == '.') from = i + 1;
    char k[16]; int n = 0; for (int i = from; i < s.num - 1 && n < 15; i++) k[n++] = (char)s.data[i]; k[n] = 0;
    app_free((void *)s.data);
    if (n == 4 && k[0] == 'F' && k[1] == 'o' && k[2] == 'n' && k[3] == 't') return 3;
    const char *t = "Texture2D"; int m = 0; while (t[m] && k[m] == t[m]) m++;
    return (m == 9 && k[9] == 0) ? 4 : 0;
}
static int pn_kind(u8 *cls) {
    u32 h = (u32)(((u64)cls >> 4) * 2654435761u) & (PN_NC - 1);
    for (int k = 0; k < PN_NC; k++, h = (h + 1) & (PN_NC - 1)) {
        if (pn.cache[h].cls == cls) return pn.cache[h].kind;
        if (!pn.cache[h].cls) {
            if (pn.ncls >= PN_NC - 64) return 0;
            pn.cache[h].cls = cls; pn.cache[h].kind = pn_class_kind(cls); pn.ncls++;
            return pn.cache[h].kind;
        }
    }
    return 0;
}
static int pn_objname(u8 *o, char *out, int n) {
    FStr s = { 0, 0, 0 }; get_path_name(o, &s, 0);
    if (!s.data || s.num < 2) { if (s.data) app_free((void *)s.data); out[0] = 0; return 0; }
    int k = 0; for (int i = 0; i < s.num - 1 && k < n - 1; i++) out[k++] = (char)s.data[i];
    out[k] = 0; app_free((void *)s.data); return k;
}
static int pn_has(const char *s, const char *w) {
    for (; *s; s++) { const char *a = s, *b = w; while (*a && *b && low(*a) == *b) a++, b++; if (!*b) return 1; }
    return 0;
}
static int pn_ends(const char *s, const char *w) {
    int a = 0, b = 0; while (s[a]) a++; while (w[b]) b++; if (b > a) return 0;
    for (int i = 0; i < b; i++) if (low(s[a - b + i]) != low(w[i])) return 0;
    return 1;
}
static void pn_assets(u8 *cv) {
    int bestf = 0, bestt = 0; char nm[200];
    pn.assets_tried = pn.frames;
    for (int i = 0, n = gobj_num; i < n; i++) {
        u8 *o = gobj_data[i]; if (!o) continue;
        u8 *cls = *(u8 **)(o + 0x50); if (!cls) continue;
        int kind = pn_kind(cls); if (kind != 3 && kind != 4) continue;
        if (!pn_objname(o, nm, sizeof nm)) continue;
        if (kind == 3) {
            int sc = pn_has(nm, "dincondbold-14") ? 6 : pn_ends(nm, ".SmallFont") ? 5 : pn_ends(nm, ".TinyFont") ? 4 : pn_has(nm, "smallfont") ? 3 : pn_has(nm, "tinyfont") ? 2 : pn_has(nm, "font") ? 1 : 0;
            if (sc > bestf) bestf = sc, pn.font = o;
        } else {
            int sc = pn_ends(nm, ".WhiteSquareTexture") ? 5 : pn_ends(nm, ".DefaultTexture") ? 3 : pn_ends(nm, "WhiteTexture") ? 4 : pn_ends(nm, ".White") ? 4 : 0;
            if (sc > bestt) bestt = sc, pn.tex = o;
        }
    }
    if (!pn.font) { u8 *f = *(u8 **)(cv + 0x60); if (f) pn.font = f; }
    if (pn.font) { pn_objname(pn.font, nm, sizeof nm); plog("font:"); plog(nm); }
    if (pn.tex) { pn_objname(pn.tex, nm, sizeof nm); plog("texture:"); plog(nm); }
    plog_write();
}

/* ---- drawing helpers ---- */
static void ptile(u8 *cv, float x, float y, float w, float h, float r, float g, float b, float a) {
    float col[4] = { r, g, b, a };
    float ox = *(float *)(cv + 0x68), oy = *(float *)(cv + 0x6c);
    *(float *)(cv + 0x78) = x - ox; *(float *)(cv + 0x7c) = y - oy;
    float z = *(float *)(cv + 0x80); if (!(z > 0.0f)) z = 1.0f;
    ((fTile)canvas_tile)(cv, pn.tex, x, y, z, w, h, 0.0f, 0.0f, 1.0f, 1.0f, col, 2);
}
static void pmeasure(u8 *cv, const wc *t, float sc, int *xl, int *yl) {
    u8 info[0x40]; for (int i = 0; i < 0x40; i++) info[i] = 0;
    *xl = 0; *yl = 0; ((fPrint)canvas_print)(cv, 0, xl, yl, pn.font, sc, sc, 0, t, info);
}
static void ptext(u8 *cv, float x, float y, const wc *t, float sc, u32 r, u32 g, u32 b) {
    float ox = *(float *)(cv + 0x68), oy = *(float *)(cv + 0x6c);
    int xl = 0, yl = 0; u8 info[0x40]; for (int i = 0; i < 0x40; i++) info[i] = 0;
    *(float *)(cv + 0x78) = x - ox; *(float *)(cv + 0x7c) = y - oy;
    ((fColor)canvas_color)(cv, r, g, b, 255);
    ((fPrint)canvas_print)(cv, 1, &xl, &yl, pn.font, sc, sc, 0, t, info);
}
/* text centred in a box */
static void pcentre(u8 *cv, float x, float y, float w, float h, const wc *t, float sc, u32 r, u32 g, u32 b) {
    int xl, yl; pmeasure(cv, t, sc, &xl, &yl);
    ptext(cv, x + (w - xl) * 0.5f, y + (h - yl) * 0.5f, t, sc, r, g, b);
}

static const wc W_NAME[NCAT][16] = { u"Gear slot 1", u"Gear slot 2", u"Gear slot 3", u"Gear slot 4", u"Gear slot 5", u"Artifact", u"Ring", u"Medal", u"Insignia", u"Relic", u"Legendary", u"Catalyst", u"Team-up slot 1", u"Team-up slot 2", u"Team-up slot 3", u"Team-up slot 4" };
static const wc W_RAR[7][10] = { u"None", u"Common", u"Uncommon", u"Rare", u"Epic", u"Cosmic", u"Omega" };
/* colour of each rarity: none, common, uncommon, rare, epic, cosmic */
static const float RC[7][3] = { { 0.55f, 0.55f, 0.55f }, { 0.85f, 0.85f, 0.85f }, { 0.35f, 0.85f, 0.35f }, { 0.35f, 0.60f, 1.00f }, { 0.75f, 0.45f, 1.00f }, { 1.00f, 0.80f, 0.25f }, { 1.00f, 0.42f, 0.30f } };

/* geometry, all in canvas pixels */
#define PW 620.0f
#define PH 560.0f
#define TABH 32.0f     /* the row of tabs between the header and the page */
static void pn_cell(int row, int col, float *x, float *y, float *w, float *h) {
    float s = pn.s;
    *w = 66 * s; *h = 18 * s;                                   /* seven columns: None .. Cosmic, Omega; sixteen rows */
    *x = pn.rx + (128 + col * 70) * s; *y = pn.ry + (TABH + 96 + row * 21) * s;
}
static void pn_close_rect(float *x, float *y, float *w, float *h) { float s = pn.s; *w = 30 * s; *h = 26 * s; *x = pn.rx + pn.rw - 37 * s; *y = pn.ry + 8 * s; }
static void pn_toggle_rect(float *x, float *y, float *w, float *h) { float s = pn.s; *w = 100 * s; *h = 24 * s; *x = pn.rx + 318 * s; *y = pn.ry + 9 * s; }
static void pn_peek_rect(float *x, float *y, float *w, float *h) { float s = pn.s; *w = 146 * s; *h = 24 * s; *x = pn.rx + 426 * s; *y = pn.ry + 9 * s; }
static void pn_hold_rect(float *x, float *y, float *w, float *h) { float s = pn.s; *w = 142 * s; *h = 24 * s; *x = pn.rx + 170 * s; *y = pn.ry + 9 * s; }
static int hk_ok(u32 vk) { return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= 0x70 && vk <= 0x7b && vk != 0x75) || vk == 0x20; }
static int hk_name(wc *t, int q, u32 vk) {
    if (vk >= 0x70 && vk <= 0x7b) { t[q++] = 'F'; u32 n = vk - 0x6f; if (n >= 10) t[q++] = '1'; t[q++] = (wc)('0' + n % 10); }
    else if (vk == 0x20) { const char *w = "Space"; while (*w) t[q++] = (wc)*w++; }
    else t[q++] = (wc)vk;
    t[q] = 0; return q;
}
static int inside(float mx, float my, float x, float y, float w, float h) { return mx >= x && mx < x + w && my >= y && my < y + h; }


/* ---- the "Must-have stats" page (Flash only) ---- */
#define NSC 14
static const wc W_CAT[NSC][10] = { u"Slot 1", u"Slot 2", u"Slot 3", u"Slot 4", u"Slot 5", u"Artifact", u"Ring", u"Medal", u"Insignia", u"Catalyst", u"Team-up 1", u"Team-up 2", u"Team-up 3", u"Team-up 4" };
static const u8 SCAT[NSC] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15 };   /* the item types that have stats to tick; the team-up slots are a second row of buttons */
static const wc W_ATTR[6][13] = { u"Durability", u"Energy", u"Fighting", u"Intelligence", u"Speed", u"Strength" };
#define SROWS 9
#define SCOLS 3
static void pn_rect(float ux, float uy, float uw, float uh, float *x, float *y, float *w, float *h) { float s = pn.s; *x = pn.rx + ux * s; *y = pn.ry + (TABH + uy) * s; *w = uw * s; *h = uh * s; }
#define NTAB 6
static void pn_tab_rect(int i, float *x, float *y, float *w, float *h) { static const short TX[NTAB] = { 10, 100, 222, 316, 418, 484 }, TW[NTAB] = { 86, 118, 90, 98, 62, 96 }; pn_rect(TX[i], 46 - TABH, TW[i], 24, x, y, w, h); }
static void pn_mode_rect(float *x, float *y, float *w, float *h) { pn_rect(14, 50, 210, 26, x, y, w, h); }
static void pn_clear_rect(float *x, float *y, float *w, float *h) { pn_rect(234, 50, 120, 26, x, y, w, h); }
static void pn_catb_rect(int i, float *x, float *y, float *w, float *h) { if (i < 10) pn_rect(12 + i * 60, 84, 57, 24, x, y, w, h); else pn_rect(12 + (i - 10) * 90, 111, 87, 24, x, y, w, h); }
static void pn_attr_rect(int k, float *x, float *y, float *w, float *h) { pn_rect(100 + k * 84, 141, 80, 22, x, y, w, h); }
static void pn_stat_rect(int c, int r, float *x, float *y, float *w, float *h) { pn_rect(10 + c * 198, 173 + r * 25, 194, 23, x, y, w, h); }
static void pn_sprev_rect(float *x, float *y, float *w, float *h) { pn_rect(14, 403, 100, 24, x, y, w, h); }
static void pn_snext_rect(float *x, float *y, float *w, float *h) { pn_rect(314, 403, 100, 24, x, y, w, h); }
static void pn_prev_rect(float *x, float *y, float *w, float *h) { pn_rect(14, 376, 100, 24, x, y, w, h); }
static void pn_next_rect(float *x, float *y, float *w, float *h) { pn_rect(314, 376, 100, 24, x, y, w, h); }
static int pn_pages(void) { int n = xcat_n(pn.scat); return (n + SROWS * SCOLS - 1) / (SROWS * SCOLS); }
static int pn_has_attr(void) { return cat_has(pn.scat, attr_fam); }
/* the stat in grid cell (c, r) of the current page, or -1 */
/* the stats of a slot in the order of the text shown, the slot shown last is kept */
static int xcat_sorted(int c, int i) {
    static int have = -1, n; static short o[X_BASE_STATS + 8];
    if (have != c) {
        have = c; n = 0;
        for (int q = 0; q < xcat_n(c) && n < (int)(sizeof o / sizeof o[0]); q++) {
            int j = xcat_at(c, q), k = n++; const char *a = xlabel(j);
            for (; k > 0; k--) { const char *b = xlabel(o[k - 1]), *t = a; while (*t && *t == *b) t++, b++; if ((u8)*t >= (u8)*b) break; o[k] = o[k - 1]; }
            o[k] = (short)j;
        }
    }
    return i >= 0 && i < n ? o[i] : -1;
}
static int pn_stat_at(int c, int r) { int i = pn.spage * SROWS * SCOLS + c * SROWS + r; return xcat_sorted(pn.scat, i); }
static void pn_stat_toggle(int j) {
    int c = pn.scat; st.need[c][j >> 5] ^= 1u << (j & 31);
    if (j == attr_fam && !(st.need[c][j >> 5] & (1u << (j & 31)))) st.sattr[c] = 0;
    recalc(); save_settings();
}

/* ---- the "Pick items" page (Flash only): tick the uniques, artifacts and medallions to keep ---- */
#define PROWS 13
#define PCOLS 1
static void pn_ptype_rect(int i, float *x, float *y, float *w, float *h) { pn_rect(14 + i * 104, 50, 100, 26, x, y, w, h); }
static void pn_search_rect(float *x, float *y, float *w, float *h) { pn_rect(14, 84, 300, 24, x, y, w, h); }
static void pn_pclear_rect(float *x, float *y, float *w, float *h) { pn_rect(322, 84, 120, 24, x, y, w, h); }
static void pn_pick_rect(int c, int r, float *x, float *y, float *w, float *h) { pn_rect(10, 114 + r * 20, 600, 19, x, y, w, h); }
static void pn_pmode_rect(int c, int r, float *x, float *y, float *w, float *h) { pn_rect(10 + 600 - 96, 114 + r * 20 + 1, 92, 17, x, y, w, h); }
static int pk_match(const char *name) {
    if (!pn.slen) return 1;
    for (int i = 0; name[i]; i++) { int k = 0; while (k < pn.slen && name[i + k] && low(name[i + k]) == pn.stext[k]) k++; if (k == pn.slen) return 1; }
    return 0;
}
static int pk_pages(void) { return (pn.pln + PROWS * PCOLS - 1) / (PROWS * PCOLS); }
/* the entries of the current type that match the search text */
static void pk_build(void) {
    if (pn.ptype < 0 || pn.ptype > 2) pn.ptype = 0;
    pn.pln = 0;
    for (int i = pick_start[pn.ptype]; i < pick_start[pn.ptype + 1] && pn.pln < 512; i++) if (pk_match(pick_names[i])) pn.pl[pn.pln++] = (unsigned short)i;
    int np = pk_pages(); if (pn.ppage >= np) pn.ppage = np ? np - 1 : 0; if (pn.ppage < 0) pn.ppage = 0;
}
static int pk_at(int c, int r) { int i = pn.ppage * PROWS * PCOLS + c * PROWS + r; return i < pn.pln ? pn.pl[i] : -1; }
static void pk_toggle(int i) {
    st.pick[i >> 5] ^= 1u << (i & 31);
    if (!pick_on(i)) st.pcos[i >> 5] &= ~(1u << (i & 31));
    pick_recalc(); save_settings();
}

/* ---- the "Other" page (Flash only): boxes, currencies and everything no other page covers; each row is hidden or shown on its own ---- */
#define OROWS 13
static void pn_ogrp_rect(int i, float *x, float *y, float *w, float *h) { if (i < 5) pn_rect(14 + i * 119.2f, 50, 116, 26, x, y, w, h); else pn_rect(14 + (i - 5) * 74.5f, 80, 71, 24, x, y, w, h); }
static void pn_osearch_rect(float *x, float *y, float *w, float *h) { pn_rect(14, 108, 126, 24, x, y, w, h); }
static void pn_xfac_rect(float *x, float *y, float *w, float *h) { pn_rect(144, 108, 82, 24, x, y, w, h); }
static void pn_xdr_rect(float *x, float *y, float *w, float *h) { pn_rect(230, 108, 92, 24, x, y, w, h); }
static void pn_ohide_rect(float *x, float *y, float *w, float *h) { pn_rect(326, 108, 78, 24, x, y, w, h); }
static void pn_oshow_rect(float *x, float *y, float *w, float *h) { pn_rect(408, 108, 78, 24, x, y, w, h); }
static void pn_orow_rect(int r, float *x, float *y, float *w, float *h) { pn_rect(10, 136 + r * 20, 600, 19, x, y, w, h); }
static void pn_oprev_rect(float *x, float *y, float *w, float *h) { pn_rect(14, 398, 100, 24, x, y, w, h); }
static void pn_onext_rect(float *x, float *y, float *w, float *h) { pn_rect(314, 398, 100, 24, x, y, w, h); }
static int ot_pages(void) { return (pn.pln + OROWS - 1) / OROWS; }
/* the rows of the current group that match the search text */
static void ot_build(void) {
    if (pn.ogrp < 0 || pn.ogrp >= (int)other_gn) pn.ogrp = 0;
    pn.pln = 0;
    if (other_gn) for (int i = other_start[pn.ogrp]; i < other_start[pn.ogrp + 1] && pn.pln < 512; i++) if (pk_match(other_names[i])) pn.pl[pn.pln++] = (unsigned short)i;
    int np = ot_pages(); if (pn.ppage >= np) pn.ppage = np ? np - 1 : 0; if (pn.ppage < 0) pn.ppage = 0;
}
static int ot_at(int r) { int i = pn.ppage * OROWS + r; return i < pn.pln ? pn.pl[i] : -1; }

/* ---- the "Commands" page (opened with F6): every client / command and the server ! commands, with a search box. Only the first list can be clicked (tools/cmds.py, RUN). ---- */
#include "cmd_data.h"
#define CROWS 12
static void pn_crow_rect(int r, float *x, float *y, float *w, float *h) { pn_rect(10, 136 + r * 20, 600, 19, x, y, w, h); }
static void pn_crun_rect(int r, float *x, float *y, float *w, float *h) { pn_rect(536, 137 + r * 20, 70, 17, x, y, w, h); }
#define CM_SENT 90      /* frames a command stays "Sent": a double click must not run it twice */
#define CM_ASK 360      /* frames the second click may take */
static int cm_state(int j) { int t = pn.frames - pn.crun_t; return pn.crun != j + 1 || t < 0 ? 0 : pn.cask ? (t < CM_ASK ? 2 : 0) : t < CM_SENT ? 1 : 0; }   /* 1 sent, 2 waits for the second click */
static int cm_match(int i) { return pk_match(cmd_use[i]) || pk_match(cmd_desc[i]); }
static int cm_pages(void) { return (pn.pln + CROWS - 1) / CROWS; }
static void cm_build(void) {
    if (pn.cgrp < 0 || pn.cgrp > 4) pn.cgrp = 0;
    pn.pln = 0;
    for (int i = cmd_start[pn.cgrp]; i < cmd_start[pn.cgrp + 1] && pn.pln < 512; i++) if (cm_match(i)) pn.pl[pn.pln++] = (unsigned short)i;
    int np = cm_pages(); if (pn.ppage >= np) pn.ppage = np ? np - 1 : 0; if (pn.ppage < 0) pn.ppage = 0;
}
static int cm_at(int r) { int i = pn.ppage * CROWS + r; return i < pn.pln ? pn.pl[i] : -1; }

/* ---- the "Characters" page (Flash only): every playable character can have its own filter; copy the one shown to others ---- */
#define HROWS 16
#define HCOLS 4
static void pn_hbtn_rect(int i, float *x, float *y, float *w, float *h) { static const short BX[4] = { 14, 112, 210, 430 }, BW[4] = { 94, 94, 216, 176 }; pn_rect(BX[i], 84, BW[i], 24, x, y, w, h); }
static void pn_hero_rect(int t, float *x, float *y, float *w, float *h) { pn_rect(10 + (t / HROWS) * 150, 114 + (t % HROWS) * 17, 148, 16, x, y, w, h); }
static int wput(wc *t, int q, const char *a) { while (*a) t[q++] = (wc)(unsigned char)*a++; t[q] = 0; return q; }
static int htick_count(void) { int n = 0; for (int t = 0; t <= (int)hero_n; t++) if (htick_on(t) && !(t > 0 && t == st.hid)) n++; return n; }
static void pn_note(int kind, int n) { st.note = kind; st.note_n = n; st.note_t = pn.frames; }

#if HAS_API
/* ---- the same panel drawn in the game's Flash movie (crisp text at any size, like the DPS meter) ---- */
/* The look of the game's own windows (header honeycomb, cut silver frame, navy body, blue and orange buttons), with colours measured by
   wmascent's MarvelHeroesOmega.Overlay. Colours are 0xRRGGBB; everything is opaque because fills in one Flash layer do not blend. */
static void fsh(int kind, float x, float y, float w, float h, float c, u32 col, int alpha) {
    if (pn.nr >= PN_NR) return;
    struct lrect *q = &pn.rr[pn.nr++]; q->x = x; q->y = y; q->w = w; q->h = h; q->col = col; q->alpha = alpha; q->kind = kind; q->c = c;
}
static u32 fmix(u32 a, u32 b, float t) {
    u32 o = 0; for (int k = 0; k < 24; k += 8) { float p = (float)((a >> k) & 255), q = (float)((b >> k) & 255); o |= (u32)(p + (q - p) * t + 0.5f) << k; } return o;
}
static void fr(float x, float y, float w, float h, float r, float g, float b, float a) {
    fsh(LK_RECT, x, y, w, h, 0, ((u32)(r * 255.0f + 0.5f) << 16) | ((u32)(g * 255.0f + 0.5f) << 8) | (u32)(b * 255.0f + 0.5f), (int)(a * 100.0f + 0.5f));
}
static void fbox(float x, float y, float w, float h, u32 edge, u32 fill) {          /* a box with a thin edge */
    float t = pn.s; fsh(LK_RECT, x, y, w, h, 0, edge, 100); fsh(LK_RECT, x + t, y + t, w - 2 * t, h - 2 * t, 0, fill, 100);
}
enum { FB_BLUE, FB_ORANGE, FB_RED, FB_OFF };
static void fbtn(float x, float y, float w, float h, int k, int hot) {              /* a game button: light edge, brighter upper half */
    static const u32 E[4] = { 0x6FB4DC, 0xFFB36B, 0xF08A7C, 0x5A646E }, T[4] = { 0x2C6C9C, 0xE8741E, 0xC23A2C, 0x2A323B }, B[4] = { 0x17415F, 0xA8420A, 0x7C1C14, 0x1C232B };
    float t = pn.s, m = h * 0.5f; int on = hot && k != FB_OFF;
    fsh(LK_CUT, x, y, w, h, 3 * t, on ? 0xFFFFFF : E[k], 100);
    fsh(LK_CUTTOP, x + t, y + t, w - 2 * t, m - t, 2.4f * t, on ? fmix(T[k], 0xFFFFFF, 0.18f) : T[k], 100);
    fsh(LK_RECT, x + t, y + m, w - 2 * t, h - m - 3 * t, 0, on ? fmix(B[k], 0xFFFFFF, 0.14f) : B[k], 100);
    fsh(LK_RECT, x + 3 * t, y + h - 3 * t, w - 6 * t, 2 * t, 0, on ? fmix(B[k], 0xFFFFFF, 0.14f) : B[k], 100);
}
static void fchip(float x, float y, float w, float h, int on, int hot) {            /* one of a row of choices */
    if (on) fbtn(x, y, w, h, FB_ORANGE, hot); else fbox(x, y, w, h, hot ? 0x00DCFF : 0x5A6473, hot ? 0x182634 : 0x101620);
}
static void frow(float x, float y, float w, float h, int sel, int hot) {            /* a line of a list */
    fsh(LK_RECT, x, y, w, h, 0, sel ? (hot ? 0x24567A : 0x1B4260) : hot ? 0x1E2E3E : 0x121A25, 100);
    if (sel) fsh(LK_RECT, x, y, 2 * pn.s, h, 0, 0xFF912D, 100);
}
static void fcheck(float x, float y, float d, int on, int hot) {
    fbox(x, y, d, d, hot ? 0x00DCFF : 0xD2DAE4, 0x080A0E);
    if (on) { fsh(LK_LINE, x + d * 0.20f, y + d * 0.52f, d * 0.22f, d * 0.24f, 1.8f * pn.s, 0xFFFFFF, 100); fsh(LK_LINE, x + d * 0.42f, y + d * 0.76f, d * 0.40f, -d * 0.52f, 1.8f * pn.s, 0xFFFFFF, 100); }
}
/* frame, header and body: a layer of its own, redrawn only when the window moves */
static void fwindow(float x, float y, float w, float h, float s) {
    float hh = 40 * s, i = 3 * s;
    fsh(LK_CUT | LK_STATIC, x, y, w, h, 12 * s, 0xC9D2DA, 100);                        /* silver edge, dark gap, body */
    fsh(LK_CUT | LK_STATIC, x + 1.5f * s, y + 1.5f * s, w - 3 * s, h - 3 * s, 11.4f * s, 0x4B5661, 100);
    fsh(LK_CUT | LK_STATIC, x + i, y + i, w - 2 * i, h - 2 * i, 10.8f * s, 0x0B1119, 100);
    fsh(LK_CUTTOP | LK_STATIC, x + i, y + i, w - 2 * i, hh - i, 10.8f * s, 0xC04000, 100);
    fsh(LK_HEX | LK_STATIC, x + i + 11 * s, y + i + s, w - 2 * i - 22 * s, hh - i - 3 * s, 8 * s, 0xD5642C, 70);
    fsh(LK_RECT | LK_STATIC, x + i, y + hh - 2 * s, w - 2 * i, 2 * s, 0, 0xF0701E, 100);
    { float y0 = y + hh, bh = h - hh - 14 * s; for (int k = 0; k < 14; k++) fsh(LK_RECT | LK_STATIC, x + i, y0 + bh * k / 14, w - 2 * i, bh / 14 + 0.6f * s, 0, fmix(0x16202C, 0x0B1119, k / 13.0f), 100); }
    fsh(LK_RECT | LK_STATIC, x + i, y + 70 * s, w - 2 * i, 1.5f * s, 0, 0x00B4D2, 100);  /* the line the tabs stand on */
}
static void ftx(float x, float y, float pw, float em, u32 r, u32 g, u32 b, const wc *t) {
    if (pn.lxn >= 190) return;
    static const char HX[] = "0123456789ABCDEF"; char c[7];
    c[0] = HX[(r >> 4) & 15]; c[1] = HX[r & 15]; c[2] = HX[(g >> 4) & 15]; c[3] = HX[g & 15]; c[4] = HX[(b >> 4) & 15]; c[5] = HX[b & 15]; c[6] = 0;
    ((fLxText)lx_text)(pn.lxn++, x, y, pw, em, c, t);
}
/* text centred in a box */
static void fcen(float x, float y, float w, float h, float em, u32 r, u32 g, u32 b, const wc *t) { ftx(x, y + (h - em * 1.25f) * 0.5f, w, em, r, g, b, t); }
static int pn_flash(u8 *cv, float cw, float ch, float x, float y, float w, float h, float s) {
    if (!((fLxPrep)lx_prepare)(cw, ch)) return 0;
    pn.nr = 0; pn.lxn = 0;
    fwindow(x, y, w, h, s);
    ftx(x + 18 * s, y + 8 * s, 0, 19 * s, 255, 255, 255, u"LOOT FILTER");
    { float bx, by, bw, bh; pn_close_rect(&bx, &by, &bw, &bh);
      fbtn(bx, by, bw, bh, FB_RED, inside((float)pn.mx, (float)pn.my, bx, by, bw, bh)); fcen(bx, by, bw, bh, 14 * s, 255, 255, 255, u"X"); }
    { float bx, by, bw, bh; pn_toggle_rect(&bx, &by, &bw, &bh);
      fbtn(bx, by, bw, bh, st.enabled ? FB_BLUE : FB_OFF, inside((float)pn.mx, (float)pn.my, bx, by, bw, bh));
      fcen(bx, by, bw, bh, 13 * s, 255, 255, 255, st.enabled ? u"Filter: ON" : u"Filter: OFF");
      pn_peek_rect(&bx, &by, &bw, &bh);
      fbtn(bx, by, bw, bh, !st.enabled ? FB_OFF : st.peek ? FB_ORANGE : FB_BLUE, st.enabled && inside((float)pn.mx, (float)pn.my, bx, by, bw, bh));
      fcen(bx, by, bw, bh, 13 * s, st.enabled ? 255 : 140, st.enabled ? 255 : 146, st.enabled ? 255 : 154, st.peek ? u"Hide loot again" : u"Show hidden loot"); }
    { float bx, by, bw, bh; pn_hold_rect(&bx, &by, &bw, &bh); wc t[40]; int q = 0; const char *w = "Hold to show: ";
      if (!st.hkok) hk_load();
      if (st.holdwait) { w = "Press a key..."; while (*w) t[q++] = (wc)*w++; t[q] = 0; }
      else { while (*w) t[q++] = (wc)*w++; hk_name(t, q, st.holdkey); }
      fbtn(bx, by, bw, bh, !st.enabled ? FB_OFF : st.holdwait ? FB_ORANGE : FB_BLUE, st.enabled && inside((float)pn.mx, (float)pn.my, bx, by, bw, bh));
      fcen(bx, by, bw, bh, 12 * s, st.enabled ? 255 : 140, st.enabled ? 255 : 146, st.enabled ? 255 : 154, t); }
    for (int t = 0; t < NTAB; t++) {
        float bx, by, bw, bh; pn_tab_rect(t, &bx, &by, &bw, &bh);
        int on = pn.view == t, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh); float e = 1.2f * s;
        fsh(LK_TAB, bx, by, bw, bh, 10 * s, on ? 0x00D2F5 : hot ? 0xCDD4DE : 0x6B7683, 100);
        fsh(LK_TAB, bx + e, by + e, bw - 2.4f * e, bh - (on ? 0 : e), 9.6f * s, on ? 0x22384C : hot ? 0x1A2634 : 0x0C1018, 100);
        fcen(bx, by, bw - 8 * s, bh, 12.5f * s, on ? 255 : hot ? 255 : 175, on ? 145 : hot ? 255 : 182, on ? 45 : hot ? 255 : 192, t == 0 ? u"By rarity" : t == 1 ? u"Must-have stats" : t == 2 ? u"Pick items" : t == 3 ? u"Characters" : t == 4 ? u"Other" : u"Commands");
    }
    y += TABH * s; h -= TABH * s;                                                        /* the pages are laid out under the tabs */
    /* whose filter this is: shown on every page, just above the help lines */
    { wc t[150]; int q = 0; float sy = y + h - 87 * s; int gold = 0;
      if (st.note && pn.frames - st.note_t < 420) {
          gold = 1;
          if (st.note == 1) { char nb[8]; *putn(nb, (u32)st.note_n) = 0; q = wput(t, q, "Copied this filter to "); q = wput(t, q, nb); q = wput(t, q, st.note_n == 1 ? " character." : " characters."); }
          else if (st.note == 2) q = wput(t, q, "Tick at least one other character first.");
          else q = wput(t, q, "Back on the shared filter.");
      } else if (st.enabled && st.peek) { gold = 1; q = wput(t, q, "Showing the loot your filter hides, until you hide it again or close the game."); }
      else if (st.hid <= 0) q = wput(t, q, "No character in play yet: this is the shared filter.");
      else if (st.custom) { gold = 1; q = wput(t, q, hero_names[st.hid - 1]); q = wput(t, q, " has its own filter. Changes here only affect "); q = wput(t, q, hero_names[st.hid - 1]); q = wput(t, q, "."); }
      else { q = wput(t, q, hero_names[st.hid - 1]); q = wput(t, q, " uses the shared filter. Change anything here and "); q = wput(t, q, hero_names[st.hid - 1]); q = wput(t, q, " gets its own."); }
      fbox(x + 8 * s, sy - 3 * s, w - 16 * s, 20 * s, gold ? 0xB8641C : 0x2C5C78, gold ? 0x3A2410 : 0x122230);
      ftx(x + 14 * s, sy, w - 28 * s, 12 * s, gold ? 255 : 200, gold ? 190 : 232, gold ? 110 : 245, t); }
    if (pn.view == 0) {
    ftx(x + 14 * s, y + 54 * s, w - 28 * s, 13 * s, 200, 200, 200, u"Hide drops up to and including the rarity you click");
    for (int c = 0; c < 7; c++) { float cx, cy, cwid, chei; pn_cell(0, c, &cx, &cy, &cwid, &chei); ftx(cx, y + 74 * s, cwid, 12 * s, (u32)(RC[c][0] * 255), (u32)(RC[c][1] * 255), (u32)(RC[c][2] * 255), W_RAR[c]); }
    for (int r = 0; r < NCAT; r++) {
        float cx, cy, cwid, chei; pn_cell(r, 0, &cx, &cy, &cwid, &chei);
        ftx(x + 8 * s, cy + 1 * s, 120 * s, 12 * s, 255, 255, 255, W_NAME[r]);
        if (r == 9) { pn_cell(r, 0, &cx, &cy, &cwid, &chei); fbox(cx, cy, cwid * 7 + 24 * s, chei, 0x3A7CA4, 0x16364E); fcen(cx, cy, cwid * 7 + 24 * s, chei, 11 * s, 255, 255, 255, u"ALWAYS SHOWN"); continue; }
        for (int c = 0; c < 7; c++) {
            if (c == 6 && !cat_omega(r)) continue;              /* Omega items only exist for gear and rings */
            pn_cell(r, c, &cx, &cy, &cwid, &chei);
            int cut = st.cut[r], sel = cut == c, hid = c >= 1 && c <= cut, hot = inside((float)pn.mx, (float)pn.my, cx, cy, cwid, chei);
            float cr = RC[c][0], cg = RC[c][1], cb = RC[c][2];
            u32 rc = ((u32)(cr * 255) << 16) | ((u32)(cg * 255) << 8) | (u32)(cb * 255);
            if (c == 0 && sel) fbox(cx, cy, cwid, chei, 0x6FB4DC, hot ? 0x2C6C9C : 0x1F5278);
            else if (hid) fbox(cx, cy, cwid, chei, sel ? rc : 0x7A2A1C, hot ? 0x6E2015 : 0x4A150E);
            else fbox(cx, cy, cwid, chei, hot ? 0x00DCFF : 0x323D4A, hot ? 0x182634 : 0x0E141D);
            if (c == 0 && sel) fcen(cx, cy, cwid, chei, 11 * s, 255, 255, 255, u"SHOW ALL");
            else if (hid) fcen(cx, cy, cwid, chei, 11 * s, 255, 178, 150, u"HIDE");
            else { float d = 6 * s; fr(cx + (cwid - d) * 0.5f, cy + (chei - d) * 0.5f, d, d, cr, cg, cb, hot ? 1.0f : 0.55f); }
        }
    }
    ftx(x + 14 * s, y + h - 63 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Unique and Uru-Forged always show. Changes are saved right away and also apply to drops");
    ftx(x + 14 * s, y + h - 43 * s, w - 28 * s, 12 * s, 170, 170, 170, u"already on the ground. Show hidden loot lets you see everything without changing the filter.");
    ftx(x + 14 * s, y + h - 23 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Drag the title bar to move this window. Type /lootfilter again to close it.");
    } else if (pn.view == 1) {
        int cs = pn.scat;
        { float bx, by, bw, bh; pn_mode_rect(&bx, &by, &bw, &bh);
          int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbtn(bx, by, bw, bh, FB_BLUE, hot);
          fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, st.smode[cs] ? u"Item needs ALL ticked stats" : u"Item needs ANY ticked stat"); }
        { float bx, by, bw, bh; pn_clear_rect(&bx, &by, &bw, &bh);
          int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbtn(bx, by, bw, bh, FB_RED, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Clear this slot"); }
        for (int i = 0; i < NSC; i++) {
            float bx, by, bw, bh; pn_catb_rect(i, &bx, &by, &bw, &bh);
            int on = SCAT[i] == cs, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh), has = st.sany[SCAT[i]];
            fchip(bx, by, bw, bh, on, hot);
            if (has) fr(bx + bw - 7 * s, by + 3 * s, 4 * s, 4 * s, 0.4f, 1.0f, 0.4f, 1);
            fcen(bx, by, bw, bh, 11 * s, 255, 255, 255, W_CAT[i]);
        }
        if (pn_has_attr()) {
            int on = (st.need[cs][attr_fam >> 5] >> (attr_fam & 31)) & 1;
            ftx(x + 14 * s, y + 145 * s, 90 * s, 12 * s, 0, 220, 240, u"Attributes:");
            for (int k = 0; k < 6; k++) {
                float bx, by, bw, bh; pn_attr_rect(k, &bx, &by, &bw, &bh);
                int sel = (st.sattr[cs] >> k) & 1, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
                (void)on; fchip(bx, by, bw, bh, sel, hot);
                fcen(bx, by, bw, bh, 11 * s, 255, 255, 255, W_ATTR[k]);
            }
        }
        for (int c = 0; c < SCOLS; c++) for (int r = 0; r < SROWS; r++) {
            int j = pn_stat_at(c, r); if (j < 0) continue;
            float bx, by, bw, bh; pn_stat_rect(c, r, &bx, &by, &bw, &bh);
            int sel = (st.need[cs][j >> 5] >> (j & 31)) & 1, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            frow(bx, by, bw, bh, sel, hot);
            float d = 12 * s, ex = bx + 5 * s, ey = by + (bh - d) * 0.5f;
            fcheck(ex, ey, d, sel, hot);
            wc nm[30]; int n = 0; const char *sn = xlabel(j); while (sn[n] && n < 27) { nm[n] = (wc)(unsigned char)sn[n]; n++; } if (sn[n]) { nm[n - 1] = 0x2026; } nm[n] = 0;
            ftx(bx + 22 * s, by + (bh - 11 * s * 1.25f) * 0.5f, 0, 11 * s, sel ? 255 : 205, sel ? 255 : 214, sel ? 255 : 224, nm);
        }
        { int np = pn_pages(); float bx, by, bw, bh;
          if (np > 1) {
            pn_sprev_rect(&bx, &by, &bw, &bh); int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Previous");
            pn_snext_rect(&bx, &by, &bw, &bh); hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Next");
            wc pg[24]; int q = 0; const char *t0 = "Page "; while (*t0) pg[q++] = (wc)*t0++; pg[q++] = (wc)('1' + pn.spage); pg[q++] = ' '; pg[q++] = 'o'; pg[q++] = 'f'; pg[q++] = ' '; pg[q++] = (wc)('0' + np); pg[q] = 0;
            pn_rect(124, 403, 180, 24, &bx, &by, &bw, &bh); fcen(bx, by, bw, bh, 12 * s, 200, 200, 200, pg);
          } }
        ftx(x + 14 * s, y + h - 63 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Tick the stats an item must have. Items without them are hidden, as with the rarity levels.");
        ftx(x + 14 * s, y + h - 43 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Only Common to Cosmic items are checked. A slot with nothing ticked hides nothing here.");
        ftx(x + 14 * s, y + h - 23 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Attributes: pick none for any attribute. Drag the title bar to move this window.");
    } else if (pn.view == 3) {
        static const wc W_HB[4][26] = { u"Tick all", u"Untick all", u"Copy to these characters", u"Back to shared filter" };
        int nt = htick_count();
        ftx(x + 14 * s, y + 54 * s, w - 28 * s, 13 * s, 200, 200, 200, u"Copy the filter shown now to the characters you tick");
        for (int i = 0; i < 4; i++) {
            if (i == 3 && !(st.hid > 0 && st.custom)) continue;
            float bx, by, bw, bh; pn_hbtn_rect(i, &bx, &by, &bw, &bh);
            int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            if (i == 2) fbtn(bx, by, bw, bh, nt ? FB_ORANGE : FB_OFF, hot);
            else if (i == 3) fbtn(bx, by, bw, bh, FB_RED, hot);
            else fbtn(bx, by, bw, bh, FB_BLUE, hot);
            { int lit = nt || i != 2; fcen(bx, by, bw, bh, 12 * s, lit ? 255 : 140, lit ? 255 : 146, lit ? 255 : 154, W_HB[i]); }
        }
        for (int t = 0; t <= (int)hero_n && t < HROWS * HCOLS; t++) {
            float bx, by, bw, bh; pn_hero_rect(t, &bx, &by, &bw, &bh);
            int me = t > 0 && t == st.hid, sel = !me && htick_on(t), hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            if (me) fbox(bx, by, bw, bh, 0xFF912D, 0x3A2410); else frow(bx, by, bw, bh, sel, hot);
            if (t > 0 && hcust_on(t)) fr(bx + bw - 10 * s, by + 5 * s, 6 * s, 6 * s, 1.0f, 0.82f, 0.25f, 1);
            wc nm[40]; int q = wput(nm, 0, t == 0 ? "Shared filter" : hero_names[t - 1]); if (me) wput(nm, q, " (now)");
            ftx(bx + 6 * s, by + (bh - 10 * s * 1.25f) * 0.5f, 0, 10 * s, t == 0 ? 0 : sel ? 255 : 205, t == 0 ? 220 : sel ? 255 : 214, t == 0 ? 240 : sel ? 255 : 224, nm);
        }
        ftx(x + 14 * s, y + h - 63 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Each ticked character gets a copy of this filter as its own. A gold dot = has its own filter.");
        ftx(x + 14 * s, y + h - 43 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Shared filter = what every character without its own filter uses. Tick it to change it.");
        ftx(x + 14 * s, y + h - 23 * s, w - 28 * s, 12 * s, 170, 170, 170, u"A copy replaces what that character had. Drag the title bar to move this window.");
    } else if (pn.view == 4) {
        ot_build();
        for (int i = 0; i < (int)other_gn && i < 13; i++) {
            float bx, by, bw, bh; pn_ogrp_rect(i, &bx, &by, &bw, &bh);
            int on = i == pn.ogrp, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fchip(bx, by, bw, bh, on, hot);
            if (oth_count(i)) fr(bx + bw - 7 * s, by + 3 * s, 4 * s, 4 * s, 1.0f, 0.35f, 0.35f, 1);        /* red dot: something in this group is hidden */
            wc gl[20]; wput(gl, 0, other_glabels[i]);
            fcen(bx, by, bw, bh, 11 * s, 255, 255, 255, gl);
        }
        { float bx, by, bw, bh; pn_osearch_rect(&bx, &by, &bw, &bh);
          int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbox(bx, by, bw, bh, pn.sfocus ? 0xFF912D : hot ? 0x00DCFF : 0x9AA6B4, 0x080A0E);
          wc t[40]; int n = 0;
          if (pn.slen) { for (int sk = pn.slen > 17 ? pn.slen - 17 : 0; sk < pn.slen; sk++) t[n++] = (wc)(unsigned char)pn.stext[sk]; }
          if (pn.sfocus && ((pn.frames >> 4) & 1)) t[n++] = '_';
          t[n] = 0;
          if (n) ftx(bx + 8 * s, by + (bh - 12 * s * 1.25f) * 0.5f, 0, 12 * s, 255, 255, 255, t);
          else ftx(bx + 8 * s, by + (bh - 12 * s * 1.25f) * 0.5f, 0, 12 * s, 150, 150, 150, pn.sfocus ? u"" : u"Click to search"); }
        { float bx, by, bw, bh; pn_ohide_rect(&bx, &by, &bw, &bh);
          int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbtn(bx, by, bw, bh, FB_RED, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, pn.slen ? u"Hide matches" : u"Hide all");
          pn_oshow_rect(&bx, &by, &bw, &bh); hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, pn.slen ? u"Show matches" : u"Show all"); }
        for (int k = 0; k < 2; k++) {                           /* Factions / Danger Room: whole sets of items, lit = hidden */
            float bx, by, bw, bh; if (k) pn_xdr_rect(&bx, &by, &bw, &bh); else pn_xfac_rect(&bx, &by, &bw, &bh);
            int on = k ? st.xdr : st.xfac, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fchip(bx, by, bw, bh, on, hot);
            fcen(bx, by, bw, bh, 11 * s, 255, 255, 255, k ? u"Danger Room" : u"Factions");
        }
        { int hn = other_gn ? oth_count(pn.ogrp) : 0, tot = other_gn ? other_start[pn.ogrp + 1] - other_start[pn.ogrp] : 0; wc t[40]; int q = 0; char nb[8];
          *putn(nb, (u32)hn) = 0; q = wput(t, q, nb); q = wput(t, q, " of "); *putn(nb, (u32)tot) = 0; q = wput(t, q, nb); q = wput(t, q, " hidden");
          ftx(x + 494 * s, y + 113 * s, 120 * s, 11 * s, hn ? 255 : 170, hn ? 190 : 170, hn ? 190 : 170, t); }
        for (int r = 0; r < OROWS; r++) {
            int j = ot_at(r); if (j < 0) continue;
            float bx, by, bw, bh; pn_orow_rect(r, &bx, &by, &bw, &bh);
            int hid = oth_on(j), hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            if (hid) fsh(LK_RECT, bx, by, bw, bh, 0, hot ? 0x6E2015 : 0x4A150E, 100); else frow(bx, by, bw, bh, 0, hot);
            wc nm[84]; int n = 0; const char *sn = other_names[j]; while (sn[n] && n < 79) { nm[n] = (wc)(unsigned char)sn[n]; n++; } nm[n] = 0;   /* names are at most 79 letters and fit on the row */
            ftx(bx + 8 * s, by + (bh - 11 * s * 1.25f) * 0.5f, 0, 11 * s, hid ? 255 : 205, hid ? 178 : 214, hid ? 150 : 224, nm);
            fcen(bx + bw - 76 * s, by, 72 * s, bh, 10 * s, hid ? 255 : 120, hid ? 178 : 200, hid ? 150 : 220, hid ? u"HIDDEN" : u"shown");
        }
        { int np = ot_pages(); float bx, by, bw, bh;
          if (!pn.pln) ftx(x + 14 * s, y + 144 * s, w - 28 * s, 12 * s, 200, 200, 200, pn.slen ? u"Nothing in this group matches the search text." : u"Nothing in this group.");
          if (np > 1) {
            pn_oprev_rect(&bx, &by, &bw, &bh); int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Previous");
            pn_onext_rect(&bx, &by, &bw, &bh); hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Next");
            wc pg[32]; int q = wput(pg, 0, "Page "); char nb[8];
            *putn(nb, (u32)(pn.ppage + 1)) = 0; q = wput(pg, q, nb); q = wput(pg, q, " of "); *putn(nb, (u32)np) = 0; q = wput(pg, q, nb);
            pn_rect(124, 398, 180, 24, &bx, &by, &bw, &bh); fcen(bx, by, bw, bh, 12 * s, 200, 200, 200, pg);
          } }
        ftx(x + 14 * s, y + h - 63 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Click an item to hide its drops, click again to show them. Everything here shows until hidden.");
        ftx(x + 14 * s, y + h - 43 * s, w - 28 * s, 12 * s, 170, 170, 170, u"The two buttons change every item in the list: the whole group, or what your search matches.");
        ftx(x + 14 * s, y + h - 23 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Mission items, credits and orbs are never hidden. Esc or Enter leaves the search box.");
    } else if (pn.view == 5) {
        cm_build();
        for (int i = 0; i < 5; i++) {
            float bx, by, bw, bh; pn_ogrp_rect(i, &bx, &by, &bw, &bh);
            int on = i == pn.cgrp, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fchip(bx, by, bw, bh, on, hot);
            wc gl[20]; wput(gl, 0, cmd_glabels[i]);
            fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, gl);
        }
        { float bx, by, bw, bh; pn_osearch_rect(&bx, &by, &bw, &bh);
          int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbox(bx, by, bw, bh, pn.sfocus ? 0xFF912D : hot ? 0x00DCFF : 0x9AA6B4, 0x080A0E);
          wc t[40]; int n = 0;
          if (pn.slen) { for (int sk = pn.slen > 17 ? pn.slen - 17 : 0; sk < pn.slen; sk++) t[n++] = (wc)(unsigned char)pn.stext[sk]; }
          if (pn.sfocus && ((pn.frames >> 4) & 1)) t[n++] = '_';
          t[n] = 0;
          if (n) ftx(bx + 8 * s, by + (bh - 12 * s * 1.25f) * 0.5f, 0, 12 * s, 255, 255, 255, t);
          else ftx(bx + 8 * s, by + (bh - 12 * s * 1.25f) * 0.5f, 0, 12 * s, 150, 150, 150, pn.sfocus ? u"" : u"Click to search"); }
        { int tot = cmd_start[pn.cgrp + 1] - cmd_start[pn.cgrp]; wc t[40]; int q = 0; char nb[8];
          *putn(nb, (u32)pn.pln) = 0; q = wput(t, q, nb); q = wput(t, q, " of "); *putn(nb, (u32)tot) = 0; q = wput(t, q, nb); q = wput(t, q, " commands");
          ftx(x + 280 * s, y + 113 * s, 200 * s, 11 * s, 170, 170, 170, t); }
        pn.chov = -1;
        for (int r = 0; r < CROWS; r++) {
            int j = cm_at(r); if (j < 0) continue;
            float bx, by, bw, bh; pn_crow_rect(r, &bx, &by, &bw, &bh);
            int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh); if (hot) pn.chov = j;
            frow(bx, by, bw, bh, 0, hot);
            wc nm[64]; int n = 0; const char *sn = cmd_use[j]; while (sn[n] && n < 62) { nm[n] = (wc)(unsigned char)sn[n]; n++; } nm[n] = 0;
            ftx(bx + 8 * s, by + (bh - 11 * s * 1.25f) * 0.5f, 0, 11 * s, 255, 214, 130, nm);
            wc ds[64]; n = 0; sn = cmd_desc[j]; while (sn[n] && n < (pn.cgrp ? 60 : 46)) { ds[n] = (wc)(unsigned char)sn[n]; n++; } if (sn[n]) { ds[n - 1] = '.'; ds[n - 2] = '.'; } ds[n] = 0;
            ftx(bx + 262 * s, by + (bh - 11 * s * 1.25f) * 0.5f, 0, 10.5f * s, 205, 214, 224, ds);
            if (pn.cgrp == 0) {
                int stt = cm_state(j); pn_crun_rect(r, &bx, &by, &bw, &bh);
                fbtn(bx, by, bw, bh, stt == 2 ? FB_RED : stt ? FB_OFF : FB_BLUE, !stt && inside((float)pn.mx, (float)pn.my, bx, by, bw, bh));
                fcen(bx, by, bw, bh, 10.5f * s, 255, 255, 255, stt == 2 ? u"Sure?" : stt ? u"Sent" : u"Run");
            }
        }
        if (pn.chov >= 0) {                                      /* the full description of the row under the mouse */
            wc ds[200]; int n = 0; const char *sn = cmd_desc[pn.chov]; while (sn[n] && n < 190) { ds[n] = (wc)(unsigned char)sn[n]; n++; } ds[n] = 0;
            ftx(x + 14 * s, y + 380 * s, w - 28 * s, 11.5f * s, 255, 255, 255, ds);
        }
        { int np = cm_pages(); float bx, by, bw, bh;
          if (!pn.pln) ftx(x + 14 * s, y + 144 * s, w - 28 * s, 12 * s, 200, 200, 200, pn.slen ? u"Nothing in this list matches the search text." : u"Nothing in this list.");
          if (np > 1) {
            pn_oprev_rect(&bx, &by, &bw, &bh); int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Previous");
            pn_onext_rect(&bx, &by, &bw, &bh); hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Next");
            wc pg[32]; int q = wput(pg, 0, "Page "); char nb[8];
            *putn(nb, (u32)(pn.ppage + 1)) = 0; q = wput(pg, q, nb); q = wput(pg, q, " of "); *putn(nb, (u32)np) = 0; q = wput(pg, q, nb);
            pn_rect(124, 398, 180, 24, &bx, &by, &bw, &bh); fcen(bx, by, bw, bh, 12 * s, 200, 200, 200, pg);
          } }
        ftx(x + 14 * s, y + h - 43 * s, w - 28 * s, 12 * s, 170, 170, 170, pn.cgrp ? u"Type these in the chat box. You only get the ones your account level allows." : u"Press Run to use a command. The answer shows in the chat.");
        ftx(x + 14 * s, y + h - 23 * s, w - 28 * s, 12 * s, 170, 170, 170, u"F6 closes this list. Esc or Enter leaves the search.");
    } else {
        static const wc W_PT[3][11] = { u"Uniques", u"Artifacts", u"Medallions" };
        pk_build();
        for (int i = 0; i < 3; i++) {
            float bx, by, bw, bh; pn_ptype_rect(i, &bx, &by, &bw, &bh);
            int on = i == pn.ptype, hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fchip(bx, by, bw, bh, on, hot);
            if (st.pany[i]) fr(bx + bw - 7 * s, by + 3 * s, 4 * s, 4 * s, 0.4f, 1.0f, 0.4f, 1);
            fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, W_PT[i]);
        }
        { float bx, by, bw, bh; pn_search_rect(&bx, &by, &bw, &bh);
          int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbox(bx, by, bw, bh, pn.sfocus ? 0xFF912D : hot ? 0x00DCFF : 0x9AA6B4, 0x080A0E);
          wc t[40]; int n = 0;
          if (pn.slen) { for (int sk = pn.slen > 17 ? pn.slen - 17 : 0; sk < pn.slen; sk++) t[n++] = (wc)(unsigned char)pn.stext[sk]; }
          if (pn.sfocus && ((pn.frames >> 4) & 1)) t[n++] = '_';
          t[n] = 0;
          if (n) ftx(bx + 8 * s, by + (bh - 12 * s * 1.25f) * 0.5f, 0, 12 * s, 255, 255, 255, t);
          else ftx(bx + 8 * s, by + (bh - 12 * s * 1.25f) * 0.5f, 0, 12 * s, 150, 150, 150, pn.sfocus ? u"" : u"Click to search"); }
        { float bx, by, bw, bh; pn_pclear_rect(&bx, &by, &bw, &bh);
          int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
          fbtn(bx, by, bw, bh, FB_RED, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Untick all"); }
        { int nt = pick_count(pn.ptype); wc t[40]; int q = 0;
          if (!nt) { const char *a = "None ticked: all show"; while (*a) t[q++] = (wc)*a++; }
          else { char nb[8]; char *e = putn(nb, (u32)nt); for (char *z = nb; z < e; z++) t[q++] = (wc)*z; const char *a = " ticked: only these"; while (*a) t[q++] = (wc)*a++; }
          t[q] = 0; ftx(x + 452 * s, y + 88 * s, 160 * s, 11 * s, nt ? 255 : 170, nt ? 220 : 170, nt ? 80 : 170, t); }
        for (int c = 0; c < PCOLS; c++) for (int r = 0; r < PROWS; r++) {
            int j = pk_at(c, r); if (j < 0) continue;
            float bx, by, bw, bh; pn_pick_rect(c, r, &bx, &by, &bw, &bh);
            int sel = pick_on(j), hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh), mode = sel && (pick_flags[j] & 1);
            frow(bx, by, bw, bh, sel, hot);
            float d = 12 * s, ex = bx + 5 * s, ey = by + (bh - d) * 0.5f;
            fcheck(ex, ey, d, sel, hot);
            wc nm[76]; int n = 0, lim = 71; const char *sn = pick_names[j]; while (sn[n] && n < lim) { nm[n] = (wc)(unsigned char)sn[n]; n++; } if (sn[n]) { nm[n - 1] = 0x2026; } nm[n] = 0;
            ftx(bx + 22 * s, by + (bh - 11 * s * 1.25f) * 0.5f, 0, 11 * s, sel ? 255 : 205, sel ? 255 : 214, sel ? 255 : 224, nm);
            if (mode) {
                float mx_, my_, mw_, mh_; pn_pmode_rect(c, r, &mx_, &my_, &mw_, &mh_);
                int cosm = pick_cos(j), mh = inside((float)pn.mx, (float)pn.my, mx_, my_, mw_, mh_);
                fbox(mx_, my_, mw_, mh_, mh ? 0xFFFFFF : cosm ? 0xFFCC40 : 0x6FB4DC, cosm ? 0x7A5A10 : 0x17415F);
                fcen(mx_, my_, mw_, mh_, 10 * s, 255, 255, 255, cosm ? u"Cosmic only" : u"Any rarity");
            }
        }
        { int np = pk_pages(); float bx, by, bw, bh;
          if (!pn.pln) ftx(x + 14 * s, y + 122 * s, w - 28 * s, 12 * s, 200, 200, 200, u"Nothing matches the search text.");
          if (np > 1) {
            pn_prev_rect(&bx, &by, &bw, &bh); int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Previous");
            pn_next_rect(&bx, &by, &bw, &bh); hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
            fbtn(bx, by, bw, bh, FB_BLUE, hot); fcen(bx, by, bw, bh, 12 * s, 255, 255, 255, u"Next");
            wc pg[32]; int q = 0; const char *t0 = "Page "; while (*t0) pg[q++] = (wc)*t0++;
            { char nb[8]; char *e = putn(nb, (u32)(pn.ppage + 1)); for (char *z = nb; z < e; z++) pg[q++] = (wc)*z; }
            pg[q++] = ' '; pg[q++] = 'o'; pg[q++] = 'f'; pg[q++] = ' ';
            { char nb[8]; char *e = putn(nb, (u32)np); for (char *z = nb; z < e; z++) pg[q++] = (wc)*z; }
            pg[q] = 0;
            pn_rect(124, 376, 180, 24, &bx, &by, &bw, &bh); fcen(bx, by, bw, bh, 12 * s, 200, 200, 200, pg);
          } }
        ftx(x + 14 * s, y + h - 63 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Tick the items to keep. With any tick in a list, the other items in that list are hidden.");
        ftx(x + 14 * s, y + h - 43 * s, w - 28 * s, 12 * s, 170, 170, 170, u"A ticked item always shows. Artifacts and medallions: its button keeps only Cosmic ones.");
        ftx(x + 14 * s, y + h - 23 * s, w - 28 * s, 12 * s, 170, 170, 170, u"Uniques from the crafter (upgraded versions) are never hidden. Esc or Enter leaves the search box.");
    }
    for (int i = pn.lxn; i < pn.lxprev; i++) ((fLxText)lx_text)(i, 0, 0, 0, 13, "FFFFFF", u"");     /* fields the last frame used and this one does not */
    pn.lxprev = pn.lxn;
    ((fLxBg)lx_bg)(pn.rr, pn.nr);
    ((fLxShow)lx_show)(1); pn.lxvis = 1;
    return 1;
}
#endif

__declspec(noinline) static void pn_draw(u8 *cv) {
    pn.frames++;
    if (!pn.open || !cv) {
        pn.rect_ok = 0;
#if HAS_API
        if (pn.lxvis) { ((fLxShow)lx_show)(0); pn.lxvis = 0; }
#endif
        return; }
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74);
    if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) { pn.rect_ok = 0; return; }
    if (!pn.font || !pn.tex) {
        if (!pn.assets_tried || pn.frames - pn.assets_tried > 300) pn_assets(cv);
        if (!pn.font || !pn.tex) { pn.rect_ok = 0; return; }
    }
    load_settings();
    float s = (float)(int)(ch / 1080.0f + 0.5f); if (s < 1.0f) s = 1.0f; if (s > 3.0f) s = 3.0f;
    float w = PW * s, h = PH * s;
    float x = (cw - w) * 0.5f + pn.ox, y = (ch - h) * 0.5f + pn.oy;
    if (x < 0) x = 0; if (y < 0) y = 0; if (x > cw - w) x = cw - w; if (y > ch - h) y = ch - h;
    pn.rx = x; pn.ry = y; pn.rw = w; pn.rh = h; pn.s = s; pn.rect_ok = 1; pn.dcw = (int)cw; pn.dch = (int)ch;

#if HAS_API
    if (pn_flash(cv, cw, ch, x, y, w, h, s)) { if (!pn.logged && pn.frames > 5) { pn.logged = 1; plog("first panel drawn (Flash)"); plog_write(); } return; }
    if (pn.lxvis) { ((fLxShow)lx_show)(0); pn.lxvis = 0; }
#endif
    u32 saved = *(u32 *)(cv + 0x88); float sx = *(float *)(cv + 0x78), sy = *(float *)(cv + 0x7c); u8 *sfont = *(u8 **)(cv + 0x60);
    *(u8 **)(cv + 0x60) = pn.font;
    /* frame */
    ptile(cv, x, y, w, h, 0.02f, 0.05f, 0.09f, 0.93f);
    ptile(cv, x, y, w, 40 * s, 0.05f, 0.14f, 0.22f, 0.98f);
    { float t = 1.5f * s;
      ptile(cv, x, y, w, t, 0.20f, 0.55f, 0.75f, 1); ptile(cv, x, y + h - t, w, t, 0.20f, 0.55f, 0.75f, 1);
      ptile(cv, x, y, t, h, 0.20f, 0.55f, 0.75f, 1); ptile(cv, x + w - t, y, t, h, 0.20f, 0.55f, 0.75f, 1); }
    ptext(cv, x + 14 * s, y + 9 * s, u"LOOT FILTER", 1.4f * s, 255, 220, 80);
    { float bx, by, bw, bh; pn_close_rect(&bx, &by, &bw, &bh);
      int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
      ptile(cv, bx, by, bw, bh, hot ? 0.9f : 0.7f, 0.18f, 0.18f, 0.95f); pcentre(cv, bx, by, bw, bh, u"X", 1.0f * s, 255, 255, 255); }
    { float bx, by, bw, bh; pn_toggle_rect(&bx, &by, &bw, &bh);
      int hot = inside((float)pn.mx, (float)pn.my, bx, by, bw, bh);
      if (st.enabled) ptile(cv, bx, by, bw, bh, hot ? 0.25f : 0.15f, 0.65f, 0.30f, 0.95f); else ptile(cv, bx, by, bw, bh, hot ? 0.45f : 0.35f, 0.35f, 0.35f, 0.95f);
      pcentre(cv, bx, by, bw, bh, st.enabled ? u"Filter: ON" : u"Filter: OFF", 1.0f * s, 255, 255, 255); }
    y += TABH * s; h -= TABH * s;
    ptext(cv, x + 14 * s, y + 54 * s, u"Hide drops up to and including the rarity you click", 1.0f * s, 200, 200, 200);
    /* column headings and rows */
    for (int c = 0; c < 6; c++) { float cx, cy, cwid, chei; pn_cell(0, c, &cx, &cy, &cwid, &chei); pcentre(cv, cx, y + 76 * s, cwid, 18 * s, W_RAR[c], 0.9f * s, (u32)(RC[c][0] * 255), (u32)(RC[c][1] * 255), (u32)(RC[c][2] * 255)); }
    for (int r = 0; r < NCAT; r++) {
        float cx, cy, cwid, chei; pn_cell(r, 0, &cx, &cy, &cwid, &chei);
        if (r & 1) ptile(cv, x + 8 * s, cy - 1.5f * s, w - 16 * s, chei + 3 * s, 1, 1, 1, 0.04f);
        ptext(cv, x + 16 * s, cy + 1 * s, W_NAME[r], 1.0f * s, 255, 255, 255);
        for (int c = 0; c < 6; c++) {
            pn_cell(r, c, &cx, &cy, &cwid, &chei);
            int cut = st.cut[r], sel = cut == c, hid = c >= 1 && c <= cut, hot = inside((float)pn.mx, (float)pn.my, cx, cy, cwid, chei);
            float cr = RC[c][0], cg = RC[c][1], cb = RC[c][2];
            if (c == 0 && sel) ptile(cv, cx, cy, cwid, chei, 0.12f, 0.45f, 0.22f, 0.95f);
            else if (hid) ptile(cv, cx, cy, cwid, chei, hot ? 0.45f : 0.36f, 0.10f, 0.10f, 0.95f);
            else ptile(cv, cx, cy, cwid, chei, hot ? 0.20f : 0.09f, hot ? 0.28f : 0.13f, hot ? 0.38f : 0.19f, 0.9f);
            if (sel) { float t = 1.5f * s; ptile(cv, cx, cy, cwid, t, cr, cg, cb, 1); ptile(cv, cx, cy + chei - t, cwid, t, cr, cg, cb, 1); ptile(cv, cx, cy, t, chei, cr, cg, cb, 1); ptile(cv, cx + cwid - t, cy, t, chei, cr, cg, cb, 1); }
            if (c == 0 && sel) pcentre(cv, cx, cy, cwid, chei, u"SHOW ALL", 0.85f * s, 255, 255, 255);
            else if (hid) pcentre(cv, cx, cy, cwid, chei, u"HIDE", 0.85f * s, 255, 190, 190);
            else { float d = 6 * s; ptile(cv, cx + (cwid - d) * 0.5f, cy + (chei - d) * 0.5f, d, d, cr, cg, cb, hot ? 1.0f : 0.55f); }
        }
    }
    ptext(cv, x + 14 * s, y + h - 62 * s, u"Omega, Unique and Uru-Forged always show. Changes also apply to drops already", 0.9f * s, 170, 170, 170);
    ptext(cv, x + 14 * s, y + h - 42 * s, u"on the ground, and are saved in loot_filter.txt right away.", 0.9f * s, 170, 170, 170);
    ptext(cv, x + 14 * s, y + h - 22 * s, u"Drag the title bar to move this window. Type /lootfilter again to close it.", 0.9f * s, 170, 170, 170);
    *(u8 **)(cv + 0x60) = sfont; *(u32 *)(cv + 0x88) = saved; *(float *)(cv + 0x78) = sx; *(float *)(cv + 0x7c) = sy;
    if (!pn.logged && pn.frames > 5) { pn.logged = 1; plog("first panel drawn"); plog_write(); }
}

static void plog_num(const char *tag, int v) {
    char b[16]; int n = 0, neg = v < 0; unsigned u = neg ? (unsigned)-v : (unsigned)v;
    do { b[n++] = (char)('0' + u % 10); u /= 10; } while (u && n < 12);
    if (neg) b[n++] = '-';
    while (*tag && pn.loglen < (int)sizeof pn.log - 20) pn.log[pn.loglen++] = *tag++;
    while (n && pn.loglen < (int)sizeof pn.log - 4) pn.log[pn.loglen++] = b[--n];
    pn.log[pn.loglen++] = ' '; pn.log[pn.loglen] = 0;
}
/* clicks on the panel never reach the game */
static void pn_message(MSG *m) {
    u32 id = m->message;
    if (id == 0x201 && pn.open && pn.dn < 12) {      /* diagnostics: where the click landed against the panel rectangle */
        pn.dn++;
        plog_num("click mx=", (short)(m->lParam & 0xffff)); plog_num("my=", (short)((m->lParam >> 16) & 0xffff));
        plog_num("rect x=", (int)pn.rx); plog_num("y=", (int)pn.ry); plog_num("w=", (int)pn.rw); plog_num("h=", (int)pn.rh);
        plog_num("canvas=", pn.dcw); plog_num("x", pn.dch); plog_num("rect_ok=", pn.rect_ok); plog("");
        plog_write();
    }
#if HAS_API
    if (id == 0x20a && pn.open && pn.rect_ok && pn.view == 1 && inside((float)pn.mx, (float)pn.my, pn.rx, pn.ry, pn.rw, pn.rh)) {   /* mouse wheel: next / previous page of stats */
        int dl = (short)(m->wParam >> 16), np = pn_pages();
        if (np > 1) pn.spage = dl < 0 ? (pn.spage + 1) % np : (pn.spage + np - 1) % np;
        m->message = 0; return;
    }
    if (id == 0x20a && pn.open && pn.rect_ok && pn.view == 2 && inside((float)pn.mx, (float)pn.my, pn.rx, pn.ry, pn.rw, pn.rh)) {   /* mouse wheel: next / previous page of items */
        pk_build();
        int dl = (short)(m->wParam >> 16), np = pk_pages();
        if (np > 1) pn.ppage = dl < 0 ? (pn.ppage + 1) % np : (pn.ppage + np - 1) % np;
        m->message = 0; return;
    }
    if (id == 0x20a && pn.open && pn.rect_ok && pn.view == 4 && inside((float)pn.mx, (float)pn.my, pn.rx, pn.ry, pn.rw, pn.rh)) {   /* mouse wheel: next / previous page of the Other list */
        ot_build();
        int dl = (short)(m->wParam >> 16), np = ot_pages();
        if (np > 1) pn.ppage = dl < 0 ? (pn.ppage + 1) % np : (pn.ppage + np - 1) % np;
        m->message = 0; return;
    }
    if (id == 0x20a && pn.open && pn.rect_ok && pn.view == 5 && inside((float)pn.mx, (float)pn.my, pn.rx, pn.ry, pn.rw, pn.rh)) {   /* mouse wheel: next / previous page of commands */
        cm_build();
        int dl = (short)(m->wParam >> 16), np = cm_pages();
        if (np > 1) pn.ppage = dl < 0 ? (pn.ppage + 1) % np : (pn.ppage + np - 1) % np;
        m->message = 0; return;
    }
    /* hold-to-show key: shows the loot the filter hides while it is down. Not swallowed, so typing the letter in chat still works */
    if (id == 0x8 || (id == 0x1c && !m->wParam)) { if (st.hold) { st.hold = 0; st.refresh = 1; } st.holdwait = 0; }
    if ((id == 0x100 || id == 0x101) && !FOFF(F_LOOT)) {
        if (!st.hkok) hk_load();
        u32 vk = (u32)m->wParam;
        if (st.holdwait && id == 0x100) {
            if (vk == 0x1b) st.holdwait = 0; else if (hk_ok(vk)) { st.holdkey = vk; st.holdwait = 0; hk_save(); } 
            m->message = 0; return;
        }
        if (vk == st.holdkey && !(pn.open && pn.sfocus)) {
            if (id == 0x100 && !(m->lParam & (1 << 30))) { if (!st.hold) { st.hold = 1; st.refresh = 1; } }
            else if (id == 0x101) { if (st.hold) { st.hold = 0; st.refresh = 1; } }
        }
    }
    /* F6 opens and closes the command list (a key press only, not auto-repeat) */
    if (id == 0x100 && m->wParam == 0x75 && !(m->lParam & (1 << 30))) {
        if (pn.open && pn.view == 5) { pn.open = 0; pn.sfocus = 0; }
        else { if (!pn.open) { pn.drag = -1; pn.swallow = 0; } pn.open = 1; pn.view = 5; pn.slen = 0; pn.stext[0] = 0; pn.ppage = 0; pn.sfocus = 0; }
        m->message = 0; return;
    }
    /* the search box has the keyboard: letters, digits, space, - . ' are typed; Backspace deletes; Esc / Enter leave. Nothing typed here reaches the game */
    if ((id == 0x100 || id == 0x101 || id == 0x102) && pn.open && (pn.view == 2 || pn.view == 4 || pn.view == 5) && pn.sfocus) {
        if (id == 0x100) {
            u32 vk = (u32)m->wParam; char ch = 0;
            if (vk == 0x1b || vk == 0x0d) pn.sfocus = 0;
            else if (vk == 0x08) { if (pn.slen) pn.slen--; pn.stext[pn.slen] = 0; pn.ppage = 0; }
            else if (vk >= 'A' && vk <= 'Z') ch = (char)(vk + 32);
            else if (vk >= '0' && vk <= '9') ch = (char)vk;
            else if (vk >= 0x60 && vk <= 0x69) ch = (char)('0' + (vk - 0x60));
            else if (vk == 0x20) ch = ' ';
            else if (vk == 0xbd || vk == 0x6d) ch = '-';
            else if (vk == 0xbe || vk == 0x6e) ch = '.';
            else if (vk == 0xde) ch = '\'';
            if (ch && pn.slen < 30) { pn.stext[pn.slen++] = ch; pn.stext[pn.slen] = 0; pn.ppage = 0; }
        }
        m->message = 0; return;
    }
#endif
    if (id < 0x200 || id > 0x203) return;
    float mx = (float)(short)(m->lParam & 0xffff), my = (float)(short)((m->lParam >> 16) & 0xffff);
    pn.mx = (int)mx; pn.my = (int)my;
    if (!pn.open || !pn.rect_ok) return;
    float s = pn.s;
    int in = inside(mx, my, pn.rx, pn.ry, pn.rw, pn.rh);
    if (id == 0x200) {                                          /* move */
        if (pn.drag >= 0) {
            if (!(m->wParam & 1)) { pn.drag = -1; return; }
            pn.ox = pn.gx + ((int)mx - pn.ox0); pn.oy = pn.gy + ((int)my - pn.oy0);
        }
        return;
    }
    if (id == 0x201 || id == 0x203) {                          /* left button down */
        if (!in) return;
        pn.swallow = 1;
        float bx, by, bw, bh;
        pn_close_rect(&bx, &by, &bw, &bh);
        if (inside(mx, my, bx, by, bw, bh)) { pn.open = 0; pn.sfocus = 0; m->message = 0; return; }
        pn_toggle_rect(&bx, &by, &bw, &bh);
        if (inside(mx, my, bx, by, bw, bh)) { st.enabled = !st.enabled; st.peek = 0; save_settings(); m->message = 0; return; }
        pn_hold_rect(&bx, &by, &bw, &bh);
        if (inside(mx, my, bx, by, bw, bh)) { if (st.enabled) st.holdwait = !st.holdwait; m->message = 0; return; }
        pn_peek_rect(&bx, &by, &bw, &bh);
        if (inside(mx, my, bx, by, bw, bh)) { if (st.enabled) { st.peek = !st.peek; st.refresh = 1; } m->message = 0; return; }
#if HAS_API
        for (int t = 0; t < NTAB; t++) { pn_tab_rect(t, &bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { if (pn.view != t) { pn.slen = 0; pn.stext[0] = 0; pn.ppage = 0; } pn.view = t; pn.sfocus = 0; if (t == 3) hero_scan(); m->message = 0; return; } }
        if (pn.view == 3) {
            for (int i = 0; i < 4; i++) {
                if (i == 3 && !(st.hid > 0 && st.custom)) continue;
                pn_hbtn_rect(i, &bx, &by, &bw, &bh); if (!inside(mx, my, bx, by, bw, bh)) continue;
                if (i == 0) { for (int t = 0; t <= (int)hero_n; t++) st.htick[t >> 5] |= 1u << (t & 31); }
                else if (i == 1) { for (int k = 0; k < 3; k++) st.htick[k] = 0; }
                else if (i == 2) { if (!htick_count()) pn_note(2, 0); else { int n = copy_to_ticked(); for (int k = 0; k < 3; k++) st.htick[k] = 0; pn_note(1, n); } }
                else { hero_unset(); pn_note(3, 0); }
                m->message = 0; return;
            }
            for (int t = 0; t <= (int)hero_n && t < HROWS * HCOLS; t++) {
                pn_hero_rect(t, &bx, &by, &bw, &bh);
                if (inside(mx, my, bx, by, bw, bh)) { if (!(t > 0 && t == st.hid)) st.htick[t >> 5] ^= 1u << (t & 31); m->message = 0; return; }
            }
            if (my < pn.ry + 40 * s) { pn.drag = 1; pn.gx = pn.ox; pn.gy = pn.oy; pn.ox0 = (int)mx; pn.oy0 = (int)my; }
            m->message = 0; return;
        }
        if (pn.view == 5) {
            pn.sfocus = 0;
            cm_build();
            if (pn.cgrp == 0) for (int r = 0; r < CROWS; r++) {
                int j = cm_at(r); if (j < 0) break;
                pn_crun_rect(r, &bx, &by, &bw, &bh); if (!inside(mx, my, bx, by, bw, bh)) continue;
                int stt = cm_state(j);
                if (stt != 1) {
                    if (cmd_ask[j] && stt != 2) { pn.crun = j + 1; pn.crun_t = pn.frames; pn.cask = 1; }
                    else if (run_command(cmd_use[j])) { pn.crun = j + 1; pn.crun_t = pn.frames; pn.cask = 0; }
                }
                m->message = 0; return;
            }
            pn.crun = 0;
            for (int i = 0; i < 5; i++) { pn_ogrp_rect(i, &bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.cgrp = i; pn.ppage = 0; m->message = 0; return; } }
            pn_osearch_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.sfocus = 1; m->message = 0; return; }
            if (cm_pages() > 1) {
                pn_oprev_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ppage = (pn.ppage + cm_pages() - 1) % cm_pages(); m->message = 0; return; }
                pn_onext_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ppage = (pn.ppage + 1) % cm_pages(); m->message = 0; return; }
            }
            if (my < pn.ry + 40 * s) { pn.drag = 1; pn.gx = pn.ox; pn.gy = pn.oy; pn.ox0 = (int)mx; pn.oy0 = (int)my; }
            m->message = 0; return;
        }
        if (pn.view == 4) {
            pn.sfocus = 0;                                      /* a click anywhere but the search box leaves it */
            ot_build();
            for (int i = 0; i < (int)other_gn && i < 13; i++) { pn_ogrp_rect(i, &bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ogrp = i; pn.ppage = 0; m->message = 0; return; } }
            pn_osearch_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.sfocus = 1; m->message = 0; return; }
            for (int k = 0; k < 2; k++) {                       /* Factions / Danger Room switches */
                if (k) pn_xdr_rect(&bx, &by, &bw, &bh); else pn_xfac_rect(&bx, &by, &bw, &bh);
                if (inside(mx, my, bx, by, bw, bh)) { if (k) st.xdr = !st.xdr; else st.xfac = !st.xfac; save_settings(); m->message = 0; return; }
            }
            for (int k = 0; k < 2; k++) {                       /* "Hide all" / "Show all": every row in the list (the group, or what the search matches) */
                if (k) pn_oshow_rect(&bx, &by, &bw, &bh); else pn_ohide_rect(&bx, &by, &bw, &bh);
                if (inside(mx, my, bx, by, bw, bh)) { for (int q = 0; q < pn.pln; q++) oth_set(pn.pl[q], !k); save_settings(); m->message = 0; return; }
            }
            for (int r = 0; r < OROWS; r++) {
                int j = ot_at(r); if (j < 0) continue;
                pn_orow_rect(r, &bx, &by, &bw, &bh);
                if (inside(mx, my, bx, by, bw, bh)) { oth_set(j, !oth_on(j)); save_settings(); m->message = 0; return; }
            }
            if (ot_pages() > 1) {
                pn_oprev_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ppage = (pn.ppage + ot_pages() - 1) % ot_pages(); m->message = 0; return; }
                pn_onext_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ppage = (pn.ppage + 1) % ot_pages(); m->message = 0; return; }
            }
            if (my < pn.ry + 40 * s) { pn.drag = 1; pn.gx = pn.ox; pn.gy = pn.oy; pn.ox0 = (int)mx; pn.oy0 = (int)my; }
            m->message = 0; return;
        }
        if (pn.view == 2) {
            int was = pn.sfocus; pn.sfocus = 0;                 /* a click anywhere but the search box leaves it */
            pk_build();
            for (int i = 0; i < 3; i++) { pn_ptype_rect(i, &bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ptype = i; pn.ppage = 0; m->message = 0; return; } }
            pn_search_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.sfocus = 1; (void)was; m->message = 0; return; }
            pn_pclear_rect(&bx, &by, &bw, &bh);
            if (inside(mx, my, bx, by, bw, bh)) {
                for (int i = pick_start[pn.ptype]; i < pick_start[pn.ptype + 1]; i++) { st.pick[i >> 5] &= ~(1u << (i & 31)); st.pcos[i >> 5] &= ~(1u << (i & 31)); }
                pick_recalc(); save_settings(); m->message = 0; return;
            }
            for (int c = 0; c < PCOLS; c++) for (int r = 0; r < PROWS; r++) {
                int j = pk_at(c, r); if (j < 0) continue;
                if ((pick_flags[j] & 1) && pick_on(j)) {
                    pn_pmode_rect(c, r, &bx, &by, &bw, &bh);
                    if (inside(mx, my, bx, by, bw, bh)) { st.pcos[j >> 5] ^= 1u << (j & 31); save_settings(); m->message = 0; return; }
                }
                pn_pick_rect(c, r, &bx, &by, &bw, &bh);
                if (inside(mx, my, bx, by, bw, bh)) { pk_toggle(j); m->message = 0; return; }
            }
            if (pk_pages() > 1) {
                pn_prev_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ppage = (pn.ppage + pk_pages() - 1) % pk_pages(); m->message = 0; return; }
                pn_next_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.ppage = (pn.ppage + 1) % pk_pages(); m->message = 0; return; }
            }
            if (my < pn.ry + 40 * s) { pn.drag = 1; pn.gx = pn.ox; pn.gy = pn.oy; pn.ox0 = (int)mx; pn.oy0 = (int)my; }
            m->message = 0; return;
        }
        if (pn.view == 1) {
            int cs = pn.scat;
            pn_mode_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { st.smode[cs] ^= 1; save_settings(); m->message = 0; return; }
            pn_clear_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { for (int k = 0; k < 8; k++) st.need[cs][k] = 0; st.sattr[cs] = 0; recalc(); save_settings(); m->message = 0; return; }
            for (int i = 0; i < NSC; i++) { pn_catb_rect(i, &bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.scat = SCAT[i]; pn.spage = 0; m->message = 0; return; } }
            if (pn_has_attr()) for (int k = 0; k < 6; k++) {
                pn_attr_rect(k, &bx, &by, &bw, &bh);
                if (inside(mx, my, bx, by, bw, bh)) {
                    st.sattr[cs] ^= (u8)(1 << k);
                    if (st.sattr[cs]) st.need[cs][attr_fam >> 5] |= 1u << (attr_fam & 31);        /* picking an attribute means Attributes is required */
                    recalc(); save_settings(); m->message = 0; return;
                }
            }
            for (int c = 0; c < SCOLS; c++) for (int r = 0; r < SROWS; r++) {
                int j = pn_stat_at(c, r); if (j < 0) continue;
                pn_stat_rect(c, r, &bx, &by, &bw, &bh);
                if (inside(mx, my, bx, by, bw, bh)) { pn_stat_toggle(j); m->message = 0; return; }
            }
            if (pn_pages() > 1) {
                pn_sprev_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.spage = (pn.spage + pn_pages() - 1) % pn_pages(); m->message = 0; return; }
                pn_snext_rect(&bx, &by, &bw, &bh); if (inside(mx, my, bx, by, bw, bh)) { pn.spage = (pn.spage + 1) % pn_pages(); m->message = 0; return; }
            }
            if (my < pn.ry + 40 * s) { pn.drag = 1; pn.gx = pn.ox; pn.gy = pn.oy; pn.ox0 = (int)mx; pn.oy0 = (int)my; }
            m->message = 0; return;
        }
#endif
        for (int r = 0; r < NCAT; r++) for (int c = 0; c < 7; c++) {
            if (c == 6 && !cat_omega(r)) continue;
            pn_cell(r, c, &bx, &by, &bw, &bh);
            if (inside(mx, my, bx, by, bw, bh)) { if (r != 9) { st.cut[r] = (u8)c; save_settings(); } m->message = 0; return; }
        }
        if (my < pn.ry + 40 * s) { pn.drag = 1; pn.gx = pn.ox; pn.gy = pn.oy; pn.ox0 = (int)mx; pn.oy0 = (int)my; }
        m->message = 0; return;
    }
    if (pn.drag >= 0) pn.drag = -1;                              /* left button up */
    if (pn.swallow) { pn.swallow = 0; m->message = 0; }
}

/* ---- hooks ---- */
int G_cw, G_ch;   /* canvas size in pixels (the mouse arrives in window pixels; Jarvis scales it to this) */
MS void loot_render(u8 *obj, u8 *canvas) {
#if HAS_PR
    ((fVirt)prev_render)(obj, canvas);
#else
    { void **vt = *(void ***)obj; ((fVirt)vt[0x2d8 / 8])(obj, canvas); }
#endif
    { float cw0 = *(float *)(canvas + 0x70), ch0 = *(float *)(canvas + 0x74);
      if (cw0 >= 320 && ch0 >= 240 && cw0 < 20000 && ch0 < 20000) { G_cw = (int)cw0; G_ch = (int)ch0; } }
#ifndef TRIVIAL
    if (!FOFF(F_LOOT)) pn_draw(canvas);
#endif
}
MS int loot_peek(MSG *m, void *hwnd, u32 lo, u32 hi, u32 remove) {
#if HAS_PP
    int r = ((fPeek)prev_peek)(m, hwnd, lo, hi, remove);
#else
    int r = ((fPeek)imp_PeekMessageW)(m, hwnd, lo, hi, remove);
#endif
    if (r && (remove & 1) && m->message && !FOFF(F_LOOT)) pn_message(m);
    if (!r && st.refresh) { st.refresh = 0; if (!FOFF(F_LOOT)) loot_refresh(); }     /* between frames, on the game's own thread */
    return r;
}
