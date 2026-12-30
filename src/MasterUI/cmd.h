/* Settings, saved file and the /loot chat command. */
#define NCAT 16
#define NSRV 12                                   /* the item types the server's !filter knows (/loot sync sends only these) */
#include "panel.h"

#include "stats.h"
#include "extra_stats.h"
/* pick lists: the uniques, artifacts and medallions a player ticks to keep (type 0, 1, 2). Nothing ticked in a type = that type is not filtered by name */
#pragma pack(push, 1)
struct pre { u64 ref; unsigned short idx; u8 cos; };
struct ore { u64 ref; unsigned short idx; };
#pragma pack(pop)
/* the "Other" page: boxes, currencies and everything else no rarity filter covers. Each row is hidden or shown on its own; several items with the same name share a row */
/* one filter per playable character: loot_filter_<Key>.txt beside the shared loot_filter.txt. hid: 0 = no character known, else hero index + 1 */
struct state { int peek, refresh, hold, holdwait, hkok, xfac, xdr; u32 holdkey; int hid; u8 custom, hpad[3]; u32 htick[3], hcust[3]; int note, note_n, note_t; u8 loaded, enabled, cut[16]; unsigned short path[300]; char file[49152]; char msg[1024]; int phase, fs; u32 need[NCAT][8]; u8 smode[NCAT], sattr[NCAT], sany[NCAT]; u32 sc[96]; u8 *game; u32 pick[32], pcos[32]; u8 pany[4]; u32 oth[48]; struct pnl pn; };   /* oth: one bit per "Other" row, set = hidden */
_Static_assert(sizeof(struct state) <= 0x20000, "state too big");
extern void pn_toggle(int *now_open);
struct state st;
typedef MS void *(*fCreate)(const unsigned short*,u32,u32,void*,u32,u32,void*);
typedef MS int (*fIO)(void*,void*,u32,u32*,void*);
typedef MS int (*fClose)(void*);
typedef MS u32 (*fMod)(void*,unsigned short*,u32);
static const char CAT[NCAT][10] = {"slot1","slot2","slot3","slot4","slot5","artifact","ring","medal","insignia","relic","legendary","catalyst","teamup1","teamup2","teamup3","teamup4"};   /* teamup1-4: the four gear slots of a team-up */
static const char RAR[7][9] = {"none","common","uncommon","rare","epic","cosmic","omega"};
static int cat_omega(int i) { return i < 5 || i == 6; }   /* Omega items only exist for gear slots 1-5 and rings */

static char low(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int eq(const char *w, int n, const char *s) { int i = 0; for (; i < n; i++) if (!s[i] || low(w[i]) != s[i]) return 0; return s[n] == 0; }
static int sep(char c) { return c == ' ' || c == '\t' || c == '='; }
/* next word on the current line; returns its length (0 = none) */
static int word(const char **p, const char **w) {
    const char *s = *p; while (sep(*s)) s++;
    *w = s; while (*s && !sep(*s) && *s != '\n' && *s != '\r' && *s != '#') s++;
    *p = s; return (int)(s - *w);
}
/* apply "name value"; returns 1 if understood */
static int set_one(const char *a, int an, const char *b, int bn) {
    if (eq(a,an,"hide_factions") || eq(a,an,"hide_dangerroom")) { int on = eq(b,bn,"1"); if (!on && !eq(b,bn,"0")) return 0; if (a[5] == 'f') st.xfac = on; else st.xdr = on; return 1; }
    if (eq(a,an,"enabled")) { if (eq(b,bn,"0")) st.enabled = 0; else if (eq(b,bn,"1")) st.enabled = 1; else return 0; return 1; }
    int v = -1; for (int i = 0; i < 7; i++) if (eq(b,bn,RAR[i])) v = i;
    if (v < 0) return 0;
    if (eq(a,an,"all"))  { for (int i = 0; i < NCAT; i++) if (i != 9) st.cut[i] = (v == 6 && !cat_omega(i)) ? 5 : v; return 1; }
    if (eq(a,an,"gear")) { for (int i = 0; i < 5; i++) st.cut[i] = v; return 1; }
    if (eq(a,an,"teamup")) { for (int i = 12; i < 16; i++) st.cut[i] = v == 6 ? 5 : v; return 1; }   /* all four team-up gear slots */
    for (int i = 0; i < NCAT; i++) if (eq(a,an,CAT[i])) { if (i != 9) st.cut[i] = (v == 6 && !cat_omega(i)) ? 5 : v; return 1; }   /* relics are always shown */
    return 0;
}

static char *putn(char *d, u32 v) { char t[12]; int n = 0; if (!v) t[n++] = '0'; while (v) { t[n++] = (char)('0' + v % 10); v /= 10; } while (n) *d++ = t[--n]; return d; }
static int starts(const char *w, int n, const char *s) { for (int i = 0; s[i]; i++) if (i >= n || low(w[i]) != s[i]) return 0; return 1; }
static int eqci(const char *w, int n, const char *s) { for (int i = 0; i < n; i++) if (!s[i] || low(w[i]) != low(s[i])) return 0; return s[n] == 0; }

static int stat_find(const char *w, int n) { for (int j = 0; j < X_NSTATS; j++) if (eqci(w, n, xname(j))) return j; return -1; }
static int cat_has(int c, int j) { for (int i = 0; i < xcat_n(c); i++) if (xcat_at(c, i) == j) return 1; return 0; }
static const char ATN[6][13] = { "Durability", "Energy", "Fighting", "Intelligence", "Speed", "Strength" };
static void recalc(void) { for (int c = 0; c < NCAT; c++) { int a = 0; for (int k = 0; k < 8; k++) if (st.need[c][k]) a = 1; st.sany[c] = (u8)a; } }
/* "need_<slot> = any|all Stat Stat ..." and "attr_<slot> = Strength Speed ..." */
static void stat_line(const char *a, int an, const char *b, int bn, const char **p) {
    int c = -1; for (int i = 0; i < NCAT; i++) if (xcat_n(i) && eqci(a + 5, an - 5, CAT[i])) c = i;
    if (c < 0) return;
    const char *w; int wn;
    if (a[0] == 'n' || a[0] == 'N') {
        if (eqci(b, bn, "any")) st.smode[c] = 0; else if (eqci(b, bn, "all")) st.smode[c] = 1; else return;
        while ((wn = word(p, &w))) { int j = stat_find(w, wn); if (j >= 0 && cat_has(c, j)) st.need[c][j >> 5] |= 1u << (j & 31); }
    } else {
        w = b; wn = bn;
        do { for (int k = 0; k < 6; k++) if (eqci(w, wn, ATN[k])) st.sattr[c] |= (u8)(1 << k); } while ((wn = word(p, &w)));
    }
}
static const char PKT[3][9] = { "unique", "artifact", "medal" };
static int pick_on(int i) { return (st.pick[i >> 5] >> (i & 31)) & 1; }
static int pick_cos(int i) { return (st.pcos[i >> 5] >> (i & 31)) & 1; }
static int pick_type(int i) { return i < pick_start[1] ? 0 : i < pick_start[2] ? 1 : 2; }
static void pick_recalc(void) {
    for (int t = 0; t < 3; t++) { int a = 0; for (int i = pick_start[t]; i < pick_start[t + 1]; i++) if (pick_on(i)) { a = 1; break; } st.pany[t] = (u8)a; }
}
static int pick_count(int t) { int n = 0; for (int i = pick_start[t]; i < pick_start[t + 1]; i++) n += pick_on(i); return n; }
/* "pick_unique = Unique282 Unique013", "pick_artifact = Art075 Art237:c", "pick_medal = CosmicHulkMedallion:c" (":c" = cosmic only); a list can run over several lines */
static void pick_line(const char *a, int an, const char *b, int bn, const char **p) {
    int t = -1; for (int i = 0; i < 3; i++) if (eqci(a + 5, an - 5, PKT[i])) t = i;
    if (t < 0) return;
    const char *w = b; int wn = bn;
    do {
        int cos = 0;
        if (wn > 2 && w[wn - 2] == ':' && low(w[wn - 1]) == 'c') { cos = 1; wn -= 2; }
        int hit = 0;
        for (int pass = 0; pass < 2 && !hit; pass++) {          /* second try: an older file's "CosmicXxx" / "UniqueXxx" key for an entry now keyed by its base item "Xxx" */
            if (pass) { if (!(wn > 6 && (starts(w, wn, "cosmic") || starts(w, wn, "unique")))) break; w += 6; wn -= 6; }
            for (int i = pick_start[t]; i < pick_start[t + 1]; i++) if (eqci(w, wn, pick_keys[i])) {
                st.pick[i >> 5] |= 1u << (i & 31);
                if (cos && (pick_flags[i] & 1)) st.pcos[i >> 5] |= 1u << (i & 31);
                hit = 1; break;
            }
        }
    } while ((wn = word(p, &w)));
}
static int oth_on(int i) { return (st.oth[i >> 5] >> (i & 31)) & 1; }
static void oth_set(int i, int hide) { if (hide) st.oth[i >> 5] |= 1u << (i & 31); else st.oth[i >> 5] &= ~(1u << (i & 31)); }
static int oth_count(int g) { int n = 0; for (int i = other_start[g]; i < other_start[g + 1]; i++) n += oth_on(i); return n; }
static int oth_total(void) { int n = 0; for (int i = 0; i < (int)other_n; i++) n += oth_on(i); return n; }
/* "other_boxes = hide Key Key ..." hides those items, "other_boxes = hideall" hides the whole group, "other_boxes = show Key ..." shows items again; a list can run over several lines */
static void other_line(const char *a, int an, const char *b, int bn, const char **p) {
    int g = -1; for (int i = 0; i < (int)other_gn; i++) if (eqci(a + 6, an - 6, other_gkeys[i])) g = i;
    if (g < 0) return;
    int hide;
    if (eqci(b, bn, "hideall")) { for (int i = other_start[g]; i < other_start[g + 1]; i++) oth_set(i, 1); return; }
    if (eqci(b, bn, "hide")) hide = 1; else if (eqci(b, bn, "show")) hide = 0; else return;
    const char *w; int wn;
    while ((wn = word(p, &w))) for (int i = other_start[g]; i < other_start[g + 1]; i++) if (eqci(w, wn, other_keys[i])) { oth_set(i, hide); break; }
}
/* in Plugins/Tahiti: loot_filter.txt (hid 0, the shared filter) or loot_filter_<Key>.txt (that character's own) */
static int file_path_for(int hid) {
    u32 n = ((fMod)imp_GetModuleFileNameW)(0, st.path, 260);
    if (!n || n >= 260) return 0;
    while (n && st.path[n-1] != '\\') n--;
    const char *f = "loot_filter"; while (*f) st.path[n++] = *f++;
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
/* resets the filter to its defaults, then applies the filter text held in st.file */
static void apply_text(void) {
    st.enabled = 1; st.xfac = st.xdr = 0;
    for (int i = 0; i < 16; i++) st.cut[i] = cutoff[i];
    for (int c = 0; c < NCAT; c++) { for (int k = 0; k < 8; k++) st.need[c][k] = 0; st.smode[c] = 0; st.sattr[c] = 0; st.sany[c] = 0; }
    for (int i = 0; i < 32; i++) { st.pick[i] = 0; st.pcos[i] = 0; }
    for (int i = 0; i < 4; i++) st.pany[i] = 0;
    for (int i = 0; i < 48; i++) st.oth[i] = 0;
    const char *p = st.file;
    while (*p) {
        const char *a, *b; int an = word(&p, &a), bn = an ? word(&p, &b) : 0;
        if (an > 6 && bn && starts(a, an, "other_")) other_line(a, an, b, bn, &p);
        else if (an > 5 && bn && starts(a, an, "pick_")) pick_line(a, an, b, bn, &p);
        else if (an > 5 && bn && (starts(a, an, "need_") || starts(a, an, "attr_"))) stat_line(a, an, b, bn, &p);
        else if (an && bn) set_one(a, an, b, bn);
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    st.cut[9] = 0;                                   /* relics are always shown, whatever an older file says */
    recalc(); pick_recalc();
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
    char *d = put(st.file, "# Loot filter. Change in game with /lootfilter or /loot. loot_filter.txt is shared; loot_filter_<Hero>.txt is that hero\'s own.\r\nenabled = ");
    d = put(d, st.enabled ? "1\r\n" : "0\r\n");
    if (st.xfac) d = put(d, "hide_factions = 1\r\n");
    if (st.xdr) d = put(d, "hide_dangerroom = 1\r\n");
    for (int i = 0; i < NCAT; i++) { d = put(d, CAT[i]); d = put(d, " = "); d = put(d, RAR[st.cut[i] <= 6 ? st.cut[i] : 0]); d = put(d, "\r\n"); }
    for (int c = 0; c < NCAT; c++) {
        if (!st.sany[c]) continue;
        d = put(d, "need_"); d = put(d, CAT[c]); d = put(d, st.smode[c] ? " = all" : " = any");
        for (int i = 0; i < xcat_n(c); i++) { int j = xcat_at(c, i); if (st.need[c][j >> 5] & (1u << (j & 31))) { d = put(d, " "); d = put(d, xname(j)); } }
        d = put(d, "\r\n");
        if (st.sattr[c]) { d = put(d, "attr_"); d = put(d, CAT[c]); d = put(d, " ="); for (int k = 0; k < 6; k++) if (st.sattr[c] & (1 << k)) { d = put(d, " "); d = put(d, ATN[k]); } d = put(d, "\r\n"); }
    }
    for (int t = 0; t < 3; t++) {                    /* ticked uniques / artifacts / medallions, a few per line */
        int col = 0;
        for (int i = pick_start[t]; i < pick_start[t + 1]; i++) {
            if (!pick_on(i)) continue;
            if (d - st.file > (long)sizeof st.file - 200) break;
            if (col == 0) { d = put(d, "pick_"); d = put(d, PKT[t]); d = put(d, " ="); }
            d = put(d, " "); d = put(d, pick_keys[i]); if ((pick_flags[i] & 1) && pick_cos(i)) d = put(d, ":c");
            if (++col == 8) { d = put(d, "\r\n"); col = 0; }
        }
        if (col) d = put(d, "\r\n");
    }
    for (int g = 0; g < (int)other_gn; g++) {        /* the "Other" page: what is hidden, a few per line. More than half of a group hidden: "hideall", then the ones still shown */
        int n = other_start[g + 1] - other_start[g], hn = oth_count(g);
        if (!hn) continue;
        int inv = hn * 2 > n, col = 0;
        if (inv) { d = put(d, "other_"); d = put(d, other_gkeys[g]); d = put(d, " = hideall\r\n"); }
        for (int i = other_start[g]; i < other_start[g + 1]; i++) {
            if (oth_on(i) == inv) continue;
            if (d - st.file > (long)sizeof st.file - 200) break;
            if (col == 0) { d = put(d, "other_"); d = put(d, other_gkeys[g]); d = put(d, inv ? " = show" : " = hide"); }
            d = put(d, " "); d = put(d, other_keys[i]);
            if (++col == 8) { d = put(d, "\r\n"); col = 0; }
        }
        if (col) d = put(d, "\r\n");
    }
    return (u32)(d - st.file);
}
/* a change is saved for the character in play (which gives it its own filter); with no character known, to the shared filter */
static int save_settings(void) { st.refresh = 1;
    u32 n = build_text();
    if (!write_for(st.hid, n)) return 0;
    if (st.hid > 0) { st.custom = 1; st.hcust[st.hid >> 5] |= 1u << (st.hid & 31); }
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
/* ---- per-character filters: who has one, copy this one to others, go back to the shared one ---- */
static int htick_on(int t) { return (st.htick[t >> 5] >> (t & 31)) & 1; }     /* t: 0 = the shared filter, i + 1 = hero i */
static int hcust_on(int t) { return (st.hcust[t >> 5] >> (t & 31)) & 1; }
static void hero_scan(void) {                     /* which characters have a filter of their own (st.file is scratch here) */
    for (int k = 0; k < 3; k++) st.hcust[k] = 0;
    for (int t = 1; t <= (int)hero_n; t++) if (read_for(t)) st.hcust[t >> 5] |= 1u << (t & 31);
}
static int copy_to_ticked(void) {                 /* the filter shown now -> every ticked target; returns how many were written */
    u32 n = build_text(); int done = 0;
    for (int t = 0; t <= (int)hero_n; t++) {
        if (!htick_on(t) || (t == st.hid && t > 0)) continue;
        if (write_for(t, n)) { done++; if (t > 0) st.hcust[t >> 5] |= 1u << (t & 31); }
    }
    return done;
}
static void hero_unset(void) {                    /* this character goes back to the shared filter: its file is emptied */
    if (st.hid <= 0) return;
    write_for(st.hid, 0); st.hcust[st.hid >> 5] &= ~(1u << (st.hid & 31));
    st.loaded = 0; load_settings();
}
/* ---- named profiles: loot_profile_<name>.txt in Plugins/Tahiti, shared by every character; loot_profiles.txt lists the names ---- */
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
    const char *f = name ? "loot_profile_" : "loot_profiles";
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
            d = put(d, "Loaded profile \""); d = put(d, name); d = put(d, "\". Tap Show Items to update drops already on the ground.");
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
/* ---- /loot sync: send this loot filter to the server as "!filter sync ..." chat messages (the server keeps one set of rules per player) ---- */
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
struct sc { char *base; char *d; int n; };
static void sc_add(struct sc *s, const char *w) {
    int wl = 0; while (w[wl]) wl++;
    if (s->n == 0 || (int)(s->d - (s->base + (s->n - 1) * 256)) + 1 + wl > 215) {
        if (s->n >= 8) return;
        s->d = put(s->base + s->n * 256, "!filter sync"); s->n++;
    }
    *s->d++ = ' '; s->d = put(s->d, w); *s->d = 0;
}
static int sync_build(char *base) {
    struct sc s = { base, 0, 0 };
    char w[200];
    sc_add(&s, "new");
    sc_add(&s, st.enabled ? "enabled=1" : "enabled=0");
    for (int i = 0; i < NSRV; i++) { char *d = put(w, CAT[i]); d = put(d, "="); d = put(d, RAR[st.cut[i] <= 6 ? st.cut[i] : 0]); *d = 0; sc_add(&s, w); }
    for (int c = 0; c < 9; c++) {
        if (!st.sany[c]) continue;
        char *d = put(w, "need_"); d = put(d, CAT[c]); d = put(d, st.smode[c] ? "=all" : "=any"); int sep = 1; *d = 0;
        for (int i = 0; i < xcat_n(c); i++) {
            int j = xcat_at(c, i); if (!(st.need[c][j >> 5] & (1u << (j & 31)))) continue;
            int sl = 0; while (xname(j)[sl]) sl++;
            if ((d - w) + 1 + sl > 150) { *d = 0; sc_add(&s, w); d = put(w, "need_"); d = put(d, CAT[c]); d = put(d, "=+"); sep = 0; }
            if (sep) *d++ = ',';
            d = put(d, xname(j)); *d = 0; sep = 1;
        }
        sc_add(&s, w);
        if (st.sattr[c]) { d = put(w, "attr_"); d = put(d, CAT[c]); d = put(d, "="); int first = 1; for (int k = 0; k < 6; k++) if (st.sattr[c] & (1 << k)) { if (!first) d = put(d, ","); first = 0; d = put(d, ATN[k]); } *d = 0; sc_add(&s, w); }
    }
    return s.n;
}
MS u64 handle_loot(void *mgr, const u8 *msg, u8 *out, void *client) {
    load_settings();
    if (low(msg_text(msg)[5]) == 'f') {
        int now = 0; pn_toggle(&now);
        char *e = put(st.msg, now ? "Loot filter panel opened. Click a rarity to choose what to hide. /lootfilter closes it." : "Loot filter panel closed.");
        *(unsigned short*)(out + 8) = 0xffff; *(void**)(out + 0x50) = 0;
        str_assign(out + 0x18, st.msg, (u64)(e - st.msg));
        return 1;
    }
    const char *p = msg_text(msg) + 5, *a, *b, *x;
    int an = word(&p, &a), bn = an ? word(&p, &b) : 0, extra = bn ? word(&p, &x) : 0;
    int changed = 0, bad = 0;
    if (an) { u32 plen = 0; if (profile_cmd(a, an, b, bn, extra, &plen)) {
        *(unsigned short*)(out + 8) = 0xffff; *(void**)(out + 0x50) = 0;
        str_assign(out + 0x18, st.msg, (u64)plen);
        return 1;
    } }
    if (an && !bn && eq(a,an,"sync")) {
        int n = sync_build(st.file);
        for (int i = 0; i < n; i++) { char *t = st.file + i * 256; if (i + 1 < n) { while (*t) t++; t = put(t, " q"); *t = 0; } }
        for (int i = 0; i < n; i++) send_chat(client, st.file + i * 256);
        char *e = put(st.msg, "Loot filter sent to the server. Type !filter rules to see what it kept.");
        *(unsigned short*)(out + 8) = 0xffff; *(void**)(out + 0x50) = 0;
        str_assign(out + 0x18, st.msg, (u64)(e - st.msg));
        return 1;
    }
    else if (an && !bn && eq(a,an,"on"))       { st.enabled = 1; changed = 1; }
    else if (an && !bn && eq(a,an,"off")) { st.enabled = 0; changed = 1; }
    else if (an && !bn && (eq(a,an,"show") || eq(a,an,"hide"))) {
        st.peek = eq(a,an,"show"); st.refresh = 1;
        char *e = put(st.msg, st.peek ? "Showing the loot your filter hides. /loot hide hides it again." : "Filtered loot is hidden again.");
        *(unsigned short*)(out + 8) = 0xffff; *(void**)(out + 0x50) = 0;
        str_assign(out + 0x18, st.msg, (u64)(e - st.msg));
        return 1;
    }
    else if (an && bn && !extra && eq(a,an,"other") && eq(b,bn,"reset")) { for (int i = 0; i < 48; i++) st.oth[i] = 0; changed = 1; }   /* everything on the Other page shows again */
    else if (an && bn && !extra && !eq(a,an,"enabled") && set_one(a,an,b,bn)) changed = 1;
    else if (an) bad = 1;
    char *d = st.msg;
    if (bad) d = put(d, "Not understood. Unique and Uru-Forged are always shown.\n");
    if (changed && !save_settings()) d = put(d, "Could not save the loot filter file; the change lasts until you exit.\n");
    d = put(d, st.enabled ? "Loot filter ON. Hide up to:" : "Loot filter OFF. Saved levels:");
    for (int i = 0; i < NCAT; i++) { d = put(d, " "); d = put(d, CAT[i]); d = put(d, "="); d = put(d, RAR[st.cut[i] <= 6 ? st.cut[i] : 0]); }
    { int on = oth_total(); if (on) { d = put(d, " | Other tab: "); d = putn(d, (u32)on); d = put(d, " hidden"); } }
    if (!changed) d = put(d, "\nUse: /lootfilter for the panel, or /loot [slot1-5, gear, artifact, ring, medal, insignia, legendary, catalyst, teamup1-4, teamup or all] [none, common, uncommon, rare, epic, cosmic or omega (gear and rings only)] - or /loot on, /loot off, /loot show and /loot hide (look at the hidden drops for now), /loot other reset (show everything on the Other tab), /loot sync (send these rules to the server), /loot save <name>, /loot load <name>, /loot profiles");
    *(unsigned short*)(out + 8) = 0xffff;          /* plain text, not a localized string id */
    *(void**)(out + 0x50) = 0;
    str_assign(out + 0x18, st.msg, (u64)(d - st.msg));
    return 1;
}
