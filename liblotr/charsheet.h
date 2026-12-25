/****************************************************************************

    charsheet.h
    one sheet of parchment with all there is to know about somebody


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

#ifndef _CHARSHEET_H
#define _CHARSHEET_H

#include "character.h"

/*
  With parchment scrolls (parchment_enabled) a party member's sheet is a
  page: face, stats, the party's silver, belongings and what each does,
  skills and spells. Like the scrolls it is shown through overlay.c with
  every frame, until parchment_clear(). gui.c owns the keys.
*/

#define CHARSHEET_ITEMS 10      /* on the page at a time */
#define CHARSHEET_SPOTS (CHARSHEET_ITEMS + 10)

typedef struct {
    int x, y, w, h;             /* screen pixels */
    int key;
} CharsheetSpot;

/* what can be done with the chosen item: a word, or NULL */
typedef struct {
    const char *use;            /* key e */
    int give, drop;             /* keys g, d */
} CharsheetChoices;

/* shows c's page with their things from first on, item chosen (-1: none). pages: < and > go to others.
   under: only to look at, a scroll will lie on it */
extern void charsheet_show(const Character *c, int first, int item,
                           const CharsheetChoices *choices, int pages,
                           int under);
extern int charsheet_shown(void);

/* a scroll is about to be drawn: the page goes, unless it is to lie
   under it */
extern void charsheet_scroll(void);
extern void charsheet_clear(void);

/* where it is, and what can be clicked: how many */
extern void charsheet_area(int *x, int *y, int *w, int *h);
extern int charsheet_spots(CharsheetSpot *spots);

/* lists it for overlay.c */
extern void charsheet_draw(void);

#endif /* _CHARSHEET_H */
