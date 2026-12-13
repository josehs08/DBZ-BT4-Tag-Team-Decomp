# HD graphics pack

Everything on this page is optional and local. It changes only how this computer
draws the game: fighters, stages, lighting and textures. Battle logic, the disc
files and the network version stay the same, so players with HD graphics and
players with the original graphics can still fight online.

## Quality settings

**F1 > Video > Graphics quality** applies a preset (Low, Medium, High, Ultra).
Each preset sets internal resolution, frame interpolation, texture packs,
anisotropic filtering, sharpening and HD lighting together. The individual
settings below it can still be changed afterwards.

| Setting | Saved as | Override | Notes |
| --- | --- | --- | --- |
| Anisotropic filtering | `anisotropy` (1-16) | `BT3_ANISO` | Applies after a restart. Off in the performance renderer. |
| Sharpness | `sharpen` (0-100) | `BT3_SHARPEN` | Contrast-adaptive sharpening on the fight picture. |
| HD lighting | `hd_lighting` (0-100) | `BT3_HD_LIGHTING` | Native shading, rim light and colour. A mod's own look wins. Battles only, not menus. |
| HD models | `hd_models` (on/off) | `BT3_HD` | Uses the files in `hd/models`. |

## HD models

The game builds every fighter and stage piece from small meshes. Each piece is
identified by a hash of its original vertices. A replacement file names the
piece it replaces, and the renderer draws the new mesh in its place with the
original animation, so a model can have more polygons and better shapes while
the game still moves it.

### 1. Export the original pieces

1. Start a battle with the fighter or stage you want to improve.
2. Pause on a good frame and open **F1 > Video > HD models**.
3. Press **Export the fighters**, **Export the stage** or **Export this picture's textures**.

Files are written to `hd/export` next to the program (`BT3_HD_DUMP` picks another
folder):

- `bt4_fighters_<frame>.glb` and `bt4_fighters_<frame>.bt4`
- `bt4_stage_<frame>.glb` and `bt4_stage_<frame>.bt4`
- `textures_<frame>/<name>.png`

The `.glb` holds one node per piece, posed as on screen, with its texture
embedded. The `.bt4` file beside it stores the pose of each piece. Keep both.

### 2. Edit in Blender (or any glTF editor)

- Import the `.glb` (File > Import > glTF 2.0).
- Edit or remodel each piece in place. Do not move it away from its pose.
- **Keep every node's name** (`bt4_<kind>_<hash>`). The name is how the game
  finds the piece. Delete nodes you did not change.
- Keep the second UV map (`TEXCOORD_1`): its U value is the bone weight of each
  vertex for two-bone skinning. New vertices should copy the weight of the
  nearest original vertex.
- Keep the first UV map in the texture's layout, or paint a new texture.
- Export as glTF 2.0 (`.glb`), with UVs and normals.

### 3. Install

Copy the edited `.glb` and its `.bt4` file into `hd/models` next to the program
(subfolders are fine; `BT3_HD_MODELS` picks another folder). In the game press
**Read the folder again** in **F1 > Video > HD models**. The counters show how many files and
pieces loaded and how many were drawn last frame. **Tint replaced pieces green**
shows which parts of the picture come from your files.

## HD textures, menus and HUD

**Export this picture's textures** saves every texture used in the current picture with the
file name a texture pack uses. Menus, the HUD, portraits and effects are
textures too. Redraw an image at a higher resolution (2x, 4x...) with the same
name and put it in `textures` (see [texture packs](texture_packs.md)). Alpha is
saved as the console stores it (0-128 is fully transparent to fully opaque).

## New menus (test)

**F1 > UI > New menus (test)** replaces the disc's main menu and Duel menu with
ones drawn by the port (src/menu/port_native.c for the shared look,
`MainMenu_NativeRun` in src/menu/menu_a.c, `DuelMenu_NativeRun` in
src/menu/menu_g_b.c) using TrueType lines, sharp at any resolution. They list
the same entries and make the same choices; the game's own menus are used in
online sessions and when the option is off (`native_main_menu`,
`BT3_NATIVE_MENU`). Duel's "Battle settings" opens the disc's menu.

They are drawn in a manga style: paper, ink and screen tone with red accents,
the list on the left, a panel on the right with the entry's picture in ink
(grey with more contrast, whatever colours the PNG has) and a speech balloon
with the description and the prompts. Titles use the display face of
`fonts.tsv` (use 8: Bangers, SIL Open Font License); without one, the Menu font.

### Renders

Each entry can show a picture on the right: `renders/main_<n>.png` next to the
program, `n` the entry (0 to 10 in the disc's order, 11 Tenkaichi Budokai
Online). A missing file is simply not drawn. To make one from the game's own
models, run a battle with `BT4_CUTOUT=1` (only the fighters are drawn, over
magenta), take a screenshot (`BT3_SHOT`), and key it:

```sh
BT4_CUTOUT=1 BT3_DEMO=1 BT3_CHARA=<id> BT3_SHOT=60 ./BT4decomp
python3 port/tools/cutout_renders.py port/build/shots/gpu_00600.ppm renders/main_0.png --box x0,y0,x1,y1
```

### Character select renders

With the new menus on, the one-on-one character select shows each side's
character as a render of its 3D model in place of the disc's portrait:
`renders/chara_<id>_<costume>.png`, else `renders/chara_<id>.png`, next to the
program. A character without a file keeps its portrait. `port/tools/chara_renders.py`
makes them in a batch from an installed game, one demo battle per character:

```sh
python3 port/tools/chara_renders.py --ids 0-160 --box x0,y0,x1,y1
```

Make one with `--keep` first to choose `--box` from its screenshot.
`BT4_CHARA_RENDER=dx,dy,w,h` moves and sizes the box the render stands in
(from the portrait's place, in the screen's 512 x 448 pixels; default 0,0,256,290).

## Limits

- Real shadow maps are not implemented: stage geometry reaches the renderer in
  screen space, without the world positions a shadow map needs.
- Only the main menu and Duel have native versions so far, and the one-on-one character select shows renders; the other menus improve through textures.
- A replacement piece must keep the same skinning: two bones per piece.
