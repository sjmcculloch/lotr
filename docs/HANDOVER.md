# Handover

State of the work at the end of the session of 2026-12-25. `CLAUDE.md` has
the engine facts and `ROADMAP.md` the plan; this file says where things
stand and where the things that are not in the repo live.

## Where it stands

- 26 December, evening: the houses of the Shire and Bree furnished, each its
  own way: some 900 pieces of about 45 kinds, rugs, wall shelves, beds in
  eight colours; and the lamps the new ground had painted green put right
  (`paint_ground.py`, map 0 painted again). Needs the exe of that day
  (`stop` lines in `walk.txt`, see CLAUDE.md). Sources: `hd-source/3d/homes/`,
  workspace `~/.cache/lotr-show/homes` (`last/` is what gets installed); to
  install, `~/.cache/lotr-show/homes.sh` (`undo` takes it back, before
  `ground.sh undo`; both tried on a copy, all files as before). Walking checked
  with the engine: no room, spot or person cut off. Installed on 26 December with
  Scott's yes, exe too (the one before: `lotr.exe.pre-homes-2026-12-26`; the
  old pictures: `hd-source/backup-homes`). Not yet played on Windows.
- 26 December, last: the whole Shire's ground (map 0) without repetition
  (`paint_ground.py`, 9 + 8 minutes with 8 jobs). Pictures:
  `~/.cache/lotr-show/ground/full2`; to install, `~/.cache/lotr-show/ground.sh`
  (`undo` takes it back, before `mood.sh undo`; both tried on a copy, all files
  as before). Installed on 26 December with Scott's yes, exe unchanged; the old
  pictures: `hd-source/backup-ground`. Not yet played on Windows.
- 26 December, later: cave edges with a rim of boulders and snow in drifts
  (`paint_caves.py`), Dol Guldur's own colours (`paint_mood.py`), Legolas with
  the red hair of his portrait (only model 167; `~/.cache/lotr-show/seams/leg/
  red.py`). Pictures: `~/.cache/lotr-show/seams/inst`; to install,
  `~/.cache/lotr-show/mood.sh` (`undo` takes it back; before `top4.sh undo`).
  Installed on 26 December with Scott's yes, exe unchanged (`ef6d0e3`); the
  old pictures: `hd-source/backup-mood`. Not yet played on Windows.
- 26 December, the four worst flaws of a tour through every area, all without
  credits: soft shadows under the figures (exe), forest beyond the world's end,
  hills as round mounds, and what was left of the original's pixels: lava (it
  moves, like the water; needs the new exe), coals, holes, cave stones and
  ferns, the wall of ice. Pictures: `~/.cache/lotr-show/edge/all`; to install,
  `~/.cache/lotr-show/top4.sh` (`undo` takes it back; tried on a copy).
  Installed on 26 December with Scott's yes, exe `ef6d0e3` (the one before:
  `lotr.exe.pre-top4-2026-12-26`; the pictures: `hd-source/backup-top4`).
  Not yet played on Windows. A few old stones are left in map 7's cave.
- The loop of 2026-12-25 (eight hours, 56 rounds, no credits). `C:\games\lotr`
  runs `90a617a`; the exe before is `lotr.exe.pre-loop-2026-12-25`. What each
  round did, with numbers: `~/.cache/lotr-loop/log.md` (`W` below; `T` is
  `~/.cache/lotr-fighttest`). In short, all in `CLAUDE.md` where it matters:
  - The story can be played by clicks alone from Bag End to the ending, and is,
    by a bot. Clicked walks cross fords and gates; every question, list and
    defeat can be answered with the mouse; Escape no longer answers questions
    or loses what an answer sets going.
  - The ending and the defeat no longer overrun their buffer on wide screens
    (a possible crash, a broken Ring).
  - Rules put back as in LORD.EXE: athelas, ale and food, the Ring wearing its
    bearer down, ponies carrying 30, wounds and deaths by scripts, climbing,
    thin ice, pauses, who is hostile, the dead staying dead.
  - Fights: nobody starts on top of anybody, who joins goes by the 320 wide
    screen, at most ten foes, the fallen's rounds are shown.
  - Smoothness: ground, trees and figures are read ahead (`hdload.c`,
    `hd3d_ahead()`); `sizes.txt` (`tools/hdpack/prop_sizes.py`) took 2 s off
    entering a map. The number pad works.
- Pictures installed that day, all approved by Scott; scripts and undo:
  - trees of Dol Guldur (map 12, `T/trees12`, `W/install12.sh undo`) and of
    Lothlorien (map 10, `T/trees10`, `W/install10.sh undo`); sources in
    `hd-source/3d/forest/dolguldur` and `lothlorien`;
  - Bree's ditch, the bridges lying east to west, hills, fields and water
    underground: `W/ground.sh ditch|bridges|hills|fields|lakes undo`; the door
    and the raft: `W/things.sh undo`. Kept in `hd-source/backup-<name>`. Tools:
    `paint_ditch.py`, `paint_bridges.py --lying`, `paint_hills.py`,
    `paint_fields.py`, `paint_lakes.py`, `things.py`; workspaces `T/bree`
    (`lost.py MAP` finds what the painted ground lost), `T/hills`, `T/fields`,
    `T/lakes`, `T/things`.
- Not tested by the loop: anything played by hand on Windows, sound, HD in more
  than parts of the story, how hard the changed rules make the game (the
  bot's foes have 1 life).
- Left for Scott to decide, or as it is on purpose: the CD's own direction
  arrows as a "Mouse pointer"; small scrolls open far to the lower right on a
  very wide screen; the fallen stand upright in fights; nobody can flee from 17
  boss fights in 1990 (script command 0x32), here one can; the original marks
  the wounded in its lists of names; pits killed the leader in 1990, here
  they are shut.
- The click menu names who has a skill and no longer which item or spell is
  wanted (2026-12-26; harness `~/.cache/lotr-show/here.c`, every waiting spot).
- Puzzles and what they change (from the scripts): wrecking the mill's machine
  (0:15, game register 0x10) shuts the mill (0:17) and changes Lotho's letter
  in the locked chest of Sharkey's warehouse (3:66: paragraph 162, else 101).
  The Ghost-King's oath (3:22, game 1a) is asked for at Dol Guldur (12:7e) and
  Pelissar's ring (7:34, game 19) in Moria (9:15, 9:5b, 9:6a). Remembered but
  never looked at again, as far as found: the blacksmith's shield for a Baggins
  (4:10), Athelwyn in the tavern (0:56), miruvor in the snow (6:7c).
- Deeds (2026-12-26, `deeds.c`, off until switched on in the journal's Deeds
  page): 77 deeds, 585 points, picked by reading every script
  (`~/.cache/lotr-show/scripts_all.txt`). Checked: each step is a real command
  of its spot, Bilbo's chest and the mill really played, all buttons clicked
  (`deed.c`, `play.c`, `shots.c` there). That all can be had in one game is
  read from the scripts, not played.
- Black patches in the water by the mill (map 0, cells 10_17, 11_17, 12_17,
  38_37): a painting pass made the half clear shore solid (which one is not
  known; `hard.py` there finds such cells: compare after painting). Mended
  pictures in `~/.cache/lotr-show/watfix`, those before in `watfix-old`
  (`fixw.py`). Installed 2026-12-26; the old ones also in
  `hd-source/backup-mill-water`.
- Sound effects cleaned up (2026-12-26, installed in `hd/sounds`, setting "Sound
  effects", Scott's still on Original until he changes it). Scott heard a
  reel of four and could not tell them apart on his speakers; these are a
  little stronger. Brand new ones for four are in `~/.cache/lotr-show/up`
  (`up.py`). He likes the original portraits: leave them.
- Leftovers (2026-12-25, no credits, installed; sources in `hd-source/3d/leftovers`):
  Rivendell's two bridges (`paint_bridges.py --map 6 --lying`), its 1253
  smallest plants as props (bush_6), the "posts" along its path taken out (the
  original has none: paint_lands.py took specks for leaves), Moria's puddles
  (moving water) and stepped basin, the "oven" of Dol Guldur (a tub, tile 411),
  the mill's lamps (the cell is clear where tile 505 flickers). Workspace
  `~/.cache/lotr-last`: `sprigs.py` (at most three at once: each takes GBs of
  memory at its start, eight or ten brought WSL down), `bare2.py`,
  `leftovers.py`, `mk.sh` (test pack), `all/` (the files), `install.sh [undo]`.
  The field's crops on map 6 (tiles 434-463) are still flat.
- Lothlorien's houses (2026-12-25, no credits, installed; sources also in
  `hd-source/3d/talans`): 13 houses and the hall (`paint_talans.py`), furniture, three
  bridges and the landing (`paint_bridges.py --map 10 --lying`), and planks
  that paint_lands.py had painted on grass and on half a standing stone
  (`NO_DECKS`). Workspace `~/.cache/lotr-lorien`: `go.sh` painter, furniture
  and test pack; `f/` the furniture (`models.py` on `hd-source/3d/houses`'s,
  `place.py`, `assemble.py`, `render.sh`); `scraps.py` the planks; `all/` what
  goes in; `install.sh`, `install.sh undo` (tried on a copy, exact). Seen in
  the harness, party standing. Thrones are part of the cells, or they hide who
  sits there. Left: the ruins and the standing stone as they were.
- Rivendell's trees (2026-12-23, no credits, installed): 1907 trees, 477
  bushes, 32 woods as props on map 6, new `_clean` cells, `walk.txt`.
  Workspace `~/.cache/lotr-fighttest/trees6/` (`make6.sh`), scripts copied to
  `hd-source/3d/forest/rivendell/`: rules `set290.json` (`no_canopy`: tiles
  whose greens are no leaves), `clean_lands.py` instead of clean_cells.py on
  maps paint_lands.py painted: keeps what paint_houses.py and others did.
  `props.txt` is the trees' and the furniture's together. What it replaced:
  `~/.cache/lotr-fighttest/backup-before-trees6`; to make the cells again put
  those back first (`--now`). Seen in the harness, 59 walks. What was
  still flat there: see Leftovers.
- Rivendell (2026-12-23, no credits, installed): both floors, bell tower, roofs,
  stable and smithy of map 6, by `paint_houses.py --map 6`; furniture as for the
  houses (`place.py`: `OWN` has set 290's numbers; 53 images, 121 props, the
  first `hd/props/6`). Furniture before a wall to its south is cut off at the
  foot of its tile (`~` in place.py, `_c` in props.txt); cupboards on maps 0 and
  4 hung over that wall before. Files replaced and lists of those added:
  `~/.cache/lotr-fighttest/backup-before-rivendell`. Seen in the harness only,
  party standing.
- Houses and the mill (2026-12-23, no credits, installed): the 93 houses and
  barns of maps 0, 2, 4, garden walls and Bree's town wall. Walls:
  `paint_houses.py`. Furniture: `hd-source/3d/houses/` (`models.py` 50 pieces,
  on the helpers of `furniture/`; `place.py` tile -> piece; `assemble.py MAP
  BARE OUT` writes cells, `_clean` cells and `props.txt`, whose lines are the
  ones with `house_`; `redo.py MAP TILES JOBS` only the cells with these tiles;
  `pack.sh` a test pack). Workspace `~/.cache/lotr-fighttest/houses` (`full/`
  bare cells, `new/` what is installed). Files replaced and lists of those
  added: `~/.cache/lotr-fighttest/backup-before-houses2`; `whole.png` redone.
  Still the original's pixels: Lothlorien's (set 322). Seen in the
  harness, standing only: behind
  a shop counter it fades, round tables and stools the order is right. The
  mill machine's three blinking lights: see Leftovers.
- An afternoon of small rounds while Scott was away (2026-12-23, no
  credits), each installed; the exe before them is `lotr.exe.pre-loop` in
  `C:\games\lotr`. None of it tried by hand on Windows. Harnesses in
  `~/.cache/lotr-fighttest`:
  - a fight ends when the whole party has got away (it hung);
  - damaged saves cannot crash the loader (`fuzz.sh`);
  - after a defeat the load list, a save every 3 minutes of walking, F9 out
    of a fight (`defeat.sh`; settings `after_defeat`, `timed_saves`);
  - a click on the big map walks there (`travel.sh`, `film/tclick.c`);
  - closing the window or Quit saves to the timed slot (`closing.sh`); not in
    a fight or script: then B, from before the fight, is what is left;
  - the saved games are offered at the start (`film/start.c`, `start_list`);
  - clicks on objects prefer things to use over traps (`clicks.sh`);
  - a save from a step before every fight, B in the load list (`before.sh`:
    all 139 fight spots); Buckland Gate's third choice (`film/gate.c`);
  - straw in the stables of maps 0, 2, 4, 6 (`paint_straw.py`; the cells
    before: `backup-before-straw`);
  - story scenes with the new figures: `sh scenep.sh NAME MAP X Y ID [DIR]`
    writes `scenes/NAME_<n>.png` (`PACK=` another HD pack).
- Halls of the barrows, caves, Moria and Dol Guldur (2026-12-23, no credits),
  installed the same day (2,178 files replaced:
  `~/.cache/lotr-fighttest/backup-before-halls`, `halls/install.py`):
  walls, pillars, torches, bridges and tombs drawn anew (`stonework.py`, used by
  `paint_indoor.py`). Workspace `~/.cache/lotr-fighttest/halls`: `run.py`
  paints every cell that is not plain rock all round into `new/`, `run.py
  old` the same cells with the painter before (`old_paint_indoor.py`),
  `merge.py` puts what changed into `pack/` and never a cell changed since
  (houses), `game.sh` shows places in the running game. `again.py SET:ID,ID` paints only the
  cells with those tiles, `whole.py` puts `pack/` into the maps' pictures.
  Fires and the dark half of stairs, painted over before, show again. Crates,
  barrels, stairs, beds and tables there: see the next item.
- Tom Bombadil, Gollum and the Balrog as 3D figures (2026-12-23, no
  credits), installed the same day (the exe before:
  `~/.cache/lotr-fighttest/backup-before-three`): `hd-source/3d/three/` (`kit.py` opens a
  finished figure in Blender, puts parts on its bones and writes it again;
  `tom.py`, `gollum.py`, `balrog.py`). Workspace
  `~/.cache/lotr-fighttest/three`: `mk.sh tom|gollum|balrog` -> `set/`,
  `show.sh NAME HD id id id id [old]` pictures, `fit.py` places them where
  the original stood (`fit.json`; the Balrog facing right by eye). Needs the
  exe of the same day (the Balrog's second half, his ring in fights).
- Furnished halls (2026-12-23, no credits), installed the same day
  (242 files replaced: `~/.cache/lotr-fighttest/backup-before-furnished`,
  `hfurn/install.py`): 296 pieces
  (crates, barrels, chests, beds, tables, altars, cages, hedges ...) as props
  on maps 1, 3, 5, 7, 9, 13; stairs, gates, doors, carpets and pictures drawn
  in the cells (`stonework.py`). Sources in `hd-source/3d/furniture/`:
  `hall_models.py` (Blender, 42 models), `hall_place.py` (which tile brings
  which piece), `hall_bare.py` (cells without furniture), `hall_flat.py`
  (cells with stairs and the like, for props off), `hall_assemble.py`
  (shadows, hearths, `props.txt`; what the houses have stays as it is).
  Workspace `~/.cache/lotr-fighttest/hfurn`: `render.sh`, `comp.py` (original
  beside new), `missing.py` (objects without a piece), `check.py` (edges),
  `whole.py` (small maps), `new/` the result; `halls/furn.sh MAP x,y ...` shows
  places in the running game. The tub, puddles and basin: see Leftovers.
- Radagast, Olog-hai, Drisnak as 3D figures (2026-12-23, no credits),
  installed with them: `hd-source/3d/wild_set.py OUT`, output
  `~/.cache/lotr-fighttest/wild/set`. `duel.sh` there stages fights with the
  new figures (`film/duel.c`); from it, the ring under wolves and dogs in the
  fight screen moved to where they are drawn (`ring_round()`).
- Elves and dwarves as 3D figures (2026-12-23, installed, Meshy 84 credits of a 100 cap,
  24 left): 23 characters (CLAUDE.md), `hd-source/3d/elf_set.py OUT`
  (Blender's python) makes them all; output `~/.cache/lotr-fighttest/elves/set`.
  Ponies, birds, tentacles, tree men, the last ghosts, the Wizard's statue
  and Taffy followed (23 Dec, `hd-source/3d/beasts/`, workspace
  `~/.cache/lotr-fighttest/beasts/`: `mk.sh`, `cmp.sh`, `fit.py`; no
  credits; installed as new files). Every living thing has a model now.

- Scott's notes of 2026-12-23 (Lobelia, the dog, the bridge), installed the
  same day (files replaced: `~/.cache/lotr-fighttest/backup-before-five`):
  one-click giving and taking, Lobelia leaves without holding up the
  game, faces beside the text, a dog's face, talking-face pointer, people on
  the maps (CLAUDE.md has each). Harness `film/five.c` + `runf.sh HOME
  lob|dog|map|at` on copies of the notes' saves (`hlob`, `tdog`);
  `film/look90.c` compares the original look with the commit before (same).
  New art in `~/.cache/lotr-fighttest/bridge/n2/maps` (0, 2, 4: three
  bridges, specks off the roads, `whole.png`; 1, 5: `whole.png` with the new
  houses). `bridge/small.py`
  put the bridges into `whole.png`. The dog's face is number 7 of
  PixelLab's collies (`dogface/pl/b`, 20 generations, picked by Scott;
  installed, the exe before: `~/.cache/lotr-fighttest/lotr-before-collie.exe`).
- 3D dog (2026-12-23, no credits): made from the wolf's model
  (`~/.cache/lotr-fighttest/dog3d`, README there; `hd/models/3.*` and `132.*`),
  checked running and standing on a copy of Scott's save. Installed; sources in `hd-source/3d/dog`.
  No fight seen with it.
- Video for Reddit, second draft (2026-12-23): 66 s, 1080p, in
  `C:\games\lotr\video`, never in the repo. Recorder and scenes in
  `~/.cache/lotr-fighttest/film/` (`film.c`, `scenes.h`, `cut.py`). Recording
  it showed an empty slip flickering at the top of fights (`mark_draw()`,
  drawn between ticks since F12 came in): fixed and installed.
- Furnished rooms (2026-12-23, no credits): Bag End and the other twelve
  houses, six on map 1 and six on map 5, are installed (only `props/1` was
  replaced: `~/.cache/lotr-fighttest/backup-before-houses`). `small.py MAP`
  (Blender's python) puts the houses into the map picture `whole.png`; those of
  maps 1 and 5 are made (`furn/new/maps/`), see above. Running
  `whole_map.py` on 1 or 5 again undoes it: run `small.py` after it. Tools:
  `hd-source/3d/furniture/`. `rooms.py [MAP:HOUSE ...]` (`HOUSES` lists them)
  paints walls, lamps, pictures, rugs, stairs and floors of tile set 10
  exactly where the tiles have them (tile lists at its top; `PLAIN` says what
  is under a furnished tile); 4 processes, about 100 s for all, more at once
  is slower (memory cache). `models.py` makes 42 pieces, `render.sh` renders
  them, `place.py` says which tile brings which piece, `assemble.py MAP`
  (Blender's python) writes the `_clean` cells and `props/MAP/props.txt` to
  `new/`. Hearths are painted into the cell; fires and lamps have clear holes
  where the original's palette cycling shows. `survey.py` finds houses and
  tiles not handled (none left on maps 1, 3, 5, 7), `near2.sh OUT MAP` puts
  the leader next to every piece.
- Ruins, stone circles, Buckland gate, spider (2026-12-22, no credits; installed
  2026-12-23, the files replaced are in `~/.cache/lotr-fighttest/backup-before-ruins`):
  made in code. `hd-source/3d/ruins/`
  (`models.py` walls, boulders, stones, gate; `jobs.py`; rendered with the
  props' `render_props.py`; `assemble.py MAP` adds them to the installed
  props.txt of maps 0, 2, 4 and writes the `_clean` cells; workspace
  `~/.cache/lotr-fighttest/ruins`, result in `new/`). 13 ruins, 4 circles, 2
  gates. `hd-source/3d/spider/` (`spider.py`: mesh, rig, IK walk, bite, Act1-3;
  `bake/146.glb` + `.json`, shapes 12-17), seen walking and biting in the
  harness, not in a whole fight. Houses and the mill left as they are:
  roofless plans whose walls are already drawn standing, low, in the same slant;
  higher ones would hide whoever is inside.
- Harder late fights (2026-12-23), a setting, off (CLAUDE.md); installed the
  same day, the exe before is `~/.cache/lotr-fighttest/lotr-before-late.exe`. Harness:
  `tune.sh` builds combat.o with the numbers from LL / LS, `sweep.sh LIFE STR
  TAG [PARTY] [GEAR]` runs all 65 late fights in ~4 s (nothing is drawn).
  Companions who turn hostile (13:55) are left as they were.
- Fight balance (2026-12-22), harness `balmk.sh`, `bal.sh TRIALS GEAR
  SPOT#n...` (`film/bal.c`, a simple bot, full life, the usual party; results
  `balout/`). Nothing changed. Hopeless by design and to run from: Black
  Riders before Rivendell, wights in number. Two ruffians 16-41 % with bare
  hands, 70-95 % with daggers. Moria and Dol Guldur (64 fights): all won, 5 %
  of the life lost on average, so too easy; the Witch-king 12-17 %.
- Barrow-wight, troll, ghost and Ghostking as 3D figures (2026-12-22, Meshy
  84 credits of a 100 cap; the ghosts are the man of Bree recoloured).
  `hd-source/3d/creatures-set/`, how in `3d/wight/README.txt`; seen in real
  fights in the harness. Installed the same day. Left in 2D: tentacles, Balrog,
  eagle.
- Story run-through, Bag End to the end (2026-12-22), in the harness
  `~/.cache/lotr-fighttest`: `story/all.txt` all scripts, `story/need.py`
  what they ask for against where it can be had (nothing is missing),
  `film/reach.c` every spot that can be walked to (what is left are places
  the original never joined up), `film/story.c` + `st.sh SEED` 13 scenes, no.
  12 the main story with a save and reload at each stage, `sweep.sh` all
  maps. It steps into the story's places one after the other; it does not
  walk between them, and tops up everybody's life. Script commands the
  engine had missed or guessed are fixed (CLAUDE.md, Script commands). Left
  as in the original: GAME_REG 01, 0e, 14 are tested but never set (optional
  lines only), the last picture (cart11) stays until Esc, then the game
  closes. LORD.EXE without EXEPACK: `exe/lord.img`, `exe/d.sh OP` shows a
  script command's handler.
- F12 notes and a rehearsal of the whole game (2026-12-22). Harness
  `film/note.c` (F12) and `film/reh.c`: a bot that is put into every script
  spot it can stand in and clicks and types at random, fights, and must get
  back to walking (`rehmk.sh` builds it with the sanitizers, `sh sweep.sh
  NAME SEED MAP` does one map in ~11 s, `reh.sh NAME soak MAP SEED` /
  `begin SEED` walk at random; needs `fastcd/`, the CD's files without
  films and music). About 1500 visits on all 13 maps, new and 1990 look: no
  crash, no dead end left. Found and fixed: a script that sends the party
  to another pair of maps wrote to freed memory; closing a scroll in a
  fight made End turn, Skill and Use act for the leader instead of whoever's
  turn it was; a party all knocked out was asked to hand its things round
  before the game was over. Films are skipped by the bot, HD was on for a
  few runs only, and it cannot tell whether the story can be finished.
  F12 not yet tried on Windows.
- W A S D walk (F Attack, K Skill), and the party no longer stands on one
  spot (2026-12-22). Harnesses `film/wasd.c` / `wasd.sh` (all three bars,
  menus, typing, fights) and `film/apart.c` / `apart.sh` (60 random stops a
  place, parties of 3 to 9). Known: nine in a narrow passage can still
  overlap a little. Not yet tried on Windows.
- Character page (2026-12-22, version A of the mockups; `charsheet.c`):
  harness `film/page.c` / `page.sh` (modes pics, check, fuzz; also under the
  sanitizers, widths 320, 424, 864). Not yet tried on Windows.
- The last three maps' ground (2026-12-22, `paint_lands.py`): Rivendell (6),
  Lothlorien (10), Dol Guldur (12), with moving water and overview pictures;
  now every map has painted ground. Output
  `~/.cache/lotr-fighttest/elf/out/maps` (1.2 GB), installed the same day; looked at in the
  harness (`film/tour.c`, `tour.sh`). No props there: trees are flat crowns,
  as on the other maps outside the Shire and the forests.
- Simple bar: Tab / + opens the round map over the whole screen in the
  same look (was the blocky overview); the + is as large as the other two.
- Choices at the foot of a parchment scroll are buttons now, each on its
  own plate (2026-12-22; "Skill Magic eXit" read as one phrase to Scott).
- Rivers, stones, Fellowship, Moria (2026-12-22, last), installed the same
  day, all checked in the harness, not yet played on Windows. What it
  replaced: `lotr.exe.pre-rivers`, `hd-source/floor/before-wilds/`:
  - `paint_wilds.py`: rivers with moving water, banks, boulders and ruins of
    maps 0, 2, 4 (output `~/.cache/lotr-fighttest/forest/t1`). Bridges and
    house walls keep the original's pixels.
  - Gandalf, Gimli, Legolas, Boromir as 3D figures: Meshy 168 credits of a
    200 cap, balance 364. Sources in `hd-source/3d/<name>/`, steps in
    `hd-source/3d/fellow.sh`, `fellow_tex.py`, `fellow_bake.sh`,
    `fellow_fit.py`; `bake_char2.py` got "staff", "arm_still" and "roll".
  - `paint_indoor.py` does Moria and Dol Guldur (output
    `~/.cache/lotr-fighttest/under`).
- Simple bar (2026-12-22, version A of Scott's mockups; `hud.c`, setting
  `menu_bar = simple`): nothing along the bottom, a round map (flat since; the
  fish-eye one distorted too much) with
  journal and options at its rim, everything else by clicking people,
  things and the leader. All 12 sellers of maps 0, 2 and 4 checked by
  clicking them (harness `t3.c`, modes `hud` and `sellers`); Original and
  Party pixel identical to before. Not tested: on Windows, by hand. After painting a map again, also run
  `whole_map.py`.
- People of Bree and other Men as 3D figures (2026-12-22, Meshy 84 credits
  of a 100 cap, 192 left): 13 characters from two models
  (`hd-source/3d/town/bree/`): Barliman, Bill Ferny, Willa Bloom, Oldenad,
  Goldberry, Athelwyn, Hawkeye, Bridofin, Ranger, Sorcerer, the plain Humans.
  Installed in Scott's `hd/models`. Not seen in place: Ranger 133, Sorcerer 156 (scripts
  place them). Elladan and Elrohir share sprite 4 but keep it.
- Hobbit townsfolk as 3D figures (2026-12-22, Meshy 88 credits of a 100
  cap, 276 left): 34 characters from two models in eleven colour schemes
  (`hd-source/3d/town/`, README there). Installed in Scott's `hd/models`.
  Seen in captures standing at their places on maps 0, 1, 4, 5 and walking, and attacking.
  Still sprites: elves, dwarves other than Gimli, the rest.
- Doors (2026-12-22): a door-shaped pointer over doors and exits, and a
  click anywhere on the door's picture walks in; the map's title names the
  house (Bag End), not the region. Checked by script on real data: every
  door of maps 0-13 (those that do not open are locked by the story or on
  cliffs that must be climbed), Bag End locked and unlocked. Not played on
  Windows yet.
- From Scott's play session (2026-12-22, later): shops say what came of a
  purchase; "See paragraph 54" in talk shows the paragraph; the HD houses
  of maps 0, 2 and 4 have their floors and furniture back
  (`paint_rooms.py`); only the trunks of single HD trees block
  (`walk_trees.py`, map 0, `hd/props/0/walk.txt`). Its inputs
  `terrain0.bin` and `spots0.txt` and the harness that writes them (`t3.c`,
  mode `tdump`) are in `~/.cache/lotr-fighttest`. After painting a map
  again: paint_map.py, clean_cells.py, then paint_rooms.py.
- New fight screen (2026-12-22, `fightui.c`, `overlay.c`; setting
  `fight_screen = new`, default original): the "No Panel" mockup built
  into the game, with the original's fighting styles. Fights played to
  the end by a fake mouse on the game data, 4:3 / square / widescreen, HD
  on and off, some under the sanitizers. Not tested: on Windows, by hand,
  with a real renderer, the smooth filter, two-part
  creatures (balrog), balance of Dodge 30 / Block 15.
- Magic, Skill and Use on the fight screen open a scroll in its own style
  (same day), and spells work in fights by the original's rules, on both
  fight screens; before, all but Illuminate only cost life. Open: the
  original's Healing Hand also works outside fights, the engine's does
  not yet; it asks the spot's script about a spell first in a fight too,
  the engine only outside; Sorcerers and the Balrog cast nothing (nor do
  they in the original's fight loop, as far as read).
- Fight screen art (2026-12-22): enemies show the original's portraits, on
  the strip, in the frame and on the odds scroll; new boot, axe and bow
  pictures. Scott finds much of the pixel art weak: what is left is the
  enemies' map sprites beside the HD ground and hobbits (3D figures as for
  the hobbits are the plan; needs their OK for Meshy credits).
- Branch `play`, pushed to `origin`. The engine side of roadmap item 11 is
  done up to live attacks: in-between walking frames, live 3D figures, idle
  actions, live attacks with the model's own weapon, props with fading over
  the party.
- Strider (164) is a live 3D figure (trial, 2026-12-21, Meshy 51
  credits of a 60 cap): walks, idles (Act1-3) and attacks with a sword
  (bank 234) among the hobbits; installed as `hd/models/164.*`, sources
  and `strider_trial.mp4` in `hd-source/3d/strider/` (README.txt there).
  No engine change: the json points the model at the Human sprite
  (walk 24-27, attack 28, stand 29; `fit_human.py`).
- Nazgul (149; the Witch-king, 200, is a copy) is a live 3D figure
  (2026-12-22, Meshy 42 credits of a 100 cap): walks, stands, looks round,
  attacks with a sword. Sources, bake and README in `hd-source/3d/nazgul/`;
  `bake_char2.py` got "cloak" and "head_square" settings for it. The
  orcs (148, 152, 153, 213, one figure) the same day, 42 credits, sources
  in `hd-source/3d/orc/` ("hunch" and "weapons" settings). Wolves
  (145, 155, one figure) on 22 December, 48 credits, sources and own bake
  script in `hd-source/3d/wolf/` (four legs; needs the exe from the same
  day for the pounce). Other enemies
  are still sprites; ask Scott before spending.
- Fight screen, 2026-12-22 (Scott's request, before the video): no gold
  chain round the turn order and the portrait; both are party bar tiles
  now, top left, and the party bar's faces slide into the turn order.
  The party bar's faces are as sharp as those (same tiles, same places),
  and its map fills the screen: no chain, no gold box round the pictures
  (the original menu bar and the Tab map keep theirs). The pictures along
  the bottom are the fight screen's sharp ones too.
- Followers find their way round walls (2026-12-22; Scott's party got split
  in Bag End). Scott found the message scrolls dated and picked
  the parchment sheet of three mock-ups: built (`parchment.c`, setting
  `scrolls`), checked in the harness only, never on Windows.
- F7 flips the whole look (1990 / the player's own), added 2026-12-22 for a
  video Scott wants later that switches between old and new UI; not yet
  tried on Windows.
- Mouse UI (Scott's list of UI requests, 2026-12-21), engine side done:
  - click a party member (not the leader): "Make leader" (`ca0b192`);
    no Talk row, the original never lets you talk to your own party;
  - click a door, sign, chest or shelf: the walk goes into its command
    spot, so its script runs as when walking in (`18afc52`);
  - click the leader: HERE lists what the waiting spot accepts and the
    party can do (Skill, Use item, Cast spell, Get/Buy), setting
    `here_menu`, settings row "Click leader" (`615a6ff`);
  - HERE opens by itself when a click on an object ends in (or starts
    in) its spot, or says "There is nothing your party can do here."
    (`0b8e73b`). Scott played Bag End's library shelf: "it works";
  - hand pointer over objects a click would use (`7403959`): the spot
    the click aims at shows text or waits for something the party can
    do (or, standing in it, HERE has rows); never over spots with a
    fight or a teleport on entry, so doors, exits and ambushes keep the
    arrow; needs "Click leader" and "Click to talk". The click and the
    pointer now test the ground only (`map_terrain_free()`), so a click
    at someone's feet is not taken for an object;
  - the game's own mouse pointers: a gold arrow and pointing hand drawn
    as pixel art in `lotr_sdl2.c`, hardware colour cursors at the
    window's whole-number scale; setting `cursor` (game|system), row
    "Mouse pointer"; falls back to the system's if SDL can't make them.
  - the party bar (Scott approved the mockups, 2026-12-21: words on
    parchment, a plain click on a face makes leader, right click opens
    the sheet, no blinking): setting `menu_bar` (original|party), row
    "Menu bar"; faces from the portraits with life under each, action
    words, a member sheet with Equip/Give/Drop (`5eb39d8`, `4ed41ae`).
    Mockups and the plan: `hd-source\ui-mockups\drawer\index.html`.
    Scott then found the 72 px bar too big and picked layout D of a
    second round (`concepts.html` there, after Solasta): faces in a row
    along the top of the map (whole portraits shrunk evenly; same-size
    crops zoomed in differently per face), words in a strip along the
    bottom, map full height (`57eff3f`). Still too big for him: round
    three (`concepts3.html`) put the original menu's pictures in as
    icons; he picked H (faces a third, top left; icons two-thirds,
    bottom centre). Picking a leader now swaps places (`9282932`).
    Then a drawn Map icon and dark icons with nothing to do (`b65ef7c`).
  Objects are not tiles in Vol. I: they are spot rectangles whose script
  shows the text on entry and may wait at an ACTION; there are no levers
  or switches in Vol. I's scripts. Details in `CLAUDE.md` (Mouse).
- Scott's install (`C:\games\lotr`) runs the Windows build of the party
  bar's top-row layout (later commits are docs only). Its settings.txt
  has `menu_bar = party`.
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

- Combat rules (2026-12-22): the guessed formula (armour of the attacker
  used for the defender, invented sword bonuses) replaced by the CD
  edition's own, read from LORD.EXE; a party knocked out to the last one
  now loses instead of being revived when the enemies wander off. Checked
  by `make check` and by scripted fights on the game data under the
  sanitizers, not played. The original's fighting styles
  came with the fight screen (above).

## Not tested on Windows

Scott has seen videos and captures only. Nothing since the 16-frame walk
has been played on the real machine:

- live 3D figures, idle actions, live attacks, thick weapons in a fight;
- props over the whole Shire (and the pause while `props.txt` loads);
- the settings rows "HD 3D figures" and "HD props";
- the painted indoor maps other than Bag End (halls, caves, the icy
  area): seen only as composed images. Bag End was played on 2026-12-21
  and looked good; the log showed all 583 cells of map 1 loaded;
- CRT filter and 32:9 with props;
- the mouse UI above (Make leader, walking into doors/signs/chests, the
  HERE menu, the hand pointer over the leader and over objects; only the
  library shelf has been played; the game's pointers were checked only
  as composed images over screenshots and by creating them headless,
  never on Windows: their size on Scott's 5120x1440 screen (scale up to
  8, 112x136 px at most), the hot spots, and the fallback path). Harness-checked on the
  game data only: Bag End's door (open, locked, the key via HERE) and
  Bilbo's chest (Picklock, then Get), Bag End's library shelf (spot
  0x7d: Read, paragraph 117, Gandalf's letter). No sign was tried. The
  object hand pointer was checked only as tinted harness screenshots
  (library shelf, Bag End door: none).

- the party bar: harness-checked only (`ui-harness/partybar_off.c`:
  with the setting off every screen hashes as the build before, 320
  and 864; `partybar_on.c`: leader by face, sheet, Give to a face,
  Drop, Eat, I, words, 19 checks, plus screenshots; rerun for the
  top-row layout, all ok at 320 and 864). Not checked at all:
  a real fight with the bar (`combat_start()` runs the fight itself,
  so the harness can't stop in it; the combat icons and red frame were
  only drawn from a made-up state), right click in a fight,
  Give to someone outside the party (trade confirmation), the bar in HD
  and with 4:3 pixels, the hover label on Windows.

Ask Scott to play, then read `C:\games\lotr\lotr.log`.

## Known weak spots

- Attacks: the weapon swings sideways during the wind-up; the clip is
  0.4 s against the game's ~0.3 s. Facing up, every figure's blade shows
  beside the body since 23 December: `tools/hdpack/swing_up.py`, once on a
  model, also on any made anew (it prints how far right the hand is: 0.02
  before, 0.23 or more after). `arm.sh` in the workspace pictures it; the
  54 townsfolk and ghosts before: `hd-source/3d/live/models-before-swing2`.
- Props: a long hedge fades as one slab; deep-woods sprites are 4 px per
  game px; walls are bulky; the houses are
  painted on the ground; a character hidden by a prop is
  still clickable.
- Hobbits: Sam is the least distinct (beige); Merry's hair hides his face
  side-on.
- Object clicks: a click is only aimed at a spot when the clicked cell
  is blocked and a spot lies within 2 cells (`clicks.sh` compares the choice
  with the rule before 23 December, cell by cell).
  The hand also shows over blocked ground inside big room spots with
  text (a dark corner of a room), since a click there does walk in.
  Spot scripts that wait only for wildcard or Move/Talk/Trade actions
  get no HERE rows. HERE is a hint by design (it lists only what works).
- One behaviour test in the live-figure harness ("attack falls back to
  PNG") fails by design with the new models and was not updated.

## Tools and sources outside the repo

Everything is under `C:\games\lotr\hd-source` (`/mnt/c/games/lotr/hd-source`):

- `3d/frodo/pipeline/`: Blender render scripts for the sprite packs,
  `meshy.py` (no key in it), credit ledger.
- `3d/{sam,pippin,merry}/`: Meshy rigs (`model/`) and the old PixelLab
  packs.
- `3d/strider/`: Strider's Meshy files, bake, `fit_human.py`, `cap.c`
  (in-game capture harness: recruits the party, walks, attacks, stands).
- `3d/live/r3d/`: the r3d helpers (`model_char.py`, `regionmap.py`,
  `g4/char_*.json`) and the `model_*` sources that `bake_char2.py` reads
  (moved out of a `/tmp` scratch folder; `$LOTR_R3D` overrides).
- `3d/live/`: bake tools for the live models; `idle/` has
  `bake_char2.py` (clips, attack by IK, the `WEAPONS` table),
  `retarget.py` (Frodo's clips from Sam's), `STATUS.md`, harnesses and
  videos. Model backups: `models-before-idle`, `models-before-attack`,
  `models-thin-weapons`.
- `3d/props/`: prop art scripts; `full/` has the whole-map tools
  (placement, coverage check, woods) and the tree models.
- `ui-harness/`: `spotdump.c` (prints every Vol. I command spot with its
  rectangle and script; `spots.txt` is its output, game text, so never
  in the repo) and `here.c` (the object-click / HERE harness; `lib.c` helpers with a
  screenshot that tints a spot, `lib2.c` the click-to-spot map, `lib3.c`
  the library shelf; `ptr.c` tints where the hand pointer shows,
  `census.c` counts spots by kind; it
  `#include`s `gui.c` and `game.c` to reach their statics, so link it
  against a copy of `liblotr.a` with `liblotr_la-gui.o` and
  `liblotr_la-game.o` removed by `ar d`). Run both with
  `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy LOTR_DATA=/mnt/c/games/lotr/cd`
  and `HOME` set to a scratch folder (it writes an autosave).
- `ui-harness/drawer.c` dumps the art for the party bar mockups;
  `partybar_off.c` (public API only: build it against a `git archive`
  of the old commit too and diff the hashes) and `partybar_on.c`
  (`#include`s gui.c/game.c like `here.c`; needs `menu_bar = party` in
  the scratch `HOME/.lotr/settings.txt`). `ui-mockups/drawer/` has the
  mockups, `tool/compose.c` that made them and `index.html`; round two
  is `tool/concepts.c` -> `concepts.html` (layouts A-D) and
  `concepts3.html` (E-H; H was built).
- `demo3d/`: the three.js Bag End demo (`run.sh` serves it on port 8765).
- `floor/`: the ground painting sources; `floor/indoor/` has the indoor
  map overviews, `compose.py` (cells over the original, for comparisons)
  and `out4/` (the painted indoor maps as installed).

The loop's tools (2026-12-25; game data is only in the scratch folders):

- `W/gate.sh SEED` (about a minute: build, warnings, `make check`, scenes, the
  random bot on 13 maps under the sanitizers); last seed used 58.
- `T/storyall.sh [SEED]`: the whole story by clicks in 12 parts side by side.
  `T/storyasan.sh`: the same with the engine under ASan (`WIDE=864` for Scott's
  width), `storyasan_hd.sh HD`: four parts with the pack. The bot is
  `film/walk.c` (`film/mkw.sh`, ASan `film/mkwa.sh`), one part by
  `film/r.sh NAME SAVE steps`, saves in `film/ws/`.
- `T/film/carts.sh`: every cartoon at three widths under ASan. `gl.sh`, `glt.sh`
  (fake clock), `gla.sh` (ASan) NAME: build and run one test of `film/`:
  `axe` (Durin's Axe), `ask`, `words` (answers scripts wait for), `elrond`,
  `ghosts`, `back`, `flee`, `dead`, `many`, `foes`, `join`, `inv*`, `terr`, `ice`,
  `climb`, `sfuzz.sh` (broken saves) and others.
- `T/screens/` (`run.sh`, `runs.sh`): pictures of any scroll or spot from copies of
  saves. `film/winperf/perf.exe` (`film/mkwinperf.sh`): times on Windows itself.
- `T/story/all.txt` all scripts as text, `need.py` where each wanted item comes
  from; `T/exe/`: LORD.EXE taken apart (`d.sh OP`, `dis.sh FROM TO`, `callers.py`).
- `docs/LOOP.md` (not committed) says how the loop works.

The scratch folders under `/tmp` used during the session are disposable;
what matters was copied to the places above.

Blender 4.5.3 runs headless from `~/tools/blender-4.5.3-linux-x64/blender`.

## Services

- Meshy: key in `~/.config/lotr/meshy_key`, read only by the client
  script, never printed or committed. Balance 108 credits (after the
  people of Bree). Every spend
  needs Scott's OK with a stated cap; check the balance before and after.
  Rough costs: a character about 42 credits, a prop model about 34, an
  animation clip 3.
- PixelLab: token read from `~/.claude.json` or `$PIXELLAB_TOKEN`, same
  rule.
- Never upload the film still, other third-party images or original game
  art to any service.

## Props on maps 2 and 4 (Old Forest, Bree)

Built with the Shire's trees (no credits): workspace
`~/.cache/lotr-fighttest/forest/`, scripts copied to `hd-source/3d/forest/`.
`make.sh <map>` places, renders and checks; then `paint_rooms.py` over the
new `_clean` cells, then `walk_trees.py`. The result, only additions to the
installed pack (installed 22 Dec 2026), is `forest/new/` (props/2, props/4, `_clean` cells of maps 2
and 4; 1.1 GB). Models with the new upward swing: `swing/m/*.glb` there
(made from the installed ones by `tools/hdpack/swing_up.py`; run it once
only on a model); installed too, the ones before are in
`hd-source/3d/live/models-before-swing/`, the exe before is
`lotr.exe.pre-forest`. Ruins, standing stones, boulder walls and rivers are
still painted or the original's.

## What could come next

None of this has been asked for yet:

1. A play test on Windows of the list above.
2. Models for the still-painted Shire objects.
3. More weapons for the 3D figures (axe 246).
4. Other characters as 3D models.
5. Stones and ruins on the outdoor maps, then indoor and underground maps
   (the indoor floors are painted; maps 9 and 13, tile set 314, are not).
6. Moving the art tools into `tools/hdpack`.
7. More of Scott's UI list, if he sends it (the requests so far were
   items 1-6: Make leader, bookshelf, door, chest, lever, sign).

## Making a video

Outside the repo, `~/.cache/lotr-fighttest/film/`: `film.c` with `scenes.h`
plays scripted scenes with F7 flips and pipes frames to ffmpeg
(`mk.sh film`, then `draft.sh 1920 1080 <scenes>`); `cut.py` joins them with
the CD music and the effects. `cut.py` expects 8 bit effect dumps from
before the mixer became 16 bit: adapt it if scenes are recorded again.
