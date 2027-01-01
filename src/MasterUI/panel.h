/* State of the on-screen windows: the loot filter (/lootfilter) and the command list (F6). */
typedef unsigned short wc;
typedef struct { void *hwnd; u32 message; u32 pad; u64 wParam; long long lParam; u32 time; int ptx, pty, extra; } MSG;
#include "shapes.h"
#define PN_NR 1200
#define PN_NZ 260
#define PN_NB 3
struct pnl {
    int open, cmds;                                   /* a window is open; it is the command list, not the filter */
    int frames, rect_ok, swallow, drag, gx, gy, ox, oy, ox0, oy0, mx, my;
    float rx, ry, rw, rh, s;
    int view, slot, dd;                               /* filter page; item type of the Advanced page; what is dropped down */
    int sfocus, vfocus, vsave, slen; char stext[32];         /* the search box has the keyboard; rule (+1) whose value is being typed; the search text */
    int sc_list, sc_dd, sc_rule, sc_other, sc_cmd;    /* first row shown of each list */
    int copy, copy_t;                                 /* "Copy to all heroes": 1 waits for the second click, 2 done; since which frame */
    int cgrp, crun, crun_t, cask;                     /* command list: the page, the row last run + 1, when, and whether it waits for the second click */
    int nz; struct { float x, y, w, h; int id, arg; } z[PN_NZ];                     /* what can be clicked in the last frame */
    int nb; struct { float x, y, w, h, ty, th; int *pos, max; } bar[PN_NB];         /* lists that scroll: the area the wheel works in, and the bar */
    int pln; unsigned short pl[LI_N + 200];           /* rows of the list being drawn */
    int lxvis, lxn, lxprev, nr; struct lrect rr[PN_NR];
};
