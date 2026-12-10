#ifndef MENU_PORT_NATIVE_H
#define MENU_PORT_NATIVE_H
#ifdef PORT
/*
 * PC only: the look of the port's own menus (src/menu/port_native.c), drawn with the kit of menu/port_screen.h:
 * the "minimal" style Jose chose for the main menu (dark ground, warm glow, a column of condensed capitals, the line
 * about the choice at the foot, the prompts bottom right). The main menu (menu_a.c) and the duel menu (menu_g_b.c)
 * use it. Optional: Nui_Enabled() (the PC setting "native_main_menu", BT3_NATIVE_MENU), never in an online session.
 */
#include "common.h"

#define NUI_ACCENT Ps_Rgba(0xFF, 0x8A, 0x1F, 0x80)
#define NUI_TOP 84.0f  /* the list's first row */
#define NUI_ROW 23.0f  /* a grey row's height */
#define NUI_SEL 32.0f  /* the chosen one's */

s32 Nui_Enabled(void);
s32 Nui_Lang(void); /* the game's language: 0 English, 1 Spanish, 2 Portuguese (the tables' order) */
void Nui_Upper(char *dst, const char *src, s32 size);
f32 Nui_Text(const char *str, f32 x, f32 base, f32 cap, f32 width, s32 align, u32 color, s32 alpha);
f32 Nui_X0(void);    /* the list's left edge on the page */
f32 Nui_Right(void); /* the page's right edge */
void Nui_Ground(s32 frames);
void Nui_Heading(const char *title, const char *crumb);
/* The list: labels[count], the row `cur` chosen; *selY eases to it (start it at Nui_SelStart(cur)). A row whose bit
   is set in `dim` is drawn darker (it cannot be chosen now). `alpha` scales everything (0x80 as it is). */
f32 Nui_SelStart(s32 cur);
void Nui_List(const char *const *labels, s32 count, s32 cur, u32 dim, f32 *selY, s32 frames, f32 slide, s32 alpha);
void Nui_Foot(const char *line, const char *confirm, const char *back);
#endif
#endif
