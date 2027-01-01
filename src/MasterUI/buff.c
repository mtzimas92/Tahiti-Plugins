/* ---- buff list: every condition the game would put in its small buff selector, shown as a row of icons or as a text list ----
   Fed by two things the client already does: when it sends a buff to the UI (UIEvent_UpdateClientBuff) or rebuilds all of them
   (UIEvent_RefreshClientBuffs) it first asks Condition::ShouldUpdateUI. Jarvis wraps that question (only for those two callers) and calls
   buff_note with the condition; the list is cleared when the game rebuilds. Time left comes from the condition's own elapsed time.
   Pointing at a buff shows the item it came from: data/buff_items.bin lists the items that can start each power, the hero's gear is
   searched for them, and the game writes the tooltip of the one that is worn. A used-up item gets its name and description. */
#define BF_N 32
const u8 *buff_blob;
struct bfe { u64 cp, pw; long long end, rem, dur; int inf, paused, type, boost, stack, from, src, worn; u64 item; char icon[96]; wc name[40], tip[1600]; };
static struct bfe bfv[BF_N], bf_v[BF_N];                                   /* what is running, and what was drawn last */
static int bf_vn, bf_text, bf_lay_ipos, bf_cols, bf_nhid; static float bf_cx, bf_cy, bf_cw, bf_ch;   /* the cells drawn last: a row of icons, or the lines of the list */
static u64 bf_hid[128];                                                    /* buffs the player hid, by power */
static int bfn, bf_init, bf_on, bf_lay_on, bf_lay_pos, bf_drag, bf_swallow, bf_rect_ok, bf_grabx, bf_graby, bf_loglen, bf_nnote;
static volatile long bf_lk;
static float bf_rx, bf_ry, bf_rw, bf_rh, bf_startdx, bf_startdy;
static char bf_log[3072];
static void bf_lock(void) { while (_InterlockedExchange(&bf_lk, 1)) { } }
static void bf_unlock(void) { _InterlockedExchange(&bf_lk, 0); }
static void bf_hid_load(void) {
    static char f[128 * 18 + 1]; if (!file_path("buff_hidden.txt")) return;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x80000000u, 1, 0, 3, 0x80, 0); if (h == (void *)-1) return;
    u32 got = 0; ((fIO)imp_ReadFile)(h, f, sizeof f - 1, &got, 0); ((fClose)imp_CloseHandle)(h); f[got < sizeof f ? got : 0] = 0;
    for (const char *p = f; *p && bf_nhid < 128;) {
        u64 v = 0; int k = 0;
        for (; (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f'); p++, k++) v = v << 4 | (u64)(*p <= '9' ? *p - '0' : *p - 'a' + 10);
        if (k == 16) bf_hid[bf_nhid++] = v;
        while (*p && !((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f'))) p++;
    }
}
static void bf_hid_save(void) {
    static char f[128 * 18]; int n = 0;
    for (int i = 0; i < bf_nhid; i++) { for (int k = 0; k < 16; k++) f[n++] = "0123456789abcdef"[(bf_hid[i] >> (60 - 4 * k)) & 15]; f[n++] = '\r'; f[n++] = '\n'; }
    write_file("buff_hidden.txt", f, (u32)n);
}
static u64 bf_key(const struct bfe *b) { return b->pw ? b->pw : b->cp; }
static int bf_is_hid(const struct bfe *b) { u64 k = bf_key(b); for (int i = 0; i < bf_nhid; i++) if (bf_hid[i] == k) return 1; return 0; }
static int bf_same(const struct bfe *a, const struct bfe *b) { int q = 0; if (a->type != b->type) return 0; while (a->name[q] && a->name[q] == b->name[q]) q++; return a->name[q] == b->name[q]; }
static void bf_setup(void) {
    load_layout(); bf_hid_load(); bf_init = 1; bf_drag = 0;
    bf_lay_pos = layout_for("Buff_Pos"); bf_lay_on = layout_for("Buff_On"); bf_lay_ipos = layout_for("Buff_IconPos");
    bf_on = !(bf_lay_on >= 0 && st.lay[bf_lay_on].dx == 2);                /* on unless it was switched off */
    bf_text = bf_lay_on >= 0 && st.lay[bf_lay_on].dy == 1;                  /* icons unless the text list was chosen */
}
static void bf_save_on(void) { if (bf_lay_on >= 0) { st.lay[bf_lay_on].dx = bf_on ? 1.0f : 2.0f; st.lay[bf_lay_on].dy = bf_text ? 1.0f : 0; save_layout(); } }
#ifndef MOCK
#define BF_GDB (*(u8 **)(MHO_BASE + 0x2c5c0e8))
#define bf_ui_type ((int (*)(u8 *))(MHO_BASE + 0x19fd3e0))
#define bf_boost ((u8 (*)(u8 *))(MHO_BASE + 0x19fe820))
#define bf_icon ((void (*)(u8 *, u64 *))(MHO_BASE + 0x19f9d70))
#define bf_elapsed ((long long *(*)(u8 *, void *))(MHO_BASE + 0x14212a0))
static long long bf_now(void) {
    static long long f; long long v = 0;
    if (!f) { ((fQpc)imp_QueryPerformanceFrequency)(&f); if (f <= 0) f = 10000000; }
    ((fQpc)imp_QueryPerformanceCounter)(&v);
    return v / f * 1000 + (v % f) * 1000 / f;
}
static void bf_logs(const char *s) { while (*s && bf_loglen < (int)sizeof bf_log - 2) bf_log[bf_loglen++] = *s++; bf_log[bf_loglen] = 0; }
static void bf_logn(long long v) { char t[24]; char *p = t; if (v < 0) { *p++ = '-'; v = -v; } p = pnum(p, v); *p = 0; bf_logs(t); }
static void bf_logh(u64 v) { char t[17]; for (int i = 0; i < 16; i++) t[i] = "0123456789abcdef"[(v >> (60 - 4 * i)) & 15]; t[16] = 0; bf_logs(t); }
/* the game's asset name for an id (its icon path): the same table lookup the game does inline when it sends a buff */
static int bf_asset(u64 id, char *out, int n) {
    u8 *gd = BF_GDB; out[0] = 0;
    if (!ptr_ok((u64)gd) || !id) return 0;
    u8 *base = *(u8 **)(gd + 0x110), *end = *(u8 **)(gd + 0x118);
    if (!ptr_ok((u64)base) || !ptr_ok((u64)end) || end <= base || end - base > (1 << 26)) return 0;
    if (id == *(u64 *)(gd + 0x158)) return 0;
    long long cnt = ((end - base) >> 4) - 1, idx = (long long)((u64)cnt & id) * 2;
    u8 *node = *(u8 **)(base + idx * 8), *rec = 0;
    if (node) {
        if (ptr_ok((u64)node) && *(u64 *)(node + 0x10) == id) rec = node;
        else {
            u8 *stop = *(u8 **)(base + idx * 8 + 8);
            for (int g = 0; g < 64 && node != stop; g++) {
                node = *(u8 **)(node + 8); if (!ptr_ok((u64)node)) break;
                if (*(u64 *)(node + 0x10) == id) { rec = node; break; }
            }
        }
    }
    if (!rec) return 0;
    u8 *s = rec + 0x18; const char *t = *(const char **)(s + 0x40);
    if (!t) t = *(u64 *)(s + 0x20) >= 0x10 ? *(const char **)(s + 8) : (const char *)(s + 8);
    if (!ptr_ok((u64)t) && !((u64)t > 0x10000 && (u64)t < 0x00007fffffffffffULL)) return 0;
    int k = 0; for (; t[k] && k < n - 1; k++) out[k] = t[k]; out[k] = 0; return k;
}
/* "MarvelUIIcons.Power_BlazingShield" -> "Power Blazing Shield": the last resort when neither the buff nor its power has a name */
static void bf_pretty(const char *p, wc *o, int n) {
    int from = 0, k = 0; for (int i = 0; p[i]; i++) if (p[i] == '/' || p[i] == '\\' || p[i] == '.') from = i + 1;
    for (int i = from; p[i] && k < n - 2; i++) {
        char c = p[i]; if (c == '_') c = ' ';
        if (i > from && c >= 'A' && c <= 'Z' && p[i - 1] >= 'a' && p[i - 1] <= 'z') o[k++] = ' ';
        o[k++] = (wc)(unsigned char)c;
    }
    o[k] = 0;
}
/* the text of one of the game's LocaleStrings */
static const u8 *bf_ls(const u8 *ls) { const u8 *t = *(const u8 **)(ls + 0x50); return t ? t : *(u64 *)(ls + 0x30) >= 0x10 ? *(const u8 **)(ls + 0x18) : ls + 0x18; }
/* length of a style mark such as #purplecard# or #/purplecard# at t, 0 when it is not one */
static int bf_mark(const u8 *t) {
    int k = 1; if (t[0] != '#') return 0;
    if (t[1] == '/') k = 2;
    int a = k; while (k < 40 && ((t[k] >= 'a' && t[k] <= 'z') || (t[k] >= 'A' && t[k] <= 'Z'))) k++;
    return k > a && t[k] == '#' ? k + 1 : 0;
}
/* the game's text for a string id (Localization::TranslateId), without markup; 0 when it has none */
#define bf_translate ((u8 *(*)(u64, u64))(MHO_BASE + 0x18b1130))
#define bf_find_proto ((void *(*)(void *, u64 *))(MHO_BASE + 0x158e290))
#define bf_as_power ((u8 *(*)(void *))(MHO_BASE + 0x13ebf00))
static int bf_string(u64 id, wc *o, int n) {
    o[0] = 0; if (!id) return 0;
    u8 *ls = bf_translate(id, 0); if (!ls) return 0;
    const u8 *t = bf_ls(ls);
    int k = 0;
    for (int in = 0; *t && k < n - 1; t++) {
        int m = in ? 0 : bf_mark(t); if (m) { t += m - 1; continue; }
        if (*t == '<') in = 1; else if (*t == '>') in = 0;
        else if (!in) {
            if (*t < 0x80) { if (*t >= ' ') o[k++] = *t; else if (*t == '\n' && k) o[k++] = ' '; }
            else if ((*t & 0xe0) == 0xc0 && t[1]) { o[k++] = (wc)(((*t & 31) << 6) | (t[1] & 63)); t++; }
            else if ((*t & 0xf0) == 0xe0 && t[1] && t[2]) { o[k++] = (wc)(((*t & 15) << 12) | ((t[1] & 63) << 6) | (t[2] & 63)); t += 2; }
        }
    }
    o[k] = 0; return k;
}
/* the buff's own name, else the name of the power that made it */
static int bf_name(u8 *cond, u64 pw, wc *o, int n) {
    u8 *proto = *(u8 **)(cond + 0x60);
    if (proto && bf_string(*(u64 *)(proto + 0xf0), o, n)) return 1;
    u8 *gd = BF_GDB; if (!gd || !pw || pw == *(u64 *)(MHO_BASE + 0x2c69c40)) return 0;
    void *pp = bf_find_proto(*(void **)(gd + 0x380), &pw); u8 *pwr = pp ? bf_as_power(pp) : 0;
    return pwr && bf_string(*(u64 *)(pwr + 0x160), o, n) ? 2 : 0;
}
static u8 *bf_game(void) { return *(u8 **)(MHO_BASE + 0x2c4c660); }
static u8 *bf_player(void) { u8 *game = bf_game(); return game ? ((u8 *(*)(void *, int))(MHO_BASE + 0x1754540))(game, 0) : 0; }
static u8 *bf_avatar(void) { u8 *pl = bf_player(), *link = pl ? *(u8 **)(pl + 0x858) : 0; return link ? ((u8 *(*)(u8 *))(MHO_BASE + 0x14105e0))(link) : 0; }
/* ---- the item a buff came from ---- */
struct bfit { u64 ref, name, desc, flavour, icon; };                           /* buff_items.bin, see tools/buffitems.py */
struct bfpw { u64 ref; u32 first; unsigned short n, own; };
#define BF_ITEMS ((const struct bfit *)(buff_blob + 8))
#define BF_POWERS ((const struct bfpw *)(BF_ITEMS + ((const u32 *)buff_blob)[1]))
#define BF_LINKS ((const unsigned short *)(BF_POWERS + ((const u32 *)buff_blob)[0]))
#define bf_scope_enter ((void (*)(u64 *, void *))(MHO_BASE + 0x18c4ea0))    /* the game's "current game", empty while the HUD is drawn */
#define bf_scope_leave ((void (*)(u64 *))(MHO_BASE + 0x18c5230))
#define bf_get_entity ((u8 *(*)(void *, u64, int))(MHO_BASE + 0x1410b40))   /* EntityManager::GetEntity(game, id, flags) */
#define bf_find_items ((int (*)(u8 *, const u64 *, int, void *))(MHO_BASE + 0x17a0990))   /* InventoryIterator::GetMatchingContained(owner, item, flags, ids) */
#define bf_item_tip ((void (*)(u8 *, void *, u8 *, u64, const u64 *, u8 *))(MHO_BASE + 0x17aad80))   /* Item::GetTooltipText(sections, player, interaction, target, compared item) */
#define bf_item_action ((u64 (*)(u8 *))(MHO_BASE + 0x181a0f0))              /* what clicking the item would do, from its place in the inventory */
#define bf_cond_by_id ((u8 *(*)(u8 *, u64))(MHO_BASE + 0x17e9690))          /* ConditionCollection::GetCondition(id) */
#define bf_cond_tip ((void (*)(u8 *, void *, u8 *))(MHO_BASE + 0x19fbef0))  /* Condition::GetTooltipText(sections, agent) */
#define bf_sect_make ((void (*)(void *))(MHO_BASE + 0x177cb50))             /* TooltipSectionData: type +0, text +8, a list of sections +0x258, 0x290 bytes */
#define bf_sect_free ((void (*)(void *))(MHO_BASE + 0x1482b40))
static int bf_src(u64 pw) {
    if (!buff_blob) return -1;
    int lo = 0, hi = (int)((const u32 *)buff_blob)[0] - 1; const struct bfpw *t = BF_POWERS;
    while (lo <= hi) { int m = (lo + hi) / 2; if (t[m].ref == pw) return m; if (t[m].ref < pw) lo = m + 1; else hi = m - 1; }
    return -1;
}
/* the item among a power's sources that the hero wears: its entity id, and which item it is */
static u64 bf_worn(int src, int *which) {
    const struct bfpw *p = &BF_POWERS[src]; u8 *av = bf_avatar(); if (!av) return 0;
    for (int i = 0; i < p->n; i++) {
        int k = BF_LINKS[p->first + i]; u64 ref = BF_ITEMS[k].ref, ids[64];
        struct { u64 *b, *e, *cap; void *alloc; u64 rest[2]; } v = { ids, ids, ids + 64, 0, { 0, 0 } };
        bf_find_items(av, &ref, 0, &v);
        if (v.b == ids && v.e > ids) { *which = k; return ids[0]; }
    }
    return 0;
}
/* a name for a buff without one: the worn item's, else the shortest name when only a few items share the power */
static int bf_item_name(const struct bfe *b, wc *o, int n) {
    if (b->worn >= 0) return bf_string(BF_ITEMS[b->worn].name, o, n) ? 3 : 0;
    if (b->src < 0 || BF_POWERS[b->src].n > 5) return 0;
    int best = 0;
    for (int i = 0; i < BF_POWERS[b->src].n; i++) {
        wc t[96]; int k = bf_string(BF_ITEMS[BF_LINKS[BF_POWERS[b->src].first + i]].name, t, 96);
        if (k && (!best || k < best)) { best = k; int q = 0; for (; t[q] && q < n - 1; q++) o[q] = t[q]; o[q] = 0; }
    }
    return best ? 3 : 0;
}
/* the tooltip's text: characters, new lines, 1 + two values for a colour, 2 for the normal colour, 3 for a gap */
#define BT_N 4096
static wc bt[BT_N]; static int bt_n;
static void bt_put(wc c) { if (bt_n < BT_N - 1) bt[bt_n++] = c; bt[bt_n] = 0; }
static void bt_colour(u32 rgb) { if (bt_n < BT_N - 4) { bt_put(1); bt_put((wc)(0x1000 | (rgb >> 12))); bt_put((wc)(0x1000 | (rgb & 0xfff))); } }
static void bt_ascii(const char *a) { while (*a) bt_put((wc)(unsigned char)*a++); }
static int bf_hex(u8 c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
/* the game's marked-up text; returns how many characters it had */
static int bt_markup(const u8 *t) {
    u32 st_[8]; int sp = 0, seen = 0;
    while (*t) {
        int m = bf_mark(t); if (m) { t += m; continue; }
        if (*t == '<') {
            const u8 *e = t; while (*e && *e != '>') e++;
            if (!*e) break;
            if (t[1] == 'f' || t[1] == 'F') {
                u32 c = sp > 0 && sp <= 8 ? st_[sp - 1] : 0xffffffff;
                for (const u8 *q = t; q + 7 < e; q++) if (*q == '#') { u32 v = 0; int k = 1; for (; k <= 6 && bf_hex(q[k]) >= 0; k++) v = v << 4 | (u32)bf_hex(q[k]); if (k == 7) c = v; break; }
                if (sp < 8) st_[sp] = c; sp++;
                if (c == 0xffffffff) bt_put(2); else bt_colour(c);
            } else if (t[1] == '/' && (t[2] == 'f' || t[2] == 'F')) {
                if (sp > 0) sp--; u32 c = sp > 0 && sp <= 8 ? st_[sp - 1] : 0xffffffff;
                if (c == 0xffffffff) bt_put(2); else bt_colour(c);
            } else if ((t[1] == 'b' || t[1] == 'B') && (t[2] == 'r' || t[2] == 'R')) bt_put('\n');
            t = e + 1; continue;
        }
        if (*t < 0x80) { if (*t == '\n') bt_put('\n'); else if (*t >= ' ') { bt_put(*t); if (*t > ' ') seen++; } t++; }
        else if ((*t & 0xe0) == 0xc0 && t[1]) { bt_put((wc)(((*t & 31) << 6) | (t[1] & 63))); seen++; t += 2; }
        else if ((*t & 0xf0) == 0xe0 && t[1] && t[2]) {
            wc c = (wc)(((*t & 15) << 12) | ((t[1] & 63) << 6) | (t[2] & 63));   /* the list's font has no typographic dashes, quotes or dots */
            if (c == 0x2026) bt_ascii("..."); else bt_put(c >= 0x2010 && c <= 0x2015 ? '-' : c == 0x2018 || c == 0x2019 ? '\'' : c == 0x201c || c == 0x201d ? '"' : c == 0x2022 ? '*' : c);
            seen++; t += 3;
        }
        else t++;
    }
    return seen;
}
static void bt_sections(u8 *b, u8 *e, int deep) {
    for (; b && b + 0x290 <= e && bt_n < BT_N - 200; b += 0x290) {
        int was = bt_n; if (*(int *)b == 5) continue;                           /* the picture: its text is the icon's name */
        if (bt_markup(bf_ls(b + 8))) { bt_put(2); bt_put('\n'); } else { bt_n = was; bt[bt_n] = 0; if (*(int *)b == 1 && bt_n) bt_put(3); }
        if (deep < 2) bt_sections(*(u8 **)(b + 0x258), *(u8 **)(b + 0x260), deep + 1);
    }
}
static void bt_id(u64 id) { u8 *ls = id ? bf_translate(id, 0) : 0; if (ls && bt_markup(bf_ls(ls))) { bt_put(2); bt_put('\n'); } }
/* fills bt for one buff */
static void bf_tip_build(const struct bfe *b) {
    bt_n = 0; bt[0] = 0;
    u8 *game = bf_game(), *pl = bf_player(); if (!game || !pl) return;
    static u64 sect[0x290 / 8]; u64 before = 0;
    bf_scope_enter(&before, game);
    if (b->worn >= 0) {
        u8 *it = bf_get_entity(game, b->item, 0);
        if (it && *(u64 *)(it + 0x340) == BF_ITEMS[b->worn].ref) {
            bf_sect_make(sect);
            u64 target = *(u64 *)(pl + 0xe78);                                  /* the same arguments as the inventory window */
            bf_item_tip(it, (u8 *)sect + 0x258, pl, bf_item_action(it + 0x310), &target, 0);
            bt_sections(*(u8 **)((u8 *)sect + 0x258), *(u8 **)((u8 *)sect + 0x260), 0);
            bf_sect_free(sect);
        }
    }
    if (!bt_n) {
        const struct bfit *one = b->worn >= 0 ? &BF_ITEMS[b->worn] : b->src >= 0 && BF_POWERS[b->src].n == 1 ? &BF_ITEMS[BF_LINKS[BF_POWERS[b->src].first]] : 0;
        bt_colour(0xffcc66);
        if (one) bt_id(one->name); else { for (int i = 0; b->name[i]; i++) bt_put(b->name[i]); bt_put(2); bt_put('\n'); }
        if (one && one->desc) { bt_put(3); bt_id(one->desc); }
        else if (b->tip[0]) { bt_put(3); for (int i = 0; b->tip[i]; i++) bt_put(b->tip[i]); bt_put('\n'); }
        if (one && one->flavour) { bt_put(3); bt_colour(0x9a9a9a); bt_id(one->flavour); }
        if (!one && b->src >= 0) {
            const struct bfpw *p = &BF_POWERS[b->src]; wc last[96]; last[0] = 0; int shown = 0;
            bt_put(3); bt_colour(0x9a9a9a); bt_ascii("From one of these items:"); bt_put(2); bt_put('\n');
            for (int i = 0; i < p->n; i++) {
                wc t[96]; int q = 0; if (!bf_string(BF_ITEMS[BF_LINKS[p->first + i]].name, t, 96)) continue;
                while (t[q] && t[q] == last[q]) q++; if (t[q] == last[q]) continue;
                if (++shown > 8) { bt_ascii("..."); bt_put('\n'); break; }
                for (q = 0; (last[q] = t[q]) != 0; q++) bt_put(t[q]); bt_put('\n');
            }
        }
    }
    bf_scope_leave(&before);
    while (bt_n && (bt[bt_n - 1] == '\n' || bt[bt_n - 1] == 3 || bt[bt_n - 1] == 2)) bt[--bt_n] = 0;
}
/* the game's own line about a buff, with its stacks and percentages filled in */
static void bf_cond_text(u8 *cond, wc *o, int n) {
    o[0] = 0; u8 *game = bf_game(), *av = bf_avatar(), *proto = *(u8 **)(cond + 0x60);
    if (!game || !av || !proto || !*(u64 *)(proto + 0xd8)) return;
    static u64 sect[0x290 / 8]; u64 before = 0; int keep = bt_n, k = 0; static wc hold[BT_N];
    for (int i = 0; i <= keep; i++) hold[i] = bt[i];
    bf_scope_enter(&before, game);
    bf_sect_make(sect); bf_cond_tip(cond, (u8 *)sect + 0x258, av);
    bt_n = 0; bt[0] = 0; bt_sections(*(u8 **)((u8 *)sect + 0x258), *(u8 **)((u8 *)sect + 0x260), 0);
    bf_sect_free(sect); bf_scope_leave(&before);
    for (int i = 0; i < bt_n && k < n - 1; i++) { if (bt[i] == 1) i += 2; else if (bt[i] > 3) o[k++] = bt[i]; }
    while (k && o[k - 1] == '\n') k--; o[k] = 0;
    for (int i = 0; i <= keep; i++) bt[i] = hold[i]; bt_n = keep;
}
/* how many times it is stacked on the local player's hero */
static int bf_stack(u8 *cond) {
    u8 *av = bf_avatar(); if (!av) return 1;
    int n = ((int (*)(u8 *, u8 *))(MHO_BASE + 0x17a1f10))(av + 0x6d8, cond); return n > 0 && n < 1000 ? n : 1;
}
static void bf_drop(int i) { for (int j = i; j + 1 < bfn; j++) bfv[j] = bfv[j + 1]; bfn--; }
/* the game asked whether this condition goes to the UI and the answer was yes */
H MS void buff_note(u8 *cond) {
    if (!bf_init) bf_setup();
    if (!bf_on || !ptr_ok((u64)cond)) return;
    u64 pw = *(u64 *)(cond + 0x28), cp = *(u64 *)(cond + 0x30);
    long long dur = *(long long *)(cond + 0x288); int paused = *(u64 *)(cond + 0x280) != 0;
    u8 tmp[0x80]; for (int i = 0; i < 0x80; i++) tmp[i] = 0;
    long long *e = bf_elapsed(cond, tmp);
    int inf = dur <= 0 || dur > 86400000LL * 30; long long rem = 0, elapsed = e && (u64)e > 0x10000 ? e[1] / 1000 : -1;
    if (!inf) { rem = elapsed >= 0 ? dur - elapsed : dur; if (rem < -2000 || rem > dur + 2000) rem = dur; if (rem < 0) rem = 0; }
    int type = bf_ui_type(cond), boost = bf_boost(cond) != 0;
    u64 icon = 0; bf_icon(cond, &icon);
    int stack = bf_stack(cond), src = bf_src(pw);
    long long now = bf_now();
    bf_lock();
    int at = -1; for (int i = 0; i < bfn; i++) if (bfv[i].cp == cp && bfv[i].pw == pw) { at = i; break; }
    if (!inf && rem <= 0) { if (at >= 0) bf_drop(at); bf_unlock(); return; }
    int isnew = 0;
    if (at < 0) { if (bfn >= BF_N) { bf_unlock(); return; } at = bfn++; isnew = 1; bfv[at].name[0] = 0; bfv[at].tip[0] = 0; bfv[at].item = 0; bfv[at].worn = -1; bfv[at].icon[0] = 0; bfv[at].src = src; }
    struct bfe *b = &bfv[at];
    int tell = isnew || b->stack != stack;
    b->cp = cp; b->pw = pw; b->dur = inf ? 0 : dur; b->rem = rem; b->end = now + rem; b->inf = inf; b->paused = paused; b->type = type; b->boost = boost; b->stack = stack;
    if (isnew && src >= 0) { b->item = bf_worn(src, &b->worn); if (b->worn < 0 && BF_POWERS[src].own) b->src = -1; }   /* a hero's own power, and no such item worn: not from an item */
    if (tell) bf_cond_text(cond, b->tip, 1600);
    char raw[160]; raw[0] = 0; int from = b->from;
    if (isnew || !b->name[0]) { bf_asset(icon, raw, sizeof raw); from = bf_name(cond, pw, b->name, 40); if (!from) from = bf_item_name(b, b->name, 40); b->from = from; if (!from) { if (has(raw, "generic")) { wc *g = wput(b->name, "Item effect"); *g = 0; } else bf_pretty(raw, b->name, 40); } if (!b->name[0]) { wc *p = wput(b->name, "Effect"); *p = 0; } }
    if (isnew) {                                                            /* the picture: the buff's own, or the item's when the buff has none or is named after the item */
        int k = b->worn >= 0 ? b->worn : b->src >= 0 ? BF_LINKS[BF_POWERS[b->src].first] : -1;
        if (raw[0] && !has(raw, "generic") && !has(raw, "noicon") && !(from == 3 && b->worn >= 0)) copy(b->icon, raw, sizeof b->icon);
        else if (k >= 0) bf_asset(BF_ITEMS[k].icon, b->icon, sizeof b->icon);
        if (!b->icon[0]) copy(b->icon, raw, sizeof b->icon);
    }
    if (isnew && bf_nnote < 40) {
        bf_nnote++; bf_logs("buff power="); bf_logh(pw); bf_logs(" cond="); bf_logh(cp); bf_logs(" icon="); bf_logs(raw); bf_logs(" picture="); bf_logs(b->icon); bf_logs(" namefrom="); bf_logn(from); bf_logs(" name="); { char t[41]; int q = 0; for (; b->name[q]; q++) t[q] = b->name[q] < 0x80 ? (char)b->name[q] : '?'; t[q] = 0; bf_logs(t); } bf_logs(" src="); bf_logn(b->src); bf_logs(" worn="); bf_logn(b->worn); bf_logs(" stack="); bf_logn(stack);
        bf_logs(" dur="); bf_logn(dur); bf_logs(" elapsed="); bf_logn(elapsed); bf_logs(" paused="); bf_logn(paused);
        bf_logs(" type="); bf_logn(type); bf_logs(" boost="); bf_logn(boost); bf_logs("\n");
    }
    bf_unlock();
}
/* the answer was no: the game leaves out buffs without an icon, which most gear effects are. Timed ones from an item the hero wears are listed anyway. */
H MS void buff_hidden(u8 *cond) {
    if (!bf_init) bf_setup();
    if (!bf_on || !ptr_ok((u64)cond) || !cond[0x298] || !*(u64 *)(cond + 0x60)) return;
    long long dur = *(long long *)(cond + 0x288); if (dur < 1000 || dur > 86400000LL) return;
    int src = bf_src(*(u64 *)(cond + 0x28)), which; if (src < 0) return;
    u8 *av = bf_avatar(); if (!av || bf_cond_by_id(av + 0x6d8, *(u64 *)(cond + 8)) != cond) return;      /* on someone else */
    if (!bf_worn(src, &which)) return;
    buff_note(cond);
}
H MS void buff_clear(void) { bf_lock(); bfn = 0; bf_unlock(); }
/* a character is logged in: the client has a game, and the game has a local player */
static int bf_logged_in(void) { return bf_player() != 0; }
static float bf_width(u8 *cv, u8 *font, const wc *t, float sc) { if (uni_need(t)) return uni_text(cv, font, 0, 0, t, sc, 0, 0, 0, 0); u8 info[0x40]; int xl = 0, yl = 0; for (int i = 0; i < 0x40; i++) info[i] = 0; P_PRINT(cv, 0, &xl, &yl, font, sc, sc, 0, t, info); return (float)xl; }
/* lays bt out in a column, drawing it when asked; returns its height */
static float bf_flow(u8 *cv, u8 *font, float x, float y, float w, float sc, float lh, float maxh, int draw) {
    float cx = 0, cy = 0, sp = bf_width(cv, font, u"a a", sc) - bf_width(cv, font, u"aa", sc); u32 rgb = 0xd7dfe6;
    for (int i = 0; i < bt_n;) {
        wc c = bt[i];
        if (c == 1) { rgb = (u32)(bt[i + 1] & 0xfff) << 12 | (u32)(bt[i + 2] & 0xfff); i += 3; continue; }
        if (c == 2) { rgb = 0xd7dfe6; i++; continue; }
        if (c == 3) { cy += lh * 0.4f; i++; continue; }
        if (c == '\n') { cx = 0; cy += lh; i++; continue; }
        if (c == ' ') { if (cx > 0) cx += sp; i++; continue; }
        wc t[64]; int k = 0; while (i < bt_n && bt[i] > ' ' && k < 63) { if (k && bt[i] >= 0x2e80 && bt[i] < 0xff00 && bt[i] != 0x3001 && bt[i] != 0x3002) break; t[k++] = bt[i++]; } t[k] = 0;   /* Chinese has no spaces: a line may end after any sign */
        float ww = bf_width(cv, font, t, sc);
        if (cx > 0 && cx + ww > w) { cx = 0; cy += lh; }
        if (cy + lh > maxh) return cy;
        if (draw) text(cv, font, x + cx, y + cy, t, sc, rgb >> 16, rgb >> 8 & 255, rgb & 255);
        cx += ww;
    }
    return cy + lh;
}
/* ---- the pictures: the game's own icon textures, asked for by name the way its menus do ---- */
#define bf_load_object ((u8 *(*)(u8 *, u8 *, const wc *, const wc *, u32, void *, int))(MHO_BASE + 0x7b7710))   /* StaticLoadObject(class, outer, name, file, flags, sandbox, reconcile) */
#define bf_tex_class (*(u8 **)(MHO_BASE + 0x2c281e8))                         /* UTexture's class, set once the menus have loaded a picture */
struct bfpic { char name[96]; u8 *tex; int tries; long long at; };
static struct bfpic bf_pic[1024]; static int bf_npic;
static u8 *bf_picture(const char *name, int *budget) {
    if (!name[0]) return 0;
    struct bfpic *p = 0;
    for (int i = 0; i < bf_npic; i++) if (same(bf_pic[i].name, name)) { p = &bf_pic[i]; break; }
    if (p && p->tex && !*(u64 *)(p->tex + 0xd8) && p->tries < 100) { char b[130], *q = put(b, "picture not ready "); q = put(q, name); *q = 0; dlog(b); p->tries = 100; }
    if (p && p->tex) return *(u64 *)(p->tex + 0xd8) ? p->tex : 0;                /* +0xd8: its render resource */
    if (p && (p->tries >= 5 || bf_now() - p->at < 2000)) return 0;               /* a load can fail while the game is loading the same picture: ask again a few times */
    if ((!p && bf_npic >= 1024) || !bf_tex_class || *budget <= 0) return 0;
    --*budget;
    if (!p) { p = &bf_pic[bf_npic++]; p->tries = 0; }
    p->tries++; p->at = bf_now(); wc w[128], *q = w; if (!has(name, ".")) q = wput(q, "MarvelUIIcons."); for (int k = 0; name[k] && k < 95; k++) *q++ = (wc)(u8)name[k]; *q = 0;   /* a few names in the game data (Buff_MysticMayhem) lack the package */
    copy(p->name, name, sizeof p->name);
    p->tex = bf_load_object(bf_tex_class, 0, w, 0, 0x2002, 0, 1);               /* no warning when it does not exist */
    if (p->tex) *(u64 *)(p->tex + 0x10) |= 0x4000;                              /* RF_RootSet: the garbage collector leaves it alone */
    else if (p->tries == 1 || p->tries == 5) { char b[130]; char *q = put(b, p->tries == 1 ? "no picture yet " : "no picture "); q = put(q, name); *q = 0; dlog(b); }   /* /dps log */
    return p->tex && *(u64 *)(p->tex + 0xd8) ? p->tex : 0;
}
static void bf_centre(u8 *cv, u8 *font, float x, float y, float w, const wc *t, float sc, u32 r, u32 g, u32 b) {
    x += (w - bf_width(cv, font, t, sc)) * 0.5f; float o = sc < 1.0f ? 1.0f : sc;
    text(cv, font, x + o, y + o, t, sc, 0, 0, 0); text(cv, font, x - o, y + o, t, sc, 0, 0, 0); text(cv, font, x, y, t, sc, r, g, b);
}
static void bf_icon_draw(u8 *cv, u8 *font, u8 *white, const struct bfe *b, float x, float y, float z, float s, long long now, int *budget) {
    long long rem = !b ? 0 : b->inf ? 0 : b->paused ? b->rem : b->end - now; if (rem < 0) rem = 0;
    int low_ = b && !b->inf && rem <= 3000, bad = b && b->type == 3; float e = 2 * s;
    if (low_ || bad) tile(cv, white, x - e, y - e, z + 2 * e, z + 2 * e, 1.0f, low_ ? 0.2f : 0.45f, low_ ? 0.2f : 0.1f, 1.0f);   /* about to end: red; a debuff: orange */
    else if (b && b->boost) tile(cv, white, x - e, y - e, z + 2 * e, z + 2 * e, 0.35f, 0.8f, 0.35f, 1.0f);
    else tile(cv, white, x - e, y - e, z + 2 * e, z + 2 * e, 0.3f, 0.6f, 0.85f, 1.0f);
    tile(cv, white, x, y, z, z, 0.06f, 0.08f, 0.1f, 1.0f);
    if (!b) return;
    u8 *pic = bf_picture(b->icon, budget);
    if (pic) tile_part(cv, pic, x, y, z, z, (float)*(int *)(pic + 0x180), (float)*(int *)(pic + 0x184), 1, 1, 1, 1);   /* its width and height */
    else {                                                                      /* no picture: the first letters of the name */
        wc t[4]; int k = 0; for (int i = 0; b->name[i] && k < 3; i++) if (b->name[i] != ' ' && (!i || b->name[i - 1] == ' ')) t[k++] = b->name[i]; t[k] = 0;
        bf_centre(cv, font, x, y + z * 0.5f - 9 * s, z, t, s, 215, 225, 235);
    }
    if (!b->inf && b->dur > 0) { float f = 1.0f - (float)rem / (float)b->dur; if (f > 0.0f) tile(cv, white, x, y, z, z * (f > 1.0f ? 1.0f : f), 0, 0, 0, 0.55f); }
    if (b->stack > 1) { wc t[12], *p = wint(t, b->stack); *p = 0; float w = bf_width(cv, font, t, s); bf_centre(cv, font, x + z - w - 3 * s, y - s, w, t, s, 255, 255, 255); }
    if (!b->inf) {
        wc t[16], *p = t; long long q = (rem + 999) / 1000;
        if (q >= 86400) { p = wint(p, q / 86400); *p++ = 'd'; } else if (q >= 3600) { p = wint(p, q / 3600); *p++ = 'h'; }
        else if (q >= 600) { p = wint(p, q / 60); *p++ = 'm'; } else if (q >= 60) p = wtime(p, q); else { p = wint(p, q); *p++ = 's'; }
        *p = 0; bf_centre(cv, font, x, y + z + 2 * s, z, t, 0.85f * s, 255, low_ ? 90 : 255, low_ ? 90 : 255);
    }
}
static int bf_cell(float mx, float my) {
    if (!bf_rect_ok || !bf_cols || mx < bf_cx || my < bf_cy) return -1;
    int c = (int)((mx - bf_cx) / bf_cw), r = (int)((my - bf_cy) / bf_ch); if (c >= bf_cols) return -1;
    int i = r * bf_cols + c; return i < bf_vn ? i : -1;
}
static long long bf_left(const struct bfe *b, long long now) { return b->inf ? 0x7fffffffffffffffLL : b->paused ? b->rem : b->end - now; }
/* is an NPC's conversation box open over this place? The buffs are drawn on top of every window and would cover its text */
static int bf_covered(float cw, float ch, float x, float y, float w, float h) {
    for (int i = 0; i < st.np; i++) {
        struct panel *p = &st.p[i]; if (!same(p->key, "DialogPanel")) continue;
        if (!alive(p) || !visible(p->obj)) continue;
        if (!p->chain) panel_chain(p);
        GV g; gv_of(&g, p->obj); float k = G_ui[3]; if (!(k > 0.1f && k <= 1.01f)) k = 1.0f; k = 1.0f / k;
        float X = (cw - 1280.0f * k) * 0.5f + k * (p->gpx + (float)gnum(&g, "_x", 0) * p->gsx), Y = (ch - 720.0f * k) * 0.5f + k * (p->gpy + (float)gnum(&g, "_y", 0) * p->gsy);
        float bw = k * (float)gnum(&g, "_width", 0) * p->gsx, bh = k * (float)gnum(&g, "_height", 0) * p->gsy;
        return x < X + bw && x + w > X && y < Y + bh && y + h > Y;
    }
    return 0;
}
static void buff_draw(u8 *cv) {
    struct dps *d = &st.d;
    if (!bf_init) bf_setup();
    if (!bf_logged_in()) { if (bfn) buff_clear(); bf_rect_ok = 0; return; }   /* back at the login screen */
    if (!bf_on || !cv) { bf_rect_ok = 0; return; }
    float cw = *(float *)(cv + 0x70), ch = *(float *)(cv + 0x74);
    if (!(cw >= 320 && ch >= 240 && cw < 20000 && ch < 20000)) return;
    if (!d->font || !d->tex) {
        if (!d->assets_tried || d->frames - d->assets_tried > 300) find_assets(cv);
        if (!d->font || !d->tex) return;
    }
    long long now = bf_now();
    struct bfe *v = bf_v; int n = 0;
    bf_lock();
    for (int i = 0; i < bfn;) { if (!bfv[i].inf && !bfv[i].paused && bfv[i].end <= now) bf_drop(i); else i++; }
    for (int i = 0; i < bfn; i++) if (!bf_is_hid(&bfv[i])) {               /* parts of one buff share a name: one line, the longest time */
        int k = 0; for (; k < n; k++) { int q = 0; if (bfv[i].from == 3 && v[k].pw != bfv[i].pw) continue;   /* two effects of one item stay apart */ while (v[k].name[q] && v[k].name[q] == bfv[i].name[q]) q++; if (v[k].name[q] == bfv[i].name[q] && v[k].type == bfv[i].type) break; }
        if (k == n) { v[n++] = bfv[i]; continue; }
        int st_ = v[k].stack > bfv[i].stack ? v[k].stack : bfv[i].stack;
        if (v[k].inf || (!bfv[i].inf && bfv[i].end > v[k].end)) v[k] = bfv[i];
        v[k].stack = st_;
    }
    bf_unlock();
    bf_vn = 0; if (n == 0 && !st.unlocked) { bf_rect_ok = 0; return; }
    if (!bf_text) for (int i = 1; i < n; i++) {                                /* icons: the one that ends first comes first, the ones without a time last */
        static struct bfe t; int j = i; while (j && bf_left(&v[j - 1], now) > bf_left(&v[i], now)) j--;
        if (j < i) { t = v[i]; for (int k = i; k > j; k--) v[k] = v[k - 1]; v[j] = t; }
    }
    int rows = n > 14 ? 14 : n; if (rows < 1) rows = 1;
    float s0 = (float)(int)(ch / 1080.0f + 0.5f); if (s0 < 1.0f) s0 = 1.0f; if (s0 > 3.0f) s0 = 3.0f;
    float s = s0;                                                              /* not the damage meter's size (d->zoom) */
    float w = 280 * s, rh = 19 * s, h = rows * rh + 8 * s;
    float px = cw * 0.012f, py = ch * 0.52f, z = 0, gap = 0; int lp = bf_text ? bf_lay_pos : bf_lay_ipos, cols = 1;
    if (!bf_text) {                                                             /* a row above the skill bar, growing to the right, a second one under it after 14 */
        z = 40 * ch / 1080.0f; gap = 10 * s; cols = 14; int shown = n < 5 && st.unlocked ? 5 : n;
        rows = (shown + cols - 1) / cols; rh = z + 24 * s; w = (shown < cols ? shown : cols) * (z + gap) + gap; h = rows * rh + 6 * s;
        px = cw * 0.5f - 0.205f * ch; py = ch * 0.855f - h;
    }
    if (lp >= 0) { px += st.lay[lp].dx; py += st.lay[lp].dy; }
    if (px > cw - w) px = cw - w; if (py > ch - h) py = ch - h; if (px < 0) px = 0; if (py < 0) py = 0;
    if (!st.unlocked && bf_covered(cw, ch, px, py, w, h)) { bf_rect_ok = 0; return; }
    bf_rx = px; bf_ry = py; bf_rw = w; bf_rh = h; bf_rect_ok = 1;
    u8 *font = d->font, *tex = d->tex;
    u32 saved = *(u32 *)(cv + 0x88); float sx = *(float *)(cv + 0x78), sy = *(float *)(cv + 0x7c); u8 *sfont = *(u8 **)(cv + 0x60);
    *(u8 **)(cv + 0x60) = font;
    if (bf_text || st.unlocked) tile(cv, tex, px, py, w, h, 0.02f, 0.05f, 0.09f, 0.70f);
    bf_cols = cols; bf_cx = bf_text ? px : px + gap * 0.5f; bf_cy = py + 4 * s; bf_cw = bf_text ? w : z + gap; bf_ch = rh; bf_vn = bf_text && n > rows ? rows : n;
    if (st.unlocked) { float t = 2 * s; tile(cv, tex, px, py, w, t, 1, 0.8f, 0, 1); tile(cv, tex, px, py + h - t, w, t, 1, 0.8f, 0, 1); tile(cv, tex, px, py, t, h, 1, 0.8f, 0, 1); tile(cv, tex, px + w - t, py, t, h, 1, 0.8f, 0, 1); }
    if (st.unlocked) { wc e[64], *q = wput(e, "Buffs: drag to move, right-click one to hide it"); *q = 0; text(cv, font, px, py - 18 * s, e, 0.85f * s, 255, 204, 0); }
    if (!bf_text) { int budget = 2; for (int i = 0; i < n || (st.unlocked && i < 5); i++) bf_icon_draw(cv, font, tex, i < n ? &v[i] : 0, px + gap + i % cols * (z + gap), py + 6 * s + i / cols * rh, z, s, now, &budget); }
    if (n == 0 && bf_text) { wc e[16]; wput(e, "Buffs"); wc *q = e + 5; *q = 0; text(cv, font, px + 8 * s, py + 5 * s, e, 0.9f * s, 160, 160, 160); }
    for (int i = 0; bf_text && i < rows && i < n; i++) {
        struct bfe *b = &v[i]; float y = py + 4 * s + i * rh;
        long long rem = b->inf ? 0 : (b->paused ? b->rem : b->end - now); if (rem < 0) rem = 0;
        int bad = b->type == 3; u32 r = bad ? 255 : b->boost ? 140 : 150, g = bad ? 150 : b->boost ? 230 : 215, bl = bad ? 130 : b->boost ? 140 : 255;   /* debuff red, boost green, the rest blue */
        if (!b->inf && b->dur > 0) { float f = (float)rem / (float)b->dur; if (f > 1.0f) f = 1.0f; tile(cv, tex, px + 4 * s, y + rh - 3 * s, (w - 8 * s) * f, 2 * s, bad ? 0.9f : 0.3f, bad ? 0.4f : b->boost ? 0.8f : 0.6f, bad || b->boost ? 0.3f : 0.9f, 0.8f); }
        { wc nm[52], *q = nm; for (int k = 0; b->name[k]; k++) *q++ = b->name[k]; if (b->stack > 1) { q = wput(q, " x"); q = wint(q, b->stack); } *q = 0;
          float room = w - 70 * s; int len = (int)(q - nm);
          if (bf_width(cv, font, nm, 0.85f * s) > room) do { nm[--len] = 0; nm[len - 1] = '.'; nm[len - 2] = '.'; } while (len > 8 && bf_width(cv, font, nm, 0.85f * s) > room);
          text(cv, font, px + 8 * s, y, nm, 0.85f * s, r, g, bl); }
        wc t[16], *p = t;
        if (b->inf) { }                                                              /* until removed: no time to show */
        else if (rem >= 86400000) { p = wint(p, rem / 86400000); p = wput(p, "d "); p = wint(p, rem / 3600000 % 24); *p++ = 'h'; }
        else if (rem >= 3600000) { p = wint(p, rem / 3600000); p = wput(p, "h "); p = wint(p, rem / 60000 % 60); *p++ = 'm'; }
        else if (rem < 10000) { p = wint(p, rem / 1000); *p++ = '.'; *p++ = (wc)('0' + (rem / 100) % 10); *p++ = 's'; }
        else if (rem < 60000) { p = wint(p, rem / 1000); *p++ = 's'; }
        else p = wtime(p, rem / 1000);
        *p = 0;
        text(cv, font, px + w - 56 * s, y, t, 0.85f * s, 255, 255, 255);
    }
    float mx = (float)d->fl_mx, my = (float)d->fl_my; static u64 tip_pw, tip_cp; static int tip_stack; static long long tip_at;
    int over = st.unlocked ? -1 : bf_cell(mx, my);
    if (over < 0) tip_pw = tip_cp = 0;
    else {
        struct bfe *b = &v[over];
        if (b->pw != tip_pw || b->cp != tip_cp || b->stack != tip_stack || now - tip_at > 2000) { tip_pw = b->pw; tip_cp = b->cp; tip_stack = b->stack; tip_at = now; bf_tip_build(b); *(u8 **)(cv + 0x60) = font; }
        if (bt_n) {
            float tw = 360 * s, pad = 9 * s, sc = 0.85f * s, lh = 17 * s, th = bf_flow(cv, font, 0, 0, tw - 2 * pad, sc, lh, ch - 4 * pad, 0) + 2 * pad;
            float tx = px + w + 6 * s, ty = py + 4 * s + over * rh; if (tx + tw > cw) tx = px - tw - 6 * s;
            if (!bf_text) { tx = bf_cx + over % cols * bf_cw; ty = bf_cy + over / cols * rh - th - 6 * s; if (ty < 4 * s) ty = bf_cy + (over / cols + 1) * rh + 4 * s; if (tx + tw > cw) tx = cw - tw; }
            if (tx < 0) tx = 0; if (ty + th > ch - 4 * s) ty = ch - 4 * s - th; if (ty < 0) ty = 0;
            if (bf_text) tile(cv, tex, px, py + 4 * s + over * rh, w, rh, 0.35f, 0.55f, 0.75f, 0.22f);
            tile(cv, tex, tx - s, ty - s, tw + 2 * s, th + 2 * s, 0.38f, 0.47f, 0.56f, 0.95f); tile(cv, tex, tx, ty, tw, th, 0.02f, 0.05f, 0.09f, 0.97f);
            bf_flow(cv, font, tx + pad, ty + pad, tw - 2 * pad, sc, lh, th, 1);
        }
    }
    *(u8 **)(cv + 0x60) = sfont; *(u32 *)(cv + 0x88) = saved; *(float *)(cv + 0x78) = sx; *(float *)(cv + 0x7c) = sy;
}
#else
H MS void buff_note(u8 *cond) { (void)cond; }
H MS void buff_hidden(u8 *cond) { (void)cond; }
H MS void buff_clear(void) { }
static void buff_draw(u8 *cv) { (void)cv; }
static void bf_logs(const char *s) { (void)s; }
static int bf_cell(float mx, float my) { (void)mx; (void)my; return -1; }
#endif
static char *buff_cmd(const char *a, char *d) {                 /* /buffs, /buffs on, /buffs off, /buffs icons, /buffs list, /buffs show, /buffs log */
    if (!bf_init) bf_setup();
    if (arg_is(a, "") || arg_is(a, "toggle")) { bf_on = !bf_on; bf_save_on(); }
    else if (arg_is(a, "on")) { bf_on = 1; bf_save_on(); }
    else if (arg_is(a, "off")) { bf_on = 0; bf_save_on(); }
    else if (arg_is(a, "icons")) { bf_text = 0; bf_on = 1; bf_save_on(); }
    else if (arg_is(a, "list")) { bf_text = 1; bf_on = 1; bf_save_on(); }
    else if (arg_is(a, "show")) { bf_nhid = 0; bf_hid_save(); return put(d, "Every hidden buff is shown again."); }
    else if (arg_is(a, "log")) { write_file("buff_log.txt", bf_log, (u32)bf_loglen); return put(d, "Wrote buff_log.txt (the first buffs seen) in Plugins/Tahiti."); }
    else return put(d, "Use: /buffs (toggle), /buffs icons, /buffs list (text), /buffs show (bring back hidden ones), /buffs log. Use /ui unlock to move it, or to hide a buff with a right-click.");
    return put(d, bf_on ? bf_text ? "Buff list on. /buffs icons for icons, /ui unlock to move it, /buffs off to hide." : "Buff icons on. /buffs list for text, /ui unlock to move them, /buffs off to hide." : "Buff list off.");
}
/* dragging while /ui unlock: the panel takes the click, nothing else does */
static int bf_msg(MSG *m) {
    u32 id = m->message;
    int lp = bf_text ? bf_lay_pos : bf_lay_ipos;
    if (id < 0x200 || id > 0x205 || !bf_on || !bf_rect_ok || lp < 0) return 0;
    float mx = (short)(m->lParam & 0xffff), my = (short)((m->lParam >> 16) & 0xffff);
    int in = mx >= bf_rx && mx < bf_rx + bf_rw && my >= bf_ry && my < bf_ry + bf_rh;
    if (id == 0x204) {                                                          /* right-click while unlocked: hide that buff */
        if (!in || !st.unlocked) return 0;
        int c = bf_cell(mx, my); bf_swallow = 2; m->message = 0;
        if (c >= 0) {
            bf_lock();
            for (int i = 0; i < bfn; i++) if (bf_same(&bfv[i], &bf_v[c]) && !bf_is_hid(&bfv[i]) && bf_nhid < 128) bf_hid[bf_nhid++] = bf_key(&bfv[i]);
            bf_unlock(); bf_hid_save();
        }
        return 1;
    }
    if (id == 0x205) { if (bf_swallow != 2) return 0; bf_swallow = 0; m->message = 0; return 1; }
    if (id == 0x200) {
        if (bf_drag > 0) {
            if (!(m->wParam & 1)) { bf_drag = 0; save_layout(); return 0; }
            struct lay *l = &st.lay[lp]; l->dx = (float)(int)(bf_startdx + (mx - bf_grabx)); l->dy = (float)(int)(bf_startdy + (my - bf_graby));
        }
        return 0;
    }
    if (id == 0x201 || id == 0x203) {
        if (!in || !st.unlocked) return 0;
        bf_drag = 1; bf_swallow = 1; bf_grabx = (int)mx; bf_graby = (int)my; bf_startdx = st.lay[lp].dx; bf_startdy = st.lay[lp].dy;
        m->message = 0; return 1;
    }
    if (bf_drag > 0) { bf_drag = 0; save_layout(); }
    if (bf_swallow == 1) { bf_swallow = 0; m->message = 0; return 1; }
    return 0;
}
