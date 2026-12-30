/* ---- health numbers on the target / boss bar: "current / max (pct%)" drawn as Flash text inside the game's own target panel ---- */
#ifndef MOCK
static void hlog(const char *s) { struct hpc *h = &st.h; if (h->loglen > (int)sizeof h->log - 200) return; while (*s && h->loglen < (int)sizeof h->log - 2) h->log[h->loglen++] = *s++; h->log[h->loglen++] = '\n'; h->log[h->loglen] = 0; }
static void hlog_num(const char *what, long long v) { char b[96]; char *p = put(b, what); *p++ = ' '; if (v < 0) { *p++ = '-'; v = -v; } p = pnum(p, v); *p = 0; hlog(b); }
static void hlog_write(void) { write_file("hp_log.txt", st.h.log, (u32)st.h.loglen); }
static int hp_is_target_class(u8 *cls) {            /* class name contains "TargetInfoPanel" (asked once per class) */
    struct hpc *h = &st.h;
    for (int i = 0; i < h->npos; i++) if (h->pos[i] == cls) return 1;
    for (int i = 0; i < h->nneg; i++) if (h->neg[i] == cls) return 0;
    FStr s = { 0, 0, 0 }; get_path_name(cls, &s, 0); int r = 0; const char *w = "TargetInfoPanel";
    if (s.data && s.num >= 16 && s.num <= 200) for (int i = 0; i + 15 <= s.num - 1 && !r; i++) { int k = 0; while (k < 15 && s.data[i + k] == (wc)w[k]) k++; if (k == 15) r = 1; }
    if (s.data) app_free((void *)s.data);
    if (r) { if (h->npos < 4) h->pos[h->npos++] = cls; } else if (h->nneg < HP_NEG) h->neg[h->nneg++] = cls;
    return r;
}
static void hp_scan(void) {
    struct hpc *h = &st.h;
    for (int i = 0, n = gobj_num; i < n; i++) {
        u8 *o = gobj_data[i]; if (!o) continue;
        u8 *cls = *(u8 **)(o + 0x50); if (!cls) continue;
        struct cls *c = lookup(cls); if (!c || c->kind != 1) continue;
        if (!gfx_ok(o) || !hp_is_target_class(cls)) continue;
        int known = 0, slot = -1;
        for (int j = 0; j < HP_N; j++) {
            struct panel t; t.obj = h->t[j].obj; t.cls = h->t[j].cls; t.idx = h->t[j].idx;
            if (h->t[j].obj && alive(&t)) { if (h->t[j].obj == o) known = 1; } else if (slot < 0) slot = j;
        }
        if (known || slot < 0) continue;
        h->t[slot].obj = o; h->t[slot].cls = cls; h->t[slot].idx = i; h->t[slot].lc = h->t[slot].lm = -2; h->t[slot].shown = -1; h->t[slot].lx = h->t[slot].ly = h->t[slot].lw = -1e9f; h->t[slot].lsz = 0;
        if (h->nlog < 6) { h->nlog++; hlog_num("target panel found at object", i); hlog_write(); }
    }
}
static int hp_get(const GV *mc, const char *name, GV *out) {      /* a child clip (fresh reference: gv_rel it) */
    gv_zero(out);
    int ok = ((fGvGet)gv_fn(mc->oi, 0x20))(mc->oi, (void *)mc->v.u, name, out, gv_isobj(mc));
    if (!ok || !out->oi || (out->type & 0x8f) != 0x0a) { gv_rel(out); return 0; }
    return 1;
}
static int hp_bool(const GV *mc, const char *name, int def) {
    GV t; gv_zero(&t);
    int ok = ((fGvGet)gv_fn(mc->oi, 0x20))(mc->oi, (void *)mc->v.u, name, &t, gv_isobj(mc));
    int r = (ok && (t.type & 0x8f) == 2) ? ((t.v.u & 0xff) != 0) : def; gv_rel(&t); return r;
}
static void hp_one(struct hpt *t) {
    struct hpc *h = &st.h;
    GV par; gv_of(&par, t->obj);
    GV ti; if (!hp_get(&par, "targetInfo_mc", &ti)) { if (h->nlog3 < 2) { h->nlog3++; hlog("panel has no targetInfo_mc clip"); hlog_write(); } return; }
    GV hb; if (!hp_get(&ti, "healthBar_mc", &hb)) { if (h->nlog3 < 2) { h->nlog3++; hlog("targetInfo_mc has no healthBar_mc clip"); hlog_write(); } gv_rel(&ti); return; }
    double cur = gnum(&hb, "m_currentValue", -1), max = gnum(&hb, "m_maxValue", -1);
    int vis = hp_bool(&hb, "_visible", 1);
    int show = vis && max >= 1 && cur >= 0 && cur <= max * 4 && max < 9e15;
    GV tf; int have = hp_get(&ti, "hpT", &tf);
    if (!have && show) {
        GV a[6], res; gv_str(&a[0], "hpT"); gv_num(&a[1], 17995); gv_num(&a[2], 0); gv_num(&a[3], 0); gv_num(&a[4], 300); gv_num(&a[5], 30);
        fl_inv(&ti, &res, "createTextField", a, 6); gv_rel(&res);
        have = hp_get(&ti, "hpT", &tf);
        if (have) { gv_set_bool(&tf, "selectable", 0); gv_set_bool(&tf, "html", 1); gv_set_str(&tf, "autoSize", "none"); gv_set_bool(&tf, "multiline", 0); }
        t->lc = t->lm = -2; t->shown = -1; t->lx = t->ly = t->lw = -1e9f; t->lsz = 0;
        if (h->nlog2 < 4) { h->nlog2++; hlog_num("text field made", have); hlog_num("  bar x*10", (long long)(gnum(&hb, "_x", 0) * 10)); hlog_num("  bar y*10", (long long)(gnum(&hb, "_y", 0) * 10));
            hlog_num("  bar width*10", (long long)(gnum(&hb, "_width", 0) * 10)); hlog_num("  bar height*10", (long long)(gnum(&hb, "_height", 0) * 10)); hlog_num("  health", (long long)cur); hlog_num("  max health", (long long)max); hlog_write(); }
    }
    if (have) {
        if (t->shown != show) { t->shown = show; gv_set_bool(&tf, "_visible", show); }
        if (show) {
            float bx = (float)gnum(&hb, "_x", 0), by = (float)gnum(&hb, "_y", 0), bw = (float)gnum(&hb, "_width", 0), bh = (float)gnum(&hb, "_height", 0);
            if (!(bw >= 60 && bw < 4000)) bw = 240; if (!(bh >= 2 && bh < 400)) bh = 12;
            int sz = (int)(bh * 0.85f + 0.5f); if (sz < 11) sz = 11; if (sz > 20) sz = 20;
            float th = sz * 1.5f, ty = by + bh * 0.5f - th * 0.5f;
            if (t->lw != bw || t->lsz != sz) { gv_set_num(&tf, "_width", bw); gv_set_num(&tf, "_height", th); t->lw = bw; t->lc = -2; }
            if (t->lx != bx) { gv_set_num(&tf, "_x", bx); t->lx = bx; }
            if (t->ly != ty) { gv_set_num(&tf, "_y", ty); t->ly = ty; }
            if (t->lc != cur || t->lm != max || t->lsz != sz) {
                t->lc = cur; t->lm = max; t->lsz = sz;
                long long c = (long long)(cur + 0.5), m = (long long)(max + 0.5); if (c > m) c = m;
                wc w[96], *p = w; int brief = m >= 100000000LL;                      /* 100M and up: 123M / 500M */
                p = brief ? wshort(p, c) : wint(p, c); p = wput(p, " / "); p = brief ? wshort(p, m) : wint(p, m); p = wput(p, "  (");
                { long long v = m > 0 ? c * 1000 / m : 0; if (v == 0 && c > 0) v = 1; p = wint(p, v / 10); if (v < 100) { *p++ = '.'; *p++ = (wc)('0' + v % 10); } *p++ = '%'; *p++ = ')'; } *p = 0;
                char s[400]; char *o = put(s, "<p align=\"center\"><font face=\""); o = put(o, st.d.fl_face[0] ? st.d.fl_face : "$RobotoBold"); o = put(o, "\" size=\""); o = iput(o, sz); o = put(o, "\" color=\"#FFFFFF\">"); o = nput(o, w); o = put(o, "</font></p>"); *o = 0;
                gv_set_str(&tf, "htmlText", s);
            }
        }
        gv_rel(&tf);
    }
    gv_rel(&hb); gv_rel(&ti);
}
static void hp_draw(void) {
    struct hpc *h = &st.h;
    if (!st.d.init) return;                              /* the meter sets up the shared pieces first */
    h->tick++;
    if (h->tick % 120 == 1) hp_scan();
    if (h->tick & 1) return;
    for (int j = 0; j < HP_N; j++) {
        struct panel t; t.obj = h->t[j].obj; t.cls = h->t[j].cls; t.idx = h->t[j].idx;
        if (!h->t[j].obj) continue;
        if (!alive(&t)) { h->t[j].obj = 0; continue; }
        hp_one(&h->t[j]);
    }
}
#else
static void hp_draw(void) { }
#endif
