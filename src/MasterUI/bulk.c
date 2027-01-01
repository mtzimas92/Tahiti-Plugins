/* SELL ALL and DONATE ALL in the vendor window (Data/GFx/MarvelHUD/vendorPanel.gfx, made by screens): the gear in the bag up to the picked rarity.
   The movie shows the buttons, the counts and the question; here the bag is counted and each item goes through the game's own sell or donate function, which asks the
   server once per item. The bag is read again before each one, so an item that was moved or put on in the meantime is left alone. */
#define BK_EVERY 4                                                           /* frames between two items */
#define bk_can_sell ((int (*)(u8 *, int, u64, u64))(MHO_BASE + 0x17dfa40))   /* player, avatar index, item, vendor: 14 = yes */
#define bk_can_donate ((int (*)(u8 *, int, u64, u64))(MHO_BASE + 0x17df400)) /* 16 = yes */
#define bk_sell ((u8 (*)(u8 *, int, u64))(MHO_BASE + 0x1830000))
#define bk_donate ((u8 (*)(u8 *, int, u64))(MHO_BASE + 0x1810e60))
int bulk_ready; int gear_tier(u8 *entity);
static u64 bk_id[BAG_SLOTS], bk_vendor; static int bk_n, bk_at, bk_kind, bk_tick, bk_c[2];
/* the gear in the bag up to the rarity. kind 1 or 2: puts the ids the vendor takes into out; 0: counts both kinds into bk_c. Returns how many */
static int bk_list(u8 *pl, u64 vendor, int limit, int kind, u64 *out) {
    static const struct { u64 sort, up; } A = { 7355168345148102960ull, 0 };   /* by rarity */
    u64 bag = 6731158030400100344ull, before = 0, so[12] = { 0 }; void *vec[4] = { (void *)&A, (void *)(&A + 1), (void *)(&A + 1), 0 }; int n = 0;
    if (!kind) bk_c[0] = bk_c[1] = 0;
    bf_scope_enter(&before, bf_game());
    ((void *(*)(void *, u64 *, u8 *, void *))(MHO_BASE + 0x177af80))(so, &bag, pl, vec);
    for (u8 **it = (u8 **)so[3]; it != (u8 **)so[4]; it++) {
        if (!*it || *(u32 *)(*it + 0x320) >= BAG_SLOTS) continue;
        int t = gear_tier(*it); u64 id = *(u64 *)(*it + 0x338); if (!t || t > limit) continue;
        if (!kind) { bk_c[0] += bk_can_sell(pl, 0, id, vendor) == 14; bk_c[1] += bk_can_donate(pl, 0, id, vendor) == 16; }
        else if (n < BAG_SLOTS && (kind == 1 ? bk_can_sell(pl, 0, id, vendor) == 14 : bk_can_donate(pl, 0, id, vendor) == 16)) out[n++] = id;
    }
    bag_free(so); bf_scope_leave(&before); return n;
}
static void bk_next(u8 *pl, u64 vendor, int limit) {
    u64 now[BAG_SLOTS], before = 0; int n = bk_list(pl, vendor, limit, bk_kind, now);
    while (bk_at < bk_n) {
        u64 id = bk_id[bk_at++]; int have = 0; for (int i = 0; i < n; i++) have |= now[i] == id;
        if (!have) continue;
        bf_scope_enter(&before, bf_game()); if (bk_kind == 1) bk_sell(pl, 0, id); else bk_donate(pl, 0, id); bf_scope_leave(&before);
        return;
    }
    bk_n = bk_at = 0;
}
static void bulk_draw(void) {
    if (!bulk_ready || !sort_ready || !bf_logged_in()) { bk_n = 0; return; }
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i]; if (!same(p->key, "VendorPanel") || !alive(p)) continue;
        if (!visible(p->obj)) { bk_n = 0; bk_tick = 0; return; }
        GV top, row, res, a[2]; gv_of(&top, p->obj);
        if (!ss_get(&top, "tbueBulk", &row) || !gv_isobj(&row)) { gv_rel(&row); return; }
        u8 *pl = bf_player(); u64 vendor = pl ? *(u64 *)(pl + 0x958) : 0; int limit = (int)gnum(&row, "limit", 0), go = (int)gnum(&row, "go", 0);
        if (vendor != bk_vendor) { bk_vendor = vendor; bk_n = 0; bk_tick = 0; }
        gv_set_bool(&row, "_visible", vendor != 0);
        if (vendor && limit >= 1 && limit <= 5) {
            if (go) {
                gv_set_num(&row, "go", 0);
                if (!bk_n && (go == 1 || go == 2)) {
                    bk_kind = go; bk_at = 0; bk_n = bk_list(pl, vendor, limit, go, bk_id);
                    char t[96], *q = put(t, go == 1 ? "sell all: " : "donate all: "); q = putn(q, bk_n); q = put(q, " items up to rarity "); q = putn(q, limit); *q = 0; dlog(t);
                }
            }
            if (bk_n && bk_tick % BK_EVERY == 0) bk_next(pl, vendor, limit);
            if (bk_tick % 20 == 0 || (int)gnum(&row, "ask", 0)) {
                gv_set_num(&row, "ask", 0); bk_list(pl, vendor, limit, 0, 0);
                gv_num(&a[0], bk_c[0]); gv_num(&a[1], bk_c[1]); fl_inv(&row, &res, "setCounts", a, 2); gv_rel(&res);
            }
            bk_tick++;
        }
        gv_rel(&row); return;
    }
    bk_n = 0;
}
