/****************************************************************************

    partybar.h
    the party bar: a face per party member along the top of the map, life
    under each, and a strip of action words along its bottom; an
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
#define PARTY_BAR_WORDS      8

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
    const char *words[PARTY_BAR_WORDS];
    int nwords;
} PartyBarState;

typedef struct {
    PartyBarRect row;           /* the faces, along the top of the map */
    PartyBarRect strip;         /* the words, along its bottom */
    PartyBarRect slots[PARTY_BAR_MEMBERS];
    PartyBarRect words[PARTY_BAR_WORDS];
} PartyBarLayout;

/* the menu font */
extern void party_bar_init(Pixmap **font);

extern void party_bar_close(void);

/* where the strip of words is (screen pixels) */
extern void party_bar_area(PartyBarRect *r);

/* draws the faces along the top of the map and the words along its
   bottom, over the map (full window) */
extern void party_bar_draw(const PartyBarState *state,
                           PartyBarLayout *layout);

/* sets the faces' colours again (after something replaced the palette) */
extern void party_bar_set_palette(void);

/* the faces are made again on the next draw */
extern void party_bar_flush(void);

/* life words for a member: "", "hurt", "knocked out", "dead" */
extern const char *party_bar_life_state(const Character *character);

#endif
