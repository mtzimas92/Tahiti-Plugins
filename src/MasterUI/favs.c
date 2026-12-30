/* The favorite heroes of the roster window. The window itself has the tab and the stars (Data/GFx/MarvelHUD/rosterPanel.gfx, made by screens);
   here the list, ",0xID,0xID,", is handed over when the window is made and kept in roster_favorites.txt in Plugins/Tahiti when it changes. */
#define FV_N 4096
static char fv_t[FV_N]; static int fv_loaded, fv_tick;
static void fv_load(void) {
    static char f[FV_N]; fv_loaded = 1; if (!file_path("roster_favorites.txt")) return;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x80000000u, 1, 0, 3, 0x80, 0); if (h == (void *)-1) return;
    u32 got = 0; ((fIO)imp_ReadFile)(h, f, sizeof f - 1, &got, 0); ((fClose)imp_CloseHandle)(h);
    int n = 0; for (u32 i = 0; i < got && i < sizeof f - 1; i++) { char c = f[i]; if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || c == 'x' || c == ',') fv_t[n++] = c; }
    fv_t[n] = 0; if (n && (fv_t[0] != ',' || fv_t[n - 1] != ',')) fv_t[0] = 0;
}
static int fv_read(const GV *top, char *out) {                              /* the window's list; its length, -1 if there is none */
    GV v; int n = 0; if (((gv_zero(&v), ((fGvGet)gv_fn(top->oi, 0x20))(top->oi, (void *)top->v.u, "tbueFavs", &v, gv_isobj(top))), v.type & 0x0f) == 6 && v.v.s) {
        const char *p = (v.type & 0x40) ? *(const char **)v.v.s : v.v.s; if (p) while (*p && n < FV_N - 1) out[n++] = *p++;
    } else if ((v.type & 0x0f) == 7 && v.v.s) {
        const wc *p = (v.type & 0x40) ? *(const wc **)v.v.s : (const wc *)v.v.s; if (p) while (*p && n < FV_N - 1) out[n++] = (char)*p++;
    } else n = -1;
    gv_rel(&v); if (n >= 0) out[n] = 0; return n;
}
static void favs_draw(void) {
    if (!bf_logged_in() || fv_tick++ % 10) return;
    static char now[FV_N];
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i]; if (!same(p->key, "RosterPanel") || !alive(p)) continue;
        GV top, a, res; gv_of(&top, p->obj); int n = fv_read(&top, now); if (n < 0) return;      /* not our window */
        if (!fv_loaded) fv_load();
        if (!(gnum(&top, "tbueLoaded", 0) > 0)) { gv_str(&a, fv_t); fl_inv(&top, &res, "tbueSetFavs", &a, 1); gv_rel(&res); gv_set_num(&top, "tbueLoaded", 1); return; }
        if (same(now, fv_t)) return;
        for (int k = 0; k <= n; k++) fv_t[k] = now[k];
        write_file("roster_favorites.txt", fv_t, (u32)n); return;
    }
    st.d.fl_scan = 1;
}
