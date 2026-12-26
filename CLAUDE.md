# LOTR engine — project notes for Claude

Open-source recreation (Michal Beneš, LGPL 2.1+) of Interplay's
*J.R.R. Tolkien's The Lord of the Rings, Vol. I* (1990). This fork
(`sjmcculloch/lotr`) modernises it so Scott can play the **ReelMagic CD
edition** on Windows. Work happens on the `play` branch, which sits on top
of upstream's `combat` branch (`upstream` = jflemer/lotr).

## Build

Two builds; both must stay at **zero errors and zero warnings**.

- Native Linux (fast compile check + test harnesses):
  `autoreconf -fi && ./configure && make -j8`
  Needs: build-essential autoconf automake libtool pkg-config libsdl2-dev
  libsdl2-mixer-dev libxml2-dev
- Windows (what Scott plays): `sh scripts/build-windows.sh`
  Cross-compiles with mingw-w64 and assembles `build-win/pkg/LOTR/`
  (lotr.exe, SDL2.dll, SDL2_mixer.dll, README.txt, tools/). It builds a
  `git clone` of the repo, so **commit before building** or the exe won't
  have your changes (it warns). Extra needs:
  gcc-mingw-w64-x86-64 cmake curl git.

Scott runs Claude Code in WSL (Ubuntu). His install is `C:\games\lotr`
(`/mnt/c/games/lotr` from WSL), with game data in `cd\` and ripped music
in `cd\music\`. To deploy, copy `build-win/pkg/LOTR/lotr.exe` there (the DLLs
rarely change). He tests by playing; ask him to try a change, then read
`C:\games\lotr\lotr.log`, where all stderr goes on Windows.

`make check` runs `tests/` (no game data needed): `combat_rules` (the fight
formulas), `saves` (people and journal through a file, refused saves),
`settings` (settings.txt), `talk` (the keyword matcher) and `keys` (the number
pad). A new saved
field belongs in `tests/saves.c`. `tests/check.h` gives a home of its own.

There is no game data in the repo, and there must never be any. Test without
it: write small harnesses that link `liblotr/.libs/liblotr.a` and call engine
functions directly; use `SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software`,
and `SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=out.raw` to capture and analyse
audio. Generate test media with ffmpeg. `LOTR_DATA=<dir>` points the engine
at a data folder.

## Build switches (lotr.h)

- `CD_VERSION` is **on** (data in `<exe dir>/cd`). Lots of code differs under
  `#ifdef CD_VERSION`; check both sides when editing.
- `SCREEN_FACT` is always 1 (libhqx build option removed). Framebuffer is
  320x200, palettised. `PIXEL_PRECISE` is 0.
- `TTT` (The Two Towers) and `EXTENDED` (Python scripting) are off.

## Architecture facts worth knowing

- **Input:** every SDL event is handled in `lotr_poll_events()` in
  `liblotr/lotr_sdl2.c`. The rest of the engine only sees the contract in
  `lotr_sdl.h`: `lotr_get_key()`, `lotr_kb_hit()`, `lotr_key_left/right/up/
  down/esc/shift/ctrl()`, plus `lotr_get_mouse()` / `lotr_mouse_held()`
  (clicks in 320x200 screen pixels: the renderer's logical size converts
  them; `SCREEN_FACT` is 1). The backend never calls into the GUI.
- **WASD** (setting `wasd` = on|off, default on, row "W A S D"): the
  backend turns w a s d into the arrows (`walk_key_down()`) while
  `lotr_letters_walk(1)`, set by `gui_frame()` before each read: only in
  DIALOG_NONE / MAIN_MENU and not while the fight screen has a list open
  (`fight_ui_listing()`), so menus and typing get letters. Then F is Attack
  and K Skill (`gui_wasd_key()`, keyboard only: code that makes keys, such
  as the bars', still uses 'a' and 's'). A letter held since a dialog
  closed does nothing until pressed again.
- **Number pad:** `pad_key()` in the backend: digits with Num Lock, arrows and
  Page / Home / End without, Enter (`tests/keys.c`).
- **Mouse:** `gui_frame()` turns clicks into keys via a click map:
  `draw_scroll()` registers its area and hotspots found in its text
  (`gui_hotspot_key()`: "L.", "1.*", "eXit", "Question", "(Y/N)",
  "< >", "UP DOWN", "PgUp PgDn", "Tab."), `main_menu_draw()` its ten
  buttons and portrait, settings/save lists their rows. `gui_clear()`
  empties it. Clicks on the map go to `game_walk_to()`: a BFS over
  `map_can_move_to()` cells, walked by feeding `game_leader_movement()`
  the same direction wishes as the arrow keys (so spots fire). Keys, a
  dialog, a map change or being moved stop it. A click on a character
  (`map_character_slot_at()`: boxes `map_display()` records via
  `shape_bounds_begin/end()`, front-most first, party ignored, 2 px
  slack) goes to `game_walk_to_character_at(id, slot)` instead (setting
  `click_talk`). The slot matters: generic people ("Hobbit") stand in
  several `map_characters` entries under one id, and the character's
  x/y (`map_character_position()`) is only the last one placed, so the
  walk tracks the clicked entry (`map_slot_position()`). The BFS
  (`game_walk_search()`: 160 cells square around party and goal, never
  cells off the map; planned from where the leader stands once the step
  under way ends, `game_leader_stand()`) then ends at the first cell
  within `MAP_NEAR_DISTANCE` (the `map_npc_stay_near()` / T test, walls
  not considered), or at one within 2 cells of them if that is at most
  8 steps longer; with no such cell the party does not move and gets
  "You cannot reach <Name>." at once. It is planned again when they
  change cells; a dialog only pauses it (`talk_paused`), any key in
  `gui_frame()` / `game_talk_cancel()` drops it; `game_talk_arrival()`
  (after `game_leader_movement()`, no script running, leader standing)
  calls `gui_talk_to()` once in range, else gives the message. Plain
  clicks search the old area first (bounding box of party and goal plus
  12 cells), then the square for a way round; a goal reached in neither
  gets the cell of the old area nearest it (no long detours).
  With click_talk on, a click first asks `map_character_hover()` (exact
  box for the party): a party member other than the leader opens
  `gui_party_choice()` (DIALOG_TALK_CHOICE with one row, code 3, "Make
  leader" -> `game_set_leader()` exactly as DIALOG_LEADER, then the map;
  cancels any walk). No Talk row: the original never talks to the party
  (TALK TO WHO is `map_npc_stay_near(.., 0)`, which leaves it out). The
  leader's own sprite still walks there (unless HERE, below, opens).
  Objects (doors, signs, chests, bookshelves) are not tiles but command
  spots: rectangles (`map_is_in_spot()`) whose script runs when the
  leader steps in, then may wait at an ACTION (Use item, Skill, Magic,
  Get, Move...). Vol. I has no levers. With click_talk, `game_walk_to(x,
  y, spots)` aims a click on a cell whose ground the party can't stand on
  (`map_terrain_free()`: characters in the way don't count) at the
  enabled spot within 8 (2 cells) of it it is most likely meant for
  (`map_spot_near()`: things to read or do, ways out, empty ones, fights;
  rooms after things; then the nearest, then the smallest;
  `walk_spot`): the search's distance is to that rectangle, and a script
  message (or the script running) on the way pauses the walk instead of
  stopping it. So a click on Bag End's door walks in through the porch.
  The walk remembers the spot (`walk_spot_target`); `game_spot_arrival()`
  (after `game_talk_arrival()`: walk over, leader standing, no script
  running, no dialog) calls `gui_here_arrived()` if the party stands in
  it: HERE opens, or "There is nothing your party can do here." when
  the script waits for a skill/item/spell nobody has. Already standing
  in it, the click opens HERE at once (Bag End's library shelf, spot
  0x7d of map 1: Read gives paragraph 117 and Gandalf's letter, once).
  Hand pointer over objects (`gui_object_pointer()` from
  `gui_hover_begin()` when no character is under the pointer; needs
  here_menu and click_talk, not hover_names): the spot
  `game_click_spot()` gives (the click's own rule) is the one the party
  stands in and HERE has rows, or else its script (`spot_scan()`, cached
  for the last spot) shows text or has an ACTION entry the party could
  do, and has no COMBAT and no TELEPORT before its first ACTION (a
  hole climbed down by choice does get one). Vol. I:
  325 spots excluded, 262 with text, 6 with actions only, 169 empty.
  ~0.02 us per test.
  Doors and exits (`spot_is_door()`: teleports on entry to another map, or
  elsewhere on this one except on map 13, no COMBAT, one narrow rectangle)
  have a pointer of their own, `LOTR_POINTER_DOOR` (`game_click_door()`),
  and come first for clicks: `map_door_near()` reaches 18 units up over the
  picture of a door in the open (one can stand on the hill behind it) and
  10 over the light on the floor before an exit. On the way to a clicked
  door (`walk_door`) a spot in front of it skips its opening TEXT
  (`spot_start_quiet()`: "You are in front of the door to Bag End");
  arrived sideways the leader is turned as the script asks
  (`spot_door_direction()`) and it runs again; kept out by a locked door,
  HERE opens for the spot in front (the key).
  HERE (setting `here_menu`, default on, settings row "Click leader"):
  a click on the leader while the current spot waits at an ACTION
  (`spot_waiting_actions()`) lists only what the party can do: a skill with
  who has it ("Picklock (Pippin)"), "Use an item" if a member carries what it
  takes and "Cast a spell" if one knows it, plus Get / Buy when
  `spot_get_objects()` has something; wildcard entries and other types are
  left out. Which item or spell is never named (Scott: no spoilers): those rows
  open DIALOG_USE / DIALOG_MAGIC with the leader's list, or the first who has
  any (`gui_here_opener()`). Skills run DIALOG_SKILL's spot_action call, Get
  `dialog_get_show()`. While the script offers
  something the leader comes before a member drawn over them
  (`gui_hover_who()`: at the Ford all stand on one point). Hand pointer over the leader when it would open.
  Harness-checked on real data (outside the repo): Bilbo's chest
  (Picklock, then Get), Bag End key and door.
- **Giving and taking in one click** (parchment scrolls only):
  `gui_script_rests()`, called when a script ends or stops at an ACTION: if
  it waits for a TRADE (`spot_waiting_trades()`) of something somebody in the
  party has, to somebody near, `dialog_talk_choice_show()` opens with "Give
  <item>" rows (`gui_gives()`, codes GIVE_CODE + item, `gui_give()` does what
  TRADE does); a click on them (`gui_talk_to()`) brings it up again. If it
  told something (TEXT) and things lie there (OBJECTS_HERE), the GET scroll
  opens, once per state of the pile (`gui_take_offer()`).
- **Walking off:** an NPC_MOVE followed only by SOUND and NPC_DELETE of the
  same person (`spot_walks_off()`; in Vol. I only Lobelia's) does not hold the
  game: `game_walk_off()` walks them out while the script and the player go
  on. For saves they are gone at once (map -1); no clicks, hover or lists.
- **Faces beside the text:** `parchment_face(id)` before `draw_scroll()` puts
  that person's portrait at the sheet's left edge (talk, question and choice
  scrolls, `gui_scroll_face()`; not with the original menu bar, which shows
  it). The dogs (3, 132) have the wolf's portrait in the original;
  `fightui.c` shows ours (`dogface.h`).
- **The Ring of the dead:** `gui_pass_ring()`: if the list of a dead
  Ringbearer's things is closed with the Ring still on it, the leader, else
  the first alive with room, takes it (upstream ended the game; the original
  has no such text). It only changes hands if there is room for it. One who leaves
  by a script hands it over (`spot_keep_ring()`). With no room anywhere
  somebody leaves a thing behind (`character_make_room()`). Other things left on
  that list are gone: `gui_leave_ask()` asks once first (parchment scrolls only).
- **The dead** (`game_character_dead()`, fights and scripts): out of the party,
  off the map (map -1), not to be recruited. Script damage
  (`spot_change_stat()`, LORD.EXE's 0x17): stats stay 0-100, life, endurance
  or will at 0 kills, a wound that does not kill leaves at least 6 life.
- **Eating** (`character_use()`, LORD.EXE 0x1609d and its table DS:0x179e):
  food once a day (`last_eat`), ale apart (`last_drink`); athelas (0xaa) with
  herb lore (0x5b: Strider, Elrond...) heals the whole party 1-6, in fights
  too (`character_athelas()`); unlike there it is kept if nobody is hurt.
- **Wearing the Ring** (`game_ring_weighs()`, LORD.EXE 0x446 / 0x6916): 1 will
  when put on, 1 every 7 hours of the original's clock (46 s of play; ours has
  other hours); 0 = game over. Warnings at 10, 5, 2 are ours. The clock
  (`map_frame`) runs underground too, for hunger; not in dialogs or fights.
- **Taking from a pile** (parchment scrolls): the scroll's second line says why
  something was not taken (`dialog_get_note`: carries ten, knows the skill).
- **Nameless kinds** (`character_is_kind()`: ids 0x81-0x9f placed more than once: ghosts,
  men, trolls): never set `actived` for one, or none of them is placed on any map again.
  Sent off the map by a script, those in sight go (`map_kind_away()`) and their places
  are kept in `<places_gone>`; `character_places_load()` repairs older saves.
  So are those of the foes killed in a fight (`character_foe_dead()`; not of those one
  ran from) and of whom NPC_DELETE takes away (the star door): the dead stay dead.
- **Foes the party ran from** stay where they stand, as in the original (`map_foe_stays()`,
  `map_fled`); ours can be walked past, since only a script can start a fight (Attack
  needs a spot waiting for it). Those a script made are gone once out of sight. At most
  ten join a fight (`combat_enemies_full()`), the others look on.
- **SET_FLAGS** with 0x7f / 0xd7 and 0: dead (the barrow wight's prey, 3:51; the leader
  turned to stone, 13:42).
- **Sent home by a script** (DISMISS): willing no more, but for the ponies 0x0c, 0x0d
  and Bilbo, who can be fetched again as in the original (it only clears 0x20, in
  the party; 0x10, willing, is in the record's flags).
- **Ponies** (0x0c-0x0e: Rivendell, Bree, the Shire) carry 30 things, all others 10
  (`character_carries()`, LORD.EXE 0x17912): never write 10 for it. Lists and
  the sheet show ten at a time (UP DOWN; PgUp PgDn, `sheet_first`), the fight's
  Use list nine (N, `list_first`); the Ring
  goes to a pony only if nobody else is left (`gui_ring_room()`).
- **Shop:** GET with `dialog_get_to_buy` shows the silver on the scroll's
  second line, or what came of the last choice (`dialog_buy_note`:
  bought, can carry no more, too little silver); the list stays open.
- **Under the trees:** the original blocks all a tree's picture covers.
  `hd/props/<map>/walk.txt` (`free <x> <y> <width>`, 8x8 px cells; made by
  `tools/hdpack/walk_trees.py`, which never joins parts of the map the
  original keeps apart, nor opens a way round a command spot) lists the
  ground under the crowns of single trees; `map_terrain_free()` counts it
  as free while HD and its props are on. With them off,
  `map_can_move_to()` still lets someone who stands there walk out.
- **Furniture in the way:** `stop <x> <y> <width>` lines in the same
  `walk.txt`: ground under furniture only the HD houses have
  (`lotr_hd_furniture()`). `map_terrain_free()` counts it as blocked while HD
  and its props are on, never `map_place_towards()`; `map_can_move_to()` lets
  whoever stands on it walk off over the original's ground. Made by
  `hd-source/3d/homes/` (outside the repo: `models.py` the pieces, `plan.py`
  what stands in which house, `furnish.py` into cells and props,
  `walk.c` + `walkcheck.py` the test that no room, spot or person is cut off).
- **Following:** `game_follow_leader()` walks the party along the shortest
  way to the leader (`game_follow_search()`: steps outward from the leader,
  at most 40, stops once every standing member is reached). In the open the
  steps are the original's (longer distance first). The original walked
  straight at the leader, stuck at walls, and put whoever was 64 / 32 away
  on the leader's spot; that is now only for when there is no way.
  Nobody stands on anybody: on the way who is behind waits
  (`game_follow_waits()`, 3 cells apart, 2 in a party over 5); when the
  leader has stood 4 ticks who is too close steps aside to the nearest
  ground with room (`game_follow_aside()`, up to 8 steps, through the
  party); without room they stay. After a teleport too. Outside fights the
  leader is never held by somebody they already stand on (sent away in a
  doorway one step wide: `map_can_move_to()`).
- **Party bar** (`partybar.c`, setting `menu_bar` = original|party,
  default original, row "Menu bar"): with party, `main_menu_draw()`
  draws it instead (`party_bar_show()` in gui.c) and `map_display()`
  draws it with every map while `gui_party_bar_shown()` (not in BOOK /
  DIED); the map window keeps its full height in every mode
  (`gui_set_map_area()`), and it has the whole screen: no chain round it
  (the Tab overview keeps its chain). Layout H of Scott's mockups (after Solasta):
  over the map, no frame of its own, two pixmaps with transparent gaps
  (0xff). Faces in a row from the top left
  (`PARTY_BAR_EDGE`, 4, where the fight screen has its own): the whole portrait
  area-averaged to 24x19 (a third), a 7-row life bar with the life
  (green, gold at half, red under 6, grey "--"); frames gold leader,
  light parchment Give target, red combat turn. Icons centred along the
  bottom on black (`party_bar_area()`, 19 px, ends at y 196): the original bar's own pictures (GUI_MENU, 32x26 at x 124+39i,
  y 6 / 37) shrunk to 21x17 and mapped to the interface colours
  0x40-0x5f: Attack Get Talk Use Skill Magic Journal (View's scroll)
  Map (pixel art drawn in partybar.c, `map_art`, interface colours)
  Options (disk); combat Attack Magic Skill Use End turn (Exit's
  picture). Pointing at an icon shows its word above it. Icons with
  nothing to do are dark grey and ignore clicks (keys still work), by
  `party_bar_idle()`: the lists their dialogs would show are empty, for
  choosed_character else the leader (Attack: nobody near / in bow
  range; Get: no spot objects; Use: no items; Skill, Magic: none).
MAIN_MENU out of combat would look just like the map with the bar and
  take no clicks, so `gui_frame()` leaves it at once (`gui_menu_hidden()`),
  except after C (`menu_keep`), where a click on the map leaves it.
On the window the row is shown sharp: `party_draw()` (fightui.c)
  puts the fight screen's tiles (`tile_draw()`) over every slot of which
  each pixel is still as the bar drew it (`party_bar_slot_shown()`), so
  scrolls and films are never drawn over; a covered slot shows as before.
  The icons likewise (`party_bar_icon_shown()`): the original pictures at
  full size, dark as in fights; the map picture is `map_picture` there.
  Faces share 63 colours at 0xc0-0xfe (median cut over the
  faces shown; portraits bring their own 32 at 0x60, so only one shows
  truly at a time); `gui_set_palette()` puts them back; the overview's
  marker search stops at 0xbf with the bar on. Clicks: row and strip
  are clickmap blocks (never walk); GUI_MOUSE_KEY_FACE / SHEET (right
  click) / WORD keys, turned by `gui_party_bar_key()` (faces: leader
  via `game_set_leader()`, only in DIALOG_NONE / MAIN_MENU, not combat;
  words only there). Right click on the map does nothing with the bar.
  Sheet: DIALOG_SHEET (I, or right click a face; in combat only whose
  turn) -> DIALOG_SHEET_ITEM (Equip/Unequip/Eat/Use = DIALOG_USE's
  path, Give, Drop; Ring never dropped, given only by the dead) ->
  DIALOG_SHEET_GIVE (TRADE TO?'s list; `bar_targets` lights faces).
  `sheet_active` sends the trade / discard confirmations back to the
  sheet. Bottom-right scrolls and full-width messages sit above the
  strip when they overlap it and fit. Hover over a face: name,
  life/most, state under the row (`party_bar_hover()`, same label as
  hover names). Off is pixel identical (harness: all 14 screens) but
  for `game_set_leader()`: the new and old leader swap places, with the
  steps they are taking (upstream put the new one on the old one's spot,
  where the old one stayed, stacked: it is already "at the leader").
  The original Leader menu gets this too.
- **Simple bar** (`menu_bar` = simple, `gui_party_bar` 2 = BAR_SIMPLE;
  `hud.c`): the party bar's faces, its strip only in fights
  (`gui_party_strip_shown()`; use that, not `gui_party_bar_shown()`, to
  keep clear of the strip), and in the upper right a round map, to one
  scale (Tab; a + on its rim does the same),
  journal scroll (J) and cog (O), drawn through `overlay.c`, listed by
  `present()` while the 320x200 screen under them is as
  `party_bar_show()` left it (`hud_note_screen()`), so original scrolls
  and full screens hide them. Below the faces if those are too many.
  Clicks: clickmap key GUI_MOUSE_KEY_HUD, then `hud_at()` ->
  GUI_MOUSE_KEY_WORD + part. The map (`eye_make()`, 320 px, redone only
  when the party moves) samples a 2048x2048 picture of the whole
  map (`map_render_whole()`, HD: `hd/maps/<map>/whole.png`
  over it, made by `tools/hdpack/whole_map.py`); unexplored is brown.
  Tab with this bar opens the same map over the whole screen
  (`hud_big_draw()`, `gui_big_map()`): zoomed to what is explored, a - to
  close it where the + was. Pale dots on both are `map_people()`: everyone
  seen on this map (`map_seen`, on load those standing where it is explored),
  foes and things left out by portrait; names on the big one. The other bars keep the original overview.
  Only with this bar: the leader's scroll adds Cast a spell and Belongings
  (`gui_here_leader_rows()`; not on arrival at a spot), right click on a
  person (`person_click`) opens Talk / Attack once in range, party
  members offer Belongings and Dismiss (DIALOG_DISMISS_CONFIRM; not the
  Ringbearer), and sellers offer Buy: `spot_seller()` guesses
  who (scripts don't say: bartender 0x81, shopkeep 0x8a, blacksmith 0xd9,
  else the last one named before OBJECTS_TO_BUY), `game_walk_to_shop()`
  walks into the shop's spot first, where the goods are. A hint about
  clicking the leader shows the first three starts (`leader_hint` in
  settings.txt) or until it is done.
- **Combat rules** (`combat_roll()` and the ratings in combat.c, item
  tables in object.c) are LORD.EXE's own, read from its attack routine:
  chance to hit in percent = 3 * (str/4 + dex/2 + weapon + 4 if skilled)
  - ((dex + luck)/3 + shield 5 - leather 3 / chain, magic mail 6 +
  carried charms); damage = 1..weapon (bare hands 4) + weapon bonus +
  (str - 8)/6 - armour (1-5, or a creature's natural hide). Stats run
  0-100. The original has no spider / troll / Balrog specials. Not taken
  over: its turn and movement points. Its fighting styles (menu when
  attacking; tables at DS:0x458 attack, 0x45e defence, 0x464 damage) are
  only offered by the fight screen: one per weapon and only with its
  skill (sword 0x41 Block, axe 0x42 Swing, bow 0x45 Aim), Dodge with
  skill 0x46 instead of attacking. `combat_styles[]` has the numbers:
  Swing and Aim the original's, Dodge's and Block's guard raised from 3
  and 2 percent to 30 and 15. The dodge skill also gives its original
  +3 always. Spells
  in a fight are its magic routine's (file 0x16786; `combat_cast()`, both
  fight screens): never miss, ignore armour, cost 1-4 life (more than 5
  must be left; else nothing happens), end the turn like an attack.
  Firefinger 3-18, Vinecrush and Winterchill 2-12 at one foe anywhere in
  the fight, Healing Hand 1-6 to everyone else in the party, Illuminate
  light (no turn), Elbereth makes a Nazgul (0x95) flee and is used up;
  all others do nothing there. On the map (`gui_cast_spell()`) the same cost,
  and Healing Hand and Illuminate work; a script waiting for a spell gets it
  however weak the caster is. Words ("!") cost no life. Nobody left
  standing = the
  fight is lost: the knocked out die, those who escaped live.
- **Out cold** (party below 6 life in a fight, as LORD.EXE 0x5078): -1 life a round,
  dead at 0, 6 again once the fight is won. The fight screen says the rounds left
  (`fight_ui_bleeds()`); the original's does not.
- **Harder late fights** (setting `late_fights` = original|harder, default
  original, row "Late fights"): `combat_harden()` gives each foe's copy, on
  maps 9, 11, 12, 13, 15 life and 18 strength, times those of the party who
  stand / 9; not dexterity (that is how often they act), not the Fellowship
  (types 0xa0-0xa8). Tuned with the harness (`sweep.sh` in
  `~/.cache/lotr-fighttest`): life lost 5 -> 12 % a fight, all 65 still won
  by the bot, the worst (9:7b) 80 %. Rules in `tests/combat_rules.c`.
- **Fight screen** (`fightui.c`, setting `fight_screen` = original|new,
  default original, row "Fight screen"; design "No Panel" picked by
  Scott): with new, a fight fills the screen, `main_menu_draw()` and the
  party bar draw nothing, and `fight_ui_present()` (from
  `graphics_update_screen()`) lists everything anew each frame for
  `overlay.c`: rectangles and ARGB pictures in game pixels, drawn by the
  backend at the window's resolution just before presenting (layer TOP)
  or, HD only, between ground and characters (layer GROUND: lit cells,
  rings). Without HD the cells are 8-bit dots, `fight_ui_ground()` from
  `map_display()`. The turn order
  along the top and whose turn it is (bottom left) are tiles like the party
  bar's slots (`tile_draw()`; thin edges, Scott had the chain frames taken
  out); they glide to their places (`tiles[]`), at the start from the party
  bar's slots, enemies from the right. Made of the original's scroll, menu
  pictures, portraits and menu font (smoothed: scale2x three times, blur,
  cut); no stock UI look (Scott). Faces, enemies' too, are the original's
  portraits (`character->portrait`; every creature has one, number 45
  says "Not drawn yet": the sprite then). The Dodge, Swing and Aim
  pictures are drawn in code (`icon_dodge()` etc., in the menu's colours). Only shown in gui mode MAIN_MENU, so
  other dialogs still open over it. Layout unit is
  5/8 game pixel. Clicks: `gui_mouse_key()` -> `fight_ui_click()`: style
  pictures (keys 1-5), End turn, Magic / Skill / Use (M S U: a scroll
  over the pictures, `list_rows()`, with what each spell, skill or item
  does in a fight; a spell at a foe is then aimed, `aim_spell`; X, Escape or a
  right click backs out; "Drop or trade" opens the old USE menu),
  enemy or their face on the strip (walk up, attack), lit cell (walk).
  combat.c: `combat_reach()` (BFS, a step costs 15, an attack needs
  anything left), `combat_plan()` (steps then attack, run by
  `combat_frame()`), `combat_chance()`, `combat_order()`; results go to
  the log and pause ~9 ticks instead of waiting for a key. Smooth: a step
  starts in the tick the last one ended (`combat_walk_on()`), whose turn it
  is moves between ticks as on the map (`game_next_move()`; the overlay is
  listed again for each present by `fight_ui_present_between()`, which must
  not advance per-tick counters), and an attack lands on its 4th tick
  (`combat_strike()`). Off is pixel
  identical to before (harness, HD on and off), except that closing Help
  no longer ends the turn. The scripts put foes on top of the party or of one
  another in half the fights: `combat_spread()` (this screen only) moves such a
  foe to the nearest free ground the leader can reach, once the party has ended
  its steps. Help there lists the fight's own keys (`fight_text`,
  parchment scrolls only).
- **Parchment** (`parchment.c`, setting `scrolls` = original|parchment,
  row "Scrolls"; without the key it goes with `menu_bar`): `draw_scroll()`
  hands its text to `parchment_show()` and draws nothing into the 320x200
  screen; `fight_ui_present()` lists the sheets last, over everything.
  They live as long as the click map (`gui_clear()`), or until a cartoon
  or film; a new sheet replaces those it overlaps. Letters are the menu
  font's, smoothed and proportional, so a row is cut into pieces (two
  blanks, `scroll_tabs`, after "1.") that start at their column, and
  hotspots come from `parchment_letters()` / `parchment_row()`: never
  assume 8 px columns for clicks. Over 40 columns or 28 rows (Ctrl+W):
  the original scroll. The fight screen's scrolls use
  `parchment_paper()`. Harness: every letter clicked on both scrolls does
  the same. The last row, if it has only choices ("Skill Magic eXit",
  "UP DOWN eXit", "X. Exit"; `row_choices()`), gets each on a plate of its
  own (`plate_draw()`), lit under the pointer; the plate is what is clicked.
- **Character page** (`charsheet.c`, with parchment scrolls only): V
  (`dialog_view_show()`), I, right click on a face and Belongings all open
  `gui_sheet_show()` -> `gui_sheet_page()`, one page in DIALOG_SHEET with the
  chosen item in `sheet_item`; there is no DIALOG_SHEET_ITEM then. Keys
  (`gui_sheet_page_key()`): digits / up / down choose, E G D, V or I close;
  clicks are the spots of `charsheet_spots()`. Drawn by
  `fight_ui_present()` before the scrolls, gone with `parchment_clear()` or
  any scroll, except the give list and the drop / trade questions, which lie
  on it or, with room, beside it (`gui_sheet_page(1)` between
  `main_menu_show()` and the scroll; `parchment_show()` places them). Give
  is only offered with somebody near. What items do: `row_item()` of the
  fight screen (`fight_ui_item_text()`). Original scrolls: V and the sheet
  as before.
- **Flip the look (F7):** `gui_look_frame()` (gui.c, start of
  `game_next_frame()`) swaps the shown look with the other (`Look`: hd,
  display, aspect, widescreen, menu_bar, fight_screen, scrolls, hover_names, cursor,
  talk_topics; `look_1990`, or `look_new` if the player's own is already
  original). The backend only counts presses (`lotr_look_pressed()`); it
  happens in DIALOG_NONE, MAIN_MENU and DIALOG_SETTINGS, otherwise when the
  dialog closes; in a fight too (`combat_center_view()`; the fight's area
  is fixed cells, not the window). Only the player's own look is written
  (`lotr_setting_hold()`). A new visual setting belongs in `Look`. Flipped
  to 1990 = started in it, pixel for pixel (harness: map, menu, fight).
- **Notes (F12):** `note_frame()` (note.c, start of `game_next_frame()`)
  writes `<saves>/notes/<date_time>/`: `picture.png` (the window before it
  is presented, `lotr_note_take()`), `savegame.1` (`game_save_file()`; only
  where one can save) and `note.txt` (map, party, dialog, fight, script,
  look). It never touches the player's saves; "Noted" shows on a scroll.
  When Scott says something looked wrong, read these first (copies).
- **Scripts that change maps:** `game_leader_teleport()` to another pair of
  maps frees every `CommandSpot`, also the one running: touch nothing of
  `spot` after it.
- **Scripts that do not add up:** `spot_repair_action()` counts in the choice
  Buckland Gate's ACTION leaves out (picklock). "does not end at level 0" is
  harmless on maps 4 / 5 (orc camps) and 9.
- **Where a fight is:** its area is round the last map picture's centre
  (`map_get_center()`); `combat_start()` draws the map first if the leader is
  outside it (moved, not drawn yet), or the party would end up at the old place.
  Who joins (`map_attacking_character()`) goes by the 320 wide screen, never the
  window's width: in 1990 those on the screen did. Those hostile by nature
  (`Character.hostile`, byte 11 & 4 of their record: orcs, trolls, wolves, spiders,
  Nazgul...) join unnamed (`map_attacking_by_nature()`): the guards of 9:6d.
- **Thin ice** (map 7, the cave before Caradhras's bird): one can walk on it and
  fall through (7:71), as in the original (`map_thin_ice()`; there all ice, 13, is
  free); clicked walks go round it (`map_on_thin_ice()`). Pits (6) stay shut here:
  there the leader who steps into one dies (LORD.EXE 0x45f0).
- **Climbing** (`map_climb_mode`, rock, terrain 3, outdoors only): on with skill
  0x48, off with 0x49 / 0x4a and on a new map; whoever stands on rock after a
  load or a map change is climbing (`map_climb_where_stands()`), or they were stuck.
- **Gandalf mourned:** game register 0x14 is set when he falls at the bridge (9:1e), so
  that Galadriel (10:52) asks for him; no script of the original sets it, her words
  were never seen. Also tested but never set: game 01, 0e; harmless leftovers.
- **Pauses in scripts** (command 0x19, `spot_pausing()`): the map as it is
  (mist: blinded, blindfolded, Gandalf before the Balrog; the tumble down a
  cliff) for n/18.2 s. No menus meanwhile; Space, Enter, Esc or a click ends it.
  Still ignored: 0x32 (nobody leaves the window in the fight that follows), 0x42.
- **Script commands** (`spot.c`) follow LORD.EXE's own interpreter (read
  with its EXEPACK removed): 0x34 GAME_REG_OFF; 0x44 n paragraphs in a row;
  0x02 sorts people into 0xfa passed / 0xfb failed (0xfc / 0xfd one of them at
  random), kept in `spot_people` (saved); `spot_who()` turns every "who" code
  (f0 party, f1 one, f4 leader, f5 / f6 the others / one, f7 Ringbearer, f8 /
  f9, fe who did it, ff all but them) into people; NPC_CHANGE_STAT is random
  between its 5th and 4th byte, per person; SET_FLAGS (0),0x84 makes a member
  leave and fight (`spot_turn_hostile()`); a leaver hands over the Ring
  (`spot_keep_ring()`), and with DISMISS's second byte their things. Offsets of NPC_CREATE
  and TELEPORT are signed 16 bit (0xffff in TELEPORT: this one stays);
  NPC_CREATE steps off blocked ground towards the leader
  (`map_place_towards()`; not tentacles). REGISTER
  is per pair of maps, GAME_REG global. Winning the last fight (13:9) after
  the wizard staff goes on to the ending; the original stopped there.
- **Hover names:** `lotr_mouse_position()` (contract) gives the pointer
  in the same screen pixels as clicks, 0 if it is outside, auto-hidden,
  or has not moved since a key press (or window leave / resize / focus
  loss / view change from Pixel shape or Widescreen);
  `lotr_mouse_pointer(LOTR_POINTER_ARROW|HAND|DOOR|TALK)` sets the pointer
  (TALK, a talking face, over people outside the party): the
  game's own (setting `cursor` = game|system, default game, settings
  row "Mouse pointer"; `lotr_cursor_game()`) are an arrow and a pointing
  hand drawn as 14x17 pixel art in `lotr_sdl2.c` (`cursor_art`, menu
  gold 240,160,0, browns, near-black outline; nothing copied from the
  game), made with `SDL_CreateColorCursor` at the window's whole-number
  scale (min of window w / fb_w and h / view height, 1..8; nearest), so
  hardware pointers, never in the frame, saves, HD mask or screenshots;
  hot spots arrow tip, finger tip. Rebuilt when the scale changes
  (checked on each call, on SIZE_CHANGED and in `lotr_apply_view()`).
  If SDL can't make them it logs "lotr: game pointer: ..." once and uses
  the system's: SDL's system cursor (no-op if it can't be made, the
  arrow falls back to SDL's default); all freed at close. `game_next_frame()` brackets its
  `graphics_update_screen()` with `gui_hover_begin(map_shown)` /
  `gui_hover_end()`: with no dialog, no combat, no spot running and the
  map just drawn, the name from `map_character_hover()` (like
  `map_character_at()` but party members too) goes in a label above the
  sprite's box (below if no room, clamped to the map window) via
  `graphics_overlay_begin/end()`, which keep and put back the pixels
  and the HD mask under it: the label exists only while that frame is
  presented (never in saves, dialogs' backgrounds or the draw list).
  Hand pointer over anyone but the leader when click_talk is on, over
  the leader when HERE would open;
  With a dialog open `gui_dialog_pointer()` decides: a hand over a click
  map hotspot whose key the dialog knows (none in messages, where a click
  anywhere goes on). Cartoons and films set the arrow.
- `liblotr/lotr_sdl.c` is the **dead SDL1 backend**. Don't edit or copy from it.
- **Keys / dialogs:** `gui_frame()` in `gui.c` dispatches on literal chars
  (space, a c g h l m o q s t u v; i with the party bar). Options menu: s save, l load, m music,
  p pause, c configure (settings screen, `dialog_settings_*` in gui.c),
  q quit. Save/load list slots 1-9 with leader, region, date;
  load also offers Q (`savegame.quick`, F5/F9) and A (`savegame.auto`,
  written when a new map is entered, once `game_can_save()`) and T
  (`savegame.timed`, every `timed_saves` = 3 minutes of walking,
  `game_timed_save()`; also `game_closing()`, the backend's
  `lotr_set_close_hook()`, when the window is closed or Quit chosen after
  20 s of walking since the last save) and B (`savegame.fight`,
  `game_fight_save()`: before a spot whose script has a COMBAT starts, with
  the leader a step back, so that loading it does not start the fight). At the start `gui_start_list()`
  (setting `start_list` = on|off, default on, settings.txt only) opens the load
  list if a save is there: C / Enter the newest, X anew. After a defeat (`gui_died_show()`; setting
  `after_defeat` = load|quit) the load list opens; a game loaded there leaves
  whatever script or fight they died in by `game_leave_frame()` (longjmp to
  the start of `game_next_frame()`, after `combat_abandon()`); F9 in a
  fight does the same). Saves are
  plain XML, written to `.tmp` then swapped in; slots 1-9 keep a `.bak`.
  `game_open_save()` validates a file before `game_load()` touches state.
  After loading the party can always move (`game_moving`): a script that held
  them (the Ford, 6:1d; the webs in Moria, 9:3b) starts anew.
- **Talk:** T -> `dialog_talk_main_show()` -> TALK TO WHO ->
  `dialog_talk_show()`; `gui_talk_to(id)` skips the lists and sets
  `talk_direct` (eXit / empty question go back to the map via
  `dialog_talk_leave()`; cleared by `quit_menu()` and the TALK menu).
  If no TALK spot action would fire (`gui_talk_script_waits()`, the
  same test as `spot_action()`, which runs first otherwise) and
  `gui_can_recruit()` (exactly when T, Recruit, them would succeed:
  willing, not in the party, party < 10, listed by `map_npc_stay_near()`
  from the leader), it shows DIALOG_TALK_CHOICE (title = name, 1. Talk
  -> `gui_talk_direct()`, 2. Recruit -> `game_recruit(c, 0)` then the
  map; eXit/Esc/right click -> map). This tells the player who is
  willing to join, by design (Scott asked for it).
  Keyword tables (`texts[1..]`, filled by map scripts): walk them with
  `character_question_entry()`, answer with `character_question_answer()`
  (the original matcher: first keyword the question starts with).
  `topics.c` picks the rows for "ABOUT WHAT?" (setting `talk_topics`):
  each row sends the stored keyword through the same Enter path; digits
  pick rows (keywords never contain digits); Off is pixel identical.
  On parchment scrolls the last row is eXit (`question_exit`): a click on it is
  GUI_MOUSE_KEY_BACK, never the letter x.
  Escape on an answer a script waits for (`gui_talk_escape()`) does what eXit
  does, its paragraphs too, or what the answer sets going would be lost.
  At a yes / no question Escape does nothing (the script would go on with
  whatever it tested last: at Elrond's council No, the game over).
  Seen offers what was asked of anyone or read, plus NEWS always (the
  universal opener gives nothing away); order: asked of this NPC, NEWS,
  the rest.
- **Book paragraphs in talk** (setting `book_paragraphs` = on|off, default
  on, settings.txt only): a talk text that says "See paragraph ..." shows
  those paragraphs (`talk_pages_*` in gui.c; several one after the other,
  X skips the rest, all go in the journal), then the talk scroll with
  the words before that sentence, or the name; with neither words nor
  questions it does what eXit does (spot QUESTION actions still fire).
- **Data paths:** `lotr_data_directory()` in `utils.c` resolves `$LOTR_DATA`,
  then `<exe dir>/cd`, then the compiled default. Saves: `<exe dir>/saves`
  on Windows, `~/.lotr` elsewhere. Reads go through `lotr_fopen()` /
  `lotr_file_exists()`.
- **Paragraphs:** story text comes from `para.dat`; see `gui_paragraph()`,
  `gui_paragraph_question()` in `gui.c`.
- **Cutscenes:** `av_play()` in `av.c` plays `<name>.av`, else falls back to
  `<name>.mpg` via `mpg.c`, else skips (never exits). ReelMagic MPEGs are
  "magical": scrambled P/B f_codes and frame-rate code; `mpg.c` recovers the
  f_code (TSN 3/8 method from DOSBox Staging). `pl_mpeg.h` is vendored and
  patched in four places marked `LOTR patch`. Keep them if you update it.
- **Screen size:** `screen_width` (graphics.c) is 320, or wider with
  widescreen: `lotr_screen_width_wanted()` from the desktop's shape,
  multiple of 8, max 864 (32:9 with 4:3 pixels; Scott's monitor is
  5120x1440); `graphics_apply_screen_mode()` reallocates.
  The engine's large-screen path draws the map full height with the menu
  bar (centred) over it. Cartoons and .av frames are centred. In
  cartoons every place, also of what is copied from the screen, is the
  window's (`graphics_set_window()`), and their buffer is 320 wide. With the
  4:3 pixel shape the backend's logical size is w x 240 (no integer
  scale; sharp mode prescales by whole numbers, then linear) and mouse y
  is mapped back to 200 rows. Settings: `aspect` (4:3|square),
  `widescreen` (on|off). Use `screen_width`, not `SCREEN_WIDTH`, for
  layout.
- **Display filters:** `lotr_show_screen()` in `lotr_sdl2.c` presents the
  frame as sharp (default), smooth (hq4x, then linear) or CRT (3x nearest,
  linear, scanline overlay sized to the integer window scale). F10 cycles,
  handled in `lotr_poll_events()`. hq4x is vendored (`hq4x.c`, `hqx.h`,
  `hqx_common.h`, from grom358/hqx) with three `LOTR patch` changes; the
  harness checked it byte-identical to the original library.
- **HD:** F8 / `hd` setting (default off). `map_display()` records a
  draw list (`drawlist.c/.h`): header (map window, tile set id, map id,
  mode, fog colour, light mode, fade, palette-cycle step and groups from
  `map_get_cycles()`), TILE {id, x, y, cycle group, map_x/map_y
  (place on the map in tiles, cell = /4), large tile of that cell} from
  `map_draw_tile()` and SHAPE {id, frame drawn, rect, pixels, character}
  from `shape_draw()` (Shape has `id`; `character` is the `type_id` of
  the character being drawn, set by `drawlist_set_character()` around
  `character_draw()` in `map_display()`, else -1; combat enemies are
  copies with ids >= 0x100 and keep the original's `type_id`), plus copies of the map window after
  the tiles ("base") and at the end ("picture"), and a mask of map
  pixels last written by anything unrecorded: graphics.c reports every
  screen write (`drawlist_note_*`), so spots, menus, scrolls and effects
  stay marked. Invalidated by full clears, `graphics_set_background`,
  cartoons, films, map loads, resizes. `hd.c` (backend side, called from
  `lotr_show_screen()` only while the list is valid) draws base through
  the active palette (exact fade/cycling/fog), then pack tiles
  (colour-modulated by fade) and shapes (pack or original pixels), then
  the 8-bit screen as an overlay that is clear where the map picture
  still shows. Square pixels draw in logical coordinates; 4:3 and CRT go
  through a target texture at the sharp prescale. Logical size never
  changes (mouse unaffected). Pack: `hd/` next to the exe or `$LOTR_HD`
  (`lotr_hd_directory()`): `tiles/<set>/<id>.png`, `<id>_<n>.png` (after
  n palette rotations), `shapes/<id>_<frame>.png`, and per character
  `shapes/<character>/<id>_<frame>.png` (looked up first, then the shared
  file, then the original pixels, per frame; folders indexed once into
  a sparse list, e.g. `hd/shapes/160/5_2.png` is Frodo only; the hobbits
  160 Frodo, 161 Sam, 162 Pippin, 163 Merry all use shapes 0-5; ids in
  dumpart's census "Characters" section); any size, scaled
  linear; read with vendored `stb_image.h` (own unit `stb_image.c`).
  Map-cell art `maps/<map>/<cx>_<cy>_<large>.png` (cx, cy 0..63; a
  cell is 4x4 tiles, 128x128 game px): seamless ground per map, used
  only while the item's large tile (map_get_desc) equals `<large>`,
  drawn once per visible cell as one quad at its first TILE item,
  fade-modulated; transparent shows the base (not tile pack). Priority
  cell, tile pack, original. Indexed once per map id, textures lazily
  in a 64-entry LRU (`hd_set_cell_cache()` for tests), dropped on map
  change; unreadable files logged once. Vol. I changes `map_desc` only
  in `map_set_map()` (which invalidates the list); underground and
  indoor areas are separate map ids (odd maps; set 10 or 314), so
  outdoor art never covers them; buildings are TTT-only and record -1
  positions.
  Props (`hdprops.c`, `hd_props` setting, default on): `hd/props/<map>/
  props.txt` (`image <name> <file> <ax> <ay> <ppg> [sort dx dy ...]`,
  `prop <name> <x> <y> [scale s] [sorty dy]`, map pixels; format in
  hdprops.c's header) stands offline-rendered sprites on the map in the
  shape pass: each is drawn just before the first character shape whose
  feet (the `character_draw()` point, recorded as the item's anchor, -12,
  -4) are at or south of its sort line (a polyline from the anchor, ends
  level); the engine's shape order is never changed. Placed from the
  ground's offset (the list's `view_x/view_y`) in whole window pixels,
  so pixel-exact with the ground through scrolling and in-between
  presents; fade-modulated; under the 8-bit overlay. While a map's props
  are shown, `maps/<map>/<cx>_<cy>_<large>_clean.png` replaces the plain
  cell art (painted objects removed, prop shadows baked in). Off (or no
  list) is pixel identical to no pack. Textures per map, halved on load
  while >= 2x the screen scale, at most 256 MB (least recently drawn
  dropped; `hdprops_texture_bytes()`). A prop drawn after a party
  member's shape (`DrawItem.party`, `drawlist_set_party()`) and covering
  >= 40% of its original pixels (prop's opaque game-pixel mask) fades
  to 0.4 alpha over 150 ms by `hd3d_clock()`, per present, and back.
  Presentation only: walking, hover and click boxes are the engine's (a
  hidden character stays clickable).
  Tile set ids in Vol. I: 2, 10, 290, 314, 322. `tools/dumpart <dir>`
  dumps all tiles/shapes with those names plus a census and each map's
  layout (`maps/<map>.txt` tile ids, `maps/<map>_cells.txt` large tile
  ids) (never inside the repo). `tools/hdpack/` (Python, stdlib only but
  `paint_indoor.py`, which needs numpy;
  README.md there) generates characters with PixelLab (`generate_character.py`; create/
  animate spend generations), fits them to the game
  (`build_character.py`: 0.4 slant, 12 px shadow, one anchor per
  direction, 4x the original frame), rebuilds the hobbits from
  `characters.json` (`build_all.py`, byte-identical to the installed
  pack) and makes labelled test tiles; `paint_map.py` paints a map's
  ground as map-cell art from four textures (colour rules tuned for the
  Shire, set 2, only; whole map 0 = 4096 files, ~340 MB, ~7 min);
  `paint_rooms.py` goes over its cells afterwards for the houses on those
  maps (2, 4 and 0): plank floors, furniture and walls back from the
  original (paint_map.py takes floorboards for dirt); run it from
  paint_map.py's cells, after clean_cells.py;
  `paint_wilds.py` (numpy) then repaints what paint_map.py left of the
  original outdoors: rivers, pebble banks, boulders, ruins (maps 0, 2, 4;
  map 0's boulder walls are props: `--props-walls 320-344,353`). Water:
  cell art that is clear where `maps/<map>/water.txt` (`cx cy mask`, a bit
  per tile) says so shows moving water (`hd_draw_water()`: `water.png`,
  512x512, rgb the water, alpha the ripples; three drifting layers by
  `hd3d_clock()`; while any shows, `lotr_hd_animating()` is true). No
  water.txt: the original's tiles, as before. Order after painting a map:
  paint_map, clean_cells, paint_rooms, paint_wilds, whole_map;
  `paint_houses.py` (numpy; maps 0, 2, 4, ~10 min for map 0; map 6 = Rivendell,
  ~1.5 min, tables of its own in `rivendell()`; before its trees' `_clean`
  cells, see HANDOVER), after
  paint_straw: walls, windows, floors, lamps, signs, stairs of the houses, the
  mill, garden walls and Bree's town wall, by the colour of each original pixel
  (`kinds()`), furniture taken out (`BARE`); start it from cells it has not
  painted yet (it finds old ground by the original's pixels);
  `paint_straw.py` (numpy), after paint_rooms / paint_lands: stalks of straw in
  the stables and barns (maps 0, 2, 4, 6; in set 322 those tiles are boulders);
  then `whole_map.py --only <new cells>`;
  `paint_bridges.py` (numpy), after paint_wilds: the wooden bridges with
  stone walls (maps 0, 2) drawn anew, lone specks of the original taken off
  roads (0, 2, 4); those lying east to
  west and a jetty (map 0) with `--lying` (`across()`, also Bree's);
  map 10's three bridges and its landing on posts are listed in `LORIEN` there;
  `paint_talans.py` (numpy, 6 s): Lothlorien's houses (map 10, cells 53-62,
  0-18), floors with leaves for walls: boards anew, walls put together from the
  crowns of that map's tree props (so after those), furniture taken out;
  then whole_map;
  `paint_ditch.py` (numpy, 7 s), after paint_bridges: the dry ditch round Bree's
  wall and the plank bridge at its west gate (map 4), then whole_map;
  `paint_hills.py` (numpy, 10 s a map): the slopes of the hills on maps 2 and 4,
  as paint_lands has them; once only over the same cells; then whole_map;
  `paint_edges.py` (numpy; maps 0, 2, 4, 6, 10, 12): the black beyond the
  world's end, where it can be seen, as forest of the map's own tree props
  (cells `<cx>_<cy>_0.png`, and props `edge_*.png` for the crowns that hang
  over); refuses a pack that has them; then `prop_sizes.py`;
  `paint_slopes.py` (numpy, 10 s a map; maps 2, 4, 6, 10, 12), after
  paint_hills / paint_lands: takes their hill shading off and shades the two
  round hills all others are made of (`MOUNDS`) as mounds lit from the lower
  right; the bank of map 2's pond by the original's light;
  `paint_leftovers.py` (numpy, seconds), after all others: holes in the ground
  (0, 2, 6, 12), stones, ferns and the wall of ice in caves (3, 5, 7, 11), lava
  and coals (9, 13). Lava is a second water: `lava.png`, `lava.txt`
  (`waters[]` in hd.c, slower, glowing ripples). Each once only over the same
  cells, then whole_map;
  `paint_caves.py` (numpy, a minute a map; 3, 5, 7, 9, 11, 13), after
  paint_leftovers: the line between cave floor and rock drawn clean with a rim
  of whole boulders (`RIM`, `RIM_314`: the tiles with both), snow in drifts
  where its tiles end (7);
  `paint_mood.py` (numpy, ~10 min for 12; maps 12, 13), last of all but
  whole_map: Dol Guldur's own colours, cells, props and water.png: sick grass
  with dead patches, more so near the great fortress (`gloom()`); inside
  violet iron walls on greenish stone, not Moria's;
  `paint_fields.py` (numpy, 2 s a map; maps 0, 4, 6, 10): ploughed earth in
  furrows for the fields' bare sand; once only over the same cells, then
  whole_map;
  `paint_ground.py` (numpy, ffmpeg; map 0, some 20 min for both), last of all
  but whole_map: grass and dirt roads laid anew without repetition, tufts, bare
  spots, wandering road edges, pebbles; a second time with `--plain` for the
  cells shown with the props off. Keeps fields, straw, shadows, the forest
  beyond the world's end. Run it with MALLOC_MMAP_THRESHOLD_=1073741824
  MALLOC_TRIM_THRESHOLD_=4294967296, or it is far slower;
  `paint_lands.py` (numpy, a few minutes a map) does maps 6, 12 (set 290) and
  10 (set 322) alone, water and all, with the rules of the three; then
  whole_map. Set 322 is set 2's drawing in other colours (`LORIEN` turns them
  back to tell what a pixel is); its lists say which tiles are mountains,
  snow, roofs, marsh, hills, flowers, docks;
  `paint_indoor.py` does the indoor maps of set 10 (1, 3, 5, 7, 11) and
  set 314 (9 Moria, 13 Dol Guldur: same drawing in other colours, told
  apart by translating them to set 10's; carvings kept, eyes redrawn,
  Moria's lake as moving water) procedurally: planks, hall flagstones, cave earth, rock stones,
  the halls' walls, pillars, torches, bridges, tombs' outlines, stairs, gates, doors and
  carpets (`stonework.py`), and
  snow/ice for map 7's icy area (by tile id, 452-493); plain
  rock cells (large tile 0) only within `--margin` 4x2 cells of anything
  else (all five ~0.8 GB; write to a real disk, WSL's /tmp is a RAM
  disk).
  `paint_lakes.py` (numpy, 45 s for all), after paint_indoor: moving water for
  the lakes, pools and streams of maps 3, 5, 7 and 11 (`_clean` cells too); from
  cells it has not done yet; then `whole_map.py --only <new cells>`.
  `hd/props/<map>/sizes.txt` ("<file> <w> <h>", made by
  `tools/hdpack/prop_sizes.py HD/props/<map>`): run it whenever props.txt or
  its pictures change; without it every picture's header is opened when the
  map is entered (2-3 s on Windows), a wrong size corrects itself.
  Read ahead (`hdload.c`): a low-priority thread reads and decodes the cell
  art and props up to 128 map pixels outside the window
  (`hd_cells_ahead()`, `hdprops_ahead()`, asked every frame);
  `hdload_get()` hands the pixels over when they are drawn, or reads them
  then and there. Textures are only made on the renderer's thread; 96 MB
  ready at most; ended by `hd_flush()`.
  Figures likewise: `map_display()` lists who is within 320 map pixels of
  the window (`drawlist_add_ahead()`), `hd3d_ahead()` loads their models one
  at a time in a thread (30-60 ms each); a monster a script makes on the spot
  is still loaded as it appears.
  With no pack and the sharp filter, HD equals HD off pixel for pixel;
  the smooth filter is shown as sharp in HD, and CRT in HD is close but
  not identical (brightness added after scaling, sharper on
  big windows). Pack names must round-trip exactly (`7.png`, not
  `007.png` or `7.PNG`); PNGs over 4096 px are refused
  (`STBI_MAX_DIMENSIONS`). A tile with cycling colours and only
  `<id>.png` is drawn static; `<id>_<n>.png` frames animate it; a tile
  using two cycle groups follows only the first (water, underground
  water, lava, fire). The 4:3 / CRT target is the window's resolution
  rounded up to whole multiples (no sharp-filter cap), limited only by
  the renderer's max texture size; `lotr: hd: drawing at WxH` is logged.
  The settings screen's HD/Display/Fullscreen rows are not redrawn when
  F8/F10/F11 is pressed while it is open (until the next key there).
  Live 3D characters (`hd3d.c`, backend side; cgltf 1.15 vendored as
  `cgltf.h`/`cgltf.c`, stb_image also decodes JPEG): `hd/models/<character>.glb`
  (+ optional `.json`: girth[4], height[4], anchor[4][2] in quarter game
  px from the box centre, walk_shapes[4], stand_shape) is drawn before the
  pack for walk shapes 0-3 and stand shape 5; attack shape 4 (json
  `attack_shape`) only with `Attack_<d>`/`Attack` clips, else pack PNG.
  Live attacks: the clip plays from its start when shape 4 appears (60 ms
  in, 150 ms out, turn instant); rigid mesh nodes `weapon_<bank>` under
  the right hand are shown only while attacking with that bank (overlay
  id - direction; `hd3d_set_weapon()` from hd.c). hd.c's
  `hd_attack_overlay()` leaves out the original weapon overlay (the item
  next to the attack frame, same character and anchor) when
  `hd3d_attack_weapon()` says the model covers that bank (222 bare
  hands always; else it needs the node). The clip goes on to its end after
  the game's shorter attack, unless they move or turn (`bite`). Facing up
  the arm is turned out by `tools/hdpack/swing_up.py`. The hobbits' bake (outside the
  repo, bake_char2.py) poses Attack by IK (stand, wind-up, thrust, hold,
  stand over 0.4 s) and carries 228 dagger, 234 sword, 240 club.
  Clips `Walking_<d>`/`Idle_<d>` (d 0 up 1 right 2 down 3 left; else
  `Walking`/`Idle`), sprite-look tweaks baked into them offline. CPU
  skinning, oblique ortho (40 deg, lean 0.4, 13.5 px/m at 4x), 2x
  supersampled z-buffer raster, 3 toon bands, silhouette-edge lines,
  outline, soft half-dark shadow (`SHADOW_DARK`, `SHADOW_SOFT`); rendered at the HD scale (4..6x) into a streaming
  texture per instance (keyed by character + nearest previous position,
  so duplicates keep their own turn/blend state), re-rendered only when
  the pose changes. Turn eases 120 ms, walk/idle blend 150 ms, real
  clock with dt clamped to 100 ms (`hd3d_set_clock()` for tests). While
  a model was drawn, `game_next_frame()` allows between-tick presents
  even standing (`lotr_hd_animating()`). Idle actions: optional clips
  `Act<n>_<d>` (n 1..8, else `Act<n>`); a figure standing still (same
  place, direction, shape, drawn every HD frame) while
  `lotr_hd_idle_actions()` is on (`game_next_frame()`: map shown, no
  combat; off in dialogs and spot scripts) and the map is not fading
  (`hd3d_set_fading()` from hd.c) waits a random 6-20 s (per-instance
  xorshift, seeded from slot, character and position), cross-fades in
  over 400 ms, plays it once, fades back; any change cuts it (150 ms).
  The installed hobbits have Act1 stretch, Act2 scratch head, Act3 look
  around (Meshy library 12, 36, 338; Frodo's retargeted from Sam's by
  world-rotation offsets calibrated on the shared Idle clip, ~1 deg).
  Strider (164) has a model too: the json's walk_shapes/stand_shape/
  attack_shape name the Human sprite's shapes (24-27, 29, 28), anchors
  fitted to it; a sword (234), Act1-3 as the hobbits. Nazgul (149, copy
  as 200 Witch-king): shapes 210-213, 215, 214; cloak weighted to the hips.
  Orc (148, copies 152 Uruk, 153 Snaga, 213 Grimbosh): shapes 114-117, 119,
  118; weapon banks 348 cleaver, 384 bow (orc overlays are 336 + 6 * class).
  Wolf (145, copy 155 Warg): shapes 6-9, 11; four-legged Meshy rig, clips
  `_0`/`_2` turned 14.4 deg against the slant. Its bite has no frame of its
  own (`character_draw()` shows a walking frame, `drawlist_set_attack()` ->
  `DrawItem.attack`): hd3d plays Attack for it, to the end though the
  game's attack lasts 2 ticks. Dogs (3, 132)
  share the sprite; their model is the wolf's, repainted, ears flopped (`dog.py`).
  Hobbit townsfolk (34 ids: 129, 136-138, 169-176, 180, 181, 203-206...):
  two models, recoloured per id; shapes 0-5, 90-95 women, 96-101 the young,
  102-107 the old.
  Men (8, 133, 141, 144, 156, 179, 184, 211, 225, 238; women 183, 202, 226):
  two models likewise; shapes 150-155, 24-29, women 192-197.
  Gandalf 165, Gimli 166, Legolas 167, Boromir 168 (22 December): shapes
  78, 30, 18, 24 + 0-3 walk, 4 attack, 5 stand; banks 228, 234, 240, 246
  axe, 270 bow. A mesh node `weapon_-1` shows whenever no weapon does:
  Gandalf's staff.
  Elves and dwarves (23 December): own models for the ladies (196 Galadriel;
  191, 139, 235; shapes 132-137) and the lords (189 Elrond; 197, 188, 178,
  234; shapes 18-23), recoloured per id; 134, 236, 233, 192, 193 are Legolas's
  model, 135, 1, 177, 187, 194, 237 Gimli's, 6, 7 Gimli as ghosts, 230 a
  woman of Bree.
  Barrow-wight 151 (shapes 156-161, no weapon), troll 154 (126-131; banks 456
  + 6 * class: 486 mace, 492 club), ghosts 147, 207 (204-209, bank 528).
  Radagast 239 (Gandalf's model, 72-77), Olog-hai 157 (the troll's), Drisnak 11
  (the orc's).
  Tom Bombadil 182 (Gimli's model, 72-77), Gollum 199 (138-143, bank 396;
  made in code), Balrog 195 (the troll's body, wings, whip and fire on bones of
  their own; 48-53). The original draws the Balrog in two halves (shape + 6 is the
  other): `hd_draw()` leaves out the second when a model drew the first.
  json `shadow_open` (default 3): how thin a shadow may be, 1 for Gollum.
  Spider 146 (12-17, no weapon): made, rigged and moved in code (`spider.py`).
  Ponies 12, 13, 14, 131 (66-71), eagle 9 and birds 201, 232 (174-179),
  tentacles 158 (168-173, clips `_0`..`_3` so they always face us), tree men
  150, 210 (186-191): the same way (`beasts.py`). Ghosts 212, 228, 229 are
  147's, Wizard 142 Gandalf's, Taffy 173 (306-311) a hobbit woman
  (`copies.py`). The door (317, map 1) and
  the raft (221, map 5) are pictures drawn by `tools/hdpack/things.py`; the swan
  ship and the statue never show in Vol. I.
  Setting `hd_models` (on|off,
  settings row "HD 3D figures"); loaded lazily, freed by `hd_flush()`;
  a bad file is logged once and the pack is used. ~0.8 ms per figure
  at 4x, ~1.2 ms at 6x.
  In-between walking frames (trial, Frodo's pack): per-character
  `<id>_<frame>_<sub>.png`, sub 1..n-1 (counted up to the first missing;
  `_0` is never read) cut a walking frame into n parts. Game rate: a tick
  is 50 ms (`FRAME_TIME`, 12 with Shift), a walker moves 2 units = 4 game
  px per tick, a step (one walking frame) is 2 ticks, a cycle 400 ms.
  `character_draw()` records how far into its frame a walker is
  (`DrawItem.walk`: (pos & 3) * 64, `walk_rate` 128/tick);
  `map_display()` records `dx/dy` per character and `game_draw_map()`
  the view's `scroll_x/y` for the next tick, only when sure
  (`game_next_move()`: called from `game_next_frame()`'s own draw, no
  spot running; the leader, and followers when following). If the pack
  has any in-between file (`hd_has_between()`), `game_frame_wait()`
  (the main loop's wait, replacing `lotr_timer()` there only) shows 3
  more frames per 50 ms tick via `lotr_show_screen_between(t)`: map,
  tiles, cells and shapes shifted t/256 of the way (the uncovered edge
  keeps the recorded base), the 8-bit overlay not moved, hover label
  redrawn. So 80 fps and 16 poses per cycle while walking; standing,
  dialogs, spots, combat and Shift-speed show 1 per tick as before. No
  sub files or HD off: unchanged (harness-checked pixel-identical).
- **Journal:** `journal.c` records paragraphs (by number, text read from
  para.dat when shown; `gui_paragraph_plain()` copes with
  `gui_paragraph_scroll()` zeroing line ends), conversations (speaker,
  matched keyword, text; not the 0x100 "don't know" or an NPC's default
  reply) and script `TEXT` messages minus `journal_is_noise()`; repeats
  are skipped. Hooks: `spot.c` TEXT/TEXT_PAR/QUESTION_PAR,
  `dialog_talk_show()`, `dialog_question_key()`. Saved as `<journal>` in
  the save game (`<message>`, never `<text>`: libxml names whitespace
  nodes "text"). Viewer: `dialog_journal_*` in gui.c, key J.
  NPC talk tables are filled by map scripts as you play, so a harness
  needs a loaded save or must set `character->texts` itself.
  Answered keywords (and who) are also kept as topics
  (`journal_add_topic()`, saved as `<topics>`; older saves rebuild them
  from the journal's conversations). `journal_epoch()` changes on
  clear/load; `topics.c` keeps an upper-case copy of everything read.
- **Deeds** (`deeds.c`, setting `deeds` = on|off, default off, switched on the
  Deeds page of the journal, D there; no settings row): puzzles beside the main
  road earn points, by area. `deeds_command()`, called by `spot_continue()` for
  every command it runs, looks the address (`label_start` + offset, as in the
  listings) up in the table. Always recorded, saved as `<deeds>` (new deeds go
  to the end of the table); notices (`deeds_notice_frame()`), journal lines
  and scores only while on. Saves without `<deeds>`: worked out from registers,
  switched off spots and journal paragraphs (`by`). The page never says what is
  missing, only the points there are; areas not seen are not listed. The names
  are ours, the addresses are the CD edition's.
- **Place names:** the map's title is `game_place_name()`: a table of the
  houses and caves the indoor maps are made of (Bag End, Hobbit hole, Brandy
  Hall...), else `game_map_name()` (the region; saves and journal use that).
  Map 11 is Moria's lowest deep, though it is paired with Lothlorien.
- **Map overview:** `map_display()` marks every large tile on screen as
  explored (`map_explored`, 64x64 bits per map, saved as `<explored>`;
  older saves start empty). `map_render_overview()` shrinks the current
  map to w x h map colours from cached per-tile averages of the unfaded
  `map_palette`; `dialog_map_*` in gui.c shows it on Tab with a blinking
  marker in interface colours (0x40+), which night does not fade.
  Positions: character x/y are half map pixels; tiles are 32 px, large
  tiles 128 px.
- **Walking by the map:** a click on explored ground in either overview
  (`dialog_map_click()`) goes to `game_travel_to()`: steps counted outward from
  the goal over the whole map (`travel_plan()`, explored cells, characters
  ignored, spots that teleport on entry shut; ~5 ms, 20 at worst), then
  `game_travel_frame()` feeds legs of 100 steps to the ordinary walk. Any
  message on the way only pauses it; keys, clicks, fights, being moved end it.
- **Crossings:** `spot_crossing()` tells which spots carry the leader over
  water or a gap when they step in heading one way (relative TELEPORT; the
  Ford 6:1e, Lothlorien's gates 10:16 1c 29 2c, 3:6; not those that wait for
  a skill). Ground that can only be reached over one: `game_walk_to()`
  (`game_cross_to()`, at most 80 steps to it) and `game_travel_to()` plan the
  way to the cell before it (`travel_cross()`), `game_cross_frame()` steps in
  and goes on from the other side. Standing in the twin spot after landing
  they step out and in again. Harness: each, both ways (but 10:2c, which its
  script keeps shut until register 4 is set).
- **Questions:** all end in "(Y/N)", which is what is clicked: added to the
  book's (paragraphs 3, 50, 251) and to two in Lothlorien.
- **Settings:** `lotr_setting_get/set()` in `utils.c` read and rewrite
  `settings.txt` ("key = value", other lines kept): next to the exe on
  Windows, `~/.lotr` elsewhere. Keys: `display`, `fullscreen` (F11 too),
  `music` (on/off, also Options M), `music_volume` (overrides music.txt),
  `effects_volume`, `sound_effects` (original|clean), `wasd` (on|off), `click_talk` (on|off), `here_menu` (on|off), `talk_topics` (off|seen|all),
  `hover_names` (on|off), `cursor` (game|system), `menu_bar`
  (original|party|simple), `fight_screen` (original|new),
  `scrolls` (original|parchment), `creature_sounds` (on|off), `late_fights` (original|harder), `hd`, `hd_models` (on|off), `aspect`, `widescreen`.
  Each is read where it is applied: `lotr_system_init()`
  (display, fullscreen, hd_models, cursor), `sound_init()` (effects), cdmusic `init()` (music),
  `gui_init()` (click_talk, here_menu, talk_topics, hover_names,
  menu_bar, fight_screen).
  The menu font has no `#`; check glyphs before using new symbols.
- **Music:** the CD editions used CD audio. `cdmusic.c` plays ripped
  `cd/music/trackNN.(ogg|flac|mp3|wav)` with settings in `music.txt`
  (playlist, volume, `cue N track`, `combat`, `victory`). Defaults come
  from the CD edition's GAME\LORD.EXE (EXEPACK'd; its `play_music(i)`
  plays track i+2 for i 0-10, i >= 11 are effects in `sounds_cd.h` order;
  tracks 2-5 loop; combat start plays index 4, victory index 7): cue i ->
  track i+2, combat 6, victory 9, playlist 2-5. `sound_play()`: 0-10 cue,
  11+ effect. Position is tracked with our own clock because SDL_mixer's
  position ignores seeks.
- **Creature sounds** (setting `creature_sounds` = on|off, default off, row
  "Creature sounds"): `sound_creature()` in sound.c plays parts of the CD's
  effects when a fight starts, when an enemy attacks (two times in three)
  and when one dies; the table there says who has which. Its random numbers
  are its own, so the rules' stay the same.
- **Cleaned up effects** (setting `sound_effects` = original|clean, default
  original, row "Sound effects"): `play_effect()` in sound.c plays
  `hd/sounds/<name>.wav` (read when first heard; one that is missing: the
  original's) instead of the CD's. Made by `tools/hdpack/clean_sounds.py CD OUT`
  (numpy, 12 s): same loudness and same place in time, since
  `sound_creature()` plays parts. They are the game's data: never in the repo.
  With this row the settings fill the original scroll (22 rows and Exit, no
  title there): the next row needs another way.
- **Sound output:** the mixer runs at 44.1 kHz, 16 bit, stereo
  (`lotr_system_init()`). The effect files (`*.adl`) are unsigned 8 bit,
  22 kHz, mono; MOAN, QMISS and CRY still have a Creative .voc header.
  `play_sample()` skips it and converts (`sample_convert()`). Upstream
  played them as signed, which turns silence into full-scale noise.
  .av sound is still read as signed with CD data (unchecked: Scott's
  edition has .mpg films).
- `scripts/extract-data-track.ps1` / `extract-music.ps1` ship in `tools/`
  and were tested with pwsh against synthetic BIN/CUE images.

## Conventions

- Keep the original look as the default; new features should be toggleable.
- Small, focused commits with descriptive bodies; push `play` to `origin`.
- Update `scripts/README-windows.txt` (player-facing, CRLF line endings) when
  controls or setup change.
- `docs/HANDOVER.md` says where the work stands, what is untested and
  where the art tools outside the repo live; update it when a session ends.
- See `ROADMAP.md` for what's planned. `docs/MOUSE_INPUT_PLAN.md` is the
original mouse plan (now implemented; see Mouse above).
