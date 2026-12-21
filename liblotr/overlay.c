/****************************************************************************

    overlay.c
    pictures, rectangles and text shown over (or under) the game's picture
    at the window's own resolution


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

#include "lotr.h"
#include "overlay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IMAGES_MAX 256
#define LEVELS     4            /* each half the size of the one before */

typedef struct {
    int w, h;                   /* as given; 0: free */
    int k;                      /* enlarged by this */
    Uint32 *argb;               /* w * k x h * k */
    SDL_Texture *levels[LEVELS];
    int failed;
} Image;

typedef struct {
    int image;                  /* 0: a rectangle */
    float sx, sy, sw, sh;
    float x, y, w, h;
    Uint32 argb;
} Item;

static Image images[IMAGES_MAX];
static Item *items[OVERLAY_LAYERS];
static int items_n[OVERLAY_LAYERS], items_max[OVERLAY_LAYERS];


int
overlay_image_new(int w, int h, const Uint32 *argb, int prescale)
{
    Image *im;
    int id, x, y, k = prescale > 1 ? prescale : 1;

    if (w <= 0 || h <= 0)
        return 0;
    for (id = 1; id < IMAGES_MAX; ++id)
        if (images[id].w == 0)
            break;
    if (id == IMAGES_MAX)
        return 0;
    im = &images[id];
    memset(im, 0, sizeof(*im));
    im->argb = malloc((size_t)w * k * h * k * sizeof(Uint32));
    if (im->argb == NULL)
        return 0;
    for (y = 0; y < h * k; ++y)
        for (x = 0; x < w * k; ++x)
            im->argb[(size_t)y * w * k + x] = argb[y / k * w + x / k];
    im->w = w;
    im->h = h;
    im->k = k;
    return id;
}


static void
image_free_textures(Image *im)
{
    int i;

    for (i = 0; i < LEVELS; ++i)
        if (im->levels[i] != NULL) {
            SDL_DestroyTexture(im->levels[i]);
            im->levels[i] = NULL;
        }
    im->failed = 0;
}


void
overlay_image_free(int id)
{
    int l, i;

    if (id <= 0 || id >= IMAGES_MAX || images[id].w == 0)
        return;
    /* nothing listed may still show it */
    for (l = 0; l < OVERLAY_LAYERS; ++l)
        for (i = 0; i < items_n[l]; ++i)
            if (items[l][i].image == id) {
                items[l][i].image = 0;
                items[l][i].argb = 0;
            }
    image_free_textures(&images[id]);
    free(images[id].argb);
    memset(&images[id], 0, sizeof(images[id]));
}


void
overlay_clear(void)
{
    int l;

    for (l = 0; l < OVERLAY_LAYERS; ++l)
        items_n[l] = 0;
}


static Item *
item_new(int layer)
{
    if (items_n[layer] == items_max[layer]) {
        int max = items_max[layer] ? 2 * items_max[layer] : 256;
        Item *p = realloc(items[layer], max * sizeof(Item));

        if (p == NULL)
            return NULL;
        items[layer] = p;
        items_max[layer] = max;
    }
    return &items[layer][items_n[layer]++];
}


void
overlay_rect(int layer, float x, float y, float w, float h, Uint32 argb)
{
    Item *it;

    if (w <= 0 || h <= 0 || (it = item_new(layer)) == NULL)
        return;
    memset(it, 0, sizeof(*it));
    it->x = x;
    it->y = y;
    it->w = w;
    it->h = h;
    it->argb = argb;
}


void
overlay_picture(int layer, int id, float sx, float sy, float sw, float sh,
                float x, float y, float w, float h, Uint32 argb)
{
    Item *it;

    if (id <= 0 || id >= IMAGES_MAX || images[id].w == 0 || w <= 0 || h <= 0
        || (it = item_new(layer)) == NULL)
        return;
    it->image = id;
    it->sx = sw > 0 ? sx : 0;
    it->sy = sw > 0 ? sy : 0;
    it->sw = sw > 0 ? sw : images[id].w;
    it->sh = sw > 0 ? sh : images[id].h;
    it->x = x;
    it->y = y;
    it->w = w;
    it->h = h;
    it->argb = argb;
}


int
overlay_count(int layer)
{
    return items_n[layer];
}


/* half the size: each pixel the average of four, weighted by alpha */
static Uint32 *
image_halve(const Uint32 *src, int w, int h)
{
    int x, y, i, nw = w / 2, nh = h / 2;
    Uint32 *dst = malloc((size_t)nw * nh * sizeof(Uint32));

    if (dst == NULL)
        return NULL;
    for (y = 0; y < nh; ++y)
        for (x = 0; x < nw; ++x) {
            const Uint32 *p = src + (size_t)2 * y * w + 2 * x;
            Uint32 c[4] = { p[0], p[1], p[w], p[w + 1] };
            unsigned a = 0, r = 0, g = 0, b = 0;

            for (i = 0; i < 4; ++i) {
                unsigned t = c[i] >> 24;
                a += t;
                r += t * ((c[i] >> 16) & 0xff);
                g += t * ((c[i] >> 8) & 0xff);
                b += t * (c[i] & 0xff);
            }
            if (a == 0)
                dst[(size_t)y * nw + x] = src[(size_t)2 * y * w + 2 * x]
                    & 0xffffff;
            else
                dst[(size_t)y * nw + x] = (a + 2) / 4 << 24
                    | (r + a / 2) / a << 16 | (g + a / 2) / a << 8
                    | (b + a / 2) / a;
        }
    return dst;
}


/* the texture of a level, made when first shown; *w, *h its size */
static SDL_Texture *
image_texture(SDL_Renderer *renderer, Image *im, int level, int *w, int *h)
{
    Uint32 *p = im->argb, *q;
    int i;
    SDL_Texture *t;

    *w = im->w * im->k;
    *h = im->h * im->k;
    for (i = 0; i < level; ++i) {
        *w /= 2;
        *h /= 2;
    }
    if (im->levels[level] != NULL || im->failed)
        return im->levels[level];

    *w = im->w * im->k;
    *h = im->h * im->k;
    for (i = 0; i < level; ++i) {
        q = image_halve(p, *w, *h);
        if (p != im->argb)
            free(p);
        if (q == NULL)
            return NULL;
        p = q;
        *w /= 2;
        *h /= 2;
    }
    t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_STATIC, *w, *h);
    if (t != NULL) {
        SDL_UpdateTexture(t, NULL, p, *w * sizeof(Uint32));
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    } else {
        /* said once, not tried again every frame */
        fprintf(stderr, "lotr: overlay: no %dx%d picture: %s\n", *w, *h,
                SDL_GetError());
        im->failed = 1;
    }
    if (p != im->argb)
        free(p);
    im->levels[level] = t;
    return t;
}


void
overlay_draw(SDL_Renderer *renderer, int layer, float kx, float ky)
{
    float scale_x, scale_y;
    SDL_BlendMode blend;
    int i;

    if (items_n[layer] == 0)
        return;
    SDL_RenderGetScale(renderer, &scale_x, &scale_y);
    SDL_GetRenderDrawBlendMode(renderer, &blend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    for (i = 0; i < items_n[layer]; ++i) {
        const Item *it = &items[layer][i];
        SDL_FRect dst;
        SDL_Rect src;
        SDL_Texture *t;
        Image *im;
        float ratio;
        int level = 0, w, h;

        dst.x = it->x * kx;
        dst.y = it->y * ky;
        dst.w = it->w * kx;
        dst.h = it->h * ky;
        if (it->image == 0) {
            SDL_SetRenderDrawColor(renderer, (it->argb >> 16) & 0xff,
                                   (it->argb >> 8) & 0xff, it->argb & 0xff,
                                   it->argb >> 24);
            SDL_RenderFillRectF(renderer, &dst);
            continue;
        }

        /* the size nearest to what is shown, not below it by much */
        im = &images[it->image];
        ratio = it->sw * im->k / (dst.w * scale_x);
        while (ratio > 1.7f && level < LEVELS - 1
               && im->w * im->k >> (level + 1) >= 8
               && im->h * im->k >> (level + 1) >= 8) {
            ratio /= 2;
            ++level;
        }
        t = image_texture(renderer, im, level, &w, &h);
        if (t == NULL)
            continue;
        src.x = (int)(it->sx * w / im->w + 0.5f);
        src.y = (int)(it->sy * h / im->h + 0.5f);
        src.w = (int)(it->sw * w / im->w + 0.5f);
        src.h = (int)(it->sh * h / im->h + 0.5f);
        SDL_SetTextureColorMod(t, (it->argb >> 16) & 0xff,
                               (it->argb >> 8) & 0xff, it->argb & 0xff);
        SDL_SetTextureAlphaMod(t, it->argb >> 24);
        SDL_RenderCopyF(renderer, t, &src, &dst);
    }

    SDL_SetRenderDrawBlendMode(renderer, blend);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
}


void
overlay_close(void)
{
    int i;

    overlay_clear();
    for (i = 1; i < IMAGES_MAX; ++i)
        image_free_textures(&images[i]);
}
