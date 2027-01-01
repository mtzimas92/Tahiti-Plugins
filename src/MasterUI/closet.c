/* ---- costume closet (the Costumes button in the hero window, or /closet): every costume of every hero the player owns ----
   Heroes on the left, the hero's costumes on the right, locked ones darkened; pick one and press Apply (or double-click it).
   The server marks a costume as unlocked (the CostumeUnlock property) once its item was in the player's hands, keeps the choice, and checks
   every request itself. The client's own function sends the request; costume 0 asks the server for the equipped item's look again.
   data/costumes.bin lists every costume, see tools/costumes.py. */
extern int G_cw, G_ch;
const u8 *costume_blob;                                                     /* 0: the closet is not available */
#ifndef MOCK
#define CL_COLS 7
#define CL_ROWS 4                                                            /* 28 places; the most costumes any hero has is 26 */
#define CL_MAX (CL_COLS * CL_ROWS)
#define CL_LIST 17                                                           /* heroes shown at a time */
#define CL_HX 292.0f                                                         /* the button inside the hero window, in the window's own units */
#define CL_HY 28.0f
#define CL_HW 92.0f
#define CL_HH 20.0f
struct clc { u64 ref, hero, name, live; char icon[56], store[72]; };
#define CL_COST ((const struct clc *)(costume_blob + 8))
#define cl_prop ((u64 *(*)(void *, u64 *, u64))(MHO_BASE + 0x170d620))        /* PropertyCollection::GetProperty(collection, result, id) */
#define cl_unlocked ((u8 (*)(u8 *, u64))(MHO_BASE + 0x17acd50))             /* Player::HasCostumeUnlocked */
#define cl_send_change ((void (*)(u8 *, const u64 *))(MHO_BASE + 0x1835a80)) /* CAvatar: asks the server for a costume; reads only the reference at +8 of the costume */
struct clv { u64 ref; char icon[96], store[96]; wc name[64]; int own; };
struct clh { u64 ref, name; };
#define CL_HEROES ((const struct clh *)(CL_COST + *(const int *)costume_blob))
#define CL_NHEROES (((const int *)costume_blob)[1])
/* the picture of the costume a hero wears (any player's hero near us), for the damage meter; without it, of the first costume of that hero */
static const char *cl_icon_of(u8 *av) {
    if (!costume_blob) return 0;
    u64 buf = 0, *v = cl_prop(av + 0x10, &buf, 0x19e0000000000000ULL), cur = v ? *v : 0, hero = *(u64 *)(av + 0x340); int n = *(const int *)costume_blob, first = -1;   /* CostumeCurrent */
    for (int i = 0; i < n; i++) { const struct clc *c = &CL_COST[i]; if (c->hero != hero) continue; if (c->ref == cur && c->icon[0]) return c->icon; if (first < 0 && c->live && c->icon[0]) first = i; }
    return first < 0 ? 0 : CL_COST[first].icon;
}
static struct clv cl_v[CL_MAX];
static struct { u64 ref; wc name[40]; } cl_hr[80]; static int cl_nh, cl_top;
static int cl_n, cl_owned, cl_open, cl_frames, cl_drag, cl_swallow, cl_rswallow, cl_ok, cl_gx, cl_gy, cl_ox, cl_oy, cl_ox0, cl_oy0;
static u64 cl_hero, cl_cur, cl_play, cl_sel; static long long cl_sent, cl_click;       /* the hero shown, what that hero wears, the hero in play, the costume picked */
static float cl_x, cl_y, cl_w, cl_h, cl_s;

/* the canvas brightens colours on their way to the screen, so they are given darker */
static void cl_tile(u8 *cv, u8 *tex, float x, float y, float w, float h, float r, float g, float b, float a) { tile(cv, tex, x, y, w, h, r * r, g * g, b * b, a); }
/* what the player's hero library says about one hero: 0x85 AvatarLibraryCostume, 0x86 AvatarLibraryLevel (0: not owned) */
#define cl_prop_param ((int (*)(int, int, const u64 *))(MHO_BASE + 0x1715ac0))
#define cl_prop_id2 ((u64 *(*)(u64 *, int, int, int))(MHO_BASE + 0x1715b80))
static u64 cr_library(u8 *pl, int prop, u64 hero) { u64 id = 0, buf = 0, *v; int k = cl_prop_param(prop, 1, &hero); v = cl_prop(pl + 0x10, &buf, *cl_prop_id2(&id, prop, 0, k)); return v ? *v : 0; }
/* a costume for a hero that is not in play: the same message with the hero itself in place of the entity (our server understands it) */
static void cr_send(u64 hero, u64 costume) {
    u8 *av = bf_avatar(); u64 before = 0, m[16]; if (!av) return;
    for (int i = 0; i < 16; i++) m[i] = 0;
    bf_scope_enter(&before, bf_game());
    u8 *conn = ((u8 *(*)(u8 *))(MHO_BASE + 0x1818220))(av);
    if (conn) {
        ((void (*)(void *))(MHO_BASE + 0x631330))(m); m[2] = hero; m[3] = costume; *(u32 *)((u8 *)m + 0x24) |= 3;   /* NetMessageCostumeChange */
        ((void (*)(u8 *, void *))(MHO_BASE + 0x19b4110))(conn, m); ((void (*)(void *))(MHO_BASE + 0x6313e0))(m);
    }
    bf_scope_leave(&before);
}
/* the heroes the player owns, by name */
static void cl_heroes(void) {
    u8 *pl = bf_player(); int n = 0;
    for (int i = 0; i < CL_NHEROES && n < 79; i++) {
        u64 r = CL_HEROES[i].ref; if (r != cl_play && !cr_library(pl, 0x86, r)) continue;
        cl_hr[n].ref = r; if (bf_string(CL_HEROES[i].name, cl_hr[n].name, 40)) n++;
    }
    for (int i = 1; i < n; i++) for (int k = i; k > 0; k--) {
        const wc *x = cl_hr[k - 1].name, *y = cl_hr[k].name; while (*x && *x == *y) x++, y++; if (*x <= *y) break;
        cl_hr[79] = cl_hr[k]; cl_hr[k] = cl_hr[k - 1]; cl_hr[k - 1] = cl_hr[79];
    }
    cl_nh = n;
}
static void cl_scroll(int to) { int m = cl_nh - CL_LIST; if (to > m) to = m; cl_top = to < 0 ? 0 : to; }
/* the shown hero's costumes that were released or are owned, the owned ones first, and what the hero wears now */
static void cl_scan(void) {
    u8 *pl = bf_player(), *av = bf_avatar(); u64 before = 0, play = av ? *(u64 *)(av + 0x340) : 0, shown = cl_hero;
    if (!pl || !play) { cl_n = cl_owned = cl_nh = 0; cl_hero = cl_play = 0; return; }
    bf_scope_enter(&before, bf_game());
    if (!cl_hero || cl_hero == cl_play) cl_hero = play;                     /* follows the hero in play until another one is picked */
    if (play != cl_play || !cl_nh) { cl_play = play; cl_heroes(); for (int i = 0; i < cl_nh; i++) if (cl_hr[i].ref == cl_hero) cl_scroll(i - CL_LIST / 2); }
    if (cl_hero == play) { u64 buf = 0, *v = cl_prop(av + 0x10, &buf, 0x19e0000000000000ULL); cl_cur = v ? *v : 0; }   /* CostumeCurrent */
    else cl_cur = cr_library(pl, 0x85, cl_hero);
    int n = 0, cnt = *(const int *)costume_blob; cl_owned = 0;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < cnt && n < CL_MAX; i++) {
        const struct clc *c = &CL_COST[i]; if (c->hero != cl_hero) continue;
        int own = cl_unlocked(pl, c->ref) != 0; if (own == pass || (!own && !c->live)) continue;
        struct clv *e = &cl_v[n++]; e->own = own; cl_owned += own; if (e->ref == c->ref) continue;
        e->ref = c->ref; copy(e->icon, c->icon, sizeof e->icon); copy(e->store, c->store, sizeof e->store);
        if (!bf_string(c->name, e->name, 64)) { wc *q = wput(e->name, "Costume"); *q = 0; }
    }
    bf_scope_leave(&before);
    cl_n = n; int have = 0; for (int i = 0; i < n; i++) have |= cl_v[i].ref == cl_sel;
    if (cl_hero != shown || !have) cl_sel = cl_cur;
}
static void cl_wear(u64 ref) {                                              /* 0: the look of the equipped costume item again */
    u8 *av = bf_avatar(); long long now = bf_now(); if (!av || !cl_hero || now - cl_sent < 500) return;
    u64 before = 0, costume[2]; costume[0] = 0; costume[1] = ref; cl_sent = now;
    if (cl_hero != cl_play) cr_send(cl_hero, ref);
    else { bf_scope_enter(&before, bf_game()); cl_send_change(av, costume); bf_scope_leave(&before); }
    if (!ref) cl_sel = 0;                                                   /* pick what is worn once the answer is here */
    cl_frames = -10;                                                        /* look again as soon as the answer can be here */
}
static const struct clv *cl_find(u64 ref) { for (int i = 0; i < cl_n; i++) if (cl_v[i].ref == ref) return &cl_v[i]; return 0; }
static void cl_toggle(void) { cl_open = !cl_open; cl_frames = 0; if (cl_open) cl_hero = cl_play = 0, cl_nh = 0; }
static int cl_in(float mx, float my, const float *r) { return mx >= r[0] && mx < r[0] + r[2] && my >= r[1] && my < r[1] + r[3]; }
static void cl_rect(float *r, float x, float y, float w, float h) { r[0] = cl_x + x * cl_s; r[1] = cl_y + y * cl_s; r[2] = w * cl_s; r[3] = h * cl_s; }
#define CL_W 1062.0f
#define CL_H 560.0f
static void cl_r_close(float *r) { cl_rect(r, CL_W - 36, 8, 26, 24); }
static void cl_r_row(float *r, int i) { cl_rect(r, 14, 54 + i * 29.0f, 200, 27); }
static void cl_r_bar(float *r) { cl_rect(r, 217, 54, 8, CL_LIST * 29.0f - 2); }
static void cl_r_cell(float *r, int i) { cl_rect(r, 516 + (i % CL_COLS) * 76.5f, 54 + (i / CL_COLS) * 76.5f, 73, 73); }
static void cl_r_btn(float *r, int k) { if (k == 0) cl_rect(r, 516, 512, 240, 34); else cl_rect(r, 808, 512, 240, 34); }
static void cl_button(u8 *cv, u8 *font, u8 *tex, const float *r, const wc *t, int kind, int hot) {
    static const float T[3][3] = { { 0.17f, 0.42f, 0.61f }, { 0.76f, 0.23f, 0.17f }, { 0.91f, 0.45f, 0.12f } };
    float l = hot ? 0.16f : 0.0f, e = cl_s;
    cl_tile(cv, tex, r[0], r[1], r[2], r[3], hot ? 1.0f : 0.44f, hot ? 1.0f : 0.71f, hot ? 1.0f : 0.86f, 1);
    cl_tile(cv, tex, r[0] + e, r[1] + e, r[2] - 2 * e, r[3] - 2 * e, T[kind][0] * 0.6f + l, T[kind][1] * 0.6f + l, T[kind][2] * 0.6f + l, 1);
    cl_tile(cv, tex, r[0] + e, r[1] + e, r[2] - 2 * e, r[3] * 0.5f - e, T[kind][0] + l, T[kind][1] + l, T[kind][2] + l, 1);
    bf_centre(cv, font, r[0], r[1] + r[3] * 0.5f - 9 * cl_s, r[2], t, 0.95f * cl_s, 255, 255, 255);
}
static void cl_box(u8 *cv, u8 *tex, const float *r, float t, float br, float bg, float bb, float fr, float fg, float fb) {   /* a border and a fill */
    cl_tile(cv, tex, r[0], r[1], r[2], r[3], br, bg, bb, 1); cl_tile(cv, tex, r[0] + t, r[1] + t, r[2] - 2 * t, r[3] - 2 * t, fr, fg, fb, 1);
}
static int cl_pic(u8 *cv, const char *icon, float x, float y, float w, float h, float l, int *budget) {   /* as large as fits, in proportion */
    u8 *pic = bf_picture(icon, budget); if (!pic) return 0;
    float pw = (float)*(int *)(pic + 0x180), ph = (float)*(int *)(pic + 0x184); if (!(pw > 0 && ph > 0)) return 0;
    float k = w / pw < h / ph ? w / pw : h / ph;
    tile_part(cv, pic, x + (w - pw * k) * 0.5f, y + (h - ph * k) * 0.5f, pw * k, ph * k, pw, ph, l, l, l, 1); return 1;
}
/* a name on one or two lines, broken at a space; gives back how many */
static int cl_name(u8 *cv, u8 *font, float x, float y, float w, const wc *name, float sc) {
    wc a[96]; int n = 0; while (name[n] && n < 95) { a[n] = name[n]; n++; } a[n] = 0;
    int cut = n; const wc *second = 0;
    if (bf_width(cv, font, a, sc) > w) while (cut > 1) { do cut--; while (cut > 1 && a[cut] != ' '); if (a[cut] != ' ') break; a[cut] = 0; if (bf_width(cv, font, a, sc) <= w) { second = &a[cut + 1]; break; } }
    if (!second && n > 1 && name[n / 2] >= 0x2e80 && bf_width(cv, font, a, sc) > w) { for (cut = n; cut > 1 && bf_width(cv, font, a, sc) > w;) a[--cut] = 0; second = &name[cut]; }   /* no spaces in Chinese */
    text(cv, font, x, y, a, sc, 255, 255, 255); if (second) text(cv, font, x, y + 22 * cl_s, second, sc, 255, 255, 255);
    return second ? 2 : 1;
}
/* the hero window's own button (Data/GFx/MarvelHUD/characterSheet.gfx, made by screens): 1 if it is there. Without it the button is drawn over the window */
static int ss_get(const GV *t, const char *n, GV *v);                        /* search.c */
/* sorts the bag as the stash window sorts a tab (CPlayer::SortInventoryItems), the picked sort first and the others after it. k: the row of the SORT list, from 1.
   The first 60 slots are the bag; the 30 after them are shown in the team-up window and stay as they are, so the moves are asked for here and not by the game's function */
#define BAG_SLOTS 60
int sort_ready; static int sort_down;                                        /* sort_down: the left button went down since the last look */
static void bag_free(u64 *so) {                                              /* the list is given back as the game does it */
    if (!so[3]) return;
    if (so[6]) ((void (*)(u64, u64, u64))(*(u64 *)(*(u64 *)so[6] + 0x18)))(so[6], so[3], so[5] - so[3]);
    else (*(void (**)(u64))(MHO_BASE + 0x1dbbc10))(so[3]);
}
static void sort_bag(int k) {
    static const struct { u64 sort, up; } A[6] = { { 15696087644776634860ull, 1 }, { 7355168345148102960ull, 0 }, { 4927220632031205875ull, 1 },      /* usable by, rarity, type */
                                                   { 7209309535705570109ull, 1 }, { 18351706984228723292ull, 0 }, { 9932942346348730523ull, 1 } };      /* slot, grade, name */
    static const unsigned char pick[9] = { 0, 1, 2, 3, 4, 5, 1, 4, 5 };
    u8 *game = bf_game(), *pl = game && sort_ready ? ((u8 *(*)(void *, int))(MHO_BASE + 0x1754540))(game, 0) : 0; if (!pl || k < 1 || k > 9) return;
    struct { u64 sort, up; } v[6]; int n = 1, p = pick[k - 1]; u64 bag = 6731158030400100344ull, before = 0;                                             /* PlayerGeneral */
    v[0].sort = A[p].sort; v[0].up = k > 6 ? !A[p].up : A[p].up;
    for (int i = 0; i < 6; i++) if (i != p) { v[n].sort = A[i].sort; v[n].up = A[i].up; n++; }
    void *vec[4] = { v, v + 6, v + 6, 0 };                                                                                                               /* begin, end, end of the room */
    u64 so[12] = { 0 }, loc[8]; u32 slot = 0; int moves = 0;                                                                                             /* so: the game's InventorySorter, its items from so[3] to so[4] */
    bf_scope_enter(&before, game);
    ((void *(*)(void *, u64 *, u8 *, void *))(MHO_BASE + 0x177af80))(so, &bag, pl, vec); ((void (*)(void *))(MHO_BASE + 0x17cc870))(so);
    for (u8 **it = (u8 **)so[3]; it != (u8 **)so[4]; it++) {
        if (!*it || *(u32 *)(*it + 0x320) >= BAG_SLOTS) continue;
        if (*(u32 *)(*it + 0x320) != slot) {
            ((void *(*)(void *, u64, u64 *, u32))(MHO_BASE + 0x177af20))(loc, *(u64 *)(pl + 0x338), &bag, slot);
            moves += ((u8 (*)(u8 *, u64, void *, int, int))(MHO_BASE + 0x182ce10))(pl, *(u64 *)(*it + 0x338), loc, 1, 1) != 0;
            ((void (*)(void *))(MHO_BASE + 0x58fea0))(loc);
        }
        slot++;
    }
    bag_free(so);
    bf_scope_leave(&before);
    { char t[96], *q = put(t, "sort "); q = putn(q, k); q = put(q, " items "); q = putn(q, (int)slot); q = put(q, " moves "); q = putn(q, moves); *q = 0; dlog(t); }
}
static int cl_screen(u8 *panel) {
    GV top, row, res, on; gv_of(&top, panel);
    if (sort_ready && ss_get(&top, "tbueSort", &row)) {
        if (gv_isobj(&row)) { int k = (int)gnum(&row, "pick", 0); gv_set_bool(&row, "_visible", 1); if (sort_down) { sort_down = 0; gv_set_num(&row, "down", 1); } if (k > 0) { gv_set_num(&row, "pick", 0); sort_bag(k); } }
        gv_rel(&row);
    }
    if (!ss_get(&top, "tbueCostumes", &row) || !gv_isobj(&row)) { gv_rel(&row); return 0; }
    gv_set_bool(&row, "_visible", 1);
    if (gnum(&row, "clicked", 0) > 0) { gv_set_num(&row, "clicked", 0); cl_toggle(); }
    if ((int)gnum(&row, "on", 0) != cl_open) { gv_num(&on, cl_open); fl_inv(&row, &res, "setOn", &on, 1); gv_rel(&res); }
    gv_rel(&row); return 1;
}
/* the "Costumes" button in the title bar of the game's hero window; it follows the window */
static float cl_hb[4], cl_hs; static int cl_hon, cl_htick, cl_hswallow, cl_hlog;
static void cl_hero_find(float cw, float ch) {
    if (cl_htick++ % 2) return;                                             /* every other frame */
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i]; if (!same(p->key, "CharacterSheetPanel") || !alive(p)) continue;
        if (!visible(p->obj)) { cl_hon = 0; return; }
        if (cl_screen(p->obj)) { cl_hon = 0; return; }
        if (!p->chain) panel_chain(p);
        GV g; gv_of(&g, p->obj); float k = G_ui[3]; if (!(k > 0.1f && k <= 1.01f)) k = 1.0f; k = 1.0f / k;
        float X = (cw - 1280.0f * k) * 0.5f + k * (p->gpx + (float)gnum(&g, "_x", 0) * p->gsx), Y = (ch - 720.0f * k) * 0.5f + k * (p->gpy + (float)gnum(&g, "_y", 0) * p->gsy), u = k * p->gsx;
        if (!cl_hlog) { char t[120], *q = put(t, "hero window x "); q = putn(q, (int)X); q = put(q, " y "); q = putn(q, (int)Y); q = put(q, " unit/1000 "); q = putn(q, (int)(u * 1000)); q = put(q, " canvas "); q = putn(q, (int)cw); *q = 0; dlog(t); cl_hlog = 1; }
        cl_hs = u; cl_hb[0] = X + CL_HX * u; cl_hb[1] = Y + CL_HY * u; cl_hb[2] = CL_HW * u; cl_hb[3] = CL_HH * u; cl_hon = 1; return;
    }
    cl_hon = 0; st.d.fl_scan = 1;                                                       /* not known yet, or made again by a load: look for it at the next scan */
}
static void closet_draw(u8 *cv) {
    struct dps *d = &st.d; cl_ok = 0;
    if (!cv || !costume_blob) return;
    if (!bf_logged_in()) { cl_open = cl_hon = 0; return; }
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74);
    if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) return;
    cl_hero_find(cw, ch);
    if (!cl_open && !cl_hon) return;
    if (!d->font || !d->tex) { cl_hon = 0; if (!d->assets_tried || d->frames - d->assets_tried > 300) find_assets(cv); if (!d->font || !d->tex) return; }
    if (cl_hon) {
        u32 c0 = *(u32 *)(cv + 0x88); float x0 = *(float *)(cv + 0x78), y0 = *(float *)(cv + 0x7c), s0 = cl_s; u8 *f0 = *(u8 **)(cv + 0x60);
        *(u8 **)(cv + 0x60) = d->font; cl_s = cl_hb[3] / 20.0f;
        cl_button(cv, d->font, d->tex, cl_hb, u"COSTUMES", cl_open ? 2 : 0, cl_in((float)d->fl_mx, (float)d->fl_my, cl_hb));
        cl_s = s0; *(u8 **)(cv + 0x60) = f0; *(u32 *)(cv + 0x88) = c0; *(float *)(cv + 0x78) = x0; *(float *)(cv + 0x7c) = y0;
    }
    if (!cl_open) return;
    if (cl_frames++ % 20 == 0) cl_scan();
    float s = (float)(int)(ch / 1080.0f + 0.5f); if (s < 1.0f) s = 1.0f; if (s > 3.0f) s = 3.0f;
    float w = CL_W * s, h = CL_H * s, x = (cw - w) * 0.5f + cl_ox, y = (ch - h) * 0.5f + cl_oy;
    if (x > cw - w) x = cw - w; if (y > ch - h) y = ch - h; if (x < 0) x = 0; if (y < 0) y = 0;
    cl_x = x; cl_y = y; cl_w = w; cl_h = h; cl_s = s; cl_ok = 1;
    u8 *font = d->font, *tex = d->tex; float mx = (float)d->fl_mx, my = (float)d->fl_my, r[4]; int budget = 3;
    u32 saved = *(u32 *)(cv + 0x88); float sx = *(float *)(cv + 0x78), sy = *(float *)(cv + 0x7c); u8 *sfont = *(u8 **)(cv + 0x60);
    *(u8 **)(cv + 0x60) = font;
    cl_tile(cv, tex, x, y, w, h, 0.79f, 0.82f, 0.85f, 1); cl_tile(cv, tex, x + 1.5f * s, y + 1.5f * s, w - 3 * s, h - 3 * s, 0.05f, 0.08f, 0.12f, 1);
    cl_tile(cv, tex, x + 1.5f * s, y + 1.5f * s, w - 3 * s, 37 * s, 0.75f, 0.25f, 0, 1); cl_tile(cv, tex, x + 1.5f * s, y + 38.5f * s, w - 3 * s, 2 * s, 0.94f, 0.44f, 0.12f, 1);
    text(cv, font, x + 14 * s, y + 9 * s, u"COSTUME CLOSET", 1.25f * s, 255, 255, 255);
    cl_r_close(r); cl_button(cv, font, tex, r, u"X", 1, cl_in(mx, my, r));
    if (!cl_hero) text(cv, font, x + 14 * s, y + 52 * s, u"No hero in play yet.", s, 200, 225, 240);
    for (int k = 0; k < CL_LIST && cl_top + k < cl_nh; k++) {
        int i = cl_top + k, on = cl_hr[i].ref == cl_hero; cl_r_row(r, k); int hot = cl_in(mx, my, r);
        cl_box(cv, tex, r, s, on ? 1.0f : hot ? 0.0f : 0.16f, on ? 0.57f : hot ? 0.86f : 0.23f, on ? 0.18f : hot ? 1.0f : 0.31f, on ? 0.45f : hot ? 0.12f : 0.07f, on ? 0.2f : hot ? 0.2f : 0.1f, on ? 0.05f : hot ? 0.28f : 0.15f);
        { wc nm[40]; int k = 0; while (k < 39 && cl_hr[i].name[k]) { nm[k] = cl_hr[i].name[k]; k++; } nm[k] = 0; while (k > 1 && bf_width(cv, font, nm, 0.95f * s) > r[2] - 14 * s) nm[--k] = 0;   /* a long name ends at the button's edge */
          text(cv, font, r[0] + 9 * s, r[1] + 4 * s, nm, 0.95f * s, 235, 240, 245); }
    }
    if (cl_nh > CL_LIST) {
        cl_r_bar(r); cl_tile(cv, tex, r[0], r[1], r[2], r[3], 0.1f, 0.15f, 0.2f, 1);
        cl_tile(cv, tex, r[0], r[1] + r[3] * cl_top / cl_nh, r[2], r[3] * CL_LIST / cl_nh, 0.44f, 0.71f, 0.86f, 1);
    }
    if (cl_hero) {
        const struct clv *sel = cl_find(cl_sel), *cur = cl_find(cl_cur), *over = 0;
        for (int i = 0; i < cl_n; i++) { cl_r_cell(r, i); if (cl_in(mx, my, r)) over = &cl_v[i]; }
        const struct clv *e = over ? over : sel; wc t[80], *p;
        cl_rect(r, 240, 54, 262, 366); cl_box(cv, tex, r, 1.5f * s, 0.44f, 0.71f, 0.86f, 0.02f, 0.03f, 0.05f);
        if (e && !cl_pic(cv, e->store, r[0] + 2 * s, r[1] + 2 * s, 258 * s, 362 * s, 1, &budget)) cl_pic(cv, e->icon, r[0] + 67 * s, r[1] + 119 * s, 128 * s, 128 * s, 1, &budget);   /* the store's large picture; the slot icon until it is loaded */
        if (e) {
            float ty = y + (428 + 22 * cl_name(cv, font, x + 242 * s, y + 428 * s, 260 * s, e->name, 1.1f * s)) * s;
            if (e->ref == cl_cur) text(cv, font, x + 242 * s, ty, u"Wearing now", s, 255, 160, 60);
            else if (e->own) text(cv, font, x + 242 * s, ty, u"Unlocked", s, 130, 225, 140);
            else { text(cv, font, x + 242 * s, ty, u"Locked", s, 240, 105, 90); text(cv, font, x + 242 * s, ty + 20 * s, u"Own its item once to unlock it.", 0.9f * s, 200, 205, 215); }
        }
        p = wint(t, cl_owned); p = wput(p, " of "); p = wint(p, cl_n); p = wput(p, " costumes unlocked"); *p = 0; text(cv, font, x + 518 * s, y + 380 * s, t, s, 190, 210, 225);
        if (cur) { p = wput(t, "Wearing: "); for (const wc *q = cur->name; *q && p < t + 78; q++) *p++ = *q; *p = 0; text(cv, font, x + 518 * s, y + 404 * s, t, s, 255, 175, 90); }
        for (int i = 0; i < cl_n; i++) {
            const struct clv *c = &cl_v[i]; cl_r_cell(r, i); int on = c->ref == cl_sel, hot = c == over, worn = c->ref == cl_cur; float b = (on ? 3.0f : 1.5f) * s;
            cl_box(cv, tex, r, b, on || hot ? 0.0f : worn ? 1.0f : c->own ? 0.44f : 0.62f, on || hot ? 0.8f : worn ? 0.57f : c->own ? 0.55f : 0.12f, on || hot ? 1.0f : worn ? 0.18f : c->own ? 0.65f : 0.1f, 0.03f, 0.04f, 0.06f);
            cl_pic(cv, c->icon, r[0] + 3 * s, r[1] + 3 * s, 67 * s, 67 * s, c->own ? 1.0f : hot || on ? 0.6f : 0.35f, &budget);
            if (worn || !c->own) {
                cl_tile(cv, tex, r[0] + b, r[1] + r[3] - 17 * s, r[2] - 2 * b, 17 * s - b, worn ? 0.8f : 0.45f, worn ? 0.38f : 0.07f, worn ? 0.05f : 0.06f, 1);
                bf_centre(cv, font, r[0], r[1] + r[3] - 17 * s, r[2], worn ? u"WORN" : u"LOCKED", 0.75f * s, 255, 255, 255);
            }
        }
        int can = sel && sel->own && sel != cur; cl_r_btn(r, 0);
        if (can) cl_button(cv, font, tex, r, u"APPLY", 2, cl_in(mx, my, r));
        else { cl_box(cv, tex, r, s, 0.25f, 0.3f, 0.35f, 0.1f, 0.13f, 0.17f); bf_centre(cv, font, r[0], r[1] + r[3] * 0.5f - 9 * s, r[2], u"APPLY", 0.95f * s, 120, 130, 140); }
        cl_r_btn(r, 1); cl_button(cv, font, tex, r, u"Use the equipped costume item", 0, cl_in(mx, my, r));
    }
    *(u8 **)(cv + 0x60) = sfont; *(u32 *)(cv + 0x88) = saved; *(float *)(cv + 0x78) = sx; *(float *)(cv + 0x7c) = sy;
}
/* clicks on the window never reach the game */
static int closet_msg(MSG *m) {
    u32 id = m->message;
    if (id == 0x202 && (cl_swallow || cl_drag)) { cl_swallow = cl_drag = 0; m->message = 0; return 1; }
    if (id == 0x205 && cl_rswallow) { cl_rswallow = 0; m->message = 0; return 1; }
    if (id == 0x202 && cl_hswallow) { cl_hswallow = 0; m->message = 0; return 1; }
    if (cl_hon && (id == 0x201 || id == 0x203)) {
        float hx = (short)(m->lParam & 0xffff), hy = (short)((m->lParam >> 16) & 0xffff), wr[4]; wr[0] = cl_x; wr[1] = cl_y; wr[2] = cl_w; wr[3] = cl_h;
        if (cl_in(hx, hy, cl_hb) && !(cl_open && cl_ok && cl_in(hx, hy, wr))) { cl_toggle(); cl_hswallow = 1; m->message = 0; return 1; }
    }
    if (!cl_open || !cl_ok) return 0;
    if (id == 0x20a) {                                                      /* the wheel moves the hero list; its position is the last one the mouse moved to */
        float b[4]; b[0] = cl_x; b[1] = cl_y; b[2] = cl_w; b[3] = cl_h; if (!cl_in((float)st.d.fl_mx, (float)st.d.fl_my, b)) return 0;
        float q[4]; cl_rect(q, 0, 40, 230, CL_H - 40); if (cl_in((float)st.d.fl_mx, (float)st.d.fl_my, q)) cl_scroll(cl_top + ((short)(m->wParam >> 16) < 0 ? 3 : -3));
        m->message = 0; return 1;
    }
    if (id < 0x200 || id > 0x206) return 0;
    float mx = (short)(m->lParam & 0xffff), my = (short)((m->lParam >> 16) & 0xffff), r[4]; r[0] = cl_x; r[1] = cl_y; r[2] = cl_w; r[3] = cl_h;
    if (id == 0x200) {
        if (!cl_drag) return 0;
        if (!(m->wParam & 1)) { cl_drag = 0; return 0; }
        cl_ox = cl_ox0 + (int)mx - cl_gx; cl_oy = cl_oy0 + (int)my - cl_gy; return 1;
    }
    if (!cl_in(mx, my, r)) return 0;
    if (id == 0x204 || id == 0x206) { cl_rswallow = 1; m->message = 0; return 1; }
    if (id != 0x201 && id != 0x203) return 0;
    m->message = 0; cl_swallow = 1;
    cl_r_close(r); if (cl_in(mx, my, r)) { cl_open = 0; return 1; }
    for (int k = 0; k < CL_LIST && cl_top + k < cl_nh; k++) { cl_r_row(r, k); if (cl_in(mx, my, r)) { cl_hero = cl_hr[cl_top + k].ref; cl_sel = 0; cl_frames = 0; cl_n = 0; return 1; } }
    if (cl_nh > CL_LIST) { cl_r_bar(r); if (cl_in(mx, my, r)) { cl_scroll((int)((my - r[1]) / r[3] * cl_nh) - CL_LIST / 2); return 1; } }
    for (int i = 0; i < cl_n; i++) { cl_r_cell(r, i); if (cl_in(mx, my, r)) { long long now = bf_now(); int twice = cl_sel == cl_v[i].ref && now - cl_click < 450; cl_click = twice ? 0 : now; cl_sel = cl_v[i].ref; if (twice && cl_v[i].own && cl_sel != cl_cur) cl_wear(cl_sel); return 1; } }
    cl_r_btn(r, 0); if (cl_in(mx, my, r)) { const struct clv *e = cl_find(cl_sel); if (e && e->own && e->ref != cl_cur) cl_wear(e->ref); return 1; }
    cl_r_btn(r, 1); if (cl_in(mx, my, r)) { cl_wear(0); return 1; }
    if (my < cl_y + 40 * cl_s) { cl_drag = 1; cl_gx = (int)mx; cl_gy = (int)my; cl_ox = cl_ox0 = (int)(cl_x - (G_cw - cl_w) * 0.5f); cl_oy = cl_oy0 = (int)(cl_y - (G_ch - cl_h) * 0.5f); }
    return 1;
}
#else
static void closet_draw(u8 *cv) { (void)cv; }
static int closet_msg(MSG *m) { (void)m; return 0; }
static int cl_open, cl_frames;
#endif
static char *closet_cmd(char *d) {                                          /* /closet */
    if (!costume_blob) return put(d, "The costume closet is not installed.");
#ifndef MOCK
    cl_toggle();
#endif
    return put(d, "Costume closet. Type /closet again to close it.");
}
