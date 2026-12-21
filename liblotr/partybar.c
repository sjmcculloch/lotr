/****************************************************************************

    partybar.c
    the party bar: a face per party member, life under each, and a strip
    of action words; an alternative to the original menu bar (setting
    menu_bar = party)


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    The bar has the original's height and chain. The faces are the game's
    own portraits, cropped 1:1 around the face: no pixel is scaled.
    A portrait carries its own 32 colours, loaded into 0x60-0x7f when it
    is drawn, so the screen shows only one portrait truly at a time; the
    faces instead share PARTY_BAR_NCOLORS colours from PARTY_BAR_COLORS on
    (unused by the game: map 0x00-0x3f, interface 0x40-0x5f, portrait
    0x60-0x7f, shapes 0x80-0xbf), chosen by median cut over the faces
    shown, again whenever the party or the slot size changes.
    Everything else uses the interface colours.

*****************************************************************************/

#include "lotr.h"
#include "graphics.h"
#include "character.h"
#include "shape.h"
#include "partybar.h"
#include "utils.h"
#include <stdlib.h>
#include <string.h>

/* interface colours (arts.pal at 0x40) */
#define C_BLACK   0x40
#define C_WHITE   0x41
#define C_GOLD    0x42
#define C_GREEN   0x44
#define C_PAPER   0x52
#define C_LPAPER  0x53
#define C_DGREY   0x54
#define C_GREY    0x56
#define C_RED     0x5e

#define FACE_H     31           /* face rows in a slot */
#define SLOT_H     43
#define SLOT_MAX   48           /* widest slot */
#define CHAIN      8            /* chain border */
#define STRIP_Y    8            /* the words' parchment, 10 rows */
#define STRIP_H    10
#define SLOTS_Y    20

static Pixmap *menu_pixmap = NULL;
static Pixmap **menu_font = NULL;

static Pixmap *bar = NULL;      /* the bar is made here, then drawn once */

/* faces made for these members at this width */
static int faces_ids[PARTY_BAR_MEMBERS];
static int faces_portraits[PARTY_BAR_MEMBERS];
static int faces_n = -1;
static int faces_w = 0;
static Pixmap *faces[PARTY_BAR_MEMBERS];
static Palette face_palette;


void
party_bar_init(Pixmap *menu, Pixmap **font)
{
    menu_pixmap = menu;
    menu_font = font;
}


void
party_bar_flush(void)
{
    int i;

    for (i = 0; i < PARTY_BAR_MEMBERS; ++i)
        if (faces[i]) {
            pixmap_free(faces[i]);
            faces[i] = NULL;
        }
    faces_n = -1;
}


void
party_bar_close(void)
{
    party_bar_flush();
    if (bar)
        pixmap_free(bar);
    bar = NULL;
}


void
party_bar_set_palette(void)
{
    if (faces_n > 0)
        graphics_set_palette(&face_palette, PARTY_BAR_COLORS,
                             PARTY_BAR_NCOLORS);
}


const char *
party_bar_life_state(const Character *c)
{
    if (c->life <= 0)
        return "dead";
    if (c->life < 6)            /* can't act; loses 1 a combat round */
        return "knocked out";
    if (2 * c->life <= c->end)
        return "hurt";
    return "";
}


/*
  faces
*/

/* where to crop a portrait: centred on its skin (6 bit colours) */
static void
face_crop(Portrait *p, int w, int h, int *ox, int *oy)
{
    long sx = 0, sy = 0, n = 0;
    int x, y, pw = p->pixmap->width, ph = p->pixmap->height;

    for (y = 0; y < ph; ++y)
        for (x = 0; x < pw; ++x) {
            const Uint8 *c = p->palette->colors + 3 * p->pixmap->data[y * pw + x];
            if (c[0] > 45 && c[1] > 22 && c[2] > 15 && c[0] > c[1] + 7
                && c[1] > c[2]) {
                sx += x;
                sy += y;
                ++n;
            }
        }
    if (n < 30) {
        sx = pw / 2;
        sy = ph / 2;
        n = 1;
    }
    *ox = sx / n - w / 2;
    *oy = sy / n - h / 2 + 2;
    if (*ox > pw - w)
        *ox = pw - w;
    if (*ox < 0)
        *ox = 0;
    if (*oy > ph - h)
        *oy = ph - h;
    if (*oy < 0)
        *oy = 0;
}


/* median cut */
static Uint8 *cut_colors;
static int cut_channel;

static int
cut_compare(const void *a, const void *b)
{
    return ((const Uint8 *)a)[cut_channel] - ((const Uint8 *)b)[cut_channel];
}

static int
median_cut(Uint8 *colors, int n, Uint8 out[][3], int want)
{
    int lo[PARTY_BAR_NCOLORS], hi[PARTY_BAR_NCOLORS];
    int boxes = 1, i, j, c;

    if (n == 0)
        return 0;
    cut_colors = colors;
    lo[0] = 0;
    hi[0] = n;
    while (boxes < want) {
        int best = -1, best_range = 0, best_channel = 0;
        for (i = 0; i < boxes; ++i) {
            if (hi[i] - lo[i] < 2)
                continue;
            for (c = 0; c < 3; ++c) {
                int mn = 255, mx = 0;
                for (j = lo[i]; j < hi[i]; ++j) {
                    int v = colors[3 * j + c];
                    if (v < mn)
                        mn = v;
                    if (v > mx)
                        mx = v;
                }
                if (mx - mn > best_range) {
                    best_range = mx - mn;
                    best = i;
                    best_channel = c;
                }
            }
        }
        if (best < 0)
            break;
        cut_channel = best_channel;
        qsort(colors + 3 * lo[best], hi[best] - lo[best], 3, cut_compare);
        lo[boxes] = (lo[best] + hi[best]) / 2;
        hi[boxes] = hi[best];
        hi[best] = lo[boxes];
        ++boxes;
    }
    for (i = 0; i < boxes; ++i) {
        long s[3] = { 0, 0, 0 };
        for (j = lo[i]; j < hi[i]; ++j)
            for (c = 0; c < 3; ++c)
                s[c] += colors[3 * j + c];
        for (c = 0; c < 3; ++c)
            out[i][c] = (Uint8)(s[c] / (hi[i] - lo[i]));
    }
    return boxes;
}


static int
nearest(Uint8 pal[][3], int n, const Uint8 *c)
{
    int i, best = 0;
    long bd = -1;

    for (i = 0; i < n; ++i) {
        long d = 0, e;
        int k;
        for (k = 0; k < 3; ++k) {
            e = (long)c[k] - pal[i][k];
            d += e * e;
        }
        if (bd < 0 || d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}


/* the faces for these members at this width, unless they are made */
static void
make_faces(const PartyBarState *s, int w)
{
    Uint8 pal[PARTY_BAR_NCOLORS][3];
    Uint8 *colors;
    int ox[PARTY_BAR_MEMBERS], oy[PARTY_BAR_MEMBERS];
    Portrait *p[PARTY_BAR_MEMBERS];
    int i, x, y, n = 0, k;

    if (faces_n == s->n && faces_w == w) {
        for (i = 0; i < s->n; ++i)
            if (faces_ids[i] != s->members[i]->id
                || faces_portraits[i] != s->members[i]->portrait)
                break;
        if (i == s->n)
            return;
    }

    party_bar_flush();
    colors = lotr_malloc(3 * s->n * w * FACE_H);
    for (i = 0; i < s->n; ++i) {
        p[i] = portrait_get(s->members[i]->portrait);
        faces_ids[i] = s->members[i]->id;
        faces_portraits[i] = s->members[i]->portrait;
        if (p[i] == NULL || p[i]->pixmap->width < w
            || p[i]->pixmap->height < FACE_H)
            continue;
        face_crop(p[i], w, FACE_H, ox + i, oy + i);
        for (y = 0; y < FACE_H; ++y)
            for (x = 0; x < w; ++x) {
                int v = p[i]->pixmap->data[(oy[i] + y) * p[i]->pixmap->width
                                           + ox[i] + x];
                memcpy(colors + 3 * n++, p[i]->palette->colors + 3 * v, 3);
            }
    }
    k = median_cut(colors, n, pal, PARTY_BAR_NCOLORS);
    free(colors);

    memset(&face_palette, 0, sizeof(face_palette));
    for (i = 0; i < k; ++i)
        memcpy(face_palette.colors + 3 * (PARTY_BAR_COLORS + i), pal[i], 3);

    for (i = 0; i < s->n; ++i) {
        int map[256];
        faces[i] = pixmap_new(w, FACE_H);
        memset(faces[i]->data, C_BLACK, w * FACE_H);
        if (p[i] == NULL || p[i]->pixmap->width < w
            || p[i]->pixmap->height < FACE_H)
            continue;
        for (x = 0; x < 256; ++x)
            map[x] = -1;
        for (y = 0; y < FACE_H; ++y)
            for (x = 0; x < w; ++x) {
                int v = p[i]->pixmap->data[(oy[i] + y) * p[i]->pixmap->width
                                           + ox[i] + x];
                if (map[v] < 0)
                    map[v] = PARTY_BAR_COLORS
                        + nearest(pal, k, p[i]->palette->colors + 3 * v);
                faces[i]->data[y * w + x] = (Uint8)map[v];
            }
    }
    faces_n = s->n;
    faces_w = w;
    party_bar_set_palette();
}


/*
  drawing into the bar pixmap
*/

static void
fill(int x, int y, int w, int h, int color)
{
    int i;

    for (; h > 0; --h, ++y)
        if (y >= 0 && y < bar->height)
            for (i = x; i < x + w; ++i)
                if (i >= 0 && i < bar->width)
                    bar->data[y * bar->width + i] = (Uint8)color;
}


/* text in the menu font: on its parchment (ink < 0), else its letters
   only, in ink, with an outline when outline >= 0 */
static void
text(int x, int y, const char *s, int ink, int outline)
{
    int i, j, dx, dy, paper;
    Pixmap *g;

    if (!menu_font || !menu_font[' '])
        return;
    paper = menu_font[' ']->data[0];
    for (; *s; ++s, x += 8) {
        g = menu_font[(Uint8)*s];
        if (g == NULL)
            continue;
        for (j = 0; j < g->height; ++j)
            for (i = 0; i < g->width; ++i) {
                int v = g->data[j * g->width + i];
                if (ink < 0) {
                    fill(x + i, y + j, 1, 1, v);
                    continue;
                }
                if (v == paper)
                    continue;
                if (outline >= 0)
                    for (dy = -1; dy <= 1; ++dy)
                        for (dx = -1; dx <= 1; ++dx)
                            if ((dx || dy) && (i + dx < 0 || j + dy < 0
                                || i + dx >= g->width || j + dy >= g->height
                                || g->data[(j + dy) * g->width + i + dx]
                                == paper))
                                fill(x + i + dx, y + j + dy, 1, 1, outline);
            }
        if (ink >= 0)
            for (j = 0; j < g->height; ++j)
                for (i = 0; i < g->width; ++i)
                    if (g->data[j * g->width + i] != paper)
                        fill(x + i, y + j, 1, 1, ink);
    }
}


/* the original bar's chain, along any width */
static void
chain(int w)
{
    int x, y, sx, mw = menu_pixmap->width;

    memset(bar->data, C_BLACK, bar->datasize);
    for (x = 0; x < w; ++x) {
        if (x < 20)
            sx = x;
        else if (x >= w - 20)
            sx = mw - (w - x);
        else
            sx = 20 + (x - 20) % 10;
        for (y = 0; y < CHAIN; ++y) {
            bar->data[y * w + x] = menu_pixmap->data[y * mw + sx];
            bar->data[(PARTY_BAR_HEIGHT - 1 - y) * w + x] =
                menu_pixmap->data[(PARTY_BAR_HEIGHT - 1 - y) * mw + sx];
        }
        if (x < CHAIN || x >= w - CHAIN)
            for (y = CHAIN; y < PARTY_BAR_HEIGHT - CHAIN; ++y)
                bar->data[y * w + x] = menu_pixmap->data[y * mw + sx];
    }
}


static void
slot(const PartyBarState *s, int i, const PartyBarRect *r, int bx, int by)
{
    Character *c = s->members[i];
    int x = r->x - bx, y = r->y - by, w = r->w, fw = w - 4;
    int frame, thick, j, k, fillw, color;
    char num[16];

    thick = 1;
    frame = C_GREY;
    if (c == s->leader) {
        frame = C_GOLD;
        thick = 2;
    }
    if (s->targets & (1 << i))
        frame = C_LPAPER;
    if (c == s->turn) {
        frame = C_RED;
        thick = 2;
    }
    fill(x, y, w, SLOT_H, frame);
    fill(x + thick, y + thick, w - 2 * thick, SLOT_H - 2 * thick, C_BLACK);

    /* the face: dimmed (every other pixel) when knocked out, grey when
       dead */
    if (faces[i])
        for (k = 0; k < FACE_H; ++k)
            for (j = 0; j < fw; ++j) {
                int v = faces[i]->data[k * fw + j];
                if (c->life <= 0) {
                    const Uint8 *rgb = face_palette.colors + 3 * v;
                    int l = (rgb[0] * 30 + rgb[1] * 59 + rgb[2] * 11) / 100;
                    /* greys 0x54-0x57 are 12, 16, 20, 24 (6 bit) */
                    v = l < 14 ? C_BLACK : l < 22 ? 0x54 : l < 30 ? 0x55
                        : l < 40 ? 0x56 : 0x57;
                } else if (c->life < 6 && ((j + k) & 1))
                    v = C_BLACK;
                fill(x + 2 + j, y + 2 + k, 1, 1, v);
            }

    /* life: a bar as long as their most, the number on it */
    color = c->life <= 0 ? C_DGREY : c->life < 6 ? C_RED
        : 2 * c->life <= c->end ? C_GOLD : C_GREEN;
    fill(x + 2, y + 33, fw, 1, C_BLACK);
    fill(x + 2, y + 34, fw, 7, C_DGREY);
    fillw = c->end > 0 ? fw * (c->life < 0 ? 0 : c->life) / c->end : 0;
    if (fillw > fw)
        fillw = fw;
    fill(x + 2, y + 34, fillw, 7, color);
    if (c->life <= 0)
        snprintf(num, sizeof(num), fw >= 32 ? "dead" : "--");
    else if (fw >= 40)
        snprintf(num, sizeof(num), "%d/%d", c->life, c->end);
    else
        snprintf(num, sizeof(num), "%d", c->life);
    if ((int)strlen(num) * 8 > fw)      /* "100/100" in a narrow slot */
        snprintf(num, sizeof(num), "%d", c->life);
    text(x + 2 + (fw - 8 * (int)strlen(num)) / 2, y + 34, num, C_WHITE,
         C_BLACK);
}


void
party_bar_area(PartyBarRect *r)
{
    /* 320, or wider on a wide screen (scrolls open in its SE corner) */
    r->w = screen_width < PARTY_BAR_WIDE ? screen_width : PARTY_BAR_WIDE;
    if (r->w < SCREEN_WIDTH)
        r->w = SCREEN_WIDTH;
    r->x = (screen_width - r->w) / 2;
    r->y = screen_height - PARTY_BAR_HEIGHT;
    r->h = PARTY_BAR_HEIGHT;
}


void
party_bar_draw(const PartyBarState *s, PartyBarLayout *l)
{
    int w, x, y, sw, i, n, chars, gap, len;

    if (menu_pixmap == NULL || menu_pixmap->width < 40
        || menu_pixmap->height < PARTY_BAR_HEIGHT)
        return;

    memset(l, 0, sizeof(*l));
    party_bar_area(&l->bar);
    w = l->bar.w;
    x = l->bar.x;
    y = l->bar.y;

    if (bar == NULL || bar->width != w) {
        if (bar)
            pixmap_free(bar);
        bar = pixmap_new(w, PARTY_BAR_HEIGHT);
    }
    chain(w);

    /* the words, spaced out as far as they go */
    chars = 0;
    for (i = 0; i < s->nwords; ++i)
        chars += strlen(s->words[i]);
    gap = 1;
    if (s->nwords > 1) {
        gap = ((w - 2 * CHAIN) / 8 - chars) / (s->nwords - 1);
        if (gap > 4)
            gap = 4;
        if (gap < 1)
            gap = 1;
    }
    fill(CHAIN, STRIP_Y, w - 2 * CHAIN, STRIP_H, C_PAPER);
    len = chars + gap * (s->nwords > 0 ? s->nwords - 1 : 0);
    n = CHAIN + ((w - 2 * CHAIN) - 8 * len) / 2;
    for (i = 0; i < s->nwords; ++i) {
        int k = strlen(s->words[i]);
        text(n, STRIP_Y + 1, s->words[i], -1, -1);
        /* clickable up to half the gap either side */
        l->words[i].x = x + n - 4 * gap;
        l->words[i].y = y + STRIP_Y;
        l->words[i].w = 8 * (k + gap);
        l->words[i].h = STRIP_H;
        n += 8 * (k + gap);
    }

    /* the slots: up to 48 px, narrower with more than six */
    n = s->n > 6 ? s->n : 6;
    sw = (w - 2 * CHAIN) / n;
    if (sw > SLOT_MAX)
        sw = SLOT_MAX;
    if (s->n > 0)
        make_faces(s, sw - 6);
    for (i = 0; i < s->n; ++i) {
        l->slots[i].x = x + CHAIN + 1 + i * sw;
        l->slots[i].y = y + SLOTS_Y;
        l->slots[i].w = sw - 2;
        l->slots[i].h = SLOT_H;
        slot(s, i, l->slots + i, x, y);
    }

    pixmap_draw(bar, x, y);
}
