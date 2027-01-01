/* Movable HUD panels: /ui unlock, drag, /ui lock, /ui reset. From the MHO Master Patch (Mekanation/mhomasterpatcher), built into Jarvis. */
#include <intrin.h>
#define MS
#define H
#include "feat.h"
#include "../UniText.h"
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef u16 wc;
typedef struct { const wc *data; int num, max; } FStr;
typedef struct { u8 type; u8 pad[3]; u32 b; float n; int i; FStr s; } ASVal;
typedef struct { ASVal *data; int num, max; } ASArr;
typedef struct { void *hwnd; u32 message; u32 pad; u64 wParam; long long lParam; u32 time; int ptx, pty, extra; } MSG;
#define NP 192
#define KL 64
#define NC 8192
#define NT 100     /* Flash text fields: 0-3 + 71-99 meter (see dps_draw), 4 history header, 5-14 history rows, 15 breakdown title, 16-20 breakdown column heads, 21+5*row+col breakdown cells */
#define NL 190      /* extra Flash text fields for the /lootfilter panel (names lootT00..), drawn through the lx_* calls */
#define NB 64      /* Flash text fields for the /ui unlock box labels (boxT00..) */
#define NBR 420    /* rectangles in the unlock overlay */
#define NTA (NT + NL + NB)
#define NPL 40      /* players kept in the nearby-players list of the damage meter */
#define NSK 24     /* skills kept per fight (the last slot folds the rest into "Other skills") */
struct sk { char name[32]; u32 hits, crits, brutals, pad; long long dmg; double sdmg; };   /* dmg: as shown on screen; sdmg: with the server's factor (fractions kept) */
struct hent { long long dmg, ms, sdmg; int n, pad; struct sk sk[NSK]; };
struct panel { u8 *obj, *cls; int idx; char key[KL]; float basex, basey, lastx, lasty; int applied, layout; int chain, bshown; float gpx, gpy, gsx, gsy, bxx, bxy, bxw, bxh; };
struct brect { float x, y, w, h, thick; u32 col; int alpha; };   /* unlock overlay: thick > 0 is an outline, otherwise a fill */
struct lay { char key[KL]; float dx, dy; };
typedef struct { u64 lead[2]; void *oi; u32 type, pad; union { u64 u; double d; const char *s; } v; u64 aux; } GV;   /* a Scaleform Value (0x30 bytes) */
struct dps {
    int lay_size, rsz, rzx; float zoom, rz0;
    int fl_on, fl_ready, fl_fail, fl_calx, fl_caly, fl_mx, fl_my, fl_fresh, fl_hasx, fl_hasy, fl_ax, fl_ay, fl_vis, fl_pidx, fl_nmake, fl_scan, fl_logged, fl_logged2, fl_fc, fl_bgok, fl_geomlog, fl_blog, fl_gbase, fl_pmx, fl_pmy, fl_oset, fl_still, fl_seen;
    float fl_kx, fl_ky, fl_ox, fl_oy, fl_axm, fl_aym;
    u8 *fl_parent, *fl_pcls; char fl_face[28]; char fl_last[NTA][256]; GV fl_tf[4], fl_bg; float fl_cw, fl_ch; double fl_gbx, fl_gby, fl_gsx, fl_gsy; float fl_lx[NTA], fl_ly[NTA], fl_lw[NTA]; int lx_vis, lx_bgok; unsigned lx_key[2]; int bx_vis, bx_bgok, bx_tick, nbr; unsigned bx_key; struct brect br[NBR];
    struct hent hist[10]; int nhist, hover; float hlx, hly, hlw, hlh; char hbuf[24576];
    struct sk tab[NSK], pend[NSK]; int ntab, npend, pend_ok, pin, hrow, bd_on; volatile int lk; float bdx, bdy, bdw, bdh, lrow0, lrowh;
    int ncalls, init, on, drag, swallow, frames, assets_tried, logged, rect_ok, active, has_last, lay_pos, lay_on, grabx, graby, loglen;
    u8 *meter, *seen, *font, *font2, *tex;
    long long freq, t0, tlast, lastraw, cur, base, fcur, fdur;
    /* server damage: the factor the server sends per hit (applied / shown), kept per target */
    int srv, lay_mode, fseen, fpos, split_req, pad_s0; double sacc, sbase, spend; long long cacc, sk_tlast, scur, sfcur, split_before, split_t, split_now; float mbx, mby, mbw, pad_s2;
    struct fent { u64 id; float f, pad; } fmap[64];
    int att; float atx, aty;                                          /* under the bar at the top left (dpsbar.c), in the units of the 1280x720 movie */
    float rx, ry, rw, rh, bx, by, bw, bh, startdx, startdy, hx, hy, hs;
    int cmp, ui_mode, ui_n, ui_btn; unsigned bg_key, br_key; long long ui_t, ui_dmg, ui_dps, ui_secs, ui_sum; float hh, cbx, cbw; struct sk ui_sk[10];
    int view; float vbx, vbw; struct sk pl[NPL]; char pl_mine[32]; u64 plid[NPL]; int npl, ui_me, ui_rank[10]; long long pl_t0, pl_tlast, pl_dmg; double pl_sdmg;   /* view 1: damage of every player nearby, by the entity id of the hero they play */
    /* what the meter window shows: refreshed a few times a second */
    char log[6144];
};
#define HP_N 8
#define HP_NEG 400
struct hpt { u8 *obj, *cls; int idx, shown, lsz, pad; double lc, lm; float lx, ly, lw, pad2; };
struct hpc { int tick, npos, nneg, nlog, nlog2, loglen, nlog3, pad; u8 *pos[4], *neg[HP_NEG]; struct hpt t[HP_N]; char log[2048]; };
struct state {
    int loaded, unlocked, drag, ticks;
    int cur_init, lay_cur, lay_ccol, lay_cshp;
    int grabx, graby; float startdx, startdy;
    int np, nlay, since, scanned, gfxcls, ncls;
    u8 *chatfix; int chatidx;
    struct cls { u8 *cls; int kind; } cache[NC]; struct panel p[NP]; struct lay lay[NP];
    u16 path[300]; char file[16384]; char msg[512]; wc wbuf[300];
    struct dps d;
    struct hpc h;
};
/* Jarvis shim: the game's functions and globals are resolved from the image base at run time. */
struct state st;
u8 *MHO_BASE;
volatile unsigned MHO_OFF;
float G_ui[6];   /* [2],[3]: the UI scale as the game applies it (Jarvis sets them), [5]: mouse cursor size set with /cursor (0 = follow the UI) */
unsigned G_cursor[2];   /* [0]: mouse cursor color, 0x1000000 | rrggbb (0 = the game's), [1]: its shape, see cur_shapes (0 = the game's) */
#define gobj_data (*(u8 ***)(MHO_BASE + 0x2c23b88))
#define gobj_num (*(int *)(MHO_BASE + 0x2c23b90))
#define get_path_name ((FStr *(*)(u8 *, FStr *, u8 *))(MHO_BASE + 0x79c930))
#define gfx_get_position ((int (*)(u8 *, float *, float *))(MHO_BASE + 0x126d8c0))
#define gfx_set_position ((void (*)(u8 *, float, float))(MHO_BASE + 0x127e340))
#define gfx_get_float ((float (*)(u8 *, const FStr *))(MHO_BASE + 0x126cdd0))
#define gfx_get_bool ((int (*)(u8 *, const FStr *))(MHO_BASE + 0x126b460))
#define gfx_invoke ((ASVal *(*)(u8 *, ASVal *, const FStr *, const ASArr *))(MHO_BASE + 0x12764b0))
#define gfx_get_string ((FStr *(*)(u8 *, FStr *, const FStr *))(MHO_BASE + 0x126e5a0))
#define app_free ((void (*)(void *))(MHO_BASE + 0x720f60))
#define str_assign ((void *(*)(void *, const char *, u64))(MHO_BASE + 0x595960))
#define canvas_tile (MHO_BASE + 0x0ebb4f0)
#define canvas_print (MHO_BASE + 0x0ecb4c0)
#define canvas_color (MHO_BASE + 0x0ec8d90)
u8 *orig_update;   /* set by the hook installer: the game's own DamageMeter update, and power result handler */
u8 *orig_pr;
void *imp_QueryPerformanceCounter, *imp_QueryPerformanceFrequency;
void *imp_PeekMessageW, *imp_CreateFileW, *imp_ReadFile, *imp_WriteFile, *imp_CloseHandle, *imp_GetModuleFileNameW;
const u8 *skill_blob;
typedef MS int (*fPeek)(MSG *, void *, u32, u32, u32);
typedef MS void *(*fCreate)(const wc *, u32, u32, void *, u32, u32, void *);
typedef MS int (*fIO)(void *, void *, u32, u32 *, void *);
typedef MS int (*fClose)(void *);
typedef MS u32 (*fMod)(void *, wc *, u32);
#define STR(v, s) static const wc v##_w[] = u##s; FStr v = { v##_w, sizeof(v##_w) / 2, sizeof(v##_w) / 2 }

static char low(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int same(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static void copy(char *d, const char *s, int n) { int i = 0; while (i < n - 1 && s[i]) d[i] = s[i], i++; d[i] = 0; }
static char *put(char *d, const char *s) { while (*s) *d++ = *s++; return d; }
static char *putn(char *d, float f) {
    long v = (long)(f < 0 ? f - 0.5f : f + 0.5f); char t[24]; int n = 0;
    if (v < 0) *d++ = '-', v = -v;
    do t[n++] = '0' + v % 10, v /= 10; while (v);
    while (n) *d++ = t[--n];
    return d;
}


/* ---- files in Plugins/Tahiti (imp_GetModuleFileNameW is DataFileName in MasterUI.cpp, which gives that folder instead of the exe's) ---- */
static int file_path(const char *name) {
    u32 n = ((fMod)imp_GetModuleFileNameW)(0, st.path, 260);
    if (!n || n >= 260) return 0;
    while (n && st.path[n - 1] != '\\') n--;
    while (*name) st.path[n++] = *name++;
    st.path[n] = 0; return 1;
}
static int write_file(const char *name, const char *data, u32 len) {
    if (!file_path(name)) return 0;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x40000000u, 0, 0, 2, 0x80, 0);
    if (h == (void *)-1) return 0;
    u32 done = 0; int ok = ((fIO)imp_WriteFile)(h, (void *)data, len, &done, 0); ((fClose)imp_CloseHandle)(h);
    return ok && done == len;
}
static int parse_int(const char **p, int *out) {
    const char *s = *p; while (*s == ' ' || *s == '\t') s++;
    int neg = *s == '-'; if (neg) s++;
    if (*s < '0' || *s > '9') return 0;
    int v = 0; while (*s >= '0' && *s <= '9') { if (v < 100000) v = v * 10 + (*s - '0'); s++; }
    *out = neg ? -v : v; *p = s; return 1;
}
static void load_layout(void) {
    if (st.loaded) return;
    st.loaded = 1; st.drag = -1;
    if (!file_path("ui_layout.txt")) return;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x80000000u, 1, 0, 3, 0x80, 0);
    if (h == (void *)-1) return;
    u32 got = 0; ((fIO)imp_ReadFile)(h, st.file, sizeof st.file - 1, &got, 0); ((fClose)imp_CloseHandle)(h);
    st.file[got < sizeof st.file ? got : 0] = 0;
    const char *p = st.file;
    while (*p) {
        char key[KL]; int n = 0, dx, dy;
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '#') {
            while (*p > ' ' && n < KL - 1) key[n++] = *p++;
            key[n] = 0;
            if (n && parse_int(&p, &dx) && parse_int(&p, &dy) && st.nlay < NP) {
                copy(st.lay[st.nlay].key, key, KL); st.lay[st.nlay].dx = dx; st.lay[st.nlay].dy = dy; st.nlay++;
            }
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
}
static int save_layout(void) {
    char *d = put(st.file, "# Moved UI panels: name, x offset, y offset. Use /ui unlock in game, or /ui reset.\r\n");
    for (int i = 0; i < st.nlay; i++) {
        if (st.lay[i].dx == 0 && st.lay[i].dy == 0) continue;
        d = put(d, st.lay[i].key); *d++ = ' '; d = putn(d, st.lay[i].dx); *d++ = ' '; d = putn(d, st.lay[i].dy); d = put(d, "\r\n");
    }
    return write_file("ui_layout.txt", st.file, (u32)(d - st.file));
}
static int layout_for(const char *key) {
    for (int i = 0; i < st.nlay; i++) if (same(st.lay[i].key, key)) return i;
    if (st.nlay >= NP) return -1;
    copy(st.lay[st.nlay].key, key, KL); st.lay[st.nlay].dx = st.lay[st.nlay].dy = 0;
    return st.nlay++;
}

/* ---- panel tracking ---- */
static int gfx_ok(u8 *o) { return (*(u32 *)(o + 0x78) & 0x8f) == 0x0a; }     /* holds a display object */
static int alive(const struct panel *p) {
    return p->idx < gobj_num && gobj_data[p->idx] == p->obj && *(u8 **)(p->obj + 0x50) == p->cls && gfx_ok(p->obj);
}
/* what a class is: 0 other, 1 a Marvel UI panel; returns 2 for other GFx classes */
static int class_kind(u8 *cls, char *key) {
    FStr s = { 0, 0, 0 };                /* engine allocates; once per class */
    get_path_name(cls, &s, 0);
    if (!s.data || s.num < 2 || s.num > 200) return 0;
    int from = 0; for (int i = 0; i < s.num - 1; i++) if (s.data[i] == '.') from = i + 1;
    int n = 0; for (int i = from; i < s.num - 1 && n < KL - 1; i++) key[n++] = (char)s.data[i];
    key[n] = 0;
    app_free((void *)s.data);
    int gfx = 0, panel = 0;
    for (int i = 0; i + 3 <= n; i++) if (low(key[i]) == 'g' && low(key[i+1]) == 'f' && low(key[i+2]) == 'x') gfx = 1;
    for (int i = 0; i + 5 <= n; i++) if (low(key[i]) == 'p' && low(key[i+1]) == 'a' && low(key[i+2]) == 'n' && low(key[i+3]) == 'e' && low(key[i+4]) == 'l') panel = 1;
    for (int i = 0; i + 5 <= n; i++) if (low(key[i]) == 's' && low(key[i+1]) == 'h' && low(key[i+2]) == 'e' && low(key[i+3]) == 'e' && low(key[i+4]) == 't') panel = 1;
    for (int i = 0; i + 7 <= n; i++) if (low(key[i]) == 'm' && low(key[i+1]) == 'i' && low(key[i+2]) == 'n' && low(key[i+3]) == 'i' && low(key[i+4]) == 'm' && low(key[i+5]) == 'a' && low(key[i+6]) == 'p') panel = 1;
    if (same(key, "Font")) return 3;
    if (same(key, "Texture2D")) return 4;
    return gfx ? (panel ? 1 : 2) : 0;
}
/* a string member of the clip, as ASCII with no spaces; keeps the end if too long */
static void text_of(u8 *o, const wc *member, int len, char *out) {
    FStr name = { member, len, len }, r = { 0, 0, 0 };
    gfx_get_string(o, &r, &name);
    int n = r.data && r.num > 1 ? r.num - 1 : 0, from = n > KL - 1 ? n - (KL - 1) : 0, k = 0;
    for (int i = from; i < n; i++) { wc c = r.data[i]; out[k++] = (c > ' ' && c < 127 && c != '#') ? (char)c : '_'; }
    out[k] = 0;
    if (r.data) app_free((void *)r.data);
}
#define TEXT(o, m, out) text_of(o, u##m, sizeof(u##m) / 2, out)
static int top_level(const char *t, char *name) {
    int n = 0; while (t[n]) n++;
    int a = n; while (a && t[a-1] != '/') a--;
    int len = n - a;
    if (!len || a < len + 10) return 0;              /* "XContainer/" must precede X */
    const char *c = "Container/";
    for (int i = 0; i < 10; i++) if (t[a - 10 + i] != c[i]) return 0;
    for (int i = 0; i < len; i++) if (t[a - 10 - len + i] != t[a + i]) return 0;
    copy(name, t + a, KL); return 1;
}
static struct cls *lookup(u8 *cls) {
    u32 h = (u32)(((u64)cls >> 4) * 2654435761u) & (NC - 1);
    for (int k = 0; k < NC; k++, h = (h + 1) & (NC - 1)) {
        if (st.cache[h].cls == cls) return &st.cache[h];
        if (!st.cache[h].cls) {
            if (st.ncls >= NC - 64) return 0;
            char key[KL]; st.cache[h].cls = cls; st.cache[h].kind = class_kind(cls, key); st.ncls++;
            return &st.cache[h];
        }
    }
    return 0;
}
/* Walk every engine object and track the live UI panels. */
static void scan(void) {
    st.since = 0; st.scanned = 0; st.gfxcls = 0;
    for (int i = 0, n = gobj_num; i < n; i++) {
        u8 *o = gobj_data[i];
        if (!o) continue;
        st.scanned++;
        u8 *cls = *(u8 **)(o + 0x50);
        if (!cls) continue;
        struct cls *c = lookup(cls);
        if (!c || c->kind != 1) continue;
        st.gfxcls++;
        if (!gfx_ok(o)) continue;
        int slot = -1, known = 0;
        for (int j = 0; j < st.np; j++) {
            if (st.p[j].obj == o && st.p[j].idx == i && st.p[j].cls == cls) { known = 1; break; }
            if (slot < 0 && !alive(&st.p[j])) slot = j;
        }
        if (known) continue;
        struct panel np_;
        { char t[KL]; TEXT(o, "_target", t); if (!top_level(t, np_.key)) continue; }
        int dup = 0;                      /* several engine objects can wrap one clip: move it once */
        for (int j = 0; j < st.np; j++) if (alive(&st.p[j]) && same(st.p[j].key, np_.key)) dup = 1;
        if (dup) continue;
        np_.chain = 0; np_.bshown = 0; np_.obj = o; np_.cls = cls; np_.idx = i; np_.applied = 0; np_.basex = np_.basey = np_.lastx = np_.lasty = 0;
        np_.layout = layout_for(np_.key);
        if (np_.layout < 0) continue;
        if (slot < 0) { if (st.np >= NP) continue; slot = st.np++; }
        st.p[slot] = np_;
    }
}
static int is_dps_key(const char *k);
static int any_offset(void) { if (FOFF(F_MOV)) return 0; for (int i = 0; i < st.nlay; i++) if (!is_dps_key(st.lay[i].key) && (st.lay[i].dx != 0 || st.lay[i].dy != 0)) return 1; return 0; }
static float absf(float f) { return f < 0 ? -f : f; }
/* Keep each moved panel at (where the game put it) + offset. */
static void apply(struct panel *p) {
    struct lay *l = &st.lay[p->layout];
    if (!p->applied && l->dx == 0 && l->dy == 0) return;    /* never touch unmoved panels */
    if (!alive(p)) return;
    float x, y;
    if (!gfx_get_position(p->obj, &x, &y)) return;
    if (!p->applied || absf(x - p->lastx) > 0.5f || absf(y - p->lasty) > 0.5f) { p->basex = x; p->basey = y; }
    float tx = p->basex + l->dx, ty = p->basey + l->dy;
    if (absf(x - tx) > 0.5f || absf(y - ty) > 0.5f) gfx_set_position(p->obj, tx, ty);
    p->lastx = tx; p->lasty = ty; p->applied = 1;
}
static void apply_all(void) { if (FOFF(F_MOV)) return; for (int i = 0; i < st.np; i++) apply(&st.p[i]); }

/* ---- picking ---- */
static float prop(u8 *o, const wc *name, int len) { FStr s = { name, len, len }; return gfx_get_float(o, &s); }
#define PROP(o, s) prop(o, u##s, sizeof(u##s) / 2)
static int visible(u8 *o) { STR(v, "_visible"); return gfx_get_bool(o, &v) != 0; }
static int hit(u8 *o, int shape) {
    float xs = PROP(o, "_xscale"), ys = PROP(o, "_yscale");
    float x = PROP(o, "_x") + PROP(o, "_xmouse") * xs / 100.0f;
    float y = PROP(o, "_y") + PROP(o, "_ymouse") * ys / 100.0f;
    ASVal a[3], r; for (int i = 0; i < 3; i++) { a[i].type = 2; a[i].b = 0; a[i].n = 0; a[i].i = 0; a[i].s.data = 0; a[i].s.num = a[i].s.max = 0; }
    a[0].n = x; a[1].n = y; a[2].type = 5; a[2].b = shape;
    ASArr args = { a, 3, 3 }; STR(fn, "hitTest");
    r.type = 0; r.b = 0; r.s.data = 0; r.s.num = r.s.max = 0;
    gfx_invoke(o, &r, &fn, &args);
    return r.type == 5 && (r.b & 1);
}
static int has(const char *s, const char *w) {
    for (; *s; s++) { int i = 0; while (w[i] && low(s[i]) == w[i]) i++; if (!w[i]) return 1; }
    return 0;
}
static int movable(const struct panel *p) {
    return !has(p->key, "virtual") && !has(p->key, "fullscreen") && !has(p->key, "debug") && !has(p->key, "contextmenu") &&
           !(PROP(p->obj, "_height") >= 1300.0f);
}
static int pick(void) {                /* smallest visible panel under the cursor: artwork first, then bounding box */
    for (int pass = 0; pass < 2; pass++) {
        int best = -1; float area = 0;
        for (int i = 0; i < st.np; i++) {
            struct panel *p = &st.p[i];
            if (!alive(p) || !visible(p->obj) || !movable(p)) continue;
            float a = PROP(p->obj, "_width") * PROP(p->obj, "_height");
            if (pass == 1 && a > 700000.0f) continue;
            if (!hit(p->obj, pass == 0)) continue;
            if (best < 0 || a < area) best = i, area = a;
        }
        if (best >= 0) return best;
    }
    return -1;
}
/* a panel that is hidden right now has no artwork to click: grab it by its box instead (the box is drawn by the overlay) */
static int pick_box(int mx, int my) {
    int best = -1; float area = 0;
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i];
        if (!p->bshown || !alive(p)) continue;
        if (!(mx >= p->bxx && mx < p->bxx + p->bxw && my >= p->bxy && my < p->bxy + p->bxh)) continue;
        float a = p->bxw * p->bxh;
        if (best < 0 || a < area) best = i, area = a;
    }
    return best;
}
static int arg_is(const char *a, const char *w);
#include "dps.c"
#include "hp.c"
#include "buff.c"
#include "closet.c"
#ifndef MOCK
#include "search.c"
#include "craft.c"
#include "bulk.c"
#include "favs.c"
#include "dpsbar.c"
#else
static void craft_draw(u8 *cv) { (void)cv; }
static void favs_draw(void) { }
static void bulk_draw(void) { }
static void dpsbar_draw(void) { }
static int craft_msg(MSG *m) { (void)m; return 0; }
static void search_draw(u8 *cv) { (void)cv; }
static int search_msg(MSG *m) { (void)m; return 0; }
#endif
/* ---- window messages ---- */
static float stage_per_pixel(void) { float f = G_ui[3]; return f > 0.05f && f <= 1.0f ? f : 1.0f; }
static void end_drag(void) { if (st.drag >= 0) { st.drag = -1; save_layout(); } }
static void on_message(MSG *m) {
    u32 id = m->message;
    if (id == 0x200) { st.d.fl_mx = (short)(m->lParam & 0xffff); st.d.fl_my = (short)((m->lParam >> 16) & 0xffff); st.d.fl_fresh = 1; }
    if (closet_msg(m)) return;
    if (search_msg(m)) return;
    if (craft_msg(m)) return;
    if (bf_msg(m)) return;
    if (dps_msg(m)) return;
    if (id < 0x200 || id > 0x203 || !st.unlocked) return;
    int mx = (short)(m->lParam & 0xffff), my = (short)((m->lParam >> 16) & 0xffff);
    if (id == 0x200) {                               /* move */
        if (st.drag < 0) return;
        if (!(m->wParam & 1)) { end_drag(); return; }
        struct lay *l = &st.lay[st.drag]; float f = stage_per_pixel();
        l->dx = (float)(int)(st.startdx + (mx - st.grabx) * f);
        l->dy = (float)(int)(st.startdy + (my - st.graby) * f);
        apply_all();
        return;
    }
    if (id == 0x201 || id == 0x203) {
        scan();
        int i = pick();
        if (i < 0 && st.unlocked == 2) i = pick_box(mx, my);
        if (i >= 0) {
            struct panel *p = &st.p[i];
            st.drag = p->layout; st.grabx = mx; st.graby = my;
            st.startdx = st.lay[p->layout].dx; st.startdy = st.lay[p->layout].dy;
        }
    } else end_drag();
    m->message = 0;                                  /* the game never sees left clicks while unlocked */
}
#ifndef MOCK
/* The chat panel's frame is far bigger than what it draws, so at large UI sizes it lies over the buffs and the
   action bar and takes their mouse-overs (no buff tooltip, no ability drop). Keep the chat's container at the
   lowest depth so every other panel is above it. Done once per chat clip (the game swaps it up while typing). */
static int chat_ok(void) {
    if (FOFF(F_UI)) return 1;
    if (!st.chatfix) return 0;
    for (int j = 0; j < st.np; j++) if (st.p[j].obj == st.chatfix && st.p[j].idx == st.chatidx && alive(&st.p[j])) return 1;
    st.chatfix = 0; return 0;
}
static void chat_depth(void) {
    if (FOFF(F_UI) || chat_ok()) return;
    for (int j = 0; j < st.np; j++) {
        struct panel *p = &st.p[j];
        if (!same(p->key, "ChatPanel") || !alive(p)) continue;
        GV me, par, a, r; gv_of(&me, p->obj); gv_zero(&par);
        int ok = ((fGvGet)gv_fn(me.oi, 0x20))(me.oi, (void *)me.v.u, "_parent", &par, gv_isobj(&me));
        if (ok && par.oi && gv_isobj(&par)) {
            gv_num(&a, -16383);
            fl_inv(&par, &r, "swapDepths", &a, 1);
            gv_rel(&r);
            st.chatfix = p->obj; st.chatidx = p->idx;
        }
        gv_rel(&par);
        return;
    }
}
#else
static int chat_ok(void) { return 1; }
static void chat_depth(void) { }
#endif
static void on_idle(void) {
    load_layout();
    if ((any_offset() || st.d.fl_scan || !chat_ok()) && ++st.since >= 600) { st.d.fl_scan = 0; scan(); }    /* panels are recreated on some loads */
    apply_all();
    chat_depth();
}
static int arg_is(const char *a, const char *w);
/* ---- mouse cursor size, color and shape ----
   The cursor itself is made by the UI scale code (ui-scale/uihd.c), which reads the wanted size from G_ui[5].
   Here: the saved setting ("Cursor_Size <percent> 0" in ui_layout.txt) is handed over once at start, and /cursor changes it. Color and shape are kept the same way
   ("Cursor_Color <rrr + 1> <ggg>", the two halves of rrggbb, and "Cursor_Shape <number> 0") and read from G_cursor. */
static const char *const cur_shapes[] = { "game", "arrow", "dart", "cross", "circle", "dot", "target" };   /* drawn in MasterUI.cpp, same order */
static const struct { const char *name; u32 rgb; } cur_colors[] = {
    { "red", 0xff3030 }, { "orange", 0xff8c1a }, { "yellow", 0xffe21a }, { "green", 0x35e03c }, { "cyan", 0x22e6f0 }, { "blue", 0x3c8cff },
    { "purple", 0xa65cff }, { "pink", 0xff5cc8 }, { "white", 0xffffff }, { "black", 0x202020 } };
static void cur_sync(void) {
    if (st.cur_init) return;
    st.cur_init = 1; st.lay_cur = st.lay_ccol = st.lay_cshp = -1;
    if (FOFF(F_CUR)) return;
    load_layout();
    st.lay_cur = layout_for("Cursor_Size");
    float v = st.lay_cur >= 0 ? st.lay[st.lay_cur].dx : 0;
    G_ui[5] = v >= 100.0f && v <= 400.0f ? v / 100.0f : 0;
    st.lay_ccol = layout_for("Cursor_Color"); st.lay_cshp = layout_for("Cursor_Shape");
    if (st.lay_ccol >= 0) { int hi = (int)st.lay[st.lay_ccol].dx, lo = (int)st.lay[st.lay_ccol].dy; if (hi >= 1 && hi <= 4096 && lo >= 0 && lo < 4096) G_cursor[0] = 0x1000000u | (u32)(hi - 1) << 12 | (u32)lo; }
    if (st.lay_cshp >= 0) { int k = (int)st.lay[st.lay_cshp].dx; if (k >= 1 && k < (int)(sizeof cur_shapes / sizeof cur_shapes[0])) G_cursor[1] = (u32)k; }
}
static char *cur_put(char *d, int pct) {             /* 150 -> "1.5x", 200 -> "2x", 125 -> "1.25x" */
    d = putn(d, (float)(pct / 100)); int f = pct % 100;
    if (f) { *d++ = '.'; *d++ = (char)('0' + f / 10); if (f % 10) *d++ = (char)('0' + f % 10); }
    *d++ = 'x'; return d;
}
static const char *after_word(const char *a, const char *w) {     /* what follows the word, or 0 when the text starts with another one */
    while (*w) if (low(*a++) != *w++) return 0;
    if (*a && *a != ' ') return 0;
    while (*a == ' ') a++;
    return a;
}
static int cur_color(const char *a, u32 *out) {      /* a name, "game" or #rrggbb */
    if (arg_is(a, "game") || arg_is(a, "off") || arg_is(a, "default")) { *out = 0; return 1; }
    for (int i = 0; i < (int)(sizeof cur_colors / sizeof cur_colors[0]); i++) if (arg_is(a, cur_colors[i].name)) { *out = 0x1000000u | cur_colors[i].rgb; return 1; }
    if (*a == '#') a++;
    u32 v = 0; int n = 0;
    for (; n < 7; n++, a++) { int c = low(*a), x = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (x < 0) break; v = v << 4 | (u32)x; }
    while (*a == ' ') a++;
    if (n != 6 || *a) return 0;
    *out = 0x1000000u | v; return 1;
}
static int cur_look(const char *a) {                 /* handles colors and shapes: 1 set, 0 not one of them, -1 not a known color or shape */
    const char *c = after_word(a, "color"), *s = after_word(a, "shape"); u32 v = G_cursor[0]; int shape = -1;
    if (!c) c = after_word(a, "colour");
    int reset = arg_is(a, "reset");
    if (reset) { v = 0; shape = 0; }
    else {
        const char *q = s ? s : a;
        if (!c) for (int i = s ? 0 : 1; i < (int)(sizeof cur_shapes / sizeof cur_shapes[0]); i++) if (arg_is(q, cur_shapes[i])) shape = i;
        if (shape < 0 && (s || !cur_color(c ? c : a, &v))) return c || s ? -1 : 0;
    }
    G_cursor[0] = v; if (shape >= 0) G_cursor[1] = (u32)shape;
    if (st.lay_ccol >= 0) { st.lay[st.lay_ccol].dx = v ? (float)((v >> 12 & 4095) + 1) : 0; st.lay[st.lay_ccol].dy = v ? (float)(v & 4095) : 0; }
    if (st.lay_cshp >= 0) { st.lay[st.lay_cshp].dx = (float)G_cursor[1]; st.lay[st.lay_cshp].dy = 0; }
    if (reset) { G_ui[5] = 0; if (st.lay_cur >= 0) st.lay[st.lay_cur].dx = st.lay[st.lay_cur].dy = 0; }
    return 1;
}
static char *cur_say(char *d) {                      /* "color red, shape cross" */
    d = put(d, "color "); u32 v = G_cursor[0]; const char *n = v ? 0 : "game";
    for (int i = 0; i < (int)(sizeof cur_colors / sizeof cur_colors[0]); i++) if (v == (0x1000000u | cur_colors[i].rgb)) n = cur_colors[i].name;
    if (n) d = put(d, n); else { *d++ = '#'; for (int k = 20; k >= 0; k -= 4) *d++ = "0123456789abcdef"[v >> k & 15]; }
    d = put(d, ", shape "); return put(d, cur_shapes[G_cursor[1]]);
}
static char *cur_cmd(const char *a, char *d) {       /* a: what follows "/cursor" */
    cur_sync();
    while (*a == ' ') a++;
    int look = cur_look(a);
    if (look > 0) {
        int saved = save_layout(); d = put(d, "Mouse cursor: "); d = cur_say(d);
        return put(d, saved ? ". It changes the next time the cursor changes, for example over an enemy." : ". Could not save ui_layout.txt.");
    }
    if (look < 0) return put(d, "Colors: red, orange, yellow, green, cyan, blue, purple, pink, white, black, game or #rrggbb. Shapes: arrow, dart, cross, circle, dot, target, game.");
    int pct = (int)(G_ui[5] * 100.0f + 0.5f), set = 0, ok = 1;
    if (arg_is(a, "auto")) { pct = 0; set = 1; }
    else if (*a) {                                   /* a number: 1.5, 2, 1,25 or 150% */
        int whole = 0, frac = 0, nd = 0, nf = 0; const char *q = a;
        while (*q >= '0' && *q <= '9' && nd < 4) { whole = whole * 10 + (*q - '0'); q++; nd++; }
        if (*q == '.' || *q == ',') { q++; while (*q >= '0' && *q <= '9') { if (nf < 2) { frac = frac * 10 + (*q - '0'); nf++; } q++; } }
        if (nf == 1) frac *= 10;
        int pc = *q == '%'; if (pc) q++;
        while (*q == ' ') q++;
        int v = pc || whole >= 50 ? whole : whole * 100 + frac;
        if (!nd || *q || v < 100 || v > 400) return put(d, "Use: /cursor 1.5 (size 1 to 4), /cursor auto (follow the UI size), /cursor color red, /cursor shape cross, /cursor reset.");
        pct = v; set = 1;
    }
    if (set) {
        G_ui[5] = pct ? (float)pct / 100.0f : 0;
        if (st.lay_cur >= 0) { st.lay[st.lay_cur].dx = (float)pct; st.lay[st.lay_cur].dy = 0; ok = save_layout(); } else ok = 0;
    }
    d = put(d, "Mouse cursor size: ");
    if (pct) d = cur_put(d, pct);
    else { float f = G_ui[2]; int now = (FOFF(F_UI) || !(f > 0.1f) || f > 0.99f) ? 100 : (int)(100.0f / f + 0.5f); d = put(d, "follows the UI size (now "); d = cur_put(d, now); *d++ = ')'; }
    *d++ = '.';
    if (set) d = put(d, ok ? " It changes the next time the cursor changes shape." : " It changes the next time the cursor changes shape. Could not save ui_layout.txt.");
    else { d = put(d, " Now: "); d = cur_say(d); d = put(d, ". Change it with /cursor 1.5, /cursor auto, /cursor color red, /cursor shape cross or /cursor reset."); }
    return d;
}
H MS int hk_peek(MSG *m, void *hwnd, u32 lo, u32 hi, u32 remove) {
    int r = ((fPeek)imp_PeekMessageW)(m, hwnd, lo, hi, remove);
    cur_sync();
    if (!r) on_idle();
    else if (remove & 1) { load_layout(); on_message(m); }
    return r;
}
/* ---- chat command ---- */
static const char *msg_text(const u8 *o) {
    const char *p = *(char *const *)(o + 0x50); if (p) return p;
    return *(const u64 *)(o + 0x30) >= 16 ? *(char *const *)(o + 0x18) : (const char *)(o + 0x18);
}
H MS int is_ui(const u8 *msg) {
    const char *s = msg_text(msg);
    if (!s || s[0] != '/') return 0;
    if (low(s[1]) == 'u' && low(s[2]) == 'i') return s[3] == 0 || s[3] == ' ';
    if (low(s[1]) == 'd' && low(s[2]) == 'p' && low(s[3]) == 's') return s[4] == 0 || s[4] == ' ';
    if (low(s[1]) == 'b' && low(s[2]) == 'u' && low(s[3]) == 'f' && low(s[4]) == 'f' && low(s[5]) == 's') return s[6] == 0 || s[6] == ' ';
    if (low(s[1]) == 'c' && low(s[2]) == 'l' && low(s[3]) == 'o' && low(s[4]) == 's' && low(s[5]) == 'e' && low(s[6]) == 't') return s[7] == 0 || s[7] == ' ';
    if (low(s[1]) == 'c' && low(s[2]) == 'u' && low(s[3]) == 'r' && low(s[4]) == 's' && low(s[5]) == 'o' && low(s[6]) == 'r') return s[7] == 0 || s[7] == ' ';
    return 0;
}
static int arg_is(const char *a, const char *w) {
    while (*a == ' ') a++;
    while (*w && low(*a) == *w) a++, w++;
    while (*a == ' ') a++;
    return !*w && !*a;
}
H MS u64 handle_ui(void *mgr, const u8 *msg, u8 *out, void *client) {
    load_layout();
    const char *a = msg_text(msg) + 3;
    char *d = st.msg;
    if (low(a[-2]) == 'b') {                                 /* /buffs */
        d = buff_cmd(a + 3, d);
    } else if (low(a[-2]) == 'c' && low(a[-1]) == 'l') {              /* /closet */
        d = closet_cmd(d);
    } else if (low(a[-2]) == 'c') {                                 /* /cursor */
        d = FOFF(F_CUR) ? put(d, "The bigger mouse cursor is not installed.") : cur_cmd(a + 4, d);
    } else if (low(a[-2]) == 'd' && FOFF(F_DPS)) {
        d = put(d, "The DPS meter is not installed.");
    } else if (low(a[-2]) != 'd' && FOFF(F_MOV)) {
        d = put(d, "Movable panels are not installed.");
    } else if (low(a[-2]) == 'd') {                          /* /dps */
        a++;
        struct dps *z = &st.d; if (!z->init) dps_init();
        if (arg_is(a, "") || arg_is(a, "toggle")) { z->on = !z->on; dps_save_on(); }
        else if (arg_is(a, "on")) { z->on = 1; dps_save_on(); }
        else if (arg_is(a, "off")) { z->on = 0; dps_save_on(); }
        else if (arg_is(a, "reset")) { dps_reset(); d = put(d, "DPS meter reset."); }
        else if (arg_is(a, "players") || arg_is(a, "skills")) { z->view = low(a[1]) == 'p'; z->on = 1; z->ui_t = 0; dps_save_on(); dps_save_mode(); d = put(d, z->view ? "DPS meter: damage of every player nearby." : "DPS meter: your own skills."); }
        else if (arg_is(a, "flash")) { z->fl_on = !z->fl_on; z->fl_fail = 0; z->fl_nmake = 0; dps_save_on(); d = put(d, z->fl_on ? "DPS text: game Flash text (default)." : "DPS text: canvas text. /dps flash to switch back."); }
        else if (a[0] == ' ' && low(a[1]) == 'f' && low(a[2]) == 'a' && low(a[3]) == 'c' && low(a[4]) == 'e' && a[5] == ' ' && a[6]) { copy(z->fl_face, a + 6, sizeof z->fl_face); for (int k = 0; k < 4; k++) z->fl_last[k][0] = 0; d = put(d, "DPS Flash font set."); }
        else if (a[0] == ' ' && low(a[1]) == 's' && low(a[2]) == 'i' && low(a[3]) == 'z' && low(a[4]) == 'e' && a[5] == ' ') { int v = 0; for (const char *q = a + 6; *q >= '0' && *q <= '9'; q++) v = v * 10 + (*q - '0'); z->zoom = v < 50 ? 0.5f : v > 300 ? 3.0f : v / 100.0f; dps_save_size(); d = put(d, "DPS panel size set."); }
        else if (arg_is(a, "log")) { dps_write_log(); d = put(d, "Wrote dps_log.txt."); }
        else d = put(d, "Use: /dps (toggle), /dps on, /dps off, /dps players, /dps skills, /dps reset, /dps size 100, /dps face <font>. Move it with /ui unlock.");
        if (d == st.msg) d = put(d, z->on ? "DPS meter on. /ui unlock to move it, /dps off to hide." : "DPS meter off.");
    } else if (arg_is(a, "list")) {                   /* what the scanner sees: for adding more movable panels */
        scan();
        char *w = put(st.file, "# class | _target | width x height | visible | movable\r\n"); int cnt = 0;
        u8 *seen[300]; int ns = 0;
        for (int i = 0, n = gobj_num; i < n && w < st.file + sizeof st.file - 500; i++) {
            u8 *o = gobj_data[i]; if (!o) continue;
            u8 *cls = *(u8 **)(o + 0x50); if (!cls) continue;
            struct cls *c = lookup(cls); if (!c || (c->kind != 1 && c->kind != 2)) continue;
            char cn[120]; objname(cls, cn, sizeof cn);
            if (c->kind == 2) {                       /* other GFx classes: names only, once each */
                int dup = 0; for (int k = 0; k < ns; k++) if (seen[k] == cls) dup = 1;
                if (dup || ns >= 300) continue; seen[ns++] = cls;
                w = put(w, "o "); w = put(w, cn); w = put(w, "\r\n"); continue;
            }
            if (!gfx_ok(o)) continue;
            char t[KL]; TEXT(o, "_target", t);
            w = put(w, "P "); w = put(w, cn); w = put(w, " | "); w = put(w, t); w = put(w, " | ");
            w = putn(w, PROP(o, "_width")); *w++ = 'x'; w = putn(w, PROP(o, "_height")); w = put(w, visible(o) ? " | vis" : " | hidden"); w = put(w, "\r\n"); cnt++;
        }
        write_file("ui_panels.txt", st.file, (u32)(w - st.file));
        d = put(d, "Wrote ui_panels.txt in Plugins/Tahiti.");
    } else if (arg_is(a, "unlock full")) {
        st.unlocked = 2; st.drag = -1; scan();
        d = put(d, "UI unlocked (full). Every movable panel has a box and a name (grey = hidden right now): drag any of them with the left mouse button, then type /ui lock.");
    } else if (arg_is(a, "unlock")) {
        st.unlocked = 1; st.drag = -1; scan();
        d = put(d, "UI unlocked: drag the panels you can see with the left mouse button, then type /ui lock. Use /ui unlock full to also get a box and name on panels that are hidden right now.");
    } else if (arg_is(a, "lock")) {
        st.unlocked = 0; st.drag = -1;
        d = put(d, save_layout() ? "UI locked and saved." : "UI locked. Could not save ui_layout.txt.");
    } else if (arg_is(a, "reset")) {
        for (int i = 0; i < st.nlay; i++) { if (same(st.lay[i].key, "DPS_On") || same(st.lay[i].key, "DPS_Size") || same(st.lay[i].key, "XP_On") || cur_key(st.lay[i].key)) continue; st.lay[i].dx = st.lay[i].dy = 0; }
        st.drag = -1; apply_all();
        d = put(d, save_layout() ? "UI positions reset." : "UI positions reset. Could not save ui_layout.txt.");
    } else d = put(d, "Use: /ui unlock, /ui unlock full, /ui lock, /ui reset");
    *(u16 *)(out + 8) = 0xffff; *(void **)(out + 0x50) = 0;
    str_assign(out + 0x18, st.msg, (u64)(d - st.msg));
    return 1;
}
/* the path of the cursor texture with this name (the game keeps its cursors by texture name), for MasterUI.cpp */
int cursor_name(u64 name, char *out, int n) {
    out[0] = 0;
    for (int i = 0, c = gobj_num; i < c; i++) { u8 *o = gobj_data[i]; if (o && *(u64 *)(o + 0x48) == name) return objname(o, out, n); }
    return 0;
}
