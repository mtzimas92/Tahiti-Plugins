/* The stat rules of the Advanced page: which stats a drop has, their rolled values, and what the rules say about it. */
/* "Jean Grey" in "Cyclops, Jean Grey, Storm" */
static int hero_in(const char *list, const char *name) {
    for (const char *p = list; *p;) { const char *n = name; while (*n && *p == *n) p++, n++; if (!*n && (!*p || *p == ',')) return 1; while (*p && *p != ',') p++; while (*p == ',' || *p == ' ') p++; }
    return 0;
}
static u64 aff_mask(u64 ref) {
    u32 lo = 0, hi = sizeof aff_map / sizeof aff_map[0];
    while (lo < hi) { u32 m = (lo + hi) / 2; if (aff_map[m].ref < ref) lo = m + 1; else hi = m; }
    return lo < sizeof aff_map / sizeof aff_map[0] && aff_map[lo].ref == ref ? aff_map[lo].mask : 0;
}
#define PTR_OK(p) ((u64)(p) >= 0x10000 && !((u64)(p) & 7) && (u64)(p) < 0x7FF000000000ull)
/* the rolled value of an affix as the tooltip shows it; 0 if it has none */
static int aff_value(const u8 *proto, u8 *props, float *out) {
    const u8 *list = *(u8 *const *)(proto + 0x78); if (!PTR_OK(list) || !PTR_OK(props)) return 0;
    u8 **b = *(u8 ***)list, **e = *(u8 ***)(list + 8); if (!PTR_OK(b) || e <= b || e - b > 64 || !PTR_OK(*b)) return 0;
    u64 buf = 0, *v = get_prop(props, &buf, *(const u64 *)(*b + 0x58)); if (!v) return 0;
    union { u32 i; float f; } u; u.i = (u32)*v;
    if (*v > 0xFFFFFFFFull) { long long n = (long long)*v; if (n > -1000000 && n < 0) { *out = (float)n; return 1; } return 0; }
    if (u.i <= 0x20000000) { *out = (float)u.i; return 1; }          /* a whole number; anything larger is the bits of a fraction */
    float f = u.f; if (!(f > -1e7f && f < 1e7f)) return 0;
    *out = f < 3.0f && f > -3.0f ? f * 100.0f : f; return 1;           /* 0.06 is shown as 6% */
}
/* entity+0x7f8 is the item's rarity and +0x808 its list of affixes (32 bytes each, the affix's prototype at +8); entity+0x860 is a sorted tree with the
   rolled properties of every affix (left, parent, right; +0x19 the end mark; +0x20 the prototype, +0x30 the properties).
   Anything unexpected counts as "show", so an item is never hidden by mistake. */
static int stats_hide(u8 *e, u64 rarity, int slot) {
    if (*(const u64 *)(e + 0x7f8) != rarity) return 0;
    u64 b = *(const u64 *)(e + 0x808), en = *(const u64 *)(e + 0x810), have = 0, valued = 0; float val[64];
    if (!PTR_OK(b) || en <= b || en - b > 0x20 * 32 || ((en - b) & 0x1f)) return 0;
    for (u64 p = b; p < en; p += 0x20) { const u8 *ap = *(u8 *const *)(p + 8); if (PTR_OK(ap)) have |= aff_mask(*(const u64 *)(ap + 8)); }
    int need = 0; for (int i = 0; i < st.nrule[slot]; i++) if (st.rule[slot][i].op && st.rule[slot][i].val) need = 1;
    u8 *head = *(u8 **)(e + 0x860);
    if (need && PTR_OK(head)) {
        for (int i = 0; i < 64; i++) val[i] = 0;
        u8 *stack[48]; int n = 0, seen = 0; u8 *c = *(u8 **)(head + 8);
        while (seen < 64) {
            while (PTR_OK(c) && c != head && !c[0x19] && n < 48) { stack[n++] = c; c = *(u8 **)c; }
            if (!n) break;
            c = stack[--n]; seen++;
            const u8 *ap = *(u8 *const *)(c + 0x20); float v;
            if (PTR_OK(ap)) { u64 m = aff_mask(*(const u64 *)(ap + 8)); if (m && aff_value(ap, *(u8 **)(c + 0x30), &v)) { valued |= m; for (int i = 0; i < 64; i++) if (m >> i & 1) val[i] += v; } }
            c = *(u8 **)(c + 0x10);
        }
    }
    int open = 0, ok = 1;                                            /* the SHOW rules: groups joined by OR, every group must be met */
    for (int i = 0; i < st.nrule[slot]; i++) {
        struct rule *r = &st.rule[slot][i]; int has = have >> r->stat & 1, sure = 1;
        if (has && r->op && r->val) { if (!(valued >> r->stat & 1)) sure = 0; else has = r->op == OP_MORE ? val[r->stat] > (float)r->val : val[r->stat] < (float)r->val; }
        if (r->hide) { if (has && sure) return 1; continue; }
        if (!r->or_ || !open) { if (!ok) return 1; ok = 0; }
        open = 1; if (has) ok = 1;
    }
    return !ok;
}
