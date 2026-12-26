/****************************************************************************

    hdprops.h
    HD props: pre-rendered scenery sprites (trees, hedges, hobbit holes)
    stood on the map and sorted with the characters, for hd.c


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#ifndef _HDPROPS_H
#define _HDPROPS_H

#include <SDL.h>
#include "drawlist.h"


/* props on or off (on by default); off draws exactly as with no props */
extern void hdprops_set_enabled(int on);
extern int hdprops_enabled(void);

/* are props shown on this map: enabled, and its list has at least one
   usable placement? (hd.c then prefers the "_clean" map-cell art) */
extern int hdprops_active(int map);

/* is terrain cell x, y (8x8 map pixels) only under the crown of a tree
   (walk.txt), props on or off? */
extern int hdprops_under_tree(int map, int x, int y);

/* does furniture of the props stand on it (walk.txt's stop lines)? */
extern int hdprops_furniture(int map, int x, int y);

/* start a frame: find the props in the map window and, for each, the
   draw-list item it must be drawn before. ox, oy, t: the in-between
   offset and time, as hd_draw() uses them; mod: the map fade */
extern void hdprops_frame(SDL_Renderer *renderer, const DrawList *list,
                          int kx, int ky, int ox, int oy, int t,
                          Uint8 mod);

/* draw the props due before draw-list item i (i = list->n: all left) */
extern void hdprops_draw_until(int i);

/* after drawing: read what stands just outside the window ahead of time */
extern void hdprops_ahead(const DrawList *list);

/* props drawn in the last frame; for tests */
extern int hdprops_drawn(void);

/* bytes of prop textures held; for tests */
extern size_t hdprops_texture_bytes(void);

/* forget every texture and list (the renderer lost them, or shutdown) */
extern void hdprops_flush(void);

#endif /* _HDPROPS_H */
