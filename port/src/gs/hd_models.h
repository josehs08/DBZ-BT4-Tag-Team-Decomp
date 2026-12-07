/* HD models: the game's own geometry exported to glTF, and replacement geometry drawn in its place.
 *
 * Render-only. The game still computes every fight, animation and bone exactly as before; this file only changes
 * which triangles the renderer draws for a piece of a model. Online play, replays and saves are not affected, and
 * a player without the files sees the original models. See docs/port/hd_models.md for the artist's workflow.
 *
 * A "piece" is one batch of vertices the game sends to the vector unit: a strip of a fighter (two-bone skinned),
 * of an animated stage object, or of the stage itself. Each is identified by a hash of its vertex data, which is
 * the same in every frame and on every machine, so a replacement file found once keeps matching. */
#ifndef HD_MODELS_H
#define HD_MODELS_H
#include <stdint.h>

enum { HD_KIND_FIGHTER = 0, HD_KIND_OBJECT = 1, HD_KIND_STAGE = 2 };

/* A replacement: vertices in the program's own 48-byte layout (position + weight, normal or colour, s t 1) and a
   triangle list into them. */
typedef struct HdPiece {
    const float *verts;
    uint32_t count;
    const uint32_t *idx;
    uint32_t idxCount;
} HdPiece;

/* The kind of piece a vertex program 0 layer draws (gs_vu1.c): fighters for 0, 1, 2 and 5, objects for 3 and 4. */
int HdModels_KindOfLayer(int layer);

/* Each frame, for every batch drawn. Find: the replacement to draw instead, or NULL. Capture: kept for the export
   while one is asked for. consts: vertex program 0's constants as gs_draw.c arranges them (NULL for the stage),
   screen: the screen matrix (16 floats) of a stage batch, tex0: the GS TEX0 register the batch is textured with
   (0: untextured). Both are cheap when nothing is loaded and no export is pending. */
const HdPiece *HdModels_Find(int kind, const float *verts, uint32_t count);
void HdModels_Capture(int kind, int layer, const float *verts, uint32_t count, const float *consts, uint64_t tex0);
int HdModels_Capturing(void);
void HdModels_CaptureTexture(uint64_t tex0); /* every texture a draw asks for (gs_draw.c texture_get), for the texture export */
void HdModels_FrameEnd(void); /* writes a pending export, counts what was replaced */

/* Settings window (ui.cpp). */
int HdModels_Enabled(void);          /* setting "hd_models" (default 1): replacements drawn */
void HdModels_SetEnabled(int on);
int HdModels_Debug(void);            /* replaced pieces tinted green, to see that they match */
void HdModels_SetDebug(int on);
int HdModels_Pieces(void);           /* replacement pieces loaded */
int HdModels_Files(void);            /* .glb / .gltf files read */
unsigned HdModels_ReplacedLastFrame(void);
void HdModels_Reload(void);          /* read the folder again (after files were changed) */
void HdModels_RequestExport(int what); /* bit 0: fighters and objects, bit 1: the stage, bit 2: textures (pack names) */
const char *HdModels_ExportStatus(void); /* "" or what the last export did */
const char *HdModels_Folder(void);   /* where replacements are read from */
#endif
