/****************************************************************************

    fightui.c
    the fight screen: fights by mouse on the whole map


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/*
  Setting fight_screen = new. No panel and no frame: the map fills the
  screen. Along the top, from the left, everyone in the order they act, on
  the party bar's kind of tile (thin edge, face, life): the party's row of
  faces turns into it as a fight starts, the enemies slide in. At the
  bottom left a bigger tile of whose turn it is, beside it the fighting styles and the other
  actions as pictures, at the right the last few things that happened. The
  cells whose turn it is can reach are lit: bright ones leave enough of the
  turn to attack, dark ones do not, white ones leave the fight. A click on
  an enemy walks up if need be and attacks; one on a lit cell walks there.

  All of it but the marks on the ground (without HD) is shown through
  overlay.c at the window's resolution and made from the original's own
  pieces: scroll, menu pictures, portraits, sprites, and the
  menu's letters, smoothed. The pictures for Dodge, Block, Swing and Aim
  are put together here, the original has none.

  Layout is in units of 5/8 game pixel (512 x 320 on the 320 wide screen;
  centred on a wider one).
*/

#include "lotr.h"
#include "fightui.h"
#include "charsheet.h"
#include "dogface.h"
#include "combat.h"
#include "game.h"
#include "gui.h"
#include "hud.h"
#include "lotr_sdl.h"
#include "map.h"
#include "object.h"
#include "overlay.h"
#include "parchment.h"
#include "partybar.h"
#include "shape.h"
#include "spot.h"
#include "utils.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int fight_ui_enabled = 0;

#define UNIT 0.625f             /* game pixels */

/* gui.c's components */
#define COMP_MENU       2
#define COMP_SCROLL_TOP 3
#define COMP_SCROLL_SW  6
#define COMP_SCROLL_SE  8
#define COMP_SCROLL_BOT 10
#define COMP_SCROLL_NW  12
#define COMP_SCROLL_NE  14

#define INK_GOLD   0xfff0a000
#define INK_PARCH  0xfff0a070
#define INK_WHITE  0xffe0e0e0
#define INK_GREY   0xffb0b0b0
#define INK_DARK   0xff301008
#define INK_FAINT  0xff7a3a14
#define INK_RED    0xff900808
#define BLACK      0xff000000
#define EDGE_FOE   0xff902818

/* interface colours of the party bar's slots */
#define COLOUR_GOLD  0x42
#define COLOUR_DGREY 0x54
#define COLOUR_GREY  0x56
#define COLOUR_PAPER 0x53
#define COLOUR_RED   0x5e

static Pixmap **components = NULL;
static Pixmap **font = NULL;

enum { ICON_MAGIC = COMBAT_STYLES, ICON_SKILL, ICON_USE, ICON_END, ICONS };

static const char *icon_names[ICONS] = { "Attack", "Dodge", "Block", "Swing",
    "Aim", "Magic", "Skill", "Use", "End turn" };

/* pictures handed to overlay.c; 0 none yet */
static int letters_image = 0;   /* ink, then the outline under it */
static int icon_images[ICONS][2];       /* dark, lit */
static int bar_images[PARTY_BAR_ICONS][2];      /* the party bar's */
static int ring_image = 0;
static struct {
    int image, w, h;
} scrolls[3];                   /* the tip, the notice, the list */

#define FACES_MAX 48
#define PORTRAIT_NOT_DRAWN 45
static struct {
    int image, enemy, id;       /* portrait, or the type_id of someone
                                   without one (enemy 1) */
    int w, h;
} faces[FACES_MAX];
static int faces_n = 0;

static void tiles_start(Character **enemies, int n);

/* the log, newest last */
#define LOG_LINES 3
#define LOG_SIZE  112
static char log_lines[LOG_LINES][LOG_SIZE];

/* a word over somebody's head for a moment */
#define FLOATS     8
#define FLOAT_LIFE 18           /* game ticks */
static struct {
    int x, y;                   /* map pixels */
    char text[12];
    Uint32 ink;
    int age;                    /* FLOAT_LIFE: gone */
} floats[FLOATS];

/* "Wolf 2": several enemies of one name are numbered for the fight */
static int enemy_numbers[16];

static char notice[64];         /* why a click did nothing */
static int notice_time = 0;

/* the open scroll */
enum { LIST_NONE, LIST_MAGIC, LIST_SKILL, LIST_USE };

static int list_open = LIST_NONE;
static int aim_spell = -1;      /* place in their list: choosing at whom */
static int list_first = 0;      /* of the things shown */
static Character *list_owner = NULL;    /* both end with their turn */

static void
list_close(void)
{
    list_open = LIST_NONE;
    aim_spell = -1;
}



/*
  small pictures in ARGB
*/

typedef struct {
    int w, h;
    Uint32 *p;
} Canvas;

static Canvas
canvas_new(int w, int h)
{
    Canvas c;

    c.w = w;
    c.h = h;
    c.p = lotr_malloc(w * h * sizeof(Uint32));
    memset(c.p, 0, w * h * sizeof(Uint32));
    return c;
}

static void
canvas_dot(Canvas *c, int x, int y, Uint32 argb)
{
    if (x >= 0 && y >= 0 && x < c->w && y < c->h)
        c->p[y * c->w + x] = argb;
}

static void
canvas_rect(Canvas *c, int x, int y, int w, int h, Uint32 argb)
{
    int i, j;

    for (j = y; j < y + h; ++j)
        for (i = x; i < x + w; ++i)
            canvas_dot(c, i, j, argb);
}

/* a colour of a palette (6 bits a part, as the screen shows it) */
static Uint32
colour(const Uint8 *rgb)
{
    return BLACK | (Uint32) (rgb[0] * 4) << 16 | (Uint32) (rgb[1] * 4) << 8
        | (Uint32) (rgb[2] * 4);
}

/* part of a pixmap to dx, dy */
static void
canvas_pixmap(Canvas *c, const Pixmap *m, const Uint8 *palette, int sx,
              int sy, int w, int h, int dx, int dy)
{
    int x, y;
    Uint8 v;

    for (y = 0; y < h; ++y)
        for (x = 0; x < w; ++x) {
            if (sx + x >= m->width || sy + y >= m->height)
                continue;
            v = m->data[(sy + y) * m->width + sx + x];
            if (!m->hasalpha || v != m->alpha)
                canvas_dot(c, dx + x, dy + y, colour(palette + 3 * v));
        }
}

static void
canvas_over(Canvas *c, const Canvas *s, int dx, int dy)
{
    int x, y;

    for (y = 0; y < s->h; ++y)
        for (x = 0; x < s->w; ++x)
            if (s->p[y * s->w + x] >> 24)
                canvas_dot(c, dx + x, dy + y, s->p[y * s->w + x]);
}

/* hands it over to overlay.c and frees it */
static int
canvas_done(Canvas *c, int prescale)
{
    int id = overlay_image_new(c->w, c->h, c->p, prescale);

    free(c->p);
    c->p = NULL;
    return id;
}

/* pixel art keeps its edges when shown at any size */
#define PIXEL_ART 5

extern Uint8 main_palette[0x300];       /* graphics.c; 0x40-0x5f are the
                                           interface's, 0x80-0xbf the
                                           shapes' */

static void
canvas_component(Canvas *c, int comp, int sx, int sy, int w, int h, int dx,
                 int dy)
{
    canvas_pixmap(c, components[comp], main_palette, sx, sy, w, h, dx, dy);
}


/*
  frame and scroll
*/

/* the original's scroll, the paper w x h; its ends reach 8 further */
static int
scroll_image(int w, int h)
{
    Canvas c = canvas_new(w + 16, h);
    int i, j, k;

    canvas_rect(&c, 8, 4, w, h - 8, 0xffc07030);
    /* faint streaks in the paper */
    for (i = 0; i < w * h / 26; ++i) {
        int x = 8 + (int) ((i * 7919L % 997) * (w - 6) / 997);
        int y = 8 + (int) ((i * 104729L % 991) * (h - 17) / 991);
        for (k = 0; k < 2 + i % 5; ++k)
            canvas_dot(&c, x + k, y, 0xffb7682c);
    }
    for (i = 0; i < w; i += 8) {
        j = w - i < 8 ? w - i : 8;
        canvas_component(&c, COMP_SCROLL_TOP, 0, 0, j, 8, 8 + i, 0);
        canvas_component(&c, COMP_SCROLL_BOT, 0, 0, j, 8, 8 + i, h - 8);
    }
    canvas_component(&c, COMP_SCROLL_NW, 0, 0, 8, 8, 0, 0);
    canvas_component(&c, COMP_SCROLL_NE, 0, 0, 8, 8, w + 8, 0);
    canvas_component(&c, COMP_SCROLL_SW, 0, 0, 8, 8, 0, h - 8);
    canvas_component(&c, COMP_SCROLL_SE, 0, 0, 8, 8, w + 8, h - 8);
    return canvas_done(&c, PIXEL_ART);
}


/*
  the pictures: five of the original bar's, four put together here
*/

#define ICON_W 32
#define ICON_H 26

static Canvas
icon_component(int x, int y)
{
    Canvas c = canvas_new(ICON_W, ICON_H);

    canvas_rect(&c, 0, 0, ICON_W, ICON_H, BLACK);
    canvas_component(&c, COMP_MENU, x, y, ICON_W, ICON_H, 0, 0);
    return c;
}

/* a blue glow round cx, cy, as behind the original's sword */
static Canvas
icon_night(int cx, int cy)
{
    Canvas c = canvas_new(ICON_W, ICON_H);
    int x, y;

    for (y = 0; y < ICON_H; ++y)
        for (x = 0; x < ICON_W; ++x) {
            double r = hypot(x - cx, y - cy) + ((x * 5 + y * 3) % 4) * 1.3;
            canvas_dot(&c, x, y, r < 8 ? 0xff005080 : r < 13 ? 0xff002070
                       : r < 20 ? 0xff000060 : BLACK);
        }
    return c;
}

#define PART(argb, shift) ((int) (((argb) >> (shift)) & 0xff))

/* a picture's thing on its background, with a dark edge round it */
static void
icon_put(Canvas *c, Canvas *thing)
{
    static const int next[4][2] = { {0, -1}, {1, 0}, {0, 1}, {-1, 0} };
    int x, y, i;

    for (y = 0; y < ICON_H; ++y)
        for (x = 0; x < ICON_W; ++x)
            if (thing->p[y * ICON_W + x] >> 24)
                for (i = 0; i < 4; ++i)
                    canvas_dot(c, x + next[i][0], y + next[i][1],
                               0xff100400);
    canvas_over(c, thing, 0, 0);
    free(thing->p);
}

/* an axe on its way down */
static Canvas
icon_swing(void)
{
    Canvas c = icon_night(20, 9), axe = canvas_new(ICON_W, ICON_H);
    const double co = cos(-0.86), si = sin(-0.86);
    int x, y;

    for (y = 0; y < ICON_H; ++y)
        for (x = 0; x < ICON_W; ++x) {
            /* along the handle from its end, and across towards the edge */
            double u = (x - 7) * co + (y - 23) * si;
            double v = (x - 7) * si - (y - 23) * co, r = hypot(u, v);
            double a = atan2(v, u), edge = 11 - (u - 20) * (u - 20) * 0.09;
            double half = 3.2 + (v > 0 ? v : 0) * 0.36;

            /* the air behind the blade */
            if (v < -3 && a > -1.05 && r > 15 + 4 * (-a) && r < 25)
                canvas_dot(&c, x, y, a > -0.45 ? 0xffb0b0b0
                           : a > -0.75 ? 0xff008080 : 0xff005080);
            if (u >= -2 && u < 25 && fabs(v) < 1.3)
                canvas_dot(&axe, x, y, u < 5 ? (v < 0 ? 0xffa05020
                           : 0xff602000) : v < -0.2 ? 0xffc07030
                           : v < 0.6 ? 0xffa05020 : 0xff703010);
            if (v > -3 && v < edge && fabs(u - 20) < half)
                canvas_dot(&axe, x, y, v > edge - 1.6 ? 0xfff0f0f0
                           : v > edge - 3.4 ? 0xffb0b0b0
                           : fabs(v) < 1.3 ? 0xfff0a000
                           : u > 20.5 ? 0xff909090 : 0xff606060);
        }
    icon_put(&c, &axe);
    return c;
}

/* a drawn bow */
static Canvas
icon_aim(void)
{
    Canvas c = icon_night(19, 10), bow = canvas_new(ICON_W, ICON_H);
    const double co = cos(-0.6), si = sin(-0.6);
    int x, y;

    for (y = 0; y < ICON_H; ++y)
        for (x = 0; x < ICON_W; ++x) {
            /* along the arrow, and across */
            double u = (x - 15) * co + (y - 13.5) * si;
            double v = -(x - 15) * si + (y - 13.5) * co;
            double r = hypot(u + 6, v), belly = r - 12.5;
            double w = 1.7 - fabs(v) * 0.05;

            if (fabs(v) < 12.4 && u > -6 && fabs(belly) < w)
                canvas_dot(&bow, x, y, fabs(v) < 2.2 ? 0xfff0a000
                           : belly > 0.4 ? 0xffc07030
                           : belly > -0.6 ? 0xffa05020 : 0xff602000);
            /* the string: from both ends to the hand */
            if (u > -11.5 && u < -1 && fabs(fabs(v) - (u + 11) * 1.2) < 0.75)
                canvas_dot(&bow, x, y, 0xffe0d0a0);
            if (fabs(v) < 0.62 && u > -12 && u < 13)
                canvas_dot(&bow, x, y, 0xffe0b070);
            if (u < -8.5 && u > -13.5 && fabs(v) < 2.2 && fabs(v) > 0.5)
                canvas_dot(&bow, x, y, 0xfff00000);
            if (u >= 11.5 && u < 17 && fabs(v) < (17 - u) * 0.55)
                canvas_dot(&bow, x, y, v < 0 ? 0xfff0f0f0 : 0xffb0b0b0);
        }
    icon_put(&c, &bow);
    return c;
}

static Canvas
icon_block(void)
{
    static const Uint32 wood[6] = { 0xff401000, 0xff602000, 0xff803010,
        0xff904010, 0xffa05020, 0xffc07030 };
    Canvas c = icon_night(16, 13);
    int x, y;

    for (y = 0; y < ICON_H; ++y)
        for (x = 0; x < ICON_W; ++x) {
            double dx = x - 15.5, dy = y - 12.5, r = hypot(dx, dy);
            double lit = (-dx - dy) / 17;
            Uint32 v;

            if (r > 12.4)
                continue;
            if (r > 11.6)
                v = BLACK;
            else if (r > 9.2)
                v = lit > 0.62 ? 0xffe0e0e0 : lit > 0.05 ? 0xfff0a000
                    : lit > -0.5 ? 0xffc07030 : 0xff703010;
            else if (r < 3.6)
                v = r > 3 ? 0xff401000 : lit > 0.1 ? 0xffe0e0e0
                    : lit > -0.06 ? 0xfff0a000 : 0xffa05020;
            else if (fabs(r - 6.6) < 0.5
                     && (int) floor(atan2(dy, dx) * 4 / M_PI + 0.5) % 2 == 0)
                v = 0xfff0a000;
            else {
                int i = (int) floor(2.6 + lit * 2.6 + (x + y) % 2 * 0.5
                                    + 0.5);
                if (x % 5 == 0)
                    i = 0;
                v = wood[i < 0 ? 0 : i > 5 ? 5 : i];
            }
            canvas_dot(&c, x, y, v);
        }
    return c;
}

/* a boot, quickly out of the way */
static Canvas
icon_dodge(void)
{
    /* row, from, to, how bright */
    static const Uint8 wind[][4] = { {4, 2, 10, 1}, {8, 5, 11, 2},
        {12, 1, 11, 0}, {16, 4, 10, 1}, {20, 1, 9, 2}
    };
    static const Uint32 air[3] = { 0xff005080, 0xff008080, 0xffb0b0b0 };
    /* by row from the top: first and last pixel */
    static const Uint8 boot[21][2] = { {13, 22}, {13, 22}, {13, 22},
        {14, 21}, {14, 21}, {14, 21}, {14, 21}, {14, 21}, {14, 21},
        {13, 21}, {13, 21}, {13, 22}, {12, 24}, {12, 26}, {12, 28},
        {12, 29}, {12, 30}, {12, 30}, {12, 30}, {12, 30}, {12, 16}
    };
    static const Uint32 hide[5] = { 0xff602000, 0xff803010, 0xffa05020,
        0xffc07030, 0xffe0a060 };
    Canvas c = icon_night(18, 13), thing = canvas_new(ICON_W, ICON_H);
    int x, y, i, k;

    for (i = 0; i < 5; ++i)
        for (x = wind[i][1]; x <= wind[i][2]; ++x)
            canvas_dot(&c, x, wind[i][0], air[x < wind[i][1] + 3 ? 0
                                              : wind[i][3]]);
    for (y = 0; y < 21; ++y)
        for (x = boot[y][0]; x <= boot[y][1]; ++x) {
            if (y < 3)                  /* the turned down top */
                k = x < 16 ? 4 : x < 20 ? 3 : 2;
            else if (y >= 19) {         /* sole and heel */
                canvas_dot(&thing, x, y + 2, 0xff301008);
                continue;
            } else {
                k = x < boot[y][0] + 2 ? 1 : x < boot[y][0] + 4 ? 3
                    : x < boot[y][0] + 6 ? 2 : 1;
                if (y > 12 && x > 17)
                    k = y - 12 < (x - 14) / 3 + 1 ? 4 : y < 17 ? 3 : 1;
                if (y == 3)
                    k = 0;
                if (y > 11 && y < 14 && x < 21)
                    k = y == 12 ? 0 : k;        /* the ankle's fold */
            }
            canvas_dot(&thing, x, y + 2, hide[k]);
        }
    /* a buckle */
    for (y = 0; y < 3; ++y)
        for (x = 0; x < 3; ++x)
            if (x != 1 || y != 1)
                canvas_dot(&thing, 18 + x, 11 + y, 0xfff0a000);
    icon_put(&c, &thing);
    return c;
}

/* the picture lit, and dark for nothing to do */
static void
icon_pair(Canvas *c, int image[2])
{
    int j;

    image[1] = overlay_image_new(c->w, c->h, c->p, PIXEL_ART);
    for (j = 0; j < c->w * c->h; ++j) {
        int v = (PART(c->p[j], 16) * 3 + PART(c->p[j], 8) * 6
                 + PART(c->p[j], 0)) * 58 / 1000 / 16 * 16;
        c->p[j] = BLACK | (Uint32) (v * 0x10101);
    }
    image[0] = canvas_done(c, PIXEL_ART);
}

/* the party bar's map, which the original bar has no picture for */
static const char *map_picture[ICON_H] = {
    "................................",
    "................................",
    ".bbbbb....................bbbbb.",
    "..bbbbbbbbbbbbbbbbbbbbbbbbbbbb..",
    "..bLLLLLLLLLLLLLLLLLLLLacLLpb...",
    "..bPPPPPPPPPPPPPPPPPPPPaaPPPpb..",
    "..bPPPPPwPPPPPwPPPPPPPPaaPPPpb..",
    "..bPPPPwwwPPPwwwPPPPPPPaaPPPpb..",
    "..bPPPmmmnnPmmmnnPPPPPacPPPPpb..",
    "..bPPmmmmnnmmmmnnnPPPPaaPPPPpb..",
    "...bmmmmmnmmmmmnnnnPPaaPPPPpb...",
    "..bmmmmmmnnnnnPPPPPPaaPPPPPPpb..",
    "..bPPPPPPPPPPPPPPPPPacPPPPPPpb..",
    "..bPPPPPgPPPPPPPPPPaaPPPPPPPpb..",
    "..bPPPPggGPPPPPPPPPaaPPrPPPrpb..",
    "..bPPPPgGGPPPPPPrrPaaPPPrPrPpb..",
    "..bPPPgPbPPPPrrPPPPacPPPPrPpb...",
    "...bPggGPPPgPPPPPPPaaPPPrPrPpb..",
    "..bPPgGGPPggGPPPPPPPaaPrPPPrpb..",
    "..bPPPbPPPgGGPPPPPPPaaPPPPPPpb..",
    "..bPPPPPPPPbPPPPPPPPPacPPPPPpb..",
    "..bpppppppppppppppppppaapppppb..",
    "..bbbbbbbbbbbbbbbbbbbbbbbbbbbb..",
    ".bbbbb....................bbbbb.",
    "................................",
    "................................"
};

static Canvas
icon_map(void)
{
    static const char keys[] = ".PLpbmnwacgGrk";
    static const Uint32 inks[] = { 0xff000060, 0xfff0a070, 0xfff8c090,
        0xffc07040, 0xff602808, 0xffa09080, 0xff605040, 0xffe0e0e0,
        0xff2060b0, 0xff60a0e0, 0xff30a030, 0xff106018, 0xffd01010, BLACK };
    Canvas c = canvas_new(ICON_W, ICON_H);
    int x, y;

    for (y = 0; y < ICON_H; ++y)
        for (x = 0; x < ICON_W; ++x)
            canvas_dot(&c, x, y,
                       inks[strchr(keys, map_picture[y][x]) - keys]);
    return c;
}

static void
icons_make(void)
{
    int i;

    for (i = 0; i < ICONS; ++i) {
        Canvas c;

        switch (i) {
            case COMBAT_STYLE_ATTACK:
                c = icon_component(124, 6);
                break;
            case COMBAT_STYLE_DODGE:
                c = icon_dodge();
                break;
            case COMBAT_STYLE_BLOCK:
                c = icon_block();
                break;
            case COMBAT_STYLE_SWING:
                c = icon_swing();
                break;
            case COMBAT_STYLE_AIM:
                c = icon_aim();
                break;
            case ICON_MAGIC:
                c = icon_component(124, 37);
                break;
            case ICON_SKILL:
                c = icon_component(280, 6);
                break;
            case ICON_USE:
                c = icon_component(241, 6);
                break;
            default:
                c = icon_component(280, 37);
                break;
        }
        icon_pair(&c, icon_images[i]);
    }
}


/*
  letters: the menu font's 8x8 ones enlarged eight times with smooth
  outlines (scale2x three times, blurred, cut), white; a wider shape under
  each for text straight on the map
*/

#define LETTER_FIRST 0x20
#define LETTERS      0x60
#define LETTER_COLS  16
#define LETTER_CELL  88         /* the letter's 64 and room for the edge */
#define LETTER_PAD   12
#define LETTER_EDGE  5.0f
#define LETTER_GAP   1.15f      /* between two, in the font's pixels */

static int letter_left[LETTERS], letter_width[LETTERS];

/* 1 where the letter is, n x n to 2n x 2n */
static void
letter_scale2x(const Uint8 *a, int n, Uint8 *b)
{
    int x, y;

#define AT(xx, yy) \
    ((xx) < 0 || (yy) < 0 || (xx) >= n || (yy) >= n ? 0 : a[(yy) * n + (xx)])
    for (y = 0; y < n; ++y)
        for (x = 0; x < n; ++x) {
            int p = AT(x, y), u = AT(x, y - 1), d = AT(x, y + 1);
            int l = AT(x - 1, y), r = AT(x + 1, y);
            Uint8 *q = b + 2 * y * 2 * n + 2 * x;

            q[0] = q[1] = q[2 * n] = q[2 * n + 1] = (Uint8) p;
            if (l != r && u != d) {
                q[0] = (Uint8) (l == u ? l : p);
                q[1] = (Uint8) (u == r ? r : p);
                q[2 * n] = (Uint8) (l == d ? l : p);
                q[2 * n + 1] = (Uint8) (d == r ? r : p);
            }
        }
#undef AT
}

static void
letters_make(void)
{
    const int rows = LETTERS / LETTER_COLS, size = LETTER_CELL;
    Canvas c = canvas_new(LETTER_COLS * size, 2 * rows * size);
    Uint8 a[64 * 64], b[64 * 64];
    float *s = lotr_malloc(size * size * sizeof(float));
    float *t = lotr_malloc(size * size * sizeof(float));
    float kernel[15], sum = 0;
    int i, x, y, k, n, paper;

    for (k = 0; k < 15; ++k)
        sum += kernel[k] = expf(-(k - 7) * (k - 7) / (2 * 2.2f * 2.2f));
    for (k = 0; k < 15; ++k)
        kernel[k] /= sum;
    paper = font[' '] != NULL ? font[' ']->data[0] : 0;

    for (i = 0; i < LETTERS; ++i) {
        const Pixmap *m = font[LETTER_FIRST + i];
        int cx = i % LETTER_COLS * size, cy = i / LETTER_COLS * size;
        int left = 8, right = -1;

        memset(a, 0, sizeof(a));
        if (m != NULL)
            for (y = 0; y < 8 && y < m->height; ++y)
                for (x = 0; x < 8 && x < m->width; ++x)
                    if (m->data[y * m->width + x] != paper) {
                        a[y * 8 + x] = 1;
                        if (x < left)
                            left = x;
                        if (x > right)
                            right = x;
                    }
        /* a longer tail, or smoothing makes a comma a full stop */
        if (LETTER_FIRST + i == ',' || LETTER_FIRST + i == ';')
            a[7 * 8 + 2] = 1;
        letter_left[i] = right < 0 ? 0 : left;
        letter_width[i] = right < 0 ? 3 : right - left + 1;
        if (right < 0)
            continue;
        for (n = 8; n < 64; n *= 2) {
            letter_scale2x(a, n, b);
            memcpy(a, b, 4 * n * n);
        }

        /* blur across, then down */
        for (y = 0; y < size; ++y)
            for (x = 0; x < size; ++x) {
                float v = 0;
                for (k = 0; k < 15; ++k) {
                    int xx = x + k - 7 - LETTER_PAD, yy = y - LETTER_PAD;
                    if (xx >= 0 && yy >= 0 && xx < 64 && yy < 64
                        && a[yy * 64 + xx])
                        v += kernel[k];
                }
                s[y * size + x] = v;
            }
        for (y = 0; y < size; ++y)
            for (x = 0; x < size; ++x) {
                float v = 0;
                for (k = 0; k < 15; ++k)
                    if (y + k - 7 >= 0 && y + k - 7 < size)
                        v += kernel[k] * s[(y + k - 7) * size + x];
                v = (v * 255 - 88) * 4 / 255;
                t[y * size + x] = v < 0 ? 0 : v > 1 ? 1 : v;
            }

        /* the edge: everything within LETTER_EDGE of the letter */
        memset(s, 0, size * size * sizeof(float));
        for (y = 0; y < size; ++y)
            for (x = 0; x < size; ++x) {
                int dx, dy, r = (int) LETTER_EDGE + 1;
                float v = t[y * size + x];

                canvas_dot(&c, cx + x, cy + y,
                           (Uint32) (v * 255 + 0.5f) << 24 | 0xffffff);
                if (v <= 0)
                    continue;
                for (dy = -r; dy <= r; ++dy)
                    for (dx = -r; dx <= r; ++dx) {
                        float w = LETTER_EDGE + 0.5f
                            - sqrtf((float) (dx * dx + dy * dy));
                        int xx = x + dx, yy = y + dy;

                        w = (w > 1 ? 1 : w) * v;
                        if (xx >= 0 && yy >= 0 && xx < size && yy < size
                            && w > s[yy * size + xx])
                            s[yy * size + xx] = w;
                    }
            }
        for (y = 0; y < size; ++y)
            for (x = 0; x < size; ++x)
                canvas_dot(&c, cx + x, rows * size + cy + y, (Uint32)
                           (s[y * size + x] * 255 + 0.5f) << 24 | 0xffffff);
    }
    free(s);
    free(t);
    letters_image = canvas_done(&c, 1);
}

/* width of a text in units; size: that of the font's 8 pixels, in fifths
   of a unit */
static float
text_width(const char *text, float size)
{
    float w = 0;

    for (; *text; ++text) {
        int i = (Uint8) *text - LETTER_FIRST;
        if (i >= 0 && i < LETTERS)
            w += (letter_width[i] + LETTER_GAP) * size / 40;
    }
    return w;
}

/* origin of the units on the screen, game pixels: a wider screen has the
   original's 320 in its middle */
static float
origin_x(void)
{
    return (screen_width - SCREEN_WIDTH) / 2.0f;
}

static void
unit_picture(int id, float x, float y, float w, float h, Uint32 argb)
{
    overlay_picture(OVERLAY_TOP, id, 0, 0, 0, 0, origin_x() + x * UNIT,
                    y * UNIT, w * UNIT, h * UNIT, argb);
}

static void
unit_rect(float x, float y, float w, float h, Uint32 argb)
{
    overlay_rect(OVERLAY_TOP, origin_x() + x * UNIT, y * UNIT, w * UNIT,
                 h * UNIT, argb);
}

/* align 0 from x, 0.5 round it, 1 up to it; edged: black round it */
static void
write_text(const char *text, float x, float y, float size, Uint32 ink,
           float align, int edged)
{
    /* letters keep their shape: units are taller on a 4:3 picture */
    float sx = size / 5, sy = size / (lotr_aspect_43() ? 6 : 5.4f);
    float at = x - text_width(text, size) * align;
    int pass;

    for (pass = edged ? 0 : 1; pass < 2; ++pass) {
        float xx = at;
        const char *p;

        for (p = text; *p; ++p) {
            int i = (Uint8) *p - LETTER_FIRST;

            if (i < 0 || i >= LETTERS)
                continue;
            if (*p != ' ')
                overlay_picture(OVERLAY_TOP, letters_image,
                    i % LETTER_COLS * LETTER_CELL,
                    (i / LETTER_COLS + (pass ? 0 : LETTERS / LETTER_COLS))
                    * LETTER_CELL, LETTER_CELL, LETTER_CELL,
                    origin_x() + UNIT * (xx - letter_left[i] * sx / 8
                                         - LETTER_PAD * sx / 64),
                    UNIT * (y - LETTER_PAD * sy / 64),
                    UNIT * sx * LETTER_CELL / 64,
                    UNIT * sy * LETTER_CELL / 64,
                    pass ? ink : (ink & 0xff000000) | 0x180400);
            xx += (letter_width[i] + LETTER_GAP) * sx / 8;
        }
    }
}


float
fight_ui_text_width(const char *text, float size)
{
    if (letters_image == 0)
        letters_make();
    return text_width(text, size * 5 / UNIT) * UNIT;
}


void
fight_ui_text(const char *text, float x, float y, float size, Uint32 ink)
{
    if (letters_image == 0)
        letters_make();
    write_text(text, (x - origin_x()) / UNIT, y / UNIT, size * 5 / UNIT, ink,
               0, 0);
}


/*
  faces
*/

/* a creature's own sprite on grass, facing left */
static Canvas
creature_canvas(const Character *c)
{
    const int w = 34, h = 29;
    Canvas out = canvas_new(w, h), all = canvas_new(96, 96);
    int i, x, y, x0 = 96, y0 = 96, x1 = -1, y1 = -1, sw, sh;
    float k;

    canvas_rect(&out, 0, 0, w, h, 0xff205800);
    for (i = 0; i < w * h / 14; ++i)
        canvas_dot(&out, i * 37 % w, i * 53 % h,
                   i % 2 ? 0xff287000 : 0xff184800);

    /* big ones come in two halves, one below the other */
    for (i = 0; i < 2; ++i) {
        Shape *shape = c->shapes[CHARACTER_STAY + 6 * i];
        Pixmap *m;

        if (shape == NULL || (i && !c->composite_shape))
            continue;
        m = shape->pixmaps[CHARACTER_LEFT] != NULL
            ? shape->pixmaps[CHARACTER_LEFT] : shape->pixmaps[0];
        if (m != NULL)
            canvas_pixmap(&all, m, main_palette, 0, 0, m->width, m->height,
                          0, i ? m->height : 0);
    }
    for (y = 0; y < all.h; ++y)
        for (x = 0; x < all.w; ++x)
            if (all.p[y * all.w + x] >> 24) {
                x0 = x < x0 ? x : x0;
                y0 = y < y0 ? y : y0;
                x1 = x > x1 ? x : x1;
                y1 = y > y1 ? y : y1;
            }
    if (x1 >= 0) {
        sw = x1 - x0 + 1;
        sh = y1 - y0 + 1;
        k = 1;
        if (sw > w || sh > h)
            k = fmaxf((float) sw / w, (float) sh / h);
        for (y = 0; y < h; ++y)
            for (x = 0; x < w; ++x) {
                int sx = (int) floorf((x + 0.5f - w / 2.0f) * k + sw / 2.0f);
                int sy = (int) floorf((y + 0.5f - h / 2.0f) * k + sh / 2.0f);
                Uint32 v;

                if (sx < 0 || sy < 0 || sx >= sw || sy >= sh)
                    continue;
                v = all.p[(y0 + sy) * all.w + x0 + sx];
                if (v >> 24)
                    canvas_dot(&out, x, y, v);
            }
    }
    free(all.p);
    return out;
}

static int
letter_index(char c)
{
    return c >= 'a' ? c - 'a' : 26 + c - 'A';
}

static void
face_draw(const Character *c, float x, float y, float w, float h, int alpha)
{
    /* the original has a portrait for every creature; its last one only
       says "Not drawn yet": their sprite then */
    Portrait *p = c->portrait == PORTRAIT_NOT_DRAWN ? NULL
        : portrait_get(c->portrait);
    int enemy = p == NULL || p->pixmap == NULL;
    /* (the dogs have the wolf's: theirs is ours) */
    int dog = c->type_id == 0x03 || c->type_id == 0x84;
    int id = dog ? -1 : enemy ? c->type_id : c->portrait;
    float sx, sy, sw, sh;
    int i;

    for (i = 0; i < faces_n; ++i)
        if (faces[i].enemy == enemy && faces[i].id == id)
            break;
    if (i == faces_n) {
        Canvas canvas;

        if (faces_n == FACES_MAX)
            return;
        if (dog) {
            canvas = canvas_new(DOG_W, DOG_H);
            for (i = 0; i < DOG_W * DOG_H; ++i)
                canvas.p[i] =
                    dog_colours[letter_index(dog_face[i / DOG_W][i % DOG_W])];
            i = faces_n;
        } else if (!enemy && p->pixmap->width > 0 && p->pixmap->height > 0) {
            canvas = canvas_new(p->pixmap->width, p->pixmap->height);
            canvas_pixmap(&canvas, p->pixmap, p->palette->colors, 0, 0,
                          canvas.w, canvas.h, 0, 0);
        } else
            canvas = creature_canvas(c);
        faces[i].w = canvas.w;
        faces[i].h = canvas.h;
        faces[i].enemy = enemy;
        faces[i].id = id;
        faces[i].image = canvas_done(&canvas, PIXEL_ART);
        ++faces_n;
    }

    /* the middle of it, in the shape asked for */
    sw = faces[i].w;
    sh = faces[i].h;
    if (sw * h > sh * w) {
        sx = (sw - sh * w / h) / 2;
        sw = sh * w / h;
        sy = 0;
    } else {
        sy = (sh - sw * h / w) / 2;
        sh = sw * h / w;
        sx = 0;
    }
    overlay_picture(OVERLAY_TOP, faces[i].image, sx, sy, sw, sh,
                    origin_x() + x * UNIT, y * UNIT, w * UNIT, h * UNIT,
                    (Uint32) alpha << 24 | 0xffffff);
}


void
fight_ui_face(const Character *c, float x, float y, float w, float h)
{
    face_draw(c, (x - origin_x()) / UNIT, y / UNIT, w / UNIT, h / UNIT, 255);
}


/*
  names
*/

static void
fighter_name(const Character *c, char *buf, size_t size)
{
    int len = 0, party = game_in_party((Character *) c), i;

    while (len < (int) sizeof(c->name) && c->name[len]
           && !(party && len > 0 && c->name[len] == ' '))
        ++len;
    while (len > 0 && c->name[len - 1] == ' ')
        --len;
    i = c->id - 0x100;
    if (!party && i >= 0 && i < 16 && enemy_numbers[i])
        snprintf(buf, size, "%.*s %d", len, c->name, enemy_numbers[i]);
    else
        snprintf(buf, size, "%.*s", len, c->name);
}


static Uint32
life_ink(const Character *c)
{
    /* (c may be the party bar's copy of a member) */
    if (combat_get_enemy(c->id) != NULL || c->life < 6)
        return 0xffd93a24;
    return 2 * c->life <= c->end ? 0xfff0a000 : 0xff5fae2c;
}

static float
life_part(const Character *c)
{
    float v = c->end > 0 ? (float) c->life / c->end : 0;

    return v < 0 ? 0 : v > 1 ? 1 : v;
}


/*
  what the engine reports
*/

void
fight_ui_say(const char *text)
{
    int i;

    for (i = 0; i + 1 < LOG_LINES; ++i)
        memcpy(log_lines[i], log_lines[i + 1], LOG_SIZE);
    snprintf(log_lines[LOG_LINES - 1], LOG_SIZE, "%s", text);
}


static void
fight_ui_float(const Character *c, const char *text, Uint32 ink)
{
    int i, best = 0;

    for (i = 0; i < FLOATS; ++i)
        if (floats[i].age > floats[best].age)
            best = i;
    floats[best].x = 2 * c->x + 13;
    floats[best].y = 2 * c->y + 9;
    snprintf(floats[best].text, sizeof(floats[best].text), "%s", text);
    floats[best].ink = ink;
    floats[best].age = 0;
}


void
fight_ui_healed(const Character *who, int life)
{
    char text[12];

    if (!fight_ui_on())
        return;
    snprintf(text, sizeof(text), "%d", life);
    fight_ui_float(who, text, 0xff80e040);
}


/* out cold they lose 1 life a round, and nobody would know that there is
   still time to heal them */
static void
say_rounds_left(const Character *who)
{
    char name[32], line[LOG_SIZE];

    fighter_name(who, name, sizeof(name));
    snprintf(line, sizeof(line), "%s has %d round%s to live.", name,
             who->life, who->life == 1 ? "" : "s");
    fight_ui_say(line);
}

void
fight_ui_bleeds(const Character *who)
{
    if (!fight_ui_on())
        return;
    fight_ui_float(who, "-1", 0xfff04020);
    say_rounds_left(who);
}


void
fight_ui_attacked(const Character *who, const Character *whom, int hit,
                  int damage)
{
    char a[32], b[32], line[LOG_SIZE], number[12];

    if (!fight_ui_on())
        return;
    fighter_name(who, a, sizeof(a));
    fighter_name(whom, b, sizeof(b));
    if (!hit) {
        fight_ui_float(whom, "miss", 0xfff0e0b0);
        snprintf(line, sizeof(line), "%s misses %s.", a, b);
    } else if (damage <= 0) {
        fight_ui_float(whom, "0", 0xfff0e0b0);
        snprintf(line, sizeof(line), "%s hits %s but does no harm.", a, b);
    } else {
        snprintf(number, sizeof(number), "-%d", damage);
        fight_ui_float(whom, number, 0xfff04020);
        if (whom->life <= 0)
            snprintf(line, sizeof(line), "%s hits for %d and kills %s.", a,
                     damage, b);
        else if (whom->life < 6 && game_in_party((Character *) whom))
            snprintf(line, sizeof(line), "%s knocks %s out cold.", a, b);
        else
            snprintf(line, sizeof(line), "%s hits %s for %d.", a, b, damage);
    }
    fight_ui_say(line);
    if (hit && damage > 0 && whom->life > 0 && whom->life < 6
        && game_in_party((Character *) whom))
        say_rounds_left(whom);
}


void
fight_ui_start(Character **enemies, int n)
{
    int i, j, same, before;

    memset(log_lines, 0, sizeof(log_lines));
    memset(enemy_numbers, 0, sizeof(enemy_numbers));
    for (i = 0; i < FLOATS; ++i)
        floats[i].age = FLOAT_LIFE;
    notice_time = 0;
    list_close();
    tiles_start(enemies, n);
    for (i = 0; i < n; ++i) {
        same = before = 0;
        for (j = 0; j < n; ++j)
            if (!strncmp(enemies[i]->name, enemies[j]->name,
                         sizeof(enemies[i]->name))) {
                ++same;
                before += j < i;
            }
        j = enemies[i]->id - 0x100;
        if (same > 1 && j >= 0 && j < 16)
            enemy_numbers[j] = before + 1;
    }
}


static void
fight_ui_notice(const char *text)
{
    snprintf(notice, sizeof(notice), "%s", text);
    notice_time = 30;
}


/*
  the pointer
*/

/* the tile of whose turn it is: left and bottom in units, width in game
   pixels */
#define TURN_X      6
#define TURN_BOTTOM 313
#define TURN_W      46.0f

/* pictures of the row, units */
#define ICON_X    92             /* the row is centred */
#define ICON_Y    286
#define ICON_STEP 36
static float
icon_x(int i)
{
    return ICON_X + ICON_STEP * i + (i >= COMBAT_STYLES ? 7 : 0);
}

void
fight_ui_icon_area(int i, int *x, int *y, int *w, int *h)
{
    *x = (int) ceilf(origin_x() + icon_x(i) * UNIT);
    *y = (int) ceilf(ICON_Y * UNIT);
    *w = (int) (ICON_W * UNIT);
    *h = (int) (ICON_H * UNIT);
}

static int
icon_at(int x, int y)
{
    float ux = (x + 0.5f - origin_x()) / UNIT, uy = (y + 0.5f) / UNIT;
    int i;

    if (uy < ICON_Y - 5 || uy >= ICON_Y + ICON_H + 3)
        return -1;
    for (i = 0; i < ICONS; ++i)
        if (ux >= icon_x(i) - 2 && ux < icon_x(i) + ICON_W + 2)
            return i;
    return -1;
}

static int
icon_usable(int i, const Character *c)
{
    switch (i) {
        case ICON_MAGIC:
            return c->spells_num > 0;
        case ICON_SKILL:
            return c->skills_num > 0;
        case ICON_USE:
            return c->items_num > 0;
        case ICON_END:
            return 1;
        default:
            return combat_style_allowed(c, i);
    }
}

/* tiles: the party bar's slots (partybar.c), game pixels; others are made
   bigger or smaller as a whole */
#define TILE_W     28.0f
#define TILE_H     31.0f
#define TILE_GAP   2.0f
#define TILE_FACE_W 24
#define TILE_FACE_H 19
#define ORDER_X    ((float) PARTY_BAR_EDGE)     /* as the party bar's */
#define ORDER_Y    ((float) PARTY_BAR_EDGE)
#define ORDER_BOTTOM ((ORDER_Y + TILE_H) / UNIT)        /* units */

#define ORDER_MAX  32
#define ORDER_LEAST 14.0f       /* a tile's least width */

/* everyone in the row along the top, from its left; step: from tile to
   tile, game pixels (closer and smaller when there are many) */
static int
order_list(Character **list, float *step)
{
    float room = screen_width - 2 * ORDER_X + TILE_GAP;
    int max = (int) (room / (ORDER_LEAST + TILE_GAP));
    int n = combat_order(list, max > ORDER_MAX ? ORDER_MAX : max);

    *step = TILE_W + TILE_GAP;
    if (n * *step > room)
        *step = room / n;
    return n;
}

/* is the row at x, y? who: whose tile, or NULL */
static int
order_at(int x, int y, Character **who)
{
    Character *list[ORDER_MAX];
    float step, h;
    int i, n = order_list(list, &step);

    *who = NULL;
    h = TILE_H * (step - TILE_GAP) / TILE_W;
    if (n == 0 || y + 0.5f >= ORDER_Y + h + 1
        || x + 0.5f >= ORDER_X + n * step)
        return 0;
    i = x + 0.5f < ORDER_X ? 0 : (int) ((x + 0.5f - ORDER_X) / step);
    if (i < n)
        *who = list[i];
    return 1;
}

/* the i-th tile of the row, in screen pixels: 0 if there is none (tests) */
int
fight_ui_order_area(int i, int *x, int *y, int *w, int *h)
{
    Character *list[ORDER_MAX];
    float step;

    if (i < 0 || i >= order_list(list, &step))
        return 0;
    *x = (int) ceilf(ORDER_X + i * step);
    *y = (int) ORDER_Y;
    *w = (int) (step - TILE_GAP);
    *h = (int) (TILE_H * (step - TILE_GAP) / TILE_W);
    return 1;
}

/* an enemy under the pointer (or whose face is), else the cell there */
static Character *
target_at(int x, int y, int *cx, int *cy)
{
    int box[4], id, mx, my;
    Character *c;

    *cx = *cy = -1;
    if (order_at(x, y, &c))
        return c != NULL && !game_in_party(c) && c->life > 0 ? c : NULL;
    id = map_character_hover(x, y, box);
    if (id >= 0 && combat_get_enemy(id) != NULL)
        return combat_get_enemy(id);
    if (map_screen_to_map(x, y, &mx, &my)) {
        /* a cell's ground is 13, 9 from the point its character has */
        mx -= 13 - 4;
        my -= 9 - 4;
        if (mx >= 0 && my >= 0) {
            *cx = mx / 8;
            *cy = my / 8;
        }
    }
    return NULL;
}

/* the faces take no clicks for the map below */
static int
covered(int x, int y)
{
    Character *c;

    if (order_at(x, y, &c))
        return c == NULL || game_in_party(c) || c->life <= 0;
    else {
        float ux = (x + 0.5f - origin_x()) / UNIT, uy = (y + 0.5f) / UNIT;

        return ux >= TURN_X - 2 && ux < TURN_X + TURN_W / UNIT + 2
            && uy >= TURN_BOTTOM - TURN_W * TILE_H / TILE_W / UNIT - 2;
    }
}


static int
fight_ui_shown(void)
{
    return fight_ui_on() && gui_mode() == MAIN_MENU;
}


int
fight_ui_on(void)
{
    return fight_ui_enabled && components != NULL && combat_get_mode();
}


/*
  the scroll over the pictures: spells, skills or items of whose turn it
  is, what each does in a fight, and those that do something can be chosen
*/

#define ROWS_MAX   11
#define LIST_PAGE  9            /* things at a time if over ten (ponies) */
#define LIST_X     100          /* the paper */
#define LIST_W     362
#define LIST_BOTTOM 281
#define ROW_H      18
#define LIST_HEAD  26           /* roll and title */
#define LIST_FOOT  11

typedef struct {
    char name[32], text[64];
    int usable;
    int index;                  /* in their list, or: */
#define ROW_DROP   -1           /* the last row of Use */
#define ROW_MORE   -2           /* the next page of it */
} Row;

/* forgets a scroll left open by a turn that is over */
static void
list_check(void)
{
    if (combat_is_busy() || combat_get_active() != list_owner)
        list_close();
}

static void
row_spell(Row *row, const Character *c, int spell)
{
    int least, most, word = object_name(spell)[0] == '!';

    snprintf(row->name, sizeof(row->name), "%s",
             object_name(spell) + word);
    row->usable = 1;
    switch (combat_spell(spell, &least, &most)) {
        case COMBAT_SPELL_DAMAGE:
            snprintf(row->text, sizeof(row->text), "%d-%d damage to one foe",
                     least, most);
            break;
        case COMBAT_SPELL_HEAL:
            snprintf(row->text, sizeof(row->text),
                     "%d-%d life to all others", least, most);
            break;
        case COMBAT_SPELL_LIGHT:
            snprintf(row->text, sizeof(row->text), "Light (takes no time)");
            break;
        case COMBAT_SPELL_BANISH:
            snprintf(row->text, sizeof(row->text),
                     "One Nazgul flees (once)");
            break;
        default:
            snprintf(row->text, sizeof(row->text), "No use in a fight");
            row->usable = 0;
            break;
    }
    if (row->usable && !combat_can_cast(c, spell)) {
        snprintf(row->text, sizeof(row->text), "Too little life left");
        row->usable = 0;
    }
}

static void
row_skill(Row *row, int skill)
{
    snprintf(row->name, sizeof(row->name), "%s", object_name(skill));
    row->usable = 1;
    if (spot_has_action(game_get_actual_spot(), SPOT_ACTION_SKILL, skill,
                        0xff)) {
        snprintf(row->text, sizeof(row->text), "Use it here");
        return;
    }
    if (skill == 0x48) {
        snprintf(row->text, sizeof(row->text), "Climb where others can't");
        return;
    }
    row->usable = 0;            /* the rest work by themselves */
    snprintf(row->text, sizeof(row->text), "%s",
             skill == 0x40 ? "Bare hands hit 12% more"
             : skill == 0x41 ? "Swords hit 12% more (Block)"
             : skill == 0x42 ? "Axes hit 12% more (Swing)"
             : skill == 0x43 ? "Maces hit 12% more"
             : skill == 0x44 ? "Flails hit 12% more"
             : skill == 0x45 ? "Bows hit 12% more (Aim)"
             : skill == 0x46 ? "Foes hit 3% less (Dodge)"
             : "No use in a fight");
}

static void
row_item(Row *row, const Character *c, int index)
{
    int item = c->items[index], used = c->item_used[index], least, most;
    char *text = row->text;
    size_t size = sizeof(row->text);

    snprintf(row->name, sizeof(row->name), "%s", object_name(item));
    row->usable = 1;
    if (spot_has_action(game_get_actual_spot(), SPOT_ACTION_OBJECT, item,
                        0xff))
        snprintf(text, size, "Use it here");
    else if (object_is_weapon(item)) {
        combat_weapon_damage(c, item, &least, &most);
        if (object_weapon_weight(item) > c->str) {
            snprintf(text, size, "Too heavy");
            row->usable = 0;
        } else
            snprintf(text, size, "%d-%d damage%s", least, most,
                     used ? " (in hand)" : item == OBJECT_TORCH
                     ? " and light" : "");
    } else if (object_is_armour(item))
        snprintf(text, size, "Hits do %d less%s",
                 object_armour_reduced(item), used ? " (worn)" : "");
    else if (object_is_shield(item))
        snprintf(text, size, "Foes hit %d%% less%s",
                 object_defence(item),
                 used ? " (in hand)" : "");
    else if (object_is_ring(item))
        snprintf(text, size, used ? "Take it off (worn)"
                 : "Put it on: 1 will");
    else if (object_food_value(item) > 0) {
        if (character_is_full(c, item)) {
            snprintf(text, size, item == OBJECT_ALE ? "Not thirsty yet"
                     : "Not hungry yet");
            row->usable = 0;
        } else if (c->life >= c->end) {
            snprintf(text, size, "Not hurt");
            row->usable = 0;
        } else
            snprintf(text, size, "%s: %d life",
                     item == OBJECT_ALE ? "Drink" : "Eat",
                     object_food_value(item));
    } else if (item == OBJECT_ATHELAS) {
        int does = character_athelas(c);

        snprintf(text, size, does == ATHELAS_HEALS ? "Heals all 1-6"
                 : does == ATHELAS_NO_LORE ? "Needs herb lore"
                 : "Nobody is hurt");
        row->usable = does == ATHELAS_HEALS;
    } else {
        snprintf(text, size, "No use in a fight");
        row->usable = 0;
    }
}

/* what an item is good for, for their sheet: without what the sheet says
   itself, and nothing if it is no use in a fight */
void
fight_ui_item_text(const Character *c, int index, char *buf, size_t size)
{
    Row row;
    char *end;

    row_item(&row, c, index);
    if (!strcmp(row.text, "No use in a fight"))
        row.text[0] = 0;
    end = strstr(row.text, " (");
    if (end != NULL)
        *end = 0;
    snprintf(buf, size, "%s", row.text);
}

static int
list_rows(Row *rows)
{
    const Character *c = combat_get_active();
    int i, n = 0;

    list_check();
    if (list_open == LIST_MAGIC)
        for (i = 0; i < c->spells_num && i < 10; ++i)
            row_spell(rows + n++, c, c->spells[i]);
    else if (list_open == LIST_SKILL) {
        for (i = 0; i < c->skills_num && i < 10; ++i)
            row_skill(rows + n++, c->skills[i]);
    } else if (list_open == LIST_USE) {
        if (list_first >= c->items_num)
            list_first = 0;
        for (i = list_first; i < c->items_num
             && n < (c->items_num > 10 ? LIST_PAGE : 10); ++i)
            row_item(rows + n++, c, i);
    }
    for (i = 0; i < n; ++i)
        rows[i].index = (list_open == LIST_USE ? list_first : 0) + i;
    if (list_open == LIST_USE) {
        if (c->items_num > 10) {
            snprintf(rows[n].name, sizeof(rows[n].name), "Next things");
            snprintf(rows[n].text, sizeof(rows[n].text), "%d-%d of %d shown",
                     list_first + 1, list_first + n, c->items_num);
            rows[n].usable = 1;
            rows[n++].index = ROW_MORE;
        }
        snprintf(rows[n].name, sizeof(rows[n].name), "Drop or trade");
        rows[n].text[0] = 0;
        rows[n].usable = 1;
        rows[n++].index = ROW_DROP;
    }
    return n;
}

static int
list_top(int rows)
{
    return LIST_BOTTOM - LIST_FOOT - LIST_HEAD - ROW_H * rows;
}

/* row at x, y; -1 elsewhere on the scroll, -2 not on it */
static int
row_at(int x, int y, int rows)
{
    float ux = (x + 0.5f - origin_x()) / UNIT, uy = (y + 0.5f) / UNIT;
    float at = (uy - list_top(rows) - LIST_HEAD) / ROW_H;

    if (ux < LIST_X - 8 || ux >= LIST_X + LIST_W + 8
        || uy < list_top(rows) || uy >= LIST_BOTTOM)
        return -2;
    return at < 0 || at >= rows ? -1 : (int) at;
}

int
fight_ui_row_area(int i, int *x, int *y, int *w, int *h)
{
    Row rows[ROWS_MAX];
    int n;

    if (!fight_ui_on() || i < 0 || i >= (n = list_rows(rows)))
        return 0;
    *x = (int) ceilf(origin_x() + LIST_X * UNIT);
    *y = (int) ceilf((list_top(n) + LIST_HEAD + i * ROW_H) * UNIT);
    *w = (int) (LIST_W * UNIT);
    *h = (int) (ROW_H * UNIT);
    return 1;
}

static void
list_show(int which)
{
    int old = list_open;

    list_close();
    if (combat_is_busy() || old == which)
        return;
    list_open = which;
    list_first = 0;
    list_owner = combat_get_active();
}

static void
row_choose(const Row *row)
{
    Character *c = combat_get_active();
    int least, most, which = list_open, kind;

    if (!row->usable)
        return;
    if (row->index == ROW_MORE)
        list_first += LIST_PAGE;        /* list_rows() begins anew */
    else if (row->index == ROW_DROP) {
        list_close();
        dialog_use_main_show();
    } else if (which == LIST_MAGIC) {
        list_close();
        kind = combat_spell(c->spells[row->index], &least, &most);
        if (kind == COMBAT_SPELL_DAMAGE || kind == COMBAT_SPELL_BANISH)
            aim_spell = row->index;
        else
            combat_cast(row->index, NULL);
    } else if (which == LIST_SKILL) {
        list_close();
        gui_do_skill(c->skills[row->index]);
    } else if (gui_do_item(c, row->index))
        list_close();
}

static int
style_choose(int style)
{
    Character *c = combat_get_active();

    if (combat_is_busy() || !combat_style_allowed(c, style))
        return 0;
    if (style == COMBAT_STYLE_DODGE) {
        char name[32], line[LOG_SIZE];

        fighter_name(c, name, sizeof(name));
        snprintf(line, sizeof(line), "%s dodges.", name);
        fight_ui_say(line);
        combat_dodge();
    } else
        c->fight_style = style;
    return 1;
}


int
fight_ui_key(int key)
{
    Row rows[ROWS_MAX];
    int n, i;

    if (!fight_ui_shown())
        return 0;
    list_check();
    if (key == 'm' || key == 's' || key == 'u') {
        i = key == 'm' ? ICON_MAGIC : key == 's' ? ICON_SKILL : ICON_USE;
        if (icon_usable(i, combat_get_active()))
            list_show(LIST_MAGIC + i - ICON_MAGIC);
        return 1;
    }
    if (list_open || aim_spell >= 0) {
        if (key == 'x' || key == ' ') {
            list_close();
            return 1;
        }
        n = list_rows(rows);
        i = key == 'd' && list_open == LIST_USE ? n - 1
            : key == 'n' && n > 1 && rows[n - 2].index == ROW_MORE ? n - 2
            : key == '0' ? 9 : key >= '1' && key <= '9' ? key - '1' : -1;
        if (i >= 0) {
            if (i < n && (key == 'd' || key == 'n' || rows[i].index >= 0))
                row_choose(rows + i);
            return 1;
        }
    }
    if (key < '1' || key > '0' + COMBAT_STYLES)
        return 0;
    style_choose(key - '1');
    return 1;
}


int
fight_ui_listing(void)
{
    return fight_ui_shown() && (list_open || aim_spell >= 0);
}


void
fight_ui_back(void)
{
    if (fight_ui_shown())
        list_close();
}


int
fight_ui_click(int x, int y)
{
    Row rows[ROWS_MAX];
    Character *enemy;
    int i, n, cx, cy, spell;

    if (combat_is_busy())
        return 0;
    if ((n = list_rows(rows)) > 0 && (i = row_at(x, y, n)) > -2) {
        if (i >= 0)
            row_choose(rows + i);
        return 0;
    }
    if ((i = icon_at(x, y)) >= 0) {
        if (!icon_usable(i, combat_get_active()))
            return 0;           /* the line above says why */
        if (i >= ICON_MAGIC && i <= ICON_USE) {
            list_show(LIST_MAGIC + i - ICON_MAGIC);
            return 0;
        }
        list_close();
        if (i < COMBAT_STYLES)
            style_choose(i);
        return i == ICON_END ? 'x' : 0;
    }
    if (n > 0) {
        list_close();           /* beside the scroll */
        return 0;
    }
    if (covered(x, y))
        return 0;
    enemy = target_at(x, y, &cx, &cy);
    if (aim_spell >= 0) {
        spell = combat_get_active()->spells[aim_spell];
        if (enemy == NULL)
            fight_ui_notice("Click a foe. Right click: back.");
        else if (!combat_spell_target(spell, enemy))
            fight_ui_notice("That name means nothing to it.");
        else {
            i = aim_spell;
            list_close();
            combat_cast(i, enemy);
        }
        return 0;
    }
    if (!combat_plan(cx, cy, enemy)
        && (enemy != NULL || cx != combat_get_active()->x / 4
            || cy != combat_get_active()->y / 4))
        fight_ui_notice(enemy != NULL ? "Too far away this turn."
                        : "Out of reach this turn.");
    else
        notice_time = 0;
    return 0;
}


int
fight_ui_hand(void)
{
    CombatReach reach;
    Row rows[ROWS_MAX];
    Character *enemy;
    int x, y, i, n, cx, cy;

    if (!fight_ui_shown() || combat_is_busy()
        || !lotr_mouse_position(&x, &y))
        return 0;
    if ((n = list_rows(rows)) > 0 && (i = row_at(x, y, n)) > -2)
        return i >= 0 && rows[i].usable;
    if ((i = icon_at(x, y)) >= 0)
        return icon_usable(i, combat_get_active());
    if (n > 0 || covered(x, y))
        return 0;
    enemy = target_at(x, y, &cx, &cy);
    if (aim_spell >= 0)
        return enemy != NULL && combat_spell_target(
            combat_get_active()->spells[aim_spell], enemy);
    combat_reach(&reach);
    return enemy != NULL ? combat_attack_cell(&reach, enemy, &cx, &cy)
        : combat_reach_steps(&reach, cx, cy) > 0;
}


/*
  drawing
*/

/* a round ring, tinted when shown */
static void
ring_make(void)
{
    Canvas c = canvas_new(128, 128);
    int x, y;

    for (y = 0; y < 128; ++y)
        for (x = 0; x < 128; ++x) {
            float d = 4.5f - fabsf(hypotf(x - 63.5f, y - 63.5f) - 57);
            d = d < 0 ? 0 : d > 1 ? 1 : d;
            canvas_dot(&c, x, y, (Uint32) (d * 255) << 24 | 0xffffff);
        }
    ring_image = canvas_done(&c, 1);
}

static void
ring_draw(float x, float y, float w, float h, Uint32 argb)
{
    overlay_picture(OVERLAY_GROUND, ring_image, 0, 0, 0, 0, x - w / 2,
                    y - h / 2, w, h, argb);
}

/* the ring round somebody's feet, sx, sy on from their place */
static void
ring_round(const Character *c, float sx, float sy, float w, float h,
           Uint32 argb)
{
    /* the original draws wolves and dogs (shape 1) well to the left of
       where they stand: up, right, down, left */
    static const float wolf[4][2] =
        { {-14, -5}, {-7, 1}, {-14, -5}, {-7, 1} };
    /* and the Balrog, twice as large, to the right of it or below */
    static const float large[4][2] =
        { {17, 0}, {-5, 25}, {17, 0}, {-3, 21} };

    if (c->composite_shape) {
        sx += large[c->direction & 3][0];
        sy += large[c->direction & 3][1];
        w *= 1.5f;
        h *= 1.5f;
    }
    if (c->shape_id == 1) {
        sx += wolf[c->direction & 3][0];
        sy += wolf[c->direction & 3][1];
    }
    ring_draw(2 * c->x + 13 + sx, 2 * c->y + 9.5f + sy, w, h, argb);
}

/* the map pixel at the screen's top left */
/* how far on to the next tick the frame is that is shown (0: at a tick) */
static float between = 0;

/* whose turn it is moves on between ticks, as the figures do: how far */
static void
between_shift(const Character *c, float *x, float *y)
{
    int dx = 0, dy = 0;

    if (between > 0 && c == combat_get_active())
        character_next_move((Character *) c, &dx, &dy);
    *x = dx * between;
    *y = dy * between;
}

static void
map_origin(int *x, int *y)
{
    int vx, vy, vw, vh;

    map_view_area(&vx, &vy, &vw, &vh);
    if (!map_screen_to_map(vx, vy, x, y))
        *x = *y = 0;
    *x -= vx;
    *y -= vy;
}

/* what is lit on the ground at a cell: 0 nothing, 1 can attack from
   there, 2 can only walk there, 3 leaves the fight */
static int
cell_kind(const CombatReach *reach, int cx, int cy)
{
    int n = combat_reach_steps(reach, cx, cy);

    if (n <= 0)
        return 0;
    if (!combat_cell_in_area(cx, cy))
        return 3;
    return combat_can_attack_after(n) ? 1 : 2;
}

/* what the pointer is on: the enemy or cell it would act on */
typedef struct {
    int on;                     /* the pointer is over the fight */
    int icon;                   /* or -1 */
    Character *enemy;
    int can;                    /* it can be attacked this turn */
    int cx, cy;                 /* the cell; to attack from, if can */
    int spell;                  /* to cast at them, or -1 */
} Aim;

static Aim
aim_get(const CombatReach *reach)
{
    Aim aim;
    Row rows[ROWS_MAX];
    int x, y;

    memset(&aim, 0, sizeof(aim));
    aim.icon = -1;
    list_check();
    aim.spell = aim_spell >= 0 ? combat_get_active()->spells[aim_spell] : -1;
    if (combat_is_busy() || !lotr_mouse_position(&x, &y))
        return aim;
    if (list_open && row_at(x, y, list_rows(rows)) > -2)
        return aim;
    aim.icon = icon_at(x, y);
    if (aim.icon >= 0 || list_open || covered(x, y))
        return aim;
    aim.on = 1;
    aim.enemy = target_at(x, y, &aim.cx, &aim.cy);
    if (aim.enemy != NULL && aim.spell >= 0)
        aim.can = combat_spell_target(aim.spell, aim.enemy);
    else if (aim.enemy != NULL)
        aim.can = combat_attack_cell(reach, aim.enemy, &aim.cx, &aim.cy);
    return aim;
}

/* marks under the characters, at the window's resolution */
static void
ground_draw(const CombatReach *reach, const Aim *aim, int ox, int oy)
{
    static const Uint32 inks[4] =
        { 0, 0x57ffd66e, 0x42141828, 0x70e8f0ff };
    Character *c = combat_get_active();
    int dx, dy, i, n, path[COMBAT_REACH_SIZE][2];

    if (aim->spell >= 0) {
        /* everyone the spell could be cast at */
        Character *list[32];

        n = combat_order(list, 32);
        for (i = 0; i < n; ++i)
            if (!game_in_party(list[i]) && list[i] != aim->enemy
                && combat_spell_target(aim->spell, list[i]))
                ring_round(list[i], -ox, -oy, 20, 13, 0x90ff4a30);
    } else if (!combat_is_busy())
        for (dy = -COMBAT_REACH; dy <= COMBAT_REACH; ++dy)
            for (dx = -COMBAT_REACH; dx <= COMBAT_REACH; ++dx) {
                int cx = reach->x + dx, cy = reach->y + dy;
                int kind = cell_kind(reach, cx, cy);

                if (!kind)
                    continue;
                overlay_rect(OVERLAY_GROUND, 8 * cx + 9 - ox + 0.25f,
                             8 * cy + 5 - oy + 0.25f, 7.5f, 7.5f,
                             aim->on && !aim->enemy && aim->cx == cx
                             && aim->cy == cy ? 0xbffff0be : inks[kind]);
            }

    if (c != NULL) {
        float sx, sy;

        between_shift(c, &sx, &sy);
        ring_round(c, sx - ox, sy - oy, 20, 13,
                   game_in_party(c) ? 0xffffc23c : 0xffff4a30);
    }
    if (aim->enemy != NULL) {
        ring_round(aim->enemy, -ox, -oy, 22, 14.5f,
                   aim->can ? 0xffff4a30 : 0xff787878);
        n = aim->can && aim->spell < 0 ? combat_reach_path(reach, aim->cx, aim->cy, path,
                                         COMBAT_REACH_SIZE) : 0;
        for (i = 0; i < n; ++i)
            overlay_rect(OVERLAY_GROUND, 8 * path[i][0] + 12 - ox,
                         8 * path[i][1] + 8 - oy, 2, 2, 0xfffff2cc);
    }
}

/* the same in the 8-bit picture: dots of the interface's colours */
void
fight_ui_ground(int view_x, int view_y)
{
    static const Uint8 inks[4] = { 0, 0x53, 0x40, 0x41 };
    static Pixmap *dots[4] = { NULL };
    CombatReach reach;
    Character *c;
    Aim aim;
    int kind, x, y, dx, dy, k;

    if (!fight_ui_shown() || lotr_hd() || (c = combat_get_active()) == NULL)
        return;
    for (k = 1; k < 4; ++k)
        if (dots[k] == NULL) {
            dots[k] = pixmap_new(8, 8);
            pixmap_set_alpha(dots[k], 0xff);
            for (y = 0; y < 8; ++y)
                for (x = 0; x < 8; ++x)
                    dots[k]->data[8 * y + x] = x > 0 && y > 0 && x < 7
                        && y < 7 && (x + 2 * (y % 2)) % 4 == 1
                        ? inks[k] : 0xff;
        }

    combat_reach(&reach);
    aim = aim_get(&reach);
    if (!combat_is_busy() && aim.spell < 0)
        for (dy = -COMBAT_REACH; dy <= COMBAT_REACH; ++dy)
            for (dx = -COMBAT_REACH; dx <= COMBAT_REACH; ++dx) {
                int cx = reach.x + dx, cy = reach.y + dy;

                if ((kind = cell_kind(&reach, cx, cy)) == 0)
                    continue;
                x = 8 * cx + 9 - view_x;
                y = 8 * cy + 5 - view_y;
                pixmap_draw(dots[kind], x, y);
                if (aim.on && !aim.enemy && aim.cx == cx && aim.cy == cy)
                    draw_rectangle(0x42, x, y, x + 7, y + 7);
            }
    x = 2 * c->x + 13 - view_x;
    y = 2 * c->y + 9 - view_y;
    draw_rectangle(game_in_party(c) ? 0x42 : 0x5e, x - 9, y - 6, x + 9,
                   y + 6);
    if (aim.enemy != NULL) {
        x = 2 * aim.enemy->x + 13 - view_x;
        y = 2 * aim.enemy->y + 9 - view_y;
        draw_rectangle(aim.can ? 0x5e : 0x56, x - 10, y - 7, x + 10, y + 7);
    }
}


/* the middle and top of what is to be seen of somebody (not their shadow),
   in game pixels from their displayed box */
static void
sprite_top(const Character *c, float *middle, int *top)
{
    const Shape *shape = c->shapes[CHARACTER_STAY];
    const Pixmap *m;
    int x, y, x0 = 999, x1 = -1;

    *middle = 16;
    *top = 0;
    if (shape == NULL || c->direction < 0 || c->direction >= 4
        || (m = shape->pixmaps[c->direction]) == NULL)
        return;
    for (y = m->height - 1; y >= 0; --y)
        for (x = 0; x < m->width; ++x) {
            Uint8 v = m->data[y * m->width + x];
            const Uint8 *rgb = main_palette + 3 * v;

            if ((m->hasalpha && v == m->alpha)
                || rgb[0] + rgb[1] + rgb[2] < 12)
                continue;
            *top = y;
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
        }
    if (x1 >= 0)
        *middle = (x0 + x1 + 1) / 2.0f;
}


static void
bars_draw(void)
{
    Character *list[32];
    int i, n = combat_order(list, 32), box[4];

    for (i = 0; i < n; ++i) {
        float x, y, sx, sy;
        int top;

        if (list[i]->life <= 0 || !map_character_box(list[i]->id, box))
            continue;
        sprite_top(list[i], &x, &top);
        between_shift(list[i], &sx, &sy);
        x += box[0] - 7 + sx;
        y = box[1] + top - 3 + sy;
        if (y < 1)
            y = 1;
        overlay_rect(OVERLAY_TOP, x - 0.5f, y - 0.5f, 15, 2.5f, 0xff120c06);
        overlay_rect(OVERLAY_TOP, x, y, 14, 1.5f, 0xff4a130b);
        overlay_rect(OVERLAY_TOP, x, y, 14 * life_part(list[i]), 1.5f,
                     life_ink(list[i]));
    }
}


/* somebody's tile, w game pixels wide, at x, y (game pixels): the party
   bar's slot at the window's resolution; most: with their most life */
static void
tile_draw(const Character *c, float x, float y, float w, Uint32 edge,
          float thick, int alpha, int most)
{
    float k = w / TILE_W, h = TILE_H * k, fw = TILE_FACE_W * k;
    float fh = TILE_FACE_H * k, ly = y + (3 + TILE_FACE_H) * k;
    char number[32];

    overlay_rect(OVERLAY_TOP, x, y, w, h, edge);
    overlay_rect(OVERLAY_TOP, x + thick, y + thick, w - 2 * thick,
                 h - 2 * thick, BLACK);
    face_draw(c, (x + 2 * k - origin_x()) / UNIT, (y + 2 * k) / UNIT,
              fw / UNIT, fh / UNIT, alpha);
    overlay_rect(OVERLAY_TOP, x + 2 * k, ly, fw, 7 * k,
                 colour(main_palette + 3 * COLOUR_DGREY));
    overlay_rect(OVERLAY_TOP, x + 2 * k, ly, fw * life_part(c), 7 * k,
                 life_ink(c));
    if (most)
        snprintf(number, sizeof(number), "%d of %d",
                 c->life > 0 ? c->life : 0, c->end);
    else
        snprintf(number, sizeof(number), c->life > 0 ? "%d" : "--", c->life);
    write_text(number, (x + w / 2 - origin_x()) / UNIT,
               (ly + (most ? 1.3f : -0.3f) * k) / UNIT, (most ? 33 : 60) * k,
               INK_WHITE, 0.5f, 1);
}


void
fight_ui_tile(const Character *c, float x, float y, float w)
{
    if (letters_image == 0)
        letters_make();
    tile_draw(c, x, y, w, 0xff301008, 1, 255, 1);
}


/* where each tile of the row is now: they slide to their places */
static struct {
    int id;
    float x, y, w;
} tiles[ORDER_MAX];
static int tiles_n = 0;

static void
tile_at(int id, float x, float y, float w)
{
    if (tiles_n == ORDER_MAX)
        return;
    tiles[tiles_n].id = id;
    tiles[tiles_n].x = x;
    tiles[tiles_n].y = y;
    tiles[tiles_n++].w = w;
}

/* a fight starts: the party's tiles are where the party bar had them (if
   it was there), the enemies' come in from the right */
static void
tiles_start(Character **enemies, int n)
{
    int codes[10], i, party = game_get_party(codes);

    tiles_n = 0;
    if (gui_party_bar_setting())
        for (i = 0; i < party; ++i)
            tile_at(codes[i], ORDER_X + i * (TILE_W + TILE_GAP), ORDER_Y,
                    TILE_W);
    for (i = 0; i < n; ++i)
        tile_at(enemies[i]->id, screen_width + i * (TILE_W + TILE_GAP),
                ORDER_Y, TILE_W);
}

/* outside the fight screen: the party bar's slots on the same tiles, over
   its own, where nothing (a scroll, a book) covers them */
static void
party_draw(void)
{
    PartyBarSlot slot;
    PartyBarIcon icon;
    int i;

    for (i = 0; i < PARTY_BAR_MEMBERS; ++i) {
        if (!party_bar_slot_shown(i, &slot)
            || slot.who.portrait == PORTRAIT_NOT_DRAWN
            || portrait_get(slot.who.portrait) == NULL)
            continue;
        if (letters_image == 0)
            letters_make();
        tile_draw(&slot.who, slot.x, slot.y, TILE_W,
                  colour(main_palette + 3 * (slot.turn ? COLOUR_RED
                      : slot.target ? COLOUR_PAPER
                      : slot.leader ? COLOUR_GOLD : COLOUR_GREY)),
                  slot.turn || slot.leader ? 1.5f : 1,
                  slot.who.life < 6 ? 77 : 255, 0);
    }

    for (i = 0; i < PARTY_BAR_WORDS; ++i) {
        int k;

        if (!party_bar_icon_shown(i, &icon))
            continue;
        k = icon.icon;
        if (bar_images[k][1] == 0) {
            Canvas c = k == PARTY_ICON_MAP ? icon_map()
                : icon_component(124 + 39 * (k % 5), k < 5 ? 6 : 37);
            icon_pair(&c, bar_images[k]);
        }
        overlay_rect(OVERLAY_TOP, icon.cell.x, icon.cell.y, icon.cell.w,
                     icon.cell.h, BLACK);
        overlay_picture(OVERLAY_TOP, bar_images[k][!icon.dim], 0, 0, 0, 0,
                        icon.cell.x + 1, icon.cell.y + 1, PARTY_BAR_ICON_W,
                        PARTY_BAR_ICON_H, 0xffffffff);
    }
}


void
fight_ui_menu_picture(int k, Uint32 *argb)
{
    Canvas c = icon_component(124 + 39 * (k % 5), k < 5 ? 6 : 37);

    memcpy(argb, c.p, ICON_W * ICON_H * sizeof(Uint32));
    free(c.p);
}


static float
glide(float from, float to)
{
    return fabsf(to - from) < 0.4f ? to : from + (to - from) * 0.4f;
}


static void
order_draw(void)
{
    Character *list[ORDER_MAX], *active = combat_get_active();
    float step, w;
    int n, i, j;

    n = order_list(list, &step);
    w = step - TILE_GAP;
    /* (the first on top of those sliding past) */
    for (i = n - 1; i >= 0; --i) {
        const Character *c = list[i];
        int party = game_in_party((Character *) c);
        int out = c->life < (party ? 6 : 1);
        float x, y, tw;

        for (j = 0; j < tiles_n; ++j)
            if (tiles[j].id == c->id)
                break;
        if (j == tiles_n)
            tile_at(c->id, ORDER_X + i * step, ORDER_Y, w);
        if (j == tiles_n)
            continue;
        x = glide(tiles[j].x, ORDER_X + i * step);
        y = glide(tiles[j].y, ORDER_Y);
        tw = glide(tiles[j].w, w);
        if (between > 0) {
            /* part of the way there, which the next tick goes */
            x = tiles[j].x + (x - tiles[j].x) * between;
            y = tiles[j].y + (y - tiles[j].y) * between;
            tw = tiles[j].w + (tw - tiles[j].w) * between;
        } else {
            tiles[j].x = x;
            tiles[j].y = y;
            tiles[j].w = tw;
        }
        tile_draw(c, x, y, tw,
                  c == active ? colour(main_palette + 3 * COLOUR_GOLD)
                  : party ? colour(main_palette + 3 * COLOUR_GREY)
                  : EDGE_FOE, c == active ? 1.5f : 1,
                  out ? 77 : c->ap > 0 || c == active ? 255 : 150, 0);
    }
}


/* whose turn it is: a bigger tile */
static void
turn_draw(const Character *c)
{
    tile_draw(c, origin_x() + TURN_X * UNIT,
              TURN_BOTTOM * UNIT - TURN_W * TILE_H / TILE_W, TURN_W,
              colour(main_palette + 3 * COLOUR_GREY), 1, 255, 1);
}


/* what the picture under the pointer does, or the style chosen */
static void
line_text(int i, const Character *c, char *buf, size_t size)
{
    static const char *needs[COMBAT_STYLES] = { "",
        "Needs the dodge skill.", "Needs a sword and sword skill.",
        "Needs an axe and axe skill.", "Needs a bow and bow skill." };
    int hit, guard, damage;

    if (i >= COMBAT_STYLES) {
        snprintf(buf, size, "%s.%s", icon_names[i],
                 i == ICON_END ? " Wait for the next round."
                 : icon_usable(i, c) ? ""
                 : i == ICON_MAGIC ? " Knows no spells."
                 : i == ICON_SKILL ? " Has no skills."
                 : " Carries nothing.");
        return;
    }
    combat_style_effect(i, &hit, &guard, &damage);
    if (!combat_style_allowed(c, i))
        snprintf(buf, size, "%s. %s", icon_names[i], needs[i]);
    else if (i == COMBAT_STYLE_ATTACK)
        snprintf(buf, size, "Attack. A plain blow.");
    else if (i == COMBAT_STYLE_DODGE)
        snprintf(buf, size, "Dodge. No attack and foes hit %d%% less.",
                 guard);
    else if (guard > 0)
        snprintf(buf, size, "%s. Foes hit %d%% less and you do %d less damage.",
                 icon_names[i], guard, -damage);
    else
        snprintf(buf, size, "%s. %d more damage and hits %d%% %s.",
                 icon_names[i], damage, abs(hit), hit < 0 ? "less" : "more");
}


static void
icons_draw(const Character *c, const Aim *aim, const CombatReach *reach)
{
    int i, busy = combat_is_busy();
    char line[80];

    if (!game_in_party((Character *) c))
        busy = 1;
    for (i = 0; i < ICONS; ++i) {
        int lit = !busy && icon_usable(i, c);
        int chosen = !busy && i < COMBAT_STYLES && i == c->fight_style
            && lit;
        float x = icon_x(i);
        float y = ICON_Y - (chosen || (lit && aim->icon == i) ? 3 : 0);

        unit_rect(x - 1.4f, y - 1.2f, 34.8f, 28.4f, BLACK);
        if (chosen)
            unit_rect(x - 1.1f, y - 1, 34.2f, 28, INK_GOLD);
        unit_picture(icon_images[i][lit], x, y, ICON_W, ICON_H, 0xffffffff);
    }
    if (busy)
        return;
    if (list_open)
        return;                 /* the scroll is there */
    if (aim->spell >= 0)
        snprintf(line, sizeof(line), "%s: click a foe. Right click: back.",
                 object_name(aim->spell) + (object_name(aim->spell)[0]
                                            == '!'));
    else if (aim->on && !aim->enemy && cell_kind(reach, aim->cx, aim->cy) == 3)
        snprintf(line, sizeof(line), "Leave the fight here.");
    else {
        i = aim->icon >= 0 ? aim->icon : c->fight_style;
        if (i < COMBAT_STYLES && aim->icon < 0 && !combat_style_allowed(c, i))
            i = COMBAT_STYLE_ATTACK;
        line_text(i, c, line, sizeof(line));
    }
    write_text(line, icon_x(0), 271, 46, INK_PARCH, 0, 1);
}


static void
log_draw(void)
{
    int i;

    for (i = 0; i < LOG_LINES; ++i)
        write_text(log_lines[i], 502, 232 + 10 * i, 46,
                   i == LOG_LINES - 1 ? INK_WHITE : INK_GREY, 1, 1);
}


/* the scroll `which` with its paper w x h at x, y */
static void
scroll_draw(int which, float x, float y, int w, int h)
{
    if (parchment_enabled) {
        parchment_paper(origin_x() + (x - 8) * UNIT, (y - 3) * UNIT,
                        (w + 16) * UNIT, (h + 6) * UNIT);
        return;
    }
    if (scrolls[which].image == 0 || scrolls[which].w != w
        || scrolls[which].h != h) {
        overlay_image_free(scrolls[which].image);
        scrolls[which].image = scroll_image(w, h);
        scrolls[which].w = w;
        scrolls[which].h = h;
    }
    unit_picture(scrolls[which].image, x - 8, y, w + 16, h, 0xffffffff);
}


/* the odds, over the enemy pointed at, with their portrait */
#define TIP_FACE_W 35
static void
tip_draw(const Aim *aim, int ox, int oy)
{
    const Character *e = aim->enemy;
    char name[32], a[64], b[48], c[40];
    int least, most, chance, few, many, w, h, i;
    float x, y, left, right, away;

    fighter_name(e, name, sizeof(name));
    snprintf(a, sizeof(a), "%s  %d of %d", name, e->life, e->end);
    c[0] = 0;
    least = most = 0;
    if (aim->spell >= 0) {
        i = combat_spell(aim->spell, &least, &most);
        if (!aim->can)
            snprintf(b, sizeof(b), "Does not fear it");
        else if (i == COMBAT_SPELL_BANISH)
            snprintf(b, sizeof(b), "Will flee the fight");
        else
            snprintf(b, sizeof(b), "Sure to hit for %d-%d", least, most);
    } else if (!aim->can)
        snprintf(b, sizeof(b), "Too far this turn");
    else {
        chance = combat_chance(combat_get_active(), e, &least, &most);
        if (least == most)
            snprintf(b, sizeof(b), "%d%% to hit for %d", chance, most);
        else
            snprintf(b, sizeof(b), "%d%% to hit for %d-%d", chance, least,
                     most);
    }
    if (aim->can && (aim->spell < 0 || most > 0)) {
        few = most > 0 ? (e->life + most - 1) / most : 0;
        many = least > 0 ? (e->life + least - 1) / least : 0;
        if (few == 0)
            snprintf(c, sizeof(c), "Cannot be hurt like this");
        else if (few == many)
            snprintf(c, sizeof(c), few == 1 ? "One hit kills"
                     : "%d hits to kill", few);
        else if (many)
            snprintf(c, sizeof(c), "%d to %d hits to kill", few, many);
        else
            snprintf(c, sizeof(c), "%d hits or more to kill", few);
    }
    w = (int) (fmaxf(fmaxf(text_width(a, 50), text_width(b, 62)),
                     text_width(c, 46)) + 14.5f) + TIP_FACE_W + 6;
    h = 48;

    x = (2 * e->x - ox + 13 - origin_x()) / UNIT - w / 2.0f;
    y = (2 * e->y - oy - 13) / UNIT - h;
    left = 14 - origin_x() / UNIT;
    right = 498 + origin_x() / UNIT - w;
    if (y < ORDER_BOTTOM + 3) {
        /* no room above: beside them, away from whose turn it is */
        y = ORDER_BOTTOM + 3;
        away = e->x >= combat_get_active()->x ? 1 : -1;
        x += away * (w / 2.0f + 32);
        if (x > right || x < left)
            x -= 2 * away * (w / 2.0f + 32);
    }
    x = x > right ? right : x;
    x = x < left ? left : x;
    if (y > 248 - h)
        y = 248 - h;
    scroll_draw(0, x, y, w, h);
    unit_rect(x + 5, y + 9, TIP_FACE_W + 2, 30, BLACK);
    face_draw(e, x + 6, y + 10, TIP_FACE_W, 28, 255);
    x += TIP_FACE_W + 6;
    write_text(a, x + 7, y + 10, 50, INK_RED, 0, 0);
    write_text(b, x + 7, y + 20, 62, INK_DARK, 0, 0);
    if (c[0])
        write_text(c, x + 7, y + 31, 46, INK_FAINT, 0, 0);
}


static void
list_draw(void)
{
    static const char *titles[4] = { "", "Magic never misses. Spells cost "
        "1-4 life.", "Skills work by themselves in a fight.",
        "Items. Changing them takes no time." };
    Row rows[ROWS_MAX];
    int i, n = list_rows(rows), x, y, over = -1;
    char number[8];

    if (n == 0)
        return;
    if (lotr_mouse_position(&x, &y))
        over = row_at(x, y, n);
    y = list_top(n);
    scroll_draw(2, LIST_X, y, LIST_W, LIST_BOTTOM - y);
    write_text(titles[list_open], LIST_X + 8, y + 12, 46, INK_RED, 0, 0);
    y += LIST_HEAD;
    for (i = 0; i < n; ++i, y += ROW_H) {
        Uint32 ink = rows[i].usable ? INK_DARK : INK_FAINT;

        if (i == over && rows[i].usable)
            unit_rect(LIST_X + 3, y - 1, LIST_W - 6, ROW_H - 1, 0xffe09a58);
        snprintf(number, sizeof(number), "%c.",
                 rows[i].index == ROW_DROP ? 'D'
                 : rows[i].index == ROW_MORE ? 'N' : i == 9 ? '0' : '1' + i);
        write_text(number, LIST_X + 8, y + 3, 56, ink, 0, 0);
        write_text(rows[i].name, LIST_X + 26, y + 3, 56, ink, 0, 0);
        write_text(rows[i].text, LIST_X + 166, y + 4, 48, ink, 0, 0);
    }
}


static void
floats_draw(int ox, int oy)
{
    int i;

    for (i = 0; i < FLOATS; ++i) {
        float t, alpha;

        /* (age is already the next tick's between two) */
        t = floats[i].age - (between > 0 ? 1 - between : 0);
        if (t < 0 || t >= FLOAT_LIFE)
            continue;
        t /= FLOAT_LIFE;
        if (between <= 0)
            ++floats[i].age;
        alpha = 2 - 2 * t > 1 ? 1 : 2 - 2 * t;
        write_text(floats[i].text, (floats[i].x - ox - origin_x()) / UNIT,
                   (floats[i].y - oy - 22 - 10 * t) / UNIT - 8, 104,
                   (floats[i].ink & 0xffffff)
                   | (Uint32) (alpha * 255) << 24, 0.5f, 1);
    }
}


static void
images_free(void)
{
    int i;

    overlay_clear();
    overlay_image_free(letters_image);
    overlay_image_free(ring_image);
    letters_image = ring_image = 0;
    for (i = 0; i < ICONS; ++i) {
        overlay_image_free(icon_images[i][0]);
        overlay_image_free(icon_images[i][1]);
        icon_images[i][0] = icon_images[i][1] = 0;
    }
    for (i = 0; i < PARTY_BAR_ICONS; ++i) {
        overlay_image_free(bar_images[i][0]);
        overlay_image_free(bar_images[i][1]);
        bar_images[i][0] = bar_images[i][1] = 0;
    }
    for (i = 0; i < 3; ++i) {
        overlay_image_free(scrolls[i].image);
        scrolls[i].image = 0;
    }
    for (i = 0; i < faces_n; ++i)
        overlay_image_free(faces[i].image);
    faces_n = 0;
}


static char hint[64];           /* fight_ui_hint() */
static int hint_time = 0;

void
fight_ui_hint(const char *text, int ticks)
{
    snprintf(hint, sizeof(hint), "%s", text);
    hint_time = ticks;
}

static void
hint_draw(void)
{
    int w;

    if (hint_time + (between > 0) <= 0)
        return;
    if (between <= 0)
        --hint_time;
    if (!gui_hint_shown())
        return;                 /* a dialog: it waits below */
    if (letters_image == 0)
        letters_make();
    w = (int)text_width(hint, 64) + 20;
    scroll_draw(1, 256 - w / 2.0f, 280, w, 29);
    write_text(hint, 256, 290, 64, INK_DARK, 0.5f, 0);
}


static char mark[64];           /* fight_ui_mark() */
static int mark_time = 0;
static int mark_shown = 0;      /* in the last tick's picture */

void
fight_ui_mark(const char *text, int ticks)
{
    snprintf(mark, sizeof(mark), "%s", text);
    mark_time = ticks;
}

static void
mark_draw(void)
{
    int w;

    if (mark_time + (between > 0 && mark_shown) <= 0) {
        mark_shown = 0;
        return;
    }
    mark_shown = 1;
    if (between <= 0)
        --mark_time;
    if (letters_image == 0)
        letters_make();
    w = (int) text_width(mark, 64) + 20;
    scroll_draw(1, 256 - w / 2.0f, 8, w, 29);
    write_text(mark, 256, 18, 64, INK_DARK, 0.5f, 0);
}


static int notice_shown = 0;

static void
present(void)
{
    CombatReach reach;
    Character *c;
    Aim aim;
    int ox, oy;

    if (!fight_ui_on()) {
        if (gui_party_bar_setting() != 2)
            hud_flush();
        if (!gui_party_bar_setting()) {
            if ((letters_image && !parchment_enabled && mark_time <= 0) || bar_images[PARTY_ICON_OPTIONS][1])
                images_free();
            return;
        }
        /* the last fight's */
        if (faces_n > PARTY_BAR_MEMBERS + 2 || ring_image)
            images_free();
        party_draw();
        if (gui_hud_shown() && !gui_big_map())
            hud_draw(gui_hover_drawn());
        hint_draw();
        return;
    }
    if (!fight_ui_shown() || (c = combat_get_active()) == NULL)
        return;
    if (letters_image == 0)
        letters_make();
    if (ring_image == 0) {
        icons_make();
        ring_make();
    }

    map_origin(&ox, &oy);
    combat_reach(&reach);
    aim = aim_get(&reach);

    if (lotr_hd())
        ground_draw(&reach, &aim, ox, oy);
    bars_draw();
    order_draw();
    turn_draw(c);
    icons_draw(c, &aim, &reach);
    if (!list_open)
        log_draw();
    if (aim.enemy != NULL)
        tip_draw(&aim, ox, oy);
    floats_draw(ox, oy);
    list_draw();
    if (notice_time + (between > 0 && notice_shown) > 0) {
        int w = (int) text_width(notice, 64) + 20;

        if (between <= 0)
            --notice_time;
        scroll_draw(1, 256 - w / 2.0f, 62, w, 29);
        write_text(notice, 256, 72, 64, INK_DARK, 0.5f, 0);
        notice_shown = 1;
    } else
        notice_shown = 0;
}


void
fight_ui_present(void)
{
    const char *region = gui_big_map();

    overlay_clear();
    present();
    if (region != NULL)
        hud_big_draw(region);
    charsheet_draw();
    parchment_draw();
    mark_draw();
}


void
fight_ui_present_between(int t)
{
    /* outside fights the list stays as the tick made it */
    if (!fight_ui_shown() || t <= 0 || t >= 256)
        return;
    between = t / 256.0f;
    fight_ui_present();
    between = 0;
}


void
fight_ui_init(Pixmap **gui_components, Pixmap **gui_font)
{
    components = gui_components;
    font = gui_font;
}


void
fight_ui_close(void)
{
    images_free();
    hud_flush();
    parchment_close();
    components = NULL;
    font = NULL;
}
