/*
 * HD models (hd_models.h): export of the game's geometry to glTF, and replacement geometry drawn in its place.
 *
 * Export. While an export is pending, every batch the vertex programs draw is kept (once per hash) with the
 * constants it was drawn with. At the end of the frame they are written as one binary glTF (.glb) per group, the
 * pieces placed as they stood in that frame (a fighter's two bones applied), with their textures as PNG, and a
 * sidecar text file (.bt4) that records, per piece, the bones and pivots of that frame. A fighter's piece also
 * carries its per-vertex bone weight in a second texture coordinate (TEXCOORD_1.x, "bt4_weight" in Blender).
 *
 * Replacement. Every .glb / .gltf below the folder hd/models next to the program (BT3_HD_MODELS names another) is
 * read with its sidecar. A node named bt4_<kind>_<hash> (Blender's ".001" suffixes are ignored) replaces the
 * piece with that hash. Its triangles are taken back from the pose of the export to the piece's own space with
 * the sidecar's bones, per vertex by its weight (p = M^-1 (P - t), M and t the weighted blend of the two bones'
 * affine maps), so the game's own vertex program animates them exactly as it animates the original.
 *
 * Only the picture changes: nothing here is read by the simulation.
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "hd_models.h"
#include "gs_internal.h"
#include "gs_texpack.h"
#define XXH_INLINE_ALL
#include "../../third_party/xxhash/xxhash.h"
#define CGLTF_IMPLEMENTATION
#include "../../third_party/cgltf/cgltf.h"

extern int Port_Setting(const char *name, int def);
extern void Port_SettingSave(const char *name, int value);
extern void Port_SettingsWrite(void);
/* miniz (compiled in net_update.c): PNG writing for the exported textures */
extern void *tdefl_write_image_to_png_file_in_memory(const void *pImage, int w, int h, int num_chans, size_t *pLen_out);
extern void mz_free(void *p);

#define VTX_FLOATS 12 /* one vertex: 3 quadwords */

/* ------------------------------------------------------------------------------------------- small helpers */
static uint64_t piece_hash(int kind, const float *verts, uint32_t count) {
    return XXH3_64bits_withSeed(verts, (size_t)count * VTX_FLOATS * sizeof(float), (uint64_t)(kind + 1) * 0x9E3779B97F4A7C15ull ^ count);
}

/* the bones as gs_draw.c hands them to shaders/vu0.vert: column-major 4 x 4 */
static void affine_apply(const float *m, const float *p, float *out) {
    int j;
    for (j = 0; j < 3; j++) out[j] = m[j] * p[0] + m[4 + j] * p[1] + m[8 + j] * p[2] + m[12 + j];
}
static void linear_apply(const float *m, const float *p, float *out) {
    int j;
    for (j = 0; j < 3; j++) out[j] = m[j] * p[0] + m[4 + j] * p[1] + m[8 + j] * p[2];
}

/* The weighted blend of the two bones (vu0.vert: mix(B (p - pivotB), A (p - pivotA), w)) as one affine map
   P = M p + t, with M a 3 x 3 in row-major order. */
static void blend_affine(const float *A, const float *B, const float *pa, const float *pb, float w, float M[9], float t[3]) {
    float ta[3], tb[3], la[3], lb[3];
    int r, c;
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++) M[r * 3 + c] = w * A[c * 4 + r] + (1.0f - w) * B[c * 4 + r];
    }
    linear_apply(A, pa, la);
    linear_apply(B, pb, lb);
    for (r = 0; r < 3; r++) {
        ta[r] = A[12 + r] - la[r];
        tb[r] = B[12 + r] - lb[r];
        t[r] = w * ta[r] + (1.0f - w) * tb[r];
    }
}
static int invert3(const float m[9], float out[9]) {
    double a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5], g = m[6], h = m[7], i = m[8];
    double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g, det = a * A + b * B + c * C;
    if (fabs(det) < 1e-12) return 0;
    out[0] = (float)(A / det); out[1] = (float)(-(b * i - c * h) / det); out[2] = (float)((b * f - c * e) / det);
    out[3] = (float)(B / det); out[4] = (float)((a * i - c * g) / det);  out[5] = (float)(-(a * f - c * d) / det);
    out[6] = (float)(C / det); out[7] = (float)(-(a * h - b * g) / det); out[8] = (float)((a * e - b * d) / det);
    return 1;
}
static void mul3(const float m[9], const float v[3], float out[3]) {
    int r;
    for (r = 0; r < 3; r++) out[r] = m[r * 3] * v[0] + m[r * 3 + 1] * v[1] + m[r * 3 + 2] * v[2];
}

/* A vertex's weight as the vertex program takes it (layer 4: rigid, the 4th word is a flag). */
static float vertex_weight(int layer, const float *v) {
    return layer == 4 ? 1.0f : v[3];
}

/* posed position and normal (fighters) of one original vertex */
static void pose_vertex(int kind, int layer, const float *c, const float *v, float P[3], float N[3]) {
    if (kind == HD_KIND_STAGE || c == NULL) {
        P[0] = v[0]; P[1] = v[1]; P[2] = v[2];
        N[0] = N[1] = N[2] = 0.0f;
        return;
    }
    {
        float M[9], t[3], w = vertex_weight(layer, v);
        blend_affine(&c[0], &c[16], &c[32], &c[36], w, M, t);
        mul3(M, v, P);
        P[0] += t[0]; P[1] += t[1]; P[2] += t[2];
        mul3(M, &v[4], N);
    }
}

static const char *base_folder(const char *leaf, char *out, size_t size) {
    const char *base = SDL_GetBasePath();
    SDL_PathInfo at;
    SDL_snprintf(out, size, "%s%s", base ? base : "", leaf);
    if (SDL_GetPathInfo(out, &at) && at.type == SDL_PATHTYPE_DIRECTORY) return out;
    SDL_snprintf(out, size, "%s", leaf);
    return out;
}

/* ------------------------------------------------------------------------------------------- replacements */
typedef struct Piece {
    uint64_t hash;
    float *verts;
    uint32_t count;
    uint32_t *idx;
    uint32_t idxCount;
} Piece;
#define TABLE_SIZE 16384 /* a power of two; at most half full */
static Piece *sPieces;
static int sPieceCount, sPieceCap, sFiles;
static int32_t sTable[TABLE_SIZE];
static int sLoaded, sReloadWanted, sEnabled = -1, sDebug;
static unsigned sReplaced, sReplacedLast;
static char sFolder[1024];

int HdModels_KindOfLayer(int layer) { return layer == 3 || layer == 4 ? HD_KIND_OBJECT : HD_KIND_FIGHTER; }
int HdModels_Enabled(void) {
    if (sEnabled < 0) sEnabled = getenv("BT3_HD") != NULL ? atoi(getenv("BT3_HD")) != 0 : Port_Setting("hd_models", 1) != 0;
    return sEnabled;
}
void HdModels_SetEnabled(int on) { sEnabled = on != 0; Port_SettingSave("hd_models", sEnabled); Port_SettingsWrite(); }
int HdModels_Debug(void) { return sDebug; }
void HdModels_SetDebug(int on) { sDebug = on != 0; }
int HdModels_Pieces(void) { return sPieceCount; }
int HdModels_Files(void) { return sFiles; }
unsigned HdModels_ReplacedLastFrame(void) { return sReplacedLast; }
void HdModels_Reload(void) { sReloadWanted = 1; }
const char *HdModels_Folder(void) {
    if (sFolder[0] == '\0') {
        if (getenv("BT3_HD_MODELS") != NULL) SDL_snprintf(sFolder, sizeof(sFolder), "%s", getenv("BT3_HD_MODELS"));
        else base_folder("hd/models", sFolder, sizeof(sFolder));
    }
    return sFolder;
}

static void table_clear(void) {
    int i;
    for (i = 0; i < sPieceCount; i++) { free(sPieces[i].verts); free(sPieces[i].idx); }
    sPieceCount = 0;
    sFiles = 0;
    memset(sTable, 0xFF, sizeof(sTable));
}
static Piece *table_find(uint64_t hash) {
    uint32_t h = (uint32_t)hash & (TABLE_SIZE - 1);
    while (sTable[h] >= 0) {
        if (sPieces[sTable[h]].hash == hash) return &sPieces[sTable[h]];
        h = (h + 1) & (TABLE_SIZE - 1);
    }
    return NULL;
}
static void table_add(const Piece *p) {
    uint32_t h = (uint32_t)p->hash & (TABLE_SIZE - 1);
    Piece *old = table_find(p->hash);
    if (old != NULL) { /* the same piece in two files: the later one wins */
        free(old->verts); free(old->idx);
        *old = *p;
        return;
    }
    if (sPieceCount >= TABLE_SIZE / 2) { free(p->verts); free(p->idx); return; }
    if (sPieceCount == sPieceCap) {
        sPieceCap = sPieceCap ? sPieceCap * 2 : 256;
        sPieces = realloc(sPieces, (size_t)sPieceCap * sizeof(Piece));
    }
    while (sTable[h] >= 0) h = (h + 1) & (TABLE_SIZE - 1);
    sPieces[sPieceCount] = *p;
    sTable[h] = sPieceCount++;
}

/* The sidecar: per piece the pose of the export. "p <hash> <kind> <layer> A[16] B[16] pa[3] pb[3] nlen" */
typedef struct Pose { uint64_t hash; int kind, layer; float c[40]; float nlen; } Pose;
static Pose *read_sidecar(const char *path, int *n) {
    FILE *f = fopen(path, "r");
    Pose *list = NULL;
    int cap = 0;
    char line[2048];
    *n = 0;
    if (f == NULL) return NULL;
    while (fgets(line, sizeof(line), f) != NULL) {
        Pose p;
        char *s = line + 2, *e;
        int i;
        if (line[0] != 'p' || line[1] != ' ') continue;
        memset(&p, 0, sizeof(p));
        p.hash = (uint64_t)strtoull(s, &e, 16); if (e == s) continue; s = e;
        p.kind = (int)strtol(s, &e, 10); if (e == s) continue; s = e;
        p.layer = (int)strtol(s, &e, 10); if (e == s) continue; s = e;
        for (i = 0; i < 40; i++) { p.c[i] = strtof(s, &e); if (e == s) break; s = e; }
        if (i < 40) continue;
        p.nlen = strtof(s, &e);
        if (e == s || !(p.nlen > 0.0f)) p.nlen = 1.0f;
        if (*n == cap) { cap = cap ? cap * 2 : 256; list = realloc(list, (size_t)cap * sizeof(Pose)); }
        list[(*n)++] = p;
    }
    fclose(f);
    return list;
}
static const Pose *pose_find(const Pose *list, int n, uint64_t hash) {
    int i;
    for (i = 0; i < n; i++) if (list[i].hash == hash) return &list[i];
    return NULL;
}

/* a node's piece: bt4_<kind>_<16 hex digits>, anything after it ignored */
static int node_piece(const char *name, int *kind, uint64_t *hash) {
    unsigned long long h;
    if (name == NULL || strncmp(name, "bt4_", 4) != 0 || name[4] < '0' || name[4] > '2' || name[5] != '_') return 0;
    if (sscanf(name + 6, "%16llx", &h) != 1) return 0;
    *kind = name[4] - '0';
    *hash = (uint64_t)h;
    return 1;
}

static const cgltf_accessor *attribute(const cgltf_primitive *p, cgltf_attribute_type type, int index) {
    cgltf_size i;
    for (i = 0; i < p->attributes_count; i++) {
        if (p->attributes[i].type == type && p->attributes[i].index == index) return p->attributes[i].data;
    }
    return NULL;
}

/* One node of a file into a replacement piece, back in the piece's own space. */
static int load_node(const cgltf_node *node, int kind, uint64_t hash, const Pose *pose) {
    Piece pc;
    float world[16], wn[9];
    cgltf_size pi;
    uint32_t total = 0, totalIdx = 0;
    const cgltf_mesh *mesh = node->mesh;

    if (mesh == NULL) return 0;
    if (kind != HD_KIND_STAGE && pose == NULL) {
        fprintf(stderr, "bt4 hd: %s: no pose in the .bt4 file beside it; skipped\n", node->name ? node->name : "?");
        return 0;
    }
    for (pi = 0; pi < mesh->primitives_count; pi++) {
        const cgltf_primitive *p = &mesh->primitives[pi];
        const cgltf_accessor *pos = attribute(p, cgltf_attribute_type_position, 0);
        if (p->type != cgltf_primitive_type_triangles || pos == NULL) continue;
        total += (uint32_t)pos->count;
        totalIdx += p->indices ? (uint32_t)p->indices->count : (uint32_t)pos->count;
    }
    if (total == 0 || totalIdx < 3) return 0;
    memset(&pc, 0, sizeof(pc));
    pc.hash = hash;
    pc.verts = calloc(total, VTX_FLOATS * sizeof(float));
    pc.idx = malloc(totalIdx * sizeof(uint32_t));
    if (pc.verts == NULL || pc.idx == NULL) { free(pc.verts); free(pc.idx); return 0; }
    cgltf_node_transform_world(node, world);
    {   /* the node's own transform on normals: its 3 x 3 (Blender's turn of the axes is a rotation) */
        int r, c;
        for (r = 0; r < 3; r++) for (c = 0; c < 3; c++) wn[r * 3 + c] = world[c * 4 + r];
    }
    for (pi = 0; pi < mesh->primitives_count; pi++) {
        const cgltf_primitive *p = &mesh->primitives[pi];
        const cgltf_accessor *pos = attribute(p, cgltf_attribute_type_position, 0);
        const cgltf_accessor *nrm = attribute(p, cgltf_attribute_type_normal, 0);
        const cgltf_accessor *uv = attribute(p, cgltf_attribute_type_texcoord, 0);
        const cgltf_accessor *wt = attribute(p, cgltf_attribute_type_texcoord, 1);
        const cgltf_accessor *col = attribute(p, cgltf_attribute_type_color, 0);
        uint32_t base = pc.count, k;
        cgltf_size i;
        if (p->type != cgltf_primitive_type_triangles || pos == NULL) continue;
        for (i = 0; i < pos->count; i++) {
            float P[4] = {0, 0, 0, 1}, Pw[3], N[4] = {0, 0, 0, 0}, Nw[3], T[2] = {0, 0}, W[2] = {1, 0}, C[4] = {1, 1, 1, 1};
            float *v = &pc.verts[(size_t)(base + i) * VTX_FLOATS];
            cgltf_accessor_read_float(pos, i, P, 3);
            affine_apply(world, P, Pw);
            if (nrm) { cgltf_accessor_read_float(nrm, i, N, 3); mul3(wn, N, Nw); } else { Nw[0] = Nw[1] = Nw[2] = 0.0f; }
            if (uv) cgltf_accessor_read_float(uv, i, T, 2);
            if (wt) cgltf_accessor_read_float(wt, i, W, 2);
            if (col) cgltf_accessor_read_float(col, i, C, col->type == cgltf_type_vec3 ? 3 : 4);
            if (kind == HD_KIND_STAGE) {
                v[0] = Pw[0]; v[1] = Pw[1]; v[2] = Pw[2]; v[3] = 1.0f;
            } else {
                float w = W[0] < 0.0f ? 0.0f : W[0] > 1.0f ? 1.0f : W[0], M[9], t[3], Mi[9], d[3], r[3];
                if (pose->layer == 4) w = 1.0f;
                blend_affine(&pose->c[0], &pose->c[16], &pose->c[32], &pose->c[36], w, M, t);
                if (!invert3(M, Mi)) { Mi[0] = Mi[4] = Mi[8] = 1.0f; Mi[1] = Mi[2] = Mi[3] = Mi[5] = Mi[6] = Mi[7] = 0.0f; }
                d[0] = Pw[0] - t[0]; d[1] = Pw[1] - t[1]; d[2] = Pw[2] - t[2];
                mul3(Mi, d, r);
                v[0] = r[0]; v[1] = r[1]; v[2] = r[2];
                v[3] = pose->layer == 4 ? 0.0f : w; /* (layer 4: the 4th word is a flag; 0 draws every triangle) */
                if (kind == HD_KIND_FIGHTER) {
                    /* a file's normals are of unit length; the game's had their own length, which the shading uses */
                    float len = sqrtf(Nw[0] * Nw[0] + Nw[1] * Nw[1] + Nw[2] * Nw[2]);
                    if (len > 0.0f) { Nw[0] *= pose->nlen / len; Nw[1] *= pose->nlen / len; Nw[2] *= pose->nlen / len; }
                    mul3(Mi, Nw, &v[4]);
                    v[7] = 0.0f;
                }
            }
            if (kind != HD_KIND_FIGHTER) { /* the colour of each vertex, 0..255 as the game keeps it */
                v[4] = C[0] * 255.0f; v[5] = C[1] * 255.0f; v[6] = C[2] * 255.0f; v[7] = C[3] * 255.0f;
            }
            v[8] = T[0]; v[9] = T[1]; v[10] = 1.0f; v[11] = 0.0f;
        }
        pc.count += (uint32_t)pos->count;
        if (p->indices) {
            for (i = 0; i < p->indices->count; i++) {
                k = (uint32_t)cgltf_accessor_read_index(p->indices, i);
                pc.idx[pc.idxCount++] = base + (k < pos->count ? k : 0);
            }
        } else {
            for (i = 0; i < pos->count; i++) pc.idx[pc.idxCount++] = base + (uint32_t)i;
        }
    }
    pc.idxCount -= pc.idxCount % 3;
    table_add(&pc);
    return 1;
}

static void load_file(const char *path) {
    cgltf_options opt;
    cgltf_data *data = NULL;
    char side[1200];
    Pose *poses;
    int npose = 0, used = 0;
    cgltf_size i;
    const char *dot = strrchr(path, '.');

    memset(&opt, 0, sizeof(opt));
    if (cgltf_parse_file(&opt, path, &data) != cgltf_result_success) { fprintf(stderr, "bt4 hd: cannot read %s\n", path); return; }
    if (cgltf_load_buffers(&opt, data, path) != cgltf_result_success) { fprintf(stderr, "bt4 hd: %s: buffers missing\n", path); cgltf_free(data); return; }
    SDL_snprintf(side, sizeof(side), "%.*s.bt4", (int)(dot ? dot - path : (long)strlen(path)), path);
    poses = read_sidecar(side, &npose);
    for (i = 0; i < data->nodes_count; i++) {
        const cgltf_node *n = &data->nodes[i];
        int kind;
        uint64_t hash;
        if (!node_piece(n->name, &kind, &hash) && !(n->mesh && node_piece(n->mesh->name, &kind, &hash))) continue;
        used += load_node(n, kind, hash, pose_find(poses, npose, hash));
    }
    free(poses);
    cgltf_free(data);
    sFiles++;
    fprintf(stderr, "bt4 hd: %s: %d pieces\n", path, used);
}

static SDL_EnumerationResult SDLCALL enum_dir(void *user, const char *dir, const char *name) {
    char path[1200];
    SDL_PathInfo info;
    size_t n = strlen(name);
    (void)user;
    SDL_snprintf(path, sizeof(path), "%s%s%s", dir, (dir[0] && dir[strlen(dir) - 1] != '/' && dir[strlen(dir) - 1] != '\\') ? "/" : "", name);
    if (!SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY) { if (name[0] != '.') SDL_EnumerateDirectory(path, enum_dir, NULL); return SDL_ENUM_CONTINUE; }
    if ((n > 4 && SDL_strcasecmp(name + n - 4, ".glb") == 0) || (n > 5 && SDL_strcasecmp(name + n - 5, ".gltf") == 0)) load_file(path);
    return SDL_ENUM_CONTINUE;
}

static void load_all(void) {
    uint64_t t0 = SDL_GetTicksNS();
    table_clear();
    sLoaded = 1;
    sReloadWanted = 0;
    SDL_EnumerateDirectory(HdModels_Folder(), enum_dir, NULL);
    if (sFiles > 0 || getenv("BT3_HD_LOG"))
        fprintf(stderr, "bt4 hd: %d replacement pieces from %d files in %s (%.1f ms)\n", sPieceCount, sFiles, HdModels_Folder(),
                (double)(SDL_GetTicksNS() - t0) / 1e6);
}

const HdPiece *HdModels_Find(int kind, const float *verts, uint32_t count) {
    static HdPiece out;
    Piece *p;
    if (!sLoaded) load_all();
    if (sPieceCount == 0 || !HdModels_Enabled()) return NULL;
    p = table_find(piece_hash(kind, verts, count));
    if (p == NULL) return NULL;
    sReplaced++;
    out.verts = p->verts; out.count = p->count; out.idx = p->idx; out.idxCount = p->idxCount;
    return &out;
}

/* ------------------------------------------------------------------------------------------- export */
typedef struct Kept {
    uint64_t hash;
    int kind, layer, image;
    uint32_t count;
    float *verts;
    float c[40]; /* A, B, pivot A, pivot B */
} Kept;
typedef struct Image { uint64_t tex0, texa; unsigned char *png; size_t size; } Image;
static int sExport, sExportFrames;
static Kept *sKept;
static int sKeptCount, sKeptCap;
static Image sImages[512];
static int sImageCount;
static char sStatus[256];
/* the texture export (bit 2): every texture drawn in the frame, as a pack would name it, the GS's alpha kept */
typedef struct PackTex { char name[64]; unsigned char *png; size_t size; } PackTex;
static PackTex *sPackTex;
static int sPackTexCount, sPackTexCap;
static uint64_t sPackSeen[4096];

void HdModels_RequestExport(int what) { sExport = what & 7; sExportFrames = 0; sStatus[0] = '\0'; memset(sPackSeen, 0, sizeof(sPackSeen)); }
const char *HdModels_ExportStatus(void) { return sStatus; }
int HdModels_Capturing(void) { return sExport != 0; }

void HdModels_CaptureTexture(uint64_t tex0) {
    uint32_t tbp = (uint32_t)(tex0 & 0x3FFF), tbw = (uint32_t)((tex0 >> 14) & 0x3F), psm = (uint32_t)((tex0 >> 20) & 0x3F);
    uint32_t tw = 1u << ((tex0 >> 26) & 15), th = 1u << ((tex0 >> 30) & 15), tcc = (uint32_t)((tex0 >> 34) & 1);
    uint32_t cbp = (uint32_t)((tex0 >> 37) & 0x3FFF), cpsm = (uint32_t)((tex0 >> 51) & 15), x, y, i, lut[256];
    uint32_t slot = (uint32_t)(XXH3_64bits(&tex0, 8) & 4095);
    char name[64];
    unsigned char *rgba;
    int k, bits = psm == 0x13 ? 8 : psm == 0x14 ? 4 : 32;
    if (!(sExport & 4) || tw > 1024 || th > 1024) return;
    if (sPackSeen[slot] == tex0 + 1) return; /* (seen this frame: most draws reuse the texture before them) */
    sPackSeen[slot] = tex0 + 1;
    if (!TexPack_Name(tbp, tbw, psm, tw, th, tcc, cbp, cpsm, name, sizeof(name))) return;
    for (k = 0; k < sPackTexCount; k++) if (strcmp(sPackTex[k].name, name) == 0) return;
    if (bits <= 8) {
        for (i = 0; i < (bits == 8 ? 256u : 16u); i++) {
            if (bits == 8) { uint32_t n = (i & 0xE7) | ((i & 8) << 1) | ((i & 0x10) >> 1); lut[i] = Gs_VramRead(cbp, 1, cpsm, n & 15, n >> 4); }
            else lut[i] = Gs_VramRead(cbp, 1, cpsm, i & 7, i >> 3);
        }
    }
    rgba = malloc((size_t)tw * th * 4);
    if (rgba == NULL) return;
    for (y = 0; y < th; y++) {
        for (x = 0; x < tw; x++) {
            uint32_t c = Gs_VramRead(tbp, tbw ? tbw : 1, psm, x, y);
            c = bits <= 8 ? lut[c & (bits == 8 ? 255 : 15)] : c; /* (a pack keeps the GS's own alpha: 0x80 opaque) */
            memcpy(&rgba[((size_t)y * tw + x) * 4], &c, 4);
        }
    }
    if (sPackTexCount == sPackTexCap) {
        sPackTexCap = sPackTexCap ? sPackTexCap * 2 : 256;
        sPackTex = realloc(sPackTex, (size_t)sPackTexCap * sizeof(PackTex));
    }
    SDL_snprintf(sPackTex[sPackTexCount].name, sizeof(sPackTex[0].name), "%s", name);
    sPackTex[sPackTexCount].png = tdefl_write_image_to_png_file_in_memory(rgba, (int)tw, (int)th, 4, &sPackTex[sPackTexCount].size);
    free(rgba);
    if (sPackTex[sPackTexCount].png != NULL) sPackTexCount++;
}

/* The texture a batch is drawn with, as the game's GS memory holds it now, to RGBA (alpha 0x80 = opaque made 255). */
static int image_for(uint64_t tex0) {
    uint32_t tbp = (uint32_t)(tex0 & 0x3FFF), tbw = (uint32_t)((tex0 >> 14) & 0x3F), psm = (uint32_t)((tex0 >> 20) & 0x3F);
    uint32_t tw = 1u << ((tex0 >> 26) & 15), th = 1u << ((tex0 >> 30) & 15), cbp = (uint32_t)((tex0 >> 37) & 0x3FFF);
    uint32_t cpsm = (uint32_t)((tex0 >> 51) & 15), x, y, i, lut[256];
    int bits = psm == 0x13 || psm == 0x1B ? 8 : psm == 0x14 || psm == 0x24 || psm == 0x2C ? 4 : 32;
    unsigned char *rgba;
    int k;
    if (tex0 == 0 || tw > 1024 || th > 1024) return -1;
    for (k = 0; k < sImageCount; k++) if (sImages[k].tex0 == tex0) return k;
    if (sImageCount == (int)(sizeof(sImages) / sizeof(sImages[0]))) return -1;
    if (bits <= 8) {
        for (i = 0; i < (bits == 8 ? 256u : 16u); i++) { /* as gs_draw.c reads a palette */
            if (bits == 8) { uint32_t n = (i & 0xE7) | ((i & 8) << 1) | ((i & 0x10) >> 1); lut[i] = Gs_Expand(Gs_VramRead(cbp, 1, cpsm, n & 15, n >> 4), cpsm); }
            else lut[i] = Gs_Expand(Gs_VramRead(cbp, 1, cpsm, i & 7, i >> 3), cpsm);
        }
    }
    rgba = malloc((size_t)tw * th * 4);
    if (rgba == NULL) return -1;
    for (y = 0; y < th; y++) {
        for (x = 0; x < tw; x++) {
            uint32_t c = Gs_VramRead(tbp, tbw ? tbw : 1, psm, x, y), a;
            unsigned char *o = &rgba[((size_t)y * tw + x) * 4];
            c = bits <= 8 ? lut[c & (bits == 8 ? 255 : 15)] : Gs_Expand(c, psm);
            a = (c >> 24) & 0xFF;
            a = a >= 0x80 ? 255 : a * 2;
            o[0] = (unsigned char)(c & 0xFF); o[1] = (unsigned char)((c >> 8) & 0xFF); o[2] = (unsigned char)((c >> 16) & 0xFF); o[3] = (unsigned char)a;
        }
    }
    sImages[sImageCount].tex0 = tex0;
    sImages[sImageCount].png = tdefl_write_image_to_png_file_in_memory(rgba, (int)tw, (int)th, 4, &sImages[sImageCount].size);
    free(rgba);
    if (sImages[sImageCount].png == NULL) return -1;
    return sImageCount++;
}

void HdModels_Capture(int kind, int layer, const float *verts, uint32_t count, const float *consts, uint64_t tex0) {
    uint64_t hash;
    int i;
    Kept *k;
    if (!sExport || count < 3) return;
    if (kind == HD_KIND_STAGE ? !(sExport & 2) : !(sExport & 1)) return;
    if (kind == HD_KIND_FIGHTER && layer != 0 && layer != 2) return; /* (the shading layers repeat layer 0's vertices) */
    hash = piece_hash(kind, verts, count);
    for (i = 0; i < sKeptCount; i++) {
        if (sKept[i].hash == hash) {
            if (sKept[i].image < 0 && tex0 != 0) sKept[i].image = image_for(tex0); /* (layer 2 first: untextured) */
            return;
        }
    }
    if (sKeptCount == sKeptCap) {
        sKeptCap = sKeptCap ? sKeptCap * 2 : 512;
        sKept = realloc(sKept, (size_t)sKeptCap * sizeof(Kept));
    }
    k = &sKept[sKeptCount];
    memset(k, 0, sizeof(*k));
    k->hash = hash; k->kind = kind; k->layer = layer; k->count = count;
    k->verts = malloc((size_t)count * VTX_FLOATS * sizeof(float));
    if (k->verts == NULL) return;
    memcpy(k->verts, verts, (size_t)count * VTX_FLOATS * sizeof(float));
    if (consts != NULL) { memcpy(k->c, consts, 16 * 4 * 2); memcpy(&k->c[32], &consts[32], 4 * 4); memcpy(&k->c[36], &consts[36], 4 * 4); }
    k->image = tex0 != 0 ? image_for(tex0) : -1;
    sKeptCount++;
}

/* growable text and binary buffers for the .glb */
typedef struct Buf { char *p; size_t n, cap; } Buf;
static void buf_put(Buf *b, const void *data, size_t n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->p = realloc(b->p, b->cap); }
    memcpy(b->p + b->n, data, n);
    b->n += n;
    b->p[b->n] = '\0';
}
static void buf_printf(Buf *b, const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = SDL_vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) buf_put(b, tmp, (size_t)(n < (int)sizeof(tmp) ? n : (int)sizeof(tmp) - 1));
}
static void buf_align(Buf *b, char pad) { while (b->n % 4) buf_put(b, &pad, 1); }

/* a strip as triangles, as gs_draw.c draws it (layer 4: a flagged vertex completes no triangle) */
static uint32_t strip_triangles(const Kept *k, uint32_t *out) {
    uint32_t i, n = 0;
    for (i = 0; i + 2 < k->count; i++) {
        if (k->layer == 4) { uint32_t flag; memcpy(&flag, &k->verts[(i + 2) * VTX_FLOATS + 3], 4); if (flag & 0xFFFF) continue; }
        out[n++] = i; out[n++] = i + 1; out[n++] = i + 2;
    }
    return n;
}

static int write_group(const char *folder, const char *stem, int stage) {
    Buf js = {0}, bin = {0}, side = {0};
    char path[1200];
    int i, nodes = 0, first = 1, *mat = calloc((size_t)sImageCount + 1, sizeof(int)), nmat = 0;
    FILE *f;
    uint32_t *tri = NULL, triCap = 0;
    /* materials: one per texture used by this group, plus one plain */
    for (i = 0; i <= sImageCount; i++) mat[i] = -1;
    buf_printf(&side, "bt4hd 1\n# The pose of each piece in %s.glb when it was exported. Keep this file beside the .glb.\n", stem);
    buf_printf(&js, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"BT4decomp HD export\"},\"scene\":0,");
    {   /* accessors and meshes are written as we go; keep their JSON in separate buffers */
        Buf acc = {0}, views = {0}, meshes = {0}, nodeJs = {0};
        int nacc = 0, nview = 0;
        for (i = 0; i < sKeptCount; i++) {
            const Kept *k = &sKept[i];
            uint32_t ntri, v;
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, nlen = 0.0f;
            size_t off;
            int m;
            if ((k->kind == HD_KIND_STAGE) != (stage != 0)) continue;
            if (triCap < k->count * 3) { triCap = k->count * 3; tri = realloc(tri, triCap * sizeof(uint32_t)); }
            ntri = strip_triangles(k, tri);
            if (ntri == 0) continue;
            /* positions (and normals or colours), uv, weight */
            buf_align(&bin, 0);
            off = bin.n;
            for (v = 0; v < k->count; v++) {
                float P[3], N[3];
                pose_vertex(k->kind, k->layer, k->kind == HD_KIND_STAGE ? NULL : k->c, &k->verts[v * VTX_FLOATS], P, N);
                buf_put(&bin, P, 12);
                for (m = 0; m < 3; m++) { if (P[m] < lo[m]) lo[m] = P[m]; if (P[m] > hi[m]) hi[m] = P[m]; }
            }
            buf_printf(&views, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", nview ? "," : "", off, (size_t)k->count * 12);
            buf_printf(&acc, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"VEC3\",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]}",
                       nacc ? "," : "", nview, k->count, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
            {
                int aPos = nacc++, aSecond, aUv, aW, aIdx;
                nview++;
                off = bin.n;
                for (v = 0; v < k->count; v++) {
                    const float *src = &k->verts[v * VTX_FLOATS];
                    float P[3], N[3], C[4];
                    if (k->kind == HD_KIND_FIGHTER) {
                        pose_vertex(k->kind, k->layer, k->c, src, P, N);
                        {
                            float len = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
                            nlen += len;
                            if (len > 0.0f) { N[0] /= len; N[1] /= len; N[2] /= len; } else { N[0] = 0.0f; N[1] = 1.0f; N[2] = 0.0f; }
                        }
                        buf_put(&bin, N, 12);
                    } else {
                        for (m = 0; m < 4; m++) { C[m] = src[4 + m] / 255.0f; C[m] = C[m] < 0 ? 0 : C[m] > 1 ? 1 : C[m]; }
                        buf_put(&bin, C, 16);
                    }
                }
                buf_printf(&views, ",{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", off, (size_t)k->count * (k->kind == HD_KIND_FIGHTER ? 12 : 16));
                buf_printf(&acc, ",{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"%s\"}", nview++, k->count, k->kind == HD_KIND_FIGHTER ? "VEC3" : "VEC4");
                aSecond = nacc++;
                off = bin.n;
                for (v = 0; v < k->count; v++) buf_put(&bin, &k->verts[v * VTX_FLOATS + 8], 8);
                buf_printf(&views, ",{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", off, (size_t)k->count * 8);
                buf_printf(&acc, ",{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"VEC2\"}", nview++, k->count);
                aUv = nacc++;
                off = bin.n;
                for (v = 0; v < k->count; v++) {
                    float w[2] = {k->kind == HD_KIND_STAGE ? 1.0f : vertex_weight(k->layer, &k->verts[v * VTX_FLOATS]), 0.0f};
                    buf_put(&bin, w, 8);
                }
                buf_printf(&views, ",{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", off, (size_t)k->count * 8);
                buf_printf(&acc, ",{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"VEC2\"}", nview++, k->count);
                aW = nacc++;
                off = bin.n;
                buf_put(&bin, tri, (size_t)ntri * 4);
                buf_printf(&views, ",{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34963}", off, (size_t)ntri * 4);
                buf_printf(&acc, ",{\"bufferView\":%d,\"componentType\":5125,\"count\":%u,\"type\":\"SCALAR\"}", nview++, ntri);
                aIdx = nacc++;
                if (k->image >= 0 && mat[k->image] < 0) mat[k->image] = nmat++;
                if (k->image < 0 && mat[sImageCount] < 0) mat[sImageCount] = nmat++;
                buf_printf(&meshes, "%s{\"name\":\"bt4_%d_%016llx\",\"primitives\":[{\"attributes\":{\"POSITION\":%d,\"%s\":%d,\"TEXCOORD_0\":%d,\"TEXCOORD_1\":%d},\"indices\":%d,\"material\":%d}]}",
                           nodes ? "," : "", k->kind, (unsigned long long)k->hash, aPos, k->kind == HD_KIND_FIGHTER ? "NORMAL" : "COLOR_0", aSecond, aUv, aW, aIdx,
                           mat[k->image >= 0 ? k->image : sImageCount]);
                buf_printf(&nodeJs, "%s{\"name\":\"bt4_%d_%016llx\",\"mesh\":%d}", nodes ? "," : "", k->kind, (unsigned long long)k->hash, nodes);
                nodes++;
            }
            nlen = k->kind == HD_KIND_FIGHTER && k->count ? nlen / (float)k->count : 1.0f;
            buf_printf(&side, "p %016llx %d %d", (unsigned long long)k->hash, k->kind, k->layer);
            for (m = 0; m < 40; m++) buf_printf(&side, " %.9g", k->c[m]);
            buf_printf(&side, " %.9g\n", nlen);
        }
        if (nodes == 0) { free(acc.p); free(views.p); free(meshes.p); free(nodeJs.p); free(js.p); free(bin.p); free(side.p); free(tri); free(mat); return 0; }
        /* images into the buffer, materials */
        {
            Buf mats = {0}, texs = {0}, imgs = {0};
            int ntex = 0, slot;
            for (slot = 0; slot < nmat; slot++) {
                int img = -1, j;
                for (j = 0; j <= sImageCount; j++) if (mat[j] == slot) img = j;
                if (img >= 0 && img < sImageCount) {
                    size_t off;
                    buf_align(&bin, 0);
                    off = bin.n;
                    buf_put(&bin, sImages[img].png, sImages[img].size);
                    buf_printf(&views, ",{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", off, sImages[img].size);
                    buf_printf(&imgs, "%s{\"name\":\"tex0_%016llx\",\"bufferView\":%d,\"mimeType\":\"image/png\"}", ntex ? "," : "",
                               (unsigned long long)sImages[img].tex0, nview++);
                    buf_printf(&texs, "%s{\"source\":%d,\"sampler\":0}", ntex ? "," : "", ntex);
                    buf_printf(&mats, "%s{\"name\":\"bt4_tex0_%016llx\",\"doubleSided\":true,\"alphaMode\":\"MASK\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":%d},\"metallicFactor\":0,\"roughnessFactor\":1}}",
                               slot ? "," : "", (unsigned long long)sImages[img].tex0, ntex);
                    ntex++;
                } else {
                    buf_printf(&mats, "%s{\"name\":\"bt4_plain\",\"doubleSided\":true,\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":1}}", slot ? "," : "");
                }
            }
            buf_printf(&js, "\"scenes\":[{\"nodes\":[");
            for (i = 0; i < nodes; i++) buf_printf(&js, "%s%d", i ? "," : "", i);
            buf_printf(&js, "]}],\"nodes\":[");
            buf_put(&js, nodeJs.p, nodeJs.n);
            buf_printf(&js, "],\"meshes\":[");
            buf_put(&js, meshes.p, meshes.n);
            buf_printf(&js, "],\"accessors\":[");
            buf_put(&js, acc.p, acc.n);
            buf_printf(&js, "],\"bufferViews\":[");
            buf_put(&js, views.p, views.n);
            buf_printf(&js, "],\"materials\":[");
            if (mats.p) buf_put(&js, mats.p, mats.n);
            buf_printf(&js, "]");
            if (ntex) {
                buf_printf(&js, ",\"samplers\":[{\"magFilter\":9728,\"minFilter\":9728}],\"textures\":[");
                buf_put(&js, texs.p, texs.n);
                buf_printf(&js, "],\"images\":[");
                buf_put(&js, imgs.p, imgs.n);
                buf_printf(&js, "]");
            }
            buf_align(&bin, 0);
            buf_printf(&js, ",\"buffers\":[{\"byteLength\":%zu}]}", bin.n);
            buf_align(&js, ' ');
            free(mats.p); free(texs.p); free(imgs.p);
        }
        free(acc.p); free(views.p); free(meshes.p); free(nodeJs.p);
    }
    (void)first;
    SDL_snprintf(path, sizeof(path), "%s/%s.glb", folder, stem);
    f = fopen(path, "wb");
    if (f != NULL) {
        uint32_t head[3] = {0x46546C67u, 2u, (uint32_t)(12 + 8 + js.n + 8 + bin.n)}, chunk[2];
        fwrite(head, 4, 3, f);
        chunk[0] = (uint32_t)js.n; chunk[1] = 0x4E4F534Au; fwrite(chunk, 4, 2, f); fwrite(js.p, 1, js.n, f);
        chunk[0] = (uint32_t)bin.n; chunk[1] = 0x004E4942u; fwrite(chunk, 4, 2, f); fwrite(bin.p, 1, bin.n, f);
        fclose(f);
        SDL_snprintf(path, sizeof(path), "%s/%s.bt4", folder, stem);
        f = fopen(path, "w");
        if (f != NULL) { fwrite(side.p, 1, side.n, f); fclose(f); }
    }
    free(js.p); free(bin.p); free(side.p); free(tri); free(mat);
    return f != NULL ? nodes : -1;
}

static void export_write(void) {
    char folder[1100], stem[64];
    int a = 0, b = 0, i;
    if (getenv("BT3_HD_DUMP") != NULL) SDL_snprintf(folder, sizeof(folder), "%s", getenv("BT3_HD_DUMP"));
    else {  /* hd/export next to the program (made if missing), else in the current directory */
        const char *base = SDL_GetBasePath();
        SDL_PathInfo at;
        SDL_snprintf(folder, sizeof(folder), "%shd", base ? base : "");
        SDL_CreateDirectory(folder);
        SDL_snprintf(folder, sizeof(folder), "%shd/export", base ? base : "");
        SDL_CreateDirectory(folder);
        if (!SDL_GetPathInfo(folder, &at) || at.type != SDL_PATHTYPE_DIRECTORY) {
            SDL_CreateDirectory("hd");
            SDL_snprintf(folder, sizeof(folder), "hd/export");
        }
    }
    SDL_CreateDirectory(folder);
    if (sExport & 1) { SDL_snprintf(stem, sizeof(stem), "bt4_fighters_%06u", gGsFrame); a = write_group(folder, stem, 0); }
    if (sExport & 2) { SDL_snprintf(stem, sizeof(stem), "bt4_stage_%06u", gGsFrame); b = write_group(folder, stem, 1); }
    if (sExport & 4) {
        char dir[1200], path[1300];
        FILE *f;
        SDL_snprintf(dir, sizeof(dir), "%s/textures_%06u", folder, gGsFrame);
        SDL_CreateDirectory(dir);
        for (i = 0; i < sPackTexCount; i++) {
            SDL_snprintf(path, sizeof(path), "%s/%s.png", dir, sPackTex[i].name);
            if ((f = fopen(path, "wb")) != NULL) { fwrite(sPackTex[i].png, 1, sPackTex[i].size, f); fclose(f); }
            mz_free(sPackTex[i].png);
        }
        SDL_snprintf(sStatus, sizeof(sStatus), "%d textures -> %s", sPackTexCount, dir);
        sPackTexCount = 0;
    } else
    SDL_snprintf(sStatus, sizeof(sStatus), "%d + %d pieces -> %s", a > 0 ? a : 0, b > 0 ? b : 0, folder);
    fprintf(stderr, "bt4 hd: export: %s\n", sStatus);
    for (i = 0; i < sKeptCount; i++) free(sKept[i].verts);
    sKeptCount = 0;
    for (i = 0; i < sImageCount; i++) mz_free(sImages[i].png);
    sImageCount = 0;
}

void HdModels_FrameEnd(void) {
    if (sReloadWanted) load_all();
    sReplacedLast = sReplaced;
    sReplaced = 0;
    if (sExport) {
        /* The first frame with something kept is written. A frame that drew nothing (a menu, the settings window
           over a paused fight) keeps the export pending for a while. */
        if (sKeptCount > 0 || sPackTexCount > 0) { export_write(); sExport = 0; }
        else if (++sExportFrames > 600) { SDL_snprintf(sStatus, sizeof(sStatus), "nothing was drawn"); sExport = 0; }
    }
}

/* The port's own main menu (src/menu/menu_a.c, MainMenu_NativeRun): the PC setting "native_main_menu",
   BT3_NATIVE_MENU wins. Here (host code) because the game's code cannot read an environment variable's text. */
int Port_NativeMainMenu(void) {
    const char *e = getenv("BT3_NATIVE_MENU");
    return e != NULL ? atoi(e) != 0 : Port_Setting("native_main_menu", 0) != 0;
}
