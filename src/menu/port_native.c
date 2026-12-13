#include "common.h"
#include "menu/port_screen.h"
#include "menu/port_native.h"
#include "../../port/src/gs/game_profile.h"

#ifdef PORT
#include <stdlib.h>
/*
 * PC only: the look of the port's own menus (include/menu/port_native.h). Letters are the online screens' TrueType
 * lines, drawn filled without their outline; sizes are in the page's 512 x 448 units.
 */
extern int Port_NetSession(void);
extern int PortTbo_TextIdLiteral(const char *text, int kind);
extern int PortTbo_TextInfo(int id, int what);
extern float Port_MenuTextNarrow(void);
extern f32 sinf(f32 x);

s32 Nui_Enabled(void) {
    extern int Port_NativeMainMenu(void); /* port/src/gs/hd_models.c: the setting (host code: getenv's text is not
                                             reachable from here, only whether it is set) */
    if (getenv("BT4_RENDER_TEST") != NULL || Port_NetSession()) {
        return 0;
    }
    return Port_NativeMainMenu();
}

s32 Nui_Lang(void) { /* (the disc profile: 0 Spanish, 1 English, 2 Portuguese) */
    s32 l = Port_GameProfileLanguage();
    return l == 0 ? 1 : l == 2 ? 2 : 0;
}

/* Capitals of UTF-8 text: a..z and the accented letters of Latin-1 (U+00E0..U+00FE but the sign of division). */
void Nui_Upper(char *dst, const char *src, s32 size) {
    s32 n = 0;
    while (*src && n < size - 1) {
        u8 c = (u8)*src++;
        if (c >= 'a' && c <= 'z') c -= 0x20;
        else if (c == 0xC3 && n < size - 2 && (u8)*src >= 0xA0 && (u8)*src <= 0xBE && (u8)*src != 0xB7) {
            dst[n++] = (char)c; c = (u8)*src++ - 0x20;
        }
        dst[n++] = (char)c;
    }
    dst[n] = 0;
}

/* A line of letters, filled flat (no outline), its pen at x, its baseline at `base`, capitals `cap` units high,
   squeezed to `width` when wider (0: no limit); align 0 left, 2 right. Returns its width. */
f32 Nui_Text(const char *str, f32 x, f32 base, f32 cap, f32 width, s32 align, u32 color, s32 alpha) {
    s32 id = str[0] ? PortTbo_TextIdLiteral(str, 0) : -1;
    f32 fit = 1.0f, w;
    if (id < 0) return 0.0f;
    w = (f32)PortTbo_TextInfo(id, 0) / 1000.0f * cap * PS_UNIT_X * Port_MenuTextNarrow();
    if (width > 0.0f && w > width) { fit = width / w; w = width; }
    if (align == 2) x -= w;
    Ps_Line(id, x, base, cap, fit, color, color, color, 1, alpha);
    return w;
}

f32 Nui_X0(void) {
    f32 left = Ps_Left();
    return left + (512.0f - 2.0f * left) * 0.075f;
}

f32 Nui_Right(void) {
    return 512.0f - Ps_Left();
}

/* The ground: near black, a warm glow on the right that breathes. */
void Nui_Ground(s32 frames) {
    f32 right = Nui_Right(), t = 0.9f + 0.1f * sinf((f32)frames * 0.02f);
    u32 bg = Ps_Rgba(8, 8, 12, 0x80);
    Ps_ScreenQuad(0.0f, 0.0f, 512.0f, 0.0f, 0.0f, 448.0f, 512.0f, 448.0f, bg, bg, bg, bg);
    Ps_Disc(right - 150.0f, 210.0f, 250.0f * t, Ps_Rgba(0x46, 0x2A, 0x10, 0x80), Ps_Rgba(8, 8, 12, 0x00));
    Ps_Disc(right - 150.0f, 210.0f, 120.0f * t, Ps_Rgba(0x5A, 0x34, 0x12, 0x50), Ps_Rgba(0x46, 0x2A, 0x10, 0x00));
}

/* "BT4" in the accent, the screen's title under it, and where it was reached from after a slash (crumb, or NULL). */
void Nui_Heading(const char *title, const char *crumb) {
    char upper[96];
    f32 x0 = Nui_X0(), w;
    Nui_Text("BT4", x0, 46.0f, 11.0f, 0.0f, 0, NUI_ACCENT, 0x80);
    Nui_Upper(upper, title, sizeof(upper));
    w = Nui_Text(upper, x0, 62.0f, 7.0f, 0.0f, 0, Ps_Rgba(0xB0, 0xB0, 0xBC, 0x80), 0x80);
    if (crumb != NULL && crumb[0]) {
        Nui_Text("/", x0 + w + 6.0f, 62.0f, 7.0f, 0.0f, 0, Ps_Rgba(0x6A, 0x6A, 0x76, 0x80), 0x80);
        Nui_Upper(upper, crumb, sizeof(upper));
        Nui_Text(upper, x0 + w + 16.0f, 62.0f, 7.0f, 0.0f, 0, NUI_ACCENT, 0x80);
    }
}

f32 Nui_SelStart(s32 cur) {
    return NUI_TOP + NUI_ROW * (f32)cur;
}

/* Each row's top added up from the ones above (a grey one NUI_ROW high, the chosen one NUI_SEL): the chosen one
   large and white after an accent line, the others grey. */
void Nui_List(const char *const *labels, s32 count, s32 cur, u32 dim, f32 *selY, s32 frames, f32 slide, s32 alpha) {
    char upper[96];
    f32 x0 = Nui_X0(), rowTop = NUI_TOP, y;
    s32 i;
    *selY += (Nui_SelStart(cur) - *selY) * 0.4f;
    for (i = 0; i < count; i++) {
        f32 rowIn = frames < 30 ? ((f32)frames - (f32)i * 1.5f) / 14.0f : 1.0f;
        s32 a = rowIn <= 0.0f ? 0 : rowIn >= 1.0f ? alpha : (s32)((f32)alpha * rowIn);
        s32 off = (dim >> i) & 1;
        Nui_Upper(upper, labels[i], sizeof(upper));
        if (i == cur) {
            y = *selY + 24.0f;
            Ps_Rect(x0 + slide, y - 10.0f, x0 + slide + 16.0f, y - 8.5f, NUI_ACCENT, NUI_ACCENT);
            Nui_Text(upper, x0 + 26.0f + slide, y, 19.0f, 300.0f, 0, off ? Ps_Rgba(0x70, 0x70, 0x7A, 0x80) : Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), a);
            rowTop += NUI_SEL;
        } else {
            y = rowTop + 16.0f;
            Nui_Text(upper, x0 + 26.0f + slide, y, 10.5f, 300.0f, 0, off ? Ps_Rgba(0x48, 0x48, 0x52, 0x80) : Ps_Rgba(0x8E, 0x8E, 0x9A, 0x80), a);
            rowTop += NUI_ROW;
        }
    }
}

/* The line about the choice at the foot, the prompts bottom right (back NULL: no back prompt). */
void Nui_Foot(const char *line, const char *confirm, const char *back) {
    char upper[96];
    f32 x0 = Nui_X0(), right = Nui_Right(), bx = right - 22.0f, w;
    u32 grey = Ps_Rgba(0xC8, 0xC8, 0xD2, 0x80);
    Ps_Rect(x0, 382.0f, x0 + 28.0f, 383.2f, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x30), Ps_Rgba(0xFF, 0xFF, 0xFF, 0x30));
    if (line != NULL) Nui_Text(line, x0, 405.0f, 9.5f, right - x0 - 200.0f, 0, Ps_Rgba(0xB9, 0xB9, 0xC4, 0x80), 0x80);
    if (back != NULL) {
        Nui_Upper(upper, back, sizeof(upper));
        w = Nui_Text(upper, bx, 422.0f, 8.0f, 0.0f, 2, grey, 0x80);
        Ps_Button(2, bx - w - 12.0f, 417.5f, 18.0f);
        bx -= w + 38.0f;
    }
    if (confirm != NULL) {
        Nui_Upper(upper, confirm, sizeof(upper));
        w = Nui_Text(upper, bx, 422.0f, 8.0f, 0.0f, 2, grey, 0x80);
        Ps_Button(0, bx - w - 12.0f, 417.5f, 18.0f);
    }
}
#endif
