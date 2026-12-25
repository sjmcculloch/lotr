/****************************************************************************

    fightui.h
    the fight screen: fights by mouse on the whole map (setting
    fight_screen = new)


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

#ifndef _FIGHTUI_H
#define _FIGHTUI_H

#include "character.h"
#include "graphics.h"

/* the setting (gui.c reads and keeps it) */
extern int fight_ui_enabled;

/* the original's pictures (gui.c's components, by its GUI_* numbers) and
   the menu font */
extern void fight_ui_init(Pixmap **components, Pixmap **font);
extern void fight_ui_close(void);

/* is a fight shown this way now? */
extern int fight_ui_on(void);

/* combat.c: a fight starts; an attack was made (before the fallen are
   taken away); a line for the log */
extern void fight_ui_start(Character **enemies, int n);
extern void fight_ui_attacked(const Character *who, const Character *whom,
                              int hit, int damage);
extern void fight_ui_healed(const Character *who, int life);

/* a new round: who is out cold has lost 1 life */
extern void fight_ui_bleeds(const Character *who);
extern void fight_ui_say(const char *text);

/* map.c: marks on the ground, under the characters, where HD does not
   draw the map; view_x, view_y the map pixel at the window's top left */
extern void fight_ui_ground(int view_x, int view_y);

/* graphics.c: a frame is about to be shown */
extern void fight_ui_present(void);
/* the fight screen t / 256 of the way to the next tick (HD) */
extern void fight_ui_present_between(int t);

/* gui.c: a click at x, y (screen pixels); returns the menu key it stands
   for, 0 if none. A key: 1 if it was one of the fight screen's */
extern int fight_ui_click(int x, int y);
extern int fight_ui_key(int key);

/* gui.c: a right click: closes the scroll or gives up aiming a spell */
extern void fight_ui_back(void);

/* is a list open, or a spell being aimed? letters choose there */
extern int fight_ui_listing(void);

/* for the character sheet: somebody's face and life, w game pixels wide;
   what an item of theirs is good for */
extern void fight_ui_tile(const Character *c, float x, float y, float w);
extern void fight_ui_face(const Character *c, float x, float y, float w,
                          float h);
extern void fight_ui_item_text(const Character *c, int index, char *buf,
                               size_t size);

/* would a click under the pointer do something? */
extern int fight_ui_hand(void);

/* the i-th tile of the row along the top, in screen pixels: 0 if there is
   none (tests) */
extern int fight_ui_order_area(int i, int *x, int *y, int *w, int *h);

/* row i of the open scroll, in screen pixels: 0 if there is none (tests) */
extern int fight_ui_row_area(int i, int *x, int *y, int *w, int *h);

/* where picture i (the five styles, Magic, Skill, Use, End turn) is, in
   screen pixels (tests) */
extern void fight_ui_icon_area(int i, int *x, int *y, int *w, int *h);

/* parchment.c: the smoothed letters, dark on paper, at x, y; size: that of
   the font's 8 pixels; all in screen pixels */
extern float fight_ui_text_width(const char *text, float size);
extern void fight_ui_text(const char *text, float x, float y, float size,
                          Uint32 ink);

/* hud.c: picture k (PARTY_ICON_*, but the map) of the original menu bar */
#define FIGHT_UI_PICTURE_W 32
#define FIGHT_UI_PICTURE_H 26
extern void fight_ui_menu_picture(int k, Uint32 *argb);

/* gui.c: a line of text on a small scroll at the bottom, for some ticks */
extern void fight_ui_hint(const char *text, int ticks);

/* note.c: at the top, over everything */
extern void fight_ui_mark(const char *text, int ticks);

#endif /* _FIGHTUI_H */
