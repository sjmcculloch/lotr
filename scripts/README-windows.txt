J.R.R. Tolkien's The Lord of the Rings, Vol. I - CD edition
Modern Windows build of the open-source engine recreation
=============================================================

SETUP
-----
1. Copy the game files from your CD edition into the "cd" folder next
   to lotr.exe, all in one flat folder with no subfolders:
     - ReelMagic edition: everything from the disc's GAME folder AND
       everything from its MOVIES folder (the .MPG cutscenes)
     - Interplay CD edition: the data files and the .AV cutscenes
   arts.dat must sit directly inside "cd".
2. Double-click lotr.exe.

MUSIC (CD editions)
-------------------
The CD editions' music is CD audio, which has to be ripped from the
disc image. Put tools\extract-music.ps1 next to your .bin and .cue
(e.g. in the folder that also holds "cd") and run, in that folder:
    powershell -ExecutionPolicy Bypass -File .\extract-music.ps1
It writes track02.wav ... into cd\music plus a music.txt you can edit.
The music follows the original CD edition, as read from its program:
tracks 2-5 are the background, the story's music cues play track
cue + 2, a fight starts with track 6 and a won fight plays track 9.
music.txt can change any of it (playlist, volume, cue, combat, victory);
each cue the game fires is noted in lotr.log. Options > M switches the
music on and off; Options > C sets its volume.

If you have a .bin/.cue disc image, tools\extract-data-track.ps1 turns
its data track into an .iso that Windows and 7-Zip can open.

If the files are in the wrong place, a message box says exactly
which folder it looked in. You can also point it somewhere else by
setting a LOTR_DATA environment variable to the folder holding arts.dat.

Saved games go in the "saves" folder next to lotr.exe, created
automatically.

MOUSE
-----
  Left click on the map    walk there (around obstacles); hold the
                           button to keep following the pointer
  Left click on someone    walk up to them and talk, or recruit them
                           (see TALKING)
  Left click on one of     make them the leader (see TALKING)
  your party
  Left click on a door,    walk into it, so the game's text for it
  sign, chest, shelf       shows as when you walk there yourself
  Left click on the        what can be done here (see HERE)
  leader
  Right click on the map   main menu (nothing with the party bar; on a
                           person with the simple bar: Talk, Attack)
  Left click in a menu     the line or button clicked, e.g. a slot,
                           "eXit", "(Y/N)", the < > arrows
  Right click in a menu    back / exit
  Click while reading      go on to the next page
  Wheel                    scroll lists, the journal and settings
  Main menu pictures       top: Attack, View, Get, Use, Skill;
                           bottom: Magic, Talk, Leader, Options, Exit;
                           the portrait chooses a character
  Party bar (setting)      click a face: make them leader; right
                           click a face: their items (see PARTY BAR)
  Pointer on someone       shows their name; the pointer turns into a
                           talking face over someone to talk to, a
                           hand over a party member a click would make leader,
                           or the leader when something can be done here,
                           or a sign, shelf or chest a click would use
The keyboard works as before. A key, or a dialog opening, stops a walk.
The pointer hides after a few seconds without moving.
The pointer is the game's own, a gold arrow, hand, door and talking face, in
the menu's colours and sized with the window; "Mouse pointer" in the
settings switches to the normal Windows pointers (System).
Names show on the map only, for your party too (gold for others, pale
for your own), not in menus or fights; a key hides them until the mouse
moves again. "Names on hover" in the settings turns them off.

TALKING
-------
Click on someone on the map and your party walks up to them and the
conversation opens, as if you had pressed T, Talk and chosen them; if
they are close enough already it opens at once. eXit then goes straight
back to the map. If they move, the party follows; a message on the way
only pauses the walk. If there is no way to them (a wall between, no
door), the party stays where it is and you are told "You cannot reach"
them; someone with nothing to say tells you so. Any key, an arrow or
another click cancels the walk.
Someone who would join your party right now (willing, and fewer than
ten of you) gets a choice instead, titled with their name: 1. Talk opens
the conversation, 2. Recruit takes them into the party exactly as T,
Recruit would; click the line or press its number, eXit, Esc or a right
click goes back to the map. So a click also shows who is willing to
join. A scripted event for talking to them still comes first.
Click on one of your party (not the leader) and a choice titled with
their name opens: 1. Make leader does what L, Leader in the main menu
does; eXit, Esc or a right click goes back to the map. There is no Talk
for your own party: the original game never lets you talk to them.
T works exactly as before. "Click to talk" in the settings turns this
off (a click on someone then only walks there).

HERE
----
Doors, signs, chests and shelves are not things you can pick in the
game: they are places, and the game's text appears when you step there.
A click on one walks the party right into that place (a message on the
way only pauses the walk), so a sign is read and a door is tried just
as if you had walked in. When the game then waits for something (a
skill, a key, a spell), a list titled HERE opens by itself (click the
thing again, or your leader, to get it back; the pointer is a hand over
your leader then). It shows only what your party can do there right
now: a skill with who has it, e.g. Read (Frodo) or Picklock (Pippin),
"Use an item" or "Cast a spell" if somebody carries or knows what it
takes (which one is for you to find out: the list opens, Left and Right
show the others'), and Get or Buy when there is something to take. Each
does exactly what
choosing it from the Skill, Use, Magic or Get menu does (a spell still
costs life). It is a hint as well: it only lists what would work, and if nobody
in your party can do what the place waits for, you are told so.
In menus the pointer is a hand over every line and word you can click.
The pointer also turns into a hand over such a thing (a sign, a shelf,
a chest) when a click there would show its text or let your party do
something; never over places that start a fight. Over a door or a way
out it is a small door: a click there takes you in or out. "Click leader"
in the settings turns the list and these pointers off; "Click to talk" off
also stops clicks from walking into places.

"Talk topics" in the settings (off by default) lists topics under
ABOUT WHAT? as 1.NEWS, 2.KID, ...: click one or press its number to ask
it, exactly as if you had typed it. With more than nine, Up/Down or the
wheel shows the rest. You can still type anything; Enter on an empty
line or a right click goes back.
  Seen   only topics you have already asked someone about, or read in
         your journal (what people said, messages, paragraphs); NEWS is
         always there for anyone who answers it
  All    everything the person can answer: this gives away clues the
         game expects you to find
Topics you asked about before come first, then NEWS. What you have
asked is part of each saved game.

PARTY BAR
---------
"Menu bar" in the settings switches the bottom bar from the original
(pictures, one portrait) to the party bar: a face for everyone in the
party along the top left of the map, with their life under it, and
the original menu's pictures as small icons along the bottom. The map
keeps its full height.
  Faces    the leader has a gold frame. Click another face to make them
           leader. Point at a face for their name and life, e.g.
           "Sam Gamgee  7/15 hurt".
  Life     a bar as long as their most, with their life on it (the
           most shows when you point at the face). Green is
           well, gold is half or less, red is knocked out (under 6:
           they can't act, and in a fight they lose 1 every round until
           it is over), grey "dead" is dead. A knocked-out face is
           dimmed, a dead one grey.
  Icons    sword Attack, hand Get, TALK, Use, Skill, Magic, scroll
           Journal, map Map, disk Options: click one (point at it for
           its word), or press its key (F G T U K M J Tab O).
           An icon is dark grey when there is nothing to do: nobody
           to attack, nothing to get, no items, skills or spells. In a
           fight: Attack Magic Skill Use, and the Exit picture ends
           the turn; whose turn it is has a red frame.
  Items    right click a face (or press I for the leader) for their
           sheet: life, strength, items (* weapon, & armour, ^ shield,
           ! the Ring worn), Skill, Magic. < and > go to the next
           member. Click an item for Equip (or Unequip, Eat, Use), Give
           or Drop. Give lights up the faces that can take it: click
           one, or pick a number (people nearby are listed too). Drop
           asks first. The Ring can't be dropped, and only the dead
           can give it, as in the original Trade.
The faces are the game's own portraits shrunk to a third, and the icons
are the original bar's pictures shrunk to two thirds. Lists that open
in the bottom right corner sit above the icons where they fit. Every key
does what it did; the original menu's Use, View, Leader and Choose
still work from the keyboard.

SIMPLE BAR

CHARACTER SHEET: with "Scrolls: Parchment", V, I or a right click on a
face opens one page with everything about somebody: life, strength and the
rest, the party's silver, belongings and what each is good for, skills and
spells. Click an item (or press its number, or the up and down arrows), then
Equip, Use or Eat (E), Give (G) or Drop (D). < and > or the faces turn to
the others. The words Skills and Spells open the lists to use them.

"Menu bar: Simple" in the settings leaves the bottom of the screen empty.
The faces stay; the rest is done by clicking on things:

  Round map    upper right; brown is where you have not been. Click it,
               or the + on its rim, for the whole map (Tab). The gold dot
               is your party, small pale dots are people you have come
               across; on the whole map, point at one for the name
  Scroll       at its left foot: the journal (J)
  Cog          at its right foot: the options (O)
  A person     left click: walk up and talk. Someone who would join also
               offers Recruit, a shopkeeper Buy
               right click: Talk or Attack (and Recruit, Buy)
  Your leader  what can be done here (Buy, Get, a skill, an item), Cast a
               spell, and Belongings (items, to use, give or drop)
  The others   Make leader, Belongings, or Dismiss (asks first; whoever
               carries the Ring stays). Who is willing can be clicked and
               Recruited again
  Shelves, chests, doors, signs: click them, as before

With "Scrolls: Parchment", somebody who wants a thing your party carries
(Lobelia and her key) gets a scroll with Talk and Give: one click hands it
over, whoever has it. It opens by itself, and again when you click them.
Things a story leaves you (a shovel for a dog) are offered the same way.
Whoever speaks is shown beside their words.

All other keys (F G T U K M I) work too. In fights nothing changes.

FIGHT SCREEN
------------
"Fight screen" in the settings (O, C, outside a fight) switches between
the original fight and a new one played by mouse on the whole map.
  Top      everyone in the order they act, whose turn it is first (gold
           edge), life under each face. Dimmed ones are done for this
           round. With the party bar its faces slide into this row as the
           fight starts and the enemies (red edge) join them.
  Ground   bright squares: walk there and still attack. Dark squares: walk
           there, no attack left. White squares leave the fight. Click one
           to walk.
  Enemies  point at one for the chance to hit, the damage and how many
           hits will kill. Click to attack; they walk up first if need be.
           Their face at the top works too.
  Pictures the first five are ways to fight (keys 1 to 5), then Magic,
           Skill, Use and the Exit picture, which ends the turn. Dark
           ones can't be used now; point at one to see why.
             Attack  a plain blow
             Dodge   needs the dodge skill: no attack, foes hit 30% less
                     until their next turn
             Block   sword and its skill: foes hit 15% less, your blow is
                     weaker
             Swing   axe and its skill: 5 more damage, easier to hit
             Aim     bow and its skill: hits more often and harder,
                     easier to hit
Magic, Skill and Use open a scroll with what each spell, skill or item
does in a fight. Click one (or press its number); the grey ones do nothing
now. For a spell at a foe, then click the foe, near or far. X or a right
click goes back. Equipping and eating take no time; "Drop or trade" opens
the old menu. A pony with more than ten things shows nine at a time:
"Next things" or N turns the page.
  Spells   as in the original they never miss and armour does not help.
           They cost 1-4 life, and you need more than 5 left. Firefinger
           does 3-18 damage, Vinecrush and Winterchill 2-12, Healing Hand
           gives everyone else 1-6 life, and the word Elbereth drives one
           Nazgul from the fight (once, no life). The other spells do
           nothing in a fight. The original fight screen has them too.
           Outside fights Healing Hand heals the others in the same way,
           and Illuminate lights the dark.
  Out cold a friend below 6 life loses 1 every round of the fight and dies
           at 0. The fight says how many rounds are left. Win before that
           and they get up; Healing Hand or athelas helps them too.
           Closing the list of what somebody dead carried asks once before
           leaving the rest behind (parchment scrolls)
  Ponies   carry thirty things, everybody else ten. Their lists turn ten
           at a time: Up and Down on the page, or PgUp and PgDn
  Athelas  in the hands of somebody with herb lore (Strider has it) a leaf
           heals 1-6 life to everyone in the party, in fights and outside
           them, as in 1990. It is only used up if somebody is hurt.
  Food     does good once a day; ale counts for itself.
  The Ring hides who wears it, but wears them down, as in 1990: 1 will
           each time it is put on and 1 more for every 46 seconds. With no
           will left the game is over; you are warned at 10, 5 and 2.
The last three blows are written at the right. Arrow keys and the letters
work as before. Dodge and Block protect better than in 1990, when they
gave only 3% and 2%.

MAP
---
Tab shows the whole map of the region you are in, shrunk to fit the
screen. Only the parts you have seen are drawn; a blinking red cross
marks your party. Tab, X or Esc closes it. What you have explored is
part of each saved game; games saved before this version start with
nothing explored. At night the map is drawn as dark as the game.
With the simple menu bar it is the round map grown to the whole screen,
close enough to show just what you have seen; the - where the + was
closes it, and a gold dot is your party.
Click any place you have explored on it and your party walks there, however
far. Messages on the way do not stop them; any key, a click on the ground
or a fight does. Hold Shift to hurry.

THE PARAGRAPH BOOK
------------------
Where people used to send you to the printed book ("See paragraph number
54."), the paragraph itself is shown, then the conversation goes on. With
several, X skips the rest; they are all in the journal. For the original
message: book_paragraphs = off in settings.txt.

SHOPS
-----
Get (G) in a shop lists the goods; click one, or press its number, to buy
it for the person named at the top (< > for another). The line under the
name tells your silver and whether the purchase went through.

JOURNAL
-------
J opens your journal: the story paragraphs you have read, what people
told you (with the topic you asked about), and the important messages,
grouped by region, newest at the bottom. Arrows, PgUp/PgDn and Home/End
scroll; J or X closes it. Repeats and routine messages ("The door is
locked.") are left out. The journal is part of each saved game; games
saved before this version start with an empty one.

POINTS FOR DEEDS
----------------
Puzzles solved and good deeds done can earn points, as in the old Sierra
games. It is off at first: open the journal (J), choose Deeds, then Start.
Each deed is then told as you do it, and the Deeds page lists what you did,
with the points had and to be had in each area you have been to (it does not
say what you missed). What you did before counts too, except a few deeds that
older saved games did not keep. Nothing else in the game changes. Hide on that
page switches it off again.

SETTINGS
--------
Options (O), then C (Configure) opens the settings: music on/off, music
volume, effects volume, sound effects, display filter, fullscreen, pixel shape,
widescreen, HD map, HD 3D figures, HD props, Click to talk, Click
leader, Talk
topics (see TALKING), Names on hover and Mouse pointer (see MOUSE) and
Menu bar (Original, Party or Simple, see PARTY BAR and SIMPLE BAR), Fight screen (Original or
New, see FIGHT SCREEN),
Sound effects (Original, or Cleaned up: the same sounds with less hiss,
more body and a little room around them; it needs the folder hd\sounds),
Creature sounds (Off or On: wolves, orcs, trolls, Nazgul and others are
heard in fights, with the CD's own sounds; Off as in the original),
Late fights (Original, or Harder: foes in Moria and Dol Guldur have more
life and hit harder, less so when few of your party are standing; it
counts from the next fight on),
Scrolls (Original, or Parchment: messages and menus on a sheet with fine
lettering; it goes with the menu bar until you choose).
  Pixel shape  "4:3 (original)" shows each pixel 1.2 times taller than
               wide, as the game looked on a 1990 monitor; "Square" is
               the shape this build used before.
  Widescreen   shows more of the map to the left and right so the
               picture fills a wide monitor; the menu bar is centred.
  HD map       draws the map at your screen's full resolution (F8, see
               HD MAP below).
  HD 3D figures  in HD, draws characters that have a 3D model in
               hd\models live from it (see HD MAP below); Off shows
               their pictures instead.
  HD props     in HD, stands the trees, hedges and hobbit holes of
               hd\props on the map (see HD MAP below); Off shows the
               painted ground alone.
Up/Down picks a line, Left/Right (or Enter) changes it; changes apply
at once. They are kept in settings.txt next to lotr.exe, as are F8,
F10, F11 and the Options menu's M (music) key. The music volume set
here overrides the "volume" line in cd\music\music.txt. Delete
settings.txt to go back to defaults.

W A S D walk; Attack is F and Skill is K. In menus and when you type a
question the letters are letters as always. "W A S D: Shortcuts" in the
settings gives A back to Attack and S to Skill, as in 1990.
The number pad types digits with Num Lock on; with it off, 8 4 6 2 walk
and 9 and 3 are Page Up and Page Down. Its Enter is Enter.

FLIPPING THE LOOK
-----------------
F7 switches the whole look at once between the game of 1990 (HD off,
narrow 4:3 picture, original menu bar and fight screen, no names on
hover, your system's mouse pointer, no talk topics) and your own
settings, on the map, in the menu, in the settings and in the middle of
a fight. With another scroll open it happens when that closes. If your
own settings are the original look, F7 shows everything new instead.
The other look is only shown, not kept: the game always starts with
yours. The rules of the game are the same in both.

DISPLAY
-------
F10 cycles the look of the game: sharp pixels (the original look),
smooth (hq4x smoothing) and CRT (soft pixels with scanlines; the
scanlines show when the window is at least 3x the game's 320x200).
The window title names the filter. Your choice is kept in settings.txt
next to lotr.exe. Cutscenes are not filtered.

HD MAP
------
F8 (or "HD map" in the settings) switches HD on and off. In HD the map
tiles and characters are drawn at your screen's full resolution instead
of being enlarged from the 320x200 picture; menus, scrolls and text are
drawn as before. On its own (with the sharp filter) it looks exactly
like HD off: it only makes a difference with replacement art in a
folder called "hd" next to lotr.exe:
    hd\tiles\<set>\<id>.png      a 32x32 map tile
    hd\tiles\<set>\<id>_<n>.png  the same tile at step n of its water
                                 or fire animation (optional)
    hd\shapes\<id>_<frame>.png   one frame of a character or creature
    hd\shapes\<character>\<id>_<frame>.png
                                 the same, for one character only
    hd\maps\<map>\<x>_<y>_<large>.png
                                 the ground of one square of a map
<set> is the tile set (2, 10, 290, 314 or 322), <id> the number of the
tile or shape. Pictures can be any size (e.g. 128x128 for a tile) and
are scaled to fit; tiles are darkened at night like the original. Any
tile or shape without a file is drawn as the original. A shape frame
is looked up for each character first: hd\shapes\<character>\, then
hd\shapes\, then the original. So the four hobbits, who all share
shapes 0-5, can look different: hd\shapes\160\5_2.png is Frodo's own
frame 2 of shape 5, while Sam (161), Pippin (162) and Merry (163) keep
using hd\shapes\5_2.png (or the original). A character's folder may
hold just some frames; the others come from hd\shapes\. Enemies in
combat count as the character they are a copy of. Character numbers are
listed in tools/dumpart's census (see below). Water and fire
tiles only move if they have the numbered files <id>_0.png, <id>_1.png
...; with just <id>.png they stay still. A tile with both water and
fire colours follows only one of them (water before fire).
Smoother walking (trial): a character's folder may also hold
in-between walking frames, hd\shapes\<character>\<id>_<frame>_<n>.png
(n = 1, 2, 3 ...), drawn between frame <frame> and the next one of
walking shapes 0-3. With them, while the party walks, HD also draws
three pictures between the game's own (80 a second instead of 20),
with the map and the characters moved part of the way, so walking and
scrolling look smooth. With 3 in-betweens per frame a walk has 16 pictures
instead of 4. The game itself runs at the same speed either way.
Map art (hd\maps) paints the ground of a whole map in one piece, so
there are no joins between tiles. A map is 64x64 squares (x and y 0 to
63), each 4x4 tiles (128x128 game pixels; e.g. 512x512 pictures).
<large> is the number of the square's "large tile" the picture was
painted for: it is only used while the map still has that large tile
there. Where a picture is see-through, the original tiles show, or
moving water if the map's folder has water.txt and water.png. Map art comes before hd\tiles. lotr.log notes how many
map files were found for each map.
3D characters: hd\models\<character>.glb is a rigged 3D model (glTF
binary, with Idle and Walking animations) of one character, e.g.
hd\models\160.glb for Frodo, with optional settings in
hd\models\<character>.json. In HD such a character is drawn live from
the model in the same hand-drawn style as the pictures, turning
smoothly, blending between walking and standing and breathing while it
stands; now and then a figure left standing stretches, scratches its
head or looks around, if its model has such animations (HD then draws in-between pictures while it is on screen, 80 a
second, also when nobody walks). It comes before hd\shapes. If the model
has attack animations, attacks are drawn live too, with the model's own
weapon instead of the original blocky one (weapons it does not have
still use the pictures). "HD 3D figures" in the settings (hd_models in
settings.txt) switches the models off to compare. A model that cannot
be read is noted in lotr.log and the pictures are used. Drawing the
models takes about 1 ms per character per picture on one processor
core.
Props (trial): hd\props\<map>\props.txt lists pictures of trees,
hedges, walls and hobbit holes (in hd\props\<map>\, drawn in the same
slanted view as the characters) and where they stand on the map. In
HD they are drawn over the ground, and a character standing behind one
(north of it) is partly hidden by it, while one in front is drawn over
it. Where the props stand, the map art may have a second picture,
hd\maps\<map>\<x>_<y>_<large>_clean.png, with the painted trees and
doors taken out (and the props' shadows in); it is used instead while
props are shown. A prop that hides much of a party member fades to see
through while it does. "HD props" in the settings (hd_props in
settings.txt) switches them off to compare. Where the party
can walk is the original game's, but for hd\props\<map>\walk.txt: there
the ground under tree tops is free and furniture that only the HD houses
have is in the way, both only while the props are shown. A character
hidden behind a prop can still be clicked. lotr.log notes how many props were read and any
line of props.txt it could not use.
File names must be exactly as shown: lower-case ".png", no leading
zeros, at most 4096 pixels wide or high. lotr.log notes how many files
were found for each tile set. Pressing F8 twice reads the folder again. In HD the smooth filter is shown as sharp; CRT keeps
its scanlines and looks very nearly, not exactly, the same. The window
title shows "HD" while it is on.
(For artists: tools/dumpart in the source code writes every tile and
shape out as a PNG with these names, and each map's layout (which tile
and large tile is where). It is a developer tool and needs
the source and the game data; it is not part of this package.)

SAVING
------
  F5   quicksave            F9   quickload (no confirmation)
  The game also autosaves each time you enter a new map.
  After every three minutes of walking it also saves by itself, to a file of
  its own (savegame.timed; timed_saves = minutes in settings.txt, 0 = off).
  Closing the window, or Quit, saves there too, if you have walked for 20
  seconds or more since the last save. Not in the middle of a fight, but:
  Before you walk into a place where there can be a fight, the game is saved
  as it was one step earlier (B in the load list, savegame.fight), so you can
  get ready, or turn back. timed_saves = 0 turns this off too.
  Options (O), then S save or L load, lists every slot with its party
  leader, region and date: slots 1-9 for your own saves; when loading,
  Q is the quicksave, A the autosave, T the timed one and B the one from
  before a fight. They have files
  of their own (savegame.quick, .auto, .timed, .fight) and never touch slots 1-9.
  When the game starts and there are saved games, the list opens by itself:
  C (or Enter) goes on with the newest, a slot's key with that one, X starts
  the story anew (start_list = off in settings.txt: always anew, as in 1990).
  When your party has fallen, the same list opens so you can go on from a
  saved game (X quits). The 1990 game closed there: after_defeat = quit in
  settings.txt brings that back.
  Saving over slot N first keeps the old one as savegame.N.bak; rename it
  back to savegame.N to undo. You cannot save during combat or while a
  scene is playing out; the game tells you so. F9 works in a fight too,
  on the turn of one of yours: the fight is dropped.

CONTROLS
--------
  W A S D         move (so do the arrow keys)
  Space           main menu
  F  attack       C  choose        G  get
  L  leader       M  magic         K  skill
  T  talk         U  use           V  view
  O  options      H  help          Q  quit
  J  journal      Tab  map of the explored area
  Esc             cancel / options
  F5 / F9         quicksave / quickload
  F7              flip between the 1990 look and yours
  F8              HD map on/off
  F10             display: sharp pixels / smooth (hqx) / CRT scanlines
  Alt+Enter, F11  toggle fullscreen
  F12             something looks wrong: keep a note of it (see below)
  Any key         skip a cutscene (ReelMagic movies)

SOMETHING LOOKS WRONG?
----------------------
Press F12, at any time, in fights and movies too, and play on. "Noted"
shows for a moment. The game keeps a folder for each press,
saves\notes\<date and time>, with a picture of the window, a copy of the
game at that moment and where you were. Your own saves are not touched.
Delete the folders whenever you like.

ABOUT THIS BUILD
----------------
Engine: Michal Benes' recreation, from github.com/jflemer/lotr,
"combat" branch (combat and memory fixes, escape from battle,
extra save slots), built in CD mode.

Changes in this build:
  - finds game data next to the exe instead of a fixed Unix path
  - saves next to the exe
  - sharp, whole-number pixel scaling; window sized to your screen
  - fullscreen toggle
  - missing-data error shown as a dialog
  - F5/F9 quicksave and quickload, autosave on entering a new map, and a
    save/load screen showing leader, region and date for slots 1-9;
    saves are written safely (a crash mid-save cannot damage a slot)
  - F10 display filters: sharp, smooth (hq4x by Maxim Stepin and
    Cameron Zemek, LGPL) and CRT, remembered in settings.txt
  - sound effects play cleanly (they came out as harsh noise) and in time
    with the blow; music plays in full CD quality
  - settings screen (Options > C): music, music and effects volume,
    display filter, fullscreen; all remembered in settings.txt
  - journal (J) of paragraphs, conversations and story messages, kept
    in each saved game
  - map of the explored area (Tab), kept in each saved game
  - mouse: menus, dialogs and the main menu; click on the map to walk
  - click on someone to walk up and talk to them (or recruit them);
    click on a party member to make them the leader;
    click on a door, sign or chest to walk into it, and on the leader
    for what can be done there (HERE);
    optional topics to click when asking questions (Seen / All)
  - the name of whoever is under the mouse pointer
  - fights follow the original CD edition's rules, as read from its
    program: armour and shields protect whoever wears them, weapon
    skills, strength and luck count as they did, and tough hides turn
    weak blows. If everyone still in the fight is knocked out, the
    fight is lost
  - CD music cues, fight and victory music as in the original CD
    edition; the right sound effects for hits, misses and "cry"
  - original 4:3 pixel shape and widescreen, in the settings
  - HD map (F8): map tiles and characters at full screen resolution,
    with optional replacement art in an "hd" folder (PNG and JPEG
    reading by stb_image, public domain) and live 3D characters (glTF
    reading by cgltf, MIT licence, Johannes Kuhlmann) and props
  - diagnostics written to lotr.log next to lotr.exe
  - plays the CD soundtrack (ripped from the disc) as background music,
    pausing for films and resuming where it left off
  - plays the ReelMagic edition's MPEG-1 film cutscenes in full colour
    with full-quality sound (decoder: pl_mpeg, MIT licence); a missing
    cutscene is skipped instead of quitting the game

The engine is licensed under the GNU LGPL (see COPYING.txt).
SDL2 and SDL2_mixer are zlib-licensed (see the LICENSE-*.txt files).
Game data is not included.
