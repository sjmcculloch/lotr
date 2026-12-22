/****************************************************************************

    partybar.h
    the party bar: a face per party member along the top of the map, life
    under each, and the original menu's pictures as icons along its
    bottom; an
    alternative to the original menu bar


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#ifndef _PARTYBAR_H
#define _PARTYBAR_H

#include "graphics.h"
#include "character.h"

#define PARTY_BAR_MEMBERS   10
#define PARTY_BAR_EDGE      4   /* faces and icons from the screen's edges;
                                   the fight screen's are there too */
#define PARTY_BAR_WORDS     10
#define PARTY_BAR_ICON_W    21  /* on the 320x200 screen */
#define PARTY_BAR_ICON_H    17
#define PARTY_BAR_ICONS     11  /* the original bar's ten pictures, Map */

/* the pictures, as on the original bar */
enum { PARTY_ICON_ATTACK, PARTY_ICON_VIEW, PARTY_ICON_GET, PARTY_ICON_USE,
    PARTY_ICON_SKILL, PARTY_ICON_MAGIC, PARTY_ICON_TALK, PARTY_ICON_LEADER,
    PARTY_ICON_OPTIONS, PARTY_ICON_EXIT, PARTY_ICON_MAP };

/* the face palette: colours the faces share (0xff is pixmaps'
   transparent colour, so it stays out) */
#define PARTY_BAR_COLORS  0xc0
#define PARTY_BAR_NCOLORS 0x3f

typedef struct {
    int x, y, w, h;
} PartyBarRect;

typedef struct {
    Character *members[PARTY_BAR_MEMBERS];
    int n;
    Character *leader;          /* gold frame */
    Character *turn;            /* red frame (combat), or NULL */
    int targets;                /* bit i: member i can be chosen (Give) */
    const char *words[PARTY_BAR_WORDS]; /* what each icon does */
    int icons[PARTY_BAR_WORDS];         /* PARTY_ICON_* */
    int dim;                            /* bit i: icon i has nothing to do */
    int nwords;
} PartyBarState;

typedef struct {
    PartyBarRect row;           /* the faces, along the top of the map */
    PartyBarRect strip;         /* the icons, along its bottom */
    PartyBarRect slots[PARTY_BAR_MEMBERS];
    PartyBarRect words[PARTY_BAR_WORDS];
} PartyBarLayout;

/* the original bar (its pictures), the interface palette (0x40-0x5f)
   and the menu font */
extern void party_bar_init(Pixmap *menu, Palette *palette, Pixmap **font);

extern void party_bar_close(void);

/* where the icons are (screen pixels; the widest, the map's) */
extern void party_bar_area(PartyBarRect *r);

/* draws the faces along the top of the map and the icons along its
   bottom, over the map (full window) */
extern void party_bar_draw(const PartyBarState *state,
                           PartyBarLayout *layout);

/* slot i as last drawn: 0 if there is none or anything on the screen now
   covers part of it; its colours and frame are the caller's to choose */
typedef struct {
    int x, y;
    Character who;              /* as it was then */
    int leader, turn, target;
} PartyBarSlot;

extern int party_bar_slot_shown(int i, PartyBarSlot *slot);

/* the same for picture i of the strip: its cell (the picture is at x + 1,
   y + 1, PARTY_BAR_ICON_W x PARTY_BAR_ICON_H) */
typedef struct {
    PartyBarRect cell;
    int icon;                   /* PARTY_ICON_* */
    int dim;                    /* nothing to do */
} PartyBarIcon;

extern int party_bar_icon_shown(int i, PartyBarIcon *icon);

/* sets the faces' colours again (after something replaced the palette) */
extern void party_bar_set_palette(void);

/* the faces are made again on the next draw */
extern void party_bar_flush(void);

/* life words for a member: "", "hurt", "knocked out", "dead" */
extern const char *party_bar_life_state(const Character *character);

#endif
