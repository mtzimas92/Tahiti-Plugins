/* The amount box of the crafting window: how many times the next press of the game's Craft button makes the recipe.
   The number goes to the server as one more entry after the recipe's ingredients (our server reads it there and makes them all as one
   craft). At 1 the message is the game's own, unchanged. The amount goes back to 1 after a craft, when another recipe is picked and when the window closes.
   With our crafter screen (Data/GFx/MarvelHUD/craftingPanel.gfx, made by screens) the row is part of the window and only its number is read here;
   without that file the box is drawn over the window. */
#define CR_X 134.0f      /* where the box is, in the window's own units: the title bar, right of the title (Craft Again uses the bottom left) */
#define CR_Y 21.0f
#define CR_H 22.0f
#define CR_LIMIT 100     /* the server's limit for one craft */
#define CR_MAX 0xFFFF    /* tells the server: as many as I can make */
#define CR_VT (MHO_BASE + 0x256b6d8)                                        /* NetMessageTryCraft: +0x20 the ingredient list, +0x30 recraft */
#define cr_grow ((void (*)(u8 *, int))(MHO_BASE + 0x5fb0c0))                /* RepeatedField<uint64>::Reserve */
int craft_ready; u64 (*orig_send)(u8 *, u8 *);
static float cr_b[4], cr_s; static int cr_on, cr_tick, cr_n = 1, cr_focus, cr_typed, cr_swallow, cr_gfx, cr_reset;
u64 hook_send(u8 *conn, u8 *msg) {
    if (msg && *(u8 **)msg == CR_VT && cr_on && cr_n > 1 && !msg[0x30]) {
        u8 *f = msg + 0x20; int n = *(int *)(f + 8);
        if (n == *(int *)(f + 12)) cr_grow(f, n + 1);
        (*(u64 **)f)[n] = (u64)cr_n; *(int *)(f + 8) = n + 1;
        cr_n = 1; cr_focus = 0; cr_reset = 1;
    }
    return orig_send(conn, msg);
}
static int cr_screen(u8 *panel, int open) {                                 /* the screen's own row: 1 if it is there */
    GV top, row, res, one; gv_of(&top, panel);
    if (!ss_get(&top, "tbueAmount", &row)) { gv_rel(&row); return 0; }
    if (!gv_isobj(&row)) { gv_rel(&row); return 0; }
    if (!open || cr_reset) { cr_reset = 0; gv_num(&one, 1); fl_inv(&row, &res, "leave", 0, 0); gv_rel(&res); fl_inv(&row, &res, "setAmount", &one, 1); gv_rel(&res); }
    if (open) gv_set_bool(&row, "_visible", 1);
    int n = (int)gnum(&row, "amount", 1); cr_n = n == CR_MAX ? n : n < 1 ? 1 : n > CR_LIMIT ? CR_LIMIT : n;
    gv_rel(&row); return 1;
}
static void cr_part(float *r, int k) {                                      /* 0 label, 1 minus, 2 number, 3 plus, 4 "1", 5 "10", 6 max */
    static const float X[7] = { 0, 62, 86, 128, 158, 184, 214 }, W[7] = { 60, 22, 40, 22, 24, 28, 40 };
    r[0] = cr_b[0] + X[k] * cr_s; r[1] = cr_b[1]; r[2] = W[k] * cr_s; r[3] = cr_b[3];
}
static void cr_find(float cw, float ch) {
    if (cr_tick++ % 2) return;
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i]; if (!same(p->key, "CraftingPanel") || !alive(p)) continue;
        if (!visible(p->obj)) { if (cr_gfx && cr_on) cr_screen(p->obj, 0); cr_on = cr_focus = 0; cr_n = 1; return; }
        if ((cr_gfx = cr_screen(p->obj, 1))) { cr_on = 1; return; }
        if (!p->chain) panel_chain(p);
        GV g; gv_of(&g, p->obj); float k = G_ui[3]; if (!(k > 0.1f && k <= 1.01f)) k = 1.0f; k = 1.0f / k;
        float X = (cw - 1280.0f * k) * 0.5f + k * (p->gpx + (float)gnum(&g, "_x", 0) * p->gsx), Y = (ch - 720.0f * k) * 0.5f + k * (p->gpy + (float)gnum(&g, "_y", 0) * p->gsy), u = k * p->gsx;
        cr_s = u; cr_b[0] = X + CR_X * u; cr_b[1] = Y + CR_Y * u; cr_b[2] = 254 * u; cr_b[3] = CR_H * u; cr_on = 1; return;
    }
    cr_on = cr_focus = 0; cr_n = 1; st.d.fl_scan = 1;
}
static void craft_draw(u8 *cv) {
    struct dps *d = &st.d; if (!craft_ready) return;
    if (!cv || !bf_logged_in()) { cr_on = cr_focus = 0; cr_n = 1; return; }
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74);
    if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) return;
    cr_find(cw, ch);
    if (!cr_on || cr_gfx) return;
    if (!d->font || !d->tex) { if (!d->assets_tried || d->frames - d->assets_tried > 300) find_assets(cv); if (!d->font || !d->tex) return; }
    u32 c0 = *(u32 *)(cv + 0x88); float x0 = *(float *)(cv + 0x78), y0 = *(float *)(cv + 0x7c), s0 = cl_s; u8 *f0 = *(u8 **)(cv + 0x60);
    *(u8 **)(cv + 0x60) = d->font; cl_s = cr_s;
    static const wc *const T[7] = { u"Amount", u"-", 0, u"+", u"1", u"10", u"MAX" };
    float mx = (float)d->fl_mx, my = (float)d->fl_my, r[4]; wc t[12], *q;
    for (int k = 0; k < 7; k++) {
        cr_part(r, k); int hot = cl_in(mx, my, r); float ty = r[1] + r[3] * 0.5f - 8 * cr_s;
        if (k == 0) { text(cv, d->font, r[0], ty, T[0], 0.9f * cr_s, 230, 235, 240); continue; }
        if (k != 2) { cl_button(cv, d->font, d->tex, r, T[k], k == 6 && cr_n == CR_MAX ? 2 : 0, hot); continue; }
        if (cr_focus) cl_box(cv, d->tex, r, cr_s, 1.0f, 0.57f, 0.18f, 0.03f, 0.04f, 0.055f);
        else cl_box(cv, d->tex, r, cr_s, hot ? 1.0f : 0.44f, hot ? 1.0f : 0.71f, hot ? 1.0f : 0.86f, 0.03f, 0.04f, 0.055f);
        q = cr_n == CR_MAX ? wput(t, "max") : wint(t, cr_n); *q = 0;
        bf_centre(cv, d->font, r[0], ty, r[2], t, 0.95f * cr_s, 255, cr_n > 1 ? 190 : 255, cr_n > 1 ? 90 : 255);
    }
    cl_s = s0; *(u8 **)(cv + 0x60) = f0; *(u32 *)(cv + 0x88) = c0; *(float *)(cv + 0x78) = x0; *(float *)(cv + 0x7c) = y0;
}
static void cr_set(int n) { cr_n = n < 1 ? 1 : n > CR_LIMIT ? CR_LIMIT : n; }
static int craft_msg(MSG *m) {
    u32 id = m->message;
    if (id == 0x202 && cr_swallow) { cr_swallow = 0; m->message = 0; return 1; }
    if (!craft_ready || !cr_on || cr_gfx) return 0;
    if (id == 0x201 || id == 0x203) {
        float mx = (short)(m->lParam & 0xffff), my = (short)((m->lParam >> 16) & 0xffff), r[4]; int now = cr_n == CR_MAX ? CR_LIMIT : cr_n;
        cr_focus = 0;
        for (int k = 1; k < 7; k++) {
            cr_part(r, k); if (!cl_in(mx, my, r)) continue;
            if (k == 1) cr_set(now - 1); else if (k == 3) cr_set(now + 1); else if (k == 4) cr_n = 1; else if (k == 5) cr_n = 10; else if (k == 6) cr_n = CR_MAX;
            else { cr_focus = 1; cr_typed = 0; }
            cr_swallow = 1; m->message = 0; return 1;
        }
        /* a click on the tabs or the recipe list picks another recipe: start again at 1 (the click still reaches the game) */
        r[0] = cr_b[0] + (45 - CR_X) * cr_s; r[1] = cr_b[1] + (140 - CR_Y) * cr_s; r[2] = 362 * cr_s; r[3] = 290 * cr_s;
        if (cl_in(mx, my, r)) cr_n = 1;
        return 0;
    }
    if (cr_focus && (id == 0x100 || id == 0x101 || id == 0x102)) {          /* nothing typed here reaches the game */
        if (id == 0x100) {
            u32 vk = (u32)m->wParam; int c = vk >= '0' && vk <= '9' ? (int)vk - '0' : vk >= 0x60 && vk <= 0x69 ? (int)vk - 0x60 : -1;
            if (vk == 0x0d || vk == 0x1b) cr_focus = 0;
            else if (vk == 0x08) { cr_set(cr_n == CR_MAX ? 1 : cr_n / 10); cr_typed = cr_n > 1; }
            else if (c >= 0) { cr_set((cr_typed && cr_n != CR_MAX ? cr_n * 10 : 0) + c); cr_typed = 1; }
        }
        m->message = 0; return 1;
    }
    return 0;
}
