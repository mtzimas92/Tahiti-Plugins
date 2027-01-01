/* The search box of the stash window: what is typed dims every item whose tooltip does not have it (name, kind, stats).
   Words may be in any order, and each has to start a word of the tooltip.
   The game's own slots are dimmed (their _alpha), so nothing is drawn over the window but the box itself.
   With our inventory screen (Data/GFx/MarvelHUD/stashPanel.gfx, made by screens) the field is part of the window and only its text is read here. */
#define SS_X 190.0f      /* where the box is in the stash window, in the window's own units */
#define SS_Y 20.0f
#define SS_W 180.0f
#define SS_H 22.0f
#define SS_DIM 18
static float ss_b[4], ss_s; static int ss_on, ss_tick, ss_focus, ss_len, ss_swallow, ss_dirty, ss_dimmed, ss_logged, ss_gfx; static char ss_t[32];
static int ss_get(const GV *t, const char *n, GV *v) { gv_zero(v); if (((fGvGet)gv_fn(t->oi, 0x20))(t->oi, (void *)t->v.u, n, v, gv_isobj(t)) && v->oi) return 1; return 0; }
static int ss_match(const char *name) {                                     /* every word typed is somewhere in the name */
    for (const char *w = ss_t; *w; ) {
        while (*w == ' ') w++; if (!*w) break;
        int n = 0, hit = 0; while (w[n] && w[n] != ' ') n++;
        for (const char *p = name; *p && !hit; p++) { if (p != name && ((p[-1] >= 'a' && p[-1] <= 'z') || p[-1] == '\'')) continue; int k = 0; while (k < n && p[k] && p[k] == w[k]) k++; hit = k == n; }
        if (!hit) return 0;
        w += n;
    }
    return 1;
}
static int ss_str(const GV *o, const char *member, char *out, int at) {     /* adds a text member to out; gives back the new length */
    GV v; gv_zero(&v); ((fGvGet)gv_fn(o->oi, 0x20))(o->oi, (void *)o->v.u, member, &v, gv_isobj(o));
    int kind = v.type & 0x0f;
    if (kind == 6 && v.v.s) { const char *p = (v.type & 0x40) ? *(const char **)v.v.s : v.v.s; if (p) while (*p && at < 195) out[at++] = *p++; }
    else if (kind == 7 && v.v.s) { const wc *p = (v.type & 0x40) ? *(const wc **)v.v.s : (const wc *)v.v.s; if (p) while (*p && at < 195) out[at++] = *p < 127 ? (char)*p++ : (p++, '?'); }
    else if (!ss_logged) { dlog_num("stash search: text kind", v.type); dps_write_log(); ss_logged = 1; }
    gv_rel(&v); return at;
}
/* an item's tooltip as plain small letters. The game makes the text, so it is kept while the window is open */
static struct ssc { u64 id; char t[1016]; } ss_c[1024]; static int ss_cn, ss_made;
static void ss_forget(void) { if (ss_cn) for (int i = 0; i < 1024; i++) ss_c[i].id = 0; ss_cn = 0; }
static const char *ss_text(u64 id) {                                        /* 0: not yet, only so many are made per frame */
    u32 h = (u32)(id * 2654435761u >> 7) & 1023; while (ss_c[h].id && ss_c[h].id != id) h = (h + 1) & 1023;
    struct ssc *c = &ss_c[h]; if (c->id) return c->t;
    if (ss_made >= 12 || ss_cn >= 900) return 0;
    ss_made++; ss_cn++; c->id = id; c->t[0] = 0;
    u8 *game = bf_game(), *pl = bf_player(); if (!game || !pl) return c->t;
    static wc keep[BT_N]; int kn = bt_n; for (int i = 0; i <= kn; i++) keep[i] = bt[i];   /* a buff's tooltip may be on screen */
    static u64 sect[0x290 / 8]; u64 before = 0; int q = 0;
    bf_scope_enter(&before, game);
    u8 *it = bf_get_entity(game, id, 0);
    if (it) {
        u64 target = *(u64 *)(pl + 0xe78); bt_n = 0; bt[0] = 0;
        bf_sect_make(sect);
        bf_item_tip(it, (u8 *)sect + 0x258, pl, bf_item_action(it + 0x310), &target, 0);
        bt_sections(*(u8 **)((u8 *)sect + 0x258), *(u8 **)((u8 *)sect + 0x260), 0);
        bf_sect_free(sect);
        for (int i = 0; i < bt_n && q < (int)sizeof c->t - 1; i++) { wc x = bt[i]; if (x == 1) { i += 2; continue; } if (x == 2) continue; c->t[q++] = x < ' ' ? ' ' : x < 127 ? low((char)x) : '?'; }
    }
    c->t[q] = 0;
    bf_scope_leave(&before);
    for (int i = 0; i <= kn; i++) bt[i] = keep[i]; bt_n = kn;
    return c->t;
}
static void ss_apply(u8 *panel) {
    ss_made = 0; GV top, grid, slots; gv_of(&top, panel); int has = ss_len > 0;
    if (!ss_get(&top, "itemGrid", &grid)) return;
    if (ss_get(&grid, "itemSlots", &slots)) {
        int n = (int)gnum(&slots, "length", 0); if (n > 600) n = 600;
        for (int i = 0; i < n; i++) {
            char nm[8], *q = putn(nm, (float)i); *q = 0;
            GV slot, data; int dim = has;
            if (!ss_get(&slots, nm, &slot)) { gv_rel(&slot); continue; }
            if (has) {
                char num[200]; int k = 0; u64 id = 0;
                if (ss_get(&slot, "_objectData", &data)) k = ss_str(&data, "_itemEntityId", num, 0);
                gv_rel(&data); num[k] = 0; if (num[0] == '0' && low(num[1]) == 'x') for (k = 2; bf_hex((u8)num[k]) >= 0; k++) id = id << 4 | (u64)bf_hex((u8)num[k]);
                else for (k = 0; num[k] >= '0' && num[k] <= '9'; k++) id = id * 10 + (u64)(num[k] - '0');
                if (!id && num[0] && num[0] != '0' && !ss_logged) { char t[240], *e = put(t, "stash search: id "); e = put(e, num); *e = 0; dlog(t); dps_write_log(); ss_logged = 1; }
                if (id) {
                    const char *tx = ss_text(id); if (!tx) { ss_dirty = 1; gv_rel(&slot); continue; }
                    if (ss_match(tx)) dim = 0;
                    if (!ss_logged) { char t[240], *e = put(t, "stash search: "); e = put(e, num); *e++ = ' '; for (int i2 = 0; tx[i2] && i2 < 150; i2++) *e++ = tx[i2]; *e = 0; dlog(t); dps_write_log(); ss_logged = 1; }
                }
            }
            gv_set_num(&slot, "_alpha", dim ? SS_DIM : 100);
            gv_rel(&slot);
        }
        ss_dimmed = has;
    }
    gv_rel(&slots); gv_rel(&grid);
}
static int ss_screen(u8 *panel, int open) {                                 /* the screen's own field: 1 if it is there */
    GV top, row, res; gv_of(&top, panel);
    if (!ss_get(&top, "tbueSearch", &row) || !gv_isobj(&row)) { gv_rel(&row); return 0; }
    if (!open) { fl_inv(&row, &res, "clear", 0, 0); gv_rel(&res); fl_inv(&row, &res, "leave", 0, 0); gv_rel(&res); gv_rel(&row); return 1; }
    gv_set_bool(&row, "_visible", 1);
    char t[200]; int n = ss_str(&row, "query", t, 0), diff; if (n > 26) n = 26; t[n] = 0;
    for (int i = 0; i < n; i++) t[i] = low(t[i]);
    diff = n != ss_len; for (int i = 0; i < n && !diff; i++) diff = t[i] != ss_t[i];
    if (diff) { for (int i = 0; i <= n; i++) ss_t[i] = t[i]; ss_len = n; ss_dirty = 1; }
    gv_rel(&row); return 1;
}
static void ss_find(float cw, float ch) {
    if (ss_tick++ % 2) return;                                             /* ss_on is read by the thread that gets the keys: never off for a moment */
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i]; if (!same(p->key, "PlayerStashInventoryPanel") || !alive(p)) continue;
        if (!visible(p->obj)) { if (ss_gfx && ss_on) ss_screen(p->obj, 0); if (ss_len || ss_dimmed) { ss_len = 0; ss_t[0] = 0; ss_apply(p->obj); } ss_forget(); ss_on = ss_focus = 0; return; }   /* closed: the next opening starts clean */
        if ((ss_gfx = ss_screen(p->obj, 1))) {
            ss_on = 1; if (ss_dirty || (ss_len && ss_tick % 16 == 1)) { ss_dirty = 0; ss_apply(p->obj); }
            return;
        }
        if (!p->chain) panel_chain(p);
        GV g; gv_of(&g, p->obj); float k = G_ui[3]; if (!(k > 0.1f && k <= 1.01f)) k = 1.0f; k = 1.0f / k;
        float X = (cw - 1280.0f * k) * 0.5f + k * (p->gpx + (float)gnum(&g, "_x", 0) * p->gsx), Y = (ch - 720.0f * k) * 0.5f + k * (p->gpy + (float)gnum(&g, "_y", 0) * p->gsy), u = k * p->gsx;
        ss_s = u; ss_b[0] = X + SS_X * u; ss_b[1] = Y + SS_Y * u; ss_b[2] = SS_W * u; ss_b[3] = SS_H * u; ss_on = 1;
        if (ss_dirty || (ss_len && ss_tick % 16 == 1)) { ss_dirty = 0; ss_apply(p->obj); }   /* again a few times a second: tabs and items change */
        return;
    }
    ss_on = 0; st.d.fl_scan = 1;
}
static void ss_x(float *r) { r[0] = ss_b[0] + ss_b[2] - ss_b[3]; r[1] = ss_b[1]; r[2] = r[3] = ss_b[3]; }
static void search_draw(u8 *cv) {
    struct dps *d = &st.d;
    if (!cv || !bf_logged_in()) { ss_on = ss_focus = 0; return; }
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74);
    if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) return;
    ss_find(cw, ch);
    if (!ss_on || ss_gfx) { ss_focus = 0; return; }
    if (!d->font || !d->tex) { if (!d->assets_tried || d->frames - d->assets_tried > 300) find_assets(cv); if (!d->font || !d->tex) return; }
    u32 c0 = *(u32 *)(cv + 0x88); float x0 = *(float *)(cv + 0x78), y0 = *(float *)(cv + 0x7c), s0 = cl_s; u8 *f0 = *(u8 **)(cv + 0x60);
    *(u8 **)(cv + 0x60) = d->font; cl_s = ss_s;
    int hot = cl_in((float)d->fl_mx, (float)d->fl_my, ss_b); wc t[48]; int n = 0;
    if (ss_focus) cl_box(cv, d->tex, ss_b, ss_s, 1.0f, 0.57f, 0.18f, 0.03f, 0.04f, 0.055f);
    else cl_box(cv, d->tex, ss_b, ss_s, hot ? 1.0f : 0.44f, hot ? 1.0f : 0.71f, hot ? 1.0f : 0.86f, 0.03f, 0.04f, 0.055f);
    for (; n < ss_len; n++) t[n] = (wc)(u8)ss_t[n];
    if (ss_focus && ((ss_tick >> 4) & 1)) t[n++] = '_';
    t[n] = 0;
    float ty = ss_b[1] + ss_b[3] * 0.5f - 8 * ss_s, sc = 0.8f * ss_s;
    if (ss_len || ss_focus) text(cv, d->font, ss_b[0] + 7 * ss_s, ty, t, sc, 255, 255, 255);
    else text(cv, d->font, ss_b[0] + 7 * ss_s, ty, u"Search items", sc, 150, 160, 170);
    if (ss_len) { float r[4]; ss_x(r); bf_centre(cv, d->font, r[0], ty, r[2], u"X", sc, 255, 170, 90); }
    cl_s = s0; *(u8 **)(cv + 0x60) = f0; *(u32 *)(cv + 0x88) = c0; *(float *)(cv + 0x78) = x0; *(float *)(cv + 0x7c) = y0;
}
static int search_msg(MSG *m) {
    u32 id = m->message;
    if (id == 0x201 || id == 0x203) sort_down = 1;                               /* closes the SORT list of the hero window */
    if (id == 0x202 && ss_swallow) { ss_swallow = 0; m->message = 0; return 1; }
    if (!ss_on || ss_gfx) return 0;
    if (id == 0x201 || id == 0x203 || id == 0x204) {
        float mx = (short)(m->lParam & 0xffff), my = (short)((m->lParam >> 16) & 0xffff), r[4];
        if (!cl_in(mx, my, ss_b)) { ss_focus = 0; return 0; }
        if (id == 0x204) return 0;
        ss_x(r); if (ss_len && cl_in(mx, my, r)) { ss_len = 0; ss_t[0] = 0; ss_dirty = 1; }
        ss_focus = 1; ss_swallow = 1; m->message = 0; return 1;
    }
    if (ss_focus && (id == 0x100 || id == 0x101 || id == 0x102)) {          /* nothing typed here reaches the game */
        if (id == 0x100) {
            u32 vk = (u32)m->wParam; char c = 0;
            if (vk == 0x0d) ss_focus = 0;
            else if (vk == 0x1b) { ss_focus = 0; ss_len = 0; ss_t[0] = 0; ss_dirty = 1; }
            else if (vk == 0x08) { if (ss_len) ss_len--; ss_t[ss_len] = 0; ss_dirty = 1; }
            else if (vk >= 'A' && vk <= 'Z') c = (char)(vk + 32);
            else if (vk >= '0' && vk <= '9') c = (char)vk;
            else if (vk >= 0x60 && vk <= 0x69) c = (char)('0' + (vk - 0x60));
            else if (vk == 0x20) c = ' ';
            else if (vk == 0xbd || vk == 0x6d) c = '-';
            else if (vk == 0xbe || vk == 0x6e) c = '.';
            else if (vk == 0xde) c = '\'';
            if (c && ss_len < 26) { ss_t[ss_len++] = c; ss_t[ss_len] = 0; ss_dirty = 1; }
        }
        m->message = 0; return 1;
    }
    return 0;
}
