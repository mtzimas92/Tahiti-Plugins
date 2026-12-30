/* Feature switches kept in the game program itself (the master patcher sets them).
   A set bit means that feature is OFF, so an unpatched word (all zero) is everything on. */
#ifndef MHO_FEAT_H
#define MHO_FEAT_H
#define F_UI   1u   /* 4K UI scale */
#define F_MOV  2u   /* movable panels (/ui unlock) */
#define F_DPS  4u   /* DPS meter */
#define F_LOOT 16u  /* loot filter */
#define F_CUR  32u  /* bigger mouse cursor: follows the UI scale, or the size set with /cursor */
extern volatile unsigned MHO_OFF;
#ifndef FOFF                 /* a test build may fix the switches instead */
#define FOFF(b) ((MHO_OFF & (b)) != 0)
#endif
#endif
