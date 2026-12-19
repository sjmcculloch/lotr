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
    2. pack tiles over their tiles (darkened by the map fade), then every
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
  Any size; drawn scaled (smoothly) to the original's size on screen.
*/

#include "lotr.h"
#include "hd.h"
#include "drawlist.h"
#include "map.h"
#include "utils.h"
#include "stb_image.h"
#include <dirent.h>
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


/* list a character folder; the number of usable files */
static int
hd_index_character(const char *dir, int c)
{
    DIR *d;
    struct dirent *e;
    CharDir *cd;
    int a, b;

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
    while ((e = readdir(d)) != NULL)
        if (hd_parse_name(e->d_name, &a, &b) && a < HD_SHAPES && b >= 0
            && b < HD_FRAMES) {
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
            cd->files[cd->n].tried = 0;
            cd->files[cd->n].texture = NULL;
            cd->n++;
        }
    closedir(d);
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
    int w, h, n;

    data = stbi_load(path, &w, &h, &n, 4);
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


/* pack texture of a shape frame for character c, or NULL */
static SDL_Texture *
hd_char_shape(SDL_Renderer *renderer, int c, int id, int frame)
{
    char path[1200];
    CharDir *cd;
    int i;

    if (c < 0 || c >= HD_CHARACTERS || !char_dir_of[c])
        return NULL;
    cd = &char_dirs[char_dir_of[c] - 1];
    for (i = 0; i < cd->n; ++i)
        if (cd->files[i].shape == id && cd->files[i].frame == frame) {
            if (!cd->files[i].tried) {
                cd->files[i].tried = 1;
                snprintf(path, sizeof(path), "%s/shapes/%d/%d_%d.png",
                         lotr_hd_directory(), c, id, frame);
                cd->files[i].texture = hd_load(renderer, path);
            }
            return cd->files[i].texture;
        }
    return NULL;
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


void
hd_draw(SDL_Renderer *renderer, const Uint8 *screen,
        const SDL_Color *palette, int kx, int ky)
{
    const DrawList *list = drawlist_get();
    SDL_Texture *t;
    SDL_Rect map, dst;
    Uint8 mod;
    int i;

    if (list->tileset != tiles_set)
        hd_index_tiles(list->tileset);
    if (!shapes_indexed)
        hd_index_shapes();

    map.x = list->x * kx;
    map.y = list->y * ky;
    map.w = list->w * kx;
    map.h = list->h * ky;

    /* 1. the map as the original draws it */
    if ((t = hd_base(renderer, list, palette)) != NULL)
        SDL_RenderCopy(renderer, t, NULL, &map);

    /* 2. pack tiles and every shape, clipped to the map window */
    SDL_RenderSetClipRect(renderer, &map);
    mod = list->live_fade > 0 && list->live_fade < 100
        ? (Uint8)(list->live_fade * 255 / 100) : 255;
    for (i = 0; i < list->n; ++i) {
        const DrawItem *item = &list->items[i];

        dst.x = (list->x + item->x) * kx;
        dst.y = (list->y + item->y) * ky;
        dst.w = item->w * kx;
        dst.h = item->h * ky;

        if (item->type == DRAWLIST_TILE) {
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
            if (item->id < 0 || item->id >= HD_SHAPES || item->frame < 0
                || item->frame >= HD_FRAMES)
                continue;
            /* this character's own art, the shared art, the original */
            t = hd_char_shape(renderer, item->character, item->id,
                              item->frame);
            if (t == NULL)
                t = hd_shape(renderer, item->id, item->frame);
            if (t == NULL)
                t = hd_fallback(renderer, item, palette);
            if (t != NULL)
                SDL_RenderCopy(renderer, t, NULL, &dst);
        }
    }
    SDL_RenderSetClipRect(renderer, NULL);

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

    hd_free_tiles();
    tiles_set = -2;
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
