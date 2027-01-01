/* Omega stats the generated tables lack. Slot lists get Bonus Spirit, Cost Reduction and Triple Boost (the Omega-only affix pool of Omega armor). */
#define X_BASE_STATS 189
static const char xstat_names[][40] = { "TripleBoost" };
#define X_NSTATS (X_BASE_STATS + (int)(sizeof xstat_names / sizeof xstat_names[0]))
static const u8 xcat_add[] = { 21, 58, 189 };    /* BonusSpirit, CostReduction, TripleBoost, for the five gear slots */
static const char *xname(int j) { return j < X_BASE_STATS ? stat_names[j] : xstat_names[j - X_BASE_STATS]; }
#include "stat_labels.h"
static const char *xlabel(int j) { return j >= 0 && j < X_NSTATS ? stat_labels[j] : ""; }    /* what the player sees; xname() is what the settings files hold */
static int xcat_n(int c) { int n = cat_n[c], k = 0; if (c < 5) { for (int a = 0; a < 3; a++) { int has = 0; for (int i = 0; i < n; i++) if (cat_list[c][i] == xcat_add[a]) has = 1; if (!has) k++; } } return n + k; }
static int xcat_at(int c, int i) {
    int n = cat_n[c]; if (i < n) return cat_list[c][i];
    if (c >= 5) return -1;
    int k = i - n;
    for (int a = 0; a < 3; a++) { int has = 0; for (int q = 0; q < n; q++) if (cat_list[c][q] == xcat_add[a]) has = 1; if (!has) { if (!k) return xcat_add[a]; k--; } }
    return -1;
}
