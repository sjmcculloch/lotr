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
#include "parchment.h"
#include "stb_image.h"
#include "utils.h"

extern Uint8 *main_screen;      /* graphics.c */

/* sizes in game pixels across; HUD_TALL on the 4:3 picture, whose pixels
   are higher than wide */
#define HUD_EDGE    6.0f
#define HUD_RADIUS  26.0f       /* of the map without its rim */
#define HUD_RIM     2.0f
#define HUD_BUTTON  9.25f
#define HUD_SCALE   16.0f       /* map pixels a game pixel shows */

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
    /* the + at its upper right: the map opens */
    rounds[HUD_PLUS].cx = x + k;
    rounds[HUD_PLUS].cy = y - k + 1;
    rounds[HUD_PLUS].rx = HUD_BUTTON;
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
    hud_part(HUD_JOURNAL, &r);
    under_rect.x = r.x;
    hud_part(HUD_MAP, &r);
    under_rect.x = r.x < under_rect.x ? r.x : under_rect.x;
    under_rect.y = r.y;
    hud_part(HUD_PLUS, &r);
    under_rect.y = r.y < under_rect.y ? r.y : under_rect.y;
    under_rect.x = under_rect.x < 0 ? 0 : under_rect.x;
    under_rect.y = under_rect.y < 0 ? 0 : under_rect.y;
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
  the whole map small, WHOLE x WHOLE:
  the original's tiles, with HD the pack's hd/maps/<map>/whole.png over
  them (where it is clear, as on water, they show)
*/

#define WHOLE  2048             /* 4 map pixels a pixel */
#define MAP_PIXELS (MAP_WIDTH * 128)

static Uint32 *whole = NULL;
static int whole_map = -1, whole_hd = 0;

static void
whole_free(void)
{
    free(whole);
    whole = NULL;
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
        Uint32 o = whole[i], c = 0xff000000u;

        for (k = 0; k < 3; ++k) {
            int s = 16 - 8 * k;
            c |= (Uint32) ((p[k] * p[3] + (int)(o >> s & 0xff)
                            * (255 - p[3])) / 255) << s;
        }
        whole[i] = c;
    }
    stbi_image_free(data);
}


static void
whole_make(void)
{
    int map = map_get_id();

    if (whole != NULL && whole_map == map && whole_hd == lotr_hd())
        return;
    whole_free();
    whole = lotr_malloc(WHOLE * WHOLE * sizeof(Uint32));
    map_render_whole(whole, WHOLE);
    if (lotr_hd())
        whole_paint_hd(map);
    whole_map = map;
    whole_hd = lotr_hd();
}


/* the colour at map pixel x, y, between the pixels of the whole map's
   picture (n x n) */
static void
whole_at(const Uint32 *picture, int n, float x, float y, float rgb[3])
{
    int ix, iy, i, j, k;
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
            c = picture[py * n + px];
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
  the round map: the party in the middle, everything to one scale
*/

#define EYE 320                 /* pixels across, rim too */
#define EYE_REACH ((int) ((HUD_RADIUS + HUD_RIM) * HUD_SCALE) + 128)

typedef struct {
    float dx, dy;               /* map pixels from the party */
    float alpha;
    int rimmed;                 /* the rim or outside, colour rim */
    float rim[3];
} Lens;

static Lens *lens = NULL;
static int eye_map = -1, eye_x, eye_y, eye_hd;
static Uint32 eye_known;
static int eye_fog;             /* in the mist it shows only the party */

/* 1 inside, 0 outside, between on the edge */
static float
inside(float r, float edge)
{
    float a = edge - r + 0.5f;

    return a < 0 ? 0 : a > 1 ? 1 : a;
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
            float away = sqrtf(dx * dx + dy * dy), m;

            memset(l, 0, sizeof(*l));
            l->alpha = inside(away, EYE / 2 - 1);
            m = inside(away, EYE / 2 - 1 - 0.75f * unit);
            for (k = 0; k < 3; ++k)
                l->rim[k] = dark[k] + (brown[k] - dark[k]) * m;
            /* a thin dark line between rim and map */
            m = inside(away, r + 0.4f * unit);
            for (k = 0; k < 3; ++k)
                l->rim[k] += (dark[k] - l->rim[k]) * m;
            l->rimmed = away >= r;
            l->dx = dx / unit * HUD_SCALE;
            l->dy = dy / unit * HUD_SCALE;
        }
}


static const float unknown[3] = { 92, 68, 44 };

/* the party's dot, away from its middle, unit pixels a game pixel */
static void
dot_draw(float rgb[3], float away, float unit)
{
    static const float dark[3] = { 16, 8, 4 }, gold[3] = { 250, 200, 60 };
    float a = inside(away, 2.45f * unit), b = inside(away, 1.75f * unit);
    int k;

    for (k = 0; k < 3; ++k) {
        rgb[k] += (dark[k] - rgb[k]) * a;
        rgb[k] += (gold[k] - rgb[k]) * b;
    }
}


/* somebody the party knows: smaller and paler. In p, w x h pixels, at x, y
   of it; step map pixels a pixel; the party's dot, at gx, gy, stays on top */
static void
people_draw(Uint32 *p, int w, int h, float x, float y, float unit,
            float gx, float gy)
{
    static const float dark[3] = { 16, 8, 4 }, pale[3] = { 244, 234, 206 };
    int i, j, k, reach = (int) (2 * unit) + 1;

    for (j = (int) y - reach; j <= (int) y + reach; ++j)
        for (i = (int) x - reach; i <= (int) x + reach; ++i) {
            float rgb[3], away, a, b;
            Uint32 c;

            if (i < 0 || j < 0 || i >= w || j >= h
                || hypotf(i + 0.5f - gx, j + 0.5f - gy) < 2.45f * unit)
                continue;
            away = hypotf(i + 0.5f - x, j + 0.5f - y);
            a = inside(away, 1.7f * unit);
            b = inside(away, 1.1f * unit);
            c = p[j * w + i];
            for (k = 0; k < 3; ++k) {
                rgb[k] = c >> (16 - 8 * k) & 0xff;
                rgb[k] += (dark[k] - rgb[k]) * a;
                rgb[k] += (pale[k] - rgb[k]) * b;
            }
            p[j * w + i] = (c & 0xff000000u)
                | (ARGB((int)rgb[0], (int)rgb[1], (int)rgb[2]) & 0xffffff);
        }
}

#define PEOPLE 256
static int people[PEOPLE][3];


static void
eye_draw(int px, int py, Uint32 *out)
{
    const float unit = EYE / 2.0f / (HUD_RADIUS + HUD_RIM);
    int map = map_get_id(), i, k;

    for (i = 0; i < EYE * EYE; ++i) {
        const Lens *l = &lens[i];
        float rgb[3], away;

        if (l->alpha <= 0) {
            out[i] = 0;
            continue;
        }
        if (l->rimmed) {
            for (k = 0; k < 3; ++k)
                rgb[k] = l->rim[k];
        } else {
            float x = px + l->dx, y = py + l->dy;
            float known = eye_fog || x < 0 || y < 0 || x >= MAP_PIXELS
                || y >= MAP_PIXELS ? 0 : known_at(map, x, y);

            if (known > 0)
                whole_at(whole, WHOLE, x, y, rgb);
            else
                rgb[0] = rgb[1] = rgb[2] = 0;
            for (k = 0; k < 3; ++k)
                rgb[k] = unknown[k] + (rgb[k] - unknown[k]) * known;
        }
        /* the party */
        away = hypotf(i % EYE + 0.5f - EYE / 2, i / EYE + 0.5f - EYE / 2);
        dot_draw(rgb, away, unit);
        for (k = 0; k < 3; ++k)
            rgb[k] = rgb[k] < 0 ? 0 : rgb[k] > 255 ? 255 : rgb[k];
        out[i] = (ARGB((int)rgb[0], (int)rgb[1], (int)rgb[2]) & 0xffffff)
            | (Uint32) (l->alpha * 255) << 24;
    }

    /* those whose dot is wholly on it */
    for (k = eye_fog ? -1 : map_people(people, PEOPLE) - 1; k >= 0; --k) {
        float x = (people[k][0] - px) / HUD_SCALE;
        float y = (people[k][1] - py) / HUD_SCALE;

        if (hypotf(x, y) < HUD_RADIUS - 1.7f)
            people_draw(out, EYE, EYE, EYE / 2 + x * unit, EYE / 2 + y * unit,
                        unit, EYE / 2, EYE / 2);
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
    for (cy = (y - EYE_REACH) / 128; cy <= (y + EYE_REACH) / 128; ++cy)
        for (cx = (x - EYE_REACH) / 128; cx <= (x + EYE_REACH) / 128; ++cx)
            known = known * 31 + map_is_explored(map, cx, cy);
    /* and who */
    for (cx = map_people(people, PEOPLE) - 1; cx >= 0; --cx)
        if (abs(people[cx][0] - x) < EYE_REACH
            && abs(people[cx][1] - y) < EYE_REACH)
            known = known * 31 + people[cx][0] * 8192 + people[cx][1];

    if (images[HUD_MAP] != 0 && eye_map == map && eye_x == x && eye_y == y
        && eye_hd == lotr_hd() && eye_known == known
        && eye_fog == map_in_fog())
        return;
    eye_map = map;
    eye_x = x;
    eye_y = y;
    eye_hd = lotr_hd();
    eye_known = known;
    eye_fog = map_in_fog();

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
  the round buttons
*/

#define BUTTON 148              /* pixels across */
#define COG    17
#define PLUS   15

/* the browns of the scrolls */
static const Uint32 light = ARGB(214, 170, 110), mid = ARGB(184, 136, 82),
    shade = ARGB(150, 104, 60), line = ARGB(16, 8, 4);

/* a dark line round what art, n x n, has so far */
static void
art_outline(Uint32 *art, int n)
{
    int x, y;

#define TAKEN(v) (art[v] != 0 && art[v] != line)
    for (y = 0; y < n; ++y)
        for (x = 0; x < n; ++x)
            if (art[y * n + x] == 0
                && ((x > 0 && TAKEN(y * n + x - 1))
                    || (x < n - 1 && TAKEN(y * n + x + 1))
                    || (y > 0 && TAKEN((y - 1) * n + x))
                    || (y < n - 1 && TAKEN((y + 1) * n + x))))
                art[y * n + x] = line;
#undef TAKEN
}

/* a cog wheel */
static void
cog_make(Uint32 *art)
{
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
    art_outline(art, COG);
}

/* a plus, or a minus */
static void
plus_make(Uint32 *art, int minus)
{
    const int c = PLUS / 2, reach = 6;
    int x, y;

    memset(art, 0, PLUS * PLUS * sizeof(Uint32));
    for (y = 0; y < PLUS; ++y)
        for (x = 0; x < PLUS; ++x) {
            int dx = abs(x - c), dy = abs(y - c);

            if (dy <= 1 && dx <= reach)
                art[y * PLUS + x] = y < c && (minus || dx > 1) ? light
                    : y > c && (minus || dx > 1) ? shade : mid;
            else if (!minus && dx <= 1 && dy <= reach)
                art[y * PLUS + x] = x < c || y == c - reach ? light
                    : x > c ? shade : mid;
        }
    art_outline(art, PLUS);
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


static const float wood[3] = { 58, 34, 20 };

static void
buttons_make(void)
{
    static const float black[3] = { 0, 0, 0 };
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
    if (images[HUD_PLUS] == 0) {
        Uint32 plus[PLUS * PLUS];

        plus_make(plus, 0);
        images[HUD_PLUS] = button_make(plus, PLUS, PLUS, 6, 6, wood);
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


/*
  the map opened: the round map grown to the whole screen, showing all the
  party knows of the region
*/

#define BIG_EDGE   3.0f         /* free round it, game pixels */
#define BIG_ROUND  9.0f         /* its corners */
#define BIG_NAME   18.0f        /* kept free at the top */
#define BIG_SCALE  6.0f         /* never closer: map pixels a game pixel */

static int big_image = 0, big_minus = 0, big_hd = 0;
/* the map pixel at its top left, map pixels a game pixel */
static float big_x, big_y, big_scale;

void
hud_big_close(void)
{
    overlay_image_free(big_image);
    overlay_image_free(big_minus);
    big_image = big_minus = 0;
}

/* w x h game pixels (tall ones made square), unit pixels each */
static void
big_make(float w, float h, int unit)
{
    static const float dark[3] = { 18, 10, 6 }, brown[3] = { 120, 80, 44 };
    Character *leader = game_get_leader();
    int map = map_get_id(), iw = (int)(w * unit), ih = (int)(h * unit);
    int px = leader->x * 2 + 12, py = leader->y * 2 + 12;
    int x0 = px / 128, x1 = x0, y0 = py / 128, y1 = y0, x, y, k, n = WHOLE;
    Uint32 *p = lotr_malloc(iw * ih * sizeof(Uint32)), *half = NULL;
    const Uint32 *from;
    float scale, step, mx, my;

    whole_make();

    /* all that is explored, and a bit */
    for (y = 0; y < MAP_HEIGHT; ++y)
        for (x = 0; x < MAP_WIDTH; ++x)
            if (map_is_explored(map, x, y)) {
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
                y1 = y > y1 ? y : y1;
            }
    scale = (x1 - x0 + 2) * 128 / (w - 2 * HUD_RIM);
    step = (y1 - y0 + 2) * 128 / (h - 2 * HUD_RIM - BIG_NAME);
    scale = step > scale ? step : scale;
    scale = scale < BIG_SCALE ? BIG_SCALE : scale;
    step = scale / unit;
    mx = (x0 + x1 + 1) * 64 - iw / 2 * step;
    my = (y0 + y1 + 1) * 64 - (ih + BIG_NAME * unit) / 2 * step;

    /* far out: from a picture half as large, or it would sparkle */
    from = whole;
    if (step > 6) {
        n = WHOLE / 2;
        half = lotr_malloc(n * n * sizeof(Uint32));
        for (y = 0; y < n; ++y)
            for (x = 0; x < n; ++x) {
                const Uint32 *q = whole + 2 * y * WHOLE + 2 * x;
                Uint32 c = 0xff000000u;

                for (k = 0; k < 24; k += 8)
                    c |= (((q[0] >> k & 0xff) + (q[1] >> k & 0xff)
                           + (q[WHOLE] >> k & 0xff)
                           + (q[WHOLE + 1] >> k & 0xff)) / 4) << k;
                half[y * n + x] = c;
            }
        from = half;
    }

    for (y = 0; y < ih; ++y)
        for (x = 0; x < iw; ++x) {
            float rgb[3], known, away, a, m;
            float gx = mx + (x + 0.5f) * step, gy = my + (y + 0.5f) * step;
            /* how far inside the rounded edge */
            float ax = BIG_ROUND * unit - (x + 0.5f < iw / 2.0f ? x + 0.5f
                                           : iw - x - 0.5f);
            float ay = BIG_ROUND * unit - (y + 0.5f < ih / 2.0f ? y + 0.5f
                                           : ih - y - 0.5f);

            away = ax > 0 && ay > 0 ? hypotf(ax, ay) : ax > ay ? ax : ay;
            a = inside(away, BIG_ROUND * unit - 0.5f);
            if (away >= (BIG_ROUND - HUD_RIM) * unit) {
                /* the round map's rim */
                m = inside(away, (BIG_ROUND - 0.75f) * unit);
                for (k = 0; k < 3; ++k)
                    rgb[k] = dark[k] + (brown[k] - dark[k]) * m;
                m = inside(away, (BIG_ROUND - HUD_RIM + 0.4f) * unit);
                for (k = 0; k < 3; ++k)
                    rgb[k] += (dark[k] - rgb[k]) * m;
            } else {
                known = gx < 0 || gy < 0 || gx >= MAP_PIXELS
                    || gy >= MAP_PIXELS ? 0 : known_at(map, gx, gy);
                if (known > 0)
                    whole_at(from, n, gx, gy, rgb);
                else
                    rgb[0] = rgb[1] = rgb[2] = 0;
                for (k = 0; k < 3; ++k)
                    rgb[k] = unknown[k] + (rgb[k] - unknown[k]) * known;
                dot_draw(rgb, hypotf(gx - px, gy - py) / step, unit);
            }
            p[y * iw + x] = (ARGB((int)rgb[0], (int)rgb[1], (int)rgb[2])
                             & 0xffffff) | (Uint32) (a * 255) << 24;
        }
    big_x = mx;
    big_y = my;
    big_scale = step * unit;
    for (k = map_people(people, PEOPLE) - 1; k >= 0; --k)
        people_draw(p, iw, ih, (people[k][0] - mx) / step,
                    (people[k][1] - my) / step, unit, (px - mx) / step,
                    (py - my) / step);
    big_image = overlay_image_new(iw, ih, p, 1);
    free(half);
    free(p);
}


/* the name of whose dot the pointer is at */
static void
big_who_draw(float tall)
{
    int k, best = -1, mx, my, len = 0;
    float x, y, w, away, least = 4.5f;
    const Character *c;
    char text[24];

    if (!lotr_mouse_position(&mx, &my))
        return;
    for (k = map_people(people, PEOPLE) - 1; k >= 0; --k) {
        x = BIG_EDGE + (people[k][0] - big_x) / big_scale;
        y = BIG_EDGE + (people[k][1] - big_y) / big_scale;
        away = hypotf(x - mx - 0.5f, y - (my + 0.5f) * tall);
        if (away < least) {
            least = away;
            best = k;
        }
    }
    if (best < 0)
        return;
    c = character_get(people[best][2]);
    while (len < (int) sizeof(c->name) && c->name[len])
        ++len;
    while (len > 0 && c->name[len - 1] == ' ')
        --len;
    if (len == 0)
        return;
    snprintf(text, sizeof(text), "%.*s", len, c->name);
    x = BIG_EDGE + (people[best][0] - big_x) / big_scale;
    y = (BIG_EDGE + (people[best][1] - big_y) / big_scale) / tall;
    w = fight_ui_text_width(text, 6) + 14;
    x -= w / 2;
    x = x < 2 ? 2 : x > screen_width - 2 - w ? screen_width - 2 - w : x;
    y = y < 45 ? y + 5 : y - 21;
    parchment_paper(x, y, w, 16);
    fight_ui_text(text, x + 7, y + 5.5f, 6, 0xff301008);
}


int
hud_big_where(int x, int y, int *mx, int *my)
{
    if (big_image == 0)
        return 0;
    *mx = big_x + (x + 0.5f - BIG_EDGE) * big_scale;
    *my = big_y + ((y + 0.5f) * (lotr_aspect_43() ? 1.2f : 1) - BIG_EDGE)
        * big_scale;
    return 1;
}


void
hud_big_draw(const char *name)
{
    const HudRound *o = &rounds[HUD_PLUS];
    float tall = lotr_aspect_43() ? 1.2f : 1;
    float w = screen_width - 2 * BIG_EDGE;
    float h = screen_height * tall - 2 * BIG_EDGE, tw;

    if (game_get_leader() == NULL)
        return;
    if (big_image == 0 || big_hd != lotr_hd()) {
        hud_big_close();
        big_hd = lotr_hd();
        big_make(w, h, screen_width > 480 ? 3 : 5);
    }
    if (big_minus == 0) {
        Uint32 minus[PLUS * PLUS];

        plus_make(minus, 1);
        big_minus = button_make(minus, PLUS, PLUS, 6, 6, wood);
    }
    overlay_picture(OVERLAY_TOP, big_image, 0, 0, 0, 0, BIG_EDGE,
                    BIG_EDGE / tall, w, h / tall, 0xffffffff);
    /* where the + was */
    overlay_picture(OVERLAY_TOP, big_minus, 0, 0, 0, 0, o->cx - o->rx,
                    o->cy - o->ry, 2 * o->rx, 2 * o->ry, 0xffffffff);

    /* the region, on a slip of parchment */
    big_who_draw(tall);
    tw = fight_ui_text_width(name, 7.25f);
    parchment_paper((screen_width - tw) / 2 - 12, 2, tw + 24, 20);
    fight_ui_text(name, (screen_width - tw) / 2, 9, 7.25f, 0xff301008);
}


void
hud_flush(void)
{
    int i;

    hud_big_close();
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
