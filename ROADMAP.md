# Roadmap

Goal: make the game feel modern to play while keeping the 1990 original
intact by default. Rough order, highest value first. Gamepad support is
explicitly out of scope.

## Quick wins
1. ~~**Quicksave / autosave**~~ (done): F5 quicksave and F9 quickload into a dedicated
   slot; autosave to its own slot on entering a new map. Never overwrite the
   player's manual slots.
2. ~~**Better save/load screen**~~ (done): show location, party leader, and
   date/time per slot; expose slots 6-9.
3. ~~**Display filters**~~ (done): runtime toggle between sharp pixels, hqx smoothing
   and a CRT-style look (hqx support already exists, behind HAVE_LIBHQX).
4. ~~**In-game settings**~~ (done): music volume, effects volume, display filter and
   fullscreen in a menu, saved to a settings file next to the exe.

## Medium
5. ~~**Journal**~~ (done): a scrollable log of every paragraph read, conversation and
   quest hint, saved alongside the save game. Opened with a key (J).
6. ~~**Map overlay**~~ (done): a full-screen map of explored areas (tools/maps2bmp.c
   and tools/ripmaps.c already render maps).
7. ~~**Mouse support**~~ (done): see docs/MOUSE_INPUT_PLAN.md. Menus and dialogs
   first, then click-to-move.

## Big
8. ~~**Correct CD music cues**~~ (done): read the original DOS executable from the disc
   to find which CD track it played for each script cue, combat start and
   combat win; ship that mapping as the default music.txt.
9. **Narrated paragraphs**: text-to-speech audio for para.dat paragraphs,
   generated offline and played when a paragraph is shown (optional).
10. **Volume II: The Two Towers**: the engine has partial, non-working
    `TTT` support.
11. **HD presentation layer**: draw the map at the window's real resolution
    with optional replacement art, keeping the original look as the
    default (F8, `hd` setting).
    - ~~Phase 0~~ (done): `tools/dumpart` dumps every tile and shape frame
      to PNG with a census; tile set ids (`map_get_tileset_id()`) and read
      accessors for the tile tables.
    - ~~Phase 1~~ (done): `map_display()` records a draw list
      (`drawlist.c`); `hd.c` redraws the map from it at window resolution
      with art from an `hd/` pack (tiles per set, palette-cycle frames,
      shape frames), falling back to the original pixels, and draws the
      rest of the screen over it. Identical to the sharp filter without a
      pack.
    - ~~Per-character shapes~~ (done): `hd/shapes/<character>/`, art from
      PixelLab via `tools/hdpack`.
    - ~~Map-cell art~~ (done): `hd/maps/<map>/<cx>_<cy>_<large>.png`, the
      ground painted per map cell (4x4 tiles) with no joins between tiles;
      used only while the cell has that large tile; `dumpart` writes each
      map's layout (`maps/<map>.txt`, `maps/<map>_cells.txt`).
    - ~~In-between walking frames~~ (done): `<shape>_<frame>_<sub>.png`
      and presents between game ticks while walking.
    - ~~Live 3D figures~~ (done): `hd/models/<character>.glb`, rigged
      models drawn by a software renderer (`hd3d.c`) in the sprite's
      place, with turning, walk/idle blending (`hd_models` setting).
    - ~~Live attacks~~ (done): `Attack_<d>` clips and `weapon_<bank>`
      meshes in the model replace the attack PNG and the original weapon
      overlay (dagger, sword, club; other weapons keep the overlay).
    - ~~Idle actions for live figures~~ (done): optional `Act<n>_<d>`
      clips (the hobbits: stretch, scratch head, look around), played
      at random times (6-20 s) while standing on the map, cut short by
      movement; never in dialogs, scripts, combat or fades.
    - ~~Props~~ (done): `hd/props/<map>/props.txt`, sprites
      rendered offline from 3D models (Blender, the figures' view and
      toon look) stood on the map and sorted with the characters by a
      sort line per sprite; `_clean` map-cell art without the painted
      objects (`hd_props` setting); props covering the party fade. Art
      for the whole of map 0 (the Shire: trees, bushes, hobbit holes,
      hedges, walls, woods).
    - ~~Indoor floors~~ (done): `tools/hdpack/paint_indoor.py` paints
      the indoor maps of tile set 10 (1, 3, 5, 7, 11) as map-cell art:
      planks, hall flagstones, cave earth, rock stones, snow and ice;
      walls, furniture, crates and ladders keep their pixels.
    - Planned: models for the Shire objects that are still painted
      (houses, mill, ruins, standing stones, gate), props for the other
      outdoor maps and for indoor/underground maps, models for other
      characters, more weapons and better attack poses (the blade is
      hidden attacking upward), a play test on Windows of everything
      since the 16-frame walk. State and tools: `docs/HANDOVER.md`.
    - Later phases (torch light falloff, ...) are not planned yet.
12. ~~**Talking without menus**~~ (done): click someone on the map to walk
    up and talk (`click_talk`, on by default); optional topic rows to
    click under "ABOUT WHAT?" (`talk_topics` = off | seen | all), built
    from the character's keyword table and what the journal says the
    player has read or asked (`topics.c`).
