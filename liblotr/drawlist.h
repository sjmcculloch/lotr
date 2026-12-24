/****************************************************************************

    drawlist.h
    record of what map_display() drew, for the HD renderer


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#ifndef _DRAWLIST_H
#define _DRAWLIST_H

#include <SDL.h>


/*
  map_display() records the map it draws: which 32x32 tiles and which
  shape frames went where, in drawing order, plus two copies of the map
  window's pixels. The 8-bit screen is drawn exactly as before; the
  record only lets the HD renderer (hd.c) draw the same map again at the
  window's real resolution.

  base     the map window after the tiles (or the dark / fog fill),
           before spots and characters
  picture  the map window at the end of map_display()
  mask     1 for every pixel of the map window last written by anything
           the record does not describe: spots, and everything drawn over
           the map since (menus, scrolls, text, combat effects ...)

  Positions are game pixels relative to the map window; items may lie
  partly outside it (the renderer clips).
*/

#define DRAWLIST_TILE  0
#define DRAWLIST_SHAPE 1

/* palette cycling groups (map_animate_frame()) */
#define DRAWLIST_MAX_CYCLES 4

#define DRAWLIST_AHEAD  32

typedef struct
{
    int type;                   /* DRAWLIST_TILE or DRAWLIST_SHAPE */
    int id;                     /* tile id (in the tile set) or shape id */
    int frame;                  /* shape: frame drawn; tile: cycle group
                                   index into the header's cycles, -1 none */
    int x, y, w, h;             /* top left and size, game pixels */
    const Uint8 *pixels;        /* shape: its w*h pixels, else NULL */
    int alpha;                  /* shape: transparent index, else -1 */
    int character;              /* shape: character drawn (its type_id,
                                   so combat copies count as the
                                   original), -1 none or a tile */
    int map_x, map_y;           /* tile: its place on the map in tiles
                                   (0..4*MAP_WIDTH-1), the map cell being
                                   map_x / 4, map_y / 4; -1 if not drawn
                                   from the map (shapes, TTT buildings) */
    int largetile;              /* tile: map_get_desc() of its cell when
                                   drawn, else -1 */
    int walk;                   /* shape: a walking frame, how far into
                                   it (0..255, 0 = just shown), else -1 */
    int walk_rate;              /* shape: how far that gets in one game
                                   tick (0..256), 0 if not sure */
    int dx, dy;                 /* shape: game pixels it moves on the map
                                   in the next game tick (0, 0 if not
                                   sure) */
    int anchor;                 /* shape of a character: 1, and */
    int anchor_x, anchor_y;     /* the point it was drawn at (its box's
                                   bottom right, window pixels); else 0 */
    int party;                  /* shape of a party member: 1, else 0 */
    int attack;                 /* shape: a walking frame standing in for
                                   an attack (nothing in hand to draw, as
                                   a wolf's bite): 1, else 0 */
} DrawItem;

typedef struct
{
    int first, last;            /* colours rotated together */
} DrawCycle;

typedef struct
{
    int valid;                  /* a map is on screen as recorded */
    unsigned generation;        /* changes with every map_display() */

    int screen_w, screen_h;     /* size of the game's screen */
    int x, y, w, h;             /* map window on the screen */

    int tileset;                /* map_get_tileset_id() */
    int map_id;
    int mode;                   /* MAP_NORMAL, MAP_DARK, ... */
    int fog;                    /* MAP_FOG fill colour */
    int light;                  /* 0 none, 1 torch, 2 illuminated */
    int fade;                   /* percent, when recorded */
    int cycle_step;             /* palette rotations, when recorded */
    int ncycles;
    DrawCycle cycles[DRAWLIST_MAX_CYCLES];

    int n;                      /* items */
    DrawItem *items;

    Uint8 *base;                /* w * h */
    Uint8 *picture;             /* w * h */
    Uint8 *mask;                /* w * h */

    int scroll_x, scroll_y;     /* game pixels the view moves in the next
                                   game tick (0, 0 if not sure) */
    int view_x, view_y;         /* map pixel at the window's top left
                                   (a tile's x is map_x * 32 - view_x) */

    int ahead[DRAWLIST_AHEAD];  /* characters (type_id) in the window or
                                   soon to come into it, each once */
    int nahead;

    /* palette state now (changes between map_display() calls) */
    int live_fade;
    int live_cycle_step;
} DrawList;


/* the record; check ->valid */
extern const DrawList *drawlist_get(void);

/* forget the record: the map is no longer what is on screen */
extern void drawlist_invalidate(void);

/* map_display(): this character is on the map in or near the window */
extern void drawlist_add_ahead(int id);


/* map_display(): start after the map window is set */
extern void drawlist_begin(int tileset, int map_id, int mode, int fog,
                           int light);

/* palette cycling groups active on this map */
extern void drawlist_set_cycles(const DrawCycle *cycles, int n);

/* a 32x32 tile; x, y relative to the map window; map_x, map_y its
   place on the map in tiles and largetile the large tile of that map
   cell (-1, -1, -1 if it is not drawn from the map) */
extern void drawlist_tile(int id, int x, int y, int map_x, int map_y,
                          int largetile);

/* the tiles (or dark / fog) are drawn */
extern void drawlist_base(void);

/* the character whose shapes are drawn next, -1 after it */
extern void drawlist_set_character(int id);

/* the shapes drawn next belong to a character drawn at x, y (window
   pixels, as given to character_draw()); on 0 after them */
extern void drawlist_set_anchor(int on, int x, int y);

/* the shapes drawn next belong to a party member; 0 after them */
extern void drawlist_set_party(int on);

/* the map pixel at the window's top left */
extern void drawlist_set_view(int x, int y);

/* sure: what the character drawn next does in the next game tick is
   known: it moves dx, dy game pixels (and its walk goes on); 0 after it */
extern void drawlist_set_motion(int sure, int dx, int dy);

/* the shapes drawn next are walking frames, phase 0..255 into the frame,
   rate its advance per game tick (0..256); -1, 0 after them */
extern void drawlist_set_walk(int phase, int rate);

/* the shape drawn next is an attack without a frame of its own */
extern void drawlist_set_attack(int on);

/* the view moves dx, dy game pixels in the next game tick; after
   map_display() */
extern void drawlist_set_scroll(int dx, int dy);

/* does the record expect anything to move in the next game tick? */
extern int drawlist_moving(void);

/* a shape frame drawn by the next pixmap_draw(); then drawlist_item_done() */
extern void drawlist_shape(int id, int frame, int x, int y, int w, int h,
                           const Uint8 *pixels, int alpha);
extern void drawlist_item_done(void);

/* map_display() is done */
extern void drawlist_end(void);


/* palette state: map fade (percent) and palette rotations so far */
extern void drawlist_set_palette_state(int fade, int cycle_step);


/* graphics.c: pixels of the screen were written */
extern void drawlist_note_rect(int x, int y, int w, int h);
extern void drawlist_note_pixels(int x, int y, const Uint8 *data, int pitch,
                                 int w, int h, int alpha);
/* the whole screen was replaced (graphics_load_screen()): all of it
   counts as written */
extern void drawlist_note_restore(const Uint8 *screen);

/* the mask under x, y, w, h (screen) to buf (at least w * h bytes), or
   back from it if restore: for something shown for one frame only */
extern void drawlist_mask_copy(int x, int y, int w, int h, Uint8 *buf,
                               int restore);

#endif /* _DRAWLIST_H */
