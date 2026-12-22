/****************************************************************************

    parchment.c
    messages and menus on a sheet of parchment


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/*
  See parchment.h. A scroll's text comes as rows of 8x8 characters, some
  of them tables. Here the letters are narrower and of different widths,
  so a row is cut into pieces (at two or more blanks, the tabs, and after
  "1.") and each piece starts where its column does.

  The choices at the foot of a scroll ("Skill Magic eXit", "UP DOWN eXit",
  "X. Exit") would read as one sentence: each is a plate of its own,
  lighter while the pointer is on it.
*/

#include "lotr.h"
#include "parchment.h"
#include "fightui.h"
#include "charsheet.h"
#include "gui.h"
#include "lotr_sdl.h"
#include "overlay.h"
#include "partybar.h"
#include "utils.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

int parchment_enabled = 0;

#define UNIT     0.625f         /* one dot of the paper, game pixels */
#define COLUMN   5.9f           /* width of a column */
#define LETTER   7.25f          /* size of the letters (the font has 8) */
#define PITCH    9.4f           /* from row to row, if there is room */
#define PITCH_MIN 7.5f
#define PAD_X    15
#define PAD_Y    10.5f
#define EDGE     3              /* free round the sheet */
#define INK      0xff301008
#define PLATE_PAD  4            /* a plate: beside its word, */
#define PLATE_GAP  4            /* to the next one */
#define FACE_W     44           /* a portrait: its size, */
#define FACE_H     52
#define FACE_ON    4            /* how far it lies on the sheet */
#define FACE_EDGE  3            /* its frame */
#define PLATE_ROOM 4            /* and more room for its row */

typedef struct {
    float x, y, w, h;
    float left, top, pitch;     /* the first letter */
    float room;                 /* above the plates' row */
    int plates;                 /* that row, or -1 */
    int kind, width, rows;
    int face;                   /* whose portrait beside it, or -1 */
    int tabs[4];
    char text[PARCHMENT_ROWS][PARCHMENT_COLS + 1];
} Sheet;

#define SHEETS 4
static Sheet sheets[SHEETS];
static int sheets_n = 0;
static Sheet last;              /* for the click map */
static int next_face = -1;

/* papers handed to overlay.c, by size in dots */
#define PAPERS 8
static struct {
    int image, w, h;
    unsigned used;
} papers[PAPERS];
static unsigned papers_clock = 0;


/*
  the paper
*/

/* how far the worn edge reaches in, along one side */
static float
worn(int i, float f, float g, float phase, int salt)
{
    return 1.3f * sinf(i * f + phase) + 0.8f * sinf(i * g + 1 + phase)
        + ((i / 3 + 5) * salt % 7 == 0 ? 1.2f : 0);
}

static int
paper_new(int w, int h)
{
    Uint32 *p = lotr_malloc(w * h * sizeof(Uint32)), v;
    float *side = lotr_malloc(2 * (w + h) * sizeof(float));
    float *right = side + h, *top = right + h, *bottom = top + w, m, d;
    int x, y, image;

    for (y = 0; y < h; ++y) {
        side[y] = 3 + worn(y, 0.13f, 0.41f, 0, 7919);
        right[y] = w - 4 - worn(y, 0.11f, 0.37f, 3, 104729);
    }
    for (x = 0; x < w; ++x) {
        top[x] = 3 + worn(x, 0.07f, 0.23f, 1, 7919);
        bottom[x] = h - 4 - worn(x, 0.06f, 0.27f, 2, 104729);
    }
    for (y = 0; y < h; ++y)
        for (x = 0; x < w; ++x) {
            m = x - side[y];
            d = right[y] - x;
            m = d < m ? d : m;
            d = y - top[x];
            m = d < m ? d : m;
            d = bottom[x] - y;
            m = d < m ? d : m;
            v = 0;
            if (m >= 0) {
                m += (x * 5 + y * 3) % 4 * 0.6f;
                v = m < 1.5f ? 0xff301008 : m < 2.6f ? 0xff703410
                    : m < 4.2f ? 0xffb06830 : m < 7 ? 0xffd89058
                    : m > 12 && (x * 31 + y * 17 + x * y) % 97 == 0
                    ? 0xffe09860 : 0xfff0a870;
            }
            p[y * w + x] = v;
        }
    image = overlay_image_new(w, h, p, 5);
    free(side);
    free(p);
    return image;
}


void
parchment_paper(float x, float y, float w, float h)
{
    int pw = (int) (w / UNIT + 0.5f), ph = (int) (h / UNIT + 0.5f);
    int i, k = 0;

    for (i = 0; i < PAPERS; ++i) {
        if (papers[i].image && papers[i].w == pw && papers[i].h == ph)
            break;
        if (papers[i].used < papers[k].used)
            k = i;
    }
    if (i == PAPERS) {
        i = k;
        overlay_image_free(papers[i].image);
        papers[i].image = paper_new(pw, ph);
        papers[i].w = pw;
        papers[i].h = ph;
    }
    papers[i].used = ++papers_clock;
    overlay_picture(OVERLAY_TOP, papers[i].image, 0, 0, 0, 0, x + 2, y + 2.5f,
                    w, h, 0x70000000);
    overlay_picture(OVERLAY_TOP, papers[i].image, 0, 0, 0, 0, x, y, w, h,
                    0xffffffff);
}


/*
  the text
*/

typedef struct {
    int from, len;
    float x, size;
} Piece;

static float
piece_width(const char *s, int len, float size)
{
    char buf[PARCHMENT_COLS + 1];

    memcpy(buf, s, len);
    buf[len] = 0;
    return fight_ui_text_width(buf, size);
}

/* does a new piece start at column i, after a blank or two? */
static int
piece_starts(const Sheet *s, const char *t, int from, int i)
{
    int k;

    if (t[1] == '.' && from == 0 && i < 4)      /* "1.NEWS" "1. Use" "1.*" */
        return i == (isalnum((unsigned char) t[2]) ? 2 : 3);
    if (t[i - 1] != ' ')
        return 0;
    if (t[1] == ' ')
        for (k = 0; k < 4 && s->tabs[k]; ++k)
            if (s->tabs[k] == i)
                return 1;
    if (i < 2 || t[i - 2] != ' ')
        return 0;
    if (t[i + 1] == ' ' && t[i + 2] == ' ')
        return 1;                       /* "Q  Quit game" */
    /* two blanks after a sentence are no column */
    return !(i - from > 6 && t[i - 3] != ' ' && strchr(".!?\"'", t[i - 3]));
}

/* the choices in a row, if it has nothing else and one of them leaves or
   scrolls: how many, 0 if it is no such row */
static int
row_choices(const char *t, Piece *p)
{
    int n = 0, sure = 0, i = 0, k, len;

    while (t[i += strspn(t + i, " ")]) {
        len = strcspn(t + i, " ");
        if (n == 6)
            return 0;
        p[n].from = i;
        k = i + len;
        if ((len == 2 && isupper((unsigned char) t[i]) && t[i + 1] == '.')
            || (len == 4 && !strncmp(t + i, "Tab.", 4))) {
            /* "X. Exit": the key and one word */
            if (t[k] != ' ' || !isalpha((unsigned char) t[k + 1]))
                return 0;
            if (t[i] == 'X' || t[i] == 'T')
                sure = 1;
            k += 1 + strcspn(t + k + 1, " ");
        } else if ((len == 4 && (!strncmp(t + i, "eXit", 4)
                                 || !strncmp(t + i, "DOWN", 4)))
                   || (len == 2 && !strncmp(t + i, "UP", 2)))
            sure = 1;
        else if (strcspn(t + i, ".,:;!?()*0123456789") < (size_t) len
                 || len < 2 || !isupper((unsigned char) t[i])
                 || !islower((unsigned char) t[i + 1]))
            return 0;
        p[n++].len = k - i;
        i = k;
    }
    return sure ? n : 0;
}

/* the plates' row: its pieces evenly spaced, in the middle */
static int
plate_pieces(const Sheet *s, int row, Piece *p)
{
    float width = s->width * COLUMN, w = 0, x, size = LETTER;
    int n = row_choices(s->text[row], p), i;

    for (i = 0; i < n; ++i)
        w += piece_width(s->text[row] + p[i].from, p[i].len, LETTER);
    x = width + 6 - n * 2 * PLATE_PAD - (n - 1) * PLATE_GAP;
    if (w > x) {
        size *= x / w;
        w = x;
    }
    x = (width - w - n * 2 * PLATE_PAD - (n - 1) * PLATE_GAP) / 2;
    for (i = 0; i < n; ++i) {
        x += PLATE_PAD;
        p[i].x = x;
        p[i].size = size;
        x += piece_width(s->text[row] + p[i].from, p[i].len, size)
            + PLATE_PAD + PLATE_GAP;
    }
    return n;
}

/* cuts a row into pieces, x from the left of the text */
static int
row_pieces(const Sheet *s, int row, Piece *p)
{
    const char *t = s->text[row];
    int len = strlen(t), n = 0, i = 0, k, end;
    float width = s->width * COLUMN, w, room;

    if (row == s->plates)
        return plate_pieces(s, row, p);
    while (len > 0 && t[len - 1] == ' ')
        --len;
    while (i < len && t[i] == ' ')
        ++i;
    if (i == len)
        return 0;

    /* "<  Frodo Baggins  >" */
    if (t[i] == '<' && t[len - 1] == '>' && len - i > 4) {
        for (k = i + 1; t[k] == ' '; ++k)
            ;
        for (end = len - 1; end > k && t[end - 1] == ' '; --end)
            ;
        p[0].from = i;
        p[1].from = k;
        p[2].from = len - 1;
        p[0].len = p[2].len = 1;
        p[1].len = end - k;
        p[0].size = p[1].size = p[2].size = LETTER;
        p[0].x = 0;
        p[1].x = (width - piece_width(t + k, end - k, LETTER)) / 2;
        p[2].x = width - piece_width(">", 1, LETTER);
        return end > k ? 3 : 0;
    }

    while (i < len) {
        for (k = i + 1; k < len; ++k)
            if (t[k] != ' ' && piece_starts(s, t, i, k))
                break;
        for (end = k; end > i && t[end - 1] == ' '; --end)
            ;
        p[n].from = i;
        p[n].len = end - i;
        p[n].size = LETTER;
        p[n].x = n == 1 && i < 4 && t[1] == '.' ? 2.6f * COLUMN
            : i * COLUMN;
        w = piece_width(t + i, end - i, LETTER);
        room = (k < len ? k * COLUMN - 1 : width) - i * COLUMN;
        if (w > room)
            p[n].size *= room / w;
        ++n;
        i = k;
    }

    /* a message's lines, and "eXit" under a list, are in the middle */
    if (n == 1) {
        k = p[0].from - (s->width - len);
        if (s->kind == PARCHMENT_CENTRE
            || (row == s->rows - 1 && p[0].from > 0 && k > -3 && k < 3))
            p[0].x = (width - piece_width(t + p[0].from, p[0].len,
                                          p[0].size)) / 2;
    }
    return n;
}


static int
row_blank(const char *t)
{
    return t[strspn(t, " ")] == 0;
}


int
parchment_show(int kind, int x, int y, int width, int rows,
               const char *text[], const int *tabs)
{
    Piece p[PARCHMENT_COLS];
    PartyBarRect bar;
    float bottom, wide = 0, pads = 2 * PAD_Y;
    int i, k, n, first = 0, shown;
    Sheet *s = &last;

    if (width > PARCHMENT_COLS || rows > PARCHMENT_ROWS || rows < 1)
        return 0;

    memset(s, 0, sizeof(*s));
    s->kind = kind;
    s->width = width;
    s->rows = shown = rows;
    for (i = 0; i < rows; ++i)
        strncat(s->text[i], text[i], width);
    for (i = 0; tabs != NULL && tabs[i] && i < 4; ++i)
        s->tabs[i] = tabs[i];

    s->plates = -1;
    for (i = rows - 1; i > 0 && row_blank(s->text[i]); --i)
        ;
    if (i > 0 && row_choices(s->text[i], p)) {
        s->plates = i;
        s->room = PLATE_ROOM;
        pads += PLATE_ROOM;
    }

    s->w = width * COLUMN;
    if (kind != PARCHMENT_CORNER) {
        while (first < rows - 1 && row_blank(s->text[first]))
            ++first;
        while (shown > first + 1 && row_blank(s->text[shown - 1]))
            --shown;
        shown -= first;
        for (i = 0; i < rows; ++i) {
            n = row_pieces(s, i, p);
            for (k = 0; k < n; ++k) {
                float w = piece_width(s->text[i] + p[k].from, p[k].len,
                                      p[k].size);
                if (kind != PARCHMENT_CENTRE)
                    w += p[k].x + (i == s->plates ? PLATE_PAD : 0);
                wide = w > wide ? w : wide;
            }
        }
        s->left = kind == PARCHMENT_CENTRE ? (wide - s->w) / 2 : 0;
        s->w = wide;
    }
    s->left += PAD_X;
    s->w += 2 * PAD_X;

    /* above the party bar's pictures, over them if there is no room */
    bottom = screen_height - EDGE;
    if (gui_party_strip_shown()) {
        party_bar_area(&bar);
        if (bar.y - 2 - EDGE - pads >= shown * PITCH_MIN)
            bottom = bar.y - 2;
    }
    s->pitch = (bottom - EDGE - pads) / shown;
    s->pitch = s->pitch > PITCH ? PITCH : s->pitch;
    s->h = shown * s->pitch + pads;

    if (kind == PARCHMENT_CORNER) {
        s->x = screen_width - EDGE - s->w;
        s->y = bottom - s->h;
        /* a question about somebody's page: beside it, not at the far end
           of a wide screen */
        if (charsheet_shown()) {
            int px, py, pw, ph;

            charsheet_area(&px, &py, &pw, &ph);
            if (px + pw < s->x) {
                s->x = px + pw;
                if (py + ph < s->y + s->h)
                    s->y = py + ph - s->h;
            }
        }
    } else {
        s->x = x + ((width + 2) * 8 - s->w) / 2;
        s->y = y + ((rows + 2) * 8 - s->h) / 2;
        if (s->y + s->h > bottom)
            s->y = bottom - s->h;
        /* clear of the chain, if there is one and it fits */
        k = s->h + 11 <= bottom ? 11 : EDGE;
        if (s->y < k)
            s->y = k;
    }
    s->face = next_face;
    next_face = -1;
    if (s->face >= 0 && s->x < EDGE + FACE_W + FACE_EDGE - FACE_ON)
        s->x = EDGE + FACE_W + FACE_EDGE - FACE_ON;
    s->left += s->x;
    s->top = s->y + PAD_Y + (s->pitch - LETTER * 0.8f) / 2
        - first * s->pitch;

    /* instead of any it lies on */
    for (i = n = 0; i < sheets_n; ++i)
        if (sheets[i].x >= s->x + s->w
            || s->x - (s->face >= 0 ? FACE_W : 0) >= sheets[i].x + sheets[i].w
            || sheets[i].y >= s->y + s->h
            || s->y >= sheets[i].y + sheets[i].h) {
            if (n != i)
                sheets[n] = sheets[i];
            ++n;
        }
    if (n == SHEETS) {
        memmove(sheets, sheets + 1, (SHEETS - 1) * sizeof(Sheet));
        --n;
    }
    sheets[n] = *s;
    sheets_n = n + 1;
    return 1;
}


void
parchment_clear(void)
{
    sheets_n = 0;
    charsheet_clear();
}


/* the top of a row's part of the sheet, and its height */
static float
row_top(const Sheet *s, int row, float *h)
{
    *h = s->pitch;
    if (row != s->plates)
        return s->top - (s->pitch - LETTER * 0.8f) / 2 + row * s->pitch;
    *h += 1.5f;
    return s->top - (s->pitch - LETTER * 0.8f) / 2 + row * s->pitch
        + s->room - 1.5f;
}

/* a choice's plate: the paper's edge colours round a darker or, under the
   pointer, lighter piece of it, the corners off */
void
parchment_plate(float x, float y, float w, float h, int lit)
{
    const float u = UNIT;

    overlay_rect(OVERLAY_TOP, x + u, y, w - 2 * u, h, 0xff703410);
    overlay_rect(OVERLAY_TOP, x, y + u, w, h - 2 * u, 0xff703410);
    overlay_rect(OVERLAY_TOP, x + u, y + u, w - 2 * u, h - 2 * u,
                 lit ? 0xffffd8a0 : 0xffe09058);
    /* light from the top left, as on the menu's pictures */
    overlay_rect(OVERLAY_TOP, x + u, y + u, w - 2 * u, u,
                 lit ? 0xfffff0c8 : 0xfff8c890);
    overlay_rect(OVERLAY_TOP, x + u, y + u, u, h - 2 * u,
                 lit ? 0xfffff0c8 : 0xfff8c890);
    overlay_rect(OVERLAY_TOP, x + u, y + h - 2 * u, w - 2 * u, u, 0xffb06830);
    overlay_rect(OVERLAY_TOP, x + w - 2 * u, y + u, u, h - 2 * u, 0xffb06830);
}

void
parchment_face(int id)
{
    next_face = id;
}


/* a portrait at the sheet's left edge, in a frame like its own */
static void
face_draw(const Sheet *s)
{
    float x = s->x - FACE_W + FACE_ON, y = s->y + 6;
    float bottom = screen_height - EDGE - FACE_EDGE - FACE_H, e;

    if (!character_exists(s->face))
        return;
    if (y > bottom)
        y = bottom;
    e = FACE_EDGE;
    overlay_rect(OVERLAY_TOP, x - e, y - e, FACE_W + 2 * e, FACE_H + 2 * e,
                 0xff20140c);
    e = 2;
    overlay_rect(OVERLAY_TOP, x - e, y - e, FACE_W + 2 * e, FACE_H + 2 * e,
                 0xffb06830);
    e = 0.7f;
    overlay_rect(OVERLAY_TOP, x - e, y - e, FACE_W + 2 * e, FACE_H + 2 * e,
                 0xff20140c);
    fight_ui_face(character_get(s->face), x, y, FACE_W, FACE_H);
}


void
parchment_draw(void)
{
    Piece p[PARCHMENT_COLS];
    char buf[PARCHMENT_COLS + 1];
    int i, row, k, n, mx, my, mouse = lotr_mouse_position(&mx, &my);
    float x, y, w, h;

    for (i = 0; i < sheets_n; ++i) {
        const Sheet *s = sheets + i;

        parchment_paper(s->x, s->y, s->w, s->h);
        for (row = 0; row < s->rows; ++row) {
            n = row_pieces(s, row, p);
            for (k = 0; k < n; ++k) {
                memcpy(buf, s->text[row] + p[k].from, p[k].len);
                buf[p[k].len] = 0;
                if (row == s->plates) {
                    /* (whole pixels, as the click map has them) */
                    y = row_top(s, row, &h);
                    x = floorf(s->left + p[k].x - PLATE_PAD + 0.5f);
                    w = floorf(s->left + p[k].x + PLATE_PAD + 0.5f
                               + piece_width(buf, p[k].len, p[k].size)) - x;
                    y = floorf(y + 0.5f);
                    h = floorf(h + 0.5f);
                    parchment_plate(x, y, w, h, mouse && mx >= x && mx < x + w
                               && my >= y && my < y + h);
                    fight_ui_text(buf, s->left + p[k].x,
                                  y + (h - LETTER * 0.8f) / 2, p[k].size,
                                  INK);
                    continue;
                }
                fight_ui_text(buf, s->left + p[k].x,
                              s->top + row * s->pitch, p[k].size, INK);
            }
        }
        if (s->face >= 0)
            face_draw(s);
    }
}


/*
  where things are, for the mouse
*/

void
parchment_area(int *x, int *y, int *w, int *h)
{
    *x = (int) last.x;
    *y = (int) last.y;
    *w = (int) (last.x + last.w) - *x;
    *h = (int) (last.y + last.h) - *y;
}


int
parchment_plates(int row)
{
    return row == last.plates;
}


void
parchment_row(int row, int *x, int *y, int *w, int *h)
{
    float top = last.top - (last.pitch - LETTER * 0.8f) / 2;

    *x = (int) last.left - 2;
    *w = (int) (last.width * COLUMN) + 4;
    *y = (int) (top + row * last.pitch + 0.5f);
    *h = (int) (top + (row + 1) * last.pitch + 0.5f) - *y;
    if (row == last.plates) {
        float high;

        top = row_top(&last, row, &high);
        *y = (int) floorf(top + 0.5f);
        *h = (int) floorf(high + 0.5f);
    }
}


void
parchment_letters(int row, int *xs)
{
    Piece p[PARCHMENT_COLS];
    int n = row_pieces(&last, row, p), i, k = 0;
    float x = last.left;

    for (i = 0; i <= last.width; ++i) {
        while (k < n && i > p[k].from + p[k].len)
            ++k;
        if (k < n && i >= p[k].from)
            x = last.left + p[k].x
                + piece_width(last.text[row] + p[k].from, i - p[k].from,
                              p[k].size);
        /* a plate is clicked, not only its letters */
        if (row == last.plates && k < n && i == p[k].from)
            x -= PLATE_PAD;
        if (row == last.plates && k < n && i == p[k].from + p[k].len)
            x += PLATE_PAD;
        xs[i] = (int) (x + 0.5f);
    }
}


void
parchment_close(void)
{
    int i;

    parchment_clear();
    for (i = 0; i < PAPERS; ++i) {
        overlay_image_free(papers[i].image);
        papers[i].image = 0;
        papers[i].used = 0;
    }
}
