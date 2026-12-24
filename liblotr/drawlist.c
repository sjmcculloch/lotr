/****************************************************************************

    drawlist.c
    record of what map_display() drew, for the HD renderer


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#include "lotr.h"
#include "drawlist.h"
#include "graphics.h"
#include "map.h"
#include <stdlib.h>
#include <string.h>


extern int window_x, window_y, window_w, window_h;
extern Uint8 *main_screen;

static DrawList list;
static int list_size = 0;       /* items allocated */
static int map_size = 0;        /* bytes allocated for base, picture, mask */

/* 0 not recording, 1 drawing the tiles, 2 drawing spots and characters */
static int phase = 0;
static int in_item = 0;         /* the write belongs to a recorded item */
static int character = -1;      /* drawlist_set_character() */
static int anchor = 0, anchor_x = 0, anchor_y = 0; /* drawlist_set_anchor() */
static int party = 0;           /* drawlist_set_party() */
/* drawlist_set_motion(), drawlist_set_walk() */
static int motion_sure = 0, motion_x = 0, motion_y = 0;
static int walk_phase = -1, walk_rate = 0;
static int attack = 0;          /* drawlist_set_attack() */

/* cycle group of each tile, for one tile set and set of groups */
static signed char tile_cycle[MAP_TILE_NUM];
static int tile_cycle_set = -2;
static DrawCycle tile_cycle_groups[DRAWLIST_MAX_CYCLES];
static int tile_cycle_ngroups = -1;
static Uint8 tile_cycle_known[MAP_TILE_NUM];


const DrawList *
drawlist_get(void)
{
    return &list;
}


void
drawlist_invalidate(void)
{
    list.valid = 0;
    phase = 0;
    in_item = 0;
    character = -1;
    anchor = anchor_x = anchor_y = 0;
    party = 0;
    motion_sure = motion_x = motion_y = 0;
    walk_phase = -1;
    walk_rate = 0;
    attack = 0;
}


void
drawlist_set_palette_state(int fade, int cycle_step)
{
    list.live_fade = fade;
    list.live_cycle_step = cycle_step;
}


void
drawlist_begin(int tileset, int map_id, int mode, int fog, int light)
{
    int size = window_w * window_h;

    list.valid = 0;
    list.generation++;
    list.screen_w = screen_width;
    list.screen_h = screen_height;
    list.x = window_x;
    list.y = window_y;
    list.w = window_w;
    list.h = window_h;
    list.tileset = tileset;
    list.map_id = map_id;
    list.mode = mode;
    list.fog = fog;
    list.light = light;
    list.fade = list.live_fade;
    list.cycle_step = list.live_cycle_step;
    list.scroll_x = list.scroll_y = 0;
    list.view_x = list.view_y = 0;
    list.nahead = 0;
    list.n = 0;

    if (size > map_size) {
        free(list.base);
        free(list.picture);
        free(list.mask);
        list.base = malloc(size);
        list.picture = malloc(size);
        list.mask = malloc(size);
        if (list.base == NULL || list.picture == NULL || list.mask == NULL) {
            free(list.base);
            free(list.picture);
            free(list.mask);
            list.base = list.picture = list.mask = NULL;
            map_size = 0;
            phase = 0;
            return;
        }
        map_size = size;
    }

    phase = size > 0 ? 1 : 0;
    in_item = 0;
    character = -1;
    anchor = anchor_x = anchor_y = 0;
    party = 0;
    motion_sure = motion_x = motion_y = 0;
    walk_phase = -1;
    walk_rate = 0;
    attack = 0;
}


void
drawlist_add_ahead(int id)
{
    int i;

    for (i = 0; i < list.nahead; ++i)
        if (list.ahead[i] == id)
            return;
    if (list.nahead < DRAWLIST_AHEAD)
        list.ahead[list.nahead++] = id;
}


void
drawlist_set_character(int id)
{
    character = id;
}


void
drawlist_set_anchor(int on, int x, int y)
{
    anchor = on != 0;
    anchor_x = on ? x : 0;
    anchor_y = on ? y : 0;
}


void
drawlist_set_party(int on)
{
    party = on != 0;
}


void
drawlist_set_view(int x, int y)
{
    list.view_x = x;
    list.view_y = y;
}


void
drawlist_set_motion(int sure, int dx, int dy)
{
    motion_sure = sure != 0;
    motion_x = sure ? dx : 0;
    motion_y = sure ? dy : 0;
}


void
drawlist_set_walk(int phase_in, int rate)
{
    walk_phase = phase_in;
    walk_rate = rate;
}


void
drawlist_set_attack(int on)
{
    attack = on != 0;
}


void
drawlist_set_scroll(int dx, int dy)
{
    list.scroll_x = dx;
    list.scroll_y = dy;
}


int
drawlist_moving(void)
{
    int i;

    if (!list.valid)
        return 0;
    if (list.scroll_x || list.scroll_y)
        return 1;
    for (i = 0; i < list.n; ++i)
        if (list.items[i].dx || list.items[i].dy || list.items[i].walk_rate)
            return 1;
    return 0;
}


void
drawlist_set_cycles(const DrawCycle *cycles, int n)
{
    if (n > DRAWLIST_MAX_CYCLES)
        n = DRAWLIST_MAX_CYCLES;
    if (n < 0)
        n = 0;
    memcpy(list.cycles, cycles, n * sizeof(DrawCycle));
    list.ncycles = n;
}


static DrawItem *
drawlist_add(void)
{
    if (list.n == list_size) {
        int n = list_size ? 2 * list_size : 512;
        DrawItem *items = realloc(list.items, n * sizeof(DrawItem));
        if (items == NULL)
            return NULL;
        list.items = items;
        list_size = n;
    }
    return &list.items[list.n++];
}


/* first cycle group whose colours the tile uses, -1 if none */
static int
drawlist_tile_cycle(int id)
{
    int col, row, i, g;
    int found = -1;

    if (id < 0 || id >= MAP_TILE_NUM || list.ncycles == 0)
        return -1;

    if (tile_cycle_set != list.tileset
        || tile_cycle_ngroups != list.ncycles
        || memcmp(tile_cycle_groups, list.cycles,
                  list.ncycles * sizeof(DrawCycle))) {
        memset(tile_cycle_known, 0, sizeof(tile_cycle_known));
        tile_cycle_set = list.tileset;
        tile_cycle_ngroups = list.ncycles;
        memcpy(tile_cycle_groups, list.cycles,
               list.ncycles * sizeof(DrawCycle));
    }

    if (tile_cycle_known[id])
        return tile_cycle[id];

    for (row = 0; row < 4; ++row)
        for (col = 0; col < 4; ++col) {
            Pixmap *p = map_get_basictile(map_get_tile_part(id, col, row));
            if (p == NULL)
                continue;
            for (i = 0; i < p->width * p->height; ++i)
                for (g = 0; g < list.ncycles; ++g)
                    if (p->data[i] >= list.cycles[g].first
                        && p->data[i] <= list.cycles[g].last
                        && (found < 0 || g < found))
                        found = g;
        }

    tile_cycle[id] = (signed char)found;
    tile_cycle_known[id] = 1;
    return found;
}


void
drawlist_tile(int id, int x, int y, int map_x, int map_y, int largetile)
{
    DrawItem *item;

    if (phase != 1 || (item = drawlist_add()) == NULL)
        return;
    item->type = DRAWLIST_TILE;
    item->id = id;
    item->frame = drawlist_tile_cycle(id);
    item->x = x;
    item->y = y;
    item->w = item->h = 4 * MAP_TILESIZE;
    item->pixels = NULL;
    item->alpha = -1;
    item->character = -1;
    item->map_x = map_x;
    item->map_y = map_y;
    item->largetile = largetile;
    item->walk = -1;
    item->walk_rate = 0;
    item->dx = item->dy = 0;
    item->anchor = item->anchor_x = item->anchor_y = 0;
    item->party = 0;
    item->attack = 0;
}


/* copy the map window of the screen */
static void
drawlist_copy_window(Uint8 *dst)
{
    int j;

    for (j = 0; j < list.h; ++j)
        memcpy(dst + j * list.w,
               main_screen + (list.y + j) * list.screen_w + list.x, list.w);
}


void
drawlist_base(void)
{
    if (phase != 1)
        return;
    drawlist_copy_window(list.base);
    memset(list.mask, 0, list.w * list.h);
    phase = 2;
}


void
drawlist_shape(int id, int frame, int x, int y, int w, int h,
               const Uint8 *pixels, int alpha)
{
    DrawItem *item;

    if (phase != 2 || (item = drawlist_add()) == NULL)
        return;
    item->type = DRAWLIST_SHAPE;
    item->id = id;
    item->frame = frame;
    item->x = x;
    item->y = y;
    item->w = w;
    item->h = h;
    item->pixels = pixels;
    item->alpha = alpha;
    item->character = character;
    item->map_x = item->map_y = item->largetile = -1;
    item->walk = walk_phase;
    item->walk_rate = walk_phase >= 0 && motion_sure ? walk_rate : 0;
    item->dx = motion_x;
    item->dy = motion_y;
    item->anchor = anchor;
    item->anchor_x = anchor_x;
    item->anchor_y = anchor_y;
    item->party = party;
    item->attack = attack;
    in_item = 1;
}


void
drawlist_item_done(void)
{
    in_item = 0;
}


void
drawlist_end(void)
{
    if (phase == 1)
        drawlist_base();
    if (phase != 2)
        return;
    drawlist_copy_window(list.picture);
    phase = 0;
    in_item = 0;
    character = -1;
    anchor = anchor_x = anchor_y = 0;
    party = 0;
    motion_sure = motion_x = motion_y = 0;
    walk_phase = -1;
    walk_rate = 0;
    attack = 0;
    list.valid = 1;
}


/*
  writes to the screen: what map_display() records is drawn by the
  renderer, everything else must come from the 8-bit screen
*/

/* value for the mask, or -1 if the write needs no note */
static int
drawlist_mark(void)
{
    if (phase == 2)
        return in_item ? 0 : 1;
    if (phase == 0 && list.valid)
        return 1;
    return -1;
}


void
drawlist_note_rect(int x, int y, int w, int h)
{
    int v = drawlist_mark();
    int j;

    if (v < 0)
        return;

    /* relative to the map window, clipped to it */
    x -= list.x;
    y -= list.y;
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > list.w)
        w = list.w - x;
    if (y + h > list.h)
        h = list.h - y;
    if (w <= 0 || h <= 0)
        return;

    for (j = 0; j < h; ++j)
        memset(list.mask + (y + j) * list.w + x, v, w);
}


void
drawlist_note_pixels(int x, int y, const Uint8 *data, int pitch, int w,
                     int h, int alpha)
{
    int v = drawlist_mark();
    int i, j;

    if (v < 0)
        return;
    if (alpha < 0) {
        drawlist_note_rect(x, y, w, h);
        return;
    }

    x -= list.x;
    y -= list.y;
    if (x < 0) {
        data -= x;
        w += x;
        x = 0;
    }
    if (y < 0) {
        data -= y * pitch;
        h += y;
        y = 0;
    }
    if (x + w > list.w)
        w = list.w - x;
    if (y + h > list.h)
        h = list.h - y;
    if (w <= 0 || h <= 0)
        return;

    for (j = 0; j < h; ++j) {
        Uint8 *m = list.mask + (y + j) * list.w + x;
        const Uint8 *d = data + j * pitch;
        for (i = 0; i < w; ++i)
            if (d[i] != alpha)
                m[i] = (Uint8)v;
    }
}


void
drawlist_note_restore(const Uint8 *screen)
{
    (void)screen;

    /* whatever was restored is not known to be the recorded map: show it
       as it is until the next map_display() */
    if (phase == 0 && list.valid)
        memset(list.mask, 1, list.w * list.h);
}


/* clip x, y, w, h (screen) to the map window; 0 if nothing is left */
static int
drawlist_clip(int *x, int *y, int *w, int *h)
{
    *x -= list.x;
    *y -= list.y;
    if (*x < 0) {
        *w += *x;
        *x = 0;
    }
    if (*y < 0) {
        *h += *y;
        *y = 0;
    }
    if (*x + *w > list.w)
        *w = list.w - *x;
    if (*y + *h > list.h)
        *h = list.h - *y;
    return *w > 0 && *h > 0;
}


void
drawlist_mask_copy(int x, int y, int w, int h, Uint8 *buf, int restore)
{
    int j;

    if (!list.valid || list.mask == NULL || !drawlist_clip(&x, &y, &w, &h))
        return;
    for (j = 0; j < h; ++j)
        if (restore)
            memcpy(list.mask + (y + j) * list.w + x, buf + j * w, w);
        else
            memcpy(buf + j * w, list.mask + (y + j) * list.w + x, w);
}
