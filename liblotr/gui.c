/****************************************************************************

    gui.c
    graphics user interface


    Lord of the Rings game engine

    Copyright (C) 2003  Michal Benes

    Lord of the Rings game engine is free software;
    you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    This code is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Lesser General Public License for more details.

    You should have received a copy of the GNU Lesser General Public
    License along with this code; if not, write to the Free Software
    Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

*****************************************************************************/

#include "lotr.h"
#include "archive.h"
#include "game.h"
#include "cartoon.h"
#include "character.h"
#include "charsheet.h"
#include "combat.h"
#include "fightui.h"
#include "gui.h"
#include "graphics.h"
#include "hud.h"
#include "deeds.h"
#include "journal.h"
#include "lotr_sdl.h"
#include "map.h"
#include "object.h"
#include "parchment.h"
#include "partybar.h"
#include "shape.h"
#include "sound.h"
#include "timing.h"
#include "topics.h"
#include "utils.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef EXTENDED
#include "pythonspot.h"
#endif

extern int screen_width;
extern int screen_height;


Character *choosed_character;

int wizard_mode;
char wizard_text[1024];

#define PARAGRAPHS_NUM 259
char *paragraphs;
int paragraphs_off[PARAGRAPHS_NUM + 1];


int dialog_mode = DIALOG_NONE;
int dialog_confirm;


int gui_menu_x = -1;
int gui_menu_y = -1;

int gui_paragraph_pos;
int gui_paragraph_isquestion;


/* should we show spots? */
#ifdef DRAW_SPOTS
int gui_show_spots = 1;
#else
int gui_show_spots = 0;
#endif

Palette *gui_palette;

/* a click on someone on the map walks up to them and talks (setting
   click_talk = on|off) */
int gui_click_talk = 1;

/* a click on the leader lists what can be done in the spot (HERE; setting
   here_menu = on|off) */
int gui_here_menu = 1;

/* W A S D walk like the arrow keys, and Attack and Skill are on F and K
   (setting wasd = on|off; off: A and S, as in the original) */
int gui_wasd = 1;

/* conversations that say "See paragraph number 54." show that paragraph of
   the printed book (setting book_paragraphs = on|off) */
static int gui_book_paragraphs = 1;

/* topics to click in the question dialog (setting talk_topics) */
#define TALK_TOPICS_OFF  0
#define TALK_TOPICS_SEEN 1      /* only what the player has come across */
#define TALK_TOPICS_ALL  2
int gui_talk_topics = TALK_TOPICS_OFF;

/* the name of whoever is under the mouse pointer on the map, and a hand
   pointer over someone a click would talk to (setting hover_names =
   on|off) */
int gui_hover_names = 1;

/* the bottom bar: the original (0), the party bar (1): a face per member,
   life under each, action words, or the simple one (2): the faces, a round
   map with journal and options at its rim (hud.c), all else by clicking
   people, things and the leader; in fights as 1 (setting menu_bar =
   original|party|simple) */
#define BAR_ORIGINAL 0
#define BAR_PARTY    1
#define BAR_SIMPLE   2
int gui_party_bar = BAR_ORIGINAL;

static const char *bar_values[] = { "original", "party", "simple" };

/* so often still the simple bar says what a click on the leader is for */
static int leader_hint = 3;
static int leader_hint_given = 0;       /* this time */

/* Show cart10 after DIALOG_DIED */
static int dialog_died_show_cartoon = FALSE;

/* the party died and the list of saved games is open: eXit ends the game
   (setting after_defeat = load|quit; the original always quit) */
static int defeat_loading = 0;

/* the load list came up at the start: C the newest, X a new story */
static int start_loading = 0;
void dialog_load_show(void);
#ifndef DEMO
static void gui_quicksave(void);
static void gui_quickload(void);
#endif

/* various GUI components */
#define TEST 15
#define GUI_CHAIN_HORIZ   0
#define GUI_MOUSE         1
#define GUI_MENU          2
#define GUI_SCROLL_TOP    3
#define GUI_CHAIN_VERT    4
#define GUI_CHAIN_SW      5
#define GUI_SCROLL_SW     6
#define GUI_CHAIN_SE      7
#define GUI_SCROLL_SE     8
#define GUI_SCROLL_EMPTY  9
#define GUI_SCROLL_BOT   10
#define GUI_CHAIN_NW     11
#define GUI_SCROLL_NW    12
#define GUI_CHAIN_NE     13
#define GUI_SCROLL_NE    14
#define GUI_FONT         15
#define GUI_COMP_NUM     16

Pixmap *gui_components[GUI_COMP_NUM] = { NULL };
int gui_comp_widths[GUI_COMP_NUM] = { /*00 */ 5,
#ifdef CD_VERSION
    /*01 */ 256,        /* 8 directions, dark and lit, 16x16; not used */
#else
    /*01 */ 160,
#endif
    /*02 */ 320,
    /*03 */ 8,
    /*04 */ 6,
    /*05 */ 10,
    /*06 */ 8,
    /*07 */ 10,
    /*08 */ 8,
    /*09 */ 8,
    /*10 */ 8,
    /*11 */ 10,
    /*12 */ 8,
    /*13 */ 10,
    /*14 */ 8,
    /*15 */ 256
};

#define DEFAULT_SCROLL_WIDTH 20

#define SCROLL_ELEMENT_SIZE 8

Pixmap *gui_font[0x100];

Pixmap *gui_life_bar;

/*
  init gui
*/

void
gui_init(void)
{
    Archive *archive;
    FILE *pal;
    int i, j;


    /* menu mode initializations */
    dialog_mode = DIALOG_NONE;
    gui_menu_x = gui_menu_y = 0;

    {
        char v[16];

        if (lotr_setting_get("click_talk", v, sizeof(v)))
            gui_click_talk = strcmp(v, "off") != 0;
        if (lotr_setting_get("book_paragraphs", v, sizeof(v)))
            gui_book_paragraphs = strcmp(v, "off") != 0;
        if (lotr_setting_get("here_menu", v, sizeof(v)))
            gui_here_menu = strcmp(v, "off") != 0;
        if (lotr_setting_get("wasd", v, sizeof(v)))
            gui_wasd = strcmp(v, "off") != 0;
        if (lotr_setting_get("hover_names", v, sizeof(v)))
            gui_hover_names = strcmp(v, "off") != 0;
        if (lotr_setting_get("menu_bar", v, sizeof(v)))
            gui_party_bar = !strcmp(v, "party") ? BAR_PARTY
                : !strcmp(v, "simple") ? BAR_SIMPLE : BAR_ORIGINAL;
        if (lotr_setting_get("leader_hint", v, sizeof(v)))
            leader_hint = atoi(v);
        if (lotr_setting_get("deeds", v, sizeof(v)))
            deeds_shown = strcmp(v, "on") == 0;
        if (lotr_setting_get("fight_screen", v, sizeof(v)))
            fight_ui_enabled = !strcmp(v, "new");
        if (lotr_setting_get("late_fights", v, sizeof(v)))
            combat_late_harder = !strcmp(v, "harder");
        /* until it is chosen, the scrolls go with the menu bar */
        parchment_enabled = gui_party_bar;
        if (lotr_setting_get("scrolls", v, sizeof(v)))
            parchment_enabled = !strcmp(v, "parchment");
        if (lotr_setting_get("talk_topics", v, sizeof(v)))
            gui_talk_topics = !strcmp(v, "all") ? TALK_TOPICS_ALL
                : !strcmp(v, "seen") ? TALK_TOPICS_SEEN : TALK_TOPICS_OFF;
    }


    for (i = 0; i < GUI_COMP_NUM; ++i)
        gui_components[i] = NULL;

    for (i = 0; i < 0x100; ++i)
        gui_font[i] = NULL;

    pal = lotr_fopen("arts.pal", "rb");
    if (lotr_filelen(pal) != sizeof(Palette)) {
        fprintf(stderr, "lotr: arts.pal is not a valid palette file\n");
        exit(1);
    }

    gui_palette = lotr_malloc(sizeof(Palette));

    if (fread(gui_palette, sizeof(Palette), 1, pal) != 1) {
        fprintf(stderr, "lotr: can not read arts.pal\n");
        exit(1);
    }

    fclose(pal);

    /* arts palette is stored in 0..0x19 and is mapped to 0x40..0x59 */

    palette_copy_colors(gui_palette, 0, 0x20, 0x40);
    gui_set_palette();


    archive = archive_ndx_open("arts");

    for (i = 0; i < GUI_COMP_NUM; ++i) {
        gui_components[i] = pixmap_read_from_ndx_archive(archive, i);
        pixmap_set_width(gui_components[i], gui_comp_widths[i]);
    }

    archive_close(archive);

    for (j = 0; j < 3; ++j)
        for (i = 0; i < 0x20; ++i)
            gui_font[0x20 + j * 0x20 + i] =
                pixmap_subpixmap(gui_components[GUI_FONT], i * 8, j * 8,
                                 i * 8 + 7, j * 8 + 7);


    party_bar_init(gui_components[GUI_MENU], gui_palette, gui_font);
    fight_ui_init(gui_components, gui_font);

    gui_life_bar = pixmap_new(10, 100);

    memset(gui_life_bar->data, 0x4, gui_life_bar->datasize);


    /* init paragraphs */
#ifndef TTT
    char *para_filename = "para.dat";
#else
    char *para_filename = "para2.dat";
#endif
    if (lotr_file_exists(para_filename)) {
        FILE *parfile;
        int parlotr_filelen;
        int pos, n;
        parfile = lotr_fopen(para_filename, "rb");
        parlotr_filelen = lotr_filelen(parfile);
        paragraphs = lotr_malloc(parlotr_filelen);
        if (fread(paragraphs, 1, parlotr_filelen, parfile) != parlotr_filelen) {
            fprintf(stderr, "lotr: can not read file para.dat\n");
            perror("lotr");
            exit(1);
        }

        pos = 0;
        n = 0;
        while (pos < parlotr_filelen && n <= PARAGRAPHS_NUM) {
            paragraphs_off[n] = pos;
            while (pos < parlotr_filelen && paragraphs[pos] != 0x10)
                ++pos;
            pos += 3;
            ++n;
        }

        while (n <= PARAGRAPHS_NUM) {
            paragraphs_off[n] = 0;
            ++n;
        }

        fclose(parfile);
    } else {
        paragraphs = NULL;
    }

}




/*
  init close
*/

void
gui_close(void)
{
    int i;

    party_bar_close();
    fight_ui_close();

    for (i = 0; i < GUI_COMP_NUM; ++i)
        if (gui_components[i])
            pixmap_free(gui_components[i]);

    for (i = 0; i < 0x100; ++i)
        if (gui_font[i])
            pixmap_free(gui_font[i]);

    free(gui_palette);

    pixmap_free(gui_life_bar);

    if (paragraphs != NULL)
        free(paragraphs);

}





/*
  set the gui palette
*/

void
gui_set_palette(void)
{
    graphics_set_palette(gui_palette, 0x40, 0x20);
    if (gui_party_bar)
        party_bar_set_palette();
}



/*
  mouse: clickable areas of what is on screen

  Every scroll, and the main menu, registers its area and the key each of
  its hotspots stands for ("L. Load Game" -> 'l', "eXit" -> 'x', ...). A
  click is turned into that key, so every dialog works with the mouse
  without knowing about it. The list is emptied whenever the screen is
  redrawn from scratch (gui_clear); the most recently drawn area wins.
*/

#define CLICKMAP_MAX 128

typedef struct {
    int x, y, w, h;
    int key;                    /* 0: covers what is below, no key */
} ClickRegion;

static ClickRegion clickmap[CLICKMAP_MAX];
static int clickmap_num = 0;

/* graphics.c */
extern int window_x, window_y;

/* first text character of the last scroll drawn, and its width; or it is
   a sheet of parchment, which knows itself */
static int scroll_last_x, scroll_last_y, scroll_last_width;
static int scroll_last_sheet = 0;

/* for the next scroll, if it becomes a sheet: columns of its table, and
   whether its lines stand in the middle */
static const int *scroll_tabs = NULL;
static int scroll_centred = 0;

static void gui_clickmap_add(int x, int y, int w, int h, int key);

/* keys only the mouse produces: a row of a list (settings) */
#define GUI_MOUSE_KEY_ROW 0x20000
/* right click where it means "back" but no key does (question topics) */
#define GUI_MOUSE_KEY_BACK 0x20100
/* party bar: a face (+ member), a right click on one, a word (+ word) */
#define GUI_MOUSE_KEY_FACE  0x20200
#define GUI_MOUSE_KEY_SHEET 0x20300
#define GUI_MOUSE_KEY_WORD  0x20400
#define GUI_MOUSE_KEY_HUD   0x20500     /* hud.c's, then _WORD + part */

/* one of the party bar's? (the arrow keys' codes are higher still) */
static int
gui_party_bar_owns(int key)
{
    return key >= GUI_MOUSE_KEY_FACE
        && key < GUI_MOUSE_KEY_WORD + PARTY_BAR_WORDS;
}

/* registers line `line` of the last scroll drawn as a whole */
static void
gui_clickmap_add_scroll_line(int line, int key)
{
    int x, y, w, h;

    if (scroll_last_sheet) {
        parchment_row(line, &x, &y, &w, &h);
        gui_clickmap_add(x, y, w, h, key);
        return;
    }
    gui_clickmap_add(scroll_last_x, scroll_last_y + line * SCROLL_ELEMENT_SIZE,
                     scroll_last_width * SCROLL_ELEMENT_SIZE,
                     SCROLL_ELEMENT_SIZE, key);
}


static void
gui_clickmap_clear(void)
{
    clickmap_num = 0;
    parchment_clear();
}


static void
gui_clickmap_add(int x, int y, int w, int h, int key)
{
    int i;

    /* drawn again: move it to the top instead of adding it twice */
    for (i = 0; i < clickmap_num; ++i)
        if (clickmap[i].x == x && clickmap[i].y == y && clickmap[i].w == w
            && clickmap[i].h == h && clickmap[i].key == key) {
            memmove(clickmap + i, clickmap + i + 1,
                    (clickmap_num - i - 1) * sizeof(ClickRegion));
            clickmap_num--;
            break;
        }

    if (clickmap_num == CLICKMAP_MAX)
        return;
    clickmap[clickmap_num].x = x;
    clickmap[clickmap_num].y = y;
    clickmap[clickmap_num].w = w;
    clickmap[clickmap_num].h = h;
    clickmap[clickmap_num].key = key;
    clickmap_num++;
}


/* key at x, y; 0 on a dialog but not on a hotspot; -1 on nothing */
static int
gui_clickmap_hit(int x, int y)
{
    int i;

    for (i = clickmap_num - 1; i >= 0; --i)
        if (x >= clickmap[i].x && x < clickmap[i].x + clickmap[i].w
            && y >= clickmap[i].y && y < clickmap[i].y + clickmap[i].h)
        {
            /* the round map and its buttons fill only part of theirs */
            if (clickmap[i].key == GUI_MOUSE_KEY_HUD) {
                int part = hud_at(x, y);

                if (part < 0)
                    continue;
                return GUI_MOUSE_KEY_WORD + part;
            }
            return clickmap[i].key;
        }
    return -1;
}


/* a sheet of parchment at x, y takes the place of the last one if it lies
   on it: what is left of that one is gone, so its hotspots are too */
static void
gui_clickmap_new_sheet(int x, int y, int w, int h)
{
    static ClickRegion old;
    int i, n;

    /* (after gui_clear() there is nothing of it here) */
    if (old.x < x + w && x < old.x + old.w && old.y < y + h
        && y < old.y + old.h) {
        for (i = n = 0; i < clickmap_num; ++i)
            if (clickmap[i].x < old.x || clickmap[i].y < old.y
                || clickmap[i].x + clickmap[i].w > old.x + old.w
                || clickmap[i].y + clickmap[i].h > old.y + old.h
                || gui_party_bar_owns(clickmap[i].key))
                clickmap[n++] = clickmap[i];
        clickmap_num = n;
    }
    old.x = x;
    old.y = y;
    old.w = w;
    old.h = h;
    gui_clickmap_add(x, y, w, h, 0);
}


/* key for a hotspot word of a scroll line, 0 if it is none */
static int
gui_hotspot_key(const char *word, int len, int line_has_exit)
{
    int i, upper = 0, upper_at = -1;

    if (len == 2 && word[1] == '.' && isalnum((unsigned char)word[0]))
        return tolower((unsigned char)word[0]);         /* "L." "1." */
    if (len > 2 && word[1] == '.' && isdigit((unsigned char)word[0]))
        return word[0];                                 /* "1.*Sword" */
    if (len == 4 && !strncmp(word, "Tab.", 4))
        return KEY_TAB;
    if (len == 2 && !strncmp(word, "UP", 2))
        return KEY_UP;
    if (len == 4 && !strncmp(word, "DOWN", 4))
        return KEY_DOWN;
    if (len == 4 && !strncmp(word, "PgUp", 4))
        return KEY_PAGEUP;
    if (len == 4 && !strncmp(word, "PgDn", 4))
        return KEY_PAGEDOWN;

    /* "eXit": one capital inside a lower case word */
    for (i = 0; i < len; ++i)
        if (isupper((unsigned char)word[i])) {
            upper++;
            upper_at = i;
        }
    if (upper == 1 && upper_at > 0 && islower((unsigned char)word[0]))
        return tolower((unsigned char)word[upper_at]);

    /* "Question eXit" */
    if (line_has_exit && len > 1 && isupper((unsigned char)word[0])
        && islower((unsigned char)word[1]))
        return tolower((unsigned char)word[0]);

    return 0;
}


/*
  finds the hotspots of a scroll line, its characters from xs[0], xs[1]...
  and y to y + h, and registers them; a hotspot reaches to the next one or the end
  of the line, so "L. Load Game" is clickable as a whole; on parchment's
  plates only to the end of its own (plates)
*/

static void
gui_clickmap_scan_line(const char *line, int width, const int *xs, int y,
                       int h, int plates)
{
    int keys[DEFAULT_SCROLL_WIDTH * 2], starts[DEFAULT_SCROLL_WIDTH * 2];
    int n = 0, len = 0, i, k, has_exit = 0;
    int size = SCROLL_ELEMENT_SIZE;

    while (len < width && line[len])
        ++len;

    /* "<  Frodo  >": the arrows change the character */
    for (i = 0; i < len && line[i] == ' '; ++i)
        ;
    if (i < len && line[i] == '<' && line[len - 1] == '>') {
        gui_clickmap_add(xs[i], y, size, h, KEY_LEFT);
        gui_clickmap_add(xs[len - 1], y, size, h, KEY_RIGHT);
        return;
    }

    /* "(Y/N)" */
    for (i = 0; i + 4 < len; ++i)
        if (!strncmp(line + i, "(Y/N)", 5)) {
            gui_clickmap_add(xs[i], y, xs[i + 2] - xs[i], h, 'y');
            gui_clickmap_add(xs[i + 3], y, xs[i + 5] - xs[i + 3], h, 'n');
            return;
        }

    for (i = 0; i < len; ++i)
        if (i == 0 || line[i - 1] == ' ') {
            for (k = i; k < len && line[k] != ' '; ++k)
                ;
            if (gui_hotspot_key(line + i, k - i, 0) == 'x'
                && islower((unsigned char)line[i]))
                has_exit = 1;
        }

    for (i = 0; i < len && n < DEFAULT_SCROLL_WIDTH * 2; ++i)
        if (line[i] != ' ' && (i == 0 || line[i - 1] == ' ')) {
            for (k = i; k < len && line[k] != ' '; ++k)
                ;
            keys[n] = gui_hotspot_key(line + i, k - i, has_exit);
            if (keys[n]) {
                starts[n] = i;
                n++;
            }
        }

    for (i = 0; i < n; ++i) {
        int end = i + 1 < n ? starts[i + 1] : len;

        while (plates && line[end - 1] == ' ')
            --end;
        gui_clickmap_add(xs[starts[i]], y, xs[end] - xs[starts[i]], h,
                         keys[i]);
    }
}


/*
  clears screen and draws the bounding chain
*/

void
gui_clear(void)
{
    int i;
    Pixmap *pixmap;

    if (*gui_components == NULL)
        return;

    gui_clickmap_clear();

    graphics_set_window(0, 0, screen_width - 1, screen_height - 1);
    graphics_clear_screen();

    gui_set_full_window();


    /* horizontal lines */
    pixmap = gui_components[GUI_CHAIN_HORIZ];
    for (i = gui_components[GUI_CHAIN_NW]->width;
         i < screen_width - gui_components[GUI_CHAIN_NE]->width;
         i += pixmap->width) {
        pixmap_draw(pixmap, i, 1);
        pixmap_draw(pixmap, i, screen_height - pixmap->height);
    }


    /* vertical lines */
    pixmap = gui_components[GUI_CHAIN_VERT];
    for (i = gui_components[GUI_CHAIN_NW]->height;
         i < screen_height - gui_components[GUI_CHAIN_SW]->height;
         i += pixmap->height) {
        pixmap_draw(pixmap, 0, i);
        pixmap_draw(pixmap, screen_width - pixmap->width - 1, i);
    }



    /* screen corners */
    pixmap = gui_components[GUI_CHAIN_NW];
    pixmap_draw(pixmap, 0, 0);

    pixmap = gui_components[GUI_CHAIN_NE];
    pixmap_draw(pixmap, screen_width - pixmap->width, 0);

    pixmap = gui_components[GUI_CHAIN_SW];
    pixmap_draw(pixmap, 0, screen_height - pixmap->height);

    pixmap = gui_components[GUI_CHAIN_SE];
    pixmap_draw(pixmap, screen_width - pixmap->width,
                screen_height - pixmap->height);

}



/*
  draws scroll with a text
*/

void
draw_scroll(int x, int y, int width, int height, const char *text[])
{
    /* size of one scroll element */
    int size = SCROLL_ELEMENT_SIZE;

    int i, j;
    int xs[256 + 1];
    const int *tabs = scroll_tabs;
    int centred = scroll_centred;

    scroll_tabs = NULL;
    scroll_centred = 0;
    scroll_last_sheet = 0;
    charsheet_scroll();

    /* on parchment: shown at the window's resolution, not in here */
    if (parchment_enabled
        && parchment_show(width < 0 ? PARCHMENT_CORNER
                          : centred ? PARCHMENT_CENTRE : PARCHMENT_FLOAT,
                          window_x + x, window_y + y, abs(width), height,
                          text, tabs)) {
        int sx, sy, sw, sh;

        scroll_last_sheet = 1;
        parchment_area(&sx, &sy, &sw, &sh);
        gui_clickmap_new_sheet(sx, sy, sw, sh);
        for (j = 0; j < height; ++j) {
            parchment_letters(j, xs);
            parchment_row(j, &sx, &sy, &sw, &sh);
            gui_clickmap_scan_line(text[j], abs(width), xs, sy, sh,
                                   parchment_plates(j));
        }
        return;
    }

    /* if width<0 draw the scroll in SE corner */


    if (width < 0) {
        width = -width;
        x = screen_width - 8 - size * (2 + width);
        y = screen_height - size * (2 + height);
        /* the party bar's words stay in sight: above them if it fits */
        if (gui_party_strip_shown()) {
            PartyBarRect bar;
            int h = size * (2 + height);
            party_bar_area(&bar);
            if (x < bar.x + bar.w && x + size * (2 + width) > bar.x
                && bar.y - h >= SCROLL_ELEMENT_SIZE)
                y = bar.y - h;
        }
    }

    /* first draw an empty scroll */

    for (i = 0; i < width; ++i) {
        pixmap_draw(gui_components[GUI_SCROLL_TOP], x + (i + 1) * size, y);
        for (j = 0; j < height; ++j)
            pixmap_draw(gui_components[GUI_SCROLL_EMPTY],
                        x + (i + 1) * size, y + (j + 1) * size);
        pixmap_draw(gui_components[GUI_SCROLL_BOT],
                    x + (i + 1) * size, y + (height + 1) * size);
    }

    pixmap_draw(gui_components[GUI_SCROLL_NW], x, y);
    pixmap_draw(gui_components[GUI_SCROLL_SW], x, y + (height + 1) * size);
    pixmap_draw(gui_components[GUI_SCROLL_NE], x + (width + 1) * size, y);
    pixmap_draw(gui_components[GUI_SCROLL_SE], x + (width + 1) * size,
                y + (height + 1) * size);

    /* next draw the text */
    for (j = 0; j < height; ++j)
        for (i = 0; i < width; ++i) {
            if (gui_font[(Uint8)text[j][i]])
                pixmap_draw(gui_font[(Uint8)text[j][i]],
                            x + (i + 1) * size, y + (j + 1) * size);
            if (text[j][i] == 0)
                break;
        }

    /* mouse: the scroll covers what is below it; its hotspots are keys
       (positions are relative to the graphics window) */
    gui_clickmap_add(window_x + x, window_y + y, (width + 2) * size,
                     (height + 2) * size, 0);
    for (i = 0; i <= width && i <= 256; ++i)
        xs[i] = window_x + x + (i + 1) * size;
    for (j = 0; j < height; ++j)
        gui_clickmap_scan_line(text[j], width < 256 ? width : 256, xs,
                               window_y + y + (j + 1) * size, size, 0);
    scroll_last_x = window_x + x + size;
    scroll_last_y = window_y + y + size;
    scroll_last_width = width;
}








/*
  set the map drawing area
*/

void
gui_set_map_area(int *width, int *height)
{

    /* the fight screen has no frame, nor has the party bar's map: it lies
       over the chain gui_clear() draws */
    if (fight_ui_on() || gui_party_bar_shown()) {
        *width = screen_width;
        *height = screen_height;
        graphics_set_window(0, 0, screen_width - 1, screen_height - 1);
        return;
    }

    if (dialog_mode < MAIN_MENU
        || screen_width > 320 /* Draw whole map for large screens */ ) {

#if PIXEL_PRECISE

        *width = screen_width - 16;
        *height = screen_height - 16;

        graphics_set_window(8, 8, 8 + *width - 1, 8 + *height - 1);

#else

        *width = screen_width - 17;
        *height = screen_height - 17;

        graphics_set_window(8, 9, 8 + *width - 1, 9 + *height - 1);

#endif
    } else {
#if PIXEL_PRECISE

        *width = screen_width - 16;
        *height = screen_height - 8 - gui_components[GUI_MENU]->height;

        graphics_set_window(8, 8, 8 + *width - 1, 8 + *height - 1);

#else

        *width = screen_width - 17;
        *height = screen_height - 8 - gui_components[GUI_MENU]->height - 2;

        graphics_set_window(8, 9, 8 + *width - 1, 9 + *height - 1);

#endif
    }

}




/*
  set the window over whole screen
*/

void
gui_set_full_window(void)
{
#if PIXEL_PRECISE
    graphics_set_window(0, 0, screen_width - 1, screen_height - 2);
#else
    graphics_set_window(0, 0, screen_width - 1, screen_height - 1);
#endif
}




/*
  draws main menu
 */

#define MAX_LIFE_BAR 55

/*
  the party bar (setting menu_bar = party): faces of the party along the
  top of the map with life under each, the leader framed gold, and a
  bar of the original menu's pictures along its bottom (a word shows when
  the pointer is on one); the map keeps its full height.
  A click
  on a face makes them leader (as SELECT LEADER), a right click opens
  their sheet (items: Equip/Use, Give, Drop); the words are keys.
*/

static PartyBarLayout bar_layout;
static Character *bar_members[PARTY_BAR_MEMBERS];
static int bar_n = 0;
static int bar_word_keys[PARTY_BAR_WORDS];
static int bar_dim = 0;         /* icons with nothing to do */
static const char *bar_words[PARTY_BAR_WORDS];
static int bar_targets = 0;     /* faces the Give dialog offers */

/* Drop / Give confirmations go back to the sheet */
static int sheet_active = 0;
static int big_map = 0;         /* Tab shows the round map, large */
static int sheet_item = -1;      /* chosen */
static int sheet_first;          /* the first of the ten shown */
static Character *sheet_of = NULL;      /* by whom */
static void gui_sheet_show(void);
static void gui_sheet_page(int under);

int
gui_party_bar_setting(void)
{
    return gui_party_bar;
}

int
gui_party_bar_shown(void)
{
    return gui_party_bar && !fight_ui_on() && game_get_leader() != NULL
        && dialog_mode != DIALOG_BOOK && dialog_mode != DIALOG_DIED;
}

/* its pictures along the bottom: with the simple bar only in fights */
int
gui_party_strip_shown(void)
{
    return gui_party_bar_shown()
        && (gui_party_bar != BAR_SIMPLE || combat_get_mode());
}

int
gui_hud_shown(void)
{
    return gui_party_bar == BAR_SIMPLE && gui_party_bar_shown()
        && !combat_get_mode();
}

const char *
gui_big_map(void)
{
    return big_map && dialog_mode == DIALOG_MAP ? game_place_name() : NULL;
}

int
gui_hint_shown(void)
{
    return gui_hud_shown() && dialog_mode == DIALOG_NONE;
}

/* 1 if the action of this key has nothing to do now: the same lists
   its dialog would show (for choosed_character, else the leader, as
   main_menu_show() picks) are empty */
static int
party_bar_idle(int key)
{
    int codes[10], buy;
    CommandSpot *spot;
    Character *c = choosed_character ? choosed_character : game_get_leader();

    if (c == NULL)
        return 0;
    switch (key) {
        case 'a':
            return !(combat_get_mode() && combat_in_bow_range(c, codes))
                && map_npc_stay_near(c, codes, 0) <= 0;
        case 'g':
            return !(spot = game_get_actual_spot())
                || !spot_get_objects(spot, &buy);
        case 'u':
            return c->items_num <= 0;
        case 's':
            return c->skills_num <= 0;
        case 'm':
            return c->spells_num <= 0;
    }
    return 0;
}

static void
party_bar_show(void)
{
    static const char *map_words[] = { "Attack", "Get", "Talk", "Use",
        "Skill", "Magic", "Journal", "Map", "Options" };
    static const int map_keys[] =
        { 'a', 'g', 't', 'u', 's', 'm', 'j', KEY_TAB, 'o' };
    static const int map_icons[] = { PARTY_ICON_ATTACK, PARTY_ICON_GET,
        PARTY_ICON_TALK, PARTY_ICON_USE, PARTY_ICON_SKILL, PARTY_ICON_MAGIC,
        PARTY_ICON_VIEW, PARTY_ICON_MAP, PARTY_ICON_OPTIONS };
    static const char *combat_words[] =
        { "Attack", "Magic", "Skill", "Use", "End turn" };
    static const int combat_keys[] = { 'a', 'm', 's', 'u', 'x' };
    static const int combat_icons[] = { PARTY_ICON_ATTACK, PARTY_ICON_MAGIC,
        PARTY_ICON_SKILL, PARTY_ICON_USE, PARTY_ICON_EXIT };
    Character *party[LOTR_PARTY_SIZE];
    PartyBarState state;
    int i, n, combat = combat_get_mode();

    n = game_get_party_characters(party);
    if (n > PARTY_BAR_MEMBERS)
        n = PARTY_BAR_MEMBERS;
    memset(&state, 0, sizeof(state));
    for (i = 0; i < n; ++i)
        state.members[i] = bar_members[i] = party[i];
    state.n = bar_n = n;
    state.leader = game_get_leader();
    state.turn = combat ? choosed_character : NULL;
    state.targets = dialog_mode == DIALOG_SHEET_GIVE ? bar_targets : 0;
    state.nwords = combat ? 5 : gui_party_bar == BAR_SIMPLE ? 0 : 9;
    for (i = 0; i < state.nwords; ++i) {
        state.words[i] = combat ? combat_words[i] : map_words[i];
        state.icons[i] = combat ? combat_icons[i] : map_icons[i];
        bar_word_keys[i] = combat ? combat_keys[i] : map_keys[i];
        bar_words[i] = state.words[i];
        if (party_bar_idle(bar_word_keys[i]))
            state.dim |= 1 << i;
    }
    bar_dim = state.dim;

    gui_set_full_window();
    party_bar_draw(&state, &bar_layout);

    /* clicks there never walk */
    gui_clickmap_add(bar_layout.row.x, bar_layout.row.y, bar_layout.row.w,
                     bar_layout.row.h, 0);
    gui_clickmap_add(bar_layout.strip.x, bar_layout.strip.y,
                     bar_layout.strip.w, bar_layout.strip.h, 0);
    for (i = 0; i < state.nwords; ++i)
        gui_clickmap_add(bar_layout.words[i].x, bar_layout.words[i].y,
                         bar_layout.words[i].w, bar_layout.words[i].h,
                         GUI_MOUSE_KEY_WORD + i);
    for (i = 0; i < n; ++i)
        gui_clickmap_add(bar_layout.slots[i].x, bar_layout.slots[i].y,
                         bar_layout.slots[i].w, bar_layout.slots[i].h,
                         GUI_MOUSE_KEY_FACE + i);

    /* the simple bar's round map, journal and options */
    if (gui_hud_shown()) {
        static const int hud_keys[HUD_PARTS] = { KEY_TAB, 'j', 'o', KEY_TAB };
        static const char *hud_words[HUD_PARTS] =
            { "Map", "Journal", "Options", "Map" };
        PartyBarRect r;

        hud_place(&bar_layout.row);
        for (i = 0; i < HUD_PARTS; ++i) {
            bar_word_keys[i] = hud_keys[i];
            bar_words[i] = hud_words[i];
            hud_part(i, &r);
            gui_clickmap_add(r.x, r.y, r.w, r.h, GUI_MOUSE_KEY_HUD);
        }
        hud_note_screen();
    }
}

/* the face under x, y (screen pixels), -1 if none */
static int
party_bar_face_at(int x, int y)
{
    int i;

    for (i = 0; i < bar_n; ++i)
        if (x >= bar_layout.slots[i].x
            && x < bar_layout.slots[i].x + bar_layout.slots[i].w
            && y >= bar_layout.slots[i].y
            && y < bar_layout.slots[i].y + bar_layout.slots[i].h)
            return i;
    return -1;
}

void
main_menu_draw(void)
{
    int life;

    /* the fight screen shows its own (fight_ui_present()) */
    if (fight_ui_on())
        return;

    if (gui_party_bar) {
        party_bar_show();
        return;
    }

    /* the menu bar is 320 wide: centred on a wider screen */
    gui_menu_x = (screen_width - gui_components[GUI_MENU]->width) / 2;
    gui_menu_y = screen_height - gui_components[GUI_MENU]->height;

    pixmap_draw(gui_components[GUI_MENU], gui_menu_x, gui_menu_y);

    portrait_draw(choosed_character->portrait, gui_menu_x + 48,
                  gui_menu_y + 9);

    life = MAX_LIFE_BAR * choosed_character->life / choosed_character->end;
    if (life > MAX_LIFE_BAR)
        life = MAX_LIFE_BAR;
    gui_life_bar->height = life;
    pixmap_draw(gui_life_bar, gui_menu_x + 20,
                gui_menu_y + 9 + MAX_LIFE_BAR - life);
    gui_life_bar->height = 100;

    /* mouse: the ten picture buttons, two rows of five, and the portrait */
    {
        static const char top[5] = { 'a', 'v', 'g', 'u', 's' };
        static const char bottom[5] = { 'm', 't', 'l', 'o', 'x' };
        int i;

        gui_clickmap_add(window_x + gui_menu_x, window_y + gui_menu_y,
                         gui_components[GUI_MENU]->width,
                         gui_components[GUI_MENU]->height, 0);
        for (i = 0; i < 5; ++i) {
            gui_clickmap_add(window_x + gui_menu_x + 120 + 40 * i,
                             window_y + gui_menu_y, 40, 26, top[i]);
            gui_clickmap_add(window_x + gui_menu_x + 120 + 40 * i,
                             window_y + gui_menu_y + 26, 40, 30, bottom[i]);
        }
        gui_clickmap_add(window_x + gui_menu_x + 44, window_y + gui_menu_y,
                         76, 56, 'c');
    }
}





/*
  show main menu
 */


void
main_menu_show(void)
{
    dialog_mode = MAIN_MENU;

    if (dialog_mode == DIALOG_NONE && !combat_get_mode())
        choosed_character = game_get_leader();

    /* in a fight whoever's turn it is, also after a scroll was closed: End
       turn, Magic, Skill and Use are about them */
    if (combat_get_mode() && combat_get_active() != NULL
        && game_in_party(combat_get_active()))
        choosed_character = combat_get_active();

    if (!choosed_character)
        choosed_character = game_get_leader();

    gui_clear();
    game_draw_map();

    main_menu_draw();
}





/*
  quits all menus
*/

/* the conversation was started by clicking on someone: leaving it goes
   back to the map instead of to TALK TO WHO */
static int talk_direct = 0;

/* the book's paragraphs somebody's words point to: shown one after the
   other, then the talk goes on (talk_pages_show()) */
#define TALK_PAGES 16
static int talk_pages[TALK_PAGES];
static int talk_pages_num = 0;  /* 0: none are being shown */
static int talk_pages_pos;
static int talk_pages_text;     /* the talk they belong to */
static int talk_pages_character;
static int talk_pages_lead;     /* it has words of its own before them */
static int talk_pages_done = 0; /* the talk is drawn after its paragraphs */

/* the main menu with the party bar: nothing on the screen shows it, so
   nobody may be left in it (after TALK's eXit, say): the map would stand
   still and take no clicks. Only a character just chosen (C) keeps it, for
   what they are to do next */
static int menu_keep = 0;

void
quit_menu()
{
    dialog_mode = DIALOG_NONE;
    choosed_character = NULL;
    talk_direct = 0;
    talk_pages_num = 0;
    sheet_active = 0;
    start_loading = 0;

    if (combat_get_mode()) {
        main_menu_show();
    } else {
        gui_clear();
        game_draw_map();
        lotr_reset_keyboard();
    }
}



/*
  Change selected character in party
 */
static void
rotate_choosed_character(int delta)
{
    Character *party[LOTR_PARTY_SIZE];
    int num_characters;
    int choosed_index;

    if (combat_get_mode()) {
        fprintf(stderr, "lord: Trying to change character during combat\n");
        return;
    }

    num_characters = game_get_party_characters(party);
    for (choosed_index = 0; choosed_index < num_characters; ++choosed_index)
        if (choosed_character == party[choosed_index])
            break;

    if (choosed_index >= num_characters) {
        fprintf(stderr, "lord: Choosed character is not in the party\n");
        return;
    }

    choosed_index += delta;
    choosed_index = choosed_index % num_characters;
    choosed_index += num_characters;
    choosed_index = choosed_index % num_characters;

    choosed_character = party[choosed_index];

    main_menu_show();
}



/*
  Choose the next character
 */
static void
choose_next_character(void)
{
    rotate_choosed_character(1);
}



/*
  Choose the previous character
 */
static void
choose_prev_character(void)
{
    rotate_choosed_character(-1);
}


#define MAX_MESSAGELINES 256


/*
  format message text
 */

char *
format_text(const char *_text, int *lines, int width,
            const char *formatted_text[])
{
    int n;
    char *text, *t;
    int i, j, line;

    n = strlen(_text);
    t = text = lotr_malloc(n + 1);
    memcpy(text, _text, n);
    text[n] = 0;

    /* format text */

    line = 0;
    i = j = 0;

    while (t[j] != 0) {
        if (t[j] == ' ')
            i = j;
        if (j == width && i > 0) {
            t[i] = 0;
            formatted_text[line++] = t;
            t = t + i + 1;
            i = j = 0;
        }
        ++j;
    }


    if (j != 0) {
        t[j] = 0;
        formatted_text[line++] = t;
    }

    if (line == 1) {
        formatted_text[line++] = t + j;
    }

    *lines = line;
    return text;

}


/* a message goes from edge to edge, or in the middle on parchment */
static int
message_x(int width)
{
    return parchment_enabled
        ? (screen_width - (width + 2) * SCROLL_ELEMENT_SIZE) / 2
        : SCROLL_ELEMENT_SIZE;
}


/*
  shows a message
 */
void
gui_message(const char *text, int small_window)
{
    const char *formatted_text[MAX_MESSAGELINES];
    int width;
    int y;
    char *tmptext;
    int lines;


    if (text == NULL)
        return;

    if (small_window) {
        main_menu_show();
        width = DEFAULT_SCROLL_WIDTH;
    } else {
        if (dialog_mode != DIALOG_BOOK) {
            gui_clear();
            game_draw_map();
        }
        width = screen_width / SCROLL_ELEMENT_SIZE - 4;
        if (parchment_enabled && width > PARCHMENT_COLS)
            width = PARCHMENT_COLS;
        scroll_centred = 1;
    }

    if (dialog_mode != DIALOG_BOOK)
        dialog_mode = DIALOG_MESSAGE;

    tmptext = format_text(text, &lines, width, formatted_text);

    y = 128;
    if (lines > 6)
        y -= SCROLL_ELEMENT_SIZE * (lines - 6);
    if (y < SCROLL_ELEMENT_SIZE)
        y = SCROLL_ELEMENT_SIZE;

    if (small_window) {
        /* a scroll is always as high; parchment as high as it needs */
        while (lines > 1 && parchment_enabled && !formatted_text[lines - 1][0])
            --lines;
        while (lines < 7 && !parchment_enabled)
            formatted_text[lines++] = "";
        draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, min(lines, 7),
                    formatted_text);
    } else if (gui_party_strip_shown()) {
        /* above the party bar's words */
        PartyBarRect bar;
        party_bar_area(&bar);
        y = bar.y - SCROLL_ELEMENT_SIZE * (lines + 2);
        if (y > 128)
            y = 128;
        if (y < SCROLL_ELEMENT_SIZE)
            y = SCROLL_ELEMENT_SIZE;
        draw_scroll(message_x(width), y, width, lines, formatted_text);
    } else {
        draw_scroll(message_x(width), 128, width, lines, formatted_text);
    }

    free(tmptext);

}


static void talk_pages_show(void);

/*
  the party has fallen, or the list of saved games for that is open
*/

int
gui_game_over(void)
{
    return dialog_mode == DIALOG_DIED || defeat_loading;
}



/*
  after a defeat: the list of saved games, or the end if there is none
*/

static void
gui_defeat_load(void)
{
    char v[16];
    int slot, map, leader_id, any = 0;
    time_t mtime;

    if (lotr_setting_get("after_defeat", v, sizeof(v)) && !strcmp(v, "quit"))
        exit(0);
    for (slot = 1; slot <= GAME_SLOT_LAST; ++slot)
        if (game_save_info(slot, &map, &leader_id, &mtime) > 0)
            any = 1;
    if (!any || !game_can_leave_frame())
        exit(0);

    combat_abandon();
    graphics_set_window(0, 0, screen_width - 1, screen_height - 1);
    graphics_clear_screen();
    gui_set_palette();
    gui_clear();
    map_set_palette();
    shapes_set_palette();
    defeat_loading = 1;
    lotr_reset_keyboard();
    dialog_load_show();
}


/*
  the saved game written last, 0 if there is none
*/

static int
gui_newest_save(void)
{
    int slot, map, leader_id, newest = 0;
    time_t mtime, last = 0;

    for (slot = 1; slot <= GAME_SLOT_LAST; ++slot)
        if (game_save_info(slot, &map, &leader_id, &mtime) > 0
            && (newest == 0 || mtime > last)) {
            newest = slot;
            last = mtime;
        }
    return newest;
}


/*
  the program has started: the list of saved games, if there are any
*/

void
gui_start_list(void)
{
#if !PIXEL_PRECISE
    char v[16];

    if (lotr_setting_get("start_list", v, sizeof(v)) && !strcmp(v, "off"))
        return;
    if (gui_newest_save() == 0)
        return;
    game_draw_map();
    start_loading = 1;
    lotr_reset_keyboard();
    dialog_load_show();
#endif
}


/*
  parse message keyboard input
*/
void
dialog_message_key(int key)
{
    if (key == KEY_ENTER || key == ' ' || key == 'x') {
        if (talk_pages_num) {
            /* eXit leaves out the ones to come (they are in the journal) */
            if (key == 'x')
                talk_pages_pos = talk_pages_num;
            talk_pages_show();
            return;
        }
        if (dialog_mode == DIALOG_DIED) {
            if (dialog_died_show_cartoon)
                cartoon_play("cart10");
            gui_defeat_load();
            return;
        }
#ifdef TTT
        if (dialog_mode == DIALOG_BOOK) {
            gui_set_palette();
            map_set_palette();
            shapes_set_palette();
            gui_clear();
        }
#endif
        quit_menu();
    }

}



/*
  shows a question
 */


void
gui_question(char *text)
{
    static char asked[2048];

    /* two in Lothlorien do not say what to press */
    if (!PIXEL_PRECISE && strstr(text, "(Y/N)") == NULL
        && strlen(text) + 7 < sizeof(asked)) {
        snprintf(asked, sizeof(asked), "%s (Y/N)", text);
        text = asked;
    }
    gui_message(text, 0);
    lotr_reset_keyboard();
    dialog_mode = DIALOG_MESSAGE_YN;
}



/*
  parse question keyboard input
*/


void
dialog_message_yn_key(int key)
{
    if (key == 'n') {
        spot_if_result(game_get_actual_spot(), 0);
        quit_menu();
    }
    if (key == 'y') {
        spot_if_result(game_get_actual_spot(), 1);
        quit_menu();
    }
}


void
gui_dialog_wait(int mode) {
    while (dialog_mode == mode) {
        lotr_poll_events();
        gui_frame();
        map_animate_frame();
        graphics_update_screen();
        lotr_timer(50);
    }
}


void
gui_message_wait(const char *text, int small_window)
{
    gui_message(text, small_window);
    gui_dialog_wait(DIALOG_MESSAGE);
}

/*
  shows dialog saying that the player is dead
  if no text is given a default is used
 */
void
gui_died_show(const char *text, int show_cartoon)
{
    if (text == NULL)
        text =
            "You have failed. Sauron has finally recovered the Ring. Your quest is Over.";
    gui_message(text, 1);
    dialog_mode = DIALOG_DIED;
    dialog_died_show_cartoon = show_cartoon;
    gui_dialog_wait(DIALOG_DIED);
    /* does not return: a game loaded there goes on with a new frame */
    while (defeat_loading)
        gui_dialog_wait(DIALOG_LOAD);
}

/*
  shows a help message
 */

void
gui_help_show()
{
    /* what 1990 did not have, on the new scrolls only */
    static const char *const more_text[] = {
        " J    Journal     F5   Quicksave",
        " Tab  Map         F9   Quickload",
        " F7   Other look  F12  Make a note",
        " F8   HD map",
        ""
    };
    const char *help_text[] = {
        "",
        gui_wasd ? " W A S D, arrows - move" : " Arrows - move character",
        " Space  - game menu",
        " Escape - exit/options menu",
#ifndef DEBUG
        " Shift  - 4x time compression",
#endif
        "",
        gui_wasd ? " F  Attack        O  Options"
            : " A  Attack        O  Options",
        " C  Choose char.  Q  Quit game",
        " G  Get/Buy       T  Talk",
        gui_wasd ? " H  Help          K  Skill" : " H  Help          S  Skill",
        " L  Set leader    U  Use",
        " M  Magic         V  View char. ",
#ifdef DEBUG
        "",
        " Cheating:",
        "            W  Wizard console",
        "       Ctrl+W  Print script",
        "  Ctrl+Arrows  Noclip mode",
        " Shift+Arrows  Fast noclip",
#endif
        "",
        "", "", "", "", ""      /* room for more_text */
    };
    /* what the keys do on the new fight screen */
    const char *const fight_text[] = {
        "",
        gui_wasd ? " W A S D, arrows - walk" : " Arrows - walk",
        " Click a lit square - walk there",
        " Click an enemy - go and attack",
        "",
        gui_wasd ? " F  Attack     1-5  Way to fight"
            : " A  Attack     1-5  Way to fight",
        gui_wasd ? " M  Magic      K    Skill"
            : " M  Magic      S    Skill",
        " U  Use        V    View char.",
        " X  End turn   Esc  Close a list",
        " H  Help       Q    Quit game",
        "",
        " F7  Other look    F9   Quickload",
        " F8  HD map        F12  Make a note",
        ""
    };
    int more = sizeof(more_text) / sizeof(const char *);
    int lines = sizeof(help_text) / sizeof(const char *) - more;
    int width = 0;
    int xoff, yoff;
    int i;

    if (parchment_enabled && fight_ui_on()) {
        lines = sizeof(fight_text) / sizeof(const char *);
        for (i = 0; i < lines; ++i)
            help_text[i] = fight_text[i];
    } else if (parchment_enabled) {
        if (gui_party_bar_shown()) {    /* no menu for Space to open */
            for (i = 2; i < lines - 1; ++i)
                help_text[i] = help_text[i + 1];
            --lines;
        }
        for (i = 0; i < more; ++i)
            help_text[lines++] = more_text[i];
    }

    for (i = 0; i < lines; ++i) {
        int len = strlen(help_text[i]);
        width = max(len, width);
    }

    xoff = (screen_width - (width + 2) * SCROLL_ELEMENT_SIZE) / 2;
    yoff = (screen_height - (lines + 2) * SCROLL_ELEMENT_SIZE) / 2;

    dialog_mode = DIALOG_MESSAGE;

    draw_scroll(xoff, yoff, width, lines, help_text);
}


/*
  draws gui paragraph scroll
*/

void
gui_paragraph_scroll(void)
{
    const char *formatted_text[MAX_MESSAGELINES];
    int lines, width, x, y;

    gui_clear();
    game_draw_map();
#ifndef TTT
    width = 32;
#else
    width = 36;
#endif

    if (paragraphs[gui_paragraph_pos] == 0x5)
        ++gui_paragraph_pos;

    lines = 0;
    while (paragraphs[gui_paragraph_pos] != 0x10 &&
           paragraphs[gui_paragraph_pos] != 0x5 && lines < MAX_MESSAGELINES) {
        /* add one line */
        formatted_text[lines] = paragraphs + gui_paragraph_pos;

        while (paragraphs[gui_paragraph_pos] != 0x0d &&
               paragraphs[gui_paragraph_pos] != 0)
            ++gui_paragraph_pos;
        paragraphs[gui_paragraph_pos] = 0;

        gui_paragraph_pos += 2;
        lines++;
    }

    /* the book's questions do not say what to press, and without it there
       is nothing to click either */
    if (!PIXEL_PRECISE && gui_paragraph_isquestion
        && paragraphs[gui_paragraph_pos] == 0x10
        && lines + 2 <= MAX_MESSAGELINES) {
        if ((lines + 4) * SCROLL_ELEMENT_SIZE <= screen_height)
            formatted_text[lines++] = "";
        formatted_text[lines++] = "             (Y/N)";
    }

    x = (screen_width - (width + 2) * SCROLL_ELEMENT_SIZE) / 2;
    y = (screen_height - (lines + 2) * SCROLL_ELEMENT_SIZE) / 2;

    draw_scroll(x, y, width, lines, formatted_text);
}



static void
gui_paragraph_start(int num, int question)
{

    if (num < 0 || num > PARAGRAPHS_NUM)
        num = 0;

    gui_paragraph_isquestion = question;
    gui_paragraph_pos = paragraphs_off[num];

    gui_paragraph_scroll();

    if (paragraphs[gui_paragraph_pos] == 0x10) {
        /* paragraph does not continue */
        dialog_mode = DIALOG_MESSAGE;
    } else {
        /* paragraph continues */
        dialog_mode = DIALOG_PARAGRAPH;
    }

}



/*
  shows a paragraph
*/

void
gui_paragraph(int num)
{
    if (paragraphs == NULL) {
        gui_message(game_get_paragraph_text(num, 0), 0);
        return;
    }

    gui_paragraph_start(num, 0);
}



/*
  shows a question paragraph
*/

void
gui_paragraph_question(int num)
{
    if (paragraphs == NULL) {
        gui_question(game_get_paragraph_text(num, 1));
        return;
    }

    gui_paragraph_start(num, 1);

    if (dialog_mode != DIALOG_PARAGRAPH) {
        lotr_reset_keyboard();
        dialog_mode = DIALOG_MESSAGE_YN;
    }
}


/*
  parse paragraph keyboard input
*/

void
dialog_paragraph_key(int key)
{
    if (key == KEY_ENTER || key == ' ' || key == 'x') {
        gui_paragraph_scroll();

        if (paragraphs[gui_paragraph_pos] == 0x10) {
            /* paragraph does not continue */
            if (gui_paragraph_isquestion) {
                lotr_reset_keyboard();
                dialog_mode = DIALOG_MESSAGE_YN;
            } else
                dialog_mode = DIALOG_MESSAGE;
        } else {
            /* paragraph continues */
            dialog_mode = DIALOG_PARAGRAPH;
        }
    }

}

#define MAX_SPOTLINES 4096
static const char *spot_formatted_text[MAX_SPOTLINES];
static int spot_formatted_text_lines = -1;
static int spot_formatted_text_pos = -1;
static int spot_print_xoff = -1;
static int spot_scroll_width = 256;

/*
  show the active spot
*/
void
dialog_print_active_spot()
{
    Character *leader;
    CommandSpot *spot;
    char *spot_string;
    int screen_height_els = screen_height / SCROLL_ELEMENT_SIZE;
    int lines;

    if (dialog_mode != DIALOG_SPOT_PRINT || spot_formatted_text_lines < 0) {
        char *buf;
        int i;

        if ((leader = game_get_leader()) == NULL)
            return;

        if ((spot = map_get_spot(leader)) == NULL)
            return;

        spot_string = spot_get_string(spot);

        dialog_mode = DIALOG_SPOT_PRINT;

        /* Format the code */
        spot_formatted_text_pos = 0;
        spot_formatted_text_lines = 0;
        spot_print_xoff = 0;
        buf = spot_string;

        while (spot_formatted_text_lines < MAX_SPOTLINES && *buf) {
            spot_formatted_text[spot_formatted_text_lines++] = buf;
            while (*buf && *buf != '\n')
                buf++;

            /* new line found */
            if (*buf) {
                *buf = 0;
                buf++;
            }
        }

        spot_scroll_width = screen_width / SCROLL_ELEMENT_SIZE;
        for (i = 0; i < spot_formatted_text_lines; ++i)
            spot_scroll_width =
                max(spot_scroll_width, strlen(spot_formatted_text[i]));
    }

    lines =
        min(screen_height_els,
            spot_formatted_text_lines - spot_formatted_text_pos);
    draw_scroll(-SCROLL_ELEMENT_SIZE * (spot_print_xoff + 1),
                -SCROLL_ELEMENT_SIZE, 256, lines,
                spot_formatted_text + spot_formatted_text_pos);
}


/*
  parse spot print key
*/

void
dialog_print_active_spot_key(int key)
{
    int screen_height_els = screen_height / SCROLL_ELEMENT_SIZE;
    int screen_width_els = screen_width / SCROLL_ELEMENT_SIZE;
    int pg_size = max(screen_height_els - 2, 1);
    int last_pos = spot_formatted_text_pos;
    int last_xoff = spot_print_xoff;

    if (key == KEY_ENTER || key == 'x' || key == 'q') {
        spot_formatted_text_lines = -1;
        quit_menu();
    }

    if (key == KEY_UP) {
        spot_formatted_text_pos--;
    } else if (key == KEY_DOWN) {
        spot_formatted_text_pos++;
    } else if (key == KEY_PAGEUP) {
        spot_formatted_text_pos -= pg_size;
    } else if (key == KEY_PAGEDOWN) {
        spot_formatted_text_pos += pg_size;
    } else if (key == KEY_LEFT) {
        spot_print_xoff--;
    } else if (key == KEY_RIGHT) {
        spot_print_xoff++;
    }

    if (spot_formatted_text_pos + screen_height_els > spot_formatted_text_lines)
        spot_formatted_text_pos = spot_formatted_text_lines - screen_height_els;

    if (spot_formatted_text_pos < 0)
        spot_formatted_text_pos = 0;

    if (spot_print_xoff + screen_width_els > spot_scroll_width)
        spot_print_xoff = spot_scroll_width - screen_width_els;

    if (spot_print_xoff < 0)
        spot_print_xoff = 0;

    /* Redraw the scroll */
    if (last_pos != spot_formatted_text_pos || last_xoff != spot_print_xoff) {
        dialog_print_active_spot();
    }
}


#ifdef TTT

/*
  shows a book with the next chapter in TTT
*/

void
gui_book(char *text)
{

    graphics_set_background("back");
    gui_set_palette();

    portrait_draw(game_get_leader()->portrait, 168, 51);

    dialog_mode = DIALOG_BOOK;
    gui_message(text, 0);
    lotr_reset_keyboard();
}

#endif




/*
  shows confirm scroll
 */


void
gui_confirm_scroll(char *text)
{
    const char *scroll_text[7];
    char *tmptext;
    const char *formatted_text[MAX_MESSAGELINES];
    int lines, i;

    tmptext = format_text(text, &lines, DEFAULT_SCROLL_WIDTH, formatted_text);

    for (i = 0; i < lines && formatted_text[i][0] && i < 6; ++i)
        scroll_text[i] = formatted_text[i];

    scroll_text[i++] = "Are you sure? (Y/N)";

    lines = parchment_enabled ? i : 7;
    for (; i < 7; ++i)
        scroll_text[i] = "";

    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, lines, scroll_text);
    free(tmptext);
}


/*
  show options menu
 */


void
dialog_options_show(void)
{

    const char *text[8] = {
        "OPTIONS",
        "L. Load Game",
        "S. Save Game",
        "Q. Quit Game",
        "P. Pause Game",
        "M. Start/Stop Music",
        "C. Configure",
        "X. Exit"
    };

    dialog_mode = DIALOG_OPTIONS;
    dialog_confirm = 0;

    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, 8, text);

}



/*
  show save menu
 */


#if !PIXEL_PRECISE

/* the save/load list uses a full width scroll */
#define SAVELOAD_SCROLL_WIDTH 36
#define SAVELOAD_LINE_SIZE    (SAVELOAD_SCROLL_WIDTH + 1)


/*
  one line of the save/load list: key, leader, region and date of the slot
*/

static void
dialog_saveload_line(char *line, char key, int slot)
{
    int map, leader_id;
    time_t mtime;
    char date[16];
    char leader_name[11];
    struct tm *tm;

    switch (game_save_info(slot, &map, &leader_id, &mtime)) {
        case 0:
            snprintf(line, SAVELOAD_LINE_SIZE, "%c -- empty --", key);
            break;

        case -1:
            snprintf(line, SAVELOAD_LINE_SIZE, "%c (damaged save)", key);
            break;

        default:
            tm = localtime(&mtime);
            if (mtime == 0 || tm == NULL
                || !strftime(date, sizeof(date), "%d %b %H:%M", tm))
                date[0] = 0;
            /* first name only: "Frodo Baggins" would not fit */
            snprintf(leader_name, sizeof(leader_name), "%.10s",
                     character_get(leader_id)->name);
            leader_name[strcspn(leader_name, " ")] = 0;
            snprintf(line, SAVELOAD_LINE_SIZE, "%c %-10s %-10.10s %.12s",
                     key, leader_name, game_map_name(map), date);
            break;
    }
}


/*
  draws the save/load list; loading also offers the quick and auto saves
*/

static void
dialog_saveload_draw(int load)
{
    static const int tabs[] = { 2, 13, 24, 0 };
    char lines[GAME_SLOT_MAX + 6][SAVELOAD_LINE_SIZE];
    const char *text[GAME_SLOT_MAX + 6];
    int n = 0;
    int i;

    snprintf(lines[n++], SAVELOAD_LINE_SIZE, "%s",
             start_loading ? "Go on with a saved game?"
             : load ? "Load  Quick Auto Timed Before fight" : "Save Game");

    if (load) {
        dialog_saveload_line(lines[n++], 'Q', GAME_SLOT_QUICK);
        dialog_saveload_line(lines[n++], 'A', GAME_SLOT_AUTO);
        dialog_saveload_line(lines[n++], 'T', GAME_SLOT_TIMED);
        dialog_saveload_line(lines[n++], 'B', GAME_SLOT_FIGHT);
    }

    for (i = 1; i <= GAME_SLOT_MAX; ++i)
        dialog_saveload_line(lines[n++], '0' + i, i);

    snprintf(lines[n++], SAVELOAD_LINE_SIZE, "%s",
             !load ? "X. Exit"
             : start_loading ? "C. Continue  X. Anew"
             : defeat_loading ? "X. Quit"
             : "X. Exit");

    for (i = 0; i < n; ++i)
        text[i] = lines[i];

    scroll_tabs = tabs;
    draw_scroll(0, 0, -SAVELOAD_SCROLL_WIDTH, n, text);

    /* mouse: each slot line is clickable as a whole */
    for (i = 1; i < n - 1; ++i)
        gui_clickmap_add_scroll_line(i, tolower((unsigned char)lines[i][0]));
}

#endif



void
dialog_save_show(void)
{
#if !PIXEL_PRECISE
    dialog_mode = DIALOG_SAVE;
    dialog_confirm = 0;

    dialog_saveload_draw(0);
#else
    const char *text[7] = {
        "Save Game",
        "1. Game One",
        "2. Game Two",
#if PIXEL_PRECISE
        "X. Exit",
        "",
        "",
        ""
#else
        "3. Game Three",
        "4. Game Four",
        "5. Game Five",
        "X. Exit"
#endif
    };

    dialog_mode = DIALOG_SAVE;
    dialog_confirm = 0;

    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, 7, text);
#endif
}



/*
  show load menu
 */


void
dialog_load_show(void)
{
#if !PIXEL_PRECISE
    dialog_mode = DIALOG_LOAD;
    dialog_confirm = 0;

    dialog_saveload_draw(1);
#else
    const char *text[7] = {
        "Load Game",
        "1. Game One",
        "2. Game Two",
#if PIXEL_PRECISE
        "X. Exit",
        "",
        "",
        ""
#else
        "3. Game Three",
        "4. Game Four",
        "5. Game Five",
        "X. Exit"
#endif
    };

    dialog_mode = DIALOG_LOAD;
    dialog_confirm = 0;

    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, 7, text);
#endif
}




/*
  show options message
 */


void
dialog_options_message_show(const char *text[7])
{
    dialog_mode = DIALOG_MESSAGE;
    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, 7, text);
}






/*
  settings: one row per setting, Up/Down choose, Left/Right/Enter change;
  every change is applied at once and remembered in settings.txt
*/

#define SETTINGS_SCROLL_WIDTH 36
#define SETTINGS_LINE_SIZE    (SETTINGS_SCROLL_WIDTH + 1)

enum {
    SETTING_MUSIC,
    SETTING_MUSIC_VOLUME,
    SETTING_EFFECTS_VOLUME,
    SETTING_EFFECTS,
    SETTING_DISPLAY,
    SETTING_FULLSCREEN,
    SETTING_ASPECT,
    SETTING_WIDESCREEN,
    SETTING_HD,
    SETTING_HD_MODELS,
    SETTING_HD_PROPS,
    SETTING_WASD,
    SETTING_CLICK_TALK,
    SETTING_HERE_MENU,
    SETTING_TALK_TOPICS,
    SETTING_HOVER_NAMES,
    SETTING_CURSOR,
    SETTING_MENU_BAR,
    SETTING_FIGHT_SCREEN,
    SETTING_SCROLLS,
    SETTING_CREATURES,
    SETTING_LATE_FIGHTS,
    SETTINGS_NUM
};

static int settings_row = 0;


/* "========--  80%" (the game font has no '#') */
static void
settings_volume_bar(char *buf, size_t size, int percent)
{
    char bar[11];
    int i;

    for (i = 0; i < 10; ++i)
        bar[i] = i < (percent + 5) / 10 ? '=' : '-';
    bar[10] = 0;
    snprintf(buf, size, "%s %3d%%", bar, percent);
}


static void
dialog_settings_draw(void)
{
    static const char *labels[SETTINGS_NUM] = {
        "Music", "Music volume", "Effects volume", "Sound effects",
        "Display", "Fullscreen",
        "Pixel shape", "Widescreen", "HD map", "HD 3D figures",
        "HD props", "W A S D", "Click to talk", "Click leader",
        "Talk topics", "Names on hover", "Mouse pointer", "Menu bar",
        "Fight screen", "Scrolls", "Creature sounds",
        "Late fights"
    };
    static const char *topics_names[3] = { "Off", "Seen", "All (spoilers)" };
    static const char *display_names[LOTR_DISPLAY_FILTERS] = {
        "Sharp", "Smooth", "CRT"
    };
    static const int tabs[] = { 2, 18, 29, 0 };
    char lines[SETTINGS_NUM + 2][SETTINGS_LINE_SIZE];
    char value[24];
    const char *text[SETTINGS_NUM + 2];
    int n = 0, first;
    int i;

    /* the original scroll has room for the rows alone */
    if (parchment_enabled)
        snprintf(lines[n++], SETTINGS_LINE_SIZE,
                 "Settings (arrows choose, change)");
    first = n;

    for (i = 0; i < SETTINGS_NUM; ++i) {
        switch (i) {
            case SETTING_MUSIC:
                snprintf(value, sizeof(value), "%s",
                         !music_available() ? "no music files"
                         : music_is_on() ? "On" : "Off");
                break;
            case SETTING_MUSIC_VOLUME:
                settings_volume_bar(value, sizeof(value), music_get_volume());
                break;
            case SETTING_EFFECTS_VOLUME:
                settings_volume_bar(value, sizeof(value),
                                    effects_get_volume());
                break;
            case SETTING_EFFECTS:
                snprintf(value, sizeof(value), "%s",
                         !effects_clean_available() ? "Original only"
                         : effects_are_clean() ? "Cleaned up" : "Original");
                break;
            case SETTING_DISPLAY:
                snprintf(value, sizeof(value), "%s",
                         display_names[lotr_display_filter()]);
                break;
            case SETTING_FULLSCREEN:
                snprintf(value, sizeof(value), "%s",
                         lotr_fullscreen() ? "On" : "Off");
                break;
            case SETTING_ASPECT:
                snprintf(value, sizeof(value), "%s",
                         lotr_aspect_43() ? "4:3 (original)" : "Square");
                break;
            case SETTING_WIDESCREEN:
                snprintf(value, sizeof(value), "%s",
                         lotr_widescreen() ? "On" : "Off");
                break;
            case SETTING_WASD:
                snprintf(value, sizeof(value), "%s",
                         gui_wasd ? "Walk" : "Shortcuts");
                break;
            case SETTING_CLICK_TALK:
                snprintf(value, sizeof(value), "%s",
                         gui_click_talk ? "On" : "Off");
                break;
            case SETTING_HERE_MENU:
                snprintf(value, sizeof(value), "%s",
                         gui_here_menu ? "Actions here" : "Off");
                break;
            case SETTING_TALK_TOPICS:
                snprintf(value, sizeof(value), "%s",
                         topics_names[gui_talk_topics]);
                break;
            case SETTING_HOVER_NAMES:
                snprintf(value, sizeof(value), "%s",
                         gui_hover_names ? "On" : "Off");
                break;
            case SETTING_CURSOR:
                snprintf(value, sizeof(value), "%s",
                         lotr_cursor_game() ? "Game" : "System");
                break;
            case SETTING_MENU_BAR:
                snprintf(value, sizeof(value), "%s",
                         gui_party_bar == BAR_SIMPLE ? "Simple"
                         : gui_party_bar ? "Party" : "Original");
                break;
            case SETTING_FIGHT_SCREEN:
                snprintf(value, sizeof(value), "%s",
                         fight_ui_enabled ? "New" : "Original");
                break;
            case SETTING_SCROLLS:
                snprintf(value, sizeof(value), "%s",
                         parchment_enabled ? "Parchment" : "Original");
                break;
            case SETTING_CREATURES:
                snprintf(value, sizeof(value), "%s",
                         creature_sounds ? "On" : "Off");
                break;
            case SETTING_LATE_FIGHTS:
                snprintf(value, sizeof(value), "%s",
                         combat_late_harder ? "Harder" : "Original");
                break;
            case SETTING_HD_MODELS:
                snprintf(value, sizeof(value), "%s",
                         lotr_hd_models() ? "On" : "Off");
                break;
            case SETTING_HD_PROPS:
                snprintf(value, sizeof(value), "%s",
                         lotr_hd_props() ? "On" : "Off");
                break;
            default:
                snprintf(value, sizeof(value), "%s",
                         lotr_hd() ? "On" : "Off");
                break;
        }
        snprintf(lines[n++], SETTINGS_LINE_SIZE, "%c %-15s %.18s",
                 i == settings_row ? '>' : ' ', labels[i], value);
    }

    snprintf(lines[n++], SETTINGS_LINE_SIZE, "X. Exit");

    for (i = 0; i < n; ++i)
        text[i] = lines[i];

    scroll_tabs = tabs;
    draw_scroll(0, 0, -SETTINGS_SCROLL_WIDTH, n, text);

    /* mouse: click a line to choose it, click it again to change it */
    for (i = 0; i < SETTINGS_NUM; ++i)
        gui_clickmap_add_scroll_line(first + i, GUI_MOUSE_KEY_ROW + i);
}


void
dialog_settings_show(void)
{
    dialog_mode = DIALOG_SETTINGS;
    dialog_confirm = 0;

    /* the wider scroll covers the options scroll; start from a clean map */
    gui_clear();
    game_draw_map();
    dialog_settings_draw();
}


void
dialog_settings_key(int key)
{
    int delta = 0;

    if (key == 'x') {
        quit_menu();
        return;
    }

    if (key >= GUI_MOUSE_KEY_ROW && key < GUI_MOUSE_KEY_ROW + SETTINGS_NUM) {
        if (settings_row == key - GUI_MOUSE_KEY_ROW)
            delta = 1;
        else
            settings_row = key - GUI_MOUSE_KEY_ROW;
    } else if (key == KEY_UP)
        settings_row = (settings_row + SETTINGS_NUM - 1) % SETTINGS_NUM;
    else if (key == KEY_DOWN)
        settings_row = (settings_row + 1) % SETTINGS_NUM;
    else if (key == KEY_LEFT)
        delta = -1;
    else if (key == KEY_RIGHT || key == KEY_ENTER || key == ' ')
        delta = 1;
    else
        return;

    if (delta)
        switch (settings_row) {
            case SETTING_MUSIC:
                music_set_on(!music_is_on());
                break;
            case SETTING_MUSIC_VOLUME:
                music_set_volume(music_get_volume() + 10 * delta);
                break;
            case SETTING_EFFECTS_VOLUME:
                effects_store_volume(effects_get_volume() + 10 * delta);
                effects_preview();
                break;
            case SETTING_EFFECTS:
                if (effects_clean_available()) {
                    effects_set_clean(!effects_are_clean());
                    effects_preview();
                }
                break;
            case SETTING_DISPLAY:
                lotr_display_filter_step(delta);
                break;
            case SETTING_FULLSCREEN:
                lotr_set_fullscreen(!lotr_fullscreen());
                break;
            case SETTING_HD:
                lotr_set_hd(!lotr_hd());
                break;
            case SETTING_CURSOR:
                lotr_set_cursor_game(!lotr_cursor_game());
                break;
            case SETTING_CREATURES:
                creature_sounds = !creature_sounds;
                lotr_setting_set("creature_sounds",
                                 creature_sounds ? "on" : "off");
                if (creature_sounds)
                    sound_creature(145, CREATURE_ATTACKS);
                break;
            case SETTING_LATE_FIGHTS:
                /* from the next fight on */
                combat_late_harder = !combat_late_harder;
                lotr_setting_set("late_fights", combat_late_harder
                                 ? "harder" : "original");
                break;
            case SETTING_HD_MODELS:
                lotr_set_hd_models(!lotr_hd_models());
                break;
            case SETTING_HD_PROPS:
                lotr_set_hd_props(!lotr_hd_props());
                break;
            case SETTING_WASD:
                gui_wasd = !gui_wasd;
                lotr_setting_set("wasd", gui_wasd ? "on" : "off");
                break;
            case SETTING_CLICK_TALK:
                gui_click_talk = !gui_click_talk;
                lotr_setting_set("click_talk", gui_click_talk ? "on" : "off");
                break;
            case SETTING_HERE_MENU:
                gui_here_menu = !gui_here_menu;
                lotr_setting_set("here_menu", gui_here_menu ? "on" : "off");
                break;
            case SETTING_HOVER_NAMES:
                gui_hover_names = !gui_hover_names;
                lotr_setting_set("hover_names",
                                 gui_hover_names ? "on" : "off");
                break;
            case SETTING_TALK_TOPICS:
                gui_talk_topics = (gui_talk_topics + 3 + delta) % 3;
                lotr_setting_set("talk_topics",
                                 gui_talk_topics == TALK_TOPICS_ALL ? "all"
                                 : gui_talk_topics == TALK_TOPICS_SEEN
                                 ? "seen" : "off");
                break;
            case SETTING_MENU_BAR:
                /* the map window changes height at 320 */
                gui_party_bar = (gui_party_bar + 1) % 3;
                lotr_setting_set("menu_bar", bar_values[gui_party_bar]);
                party_bar_flush();
                dialog_settings_show();
                return;
            case SETTING_FIGHT_SCREEN:
                fight_ui_enabled = !fight_ui_enabled;
                lotr_setting_set("fight_screen",
                                 fight_ui_enabled ? "new" : "original");
                break;
            case SETTING_SCROLLS:
                parchment_enabled = !parchment_enabled;
                lotr_setting_set("scrolls", parchment_enabled
                                 ? "parchment" : "original");
                dialog_settings_show();
                return;
            case SETTING_ASPECT:
            case SETTING_WIDESCREEN:
                /* both change the picture's shape; widescreen's width
                   depends on the pixel shape too */
                if (settings_row == SETTING_ASPECT)
                    lotr_set_aspect_43(!lotr_aspect_43());
                else
                    lotr_set_widescreen(!lotr_widescreen());
                graphics_apply_screen_mode();
                dialog_settings_show();
                return;
        }

    dialog_settings_draw();
}



/*
  map overview (Tab): the whole current map shrunk into the window, parts
  not yet explored left dark, a blinking cross where the party is
*/

#define OVERVIEW_SIZE 176       /* pixels; the map is square */
#define OVERVIEW_X    (14 + (screen_width - SCREEN_WIDTH) / 2)
#define OVERVIEW_Y    12

static Pixmap *overview_map = NULL;     /* clean overview */
static Pixmap *overview_shown = NULL;   /* with the marker */
static int overview_frame = 0;
static int overview_marker_x, overview_marker_y;
static int overview_marker_color, overview_marker_edge;


/* palette entry in [first, last] closest to r, g, b (0-63) */
static int
gui_nearest_color(int r, int g, int b, int first, int last)
{
    extern Uint8 main_palette[0x300];
    int c, d, best = first, bestd = 1 << 30;
    const Uint8 *p;

    for (c = first; c <= last; ++c) {
        p = main_palette + 3 * c;
        d = (p[0] - r) * (p[0] - r) + (p[1] - g) * (p[1] - g)
            + (p[2] - b) * (p[2] - b);
        if (d < bestd) {
            bestd = d;
            best = c;
        }
    }
    return best;
}


static void
dialog_map_draw_marker(int visible)
{
    int i, x, y;
    Uint8 *d = overview_shown->data;

    memcpy(d, overview_map->data, OVERVIEW_SIZE * OVERVIEW_SIZE);
    if (visible)
        for (i = -3; i <= 3; ++i) {
            /* a cross with a dark edge, readable on any ground */
            int pass, w;
            for (pass = 0; pass < 2; ++pass)
                for (w = -1; w <= 1; ++w) {
                    if (pass == 1 && w != 0)
                        continue;
                    x = overview_marker_x + i;
                    y = overview_marker_y + w;
                    if (x >= 0 && y >= 0 && x < OVERVIEW_SIZE
                        && y < OVERVIEW_SIZE)
                        d[y * OVERVIEW_SIZE + x] = pass
                            ? overview_marker_color : overview_marker_edge;
                    x = overview_marker_x + w;
                    y = overview_marker_y + i;
                    if (x >= 0 && y >= 0 && x < OVERVIEW_SIZE
                        && y < OVERVIEW_SIZE)
                        d[y * OVERVIEW_SIZE + x] = pass
                            ? overview_marker_color : overview_marker_edge;
                }
        }
    pixmap_draw(overview_shown, OVERVIEW_X, OVERVIEW_Y);
}


void
dialog_map_show(void)
{
    const char *text[9];
    char region[13];
    Character *leader = game_get_leader();

    dialog_confirm = 0;

    /* the simple bar: its round map grown over the screen, in the same
       look (hud_big_draw()) */
    dialog_mode = DIALOG_NONE;
    big_map = gui_hud_shown();
    if (big_map) {
        PartyBarRect r;

        gui_clear();
        game_draw_map();
        dialog_mode = DIALOG_MAP;
        gui_clickmap_clear();
        gui_clickmap_add(0, 0, screen_width, screen_height, 0);
        hud_part(HUD_PLUS, &r);
        gui_clickmap_add(r.x, r.y, r.w, r.h, KEY_TAB);
        hud_big_close();
        return;
    }
    dialog_mode = DIALOG_MAP;

    if (overview_map == NULL) {
        overview_map = pixmap_new(OVERVIEW_SIZE, OVERVIEW_SIZE);
        overview_shown = pixmap_new(OVERVIEW_SIZE, OVERVIEW_SIZE);
    }
    map_render_overview(overview_map->data, OVERVIEW_SIZE, OVERVIEW_SIZE,
                        gui_nearest_color(0, 0, 0, 0x40, 0xff));

    /* the marker uses interface colours, which night does not darken */
    /* (not the party bar's faces' colours) */
    overview_marker_color = gui_nearest_color(63, 8, 8, 0x40,
                                              gui_party_bar ? 0xbf : 0xff);
    overview_marker_edge = gui_nearest_color(63, 63, 63, 0x40,
                                             gui_party_bar ? 0xbf : 0xff);
    if (leader) {
        /* character coordinates are half map pixels; tiles are 32 */
        overview_marker_x = leader->x * 2 / 32 * OVERVIEW_SIZE
            / (MAP_WIDTH * 4);
        overview_marker_y = leader->y * 2 / 32 * OVERVIEW_SIZE
            / (MAP_HEIGHT * 4);
    } else {
        overview_marker_x = overview_marker_y = -100;
    }

    snprintf(region, sizeof(region), "%s", game_place_name());
    text[0] = region;
    text[1] = "";
    text[2] = "The cross";
    text[3] = "marks you.";
    text[4] = "";
    text[5] = "Dark parts:";
    text[6] = "unexplored.";
    text[7] = "Click: walk";
    text[8] = "Tab. Close";

    gui_clear();
    draw_scroll(196 + (screen_width - SCREEN_WIDTH) / 2, OVERVIEW_Y, 12, 9,
                text);
    overview_frame = 0;
    dialog_map_draw_marker(1);
}


/* blink the marker */
static void
dialog_map_frame(void)
{
    if (big_map)
        return;
    overview_frame = (overview_frame + 1) % 8;
    if (overview_frame == 0 || overview_frame == 5)
        dialog_map_draw_marker(overview_frame == 0);
}


/* the explored ground under screen pixel x, y of the map: map pixels */
static int
dialog_map_where(int x, int y, int *mx, int *my)
{
    if (big_map) {
        if (!hud_big_where(x, y, mx, my))
            return 0;
    } else {
        *mx = (2 * (x - OVERVIEW_X) + 1) * MAP_WIDTH * 64 / OVERVIEW_SIZE;
        *my = (2 * (y - OVERVIEW_Y) + 1) * MAP_HEIGHT * 64 / OVERVIEW_SIZE;
        if (x < OVERVIEW_X || y < OVERVIEW_Y)
            return 0;
    }
    return *mx >= 0 && *my >= 0
        && map_is_explored(map_get_id(), *mx / 128, *my / 128);
}


/* a click there: walk to it */
static void
dialog_map_click(int x, int y)
{
    int mx, my;

    if (!dialog_map_where(x, y, &mx, &my))
        return;
    quit_menu();
    if (!game_travel_to(mx, my))
        gui_message("You know no way there.", 1);
}


void
dialog_map_key(int key)
{
    if (key == KEY_TAB || key == 'x')
        quit_menu();
}



/*
  journal (J): every entry laid out as lines of a full screen scroll,
  newest at the bottom; Up/Down, PgUp/PgDn, Home/End scroll
*/

#define JOURNAL_WIDTH 36
#define JOURNAL_ROWS  21        /* text rows; then a gap and the key help */

static char **journal_lines = NULL;
static int journal_lines_num = 0;
static int journal_lines_max = 0;
static int journal_top = 0;
static int journal_page_deeds = 0;      /* the Deeds page is shown */


static void
journal_add_line(const char *line, int len)
{
    char *copy;

    if (journal_lines_num == journal_lines_max) {
        journal_lines_max = journal_lines_max ? 2 * journal_lines_max : 512;
        journal_lines = realloc(journal_lines,
                                journal_lines_max * sizeof(char *));
        if (journal_lines == NULL) {
            fprintf(stderr, "lotr: out of memory for the journal\n");
            exit(1);
        }
    }
    copy = lotr_malloc(len + 1);
    memcpy(copy, line, len);
    copy[len] = 0;
    journal_lines[journal_lines_num++] = copy;
}


/* word wrap text to the journal width; '\n' starts a new line */
static void
journal_wrap(const char *text, int indent)
{
    char line[JOURNAL_WIDTH + 1];
    int width = JOURNAL_WIDTH - indent;
    int len, n;

    while (*text) {
        if (*text == '\n') {
            ++text;
            continue;
        }

        /* longest run of words that fits, stopping at a line break */
        len = 0;
        n = 0;
        while (text[n] && text[n] != '\n' && n <= width) {
            if (text[n] == ' ')
                len = n;
            ++n;
        }
        if (!text[n] || text[n] == '\n' || n <= width)
            len = n;            /* the rest fits */
        else if (len == 0)
            len = width;        /* one very long word */
        while (len > 1 && text[len - 1] == ' ')
            --len;

        memset(line, ' ', indent);
        memcpy(line + indent, text, len);
        journal_add_line(line, indent + len);

        text += len;
        while (*text == ' ')
            ++text;
    }
}


/*
  paragraph num of para.dat as plain text: its lines joined, with '\n'
  where an indented line starts a new paragraph; NULL if there is none
  (gui_paragraph_scroll() turns line ends into 0, so accept both)
*/

static char *
gui_paragraph_plain(int num)
{
    char *out;
    int pos, end, n = 0;
    int line_start = 1;
    int spaces;

    if (paragraphs == NULL || num < 0 || num > PARAGRAPHS_NUM)
        return NULL;

    pos = paragraphs_off[num];
    for (end = pos; paragraphs[end] != 0x10; ++end)
        ;
    out = lotr_malloc(end - pos + 2);

    while (pos < end) {
        Uint8 c = paragraphs[pos];

        if (c == 0x0d || c == 0 || c == 0x05) {
            line_start = 1;
            ++pos;
            continue;
        }
        if (c == 0x0a) {
            ++pos;
            continue;
        }
        if (line_start) {
            for (spaces = 0; paragraphs[pos + spaces] == ' '; ++spaces)
                ;
            pos += spaces;
            while (n > 0 && out[n - 1] == ' ')
                --n;            /* lines often end in a blank */
            if (n > 0)
                out[n++] = spaces >= 2 ? '\n' : ' ';
            line_start = 0;
            continue;
        }
        out[n++] = (c >= 0x20 && c < 0x7f) ? c : ' ';
        ++pos;
    }
    out[n] = 0;
    return out;
}


static void
journal_build_lines(void)
{
    const JournalEntry *e;
    char line[JOURNAL_WIDTH + 1];
    char *text;
    int region = -2;
    int i, n;

    for (i = 0; i < journal_lines_num; ++i)
        free(journal_lines[i]);
    journal_lines_num = 0;

    for (i = 0; i < journal_size(); ++i) {
        e = journal_entry(i);

        /* a heading whenever the story moves to another region */
        if (e->map / 2 != region / 2 || region == -2) {
            if (journal_lines_num > 0)
                journal_add_line("", 0);
            n = snprintf(line, sizeof(line), "-- %s --",
                         e->map >= 0 ? game_map_name(e->map) : "?");
            journal_add_line(line, n);
            region = e->map;
        }
        journal_add_line("", 0);

        switch (e->type) {
            case JOURNAL_PARAGRAPH:
                text = gui_paragraph_plain(e->paragraph);
                if (text) {
                    journal_wrap(text, 0);
                    free(text);
                } else {
                    n = snprintf(line, sizeof(line), "(Paragraph %d)",
                                 e->paragraph);
                    journal_add_line(line, n);
                }
                break;

            case JOURNAL_TALK:
                if (e->topic[0])
                    n = snprintf(line, sizeof(line), "%.19s, about %.12s:",
                                 e->speaker, e->topic);
                else
                    n = snprintf(line, sizeof(line), "%.19s:", e->speaker);
                journal_add_line(line, n);
                journal_wrap(e->text, 2);
                break;

            default:
                journal_wrap(e->text, 0);
                break;
        }
    }

    if (journal_lines_num == 0) {
        journal_add_line("Your journal is empty.", 22);
        journal_add_line("", 0);
        journal_wrap("Story paragraphs, what people tell you and "
                     "important events will be written here.", 0);
    }
}


/* "20 of 90"; on parchment the letters have their own widths, and a second
   blank puts the total in its column */
static void
deeds_of(char *buf, int size, int score, int total)
{
    snprintf(buf, size, parchment_enabled ? "%d of  %d" : "%d of %d", score,
             total);
}


/* "label ........ value", the value at the right edge */
static void
deeds_add_line(const char *label, const char *value)
{
    char line[JOURNAL_WIDTH + 1];

    snprintf(line, sizeof(line), "%-*.*s%s",
             JOURNAL_WIDTH - (int)strlen(value),
             JOURNAL_WIDTH - (int)strlen(value), label, value);
    journal_add_line(line, strlen(line));
}


/*
  the Deeds page: what was done in each area the party has seen, and how
  many points there are to be had. Never what is missing
*/

static void
deeds_build_lines(void)
{
    char value[32], label[40];
    int i, area;

    for (i = 0; i < journal_lines_num; ++i)
        free(journal_lines[i]);
    journal_lines_num = 0;

    journal_add_line("DEEDS", 5);
    journal_add_line("", 0);
    if (!deeds_shown) {
        journal_wrap("Puzzles solved and good deeds done can earn "
                     "points. This page then lists them, with the "
                     "points there are to be had in each area.", 0);
        journal_add_line("", 0);
        journal_wrap("Nothing else in the game changes. What you have "
                     "done so far counts.", 0);
        return;
    }

    deeds_of(value, sizeof(value), deeds_score(-1), deeds_total(-1));
    deeds_add_line("Score", value);
    for (area = 0; area < DEED_AREAS; ++area) {
        if (!deed_area_seen(area))
            continue;
        journal_add_line("", 0);
        deeds_of(value, sizeof(value), deeds_score(area), deeds_total(area));
        deeds_add_line(deed_area_name(area), value);
        for (i = 0; i < deeds_size(); ++i)
            if (deed_area(i) == area && deed_done(i)) {
                snprintf(label, sizeof(label), "  %s", deed_name(i));
                snprintf(value, sizeof(value), "%d", deed_points(i));
                deeds_add_line(label, value);
            }
    }
}


static void
dialog_journal_draw(void)
{
    const char *text[JOURNAL_ROWS + 2];
    int i;

    for (i = 0; i < JOURNAL_ROWS; ++i)
        text[i] = journal_top + i < journal_lines_num
            ? journal_lines[journal_top + i] : "";
    text[JOURNAL_ROWS] = "";
    if (!journal_page_deeds)
        text[JOURNAL_ROWS + 1] = "PgUp PgDn  Deeds  eXit";
    else if (!deeds_shown)
        text[JOURNAL_ROWS + 1] = "Start  Journal  eXit";
    else if (journal_lines_num > JOURNAL_ROWS)
        text[JOURNAL_ROWS + 1] = "PgUp PgDn  Journal  Hide  eXit";
    else
        text[JOURNAL_ROWS + 1] = "Journal  Hide  eXit";

    draw_scroll(0, 0, -JOURNAL_WIDTH, JOURNAL_ROWS + 2, text);
}


static void
dialog_journal_scroll_to(int top)
{
    if (top > journal_lines_num - JOURNAL_ROWS)
        top = journal_lines_num - JOURNAL_ROWS;
    if (top < 0)
        top = 0;
    journal_top = top;
}


void
dialog_journal_show(void)
{
    dialog_mode = DIALOG_JOURNAL;
    dialog_confirm = 0;

    journal_page_deeds = 0;
    journal_build_lines();
    dialog_journal_scroll_to(journal_lines_num);    /* newest */

    gui_clear();
    game_draw_map();
    dialog_journal_draw();
}


static void
dialog_deeds_show(void)
{
    journal_page_deeds = 1;
    deeds_build_lines();
    dialog_journal_scroll_to(0);

    gui_clear();
    game_draw_map();
    dialog_journal_draw();
}


void
dialog_journal_key(int key)
{
    if (key == 'j' && journal_page_deeds) {
        dialog_journal_show();
        return;
    }
    if (key == 'x' || key == 'j') {
        quit_menu();
        return;
    }
    if (key == 'd' && !journal_page_deeds) {
        dialog_deeds_show();
        return;
    }
    if (journal_page_deeds && key == (deeds_shown ? 'h' : 's')) {
        deeds_shown = !deeds_shown;
        lotr_setting_set("deeds", deeds_shown ? "on" : "off");
        dialog_deeds_show();
        return;
    }

    if (key == KEY_UP)
        dialog_journal_scroll_to(journal_top - 1);
    else if (key == KEY_DOWN)
        dialog_journal_scroll_to(journal_top + 1);
    else if (key == KEY_PAGEUP)
        dialog_journal_scroll_to(journal_top - (JOURNAL_ROWS - 1));
    else if (key == KEY_PAGEDOWN)
        dialog_journal_scroll_to(journal_top + (JOURNAL_ROWS - 1));
    else if (key == KEY_HOME)
        dialog_journal_scroll_to(0);
    else if (key == KEY_END)
        dialog_journal_scroll_to(journal_lines_num);
    else
        return;

    dialog_journal_draw();
}



/*
  parse options menu keyboard input
*/



void
dialog_options_key(int key)
{

    const char *paused_text[7] = { "Paused...", "", "", "", "", "", "" };


    if (dialog_confirm) {
        if (key == 'y') {
            game_closing();
            exit(0);
        }
        if (key == 'n' || key == 'x')
            quit_menu();
    }

    switch (key) {
        case 'x':
            quit_menu();
            break;

        case 'p':
            dialog_options_message_show(paused_text);
            break;

        case 's':
            dialog_save_show();
            break;

        case 'l':
            dialog_load_show();
            break;

        case 'm':
            toggle_music();
            quit_menu();
            break;

        case 'c':
            dialog_settings_show();
            break;

        case 'q':
            gui_confirm_scroll("Quit Game");
            dialog_confirm = 1;

            break;

        default:
            break;

    }

}



/*
  parse save/load menu keyboard input
*/



void
dialog_saveload_key(int key)
{
    int n;

    const char *saved_text[7] =
        { "Save current game,", "done.", "", "", "", "", "" };
    const char *loaded_text[7] =
        { "Load previous game,", "done.", "", "", "", "", "" };
    const char *failed_text[7] =
        { "Save current game,", "failed!", "", "", "", "", "" };

    if (key == 'x') {
        if (defeat_loading)
            exit(0);
        quit_menu();
        return;
    }

    n = 0;
    if (key >= '1' && key <= '9')
        n = key - '0';
    if (dialog_mode == DIALOG_LOAD && key == 'q')
        n = GAME_SLOT_QUICK;
    if (dialog_mode == DIALOG_LOAD && key == 'a')
        n = GAME_SLOT_AUTO;
    if (dialog_mode == DIALOG_LOAD && key == 't')
        n = GAME_SLOT_TIMED;
    if (dialog_mode == DIALOG_LOAD && key == 'b')
        n = GAME_SLOT_FIGHT;
    if (start_loading && (key == 'c' || key == KEY_ENTER))
        n = gui_newest_save();

    if (n) {

#if PIXEL_PRECISE
        if (n > 2)
            return;
#endif
        if (dialog_mode == DIALOG_SAVE) {
#if !PIXEL_PRECISE
            /* clear the wide save list from under the message */
            gui_clear();
            game_draw_map();
#endif
            if (game_save(n))
                dialog_options_message_show(saved_text);
            else
                dialog_options_message_show(failed_text);
            return;
        }
        if (dialog_mode == DIALOG_LOAD) {
            if (game_load(n)) {
                quit_menu();
                dialog_options_message_show(loaded_text);
                if (defeat_loading) {
                    defeat_loading = 0;
                    game_leave_frame();
                }
            }
            return;
        }
    }
}




/*
  show view dialog
 */


void
dialog_view_show(void)
{
    const char *text[7];
    char lines[7][25];
    int name_len;

    int i;

    if (parchment_enabled) {
        gui_sheet_show();
        return;
    }

    main_menu_show();
    dialog_mode = DIALOG_VIEW;

#if PIXEL_PRECISE
    snprintf(lines[0], sizeof(lines[0]), "                    ");
#else
    snprintf(lines[0], sizeof(lines[0]), "<                  >");
#endif
    name_len = strlen(choosed_character->name);
    memcpy(lines[0] + (20 - name_len) / 2,
           choosed_character->name, name_len);


    snprintf(lines[1], sizeof(lines[0]), " Silver:%d", game_get_silver());
    lines[2][0] = 0;
    snprintf(lines[3], sizeof(lines[0]), " Dex.:%-4d Str.:%-4d",
             choosed_character->dex, choosed_character->str);
    snprintf(lines[4], sizeof(lines[0]), " End.:%-4d Luck:%-4d",
             choosed_character->end, choosed_character->luck);
    snprintf(lines[5], sizeof(lines[0]), " Life:%-4d Will:%-4d",
             choosed_character->life, choosed_character->will);
    snprintf(lines[6], sizeof(lines[0]), "       eXit");

    for (i = 0; i < 7; ++i)
        text[i] = lines[i];

    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, 7, text);

}




/*
  parse view keyboard input
*/


void
dialog_view_key(int key)
{

#if !PIXEL_PRECISE
    if (key == KEY_LEFT || key == KEY_RIGHT) {
        if (key == KEY_LEFT)
            choose_prev_character();
        if (key == KEY_RIGHT)
            choose_next_character();

        dialog_view_show();
        return;
    }
#endif

    if (key == KEY_ENTER || key == ' ' || key == 'x')
        main_menu_show();
}




/* GET: what is offered is for sale; its rows, and the line on the silver
   (the last one), with what came of the last choice: a format for the
   silver, or NULL */
int dialog_get_to_buy;
char dialog_buy_texts[11][24];
static const char *dialog_buy_note = NULL;

/* why the last thing was not taken from a pile (new scrolls only) */
static const char *dialog_get_note = NULL;

/* TRADE: whom the last thing was for has no room (new scrolls only) */
static int dialog_trade_full = 0;
#define DIALOG_TRADE_FULL "Can carry no more"


/*
  draw list dialog
 */

static int dialog_list_offset;
static int dialog_list_can_change_character;
static int dialog_list_num;
static int dialog_list_codes[CHARACTER_ITEMS_MAX];
static char *dialog_list_name;
static char *dialog_list_names[CHARACTER_ITEMS_MAX];
#define DIALOG_LIST_PAGE 10
static int dialog_list_can_scroll;

void
dialog_list_draw(int can_change_character)
{
    const char *text[20];
    char lines[20][40];
    int width = DEFAULT_SCROLL_WIDTH;

    int i;
    int num_lines;
    int text_lines = 0;

    int index;
    int object;

    char status_char;

    dialog_list_can_change_character = can_change_character
        && !combat_get_mode();
    num_lines = 5;

#if !PIXEL_PRECISE
    if (dialog_list_can_change_character && choosed_character) {
        int name_len = strlen(choosed_character->name);
        snprintf(lines[text_lines], sizeof(lines[0]), "<                  >");
        memcpy(lines[text_lines++] + (20 - name_len) / 2,
                choosed_character->name, name_len);
        /* a shop: their silver, and what came of the last choice */
        if (dialog_mode == DIALOG_GET
            && (dialog_get_to_buy || dialog_get_note))
            snprintf(lines[text_lines++], sizeof(lines[0]), "%.20s",
                     dialog_buy_texts[10]);
        else if (dialog_mode == DIALOG_TRADE && dialog_trade_full)
            snprintf(lines[text_lines++], sizeof(lines[0]), "%s",
                     DIALOG_TRADE_FULL);
        else
            strncpy(lines[text_lines++], "", 20);
    }

    if (dialog_list_num > 5)
        num_lines = dialog_list_num;
    /* what a pony carries: page by page */
    if (num_lines > DIALOG_LIST_PAGE)
        num_lines = DIALOG_LIST_PAGE;
#endif

    /* Do not write dialog title if first line is used for something else */
    if (text_lines == 0)
        strncpy(lines[text_lines++], dialog_list_name, 20);

    for (i = 0; i < num_lines; ++i)
        if (dialog_list_offset + i < dialog_list_num) {
            index = dialog_list_offset + i;
            status_char = ' ';
            if (dialog_mode == DIALOG_USE || dialog_mode == DIALOG_DISCARD
                || dialog_mode == DIALOG_TRADE) {
                object = choosed_character->items[index];

                if (choosed_character->item_used[index]) {
                    if (object_is_ring(object)
                        && choosed_character->ring_mode == 2)
                        status_char = '!';
                    if (object_is_armour(object))
                        status_char = '&';
                    if (object_is_shield(object))
                        status_char = '^';
                    if (object_is_weapon(object))
                        status_char = '*';
                }
            }
            snprintf(lines[text_lines++], sizeof(lines[0]), "%d.%c%s", (i == 9) ? 0 : i + 1,
                     status_char, dialog_list_names[index]);
        } else {
            strncpy(lines[text_lines++], "", 20);
        }

    dialog_list_can_scroll = dialog_list_num > num_lines;

    if (dialog_list_can_scroll)
        strncpy(lines[text_lines++], "   UP DOWN eXit", 20);
    else
        strncpy(lines[text_lines++], "       eXit", 20);

    for (i = 0; i < text_lines; ++i)
        text[i] = lines[i];

    /* "Numenorean lore (Strider)" */
    if (dialog_mode == DIALOG_HERE)
        for (i = 0; i < text_lines; ++i)
            if ((int) strlen(lines[i]) > width)
                width = (int) strlen(lines[i]);

    draw_scroll(0, 0, -width, text_lines, text);

}





/*
  show attack dialog
 */
void
dialog_attack_show(void)
{
    int i;

    main_menu_show();
    dialog_mode = DIALOG_ATTACK;

    dialog_list_num = 0;

    if (combat_get_mode())
        dialog_list_num =
            combat_in_bow_range(choosed_character, dialog_list_codes);

    if (dialog_list_num == 0)
        dialog_list_num =
            map_npc_stay_near(choosed_character, dialog_list_codes, 0);

    if (dialog_list_num <= 0) {
        main_menu_show();
        return;
    }

    for (i = 0; i < dialog_list_num; ++i)
        dialog_list_names[i] = character_get(dialog_list_codes[i])->name;


    dialog_list_name = "ATTACK";
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);
}





/*
  show skills dialog
 */
void
dialog_skill_show(void)
{
    sheet_active = 0;
    int i;

    main_menu_show();
    dialog_mode = DIALOG_SKILL;

    dialog_list_num = choosed_character->skills_num;

    for (i = 0; i < dialog_list_num; ++i) {
        dialog_list_codes[i] = choosed_character->skills[i];
        dialog_list_names[i] = object_name(dialog_list_codes[i]);
    }

    dialog_list_name = "SKILL";
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);

}





/*
  show magic dialog
 */


void
dialog_magic_show(void)
{
    sheet_active = 0;
    int i;

    main_menu_show();
    dialog_mode = DIALOG_MAGIC;

    dialog_list_num = choosed_character->spells_num;

    for (i = 0; i < dialog_list_num; ++i) {
        dialog_list_codes[i] = i;
        dialog_list_names[i] = object_name(choosed_character->spells[i]);
    }

    dialog_list_name = "MAGIC";
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);

}



/*
  in a fight: at whom to cast spell index of their list
 */

static int dialog_cast_index;

static void
dialog_cast_who_show(int index)
{
    Character *list[32];
    int i, n, spell = choosed_character->spells[index];

    main_menu_show();
    dialog_cast_index = index;
    dialog_list_num = 0;
    n = combat_order(list, 32);
    for (i = 0; i < n && dialog_list_num < 10; ++i)
        if (!game_in_party(list[i]) && list[i]->life > 0
            && combat_spell_target(spell, list[i])) {
            dialog_list_codes[dialog_list_num] = list[i]->id;
            dialog_list_names[dialog_list_num++] = list[i]->name;
        }
    if (dialog_list_num == 0) {
        music_spell_failed();
        return;
    }
    dialog_mode = DIALOG_CAST_WHO;
    dialog_list_name = "CAST AT";
    dialog_list_offset = 0;
    dialog_list_draw(FALSE);
}



/*
  show use dialog
 */


void
dialog_use_main_show(void)
{
    sheet_active = 0;

    main_menu_show();
    dialog_mode = DIALOG_USE_MAIN;

    dialog_list_num = 3;

    dialog_list_codes[0] = 1;
    dialog_list_names[0] = "Discard";
    dialog_list_codes[1] = 2;
    dialog_list_names[1] = "Equip/Use";
    dialog_list_codes[2] = 3;
    dialog_list_names[2] = "Trade";

    dialog_list_name = "USE";
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);

}



/*
  show discard dialog
 */


void
dialog_discard_show(void)
{
    sheet_active = 0;
    int i;

    main_menu_show();
    dialog_mode = DIALOG_DISCARD;

    dialog_list_num = choosed_character->items_num;

    for (i = 0; i < dialog_list_num; ++i) {
        dialog_list_codes[i] = i;
        dialog_list_names[i] = object_name(choosed_character->items[i]);
    }

    dialog_list_name = "DISCARD";
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);

}




/*
  show discard confirm dialog
 */

int dialog_what_discard;

void
dialog_discard_confirm_show(int what)
{

    char text[25];

    if (object_is_ring(choosed_character->items[what])) {
        dialog_discard_show();
        return;
    }

    main_menu_show();
    dialog_mode = DIALOG_DISCARD_CONFIRM;

    dialog_what_discard = what;
    if (sheet_active)
        gui_sheet_page(1);

    snprintf(text, sizeof(text), "Discard %s?", object_name(choosed_character->items[what]));
    gui_confirm_scroll(text);

}



/*
  parse discard confirm keyboard input
*/

void
dialog_discard_confirm_key(int key)
{
    int what;

    if (key == 'y') {
        what = choosed_character->items[dialog_what_discard];

        character_discard_item(choosed_character, dialog_what_discard);

        if (what == OBJECT_TORCH)
            game_check_light();

        if (spot_action(game_get_actual_spot(), SPOT_ACTION_DISCARD,
                        dialog_what_discard, 0xff))
            return;

        if (sheet_active)
            gui_sheet_show();
        else
            dialog_discard_show();
    }
    if (key == 'x' || key == 'n') {
        if (sheet_active)
            gui_sheet_show();
        else
            dialog_discard_show();
    }
}





/*
  show use dialog
 */


void
dialog_use_show(void)
{
    int i;

    main_menu_show();
    dialog_mode = DIALOG_USE;

    dialog_list_num = choosed_character->items_num;

    for (i = 0; i < dialog_list_num; ++i) {
        dialog_list_codes[i] = i;
        dialog_list_names[i] = object_name(choosed_character->items[i]);
    }

    dialog_list_name = "EQUIP/USE";
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);

}



/*
  show get dialog
 */


Uint8 *dialog_get_objects;


void
dialog_get_show(void)
{
    int i;
    CommandSpot *spot;

    main_menu_show();

    if (!(spot = game_get_actual_spot()))
        return;

    if (!(dialog_get_objects = spot_get_objects(spot, &dialog_get_to_buy)))
        return;

    dialog_mode = DIALOG_GET;

    for (i = 0; dialog_get_objects[i] != 0xff && i < 10; ++i) {
        dialog_list_codes[i] = i;
        if (dialog_get_to_buy) {
            snprintf(dialog_buy_texts[i], sizeof(dialog_buy_texts[0]),
                     "%-14s%d", object_name(dialog_get_objects[i]),
                     object_price(dialog_get_objects[i]));
            dialog_list_names[i] = dialog_buy_texts[i];
        } else
            dialog_list_names[i] = object_name(dialog_get_objects[i]);
    }

    dialog_list_num = i;

    if (dialog_get_to_buy) {
        snprintf(dialog_buy_texts[10], sizeof(dialog_buy_texts[0]),
                 dialog_buy_note ? dialog_buy_note : "Silver Pennies: %d",
                 game_get_silver());
        dialog_buy_note = NULL;
        dialog_list_name = dialog_buy_texts[10];
    } else {
        dialog_list_name = "TAKE ITEM(S)";
        if (dialog_get_note)
            snprintf(dialog_buy_texts[10], sizeof(dialog_buy_texts[0]),
                     "%s", dialog_get_note);
    }
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);
    dialog_get_note = NULL;

}




/*
  show trade to who dialog
 */


void
dialog_trade_to_show(void)
{

    int i, j;

    sheet_active = 0;

    if (choosed_character->items_num == 0) {
        dialog_use_main_show();
        return;
    }

    if (choosed_character->life > 0) {
        dialog_list_num =
            map_npc_stay_near(choosed_character, dialog_list_codes, 1);
    } else {
        /* trading from dead character */
        dialog_list_num = game_get_party(dialog_list_codes);

        if (dialog_list_num <= 1) {
            gui_died_show
                ("Entire party is dead. Sauron has finally recovered the Ring. Your quest is Over.",
                 TRUE);
            return;
        }

        /* do not show dead characters */

        for (i = 0, j = 0; i < dialog_list_num; ++i)
            if (character_get(dialog_list_codes[i])->life > 0)
                dialog_list_codes[j++] = dialog_list_codes[i];

        dialog_list_num = j;

    }

    if (dialog_list_num <= 0) {
        dialog_use_main_show();
        return;
    }

    for (i = 0; i < dialog_list_num; ++i)
        dialog_list_names[i] = character_get(dialog_list_codes[i])->name;

    main_menu_show();
    dialog_mode = DIALOG_TRADE_TO;

    dialog_list_name = "TRADE TO?";
    dialog_list_offset = 0;

    dialog_list_draw(FALSE);

}



/*
  show trade dialog
 */

int dialog_trade_to_who;

void
dialog_trade_show(int to_who)
{
    int i;

    sheet_active = 0;

    main_menu_show();
    dialog_mode = DIALOG_TRADE;
    dialog_trade_to_who = to_who;

    dialog_list_num = choosed_character->items_num;

    for (i = 0; i < dialog_list_num; ++i) {
        dialog_list_codes[i] = i;
        dialog_list_names[i] = object_name(choosed_character->items[i]);
    }

    dialog_list_name = dialog_trade_full ? DIALOG_TRADE_FULL : "TRADE";
    dialog_list_offset = 0;

    dialog_list_draw(TRUE);
    dialog_trade_full = 0;

}



/*
  show trade confirm dialog
 */

int dialog_what_trade;

void
dialog_trade_confirm_show(int what)
{

    char text[64];

    main_menu_show();
    dialog_mode = DIALOG_TRADE_CONFIRM;

    dialog_what_trade = what;
    if (sheet_active)
        gui_sheet_page(1);

    snprintf(text, sizeof(text), "Trade %s to %s?",
             object_name(choosed_character->items[what]),
             character_get(dialog_trade_to_who)->name);

    gui_confirm_scroll(text);

}



/*
  parse trade confirm keyboard input
*/

void
dialog_trade_confirm_key(int key)
{
    Character *character;
    int what;

    if (key == 'y') {
        character = character_get(dialog_trade_to_who);

        what = choosed_character->items[dialog_what_trade];
        character_add_item(character, what);
        character_discard_item(choosed_character, dialog_what_trade);

        if (what == OBJECT_TORCH)
            game_check_light();

        if (spot_action(game_get_actual_spot(), SPOT_ACTION_TRADE,
                        what, dialog_trade_to_who))
            return;

        if (sheet_active)
            gui_sheet_show();
        else
            dialog_trade_show(dialog_trade_to_who);

    }
    if (key == 'x' || key == 'n') {
        if (sheet_active)
            gui_sheet_show();
        else
            dialog_trade_show(dialog_trade_to_who);
    }
}






/*
  party bar: a member's sheet. Their life and strength, their items (as
  the USE lists mark them), Skill and Magic; an item gives Equip/Use,
  Give (to a face or a listed name) and Drop, which do what the USE
  menu's Equip/Use, Trade and Discard do.
*/

static int sheet_give_codes[10];
static int sheet_give_num = 0;

/* "*" weapon, "&" armour, "^" shield, "!" the ring worn: as dialog_list_draw */
static char
sheet_item_mark(Character *c, int index)
{
    int object = c->items[index];

    if (!c->item_used[index])
        return ' ';
    if (object_is_ring(object) && c->ring_mode == 2)
        return '!';
    if (object_is_armour(object))
        return '&';
    if (object_is_shield(object))
        return '^';
    if (object_is_weapon(object))
        return '*';
    return ' ';
}

/* what Equip/Use will do with an item */
static const char *
sheet_item_use(const Character *c, int index)
{
    int item = c->items[index];

    return c->item_used[index] ? "Unequip"
        : item == OBJECT_ALE ? "Drink"
        : object_food_value(item) > 0 ? "Eat"
        : object_is_weapon(item) || object_is_armour(item)
        || object_is_shield(item) || object_is_ring(item)
        ? "Equip" : "Use";
}

/* who could take something from them: as TRADE TO? */
static void
sheet_give_list(Character *c)
{
    int i, j;

    if (c->life > 0)
        sheet_give_num = map_npc_stay_near(c, sheet_give_codes, 1);
    else {
        sheet_give_num = game_get_party(sheet_give_codes);
        for (i = 0, j = 0; i < sheet_give_num; ++i)
            if (character_get(sheet_give_codes[i])->life > 0)
                sheet_give_codes[j++] = sheet_give_codes[i];
        sheet_give_num = j;
    }
}

/* on parchment: all of it on one page (charsheet.c). under: a question or
   a list will lie on it (after main_menu_show(), before the scroll) */
static void
gui_sheet_page(int under)
{
    Character *c = choosed_character;
    CharsheetChoices choices = { NULL, 0, 0 };
    int x, y, w, h;

    if (!parchment_enabled || c == NULL)
        return;
    if (sheet_item >= 0 && sheet_item < c->items_num) {
        int ring = object_is_ring(c->items[sheet_item]);

        choices.use = sheet_item_use(c, sheet_item);
        /* the Ring: never dropped, given only by the dead (as Trade) */
        sheet_give_list(c);
        choices.give = (!ring || c->life <= 0) && sheet_give_num > 0;
        choices.drop = !ring;
    }
    charsheet_show(c, sheet_first, sheet_item, &choices, !combat_get_mode(), under);
    if (under) {
        charsheet_area(&x, &y, &w, &h);
        gui_clickmap_add(x, y, w, h, 0);
    }
}

static void
gui_sheet_show(void)
{
    char lines[14][32];
    const char *text[14];
    Character *c;
    int n = 0, i, len, opened = !sheet_active;

    if (choosed_character == NULL)
        choosed_character = game_get_leader();
    c = choosed_character;
    if (c == NULL)
        return;

    main_menu_show();
    dialog_mode = DIALOG_SHEET;
    sheet_active = 1;

    if (opened || c != sheet_of) {
        sheet_item = -1;
        sheet_first = 0;
    }
    if (sheet_item >= c->items_num)
        sheet_item = -1;
    if (sheet_first >= c->items_num)
        sheet_first = 0;
    sheet_of = c;

    if (parchment_enabled) {
        CharsheetSpot spots[CHARSHEET_SPOTS];
        int x, y, w, h;

        gui_sheet_page(0);
        charsheet_area(&x, &y, &w, &h);
        gui_clickmap_new_sheet(x, y, w, h);
        n = charsheet_spots(spots);
        for (i = 0; i < n; ++i)
            gui_clickmap_add(spots[i].x, spots[i].y, spots[i].w, spots[i].h,
                             spots[i].key);
        return;
    }

    /* "<  Sam Gamgee  >": the arrows go to the next member */
    snprintf(lines[n], sizeof(lines[0]), combat_get_mode()
             ? "                    " : "<                  >");
    len = strlen(c->name);
    if (len > 18)
        len = 18;
    memcpy(lines[n++] + (20 - len) / 2, c->name, len);
    snprintf(lines[n++], sizeof(lines[0]), "Life:%d/%d Str.:%d", c->life,
             c->end, c->str);
    for (i = 0; sheet_first + i < c->items_num && i < CHARSHEET_ITEMS; ++i)
        snprintf(lines[n++], sizeof(lines[0]), "%d.%c%s",
                 i == 9 ? 0 : i + 1, sheet_item_mark(c, sheet_first + i),
                 object_name(c->items[sheet_first + i]));
    if (c->items_num > CHARSHEET_ITEMS)
        snprintf(lines[n++], sizeof(lines[0]), "     PgUp PgDn");
    if (c->items_num == 0)
        snprintf(lines[n++], sizeof(lines[0]), "   (no items)");
    snprintf(lines[n++], sizeof(lines[0]), " Skill Magic eXit");

    for (i = 0; i < n; ++i)
        text[i] = lines[i];
    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, n, text);
}

static void
gui_sheet_item_show(int index)
{
    char lines[7][32];
    const char *text[7];
    Character *c = choosed_character;
    int item, n = 0, i, len;
    const char *name;

    if (c == NULL || index < 0 || index >= c->items_num)
        return;
    item = c->items[index];
    sheet_item = index;

    main_menu_show();
    dialog_mode = DIALOG_SHEET_ITEM;
    sheet_active = 1;

    memset(lines[n], ' ', DEFAULT_SCROLL_WIDTH);
    lines[n][DEFAULT_SCROLL_WIDTH] = 0;
    name = object_name(item);
    len = strlen(name);
    if (len > DEFAULT_SCROLL_WIDTH)
        len = DEFAULT_SCROLL_WIDTH;
    memcpy(lines[n++] + (DEFAULT_SCROLL_WIDTH - len) / 2, name, len);
    lines[n++][0] = 0;
    snprintf(lines[n++], sizeof(lines[0]), "1. %s",
             sheet_item_use(c, index));
    /* the Ring: never dropped, given only by the dead (as Trade) */
    if (!object_is_ring(item) || c->life <= 0)
        snprintf(lines[n++], sizeof(lines[0]), "2. Give");
    if (!object_is_ring(item))
        snprintf(lines[n++], sizeof(lines[0]), "3. Drop");
    lines[n++][0] = 0;
    snprintf(lines[n++], sizeof(lines[0]), "       eXit");

    for (i = 0; i < n; ++i)
        text[i] = lines[i];
    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, n, text);
}

static void
gui_sheet_give_show(void)
{
    char lines[12][32];
    const char *text[12];
    Character *c = choosed_character;
    int i, j, n = 0;

    if (c == NULL || sheet_item < 0 || sheet_item >= c->items_num)
        return;

    sheet_give_list(c);
    if (sheet_give_num <= 0) {
        if (parchment_enabled)
            gui_sheet_show();
        else
            gui_sheet_item_show(sheet_item);
        return;
    }
    if (sheet_give_num > 10)
        sheet_give_num = 10;

    bar_targets = 0;
    for (i = 0; i < bar_n; ++i)
        for (j = 0; j < sheet_give_num; ++j)
            if (bar_members[i]->id == sheet_give_codes[j])
                bar_targets |= 1 << i;

    main_menu_show();
    dialog_mode = DIALOG_SHEET_GIVE;
    sheet_active = 1;
    main_menu_draw();           /* the faces that can take it, lit */
    gui_sheet_page(1);

    snprintf(lines[n++], sizeof(lines[0]), "GIVE %s",
             object_name(c->items[sheet_item]));
    for (i = 0; i < sheet_give_num; ++i)
        snprintf(lines[n++], sizeof(lines[0]), "%d. %s",
                 i == 9 ? 0 : i + 1, character_get(sheet_give_codes[i])->name);
    snprintf(lines[n++], sizeof(lines[0]), "       eXit");

    for (i = 0; i < n; ++i)
        text[i] = lines[i];
    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, n, text);
}

/* what DIALOG_TRADE does with the item, then back to the sheet */
static void
gui_sheet_give_to(int id)
{
    Character *c = choosed_character, *to;
    int item;

    if (c == NULL || sheet_item < 0 || sheet_item >= c->items_num
        || !character_exists(id))
        return;
    to = character_get(id);
    item = c->items[sheet_item];

    if (game_in_party(to)) {
        if (object_is_ring(item) && c->life > 0) {
            gui_sheet_show();
            return;
        }
        if (character_add_item(to, item)) {
            character_discard_item(c, sheet_item);
            if (item == OBJECT_TORCH)
                game_check_light();
            /* only if they could carry it: else the Ring was lost */
            if (object_is_ring(item)) {
                to->ring_mode = 1;
                c->ring_mode = 0;
            }
        }
        gui_sheet_show();
    } else if (spot_has_action(game_get_actual_spot(), SPOT_ACTION_TRADE,
                               item, id)) {
        dialog_trade_to_who = id;
        dialog_trade_confirm_show(sheet_item);
    } else
        gui_sheet_show();
}

static void gui_sheet_key(int key);

/* what Equip/Use does with the chosen item */
static void
gui_sheet_use(void)
{
    Character *c = choosed_character;
    int num = c->items_num;

    if (spot_action(game_get_actual_spot(), SPOT_ACTION_OBJECT,
                    c->items[sheet_item], 0xff))
        return;
    character_use(c, sheet_item);
    if (c->items_num != num)
        sheet_item = -1;        /* eaten */
    gui_sheet_show();
}

/* a pony's things: ten more, or back. 1 if it was the key for it */
static int
gui_sheet_turn(int key)
{
    int first = sheet_first + (key == KEY_PAGEUP ? -CHARSHEET_ITEMS
                               : CHARSHEET_ITEMS);

    if (key != KEY_PAGEUP && key != KEY_PAGEDOWN)
        return 0;
    if (first >= 0 && first < choosed_character->items_num) {
        sheet_first = first;
        sheet_item = -1;
        gui_sheet_show();
    }
    return 1;
}

/* keys of the page: 1 if it was one */
static int
gui_sheet_page_key(int key)
{
    Character *c = choosed_character;
    int ring, i;

    if (gui_sheet_turn(key))
        return 1;

    if (key >= '0' && key <= '9') {
        i = sheet_first + (key == '0' ? 9 : key - '1');
        if (i < c->items_num) {
            sheet_item = i;
            gui_sheet_show();
        }
        return 1;
    }
    if (key == KEY_UP || key == KEY_DOWN) {
        if (c->items_num > 0) {
            if (key == KEY_DOWN)
                sheet_item = sheet_item + 1 < c->items_num ? sheet_item + 1
                    : c->items_num - 1;
            else
                sheet_item = sheet_item > 0 ? sheet_item - 1 : 0;
            sheet_first = sheet_item - sheet_item % CHARSHEET_ITEMS;
            gui_sheet_show();
        }
        return 1;
    }
    if (key == 'v' || key == 'i') {     /* the keys that open it */
        gui_sheet_key('x');
        return 1;
    }
    if (sheet_item < 0 || sheet_item >= c->items_num)
        return 0;
    ring = object_is_ring(c->items[sheet_item]);
    if (key == 'e' || key == 'u' || key == KEY_ENTER)
        gui_sheet_use();
    else if (key == 'g' && (!ring || c->life <= 0))
        gui_sheet_give_show();
    else if (key == 'd' && !ring)
        dialog_discard_confirm_show(sheet_item);
    else
        return 0;
    return 1;
}

static void
gui_sheet_key(int key)
{
    Character *c = choosed_character;
    int i;

    if (c == NULL) {
        quit_menu();
        return;
    }

    if (parchment_enabled && dialog_mode == DIALOG_SHEET
        && gui_sheet_page_key(key))
        return;
    if (dialog_mode == DIALOG_SHEET && gui_sheet_turn(key))
        return;

    if (key >= '0' && key <= '9') {
        i = key == '0' ? 9 : key - '1';
        switch (dialog_mode) {
            case DIALOG_SHEET:
                gui_sheet_item_show(sheet_first + i);
                break;
            case DIALOG_SHEET_ITEM:
                if (sheet_item < 0 || sheet_item >= c->items_num)
                    break;
                if (key == '1')
                    gui_sheet_use();
                else if (key == '2' && (!object_is_ring(c->items[sheet_item])
                                          || c->life <= 0))
                    gui_sheet_give_show();
                else if (key == '3' && !object_is_ring(c->items[sheet_item]))
                    dialog_discard_confirm_show(sheet_item);
                break;
            case DIALOG_SHEET_GIVE:
                if (i < sheet_give_num)
                    gui_sheet_give_to(sheet_give_codes[i]);
                break;
        }
        return;
    }

    switch (key) {
        case KEY_LEFT:
        case KEY_RIGHT:
            if (dialog_mode == DIALOG_SHEET && !combat_get_mode()) {
                if (key == KEY_LEFT)
                    choose_prev_character();
                else
                    choose_next_character();
                gui_sheet_show();
            }
            break;
        case 's':
            if (dialog_mode == DIALOG_SHEET)
                dialog_skill_show();
            break;
        case 'm':
            if (dialog_mode == DIALOG_SHEET)
                dialog_magic_show();
            break;
        case 'x':
            if (dialog_mode == DIALOG_SHEET_GIVE && !parchment_enabled)
                gui_sheet_item_show(sheet_item);
            else if (dialog_mode != DIALOG_SHEET)
                gui_sheet_show();
            else if (combat_get_mode()) {
                sheet_active = 0;
                main_menu_show();
            } else
                quit_menu();
            break;
    }
}

/* a click on the party bar: the key it stands for here, or 0 when it
   was done already (or means nothing now) */
static int
gui_party_bar_key(int key)
{
    Character *c;
    int i;

    if (key >= GUI_MOUSE_KEY_WORD) {
        i = key - GUI_MOUSE_KEY_WORD;
        if (i < PARTY_BAR_WORDS && !(bar_dim & (1 << i))
            && (dialog_mode == DIALOG_NONE || dialog_mode == MAIN_MENU))
            return bar_word_keys[i];
        return 0;
    }

    i = key >= GUI_MOUSE_KEY_SHEET ? key - GUI_MOUSE_KEY_SHEET
        : key - GUI_MOUSE_KEY_FACE;
    if (i < 0 || i >= bar_n)
        return 0;
    c = bar_members[i];

    if (key >= GUI_MOUSE_KEY_SHEET) {
        /* their sheet; in combat only whose turn it is */
        if (combat_get_mode() ? c != choosed_character
            : dialog_mode != DIALOG_NONE && dialog_mode != MAIN_MENU
            && dialog_mode != DIALOG_SHEET && dialog_mode != DIALOG_SHEET_ITEM)
            return 0;
        game_walk_cancel();
        choosed_character = c;
        gui_sheet_show();
        return 0;
    }

    /* Give: the face takes it */
    if (dialog_mode == DIALOG_SHEET_GIVE) {
        if (bar_targets & (1 << i))
            gui_sheet_give_to(c->id);
        return 0;
    }

    /* the page: turn to theirs */
    if (dialog_mode == DIALOG_SHEET && parchment_enabled) {
        if (!combat_get_mode()) {
            choosed_character = c;
            gui_sheet_show();
        }
        return 0;
    }

    /* make leader, as SELECT LEADER does */
    if (combat_get_mode()
        || (dialog_mode != DIALOG_NONE && dialog_mode != MAIN_MENU))
        return 0;
    if (c != game_get_leader()) {
        game_walk_cancel();
        game_set_leader(c);
    }
    if (dialog_mode == MAIN_MENU)
        quit_menu();
    return 0;
}




/*
  show talk dialog
 */

void
dialog_talk_main_show(void)
{

    talk_direct = 0;
    main_menu_show();
    dialog_mode = DIALOG_TALK_MAIN;

    dialog_list_num = 3;

    dialog_list_codes[0] = 1;
    dialog_list_names[0] = "Recruit";
    dialog_list_codes[1] = 2;
    dialog_list_names[1] = "Dismiss";
    dialog_list_codes[2] = 3;
    dialog_list_names[2] = "Talk";

    dialog_list_name = "TALK";
    dialog_list_offset = 0;

    dialog_list_draw(FALSE);

}



/*
  show recruit dialog
 */


void
dialog_recruit_show(void)
{

    int i;

    dialog_list_num =
        map_npc_stay_near(choosed_character, dialog_list_codes, 0);

    if (dialog_list_num <= 0) {
        dialog_talk_main_show();
        return;
    }

    for (i = 0; i < dialog_list_num; ++i)
        dialog_list_names[i] = character_get(dialog_list_codes[i])->name;

    main_menu_show();
    dialog_mode = DIALOG_RECRUIT;

    dialog_list_name = "RECRUIT WHO?";
    dialog_list_offset = 0;

    dialog_list_draw(FALSE);

}




/*
  show dismiss dialog
 */


void
dialog_dismiss_show(void)
{

    int i;
    Character *leader;
    Character *character;
    int n;
    int codes[10];

    leader = game_get_leader();
    n = game_get_party(codes);

    for (i = 0, dialog_list_num = 0; i < n; ++i) {
        character = character_get(codes[i]);
        if (character != leader && character != choosed_character) {
            dialog_list_names[dialog_list_num] = character->name;
            dialog_list_codes[dialog_list_num] = character->id;
            dialog_list_num++;
        }
    }

    if (dialog_list_num <= 0) {
        dialog_talk_main_show();
        return;
    }


    main_menu_show();
    dialog_mode = DIALOG_DISMISS;

    dialog_list_name = "DISMISS WHO?";
    dialog_list_offset = 0;

    dialog_list_draw(FALSE);

}



/*
  show talk to who dialog
 */


void
dialog_talk_who_show(void)
{

    int i;

    dialog_list_num =
        map_npc_stay_near(choosed_character, dialog_list_codes, 0);

    if (dialog_list_num <= 0) {
        dialog_talk_main_show();
        return;
    }

    for (i = 0; i < dialog_list_num; ++i)
        dialog_list_names[i] = character_get(dialog_list_codes[i])->name;

    main_menu_show();
    dialog_mode = DIALOG_TALK_WHO;

    dialog_list_name = "TALK TO WHO?";
    dialog_list_offset = 0;

    dialog_list_draw(FALSE);

}



/*
  end of a conversation: back to TALK TO WHO, or to the map when it was
  started by clicking on someone
*/

void dialog_talk_show(int character_id, int text_id);
void dialog_talk_key(int key);

static void
dialog_talk_leave(void)
{
    if (talk_direct)
        quit_menu();
    else
        dialog_talk_who_show();
}


/*
  would choosing TALK, Recruit and then them succeed right now: listed in
  RECRUIT WHO? (dialog_recruit_show, from the map the leader is the
  chosen character) and accepted by game_recruit(character, 0)
*/

static int
gui_can_recruit(int id)
{
    Character *leader = game_get_leader();
    Character *character;
    int codes[10];
    int i, n;

    if (combat_get_mode() || leader == NULL || !character_exists(id))
        return 0;
    character = character_get(id);
    if (!character->willing_join || game_in_party(character)
        || game_get_party(codes) >= 10)
        return 0;

    n = map_npc_stay_near(leader, codes, 0);
    for (i = 0; i < n; ++i)
        if (codes[i] == id)
            return 1;
    return 0;
}


/* character the Talk / Recruit choice is about */
static int talk_choice_id = -1;
static int person_click = 0;    /* 1: with the right button (simple bar) */

/* the spot has goods and id is who sells them */
static int
gui_person_sells(int id)
{
    CommandSpot *spot = game_get_actual_spot();
    int buy = 0;

    return gui_party_bar == BAR_SIMPLE && spot != NULL
        && spot_get_objects(spot, &buy) != NULL && buy
        && spot_seller(spot, id) != 0;
}

/* the rows of HERE (below), and who can do them */
#define HERE_SKILL 0
#define HERE_USE   1
#define HERE_CAST  2
#define HERE_GET   3
#define HERE_SPELL 4            /* the simple bar: MAGIC, the sheet */
#define HERE_SHEET 5
#define HERE_MAX   10
#define HERE_ON (gui_here_menu || gui_party_bar == BAR_SIMPLE)

/* party member who has object what as a skill / item / castable spell;
   *index gets its index in that list; NULL if none */
static Character *
gui_here_who(int kind, int what, int *index)
{
    int codes[10];
    int i, j, n;
    Character *c;

    n = game_get_party(codes);
    for (i = 0; i < n; ++i) {
        c = character_get(codes[i]);
        if (kind == HERE_SKILL) {
            for (j = 0; j < c->skills_num; ++j)
                if (c->skills[j] == what)
                    break;
            if (j < c->skills_num) {
                *index = j;
                return c;
            }
        } else if (kind == HERE_USE) {
            for (j = 0; j < c->items_num; ++j)
                if (c->items[j] == what)
                    break;
            if (j < c->items_num) {
                *index = j;
                return c;
            }
        } else {
            for (j = 0; j < c->spells_num; ++j)
                if (c->spells[j] == what)
                    break;
            if (j < c->spells_num) {
                *index = j;
                return c;
            }
        }
    }
    return NULL;
}

/*
  what the script waits to be given to id, and somebody in the party has:
  each a row of the choice, one click and it is done. Codes GIVE_CODE + item
*/
#define GIVE_CODE 0x100
#define GIVE_MAX  4

static int
gui_gives(int id, int *items)
{
    int whats[HERE_MAX], whos[HERE_MAX], i, j, n, index, num = 0;

    if (!parchment_enabled || combat_get_mode())
        return 0;
    n = spot_waiting_trades(game_get_actual_spot(), whats, whos, HERE_MAX);
    for (i = 0; i < n && num < GIVE_MAX; ++i) {
        if ((whos[i] != id && whos[i] != 0xff) || object_is_ring(whats[i])
            || gui_here_who(HERE_USE, whats[i], &index) == NULL)
            continue;
        for (j = 0; j < num && items[j] != whats[i]; ++j)
            ;
        if (j == num)
            items[num++] = whats[i];
    }
    return num;
}


/* what TRADE does once confirmed; whoever has it gives it */
static void
gui_give(int id, int item)
{
    int index;
    Character *c = gui_here_who(HERE_USE, item, &index);

    if (c == NULL || !character_exists(id)) {
        quit_menu();
        return;
    }
    character_add_item(character_get(id), item);
    character_discard_item(c, index);
    if (item == OBJECT_TORCH)
        game_check_light();
    choosed_character = c;
    if (!spot_action(game_get_actual_spot(), SPOT_ACTION_TRADE, item, id))
        quit_menu();
}


/* their face beside the scroll about to be shown; the original's menu bar
   has it already */
static void
gui_scroll_face(const Character *character)
{
    if (gui_party_bar && !wizard_mode)
        parchment_face(character->id);
}


static void
dialog_talk_choice_show(int id)
{
    static char gives[GIVE_MAX][24];
    int items[GIVE_MAX], i, n;
    Character *character = character_get(id);
    Character *tmpcharacter = choosed_character;

    talk_choice_id = id;

    /* their portrait, as in the conversation */
    choosed_character = character;
    main_menu_show();
    choosed_character = tmpcharacter;
    dialog_mode = DIALOG_TALK_CHOICE;

    dialog_list_num = 0;
    dialog_list_codes[dialog_list_num] = 1;
    dialog_list_names[dialog_list_num++] = "Talk";
    n = gui_gives(id, items);
    for (i = 0; i < n; ++i) {
        snprintf(gives[i], sizeof(gives[i]), "Give %s",
                 object_name(items[i]));
        dialog_list_codes[dialog_list_num] = GIVE_CODE + items[i];
        dialog_list_names[dialog_list_num++] = gives[i];
    }
    if (gui_person_sells(id)) {
        dialog_list_codes[dialog_list_num] = 4;
        dialog_list_names[dialog_list_num++] = "Buy";
    }
    if (gui_can_recruit(id)) {
        dialog_list_codes[dialog_list_num] = 2;
        dialog_list_names[dialog_list_num++] = "Recruit";
    }
    if (person_click) {
        dialog_list_codes[dialog_list_num] = 5;
        dialog_list_names[dialog_list_num++] = "Attack";
    }

    dialog_list_name = character->name;
    dialog_list_offset = 0;

    gui_scroll_face(character);
    dialog_list_draw(FALSE);
}


/* talk as if chosen in TALK TO WHO, leaving to the map */
static void
gui_talk_direct(int id)
{
    talk_direct = 1;
    /* exactly what choosing them in TALK TO WHO does */
    if (spot_action(game_get_actual_spot(), SPOT_ACTION_TALK, 0xff, id))
        return;
    dialog_talk_show(id, -1);
}


/* would talking to them run a TALK action of the spot (spot_action) */
static int
gui_talk_script_waits(int id)
{
    CommandSpot *spot = game_get_actual_spot();

    if (spot == NULL)
        return 0;
#ifdef EXTENDED
    if (spot->pythonspot)
        return spot_has_action(spot, SPOT_ACTION_TALK, 0xff, id);
#endif
    /* spot_action's test: spot_has_action also looks at pos == commands_num */
    return spot->pos < spot->commands_num
        && spot_has_action(spot, SPOT_ACTION_TALK, 0xff, id);
}


/* send talk_choice_id away? (clicked, so asked first; T, Dismiss does not) */
static void
dialog_dismiss_confirm_show(void)
{
    char text[40];

    main_menu_show();
    dialog_mode = DIALOG_DISMISS_CONFIRM;
    snprintf(text, sizeof(text), "Dismiss %s?",
             character_get(talk_choice_id)->name);
    gui_confirm_scroll(text);
}


static void
dialog_dismiss_confirm_key(int key)
{
    if (key == 'y')
        game_dismiss(character_get(talk_choice_id));
    if (key == 'y' || key == 'n' || key == 'x')
        quit_menu();
}


/* a party member clicked on the map: Make leader (the original has no
   way to talk to the party: TALK TO WHO leaves it out). 0 if id is not a
   party member, or is the leader (then the click walks as before) */
static int
gui_party_choice(int id)
{
    Character *character;
    Character *tmpcharacter = choosed_character;

    if (combat_get_mode() || !character_exists(id))
        return 0;
    character = character_get(id);
    if (!game_in_party(character) || character == game_get_leader())
        return 0;

    game_walk_cancel();
    talk_choice_id = id;

    /* their portrait, as in the Talk / Recruit choice */
    choosed_character = character;
    main_menu_show();
    choosed_character = tmpcharacter;
    dialog_mode = DIALOG_TALK_CHOICE;

    dialog_list_num = 1;
    dialog_list_codes[0] = 3;
    dialog_list_names[0] = "Make leader";
    if (gui_party_bar == BAR_SIMPLE) {
        dialog_list_num = 2;
        dialog_list_codes[1] = 6;
        dialog_list_names[1] = "Belongings";
        /* T, Dismiss keeps the Ringbearer too */
        if (!character->ring_mode) {
            dialog_list_num = 3;
            dialog_list_codes[2] = 7;
            dialog_list_names[2] = "Dismiss";
        }
    }

    dialog_list_name = character->name;
    dialog_list_offset = 0;

    gui_scroll_face(character);
    dialog_list_draw(FALSE);
    return 1;
}


/* things the script has just told of (Anson Goodbody's shovel): the scroll
   to take them, once, unless what is there has changed */
static void
gui_take_offer(const Uint8 *things)
{
    static struct {
        int at;
        Uint32 what;
    } offered[16];
    static int next = 0;
    int codes[10], at = (int) (things - map_get_objects()), i, n;
    Uint32 what = map_get_id() + 1;

    for (i = 0; i < 10 && things[i] != 0xff; ++i)
        what = what * 257 + things[i];
    for (i = 0; i < 16; ++i)
        if (offered[i].at == at && offered[i].what == what)
            return;
    offered[next].at = at;
    offered[next].what = what;
    next = (next + 1) % 16;

    /* for the leader, or who has room */
    choosed_character = game_get_leader();
    n = game_get_party(codes);
    for (i = 0; i < n && choosed_character->items_num
         >= character_carries(choosed_character); ++i)
        if (character_get(codes[i])->items_num
            < character_carries(character_get(codes[i])))
            choosed_character = character_get(codes[i]);
    game_walk_cancel();
    dialog_get_show();
}


void
gui_script_rests(void)
{
    int codes[10], items[GIVE_MAX], i, n;
    const Uint8 *things = spot_told_of();

    if (!parchment_enabled || dialog_mode != DIALOG_NONE
        || game_get_leader() == NULL || game_get_actual_spot() == NULL)
        return;
    if (things != NULL) {
        gui_take_offer(things);
        return;
    }
    if (spot_waiting_trades(game_get_actual_spot(), items, items, 1) == 0)
        return;
    n = map_npc_stay_near(game_get_leader(), codes, 0);
    for (i = 0; i < n; ++i)
        if (gui_gives(codes[i], items)) {
            game_walk_cancel();
            dialog_talk_choice_show(codes[i]);
            return;
        }
}


void
gui_talk_to(int id)
{
    int items[GIVE_MAX];

    if (!character_exists(id))
        return;
    /* a script waiting for this talk comes first; then, for someone who
       would join, a choice between talking and recruiting */
    if ((!gui_talk_script_waits(id) && gui_can_recruit(id))
        || person_click || gui_person_sells(id) || gui_gives(id, items)) {
        dialog_talk_choice_show(id);
        return;
    }
    gui_talk_direct(id);
}


/*
  show talk dialog
 */


Character *dialog_questioned_character;
int dialog_talk_character_text;
int dialog_talk_character_id;

/*
  finds the paragraphs a text sends the reader of the book to ("See
  Paragraphs #9, #149, and #3."); returns how many, and where that sentence
  starts in *lead
 */
static int
talk_pages_find(const char *text, int *pages, int *lead)
{
    const char *s;
    int num = 0;

    for (s = text; *s; ++s)
        if (!SDL_strncasecmp(s, "See paragraph", 13))
            break;
    *lead = (int)(s - text);

    while (*s && num < TALK_PAGES) {
        if (*s >= '0' && *s <= '9') {
            int n = (int)strtol(s, (char **)&s, 10);

            if (n >= 1 && n <= PARAGRAPHS_NUM)
                pages[num++] = n;
        } else
            ++s;
    }

    return num;
}



/*
  shows the next paragraph of the talk, or goes on with the talk
 */
static void
talk_pages_show(void)
{
    if (talk_pages_pos < talk_pages_num) {
        gui_paragraph(talk_pages[talk_pages_pos++]);
        return;
    }

    talk_pages_num = 0;
    talk_pages_done = 1;
    gui_clear();
    game_draw_map();
    dialog_talk_show(talk_pages_character, talk_pages_text);
    talk_pages_done = 0;
    /* they said nothing else and there is nothing to ask */
    if (!talk_pages_lead && dialog_questioned_character == NULL)
        dialog_talk_key('x');
}



/* for the journal: keyword of the question being answered, and whether
   the answer is just the character's reply to an unknown question */
static char dialog_talk_topic[24];
static int dialog_talk_default_answer;

void
dialog_talk_show(int character_id, int text_id)
{

    Character *character;
    Character *tmpcharacter;
    char *tmptext;
    const char *formatted_text[MAX_MESSAGELINES];
    const char *scroll_text[7];
    char *text;
    char lead[256];
    int lines;
    int i;

    /* character_id == -1 for wizard mode */

    dialog_talk_character_text = text_id;
    dialog_talk_character_id = character_id;

    if (character_id != -1) {
        wizard_mode = 0;

        character = character_get(character_id);

#ifdef DEMO
        /* there are not texts in the Demo */
        text =
            "Hullo Mr. Frodo. This demo is no fun. Please buy a full game and kick some Nazgul ass.";
#else
        if (character->texts[0] == 0 && character->texts[1] <= 0) {
            /* character has nothing to say */
            if (talk_direct) {
                char message[64];

                snprintf(message, sizeof(message), "%s has nothing to say.",
                         character->name);
                gui_message(message, 1);
                talk_direct = 0;
            } else
                dialog_talk_who_show();
            return;
        }

        if (text_id >= 0x100) {
            text = "I don't know any more than you do about that.";
        } else {
            if (text_id < 0)
                text_id = (Uint8)character->texts[0];
#ifdef EXTENDED
            if (character->pythontexts)
                text = pythonspot_get_text(text_id);
            else
#endif
                text = game_get_text(text_id);

            if (!dialog_talk_default_answer && !talk_pages_done)
                journal_add_talk(character->name,
                                 dialog_talk_topic[0] ? dialog_talk_topic
                                 : NULL, text);

            if (gui_book_paragraphs && paragraphs != NULL) {
                int pages[TALK_PAGES], start;
                int num = talk_pages_find(text, pages, &start);

                if (num && !talk_pages_done) {
                    for (i = 0; i < num; ++i) {
                        talk_pages[i] = pages[i];
                        journal_add_paragraph(pages[i]);
                    }
                    talk_pages_num = num;
                    talk_pages_pos = 0;
                    talk_pages_lead = start > 0;
                    talk_pages_character = character_id;
                    talk_pages_text = dialog_talk_character_text;
                    dialog_talk_topic[0] = 0;
                    dialog_talk_default_answer = 0;
                    talk_pages_show();
                    return;
                }
                if (num) {
                    /* what they said besides, or else just who it is */
                    if (start > 0)
                        snprintf(lead, sizeof(lead), "%.*s", start, text);
                    else
                        snprintf(lead, sizeof(lead), "%s", character->name);
                    text = lead;
                }
            }
        }
        dialog_talk_topic[0] = 0;
        dialog_talk_default_answer = 0;
#endif
    } /* character_id != -1 */
    else {
#ifdef WIZARD_MODE
        character = character_get(0xa5);        /* Gandalf */
        if (text_id < 0)
            text = "Wizard mode. Cast a spell.";
        else
            text = wizard_text;
        wizard_mode = 1;
#else
        character = character_get(character_id);        /* error */
        text = "";
#endif
    }

    tmpcharacter = choosed_character;
    choosed_character = character;
    main_menu_show();
    choosed_character = tmpcharacter;
    dialog_mode = DIALOG_TALK;

    tmptext = format_text(text, &lines, DEFAULT_SCROLL_WIDTH, formatted_text);

    if (lines > 6)
        lines = 6;

    for (i = 0; i < 6; ++i) {
        if (i < lines)
            scroll_text[i] = formatted_text[i];
        else
            scroll_text[i] = "";
    }

    if (!wizard_mode &&
        ((Uint8)character->texts[1] == 0xff ||
         (dialog_talk_character_text >= 0
          && dialog_talk_character_text < 0x100
          && spot_has_action(game_get_actual_spot(), SPOT_ACTION_QUESTION,
                             dialog_talk_character_text,
                             dialog_talk_character_id))
        )) {
        scroll_text[6] = "       eXit";
        dialog_questioned_character = NULL;
    } else {
        dialog_questioned_character = character;
        scroll_text[6] = "   Question eXit";
    }

    if (character_id != -1)
        gui_scroll_face(character);
    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, 7, scroll_text);

    free(tmptext);

}


/*
  show question dialog
 */

char dialog_question_text[DEFAULT_SCROLL_WIDTH + 1];
int dialog_question_len;
const char *dialog_question_scroll_text[12];
int dialog_cursor;

/* topics to click (setting talk_topics): up to 9 rows under the typing
   line, paged with Up/Down when there are more */
#define QUESTION_TOPIC_ROWS 9
static Topic question_topics[TOPICS_MAX];
static int question_topics_num = 0;     /* 0: no rows, as the original */
static int question_topics_offset = 0;
static int question_lines = 7;
/* parchment scrolls: a last row to click for leaving, the original has none */
static int question_exit = 0;
static char question_rows[QUESTION_TOPIC_ROWS][DEFAULT_SCROLL_WIDTH + 1];


static void
dialog_question_draw(void)
{
    int i;

    if (dialog_questioned_character != NULL)
        gui_scroll_face(dialog_questioned_character);
    draw_scroll(0, 0, -DEFAULT_SCROLL_WIDTH, question_lines,
                dialog_question_scroll_text);

    /* a whole row is the topic's number, whatever words are in it */
    for (i = 0; i < QUESTION_TOPIC_ROWS; ++i)
        if (question_topics_offset + i < question_topics_num)
            gui_clickmap_add_scroll_line(2 + i, '1' + i);
}


/* rows for the topics from question_topics_offset on */
static void
dialog_question_rows(void)
{
    int i, k;

    for (i = 2; i < question_lines; ++i)
        dialog_question_scroll_text[i] = "";

    for (i = 0; i < QUESTION_TOPIC_ROWS; ++i) {
        k = question_topics_offset + i;
        if (k >= question_topics_num)
            break;
        snprintf(question_rows[i], sizeof(question_rows[i]), "%d.%s", i + 1,
                 question_topics[k].label);
        dialog_question_scroll_text[2 + i] = question_rows[i];
    }

    if (question_topics_num > QUESTION_TOPIC_ROWS)
        dialog_question_scroll_text[question_lines - 1] =
            question_exit ? "   UP DOWN eXit" : "   UP DOWN";
    else if (question_exit)
        dialog_question_scroll_text[question_lines - 1] = "eXit";
}


void
dialog_question_show()
{

    Character *tmpcharacter;

    tmpcharacter = choosed_character;
    choosed_character = dialog_questioned_character;
    main_menu_show();
    choosed_character = tmpcharacter;
    dialog_mode = DIALOG_QUESTION;

    dialog_question_len = 0;
    dialog_question_text[0] = 0;
    dialog_cursor = 0;

    question_topics_num = 0;
    question_topics_offset = 0;
    if (gui_talk_topics != TALK_TOPICS_OFF && !wizard_mode
        && dialog_questioned_character != NULL) {
        topics_corpus_sync(gui_paragraph_plain);
        question_topics_num =
            topics_list(dialog_questioned_character,
                        gui_talk_topics == TALK_TOPICS_ALL ? TOPICS_ALL
                        : TOPICS_SEEN, DEFAULT_SCROLL_WIDTH - 2,
                        question_topics, TOPICS_MAX);
    }

    /* "ABOUT WHAT?", the typing line, rows (at least 5), "UP DOWN" */
    if (question_topics_num <= 5)
        question_lines = 7;
    else if (question_topics_num <= QUESTION_TOPIC_ROWS)
        question_lines = 2 + question_topics_num;
    else
        question_lines = 3 + QUESTION_TOPIC_ROWS;
    question_exit = parchment_enabled && !wizard_mode;
    if (question_exit && question_topics_num >= 5
        && question_topics_num <= QUESTION_TOPIC_ROWS)
        question_lines = 3 + question_topics_num;

    dialog_question_scroll_text[0] = "ABOUT WHAT?";
    dialog_question_scroll_text[1] = dialog_question_text;
    dialog_question_rows();

    dialog_question_draw();
}



/*
  parse question keyboard input
*/


void
dialog_question_key(int key)
{

    int answer;
    int i, len;
#ifdef WIZARD_MODE
    int j;
    int reg;
#endif

    if (key == KEY_BACKSPACE && dialog_question_len > 0)
        dialog_question_len--;

    /* right click or eXit: leave, as Enter on an empty line does */
    if (key == GUI_MOUSE_KEY_BACK) {
        dialog_talk_leave();
        return;
    }

    if (question_topics_num > 0) {
        if (key == KEY_UP || key == KEY_DOWN) {
            int last = (question_topics_num - 1) / QUESTION_TOPIC_ROWS
                * QUESTION_TOPIC_ROWS;

            question_topics_offset += key == KEY_DOWN ? QUESTION_TOPIC_ROWS
                : -QUESTION_TOPIC_ROWS;
            if (question_topics_offset < 0)
                question_topics_offset = 0;
            if (question_topics_offset > last)
                question_topics_offset = last;
            dialog_question_rows();
            dialog_question_draw();
            return;
        }

        /* a topic: exactly as if its keyword was typed */
        if (key >= '1' && key <= '9') {
            int k = question_topics_offset + key - '1';

            if (k >= question_topics_num)
                return;
            snprintf(dialog_question_text, sizeof(dialog_question_text),
                     "%s", question_topics[k].keyword);
            dialog_question_len = strlen(dialog_question_text);
            key = KEY_ENTER;
        }
    }

    if (key == KEY_ENTER) {

#ifdef WIZARD_MODE
        if (!wizard_mode) {
#endif
            if (dialog_question_len == 0) {
                dialog_talk_leave();
                return;
            }

            dialog_question_text[dialog_question_len] = 0;
            answer = character_question_answer(dialog_questioned_character,
                                               dialog_question_text, &i,
                                               &len);

            /* a keyword matched: note it as the topic */
            if (len > 0) {
                snprintf(dialog_talk_topic, sizeof(dialog_talk_topic),
                         "%.*s", len,
                         dialog_questioned_character->texts + 1 + i);
                dialog_talk_default_answer = 0;
                journal_add_topic(dialog_questioned_character->id,
                                  dialog_talk_topic);
            } else {
                dialog_talk_topic[0] = 0;
                dialog_talk_default_answer = 1;
            }
            dialog_talk_show(dialog_questioned_character->id, answer);
#ifdef WIZARD_MODE
        } else {
            int spell[10];
            char spell_type = 0;
            int spell_size;

            if (dialog_question_len == 0) {
                quit_menu();
                return;
            }

            spell_size = 0;
            spell_type = dialog_question_text[0];

            i = 1;
            while (i < dialog_question_len) {
                while (dialog_question_text[i] == ' '
                       && i < dialog_question_len)
                    ++i;
                if (i < dialog_question_len) {
                    spell[spell_size] = 0;
                    while (dialog_question_text[i] != ' '
                           && i < dialog_question_len) {
                        if (dialog_question_text[i] >= '0'
                            && dialog_question_text[i] <= '9')
                            spell[spell_size] =
                                0x10 * spell[spell_size] +
                                dialog_question_text[i] - '0';
                        else if (dialog_question_text[i] >= 'A'
                                 && dialog_question_text[i] <= 'F')
                            spell[spell_size] =
                                0x10 * spell[spell_size] +
                                dialog_question_text[i] - 'A' + 10;
                        else
                            goto spell_foul;

                        ++i;
                    }
                    spell_size++;
                }
            }

            snprintf(wizard_text, sizeof(wizard_text), "Spell casted.");


            switch (spell_type) {

#ifdef TTT
                case 'B':
                    map_enter_building(spell[0]);
                    game_leader_teleport(0, 16 * 4 * 4, 16 * 4 * 4, 0xff,
                                         0xff);
                    break;
#endif

                case 'E':
                    reg = !game_get_register(spell[0]);
                    snprintf(wizard_text, sizeof(wizard_text), "reg: %d", reg);
                    game_set_register(spell[0], reg);
                    break;

                case 'H':
                    snprintf(wizard_text, sizeof(wizard_text),
                             "Building, Help, Location, Teleport, Map, Day, Night, Spots, Get, Recruit, Kill, rEg, Paragraph");
                    break;

                case 'L':
                    snprintf(wizard_text, sizeof(wizard_text), "loc: %x %x",
                             game_get_leader()->x, game_get_leader()->y);
                    break;

                case 'M':
                    quit_menu();
                    game_leader_teleport(0, 0xffff, 0xffff, 0xff, spell[0]);
                    return;

                case 'T':
                    game_leader_teleport(0, spell[0], spell[1], 0xff, 0xff);
                    break;

                case 'D':
                    map_set_frame(0x400);
                    break;

                case 'N':
                    map_set_frame(0x0);
                    break;

                case 'S':
                    gui_show_spots = !gui_show_spots;
                    break;


                case 'P':
                    /* read hex number as dec */
                    j = spell[0] % 16;
                    spell[0] /= 16;
                    j += (spell[0] % 16) * 10;
                    spell[0] /= 16;
                    j += (spell[0] % 16) * 100;
                    quit_menu();
                    gui_paragraph(j);
                    return;

                case 'R':
                    map_character_teleport(character_get(spell[0]), 0,
                                           game_get_leader()->x,
                                           game_get_leader()->y, 0xff,
                                           game_get_leader()->map);
                    game_recruit(character_get(spell[0]), 1);
                    break;

                case 'G':
                    if (spell[0] == OBJECT_SILVER)
                        game_add_silver(1000);
                    if (object_is_item(spell[0]))
                        character_add_item(game_get_leader(), spell[0]);
                    if (object_is_spell(spell[0]))
                        character_add_spell(game_get_leader(), spell[0]);
                    if (object_is_skill(spell[0]))
                        character_add_skill(game_get_leader(), spell[0]);
                    break;


                case 'K':
                    if (combat_get_mode())
                        combat_genocide();
                    else
                        spell_type = 0;
                    break;

                default:
                    spell_type = 0;
            }


            if (!spell_type) {
spell_foul:
                snprintf(wizard_text, sizeof(wizard_text),
                         "Thou art not a true wizard. Thy foul spell failed\n");
            }

            dialog_talk_show(-1, 0);
        }
#endif

    }


    if (dialog_question_len >= DEFAULT_SCROLL_WIDTH - 1)
        return;

    if (key >= 'a' && key <= 'z')
        dialog_question_text[dialog_question_len++] = key - 'a' + 'A';

    if (key >= '0' && key <= '9')
        dialog_question_text[dialog_question_len++] = key;

    if (key == ' ' || key == '\'' || key == '*' || key == '-')
        dialog_question_text[dialog_question_len++] = key;



}


/*
  parse talk keyboard input
*/
void
dialog_talk_key(int key)
{

    if (key == 'x') {
#ifdef WIZARD_MODE
        if (wizard_mode) {
            quit_menu();
            return;
        }
#endif
        if (dialog_talk_character_text >= 0
            && dialog_talk_character_text < 0x100
            && spot_action(game_get_actual_spot(), SPOT_ACTION_QUESTION,
                           dialog_talk_character_text,
                           dialog_talk_character_id))
            return;

        dialog_talk_leave();
    }
    /* only when offered: with just "eXit" there is no one to ask */
    if (key == 'q' && dialog_questioned_character != NULL)
        dialog_question_show();
}


/* Escape while an answer is read that a script waits for (Balin's question,
   Barliman's letter): it is over as with eXit, or what the answer sets going
   would be lost. Returns 0 if nothing waits for it. */
static int
gui_talk_escape(void)
{
    int pages = talk_pages_num > 0;
    int text = pages ? talk_pages_text : dialog_talk_character_text;
    int id = pages ? talk_pages_character : dialog_talk_character_id;

    if (!pages && dialog_mode != DIALOG_TALK)
        return 0;

    if (text < 0 || text >= 0x100
        || !spot_has_action(game_get_actual_spot(), SPOT_ACTION_QUESTION,
                            text, id))
        return 0;

    if (pages) {
        /* the paragraphs left out are in the journal */
        talk_pages_pos = talk_pages_num;
        talk_pages_show();
    }
    if (dialog_mode == DIALOG_TALK)
        dialog_talk_key('x');
    return 1;
}



/*
  show choose dialog
 */


void
dialog_choose_show(void)
{

    int i;

    dialog_list_num = game_get_party(dialog_list_codes);

    if (dialog_list_num <= 0) {
        dialog_talk_main_show();
        return;
    }

    for (i = 0; i < dialog_list_num; ++i)
        dialog_list_names[i] = character_get(dialog_list_codes[i])->name;

    main_menu_show();
    dialog_mode = DIALOG_CHOOSE;

    dialog_list_name = "CHOOSE WHO";
    dialog_list_offset = 0;

    dialog_list_draw(FALSE);

}




/*
  show leader dialog
 */


void
dialog_leader_show(void)
{

    int i;

    dialog_list_num = game_get_party(dialog_list_codes);

    if (dialog_list_num <= 0) {
        dialog_talk_main_show();
        return;
    }

    for (i = 0; i < dialog_list_num; ++i)
        dialog_list_names[i] = character_get(dialog_list_codes[i])->name;

    main_menu_show();
    dialog_mode = DIALOG_LEADER;

    dialog_list_name = "SELECT LEADER";
    dialog_list_offset = 0;

    dialog_list_draw(FALSE);

}




int
gui_do_skill(int skill)
{
    map_skill_used(skill);
    if (!spot_action(game_get_actual_spot(), SPOT_ACTION_SKILL, skill, 0xff))
        return 0;
    quit_menu();
    return 1;
}


int
gui_do_item(Character *character, int index)
{
    if (spot_action(game_get_actual_spot(), SPOT_ACTION_OBJECT,
                    character->items[index], 0xff))
        return 1;
    character_use(character, index);
    return 0;
}


/*
  cast spell index of character outside combat (MAGIC: the character has
  more than 5 life): what choosing it in the MAGIC list does
*/

static void
gui_cast_spell(Character *character, int index)
{
    int spell_code = character->spells[index];
    int weak = 0;
    int i, n, cost, least, most, amount;
    Character *party[LOTR_PARTY_SIZE];
    char text[100];

    /* as the original: more than 5 life must be left, else it costs nothing
       and fails, except where a script waits for this spell */
    if (object_name(spell_code)[0] != '!') {
        cost = lotr_rnd(4);
        weak = character->life - 5 <= cost;
        if (!weak)
            character->life -= cost;
    }

    if (spot_has_action(game_get_actual_spot(), SPOT_ACTION_MAGIC,
                        spell_code, 0xff)) {
        if (object_name(spell_code)[0] == '!') {
            for (i = index; i + 1 < character->spells_num; ++i)
                character->spells[i] = character->spells[i + 1];
            character->spells_num--;
        }
        music_spell_performed();
        spot_action(game_get_actual_spot(), SPOT_ACTION_MAGIC, spell_code,
                    0xff);
    } else {
        quit_menu();
        if (weak) {
            music_spell_failed();
            gui_message("The spell fails: too little life left.", 1);
            return;
        }
        if (spell_code == SPELL_ILLUMINATE) {
            music_spell_performed();
            map_set_light(2);
            return;
        }
        if (combat_spell(spell_code, &least, &most) == COMBAT_SPELL_HEAL) {
            /* the others of the party, near or not */
            music_spell_performed();
            n = game_get_party_characters(party);
            for (i = 0; i < n; ++i) {
                if (party[i] == character || party[i]->life <= 0
                    || party[i]->life >= party[i]->end)
                    continue;
                amount = least - 1 + lotr_rnd(most - least + 1);
                party[i]->life += amount;
                if (party[i]->life > party[i]->end)
                    party[i]->life = party[i]->end;
            }
            snprintf(text, sizeof(text), "%s heals the others.",
                     character->name);
            gui_message(text, 1);
            return;
        }
        music_spell_failed();
    }
}



/*
  HERE (mouse, setting here_menu): a click on the leader while the spot's
  script waits for an action lists the ones the party can do now: a skill
  one of them has, with their name; "Use an item" if one of them carries
  what it waits for and "Cast a spell" if one of them can cast it, which
  open the lists of USE and MAGIC (which one it takes is the puzzle); plus
  Get / Buy when there is something to take. Each does exactly what
  choosing it in SKILL, USE, MAGIC or GET does
*/

static int here_num;
static int here_kind[HERE_MAX];
static int here_what[HERE_MAX];         /* skill, item or spell */
static int here_who[HERE_MAX];          /* character id */
static char here_names[HERE_MAX][32];

/* whose list opens first: the leader's, or the first who has any (not the
   one who has the right one: that would tell) */
static Character *
gui_here_opener(int kind)
{
    Character *party[LOTR_PARTY_SIZE], *who = NULL;
    Character *leader = game_get_leader();
    int i, n = game_get_party_characters(party);

    for (i = 0; i < n; ++i)
        if ((kind == HERE_USE ? party[i]->items_num : party[i]->spells_num) > 0
            && (who == NULL || party[i] == leader))
            who = party[i];
    return who;
}

/* fill the HERE rows; their number */
static int
gui_here_rows(void)
{
    CommandSpot *spot;
    Character *c;
    Uint8 *objects;
    int types[HERE_MAX], whats[HERE_MAX];
    int i, j, n, kind, index, to_buy;
    const char *name;

    here_num = 0;
    if (!HERE_ON || combat_get_mode()
        || (spot = game_get_actual_spot()) == NULL)
        return 0;

    n = spot_waiting_actions(spot, types, whats, HERE_MAX);
    for (i = 0; i < n && here_num < HERE_MAX - 1; ++i) {
        if (whats[i] == 0xff)
            continue;           /* "anything": nothing to list */
        switch (types[i]) {
            case SPOT_ACTION_SKILL:
                kind = HERE_SKILL;
                break;
            case SPOT_ACTION_OBJECT:
                kind = HERE_USE;
                break;
            case SPOT_ACTION_MAGIC:
                kind = HERE_CAST;
                break;
            default:
                continue;       /* moving, talking, trading, ...: as ever */
        }
        for (j = 0; j < here_num; ++j)
            if (here_kind[j] == kind
                && (kind != HERE_SKILL || here_what[j] == whats[i]))
                break;
        if (j < here_num || (c = gui_here_who(kind, whats[i], &index)) == NULL)
            continue;
        here_kind[here_num] = kind;
        here_what[here_num] = whats[i];
        if (kind == HERE_SKILL) {
            name = c->name;     /* the first word: "Frodo" */
            snprintf(here_names[here_num], sizeof(here_names[0]),
                     "%s (%.*s)", object_name(whats[i]),
                     strncmp(name, "The ", 4) ? (int) strcspn(name, " ")
                     : (int) strlen(name), name);
            here_names[here_num][0] =
                toupper((unsigned char)here_names[here_num][0]);
        } else {
            c = gui_here_opener(kind);
            strcpy(here_names[here_num],
                   kind == HERE_USE ? "Use an item" : "Cast a spell");
        }
        here_who[here_num] = c->id;
        ++here_num;
    }

    objects = spot_get_objects(spot, &to_buy);
    if (objects != NULL && objects[0] != 0xff) {
        here_kind[here_num] = HERE_GET;
        here_what[here_num] = 0;
        here_who[here_num] = game_get_leader()->id;
        snprintf(here_names[here_num], sizeof(here_names[0]), "%s",
                 to_buy ? "Buy" : "Get");
        ++here_num;
    }
    return here_num;
}

/* would a click on the leader open HERE */
static int
gui_here_available(void)
{
    return gui_here_rows() > 0
        || (gui_party_bar == BAR_SIMPLE && !combat_get_mode());
}

/* whom the pointer is on: map_character_hover(), but the leader comes before
   a member drawn over them while something can be done here */
static int
gui_hover_who(int x, int y, int *box)
{
    int id = map_character_hover(x, y, box);
    Character *leader = game_get_leader();
    int own[4];

    if (id < 0 || leader == NULL || character_get(id) == leader
        || !game_in_party(character_get(id))
        || !map_character_box(leader->id, own)
        || x < own[0] || x >= own[0] + own[2]
        || y < own[1] || y >= own[1] + own[3] || gui_here_rows() == 0)
        return id;
    memcpy(box, own, sizeof(own));
    return leader->id;
}

/* the simple bar: what the leader can do anywhere */
static void
gui_here_leader_rows(void)
{
    Character *who = gui_here_opener(HERE_CAST);
    Character *leader = game_get_leader();
    int i;

    for (i = 0; i < here_num; ++i)
        if (here_kind[i] == HERE_CAST)
            who = NULL;         /* it is there already */
    if (who != NULL && here_num < HERE_MAX - 1) {
        here_kind[here_num] = HERE_SPELL;
        here_who[here_num] = who->id;
        strcpy(here_names[here_num++], "Cast a spell");
    }
    if (here_num < HERE_MAX) {
        here_kind[here_num] = HERE_SHEET;
        here_who[here_num] = leader->id;
        strcpy(here_names[here_num++], "Belongings");
    }
}

/* the leader clicked: show HERE; 0 if there is nothing to do */
static int
gui_here_show(int clicked)
{
    int i, simple = clicked && gui_party_bar == BAR_SIMPLE;

    gui_here_rows();
    if (simple && !combat_get_mode())
        gui_here_leader_rows();
    if (here_num == 0)
        return 0;
    if (simple && leader_hint > 0) {
        leader_hint = 0;        /* they know */
        lotr_setting_set("leader_hint", "0");
        fight_ui_hint("", 0);
    }

    game_walk_cancel();
    main_menu_show();
    dialog_mode = DIALOG_HERE;

    dialog_list_num = here_num;
    for (i = 0; i < here_num; ++i) {
        dialog_list_codes[i] = i;
        dialog_list_names[i] = here_names[i];
    }

    dialog_list_name = simple ? game_get_leader()->name : "HERE";
    dialog_list_offset = 0;

    if (simple)
        gui_scroll_face(game_get_leader());
    dialog_list_draw(FALSE);
    return 1;
}

/* does the spot's script wait for a skill, an item or a spell */
static int
gui_here_waits(void)
{
    int types[HERE_MAX], whats[HERE_MAX];
    int i, n;

    n = spot_waiting_actions(game_get_actual_spot(), types, whats, HERE_MAX);
    for (i = 0; i < n; ++i)
        if (types[i] == SPOT_ACTION_SKILL || types[i] == SPOT_ACTION_OBJECT
            || types[i] == SPOT_ACTION_MAGIC)
            return 1;
    return 0;
}


/*
  would a click at screen pixel x, y on the map do something with an
  object (HERE on): it leads into a spot (game_click_spot, the click's own
  rule) that the party stands in and HERE has rows for, or, elsewhere,
  whose script shows text or waits for something the party could do, and
  never starts a fight or teleports on entry (no hand for ambushes;
  a hole one climbs down by choice gets one). Doors and exits have a
  pointer of their own (game_click_door)
*/
static int
gui_object_pointer(int x, int y)
{
    static CommandSpot *cached = NULL;
    static const Uint8 *cached_data = NULL;
    static int flags, n, types[HERE_MAX * 2], whats[HERE_MAX * 2];
    CommandSpot *spot;
    int i, kind, index;

    if (!HERE_ON || !gui_click_talk
        || (spot = game_click_spot(x, y)) == NULL)
        return 0;
    if (spot == game_get_actual_spot())
        return gui_here_rows() > 0;     /* the click opens HERE */

    /* the script does not change: scan it once */
    if (spot != cached || spot->data != cached_data) {
        cached = spot;
        cached_data = spot->data;
        n = spot_scan(spot, &flags, types, whats, HERE_MAX * 2);
    }
    if (flags & SPOT_SCAN_DANGER)
        return 0;
    if (flags & SPOT_SCAN_TEXT)
        return 1;
    for (i = 0; i < n; ++i) {
        if (whats[i] == 0xff)
            continue;
        kind = types[i] == SPOT_ACTION_SKILL ? HERE_SKILL
            : types[i] == SPOT_ACTION_OBJECT ? HERE_USE
            : types[i] == SPOT_ACTION_MAGIC ? HERE_CAST : -1;
        if (kind >= 0 && gui_here_who(kind, whats[i], &index) != NULL)
            return 1;
    }
    return 0;
}


void
gui_here_arrived(void)
{
    if (!HERE_ON || dialog_mode != DIALOG_NONE || gui_here_show(0))
        return;
    if (gui_here_waits())
        gui_message("There is nothing your party can do here.", 1);
}


/* row i of HERE chosen */
static void
gui_here_do(int i)
{
    Character *c = character_get(here_who[i]);

    switch (here_kind[i]) {
        case HERE_SKILL:
            /* what DIALOG_SKILL does */
            map_skill_used(here_what[i]);
            spot_action(game_get_actual_spot(), SPOT_ACTION_SKILL,
                        here_what[i], 0xff);
            quit_menu();
            break;
        case HERE_USE:
            sheet_active = 0;
            choosed_character = c;
            dialog_use_show();
            break;
        case HERE_GET:
            choosed_character = c;
            dialog_get_show();
            break;
        case HERE_CAST:
        case HERE_SPELL:
            choosed_character = c;
            dialog_magic_show();
            break;
        case HERE_SHEET:
            choosed_character = c;
            gui_sheet_show();
            break;
    }
}




/*
  parse list keyboard input
*/


void
dialog_list_key(int key)
{

    int i, item, code;
    int spell_code;
    Character *character;

#if !PIXEL_PRECISE
    if (dialog_list_can_change_character
        && (key == KEY_LEFT || key == KEY_RIGHT)) {
        int old_dialog_mode = dialog_mode;

        if (key == KEY_LEFT)
            choose_prev_character();
        if (key == KEY_RIGHT)
            choose_next_character();

        switch (old_dialog_mode) {
            case DIALOG_SKILL:
                dialog_skill_show();
                return;

            case DIALOG_MAGIC:
                dialog_magic_show();
                return;

            case DIALOG_USE_MAIN:
                dialog_use_main_show();
                return;

            case DIALOG_DISCARD:
                dialog_discard_show();
                return;

            case DIALOG_USE:
                dialog_use_show();
                return;

            case DIALOG_GET:
                dialog_get_show();
                return;

            case DIALOG_TRADE:
                dialog_trade_show(dialog_trade_to_who);
                return;

            case DIALOG_ATTACK:
                dialog_attack_show();
                return;

            case DIALOG_TRADE_TO:
            case DIALOG_TALK_MAIN:
            case DIALOG_TALK_WHO:
            case DIALOG_RECRUIT:
            case DIALOG_DISMISS:
            case DIALOG_LEADER:
            case DIALOG_CHOOSE:
            default:
                fprintf(stderr,
                        "lotr: Unexpected dialog mode %d while choosing character.\n",
                        old_dialog_mode);
        }
        return;
    }
#endif

    if (dialog_list_can_scroll && (key == 'd' || key == 'u')) {
        if (key == 'd' && dialog_list_offset + DIALOG_LIST_PAGE
            < dialog_list_num) {
            dialog_list_offset += DIALOG_LIST_PAGE;
            dialog_list_draw(dialog_list_can_change_character);
        }

        if (key == 'u' && dialog_list_offset > 0) {
            dialog_list_offset -= DIALOG_LIST_PAGE;
            dialog_list_draw(dialog_list_can_change_character);
        }

    }

    if (key == 'x') {
        switch (dialog_mode) {
            case DIALOG_DISCARD:
            case DIALOG_USE:
            case DIALOG_TRADE_TO:
                dialog_use_main_show();
                break;

            case DIALOG_TRADE:
                dialog_trade_to_show();
                break;

            case DIALOG_TALK_WHO:
            case DIALOG_RECRUIT:
            case DIALOG_DISMISS:
                dialog_talk_main_show();
                break;

            case DIALOG_TALK_CHOICE:
            case DIALOG_HERE:
                quit_menu();
                break;

            default:
                main_menu_show();
        }
    }

    if (key < '0' || key > '9')
        return;

    i = key - '0';
    if (i == 0)
        i = 10;

    i += dialog_list_offset - 1;

    if (i >= dialog_list_num)
        return;

    code = dialog_list_codes[i];


    switch (dialog_mode) {

        case DIALOG_ATTACK:
            if (combat_get_mode()) {
                main_menu_show();
                combat_attack(choosed_character, combat_get_enemy(code));
            } else {
                if (spot_action
                    (game_get_actual_spot(), SPOT_ACTION_ATTACK, 0xff, code))
                    return;
            }
            break;

        case DIALOG_SKILL:
            if (!gui_do_skill(code))
                dialog_skill_show();
            return;

        case DIALOG_MAGIC:
            if (!combat_get_mode()) {
                gui_cast_spell(choosed_character, code);
                return;
            }
            if (choosed_character->life <= 5)
                break;
            /* in a fight, as the original */
            spell_code = choosed_character->spells[code];
            switch (combat_spell(spell_code, &i, &item)) {
                case COMBAT_SPELL_DAMAGE:
                case COMBAT_SPELL_BANISH:
                    dialog_cast_who_show(code);
                    break;
                case COMBAT_SPELL_NONE:
                    main_menu_show();
                    music_spell_failed();
                    break;
                default:
                    main_menu_show();
                    combat_cast(code, NULL);
                    break;
            }
            break;

        case DIALOG_CAST_WHO:
            main_menu_show();
            combat_cast(dialog_cast_index, combat_get_enemy(code));
            break;

        case DIALOG_USE_MAIN:
            if (code == 1)
                dialog_discard_show();
            if (code == 2)
                dialog_use_show();
            if (code == 3)
                dialog_trade_to_show();
            break;

        case DIALOG_DISCARD:
            dialog_discard_confirm_show(code);
            break;

        case DIALOG_USE:
            if (!gui_do_item(choosed_character, code))
                dialog_use_show();
            break;

        case DIALOG_GET:
            item = dialog_get_objects[code];

            if (dialog_get_to_buy
                && spot_has_action(game_get_actual_spot(), SPOT_ACTION_BUY,
                                   item, 0xff)) {
                if (game_pay_silver(object_price(item))
                    && spot_action(game_get_actual_spot(), SPOT_ACTION_BUY,
                                   item, 0xff))
                    return;
            }

            if (dialog_get_to_buy) {
                if (choosed_character->items_num
                    >= character_carries(choosed_character)) {
                    dialog_buy_note = "Can carry no more";
                    dialog_get_show();
                    break;
                }
                if (!game_pay_silver(object_price(item))) {
                    dialog_buy_note = "Only %d silver";
                    dialog_get_show();
                    break;
                }
                dialog_buy_note = "Bought. Silver: %d";
            }

            if (!dialog_get_objects[code] == 0 &&
                !character_add_item(choosed_character, item) &&
                !character_add_skill(choosed_character, item)) {
                if (dialog_get_to_buy) {
                    game_add_silver(object_price(item));
                    dialog_buy_note = "Cannot take that";
                    dialog_get_show();
                } else if (parchment_enabled) {
                    dialog_get_note = object_is_skill(item)
                        && choosed_character->skills_num < 10
                        ? "Knows that already" : object_is_skill(item)
                        ? "Can learn no more" : "Can carry no more";
                    dialog_get_show();
                }
                break;
            }

            if (!dialog_get_to_buy) {
                for (; dialog_get_objects[code] != 0xff && code + 1 < 10;
                     ++code)
                    dialog_get_objects[code] = dialog_get_objects[code + 1];
                dialog_get_objects[code] = 0xff;

                if (item == 0) {        /* silver pennies */
                    for (; dialog_get_objects[code] == 0xff && code < 12;
                         ++code);
                    if (dialog_get_objects[code] != 0xff)
                        game_add_silver(dialog_get_objects[code]);

                }

                if (spot_action
                    (game_get_actual_spot(), SPOT_ACTION_GET, item, 0xff))
                    return;
                else
                    dialog_get_show();
            } /* if( !dialog_get_to_buy ) */
            else {
                dialog_get_show();
            }

            break;

        case DIALOG_TRADE_TO:
            dialog_trade_show(code);
            break;

        case DIALOG_TRADE:
            character = character_get(dialog_trade_to_who);
            if (game_in_party(character)) {

                item = choosed_character->items[code];

                if (object_is_ring(item) && choosed_character->life > 0)
                    break;

                if (character_add_item(character, item)) {
                    character_discard_item(choosed_character, code);

                    if (item == OBJECT_TORCH)
                        game_check_light();

                    /* only if they could carry it: else the Ring was lost */
                    if (object_is_ring(item)) {
                        character->ring_mode = 1;
                        choosed_character->ring_mode = 0;
                    }
                } else
                    dialog_trade_full = parchment_enabled;

                dialog_trade_show(dialog_trade_to_who);
            } else {
                if (spot_has_action(game_get_actual_spot(), SPOT_ACTION_TRADE,
                                    choosed_character->items[code],
                                    dialog_trade_to_who))
                    dialog_trade_confirm_show(code);
                else
                    dialog_trade_show(dialog_trade_to_who);
            }
            break;

        case DIALOG_TALK_MAIN:
            if (code == 1)
                dialog_recruit_show();
            if (code == 2)
                dialog_dismiss_show();
            if (code == 3)
                dialog_talk_who_show();
            break;

        case DIALOG_HERE:
            gui_here_do(code);
            break;

        case DIALOG_TALK_CHOICE:
            if (code == 1)
                gui_talk_direct(talk_choice_id);
            if (code == 2) {
                /* what DIALOG_RECRUIT does, then back to the map */
                game_recruit(character_get(talk_choice_id), 0);
                quit_menu();
            }
            if (code == 3) {
                /* what DIALOG_LEADER does (L in the menu), then the map */
                game_set_leader(character_get(talk_choice_id));
                quit_menu();
            }
            if (code == 4) {
                choosed_character = game_get_leader();
                dialog_get_show();
            }
            if (code == 5) {
                /* what DIALOG_ATTACK does */
                char text[64];

                quit_menu();
                if (spot_action(game_get_actual_spot(), SPOT_ACTION_ATTACK,
                                0xff, talk_choice_id))
                    break;
                snprintf(text, sizeof(text), "Your party will not attack %s.",
                         character_get(talk_choice_id)->name);
                gui_message(text, 1);
            }
            if (code == 6) {
                choosed_character = character_get(talk_choice_id);
                gui_sheet_show();
            }
            if (code == 7)
                dialog_dismiss_confirm_show();
            if (code >= GIVE_CODE)
                gui_give(talk_choice_id, code - GIVE_CODE);
            break;

        case DIALOG_RECRUIT:
            character = character_get(code);
            game_recruit(character, 0);
            dialog_recruit_show();
            break;

        case DIALOG_DISMISS:
            character = character_get(code);
            if (!character->ring_mode)
                game_dismiss(character);
            dialog_dismiss_show();
            break;

        case DIALOG_TALK_WHO:
            if (spot_action
                (game_get_actual_spot(), SPOT_ACTION_TALK, 0xff, code))
                break;
            dialog_talk_show(code, -1);
            break;

        case DIALOG_CHOOSE:
            choosed_character = character_get(code);
            main_menu_show();
            menu_keep = 1;
            break;

        case DIALOG_LEADER:
            character = character_get(code);
            if (game_set_leader(character))
                choosed_character = character;
            main_menu_show();
            break;

        default:
            break;
    }

}



/*
  parse main menu keyboard input
*/
void
main_menu_key(int key)
{

    if (fight_ui_key(key))
        return;

    switch (key) {
        case 'x':
        case ' ':
            if (combat_get_mode()) {
                choosed_character->ap = 0;
                combat_character_finished();
            } else
                quit_menu();
            break;

#ifndef DEMO
        case KEY_QUICKSAVE:
            gui_quicksave();
            break;

        case KEY_QUICKLOAD:
            gui_quickload();
            break;
#endif

        case 'a':
            dialog_attack_show();
            break;

        case 'c':
            if (!combat_get_mode())
                dialog_choose_show();
            break;

        case 'l':
            if (!combat_get_mode())
                dialog_leader_show();
            break;

        case 'm':
            dialog_magic_show();
            break;

#if !PIXEL_PRECISE
        case 'h':
            quit_menu();
            gui_help_show();
            break;
#endif

        case 'q':
            gui_confirm_scroll("Quit Game");
            dialog_mode = DIALOG_OPTIONS;
            dialog_confirm = 1;
            break;

        case 's':
            dialog_skill_show();
            break;

        case 't':
            if (!combat_get_mode())
                dialog_talk_main_show();
            break;

        case 'u':
            dialog_use_main_show();
            break;

        case 'g':
            if (!combat_get_mode())
                dialog_get_show();
            break;

        case 'v':
            dialog_view_show();
            break;

        case 'i':
            if (gui_party_bar || parchment_enabled)
                gui_sheet_show();
            break;

        case 'o':
            if (!combat_get_mode())
                dialog_options_show();
            break;

#ifdef WIZARD_MODE
        case 'w':
            if (lotr_key_ctrl())
                dialog_print_active_spot();
            else
                dialog_talk_show(-1, -1);
            break;
#endif

#if !PIXEL_PRECISE
        case KEY_LEFT:
            if (!combat_get_mode())
                choose_prev_character();
            break;

        case KEY_RIGHT:
            if (!combat_get_mode())
                choose_next_character();
            break;
#endif

        default:
            break;

    }

}








/*
  gui frame - returns nonzero if a dialog is active (game paused)
*/

/*
  mouse: turn the next click or wheel turn into a key, or into a walk
*/

static int
gui_menu_hidden(void)
{
    return dialog_mode == MAIN_MENU && gui_party_bar_shown()
        && !combat_get_mode();
}


/* a key that has nothing to list: with a party bar there is no menu to show
   for it, so say why */
static void
gui_nothing(const char *text)
{
    if (gui_menu_hidden())
        gui_message(text, 1);
}


/* the pointer with a dialog open: a hand over what a click does something
   to. Words of a story can look like hotspots ("I."), so where there is
   text only the keys the dialog knows count */
static void
gui_dialog_pointer(void)
{
    int x, y, key = 0, mx, my;

    if (lotr_mouse_position(&x, &y))
        key = gui_clickmap_hit(x, y);

    switch (dialog_mode) {
        case DIALOG_MESSAGE:
        case DIALOG_PARAGRAPH:
        case DIALOG_BOOK:
        case DIALOG_DIED:
        case DIALOG_SPOT_PRINT:
            key = 0;            /* a click anywhere goes on */
            break;
        case DIALOG_MAP:
            /* ground to walk to */
            if (key <= 0 && lotr_mouse_position(&x, &y)
                && dialog_map_where(x, y, &mx, &my))
                key = 1;
            break;
        case DIALOG_MESSAGE_YN:
            if (key != 'y' && key != 'n')
                key = 0;
            break;
        case DIALOG_TALK:
            if (key != 'q' && key != 'x')
                key = 0;
            break;
        default:
            break;
    }

    /* the party bar rests, but for a face something is given to */
    if (gui_party_bar_owns(key) && dialog_mode != MAIN_MENU
        && !(dialog_mode == DIALOG_SHEET_GIVE
             && key < GUI_MOUSE_KEY_FACE + PARTY_BAR_MEMBERS
             && (bar_targets & (1 << (key - GUI_MOUSE_KEY_FACE))))
        && !(dialog_mode == DIALOG_SHEET && charsheet_shown()
             && key < GUI_MOUSE_KEY_FACE + PARTY_BAR_MEMBERS
             && !combat_get_mode()))
        key = 0;
    if (gui_party_bar_owns(key) && key >= GUI_MOUSE_KEY_WORD
        && (bar_dim & (1 << (key - GUI_MOUSE_KEY_WORD))))
        key = 0;

    lotr_mouse_pointer(key > 0 ? LOTR_POINTER_HAND : LOTR_POINTER_ARROW);
}


static int
gui_mouse_key(void)
{
    int x, y, hit;

    switch (lotr_get_mouse(&x, &y)) {
        case LOTR_MOUSE_LEFT:
            if (dialog_mode == MAIN_MENU && fight_ui_on())
                return fight_ui_click(x, y);
            hit = gui_clickmap_hit(x, y);
            /* eXit where one types: the letter is not meant */
            if (hit == 'x' && dialog_mode == DIALOG_QUESTION)
                return GUI_MOUSE_KEY_BACK;
            if (hit > 0)
                return hit;
            if (hit < 0 && gui_menu_hidden())
                quit_menu();
            if (dialog_mode == DIALOG_NONE) {
                if (hit < 0) {
                    int slot = -1, box[4];
                    int id;
                    int who = gui_hover_who(x, y, box);

                    /* the leader: what can be done here (HERE) */
                    if (who >= 0 && character_get(who) == game_get_leader()
                        && gui_here_show(1))
                        return 0;
                    /* a party member (not the leader): Make leader */
                    if (gui_click_talk && gui_party_choice(who))
                        return 0;
                    id = gui_click_talk
                        ? map_character_slot_at(x, y, &slot) : -1;

                    person_click = 0;
                    if (id >= 0 && gui_party_bar == BAR_SIMPLE
                        && game_walk_to_shop(id, slot))
                        return 0;
                    /* not on the map after all: walk there */
                    if (id < 0 || !game_walk_to_character_at(id, slot))
                        game_walk_to(x, y, gui_click_talk);
                }
                return 0;
            }
            if (dialog_mode == DIALOG_MAP) {
                dialog_map_click(x, y);
                return 0;
            }
            /* reading: a click anywhere goes on */
            if (dialog_mode == DIALOG_MESSAGE
                || dialog_mode == DIALOG_PARAGRAPH
                || dialog_mode == DIALOG_BOOK || dialog_mode == DIALOG_DIED)
                return ' ';
            return 0;

        case LOTR_MOUSE_RIGHT:
            /* party bar: a face opens their sheet; the map has no menu to
               open */
            if (gui_party_bar) {
                hit = gui_clickmap_hit(x, y);
                if (hit >= GUI_MOUSE_KEY_FACE
                    && hit < GUI_MOUSE_KEY_FACE + PARTY_BAR_MEMBERS)
                    return GUI_MOUSE_KEY_SHEET + hit - GUI_MOUSE_KEY_FACE;
                if (dialog_mode == DIALOG_NONE) {
                    int slot = -1, id;

                    /* the simple bar: what can be done with somebody */
                    if (gui_party_bar == BAR_SIMPLE && gui_click_talk
                        && hit < 0
                        && (id = map_character_slot_at(x, y, &slot)) >= 0) {
                        person_click = 1;
                        if (!game_walk_to_shop(id, slot))
                            game_walk_to_character_at(id, slot);
                    }
                    return 0;
                }
            }
            /* back out; on the map it opens the menu */
            switch (dialog_mode) {
                case DIALOG_NONE:
                    return ' ';
                case DIALOG_MESSAGE:
                case DIALOG_PARAGRAPH:
                case DIALOG_BOOK:
                    return ' ';
                case MAIN_MENU:
                    fight_ui_back();
                    /* in combat X would end the character's turn */
                    return combat_get_mode() ? 0 : 'x';
                case DIALOG_QUESTION:  /* typing; with topics: back */
                    return question_topics_num > 0 || question_exit
                        ? GUI_MOUSE_KEY_BACK : 0;
                case DIALOG_MESSAGE_YN:
                case DIALOG_DIED:
                    return 0;
                default:
                    return 'x';
            }

        case LOTR_MOUSE_WHEEL_UP:
            return dialog_mode != DIALOG_NONE ? KEY_UP : 0;

        case LOTR_MOUSE_WHEEL_DOWN:
            return dialog_mode != DIALOG_NONE ? KEY_DOWN : 0;

        default:
            return 0;
    }
}



/*
  mouse hover: the name of whoever is under the pointer, in a small label
  over (or under) them. It is drawn for one frame only: what it covers is
  put back once the frame is shown, so it never ends up in saved screens,
  under dialogs or in the HD renderer's record.
*/

#define HOVER_BORDER 0x52       /* the scrolls' parchment */
#define HOVER_FILL   0x40       /* black */
#define HOVER_PARTY  0x53       /* light parchment: one of the party */
#define HOVER_OTHER  0x42       /* gold: anyone else */
#define HOVER_GAP    1          /* between the sprite and the label */

static int hover_drawn = 0;

/* a black box with a parchment border and rounded corners, the text in
   the menu font's letters, in the colour ink */
static Pixmap *
hover_label_new(const char *text, int len, int ink)
{
    Pixmap *label, *glyph;
    int w, h, i, j, k, paper;

    w = len * SCROLL_ELEMENT_SIZE + 4;
    h = SCROLL_ELEMENT_SIZE + 4;
    label = pixmap_new(w, h);
    memset(label->data, HOVER_FILL, w * h);
    for (i = 0; i < w; ++i)
        label->data[i] = label->data[(h - 1) * w + i] = HOVER_BORDER;
    for (j = 0; j < h; ++j)
        label->data[j * w] = label->data[j * w + w - 1] = HOVER_BORDER;
    label->data[0] = label->data[w - 1] = 0xff;
    label->data[(h - 1) * w] = label->data[h * w - 1] = 0xff;
    pixmap_set_alpha(label, 0xff);

    paper = gui_font[(Uint8)' ']->data[0];
    for (k = 0; k < len; ++k) {
        glyph = gui_font[(Uint8)text[k]];
        if (glyph == NULL)
            continue;
        for (j = 0; j < glyph->height && j < SCROLL_ELEMENT_SIZE; ++j)
            for (i = 0; i < glyph->width && i < SCROLL_ELEMENT_SIZE; ++i)
                if (glyph->data[j * glyph->width + i] != paper)
                    label->data[(2 + j) * w + 2 + k * SCROLL_ELEMENT_SIZE
                                + i] = (Uint8)ink;
    }
    return label;
}

/* the pointer over the party bar: a face gets its name and life under
   it, an icon its word above it; returns 0 if x, y is not on the faces
   or the icons */
static int
party_bar_hover(int x, int y)
{
    char text[48];
    Character *c;
    Pixmap *label;
    PartyBarRect *r = &bar_layout.row, *st = &bar_layout.strip;
    int i, len, w, h, lx, ly;

    if (gui_hud_shown() && (i = hud_at(x, y)) >= 0) {
        PartyBarRect p, low;

        lotr_mouse_pointer(LOTR_POINTER_HAND);
        label = hover_label_new(bar_words[i], strlen(bar_words[i]),
                                HOVER_PARTY);
        hud_part(i, &p);
        hud_part(HUD_OPTIONS, &low);
        lx = p.x + p.w / 2 - label->width / 2;
        if (lx > screen_width - 4 - label->width)
            lx = screen_width - 4 - label->width;
        ly = low.y + low.h + HOVER_GAP;
        if (graphics_overlay_begin(lx, ly, label->width, label->height)) {
            gui_set_full_window();
            pixmap_draw(label, lx, ly);
            hover_drawn = 1;
        }
        pixmap_free(label);
        return 1;
    }

    if (!gui_party_bar_shown()
        || !((x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h)
             || (x >= st->x && x < st->x + st->w && y >= st->y
                 && y < st->y + st->h)))
        return 0;

    if ((i = party_bar_face_at(x, y)) < 0) {
        int hand = -1;
        for (i = 0; i < PARTY_BAR_WORDS; ++i)
            if (bar_layout.words[i].w > 0 && x >= bar_layout.words[i].x
                && x < bar_layout.words[i].x + bar_layout.words[i].w
                && y >= bar_layout.words[i].y
                && y < bar_layout.words[i].y + bar_layout.words[i].h)
                hand = i;
        /* a dimmed icon (nothing to do) keeps the arrow */
        lotr_mouse_pointer(hand >= 0 && !(bar_dim & (1 << hand))
                           ? LOTR_POINTER_HAND : LOTR_POINTER_ARROW);
        if (hand >= 0 && bar_words[hand]) {
            len = strlen(bar_words[hand]);
            label = hover_label_new(bar_words[hand], len, HOVER_PARTY);
            w = label->width;
            h = label->height;
            lx = bar_layout.words[hand].x + bar_layout.words[hand].w / 2
                - w / 2;
            if (lx > screen_width - 8 - w)
                lx = screen_width - 8 - w;
            if (lx < 8)
                lx = 8;
            ly = st->y - HOVER_GAP - h;
            if (graphics_overlay_begin(lx, ly, w, h)) {
                gui_set_full_window();
                pixmap_draw(label, lx, ly);
                hover_drawn = 1;
            }
            pixmap_free(label);
        }
        return 1;
    }

    c = bar_members[i];
    lotr_mouse_pointer(c != game_get_leader() ? LOTR_POINTER_HAND
                       : LOTR_POINTER_ARROW);
    len = 0;
    while (len < (int)sizeof(c->name) && c->name[len])
        ++len;
    while (len > 0 && c->name[len - 1] == ' ')
        --len;
    len = snprintf(text, sizeof(text), "%.*s  %d/%d %s", len, c->name,
                   c->life, c->end, party_bar_life_state(c));
    if (len >= (int)sizeof(text))
        len = sizeof(text) - 1;
    while (len > 0 && text[len - 1] == ' ')
        --len;

    label = hover_label_new(text, len, HOVER_PARTY);
    w = label->width;
    h = label->height;
    lx = bar_layout.slots[i].x + bar_layout.slots[i].w / 2 - w / 2;
    if (lx > screen_width - 8 - w)
        lx = screen_width - 8 - w;
    if (lx < 8)
        lx = 8;
    ly = r->y + r->h + HOVER_GAP;
    if (graphics_overlay_begin(lx, ly, w, h)) {
        gui_set_full_window();
        pixmap_draw(label, lx, ly);
        hover_drawn = 1;
    }
    pixmap_free(label);
    return 1;
}

int
gui_hover_drawn(void)
{
    return hover_drawn;
}

void
gui_hover_begin(int map_shown)
{
    int x, y, id, box[4];
    int mx, my, mw, mh;
    int lx, ly, w, h, len, ink;
    Character *character;
    Pixmap *label;

    hover_drawn = 0;
    if (dialog_mode == MAIN_MENU && fight_ui_on()) {
        lotr_mouse_pointer(fight_ui_hand() ? LOTR_POINTER_HAND
                           : LOTR_POINTER_ARROW);
        return;
    }
    if (dialog_mode != DIALOG_NONE) {
        gui_dialog_pointer();
        return;
    }
    if (!map_shown || combat_get_mode() || !lotr_mouse_position(&x, &y)) {
        lotr_mouse_pointer(LOTR_POINTER_ARROW);
        return;
    }
    if (party_bar_hover(x, y))
        return;
    if ((id = gui_hover_who(x, y, box)) < 0) {
        /* a door, or a sign, chest or shelf a click would use */
        lotr_mouse_pointer(HERE_ON && gui_click_talk
                           && game_click_door(x, y) != NULL
                           ? LOTR_POINTER_DOOR : gui_object_pointer(x, y) ? LOTR_POINTER_HAND
                           : LOTR_POINTER_ARROW);
        return;
    }
    if (!gui_hover_names) {
        lotr_mouse_pointer(LOTR_POINTER_ARROW);
        return;
    }

    character = character_get(id);
    ink = game_in_party(character) ? HOVER_PARTY : HOVER_OTHER;
    lotr_mouse_pointer(character != game_get_leader()
                       ? (!gui_click_talk ? LOTR_POINTER_ARROW
                          : ink == HOVER_PARTY ? LOTR_POINTER_HAND
                          : LOTR_POINTER_TALK)
                       : gui_here_available() ? LOTR_POINTER_HAND
                       : LOTR_POINTER_ARROW);

    /* the name, without trailing blanks */
    len = 0;
    while (len < (int)sizeof(character->name) && character->name[len])
        ++len;
    while (len > 0 && character->name[len - 1] == ' ')
        --len;
    if (len == 0)
        return;

    label = hover_label_new(character->name, len, ink);
    w = label->width;
    h = label->height;

    /* above the sprite, else below it; inside the map window */
    map_view_area(&mx, &my, &mw, &mh);
    lx = box[0] + box[2] / 2 - w / 2;
    if (lx > mx + mw - w)
        lx = mx + mw - w;
    if (lx < mx)
        lx = mx;
    ly = box[1] - HOVER_GAP - h;
    if (ly < my)
        ly = box[1] + box[3] + HOVER_GAP;
    if (ly > my + mh - h)
        ly = my + mh - h;
    if (ly < my)
        ly = my;

    /* (the map window clips it, should a name ever be wider) */
    if (graphics_overlay_begin(lx, ly, w < mw ? w : mw, h < mh ? h : mh)) {
        graphics_set_window(mx, my, mx + mw - 1, my + mh - 1);
        pixmap_draw(label, lx - mx, ly - my);
        gui_set_full_window();
        hover_drawn = 1;
    }
    pixmap_free(label);
}


void
gui_hover_end(void)
{
    /* (hud.c asks while the frame is shown) */
    if (hover_drawn)
        graphics_overlay_end();
    hover_drawn = 0;
}



/*
  F7: the whole look at once, between the player's own (as in
  settings.txt) and the other one: the 1990 look, or, if theirs is that
  already, everything new. Only the player's own is ever written to
  settings.txt, so the game always starts with it.
*/

typedef struct
{
    int hd, filter, aspect_43, widescreen;
    int party_bar, fight_screen, parchment, hover_names, cursor_game, topics;
} Look;

static const Look look_1990 =
    { 0, LOTR_DISPLAY_SHARP, 1, 0, 0, 0, 0, 0, 0, TALK_TOPICS_OFF };
static const Look look_new =
    { 1, LOTR_DISPLAY_SHARP, 1, 1, 1, 1, 1, 1, 1, TALK_TOPICS_SEEN };

static Look look_other;         /* the one not shown */
static int look_flipped = 0;    /* the other one is shown */
static int look_known = 0;      /* look_other is set */
static int look_wanted = 0;     /* F7 waits for a dialog to close */

static void
look_get(Look *l)
{
    l->hd = lotr_hd();
    l->filter = lotr_display_filter();
    l->aspect_43 = lotr_aspect_43();
    l->widescreen = lotr_widescreen();
    l->party_bar = gui_party_bar;
    l->fight_screen = fight_ui_enabled;
    l->parchment = parchment_enabled;
    l->hover_names = gui_hover_names;
    l->cursor_game = lotr_cursor_game();
    l->topics = gui_talk_topics;
}


static void
look_set(const Look *l)
{
    lotr_show_hd(l->hd);
    lotr_display_filter_set(l->filter);
    lotr_setting_set("display", lotr_display_filter_name());
    lotr_set_aspect_43(l->aspect_43);
    lotr_set_widescreen(l->widescreen);
    gui_party_bar = l->party_bar;
    lotr_setting_set("menu_bar", bar_values[gui_party_bar]);
    fight_ui_enabled = l->fight_screen;
    lotr_setting_set("fight_screen", fight_ui_enabled ? "new" : "original");
    parchment_enabled = l->parchment;
    lotr_setting_set("scrolls", parchment_enabled ? "parchment" : "original");
    gui_hover_names = l->hover_names;
    lotr_setting_set("hover_names", gui_hover_names ? "on" : "off");
    lotr_set_cursor_game(l->cursor_game);
    gui_talk_topics = l->topics;
    lotr_setting_set("talk_topics",
                     gui_talk_topics == TALK_TOPICS_ALL ? "all"
                     : gui_talk_topics == TALK_TOPICS_SEEN ? "seen" : "off");
}


void
gui_look_frame(void)
{
    Look now;

    if (lotr_look_pressed())
        look_wanted = !look_wanted;
    /* other dialogs can't be drawn anew: once they are closed */
    if (!look_wanted || game_get_leader() == NULL
        || (dialog_mode != DIALOG_NONE && dialog_mode != MAIN_MENU
            && dialog_mode != DIALOG_SETTINGS))
        return;
    look_wanted = 0;

    look_get(&now);
    if (!look_known) {
        look_other = !now.hd && !now.party_bar && !now.fight_screen
            ? look_new : look_1990;
        look_known = 1;
    }
    fight_ui_back();            /* an open scroll, an aimed spell */

    look_flipped = !look_flipped;
    lotr_setting_hold(look_flipped);
    look_set(&look_other);
    lotr_setting_hold(0);
    look_other = now;

    party_bar_flush();
    graphics_apply_screen_mode();
    if (combat_get_mode())
        combat_center_view();
    if (dialog_mode == DIALOG_SETTINGS)
        dialog_settings_show();
    else if (dialog_mode == MAIN_MENU)
        main_menu_show();
    else {
        gui_clear();
        game_draw_map();
    }
    fprintf(stderr, "lotr: look: %s\n", look_flipped ? "other" : "own");
}


#ifndef DEMO
/*
  F5: save to the quicksave slot
*/

static void
gui_quicksave(void)
{
    if (!game_can_save())
        gui_message("You cannot save the game right now.", 1);
    else if (game_save(GAME_SLOT_QUICK))
        gui_message("Quicksave done.", 1);
    else
        gui_message("Quicksave failed!", 1);
}



/*
  F9: load the quicksave slot
*/

static void
gui_quickload(void)
{
    int map, leader_id;
    time_t mtime;

    int fight = combat_get_mode();

    switch (game_save_info(GAME_SLOT_QUICK, &map, &leader_id, &mtime)) {
        case 0:
            gui_message("There is no quicksave yet. Press F5 to make one.",
                        1);
            return;
        case -1:
            gui_message("The quicksave is damaged and cannot be loaded.", 1);
            return;
        default:
            break;
    }

    if (fight)
        combat_abandon();
    if (game_load(GAME_SLOT_QUICK)) {
        if (dialog_mode != DIALOG_NONE)
            quit_menu();
        gui_message("Quickload done.", 1);
    } else
        gui_message("Quickload failed!", 1);
    /* the fight may be anywhere in its turn */
    if (fight)
        game_leave_frame();
}
#endif



/* do the arrow keys walk, or would with the menu closed? */
static int
gui_keys_walk(void)
{
    return dialog_mode == DIALOG_NONE || dialog_mode == MAIN_MENU;
}


/* the shortcuts W A S D pushed aside. Clicks on the menu's pictures give
   the old letters and do not come here */
static int
gui_wasd_key(int key)
{
    switch (key) {
        case 'f':
            return 'a';
        case 'k':
            return 's';
        case 'a':
        case 's':
            return 0;           /* (typed before a scroll closed) */
        default:
            return key;
    }
}


/* tells of deeds done, one after the other, once the map is back */
static void
deeds_notice_frame(void)
{
    static int wait = 0;
    char text[64];
    int deed;

    if (wait > 0)
        --wait;
    if (!deeds_shown || wait > 0 || dialog_mode != DIALOG_NONE
        || combat_get_mode() || (deed = deeds_next_notice()) < 0)
        return;
    snprintf(text, sizeof(text), "%s: %d points", deed_name(deed),
             deed_points(deed));
    if (gui_hint_shown())
        fight_ui_hint(text, 100);
    else
        fight_ui_mark(text, 100);       /* (the other menu bars) */
    wait = 110;
}


int
gui_frame(void)
{

    int key;

    if (dialog_mode != DIALOG_NONE
        && !(dialog_mode == MAIN_MENU && fight_ui_on()))
        gui_dialog_pointer();

    if (dialog_mode == DIALOG_QUESTION) {
        dialog_question_text[dialog_question_len] =
            0x80 - 4 + abs(dialog_cursor);
        dialog_question_text[dialog_question_len + 1] = 0;

        dialog_question_draw();
        dialog_cursor++;
        if (dialog_cursor == 4)
            dialog_cursor = -2;
    }


    if (dialog_mode == DIALOG_MAP)
        dialog_map_frame();

    if (dialog_mode != MAIN_MENU)
        menu_keep = 0;
    else if (gui_menu_hidden() && !menu_keep)
        quit_menu();

    if (leader_hint > 0 && !leader_hint_given && gui_hint_shown()) {
        char text[64], v[16];

        snprintf(text, sizeof(text), "Click %s for spells and belongings",
                 game_get_leader()->name);
        fight_ui_hint(text, 160);
        leader_hint_given = 1;
        snprintf(v, sizeof(v), "%d", --leader_hint);
        lotr_setting_set("leader_hint", v);
    }

    deeds_notice_frame();

    lotr_letters_walk(gui_wasd && gui_keys_walk() && !fight_ui_listing());
    key = lotr_get_key();
    if (gui_wasd && gui_keys_walk())
        key = gui_wasd_key(key);
    if (key == 0)
        key = gui_mouse_key();
    if (gui_party_bar_owns(key))
        key = gui_party_bar_key(key);

    if (key == 0 && !lotr_key_esc())
        return dialog_mode;

    if (dialog_mode == DIALOG_NONE) {

        /* any key stops walking up to someone to talk */
        game_talk_cancel();

        if (lotr_key_esc()) {
#ifdef DEMO
            exit(0);
#endif
            lotr_reset_keyboard();
            dialog_options_show();
        }

        switch (key) {
            case ' ':
                main_menu_show();
                break;

            case 'a':
                dialog_attack_show();
                gui_nothing("There is nobody near you to attack.");
                break;

            case 'c':
                dialog_choose_show();
                break;

            case 'l':
                dialog_leader_show();
                break;

            case 'm':
                dialog_magic_show();
                break;

#if !PIXEL_PRECISE
            case 'h':
                gui_help_show();
                break;
#endif

            case 'o':
#ifndef DEMO
                dialog_options_show();
#endif
                break;

            case 'q':
                gui_confirm_scroll("Quit Game");
                dialog_mode = DIALOG_OPTIONS;
                dialog_confirm = 1;
                break;

            case 's':
                dialog_skill_show();
                break;

            case 't':
                dialog_talk_main_show();
                break;

            case 'u':
                dialog_use_main_show();
                break;

            case 'g':
                dialog_get_show();
                gui_nothing("There is nothing here to take.");
                break;

            case 'v':
                dialog_view_show();
                break;

            case 'j':
                dialog_journal_show();
                break;

            case 'i':
                /* the leader's sheet (party bar) */
                if (gui_party_bar || parchment_enabled)
                    gui_sheet_show();
                break;

            case KEY_TAB:
                dialog_map_show();
                break;

#ifndef DEMO
            case KEY_QUICKSAVE:
                gui_quicksave();
                break;

            case KEY_QUICKLOAD:
                gui_quickload();
                break;
#endif

#ifdef WIZARD_MODE
            case 'w':
                if (lotr_key_ctrl())
                    dialog_print_active_spot();
                else
                    dialog_talk_show(-1, -1);
                break;
#endif

            default:
                break;
        }
    } else {

        if (lotr_key_esc()) {
            if (defeat_loading)
                exit(0);
            if (dialog_mode == DIALOG_DIED) {
                lotr_reset_keyboard();
                gui_defeat_load();
                return 1;
            }
#ifdef DEMO
            exit(0);
#endif
            lotr_reset_keyboard();
            if (gui_talk_escape())
                return dialog_mode;
            /* a question wants its Y or N: closed without one, the script went
               on with whatever it had tested last (at Elrond's council: No,
               and the game was over) */
            if (dialog_mode == DIALOG_MESSAGE_YN)
                return dialog_mode;
            if (dialog_mode == DIALOG_PARAGRAPH && gui_paragraph_isquestion) {
                dialog_paragraph_key(KEY_ENTER);        /* its next page */
                return dialog_mode;
            }
            if (dialog_mode == MAIN_MENU)
                fight_ui_back();        /* the list of spells and so on */
            quit_menu();
        }

        switch (dialog_mode) {
            case MAIN_MENU:
                main_menu_key(key);
                break;

            case DIALOG_OPTIONS:
                dialog_options_key(key);
                break;

            case DIALOG_SAVE:
            case DIALOG_LOAD:
                dialog_saveload_key(key);
                break;

            case DIALOG_SETTINGS:
                dialog_settings_key(key);
                break;

            case DIALOG_JOURNAL:
                dialog_journal_key(key);
                break;

            case DIALOG_MAP:
                dialog_map_key(key);
                break;

            case DIALOG_MESSAGE:
            case DIALOG_BOOK:
            case DIALOG_DIED:
                dialog_message_key(key);
                break;

            case DIALOG_PARAGRAPH:
                dialog_paragraph_key(key);
                break;

            case DIALOG_SPOT_PRINT:
                dialog_print_active_spot_key(key);
                break;

            case DIALOG_MESSAGE_YN:
                dialog_message_yn_key(key);
                break;

            case DIALOG_VIEW:
                dialog_view_key(key);
                break;

            case DIALOG_SKILL:
            case DIALOG_MAGIC:
            case DIALOG_CAST_WHO:
            case DIALOG_USE_MAIN:
            case DIALOG_DISCARD:
            case DIALOG_USE:
            case DIALOG_GET:
            case DIALOG_TRADE_TO:
            case DIALOG_TRADE:
            case DIALOG_TALK_MAIN:
            case DIALOG_TALK_WHO:
            case DIALOG_TALK_CHOICE:
            case DIALOG_HERE:
            case DIALOG_RECRUIT:
            case DIALOG_DISMISS:
            case DIALOG_LEADER:
            case DIALOG_CHOOSE:
            case DIALOG_ATTACK:
                dialog_list_key(key);
                break;

            case DIALOG_DISCARD_CONFIRM:
                dialog_discard_confirm_key(key);
                break;

            case DIALOG_DISMISS_CONFIRM:
                dialog_dismiss_confirm_key(key);
                break;

            case DIALOG_TRADE_CONFIRM:
                dialog_trade_confirm_key(key);
                break;

            case DIALOG_LEAVE_CONFIRM:
                if (key == 'y')
                    quit_menu();
                else if (key == 'n' || key == 'x')
                    dialog_trade_to_show();
                break;

            case DIALOG_TALK:
                dialog_talk_key(key);
                break;

            case DIALOG_SHEET:
            case DIALOG_SHEET_ITEM:
            case DIALOG_SHEET_GIVE:
                gui_sheet_key(key);
                break;

            case DIALOG_QUESTION:
                dialog_question_key(key);
                break;

            default:
                break;
        }

    }

    return dialog_mode;

}


/*
  returns nonzero if a dialog is active (game paused)
*/

int
gui_mode(void)
{
    return dialog_mode;
}




/*
  returns choosed character
*/

Character *
gui_choosed(void)
{
    if (dialog_mode)
        return choosed_character;

    return game_get_leader();
}




/*
  should we show spots?
*/

int
gui_if_show_spots(void)
{
    return gui_show_spots;
}


/*
  set choose character
*/

void
gui_set_choosed(Character *choosed)
{
    choosed_character = choosed;
    main_menu_show();
}


/*
  get gui font
*/

Pixmap **
gui_get_font(void)
{
    return gui_font;
}




/* a hand for the Ring: ponies only if nobody else is left */
static int
gui_ring_room(const Character *c)
{
    return c->items_num < 10 && character_carries(c) == 10;
}

/*
  the Ring of somebody dead that was given to nobody (the list was closed, or
  all have their hands full) goes to the leader, else to the first who lives;
  with no room they leave something they do not wear. Else a slip of the
  finger would end the quest. 0 if nobody is left.
*/
static int
gui_pass_ring(Character *from)
{
    Character *party[LOTR_PARTY_SIZE], *to = NULL;
    char message[128];
    const char *left = NULL;
    int i, ring, size;

    for (ring = 0; ring < from->items_num; ++ring)
        if (object_is_ring(from->items[ring]))
            break;
    if (ring == from->items_num)
        return 0;

    size = game_get_party_characters(party);
    /* with room for it, the leader first; else anybody alive */
    for (i = 0; i < size; ++i) {
        Character *c = party[i];

        if (c == from || c->life <= 0)
            continue;
        if (to == NULL || (!gui_ring_room(to) && gui_ring_room(c))
            || (c == game_get_leader()
                && (gui_ring_room(c) || !gui_ring_room(to))))
            to = c;
    }
    if (to == NULL)
        return 0;

    i = character_make_room(to);
    if (i >= 0) {
        left = object_name(i);
        game_check_light();
    }
    character_add_item(to, from->items[ring]);
    character_discard_item(from, ring);
    from->ring_mode = 0;

    if (left != NULL)
        snprintf(message, sizeof(message),
                 "%s leaves the %s behind and takes the Ring.", to->name,
                 left);
    else
        snprintf(message, sizeof(message), "%s takes the Ring.", to->name);
    gui_message(message, 1);
    gui_dialog_wait(DIALOG_MESSAGE);
    return 1;
}


/*
  The list of what somebody dead carried was closed with things still on it
  that others have room for: they would be gone, a key the story needs as
  well. Asks first; 0 if there is nothing to ask. (The Ring: gui_pass_ring().)
*/
static int
gui_leave_ask(Character *from)
{
    Character *party[LOTR_PARTY_SIZE];
    char text[256] = "Leave behind: ";
    int i, n = 0, all = 0, room = 0, size = game_get_party_characters(party);

    if (!parchment_enabled)
        return 0;               /* as in 1990 */
    for (i = 0; i < size; ++i)
        if (party[i] != from && party[i]->life > 0
            && party[i]->items_num < character_carries(party[i]))
            room = 1;
    for (i = 0; i < from->items_num; ++i)
        all += !object_is_ring(from->items[i]);
    if (!room || !all)
        return 0;

    for (i = 0; i < from->items_num && n < 5; ++i)
        if (!object_is_ring(from->items[i]))
            snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s%s",
                     n++ ? ", " : "", object_name(from->items[i]));
    if (all > n)
        snprintf(text + strlen(text), sizeof(text) - strlen(text),
                 " and %d more", all - n);
    snprintf(text + strlen(text), sizeof(text) - strlen(text), "? (Y/N)");
    choosed_character = from;   /* "< >" may have turned to somebody else */
    gui_message(text, 1);
    dialog_mode = DIALOG_LEAVE_CONFIRM;
    return 1;
}


/*
  player is dead dialog
*/

void
gui_player_dead(Character *who, int show_message)
{

    char message[1024];
    Character *tmpchar;
    int asked = 0;


    if (show_message) {
        snprintf(message, sizeof(message), "%s is dead.", who->name);
        gui_message(message, 1);

        gui_dialog_wait(DIALOG_MESSAGE);
    }

    tmpchar = choosed_character;
    who->life = 0;
    choosed_character = who;

    dialog_trade_to_show();
    do {
        while (dialog_mode == DIALOG_TRADE_TO || dialog_mode == DIALOG_TRADE
               || dialog_mode == DIALOG_LEAVE_CONFIRM) {
            lotr_poll_events();
            gui_frame();
            map_animate_frame();
            graphics_update_screen();
            lotr_timer(50);
        }
        /* asked once: closing the list again is an answer too */
    } while (!asked++ && gui_leave_ask(who));

    if (who->ring_mode && !gui_pass_ring(who)) {
        /* Ringbearer is dead but nobody carries the ring further */
        gui_died_show
            ("The ringbearer is dead and nobody is willing to take the Burden.",
             TRUE);
        return;
    }

    choosed_character = tmpchar;
    quit_menu();

}




/*
  proceed all gui frames
*/
void
gui_proceed_frames(void)
{
    while (gui_frame()) {
        map_animate_frame();
        graphics_update_screen();
        lotr_timer(FRAME_TIME);
        lotr_poll_events();
    }
}



#ifdef TTT

/* write a text */
void
gui_draw_text(char *text, int x, int y)
{
    int i;
    for (i = 0; text[i]; ++i)
        if (gui_font[(Uint8)text[i]])
            pixmap_draw(gui_font[(Uint8)text[i]],
                        x + SCROLL_ELEMENT_SIZE * i, y);
}


/*
  dialog when starting TTT
*/

int
gui_ttt_start_dialog(void)
{
    int key;
    int i;
    int c;
    int mode = 0;
    int savegames[10];
    int numsaves = 0;
    char buf[20];
    FILE *testfile;
    int y;

    graphics_set_background("ongame");

    /* set alpha for font */
    c = gui_font[(Uint8)' ']->data[0];
    for (i = 0; i < 0x100; ++i)
        if (gui_font[i])
            pixmap_set_alpha(gui_font[i], c);

    gui_draw_text("Old or", 30, 45);
    gui_draw_text("New Game (O/N)", 30, 45 + 8);
    graphics_update_screen();

    for (i = 0; i < 10; ++i)
        savegames[i] = 0;
    numsaves = 0;

    while (!lotr_key_esc()) {
        key = lotr_get_key();
        if (mode == 0) {
            if (key == 'n') {
                for (i = 0; i < 10; ++i) {
                    snprintf(buf, sizeof(buf), "savegame.%d", i);
                    testfile = fopen(lotr_homedir_filename(buf), "rb");
                    if (testfile != NULL) {
                        numsaves++;
                        savegames[i] = 1;
                        fclose(testfile);
                    }
                }

                if (numsaves == 0) {
                    return 0;
                } else {
                    mode = 1;
                    y = 68;
                    gui_draw_text("Convert from", 40, y);
                    y += 8;
                    gui_draw_text("which game?", 44, y);
                    y += 2;
                    for (i = 0; i < 10; ++i)
                        if (savegames[i]) {
                            snprintf(buf, sizeof(buf), "%d.Game %d", i, i);
                            y += 8;
                            gui_draw_text(buf, 52, y);
                        }
                    y += 8;
                    gui_draw_text("x.None", 52, y);
                    graphics_update_screen();
                }
            }
            if (key == 'o') {
                for (i = 0; i < 10; ++i) {
                    snprintf(buf, sizeof(buf), "savegame2.%d", i);
                    testfile = fopen(lotr_homedir_filename(buf), "rb");
                    if (testfile != NULL) {
                        numsaves++;
                        savegames[i] = 1;
                        fclose(testfile);
                    }
                }

                if (numsaves > 0) {
                    mode = 2;
                    y = 68;
                    gui_draw_text("Which Game?", 44, y);
                    for (i = 0; i < 10; ++i)
                        if (savegames[i]) {
                            snprintf(buf, sizeof(buf), "%d.Game %d", i, i);
                            y += 8;
                            gui_draw_text(buf, 52, y);
                        }
                    graphics_update_screen();
                }
            }
        }

        if (mode == 1) {
            if (key == 'x')
                return 0;
            if (key >= '0' && key <= '9')
                if (savegames[key - '0']) {
                    game_convert(key - '0');
                    return 0;
                }
        }

        if (mode == 2) {
            if (key >= '0' && key <= '9')
                if (savegames[key - '0'])
                    return key - '0';
        }
        lotr_poll_events();
        lotr_timer(50);
    }

    /* unset font alpha */
    for (i = 0; i < 0x100; ++i)
        if (gui_font[i])
            gui_font[i]->hasalpha = 0;

    lotr_reset_keyboard();
    return 0;

}


#endif
