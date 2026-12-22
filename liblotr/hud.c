/****************************************************************************

    hud.c
    the round map, the journal and the options in the upper right


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


/* the simple menu bar: see hud.h */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "hud.h"

#include "fightui.h"
#include "game.h"
#include "graphics.h"
#include "lotr_sdl.h"
#include "map.h"
#include "overlay.h"
#include "stb_image.h"
#include "utils.h"

extern Uint8 *main_screen;      /* graphics.c */

/* sizes in game pixels across; HUD_TALL on the 4:3 picture, whose pixels
   are higher than wide */
#define HUD_EDGE    6.0f
#define HUD_RADIUS  26.0f       /* of the map without its rim */
#define HUD_RIM     2.0f
#define HUD_BUTTON  9.25f

#define ARGB(r, g, b) (0xff000000u | (Uint32) (r) << 16 | (Uint32) (g) << 8 \
                       | (Uint32) (b))

static HudRound rounds[HUD_PARTS];
static int images[HUD_PARTS];

/* the screen under it */
static Uint8 *under = NULL;
static int under_size = 0;
static PartyBarRect under_rect;


void
hud_place(const PartyBarRect *faces)
{
    float tall = lotr_aspect_43() ? 1.2f : 1;
    float r = HUD_RADIUS + HUD_RIM, k = (HUD_RADIUS + 4) * 0.7071f;
    float x = screen_width - HUD_EDGE - r - 2;
    float y = PARTY_BAR_EDGE * tall + r;
    int i;

    /* a long row of faces: below them */
    if (faces->w > 0 && faces->x + faces->w > x - r - 4)
        y += (faces->y + faces->h) * tall;

    rounds[HUD_MAP].cx = x;
    rounds[HUD_MAP].cy = y;
    rounds[HUD_MAP].rx = r;
    rounds[HUD_JOURNAL].cx = x - k;
    rounds[HUD_OPTIONS].cx = x + k;
    for (i = HUD_JOURNAL; i <= HUD_OPTIONS; ++i) {
        rounds[i].cy = y + k + 1;
        rounds[i].rx = HUD_BUTTON;
    }
    for (i = 0; i < HUD_PARTS; ++i) {
        rounds[i].cy /= tall;
        rounds[i].ry = rounds[i].rx / tall;
    }
}


void
hud_part(int part, PartyBarRect *r)
{
    const HudRound *o = &rounds[part];

    r->x = (int)(o->cx - o->rx);
    r->y = (int)(o->cy - o->ry);
    r->w = (int)(2 * o->rx + 1);
    r->h = (int)(2 * o->ry + 1);
}


int
hud_at(int x, int y)
{
    int i;

    for (i = HUD_PARTS - 1; i >= 0; --i) {
        float dx = (x + 0.5f - rounds[i].cx) / rounds[i].rx;
        float dy = (y + 0.5f - rounds[i].cy) / rounds[i].ry;
        if (rounds[i].rx > 0 && dx * dx + dy * dy <= 1)
            return i;
    }
    return -1;
}


void
hud_note_screen(void)
{
    PartyBarRect r;
    int j, bottom;

    /* out to the screen's edge, where the other screens have a chain */
    hud_part(HUD_MAP, &r);
    under_rect.x = r.x < 0 ? 0 : r.x;
    under_rect.y = r.y < 0 ? 0 : r.y;
    under_rect.w = screen_width - under_rect.x;
    hud_part(HUD_OPTIONS, &r);
    bottom = r.y + r.h < screen_height ? r.y + r.h : screen_height;
    under_rect.h = bottom - under_rect.y;

    if (under_rect.w * under_rect.h > under_size) {
        free(under);
        under_size = under_rect.w * under_rect.h;
        under = lotr_malloc(under_size);
    }
    for (j = 0; j < under_rect.h; ++j)
        memcpy(under + j * under_rect.w, main_screen
               + (under_rect.y + j) * screen_width + under_rect.x,
               under_rect.w);
}


static int
screen_same(void)
{
    int j;

    if (under == NULL || main_screen == NULL
        || under_rect.x + under_rect.w != screen_width)
        return 0;
    for (j = 0; j < under_rect.h; ++j)
        if (memcmp(under + j * under_rect.w, main_screen
                   + (under_rect.y + j) * screen_width + under_rect.x,
                   under_rect.w))
            return 0;
    return 1;
}



/*
  the whole map small, WHOLE x WHOLE and each level half the one before:
  the original's tiles, with HD the pack's hd/maps/<map>/whole.png over
  them (where it is clear, as on water, they show)
*/

#define WHOLE  2048             /* 4 map pixels a pixel */
#define LEVELS 7
#define MAP_PIXELS (MAP_WIDTH * 128)

static Uint32 *whole[LEVELS];
static int whole_map = -1, whole_hd = 0;

static void
whole_free(void)
{
    int i;

    for (i = 0; i < LEVELS; ++i) {
        free(whole[i]);
        whole[i] = NULL;
    }
    whole_map = -1;
}


static void
whole_paint_hd(int map)
{
    char path[1024];
    struct stat st;
    unsigned char *data;
    int w, h, n, i, k;

    snprintf(path, sizeof(path), "%s/maps/%d/whole.png", lotr_hd_directory(),
             map);
    if (stat(path, &st) != 0)
        return;
    data = stbi_load(path, &w, &h, &n, 4);
    if (data == NULL || w != WHOLE || h != WHOLE) {
        fprintf(stderr, "lotr: hd: %s: not a %dx%d picture\n", path, WHOLE,
                WHOLE);
        stbi_image_free(data);
        return;
    }
    for (i = 0; i < WHOLE * WHOLE; ++i) {
        const unsigned char *p = data + 4 * i;
        Uint32 o = whole[0][i], c = 0xff000000u;

        for (k = 0; k < 3; ++k) {
            int s = 16 - 8 * k;
            c |= (Uint32) ((p[k] * p[3] + (int)(o >> s & 0xff)
                            * (255 - p[3])) / 255) << s;
        }
        whole[0][i] = c;
    }
    stbi_image_free(data);
}


static void
whole_make(void)
{
    int map = map_get_id(), l, x, y;

    if (whole[0] != NULL && whole_map == map && whole_hd == lotr_hd())
        return;
    whole_free();
    whole[0] = lotr_malloc(WHOLE * WHOLE * sizeof(Uint32));
    map_render_whole(whole[0], WHOLE);
    if (lotr_hd())
        whole_paint_hd(map);
    for (l = 1; l < LEVELS; ++l) {
        int n = WHOLE >> l;
        const Uint32 *s = whole[l - 1];

        whole[l] = lotr_malloc(n * n * sizeof(Uint32));
        for (y = 0; y < n; ++y)
            for (x = 0; x < n; ++x) {
                const Uint32 *p = s + 2 * y * 2 * n + 2 * x;
                /* four at once: the parts can't carry into each other */
                Uint32 a = ((p[0] >> 2) & 0x3f3f3f) + ((p[1] >> 2) & 0x3f3f3f)
                    + ((p[2 * n] >> 2) & 0x3f3f3f)
                    + ((p[2 * n + 1] >> 2) & 0x3f3f3f);
                whole[l][y * n + x] = 0xff000000u | a;
            }
    }
    whole_map = map;
    whole_hd = lotr_hd();
}


/* the colour at map pixel x, y of level l, between its pixels */
static void
whole_at(int l, float x, float y, float rgb[3])
{
    int n = WHOLE >> l, ix, iy, i, j, k;
    float s = (float)n / MAP_PIXELS, fx, fy;

    x = x * s - 0.5f;
    y = y * s - 0.5f;
    ix = (int)floorf(x);
    iy = (int)floorf(y);
    fx = x - ix;
    fy = y - iy;
    rgb[0] = rgb[1] = rgb[2] = 0;
    for (j = 0; j < 2; ++j)
        for (i = 0; i < 2; ++i) {
            int px = ix + i, py = iy + j;
            float f = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            Uint32 c;

            px = px < 0 ? 0 : px >= n ? n - 1 : px;
            py = py < 0 ? 0 : py >= n ? n - 1 : py;
            c = whole[l][py * n + px];
            for (k = 0; k < 3; ++k)
                rgb[k] += f * (c >> (16 - 8 * k) & 0xff);
        }
}


/* how well the party knows map pixel x, y: 0 to 1, soft at the borders of
   the large tiles explored */
static float
known_at(int map, float x, float y)
{
    float a = x / 128 - 0.5f, b = y / 128 - 0.5f, v = 0;
    int ix = (int)floorf(a), iy = (int)floorf(b), i, j;

    a -= ix;
    b -= iy;
    for (j = 0; j < 2; ++j)
        for (i = 0; i < 2; ++i)
            if (map_is_explored(map, ix + i, iy + j))
                v += (i ? a : 1 - a) * (j ? b : 1 - b);
    v = (v - 0.25f) * 2;
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    return v * v * (3 - 2 * v);
}



/*
  the round map: near the party a map pixel is large, toward the rim they
  crowd together, as in a fish's eye
*/

#define EYE 320                 /* pixels across, rim too */

typedef struct {
    float dx, dy;               /* map pixels from the party */
    float shade, glint, alpha;
    int level;                  /* -1: the rim or outside, colour rim */
    float rim[3];
} Lens;

static Lens *lens = NULL;
static int eye_map = -1, eye_x, eye_y, eye_hd;
static Uint32 eye_known;

/* 1 inside, 0 outside, between on the edge */
static float
inside(float r, float edge)
{
    float a = edge - r + 0.5f;

    return a < 0 ? 0 : a > 1 ? 1 : a;
}

static float
lens_way(float d)
{
    return 228.8f * d + 621.2f * powf(d, 3.2f);
}

static void
lens_make(void)
{
    const float unit = EYE / 2.0f / (HUD_RADIUS + HUD_RIM);
    const float r = HUD_RADIUS * unit;
    int x, y, k;

    lens = lotr_malloc(EYE * EYE * sizeof(Lens));
    for (y = 0; y < EYE; ++y)
        for (x = 0; x < EYE; ++x) {
            static const float dark[3] = { 18, 10, 6 };
            static const float brown[3] = { 120, 80, 44 };
            Lens *l = &lens[y * EYE + x];
            float dx = x + 0.5f - EYE / 2, dy = y + 0.5f - EYE / 2;
            float away = sqrtf(dx * dx + dy * dy), d = away / r, m, step;
            float gx = (dx / r + 0.35f) / 0.45f, gy = (dy / r + 0.45f) / 0.28f;

            memset(l, 0, sizeof(*l));
            l->alpha = inside(away, EYE / 2 - 1);
            m = inside(away, EYE / 2 - 1 - 0.75f * unit);
            for (k = 0; k < 3; ++k)
                l->rim[k] = dark[k] + (brown[k] - dark[k]) * m;
            /* a thin dark line between rim and map */
            m = inside(away, r + 0.4f * unit);
            for (k = 0; k < 3; ++k)
                l->rim[k] += (dark[k] - l->rim[k]) * m;
            if (d >= 1) {
                l->level = -1;
                continue;
            }
            m = lens_way(d);
            l->dx = away > 0 ? dx / away * m : 0;
            l->dy = away > 0 ? dy / away * m : 0;
            /* map pixels a pixel of the picture spans here */
            step = (lens_way(d + 1 / r) - m) * 0.8f;
            for (l->level = 0; l->level < LEVELS - 1
                 && step > 4 * 1.5f * (1 << l->level); ++l->level) ;
            l->shade = 1.12f - 0.45f * d * d * d;
            l->glint = 0.14f * expf(-gx * gx - gy * gy);
        }
}


static void
eye_draw(int px, int py, Uint32 *out)
{
    static const float unknown[3] = { 92, 68, 44 };
    static const float gold[3] = { 250, 200, 60 };
    int map = map_get_id(), i, k;

    for (i = 0; i < EYE * EYE; ++i) {
        const Lens *l = &lens[i];
        float rgb[3], away;

        if (l->alpha <= 0) {
            out[i] = 0;
            continue;
        }
        if (l->level < 0) {
            for (k = 0; k < 3; ++k)
                rgb[k] = l->rim[k];
        } else {
            float x = px + l->dx, y = py + l->dy;
            float known = x < 0 || y < 0 || x >= MAP_PIXELS
                || y >= MAP_PIXELS ? 0 : known_at(map, x, y);

            if (known > 0)
                whole_at(l->level, x, y, rgb);
            else
                rgb[0] = rgb[1] = rgb[2] = 0;
            for (k = 0; k < 3; ++k) {
                rgb[k] = (unknown[k] + (rgb[k] - unknown[k]) * known)
                    * l->shade;
                rgb[k] += (255 - rgb[k]) * l->glint;
            }
        }
        /* the party */
        away = hypotf(i % EYE + 0.5f - EYE / 2, i / EYE + 0.5f - EYE / 2);
        if (away < 16) {
            float a = inside(away, 14), b = inside(away, 10);
            for (k = 0; k < 3; ++k) {
                rgb[k] += ((k == 0 ? 16 : k == 1 ? 8 : 4) - rgb[k]) * a;
                rgb[k] += (gold[k] - rgb[k]) * b;
            }
        }
        for (k = 0; k < 3; ++k)
            rgb[k] = rgb[k] < 0 ? 0 : rgb[k] > 255 ? 255 : rgb[k];
        out[i] = (ARGB((int)rgb[0], (int)rgb[1], (int)rgb[2]) & 0xffffff)
            | (Uint32) (l->alpha * 255) << 24;
    }
}


static void
eye_make(void)
{
    Character *leader = game_get_leader();
    Uint32 *p, known = 0;
    int map = map_get_id(), x, y, cx, cy;

    /* character coordinates are half map pixels, the feet a little on */
    x = leader->x * 2 + 12;
    y = leader->y * 2 + 12;
    /* what is explored within its reach */
    for (cy = (y - 850) / 128; cy <= (y + 850) / 128; ++cy)
        for (cx = (x - 850) / 128; cx <= (x + 850) / 128; ++cx)
            known = known * 31 + map_is_explored(map, cx, cy);

    if (images[HUD_MAP] != 0 && eye_map == map && eye_x == x && eye_y == y
        && eye_hd == lotr_hd() && eye_known == known)
        return;
    eye_map = map;
    eye_x = x;
    eye_y = y;
    eye_hd = lotr_hd();
    eye_known = known;

    whole_make();
    if (lens == NULL)
        lens_make();
    p = lotr_malloc(EYE * EYE * sizeof(Uint32));
    eye_draw(x, y, p);
    overlay_image_free(images[HUD_MAP]);
    images[HUD_MAP] = overlay_image_new(EYE, EYE, p, 1);
    free(p);
}



/*
  the two round buttons
*/

#define BUTTON 148              /* pixels across */
#define COG    17

/* a cog wheel, in the browns of the scrolls */
static void
cog_make(Uint32 *art)
{
    static const Uint32 light = ARGB(214, 170, 110), mid = ARGB(184, 136, 82),
        shade = ARGB(150, 104, 60), line = ARGB(16, 8, 4);
    int x, y;

    memset(art, 0, COG * COG * sizeof(Uint32));
    for (y = 0; y < COG; ++y)
        for (x = 0; x < COG; ++x) {
            int dx = x - COG / 2, dy = y - COG / 2;
            float r = hypotf(dx, dy);
            float t = fmodf(atan2f(dy, dx) * 57.29578f + 382.5f, 45);

            if (r >= 2.2f && (r <= 5.9f || (r <= 8.2f && t > 11 && t < 34)))
                art[y * COG + x] = dx + dy < -3 ? light : dx + dy > 4
                    ? shade : mid;
        }
    for (y = 0; y < COG; ++y)
        for (x = 0; x < COG; ++x) {
            Uint32 *p = &art[y * COG + x];
#define TAKEN(v) (art[v] != 0 && art[v] != line)
            if (*p == 0 && ((x > 0 && TAKEN(y * COG + x - 1))
                            || (x < COG - 1 && TAKEN(y * COG + x + 1))
                            || (y > 0 && TAKEN((y - 1) * COG + x))
                            || (y < COG - 1 && TAKEN((y + 1) * COG + x))))
                *p = line;
#undef TAKEN
        }
}


/* art, w x h, each pixel kx x ky, on a round plate of colour plate */
static int
button_make(const Uint32 *art, int w, int h, float kx, float ky,
            const float plate[3])
{
    static const float dark[3] = { 18, 10, 6 }, brown[3] = { 120, 80, 44 };
    const float c = BUTTON / 2.0f;
    Uint32 *p = lotr_malloc(BUTTON * BUTTON * sizeof(Uint32));
    int x, y, k, id;

    for (y = 0; y < BUTTON; ++y)
        for (x = 0; x < BUTTON; ++x) {
            float dx = x + 0.5f - c, dy = y + 0.5f - c, r = hypotf(dx, dy);
            float a = inside(r, c - 1), b = inside(r, c - 6);
            float in = inside(r, c - 14), rgb[3];
            int ax = (int)floorf(dx / kx + w / 2.0f);
            int ay = (int)floorf(dy / ky + h / 2.0f);
            Uint32 v = ax >= 0 && ay >= 0 && ax < w && ay < h
                ? art[ay * w + ax] : 0;

            for (k = 0; k < 3; ++k) {
                float t = v ? (float)(v >> (16 - 8 * k) & 0xff) : plate[k];
                rgb[k] = dark[k] + (brown[k] - dark[k]) * b;
                rgb[k] += (t - rgb[k]) * in;
            }
            p[y * BUTTON + x] = (ARGB((int)rgb[0], (int)rgb[1], (int)rgb[2])
                                 & 0xffffff) | (Uint32) (a * 255) << 24;
        }
    id = overlay_image_new(BUTTON, BUTTON, p, 1);
    free(p);
    return id;
}


static void
buttons_make(void)
{
    static const float black[3] = { 0, 0, 0 }, wood[3] = { 58, 34, 20 };
    Uint32 cog[COG * COG], scroll[FIGHT_UI_PICTURE_W * FIGHT_UI_PICTURE_H];

    if (images[HUD_JOURNAL] == 0) {
        fight_ui_menu_picture(PARTY_ICON_VIEW, scroll);
        images[HUD_JOURNAL] = button_make(scroll, FIGHT_UI_PICTURE_W,
                                          FIGHT_UI_PICTURE_H, 4, 4.8f, black);
    }
    if (images[HUD_OPTIONS] == 0) {
        cog_make(cog);
        images[HUD_OPTIONS] = button_make(cog, COG, COG, 6, 6, wood);
    }
}


void
hud_draw(int steady)
{
    int i;

    if (game_get_leader() == NULL || under == NULL
        || (!steady && !screen_same()))
        return;
    eye_make();
    buttons_make();
    for (i = 0; i < HUD_PARTS; ++i) {
        const HudRound *o = &rounds[i];
        overlay_picture(OVERLAY_TOP, images[i], 0, 0, 0, 0, o->cx - o->rx,
                        o->cy - o->ry, 2 * o->rx, 2 * o->ry, 0xffffffff);
    }
}


void
hud_flush(void)
{
    int i;

    for (i = 0; i < HUD_PARTS; ++i) {
        overlay_image_free(images[i]);
        images[i] = 0;
    }
    whole_free();
    free(lens);
    lens = NULL;
    free(under);
    under = NULL;
    under_size = 0;
}
