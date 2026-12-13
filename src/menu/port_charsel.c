#include "common.h"
#ifdef PORT
#include <stdlib.h>
#endif
#include "menu/menu_d.h"
#include "sys/pad.h"
#include "menu/port_screen.h"
#include "menu/port_native.h"

#ifdef PORT
/*
 * PC only: the character select of the versus modes (menu_c_e.c) in the port's new menus' manga style, the pilot
 * of docs/port/hd_graphics.md. While both sides are on the character grid or its forms, the screen is drawn here
 * instead of the game's movies: every cell of the grid at once (the game's own chips, section 45), each side's
 * portrait (the game's own 2D picture, faceRes) in a panel with its name, the forms of the cell under the cursor
 * and the prompts. The choice itself stays the game's: only the cursor's moves on the grid are taken here, because
 * the grid is shown wider than the game's seven columns. The item sets, the costume and the stage keep the game's
 * screen. Off without the new menus, and never in an online session (Nui_Enabled).
 */
extern CharSel *gCharSel;
extern s32 ChrGrid_IsSelectable(MChrCell *cells, s32 index);
extern void CharSel_SetRowChips(s32 side);
extern void CharSel_RequestFace(s32 side);
extern int PortTbo_TextIdLiteral(const char *text, int kind);
extern f32 sinf(f32 x);
extern void Port_GsMarker(int effect);
extern int Port_MenuPart(int part);
extern s32 ChrTbl_WrapCostume(s32 chara, s32 *costume);
/* battle/view_a_d.c: the model of the side that is choosing, live in its panel */
extern s32 SelView_On(void);
extern s32 SelView_Ready(s32 chara, s32 costume);
extern void SelView_Want(s32 chara, s32 costume, s32 mayStart);
extern void SelView_Draw(f32 sx0, f32 sy0, f32 sx1, f32 sy1, f32 wide, f32 yaw, f32 zoom, f32 dy);

static s32 sNsCols = 12; /* the columns the grid was last drawn with (the cursor's moves follow them) */
static s32 sNsFrames;
static CharSel *sNsScreen;           /* the screen the marks below are for */
static s32 sNsHasFace[CHARSEL_SIDES]; /* a portrait was loaded once: until the next one is, it stays up */
static f32 sNsYaw = 3.14159265f;      /* the live model's turn (it turns slowly, the right stick turns it) */
static f32 sNsZoom = 0.62f, sNsDy = 0.0f; /* its size against the full viewer's, and how far down (BT4_SEL3D) */

/* The steps after the character: the item set (its plates, its items' window, an item's description) and the
   costume. Drawn here too; the moves stay the game's own (the same buttons as its screen). */
static s32 NuiSel_Preparing(s32 st) {
    return st == CHARSEL_ST_ITEMSET || st == CHARSEL_ST_ITEMS || st == CHARSEL_ST_ITEMINFO || st == CHARSEL_ST_COLOR;
}

/* The screen is ours: the new menus are on and both sides are on the grid or its forms (or done). */
s32 NuiSel_Active(void) {
    s32 i;
    if (gCharSel == NULL || !Nui_Enabled() || (gCharSel->flags & (CHARSEL_STAGE_PHASE | CHARSEL_LEAVING))) {
        return 0;
    }
    if (gCharSel->cells[0] == NULL || gCharSel->chipPack == NULL) {
        return 0;
    }
    for (i = 0; i < CHARSEL_SIDES; i++) {
        s32 st = gCharSel->side[i]->state;
        if (st != CHARSEL_ST_GRID && st != CHARSEL_ST_FORM && st != CHARSEL_ST_DONE && !NuiSel_Preparing(st)) {
            return 0;
        }
        if (gCharSel->side[i]->flags & CHARSEL_SIDE_CUSTOM) {
            return 0;
        }
    }
    return 1;
}

/* Line n of one of the screen's text sections (UTF-16 behind a byte-order mark) as UTF-8, capitals. */
static void NuiSel_Line(char *out, s32 cap, void *file, s32 n) {
    u32 *f = (u32 *)file;
    u16 *s;
    u32 ofs;
    s32 k = 0;
    char raw[96];
    out[0] = 0;
    if (f == NULL || n < 0 || n >= 0x1000 || (u32)n + 1 >= (f[1] >> 2)) return;
    ofs = f[n + 1] >> 2 << 2;
    if (ofs == 0 || ofs >= 0x200000) return;
    s = (u16 *)((u8 *)f + ofs);
    if (s[0] != 0xFEFF) return;
    for (s++; *s != 0 && *s != '\n' && k < (s32)sizeof(raw) - 4; s++) {
        u32 c = *s;
        if (c < 0x20) continue;
        if (c < 0x80) raw[k++] = (char)c;
        else if (c < 0x800) { raw[k++] = (char)(0xC0 | (c >> 6)); raw[k++] = (char)(0x80 | (c & 0x3F)); }
        else { raw[k++] = (char)(0xE0 | (c >> 12)); raw[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); raw[k++] = (char)(0x80 | (c & 0x3F)); }
    }
    raw[k] = 0;
    Nui_Upper(out, raw, cap);
}

/* A character's chip (section 45: id + 1) over a box. */
static void NuiSel_Chip(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, u32 tint, s32 alpha) {
    void *res;
    if (id < 0 || id == MCHR_EMPTY || id + 1 >= Menu_CharacterChipCount(gCharSel->chipPack)) return;
    res = MPACK_AT(gCharSel->chipPack, id + 1);
    Ps_GameTex(res, 0, x0, y0, x1, y1, 0.0f, 0.0f, 1.0f, 1.0f, tint, alpha);
}

/* A frame `e` units thick around a box. */
static void NuiSel_Frame(f32 x0, f32 y0, f32 x1, f32 y1, f32 e, u32 c) {
    f32 ex = e * PS_UNIT_X;
    Ps_Rect(x0 - ex, y0 - e, x1 + ex, y0, c, c);
    Ps_Rect(x0 - ex, y1, x1 + ex, y1 + e, c, c);
    Ps_Rect(x0 - ex, y0, x0, y1, c, c);
    Ps_Rect(x1, y0, x1 + ex, y1, c, c);
}

/* The character a side shows (its form, once chosen what it picked), -1 for none that has a model (random, a
   marker); its costume, wrapped to the character's count, in *costume and the count returned in *count. */
static s32 NuiSel_ModelOf(s32 n, s32 *costume, s32 *count) {
    CharSelSide *side = gCharSel->side[n];
    s32 chara = side->state == CHARSEL_ST_DONE ? side->picked : side->chara, c = side->colorPlate;
    *costume = 0;
    *count = 0;
    if (chara < 0 || (chara >= MCHR_RANDOM && chara <= MCHR_EMPTY) || chara >= 250) return -1;
    *count = ChrTbl_WrapCostume(chara, &c);
    *costume = c;
    return chara;
}

/* The side that is choosing (whose panel is the wide one with the model). */
static s32 NuiSel_Chooser(void) {
    return gCharSel->players != 1 ? gCharSel->turn : (gCharSel->side[0]->state == CHARSEL_ST_DONE ? 1 : 0);
}

/* The middle box shows the chooser's steps after the character (not the grid): with one pad when the chooser is
   at them; with two pads (both choosing at once) only once neither side needs the grid any more. */
static s32 sNsCenterPrep = -1;
static s32 NuiSel_CenterPrep(s32 fs) {
    s32 i;
    if (!NuiSel_Preparing(gCharSel->side[fs]->state)) return 0;
    if (gCharSel->players == 1) {
        for (i = 0; i < CHARSEL_SIDES; i++) {
            s32 st = gCharSel->side[i]->state;
            if (st == CHARSEL_ST_GRID || st == CHARSEL_ST_FORM) return 0;
        }
    }
    return 1;
}

/* Once a frame, before the loads (menu_c_e.c): the model the choosing side's panel wants. `mayStart`: nothing else
   is being read (a model is asked for only then). */
void NuiSel_Step(s32 mayStart) {
    static s32 tuned;
    s32 chara = -1, costume = 0, count, n;
    if (!SelView_On()) return;
    if (!tuned) {
        const char *e = getenv("BT4_SEL3D"); /* "zoom,dy": the model's size and height in the panel */
        tuned = 1;
        if (e != NULL) {
            sNsZoom = (f32)atof(e);
            while (*e && *e != ',') e++;
            if (*e == ',') sNsDy = (f32)atof(e + 1);
            if (sNsZoom <= 0.05f) sNsZoom = 0.62f;
        }
    }
    if (NuiSel_Active()) {
        n = NuiSel_Chooser();
        chara = NuiSel_ModelOf(n, &costume, &count);
        sNsYaw += 0.006f;
        { f32 x = gPad[0].gameRight[0]; if (x > 0.15f || x < -0.15f) sNsYaw += x * 0.08f; }
        if (sNsYaw > 6.2831853f) sNsYaw -= 6.2831853f;
        if (sNsYaw < 0.0f) sNsYaw += 6.2831853f;
    }
    SelView_Want(chara, costume, mayStart);
}

/* A side's panel: frame, tone, a speed line, the portrait standing on the name plate, the plate. */
static void NuiSel_Panel(s32 n, f32 x0, f32 y0, f32 x1, f32 y1) {
    static const char *const who[3][2] = {{"PLAYER 1", "RIVAL"}, {"JUGADOR 1", "RIVAL"}, {"JOGADOR 1", "RIVAL"}};
    CharSelSide *side = gCharSel->side[n];
    f32 e = 3.0f, ix0 = x0 + e * PS_UNIT_X, ix1 = x1 - e * PS_UNIT_X, iy0 = y0 + e, iy1 = y1 - e, plate = 40.0f;
    u32 ink = NUI_INK, white = Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80);
    char name[96];
    Nui_Box(x0, y0, x1, y1, e, ink, white);
    Nui_Tone(ix0, iy0, ix1, iy1 - plate, n ? NUI_RED : PS_PLAIN, n ? 36 : 28);
    { /* the speed line, clipped by eye: from the bottom corner up across */
        f32 a = n ? ix1 : ix0, b = n ? ix0 : ix1, t = 3.0f;
        Ps_Quad(a, iy1 - plate - 40.0f, a, iy1 - plate - 40.0f + t, b, iy0 + 60.0f, b, iy0 + 60.0f + t, ink, ink, ink, ink);
    }
    if (side->flags & CHARSEL_SIDE_FACE_READY) sNsHasFace[n] = 1;
    if (n == NuiSel_Chooser() && SelView_On()) {
        s32 costume, count, chara = NuiSel_ModelOf(n, &costume, &count);
        if (chara >= 0 && SelView_Ready(chara, costume)) {
            static const char *const suit[3] = {"OUTFIT", "TRAJE", "TRAJE"};
            char tag[32];
            s32 k = 0, j;
            f32 wide = (Ps_X(512.0f) - Ps_X(0.0f)) / 512.0f;
            f32 fit = (ix1 - ix0) / 190.0f; /* (a narrower panel, as at 4:3: the model smaller, to stay inside) */
            if (fit > 1.0f) fit = 1.0f;
            SelView_Draw(Ps_X(ix0), Ps_Y(iy0), Ps_X(ix1), Ps_Y(iy1 - plate), wide, sNsYaw, sNsZoom * fit, sNsDy);
            Port_GsMarker(0x19); /* (the 2D after it: placed already, as above) */
            NuiSel_Frame(ix0, iy0, ix1, iy1, e, ink); /* (the panel's edge again, sharp over the 3D pass) */
            if (count > 1) { /* which costume, and how to change it */
                for (j = 0; suit[Nui_Lang()][j]; j++) tag[k++] = suit[Nui_Lang()][j];
                tag[k++] = ' ';
                tag[k++] = (char)('1' + costume % 10);
                tag[k++] = '/';
                tag[k++] = (char)('0' + count % 10);
                tag[k++] = ' ';
                tag[k++] = ' ';
                tag[k++] = 'L'; tag[k++] = '1'; tag[k++] = ' '; tag[k++] = '/'; tag[k++] = ' '; tag[k++] = 'R'; tag[k++] = '1';
                tag[k] = 0;
                Nui_Text(tag, n ? ix1 - 7.0f : ix0 + 7.0f, iy0 + 14.0f, 6.0f, ix1 - ix0 - 14.0f, n ? 2 : 0, NUI_INK, 0x80);
            }
            goto plate;
        }
    }
    if (sNsHasFace[n] && gCharSel->faceRes[n] != NULL) {
        s32 ready = (side->flags & CHARSEL_SIDE_FACE_READY) != 0;
        void *face = gCharSel->faceRes[n];
        f32 tw = (f32)Ps_GameTexW(face, 0), th = (f32)Ps_GameTexH(face, 0), h, w, cx = (ix0 + ix1) * 0.5f, ax0, ax1, u0 = 0.0f, u1 = 1.0f;
        if (tw > 0.0f && th > 0.0f) {
            h = iy1 - plate - iy0 + 8.0f;
            w = h * tw / th * PS_UNIT_X;
            ax0 = cx - w * 0.5f; ax1 = cx + w * 0.5f;
            if (ax0 < ix0) { u0 = (ix0 - ax0) / w; ax0 = ix0; }
            if (ax1 > ix1) { u1 = 1.0f - (ax1 - ix1) / w; ax1 = ix1; }
            if (n) { f32 k = u0; u0 = u1; u1 = k; } /* (mirrored: facing the middle) */
            Ps_GameTex(face, 0, ax0, iy0, ax1, iy1 - plate, u0, 0.0f, u1, (iy1 - plate - iy0) / h, PS_PLAIN,
                       ready ? 0x80 : 0x50); /* (the one before, fainter, while the new one loads) */
        }
    }
plate:
    if (NuiSel_Preparing(side->state) && n != sNsCenterPrep) {
        /* this side prepares while the middle shows the grid (two pads): its option and costume, in its panel */
        static const char *const optW[3] = {"OPTION ", "OPCI\xC3\x93N ", "OP\xC3\x87\xC3\x83O "};
        static const char *const noneW[3] = {"NO ITEMS", "SIN OBJETOS", "SEM ITENS"};
        static const char *const suitW[3] = {"OUTFIT ", "TRAJE ", "TRAJE "};
        s32 lang = Nui_Lang(), costume, count, k = 0, j, color = side->state == CHARSEL_ST_COLOR;
        f32 by1 = iy1 - plate - 6.0f, by0 = by1 - 40.0f, bx0 = ix0 + 6.0f * PS_UNIT_X, bx1 = ix1 - 6.0f * PS_UNIT_X;
        char a[32], b[32];
        if (side->customPlate <= 0) {
            for (j = 0; noneW[lang][j]; j++) a[k++] = noneW[lang][j];
        } else {
            for (j = 0; optW[lang][j]; j++) a[k++] = optW[lang][j];
            a[k++] = (char)('0' + side->customPlate % 10);
        }
        a[k] = 0;
        k = 0;
        for (j = 0; suitW[lang][j]; j++) b[k++] = suitW[lang][j];
        if (NuiSel_ModelOf(n, &costume, &count) >= 0 && count > 0) {
            b[k++] = (char)('1' + costume % 10); b[k++] = '/'; b[k++] = (char)('0' + count % 10);
        }
        b[k] = 0;
        Ps_Rect(bx0 + 3.0f * PS_UNIT_X, by0 + 3.0f, bx1 + 3.0f * PS_UNIT_X, by1 + 3.0f, NUI_RED, NUI_RED);
        Nui_Box(bx0, by0, bx1, by1, 2.0f, ink, NUI_PAPER);
        Nui_Shout(a, bx0 + 6.0f, by0 + 16.0f, 9.0f, bx1 - bx0 - 12.0f, 0, color ? ink : NUI_RED, color ? 0x60 : 0x80);
        Nui_Shout(b, bx0 + 6.0f, by1 - 6.0f, 9.0f, bx1 - bx0 - 12.0f, 0, color ? NUI_RED : ink, color ? 0x80 : 0x60);
    }
    /* the plate: paper for the first player, red for the other */
    Ps_Rect(ix0, iy1 - plate, ix1, iy1 - plate + e, ink, ink);
    Ps_Rect(ix0, iy1 - plate + e, ix1, iy1, n ? NUI_RED : NUI_PAPER, n ? NUI_RED : NUI_PAPER);
    {   /* who, and the form's own name when it has one (the chosen one once the side is done) */
        s32 chara = side->state == CHARSEL_ST_DONE ? side->picked : side->chara;
        char form[96], label[160];
        s32 k = 0, j;
        NuiSel_Line(form, sizeof(form), (side->flags & CHARSEL_SIDE_FORMS) ? gCharSel->formText : NULL, chara);
        for (j = 0; who[Nui_Lang()][n][j] && k < 150; j++) label[k++] = who[Nui_Lang()][n][j];
        if (form[0]) { label[k++] = ' '; label[k++] = '/'; label[k++] = ' '; for (j = 0; form[j] && k < 158; j++) label[k++] = form[j]; }
        label[k] = 0;
        Nui_Text(label, n ? ix1 - 7.0f : ix0 + 7.0f, iy1 - plate + 14.0f, 6.0f, ix1 - ix0 - 14.0f, n ? 2 : 0, n ? white : NUI_RED, 0x80);
        side = gCharSel->side[n];
        NuiSel_Line(name, sizeof(name), gCharSel->nameText, chara);
    }
    if (name[0]) {
        Nui_Shout(name, n ? ix1 - 7.0f : ix0 + 7.0f, iy1 - 8.0f, 13.0f, ix1 - ix0 - 14.0f, n ? 2 : 0, n ? white : ink, 0x80);
    }
}

/* The grid's geometry: columns, a cell's size, the first cell's corner. */
static void NuiSel_Layout(f32 gx0, f32 gy0, f32 gx1, f32 gy1, s32 count, s32 force, s32 *cols, f32 *cw, f32 *ch) {
    void *res = MPACK_AT(gCharSel->chipPack, 1);
    f32 aspect = 1.1f, gap = 2.0f, w = gx1 - gx0, h = gy1 - gy0;
    s32 c;
    if (Ps_GameTexW(res, 0) > 0) aspect = (f32)Ps_GameTexH(res, 0) / (f32)Ps_GameTexW(res, 0);
    for (c = 8; c < 20; c++) {
        s32 rows = (count + c - 1) / c;
        f32 cellW = (w - (f32)(c - 1) * gap * PS_UNIT_X) / (f32)c, cellH = cellW / PS_UNIT_X * aspect;
        if (force > 0 || (f32)rows * (cellH + gap) - gap <= h) break;
    }
    if (force > 0) c = force;
    *cols = c;
    *cw = (w - (f32)(c - 1) * gap * PS_UNIT_X) / (f32)c;
    *ch = *cw / PS_UNIT_X * aspect;
    if ((f32)((count + c - 1) / c) * (*ch + gap) - gap > h) { /* (still too tall: squeezed down) */
        *ch = (h + gap) / (f32)((count + c - 1) / c) - gap;
    }
}

/* Online: the grid's columns as a 4:3 screen has them, whatever this window's shape (the cursor's moves follow the
   columns, and the two players' copies must make the same moves with the same buttons). 0 offline. */
static s32 NuiSel_NetCols(s32 count) {
    extern int Port_NetSession(void);
    s32 cols;
    f32 cw, ch, pad = 7.0f, gx0 = 14.0f + 150.0f + 8.0f, gx1 = 512.0f - 14.0f - 92.0f - 8.0f;
    if (!Port_NetSession()) return 0;
    NuiSel_Layout(gx0 + pad * PS_UNIT_X, 46.0f + pad, gx1 - pad * PS_UNIT_X, 352.0f - pad, count, 0, &cols, &cw, &ch);
    return cols;
}

/* The cells shown, in order: all but the empty and the locked ones (those nobody can open), as indexes of the
   game's grid; returns how many. */
static s32 NuiSel_List(s32 n, s16 *out) {
    s32 total = gCharSel->rows[n] * MCHR_COLS, i, k = 0;
    if (total > MCHR_CELL_MAX) total = MCHR_CELL_MAX;
    for (i = 0; i < total; i++) {
        s32 id = gCharSel->cells[n][i].id;
        if (id != MCHR_EMPTY && id != MCHR_LOCKED) out[k++] = (s16)i;
    }
    return k;
}

/* Where cell `idx` is in the list, -1 when it is not shown. */
static s32 NuiSel_Pos(const s16 *list, s32 count, s32 idx) {
    s32 k;
    for (k = 0; k < count; k++) if (list[k] == idx) return k;
    return -1;
}

extern void *gSaveData;     /* the save (its item sets, CSSAVE) */
extern void *gItemPanel[2]; /* menu_g.c: each side's item window; its first words are its texts (13, 14, 15) */

/* In place of the grid while the side that is choosing prepares its fighter: the steps, the item sets with their
   items, the costumes. */
static void NuiSel_Prepare(s32 n, f32 gx0, f32 gy0, f32 gx1, f32 gy1) {
    static const char *const stepW[3][3] = {{"1 FIGHTER", "2 ITEMS", "3 OUTFIT"}, {"1 LUCHADOR", "2 OBJETOS", "3 TRAJE"},
                                            {"1 LUTADOR", "2 ITENS", "3 TRAJE"}};
    static const char *const headW[3] = {"CUSTOMIZATION", "PERSONALIZACI\xC3\x93N", "PERSONALIZA\xC3\x87\xC3\x83O"};
    static const char *const noneW[3] = {"NO ITEMS", "SIN OBJETOS", "SEM ITENS"};
    static const char *const setW[3] = {"OPTION ", "OPCI\xC3\x93N ", "OP\xC3\x87\xC3\x83O "}; /* (as the game's window says) */
    static const char *const emptyW[3] = {"EMPTY", "VAC\xC3\x8DO", "VAZIO"};
    static const char *const seeW[3] = {"SEE ITEMS", "VER OBJETOS", "VER ITENS"};
    static const char *const suitW[3] = {"OUTFIT", "TRAJE", "TRAJE"};
    CharSelSide *side = gCharSel->side[n];
    s32 lang = Nui_Lang(), st = side->state, rows = gCharSel->customRows[n], i, j, k, costume, count;
    s32 cell = side->col + side->row * MCHR_COLS, step = st == CHARSEL_ST_COLOR ? 2 : 1;
    u32 ink = NUI_INK, white = Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), grey = Ps_Rgba(0x88, 0x88, 0x88, 0x80);
    f32 x = gx0 + 12.0f, y, w = gx1 - gx0 - 24.0f, ph;
    void *itemText = gItemPanel[n] != NULL ? ((void **)gItemPanel[n])[2] : NULL;
    char line[96];

    if (rows < 1 || rows > 4) rows = 4;
    /* the steps */
    for (i = 0; i < 3; i++) {
        f32 bw = Nui_Shout(stepW[lang][i], -9999.0f, -9999.0f, 8.0f, 0.0f, 0, ink, 0) + 10.0f;
        if (i == step) Ps_Rect(x + 2.5f * PS_UNIT_X, gy0 + 9.0f, x + bw + 2.5f * PS_UNIT_X, gy0 + 25.0f, NUI_RED, NUI_RED);
        Nui_Box(x, gy0 + 6.5f, x + bw, gy0 + 22.5f, 1.5f, i < step ? grey : ink, i == step ? ink : white);
        Nui_Shout(stepW[lang][i], x + 5.0f, gy0 + 19.0f, 8.0f, 0.0f, 0, i == step ? white : i < step ? grey : ink, 0x80);
        x += bw + 6.0f;
    }
    x = gx0 + 12.0f;
    Nui_Shout(headW[lang], x, gy0 + 48.0f, 14.0f, w, 0, ink, 0x80);

    /* the item sets: none, then the saved ones (their items by name) */
    ph = (gy1 - 46.0f - (gy0 + 58.0f) - (f32)(rows - 1) * 6.0f) / (f32)rows;
    if (ph > 50.0f) ph = 50.0f;
    y = gy0 + 58.0f;
    for (i = 0; i < rows; i++) {
        s32 on = side->customPlate == i;
        f32 e = on ? 2.5f : 1.5f, ix;
        if (on) Ps_Rect(x + 3.0f * PS_UNIT_X, y + 3.0f, x + w + 3.0f * PS_UNIT_X, y + ph + 3.0f, ink, ink);
        Nui_Box(x, y, x + w, y + ph, e, on ? NUI_RED : ink, on ? NUI_PAPER : white);
        if (i == 0) {
            Nui_Shout(noneW[lang], x + 7.0f, y + 15.0f, 9.0f, w - 14.0f, 0, ink, 0x80);
        } else {
            char name[16];
            k = 0;
            for (j = 0; setW[lang][j]; j++) name[k++] = setW[lang][j];
            name[k++] = (char)('0' + i);
            name[k] = 0;
            Nui_Shout(name, x + 7.0f, y + 15.0f, 9.0f, w * 0.5f, 0, ink, 0x80);
            if (on && st == CHARSEL_ST_ITEMSET) {
                Nui_Text(seeW[lang], x + w - 7.0f, y + 14.0f, 5.5f, w * 0.45f, 2, NUI_RED, 0x80);
            }
            /* its items: chips with their names, as many as fit */
            ix = x + 7.0f;
            if (cell >= 0 && cell < 97 && gCharSel->cells[n][cell].id != MCHR_RANDOM) {
                CharSelItems *set = &CSSAVE->custom[cell].set[i - 1];
                s32 shown = 0;
                for (j = 0; j < 8; j++) {
                    f32 cw;
                    if (set->id[j] == 0) continue;
                    NuiSel_Line(line, sizeof(line), itemText, set->id[j] - 1);
                    if (!line[0]) continue;
                    cw = Nui_Text(line, -9999.0f, -9999.0f, 5.0f, 0.0f, 0, ink, 0) + 8.0f;
                    if (ix + cw > x + w - 7.0f) { Nui_Text("+", ix + 2.0f, y + ph - 6.0f, 5.0f, 0.0f, 0, ink, 0x80); break; }
                    if (on) Ps_Rect(ix, y + ph - 16.0f, ix + cw, y + ph - 4.0f, ink, ink);
                    else Nui_Box(ix, y + ph - 16.0f, ix + cw, y + ph - 4.0f, 1.0f, ink, white);
                    Nui_Text(line, ix + 4.0f, y + ph - 6.5f, 5.0f, 0.0f, 0, on ? white : ink, 0x80);
                    ix += cw + 3.0f;
                    shown++;
                }
                if (shown == 0) Nui_Text(emptyW[lang], ix, y + ph - 6.5f, 5.0f, 0.0f, 0, grey, 0x80);
            }
        }
        y += ph + 6.0f;
    }

    /* the costumes, under a rule */
    Ps_Rect(x, gy1 - 38.0f, x + w, gy1 - 36.5f, ink, ink);
    if (NuiSel_ModelOf(n, &costume, &count) >= 0 && count > 0) {
        f32 bx = x + Nui_Shout(suitW[lang], x, gy1 - 14.0f, 12.0f, 0.0f, 0, ink, 0x80) + 10.0f, bw = 18.0f * PS_UNIT_X;
        for (i = 0; i < count && i < 9; i++) {
            s32 on = i == costume;
            char num[2];
            num[0] = (char)('1' + i); num[1] = 0;
            if (bx + bw > x + w) break;
            if (on) Ps_Rect(bx + 2.5f * PS_UNIT_X, gy1 - 27.5f, bx + bw + 2.5f * PS_UNIT_X, gy1 - 7.5f, NUI_RED, NUI_RED);
            Nui_Box(bx, gy1 - 30.0f, bx + bw, gy1 - 10.0f, on || st == CHARSEL_ST_COLOR ? 2.0f : 1.5f, ink, on ? ink : white);
            Nui_Shout(num, bx + bw * 0.5f, gy1 - 14.0f, 10.0f, 0.0f, 1, on ? white : ink, 0x80);
            bx += bw + 5.0f;
        }
    }
}

void NuiSel_Draw(void) {
    static const char *const title[3] = {"CHOOSE YOUR FIGHTER", "ELIGE A TU LUCHADOR", "ESCOLHA SEU LUTADOR"};
    static const char *const forms[3] = {"FORMS", "FORMAS", "FORMAS"};
    static const char *const words[3][3] = {{"CHOOSE", "BACK", "fighters"}, {"ELEGIR", "VOLVER", "luchadores"}, {"ESCOLHER", "VOLTAR", "lutadores"}};
    s32 lang = Nui_Lang(), count, cols, i, n, fs, real = 0, prep;
    s16 list[MCHR_CELL_MAX];
    f32 L, R, pw, gx0, gx1, gy0 = 46.0f, gy1 = 352.0f, cw, ch, gap = 2.0f, pad = 7.0f, x, y, t, top;
    u32 ink = NUI_INK, white = Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80);
    char line[96];

    sNsFrames++;
    if (sNsScreen != gCharSel) { /* (a new visit: no portrait yet) */
        sNsScreen = gCharSel;
        sNsHasFace[0] = sNsHasFace[1] = 0;
    }
    fs = NuiSel_Chooser();
    sNsCenterPrep = NuiSel_CenterPrep(fs) ? fs : -1; /* (before the panels: they show what the middle does not) */
    t = 0.5f + 0.5f * sinf((f32)sNsFrames * 0.15f);
    Port_MenuPage(52); /* (as the other new menus: the page in the middle, the paper across the window) */
    Port_GsMarker(0x19); /* the game's textures drawn here (chips, portraits) are placed already: the renderer's
                            widescreen moves of the game's 2D (gs_draw.c, gsAnchor 20) are left out */
    Ps_PageSet();
    Ps_SetShift(0);
    L = Ps_Left();
    R = 512.0f - L;
    Nui_Ground(sNsFrames);

    /* the heading */
    Nui_Shout(title[lang], L + 14.0f, 34.0f, 17.0f, 300.0f, 0, ink, 0x80);

    /* the panels and the grid between them */
    pw = 104.0f - L * 0.35f; /* (narrower than at first: the faces bigger) */
    {   /* with the live model: the choosing side's panel wide, the other's narrow */
        f32 pw0 = pw, pw1 = pw;
        if (SelView_On()) {
            f32 wide = 150.0f - L * 0.5f, thin = 92.0f - L * 0.25f;
            pw0 = fs == 0 ? wide : thin;
            pw1 = fs == 0 ? thin : wide;
        }
        NuiSel_Panel(0, L + 14.0f, gy0, L + 14.0f + pw0, gy1);
        NuiSel_Panel(1, R - 14.0f - pw1, gy0, R - 14.0f, gy1);
        gx0 = L + 14.0f + pw0 + 8.0f;
        gx1 = R - 14.0f - pw1 - 8.0f;
    }
    Nui_Box(gx0, gy0, gx1, gy1, 3.0f, ink, white);
    prep = NuiSel_CenterPrep(fs);
    if (prep) {
        NuiSel_Prepare(fs, gx0, gy0, gx1, gy1);
        goto vs;
    }
    count = NuiSel_List(0, list);
    NuiSel_Layout(gx0 + pad * PS_UNIT_X, gy0 + pad, gx1 - pad * PS_UNIT_X, gy1 - pad, count, NuiSel_NetCols(count), &cols, &cw, &ch);
    /* (the rows in the middle of the box, top to bottom) */
    top = gy0 + pad + ((gy1 - gy0 - 2.0f * pad) - ((f32)((count + cols - 1) / cols) * (ch + gap) - gap)) * 0.5f;
    sNsCols = cols;
    for (i = 0; i < count; i++) {
        s32 id = gCharSel->cells[0][list[i]].id;
        x = gx0 + pad * PS_UNIT_X + (f32)(i % cols) * (cw + gap * PS_UNIT_X);
        y = top + (f32)(i / cols) * (ch + gap);
        if (id < MCHR_RANDOM || id > MCHR_EMPTY) real++;
        Ps_Rect(x - PS_UNIT_X, y - 1.0f, x + cw + PS_UNIT_X, y + ch + 1.0f, ink, ink);
        NuiSel_Chip(id, x, y, x + cw, y + ch, id == MCHR_LOCKED ? 0x505050 : PS_PLAIN, 0x80);
    }
    /* the cursors: the first side's red, the other's black with a red edge (where both are, the second inside) */
    for (n = CHARSEL_SIDES - 1; n >= 0; n--) {
        CharSelSide *side = gCharSel->side[n];
        s32 idx = NuiSel_Pos(list, count, side->col + side->row * MCHR_COLS);
        f32 e = 2.0f + t;
        if (idx < 0) continue;
        if (n == 1 && gCharSel->players != 1 && gCharSel->turn == 0 && side->state != CHARSEL_ST_DONE) continue;
        x = gx0 + pad * PS_UNIT_X + (f32)(idx % cols) * (cw + gap * PS_UNIT_X);
        y = top + (f32)(idx / cols) * (ch + gap);
        if (side->state == CHARSEL_ST_DONE || side->state == CHARSEL_ST_FORM && n != fs) {
            /* a side that has chosen: a still paper frame edged in ink, a tab in its colour above it */
            NuiSel_Frame(x, y, x + cw, y + ch, 2.5f, NUI_PAPER);
            NuiSel_Frame(x - 2.5f * PS_UNIT_X, y - 2.5f, x + cw + 2.5f * PS_UNIT_X, y + ch + 2.5f, 1.0f, ink);
            Ps_Rect(x + cw * 0.2f, y - 7.0f, x + cw * 0.8f, y - 2.5f, n ? NUI_RED : ink, n ? NUI_RED : ink);
        } else if (n == 0) { /* the first player choosing: red, beating */
            NuiSel_Frame(x, y, x + cw, y + ch, e, NUI_RED);
            NuiSel_Frame(x - e * PS_UNIT_X, y - e, x + cw + e * PS_UNIT_X, y + ch + e, 1.0f, ink);
        } else { /* the rival choosing: black, beating, a red edge */
            NuiSel_Frame(x, y, x + cw, y + ch, e, ink);
            NuiSel_Frame(x - e * PS_UNIT_X, y - e, x + cw + e * PS_UNIT_X, y + ch + e, 1.5f, NUI_RED);
        }
    }

vs:
    /* VS between the panels, under the grid */
    if (!prep) { /* (not over the costumes' row) */
        Ps_Disc(256.0f, gy1 + 4.0f, 19.0f, ink, ink);
        Ps_Disc(256.0f, gy1 + 4.0f, 16.0f, NUI_RED, NUI_RED);
        Nui_Shout("VS", 256.0f, gy1 + 13.0f, 17.0f, 0.0f, 1, white, 0x80);
    }

    /* the forms of the cell under the cursor of the side that is choosing */
    {
        CharSelSide *side = gCharSel->side[fs];
        s32 idx = side->col + side->row * MCHR_COLS;
        MChrCell *cell = idx >= 0 && idx < MCHR_CELL_MAX ? &gCharSel->cells[fs][idx] : NULL;
        f32 fx = L + 14.0f, fy0 = 381.0f, fy1 = 403.0f;
        if (!prep && cell != NULL && cell->formCount > 0) {
            fx += Nui_Text(forms[lang], fx, fy1 - 6.0f, 6.5f, 0.0f, 0, ink, 0x80) + 6.0f;
            for (i = 0; i < cell->formCount && i < 7; i++) {
                s32 on = side->state == CHARSEL_ST_FORM && side->form == i;
                f32 bw, chipW = (fy1 - fy0 - 4.0f) * PS_UNIT_X * 0.9f;
                NuiSel_Line(line, sizeof(line), gCharSel->formText, cell->form[i]); /* (section 44: the forms' names) */
                if (!line[0]) NuiSel_Line(line, sizeof(line), gCharSel->nameText, cell->form[i]);
                bw = chipW + 10.0f + Nui_Shout(line, -9999.0f, -9999.0f, 9.0f, 90.0f, 0, ink, 0);
                if (fx + bw > R - 14.0f) break;
                if (on) Ps_Rect(fx + 3.0f * PS_UNIT_X, fy0 + 3.0f, fx + bw + 3.0f * PS_UNIT_X, fy1 + 3.0f, NUI_RED, NUI_RED);
                Nui_Box(fx, fy0, fx + bw, fy1, 2.0f, ink, on ? ink : white);
                NuiSel_Chip(cell->form[i], fx + 2.0f * PS_UNIT_X, fy0 + 2.0f, fx + 2.0f * PS_UNIT_X + chipW, fy1 - 2.0f, PS_PLAIN, 0x80);
                Nui_Shout(line, fx + chipW + 6.0f, fy1 - 6.0f, 9.0f, 90.0f, 0, on ? white : ink, 0x80);
                fx += bw + 6.0f;
            }
        }
    }

    /* the foot: how many, and the prompts */
    Ps_Rect(L + 14.0f, 412.0f, R - 14.0f, 413.5f, ink, ink);
    if (!prep) { /* (no count while preparing) */
        char num[48];
        s32 k = 0, v = real, d[4], nd = 0;
        do { d[nd++] = v % 10; v /= 10; } while (v > 0 && nd < 4);
        while (nd > 0) num[k++] = (char)('0' + d[--nd]);
        num[k++] = ' ';
        for (i = 0; words[lang][2][i] && k < (s32)sizeof(num) - 1; i++) num[k++] = words[lang][2][i];
        num[k] = 0;
        Nui_Text(num, L + 14.0f, 428.0f, 7.0f, 0.0f, 0, ink, 0x80);
    }
    {
        f32 bx = R - 14.0f, w;
        w = Nui_Text(words[lang][1], bx, 428.0f, 6.5f, 0.0f, 2, NUI_RED, 0x80);
        bx -= w + 10.0f;
        Ps_Disc(bx, 425.0f, 6.5f, ink, ink);
        Ps_Button(2, bx, 425.0f, 13.0f);
        bx -= 22.0f;
        w = Nui_Text(words[lang][0], bx, 428.0f, 6.5f, 0.0f, 2, NUI_RED, 0x80);
        bx -= w + 10.0f;
        Ps_Disc(bx, 425.0f, 6.5f, ink, ink);
        Ps_Button(0, bx, 425.0f, 13.0f);
    }
    { /* the part that was set before, marked again (it is remembered, so a mark of its own goes in between) */
        s32 prev = Port_MenuPart(-1);
        if (prev == -1) Port_GsMarker(0x13); /* (none was set: the plain one) */
        else Port_MenuPart(prev);
    }
    Port_MenuPage(3); /* (back to the screen's own page for what is drawn after: the windows) */
}

/* A side's cursor on the grid (pad `pad`): the moves of the wider grid, in place of the game's seven columns.
   1 when a move was taken. */
s32 NuiSel_Move(s32 n, s32 pad) {
    CharSelSide *side = gCharSel->side[n];
    MChrCell *cells = gCharSel->cells[n];
    s32 rep = gPad[pad].gameRepeat, count, idx, to, k, cols = sNsCols, step;
    s16 list[MCHR_CELL_MAX];
    if (NuiSel_Active() && SelView_On() && (side->state == CHARSEL_ST_GRID || side->state == CHARSEL_ST_FORM) &&
        (gPad[pad].gamePressed & (PADG_L1 | PADG_R1))) { /* L1 / R1: the costume, seen on the model */
        s32 costume, count;
        if (NuiSel_ModelOf(n, &costume, &count) >= 0 && count > 1) {
            costume += (gPad[pad].gamePressed & PADG_L1) ? count - 1 : 1;
            side->colorPlate = costume % count;
            Snd_PlaySe(2, 0);
        }
        gPad[pad].gamePressed &= ~(PADG_L1 | PADG_R1);
        return 1;
    }
    if (!NuiSel_Active() || side->state != CHARSEL_ST_GRID || !(rep & 0xF)) {
        return 0;
    }
    count = NuiSel_List(n, list);
    if (NuiSel_NetCols(count) > 0) cols = NuiSel_NetCols(count); /* (online: not this window's shape) */
    idx = NuiSel_Pos(list, count, side->col + side->row * MCHR_COLS);
    if (count <= 1 || cols <= 0) return 0;
    if (idx < 0) idx = 0;
    to = idx; /* (positions in the list from here on) */
    if (rep & 3) { /* left / right: the next one that can be chosen, round the grid */
        step = (rep & 1) ? -1 : 1;
        for (k = 0; k < count; k++) {
            to = (to + step + count) % count;
            if (ChrGrid_IsSelectable(cells, list[to])) break;
        }
    } else { /* up / down: a row of the wider grid, in the same column (round), else the nearest to its left */
        s32 rows = (count + cols - 1) / cols, col = idx % cols, row = idx / cols;
        step = (rep & 8) ? -1 : 1;
        for (k = 0; k < rows; k++) {
            s32 c;
            row = (row + step + rows) % rows;
            for (c = col; c >= 0; c--) {
                s32 j = row * cols + c;
                if (j < count && ChrGrid_IsSelectable(cells, list[j])) { to = j; break; }
            }
            if (c >= 0) break;
        }
    }
    gPad[pad].gameRepeat &= ~0xF; /* (the game's own moves are not made too) */
    if (to == idx || !ChrGrid_IsSelectable(cells, list[to])) return 1;
    to = list[to];
    side->col = to % MCHR_COLS;
    if (side->row != to / MCHR_COLS) {
        side->row = to / MCHR_COLS;
        CharSel_SetRowChips(n);
    }
    side->chara = side->chip[side->col];
    CharSel_RequestFace(n);
    Snd_PlaySe(2, (rep & 3) ? 0 : (rep & 8) ? 2 : 1);
    return 1;
}
#endif
