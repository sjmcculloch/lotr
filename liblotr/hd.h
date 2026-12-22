/****************************************************************************

    hd.h
    HD presentation: the map drawn again from the draw list at the
    window's real resolution, with art from an optional pack


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#ifndef _HD_H
#define _HD_H

#include <SDL.h>


/* is there a map on screen (a valid draw list) for a screen this size? */
extern int hd_ready(int screen_w, int screen_h);

/*
  draw the frame to the current render target: the map from the draw
  list, then everything else from the 8-bit screen on top of it.
  kx, ky: target pixels per game pixel (1, 1 when drawing in the
  renderer's logical coordinates). t: 0, or 1..255 for an in-between
  frame t/256 of a game tick after the one recorded
*/
extern void hd_draw(SDL_Renderer *renderer, const Uint8 *screen,
                    const SDL_Color *palette, int kx, int ky, int t);

/* has the pack any in-between walking frames, or is a live 3D character
   on screen? (frames between game ticks are worth showing) */
extern int hd_has_between(void);

/* map-cell textures kept at most (0: the default); for tests */
extern void hd_set_cell_cache(int n);

/* moving water was on screen in the last frame */
extern int hd_water_shown(void);

/* forget every texture (the renderer lost them, or shutdown) */
extern void hd_flush(void);

#endif /* _HD_H */
