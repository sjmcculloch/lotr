/****************************************************************************

    hud.h
    the round map, the journal and the options in the upper right


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


/*
  the simple menu bar (setting menu_bar = simple): instead of a row of
  pictures a round map in the upper right, with the journal and the
  options at its rim. Drawn through overlay.c over the finished picture
*/

#ifndef _HUD_H
#define _HUD_H

#include "partybar.h"

enum { HUD_MAP, HUD_JOURNAL, HUD_OPTIONS, HUD_PLUS, HUD_PARTS };

typedef struct {
    float cx, cy;               /* game pixels */
    float rx, ry;               /* half its width and height, rim too */
} HudRound;

/* where they are (screen pixels of the 320x200 screen); faces: the row
   they keep out of */
extern void hud_place(const PartyBarRect *faces);

/* the rectangle a click counts in */
extern void hud_part(int part, PartyBarRect *r);

/* is x, y on it: the part, or -1 */
extern int hud_at(int x, int y);

/* remembers what the screen shows under it: hud_draw() draws only while
   nothing else has been drawn there since */
extern void hud_note_screen(void);

/* lists it for this frame; steady: something is drawn for this frame only
   (a name over somebody), so no looking at the screen */
extern void hud_draw(int steady);

/* the map opened over the whole screen, name on top; its button to close
   it is where HUD_PLUS is. Closing frees its pictures */
extern void hud_big_draw(const char *name);
extern void hud_big_close(void);
/* the map pixel under screen pixel x, y on it */
extern int hud_big_where(int x, int y, int *mx, int *my);

/* frees its pictures */
extern void hud_flush(void);

#endif
