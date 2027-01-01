#pragma once
// Letters the game's own bitmap fonts do not have (Russian, Chinese, Korean, Japanese and so on), taken from the fonts of Windows.
#ifdef __cplusplus
extern "C" {
#endif
struct uni_rect { short x, y, w, h; float alpha; };
struct uni_glyph { int advance, count; const struct uni_rect* rects; };
int uni_need(const unsigned short* text);                                  /* 1: the text has a letter outside the Latin alphabet */
int uni_get(unsigned short letter, int size, struct uni_glyph* out);       /* a letter as plain rectangles; 0 when it cannot be made */
#ifdef __cplusplus
}
#endif
