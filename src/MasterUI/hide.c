/* Whole-drop loot filter. Wraps three methods of the client's item adapter. */
typedef unsigned long long u64; typedef unsigned int u32; typedef unsigned char u8;
#define MS
#define HAS_API 1
#define HAS_PR 1
#define HAS_PP 1
#include <intrin.h>
#include "feat.h"
#pragma pack(push, 1)
struct ent { u64 ref; u8 cat; };
#pragma pack(pop)
#include "loot_shim.h"
#include "loot_data.h"
#include "extra_data.h"
const unsigned char *loot_data;
#include "cmd.h"
typedef MS u64 (*fn4)(u8*, u64, u64, u64);
/* what SELL ALL and DONATE ALL may take: 1-5 (Common to Cosmic) for a piece of hero or team-up gear, a ring, a medal or an insignia; 0 for anything else */
int gear_tier(u8 *entity) {
    u8 *proto = entity ? *(u8**)(entity + 0x348) : 0; if (!proto || !g_gamedb) return 0;
    u64 ref = *(u64*)(proto + 8), buf = 0, rarity; u32 lo = 0, hi = table_n;
    while (lo < hi) { u32 m = (lo + hi) / 2; if (table[m].ref < ref) lo = m + 1; else hi = m; }
    if (lo >= table_n || table[lo].ref != ref) return 0;
    int cat = table[lo].cat & 15; if (cat == 5 || cat == 9 || cat == 10 || cat == 11) return 0;      /* artifacts, relics, legendaries and catalysts are kept */
    u64 *p = get_prop(entity + 0x10, &buf, 0x4480000000000000ULL); if (!p) return 0;
    rarity = *p; if (rarity == g_invalid_ref) return 0;
    void *rp = lookup_proto(*(void**)(g_gamedb + 0x380), &rarity); u8 *r = rp ? as_rarity(rp) : 0; if (!r) return 0;
    int tier = *(int*)(r + 0x90); return tier >= 1 && tier <= 5 ? tier : 0;
}

#define LF_ON (st.enabled && !st.peek && !st.hold)   /* peek: /loot show, never saved; hold: the hold-to-show key is down */
#define R6_UNIQUE 6033964048325414744ull
#define R6_OMEGA 11419154057066188490ull
#include "stats.h"
/* the filter's answer for a drop: 1 = hide it. *known: it is something the filter has a rule for (its type, or its entry in a list) */
static int rules_hide(u8 *entity, int *known) {
    if (FOFF(F_LOOT) || !entity) return 0;
    u8 *proto = *(u8**)(entity + 0x348);
    if (!proto) return 0;
    u64 ref = *(u64*)(proto + 8);
    load_settings();
    int row = -1, slot = -1, cat = -1, idx = -1; u32 lo, hi;
    for (lo = 0, hi = (u32)xlist_n; lo < hi;) { u32 m = (lo + hi) / 2; if (xlist[m].ref < ref) lo = m + 1; else hi = m; }
    if (lo < (u32)xlist_n && xlist[lo].ref == ref) row = xlist[lo].bit & 1 ? 6 : 5;
    for (lo = 0, hi = sizeof li_ref / sizeof li_ref[0]; lo < hi;) { u32 m = (lo + hi) / 2; if (li_ref[m].ref < ref) lo = m + 1; else hi = m; }
    if (lo < sizeof li_ref / sizeof li_ref[0] && li_ref[lo].ref == ref) idx = li_ref[lo].idx;
    for (lo = 0, hi = table_n; lo < hi;) { u32 m = (lo + hi) / 2; if (table[m].ref < ref) lo = m + 1; else hi = m; }
    if (lo < table_n && table[lo].ref == ref) cat = table[lo].cat & 15;
    if (row < 0 && idx < 0 && cat < 0) return 0;
    if (known) *known = 1;
    if (!st.enabled) return 0;
    if (idx >= 0 && li_on(idx)) return 1;
    if (row < 0) { static const signed char CR[16] = { 7, 8, 9, 10, 11, -1, 2, 0, 4, -1, -1, 3, 1, 1, 1, 1 }; if (cat >= 0) row = CR[cat]; }
    if (row < 0) return 0;
    u64 buf = 0, rarity = 0; int col = -1;
    u64 *p = get_prop(entity + 0x10, &buf, 0x4480000000000000ULL);   /* ItemRarity */
    if (p && (rarity = *p) != g_invalid_ref && g_gamedb) {
        if (rarity == R6_OMEGA) col = 6;                             /* Unique, Uru-Forged and Omega share tier 6 */
        else if (rarity == R6_UNIQUE) col = 5;
        else { void *rp = lookup_proto(*(void**)(g_gamedb + 0x380), &rarity); u8 *r = rp ? as_rarity(rp) : 0; int tier = r ? *(int*)(r + 0x90) : 0; if (tier >= 1 && tier <= 5) col = tier - 1; }
    }
    if (row == 5 || row == 6) return col >= 0 && col < 5 ? st.cells[row] >> col & 1 : (st.cells[row] & 31) == 31;
    if (col < 0) return 0;
    if (cell_ok(row, col) && (st.cells[row] >> col & 1)) return 1;
    if (cat >= 0 && cat < 5) slot = col == 6 ? 14 + cat : col == 5 ? 3 + cat : cat >= 1 && cat <= 3 ? cat - 1 : -1;
    else if (cat == 8) slot = 8; else if (cat == 6) slot = 9; else if (cat >= 12) slot = cat - 2;
    if (slot < 0 || !st.nrule[slot]) return 0;
    if (slot >= 3 && slot <= 7 && (idx < 0 || st.hid <= 0 || !hero_in(li[idx].heroes, hero_names[st.hid - 1]))) return 0;   /* Unique rules are only for the uniques of the hero in play */
    return stats_hide(entity, rarity, slot);
}
static int filtered(u8 *entity, int *known) { int h = rules_hide(entity, known); return h && LF_ON; }
static int revealing(u8 *entity) {
    void *game = *(void**)(entity + 0x328);
    if (!game) return 0;
    u8 *pl = local_player(game, 0);
    return pl && pl[0xe90];
}
typedef MS void (*fSetHid)(u8 *adapter, int hidden);
/* hide/show a drop through the game's own adapter method (also handles the parts attached to the actor, such as its label) */
static void set_hid(u8 *adapter, int hidden) { ((fSetHid)(*(void ***)adapter)[0x110 / 8])(adapter, hidden); }
/* The game methods we wrap are shared by everything in the world (NPCs, waypoints...). Only items have an ItemRarity. */
static int is_item(u8 *entity) { u64 buf = 0, *p = get_prop(entity + 0x10, &buf, 0x4480000000000000ULL); return p && *p && *p != g_invalid_ref; }
/* force_show: -1 = new drop, -2 = the game "reveals" a drop (Show Items state is read from the player), 0/1 = reveal off/on */
static void apply(u8 *adapter, int force_show) {
    if (FOFF(F_LOOT)) return;
    u8 *entity = *(u8**)(adapter - 8);
    void *actor = *(void**)(adapter + 0x24);
    if (!actor) return;
    int known = 0, hide = filtered(entity, &known);
    if (!known) {   /* not gear (consumables, materials...): never hide, but give it the same steady name label as a kept drop */
        if (entity && *(u8 **)(entity + 0x348) && force_show < 0 && is_item(entity)) orig_hl(adapter, 1, 0, 0);
        return;
    }
    if (force_show < 0 && !hide) orig_hl(adapter, 1, 0, 0);   /* a drop we keep: ask the game for its steady highlight (name label) */
    if (force_show == -2) {                                   /* only the Show Items flag may show a hidden drop */
        int hh = hide && !revealing(entity);
        set_hid(adapter, hh);
        if (hh) { orig_reveal(adapter, 0, 0, 0); orig_hl(adapter, 0, 0, 0); }
        return;
    }
    if (force_show < 0) { if (hide && !revealing(entity)) { set_hid(adapter, 1); orig_reveal(adapter, 0, 0, 0); orig_hl(adapter, 0, 0, 0); } }
    else {
        set_hid(adapter, hide && !force_show);
        if (hide && !force_show) { orig_reveal(adapter, 0, 0, 0); orig_hl(adapter, 0, 0, 0); }   /* shown until now: its label is a steady highlight, take that down too */
    }
}
/* the game's click handler (CAvatar::InteractOnClick) asks this first: a drop the filter hides cannot be clicked, unless Show Items is held */
MS int click_blocked(u8 *entity) {
    int known = 0;
    if (!entity || !*(u8 **)(entity + 0x348)) return 0;
    if (!filtered(entity, &known) || !known || revealing(entity)) return 0;
    return 1;
}
/* the game's "entities under the mouse" list: drop the entries the filter hides, so they get no hover label and no click/pickup; vec[0]=begin, vec[1]=end, 16-byte entries starting with the entity pointer */
MS void filter_targets(u8 **vec) {
    u8 *b = vec[0], *e = vec[1];
    if (!b || e < b || (e - b) > 0x1000 || ((e - b) & 15)) return;
    u8 *w = b;
    for (u8 *p = b; p < e; p += 16) {
        if (click_blocked(*(u8 **)p)) continue;
        if (w != p) { for (int k = 0; k < 16; k++) w[k] = p[k]; }
        w += 16;
    }
    vec[1] = w;
}
/* the game shows a new drop's name label for UIGlobals+0x514 ms: for a drop the filter hides, make that 0 while the game spawns it */
MS u64 hook_spawn(u8 *a, u64 b, u64 c, u64 d)  {
    u32 *dur = 0, save = 0;
    u8 *entity = *(u8 **)(a - 8); int known = 0;
    if (entity && *(u8 **)(entity + 0x348) && g_gamedb && filtered(entity, &known) && known && !revealing(entity)) {
        u8 *ui = get_uiglobals(g_gamedb);
        if (ui) { dur = (u32 *)(ui + 0x514); save = *dur; *dur = 0; }
    }
    u64 r = orig_spawn(a,b,c,d);
    if (dur) *dur = save;
    apply(a, -1); return r;
}
MS u64 hook_init(u8 *a, u64 b, u64 c, u64 d)   { u64 r = orig_init(a,b,c,d);   apply(a, -1); return r; }
/* slot 0x90: the highlight call (the Show Items / Left Alt path comes through here) */
MS u64 hook_hl(u8 *a, u64 b, u64 c, u64 d) {
    u64 r = orig_hl(a, b, c, d);
    apply(a, (u8)b != 0 ? -2 : 0);
    return r;
}
MS u64 hook_reveal(u8 *a, u64 b, u64 c, u64 d) {
    if ((u8)b != 0) {                       /* the game "reveals" (highlights + labels) a drop: skip that for a drop the filter hides, unless Show Items is on */
        u8 *entity = *(u8 **)(a - 8); int known = 0;
        if (entity && filtered(entity, &known) && known && !revealing(entity)) { apply(a, -2); return 0; }
    }
    u64 r = orig_reveal(a,b,c,d); apply(a, (u8)b != 0 ? -2 : 0); return r;
}

/* the arrow at the edge of the screen that points to a drop: none for a drop the filter hides, also while hidden loot is being shown. The HUD asks for it on every update */
MS u64 hook_edge(u8 *a, u64 b, u8 *entity, u64 d) {
    int known = 0;
    if (entity && g_gamedb && rules_hide(entity, &known) && known) {
        u64 *id = (u64 *)(entity + 0x338);
        if (*id) ((MS void (*)(u8 *, u64 *))(*(void ***)a)[0x80 / 8])(a, id);      /* the game's own "remove": for an arrow made before the drop was hidden. Does nothing without one */
        return 0;
    }
    return orig_edge(a, b, entity, d);
}

/* Brings the drops already on the ground in line with the rules: the game's own Show Items handler (it walks every drop and reveals or
   un-reveals it, which comes back through hook_reveal), once on and once off. The handler only needs its controller for one flag word
   and one question ("is a gamepad in use"), so it gets a stand-in that answers no. */
static u64 no_gamepad(void *self) { (void)self; return 0; }
static void loot_refresh(void) {
    static void *vt[0x850 / 8]; static u64 ctl[0x600 / 8];
    u8 *game = g_curgame, *pl = game ? local_player(game, 0) : 0;
    if (!pl || !((void *(*)(u8 *))(*(void ***)pl)[0x200 / 8])(pl)) return;
    vt[0x848 / 8] = (void *)no_gamepad; ctl[0] = (u64)vt;
    int held = pl[0xe90] != 0; u64 before = 0;
    scope_enter(&before, game);                 /* this runs between frames, where the game leaves the scope empty */
    show_items((u8 *)ctl, 1);
    if (!held) show_items((u8 *)ctl, 0);
    scope_leave(&before);
}

/* types a "!" command for the player, in the channel the chat box is set to (the "Click to run" list) */
#define chat_client ((void *(*)(u8 *, int))(MHO_BASE + 0x17538a0))          /* ClientGame::GetChatClient(game, local player) */
int run_ready;
static int run_command(const char *text) {
    u8 *game = g_curgame, *pl = game && run_ready ? local_player(game, 0) : 0; void *chat = pl ? chat_client(game, 0) : 0; u64 before = 0;
    if (!chat) return 0;
    scope_enter(&before, game); send_chat(chat, text); scope_leave(&before);
    return 1;
}

#include "panel.c"
