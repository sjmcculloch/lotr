/****************************************************************************

    hd3d.h
    HD live 3D characters: rigged models drawn by a small software
    renderer into sprites, for hd.c


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#ifndef _HD3D_H
#define _HD3D_H

#include <SDL.h>
#include "drawlist.h"


/* live models on (the hd_models setting, default on) */
extern void hd3d_set_enabled(int on);
extern int hd3d_enabled(void);

/* after drawing: load the models of these characters, n of them, before they
   come into view */
extern void hd3d_ahead(const int *ids, int n);

/* hd_draw() starts a frame: kx, ky target pixels per game pixel */
extern void hd3d_frame_begin(SDL_Renderer *renderer, int kx, int ky);

/*
  draw the shape item from its character's model if the pack has one
  (hd/models/<character>.glb) and the shape is one it can show (walking,
  standing, attacking if it has Attack clips); box: the item's 24x24
  (w x h) game pixels in target pixels, where the pack frame would go;
  walk: how far into the walking frame (0..255, -1 not walking). 0 if
  not drawn (use the pack PNG or the original)
*/
extern int hd3d_draw(SDL_Renderer *renderer, const DrawItem *item,
                     const SDL_Rect *box, int walk);

/* idle actions (a model's Act clips) may start: the map is shown
   normally (no dialog, script or combat); off by default */
extern void hd3d_set_actions(int on);

/* the map is fading in or out this frame: no idle actions */
extern void hd3d_set_fading(int on);

/* attacks: is body (a character's attack frame) drawn live by its model
   with overlay (the weapon shape drawn with it, same character and
   anchor) shown by the model's own weapon (or bare hands), so that the
   overlay is to be left out? */
extern int hd3d_attack_weapon(const DrawItem *body, const DrawItem *overlay);

/* the weapon bank (overlay id - direction) of the attack frame drawn
   next by hd3d_draw(); -1 none (reset by every hd3d_draw()) */
extern void hd3d_set_weapon(int bank);

/* has a model been drawn in the last frame? (it animates by itself, so
   frames between game ticks are worth showing) */
extern int hd3d_drawn(void);

/* forget models, instances and textures (pack reload, renderer lost) */
extern void hd3d_flush(void);

/* tests: time in ms used instead of the real clock (< 0: real clock) */
extern void hd3d_set_clock(double ms);

/* the clock HD animates by (ms): the real one, or the test time */
extern double hd3d_clock(void);

/* tests: model renders so far and the time they took (ms) */
extern void hd3d_stats(int *renders, double *ms);

#endif /* _HD3D_H */
