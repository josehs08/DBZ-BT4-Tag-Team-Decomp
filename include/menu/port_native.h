#ifndef MENU_PORT_NATIVE_H
#define MENU_PORT_NATIVE_H
#ifdef PORT
/*
 * PC only: the look of the port's own menus (src/menu/port_native.c), drawn with the kit of menu/port_screen.h:
 * the "manga" style Jose chose (paper, ink and screen tone, red accents: a column of rows on the left, the chosen one
 * a black box, a panel on the right with the picture in ink, a speech balloon at the foot). The main menu (menu_a.c) and the duel menu (menu_g_b.c)
 * use it. Optional: Nui_Enabled() (the PC setting "native_main_menu", BT3_NATIVE_MENU), never in an online session.
 */
#include "common.h"

#define NUI_PAPER Ps_Rgba(0xF3, 0xEF, 0xE6, 0x80)
#define NUI_INK Ps_Rgba(0x11, 0x11, 0x11, 0x80)
#define NUI_RED Ps_Rgba(0xD4, 0x14, 0x1C, 0x80)
#define NUI_ACCENT NUI_RED
#define NUI_TOP 95.0f  /* the list's first row */
#define NUI_ROW 22.5f  /* a plain row's height */
#define NUI_SEL 40.0f  /* the chosen one's (its box and the red shadow under it) */

s32 Nui_Enabled(void);
s32 Nui_Lang(void); /* the game's language: 0 English, 1 Spanish, 2 Portuguese (the tables' order) */
void Nui_Upper(char *dst, const char *src, s32 size);
f32 Nui_Text(const char *str, f32 x, f32 base, f32 cap, f32 width, s32 align, u32 color, s32 alpha);
f32 Nui_X0(void);    /* the list's left edge on the page */
f32 Nui_Right(void); /* the page's right edge */
f32 Nui_ColW(void);  /* the left column's width (wider on a wide window) */
void Nui_Ground(s32 frames);
f32 Nui_Shout(const char *str, f32 x, f32 base, f32 cap, f32 width, s32 align, u32 color, s32 alpha); /* display face; align 1 centred */
void Nui_Box(f32 x0, f32 y0, f32 x1, f32 y1, f32 edge, u32 ink, u32 fill);
void Nui_Tone(f32 x0, f32 y0, f32 x1, f32 y1, u32 tint, s32 alpha);
/* The panel on the right with picture `pic` (a TBO picture number, size width << 16 | height, 0: none) and a caption. */
void Nui_Panel(s32 pic, s32 size, const char *caption, f32 t, s32 alpha);
void Nui_Heading(const char *title, const char *crumb);
/* The list: labels[count], the row `cur` chosen; *selY eases to it (start it at Nui_SelStart(cur)). A row whose bit
   is set in `dim` is drawn darker (it cannot be chosen now). `alpha` scales everything (0x80 as it is). */
f32 Nui_SelStart(s32 cur);
void Nui_List(const char *const *labels, s32 count, s32 cur, u32 dim, f32 *selY, s32 frames, f32 slide, s32 alpha);
void Nui_Foot(const char *line, const char *confirm, const char *back);
#endif
#endif
