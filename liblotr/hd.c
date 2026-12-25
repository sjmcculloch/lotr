/****************************************************************************

    hd.c
    HD presentation: the map drawn again from the draw list at the
    window's real resolution, with art from an optional pack


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/*
  The 8-bit screen is drawn as always. map_display() also leaves a draw
  list (drawlist.h): the tiles and shape frames it drew, the map window
  under the characters ("base") and as finished ("picture"), and a mask
  of what has been drawn over the map since.

  A frame is drawn in three layers:
    1. the base, through the active palette, scaled with sharp pixels:
       every tile as the original shows it, fade and palette cycling
       included, and the dark / fog fill
    2. pack art over the tiles (darkened by the map fade): map-cell art
       where the pack has it for the cell, else per-tile art; then every
       shape in drawing order: from the pack if there is a file, else
       its original pixels through the active palette
    3. the 8-bit screen through the active palette, transparent where it
       still shows the recorded map: menus, scrolls, text, spots and
       combat effects stay exactly as they are
  With no pack this gives the same picture as the sharp filter.

  Pack layout (a folder "hd" next to the exe, or $LOTR_HD):
    hd/tiles/<set>/<id>.png      32x32 tile <id> of tile set <set>
    hd/tiles/<set>/<id>_<n>.png  the same after n palette rotations, for
                                 tiles with cycling colours (water, fire)
    hd/shapes/<id>_<frame>.png   frame of shape <id>
    hd/shapes/<character>/<id>_<frame>.png  the same, one character only
    hd/shapes/<character>/<id>_<frame>_<sub>.png  in-between walking
                                 frames (sub 1, 2, ...) after <frame>
    hd/maps/<map>/water.png, water.txt  moving water under clear cell art
    hd/maps/<map>/lava.png, lava.txt    the same, slower, with a fiery glow
    hd/maps/<map>/<cx>_<cy>_<large>.png  map cell cx, cy (0..63) of map
                                 <map>: its 128x128 game pixels (4x4
                                 tiles), painted for large tile <large>
  Any size; drawn scaled (smoothly) to the original's size on screen.

  Map-cell art lets a painter do the ground of a whole map in one piece,
  with no joins between tiles. It is used only while the cell still has
  the large tile in its name, and drawn once per visible cell as one
  quad (no seams inside it). Where it is transparent the base shows
  through (the original tiles, palette cycling included), not per-tile
  pack art. Cells are indexed once per map; their textures are loaded
  when first seen and kept in a small cache (least recently drawn go
  first). A file that cannot be read is reported once and not retried.

  In-between walking frames: a walking frame (shapes 0-3 of a character)
  is shown for one step, two game ticks. With subs 1..n-1 of a frame
  (the first missing number ends them), the step is cut into n equal
  parts: part 0 is <id>_<frame>.png, part k is <id>_<frame>_<k>.png. The
  game shows two of them (one per tick); if the pack has any in-between
  file, frames are also shown between the game's ticks
  (lotr_show_screen_between()), with what the draw list expects to move
  in the next tick drawn part of the way: the map, the characters, the
  walking frames. With 3 subs per frame a walk cycle (4 frames) has 16.

  Live 3D characters (hd3d.c): a character with hd/models/<character>.glb
  is drawn from that model while walking or standing, before any of the
  above is looked up; its other shapes (attacks) still come from the
  PNGs or the original.
*/

#include "lotr.h"
#include "hd.h"
#include "overlay.h"
#include "hd3d.h"
#include "hdprops.h"
#include "hdload.h"
#include "drawlist.h"
#include "map.h"
#include "utils.h"
#include "stb_image.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define HD_SHAPES     1024      /* shape ids (Vol. I has 700) */
#define HD_FRAMES     4         /* frames per shape */
#define HD_TILE_FILES 9         /* <id>.png, then <id>_0 .. <id>_7 */


/* pack tiles of the current tile set */
static int tiles_set = -2;              /* set indexed, -2 none */
static Uint16 tile_files[MAP_TILE_NUM]; /* bit f: file f exists */
static Uint16 tile_tried[MAP_TILE_NUM]; /* bit f: loaded (or failed) */
static SDL_Texture *tile_tex[MAP_TILE_NUM][HD_TILE_FILES];

/* pack shapes */
static int shapes_indexed = 0;
static Uint8 shape_files[HD_SHAPES];
static Uint8 shape_tried[HD_SHAPES];
static SDL_Texture *shape_tex[HD_SHAPES][HD_FRAMES];

/* pack shapes for one character: hd/shapes/<character>/<id>_<frame>.png;
   sparse, a list of the files each character folder has */
#define HD_CHARACTERS 1024      /* character ids (Vol. I has 240) */
typedef struct
{
    int shape, frame;
    int sub;                    /* 0 <id>_<frame>.png, k: _<k>.png */
    int subs;                   /* sub 0: in-betweens 1..subs exist */
    int tried;
    SDL_Texture *texture;
} CharFile;
typedef struct
{
    int n, size;
    CharFile *files;
} CharDir;
static CharDir *char_dirs = NULL;
static int nchar_dirs = 0;
static short char_dir_of[HD_CHARACTERS];        /* 1 + index, 0 none */
static int any_between = 0;             /* some character has subs */
#define HD_SUBS 16                      /* in-betweens per frame, at most */

/* original shape frames through the palette, rebuilt when a colour they
   use changes */
typedef struct
{
    SDL_Texture *texture;
    const Uint8 *pixels;
    Uint32 used[8];             /* colours used, one bit each */
    Uint32 hash;                /* of those colours when built */
} Fallback;
static Fallback fallback[HD_SHAPES][HD_FRAMES];

/* layer 1: the base */
static SDL_Texture *base_tex = NULL;
static int base_w, base_h;
static Uint8 *base_copy = NULL;         /* what base_tex shows */
static SDL_Color base_pal[256];

/* layer 3: the screen over the map */
static SDL_Texture *over_tex = NULL;
static int over_w, over_h;
static Uint8 *over_copy = NULL;         /* screen it shows */
static Uint8 *over_mask = NULL;         /* mask it was built with */
static Uint8 *over_pic = NULL;          /* and map picture */
static int over_mask_size = 0;
static SDL_Color over_pal[256];
static int over_x, over_y, over_mw, over_mh;

/* map-cell art: hd/maps/<map>/<cx>_<cy>_<large>.png */
#define HD_MAP_IDS    64        /* map ids (Vol. I has 14) */
#define CELL_SIZE       128     /* map pixels of a cell */
#define HD_CELL_CACHE 64        /* cell textures kept (a 864 wide view
                                   shows at most 8x3 cells) */
#define HD_CELLS      (MAP_WIDTH * MAP_HEIGHT)
typedef struct
{
    int cell;                   /* cy * MAP_WIDTH + cx */
    int largetile;
    int clean;                  /* "_clean": for when props are shown */
    int next;                   /* next file of the cell, -1 */
    int tried;                  /* loaded (or failed) */
    int failed;                 /* could not be read: never again */
    Uint32 used;                /* cell_clock when last drawn */
    SDL_Texture *texture;
} CellFile;
typedef struct
{
    int n, size;
    CellFile *files;
    int head[HD_CELLS];         /* first file of each cell, -1 */
} CellDir;
static CellDir *cell_dirs[HD_MAP_IDS];  /* NULL: no files */
static Uint8 cell_indexed[HD_MAP_IDS];
static int cell_map = -1;               /* map whose textures are loaded */
static int cell_loaded = 0;             /* textures loaded */
static int cell_cache_max = HD_CELL_CACHE;
static Uint32 cell_clock = 0;           /* hd_draw() calls */
static Uint32 cell_drawn[HD_CELLS];     /* cell_clock when drawn */

/* moving water, seen where the cell art is clear: hd/maps/<map>/water.txt
   ("<cx> <cy> <mask of its 16 tiles>") and water.png, a seamless square of
   WATER_SIZE, 4 pixels to a game pixel; its alpha are the ripples */
#define WATER_SIZE 512
#define WATER_TILE 128          /* pixels of it to a map tile */
static int water_map = -1;      /* map it was read for */
static struct {
    const char *name;           /* of its two files */
    Uint8 r, g, b;              /* its ripples */
    float speed;
    Uint16 *mask;               /* per cell, NULL: none */
    SDL_Texture *deep, *ripples;
} waters[] = {
    {"water", 118, 186, 208, 1.0f, NULL, NULL, NULL},
    {"lava", 255, 190, 60, 0.35f, NULL, NULL, NULL},
};
#define WATERS (int)(sizeof(waters) / sizeof(waters[0]))
static int water_shown = 0;     /* in the last frame */

static Uint32 *pixels = NULL;           /* conversion buffer */
static int pixels_size = 0;


/*
  pack files
*/

/* digits without leading zeros ("0" itself is fine); NULL if none */
static const char *
hd_parse_number(const char *p, int *n)
{
    int digits = 0;

    if (*p < '0' || *p > '9' || (p[0] == '0' && p[1] >= '0' && p[1] <= '9'))
        return NULL;
    for (*n = 0; *p >= '0' && *p <= '9'; ++p) {
        if (++digits > 6)
            return NULL;
        *n = *n * 10 + (*p - '0');
    }
    return p;
}


/* "<a>.png" (b = -1) or "<a>_<b>.png", exactly as the loader writes the
   name back (lower case ".png", no leading zeros); 0 if neither */
static int
hd_parse_name(const char *name, int *a, int *b)
{
    const char *p;

    *a = *b = -1;
    if ((p = hd_parse_number(name, a)) == NULL)
        return 0;
    if (*p == '_' && (p = hd_parse_number(p + 1, b)) == NULL)
        return 0;
    return strcmp(p, ".png") == 0;
}


static void
hd_free_tiles(void)
{
    int i, f;

    for (i = 0; i < MAP_TILE_NUM; ++i)
        for (f = 0; f < HD_TILE_FILES; ++f)
            if (tile_tex[i][f]) {
                SDL_DestroyTexture(tile_tex[i][f]);
                tile_tex[i][f] = NULL;
            }
    memset(tile_tried, 0, sizeof(tile_tried));
}


static void
hd_index_tiles(int set)
{
    char dir[1100];
    DIR *d;
    struct dirent *e;
    int a, b, count = 0;

    hd_free_tiles();
    memset(tile_files, 0, sizeof(tile_files));
    tiles_set = set;

    snprintf(dir, sizeof(dir), "%s/tiles/%d", lotr_hd_directory(), set);
    if ((d = opendir(dir)) != NULL) {
        while ((e = readdir(d)) != NULL)
            if (hd_parse_name(e->d_name, &a, &b) && a < MAP_TILE_NUM
                && b < HD_TILE_FILES - 1) {
                tile_files[a] |= 1 << (b + 1);
                ++count;
            }
        closedir(d);
    }
    fprintf(stderr, "lotr: hd: tile set %d: %d pack files in %s\n", set,
            count, dir);
}


/* "<a>_<b>_<c>.png" with c >= 1, as the loader writes it back; 0 if not */
static int
hd_parse_sub_name(const char *name, int *a, int *b, int *c)
{
    const char *p;

    if ((p = hd_parse_number(name, a)) == NULL || *p != '_'
        || (p = hd_parse_number(p + 1, b)) == NULL || *p != '_'
        || (p = hd_parse_number(p + 1, c)) == NULL)
        return 0;
    return *c >= 1 && strcmp(p, ".png") == 0;
}


/* the file of a character folder, or NULL */
static CharFile *
hd_char_file(CharDir *cd, int shape, int frame, int sub)
{
    int i;

    for (i = 0; i < cd->n; ++i)
        if (cd->files[i].shape == shape && cd->files[i].frame == frame
            && cd->files[i].sub == sub)
            return &cd->files[i];
    return NULL;
}


/* list a character folder; the number of usable files */
static int
hd_index_character(const char *dir, int c)
{
    DIR *d;
    struct dirent *e;
    CharDir *cd;
    int a, b, sub, i;

    if ((d = opendir(dir)) == NULL)
        return 0;               /* not a folder */
    if (char_dirs == NULL) {
        char_dirs = calloc(HD_CHARACTERS, sizeof(CharDir));
        if (char_dirs == NULL) {
            closedir(d);
            return 0;
        }
    }
    cd = &char_dirs[nchar_dirs++];
    char_dir_of[c] = (short)nchar_dirs;
    while ((e = readdir(d)) != NULL) {
        if (hd_parse_name(e->d_name, &a, &b))
            sub = 0;
        else if (!hd_parse_sub_name(e->d_name, &a, &b, &sub)
                 || sub > HD_SUBS)
            continue;
        if (a < HD_SHAPES && b >= 0 && b < HD_FRAMES) {
            if (cd->n == cd->size) {
                int size = cd->size ? 2 * cd->size : 16;
                CharFile *f = realloc(cd->files, size * sizeof(CharFile));
                if (f == NULL)
                    break;
                cd->files = f;
                cd->size = size;
            }
            cd->files[cd->n].shape = a;
            cd->files[cd->n].frame = b;
            cd->files[cd->n].sub = sub;
            cd->files[cd->n].subs = 0;
            cd->files[cd->n].tried = 0;
            cd->files[cd->n].texture = NULL;
            cd->n++;
        }
    }
    closedir(d);
    /* in-betweens count from 1 up to the first one missing */
    for (i = 0; i < cd->n; ++i)
        if (cd->files[i].sub == 0) {
            while (hd_char_file(cd, cd->files[i].shape, cd->files[i].frame,
                                cd->files[i].subs + 1) != NULL)
                cd->files[i].subs++;
            if (cd->files[i].subs)
                any_between = 1;
        }
    return cd->n;
}


static void
hd_index_shapes(void)
{
    char dir[1100], sub[1400];
    DIR *d;
    struct dirent *e;
    int a, b, count = 0, folders = 0, chfiles = 0;
    const char *end;

    shapes_indexed = 1;
    any_between = 0;
    memset(shape_files, 0, sizeof(shape_files));

    snprintf(dir, sizeof(dir), "%s/shapes", lotr_hd_directory());
    if ((d = opendir(dir)) != NULL) {
        while ((e = readdir(d)) != NULL)
            if (hd_parse_name(e->d_name, &a, &b) && a < HD_SHAPES && b >= 0
                && b < HD_FRAMES) {
                shape_files[a] |= 1 << b;
                ++count;
            } else if ((end = hd_parse_number(e->d_name, &a)) != NULL
                       && *end == 0 && a < HD_CHARACTERS
                       && !char_dir_of[a]) {
                snprintf(sub, sizeof(sub), "%s/%s", dir, e->d_name);
                b = hd_index_character(sub, a);
                if (char_dir_of[a]) {
                    ++folders;
                    chfiles += b;
                }
            }
        closedir(d);
    }
    fprintf(stderr, "lotr: hd: shapes: %d pack files in %s, %d character "
            "folders with %d files\n", count, dir, folders, chfiles);
}


/* a PNG as a texture, scaled smoothly; NULL (and a message) if it fails */
static SDL_Texture *
hd_load(SDL_Renderer *renderer, const char *path)
{
    SDL_Texture *t;
    unsigned char *data;
    int w, h;

    data = hdload_get(path, NULL, &w, &h);
    if (data == NULL) {
        fprintf(stderr, "lotr: hd: cannot read %s: %s\n", path,
                stbi_failure_reason());
        return NULL;
    }
    t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                          SDL_TEXTUREACCESS_STATIC, w, h);
    if (t == NULL) {
        fprintf(stderr, "lotr: hd: cannot use %s: %s\n", path,
                SDL_GetError());
        stbi_image_free(data);
        return NULL;
    }
    SDL_UpdateTexture(t, NULL, data, w * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    stbi_image_free(data);
    return t;
}


/* "<cx>_<cy>_<large>.png" or "<cx>_<cy>_<large>_clean.png", as the
   loader writes it back; 0 if neither */
static int
hd_parse_cell_name(const char *name, int *cx, int *cy, int *large,
                   int *clean)
{
    const char *p;

    if ((p = hd_parse_number(name, cx)) == NULL || *p != '_'
        || (p = hd_parse_number(p + 1, cy)) == NULL || *p != '_'
        || (p = hd_parse_number(p + 1, large)) == NULL)
        return 0;
    *clean = strcmp(p, "_clean.png") == 0;
    return (*clean || strcmp(p, ".png") == 0) && *cx < MAP_WIDTH
        && *cy < MAP_HEIGHT;
}


/* drop the cell textures of the map they were loaded for */
static void
hd_free_cells(void)
{
    CellDir *cd;
    int i;

    if (cell_map >= 0 && (cd = cell_dirs[cell_map]) != NULL)
        for (i = 0; i < cd->n; ++i) {
            if (cd->files[i].texture)
                SDL_DestroyTexture(cd->files[i].texture);
            cd->files[i].texture = NULL;
            if (!cd->files[i].failed)
                cd->files[i].tried = 0;
        }
    cell_map = -1;
    cell_loaded = 0;
}


/* list hd/maps/<map>, once per map */
static void
hd_index_cells(int map)
{
    char dir[1100];
    DIR *d;
    struct dirent *e;
    CellDir *cd = NULL;
    int cx, cy, large, clean, i;

    cell_indexed[map] = 1;
    snprintf(dir, sizeof(dir), "%s/maps/%d", lotr_hd_directory(), map);
    if ((d = opendir(dir)) == NULL)
        return;                 /* no art for this map: say nothing */
    while ((e = readdir(d)) != NULL) {
        CellFile *f;

        if (!hd_parse_cell_name(e->d_name, &cx, &cy, &large, &clean))
            continue;
        if (cd == NULL) {
            if ((cd = calloc(1, sizeof(CellDir))) == NULL)
                break;
            for (i = 0; i < HD_CELLS; ++i)
                cd->head[i] = -1;
        }
        if (cd->n == cd->size) {
            int size = cd->size ? 2 * cd->size : 64;
            f = realloc(cd->files, size * sizeof(CellFile));
            if (f == NULL)
                break;
            cd->files = f;
            cd->size = size;
        }
        f = &cd->files[cd->n];
        memset(f, 0, sizeof(*f));
        f->cell = cy * MAP_WIDTH + cx;
        f->largetile = large;
        f->clean = clean;
        f->next = cd->head[f->cell];
        cd->head[f->cell] = cd->n++;
    }
    closedir(d);
    cell_dirs[map] = cd;
    fprintf(stderr, "lotr: hd: map %d: %d cell files in %s\n", map,
            cd ? cd->n : 0, dir);
}


/* make room for one more cell texture: drop the least recently drawn */
static void
hd_cell_evict(CellDir *cd)
{
    int i, oldest = -1;

    while (cell_loaded >= cell_cache_max) {
        for (i = 0; i < cd->n; ++i)
            if (cd->files[i].texture
                && (oldest < 0 || cell_clock - cd->files[i].used >
                    cell_clock - cd->files[oldest].used))
                oldest = i;
        if (oldest < 0)
            return;
        SDL_DestroyTexture(cd->files[oldest].texture);
        cd->files[oldest].texture = NULL;
        cd->files[oldest].tried = 0;
        --cell_loaded;
        oldest = -1;
    }
}


static void
hd_cell_path(char *path, size_t size, int map, const CellFile *f)
{
    snprintf(path, size, "%s/maps/%d/%d_%d_%d%s.png", lotr_hd_directory(),
             map, f->cell % MAP_WIDTH, f->cell / MAP_WIDTH, f->largetile,
             f->clean ? "_clean" : "");
}


/* art of map cell cell painted for large tile large, or NULL; clean: the
   map's props are shown, a "_clean" file comes first */
static SDL_Texture *
hd_cell(SDL_Renderer *renderer, int map, int cell, int large, int clean)
{
    char path[1200];
    CellDir *cd;
    CellFile *f;
    int i = -1, j;

    if (map < 0 || map >= HD_MAP_IDS)
        return NULL;
    if (!cell_indexed[map])
        hd_index_cells(map);
    if (cell_map != map) {
        hd_free_cells();        /* another map's textures */
        cell_map = map;
    }
    if ((cd = cell_dirs[map]) == NULL)
        return NULL;
    for (j = cd->head[cell]; j >= 0; j = cd->files[j].next)
        if (cd->files[j].largetile == large && !cd->files[j].failed) {
            if (cd->files[j].clean == clean) {
                i = j;
                break;
            }
            if (!cd->files[j].clean)
                i = j;          /* plain art, if there is no clean */
        }
    if (i < 0)
        return NULL;            /* none, or painted for another tile */
    f = &cd->files[i];
    if (!f->tried) {
        hd_cell_evict(cd);
        f->tried = 1;
        hd_cell_path(path, sizeof(path), map, f);
        f->texture = hd_load(renderer, path);
        if (f->texture != NULL)
            ++cell_loaded;
        else
            f->failed = 1;
    }
    if (f->texture != NULL)
        f->used = cell_clock;
    return f->texture;
}


/* the cells just outside the window will be walked into: have their art
   read by then (hdload.c) */
static void
hd_cells_ahead(const DrawList *list, int clean)
{
    CellDir *cd;
    char path[1200];
    int cx, cy, j, k;

    if (list->map_id < 0 || list->map_id >= HD_MAP_IDS
        || cell_map != list->map_id
        || (cd = cell_dirs[list->map_id]) == NULL)
        return;
    for (cy = list->view_y / CELL_SIZE - 1;
         cy <= (list->view_y + list->h - 1) / CELL_SIZE + 1; ++cy)
        for (cx = list->view_x / CELL_SIZE - 1;
             cx <= (list->view_x + list->w - 1) / CELL_SIZE + 1; ++cx) {
            int cell = cy * MAP_WIDTH + cx;

            if (cx < 0 || cy < 0 || cx >= MAP_WIDTH || cy >= MAP_HEIGHT
                || cell_drawn[cell] == cell_clock)
                continue;
            for (j = cd->head[cell]; j >= 0; j = cd->files[j].next) {
                const CellFile *f = &cd->files[j];

                if (f->tried || f->failed || (f->clean && !clean))
                    continue;
                /* plain art only if there is no clean one */
                for (k = clean && !f->clean ? cd->head[cell] : -1; k >= 0;
                     k = cd->files[k].next)
                    if (cd->files[k].clean
                        && cd->files[k].largetile == f->largetile)
                        break;
                if (k >= 0)
                    continue;
                hd_cell_path(path, sizeof(path), list->map_id, f);
                hdload_ask(path, NULL);
            }
        }
}


static void
hd_free_water(void)
{
    int i;

    for (i = 0; i < WATERS; ++i) {
        free(waters[i].mask);
        waters[i].mask = NULL;
        if (waters[i].deep != NULL)
            SDL_DestroyTexture(waters[i].deep);
        if (waters[i].ripples != NULL)
            SDL_DestroyTexture(waters[i].ripples);
        waters[i].deep = waters[i].ripples = NULL;
    }
    water_map = -1;
}


/* one layer of the water, with its first tile again at the right and the
   bottom, so that a tile's worth can be taken from anywhere */
static SDL_Texture *
hd_water_layer(SDL_Renderer *renderer, const Uint8 *data, int i, int ripples)
{
    int n = WATER_SIZE + WATER_TILE, x, y;
    Uint8 *p = malloc((size_t) n * n * 4), *q = p;
    SDL_Texture *t;

    if (p == NULL)
        return NULL;
    for (y = 0; y < n; ++y)
        for (x = 0; x < n; ++x, q += 4) {
            const Uint8 *s = data + 4 * ((y % WATER_SIZE) * WATER_SIZE
                                         + x % WATER_SIZE);

            q[0] = ripples ? waters[i].r : s[0];
            q[1] = ripples ? waters[i].g : s[1];
            q[2] = ripples ? waters[i].b : s[2];
            q[3] = ripples ? s[3] : 255;
        }
    t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                          SDL_TEXTUREACCESS_STATIC, n, n);
    if (t != NULL) {
        SDL_UpdateTexture(t, NULL, p, n * 4);
        SDL_SetTextureBlendMode(t, ripples ? SDL_BLENDMODE_BLEND
                                : SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    free(p);
    return t;
}


static void
hd_load_water(SDL_Renderer *renderer, int map, int i)
{
    char path[1200], line[80];
    unsigned char *data;
    int w, h, n, cx, cy, mask;
    FILE *f;

    snprintf(path, sizeof(path), "%s/maps/%d/%s.txt",
             lotr_hd_directory(), map, waters[i].name);
    if ((f = fopen(path, "r")) == NULL)
        return;                 /* none here: say nothing */
    snprintf(path, sizeof(path), "%s/maps/%d/%s.png",
             lotr_hd_directory(), map, waters[i].name);
    data = stbi_load(path, &w, &h, &n, 4);
    if (data == NULL || w != WATER_SIZE || h != WATER_SIZE)
        fprintf(stderr, "lotr: hd: %s: %s\n", path, data == NULL
                ? stbi_failure_reason() : "not 512x512");
    else if ((waters[i].mask = calloc(HD_CELLS, sizeof(Uint16))) != NULL) {
        waters[i].deep = hd_water_layer(renderer, data, i, 0);
        waters[i].ripples = hd_water_layer(renderer, data, i, 1);
        while (fgets(line, sizeof(line), f) != NULL)
            if (sscanf(line, "%d %d %d", &cx, &cy, &mask) == 3
                && cx >= 0 && cx < MAP_WIDTH && cy >= 0 && cy < MAP_HEIGHT)
                waters[i].mask[cy * MAP_WIDTH + cx] = (Uint16) mask;
    }
    if (data != NULL)
        stbi_image_free(data);
    fclose(f);
    if (waters[i].deep == NULL || waters[i].ripples == NULL) {
        free(waters[i].mask);   /* (the textures go with the map) */
        waters[i].mask = NULL;
    }
}


static void
hd_draw_water(SDL_Renderer *renderer, int map, int cell, const SDL_Rect *r,
              Uint8 mod)
{
    /* where each layer goes, water pixels a second */
    static const struct {
        int x, y, alpha;
    } layers[3] = { {5, 3, 255}, {11, 7, 115}, {-9, 5, 80} };
    int n, i, k;

    if (water_map != map) {
        hd_free_water();
        for (n = 0; n < WATERS; ++n)
            hd_load_water(renderer, map, n);
        water_map = map;
    }
    for (n = 0; n < WATERS; ++n) {
        double at = hd3d_clock() / 1000.0 * waters[n].speed;
        int mask = waters[n].mask != NULL ? waters[n].mask[cell] : 0;

        if (mask == 0)
            continue;
        water_shown = 1;
        for (k = 0; k < 3; ++k) {
            SDL_Texture *t = k ? waters[n].ripples : waters[n].deep;
            /* (the second layer of ripples starts elsewhere) */
            int ox = (int) fmod(at * layers[k].x + k * 197, WATER_SIZE);
            int oy = (int) fmod(at * layers[k].y + k * 101, WATER_SIZE);

            SDL_SetTextureColorMod(t, mod, mod, mod);
            SDL_SetTextureAlphaMod(t, (Uint8) layers[k].alpha);
            for (i = 0; i < 16; ++i) {
                SDL_Rect src, dst;

                if (!(mask >> i & 1))
                    continue;
                dst.w = r->w / 4;
                dst.h = r->h / 4;
                dst.x = r->x + i % 4 * dst.w;
                dst.y = r->y + i / 4 * dst.h;
                src.w = src.h = WATER_TILE;
                src.x = ((i % 4 * WATER_TILE - ox) % WATER_SIZE + WATER_SIZE)
                    % WATER_SIZE;
                src.y = ((i / 4 * WATER_TILE - oy) % WATER_SIZE + WATER_SIZE)
                    % WATER_SIZE;
                SDL_RenderCopy(renderer, t, &src, &dst);
            }
        }
    }
}


int
hd_water_shown(void)
{
    return water_shown;
}


void
hd_set_cell_cache(int n)
{
    cell_cache_max = n > 0 ? n : HD_CELL_CACHE;
}


/* pack texture for tile id, file f (0 static, 1 + n frame n), or NULL */
static SDL_Texture *
hd_tile(SDL_Renderer *renderer, int id, int f)
{
    char path[1200];

    if (!(tile_files[id] & (1 << f)))
        return NULL;
    if (!(tile_tried[id] & (1 << f))) {
        tile_tried[id] |= 1 << f;
        if (f == 0)
            snprintf(path, sizeof(path), "%s/tiles/%d/%d.png",
                     lotr_hd_directory(), tiles_set, id);
        else
            snprintf(path, sizeof(path), "%s/tiles/%d/%d_%d.png",
                     lotr_hd_directory(), tiles_set, id, f - 1);
        tile_tex[id][f] = hd_load(renderer, path);
    }
    return tile_tex[id][f];
}


/* load a character file once */
static SDL_Texture *
hd_char_load(SDL_Renderer *renderer, int c, CharFile *f)
{
    char path[1200];

    if (!f->tried) {
        f->tried = 1;
        if (f->sub)
            snprintf(path, sizeof(path), "%s/shapes/%d/%d_%d_%d.png",
                     lotr_hd_directory(), c, f->shape, f->frame, f->sub);
        else
            snprintf(path, sizeof(path), "%s/shapes/%d/%d_%d.png",
                     lotr_hd_directory(), c, f->shape, f->frame);
        f->texture = hd_load(renderer, path);
    }
    return f->texture;
}


/* pack texture of a shape frame for character c, or NULL; walk: how far
   into a walking frame (0..255), -1 not walking */
static SDL_Texture *
hd_char_shape(SDL_Renderer *renderer, int c, int id, int frame, int walk)
{
    CharDir *cd;
    CharFile *f, *sf;
    SDL_Texture *t;

    if (c < 0 || c >= HD_CHARACTERS || !char_dir_of[c])
        return NULL;
    cd = &char_dirs[char_dir_of[c] - 1];
    if ((f = hd_char_file(cd, id, frame, 0)) == NULL)
        return NULL;
    if (walk > 0 && f->subs > 0) {
        int sub = walk * (f->subs + 1) / 256;

        if (sub > 0 && (sf = hd_char_file(cd, id, frame, sub)) != NULL
            && (t = hd_char_load(renderer, c, sf)) != NULL)
            return t;
    }
    return hd_char_load(renderer, c, f);
}


/* live 3D attacks: item i is the weapon overlay (as_overlay) of the
   attack frame next to it (character_draw() draws them one after the
   other, same character and anchor), or that attack frame; *other: the
   other one */
static int
hd_attack_overlay(const DrawList *list, int i, int as_overlay, int *other)
{
    int k;

    for (k = i - 1; k <= i + 1; k += 2) {
        if (k < 0 || k >= list->n)
            continue;
        if (as_overlay ? hd3d_attack_weapon(&list->items[k], &list->items[i])
            : hd3d_attack_weapon(&list->items[i], &list->items[k])) {
            *other = k;
            return 1;
        }
    }
    return 0;
}


int
hd_has_between(void)
{
    if (!shapes_indexed)
        hd_index_shapes();
    return any_between || hd3d_drawn();
}


static SDL_Texture *
hd_shape(SDL_Renderer *renderer, int id, int frame)
{
    char path[1200];

    if (!(shape_files[id] & (1 << frame)))
        return NULL;
    if (!(shape_tried[id] & (1 << frame))) {
        shape_tried[id] |= 1 << frame;
        snprintf(path, sizeof(path), "%s/shapes/%d_%d.png",
                 lotr_hd_directory(), id, frame);
        shape_tex[id][frame] = hd_load(renderer, path);
    }
    return shape_tex[id][frame];
}


/*
  original pixels
*/

static Uint32
hd_argb(const SDL_Color *c)
{
    return 0xff000000u | (Uint32)c->r << 16 | (Uint32)c->g << 8 | c->b;
}


static Uint32 *
hd_pixels(int n)
{
    if (n > pixels_size) {
        free(pixels);
        pixels = malloc(n * sizeof(Uint32));
        pixels_size = pixels ? n : 0;
    }
    return pixels;
}


/* hash of the colours a fallback uses */
static Uint32
hd_used_hash(const Uint32 *used, const SDL_Color *palette)
{
    Uint32 h = 2166136261u;
    int i;

    for (i = 0; i < 256; ++i)
        if (used[i >> 5] & (1u << (i & 31)))
            h = (h ^ (Uint32)hd_argb(&palette[i])) * 16777619u;
    return h;
}


/* a shape frame through the palette, transparent colour clear */
static SDL_Texture *
hd_fallback(SDL_Renderer *renderer, const DrawItem *item,
            const SDL_Color *palette)
{
    Fallback *fb = &fallback[item->id][item->frame];
    Uint32 *p;
    int i, n = item->w * item->h;

    if (fb->texture != NULL && fb->pixels == item->pixels
        && fb->hash == hd_used_hash(fb->used, palette))
        return fb->texture;

    if (fb->texture == NULL || fb->pixels != item->pixels) {
        int w = 0, h = 0;

        if (fb->texture != NULL)
            SDL_QueryTexture(fb->texture, NULL, NULL, &w, &h);
        if (fb->texture == NULL || w != item->w || h != item->h) {
            if (fb->texture != NULL)
                SDL_DestroyTexture(fb->texture);
            fb->texture = SDL_CreateTexture(renderer,
                                            SDL_PIXELFORMAT_ARGB8888,
                                            SDL_TEXTUREACCESS_STATIC,
                                            item->w, item->h);
            if (fb->texture == NULL)
                return NULL;
            SDL_SetTextureBlendMode(fb->texture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(fb->texture, SDL_ScaleModeNearest);
        }
        fb->pixels = item->pixels;
        memset(fb->used, 0, sizeof(fb->used));
        for (i = 0; i < n; ++i)
            if (item->pixels[i] != item->alpha)
                fb->used[item->pixels[i] >> 5] |=
                    1u << (item->pixels[i] & 31);
    }

    if ((p = hd_pixels(n)) == NULL)
        return NULL;
    for (i = 0; i < n; ++i)
        p[i] = item->pixels[i] == item->alpha ? 0
            : hd_argb(&palette[item->pixels[i]]);
    SDL_UpdateTexture(fb->texture, NULL, p, item->w * sizeof(Uint32));
    fb->hash = hd_used_hash(fb->used, palette);
    return fb->texture;
}


/* a streaming texture of this size, kept in *t */
static SDL_Texture *
hd_stream(SDL_Renderer *renderer, SDL_Texture **t, int *tw, int *th, int w,
          int h, SDL_BlendMode blend)
{
    if (*t != NULL && (*tw != w || *th != h)) {
        SDL_DestroyTexture(*t);
        *t = NULL;
    }
    if (*t == NULL) {
        *t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                               SDL_TEXTUREACCESS_STREAMING, w, h);
        if (*t == NULL)
            return NULL;
        SDL_SetTextureBlendMode(*t, blend);
        SDL_SetTextureScaleMode(*t, SDL_ScaleModeNearest);
        *tw = w;
        *th = h;
    }
    return *t;
}


/* layer 1: the base, rebuilt only when it or the palette changed */
static SDL_Texture *
hd_base(SDL_Renderer *renderer, const DrawList *list,
        const SDL_Color *palette)
{
    int n = list->w * list->h;
    int fresh = base_tex == NULL || base_copy == NULL || base_w != list->w
        || base_h != list->h;
    Uint32 *p;
    int i;

    if (hd_stream(renderer, &base_tex, &base_w, &base_h, list->w, list->h,
                  SDL_BLENDMODE_NONE) == NULL)
        return NULL;
    if (fresh) {
        free(base_copy);
        base_copy = malloc(n);
        if (base_copy == NULL)
            return NULL;
    } else if (!memcmp(base_copy, list->base, n)
               && !memcmp(base_pal, palette, sizeof(base_pal)))
        return base_tex;

    if ((p = hd_pixels(n)) == NULL)
        return NULL;
    for (i = 0; i < n; ++i)
        p[i] = hd_argb(&palette[list->base[i]]);
    SDL_UpdateTexture(base_tex, NULL, p, list->w * sizeof(Uint32));
    memcpy(base_copy, list->base, n);
    memcpy(base_pal, palette, sizeof(base_pal));
    return base_tex;
}


/* layer 3: the screen, clear where it still shows the recorded map */
static SDL_Texture *
hd_over(SDL_Renderer *renderer, const DrawList *list, const Uint8 *screen,
        const SDL_Color *palette)
{
    int sw = list->screen_w, sh = list->screen_h;
    int mn = list->w * list->h;
    int fresh = over_tex == NULL || over_copy == NULL || over_w != sw
        || over_h != sh;
    Uint32 *p;
    int x, y;

    if (hd_stream(renderer, &over_tex, &over_w, &over_h, sw, sh,
                  SDL_BLENDMODE_BLEND) == NULL)
        return NULL;
    if (fresh) {
        free(over_copy);
        over_copy = malloc(sw * sh);
        if (over_copy == NULL)
            return NULL;
    }
    if (mn > over_mask_size) {
        free(over_mask);
        free(over_pic);
        over_mask = malloc(mn);
        over_pic = malloc(mn);
        over_mask_size = mn;
        if (over_mask == NULL || over_pic == NULL) {
            free(over_mask);
            free(over_pic);
            over_mask = over_pic = NULL;
            over_mask_size = 0;
            return NULL;
        }
        fresh = 1;
    }

    if (!fresh && over_x == list->x
        && over_y == list->y && over_mw == list->w && over_mh == list->h
        && !memcmp(over_copy, screen, sw * sh)
        && !memcmp(over_mask, list->mask, mn)
        && !memcmp(over_pic, list->picture, mn)
        && !memcmp(over_pal, palette, sizeof(over_pal)))
        return over_tex;

    if ((p = hd_pixels(sw * sh)) == NULL)
        return NULL;
    for (y = 0; y < sh; ++y) {
        const Uint8 *s = screen + y * sw;
        Uint32 *d = p + y * sw;
        int my = y - list->y;

        for (x = 0; x < sw; ++x)
            d[x] = hd_argb(&palette[s[x]]);

        if (my >= 0 && my < list->h) {
            const Uint8 *m = list->mask + my * list->w;
            const Uint8 *pic = list->picture + my * list->w;
            s += list->x;
            d += list->x;
            for (x = 0; x < list->w; ++x)
                if (!m[x] && s[x] == pic[x])
                    d[x] = 0;
        }
    }
    SDL_UpdateTexture(over_tex, NULL, p, sw * sizeof(Uint32));

    memcpy(over_copy, screen, sw * sh);
    memcpy(over_mask, list->mask, mn);
    memcpy(over_pic, list->picture, mn);
    memcpy(over_pal, palette, sizeof(over_pal));
    over_x = list->x;
    over_y = list->y;
    over_mw = list->w;
    over_mh = list->h;
    return over_tex;
}


/*
  frame
*/

int
hd_ready(int screen_w, int screen_h)
{
    const DrawList *list = drawlist_get();

    return list->valid && list->screen_w == screen_w
        && list->screen_h == screen_h && list->w > 0 && list->h > 0;
}


/* v game pixels, t/256 of the way, in target pixels (k per game pixel) */
static int
hd_part(int v, int k, int t)
{
    return v * k * t / 256;
}


void
hd_draw(SDL_Renderer *renderer, const Uint8 *screen,
        const SDL_Color *palette, int kx, int ky, int t256)
{
    const DrawList *list = drawlist_get();
    SDL_Texture *t;
    SDL_Rect map, dst;
    Uint8 mod;
    int i, ox, oy, clean, ground = 0;
    const DrawItem *live = NULL;    /* the last one drawn from a model */

    if (list->tileset != tiles_set)
        hd_index_tiles(list->tileset);
    if (!shapes_indexed)
        hd_index_shapes();

    map.x = list->x * kx;
    map.y = list->y * ky;
    map.w = list->w * kx;
    map.h = list->h * ky;

    /* an in-between frame: the view moved this far (the edge it uncovers
       keeps the recorded map) */
    if (t256 <= 0 || t256 >= 256)
        t256 = 0;
    ox = -hd_part(list->scroll_x, kx, t256);
    oy = -hd_part(list->scroll_y, ky, t256);

    /* 1. the map as the original draws it */
    if ((t = hd_base(renderer, list, palette)) != NULL) {
        SDL_RenderCopy(renderer, t, NULL, &map);
        if (ox || oy) {
            dst = map;
            dst.x += ox;
            dst.y += oy;
            SDL_RenderSetClipRect(renderer, &map);
            SDL_RenderCopy(renderer, t, NULL, &dst);
        }
    }

    /* 2. pack tiles and every shape, clipped to the map window */
    SDL_RenderSetClipRect(renderer, &map);
    mod = list->live_fade > 0 && list->live_fade < 100
        ? (Uint8)(list->live_fade * 255 / 100) : 255;
    ++cell_clock;
    water_shown = 0;
    if (!t256)
        hdload_frame();
    hd3d_set_fading(list->live_fade > 0 && list->live_fade < 100);
    hd3d_frame_begin(renderer, kx, ky);
    clean = hdprops_active(list->map_id);
    hdprops_frame(renderer, list, kx, ky, ox, oy, t256, mod);
    for (i = 0; i < list->n; ++i) {
        const DrawItem *item = &list->items[i];

        dst.x = (list->x + item->x) * kx + ox;
        dst.y = (list->y + item->y) * ky + oy;
        dst.w = item->w * kx;
        dst.h = item->h * ky;

        if (item->type == DRAWLIST_TILE) {
            /* map-cell art: the whole cell (16 tiles) as one quad, at
               its first tile drawn */
            if (item->map_x >= 0 && item->map_y >= 0
                && item->map_x < 4 * MAP_WIDTH
                && item->map_y < 4 * MAP_HEIGHT) {
                int cell = item->map_y / 4 * MAP_WIDTH + item->map_x / 4;

                if (cell_drawn[cell] == cell_clock)
                    continue;
                t = hd_cell(renderer, list->map_id, cell, item->largetile,
                            clean);
                if (t != NULL) {
                    SDL_Rect cr;

                    cr.x = dst.x - (item->map_x % 4) * item->w * kx;
                    cr.y = dst.y - (item->map_y % 4) * item->h * ky;
                    cr.w = 4 * dst.w;
                    cr.h = 4 * dst.h;
                    cell_drawn[cell] = cell_clock;
                    hd_draw_water(renderer, list->map_id, cell, &cr, mod);
                    SDL_SetTextureColorMod(t, mod, mod, mod);
                    SDL_RenderCopy(renderer, t, NULL, &cr);
                    continue;
                }
            }
            if (item->id < 0 || item->id >= MAP_TILE_NUM
                || !tile_files[item->id])
                continue;
            t = NULL;
            if (item->frame >= 0 && item->frame < list->ncycles) {
                const DrawCycle *c = &list->cycles[item->frame];
                int len = c->last - c->first + 1;
                int n = list->live_cycle_step % len;
                if (n < HD_TILE_FILES - 1)
                    t = hd_tile(renderer, item->id, n + 1);
            }
            if (t == NULL)
                t = hd_tile(renderer, item->id, 0);
            if (t == NULL)
                continue;
            /* night darkens the map colours, as the original's fade */
            SDL_SetTextureColorMod(t, mod, mod, mod);
            SDL_RenderCopy(renderer, t, NULL, &dst);
        } else {
            /* the fight screen's marks on the ground, under everyone */
            if (!ground) {
                overlay_draw(renderer, OVERLAY_GROUND, kx, ky);
                ground = 1;
            }
            /* props behind this character first */
            hdprops_draw_until(i);
            if (item->id < 0 || item->id >= HD_SHAPES || item->frame < 0
                || item->frame >= HD_FRAMES)
                continue;
            /* where it gets to, and how far into its walking frame */
            int walk = item->walk, ov;

            if (t256) {
                dst.x += hd_part(item->dx, kx, t256);
                dst.y += hd_part(item->dy, ky, t256);
                if (walk >= 0)
                    walk += item->walk_rate * t256 / 256;
                if (walk > 255)
                    walk = 255;
            }
            /* this character's model, its own art, the shared art, the
               original; an attack the model draws live shows its own
               weapon instead of the original overlay */
            if (hd_attack_overlay(list, i, 1, &ov))
                continue;
            hd3d_set_weapon(hd_attack_overlay(list, i, 0, &ov)
                            ? list->items[ov].id - item->frame : -1);
            if (hd3d_draw(renderer, item, &dst, walk)) {
                live = item;
                continue;
            }
            /* the Balrog's other half: his model is all of him */
            if (live != NULL && item->id == live->id + 6
                && item->character == live->character
                && item->frame == live->frame && item->anchor
                && live->anchor && item->anchor_x == live->anchor_x
                && item->anchor_y == live->anchor_y)
                continue;
            t = hd_char_shape(renderer, item->character, item->id,
                              item->frame, walk);
            if (t == NULL)
                t = hd_shape(renderer, item->id, item->frame);
            if (t == NULL)
                t = hd_fallback(renderer, item, palette);
            if (t != NULL)
                SDL_RenderCopy(renderer, t, NULL, &dst);
        }
    }
    hdprops_draw_until(list->n);
    SDL_RenderSetClipRect(renderer, NULL);
    if (!t256) {
        hd_cells_ahead(list, clean);
        hdprops_ahead(list);
        hd3d_ahead(list->ahead, list->nahead);
    }

    /* 3. everything else */
    if ((t = hd_over(renderer, list, screen, palette)) != NULL) {
        dst.x = dst.y = 0;
        dst.w = list->screen_w * kx;
        dst.h = list->screen_h * ky;
        SDL_RenderCopy(renderer, t, NULL, &dst);
    }
}


void
hd_flush(void)
{
    int i, f;

    hdload_flush();
    hd3d_flush();
    hdprops_flush();
    hd_free_tiles();
    tiles_set = -2;
    hd_free_cells();
    hd_free_water();
    for (i = 0; i < HD_MAP_IDS; ++i) {
        if (cell_dirs[i] != NULL) {
            free(cell_dirs[i]->files);
            free(cell_dirs[i]);
        }
        cell_dirs[i] = NULL;
    }
    memset(cell_indexed, 0, sizeof(cell_indexed));
    memset(cell_drawn, 0, sizeof(cell_drawn));
    for (i = 0; i < HD_SHAPES; ++i)
        for (f = 0; f < HD_FRAMES; ++f) {
            if (shape_tex[i][f])
                SDL_DestroyTexture(shape_tex[i][f]);
            shape_tex[i][f] = NULL;
            if (fallback[i][f].texture)
                SDL_DestroyTexture(fallback[i][f].texture);
            fallback[i][f].texture = NULL;
            fallback[i][f].pixels = NULL;
        }
    memset(shape_tried, 0, sizeof(shape_tried));
    for (i = 0; i < nchar_dirs; ++i) {
        for (f = 0; f < char_dirs[i].n; ++f)
            if (char_dirs[i].files[f].texture)
                SDL_DestroyTexture(char_dirs[i].files[f].texture);
        free(char_dirs[i].files);
    }
    free(char_dirs);
    char_dirs = NULL;
    nchar_dirs = 0;
    memset(char_dir_of, 0, sizeof(char_dir_of));
    shapes_indexed = 0;

    if (base_tex)
        SDL_DestroyTexture(base_tex);
    base_tex = NULL;
    free(base_copy);
    base_copy = NULL;
    if (over_tex)
        SDL_DestroyTexture(over_tex);
    over_tex = NULL;
    free(over_copy);
    over_copy = NULL;
    free(over_mask);
    free(over_pic);
    over_mask = over_pic = NULL;
    over_mask_size = 0;
    free(pixels);
    pixels = NULL;
    pixels_size = 0;
}
