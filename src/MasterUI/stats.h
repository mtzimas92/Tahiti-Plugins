/* "Must have" stats: reads an item's affix list and checks it against the stats the player ticked for its slot. */
#pragma pack(push, 1)
struct afe { u64 ref; u8 fam, sub; };
#pragma pack(pop)
#define SN_LEN 40
/* Omega-only affix not in the generated table (TripleBoost, family index 189 = first extra stat) */
static const struct { u64 ref; u8 fam, sub; } xaff[] = { { 5989767737592715156ull, 189, 0 } };
#define xaff_n ((u32)(sizeof xaff / sizeof xaff[0]))
/* entity+0x7f8 is the item's rarity ref and +0x808 a list of affixes (32 bytes each, the affix at +8, its prototype ref at +8 in that).
   Returns 1 if the item lacks what was asked for. Anything unexpected returns 0, so an item is never hidden by mistake. */
static int stats_fail(const u8 *e, u64 rarity, int all, u32 attrmask, const u32 *need, u32 *cnt, int phase) {
    cnt[0]++;
    if (*(const u64 *)(e + 0x7f8) != rarity) { cnt[1]++; return 0; }
    u64 b = *(const u64 *)(e + 0x808), en = *(const u64 *)(e + 0x810);
    if (b < 0x10000 || (b & 7) || en <= b || en - b > 0x20 * 24 || ((en - b) & 0x1f)) { cnt[2]++; return 0; }
    u32 have[8] = { 0, 0, 0, 0, 0, 0, 0, 0 }, sub = 0, nm = 0, fmA = 0, fmB = 0;
    for (u64 i = 0; i < (en - b) / 0x20; i++) {
        u64 ap = *(const u64 *)(b + i * 0x20 + 8);
        if (ap < 0x10000 || (ap & 7) || ap >= 0x00007FF000000000ull) continue;
        u64 ref = *(const u64 *)(ap + 8);
        u32 lo = 0, hi = aff_n;
        while (lo < hi) { u32 m = (lo + hi) / 2; if (aff_tab[m].ref < ref) lo = m + 1; else hi = m; }
        u8 fam, fsub;
        if (lo < aff_n && aff_tab[lo].ref == ref) { fam = aff_tab[lo].fam; fsub = aff_tab[lo].sub; }
        else { u32 q = 0; while (q < xaff_n && xaff[q].ref != ref) q++; if (q >= xaff_n) continue; fam = xaff[q].fam; fsub = xaff[q].sub; }
        if (nm < 4) fmA |= (u32)fam << (8 * nm); else if (nm < 8) fmB |= (u32)fam << (8 * (nm - 4));
        nm++;
        have[fam >> 5] |= 1u << (fam & 31);
        if (fam == attr_fam && fsub) sub |= 1u << (fsub - 1);
    }
    cnt[6] = (u32)((en - b) / 0x20); cnt[7] = nm | (sub << 8);
    if (!nm) cnt[3]++;
    int anyneed = 0, anyok = 0, allok = 1;
    for (int j = 0; j < 256; j++) {
        if (!(need[j >> 5] & (1u << (j & 31)))) continue;
        anyneed = 1;
        int ok = (have[j >> 5] >> (j & 31)) & 1;
        if (ok && j == attr_fam && attrmask && !(sub & attrmask)) ok = 0;
        if (ok) anyok = 1; else allok = 0;
    }
    if (!anyneed) return 0;
    int r = all ? !allok : !anyok; cnt[4 + r]++;
    { u32 *q = cnt + 9 + (cnt[8] & 7) * 8; cnt[8]++; q[0] = (u32)phase; q[1] = (u32)((en - b) / 0x20); q[2] = nm; q[3] = sub; q[4] = (u32)r; q[5] = fmA; q[6] = fmB; }
    return r;
}
