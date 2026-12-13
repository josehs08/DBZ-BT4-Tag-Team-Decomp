#include "common.h"
#include "menu/port_screen.h"
#include "menu/port_native.h"
#include "menu/tbo_art.h"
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
extern f32 cosf(f32 x);

s32 Nui_Enabled(void) {
    extern int Port_NativeMainMenu(void); /* port/src/gs/hd_models.c: the setting (host code: getenv's text is not
                                             reachable from here, only whether it is set) */
    if (getenv("BT4_RENDER_TEST") != NULL) {
        return 0;
    }
    if (Port_NetSession()) {
        /* online: on for both, whatever each player's setting (the character select's moves and its live model
           change what the game does with the same buttons; the two copies must do the same, and a copy without
           them is not let in: NET_VERSION, port/src/gs/net.c) */
        return 1;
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

/* (These screens' page is already 4:3 in the middle of the window (Ps_PageSet), so their letters keep their shape
   as they are: Ps_Line's narrowing for the stretched online pages is undone here, or at 16:9 they came out at 3/4 of
   their width.) */
/* A line of letters, filled flat (no outline), its pen at x, its baseline at `base`, capitals `cap` units high,
   squeezed to `width` when wider (0: no limit); align 0 left, 2 right. Returns its width. */
f32 Nui_Text(const char *str, f32 x, f32 base, f32 cap, f32 width, s32 align, u32 color, s32 alpha) {
    s32 id = str[0] ? PortTbo_TextIdLiteral(str, 0) : -1;
    f32 fit = 1.0f, w;
    if (id < 0) return 0.0f;
    w = (f32)PortTbo_TextInfo(id, 0) / 1000.0f * cap * PS_UNIT_X;
    if (width > 0.0f && w > width) { fit = width / w; w = width; }
    if (align == 2) x -= w;
    Ps_Line(id, x, base, cap, fit / Port_MenuTextNarrow(), color, color, color, 1, alpha);
    return w;
}

f32 Nui_X0(void) {
    return Ps_Left() + 20.0f;
}

f32 Nui_Right(void) {
    return 512.0f - Ps_Left();
}

/* The left column's width (list, heading, balloon): 215 units on a 4:3 window, wider on a wider one so that the
   panel does not take two thirds of a 16:9 screen. */
f32 Nui_ColW(void) {
    return 215.0f - Ps_Left() * 0.4f;
}

/* A line in the display face (Bangers, fonts.tsv use 8; kind 3 of gs/tbo_text.c), as Nui_Text. */
f32 Nui_Shout(const char *str, f32 x, f32 base, f32 cap, f32 width, s32 align, u32 color, s32 alpha) {
    s32 id = str[0] ? PortTbo_TextIdLiteral(str, 5) /* (the display face, gs/tbo_text.c) */ : -1;
    f32 fit = 1.0f, w;
    if (id < 0) return Nui_Text(str, x, base, cap, width, align, color, alpha); /* (no display face: the menu's) */
    w = (f32)PortTbo_TextInfo(id, 0) / 1000.0f * cap * PS_UNIT_X;
    if (width > 0.0f && w > width) { fit = width / w; w = width; }
    if (align == 2) x -= w;
    else if (align == 1) x -= w * 0.5f;
    Ps_Line(id, x, base, cap, fit / Port_MenuTextNarrow(), color, color, color, 1, alpha);
    return w;
}

/* A box with a frame `edge` thick (ink), its inside `fill`. */
void Nui_Box(f32 x0, f32 y0, f32 x1, f32 y1, f32 edge, u32 ink, u32 fill) {
    Ps_Rect(x0, y0, x1, y1, ink, ink);
    if (fill != ink) Ps_Rect(x0 + edge * PS_UNIT_X, y0 + edge, x1 - edge * PS_UNIT_X, y1 - edge, fill, fill);
}

/* The screen tone (a sheet of dots, gs_draw.c's TBO_MANGA_TONE) over a box, at the same size everywhere. */
#define NUI_TONE_UNITS 128.0f /* the page units one sheet covers */
void Nui_Tone(f32 x0, f32 y0, f32 x1, f32 y1, u32 tint, s32 alpha) {
    f32 x, y;
    for (y = y0; y < y1; y += NUI_TONE_UNITS) {
        for (x = x0; x < x1; x += NUI_TONE_UNITS * PS_UNIT_X) {
            f32 xe = x + NUI_TONE_UNITS * PS_UNIT_X, ye = y + NUI_TONE_UNITS;
            f32 u1 = 1.0f, v1 = 1.0f;
            if (xe > x1) { u1 = (x1 - x) / (NUI_TONE_UNITS * PS_UNIT_X); xe = x1; }
            if (ye > y1) { v1 = (y1 - y) / NUI_TONE_UNITS; ye = y1; }
            Ps_Sprite(TBO_MANGA_TONE, x, y, xe, ye, 0.0f, 0.0f, u1, v1, tint, alpha);
        }
    }
}

/* A straight ink line through (cx, cy) at `deg` degrees, `thick` units, kept inside the box. */
static void Nui_Streak(f32 cx, f32 cy, f32 deg, f32 thick, f32 x0, f32 y0, f32 x1, f32 y1, u32 ink) {
    f32 a = deg * 0.017453293f, dx = cosf(a) * PS_UNIT_X, dy = sinf(a), t0 = -10000.0f, t1 = 10000.0f, nx, ny;
    f32 p[4] = {-dx, dx, -dy, dy}, q[4] = {cx - x0, x1 - cx, cy - y0, y1 - cy};
    s32 k;
    for (k = 0; k < 4; k++) { /* (Liang-Barsky) */
        if (p[k] == 0.0f) { if (q[k] < 0.0f) return; continue; }
        if (p[k] < 0.0f) { f32 r = q[k] / p[k]; if (r > t0) t0 = r; }
        else { f32 r = q[k] / p[k]; if (r < t1) t1 = r; }
    }
    if (t0 >= t1) return;
    nx = -dy * thick * 0.5f * PS_UNIT_X;
    ny = dx / PS_UNIT_X * thick * 0.5f;
    Ps_Quad(cx + dx * t0 + nx, cy + dy * t0 + ny, cx + dx * t1 + nx, cy + dy * t1 + ny,
            cx + dx * t0 - nx, cy + dy * t0 - ny, cx + dx * t1 - nx, cy + dy * t1 - ny, ink, ink, ink, ink);
}

/* The paper. */
void Nui_Ground(s32 frames) {
    u32 paper = NUI_PAPER;
    (void)frames;
    Ps_ScreenQuad(0.0f, 0.0f, 512.0f, 0.0f, 0.0f, 448.0f, 512.0f, 448.0f, paper, paper, paper, paper);
}

/* The panel on the right: ink frame, screen tone, speed lines, the picture (renders/main_<n>.png, drawn in ink by
   gs_draw.c) cut at the frame, and a red caption box at its top right (NULL: none). t (0..1) brings the picture in. */
void Nui_Panel(s32 pic, s32 size, const char *caption, f32 t, s32 alpha) {
    f32 x0 = Nui_X0() + Nui_ColW() + 15.0f, y0 = 14.0f, x1 = Nui_Right() - 14.0f, y1 = 434.0f, e = 3.0f;
    f32 ix0 = x0 + e * PS_UNIT_X, iy0 = y0 + e, ix1 = x1 - e * PS_UNIT_X, iy1 = y1 - e, cx = (ix0 + ix1) * 0.5f;
    u32 ink = NUI_INK;
    Nui_Box(x0, y0, x1, y1, e, ink, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80));
    Nui_Tone(ix0, iy0, ix1, iy1, PS_PLAIN, 28);
    Nui_Streak(cx, (iy0 + iy1) * 0.5f + 10.0f, -58.0f, 3.0f, ix0, iy0, ix1, iy1, ink);
    Nui_Streak(cx - 30.0f, (iy0 + iy1) * 0.5f - 30.0f, -50.0f, 1.5f, ix0, iy0, ix1, iy1, ink);
    Nui_Streak(cx + 40.0f, (iy0 + iy1) * 0.5f + 50.0f, -66.0f, 1.0f, ix0, iy0, ix1, iy1, ink);
    if (size != 0) {
        f32 pw = (f32)((u32)size >> 16), ph = (f32)(size & 0xFFFF), h = 410.0f, w, ax0, ay0, ax1, ay1;
        f32 u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
        w = h * pw / ph * PS_UNIT_X;
        if (w > (ix1 - ix0) * 1.1f) { h *= (ix1 - ix0) * 1.1f / w; w = (ix1 - ix0) * 1.1f; }
        if (w < (ix1 - ix0) * 0.62f) { /* a narrow figure in a wide panel: bigger, its feet cut at the frame */
            f32 k = (ix1 - ix0) * 0.62f / w;
            if (k > 1.45f) k = 1.45f;
            w *= k; h *= k;
        }
        ax0 = cx - w * 0.5f + (1.0f - t) * 20.0f; ax1 = ax0 + w;
        ay0 = h > 410.0f ? iy0 + 12.0f : iy1 + 5.0f - h; ay1 = ay0 + h;
        if (ax0 < ix0) { u0 = (ix0 - ax0) / w; ax0 = ix0; }
        if (ax1 > ix1) { u1 = 1.0f - (ax1 - ix1) / w; ax1 = ix1; }
        if (ay0 < iy0) { v0 = (iy0 - ay0) / h; ay0 = iy0; }
        if (ay1 > iy1) { v1 = 1.0f - (ay1 - iy1) / h; ay1 = iy1; }
        Ps_Sprite(pic, ax0, ay0, ax1, ay1, u0, v0, u1, v1, PS_PLAIN, (s32)((f32)alpha * t));
    }
    if (caption != NULL && caption[0]) {
        f32 cap = 12.0f, w = Nui_Shout(caption, -9999.0f, -9999.0f, cap, 0.0f, 0, NUI_PAPER, 0); /* (measured) */
        f32 bx1 = ix1 - 9.0f, by0 = iy0 + 9.0f, bx0 = bx1 - w - 14.0f * PS_UNIT_X;
        Ps_Rect(bx0, by0, bx1, by0 + cap + 12.0f, NUI_RED, NUI_RED);
        Nui_Shout(caption, bx0 + 7.0f * PS_UNIT_X, by0 + 6.0f + cap, cap, 0.0f, 0, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), alpha);
    }
}

/* "TENKAICHI 4" in the display face, the screen's title under it, and where it was reached from after a slash. */
void Nui_Heading(const char *title, const char *crumb) {
    char upper[96];
    f32 x0 = Nui_X0(), w;
    Nui_Shout("TENKAICHI 4", x0, 44.0f, 23.0f, Nui_ColW() - 50.0f, 0, NUI_INK, 0x80);
    Nui_Upper(upper, title, sizeof(upper));
    w = Nui_Text(upper, x0, 60.0f, 6.5f, 0.0f, 0, NUI_INK, 0x80);
    if (crumb != NULL && crumb[0]) {
        Nui_Text("/", x0 + w + 4.0f, 60.0f, 6.5f, 0.0f, 0, NUI_RED, 0x80);
        Nui_Upper(upper, crumb, sizeof(upper));
        Nui_Text(upper, x0 + w + 11.0f, 60.0f, 6.5f, 0.0f, 0, NUI_RED, 0x80);
    }
}

f32 Nui_SelStart(s32 cur) {
    return NUI_TOP + NUI_ROW * (f32)cur;
}

/* The list: the chosen row a black box with a red offset shadow and white display letters, the others bold ink on
   the paper with a rule under each. Rows' tops are added up (a plain one NUI_ROW high, the chosen one NUI_SEL). */
void Nui_List(const char *const *labels, s32 count, s32 cur, u32 dim, f32 *selY, s32 frames, f32 slide, s32 alpha) {
    char upper[96];
    f32 x0 = Nui_X0() + slide, x1 = Nui_X0() + Nui_ColW() + slide, rowTop = NUI_TOP, y;
    s32 i;
    *selY += (Nui_SelStart(cur) - *selY) * 0.4f;
    for (i = 0; i < count; i++) {
        f32 rowIn = frames < 30 ? ((f32)frames - (f32)i * 1.5f) / 14.0f : 1.0f;
        s32 a = rowIn <= 0.0f ? 0 : rowIn >= 1.0f ? alpha : (s32)((f32)alpha * rowIn);
        s32 off = (dim >> i) & 1;
        Nui_Upper(upper, labels[i], sizeof(upper));
        if (i == cur) {
            y = *selY;
            Ps_Rect(x0 + 3.0f * PS_UNIT_X, y + 3.0f, x1 + 3.0f * PS_UNIT_X, y + NUI_SEL - 1.0f, NUI_RED, NUI_RED);
            Ps_Rect(x0, y, x1, y + NUI_SEL - 4.0f, NUI_INK, NUI_INK);
            Nui_Shout(upper, x0 + 9.0f * PS_UNIT_X, y + 25.5f, 15.5f, x1 - x0 - 18.0f, 0,
                      off ? Ps_Rgba(0x90, 0x90, 0x90, 0x80) : Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), a);
            rowTop += NUI_SEL;
        } else {
            y = rowTop + 15.0f;
            Nui_Text(upper, x0 + 11.0f * PS_UNIT_X, y, 9.5f, x1 - x0 - 22.0f, 0, off ? Ps_Rgba(0x8A, 0x86, 0x7E, 0x80) : NUI_INK, a);
            Ps_Rect(x0, rowTop + NUI_ROW - 2.0f, x1, rowTop + NUI_ROW - 1.0f, NUI_INK, NUI_INK);
            rowTop += NUI_ROW;
        }
    }
}

/* The speech balloon bottom left: the line about the choice, and the prompts in red (back NULL: none). */
void Nui_Foot(const char *line, const char *confirm, const char *back) {
    char upper[96];
    f32 x0 = Nui_X0(), x1 = x0 + Nui_ColW(), y0 = 380.0f, y1 = 428.0f, r = 12.0f, e = 2.0f, bx, w;
    u32 ink = NUI_INK, white = Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80);
    /* the balloon: a box with round corners, its frame then its inside */
    Ps_Rect(x0 + r * PS_UNIT_X, y0, x1 - r * PS_UNIT_X, y1, ink, ink);
    Ps_Rect(x0, y0 + r, x1, y1 - r, ink, ink);
    Ps_Disc(x0 + r * PS_UNIT_X, y0 + r, r, ink, ink); Ps_Disc(x1 - r * PS_UNIT_X, y0 + r, r, ink, ink);
    Ps_Disc(x0 + r * PS_UNIT_X, y1 - r, r, ink, ink); Ps_Disc(x1 - r * PS_UNIT_X, y1 - r, r, ink, ink);
    Ps_Rect(x0 + r * PS_UNIT_X, y0 + e, x1 - r * PS_UNIT_X, y1 - e, white, white);
    Ps_Rect(x0 + e * PS_UNIT_X, y0 + r, x1 - e * PS_UNIT_X, y1 - r, white, white);
    Ps_Disc(x0 + r * PS_UNIT_X, y0 + r, r - e, white, white); Ps_Disc(x1 - r * PS_UNIT_X, y0 + r, r - e, white, white);
    Ps_Disc(x0 + r * PS_UNIT_X, y1 - r, r - e, white, white); Ps_Disc(x1 - r * PS_UNIT_X, y1 - r, r - e, white, white);
    if (line != NULL) Nui_Text(line, x0 + 11.0f * PS_UNIT_X, y0 + 18.0f, 7.5f, x1 - x0 - 22.0f, 0, ink, 0x80);
    bx = x0 + 11.0f * PS_UNIT_X;
    if (confirm != NULL) {
        Ps_Disc(bx + 5.0f, y0 + 33.0f, 6.5f, ink, ink); /* (the pad's light icons on a dark disc, or lost on the white) */
        Ps_Button(0, bx + 5.0f, y0 + 33.0f, 13.0f);
        Nui_Upper(upper, confirm, sizeof(upper));
        w = Nui_Text(upper, bx + 13.0f, y0 + 37.0f, 6.5f, 0.0f, 0, NUI_RED, 0x80);
        bx += w + 26.0f;
    }
    if (back != NULL) {
        Ps_Disc(bx + 5.0f, y0 + 33.0f, 6.5f, ink, ink); /* (the pad's light icons on a dark disc, or lost on the white) */
        Ps_Button(2, bx + 5.0f, y0 + 33.0f, 13.0f);
        Nui_Upper(upper, back, sizeof(upper));
        Nui_Text(upper, bx + 13.0f, y0 + 37.0f, 6.5f, 0.0f, 0, NUI_RED, 0x80);
    }
}
#endif
