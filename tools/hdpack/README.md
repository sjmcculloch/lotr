# hdpack: making HD art for the engine's HD renderer

The HD renderer (F8, `hd` setting) draws art from a pack in `hd/` next to
the exe (or `$LOTR_HD`):

    hd/tiles/<set>/<id>.png                  map tiles
    hd/shapes/<shape>_<frame>.png            character shapes, all characters
    hd/shapes/<character>/<shape>_<frame>.png  one character only (first)
    hd/maps/<map>/<cx>_<cy>_<large>.png      the ground of a map, per cell

These tools make such a pack. They are Python 3, standard library only (no
PIL, no ffmpeg), except `paint_indoor.py`, `paint_wilds.py` and `paint_lands.py`, which need numpy
(`apt install python3-numpy`).

| file                    | what it does                                        |
|-------------------------|-----------------------------------------------------|
| `generate_character.py` | create/animate a character with PixelLab, wait, download its frames |
| `build_character.py`    | fit one character's frames to the game: 24 HD shape frames |
| `build_all.py`          | rebuild every character listed in `characters.json` |
| `characters.json`       | the recipe of each character (prompts, PixelLab id, fitting settings) |
| `make_test_tiles.py`    | labelled 4x test tiles for one tile set             |
| `paint_map.py`          | paint a map's ground as seamless map-cell art (Shire rules) |
| `paint_rooms.py`        | then the insides of the houses on it: plank floors, the original's walls and furniture |
| `paint_wilds.py`        | then what is left of the original outdoors: rivers with their banks, boulders, ruins; writes the moving water's files (numpy) |
| `paint_lands.py`        | the outdoor maps of the later regions in one go: Rivendell (6), Lothlórien (10), Dol Guldur (12) (numpy) |
| `paint_edges.py`        | forest where the map ends in black (outdoor maps; numpy) |
| `paint_slopes.py`       | the round hills shaded as mounds (maps 2, 4, 6, 10, 12; numpy) |
| `paint_leftovers.py`    | lava, coals, holes, cave stones and ferns, the wall of ice (numpy) |
| `paint_caves.py`        | clean cave edges with a rim of boulders, snow drifts (indoor maps; numpy) |
| `paint_ground.py`       | grass and roads without repetition (map 0; numpy, ffmpeg) |
| `paint_mood.py`         | Dol Guldur's own colours (maps 12, 13; numpy) |
| `whole_map.py`          | shrink a map's painted cells to `maps/<map>/whole.png` for the simple bar's round map (run it last) |
| `swing_up.py`           | turn the sword arm of a model's `Attack_0` out, so a blade swung upwards shows beside the body (needs numpy) |
| `walk_trees.py`         | which ground under the crowns of the HD trees can be walked (`props/<map>/walk.txt`) |
| `paint_indoor.py`       | paint the indoor maps (sets 10 and 314): planks, flagstones, cave earth, stones, snow and ice (numpy) |
| `stonework.py`          | the halls' walls, pillars, torches, bridges, tombs, stairs, gates, doors, carpets and pictures, used by `paint_indoor.py` |
| `pixellab.py`           | minimal client for PixelLab's MCP server (module + CLI) |
| `pngio.py`, `recipes.py`| PNG reader/writer, recipe loader                    |

## Keep the art out of the repo

The repo is public. The game's art is Interplay's, and art generated from it
or for it does not belong here either. Keep all of these **outside** the
work tree, e.g. next to the game:

    C:\games\lotr\artdump\      dumpart output (original art + census)
    C:\games\lotr\hd-source\    PixelLab frames, one folder per character
    C:\games\lotr\hd\           the installed pack

Only the tools and the recipes (`characters.json`: prompts, ids, settings)
are kept in git.

## Workflow

1. **Dump the original art** (once): `tools/dumpart <artdump dir>`. It
   writes `shapes/<shape>_<frame>.png`, `tiles/<set>/<id>.png` and
   `census.txt` / `census.csv`; the census lists every character with its
   id and `shape_id`.

2. **Generate** a character with PixelLab (https://www.pixellab.ai). The
   token is read from `$PIXELLAB_TOKEN` or from the `pixellab` MCP server
   in the Claude Code config (`~/.claude.json`); it is never printed.
   `create` and `animate` **spend generations** (observed: create 2, a
   4-direction walk 12, a 4-direction v3 attack 4 = 18 per character);
   `-n` prints the request without sending it. `status`, `wait`, `download`
   and `pixellab.py --list` are free.

       ./generate_character.py create --recipe frodo     # prints the new id
       # put the id into characters.json as pixellab_id, then
       ./generate_character.py wait --recipe frodo
       ./generate_character.py animate --recipe frodo walk
       ./generate_character.py animate --recipe frodo attack
       ./generate_character.py wait --recipe frodo --animations walk attack
       ./generate_character.py download --recipe frodo --out <hd-source>/frodo

   Without a recipe: `create --name N --description D [--size 60]
   [--view "high top-down"]`, `animate <id> walk --template
   walking-4-frames`, `animate <id> attack --action "..." --frames 4`.
   PixelLab runs at most 8 jobs at once, one per direction, so walk in 4
   directions for two characters fills it; `animate` then waits and retries
   by itself. If an animation name was requested twice, `download` uses the
   first group listed and says so (`--group <id>` picks another).

   Look at the frames before going on; regenerate (and pay again) if the
   character is wrong. A different attack frame is often enough: see
   `--attack` below.

3. **Build** the HD frames:

       ./build_character.py --orig <artdump>/shapes --source <hd-source>/frodo \
           --out <hd>/shapes/160 [--slant 0.4] [--shadow 12] \
           [--attack "south:south:4,east:west:3:flip"]

   or every character of `characters.json` at once:

       ./build_all.py --orig <artdump>/shapes --sources <hd-source> --hd <hd>

   The build is deterministic: the same source frames give byte-identical
   PNGs.

4. **Copy** `<hd>/shapes/<character>/` into the game's `hd/shapes/`
   (or point `$LOTR_HD` at the build) and look at it in the game with F8.

For tiles, `make_test_tiles.py --dump <artdump> --hd <hd> --set 2` writes
every tile of set 2 scaled 4x with a white edge line and its id, which shows
where each tile ends up (palette-cycling tiles are left out).

## Map-cell art (seamless ground)

Per-tile art (`hd/tiles`) cannot know its neighbours, so a tile id reused
all over a map shows joins. Map-cell art is painted for the whole map at
once and cut into cells:

- A map is 64x64 cells; a cell is 4x4 tiles, 128x128 game pixels. Paint
  the map (or a part) at e.g. 4x, 512x512 per cell, and save each cell as
  `hd/maps/<map>/<cx>_<cy>_<large>.png` (decimal, no leading zeros, lower
  case `.png`). Any size per cell; drawn scaled (linear) to 128x128.
- `<large>` is the cell's large tile id. `tools/dumpart` writes
  `maps/<map>.txt` (first line `<map> <set> 256 256`, then one line of
  tile ids per tile row) and `maps/<map>_cells.txt` (first line
  `<map> <set> 64 64`, then one line of large tile ids per cell row: the
  `<large>` to put in the names). The engine uses a file only while the
  cell still has that large tile, so art made for another map layout is
  ignored, not drawn in the wrong place.
- Transparent pixels show the original tiles under them (with their
  palette cycling, so leave water transparent to keep it moving). They do
  not show `hd/tiles` art: cell art wins over tile art for the whole cell.
- Night darkens cell art like tile art. Characters and the rest are drawn
  over it as usual.
- `lotr.log` says `lotr: hd: map <map>: <n> cell files in ...` when a map
  with a folder is first drawn; an unreadable file is reported once.

Each visible cell is drawn as one quad, so there are no seams inside a
cell. Between two cells the linear scaling cannot blend across the file
edge; paint across the cut (one big image, then slice) and the edges match.

## Painting a map's ground

`paint_map.py` paints the ground of a whole map with four seamless
textures (grass, dirt, leaves, stone) and writes it as map-cell art. Why
whole-map: per-tile art shows joins, because each tile id is reused next to
many different neighbours and one picture per id cannot fit them all.
Painting the map itself, in map coordinates, has nothing to join.

1. **Dump** the art and the map layouts: `tools/dumpart <artdump>`
   (`tiles/`, `census.csv`, `maps/`). A dump made before dumpart wrote
   `maps/` can still be used with `--maps <dir>` pointing at a newer one.

2. **Textures**: four small seamless squares, outside the repo. One way:
   PixelLab's `create_topdown_tileset`, standard mode, tile size 32 (1
   generation), e.g. lower "grass", upper "dirt path". The sheet is a
   Wang set; take the all-lower and all-upper base tiles out of it using
   the bounding boxes in the tileset's metadata, or pass the sheet and
   crop with `@x,y,size`.

3. **Paint**:

       ./paint_map.py --dump <artdump> --hd <hd> --map 0 \
           --grass <tex>/sheet.png@0,96,32 --dirt <tex>/sheet.png@64,32,32 \
           --leaves <tex>/sheet2.png@0,96,32 --stone <tex>/stone.png \
           [--cells cx0 cy0 cx1 cy1] [--tone 0.66] [--jobs 14]

   `--cells` paints a few cells to try settings; `--tone` sets how bright
   the textures come out. The output is deterministic.

4. **Copy** `<hd>/maps/<map>/` into the game's `hd/maps/` and look with F8.

What the painter does, per cell, on the cell plus one tile of its real
neighbours (so two cells agree where they meet):

- classes each original pixel by colour as grass, dirt, leaves, stone or
  nothing (black, water blue), blurs the classes into weights and paints
  the strongest one's texture, sampled in map coordinates; 32x32 textures
  are flipped / transposed per repeat to hide the repetition;
- shades it by the original's blurred brightness and darkens the rim where
  two classes meet, then applies `--tone`;
- keeps the original pixels (brightened, blocky) where the original is
  busy detail (flowers, fences, houses), stone, dark red-brown (wood,
  round doors) or has no class;
- leaves palette-cycling tiles transparent, so water still moves; a cell
  made only of them gets no file.

Sizes observed for the Shire (map 0, 64x64 cells): 4096 files, about
340 MB, about 7 minutes on 14 processes.

Limitations:

- The colour rules and constants (top of `paint_map.py`) were tuned for
  Vol. I tile set 2, the Shire, only. Other tile sets need their own.
- They are heuristics: a few stray dots of the original stay where a
  pixel was taken for detail.
- It takes the floorboards inside houses for dirt and paints over the
  furniture: run `paint_rooms.py` over its cells.
- Animated (palette-cycling) tiles are left transparent: the engine shows
  the original tiles there, not painted art. Rivers: `paint_wilds.py`.

## Painting rivers, boulders and ruins

    ./paint_wilds.py --dump <artdump> --hd <hd> --map 2 --out <new hd> \
        --grass <png[:size]> --dirt <png> --leaves <png> \
        [--tone 0.66] [--props-walls 320-344,353] [--cells cx0 cy0 cx1 cy1]

goes over the cells in `<hd>/maps/<map>` (plain and `_clean`) and writes
the changed ones to `<new hd>/maps/<map>`, with the textures paint_map.py
was given. Water is left clear, and `water.txt` (a line `cx cy mask` per
cell, one bit per tile, left to right, top to bottom) and `water.png` (512x512,
seamless; colour the water, alpha its ripples) tell the engine to draw its
moving water there. `--props-walls` names tiles whose boulders are props
on that map. Afterwards run `whole_map.py`.

## Painting the indoor maps

`paint_indoor.py` is the same idea for the indoor and underground maps of
tile set 10 (maps 1, 3, 5, 7, 11: hobbit houses, Bag End, halls, caves). It
needs no textures; its materials are drawn procedurally in map
coordinates:

- **floor** (the brown speckle of houses): wooden planks running east-west;
- **hall floor** (the fine dark cobbles inside grey-walled halls):
  square-cut flagstones, so a built hall reads apart from the rock;
- **rock** (the grey lumps around everything): rounded stones with cracks;
- **cave floor** (near-black, with brown flecks; also dithered black cave
  mouths): dark packed earth with pebbles, its edge decided between game
  pixels so it runs smooth;
- **snow** and **ice** (map 7's pale lavender area, found by its tiles,
  452-493, since walls share its colours): snow drifts on the raised ice,
  a cracked ice sheet on the walkable floor. Its two ladders are drawn in
  the same colours; the pixels where a ladder tile differs from the plain
  tile under it (455) stay.

Tile set 314 (maps 9, Moria, and 13, Dol Guldur) is the same drawing in
bluish greys: its colours are translated to set 10's to tell the materials
apart, and painted in its own tones. Tombs, wells and pits carved in the
floor's own greys keep their pixels (they differ from the plain floor
tile), Dol Guldur's eyes are cut into the flagstones, and Moria's lake is
moving water (`water.txt`, see above).

Each is shaded by the original's blurred brightness (sampled between game
pixels, so there are no 4x4 steps), so the shadows walls cast stay.

The walls of the halls (`stonework.py`; `--old-walls` keeps the original's)
are found by their colours and drawn anew: dressed stones along the top, two
courses of blocks on the face, their joints along the drawing's 45 degree
slant, and a shadow at the foot. Pillars, wall torches (a hole is left where
the flame's palette cycles) and plank bridges are drawn too, and tombs are cut
out exactly along their stone. Stairs get worn steps and rope rails, and
gates, wooden doors, carpets, wall pictures and Moria's red basins are drawn
in place of the original's. Furniture and crates keep their original pixels
(the installed pack hides them under props); other palette-cycling tiles (fire,
water, lava) are left transparent so they still move.

    ./paint_indoor.py --dump <artdump> --hd <hd> --map 1 \
        [--cells cx0 cy0 cx1 cy1] [--margin 4 2] [--tone 0.8] [--jobs 14]

Most of an indoor map is plain rock (large tile 0) that the view never
reaches. A plain-rock cell is painted only within `--margin` cells
(default 4 across, 2 up and down) of anything else: the widest view, 864
px, shows 3.4 cells to each side of the leader and 0.8 up and down.

It works on whole arrays with numpy, in the same order of operations as
the plain per-pixel loop it replaced, and its output was checked byte
for byte against that loop; about 15x faster. All five maps are about
5,000 cells and 0.8 GB. `/tmp` in WSL is a RAM disk: write `--hd` to a
folder on a real disk.

Pitfalls the rules handle (each was seen on a real map):

- Crates are solid blocks of the floor's own browns. Planks grow only
  from where a 19x19 square is almost all floor colour or black (black:
  the dithered shadows furniture casts), never from a stack of crates.
- The black specks of the original floor touching a wall would stay as
  black dots; a black pixel with no black neighbour, touching floor, is
  floor.
- The cave floor's colours are all in the rock palette; it is told apart
  by having almost no light grey and no black.

Limitations:

- The colours are tuned for tile set 10. Maps 9 and 13 (set 314) are not
  covered.
- A plinth's light bevel is partly painted over.

## What was learned fitting the hobbits

The original sprites are 24x24, drawn at a slant with a drop shadow. A
generated figure only looks like it belongs when it copies that:

- **Size.** PixelLab's `size` is the canvas, not the figure. At `size` 60
  with view `high top-down` the body comes out about 14 game pixels tall
  (56 HD pixels), like the originals; larger sizes made giants.
- **Slant, not rotation.** The original art is an oblique projection: the
  feet are level and every row above them is shifted left in proportion to
  its height (0.4 px per px). `build_character.py` does exactly that, in
  whole pixels, so the pixel art stays crisp. Rotating the image instead
  tilts the feet and blurs or breaks the outline.
- **Shadow.** The original drop shadow is the figure's own silhouette in
  black, 3 game pixels (12 HD pixels) up and to the left, drawn under it.
- **One anchor per direction.** PixelLab centres every frame on its canvas,
  and the canvas is larger for animations. Each frame is centred on the
  same work canvas and moved by one fixed offset per direction, computed
  from the standing frame: its bounding box centre and feet line are
  matched to the original standing frame's (whose box includes its
  shadow). Anchoring each frame on its own makes the figure jitter.
- **Prompts.** Describe the figure "seen from high above", looking down at
  the path, eyes hidden under the fringe, so it does not look up at the
  viewer. The descriptions in `characters.json` are the ones used.
- **Attack poses.** The v3 attack animation is uneven between directions.
  `--attack` picks the frame per direction, from any direction, optionally
  mirrored: `dir:source dir:frame[:flip]`, comma separated, e.g. Sam's
  `south:south:4,east:west:3:flip`. Directions not named use frame 3.

## Output layout

A character with census `shape_id` s uses shapes 6s .. 6s+5:

| shape  | meaning   | frames                                  |
|--------|-----------|-----------------------------------------|
| 6s+0   | walk up   | 0-3                                      |
| 6s+1   | walk right| 0-3                                      |
| 6s+2   | walk down | 0-3                                      |
| 6s+3   | walk left | 0-3                                      |
| 6s+4   | attack    | frame = direction (0 up, 1 right, 2 down, 3 left) |
| 6s+5   | standing  | frame = direction                        |

PixelLab directions map north = up, east = right, south = down, west = left.
All four hobbits (characters 160 Frodo, 161 Sam, 162 Pippin, 163 Merry) have
shape_id 0, so they share shapes 0-5 and need per-character folders.

## Adding another character

1. Find its id and `shape_id` in the census ("Characters" section).
2. Add an entry to `characters.json`: `source` (folder name), `character`,
   `shape_id`, `name`, `description`; override `size`, `slant`, `attack`
   etc. as needed.
3. Generate, download, build as above; set `pixellab_id` once known, so
   the recipe records how the art was made.

Limitations:

- Frame size is taken from the original standing frame of each direction
  (4x its size), so 32x32 or 25-wide shapes (`liblotr/shapes_param.h`:
  wolves, elves, dwarves) get 128x128 / 100-wide frames. But the anchor,
  the slant of 0.4, the 12 px shadow and the size of 60 were only tuned on
  the 24x24 hobbits; check other characters in the game.
- Composite shapes (the Balrog, 12 shapes) and riders' horse shapes are not
  handled; neither are combat weapon shapes.
- All six shapes are assumed to have 4 frames, as every character in Vol. I
  does.
- `wait` decides that PixelLab is still busy by looking for words such as
  "processing" or "pending" in `get_character`'s text, the only status the
  server reports per animation.
