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

#define LF_ON (st.enabled && !st.peek && !st.hold)   /* peek: "Show hidden loot", never saved; hold: the hold-to-show key is down */
static int filtered(u8 *entity, int *known) {
    if (FOFF(F_LOOT) || !entity) return 0;
    u8 *proto = *(u8**)(entity + 0x348);
    if (!proto) return 0;
    u64 ref = *(u64*)(proto + 8);
    load_settings();
    if (st.xfac | st.xdr) {                                       /* Factions / Danger Room: whole sets of items, hidden with one click */
        u32 a = 0, b = (u32)xlist_n;
        while (a < b) { u32 m = (a + b) / 2; if (xlist[m].ref < ref) a = m + 1; else b = m; }
        if (a < (u32)xlist_n && xlist[a].ref == ref) {
            load_settings();
            if (LF_ON && (((xlist[a].bit & 1) && st.xdr) || ((xlist[a].bit & 2) && st.xfac))) { if (known) *known = 1; return 1; }
        }
    }
    u32 lo = 0, hi = table_n;
    while (lo < hi) { u32 m = (lo + hi) / 2; if (table[m].ref < ref) lo = m + 1; else hi = m; }
    if (lo >= table_n || table[lo].ref != ref) {
        /* not gear: is it on the "Other" page (boxes, currencies...)? Those are hidden one by one, whatever their rarity */
        u32 a = 0, b = otherref_n;
        while (a < b) { u32 m = (a + b) / 2; if (otherref[m].ref < ref) a = m + 1; else b = m; }
        if (a >= otherref_n || otherref[a].ref != ref) return 0;
        if (known) *known = 1;
        load_settings();
        return LF_ON && oth_on(otherref[a].idx);
    }
    if (known) *known = 1;
    load_settings();
    int cat = table[lo].cat & 15;
    if (cat == 9 || !LF_ON) return 0;                             /* relics are always shown */
    /* a ticked list of uniques / artifacts / medallions: when its type has any tick, the list alone decides for the items on it */
    int pk = -1, pcosmic = 0;
    if (st.pany[0] | st.pany[1] | st.pany[2]) {
        u32 a = 0, b = pickref_n;
        while (a < b) { u32 m = (a + b) / 2; if (pickref[m].ref < ref) a = m + 1; else b = m; }
        if (a < pickref_n && pickref[a].ref == ref && st.pany[pick_type(pickref[a].idx)]) { pk = pickref[a].idx; pcosmic = pickref[a].cos; }
    }
    if (pk >= 0) {
        if (!pick_on(pk)) return 1;                                    /* on the list, not ticked: hidden */
        if (!pick_cos(pk)) return 0;                                   /* ticked: shown, whatever its rarity */
        if (pcosmic) return 0;                                         /* "cosmic only" and this is the cosmic version */
    }
    u8 cut = st.cut[cat]; int need = cat < NCAT && st.sany[cat];
    if (pk < 0 && !cut && !need) return 0;
    u64 buf = 0, rarity;
    u64 *p = get_prop(entity + 0x10, &buf, 0x4480000000000000ULL);   /* ItemRarity */
    if (!p) return 0;
    rarity = *p;
    if (rarity == g_invalid_ref || !g_gamedb) return 0;
    void *rp = lookup_proto(*(void**)(g_gamedb + 0x380), &rarity);
    if (!rp) return 0;
    u8 *r = as_rarity(rp);
    if (!r) return 0;
    int tier = *(int*)(r + 0x90);
    if (pk >= 0) return tier != 5;                                     /* "cosmic only": show it only at Cosmic rarity */
    if (cut >= 6) { if (rarity == 11419154057066188490ULL) return 1; cut = 5; }   /* Omega (R6Omega) shares tier 6 with Unique and Uru-Forged, so it is matched by its own id */
    if (tier >= 1 && tier <= cut) return 1;
    if (need && tier >= 1 && tier <= 5 && stats_fail(entity, rarity, st.smode[cat], st.sattr[cat], st.need[cat], st.sc, st.phase | (st.fs << 8))) return 1;
    return 0;
}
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
    st.phase = 1; st.fs = 4; apply(a, -1); return r;
}
MS u64 hook_init(u8 *a, u64 b, u64 c, u64 d)   { u64 r = orig_init(a,b,c,d);   st.phase = 2; st.fs = 4; apply(a, -1); return r; }
/* slot 0x90: the highlight call (the Show Items / Left Alt path comes through here) */
MS u64 hook_hl(u8 *a, u64 b, u64 c, u64 d) {
    u64 r = orig_hl(a, b, c, d);
    st.phase = 4; st.fs = (u8)b != 0;
    apply(a, (u8)b != 0 ? -2 : 0);
    return r;
}
MS u64 hook_reveal(u8 *a, u64 b, u64 c, u64 d) {
    st.phase = 3; st.fs = (u8)b != 0;
    if ((u8)b != 0) {                       /* the game "reveals" (highlights + labels) a drop: skip that for a drop the filter hides, unless Show Items is on */
        u8 *entity = *(u8 **)(a - 8); int known = 0;
        if (entity && filtered(entity, &known) && known && !revealing(entity)) { apply(a, -2); return 0; }
    }
    u64 r = orig_reveal(a,b,c,d); apply(a, (u8)b != 0 ? -2 : 0); return r;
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
