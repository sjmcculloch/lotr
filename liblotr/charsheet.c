/****************************************************************************

    charsheet.c
    one sheet of parchment with all there is to know about somebody


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

#include "lotr.h"
#include "charsheet.h"
#include "fightui.h"
#include "game.h"
#include "graphics.h"
#include "gui.h"
#include "lotr_sdl.h"
#include "object.h"
#include "overlay.h"
#include "parchment.h"
#include <math.h>
#include <string.h>

#define INK      0xff301008
#define FAINT    0xff8a5a34
#define RED      0xff8c2010
#define LIT      0xffffd8a0     /* the chosen row, */
#define POINTED  0xfff8c088     /* the one under the pointer */
#define RULE     0xffb87040

#define LETTER   7.25f
#define SMALL    6.4f
#define FACE_W   66
#define PAGE_W   326
#define PAGE_H   190
#define PLATE_H  12
#define PAGED_W  42             /* "Up Down", for more than ten items */
#define WHAT_X   106            /* from the items' names to "in hand" */

static struct {
    const Character *c;         /* NULL: no page */
    int first, item, pages, under;
    CharsheetChoices choices;
} page;


void
charsheet_show(const Character *c, int first, int item,
               const CharsheetChoices *choices, int pages, int under)
{
    page.c = c;
    page.first = first;
    page.item = item;
    page.choices = *choices;
    page.pages = pages;
    page.under = under;
}

int
charsheet_shown(void)
{
    return page.c != NULL;
}

void
charsheet_clear(void)
{
    page.c = NULL;
}

void
charsheet_scroll(void)
{
    if (!page.under)
        page.c = NULL;
}


/*
  layout, in screen pixels
*/

typedef struct {
    float x, y, w;              /* the paper */
    float left;                 /* face and stats */
    float right, right_w;       /* belongings */
    float items, pitch;         /* the first one's letters */
    float lore;                 /* skills */
    float plates;
} Layout;

/* how many things are shown */
static int
items_num(void)
{
    int n = page.c->items_num - page.first;

    return n < 0 ? 0 : n < CHARSHEET_ITEMS ? n : CHARSHEET_ITEMS;
}

/* more than one page of them: a pony's */
static int
items_paged(void)
{
    return page.c->items_num > CHARSHEET_ITEMS;
}

static Layout
layout(void)
{
    Layout l;

    l.w = screen_width - 6 < PAGE_W ? screen_width - 6 : PAGE_W;
    l.x = (screen_width - l.w) / 2;
    l.y = (screen_height - PAGE_H) / 2;
    l.left = l.x + (l.w < PAGE_W ? 12 : 14);
    l.right = l.left + FACE_W + 14;
    l.right_w = l.x + l.w - 14 - l.right;
    l.items = l.y + 39;
    l.pitch = page.c->items_num > 8 ? 8.9f : 9.5f;
    l.lore = l.y + (page.c->items_num > 8 ? 133 : 121);
    l.plates = l.y + PAGE_H - 23;
    return l;
}

/* the words at the foot: how many */
static int
plates_get(const Layout *l, const char **words, float *xs, float *ws,
           int *keys)
{
    float x = l->right;
    int n = 0, i;

    if (page.item >= 0 && page.item < page.c->items_num) {
        if (page.choices.use != NULL) {
            words[n] = page.choices.use;
            keys[n++] = 'e';
        }
        if (page.choices.give) {
            words[n] = "Give";
            keys[n++] = 'g';
        }
        if (page.choices.drop) {
            words[n] = "Drop";
            keys[n++] = 'd';
        }
    }
    words[n] = "eXit";
    keys[n++] = 'x';
    for (i = 0; i < n; ++i) {
        ws[i] = floorf(fight_ui_text_width(words[i], LETTER) + 10.5f);
        xs[i] = floorf(i == n - 1 ? l->x + l->w - 14 - ws[i] : x);
        x += ws[i] + 4;
    }
    return n;
}

/* where the skills, or after them the spells, go: words between commas,
   from row to row; draw: 0 only counts the rows */
static int
names_put(const char *title, const int *codes, int num, float x, float y,
          float w, float size, float pitch, int draw, Uint32 ink)
{
    float indent = 38, at = indent;
    int i, rows = 1;

    if (draw) {
        fight_ui_text(title, x, y, LETTER, ink);
        if (num == 0)
            fight_ui_text("none", x + indent, y, size, FAINT);
    }
    for (i = 0; i < num; ++i) {
        const char *name = object_name(codes[i]);
        char word[48];
        float wide;

        /* (a word of power is stored with a "!") */
        snprintf(word, sizeof(word), "%s%s", name + (name[0] == '!'),
                 i < num - 1 ? "," : "");
        wide = fight_ui_text_width(word, size);
        if (at > indent && at + wide > w) {
            at = indent;
            ++rows;
        }
        if (draw)
            fight_ui_text(word, x + at, y + (rows - 1) * pitch, size, INK);
        at += wide + fight_ui_text_width("n", size) * 0.9f;
    }
    return rows;
}

/* the size at which skills and spells fit above the plates; the rows of
   the skills */
static int
lore_fit(const Layout *l, float *size, float *pitch)
{
    const Character *c = page.c;
    float room = l->plates - 2 - l->lore;
    int skills, spells;

    *size = 6.6f;
    for (;;) {
        *pitch = *size * 1.27f;
        skills = names_put("", c->skills, c->skills_num, 0, 0, l->right_w,
                           *size, *pitch, 0, 0);
        spells = names_put("", c->spells, c->spells_num, 0, 0, l->right_w,
                           *size, *pitch, 0, 0);
        if ((skills + spells) * *pitch + 1 <= room || *size < 4.5f)
            return skills;
        *size -= 0.3f;
    }
}


void
charsheet_area(int *x, int *y, int *w, int *h)
{
    Layout l = layout();

    *x = (int) l.x;
    *y = (int) l.y;
    *w = (int) (l.w + 0.99f);
    *h = PAGE_H;
}

static CharsheetSpot
spot_new(float x, float y, float w, float h, int key)
{
    CharsheetSpot s;

    s.x = (int) floorf(x + 0.5f);
    s.y = (int) floorf(y + 0.5f);
    s.w = (int) floorf(x + w + 0.5f) - s.x;
    s.h = (int) floorf(y + h + 0.5f) - s.y;
    s.key = key;
    return s;
}

int
charsheet_spots(CharsheetSpot *spots)
{
    Layout l;
    const char *words[4];
    float xs[4], ws[4], size, pitch, mid;
    int keys[4], n = 0, i, k;

    if (page.c == NULL || page.under)
        return 0;
    l = layout();
    mid = l.x + l.w / 2;
    if (page.pages) {
        spots[n++] = spot_new(mid - 86, l.y + 6, 20, 15, KEY_LEFT);
        spots[n++] = spot_new(mid + 66, l.y + 6, 20, 15, KEY_RIGHT);
    }
    for (i = 0; i < items_num(); ++i)
        spots[n++] = spot_new(l.right - 3, l.items - 1.5f + i * l.pitch,
                              l.right_w + 6, l.pitch, i == 9 ? '0' : '1' + i);
    if (items_paged()) {
        if (page.first > 0)
            spots[n++] = spot_new(l.right + l.right_w - PAGED_W, l.y + 27, 14,
                                  9, KEY_PAGEUP);
        if (page.first + CHARSHEET_ITEMS < page.c->items_num)
            spots[n++] = spot_new(l.right + l.right_w - 24, l.y + 27, 26, 9,
                                  KEY_PAGEDOWN);
    }
    i = lore_fit(&l, &size, &pitch);
    if (page.c->skills_num)
        spots[n++] = spot_new(l.right - 2, l.lore - 1, 36, 9, 's');
    if (page.c->spells_num)
        spots[n++] = spot_new(l.right - 2, l.lore + i * pitch, 36, 9, 'm');
    k = plates_get(&l, words, xs, ws, keys);
    for (i = 0; i < k; ++i)
        spots[n++] = spot_new(xs[i], l.plates, ws[i], PLATE_H, keys[i]);
    return n;
}


/*
  the picture
*/

static void
text_right(const char *text, float x, float y, float size, Uint32 ink)
{
    fight_ui_text(text, x - fight_ui_text_width(text, size), y, size, ink);
}

void
charsheet_draw(void)
{
    static const char *names[5] = {
        "Strength", "Dexterity", "Endurance", "Luck", "Will"
    };
    const Character *c = page.c;
    CharsheetSpot spots[CHARSHEET_SPOTS];
    const char *words[4];
    float xs[4], ws[4], y, w, size, pitch;
    int keys[4], stats[5], i, n, mx, my, lit = 0;
    char line[64];
    Layout l;

    if (c == NULL)
        return;
    l = layout();
    n = charsheet_spots(spots);
    if (lotr_mouse_position(&mx, &my))
        for (i = 0; i < n; ++i)
            if (mx >= spots[i].x && mx < spots[i].x + spots[i].w
                && my >= spots[i].y && my < spots[i].y + spots[i].h)
                lit = spots[i].key;

    parchment_paper(l.x, l.y, l.w, PAGE_H);

    snprintf(line, sizeof(line), "%s", c->name);
    w = fight_ui_text_width(line, 10);
    fight_ui_text(line, l.x + (l.w - w) / 2, l.y + 9, 10, INK);
    if (page.pages) {
        fight_ui_text("<", l.x + l.w / 2 - 79, l.y + 9, 10,
                      lit == KEY_LEFT ? INK : RED);
        fight_ui_text(">", l.x + l.w / 2 + 73, l.y + 9, 10,
                      lit == KEY_RIGHT ? INK : RED);
    }
    overlay_rect(OVERLAY_TOP, l.left - 2, l.y + 22, l.w - 2 * (l.left - l.x)
                 + 4, 0.625f, RULE);

    /* face, stats, silver */
    fight_ui_tile(c, l.left, l.y + 28, FACE_W);
    stats[0] = c->str;
    stats[1] = c->dex;
    stats[2] = c->end;
    stats[3] = c->luck;
    stats[4] = c->will;
    for (i = 0; i < 5; ++i) {
        y = l.y + 103 + i * 10;
        fight_ui_text(names[i], l.left, y, 6.6f, FAINT);
        snprintf(line, sizeof(line), "%d", stats[i]);
        text_right(line, l.left + FACE_W, y, LETTER, INK);
    }
    snprintf(line, sizeof(line), "%d silver", game_get_silver());
    fight_ui_text(line, l.left, l.plates + 3, LETTER, RED);

    /* belongings */
    fight_ui_text("Belongings", l.right, l.y + 28, LETTER, RED);
    if (items_paged()) {
        y = l.right + l.right_w;
        snprintf(line, sizeof(line), "%d-%d of %d", page.first + 1,
                 page.first + items_num(), c->items_num);
        text_right(line, y - PAGED_W - 8, l.y + 28.4f, SMALL, FAINT);
        fight_ui_text("Up", y - PAGED_W + 2, l.y + 28, LETTER,
                      page.first == 0 ? FAINT : lit == KEY_PAGEUP ? INK : RED);
        text_right("Down", y, l.y + 28, LETTER,
                   page.first + CHARSHEET_ITEMS >= c->items_num ? FAINT
                   : lit == KEY_PAGEDOWN ? INK : RED);
    }
    if (c->items_num == 0)
        fight_ui_text("none", l.right, l.items, LETTER, FAINT);
    for (i = 0; i < items_num(); ++i) {
        int at = page.first + i, item = c->items[at];
        const char *how = NULL;

        y = l.items + i * l.pitch;
        if (at == page.item || lit == (i == 9 ? '0' : '1' + i))
            overlay_rect(OVERLAY_TOP, l.right - 3, y - 1.5f, l.right_w + 6,
                         l.pitch, at == page.item ? LIT : POINTED);
        fight_ui_text(object_name(item), l.right, y, LETTER, INK);
        if (c->item_used[at])
            how = object_is_ring(item) ? (c->ring_mode == 2 ? "worn" : NULL)
                : object_is_armour(item) ? "worn"
                : object_is_weapon(item) || object_is_shield(item)
                ? "in hand" : NULL;
        if (how != NULL)
            fight_ui_text(how, l.right + WHAT_X - (l.w < PAGE_W ? 12 : 0),
                          y + 0.4f, SMALL, RED);
        fight_ui_item_text(c, at, line, sizeof(line));
        text_right(line, l.right + l.right_w, y + 0.4f, SMALL, FAINT);
    }

    /* skills and spells */
    overlay_rect(OVERLAY_TOP, l.right - 3, l.lore - 4, l.right_w + 6, 0.625f,
                 RULE);
    n = lore_fit(&l, &size, &pitch);
    names_put("Skills", c->skills, c->skills_num, l.right, l.lore, l.right_w,
              size, pitch, 1, lit == 's' ? INK : RED);
    names_put("Spells", c->spells, c->spells_num, l.right,
              l.lore + n * pitch + 1, l.right_w, size, pitch, 1,
              lit == 'm' ? INK : RED);

    /* what can be done */
    n = plates_get(&l, words, xs, ws, keys);
    for (i = 0; i < n; ++i) {
        parchment_plate(xs[i], floorf(l.plates + 0.5f), ws[i], PLATE_H,
                        lit == keys[i]);
        fight_ui_text(words[i], xs[i] + 5, floorf(l.plates + 0.5f) + 3,
                      LETTER, INK);
    }
    if (page.item < 0 && items_num() > 0 && !page.under)
        fight_ui_text("Click an item to use, give or drop it", l.right,
                      l.plates + 3.5f, SMALL, FAINT);
}
