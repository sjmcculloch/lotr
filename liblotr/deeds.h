/****************************************************************************

    deeds.h
    puzzles solved and good deeds done, with points


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#ifndef _DEEDS_H
#define _DEEDS_H

#include <libxml/tree.h>

/* the areas, in the order of the journey */
#define DEED_AREAS 7

/* setting "deeds": notices, lines in the journal and the score are shown.
   What was done is remembered either way */
extern int deeds_shown;

extern int deeds_size(void);
extern const char *deed_name(int deed);
extern int deed_points(int deed);
extern int deed_area(int deed);
extern int deed_done(int deed);

extern const char *deed_area_name(int area);

/* points of an area (-1: all of them) had so far, and there to be had */
extern int deeds_score(int area);
extern int deeds_total(int area);

/* 1 if the party has been in this area */
extern int deed_area_seen(int area);

/* a map script runs its command at address: the step that means a deed is
   done makes it so */
extern void deeds_command(int map, int spot, int address);

/* the next deed to tell the player of, -1 if there is none */
extern int deeds_next_notice(void);

/* new game */
extern void deeds_clear(void);

/* store into / restore from a save game node. A NULL node (older saves):
   what the scripts' registers, the spots switched off and the journal tell.
   Call it after they are loaded */
extern void deeds_save(xmlNodePtr node);
extern void deeds_load(xmlNodePtr node);

/* (for tests) step i of all those that count: 0 if there is none */
extern int deeds_step(int i, int *deed, int *map, int *spot, int *address);

#endif /* _DEEDS_H */
