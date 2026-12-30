/* The shapes the /lootfilter panel is made of: panel.c lists them, dps.c draws them in the game's Flash movie. */
#ifndef LX_SHAPES_H
#define LX_SHAPES_H
enum { LK_RECT, LK_CUT /* all corners cut by c */, LK_CUTTOP /* top corners cut */, LK_TAB /* right side slanted by c */, LK_LINE /* to x+w, y+h; c thick */, LK_HEX /* honeycomb, radius c */,
       LK_STATIC = 16 /* frame and header: a layer of its own under the rest */ };
struct lrect { float x, y, w, h; u32 col; int alpha, kind; float c; };
#endif
