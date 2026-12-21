# Handover

State of the work at the end of the session of 2026-12-21. `CLAUDE.md` has
the engine facts and `ROADMAP.md` the plan; this file says where things
stand and where the things that are not in the repo live.

## Where it stands

- Branch `play`, pushed to `origin`. The engine side of roadmap item 11 is
  done up to live attacks: in-between walking frames, live 3D figures, idle
  actions, live attacks with the model's own weapon, props with fading over
  the party.
- Scott's install (`C:\games\lotr`) runs the Windows build of `77e7fec`
  (later commits are docs only).
- Installed art, all outside the repo:
  - `hd\models\160-163.glb/.json`: the four hobbits with walk, idle, three
    idle actions, attack, and thick dagger / sword / club.
  - `hd\shapes\160-163`: 72 PNGs each (16-frame walk), used when
    "HD 3D figures" is off or a model does not cover a frame.
  - `hd\props\0`: 4,172 images, 5,914 placements for the whole Shire;
    `hd\maps\0` has the painted ground plus 1,694 `_clean` cells.
  - `hd\maps\1, 3, 5, 7, 11`: the indoor maps painted by
    `tools/hdpack/paint_indoor.py` (4,492 cells, 836 MB): planks in the
    houses and Bag End, flagstones in the stone halls, earth in caves,
    stones for the rock, snow and ice in map 7's icy area. The old Bag
    End trial (33 cells) is in `hd-source\floor\indoor\trial_map1`.

## Not tested on Windows

Scott has seen videos and captures only. Nothing since the 16-frame walk
has been played on the real machine:

- live 3D figures, idle actions, live attacks, thick weapons in a fight;
- props over the whole Shire (and the pause while `props.txt` loads);
- the settings rows "HD 3D figures" and "HD props";
- the painted indoor maps other than Bag End (halls, caves, the icy
  area): seen only as composed images. Bag End was played on 2026-12-21
  and looked good; the log showed all 583 cells of map 1 loaded;
- CRT filter and 32:9 with props.

Ask Scott to play, then read `C:\games\lotr\lotr.log`.

## Known weak spots

- Attacks: facing up the blade is mostly behind the body; the weapon
  swings sideways during the wind-up; the clip is 0.4 s against the
  game's ~0.3 s; combat has no presents between ticks; weapons other than
  fists 222, dagger 228, sword 234, club 240 keep the old overlay.
- Props: a long hedge fades as one slab; deep-woods sprites are 4 px per
  game px; walls are bulky; houses, mill, ruins, standing stones and the
  gate are still painted on the ground; a character hidden by a prop is
  still clickable.
- Hobbits: Sam is the least distinct (beige); Merry's hair hides his face
  side-on.
- One behaviour test in the live-figure harness ("attack falls back to
  PNG") fails by design with the new models and was not updated.

## Tools and sources outside the repo

Everything is under `C:\games\lotr\hd-source` (`/mnt/c/games/lotr/hd-source`):

- `3d/frodo/pipeline/`: Blender render scripts for the sprite packs,
  `meshy.py` (no key in it), credit ledger.
- `3d/{sam,pippin,merry}/`: Meshy rigs (`model/`) and the old PixelLab
  packs.
- `3d/live/`: bake tools for the live models; `idle/` has
  `bake_char2.py` (clips, attack by IK, the `WEAPONS` table),
  `retarget.py` (Frodo's clips from Sam's), `STATUS.md`, harnesses and
  videos. Model backups: `models-before-idle`, `models-before-attack`,
  `models-thin-weapons`.
- `3d/props/`: prop art scripts; `full/` has the whole-map tools
  (placement, coverage check, woods) and the tree models.
- `demo3d/`: the three.js Bag End demo (`run.sh` serves it on port 8765).
- `floor/`: the ground painting sources; `floor/indoor/` has the indoor
  map overviews, `compose.py` (cells over the original, for comparisons)
  and `out3/` (the painted indoor maps as installed).

The scratch folders under `/tmp` used during the session are disposable;
what matters was copied to the places above.

Blender 4.5.3 runs headless from `~/tools/blender-4.5.3-linux-x64/blender`.

## Services

- Meshy: key in `~/.config/lotr/meshy_key`, read only by the client
  script, never printed or committed. Balance 715 credits. Every spend
  needs Scott's OK with a stated cap; check the balance before and after.
  Rough costs: a character about 42 credits, a prop model about 34, an
  animation clip 3.
- PixelLab: token read from `~/.claude.json` or `$PIXELLAB_TOKEN`, same
  rule.
- Never upload the film still, other third-party images or original game
  art to any service.

## What could come next

None of this has been asked for yet:

1. A play test on Windows of the list above.
2. Models for the still-painted Shire objects.
3. Better attacks: up direction, wind-up, timing, more weapons (axe 246).
4. Other characters as 3D models.
5. Props for the other outdoor maps, then indoor and underground maps
   (the indoor floors are painted; maps 9 and 13, tile set 314, are not).
6. Moving the art tools into `tools/hdpack`.
