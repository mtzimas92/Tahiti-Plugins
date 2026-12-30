/* State of the on-screen /lootfilter panel. */
typedef unsigned short wc;
typedef struct { const wc *data; int num, max; } FStr;
typedef struct { void *hwnd; u32 message; u32 pad; u64 wParam; long long lParam; u32 time; int ptx, pty, extra; } MSG;
#define PN_NC 1024
#include "shapes.h"
#define PN_NR 1200
struct pnl {
    int open, frames, assets_tried, rect_ok, swallow, drag, gx, gy, ox, oy, ox0, oy0, mx, my, loglen, logged;
    int dcw, dch, dn;   /* click diagnostics: canvas size, number of clicks logged */
    u8 *font, *tex;
    float rx, ry, rw, rh, s;
    struct { u8 *cls; int kind; } cache[PN_NC]; int ncls;
    int view, scat, spage;
    int crun, crun_t, cask;                           /* "Click to run": the row last pressed + 1, when, and whether it still waits for the second click */
    int cgrp, chov;                                   /* "Commands" page: the list shown, and the row under the mouse */
    int ogrp;                                         /* "Other" page: the group shown (it shares the search box, page and list of the pick page) */
    int ptype, ppage, sfocus, slen, pln; char stext[32]; unsigned short pl[512];   /* pick page: item type, page, search box, the filtered list */
    int lxvis, lxn, lxprev, nr; struct lrect rr[PN_NR];
    char log[2048];
};
