/* The loot filter's rules, their saved file and the /loot chat command. What the filter does follows wmascent's MarvelHeroesOmega.Overlay:
   a grid of item types and rarities, lists of hidden items, and show / hide rules on the stats of an item. */

#include "lists.h"
#include "panel.h"
#define NROW 12                                   /* rows of the Categories grid; a bit per rarity column: Common .. Cosmic, Unique, Omega */
#define NSLOT 19                                  /* item types with stat rules */
#define NRULE 10
enum { OP_ANY, OP_MORE, OP_LESS };
struct rule { u8 stat, hide, or_, op; int val; };
/* hid: 0 = no character known, else hero index + 1. One filter per playable character: loot_rules_<Key>.txt; loot_rules.txt is used by characters without one */
struct state {
    int peek, refresh, hold, holdwait, hkok; u32 holdkey; int hid; u8 custom, loaded, enabled;
    u8 cells[NROW]; u32 hidden[(LI_N + 31) / 32];
    u8 nrule[NSLOT]; struct rule rule[NSLOT][NRULE];
    unsigned short path[300]; char file[32768]; char msg[1024]; u8 *game; struct pnl pn;
};
_Static_assert(sizeof(struct state) <= 0x20000, "state too big");
extern void pn_toggle(int *now_open);
struct state st;
typedef MS void *(*fCreate)(const unsigned short*,u32,u32,void*,u32,u32,void*);
typedef MS int (*fIO)(void*,void*,u32,u32*,void*);
typedef MS int (*fClose)(void*);
typedef MS u32 (*fMod)(void*,unsigned short*,u32);
/* rows of the grid: the overlay's, then the five gear slots */
static const char ROWK[NROW][12] = { "medal", "teamup", "ring", "catalyst", "insignia", "faction", "dangerroom", "slot1", "slot2", "slot3", "slot4", "slot5" };
static const char COLK[7][9] = { "common", "uncommon", "rare", "epic", "cosmic", "unique", "omega" };
/* which cells of the grid exist: Unique only for hero gear, Omega only for hero gear and rings */
static int cell_ok(int r, int c) { return c < 5 || r >= 7 || (c == 6 && r == 2); }
/* item types with stat rules, in the overlay's order: 0-2 Cosmic 2-4, 3-7 Unique 1-5, 8 insignia, 9 ring, 10-13 team-up gear, 14-18 Omega 1-5 */
static const char SLOTK[NSLOT][10] = { "cosmic2", "cosmic3", "cosmic4", "unique1", "unique2", "unique3", "unique4", "unique5", "insignia", "ring", "teamup1", "teamup2", "teamup3", "teamup4", "omega1", "omega2", "omega3", "omega4", "omega5" };
static const char SLOTL[NSLOT][34] = { "Cosmic Slot 2", "Cosmic Slot 3", "Cosmic Slot 4", "Unique Slot 1", "Unique Slot 2", "Unique Slot 3", "Unique Slot 4", "Unique Slot 5", "Insignia", "Ring",
    "Team-Up: Communicator", "Team-Up: Portable Defense Screen", "Team-Up: Hostile Unit Tracker", "Team-Up: Biometrics Enhancer", "Omega Slot 1", "Omega Slot 2", "Omega Slot 3", "Omega Slot 4", "Omega Slot 5" };
/* the stats each piece of team-up gear can have, a bit per entry of team_stats */
#define TU_COSMIC 0x3FF000000ull
static const u64 TU_CAN[4] = { 0x00403C1Full | TU_COSMIC, 0x003FC3C0ull | TU_COSMIC, 0x00003C3Full | TU_COSMIC, 0x008FC3E0ull | TU_COSMIC };
static int is_team(int k) { return k >= 10 && k <= 13; }
static int nstat(int k) { return is_team(k) ? N_TSTAT : N_GSTAT; }
static int can_stat(int k, int j) { return !is_team(k) || (TU_CAN[k - 10] >> j & 1); }

static char low(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int eq(const char *w, int n, const char *s) { int i = 0; for (; i < n; i++) if (!s[i] || low(w[i]) != s[i]) return 0; return s[n] == 0; }
static int sep(char c) { return c == ' ' || c == '\t' || c == '='; }
/* next word on the current line; returns its length (0 = none) */
static int word(const char **p, const char **w) {
    const char *s = *p; while (sep(*s)) s++;
    *w = s; while (*s && !sep(*s) && *s != '\n' && *s != '\r' && *s != '#') s++;
    *p = s; return (int)(s - *w);
}
static char *putn(char *d, u32 v) { char t[12]; int n = 0; if (!v) t[n++] = '0'; while (v) { t[n++] = (char)('0' + v % 10); v /= 10; } while (n) *d++ = t[--n]; return d; }
static int starts(const char *w, int n, const char *s) { for (int i = 0; s[i]; i++) if (i >= n || low(w[i]) != s[i]) return 0; return 1; }
static int eqci(const char *w, int n, const char *s) { for (int i = 0; i < n; i++) if (!s[i] || low(w[i]) != low(s[i])) return 0; return s[n] == 0; }

static const char *skey(int k, int j) { return is_team(k) ? team_stats[j].key : gear_stats[j].key; }      /* in the files */
static const char *slabel(int k, int j) { return is_team(k) ? team_stats[j].name : gear_stats[j].name; }  /* on screen */
static int li_on(int i) { return (st.hidden[i >> 5] >> (i & 31)) & 1; }                   /* 1 = hidden */
static void li_set(int i, int on) { if (on) st.hidden[i >> 5] |= 1u << (i & 31); else st.hidden[i >> 5] &= ~(1u << (i & 31)); }
static void filter_clear(void) {
    st.enabled = 1;
    for (int i = 0; i < NROW; i++) st.cells[i] = 0;
    for (int i = 0; i < NSLOT; i++) st.nrule[i] = 0;
    for (int i = 0; i < (LI_N + 31) / 32; i++) st.hidden[i] = 0;
}
static int hexd(char c) { c = low(c); return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
/* one line of the file: a name and the words after it. Anything not understood is skipped */
static void file_line(const char *a, int an, const char **p) {
    const char *w; int wn;
    if (eqci(a, an, "enabled")) { if ((wn = word(p, &w))) st.enabled = !eqci(w, wn, "0"); return; }
    if (starts(a, an, "hide_")) { int r = -1; for (int i = 0; i < NROW; i++) if (eqci(a + 5, an - 5, ROWK[i])) r = i;
        if (r >= 0) while ((wn = word(p, &w))) for (int c = 0; c < 7; c++) if (cell_ok(r, c) && eqci(w, wn, COLK[c])) st.cells[r] |= (u8)(1 << c);
        return; }
    if (eqci(a, an, "items")) {                          /* prototype ids, 16 hex digits each */
        while ((wn = word(p, &w))) { u64 v = 0; int n = 0; for (; n < wn && hexd(w[n]) >= 0; n++) v = v << 4 | (u64)hexd(w[n]); if (n == 16 && wn == 16) for (int i = 0; i < LI_N; i++) if (li[i].ref == v) { li_set(i, 1); break; } }
        return; }
    if (starts(a, an, "rule_")) {                        /* rule_omega5 = show|hide and|or <stat> any|more|less <number> */
        int k = -1; for (int i = 0; i < NSLOT; i++) if (eqci(a + 5, an - 5, SLOTK[i])) k = i;
        if (k < 0 || st.nrule[k] >= NRULE) return;
        struct rule r = { 0, 0, 0, 0, 0 }; int j;
        if (!(wn = word(p, &w))) return; r.hide = (u8)eqci(w, wn, "hide");
        if (!(wn = word(p, &w))) return; r.or_ = (u8)eqci(w, wn, "or");
        if (!(wn = word(p, &w))) return; for (j = 0; j < nstat(k) && !eqci(w, wn, skey(k, j)); j++) ; if (j >= nstat(k)) return; r.stat = (u8)j;
        if (!(wn = word(p, &w))) return; r.op = eqci(w, wn, "more") ? OP_MORE : eqci(w, wn, "less") ? OP_LESS : OP_ANY;
        wn = word(p, &w); for (int i = 0; i < wn && i < 6 && w[i] >= '0' && w[i] <= '9'; i++) r.val = r.val * 10 + (w[i] - '0');
        st.rule[k][st.nrule[k]++] = r; }
}
/* in Plugins/Tahiti: loot_rules.txt (hid 0, the shared filter) or loot_rules_<Key>.txt (that character's own) */
static int file_path_for(int hid) {
    u32 n = ((fMod)imp_GetModuleFileNameW)(0, st.path, 260);
    if (!n || n >= 260) return 0;
    while (n && st.path[n-1] != '\\') n--;
    const char *f = "loot_rules"; while (*f) st.path[n++] = *f++;
    if (hid > 0 && hid <= (int)hero_n) { st.path[n++] = '_'; f = hero_keys[hid - 1]; while (*f) st.path[n++] = *f++; }
    f = ".txt"; while (*f) st.path[n++] = *f++;
    st.path[n] = 0; return 1;
}
static int file_path(void) { return file_path_for(st.hid); }
/* reads that filter file into st.file; returns 1 if it holds anything (a missing or empty file = no filter of its own) */
static int read_for(int hid) {
    st.file[0] = 0;
    if (!file_path_for(hid)) return 0;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x80000000u, 1, 0, 3, 0x80, 0);
    if (h == (void*)-1) return 0;
    u32 got = 0; ((fIO)imp_ReadFile)(h, st.file, sizeof st.file - 1, &got, 0); ((fClose)imp_CloseHandle)(h);
    st.file[got < sizeof st.file ? got : 0] = 0;
    for (const char *q = st.file; *q; q++) if (*q != ' ' && *q != '\t' && *q != '\r' && *q != '\n') return 1;
    return 0;
}
/* the character in play: game -> local player -> current avatar -> its prototype id. Only a known character changes st.hid (so it survives hero swaps and loading screens) */
static void hero_poll(void) {
    u8 *g = g_curgame; if (!g) return;
    u8 *pl = local_player(g, 0); if (!pl) return;
    u8 *av = *(u8 **)(pl + 0x858); if (!av) return;
    u8 *proto = *(u8 **)(av + 0x348); if (!proto) return;
    u64 ref = *(u64 *)(proto + 8);
    if (st.hid > 0 && hero_ref[st.hid - 1] == ref) return;
    for (u32 i = 0; i < hero_n; i++) if (hero_ref[i] == ref) { st.hid = (int)i + 1; st.loaded = 0; return; }
}
/* an empty filter, then the filter text held in st.file */
static void apply_text(void) {
    filter_clear();
    const char *p = st.file;
    while (*p) {
        const char *a; int an = word(&p, &a);
        if (an) file_line(a, an, &p);
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
}
static void load_settings(void) {
    hero_poll();
    if (st.loaded) return;
    st.loaded = 1; st.custom = 0;
    if (st.hid > 0 && read_for(st.hid)) st.custom = 1;        /* this character has its own filter */
    else read_for(0);                                        /* otherwise the shared one */
    apply_text();
}
static char *put(char *d, const char *s) { while (*s) *d++ = *s++; return d; }
static int write_for(int hid, u32 want) {
    if (!file_path_for(hid)) return 0;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x40000000u, 0, 0, 2, 0x80, 0);
    if (h == (void*)-1) return 0;
    u32 done = 0;
    int ok = want ? ((fIO)imp_WriteFile)(h, st.file, want, &done, 0) : 1; ((fClose)imp_CloseHandle)(h);
    return ok && done == want;
}
/* the current filter as text, in st.file; returns its length */
static u32 build_text(void) {
    char *d = put(st.file, "# Loot filter. Change it in game with /lootfilter. loot_rules_<Hero>.txt is that hero\'s filter; loot_rules.txt is for heroes without one.\r\nenabled = ");
    d = put(d, st.enabled ? "1\r\n" : "0\r\n");
    for (int r = 0; r < NROW; r++) if (st.cells[r]) { d = put(d, "hide_"); d = put(d, ROWK[r]); d = put(d, " ="); for (int c = 0; c < 7; c++) if (st.cells[r] >> c & 1) { d = put(d, " "); d = put(d, COLK[c]); } d = put(d, "\r\n"); }
    for (int k = 0; k < NSLOT; k++) for (int i = 0; i < st.nrule[k]; i++) {
        struct rule *r = &st.rule[k][i];
        d = put(d, "rule_"); d = put(d, SLOTK[k]); d = put(d, r->hide ? " = hide " : " = show "); d = put(d, r->or_ ? "or " : "and "); d = put(d, skey(k, r->stat));
        d = put(d, r->op == OP_MORE ? " more " : r->op == OP_LESS ? " less " : " any "); d = putn(d, (u32)r->val); d = put(d, "\r\n"); }
    { int col = 0; for (int i = 0; i < LI_N; i++) if (li_on(i)) { if (!col) d = put(d, "items ="); *d++ = ' '; for (int b = 60; b >= 0; b -= 4) *d++ = "0123456789ABCDEF"[li[i].ref >> b & 15]; if (++col == 8) { d = put(d, "\r\n"); col = 0; } } if (col) d = put(d, "\r\n"); }
    *d = 0; return (u32)(d - st.file);
}
/* a change is saved for the character in play (which gives it its own filter); with no character known, to the shared filter */
static int save_settings(void) { st.refresh = 1;
    u32 n = build_text();
    if (!write_for(st.hid, n)) return 0;
    if (st.hid > 0) st.custom = 1;
    return 1;
}
/* the key that, held, shows the loot the filter hides: loot_holdkey.txt in Plugins/Tahiti, one decimal virtual-key code (Z unless chosen) */
static int hk_path(void) {
    u32 n = ((fMod)imp_GetModuleFileNameW)(0, st.path, 260);
    if (!n || n >= 260) return 0;
    while (n && st.path[n-1] != '\\') n--;
    const char *f = "loot_holdkey.txt"; while (*f) st.path[n++] = *f++;
    st.path[n] = 0; return 1;
}
static void hk_load(void) {
    st.hkok = 1; st.holdkey = 'Z';
    if (!hk_path()) return;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x80000000u, 1, 0, 3, 0x80, 0);
    if (h == (void*)-1) return;
    char b[16]; u32 got = 0; ((fIO)imp_ReadFile)(h, b, 15, &got, 0); ((fClose)imp_CloseHandle)(h);
    u32 v = 0; for (u32 i = 0; i < got && b[i] >= '0' && b[i] <= '9'; i++) v = v * 10 + (u32)(b[i] - '0');
    if (v) st.holdkey = v;
}
static void hk_save(void) {
    if (!hk_path()) return;
    char b[16]; int n = 0; u32 v = st.holdkey; char t[8]; int k = 0;
    do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (k) b[n++] = t[--k];
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x40000000u, 0, 0, 2, 0x80, 0);
    if (h == (void*)-1) return;
    u32 done = 0; ((fIO)imp_WriteFile)(h, b, (u32)n, &done, 0); ((fClose)imp_CloseHandle)(h);
}
/* this filter for every character; returns how many files were written */
static int copy_to_all(void) { u32 n = build_text(); int done = 0; for (int t = 0; t <= (int)hero_n; t++) done += write_for(t, n); if (st.hid > 0) st.custom = 1; return done; }
/* ---- named profiles: loot_set_<name>.txt in Plugins/Tahiti, shared by every character; loot_sets.txt lists the names ---- */
static int prof_name(const char *w, int n, char *out) {      /* 1-24 letters, digits, '_' or '-', stored lower case */
    if (n < 1 || n > 24) return 0;
    for (int i = 0; i < n; i++) {
        char c = low(w[i]);
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
        out[i] = c;
    }
    out[n] = 0; return 1;
}
static int prof_path(const char *name) {                      /* name 0 = the index file */
    u32 n = ((fMod)imp_GetModuleFileNameW)(0, st.path, 260);
    if (!n || n >= 260) return 0;
    while (n && st.path[n-1] != '\\') n--;
    const char *f = name ? "loot_set_" : "loot_sets";
    while (*f) st.path[n++] = *f++;
    if (name) { f = name; while (*f) st.path[n++] = *f++; }
    f = ".txt"; while (*f) st.path[n++] = *f++;
    st.path[n] = 0; return 1;
}
static int prof_read(const char *name) {                      /* into st.file; 1 if the file exists */
    st.file[0] = 0;
    if (!prof_path(name)) return 0;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x80000000u, 1, 0, 3, 0x80, 0);
    if (h == (void*)-1) return 0;
    u32 got = 0; ((fIO)imp_ReadFile)(h, st.file, sizeof st.file - 1, &got, 0); ((fClose)imp_CloseHandle)(h);
    st.file[got < sizeof st.file ? got : 0] = 0;
    return 1;
}
static int prof_write(const char *name, u32 want) {
    if (!prof_path(name)) return 0;
    void *h = ((fCreate)imp_CreateFileW)(st.path, 0x40000000u, 0, 0, 2, 0x80, 0);
    if (h == (void*)-1) return 0;
    u32 done = 0;
    int ok = want ? ((fIO)imp_WriteFile)(h, st.file, want, &done, 0) : 1; ((fClose)imp_CloseHandle)(h);
    return ok && done == want;
}
static int prof_listed(const char *name) {                    /* st.file holds the index: is name one of its lines? */
    const char *p = st.file;
    while (*p) {
        const char *s = p; while (*p && *p != '\n' && *p != '\r') p++;
        int n = (int)(p - s), same = n > 0;
        for (int i = 0; same && i < n; i++) if (!name[i] || s[i] != name[i]) same = 0;
        if (same && !name[n]) return 1;
        while (*p == '\n' || *p == '\r') p++;
    }
    return 0;
}
/* /loot save <name>, /loot load <name>, /loot profiles. Returns 0 if the words are not a profile command; else the reply text is in st.msg and *len is its length */
static int profile_cmd(const char *a, int an, const char *b, int bn, int extra, u32 *len) {
    int save = eq(a, an, "save"), load = eq(a, an, "load"), list = eq(a, an, "profiles");
    if (!(save || load || list)) return 0;
    char name[32]; char *d = st.msg;
    if (list) {
        prof_read(0); d = put(d, "Loot filter profiles:");
        const char *p = st.file; int any = 0;
        while (*p && d - st.msg < 900) {
            const char *s = p; while (*p && *p != '\n' && *p != '\r') p++;
            if (p > s) { d = put(d, any ? ", " : " "); any = 1; while (s < p) *d++ = *s++; }
            while (*p == '\n' || *p == '\r') p++;
        }
        if (!any) d = put(d, " none yet");
        d = put(d, "\nSave the filter shown now with /loot save <name>; use one with /loot load <name>.");
    } else if (!bn || extra || !prof_name(b, bn, name)) {
        d = put(d, "Use /loot save <name> or /loot load <name> (name: up to 24 letters, digits, - or _), or /loot profiles.");
    } else if (save) {
        load_settings();
        u32 n = build_text();
        if (!prof_write(name, n)) d = put(d, "Could not save the profile file.");
        else {
            if (!prof_read(0) || !prof_listed(name)) {        /* add the name to the index */
                char *e = st.file; while (*e) e++;
                if (e - st.file < (long)sizeof st.file - 40) { e = put(e, name); e = put(e, "\r\n"); prof_write(0, (u32)(e - st.file)); }
            }
            d = put(d, "Saved the loot filter as profile \""); d = put(d, name); d = put(d, "\".");
        }
    } else {
        if (!prof_read(name)) { d = put(d, "No profile named \""); d = put(d, name); d = put(d, "\". /loot profiles lists them."); }
        else {
            st.loaded = 1; apply_text();                      /* this replaces the filter of the character in play */
            if (!save_settings()) d = put(d, "Could not save the loot filter file; the profile lasts until you exit.\n");
            d = put(d, "Loaded profile \""); d = put(d, name); d = put(d, "\".");
        }
    }
    *len = (u32)(d - st.msg); return 1;
}
/* The game's string object: std::string buffer at +0x18, capacity +0x30, override pointer +0x50 */
static const char *msg_text(const u8 *o) {
    const char *p = *(char* const*)(o + 0x50); if (p) return p;
    return *(const u64*)(o + 0x30) >= 16 ? *(char* const*)(o + 0x18) : (const char*)(o + 0x18);
}
MS int is_loot(const u8 *msg) {
    if (FOFF(F_LOOT)) return 0;
    const char *s = msg_text(msg);
    if (!s || s[0] != '/' || low(s[1]) != 'l' || low(s[2]) != 'o' || low(s[3]) != 'o' || low(s[4]) != 't') return 0;
    if (s[5] == 0 || s[5] == ' ') return 1;
    return low(s[5]) == 'f' && low(s[6]) == 'i' && low(s[7]) == 'l' && low(s[8]) == 't' && low(s[9]) == 'e' && low(s[10]) == 'r' && (s[11] == 0 || s[11] == ' ');
}
static void send_chat(void *chat, const char *text) {   /* the same steps as the game's own "send chat" command */
    __declspec(align(16)) u8 ctx[0x100]; __declspec(align(16)) u8 ls[0x80];
    struct { const char *f; u32 l, pad; } fl = { "ChatCommands.cpp", 0x3a, 0 };
    cm_ctx_init(ctx);
    u64 str[10]; for (int i = 0; i < 10; i++) str[i] = 0;   /* the game's string object: the text is read from the pointer at +0x40 */
    str[8] = (u64)text;
    void *r = ls_make(ls, *(u8 **)cm_alloc() + 0x20, &fl, 0xffff, (const char *)str);
    ls_assign(ctx, r);
    ls_free(ls);
    cm_send(chat, ctx);
    ls_free(ctx + 0x60);
    ls_free(ctx);
}
MS u64 handle_loot(void *mgr, const u8 *msg, u8 *out, void *client) {
    (void)mgr; (void)client;
    load_settings();
    char *d = st.msg;
    const char *p = msg_text(msg) + 5, *a, *b, *x;
    if (low(*p) == 'f') { int now = 0; pn_toggle(&now); d = put(d, now ? "Loot filter opened. /lootfilter closes it." : "Loot filter closed."); }
    else {
        int an = word(&p, &a), bn = an ? word(&p, &b) : 0, extra = bn ? word(&p, &x) : 0; u32 plen = 0;
        if (an && profile_cmd(a, an, b, bn, extra, &plen)) d = st.msg + plen;
        else if (an && !bn && (eq(a, an, "on") || eq(a, an, "off"))) {
            st.enabled = eq(a, an, "on"); int ok = save_settings();
            d = put(d, st.enabled ? "Loot filter on." : "Loot filter off."); if (!ok) d = put(d, " Could not save the loot filter file; this lasts until you exit."); }
        else if (an && !bn && (eq(a, an, "show") || eq(a, an, "hide"))) {
            st.peek = eq(a, an, "show"); st.refresh = 1;
            d = put(d, st.peek ? "Showing the loot your filter hides. /loot hide hides it again." : "Filtered loot is hidden again."); }
        else {
            d = put(d, st.enabled ? "Loot filter is on. " : "Loot filter is off. ");
            d = put(d, "Use /lootfilter to change it, or: /loot on, /loot off, /loot show and /loot hide (see the hidden drops for now), /loot save <name>, /loot load <name>, /loot profiles."); }
    }
    *(unsigned short*)(out + 8) = 0xffff;          /* plain text, not a localized string id */
    *(void**)(out + 0x50) = 0;
    str_assign(out + 0x18, st.msg, (u64)(d - st.msg));
    return 1;
}
