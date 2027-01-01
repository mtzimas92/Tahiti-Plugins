/* ---- DPS meter: reads the client's own damage meter and draws a small panel on the game canvas ---- */
/* UCanvas (Win64 2.16a): +0x60 Font, +0x68/+0x6c Org, +0x70/+0x74 Clip (size), +0x78/+0x7c Cur (pen), +0x88 DrawColor */
typedef MS void (*fTile)(u8 *cv, u8 *tex, float x, float y, float z, float xl, float yl, float u, float v, float ul, float vl, const float *col, u32 blend);
typedef MS void (*fPrint)(u8 *cv, int draw, int *xl, int *yl, u8 *font, float sx, float sy, u32 flag, const wc *text, const void *info);
typedef MS void (*fColor)(u8 *cv, u32 r, u32 g, u32 b, u32 a);
typedef MS int (*fQpc)(long long *v);
typedef MS void (*fUpdate)(u8 *meter, u8 *results);
typedef MS void (*fVirt)(u8 *obj, u8 *canvas);
#ifndef MOCK
#define P_TILE ((fTile)canvas_tile)
#define P_PRINT ((fPrint)canvas_print)
#define P_COLOR ((fColor)canvas_color)
#define P_UPDATE ((fUpdate)orig_update)
#else
extern fTile m_tile; extern fPrint m_print; extern fColor m_color; extern fUpdate m_update;
#define P_TILE m_tile
#define P_PRINT m_print
#define P_COLOR m_color
#define P_UPDATE m_update
#endif
#define DPS_IDLE 3
#define DPS_GAP 10

static void buff_draw(u8 *cv);
static void closet_draw(u8 *cv);
static void search_draw(u8 *cv);
static void craft_draw(u8 *cv);
static void bulk_draw(void);
static void favs_draw(void);
static void dpsbar_draw(void);
static void hp_draw(void);
static int cur_key(const char *k) { return k[0] == 'C' && k[1] == 'u' && k[2] == 'r' && k[3] == 's' && k[4] == 'o' && k[5] == 'r' && k[6] == '_'; }
static int is_dps_key(const char *k) { return (k[0] == 'D' && k[1] == 'P' && k[2] == 'S' && k[3] == '_') || (k[0] == 'X' && k[1] == 'P' && k[2] == '_') || (k[0] == 'B' && k[1] == 'u' && k[2] == 'f' && k[3] == 'f' && k[4] == '_') || cur_key(k); }   /* settings kept in the layout file that are not panel positions */
static long long ticks(void) { long long v = 0; ((fQpc)imp_QueryPerformanceCounter)(&v); return v; }

/* when the log is full the older half is dropped; it never grows past its end */
static void dlog(const char *s) {
    struct dps *d = &st.d; const int cap = (int)sizeof d->log; int n = 0; while (s[n] && n < 200) n++;
    if (d->loglen < 0 || d->loglen > cap - 1) d->loglen = 0;
    if (d->loglen + n + 2 > cap) { int keep = cap / 2, from = d->loglen - keep; if (from < 0) { from = 0; keep = 0; } for (int i = 0; i < keep; i++) d->log[i] = d->log[from + i]; d->loglen = keep; }
    for (int i = 0; i < n; i++) d->log[d->loglen++] = s[i];
    d->log[d->loglen++] = '\n'; d->log[d->loglen] = 0;
}
static void dlog_num(const char *what, long long v) {
    char b[96]; char *p = put(b, what); p = put(p, " "); if (v < 0) *p++ = '-', v = -v;
    char t[24]; int n = 0; do t[n++] = '0' + v % 10, v /= 10; while (v); while (n) *p++ = t[--n]; *p = 0; dlog(b);
}
static void dps_write_log(void) { struct dps *d = &st.d;
    if (d->meter) { dlog_num("meter calls", d->ncalls); dlog_num("meter +0x60", *(long long *)(d->meter + 0x60)); dlog_num("meter +0x68", *(long long *)(d->meter + 0x68)); dlog_num("meter +0x70", *(int *)(d->meter + 0x70)); dlog_num("meter +0x38", *(long long *)(d->meter + 0x38)); }
    else dlog_num("meter calls (no meter yet)", d->ncalls); write_file("dps_log.txt", d->log, (u32)d->loglen); }

static int objname(u8 *o, char *out, int n) {
    FStr s = { 0, 0, 0 }; get_path_name(o, &s, 0);
    if (!s.data || s.num < 2) { if (s.data) app_free((void *)s.data); out[0] = 0; return 0; }
    int k = 0; for (int i = 0; i < s.num - 1 && k < n - 1; i++) out[k++] = (char)s.data[i];
    out[k] = 0; app_free((void *)s.data); return k;
}
static int ends(const char *s, const char *w) { int a = 0, b = 0; while (s[a]) a++; while (w[b]) b++; if (b > a) return 0; for (int i = 0; i < b; i++) if (s[a - b + i] != w[i]) return 0; return 1; }

/* find a font and a plain white texture among the engine objects */
static void find_assets(u8 *cv) {
    struct dps *d = &st.d; int bestf = 0, bestt = 0, nf = 0, nt = 0, nprobe = 0; char nm[200];
    d->assets_tried = d->frames;
    for (int i = 0, n = gobj_num; i < n; i++) {
        u8 *o = gobj_data[i]; if (!o) continue;
        u8 *cls = *(u8 **)(o + 0x50); if (!cls) continue;
        struct cls *c = lookup(cls); if (!c || (c->kind != 3 && c->kind != 4)) continue;
        if (!objname(o, nm, sizeof nm)) continue;
        if (c->kind == 3) {
            int sc = has(nm, "dincondbold-14") ? 6 : ends(nm, ".SmallFont") ? 5 : ends(nm, ".TinyFont") ? 4 : has(nm, "smallfont") ? 3 : has(nm, "tinyfont") ? 2 : has(nm, "font") ? 1 : 0;
            if (nf++ < 40) { char b[240]; char *p = put(b, "font "); p = put(p, nm); *p = 0; dlog(b); }
            if (has(nm, "strat2bold28")) d->font2 = o;
            if (sc > bestf) bestf = sc, d->font = o;
        } else {
            int sc = ends(nm, ".WhiteSquareTexture") ? 5 : ends(nm, ".DefaultTexture") ? 3 : ends(nm, "WhiteTexture") ? 4 : ends(nm, ".White") ? 4 : 0;
            if (sc || (has(nm, "white") && nt < 12)) { if (nt++ < 12) { char b[240]; char *p = put(b, "tex "); p = put(p, nm); *p = 0; dlog(b); } }
            if ((has(nm, "frame") || has(nm, "hex") || has(nm, "panel") || has(nm, "window") || has(nm, "backg")) && nprobe++ < 60) { char b[240]; char *p = put(b, "ui-tex "); p = put(p, nm); *p = 0; dlog(b); }
            if (sc > bestt) bestt = sc, d->tex = o;
        }
    }
    if (!d->font) { u8 *f = *(u8 **)(cv + 0x60); if (f) d->font = f, dlog("font: using the canvas font"); }
    dlog_num("fonts seen", nf); dlog_num("font score", bestf); dlog_num("texture score", bestt);
    if (d->font) { objname(d->font, nm, sizeof nm); char b[240]; char *p = put(b, "chosen font "); p = put(p, nm); *p = 0; dlog(b); }
    if (d->tex) { objname(d->tex, nm, sizeof nm); char b[240]; char *p = put(b, "chosen texture "); p = put(p, nm); *p = 0; dlog(b); }
    dps_write_log();
}

static void hist_load(void);
static void dps_init(void) {
    struct dps *d = &st.d; load_layout();
    d->init = 1; d->drag = -1; d->lay_pos = layout_for("DPS_Meter"); d->lay_on = layout_for("DPS_On");
    d->on = d->lay_on >= 0 && st.lay[d->lay_on].dx == 1;
    if (FOFF(F_DPS)) d->on = 0;
    d->fl_on = !(d->lay_on >= 0 && st.lay[d->lay_on].dy == 2);
    d->lay_size = layout_for("DPS_Size"); d->zoom = d->lay_size >= 0 && st.lay[d->lay_size].dx >= 0.5f ? st.lay[d->lay_size].dx : 1.0f; if (d->zoom > 3.0f) d->zoom = 3.0f; copy(d->fl_face, "$RobotoBold", sizeof d->fl_face);
    long long f = 0; ((MS int (*)(long long *))imp_QueryPerformanceFrequency)(&f); d->freq = f > 0 ? f : 10000000;
    d->lay_mode = layout_for("DPS_Mode"); d->srv = d->lay_mode >= 0 && st.lay[d->lay_mode].dx == 1; { int m = d->lay_mode >= 0 ? (int)st.lay[d->lay_mode].dy : 0; d->cmp = m & 1; d->view = (m >> 1) & 1; } d->hh = 104;
    hist_load();
    dlog("dps init");
}
static void dps_save_on(void) { struct dps *d = &st.d; if (d->lay_on >= 0) { st.lay[d->lay_on].dx = d->on; st.lay[d->lay_on].dy = d->fl_on ? 0 : 2; save_layout(); } }
static void dps_save_mode(void) { struct dps *d = &st.d; if (d->lay_mode >= 0) { st.lay[d->lay_mode].dx = d->srv ? 1 : 0; st.lay[d->lay_mode].dy = (float)((d->cmp ? 1 : 0) + (d->view ? 2 : 0)); save_layout(); } }
static void dps_save_size(void) { struct dps *d = &st.d; if (d->lay_size >= 0) { st.lay[d->lay_size].dx = d->zoom; st.lay[d->lay_size].dy = 0; save_layout(); } }
static void mcopy(void *d_, const void *s_, u32 n) { u8 *a = d_; const u8 *b = s_; while (n--) *a++ = *b++; }
static void dlock(struct dps *d) { while (_InterlockedExchange((volatile long *)&d->lk, 1)) { } }
static void dunlock(struct dps *d) { _InterlockedExchange((volatile long *)&d->lk, 0); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
/* skill names: the power prototype's id (at +8 of the prototype) looked up in the table built from the game's own data (tools/skills.py) */

static u64 rd64(const u8 *p) { return (u64)*(const u32 *)p | ((u64)*(const u32 *)(p + 4) << 32); }
static const char *skill_name(u64 id) {
    u32 n = *(const u32 *)skill_blob; const u8 *e = skill_blob + 8; const char *pool = (const char *)(e + (u64)n * 12);
    u32 lo = 0, hi = n;
    while (lo < hi) { u32 m = (lo + hi) / 2; u64 v = rd64(e + (u64)m * 12);
        if (v == id) return pool + *(const u32 *)(e + (u64)m * 12 + 8);
        if (v < id) lo = m + 1; else hi = m; }
    return 0;
}
static struct sk *sk_slot(struct sk *t, int *n, const char *name) {
    for (int i = 0; i < *n; i++) if (streq(t[i].name, name)) return &t[i];
    if (*n >= NSK - 1 && !streq(name, "Other skills")) return sk_slot(t, n, "Other skills");
    if (*n >= NSK) return &t[NSK - 1];
    struct sk *s = &t[(*n)++]; u8 *z = (u8 *)s; for (u32 i = 0; i < sizeof *s; i++) z[i] = 0; copy(s->name, name, sizeof s->name); return s;
}
static void sk_sort(struct sk *v, int n) {
    for (int i = 1; i < n; i++) { struct sk t; mcopy(&t, &v[i], sizeof t); int j = i - 1; while (j >= 0 && v[j].dmg < t.dmg) { mcopy(&v[j + 1], &v[j], sizeof t); j--; } mcopy(&v[j + 1], &t, sizeof t); }
}
/* the factor the server attached to the last hit on each target (1 when it sent none) */
static void fac_set(u64 id, float f) {
    struct dps *d = &st.d;
    for (int i = 0; i < 64; i++) if (d->fmap[i].id == id) { d->fmap[i].f = f; return; }
    int k = d->fpos++ & 63; d->fmap[k].id = id; d->fmap[k].f = f;
}
static float fac_get(u64 id) { struct dps *d = &st.d; if (id) for (int i = 0; i < 64; i++) if (d->fmap[i].id == id) return d->fmap[i].f; return 1.0f; }
/* called around every hit the game feeds the meter: how much the meter's own total moved tells whether (and by how much) this hit counted.
   The game empties that total as soon as every target is dead, so the running totals are kept here (cacc as shown, sacc as the server applied it).
   A new fight starts after DPS_GAP seconds without a hit; that is decided HERE, once, and dps_track follows it */
static void sk_hit(u64 flags, u8 *proto, long long before, long long after, float fac) {
    struct dps *d = &st.d; long long now = ticks(), delta = after < before ? after : after - before; int split = 0;
    if (delta <= 0) return;
    if (d->sk_tlast && d->freq > 0 && now - d->sk_tlast > (long long)DPS_GAP * d->freq) split = 1;
    const char *nm = 0;
    if ((u64)proto > 0x10000 && !((u64)proto & 7) && ((u64)proto >> 47) == 0 && (*(u64 *)proto >> 40) == 0x7f) nm = skill_name(*(u64 *)(proto + 8));
    if (!(fac > 0.000001f && fac < 1000.0f)) fac = 1.0f;
    dlock(d);
    if (split && !d->split_req) {                                                    /* one split at a time: a second one before dps_track ran joins the new fight */
        d->split_req = 1; d->split_before = d->cacc; d->spend = d->sacc; d->split_t = d->sk_tlast; d->split_now = now;
        if (d->ntab > 0 && !d->pend_ok) { mcopy(d->pend, d->tab, sizeof d->tab); d->npend = d->ntab; d->pend_ok = 1; d->ntab = 0; }   /* keep the old fight's skills for dps_finish */
    }
    if (delta > 0) {
        struct sk *k = sk_slot(d->tab, &d->ntab, nm ? nm : "Other");
        double sd = (double)delta * (double)fac;
        k->hits++; if (flags & 0x80) k->brutals++; else if (flags & 8) k->crits++; k->dmg += delta; k->sdmg += sd;
        d->sacc += sd; d->cacc += delta; d->sk_tlast = now;
    }
    dunlock(d);
}
static void sk_record(u64 flags, u8 *proto, long long before, long long after) { sk_hit(flags, proto, before, after, 1.0f); }
static void sk_take(struct hent *h) {                                      /* the skills of the fight that just ended; empties where they came from */
    struct dps *d = &st.d; dlock(d);
    if (d->pend_ok) { mcopy(h->sk, d->pend, sizeof d->pend); h->n = d->npend; d->pend_ok = 0; }
    else { mcopy(h->sk, d->tab, sizeof d->tab); h->n = d->ntab; d->ntab = 0; }
    dunlock(d);
    sk_sort(h->sk, h->n);
}
static void dps_reset(void) {
    struct dps *d = &st.d;
    d->active = 0; d->has_last = 0; d->fcur = 0; d->fdur = 0; d->cur = 0; d->scur = 0; d->sfcur = 0;
    dlock(d); d->ntab = 0; d->pend_ok = 0; d->split_req = 0; d->sbase = d->sacc; d->base = d->lastraw = d->cacc; d->sk_tlast = 0; d->npl = 0; d->pl_t0 = d->pl_tlast = d->pl_dmg = 0; d->pl_sdmg = 0; dunlock(d);
}
/* the last 10 fights, newest first, kept in dps_history.txt in Plugins/Tahiti: "damage milliseconds serverdamage", then one "T hits crits brutals damage serverdamage name" line per skill
   (older files: no server damage, and "S hits crits brutals damage name") */
static const char *pll(const char *s, long long *o) { while (*s == ' ' || *s == '\t') s++; if (*s < '0' || *s > '9') return 0; long long v = 0; while (*s >= '0' && *s <= '9') { if (v < (1LL << 55)) v = v * 10 + (*s - '0'); s++; } *o = v; return s; }
static char *pnum(char *p, long long v) { char t[24]; int n = 0; if (v < 0) v = 0; do t[n++] = (char)('0' + v % 10), v /= 10; while (v); while (n) *p++ = t[--n]; return p; }
static void hist_save(void) {
    struct dps *d = &st.d; char *p = d->hbuf;
    for (int i = 0; i < d->nhist; i++) {
        if (p - d->hbuf > (int)sizeof d->hbuf - 400) break;
        p = pnum(p, d->hist[i].dmg); *p++ = ' '; p = pnum(p, d->hist[i].ms); *p++ = ' '; p = pnum(p, d->hist[i].sdmg); *p++ = '\n';
        for (int k = 0; k < d->hist[i].n; k++) { struct sk *q = &d->hist[i].sk[k]; if (p - d->hbuf > (int)sizeof d->hbuf - 200) break;
            *p++ = 'T'; *p++ = ' '; p = pnum(p, q->hits); *p++ = ' '; p = pnum(p, q->crits); *p++ = ' '; p = pnum(p, q->brutals); *p++ = ' '; p = pnum(p, q->dmg); *p++ = ' '; p = pnum(p, (long long)(q->sdmg + 0.5)); *p++ = ' '; p = put(p, q->name); *p++ = '\n'; }
    }
    write_file("dps_history.txt", d->hbuf, (u32)(p - d->hbuf));
}
static void hist_load(void) {
    struct dps *d = &st.d; d->nhist = 0;
    if (!file_path("dps_history.txt")) return;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x80000000u, 1, 0, 3, 0x80, 0);
    if (h == (void *)-1) return;
    u32 got = 0; ((fIO)imp_ReadFile)(h, d->hbuf, sizeof d->hbuf - 1, &got, 0); ((fClose)imp_CloseHandle)(h);
    d->hbuf[got < sizeof d->hbuf ? got : 0] = 0;
    const char *p = d->hbuf;
    while (*p) {
        const char *q = p;
        if (*p >= '0' && *p <= '9') {
            long long a, b, c = -1; q = pll(p, &a); if (q) q = pll(q, &b); if (!q) break;
            { const char *q2 = pll(q, &c); if (q2) q = q2; else c = a; }
            if (d->nhist >= 10) break;
            d->hist[d->nhist].dmg = a; d->hist[d->nhist].ms = b; d->hist[d->nhist].sdmg = c; d->hist[d->nhist].n = 0; d->nhist++;
        } else if ((*p == 'S' || *p == 'T') && d->nhist > 0) {
            struct hent *e = &d->hist[d->nhist - 1]; long long a, b, c, dm, sm; q = pll(p + 1, &a); if (q) q = pll(q, &b); if (q) q = pll(q, &c); if (q) q = pll(q, &dm); sm = dm; if (q && *p == 'T') q = pll(q, &sm);
            if (q && e->n < NSK) { while (*q == ' ') q++; struct sk *k = &e->sk[e->n++]; int i = 0; while (*q && *q != '\n' && i < (int)sizeof k->name - 1) k->name[i++] = *q++; k->name[i] = 0;
                k->hits = (u32)a; k->crits = (u32)b; k->brutals = (u32)c; k->dmg = dm; k->sdmg = (double)sm; }
        }
        while (*q && *q != '\n') q++; p = *q ? q + 1 : q;
    }
}
static void hist_push(long long dmg, long long ticks_, const struct hent *src, long long sdmg) {
    struct dps *d = &st.d; long long ms = ticks_ * 1000 / (d->freq > 0 ? d->freq : 1);
    if (dmg <= 0 || ms < 500) return;
    for (int i = 9; i > 0; i--) mcopy(&d->hist[i], &d->hist[i - 1], sizeof d->hist[0]);
    mcopy(&d->hist[0], src, sizeof d->hist[0]);
    d->hist[0].dmg = dmg; d->hist[0].ms = ms; d->hist[0].sdmg = sdmg; if (d->nhist < 10) d->nhist++;
    hist_save();
}
static void dps_finish(void) {
    struct dps *d = &st.d;
    if (d->active) {
        struct hent h; sk_take(&h);
        if (d->cur > 0) { d->has_last = 1; d->fcur = d->cur; d->sfcur = d->scur; d->fdur = d->tlast - d->t0; hist_push(d->cur, d->tlast - d->t0, &h, d->scur); }
    }
    d->active = 0;
}
static long long sround(double v) { return v > 0 ? (long long)(v + 0.5) : 0; }
static void dps_track(long long now) {
    struct dps *d = &st.d;
    dlock(d); int sr = d->split_req; long long sb = d->split_before, stl = d->split_t, sn = d->split_now, raw = d->cacc, last = d->sk_tlast; double sp = d->spend, sa = d->sacc; d->split_req = 0; dunlock(d);
    if (sr) {                                                                /* sk_hit saw a new fight begin: close the old one as it stood before that hit */
        if (d->active) { d->cur = sb - d->base; if (d->cur < 0) d->cur = 0; d->scur = sround(sp - d->sbase); if (stl > d->t0) d->tlast = stl; dps_finish(); }
        d->base = sb; d->sbase = sp; d->lastraw = sb; d->active = 1; d->t0 = sn; d->tlast = sn;
    }
    if (raw > d->lastraw) {
        if (!d->active) { d->active = 1; d->t0 = now; d->base = d->lastraw; }
        d->tlast = now;
    }
    d->lastraw = raw;
    if (!d->active) return;
    d->cur = raw - d->base; if (d->cur < 0) d->cur = 0;
    d->scur = sround(sa - d->sbase);
    if (now - d->tlast > (long long)DPS_GAP * d->freq && last && now - last > (long long)DPS_GAP * d->freq) { dps_finish(); d->base = raw; d->sbase = sa; }     /* over: goes to the list of last fights */
}

static wc *wput(wc *p, const char *s) { while (*s) *p++ = (wc)*s++; return p; }
static wc *wint(wc *p, long long v) {
    char t[24]; int n = 0; if (v < 0) *p++ = '-', v = -v;
    do t[n++] = '0' + v % 10, v /= 10; while (v);
    for (int i = n - 1; i >= 0; i--) { *p++ = (wc)t[i]; if (i > 0 && i % 3 == 0) *p++ = ','; }
    return p;
}
static wc *wshort(wc *p, long long v) {              /* 950, 12.3K, 4.56M, 1.23B */
    if (v < 1000) return wint(p, v);
    long long unit = v >= 1000000000LL ? 1000000000LL : v >= 1000000 ? 1000000 : 1000; const char *suf = unit == 1000 ? "K" : unit == 1000000 ? "M" : "B";
    long long whole = v / unit, frac = (v % unit) * 100 / unit;
    p = wint(p, whole); if (whole < 100) { *p++ = '.'; *p++ = (wc)('0' + frac / 10); if (whole < 10) *p++ = (wc)('0' + frac % 10); }
    return wput(p, suf);
}
static wc *wtime(wc *p, long long secs) { p = wint(p, secs / 60); *p++ = ':'; *p++ = (wc)('0' + (secs % 60) / 10); *p++ = (wc)('0' + secs % 10); return p; }

static void tile_part(u8 *cv, u8 *tex, float x, float y, float w, float h, float ul, float vl, float r, float g, float b, float a) {   /* ul, vl: how many of the texture's pixels to show */
    float col[4] = { r, g, b, a };
    float ox = *(float *)(cv + 0x68), oy = *(float *)(cv + 0x6c);
    *(float *)(cv + 0x78) = x - ox; *(float *)(cv + 0x7c) = y - oy;
    float z = *(float *)(cv + 0x80); if (!(z > 0.0f)) z = 1.0f;
    P_TILE(cv, tex, x, y, z, w, h, 0.0f, 0.0f, ul, vl, col, 2);
}
static void tile(u8 *cv, u8 *tex, float x, float y, float w, float h, float r, float g, float b, float a) { tile_part(cv, tex, x, y, w, h, 1.0f, 1.0f, r, g, b, a); }   /* a plain colour: one pixel */
/* text with letters the game's font lacks (UniText.cpp); gives back how wide it is */
static float uni_text(u8 *cv, u8 *font, float x, float y, const wc *t, float sc, int draw, u32 r, u32 g, u32 b) {
    int xl = 0, yl = 0; u8 info[0x40]; for (int i = 0; i < 0x40; i++) info[i] = 0;
    P_PRINT(cv, 0, &xl, &yl, font, sc, sc, 0, u"A", info);                 /* as tall as the game's own letters */
    int size = (int)((float)yl * 0.85f + 0.5f); float w = 0, fr = (float)r / 255.0f, fg = (float)g / 255.0f, fb = (float)b / 255.0f; u8 *tex = st.d.tex;
    if (size < 9) size = 9;
    x = (float)(int)x; y = (float)(int)y;                                  /* whole pixels, or the letters blur */
    for (; *t; t++) {
        struct uni_glyph u; if (!uni_get(*t, size, &u)) continue;
        if (draw && tex) for (int i = 0; i < u.count; i++) { const struct uni_rect *q = &u.rects[i]; tile(cv, tex, x + w + q->x, y + q->y, q->w, q->h, fr * fr, fg * fg, fb * fb, q->alpha); }
        w += (float)u.advance;
    }
    return w;
}
static void text(u8 *cv, u8 *font, float x, float y, const wc *t, float sc, u32 r, u32 g, u32 b) {
    if (uni_need(t)) { uni_text(cv, font, x, y, t, sc, 1, r, g, b); return; }
    float ox = *(float *)(cv + 0x68), oy = *(float *)(cv + 0x6c);
    int xl = 0, yl = 0; u8 info[0x40]; for (int i = 0; i < 0x40; i++) info[i] = 0;
    *(float *)(cv + 0x78) = x - ox; *(float *)(cv + 0x7c) = y - oy;
    P_COLOR(cv, r, g, b, 255);
    P_PRINT(cv, 1, &xl, &yl, font, sc, sc, 0, t, info);
}


/* ---- text drawn by the game's own Flash movie (the way the health bar text is), crisp at any size ---- */
/* ---- text for the Flash layer (outside the MOCK switch so the tests can call it) ---- */
static char *iput(char *o, int v) { char t[12]; int n = 0; if (v < 0) *o++ = '-', v = -v; do t[n++] = '0' + v % 10, v /= 10; while (v); while (n) *o++ = t[--n]; return o; }
/* put / nput with an end: nothing is written at or past e, so text that is too long is cut instead of running off the buffer */
static char *bput(char *o, const char *e, const char *s) { while (*s && o < e) *o++ = *s++; return o; }
static char *bnput(char *o, const char *e, const wc *w) { while (*w && o < e) *o++ = (char)*w++; return o; }
/* the HTML of one text field: always closed, and never longer than cap - 1 (text that is too long is cut) */
static void fl_html(char *h, int cap, const char *face, int sz, const char *rgb, int centred, const wc *w) {
    const char *he = h + cap - 1, *te = he - 11;                               /* te: where the text has to stop so that "</font></p>" still fits */
    char *o = centred == 2 ? bput(h, te, "<p align=\"right\">") : centred ? bput(h, te, "<p align=\"center\">") : h;
    o = bput(o, te, "<font face=\""); o = bput(o, te, face); o = bput(o, te, "\" size=\""); if (o + 12 < te) o = iput(o, sz);
    o = bput(o, te, "\" color=\"#"); o = bput(o, te, rgb); o = bput(o, te, "\">"); o = bnput(o, te, w);
    o = bput(o, he, "</font>"); if (centred) o = bput(o, he, "</p>"); *o = 0;
}
#ifndef MOCK
typedef MS int (*fGvSet)(void *oi, void *pd, const char *name, const GV *v, int dobj);
typedef MS int (*fGvInv)(void *oi, void *pd, GV *res, const char *name, const GV *args, long long n, int dobj);
static void tfname(char *o, int i) {
    if (i < NT) { o[0] = 'd'; o[1] = 'p'; o[2] = 's'; o[3] = 'T'; o[4] = (char)('0' + i / 10); o[5] = (char)('0' + i % 10); o[6] = 0; }
    else if (i < NT + NL) { i -= NT; o[0] = 'l'; o[1] = 'o'; o[2] = 'o'; o[3] = 't'; o[4] = 'T'; o[5] = (char)('0' + i / 100); o[6] = (char)('0' + (i / 10) % 10); o[7] = (char)('0' + i % 10); o[8] = 0; }   /* the loot panel's own fields */
    else { i -= NT + NL; o[0] = 'b'; o[1] = 'o'; o[2] = 'x'; o[3] = 'T'; o[4] = (char)('0' + i / 10); o[5] = (char)('0' + i % 10); o[6] = 0; }   /* the unlock overlay's labels */
}
static void *gv_fn(void *oi, int off) { return *(void **)(*(u8 **)oi + off); }
static void gv_zero(GV *g) { g->lead[0] = g->lead[1] = 0; g->oi = 0; g->type = 0; g->pad = 0; g->v.u = 0; g->aux = 0; }
static int gv_isobj(const GV *t) { return (t->type & 0x8f) == 0x0a; }
static void gv_num(GV *g, double x) { gv_zero(g); g->type = 5; g->v.d = x; }
static void gv_str(GV *g, const char *s) { gv_zero(g); g->type = 6; g->v.s = s; }   /* VT_String: narrow, NUL-terminated */
static void gv_bool(GV *g, int b) { gv_zero(g); g->type = 2; g->v.u = b ? 1 : 0; }
static void gv_of(GV *g, const u8 *o) { gv_zero(g); g->lead[0] = *(const u64 *)(o + 0x60); g->lead[1] = *(const u64 *)(o + 0x68); g->oi = *(void **)(o + 0x70); g->type = *(const u32 *)(o + 0x78); g->v.u = *(const u64 *)(o + 0x80); }
static int gv_set(const GV *t, const char *n, const GV *v) { return ((fGvSet)gv_fn(t->oi, 0x28))(t->oi, (void *)t->v.u, n, v, gv_isobj(t)); }
static void gv_set_num(const GV *t, const char *n, double x) { GV v; gv_num(&v, x); gv_set(t, n, &v); }
static void gv_set_bool(const GV *t, const char *n, int b) { GV v; gv_bool(&v, b); gv_set(t, n, &v); }
static void gv_set_str(const GV *t, const char *n, const char *s) { GV v; gv_str(&v, s); gv_set(t, n, &v); }
static char *nput(char *o, const wc *w) { while (*w) *o++ = (char)*w++; return o; }
static int fl_find(void) { for (int j = 0; j < st.np; j++) if (alive(&st.p[j]) && same(st.p[j].key, "PlayerHUDPanel")) return j; return -1; }
static int fl_inv(const GV *par, GV *res, const char *name, const GV *a, int n) { gv_zero(res); return ((fGvInv)gv_fn(par->oi, 0x30))(par->oi, (void *)par->v.u, res, name, a, n, gv_isobj(par)); }
static void fl_probe(const GV *par) {
    GV res, a[6]; int ok;
    ok = fl_inv(par, &res, "getNextHighestDepth", a, 0); dlog_num("probe getNextHighestDepth ok", ok); dlog_num("  type", res.type); dlog_num("  value", (long long)res.v.d);
    ok = fl_inv(par, &res, "toString", a, 0); dlog_num("probe toString ok", ok); dlog_num("  type", res.type); if ((res.type & 0x8f) == 6 && res.v.s) dlog(res.v.s);
    gv_str(&a[0], "dpsProbeMC"); gv_num(&a[1], 18000);
    ok = fl_inv(par, &res, "createEmptyMovieClip", a, 2); dlog_num("probe createEmptyMovieClip ok", ok); dlog_num("  type", res.type);
    if ((res.type & 0x8f) >= 6) {
        GV mc = res; GV b[6]; gv_str(&b[0], "dpsProbeTF"); gv_num(&b[1], 1); gv_num(&b[2], 0); gv_num(&b[3], 0); gv_num(&b[4], 200); gv_num(&b[5], 40);
        ok = fl_inv(&mc, &res, "createTextField", b, 6); dlog_num("probe TF on child ok", ok); dlog_num("  type", res.type);
    }
    gv_str(&a[0], "dpsProbeTF2"); gv_num(&a[1], 18001); gv_num(&a[2], 0); gv_num(&a[3], 0); gv_num(&a[4], 200); gv_num(&a[5], 40);
    ok = fl_inv(par, &res, "createTextField", a, 6); dlog_num("probe TF on parent ok", ok); dlog_num("  type", res.type);
    gv_num(&a[1], 18002); gv_str(&a[0], "dpsProbeTF3");
    ok = fl_inv(par, &res, "createTextField", a, 6); dlog_num("probe TF (new depth) ok", ok); dlog_num("  type", res.type);
    dps_write_log();
}
/* screen pixels <-> this clip's units, from what the game knows: the UI scale and the clip's own position and scale (no cursor needed) */
/* screen pixels <-> this clip's units. The clip sits inside parent clips that have their own position and scale, so walk up the chain
   (_x/_y/_xscale/_yscale of each) to the root and add the UI scale: no cursor, nothing guessed */
typedef MS int (*fGvGet)(void *oi, void *pd, const char *name, GV *val, int dobj);
static void gv_rel(GV *g);
static double gnum(const GV *mc, const char *name, double def) {
    GV t; gv_zero(&t);
    int ok = ((fGvGet)gv_fn(mc->oi, 0x20))(mc->oi, (void *)mc->v.u, name, &t, gv_isobj(mc));
    double r = (ok && t.type == 5) ? t.v.d : def; gv_rel(&t); return r;
}
static void fl_geom(struct dps *d, u8 *parent) {
    float s = G_ui[3]; if (!(s > 0.1f && s <= 1.01f)) s = 1.0f;
    float k = 1.0f / s;
    GV base; gv_of(&base, parent); GV *cur = &base;      /* borrowed: never released */
    double ox = gnum(cur, "_x", 0), oy = gnum(cur, "_y", 0);       /* the clip's own position: the only thing that changes while it is dragged */
    if (!d->fl_gbase) {                                /* the parents are walked once only (never while the game is shutting down) */
        GV buf[2];                                     /* a managed Value must stay at the address it was filled at: never copy one */
        double gx = 0, gy = 0, sx = 1, sy = 1; int depth = 0;
        for (;;) {
            double x = gnum(cur, "_x", 0), y = gnum(cur, "_y", 0), xs = gnum(cur, "_xscale", 100) / 100.0, ys = gnum(cur, "_yscale", 100) / 100.0;
            if (!(xs > 0.01 && xs < 50)) xs = 1; if (!(ys > 0.01 && ys < 50)) ys = 1;
            if (depth == 0) { gx = x; gy = y; sx = xs; sy = ys; }
            else { gx = x + gx * xs; gy = y + gy * ys; sx *= xs; sy *= ys; }
            depth++;
            if (depth >= 8) break;
            GV *nx = &buf[depth & 1]; gv_zero(nx);
            int ok = ((fGvGet)gv_fn(cur->oi, 0x20))(cur->oi, (void *)cur->v.u, "_parent", nx, gv_isobj(cur));
            if (!ok || !nx->oi || !gv_isobj(nx)) { gv_rel(nx); break; }
            if (cur != &base) gv_rel(cur);
            cur = nx;
        }
        if (cur != &base) gv_rel(cur);
        d->fl_gbx = gx - ox * sx; d->fl_gby = gy - oy * sy; d->fl_gsx = sx; d->fl_gsy = sy; d->fl_gbase = 1;   /* what the parents add on top of the clip's own x/y */
        dlog_num("geom depth", depth); dlog_num("geom base x*100", (long long)(d->fl_gbx * 100)); dlog_num("geom base y*100", (long long)(d->fl_gby * 100)); dps_write_log();
    }
    d->fl_kx = (float)(k * d->fl_gsx); d->fl_ky = (float)(k * d->fl_gsy);
    /* the movie is 1280x720 and sits centred in the (canvas / UI scale) sized view */
    float cx = d->fl_cw > 0 ? (d->fl_cw - 1280.0f * k) * 0.5f : 0, cy = d->fl_ch > 0 ? (d->fl_ch - 720.0f * k) * 0.5f : 0;
    d->fl_ox = cx + (float)(k * (d->fl_gbx + ox * d->fl_gsx)); d->fl_oy = cy + (float)(k * (d->fl_gby + oy * d->fl_gsy)); d->fl_oset = 1;
}
typedef MS void (*fGvRel)(void *oi, GV *val, void *pd);
/* give back a reference the engine handed us (managed bit 0x40); holding on to them breaks the movie's shutdown */
static void gv_rel(GV *g) { if (g->oi && (g->type & 0x40)) ((fGvRel)gv_fn(g->oi, 0x10))(g->oi, g, (void *)g->v.u); g->oi = 0; g->type = 0; }
/* Our text and fills live in a clip of their own beside the HUD's bottom bar, not inside it: the game places other windows (an NPC's
   conversation box) by the size of that bar, and anything inside it makes it as large as the screen. The clip follows the bar's place
   and visibility, so positions in it are the same as in the bar. Fresh reference: gv_rel it. */
static double fl_hx, fl_hy; static int fl_hv;
static int fl_hold(const u8 *bar, GV *g, int make) {
    GV me, box, a[2]; gv_of(&me, bar); gv_zero(&box); gv_zero(g);
    int ok = ((fGvGet)gv_fn(me.oi, 0x20))(me.oi, (void *)me.v.u, "_parent", &box, gv_isobj(&me));
    if (!ok || !box.oi || !gv_isobj(&box)) { gv_rel(&box); return 0; }
    ok = ((fGvGet)gv_fn(box.oi, 0x20))(box.oi, (void *)box.v.u, "tbueText", g, gv_isobj(&box));
    if (!ok || !g->oi || (g->type & 0x8f) != 0x0a) {
        gv_rel(g); gv_zero(g);
        if (make) { gv_str(&a[0], "tbueText"); gv_num(&a[1], 16990); fl_inv(&box, g, "createEmptyMovieClip", a, 2); }
    }
    gv_rel(&box);
    if (!g->oi || (g->type & 0x8f) < 6) { gv_rel(g); return 0; }
    if (make) {
        fl_hx = gnum(&me, "_x", 0); fl_hy = gnum(&me, "_y", 0); fl_hv = visible((u8 *)bar);
        gv_set_num(g, "_x", fl_hx); gv_set_num(g, "_y", fl_hy); gv_set_bool(g, "_visible", fl_hv);
        gv_set_bool(g, "hitTestDisable", 1);      /* never "under the mouse": the game's findMouseInputTarget loops for ever on a click over something with no clickable parent */
        gv_set_num(g, "_xscale", gnum(&me, "_xscale", 100)); gv_set_num(g, "_yscale", gnum(&me, "_yscale", 100));
    }
    return 1;
}
static void fl_follow(const u8 *bar) {
    GV me, g; gv_of(&me, bar); double x = gnum(&me, "_x", 0), y = gnum(&me, "_y", 0); int v = visible((u8 *)bar);
    if (x == fl_hx && y == fl_hy && v == fl_hv) return;
    if (!fl_hold(bar, &g, 0)) return;
    gv_set_num(&g, "_x", x); gv_set_num(&g, "_y", y); gv_set_bool(&g, "_visible", v); fl_hx = x; fl_hy = y; fl_hv = v;
    gv_rel(&g);
}
#define NPP 10                                                              /* hero pictures, one per row of the players view */
static struct { const char *icon; float x, y, k; int on; } pp[NPP];
static void pp_name(char *o, int i) { copy(o, "dpsP0", 8); o[4] = (char)('0' + i); }
static void fl_make(struct dps *d, u8 *parent) {
    GV par; if (!fl_hold(parent, &par, 1)) { d->fl_fail++; dlog("flash: no clip for the text"); dps_write_log(); return; }
    fl_geom(d, parent);
    dlog_num("flash: parent type", par.type);
    { GV a[2], res; gv_str(&a[0], "dpsBG"); gv_num(&a[1], 16970);
      fl_inv(&par, &res, "createEmptyMovieClip", a, 2);
      if (res.oi && (res.type & 0x8f) >= 6) { d->fl_bgok = 1; d->bg_key = 0; gv_rel(&res); } else d->fl_bgok = 0; }
    { GV a[2], res; gv_str(&a[0], "dpsBR"); gv_num(&a[1], 16971);        /* the skill bars: they change while you fight, the window behind them does not */
      fl_inv(&par, &res, "createEmptyMovieClip", a, 2); d->br_key = 0;
      if (res.oi && (res.type & 0x8f) >= 6) gv_rel(&res); }
    for (int i = 0; i < NPP; i++) { GV a[2], res; char nm[8]; pp_name(nm, i); gv_str(&a[0], nm); gv_num(&a[1], 16980 + i);      /* the heroes' pictures of the players view */
      fl_inv(&par, &res, "createEmptyMovieClip", a, 2); pp[i].icon = 0; pp[i].on = 0; pp[i].x = pp[i].y = pp[i].k = -1e9f;
      if (res.oi && (res.type & 0x8f) >= 6) gv_rel(&res); }
    { GV a[2], res; gv_str(&a[0], "lootHD"); gv_num(&a[1], 17289);       /* its frame and header: redrawn only when the panel moves */
      fl_inv(&par, &res, "createEmptyMovieClip", a, 2);
      if (res.oi && (res.type & 0x8f) >= 6) { gv_set_bool(&res, "_visible", 0); gv_rel(&res); } }
    { GV a[2], res; gv_str(&a[0], "lootBG"); gv_num(&a[1], 17290);       /* the /lootfilter panel's fills, under its own text */
      fl_inv(&par, &res, "createEmptyMovieClip", a, 2);
      if (res.oi && (res.type & 0x8f) >= 6) { d->lx_bgok = 1; gv_set_bool(&res, "_visible", 0); gv_rel(&res); } else d->lx_bgok = 0; d->lx_key[0] = d->lx_key[1] = 0; d->lx_vis = 0; }
    { GV a[2], res; gv_str(&a[0], "boxBG"); gv_num(&a[1], 17498);        /* the /ui unlock overlay's boxes */
      fl_inv(&par, &res, "createEmptyMovieClip", a, 2);
      if (res.oi && (res.type & 0x8f) >= 6) { d->bx_bgok = 1; gv_set_bool(&res, "_visible", 0); gv_rel(&res); } else d->bx_bgok = 0; d->bx_key = 0; d->bx_vis = 0; }
    for (int i = 0; i < NTA; i++) {
        GV a[6], res; char nm[12]; tfname(nm, i); gv_str(&a[0], nm); gv_num(&a[1], i < NT ? 17000 + i : i < NT + NL ? 17300 + (i - NT) : 17500 + (i - NT - NL)); gv_num(&a[2], 0); gv_num(&a[3], 0); gv_num(&a[4], 320); gv_num(&a[5], 40);
        gv_zero(&res);
        int ok = ((fGvInv)gv_fn(par.oi, 0x30))(par.oi, (void *)par.v.u, &res, "createTextField", a, 6, gv_isobj(&par));
        if (i < 2) { dlog_num("flash: createTextField returned", ok); dlog_num("flash: createTextField result type", res.type); }
        if (!res.oi || (res.type & 0x8f) < 6) { d->fl_fail++; dlog("flash: createTextField failed"); dps_write_log(); gv_rel(&res); gv_rel(&par); return; }
        d->fl_last[i][0] = 0; d->fl_lx[i] = d->fl_ly[i] = -1e9f; d->fl_lw[i] = 0;
        if (i >= NT) gv_set_bool(&res, "_visible", 0);
        gv_set_bool(&res, "selectable", 0); gv_set_str(&res, "autoSize", "left"); gv_set_bool(&res, "html", 1);
        gv_rel(&res);
    }
    gv_rel(&par); d->fl_ready = 1; dlog("flash: text fields ready"); dps_write_log();
}
/* the clip the text lives in can be gone (zoning, logout, quitting): never touch the text then */
static int fl_alive(struct dps *d) {
    struct panel t; t.obj = d->fl_parent; t.cls = d->fl_pcls; t.idx = d->fl_pidx;
    if (!d->fl_parent || !alive(&t)) { d->fl_ready = 0; d->fl_vis = 0; return 0; }
    return 1;
}
/* look a clip we made up by name (a fresh reference: gv_rel it when done) */
static int fl_obj(struct dps *d, const char *name, GV *g) {
    if (!fl_alive(d)) return 0;
    GV par; gv_zero(g); if (!fl_hold(d->fl_parent, &par, 0)) return 0;
    int ok = ((fGvGet)gv_fn(par.oi, 0x20))(par.oi, (void *)par.v.u, name, g, gv_isobj(&par));
    gv_rel(&par);
    if (!ok || !g->oi || (g->type & 0x8f) != 0x0a) { gv_rel(g); return 0; }
    return 1;
}
static void fl_rect(const GV *mc, double col, double alpha, double x, double y, double w, double h) {
    GV a[2], r; gv_num(&a[0], col); gv_num(&a[1], alpha); fl_inv(mc, &r, "beginFill", a, 2);
    gv_num(&a[0], x); gv_num(&a[1], y); fl_inv(mc, &r, "moveTo", a, 2);
    gv_num(&a[0], x + w); gv_num(&a[1], y); fl_inv(mc, &r, "lineTo", a, 2);
    gv_num(&a[0], x + w); gv_num(&a[1], y + h); fl_inv(mc, &r, "lineTo", a, 2);
    gv_num(&a[0], x); gv_num(&a[1], y + h); fl_inv(mc, &r, "lineTo", a, 2);
    gv_num(&a[0], x); gv_num(&a[1], y); fl_inv(mc, &r, "lineTo", a, 2);
    fl_inv(mc, &r, "endFill", a, 0);
}
/* returns 1 when the Flash text can be used this frame */
static int fl_prepare(struct dps *d) {
    if (!d->fl_on || d->fl_fail >= 3) return 0;
    int j = fl_find();
    if (j < 0) { d->fl_scan = 1; return 0; }          /* the main thread rescans for the HUD (never from the render thread) */
    struct panel *p = &st.p[j];
    if (p->obj != d->fl_parent || p->cls != d->fl_pcls || p->idx != d->fl_pidx) { d->fl_ready = 0; d->fl_vis = 0; d->lx_vis = 0; d->bx_vis = 0; d->fl_parent = p->obj; d->fl_pcls = p->cls; d->fl_pidx = p->idx; }
    d->fl_fresh = 0;
    if (d->fl_ready && fl_alive(d)) { fl_geom(d, d->fl_parent); fl_follow(d->fl_parent); }   /* follows the HUD when it is dragged */
    if (!d->fl_ready) { if (d->fl_nmake >= 6) return 0; d->fl_nmake++; fl_make(d, p->obj); }
    return d->fl_ready;
}
static void fl_show(struct dps *d, int on) {
    if (!d->fl_ready || d->fl_vis == on) return;
    if (!fl_alive(d)) return;
    d->fl_vis = on;
    for (int i = 0; i < NT; i++) { char nm[12]; tfname(nm, i); GV t; if (fl_obj(d, nm, &t)) { gv_set_bool(&t, "_visible", on); gv_rel(&t); } }
    if (d->fl_bgok) for (int k = 0; k < 2; k++) { GV t; if (fl_obj(d, k ? "dpsBR" : "dpsBG", &t)) { gv_set_bool(&t, "_visible", on); gv_rel(&t); } }
}
static void fl_text2(struct dps *d, int i, float px, float py, float pw, float em, const char *rgb, const wc *w) {   /* pw > 0: centred in a box that wide, pw < 0: against its right side */
    if (!d->fl_ready || !fl_alive(d)) return;
    float ux = (px - d->fl_ox) / d->fl_kx, uy = (py - d->fl_oy) / d->fl_ky;
#ifdef FACECYCLE
    { int k = (d->frames / 360) % 8;
      if (k != d->fl_fc) { d->fl_fc = k; const char *n;
        switch (k) { case 0: n = "DINCond-Bold"; break; case 1: n = "dincondbold"; break; case 2: n = "$RobotoBold"; break; case 3: n = "$Strat2Bold"; break;
                     case 4: n = "Roboto Bold"; break; case 5: n = "DIN Cond Bold"; break; case 6: n = "$Default"; break; default: n = "_sans"; break; }
        copy(d->fl_face, n, sizeof d->fl_face); for (int q = 0; q < 4; q++) d->fl_last[q][0] = 0; dlog_num("face cycle index", k); dlog(n); dps_write_log(); } }
#endif

    int sz = (int)(em / d->fl_kx + 0.5f); if (sz < 1) sz = 1;
    char h[320]; fl_html(h, sizeof h, d->fl_face, sz, rgb, pw > 0 ? 1 : pw < 0 ? 2 : 0, w);
    float uw = pw > 0 ? pw / d->fl_kx : -pw / d->fl_kx; int ch1 = !same(h, d->fl_last[i]), ch2 = d->fl_lx[i] != ux, ch3 = d->fl_ly[i] != uy, ch4 = d->fl_lw[i] != uw;
    if (!ch1 && !ch2 && !ch3 && !ch4) return;                                   /* a still frame makes no Flash calls at all */
    char nm[12]; tfname(nm, i); GV t; if (!fl_obj(d, nm, &t)) return;
    if (ch4) { d->fl_lw[i] = uw; if (uw > 0) { gv_set_str(&t, "autoSize", "none"); gv_set_num(&t, "_width", uw); } else gv_set_str(&t, "autoSize", "left"); }   /* a field that was a fixed-width box before grows with its text again */
    if (ch1) { gv_set_str(&t, "htmlText", h); copy(d->fl_last[i], h, sizeof d->fl_last[i]); }
    if (ch2) { d->fl_lx[i] = ux; gv_set_num(&t, "_x", ux); }
    if (ch3) { d->fl_ly[i] = uy; gv_set_num(&t, "_y", uy); }
    gv_rel(&t);
}
static void fl_text(struct dps *d, int i, float px, float py, float em, const char *rgb, const wc *w) { fl_text2(d, i, px, py, 0, em, rgb, w); }

/* ---- the same Flash layer, lent to the /lootfilter panel (a different module calls these; ms_abi, canvas pixel coordinates) ---- */
#include "shapes.h"
MS int lx_prepare(float cw, float ch) { struct dps *d = &st.d; d->fl_cw = cw; d->fl_ch = ch; return fl_prepare(d); }
MS void lx_show(int on) {
    struct dps *d = &st.d;
    if (!d->fl_ready || d->lx_vis == on || !fl_alive(d)) return;
    d->lx_vis = on;
    for (int i = NT; i < NT + NL; i++) { char nm[12]; tfname(nm, i); GV t; if (fl_obj(d, nm, &t)) { gv_set_bool(&t, "_visible", on); gv_rel(&t); } }
    if (d->lx_bgok) for (int k = 0; k < 2; k++) { GV t; if (fl_obj(d, k ? "lootHD" : "lootBG", &t)) { gv_set_bool(&t, "_visible", on); gv_rel(&t); } }
    if (!on) d->lx_key[0] = d->lx_key[1] = 0;
}
MS void lx_text(int i, float px, float py, float pw, float em, const char *rgb, const wc *w) { if (i >= 0 && i < NL) fl_text2(&st.d, NT + i, px, py, pw, em, rgb, w); }
static void lx_to(const GV *mc, const char *cmd, double x, double y) { GV a[2], r; gv_num(&a[0], x); gv_num(&a[1], y); fl_inv(mc, &r, cmd, a, 2); }
static void lx_poly(const GV *mc, double col, double alpha, const double (*p)[2], int n) {
    GV a[2], r; gv_num(&a[0], col); gv_num(&a[1], alpha); fl_inv(mc, &r, "beginFill", a, 2);
    lx_to(mc, "moveTo", p[0][0], p[0][1]);
    for (int i = 1; i <= n; i++) lx_to(mc, "lineTo", p[i % n][0], p[i % n][1]);
    fl_inv(mc, &r, "endFill", a, 0);
}
static double lx_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
/* the game's window header pattern: rows of flat-topped hexagons with radius c, cut off at the box */
static void lx_hex(const GV *mc, double x, double y, double w, double h, double c) {
    double rh = c * 1.7320508, x1 = x + w, y1 = y + h;
    for (int k = -1; k * rh < h; k++) {
        double y0 = y + k * rh; if (y0 + rh * 0.5 <= y) continue;
        lx_to(mc, "moveTo", x, lx_clamp(y0, y, y1));
        for (int i = 0; x + i * 1.5 * c - c < x1; i++) {                 /* the tops of the cells and the edge down (or up) to the next column */
            double cx = x + i * 1.5 * c, cy = lx_clamp(y0 + (i & 1 ? rh * 0.5 : 0), y, y1);
            lx_to(mc, "lineTo", lx_clamp(cx - c * 0.5, x, x1), cy); lx_to(mc, "lineTo", lx_clamp(cx + c * 0.5, x, x1), cy);
        }
    }
    for (int k = -1; k * rh < h; k++) for (int i = 0; x + i * 1.5 * c - c < x1; i++) if (i & 1) {      /* the lower sides of the odd columns */
        double cx = x + i * 1.5 * c, ya = y + (k + 0.5) * rh, yb = ya + rh * 0.5; if (ya < y || yb > y1) continue;
        if (cx - c >= x) { lx_to(mc, "moveTo", lx_clamp(cx - c * 0.5, x, x1), ya); lx_to(mc, "lineTo", lx_clamp(cx - c, x, x1), yb); }
        if (cx + c <= x1) { lx_to(mc, "moveTo", cx + c * 0.5, ya); lx_to(mc, "lineTo", cx + c, yb); }
    }
}
static void lx_shape(struct dps *d, const GV *bg, const struct lrect *r) {
    double x = (r->x - d->fl_ox) / d->fl_kx, y = (r->y - d->fl_oy) / d->fl_ky, w = r->w / d->fl_kx, h = r->h / d->fl_ky, c = r->c / d->fl_kx, col = r->col, al = r->alpha;
    GV a[3], res;
    switch (r->kind & 15) {
    case LK_CUT: { double p[8][2] = { { x + c, y }, { x + w - c, y }, { x + w, y + c }, { x + w, y + h - c }, { x + w - c, y + h }, { x + c, y + h }, { x, y + h - c }, { x, y + c } }; lx_poly(bg, col, al, p, 8); break; }
    case LK_CUTTOP: { double p[6][2] = { { x + c, y }, { x + w - c, y }, { x + w, y + c }, { x + w, y + h }, { x, y + h }, { x, y + c } }; lx_poly(bg, col, al, p, 6); break; }
    case LK_TAB: { double p[4][2] = { { x, y }, { x + w - c, y }, { x + w, y + h }, { x, y + h } }; lx_poly(bg, col, al, p, 4); break; }
    case LK_LINE: case LK_HEX:
        gv_num(&a[0], (r->kind & 15) == LK_LINE ? c : 1.0); gv_num(&a[1], col); gv_num(&a[2], al); fl_inv(bg, &res, "lineStyle", a, 3);
        if ((r->kind & 15) == LK_LINE) { lx_to(bg, "moveTo", x, y); lx_to(bg, "lineTo", x + w, y + h); } else lx_hex(bg, x, y, w, h, c);
        fl_inv(bg, &res, "lineStyle", 0, 0);                             /* no outline on the fills that follow */
        break;
    default: fl_rect(bg, col, al, x, y, w, h);
    }
}
MS void lx_bg(const struct lrect *r, int n) {
    struct dps *d = &st.d;
    if (!d->lx_bgok || !d->fl_ready || !fl_alive(d)) return;
    for (int k = 0; k < 2; k++) {                                        /* 0: what changes under the mouse, 1: frame and header */
        unsigned h = 2166136261u; int m = 0;
#define MIX(v) h = (h ^ (unsigned)(int)(v)) * 16777619u
        MIX(d->fl_ox * 4); MIX(d->fl_oy * 4); MIX(d->fl_kx * 1000);
        for (int i = 0; i < n; i++) if (!!(r[i].kind & LK_STATIC) == k) { m++; MIX(r[i].x * 4); MIX(r[i].y * 4); MIX(r[i].w * 4); MIX(r[i].h * 4); MIX(r[i].col); MIX(r[i].alpha); MIX(r[i].kind); MIX(r[i].c * 4); }
        MIX(m);
#undef MIX
        if (!h) h = 1;
        if (h == d->lx_key[k]) continue;
        GV bg, res; if (!fl_obj(d, k ? "lootHD" : "lootBG", &bg)) continue;
        fl_inv(&bg, &res, "clear", 0, 0);
        for (int i = 0; i < n; i++) if (!!(r[i].kind & LK_STATIC) == k) lx_shape(d, &bg, &r[i]);
        gv_rel(&bg); d->lx_key[k] = h;
    }
}

/* ---- the DPS meter window: the same look as the game's own windows (silver cut edge, orange header) ---- */
static void lx_layer(struct dps *d, const char *name, unsigned *key, const struct lrect *r, int n) {     /* one clip; redrawn only when something in it changed */
    if (!d->fl_bgok || !d->fl_ready || !fl_alive(d)) return;
    unsigned h = 2166136261u;
#define MIX(v) h = (h ^ (unsigned)(int)(v)) * 16777619u
    MIX(d->fl_ox * 4); MIX(d->fl_oy * 4); MIX(d->fl_kx * 1000); MIX(n);
    for (int i = 0; i < n; i++) { MIX(r[i].x * 4); MIX(r[i].y * 4); MIX(r[i].w * 4); MIX(r[i].h * 4); MIX(r[i].col); MIX(r[i].alpha); MIX(r[i].kind); MIX(r[i].c * 4); }
#undef MIX
    if (!h) h = 1;
    if (h == *key) return;
    GV g, res; if (!fl_obj(d, name, &g)) return;
    fl_inv(&g, &res, "clear", 0, 0);
    for (int i = 0; i < n; i++) lx_shape(d, &g, &r[i]);
    gv_rel(&g); *key = h;
}
static struct lrect *shp(struct lrect *p, int kind, float x, float y, float w, float h, float c, u32 col, int alpha) { p->x = x; p->y = y; p->w = w; p->h = h; p->c = c; p->col = col; p->alpha = alpha; p->kind = kind; return p + 1; }
static struct lrect *shp_box(struct lrect *p, float x, float y, float w, float h, float s, u32 edge) {     /* a window body with a cut edge */
    p = shp(p, LK_CUT, x, y, w, h, 7 * s, edge, 100);
    return shp(p, LK_CUT, x + 1.5f * s, y + 1.5f * s, w - 3 * s, h - 3 * s, 6.4f * s, 0x0B1119, 92);     /* a Flash fill replaces what is under it, so this one can let the game through */
}
static struct lrect *shp_btn(struct lrect *p, float x, float y, float w, float h, float s, int hot, int blue) {
    p = shp(p, LK_CUT, x, y, w, h, 3 * s, hot ? 0xFFFFFF : blue ? 0x6FB4DC : 0xFFB36B, 100);
    return shp(p, LK_CUT, x + s, y + s, w - 2 * s, h - 2 * s, 2.6f * s, blue ? (hot ? 0x2C6C9C : 0x17415F) : (hot ? 0xA8420A : 0x5E2508), 100);
}
static void fl_bgdraw(struct dps *d, float s, int unl) {
    struct lrect v[64], *p = v; float x = d->rx, y = d->ry, w = d->rw, h = d->rh, i = 1.5f * s, hd = 24 * s;
    p = shp_box(p, x, y, w, h, s, unl ? 0xFFCC00 : 0xC9D2DA);
    p = shp(p, LK_CUTTOP, x + i, y + i, w - 2 * i, hd - i, 6.4f * s, 0xC04000, 100);
    p = shp(p, LK_RECT, x + i, y + hd - 1.5f * s, w - 2 * i, 1.5f * s, 0, 0xF0701E, 100);
    p = shp_btn(p, d->mbx, d->mby, d->mbw, d->bh, s, d->ui_btn == 1, 1);
    p = shp_btn(p, d->vbx, d->by, d->vbw, d->bh, s, d->ui_btn == 4, 1);
    p = shp_btn(p, d->bx, d->by, d->bw, d->bh, s, d->ui_btn == 2, 0);
    p = shp_btn(p, d->cbx, d->by, d->cbw, d->bh, s, d->ui_btn == 3, 0);
    if (!d->cmp) p = shp(p, LK_RECT, x + 10 * s, y + 84 * s, w - 20 * s, 1 * s, 0, 0x00B4D2, 80);
    for (int r = 0; r < 4; r++) p = shp(p, LK_RECT, x + w - 6 * s - (4 - r) * 2 * s, y + h - 5 * s - (r + 1) * 2 * s, (4 - r) * 2 * s, 2 * s, 0, 0x8896A5, 100);      /* resize corner */
    if (d->hover) {
        int hl = d->pin >= 0 ? d->pin : d->hrow; float rowh = d->lrowh;
        for (int k = 0; k < 2; k++) {                                    /* the last fights and the skill breakdown */
            float qx = k ? d->bdx : d->hlx, qy = k ? d->bdy : d->hly, qw = k ? d->bdw : d->hlw, qh = k ? d->bdh : d->hlh;
            p = shp_box(p, qx, qy, qw, qh, s, 0x6B7683);
            p = shp(p, LK_CUTTOP, qx + i, qy + i, qw - 2 * i, rowh + 2 * s - i, 6.4f * s, 0x22384C, 100);
        }
        p = shp(p, LK_RECT, d->bdx + 8 * s, d->bdy + (3 + 2 * 17) * s - s, d->bdw - 16 * s, 1 * s, 0, 0x00B4D2, 60);
        if (hl >= 0) p = shp(p, LK_RECT, d->hlx + i, d->lrow0 + hl * rowh, d->hlw - 2 * i, rowh, 0, d->pin >= 0 ? 0x24567A : 0x1B4260, 100);
        if (d->pin >= 0) p = shp(p, LK_RECT, d->hlx + i, d->lrow0 + hl * rowh, 2 * s, rowh, 0, 0xFF912D, 100);
    }
    lx_layer(d, "dpsBG", &d->bg_key, v, (int)(p - v));
}
static const char *pl_ic[NPL], *ui_ic[10];                                  /* the picture of each player's costume (a name in costumes.bin), and of the rows shown */
#define ROWH(d) ((d)->view ? 27.0f : 19.0f)                                 /* a row of players is taller: it has a picture */
static u8 *bf_picture(const char *name, int *budget);
/* the hero pictures: Flash clips that show the game's own textures, so windows that open over the meter cover them too. A clip keeps its picture when the rows change places */
static void fl_pics(struct dps *d, float s, int on) {
    int used[NPP] = { 0 }, at[10], budget = 1; if (!d->fl_ready || !fl_alive(d)) return;
    int n = on && d->view && !d->cmp ? d->ui_n : 0;
    for (int r = 0; r < n; r++) { at[r] = -1; if (ui_ic[r]) for (int i = 0; i < NPP; i++) if (!used[i] && pp[i].icon == ui_ic[r]) { used[i] = 1; at[r] = i; break; } }
    for (int r = 0; r < n; r++) if (at[r] < 0 && ui_ic[r] && bf_picture(ui_ic[r], &budget)) for (int i = 0; i < NPP; i++) if (!used[i]) {
        char nm[8], url[128], *q; GV g, a, res; pp_name(nm, i); if (!fl_obj(d, nm, &g)) break;
        q = put(url, has(ui_ic[r], ".") ? "img://" : "img://MarvelUIIcons."); q = put(q, ui_ic[r]); *q = 0;
        gv_str(&a, url); fl_inv(&g, &res, "loadMovie", &a, 1); gv_rel(&g);
        used[i] = 1; at[r] = i; pp[i].icon = ui_ic[r]; pp[i].x = -1e9f; break;
    }
    for (int r = 0; r < n; r++) if (at[r] >= 0) {
        int i = at[r], b0 = 0; u8 *t = bf_picture(ui_ic[r], &b0); int tw = t ? *(int *)(t + 0x180) : 0; if (tw <= 0) { used[i] = 0; continue; }
        float X = (d->rx + 11 * s - d->fl_ox) / d->fl_kx, Y = (d->ry + (91 + 27 * r) * s - d->fl_oy) / d->fl_ky, K = 100.0f * 23 * s / d->fl_kx / (float)tw;
        if (pp[i].on && pp[i].x == X && pp[i].y == Y && pp[i].k == K) continue;
        char nm[8]; GV g; pp_name(nm, i); if (!fl_obj(d, nm, &g)) continue;
        gv_set_num(&g, "_x", X); gv_set_num(&g, "_y", Y); gv_set_num(&g, "_xscale", K); gv_set_num(&g, "_yscale", K); gv_set_bool(&g, "_visible", 1); gv_rel(&g);
        pp[i].x = X; pp[i].y = Y; pp[i].k = K; pp[i].on = 1;
    }
    for (int i = 0; i < NPP; i++) if (!used[i] && pp[i].on) { char nm[8]; GV g; pp_name(nm, i); if (fl_obj(d, nm, &g)) { gv_set_bool(&g, "_visible", 0); gv_rel(&g); pp[i].on = 0; } }
}
static void fl_bars(struct dps *d, float s) {
    struct lrect v[40], *p = v; float x = d->rx + 10 * s, w = d->rw - 20 * s; long long top = d->ui_n ? d->ui_sk[0].dmg : 0;
    if (!d->cmp) for (int r = 0; r < d->ui_n; r++) {
        float y = d->ry + (90 + ROWH(d) * r) * s, bh = (ROWH(d) - 2) * s, f = top > 0 ? (float)((double)d->ui_sk[r].dmg / (double)top) : 0; if (f < 0.01f) f = 0.01f; if (f > 1) f = 1;
        p = shp(p, LK_RECT, x, y, w, bh, 0, 0x16202C, 100);
        p = shp(p, LK_RECT, x, y, w * f, bh, 0, d->view ? (r == d->ui_me ? 0x9A4A10 : 0x1F5278) : r ? 0x1F5278 : 0x2C6C9C, 100);
        if (d->view) p = shp(p, LK_RECT, x, y, 25 * s, 25 * s, 0, 0x05080C, 100);      /* behind the picture */
    }
    lx_layer(d, "dpsBR", &d->br_key, v, (int)(p - v));
}

/* ---- /ui unlock: an outlined box and a name for every movable panel, so ones that are hidden right now can be found and dragged ---- */
static void bx_show(struct dps *d, int on) {
    if (!d->fl_ready || d->bx_vis == on || !fl_alive(d)) return;
    d->bx_vis = on;
    for (int i = NT + NL; i < NTA; i++) { char nm[12]; tfname(nm, i); GV t; if (fl_obj(d, nm, &t)) { gv_set_bool(&t, "_visible", on); gv_rel(&t); } }
    if (d->bx_bgok) { GV t; if (fl_obj(d, "boxBG", &t)) { gv_set_bool(&t, "_visible", on); gv_rel(&t); } }
    if (!on) d->bx_key = 0;
}
static void bx_bg(struct dps *d) {
    if (!d->bx_bgok || !d->fl_ready || !fl_alive(d)) return;
    unsigned h = 2166136261u;
#define MIX(v) h = (h ^ (unsigned)(int)(v)) * 16777619u
    MIX(d->fl_ox * 4); MIX(d->fl_oy * 4); MIX(d->nbr);
    for (int i = 0; i < d->nbr; i++) { struct brect *r = &d->br[i]; MIX(r->x * 4); MIX(r->y * 4); MIX(r->w * 4); MIX(r->h * 4); MIX(r->thick * 4); MIX(r->col); MIX(r->alpha); }
#undef MIX
    if (!h) h = 1;
    if (h == d->bx_key) return;
    GV bg, res; if (!fl_obj(d, "boxBG", &bg)) return;
    fl_inv(&bg, &res, "clear", 0, 0);
    for (int i = 0; i < d->nbr; i++) { struct brect *r = &d->br[i]; if (r->thick > 0) continue;
        fl_rect(&bg, (double)r->col, (double)r->alpha, (r->x - d->fl_ox) / d->fl_kx, (r->y - d->fl_oy) / d->fl_ky, r->w / d->fl_kx, r->h / d->fl_ky); }
    for (int i = 0; i < d->nbr; i++) { struct brect *r = &d->br[i]; if (!(r->thick > 0)) continue;
        double x0 = (r->x - d->fl_ox) / d->fl_kx, y0 = (r->y - d->fl_oy) / d->fl_ky, x1 = x0 + r->w / d->fl_kx, y1 = y0 + r->h / d->fl_ky; GV a[3];
        gv_num(&a[0], r->thick / d->fl_kx); gv_num(&a[1], (double)r->col); gv_num(&a[2], (double)r->alpha); fl_inv(&bg, &res, "lineStyle", a, 3);
        gv_num(&a[0], x0); gv_num(&a[1], y0); fl_inv(&bg, &res, "moveTo", a, 2);
        gv_num(&a[0], x1); gv_num(&a[1], y0); fl_inv(&bg, &res, "lineTo", a, 2);
        gv_num(&a[0], x1); gv_num(&a[1], y1); fl_inv(&bg, &res, "lineTo", a, 2);
        gv_num(&a[0], x0); gv_num(&a[1], y1); fl_inv(&bg, &res, "lineTo", a, 2);
        gv_num(&a[0], x0); gv_num(&a[1], y0); fl_inv(&bg, &res, "lineTo", a, 2); }
    gv_rel(&bg); d->bx_key = h;
}
/* where this panel's parents put it: its own _x/_y/_width/_height live in the parent's units, so this is the parent chain's offset and scale (walked once) */
static void panel_chain(struct panel *p) {
    GV base; gv_of(&base, p->obj);
    GV buf[2]; gv_zero(&buf[0]); gv_zero(&buf[1]);
    double gx = 0, gy = 0, sx = 1, sy = 1; int depth = 0;
    GV *nx = &buf[0];
    int ok = ((fGvGet)gv_fn(base.oi, 0x20))(base.oi, (void *)base.v.u, "_parent", nx, gv_isobj(&base));
    if (ok && nx->oi && gv_isobj(nx)) {
        GV *cur = nx;
        for (;;) {
            double x = gnum(cur, "_x", 0), y = gnum(cur, "_y", 0), xs = gnum(cur, "_xscale", 100) / 100.0, ys = gnum(cur, "_yscale", 100) / 100.0;
            if (!(xs > 0.01 && xs < 50)) xs = 1; if (!(ys > 0.01 && ys < 50)) ys = 1;
            if (depth == 0) { gx = x; gy = y; sx = xs; sy = ys; } else { gx = x + gx * xs; gy = y + gy * ys; sx *= xs; sy *= ys; }
            depth++;
            if (depth >= 8) break;
            GV *n2 = &buf[depth & 1]; gv_zero(n2);
            ok = ((fGvGet)gv_fn(cur->oi, 0x20))(cur->oi, (void *)cur->v.u, "_parent", n2, gv_isobj(cur));
            if (!ok || !n2->oi || !gv_isobj(n2)) { gv_rel(n2); break; }
            gv_rel(cur); cur = n2;
        }
        gv_rel(cur);
    } else gv_rel(nx);
    p->gpx = (float)gx; p->gpy = (float)gy; p->gsx = (float)sx; p->gsy = (float)sy; p->chain = 1;
}
/* "AchievementsPopupPanel" -> "Achievements Popup"; a few have a nicer name */
static void box_name(const char *k, wc *o, int n) {
    static const char F[] = "MiniMap\1Minimap\2ChatPanel\1Chat\2BuffPanel\1Buffs\2ObjectiveTrackerPanel\1Mission tracker\2MenuHUDPanel\1Menu buttons\2PlayerHUDPanel\1Player HUD\2TeamUpPanel\1Team-up\2"
        "AchievementsPopupPanel\1Achievement popup\2BannerMessagePanelStandard\1Banner message\2BannerMessagePanelError\1Error banner\2GameNotificationPanel\1Game notifications\2StoryNotificationPanel\1Story notification\2";
    int j = 0;
    for (const char *e = F; *e; ) {                                  /* "key\1nice name\2" pairs */
        const char *kk = k, *q = e; while (*q != 1 && *kk && *kk == *q) kk++, q++;
        int hit = (*q == 1 && !*kk); while (*q != 1) q++; q++;
        if (hit) { for (; *q != 2 && j < n - 1; q++) o[j++] = (wc)(unsigned char)*q; o[j] = 0; return; }
        while (*q != 2) q++; e = q + 1;
    }
    int len = 0; while (k[len]) len++;
    if (len > 5 && k[len - 5] == 'P' && k[len - 4] == 'a' && k[len - 3] == 'n' && k[len - 2] == 'e' && k[len - 1] == 'l') len -= 5;
    for (int i = 0; i < len && j < n - 2; i++) {
        if (i > 0 && k[i] >= 'A' && k[i] <= 'Z' && ((k[i - 1] >= 'a' && k[i - 1] <= 'z') || (i + 1 < len && k[i + 1] >= 'a' && k[i + 1] <= 'z' && k[i - 1] >= 'A' && k[i - 1] <= 'Z'))) o[j++] = ' ';
        o[j++] = (wc)(unsigned char)k[i];
    }
    o[j] = 0;
}
static void box_draw(u8 *cv) {
    struct dps *d = &st.d;
    if (st.unlocked < 2 || !cv) { if (d->bx_vis) bx_show(d, 0); for (int i = 0; i < st.np; i++) st.p[i].bshown = 0; return; }
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74);
    if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) return;
    d->fl_cw = cw; d->fl_ch = ch;
    if (!fl_prepare(d)) return;
    float s = (float)(int)(ch / 1080.0f + 0.5f); if (s < 1.0f) s = 1.0f; if (s > 3.0f) s = 3.0f;
    if ((d->bx_tick++ % 3) == 0) {                                   /* the boxes are re-measured every few frames; unchanged boxes make no Flash calls */
        float k = G_ui[3]; if (!(k > 0.1f && k <= 1.01f)) k = 1.0f; k = 1.0f / k;
        float cxo = (cw - 1280.0f * k) * 0.5f, cyo = (ch - 720.0f * k) * 0.5f, em = 11 * s;
        int nt = 0; d->nbr = 0;
        for (int i = 0; i < st.np; i++) {
            struct panel *p = &st.p[i]; p->bshown = 0;
            if (!alive(p) || !movable(p) || nt >= NB || d->nbr + 3 > NBR) continue;
            GV g; gv_of(&g, p->obj);
            double x = gnum(&g, "_x", 0), y = gnum(&g, "_y", 0), w = gnum(&g, "_width", 0), h = gnum(&g, "_height", 0);
            if (!(w >= 8 && h >= 8)) continue;
            if (!p->chain) panel_chain(p);
            float X = cxo + k * (p->gpx + (float)x * p->gsx), Y = cyo + k * (p->gpy + (float)y * p->gsy), BW = k * (float)w * p->gsx, BH = k * (float)h * p->gsy;
            if (BW * BH > 0.5f * cw * ch || X + BW < 0 || Y + BH < 0 || X > cw || Y > ch) continue;
            p->bxx = X; p->bxy = Y; p->bxw = BW; p->bxh = BH; p->bshown = 1;
            int vis = visible(p->obj), drag = p->layout == st.drag;
            wc nm[40]; box_name(p->key, nm, 40); int n = 0; while (nm[n]) n++;
            float lw = n * em * 0.5f + 8 * s, lh = em * 1.35f; if (lw > BW) lw = BW;
            struct brect *r = &d->br[d->nbr++]; r->x = X; r->y = Y; r->w = lw; r->h = lh; r->thick = 0; r->col = 0x000000; r->alpha = 72;
            r = &d->br[d->nbr++]; r->x = X; r->y = Y; r->w = BW; r->h = BH; r->thick = (drag ? 3.0f : 1.5f) * s; r->col = drag ? 0xFFCC00 : vis ? 0x35C7FF : 0x8896A5; r->alpha = drag ? 100 : vis ? 95 : 75;
            fl_text2(d, NT + NL + nt, X + 3 * s, Y + 1 * s, 0, em, drag ? "FFDD66" : vis ? "FFFFFF" : "B8C0C8", nm); nt++;
        }
        for (int i = nt; i < NB; i++) { wc e[1]; e[0] = 0; fl_text2(d, NT + NL + i, 0, 0, 0, em, "FFFFFF", e); }
    }
    bx_show(d, 1); bx_bg(d);
}
#else
static int fl_prepare(struct dps *d) { (void)d; return 0; }
static void fl_bgdraw(struct dps *d, float s, int u) { (void)d; (void)s; (void)u; }
static void fl_bars(struct dps *d, float s) { (void)d; (void)s; }
static const char *pl_ic[NPL], *ui_ic[10];
#define ROWH(d) ((d)->view ? 27.0f : 19.0f)
static void fl_pics(struct dps *d, float s, int on) { (void)d; (void)s; (void)on; }
static void fl_text2(struct dps *d, int i, float px, float py, float pw, float em, const char *rgb, const wc *w) { (void)d; (void)i; (void)px; (void)py; (void)pw; (void)em; (void)rgb; (void)w; }
static void fl_show(struct dps *d, int on) { (void)d; (void)on; }
static void fl_text(struct dps *d, int i, float px, float py, float em, const char *rgb, const wc *w) { (void)d; (void)i; (void)px; (void)py; (void)em; (void)rgb; (void)w; }
static void box_draw(u8 *cv) { (void)cv; }
#endif

static wc *wpct(wc *p, long long num, long long den) { long long v = den > 0 ? num * 1000 / den : 0; p = wint(p, v / 10); *p++ = '.'; *p++ = (wc)('0' + v % 10); *p++ = '%'; *p = 0; return p; }
/* skill breakdown: the fight under the mouse (a history row), the pinned one, else the current / last fight */
static void bd_text(struct dps *d, float s, long long now) {
    struct sk v[NSK]; int vn = 0; long long vdmg = 0, vms = 0; int hi = -1, live = 0; wc b[96], *p; wc e[1]; e[0] = 0;
    int sel = d->pin >= 0 ? d->pin : d->hrow;
    if (sel >= 0 && sel < d->nhist) hi = sel; else if (d->active) live = 1; else if (d->has_last && d->nhist) hi = 0;
    if (hi >= 0) { vn = d->hist[hi].n; mcopy(v, d->hist[hi].sk, (u32)vn * sizeof(struct sk)); vdmg = d->hist[hi].dmg; vms = d->hist[hi].ms; }
    else if (live) { dlock(d); vn = d->ntab; mcopy(v, d->tab, (u32)vn * sizeof(struct sk)); dunlock(d); sk_sort(v, vn); vdmg = d->cur; vms = (d->tlast - d->t0) * 1000 / (d->freq > 0 ? d->freq : 1); (void)now; }
    if (hi >= 0 && d->srv) vdmg = d->hist[hi].sdmg; else if (live && d->srv) vdmg = d->scur;
    if (d->srv) { for (int i = 0; i < vn; i++) v[i].dmg = (long long)(v[i].sdmg * 100.0 + 0.5); sk_sort(v, vn); }   /* hundredths: shares stay right when hits are only a few points */                 /* server view: the same table by applied damage */
    long long vsum = 0; for (int i = 0; i < vn; i++) vsum += v[i].dmg;
    float x0 = d->bdx, y0 = d->bdy, rowh = 17 * s, em = 13 * s; const float cx[5] = { 10, 208, 268, 318, 374 };
    if (hi >= 0) { p = wput(b, d->pin >= 0 ? "PINNED  FIGHT " : (hi == 0 && sel < 0 ? "LAST FIGHT " : "FIGHT ")); if (!(hi == 0 && sel < 0)) p = wint(p, hi + 1); }
    else if (live) p = wput(b, "CURRENT FIGHT"); else p = wput(b, "NO SKILL DATA YET");
    if (hi >= 0 || live) { p = wput(p, "   "); p = wtime(p, vms / 1000); p = wput(p, "   "); p = wshort(p, vdmg); p = wput(p, " dmg"); }
    *p = 0; fl_text(d, 15, x0 + 10 * s, y0 + 3 * s, em, "78C8FF", b);
    const char *hd[5] = { "SKILL", "DMG", "HITS", "CRIT", "BRUTAL" };
    for (int c = 0; c < 5; c++) { p = wput(b, hd[c]); *p = 0; fl_text(d, 16 + c, x0 + cx[c] * s, y0 + 3 * s + rowh, em, "78C8FF", b); }
    int show = vn > 10 ? 9 : vn;
    for (int r = 0; r < 10; r++) {
        float yy = y0 + 3 * s + (2 + r) * rowh; const char *nm = 0; long long hits = 0, crits = 0, brut = 0, dmg = 0; wc nb[40]; int have = 0;
        if (r < show) { struct sk *k = &v[r]; nm = k->name; hits = k->hits; crits = k->crits; brut = k->brutals; dmg = k->dmg; have = 1; }
        else if (r == 9 && vn > 10) { for (int i = 9; i < vn; i++) { hits += v[i].hits; crits += v[i].crits; brut += v[i].brutals; dmg += v[i].dmg; } have = 2; }
        if (have) {
            if (have == 1) { p = wput(nb, nm); *p = 0; } else { p = wput(nb, "Others ("); p = wint(p, vn - 9); p = wput(p, " skills)"); *p = 0; }
            fl_text(d, 21 + r * 5, x0 + cx[0] * s, yy, em, "FFFFFF", nb);
            wpct(b, dmg, vsum); fl_text(d, 22 + r * 5, x0 + cx[1] * s, yy, em, "FFFFFF", b);
            p = wint(b, hits); *p = 0; fl_text(d, 23 + r * 5, x0 + cx[2] * s, yy, em, "C8C8C8", b);
            wpct(b, crits, hits);
            fl_text(d, 24 + r * 5, x0 + cx[3] * s, yy, em, "FFDC50", b);
            wpct(b, brut, hits);
            fl_text(d, 25 + r * 5, x0 + cx[4] * s, yy, em, "FF7878", b);
        } else for (int c = 0; c < 5; c++) fl_text(d, 21 + r * 5 + c, x0, y0, em, "FFFFFF", e);
    }
}
static void bd_clear(struct dps *d, float s) { wc e[1]; e[0] = 0; for (int i = 15; i < 71; i++) fl_text(d, i, d->bdx, d->bdy, 13 * s, "FFFFFF", e); }
/* ---- damage of every player nearby: the server sends each hit to everyone who can see its target, with the entity that gets the credit for it
   (the hero, also for hits of their summons, team-up and traps) ---- */
static int pl_me(struct dps *d, const struct sk *v, int n) { if (d->pl_mine[0]) for (int i = 0; i < n; i++) if (streq(v[i].name, d->pl_mine)) return i; return -1; }
static void pl_show(struct dps *d, long long now, long long *dmg, long long *dps, long long *secs, int *mode) {
    static struct sk v[NPL]; const char *ic[NPL]; dlock(d); int vn = d->npl; mcopy(v, d->pl, (u32)vn * sizeof v[0]); for (int i = 0; i < vn; i++) { ic[i] = pl_ic[i]; v[i].pad = (u32)i; } long long t0 = d->pl_t0, tl = d->pl_tlast; *dmg = d->srv ? sround(d->pl_sdmg) : d->pl_dmg; dunlock(d);
    long long idle = now - tl, cap = (long long)DPS_IDLE * d->freq, dur = vn ? tl - t0 + (idle < cap ? idle : 0) : 0;
    *mode = !vn ? 0 : idle < cap ? 1 : idle < (long long)DPS_GAP * d->freq ? 2 : 3; *secs = dur / d->freq; *dps = dur >= d->freq / 4 ? (long long)((double)*dmg * (double)d->freq / (double)dur) : 0;
    d->ui_sum = 0; for (int i = 0; i < vn; i++) { if (d->srv) v[i].dmg = sround(v[i].sdmg); d->ui_sum += v[i].dmg; }
    sk_sort(v, vn); int me = pl_me(d, v, vn); d->ui_n = vn > 10 ? 10 : vn;
    for (int r = 0; r < d->ui_n; r++) { int i = r == 9 && me > 9 ? me : r; mcopy(&d->ui_sk[r], &v[i], sizeof v[0]); d->ui_rank[r] = i + 1; ui_ic[r] = ic[v[i].pad]; }      /* your own row always shows */
    d->ui_me = me > 9 ? 9 : me;
}
#ifndef MOCK
static u8 *bf_game(void);
static u8 *bf_avatar(void);
#define world_entity ((u8 *(*)(void *, u64, int))(MHO_BASE + 0x14109c0))   /* EntityManager::GetEntity as a WorldEntity (game, id, flags) */
static int ptr_ok(u64 p);
/* the name of the player behind an entity: 0 when it is not a hero. Same steps as the game's AMarvelEntity::GetInWorldPlayerName */
static int pl_name(u8 *game, u64 id, char *out, int cap) {
    u8 *e = world_entity(game, id, 0); if (!ptr_ok((u64)e)) return 0;
    u8 *av = ((u8 *(*)(void *))(MHO_BASE + 0x14105e0))(e); if (!ptr_ok((u64)av)) return 0;
    u8 *s = av + 0x8f0; const char *c = *(const char **)(s + 0x40);
    if (!c) c = *(u64 *)(s + 0x20) >= 16 ? *(const char **)(s + 8) : (const char *)(s + 8);
    if ((u64)c <= 0x10000 || (u64)c >= 0x00007fffffffffffULL) return 0;
    int n = 0; while (c[n] && n < cap - 1) { if ((u8)c[n] < 0x20) return 0; out[n] = c[n]; n++; } out[n] = 0;
    if (n && av == bf_avatar()) copy(st.d.pl_mine, out, sizeof st.d.pl_mine);
    return n > 0;
}
static const char *cl_icon_of(u8 *av);                                       /* closet.c */
static const char *pl_icon(u8 *game, u64 id) { u8 *e = world_entity(game, id, 0), *av = ptr_ok((u64)e) ? ((u8 *(*)(void *))(MHO_BASE + 0x14105e0))(e) : 0; return ptr_ok((u64)av) ? cl_icon_of(av) : 0; }
static int pl_counts(u8 *game, u64 target) {                /* characters only (the game's Agent class): no crates, barrels and the like */
    u8 *e = world_entity(game, target, 0); if (!ptr_ok((u64)e)) return 0;
    return ptr_ok((u64)((u8 *(*)(void *))(MHO_BASE + 0x1410570))(e));
}
static void pl_hit(u64 target, u64 owner, u64 flags, long long dmg, float fac) {
    struct dps *d = &st.d; if (!d->on || !(flags & 1) || dmg <= 0 || !owner || owner == target || d->freq <= 0) return;      /* flag 1: a hit on an enemy */
    u8 *game = bf_game(); if (!game || !pl_counts(game, target)) return;
    char nm[32]; const char *ic = 0; long long now = ticks(); int k = -1; double sd = (double)dmg * (double)fac;
    int fresh = d->pl_tlast && now - d->pl_tlast > (long long)DPS_GAP * d->freq;
    if (!fresh) for (int i = 0; i < d->npl; i++) if (d->plid[i] == owner) { k = i; break; }
    if (k < 0 && !pl_name(game, owner, nm, sizeof nm)) return;
    if (k < 0) ic = pl_icon(game, owner);
    dlock(d);
    if (fresh) { d->npl = 0; d->pl_dmg = 0; d->pl_sdmg = 0; }
    if (!d->npl) d->pl_t0 = now;
    if (k < 0) {                                            /* a new player, or one who switched heroes */
        for (int i = 0; i < d->npl; i++) if (streq(d->pl[i].name, nm)) k = i;
        if (k < 0 && d->npl < NPL) { k = d->npl++; u8 *z = (u8 *)&d->pl[k]; for (u32 i = 0; i < sizeof d->pl[k]; i++) z[i] = 0; copy(d->pl[k].name, nm, sizeof d->pl[k].name); }
        if (k >= 0) { d->plid[k] = owner; pl_ic[k] = ic; }
    }
    if (k >= 0) { struct sk *q = &d->pl[k]; q->hits++; if (flags & 0x80) q->brutals++; else if (flags & 8) q->crits++; q->dmg += dmg; q->sdmg += sd; d->pl_dmg += dmg; d->pl_sdmg += sd; d->pl_tlast = now; }
    dunlock(d);
}
#endif
/* a resized window moves the HUD's parent clips: measure them again, a few times while the HUD settles */
static void geom_check(u8 *cv) {
    static float gw, gh; static int left; if (!cv) return;
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74); if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) return;
    if (cw != gw || ch != gh) { if (gw > 0) left = 241; gw = cw; gh = ch; }
    if (left > 0 && --left % 40 == 0) { st.d.fl_gbase = 0; for (int i = 0; i < st.np; i++) st.p[i].chain = 0; }
}
H MS void dps_draw(u8 *obj, u8 *cv) {
    struct dps *d = &st.d;
    if (!d->init) dps_init();
    d->frames++;
    geom_check(cv);
    if (!d->on) { fl_pics(d, 1, 0); fl_show(d, 0); }                                      /* only when switched off by command: the text hides with its clip otherwise */
    if (!d->on || !cv) { d->rect_ok = 0; return; }
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74);
    if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) { d->rect_ok = 0; return; }
    if (!d->font || !d->tex) {
        if (!d->assets_tried || d->frames - d->assets_tried > 300) find_assets(cv);
        if (!d->font || !d->tex) { d->rect_ok = 0; return; }
    }
    long long now = ticks(); dps_track(now);
    float s0 = (float)(int)(ch / 1080.0f + 0.5f); if (s0 < 1.0f) s0 = 1.0f; if (s0 > 3.0f) s0 = 3.0f;
    float s = s0 * (d->zoom >= 0.5f ? d->zoom : 1.0f);              /* panel scale: screen scale times the user's drag size */
    float w = 290 * s, h = d->hh * s;                                 /* the height follows the number of skill rows (set where the numbers are refreshed) */
    float x = cw * 0.012f, y = ch * 0.30f;
    if (d->att) { float k = G_ui[3]; if (!(k > 0.1f && k <= 1.01f)) k = 1.0f; k = 1.0f / k; x = (cw - 1280.0f * k) * 0.5f + k * d->atx; y = (ch - 720.0f * k) * 0.5f + k * d->aty; }
    else if (d->lay_pos >= 0) { x += st.lay[d->lay_pos].dx; y += st.lay[d->lay_pos].dy; }
    if (x < 0) x = 0; if (y < 0) y = 0; if (x > cw - w) x = cw - w; if (y > ch - h) y = ch - h;
    d->rx = x; d->ry = y; d->rw = w; d->rh = h;
    d->hx = x + w - 16 * s; d->hy = y + h - 16 * s; d->hs = 24 * s;
    d->bh = 16 * s; d->by = y + 4.5f * s; d->mby = d->by;                                 /* header buttons: Client / Server, Reset, fold */
    d->cbw = 18 * s; d->cbx = x + w - d->cbw - 9 * s; d->bw = 48 * s; d->bx = d->cbx - d->bw - 4 * s; d->mbw = 56 * s; d->mbx = d->bx - d->mbw - 4 * s; d->vbw = 60 * s; d->vbx = d->mbx - d->vbw - 4 * s; d->rect_ok = 1;
    {   /* hover: the list of the last fights opens under the meter and the skill breakdown beside it (above / left when there is no room) */
        float rowh = 17 * s, lh = rowh * 11 + 8 * s, ly = y + h + 4 * s;
        if (ly + lh > ch) ly = y - lh - 4 * s; if (ly < 0) ly = 0;
        float bw2 = 430 * s, bh2 = rowh * 12 + 8 * s, bx2 = x + w + 6 * s, by2 = ly;
        if (bx2 + bw2 > cw) bx2 = x - bw2 - 6 * s; if (bx2 < 0) bx2 = 0; if (by2 + bh2 > ch) by2 = ch - bh2; if (by2 < 0) by2 = 0;
        float mx = (float)d->fl_mx, my = (float)d->fl_my; int was = d->hover;
        int inm = mx >= x && mx < x + w && my >= y + 24 * s && my < y + h;       /* not over the header: its buttons should not open the lists */
        d->ui_btn = !(my >= d->by && my < d->by + d->bh) ? 0 : mx >= d->vbx && mx < d->vbx + d->vbw ? 4 : mx >= d->mbx && mx < d->mbx + d->mbw ? 1 : mx >= d->bx && mx < d->bx + d->bw ? 2 : mx >= d->cbx && mx < d->cbx + d->cbw ? 3 : 0;
        float pad = 10 * s, ux0 = x, ux1 = x + w, uy0 = y, uy1 = y + h;   /* once open, everything between the meter, the list and the breakdown (gaps included) keeps it open */
        if (ly < uy0) uy0 = ly; if (ly + lh > uy1) uy1 = ly + lh;
        if (bx2 < ux0) ux0 = bx2; if (bx2 + bw2 > ux1) ux1 = bx2 + bw2; if (by2 < uy0) uy0 = by2; if (by2 + bh2 > uy1) uy1 = by2 + bh2;
        int inl = was && mx >= ux0 - pad && mx < ux1 + pad && my >= uy0 - pad && my < uy1 + pad;
        int inb = 0;
        d->hover = d->drag < 0 && !d->rsz && !st.unlocked && (inm || inl || inb);
        d->hlx = x; d->hly = ly; d->hlw = w; d->hlh = lh; d->bdx = bx2; d->bdy = by2; d->bdw = bw2; d->bdh = bh2; d->lrow0 = ly + 3 * s + rowh - 1 * s; d->lrowh = rowh;
        d->hrow = -1;
        if (d->hover && mx >= x && mx < x + w && my >= d->lrow0) { int r = (int)((my - d->lrow0) / rowh); if (r >= 0 && r < d->nhist && r < 10) d->hrow = r; }
        if (!d->hover) d->pin = -1;
        if (d->pin >= d->nhist) d->pin = -1;
    }

    if (!d->ui_t || now - d->ui_t > d->freq / 5 || now < d->ui_t) {      /* numbers to show, five times a second: readable, and a still window makes no Flash calls */
        long long dmg, dur; int mode;                              /* mode 0 waiting, 1 live, 2 idle, 3 last fight */
        struct sk v[NSK]; int vn = 0;
        if (d->active) {
            long long idle = now - d->tlast, cap = (long long)DPS_IDLE * d->freq;
            dur = (d->tlast - d->t0) + (idle < cap ? idle : 0); dmg = d->srv ? d->scur : d->cur; mode = idle < cap ? 1 : 2;
            dlock(d); vn = d->ntab; mcopy(v, d->tab, (u32)vn * sizeof v[0]); dunlock(d);
        } else if (d->has_last) { dmg = d->srv ? d->sfcur : d->fcur; dur = d->fdur; mode = 3; if (d->nhist) { vn = d->hist[0].n; mcopy(v, d->hist[0].sk, (u32)vn * sizeof v[0]); } }
        else { dmg = 0; dur = 0; mode = 0; }
        long long secs = dur / d->freq; if (secs < 0) secs = 0;
        long long dps = dur > 0 ? (long long)((double)dmg * (double)d->freq / (double)dur) : 0;
        if (dur < d->freq / 4) dps = 0;                            /* too short to be meaningful */
        d->ui_sum = 0; for (int i = 0; i < vn; i++) { if (d->srv) v[i].dmg = sround(v[i].sdmg); d->ui_sum += v[i].dmg; }
        sk_sort(v, vn); d->ui_n = vn > 5 ? 5 : vn; mcopy(d->ui_sk, v, (u32)d->ui_n * sizeof v[0]);
        if (d->view) pl_show(d, now, &dmg, &dps, &secs, &mode);
        d->ui_dmg = dmg; d->ui_dps = dps; d->ui_secs = secs; d->ui_mode = mode; d->ui_t = now;
        d->hh = d->cmp ? 94.0f : 108.0f + ROWH(d) * d->ui_n;
    }
    int mode = d->ui_mode;

    u8 *font = d->font, *tex = d->tex;
    u32 saved = *(u32 *)(cv + 0x88); float sx = *(float *)(cv + 0x78), sy = *(float *)(cv + 0x7c); u8 *sfont = *(u8 **)(cv + 0x60);
    *(u8 **)(cv + 0x60) = font;
    d->fl_cw = cw; d->fl_ch = ch;
    wc b[96], e0[1], *p; int fl = fl_prepare(d); e0[0] = 0;
    const char *state = mode == 1 ? "LIVE" : mode == 2 ? "IDLE" : mode == 3 ? "LAST FIGHT" : "WAITING";
    if (fl) {
        fl_show(d, 1); fl_bgdraw(d, s, st.unlocked); fl_bars(d, s); fl_pics(d, s, 1);
#define T(i, tx, ty, tw, em, rgb) (*p = 0, fl_text2(d, i, tx, ty, tw, em, rgb, b))
        float by = d->by + 0.5f * s, xr = x + w - 12 * s;
        p = wput(b, "DAMAGE"); T(72, x + 11 * s, y + 3.5f * s, 0, 13 * s, "FFFFFF");
        p = wput(b, d->srv ? "SERVER" : "CLIENT"); T(71, d->mbx, by, d->mbw, 11 * s, "FFFFFF");
        p = wput(b, d->view ? "PLAYERS" : "SKILLS"); T(89, d->vbx, by, d->vbw, 11 * s, "FFFFFF");
        p = wput(b, "RESET"); T(3, d->bx, by, d->bw, 11 * s, "FFFFFF");
        p = wput(b, d->cmp ? "+" : "-"); T(78, d->cbx, by - s, d->cbw, 12 * s, "FFFFFF");
        p = wput(b, d->view ? "TEAM DPS" : "DPS"); T(73, x + 12 * s, y + 27 * s, 0, 12 * s, "78C8FF");
        p = wshort(b, d->ui_dps); T(0, x + 11 * s, y + 37 * s, 0, 35 * s, "FFDC50");
        p = wput(b, "DAMAGE"); T(74, x + 142 * s, y + 29 * s, 0, 12 * s, "78C8FF");
        p = wshort(b, d->ui_dmg); T(1, xr - 90 * s, y + 27 * s, -90 * s, 15 * s, "FFFFFF");
        p = wput(b, "TIME"); T(75, x + 142 * s, y + 47 * s, 0, 12 * s, "78C8FF");
        p = wtime(b, d->ui_secs); T(2, xr - 90 * s, y + 45 * s, -90 * s, 15 * s, "FFFFFF");
        p = wput(b, state); T(76, xr - 120 * s, y + 64 * s, -120 * s, 12 * s, mode == 1 ? "78FF78" : "A8B4C0");
        for (int r = 0; r < 10; r++) {
            float ty = y + (90 + ROWH(d) * r + (d->view ? 4 : 0)) * s; int f1 = r < 5 ? 79 + 2 * r : 90 + 2 * (r - 5), f2 = f1 + 1;      /* the two text fields of a row: 79-88, 90-99 */
            if (d->cmp || r >= d->ui_n) { fl_text2(d, f1, x, y, 0, 12 * s, "FFFFFF", e0); fl_text2(d, f2, x, y, 0, 12 * s, "FFFFFF", e0); continue; }
            p = wput(b, d->ui_sk[r].name); T(f1, x + (d->view ? 40 : 14) * s, ty, 0, 12.5f * s, "FFFFFF");
            p = wshort(b, d->ui_sk[r].dmg); p = wput(p, "   "); if (d->view && d->ui_dps > 0 && d->ui_sum > 0) { p = wshort(p, (long long)((double)d->ui_dps * (double)d->ui_sk[r].dmg / (double)d->ui_sum)); p = wput(p, "/s   "); } p = wpct(p, d->ui_sk[r].dmg, d->ui_sum); T(f2, xr - 152 * s, ty, -150 * s, 12.5f * s, "FFFFFF");
        }
        if (d->cmp) p = b;
        else if (d->view) p = wput(b, d->ui_n ? "Damage of every player near you" : "No player near you has done damage yet");
        else if (!d->srv) p = wput(b, "Damage as shown on screen");
        else if (!d->fseen) p = wput(b, "The server sent no real damage yet");
        else {                                                      /* how much of the shown damage really landed */
            long long sh = d->active ? d->cur : d->has_last ? d->fcur : 0; p = wput(b, "Real damage");
            if (sh > 0) { p = wput(p, ": "); p = wpct(p, d->ui_dmg, sh); p = wput(p, " of what is shown"); }
        }
        T(77, x + 12 * s, y + h - 18 * s, 0, 11 * s, d->srv && !d->fseen ? "FF9A7A" : "8896A5");
#undef T
    } else d->rect_ok = 0;                                          /* login and loading screens have no HUD: nothing to show or click */
    if (fl) {   /* history list: header in text 4, rows in 5..14 (empty when the mouse is elsewhere) */
        float rowh = 17 * s; wc e[1]; e[0] = 0;
        if (d->hover) { p = wput(b, d->nhist ? "LAST FIGHTS" : "NO FIGHTS YET"); *p = 0; fl_text(d, 4, d->hlx + 10 * s, d->hly + 3 * s, 13 * s, "78C8FF", b); } else fl_text(d, 4, d->hlx, d->hly, 13 * s, "78C8FF", e);
        for (int r = 0; r < 10; r++) {
            if (d->hover && r < d->nhist) {
                long long hm = d->hist[r].ms, hd = d->srv ? d->hist[r].sdmg : d->hist[r].dmg, hdps = hm > 0 ? hd * 1000 / hm : 0;
                p = wint(b, r + 1); p = wput(p, "   "); p = wtime(p, hm / 1000); p = wput(p, "   "); p = wshort(p, hd); p = wput(p, " dmg   "); p = wshort(p, hdps); p = wput(p, " dps"); *p = 0;
                fl_text(d, 5 + r, d->hlx + 10 * s, d->hly + 3 * s + (r + 1) * rowh, 14 * s, r == 0 ? "FFFFFF" : "C8C8C8", b);
            } else fl_text(d, 5 + r, d->hlx, d->hly, 14 * s, "FFFFFF", e);
        }
        if (d->hover) bd_text(d, s, now); else if (d->bd_on) bd_clear(d, s);
        d->bd_on = d->hover;
    }
    *(u8 **)(cv + 0x60) = sfont; *(u32 *)(cv + 0x88) = saved; *(float *)(cv + 0x78) = sx; *(float *)(cv + 0x7c) = sy;
    if (!d->logged && d->frames > 5) {
        d->logged = 1; dlog_num("canvas width", (long long)cw); dlog_num("canvas height", (long long)ch); dlog_num("panel x", (long long)x); dlog_num("panel y", (long long)y);
        dlog("first panel drawn"); dps_write_log();
    }
}
/* clicks on the panel never reach the game; it can always be dragged by its header, and anywhere while /ui unlock */
static int dps_msg(MSG *m) {
    struct dps *d = &st.d; u32 id = m->message;
    if (id < 0x200 || id > 0x203 || !d->on || !d->rect_ok) return 0;
    float mx = (short)(m->lParam & 0xffff), my = (short)((m->lParam >> 16) & 0xffff);
    int in = mx >= d->rx && mx < d->rx + d->rw && my >= d->ry && my < d->ry + d->rh;
    int lst = d->hover && ((mx >= d->hlx && mx < d->hlx + d->hlw && my >= d->hly && my < d->hly + d->hlh) || (mx >= d->bdx && mx < d->bdx + d->bdw && my >= d->bdy && my < d->bdy + d->bdh));
    int row = my >= d->by - 3 && my < d->by + d->bh + 3, btn = !row ? 0 : mx >= d->vbx - 2 && mx < d->vbx + d->vbw + 2 ? 4 : mx >= d->mbx - 2 && mx < d->mbx + d->mbw + 2 ? 1 : mx >= d->bx - 2 && mx < d->bx + d->bw + 2 ? 2 : mx >= d->cbx - 2 && mx < d->cbx + d->cbw + 3 ? 3 : 0;
    if (lst) in = 1;                                                                                             /* the fight list and the breakdown swallow clicks too */
    if (id == 0x200) {
        if (d->rsz) {
            if (!(m->wParam & 1)) { d->rsz = 0; dps_save_size(); return 0; }
            float z = d->rz0 + (mx - d->rzx) / (290.0f * (d->hs / 24.0f / (d->zoom > 0 ? d->zoom : 1.0f))); d->zoom = z < 0.5f ? 0.5f : z > 3.0f ? 3.0f : z; return 0;
        }
        if (d->drag >= 0) {
            if (!(m->wParam & 1)) { d->drag = -1; save_layout(); return 0; }
            struct lay *l = &st.lay[d->lay_pos];
            l->dx = (float)(int)(d->startdx + (mx - d->grabx)); l->dy = (float)(int)(d->startdy + (my - d->graby));
        }
        return 0;
    }
    if (id == 0x201 || id == 0x203) {
        if (!in) return 0;
        d->swallow = 1;
        if (lst) {      /* click a fight in the list to pin its breakdown, click it again to let go */
            if (id == 0x201 && mx >= d->hlx && mx < d->hlx + d->hlw && my >= d->lrow0) { int r = (int)((my - d->lrow0) / d->lrowh); if (r >= 0 && r < d->nhist && r < 10) d->pin = d->pin == r ? -1 : r; }
            m->message = 0; return 1;
        }
        if (btn == 1) { d->srv = !d->srv; d->ui_t = 0; dps_save_mode(); m->message = 0; return 1; }
        if (btn == 4) { d->view = !d->view; d->ui_t = 0; dps_save_mode(); m->message = 0; return 1; }
        if (btn == 3) { d->cmp = !d->cmp; d->ui_t = 0; dps_save_mode(); m->message = 0; return 1; }
        if (btn == 2) { dps_reset(); d->ui_t = 0; m->message = 0; return 1; }
        if (mx >= d->hx && my >= d->hy) { d->rsz = 1; d->rzx = (int)mx; d->rz0 = d->zoom; }
        else if (!d->att && (st.unlocked || my < d->ry + 24 * (d->hs / 24.0f)) && d->lay_pos >= 0) { d->drag = d->lay_pos; d->grabx = (int)mx; d->graby = (int)my; d->startdx = st.lay[d->lay_pos].dx; d->startdy = st.lay[d->lay_pos].dy; }
        m->message = 0; return 1;
    }
    if (d->rsz) { d->rsz = 0; dps_save_size(); }
    if (d->drag >= 0) { d->drag = -1; save_layout(); }
    if (d->swallow) { d->swallow = 0; m->message = 0; return 1; }
    return 0;
}
H MS void dps_update(u8 *meter, u8 *results) {              /* replaces the game's call into DamageMeter::Update */
    if (FOFF(F_DPS)) { P_UPDATE(meter, results); return; }
    st.d.meter = meter; st.d.ncalls++;
    u64 flags = *(u64 *)(results + 0x2a0); u8 *proto = *(u8 **)(results + 0x38);              /* read before the game's own code runs */
    long long before = *(long long *)(meter + 0x68);
    float fac = fac_get(*(u64 *)(results + 0x20));              /* +0x20: the target's entity id */
    P_UPDATE(meter, results);
    sk_hit(flags, proto, before, *(long long *)(meter + 0x68), fac);
}
#ifndef MOCK
/* the power result message as it arrives: [+8] unknown protobuf fields, [+0x10] the archive string.
   The server can attach field 15 (fixed32 float) = applied damage / shown damage; remember it for the hit's target */
static int ptr_ok(u64 p) { return p > 0x10000 && p < 0x00007fffffffffffULL && !(p & 7); }
static void fac_msg(u8 *msg) {
    struct dps *d = &st.d;
    u8 *s = *(u8 **)(msg + 0x10); if (!ptr_ok((u64)s)) return;
    u64 len = *(u64 *)(s + 0x10), cap = *(u64 *)(s + 0x18); if (len < 4 || len > 4096 || cap < len || cap > 0x100000) return;
    const u8 *p = cap >= 16 ? *(const u8 **)s : s; if ((u64)p <= 0x10000 || (u64)p >= 0x00007fffffffffffULL) return;
    const u8 *e = p + len; u64 v[4];
    for (int i = 0; i < 4; i++) {                          /* replication policy, message flags, power, target id */
        u64 x = 0; int sh = 0;
        for (;;) { if (p >= e || sh > 63) return; u8 c = *p++; x |= (u64)(c & 0x7f) << sh; sh += 7; if (!(c & 0x80)) break; }
        v[i] = x;
    }
    if (!v[3]) return;
    u64 own = 0, rf = 0; long long dmg = 0; int ok = 1;       /* who gets the credit, what kind of hit, and the damage by type */
#define RD(x) do { u64 x_ = 0; int sh_ = 0; for (;;) { if (p >= e || sh_ > 63) { ok = 0; break; } u8 c_ = *p++; x_ |= (u64)(c_ & 0x7f) << sh_; sh_ += 7; if (!(c_ & 0x80)) break; } (x) = x_; } while (0)
    { u64 pw = 0, t; if (v[1] & 2) pw = v[3]; else if (!(v[1] & 1)) RD(pw);
      if (v[1] & 8) own = pw; else if (!(v[1] & 4)) RD(own);
      if (v[1] & 16) RD(rf);
      for (int i = 0; i < 3; i++) if (ok && (v[1] & (64u << i))) { RD(t); dmg += (long long)(t & 0xffffffffu); } }
#undef RD
    float f = 1.0f;
    u8 *uf = *(u8 **)(msg + 8);
    if (ptr_ok((u64)uf)) {
        u8 *a = *(u8 **)uf, *z = *(u8 **)(uf + 8);
        if (ptr_ok((u64)a) && ptr_ok((u64)z) && z >= a && (u64)(z - a) <= 16 * 8 && !((u64)(z - a) & 15))
            for (; a < z; a += 16) if ((*(u32 *)a & 0x1fffffff) == 15) { float t = *(float *)(a + 8); if (t > 0.000001f && t < 1000.0f) { f = t; d->fseen = 1; } }
    }
    fac_set(v[3], f);
    if (ok) pl_hit(v[3], own, rf, dmg, f);
}

H MS long long dps_pr_msg(void *conn, void *ctx, u8 *msg) {     /* replaces the call into GameConnection::handlePowerResultMessage */
    if (msg && st.d.init && !FOFF(F_DPS)) fac_msg(msg);
    return ((MS long long (*)(void *, void *, u8 *))orig_pr)(conn, ctx, msg);
}
#endif
H MS void dps_render(u8 *obj, u8 *canvas) {                 /* replaces the virtual PostRenderDraw call */
    void **vt = *(void ***)obj;
    ((fVirt)vt[0x2d8 / 8])(obj, canvas);
    dps_draw(obj, canvas);
    buff_draw(canvas);
    if (0) hp_draw();          /* health numbers on the target bar: debugging aid, switched off */
    box_draw(canvas);
    search_draw(canvas);
    craft_draw(canvas);
    bulk_draw();
    favs_draw();
    dpsbar_draw();
    closet_draw(canvas);
}
