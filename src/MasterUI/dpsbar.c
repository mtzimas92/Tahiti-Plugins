/* The "DPS METER" bar at the top left of the screen (Data/GFx/MarvelHUD/partyHudPanel.gfx, made by screens): its arrow opens and closes the
   damage meter, which then hangs under the bar instead of being a window of its own. Without that movie the meter stays the movable window it was. */
static int db_tick, db_last;
static void dpsbar_draw(void) {
    struct dps *d = &st.d; if (!d->init || (db_tick++ % 6 && !st.unlocked)) return;
    int found = 0;
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i]; if (!same(p->key, "PartyPanel") || !alive(p)) continue;
        GV top, row, a, res; gv_of(&top, p->obj); gv_zero(&row); found = 1;
        int ok = ((fGvGet)gv_fn(top.oi, 0x20))(top.oi, (void *)top.v.u, "tbueDps", &row, gv_isobj(&top));
        if (!ok || !row.oi || (row.type & 0x8f) != 0x0a) { gv_rel(&row); break; }                 /* the stock movie */
        if (FOFF(F_DPS)) { gv_rel(&row); break; }
        if (!(gnum(&row, "tbueShown", 0) > 0)) { gv_set_num(&row, "tbueShown", 1); gv_set_bool(&row, "_visible", 1); db_last = -1; }       /* a new movie: shown, and set as it was */
        int open = gnum(&row, "open", 0) > 0;
        if (db_last < 0 || d->on != db_last) { if (open != d->on) { gv_num(&a, d->on); fl_inv(&row, &res, "setOpen", &a, 1); gv_rel(&res); } }
        else if (open != d->on) { d->on = open; dps_save_on(); }
        db_last = d->on;
        fl_inv(&row, &res, "point", &a, 0); gv_rel(&res);
        d->atx = (float)gnum(&row, "x", 0); d->aty = (float)gnum(&row, "y", 0); d->att = 1;
        gv_rel(&row); return;
    }
    d->att = 0; if (!found) d->fl_scan = 1;
}
