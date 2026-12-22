/****************************************************************************

    partybar.c
    the party bar: a face per party member along the top of the map, life
    under each, and the original menu's pictures as icons along its
    bottom, both over
    the map (no frame of their own; the map keeps its full height); an
    alternative to the original menu bar (setting menu_bar = party)


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    The faces are the game's own portraits, each whole, shrunk evenly
    (area average: half size, or a third when ten don't fit in a row), so
    every face is framed as its artist framed it; nothing is generated.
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

#define CLEAR 0xff     /* pixmaps' transparent colour */
#define ICON_W     PARTY_BAR_ICON_W
#define ICON_H     PARTY_BAR_ICON_H
#define ICON_STEP  (ICON_W + 2)
#define STRIP_H    (ICON_H + 2) /* icons, black round them */
#define FACE_W     24           /* the portraits at a third */
#define FACE_H     19
#define SLOT_GAP    2           /* between two slots */

extern Uint8 *main_screen;             /* graphics.c */
extern Uint8 main_palette[0x300];

static Pixmap **menu_font = NULL;
static Pixmap *menu_pixmap = NULL;
static Palette *menu_palette = NULL;
static Pixmap *icons[PARTY_BAR_ICONS];  /* the menu's pictures, shrunk */

static Pixmap *cur = NULL;      /* what fill() and text() draw into */
static Pixmap *row = NULL;      /* the faces are made here, then drawn */
static Pixmap *strip = NULL;    /* the words */

/* faces made for these members at this width */
static int faces_ids[PARTY_BAR_MEMBERS];
static int faces_portraits[PARTY_BAR_MEMBERS];
static int faces_n = -1;
static int faces_w = 0, faces_h = 0;
static Pixmap *faces[PARTY_BAR_MEMBERS];
static Palette face_palette;

/* the row as last drawn, for party_bar_slot_shown() */
static PartyBarSlot shown[PARTY_BAR_MEMBERS];
static int shown_n = 0;
static PartyBarIcon shown_icons[PARTY_BAR_WORDS];       /* and the strip */
static int shown_icons_n = 0;


void
party_bar_init(Pixmap *menu, Palette *palette, Pixmap **font)
{
    menu_pixmap = menu;
    menu_palette = palette;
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
    int i;

    party_bar_flush();
    for (i = 0; i < PARTY_BAR_ICONS; ++i)
        if (icons[i]) {
            pixmap_free(icons[i]);
            icons[i] = NULL;
        }
    if (row)
        pixmap_free(row);
    if (strip)
        pixmap_free(strip);
    row = strip = NULL;
    shown_n = shown_icons_n = 0;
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

/* the whole portrait (cut to w:h's shape, centred) shrunk to w x h, each
   pixel the area average of the portrait's (6 bit colours) */
static void
face_shrink(Portrait *p, int w, int h, Uint8 *out)
{
    int pw = p->pixmap->width, ph = p->pixmap->height;
    double sw = pw, sh = ph, ox = 0, oy = 0;
    int x, y, i, j, k;

    if (sw * h > sh * w) {
        sw = sh * w / h;
        ox = (pw - sw) / 2;
    } else {
        sh = sw * h / w;
        oy = (ph - sh) / 2;
    }
    for (y = 0; y < h; ++y)
        for (x = 0; x < w; ++x) {
            double x0 = ox + sw * x / w, x1 = ox + sw * (x + 1) / w;
            double y0 = oy + sh * y / h, y1 = oy + sh * (y + 1) / h;
            double sum[3] = { 0, 0, 0 }, area = 0;
            for (j = (int)y0; j < y1 && j < ph; ++j)
                for (i = (int)x0; i < x1 && i < pw; ++i) {
                    double wx = (i + 1 < x1 ? i + 1 : x1) - (i > x0 ? i : x0);
                    double wy = (j + 1 < y1 ? j + 1 : y1) - (j > y0 ? j : y0);
                    const Uint8 *c = p->palette->colors
                        + 3 * p->pixmap->data[j * pw + i];
                    if (wx <= 0 || wy <= 0)
                        continue;
                    for (k = 0; k < 3; ++k)
                        sum[k] += wx * wy * c[k];
                    area += wx * wy;
                }
            for (k = 0; k < 3; ++k)
                out[3 * (y * w + x) + k] =
                    area > 0 ? (Uint8)(sum[k] / area + 0.5) : 0;
        }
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


/* the faces for these members at this size, unless they are made */
static void
make_faces(const PartyBarState *s, int w, int h)
{
    Uint8 pal[PARTY_BAR_NCOLORS][3];
    Uint8 *rgb, *colors;
    Portrait *p;
    int i, x, k;

    if (faces_n == s->n && faces_w == w && faces_h == h) {
        for (i = 0; i < s->n; ++i)
            if (faces_ids[i] != s->members[i]->id
                || faces_portraits[i] != s->members[i]->portrait)
                break;
        if (i == s->n)
            return;
    }

    party_bar_flush();
    rgb = lotr_malloc(3 * s->n * w * h);
    memset(rgb, 0, 3 * s->n * w * h);
    for (i = 0; i < s->n; ++i) {
        faces_ids[i] = s->members[i]->id;
        faces_portraits[i] = s->members[i]->portrait;
        p = portrait_get(s->members[i]->portrait);
        if (p != NULL && p->pixmap->width > 0 && p->pixmap->height > 0)
            face_shrink(p, w, h, rgb + 3 * i * w * h);
    }
    colors = lotr_malloc(3 * s->n * w * h);
    memcpy(colors, rgb, 3 * s->n * w * h);
    k = median_cut(colors, s->n * w * h, pal, PARTY_BAR_NCOLORS);
    free(colors);

    memset(&face_palette, 0, sizeof(face_palette));
    for (i = 0; i < k; ++i)
        memcpy(face_palette.colors + 3 * (PARTY_BAR_COLORS + i), pal[i], 3);

    for (i = 0; i < s->n; ++i) {
        faces[i] = pixmap_new(w, h);
        for (x = 0; x < w * h; ++x)
            faces[i]->data[x] = k > 0 ? (Uint8)(PARTY_BAR_COLORS
                + nearest(pal, k, rgb + 3 * (i * w * h + x))) : C_BLACK;
    }
    free(rgb);
    faces_n = s->n;
    faces_w = w;
    faces_h = h;
    party_bar_set_palette();
}


/* the Map icon: the original bar has no picture for it, so it is drawn
   here in the interface colours (nothing taken from the game) */
static const char *map_art[ICON_H] = {
    ".....................",
    "..bb.............bb..",
    ".bPPpPPPPPPPPPPPPPpb.",
    ".bPPgggPPPPPPwwwPPpb.",
    ".bPggGggPPPPwwwwwPpb.",
    ".bPgggggPPrPPwwwPPpb.",
    ".bPPgggPPrPPPPPPPPpb.",
    ".bPPPPPPrPPPPgggPPpb.",
    ".bPPPPPPPrPPgggggPpb.",
    ".bPwwPPPPPPPPgGgPPpb.",
    ".bPwwwPPPPrrPPPPPPpb.",
    ".bPPwPPPPPPPrPPkPkpb.",
    ".bPPPPPPPPPPPrPPkPpb.",
    ".bPPPPPPPPPPPPPkPkpb.",
    ".bpppppppppppppppppb.",
    "..bb.............bb..",
    ".....................",
};

static int
map_art_color(char c)
{
    switch (c) {
        case 'P': return C_LPAPER;
        case 'p': return C_PAPER;
        case 'b': return 0x4d;  /* brown */
        case 'g': return 0x43;  /* green */
        case 'G': return 0x45;  /* dark green */
        case 'w': return 0x48;  /* water */
        case 'r': return C_RED;
        case 'k': return C_BLACK;
        default: return 0x4b;   /* deep blue, as behind the pictures */
    }
}

/* the original bar's ten pictures (Attack View Get Use Skill on top,
   Magic Talk Leader Options Exit below; 32 x 26 each, 39 apart), shrunk
   to ICON_W x ICON_H by area average and mapped back to the nearest of
   the interface colours (0x40-0x5f) */
static void
make_icons(void)
{
    Uint8 pal[0x20][3];
    Uint8 rgb[3 * ICON_W * ICON_H];
    Portrait pic;
    Palette whole;
    int k, i;

    if (icons[0] || menu_pixmap == NULL || menu_palette == NULL
        || menu_pixmap->width < 320 || menu_pixmap->height < 72)
        return;
    for (i = 0; i < 0x20; ++i)
        memcpy(pal[i], menu_palette->colors + 3 * (0x40 + i), 3);
    memcpy(&whole, menu_palette, sizeof(whole));
    for (k = 0; k < PARTY_ICON_MAP; ++k) {
        Pixmap *src = pixmap_new(32, 26);
        int x, y, sx = 124 + 39 * (k % 5), sy = k < 5 ? 6 : 37;
        for (y = 0; y < 26; ++y)
            for (x = 0; x < 32; ++x)
                src->data[y * 32 + x] =
                    menu_pixmap->data[(sy + y) * menu_pixmap->width + sx + x];
        pic.pixmap = src;
        pic.palette = &whole;
        face_shrink(&pic, ICON_W, ICON_H, rgb);
        pixmap_free(src);
        icons[k] = pixmap_new(ICON_W, ICON_H);
        for (i = 0; i < ICON_W * ICON_H; ++i)
            icons[k]->data[i] = (Uint8)(0x40 + nearest(pal, 0x20, rgb + 3 * i));
    }
    icons[PARTY_ICON_MAP] = pixmap_new(ICON_W, ICON_H);
    for (i = 0; i < ICON_W * ICON_H; ++i)
        icons[PARTY_ICON_MAP]->data[i] =
            (Uint8)map_art_color(map_art[i / ICON_W][i % ICON_W]);
}


/*
  drawing into the row and strip pixmaps
*/

static void
fill(int x, int y, int w, int h, int color)
{
    int i;

    for (; h > 0; --h, ++y)
        if (y >= 0 && y < cur->height)
            for (i = x; i < x + w; ++i)
                if (i >= 0 && i < cur->width)
                    cur->data[y * cur->width + i] = (Uint8)color;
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


/* a transparent pixmap of w x h in *pm (kept while the size is the same) */
static void
canvas(Pixmap **pm, int w, int h)
{
    if (*pm == NULL || (*pm)->width != w || (*pm)->height != h) {
        if (*pm)
            pixmap_free(*pm);
        *pm = pixmap_new(w, h);
        (*pm)->hasalpha = 1;
        (*pm)->alpha = CLEAR;
    }
    memset((*pm)->data, CLEAR, (*pm)->datasize);
    cur = *pm;
}


/* a slot at x, y of the row: face fw x fh, life under it */
static void
slot(const PartyBarState *s, int i, int x, int y, int fw, int fh)
{
    Character *c = s->members[i];
    int w = fw + 4, h = fh + 12;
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
    fill(x, y, w, h, frame);
    fill(x + thick, y + thick, w - 2 * thick, h - 2 * thick, C_BLACK);

    /* the face: dimmed (every other pixel) when knocked out, grey when
       dead */
    if (faces[i])
        for (k = 0; k < fh; ++k)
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

    /* life: a bar as long as their most, their life on it (the most is
       in the hover label) */
    color = c->life <= 0 ? C_DGREY : c->life < 6 ? C_RED
        : 2 * c->life <= c->end ? C_GOLD : C_GREEN;
    fill(x + 2, y + 3 + fh, fw, 7, C_DGREY);
    fillw = c->end > 0 ? fw * (c->life < 0 ? 0 : c->life) / c->end : 0;
    if (fillw > fw)
        fillw = fw;
    fill(x + 2, y + 3 + fh, fillw, 7, color);
    if (c->life <= 0)
        snprintf(num, sizeof(num), fw >= 32 ? "dead" : "--");
    else
        snprintf(num, sizeof(num), "%d", c->life);
    text(x + 2 + (fw - 8 * (int)strlen(num)) / 2, y + 3 + fh, num, C_WHITE,
         C_BLACK);
}


int
party_bar_slot_shown(int i, PartyBarSlot *out)
{
    int j, at, w = FACE_W + 4, h = FACE_H + 12;

    if (i < 0 || i >= shown_n || row == NULL || main_screen == NULL
        || row->width < (i + 1) * (w + SLOT_GAP) - SLOT_GAP
        || shown[i].x + w > screen_width
        || memcmp(main_palette + 3 * PARTY_BAR_COLORS,
                  face_palette.colors + 3 * PARTY_BAR_COLORS,
                  3 * PARTY_BAR_NCOLORS))
        return 0;
    at = i * (w + SLOT_GAP);
    for (j = 0; j < h; ++j)
        if (memcmp(main_screen + (shown[i].y + j) * screen_width
                   + shown[i].x, row->data + j * row->width + at, w))
            return 0;
    *out = shown[i];
    return 1;
}


int
party_bar_icon_shown(int i, PartyBarIcon *out)
{
    const PartyBarRect *r;
    int j;

    if (i < 0 || i >= shown_icons_n || shown_icons[i].icon < 0
        || strip == NULL || main_screen == NULL)
        return 0;
    r = &shown_icons[i].cell;
    if (r->x < 0 || r->x + r->w > screen_width
        || (i + 1) * ICON_STEP > strip->width)
        return 0;
    for (j = 0; j < r->h; ++j)
        if (memcmp(main_screen + (r->y + j) * screen_width + r->x,
                   strip->data + j * strip->width + i * ICON_STEP, r->w))
            return 0;
    *out = shown_icons[i];
    return 1;
}


void
party_bar_area(PartyBarRect *r)
{
    /* the most icons a strip has (the map's nine) */
    r->w = 9 * ICON_STEP;
    r->h = STRIP_H;
    r->x = (screen_width - r->w) / 2;
    r->y = screen_height - PARTY_BAR_EDGE - STRIP_H;
}


void
party_bar_draw(const PartyBarState *s, PartyBarLayout *l)
{
    int w, x, i, fw = FACE_W, fh = FACE_H, step = FACE_W + 4 + SLOT_GAP;

    memset(l, 0, sizeof(*l));

    /* the faces, in a row from the top left of the map */
    shown_n = shown_icons_n = 0;
    if (s->n > 0) {
        make_faces(s, fw, fh);
        l->row.w = s->n * step - SLOT_GAP;
        l->row.h = fh + 12;
        l->row.x = PARTY_BAR_EDGE;
        l->row.y = PARTY_BAR_EDGE;
        canvas(&row, l->row.w, l->row.h);
        for (i = 0; i < s->n; ++i) {
            l->slots[i].x = l->row.x + i * step;
            l->slots[i].y = l->row.y;
            l->slots[i].w = fw + 4;
            l->slots[i].h = fh + 12;
            slot(s, i, i * step, 0, fw, fh);
            shown[i].x = l->slots[i].x;
            shown[i].y = l->slots[i].y;
            shown[i].who = *s->members[i];
            shown[i].leader = s->members[i] == s->leader;
            shown[i].turn = s->members[i] == s->turn;
            shown[i].target = s->targets >> i & 1;
        }
        shown_n = s->n;
        pixmap_draw(row, l->row.x, l->row.y);
    }

    /* the icons, centred along the bottom */
    make_icons();
    if (icons[0] == NULL || s->nwords == 0)
        return;
    l->strip.w = s->nwords * ICON_STEP;
    l->strip.h = STRIP_H;
    l->strip.x = (screen_width - l->strip.w) / 2;
    l->strip.y = screen_height - PARTY_BAR_EDGE - STRIP_H;
    w = l->strip.w;
    x = l->strip.x;
    canvas(&strip, w, STRIP_H);
    fill(0, 0, w, STRIP_H, C_BLACK);
    for (i = 0; i < s->nwords; ++i) {
        int ix = 1 + i * ICON_STEP, k = s->icons[i], j;
        shown_icons[i].icon = -1;
        if (k < 0 || k >= PARTY_BAR_ICONS)
            continue;
        for (j = 0; j < ICON_W * ICON_H; ++j) {
            int v = icons[k]->data[j];
            if (s->dim & (1 << i)) {
                /* nothing to do: dark greys */
                const Uint8 *c = menu_palette->colors + 3 * v;
                int g = (c[0] * 30 + c[1] * 59 + c[2] * 11) / 100;
                v = g < 12 ? C_BLACK : g < 28 ? 0x54 : g < 44 ? 0x55 : 0x56;
            }
            fill(ix + j % ICON_W, 1 + j / ICON_W, 1, 1, v);
        }
        l->words[i].x = x + ix - 1;
        l->words[i].y = l->strip.y;
        l->words[i].w = ICON_STEP;
        l->words[i].h = STRIP_H;
        shown_icons[i].cell = l->words[i];
        shown_icons[i].icon = k;
        shown_icons[i].dim = s->dim >> i & 1;
    }
    shown_icons_n = s->nwords;
    pixmap_draw(strip, x, l->strip.y);
}
