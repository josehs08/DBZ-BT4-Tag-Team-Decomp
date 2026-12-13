#include "common.h"
#include "port_variant.h"
#include "menu/menu_g.h"
#ifdef PORT
#include "plat_songs.h"
#include "battle/ai_brain.h"
extern int Port_NetSession(void); /* port/src/gs/net.c */
extern int Port_NetLobbyOwnerSide(void); /* port/src/gs/net.c: in a lobby's match, the owner's side; -1 otherwise */
#endif

/*
 * Duel_Main, 0x352CB8..0x352EC0: the handler of progress modes 38..41 (main-menu item 3, the duel mode).
 * Mode 38 is the duel menu, 39 and 40 are the two character selects that follow it (CharSel_Run and
 * TeamSel_Run, in earlier chunks; they write the battle setup), 41 is an empty screen. Returns non-zero
 * when the overlay has to return to the main executable (a battle was set up), zero to go back to the main
 * menu.
 */

extern s32 DuelMenu_Run(s32 section); /* 0x356090 (next chunk): the duel menu's frame loop */
extern s32 CharSel_Run(s32 section);  /* 0x348710: one-on-one character select; writes the battle setup */
extern s32 TeamSel_Run(s32 section);  /* 0x351508: team character select (team and DP battles); writes the battle setup */

s32 Duel_Mode41(s32 arg);


#ifdef PORT
/*
 * PC only: a duel menu of the port's own (include/menu/port_native.h), in place of the disc's movie when the native
 * menus are on (never online). The same three choices as DuelMenu_Input: who fights (1P vs CPU, 1P vs 2P, CPU vs CPU),
 * the kind of battle (single, team, DP) and, for a DP battle, the points limit; they are written where DuelMenu_Run
 * writes them, so the character selects that follow are the game's own. "Battle settings" opens the disc's menu,
 * which has the rules, stage and music.
 */
#include "sys/pad.h"
#include "menu/port_screen.h"
#include "menu/port_native.h"
#include "menu/tbo_art.h"
extern void Port_MenuPage(int screen);
extern int Port_MenuRenderSize(int n);

static const char *const sDnTitle[3] = {"Duel", "Duelo", "Duelo"};
static const char *const sDnTop[3][4] = {
    {"1P vs CPU", "1P vs 2P", "CPU vs CPU", "Battle settings"},
    {"1P vs CPU", "1P vs 2P", "CPU vs CPU", "Ajustes de combate"},
    {"1P vs CPU", "1P vs 2P", "CPU vs CPU", "Ajustes de luta"},
};
static const char *const sDnTopLine[3][5] = {
    {"Fight the computer.", "Fight a friend with a second controller.", "Watch two CPU fighters battle.",
     "Rules, stage and music of the duels.", "No second controller is connected."},
    {"Lucha contra la CPU.", "Lucha contra un amigo con un segundo mando.", "Mira c\xC3\xB3mo luchan dos personajes de la CPU.",
     "Reglas, escenario y m\xC3\xBAsica de los duelos.", "No hay un segundo mando conectado."},
    {"Lute contra a CPU.", "Lute contra um amigo com um segundo controle.", "Assista a uma luta entre dois lutadores da CPU.",
     "Regras, cen\xC3\xA1rio e m\xC3\xBAsica dos duelos.", "Nenhum segundo controle est\xC3\xA1 conectado."},
};
static const char *const sDnType[3][3] = {
    {"Single battle", "Team battle", "DP battle"},
    {"Combate individual", "Combate por equipos", "Combate DP"},
    {"Luta individual", "Luta em equipe", "Luta DP"},
};
static const char *const sDnTypeLine[3][3] = {
    {"One fighter each.", "Up to five fighters each.", "Teams built within a points limit."},
    {"Un luchador por bando.", "Hasta cinco luchadores por bando.", "Equipos formados con un l\xC3\xADmite de puntos."},
    {"Um lutador para cada lado.", "At\xC3\xA9 cinco lutadores para cada lado.", "Equipes montadas com um limite de pontos."},
};
static const char *const sDnDp[3] = {"DP 10", "DP 15", "DP 20"};
static const char *const sDnDpLine[3][3] = {
    {"Up to 10 points per team.", "Up to 15 points per team.", "Up to 20 points per team."},
    {"Hasta 10 puntos por equipo.", "Hasta 15 puntos por equipo.", "Hasta 20 puntos por equipo."},
    {"At\xC3\xA9 10 pontos por equipe.", "At\xC3\xA9 15 pontos por equipe.", "At\xC3\xA9 20 pontos por equipe."},
};
static const char *const sDnWords[3][2] = {{"Enter", "Back"}, {"Elegir", "Volver"}, {"Escolher", "Voltar"}};

/* 1 a battle was chosen (DUEL_PROG is set), 0 back to the main menu, 2 the disc's menu is wanted (settings). */
static s32 DuelMenu_NativeRun(void) {
    s32 lang = Nui_Lang(), level = 0, frames = 0, changed = 0, leaving = 0, result = 1, i;
    s32 sel[3];
    f32 selY;
    char path[96];

    sel[0] = DUEL_PROG->versus >= 0 && DUEL_PROG->versus < 4 ? DUEL_PROG->versus : 0;
    sel[1] = DUEL_PROG->battleType >= 0 && DUEL_PROG->battleType < 3 ? DUEL_PROG->battleType : 0;
    sel[2] = DUEL_PROG->dpLimit >= 0 && DUEL_PROG->dpLimit < 3 ? DUEL_PROG->dpLimit : 0;
    selY = Nui_SelStart(sel[0]);
    ColorFade_StartIn(0, 0, 0, 0x14);
    while (1) {
        s32 noPad2 = gPad[1].status == 0xFF, count = level == 0 ? 4 : 3, cur = sel[level];
        u32 dim = level == 0 && noPad2 ? 2u : 0u;
        const char *const *labels = level == 0 ? sDnTop[lang] : level == 1 ? sDnType[lang] : sDnDp;
        const char *line, *crumb;
        f32 in, slide, t, right;

        Gfx_BeginFrame();
        Pad_Update();
        Snd_Update();
        ColorFade_Update();
        if (!leaving && ColorFade_IsInDone()) {
            if (gPad[0].gameRepeat & (PADG_UP | PADG_DOWN)) {
                s32 step = (gPad[0].gameRepeat & PADG_UP) ? count - 1 : 1;
                cur = (cur + step) % count;
                if (level == 0 && noPad2 && cur == 1) cur = (cur + step) % count; /* (as DuelMenu_Input: skipped) */
                sel[level] = cur;
                changed = frames;
                Snd_PlaySe(1, 0);
            } else if (gPad[0].gamePressed & PADG_CROSS) {
                if (level == 0 && cur == 3) {
                    result = 2;
                    leaving = 1;
                    ColorFade_StartOut(0, 0, 0, 0x14);
                    Snd_PlaySe(1, 1);
                } else if (sel[0] == 1 && noPad2) {
                    Snd_PlaySe(1, 7);
                } else if (level == 0 || (level == 1 && cur == 2)) {
                    level++;
                    selY = Nui_SelStart(sel[level]);
                    changed = frames;
                    Snd_PlaySe(1, 1);
                } else {
                    DUEL_PROG->versus = sel[0];
                    DUEL_PROG->battleType = sel[1];
                    DUEL_PROG->dpLimit = sel[2];
                    leaving = 1;
                    ColorFade_StartOut(0, 0, 0, 0x14);
                    Snd_PlaySe(1, 1);
                }
            } else if (gPad[0].gamePressed & PADG_TRIANGLE) {
                if (level > 0) {
                    level--;
                    selY = Nui_SelStart(sel[level]);
                    changed = frames;
                } else {
                    result = 0;
                    leaving = 1;
                    ColorFade_StartOut(0, 0, 0, 0x14);
                }
                Snd_PlaySe(1, 2);
            }
        }
        count = level == 0 ? 4 : 3;
        cur = sel[level];
        dim = level == 0 && noPad2 ? 2u : 0u;
        labels = level == 0 ? sDnTop[lang] : level == 1 ? sDnType[lang] : sDnDp;
        line = level == 0 ? (cur == 1 && noPad2 ? sDnTopLine[lang][4] : sDnTopLine[lang][cur])
             : level == 1 ? sDnTypeLine[lang][cur] : sDnDpLine[lang][cur];
        crumb = level == 0 ? NULL : sDnTop[lang][sel[0]];
        if (level == 2) { /* (the whole way: who fights / DP battle) */
            Ps_Copy(path, sDnTop[lang][sel[0]], sizeof(path));
            Ps_Cat(path, " / ", sizeof(path));
            Ps_Cat(path, sDnType[lang][2], sizeof(path));
            crumb = path;
        }

        Port_MenuPage(52); /* (as the online screens: widescreen menus) */
        Ps_PageSet();
        Ps_SetShift(0);
        right = Nui_Right();
        t = frames - changed < 14 ? (f32)(frames - changed) / 14.0f : 1.0f;
        in = 1.0f - (1.0f - t) * (1.0f - t);
        slide = (1.0f - in) * -30.0f;
        Nui_Ground(frames);
        {   /* the panel on the right with the duel's picture (renders/main_3.png, as on the main menu) */
            static const char *const shout[3] = {"FIGHT!", "\xC2\xA1" "A PELEAR!", "LUTEM!"};
            f32 a = frames < 20 ? (f32)frames / 20.0f : 1.0f;
            Nui_Panel(TBO_RENDER_BASE + 3, Port_MenuRenderSize(3), shout[lang], a, (s32)(128.0f * a));
        }
        Nui_Heading(sDnTitle[lang], crumb);
        for (i = 0; i < 3 && level > 0; i++) { /* (the steps: a dot per level, the current one red) */
            f32 dx = Nui_X0() + Nui_ColW() - 6.0f - 10.0f * (f32)(2 - i);
            Ps_Disc(dx, 56.0f, 4.0f, NUI_INK, NUI_INK);
            Ps_Disc(dx, 56.0f, 2.8f, i <= level ? NUI_RED : NUI_PAPER, i <= level ? NUI_RED : NUI_PAPER);
        }
        Nui_List(labels, count, cur, dim, &selY, frames, slide, 0x80);
        Nui_Foot(line, sDnWords[lang][0], sDnWords[lang][1]);
        ColorFade_Draw();
        Port_MenuPage(0);
        File_Stub264D90();
        Gfx_EndFrame(1);
        Dma_Flush();
        frames++;
        if (leaving && ColorFade_IsFadingOut() && result != 2) {
            Bgm_FadeOutStep();
        }
        if (leaving && ColorFade_IsOutDone()) {
            break;
        }
    }
    sceGsSyncPath(0, 0);
    Dma_ResetBuffers();
    return result;
}

/* The duel menu: the port's own when the native menus are on, the disc's otherwise (and for the settings). */
static s32 DuelMenu_Choose(void) {
    if (Nui_Enabled()) {
        s32 r = DuelMenu_NativeRun();
        if (r != 2) {
            return r;
        }
        DUEL_PROG->versus = 3; /* (the disc's menu opens on "settings") */
    }
    return DuelMenu_Run(1);
}
#endif

/* Runs the duel mode's screens until one of them leaves the mode. */
#ifdef PORT
extern s32 gPortDuelRole;
extern s32 PortModMgr_Run(void);
extern s32 PortZw_Run(void);
#endif
s32 Duel_Main(void) {
    s32 bgm = 0;
    s32 done = 0;
    s32 result = 1;

    if (gMenuArc5 == NULL) {
        gMenuArc5 = File_LoadSync(gProgress->baseFile, NULL, 0);
    }
#ifdef PORT
    if (getenv("BT4_RENDER_TEST") && getenv("BT3_ZW_TEST")) gPortDuelRole = 3;
    if (gPortDuelRole == 3) { /* opened from the main menu's Z Warriors item: its screen, then back; it can leave for the
                                 character select (back to it after) or a test fight (its pause menu comes back) */
        s32 to;

        while (1) {
            Bgm_Play(0x10B16 + 2);
            to = PortZw_Run();
            Adx_StopAll();
            if (to != 2) {
                break;
            }
            CharSel_Run(2); /* (the real character select: the CUSTOM slot shows the warriors) */
            Adx_StopAll();
        }
        gPortDuelRole = 0;
        if (to == 1) { /* the test fight is set up: the Training runs it */
            gProgress->mode = 45;
            result = 1;
        } else {
            gProgress->mode = 4;
            result = 0;
        }
        done = 1;
    }
    if (gPortDuelRole == 2) { /* opened from the main menu's Mod Manager item: its screen, then back */
        Bgm_Play(0x10B16 + 2); /* "Innocent World" (the third piece of the music list) */
        if (PortModMgr_Run()) { /* left for a test fight: a training battle is set up; from it the Training is next */
            Adx_StopAll();
            gPortDuelRole = 0;
            gProgress->mode = 45;
            result = 1;
        } else {
            Adx_StopAll();
            gPortDuelRole = 0;
            gProgress->mode = 4;
            result = 0;
        }
        done = 1;
    }
#endif
    do {
        switch (gProgress->mode) {
        case 38:
            if (!bgm) {
                bgm = 1;
#ifdef PORT
                s32 track = PortSongs_SelectorTrack(NULL, 0);
                Bgm_Play(PORT_BGM_FILE(track));
#else
                Bgm_Play(DUEL_BGM);
#endif
            }
            {
#ifdef PORT
                s32 selection=DuelMenu_Choose(); /* (the new menus' duel menu when on; the disc's otherwise) */
#else
                s32 selection=DuelMenu_Run(1);
#endif
#ifdef PORT
                if(selection>=2){
                    extern s32 PortTagOffline_Run(s32,s32,s32);
                    Adx_StopAll();bgm=0;
                    if(PortTagOffline_Run(selection-1,38,0))done=1;
                    break;
                }
#endif
                if (selection) {
                Adx_StopAll();
                gProgress->mode = DUEL_PROG->battleType ? 40 : 39;
            } else {
                Adx_StopAll();
                bgm = 0;
                gProgress->mode = 4;
                result = 0;
                done = 1;
                }
            }
            break;
        case 39:
            if (CharSel_Run(2)) {
#ifdef PORT
                if (!Port_NetSession()) BtlAiMgr_ArmAdaptive();
#endif
                Adx_StopAll();
                bgm = 0;
                done = 1;
            } else {
                Adx_StopAll();
                bgm = 0;
                gProgress->mode = 38;
#ifdef PORT /* PC build, online session: there is no versus menu in it; going back leaves for the main menu, which
               ends the session (as cancelling the versus menu does). In a lobby's match only its owner can go back
               (menu_c_e.c, CharSel_PortLobbyHold): everyone is back in the lobby (port/src/gs/net_lobby.c). */
                if (Port_NetSession()) {
                    gProgress->mode = 4;
                    result = 0;
                    done = 1;
                }
#endif
            }
            break;
        case 40:
            if (TeamSel_Run(2)) {
#ifdef PORT
                if (!Port_NetSession()) BtlAiMgr_ArmAdaptive();
#endif
                Adx_StopAll();
                bgm = 0;
                done = 1;
            } else {
                Adx_StopAll();
                bgm = 0;
                gProgress->mode = 38;
#ifdef PORT /* PC build, online session: there is no versus menu in it; going back leaves for the main menu, which
               ends the session (as cancelling the versus menu does). In a lobby's match only its owner ends the
               session (port/src/gs/net_lobby.c), as from the character select; the team select goes back on the
               first pad alone, so another's going back opens it again. */
                if (Port_NetSession() && Port_NetLobbyOwnerSide() > 0) {
                    gProgress->mode = 40;
                } else if (Port_NetSession()) {
                    gProgress->mode = 4;
                    result = 0;
                    done = 1;
                }
#endif
            }
            break;
        case 41:
            if (Duel_Mode41(0)) {
                Adx_StopAll();
                bgm = 0;
                done = 1;
                gProgress->mode = 39;
            } else {
                Adx_StopAll();
                bgm = 0;
                gProgress->mode = 39;
            }
            break;
        }
        sceGsSyncPath(0, 0);
    } while (!done);
    if (gMenuArc5 != NULL) {
        Heap_Free(gMenuArc5);
        gMenuArc5 = NULL;
    }
    return result;
}

/* The screen of mode 41: nothing; reports "done". */
s32 Duel_Mode41(s32 arg) {
    return 1;
}
