/****************************************************************************

    overlay.h
    pictures, rectangles and text shown over (or under) the game's picture
    at the window's own resolution


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

#ifndef _OVERLAY_H
#define _OVERLAY_H

#include <SDL.h>

/*
  The engine lists what to show in game pixels (fractions allowed); the
  backend draws the list with every frame it presents, until the list is
  cleared. Nothing of it ever reaches the 320x200 screen, saves or the HD
  renderer's record.
*/

#define OVERLAY_GROUND 0        /* on the map, under the characters (only
                                   where HD draws the map) */
#define OVERLAY_TOP    1        /* over everything */
#define OVERLAY_LAYERS 2

/* a picture of w x h ARGB pixels (copied); prescale > 1: pixel art, kept
   sharp by enlarging it that many times first. Returns its id, 0 if there
   is no memory */
extern int overlay_image_new(int w, int h, const Uint32 *argb, int prescale);
extern void overlay_image_free(int id);

/* start the list again */
extern void overlay_clear(void);

extern void overlay_rect(int layer, float x, float y, float w, float h,
                         Uint32 argb);

/* the part sx, sy, sw, sh of a picture (sw <= 0: all of it), its colours
   and alpha multiplied by argb */
extern void overlay_picture(int layer, int id, float sx, float sy, float sw,
                            float sh, float x, float y, float w, float h,
                            Uint32 argb);

/* number of things listed (tests) */
extern int overlay_count(int layer);

/* backend: draw a layer; kx, ky renderer units per game pixel (the
   renderer's own scale applies on top) */
extern void overlay_draw(SDL_Renderer *renderer, int layer, float kx,
                         float ky);

/* backend: free the textures (the renderer goes away) */
extern void overlay_close(void);

#endif /* _OVERLAY_H */
