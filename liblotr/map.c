/****************************************************************************

    map.c
    handling the game map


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
#include "character.h"
#include "combat.h"
#include "fightui.h"
#include "game.h"
#include "map.h"
#include "spot.h"
#include "gui.h"
#include "graphics.h"
#include "utils.h"
#include "drawlist.h"
#include "lotr_sdl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libxml/parser.h>




#define TILESIZE      MAP_TILESIZE
#define BASICTILENUM  MAP_BASICTILE_NUM
#define TILENUM       MAP_TILE_NUM
#define LARGETILENUM  MAP_LARGETILE_NUM

/* tile set loaded by map_set_tiles(), see map_get_tileset_id() */
static int map_tileset_id = -1;

/* map id */
int map_id = 0;
int building_id = -1;

/* map frame */
int map_frame;

/* animation frame */
int map_anim_frame;

/* map fade in % */
int map_fade;

/* palette rotations of map_animate_frame() since the map palette was set */
static int map_cycle_step = 0;

/* map dimensions */
int map_width, map_height;

/* map center */
int map_last_x, map_last_y;

/* climb mode */
int map_climb_mode = 0;


/* buildings in TTT */
#ifdef TTT
#include "building_enters.h"

#define BUILDINGS_NUM 104

int buildings[BUILDINGS_NUM][4];

#endif

/* map tiles */
Pixmap *basictiles[BASICTILENUM];
int tiles[TILENUM][4][4];
int largetiles[LARGETILENUM][4][4];

int tileterrain[TILENUM];


/* map palette */
Palette *map_palette;


/* map mode (normal, dark, fog) */
int map_mode;
int map_mode_param;
int map_light_mode;             /* 0 not lighted, 1 torch, 2 illuminated */

/* the map description */
int map_desc[MAP_WIDTH][MAP_HEIGHT];

/* the building description */
int building_desc[BUILDING_WIDTH][BUILDING_HEIGHT];


/* characters */
#define MAX_CHARACTERS 256

#define MAP_CHAR_X   0
#define MAP_CHAR_Y   1
#define MAP_CHAR_DIR 2
#define MAP_CHAR_ID  3
int map_characters_num;
#define MAP_AHEAD 320           /* map pixels round the window: 4 s to walk */

int map_characters[MAX_CHARACTERS][4];

/* where each was put on the map (a fight moves them) */
static int map_places[MAX_CHARACTERS][2];

/* foes the party ran from: they do not hold anybody up (only a script can
   start a fight, so they could close a passage for good), and those a script
   made are gone once out of sight */
#define FLED_STAYS 1
#define FLED_PASSING 2
static Uint8 map_fled[MAX_CHARACTERS];


#define MAX_DISPLAYED_CHARACTERS MAX_CHARACTERS
int map_num_disp_char;
int map_displayed_characters[MAX_DISPLAYED_CHARACTERS * 5];
/* box each of them was drawn in (relative to the map window): x, y, w, h */
static int map_displayed_boxes[MAX_DISPLAYED_CHARACTERS * 4];


/* map command spots */
int map_num_spots;
CommandSpot *map_spots[MAX_COMMAND_SPOTS];
#ifdef EXTENDED
int map_num_pythonspots;
CommandSpot *map_pythonspots[MAX_PYTHON_SPOTS];
#endif

/* map registers */
Uint8 map_registers[16];
Uint8 map_objects[128 - 16];

/* screen position of the map area at the last map_display(), for clicks */
static int map_view_left = 0, map_view_top = 0;

/* explored large tiles of every map, one bit each, kept in save games */
static Uint8 map_explored[MAP_EXPLORED_MAPS][MAP_EXPLORED_SIZE];

/* the map's characters the party has seen; fresh: a map just loaded, those
   standing where it is explored count */
static Uint8 map_seen[MAX_CHARACTERS];
static int map_seen_fresh = 1;

/* average colour of each tile for the overview map; valid until the
   tiles change */
static int tile_rgb[TILENUM][3];
static int tile_rgb_valid = 0;


#define DAY_FADE 100
#if PIXELPRECISE
#define NIGHT_FADE 50
#else
#define NIGHT_FADE 40
#endif
#define MAP_FADE_STEP 2



/*
  init map
*/

void
map_init(void)
{

#ifdef TTT
    Archive *archive;
    int i, j;

    archive = archive_ndx_open("building");

    if (archive->size != BUILDINGS_NUM) {
        fprintf(stderr, "lotr: expecting %d buildings (%d found)\n",
                BUILDINGS_NUM, archive->size);
        exit(1);
    }

    for (i = 0, j = 0; i < BUILDINGS_NUM; ++i)
        if (archive_data_size(archive, i)) {
            buildings[i][0] = j;
            buildings[i][1] = building_enters[j][0];
            buildings[i][2] = building_enters[j][1];
            buildings[i][3] = building_enters[j][2];
            ++j;
        } else {
            buildings[i][0] = -1;
        }

    archive_close(archive);

    building_id = -1;

#endif

    bzero(basictiles, sizeof(basictiles));
    bzero(tiles, sizeof(tiles));
    bzero(largetiles, sizeof(largetiles));
    bzero(tileterrain, sizeof(tileterrain));
    map_palette = 0;
    map_characters_num = 0;
    map_seen_fresh = 1;
    map_num_spots = 0;
#ifdef EXTENDED
    map_num_pythonspots = 0;
#endif
    map_frame = 0;
    map_anim_frame = 0;

}




/*
  load map
*/

void
map_load(Uint8 *data)
{
    int i;
    for (i = 0; i < map_num_spots; ++i)
        map_spots[i]->flag = data[i];

    memcpy(map_registers, data + 0x80, 16);
    memcpy(map_objects, data + 0x80 + 16, 128 - 16);

}

/*
  save map
*/

void
map_save(Uint8 *data)
{
    int i;
    for (i = 0; i < map_num_spots; ++i)
        data[i] = map_spots[i]->flag;

    for (; i < 0x80; ++i)
        data[i] = 0xff;

    memcpy(data + 0x80, map_registers, 16);
    memcpy(data + 0x80 + 16, map_objects, 128 - 16);

}



/*
  close map
*/

void
map_close(void)
{
    int i;

    for (i = 0; i < BASICTILENUM; ++i)
        if (basictiles[i])
            pixmap_free(basictiles[i]);

    if (map_palette)
        free(map_palette);

    for (i = 0; i < map_num_spots; ++i)
        spot_free(map_spots[i]);
#ifdef EXTENDED
    for (i = 0; i < map_num_pythonspots; ++i)
        spot_free(map_pythonspots[i]);
#endif
    map_num_spots = 0;

}





/*
  save map mode
*/

void
map_save_mode(xmlNodePtr node)
{
#ifdef TTT
    lotr_save_prop_int(node, "building", building_id);
#endif
    lotr_save_prop_int(node, "frame", map_frame);
    lotr_save_prop_int(node, "mode", map_mode);
    lotr_save_prop_int(node, "mode_param", map_mode_param);
    lotr_save_prop_int(node, "light_mode", map_light_mode);
}


/*
  load map mode
*/

void
map_load_mode(xmlNodePtr node)
{
#ifdef TTT
    int building;
    building = lotr_load_prop_int_default(node, "building", -1);
    if (building == -1)
        map_exit_building();
    else
        map_enter_building(building);
#endif
    map_set_frame(lotr_load_prop_int(node, "frame"));
    map_mode = lotr_load_prop_int(node, "mode");
    map_mode_param = lotr_load_prop_int(node, "mode_param");
    map_light_mode = lotr_load_prop_int(node, "light_mode");
}




/*
  set map fade
*/


void
map_set_fade(int fade)
{
    if (fade < NIGHT_FADE)
        fade = NIGHT_FADE;
    if (fade > DAY_FADE)
        fade = DAY_FADE;
    map_fade = fade;

    graphics_fade_palette(map_fade, 0x00, 0x40); // TODO faces in the water
    drawlist_set_palette_state(map_fade, map_cycle_step);
}




/*
  set map graphics
*/

void
map_set_tiles(Archive *archive, int basictileindex,
              int tileindex, int largetileindex, int tiletypeindex)
{
    Uint8 *data;
    int size;
    int i, k, l;

    tile_rgb_valid = 0;
    drawlist_invalidate();

    data = decompress_ndxarchive(archive, basictileindex, &size);
    if (size != BASICTILENUM * TILESIZE * TILESIZE) {
        fprintf(stderr, "lotr: basic tiles data corrupted\n");
        exit(1);
    }


    for (i = 0; i < BASICTILENUM; ++i) {
        if (!basictiles[i])
            basictiles[i] = pixmap_new(TILESIZE, TILESIZE);
        memcpy(basictiles[i]->data, data + i * TILESIZE * TILESIZE,
               TILESIZE * TILESIZE);
    }

    free(data);


    data = decompress_ndxarchive(archive, tileindex, &size);
    if (size != TILENUM * 2 * 16) {
        fprintf(stderr, "lotr: tiles data corrupted\n");
        exit(1);
    }

    for (i = 0; i < TILENUM; ++i)
        for (l = 0; l < 4; ++l)
            for (k = 0; k < 4; ++k)
                tiles[i][k][l] =
                    data[(i * 16 + l * 4 + k) * 2] +
                    0x100 * data[(i * 16 + l * 4 + k) * 2 + 1];


    free(data);

    data = decompress_ndxarchive(archive, largetileindex, &size);
    if (size != LARGETILENUM * 2 * 16) {
        fprintf(stderr, "lotr: large tiles data corrupted\n");
        exit(1);
    }

    for (i = 0; i < LARGETILENUM; ++i)
        for (l = 0; l < 4; ++l)
            for (k = 0; k < 4; ++k)
                largetiles[i][k][l] =
                    data[(i * 16 + l * 4 + k) * 2] +
                    0x100 * data[(i * 16 + l * 4 + k) * 2 + 1];

    free(data);

    data = decompress_ndxarchive(archive, tiletypeindex, &size);
    if (size != BASICTILENUM) {
        fprintf(stderr, "lotr: tile terrain data corrupted\n");
        exit(1);
    }

    for (i = 0; i < BASICTILENUM; ++i) {
        tileterrain[i] = data[i];
        if (tileterrain[i] < 0 || tileterrain[i] > 15 ||
            (tileterrain[i] > 8 && tileterrain[i] < 10)) {
            fprintf(stderr, "lotr: terrain type %d unknown\n",
                    tileterrain[i]);
#ifndef TTT
            exit(1);
#endif
        }
    }

    free(data);

}





/* set map palette */

void
map_set_palette_resource(Archive *archive, int paletteindex)
{

    int size;

    if (map_palette)
        free(map_palette);

    map_palette =
        (Palette *)decompress_ndxarchive(archive, paletteindex, &size);

    if (size != sizeof(Palette)) {
        fprintf(stderr, "lotr: map palette data corrupted\n");
        exit(1);
    }

    map_set_palette();

}



/*
  set the map palette
*/

void
map_set_palette(void)
{
    /* 0x00 -- 0x40 are tile colors */
    graphics_set_palette(map_palette, 0x00, 0x40);
    map_cycle_step = 0;

    if (map_id % 2 == 0 && map_is_night())
        map_set_fade(NIGHT_FADE);
    else
        map_set_fade(DAY_FADE);
}




/*
  set map description
*/

void
map_set_map(Archive *archive, int id, int mapindex)
{
    Uint8 *data;
    int size;
    int k, l;

    map_id = id;
    drawlist_invalidate();
#ifdef TTT
    if (building_id != -1)
        map_exit_building();
#endif

    data = decompress_ndxarchive(archive, mapindex, &size);
    if (size != MAP_WIDTH * MAP_HEIGHT * 2) {
        fprintf(stderr, "lotr: map data corrupted size=%d\n", size);
        exit(1);
    }

    for (l = 0; l < MAP_HEIGHT; ++l)
        for (k = 0; k < MAP_WIDTH; ++k)
            map_desc[k][l] =
                data[(l * MAP_WIDTH + k) * 2] +
                0x100 * data[(l * MAP_WIDTH + k) * 2 + 1];

    free(data);

    map_num_disp_char = 0;

    map_mode = MAP_NORMAL;
    map_climb_mode = 0;
    map_light_mode = 0;
}




#ifdef TTT

Palette *building_tmp_pal;

/*
  enter building in TTT
*/

void
map_enter_building(int id)
{

    Archive *building_archive;
    Archive *building_pal;
    Uint8 *data;
    int size;
    int k, l;

    if (id == building_id)
        return;
    if (building_id != -1)
        map_exit_building();
    if (buildings[id][0] == -1)
        return;

    building_archive = archive_ndx_open("building");

    /* load the right map for a given building */
    if (buildings[id][1] != map_id)
        game_leader_teleport(1, 0, 0, 0xff, buildings[id][1]);

    building_pal = archive_ndx_open("buildpal");

    building_tmp_pal = map_palette;
    map_palette = NULL;
    map_set_palette_resource(building_pal, id);



    data = decompress_ndxarchive(building_archive, id, &size);
    if (size != BUILDING_WIDTH * BUILDING_HEIGHT * 2) {
        fprintf(stderr, "lotr: building data corrupted size=%d\n", size);
        exit(1);
    }

    for (l = 0; l < BUILDING_HEIGHT; ++l)
        for (k = 0; k < BUILDING_WIDTH; ++k)
            building_desc[k][l] =
                data[(l * BUILDING_WIDTH + k) * 2] +
                0x100 * data[(l * BUILDING_WIDTH + k) * 2 + 1];

    free(data);


    archive_close(building_archive);
    archive_close(building_pal);

    building_id = id;

    map_characters_num = 0;
    character_fill_map(map_id, buildings[id][0]);

}


/*
  exit building int TTT
*/

void
map_exit_building()
{
    if (building_id == -1)
        return;
    free(map_palette);
    map_palette = building_tmp_pal;
    map_set_palette();
    building_id = -1;
}



/*
  get building id
*/

int
map_get_building(int map, int x, int y)
{
    int i;
    int result = -1;
    int d = 1000;
    int dxx, dyy;

    for (i = 0; i < 13; ++i)
        if (buildings[map * 13 / 2 + i][0] != -1) {
            dxx = abs(x - buildings[map * 13 / 2 + i][2]);
            dyy = abs(y - buildings[map * 13 / 2 + i][3]);
            if (dxx < 0x20 && dyy < 0x20 && dxx + dyy < d) {
                d = dxx + dyy;
                result = map * 13 / 2 + i;
            }
        }

    return result;

}



/*
  building enter coordinates
*/

void
map_building_enter_coords(int id, int *x, int *y)
{
    *x = buildings[id][2];
    *y = buildings[id][3];
}

#endif



/*
  set map command spots
*/

void
map_set_spots(Archive *archive, int index)
{
    int i;
    int size;
    Uint8 *data;

    for (i = 0; i < map_num_spots; ++i)
        spot_free(map_spots[i]);
    map_num_spots = 0;

    data = decompress_ndxarchive(archive, index, &size);

    if (size < 0x100) {
        fprintf(stderr, "lotr: corrupted game description data\n");
        exit(1);
    }

    spot_parse(data, size, map_spots, &map_num_spots);

    memcpy(map_registers, data + 0x80, 0x10);
    memcpy(map_objects, data + 0x90, 0x70);

    free(data);

}




/*
  explored parts of the maps
*/

void
map_explored_clear(void)
{
    map_seen_fresh = 1;
    memset(map_explored, 0, sizeof(map_explored));
}


Uint8 *
map_explored_data(int map)
{
    if (map < 0 || map >= MAP_EXPLORED_MAPS)
        return NULL;
    return map_explored[map];
}


int
map_is_explored(int map, int x, int y)
{
    int bit = y * MAP_WIDTH + x;

    if (map < 0 || map >= MAP_EXPLORED_MAPS || x < 0 || y < 0
        || x >= MAP_WIDTH || y >= MAP_HEIGHT)
        return 0;
    return (map_explored[map][bit / 8] >> (bit % 8)) & 1;
}


/* marks large tiles [startx, endx) x [starty, endy) of this map */
static void
map_explore(int startx, int starty, int endx, int endy)
{
    int x, y, bit;

    if (map_id < 0 || map_id >= MAP_EXPLORED_MAPS)
        return;
    for (y = starty < 0 ? 0 : starty; y < endy && y < MAP_HEIGHT; ++y)
        for (x = startx < 0 ? 0 : startx; x < endx && x < MAP_WIDTH; ++x) {
            bit = y * MAP_WIDTH + x;
            map_explored[map_id][bit / 8] |= 1 << (bit % 8);
        }
}


/*
  map pixel under screen pixel sx, sy as last displayed; 0 if it is not
  over the map
*/

int
map_screen_to_map(int sx, int sy, int *mx, int *my)
{
    if (sx < map_view_left || sy < map_view_top
        || sx >= map_view_left + map_width || sy >= map_view_top + map_height)
        return 0;
    *mx = map_last_x - (map_width + 1) / 2 + (sx - map_view_left);
    *my = map_last_y - (map_height + 1) / 2 + (sy - map_view_top);
    return 1;
}


/*
  mouse: who was drawn under screen pixel sx, sy. Sprites are tried from
  the front; a party member's own box hides those behind it, someone to
  talk to also answers a click up to MAP_CLICK_SLACK pixels off.
*/

#define MAP_CLICK_SLACK 2

int
map_character_at(int sx, int sy)
{
    return map_character_slot_at(sx, sy, NULL);
}


/* the same, and which of the map's characters it is: one character (a
   "Hobbit") can stand in several places at once */
int
map_character_slot_at(int sx, int sy, int *slot)
{
    int mx, my, x, y, i, id, slack;
    const int *box;
    Character *character;

    if (combat_get_mode() || !map_screen_to_map(sx, sy, &mx, &my))
        return -1;
    x = sx - map_view_left;
    y = sy - map_view_top;

    /* exact boxes first, then with the slack, front-most first */
    for (slack = 0; slack <= MAP_CLICK_SLACK; slack += MAP_CLICK_SLACK)
        for (i = map_num_disp_char - 1; i >= 0; --i) {
            box = map_displayed_boxes + 4 * i;
            id = map_displayed_characters[5 * i + 2];
            if (box[2] <= 0 || !character_exists(id))
                continue;
            character = character_get(id);
            if (character->ring_mode == 2 || character->shape_id == 0xff)
                continue;       /* not shown (a horse may be) */
            if (game_is_walking_off(id))
                continue;       /* they will not be stopped */
            if (x < box[0] - slack || x >= box[0] + box[2] + slack
                || y < box[1] - slack || y >= box[1] + box[3] + slack)
                continue;
            if (game_in_party(character)) {
                if (!slack)
                    return -1;  /* clicked on the party: walk */
                continue;
            }
            if (slot != NULL)
                *slot = map_displayed_characters[5 * i + 4];
            return id;
        }

    return -1;
}


/*
  mouse hover: who is drawn under screen pixel sx, sy, party members
  included; the same slack as map_character_at() for anyone else, so the
  one named is the one a click talks to. box gets the sprite's box in
  screen pixels.
*/

int
map_character_hover(int sx, int sy, int *box_out)
{
    int mx, my, x, y, i, id, slack;
    const int *box;
    Character *character;

    if ((combat_get_mode() && !fight_ui_on())
        || !map_screen_to_map(sx, sy, &mx, &my))
        return -1;
    x = sx - map_view_left;
    y = sy - map_view_top;

    for (slack = 0; slack <= MAP_CLICK_SLACK; slack += MAP_CLICK_SLACK)
        for (i = map_num_disp_char - 1; i >= 0; --i) {
            box = map_displayed_boxes + 4 * i;
            id = map_displayed_characters[5 * i + 2];
            if (box[2] <= 0 || !character_exists(id))
                continue;
            character = character_get(id);
            if (character->ring_mode == 2 || character->shape_id == 0xff
                || game_is_walking_off(id))
                continue;
            if (x < box[0] - slack || x >= box[0] + box[2] + slack
                || y < box[1] - slack || y >= box[1] + box[3] + slack)
                continue;
            /* in a fight only foes are clicked, also behind the party */
            if ((slack || combat_get_mode()) && game_in_party(character))
                continue;
            box_out[0] = box[0] + map_view_left;
            box_out[1] = box[1] + map_view_top;
            box_out[2] = box[2];
            box_out[3] = box[3];
            return id;
        }

    return -1;
}


int
map_character_box(int id, int *box)
{
    int i;

    for (i = map_num_disp_char - 1; i >= 0; --i)
        if (map_displayed_characters[5 * i + 2] == id) {
            if (map_displayed_boxes[4 * i + 2] <= 0)
                return 0;
            memcpy(box, map_displayed_boxes + 4 * i, 4 * sizeof(int));
            box[0] += map_view_left;
            box[1] += map_view_top;
            return 1;
        }
    return 0;
}


/* the map window as last displayed, in screen pixels */
void
map_view_area(int *x, int *y, int *w, int *h)
{
    *x = map_view_left;
    *y = map_view_top;
    *w = map_width;
    *h = map_height;
}


int
map_character_position(int id, int *x, int *y)
{
    Character *character;

    if (id <= 0 || !character_exists(id))
        return 0;
    character = character_get(id);
    if (character->map_id < 0 || character->map_id >= map_characters_num
        || map_characters[character->map_id][MAP_CHAR_ID] != id)
        return 0;
    *x = map_characters[character->map_id][MAP_CHAR_X];
    *y = map_characters[character->map_id][MAP_CHAR_Y];
    return 1;
}


int
map_slot_position(int slot, int id, int *x, int *y)
{
    if (id <= 0 || slot < 0 || slot >= map_characters_num
        || map_characters[slot][MAP_CHAR_ID] != id)
        return 0;
    *x = map_characters[slot][MAP_CHAR_X];
    *y = map_characters[slot][MAP_CHAR_Y];
    return 1;
}


int
map_people(int (*out)[3], int max)
{
    /* nobody to talk to, by their portraits: 255 raft and swan ship, then
       Balrog, wight, Nazgul, orcs, sorcerer, spider, trolls, tentacles,
       Witch-king */
    static const Uint8 foes[] = { 255, 1, 2, 4, 16, 20, 22, 24, 25, 27 };
    int i, k, n = 0, id;
    const Character *c;

    for (i = 0; i < map_characters_num && n < max; ++i) {
        id = map_characters[i][MAP_CHAR_ID];
        if (id <= 0 || id >= 0x100 || !map_seen[i] || !character_exists(id))
            continue;
        c = character_get(id);
        for (k = 0; k < (int) sizeof(foes) && (c->portrait & 0xff) != foes[k];
             ++k)
            ;
        /* 0x82 a door, 0x8c a statue; wolves share the dogs' portrait */
        if (k < (int) sizeof(foes) || id == 0x82 || id == 0x8c || id == 0x91
            || id == 0x9b || c->shape_id == 0xff
            || game_in_party((Character *) c))
            continue;
        out[n][0] = map_characters[i][MAP_CHAR_X] * 2 + 12;
        out[n][1] = map_characters[i][MAP_CHAR_Y] * 2 + 12;
        out[n++][2] = id;
    }
    return n;
}


/* RGB (0-63) of map colour c, as in the map palette before any fading */
static const Uint8 *
map_color(int c)
{
    extern Uint8 main_palette[0x300];

    if (map_palette != NULL && c < 0x40)
        return map_palette->colors + 3 * c;
    return main_palette + 3 * c;
}


static void
map_compute_tile_rgb(void)
{
    int t, i, j, p;
    const Uint8 *rgb;
    const Uint8 *pix;

    for (t = 0; t < TILENUM; ++t) {
        tile_rgb[t][0] = tile_rgb[t][1] = tile_rgb[t][2] = 0;
        for (j = 0; j < 4; ++j)
            for (i = 0; i < 4; ++i) {
                pix = basictiles[tiles[t][i][j] % BASICTILENUM]->data;
                for (p = 0; p < TILESIZE * TILESIZE; ++p) {
                    rgb = map_color(pix[p]);
                    tile_rgb[t][0] += rgb[0];
                    tile_rgb[t][1] += rgb[1];
                    tile_rgb[t][2] += rgb[2];
                }
            }
        for (p = 0; p < 3; ++p)
            tile_rgb[t][p] /= 16 * TILESIZE * TILESIZE;
    }
    tile_rgb_valid = 1;
}


/* map colour (0x00-0x3f) closest to r, g, b */
static int
map_nearest_color(int r, int g, int b)
{
    int c, best = 0, bestd = 1 << 30, d;
    const Uint8 *rgb;

    for (c = 0; c < 0x40; ++c) {
        rgb = map_color(c);
        d = (rgb[0] - r) * (rgb[0] - r) * 3 + (rgb[1] - g) * (rgb[1] - g) * 4
            + (rgb[2] - b) * (rgb[2] - b) * 2;
        if (d < bestd) {
            bestd = d;
            best = c;
        }
    }
    return best;
}


/*
  the whole current map shrunk to w x h pixels of map colours: each pixel
  is the average of the tiles it covers; large tiles not yet explored are
  drawn in colour unexplored
*/

void
map_render_overview(Uint8 *out, int w, int h, int unexplored)
{
    int grid = MAP_WIDTH * 4;   /* tiles across the map */
    int ox, oy, tx, ty, tx0, tx1, ty0, ty1, n;
    int r, g, b, t;

    if (!tile_rgb_valid)
        map_compute_tile_rgb();

    for (oy = 0; oy < h; ++oy) {
        ty0 = oy * grid / h;
        ty1 = (oy + 1) * grid / h;
        if (ty1 <= ty0)
            ty1 = ty0 + 1;
        for (ox = 0; ox < w; ++ox) {
            tx0 = ox * grid / w;
            tx1 = (ox + 1) * grid / w;
            if (tx1 <= tx0)
                tx1 = tx0 + 1;

            if (!map_is_explored(map_id, (tx0 + tx1) / 2 / 4,
                                 (ty0 + ty1) / 2 / 4)) {
                out[oy * w + ox] = unexplored;
                continue;
            }

            r = g = b = n = 0;
            for (ty = ty0; ty < ty1; ++ty)
                for (tx = tx0; tx < tx1; ++tx) {
                    t = largetiles[map_desc[tx / 4][ty / 4] % LARGETILENUM]
                        [tx % 4][ty % 4] % TILENUM;
                    r += tile_rgb[t][0];
                    g += tile_rgb[t][1];
                    b += tile_rgb[t][2];
                    ++n;
                }
            out[oy * w + ox] = map_nearest_color(r / n, g / n, b / n);
        }
    }
}



/* the whole current map in true colours (0xffRRGGBB), size x size, each
   pixel the average of the map pixels it covers; size divides the map's
   pixels, at most one tile's 32 a pixel */
void
map_render_whole(Uint32 *out, int size)
{
    int side = MAP_WIDTH * 4;                   /* tiles across the map */
    int n = size / side, k = 4 * TILESIZE / n;  /* pixels of out a tile */
    Uint32 *small = lotr_malloc(TILENUM * n * n * sizeof(Uint32));
    int t, x, y, i, j;

    for (t = 0; t < TILENUM; ++t)
        for (y = 0; y < n; ++y)
            for (x = 0; x < n; ++x) {
                int sum[3] = { 0, 0, 0 };

                for (j = y * k; j < (y + 1) * k; ++j)
                    for (i = x * k; i < (x + 1) * k; ++i) {
                        const Uint8 *rgb =
                            map_color(basictiles[tiles[t][i / TILESIZE]
                                                 [j / TILESIZE]
                                                 % BASICTILENUM]->data
                                      [j % TILESIZE * TILESIZE
                                       + i % TILESIZE]);
                        sum[0] += rgb[0];
                        sum[1] += rgb[1];
                        sum[2] += rgb[2];
                    }
                small[(t * n + y) * n + x] = 0xff000000u
                    | (Uint32) (sum[0] * 4 / (k * k)) << 16
                    | (Uint32) (sum[1] * 4 / (k * k)) << 8
                    | (Uint32) (sum[2] * 4 / (k * k));
            }

    for (y = 0; y < size; ++y)
        for (x = 0; x < side; ++x) {
            t = largetiles[map_desc[x / 4][y / n / 4] % LARGETILENUM]
                [x % 4][y / n % 4] % TILENUM;
            memcpy(out + y * size + x * n, small + (t * n + y % n) * n,
                   n * sizeof(Uint32));
        }
    free(small);
}


/*
  draws tile
 */

/* map_x, map_y: the tile's place on the map in tiles, largetile the
   map cell's large tile (for the HD renderer's map-cell art); -1 none */
static inline void
map_draw_tile(int tile, int x, int y, int map_x, int map_y, int largetile)
{
    int i, j;

    drawlist_tile(tile, x, y, map_x, map_y, largetile);

    for (j = 0; j < 4; ++j)
        for (i = 0; i < 4; ++i)
            pixmap_draw(basictiles[tiles[tile][i][j]],
                        x + i * TILESIZE, y + j * TILESIZE);
}



/*
  draws large tile: the one of map cell cx, cy
 */

static inline void
map_draw_largetile(int cx, int cy, int x, int y)
{
    int i, j;
    int tilesize = 4 * TILESIZE;
    int desc = map_desc[cx][cy];
    int tile = desc;

    if (tile >= LARGETILENUM)
      tile = 0;

    for (j = 0; j < 4; ++j)
        for (i = 0; i < 4; ++i)
            map_draw_tile(largetiles[tile][i][j], x + i * tilesize,
                          y + j * tilesize, 4 * cx + i, 4 * cy + j, desc);
}





int
map_compar_char_pos(const void *a, const void *b)
{
    const int *aa = a;
    const int *bb = b;

    if (aa[1] < bb[1])
        return -1;
    if (aa[1] > bb[1])
        return 1;

    if (aa[0] < bb[0])
        return -1;
    if (aa[0] > bb[0])
        return 1;

    return 0;
}



/*
  draw command spot - map centered in x, y
 */

void
map_draw_spot(CommandSpot *spot, int x, int y, int color)
{
    int j;
    int sx, sy, sh, sw;
    int xx, yy;

    j = 5;
    while (j + 6 < spot->headersize) {
        sx = spot->data[j] + 0x100 * spot->data[j + 1];
        sy = spot->data[j + 2] + 0x100 * spot->data[j + 3];
        sw = spot->data[j + 4];
        sh = spot->data[j + 5];

#ifdef TTT
        if (spot->building != -1)
            sy += spot->floor * 32 * 4 * TILESIZE / 2;
#endif

        xx = 2 * sx - (x - (map_width + 1) / 2) + TILESIZE;
        yy = 2 * sy - (y - (map_height + 1) / 2) + TILESIZE;

        if (spot->flag)
            draw_rectangle(color, xx, yy, xx + sw * 2 + 1, yy + sh * 2 + 1);
        else
            draw_rectangle(0x42, xx, yy, xx + sw * 2 + 1, yy + sh * 2 + 1);

        draw_rectangle(0, xx + 1, yy + 1, xx + sw * 2, yy + sh * 2);
        j += 6;
    }

}


/*
  display map - center at x, y
*/



void
map_display_center(int *x, int *y)
{
    if (*x < (map_width + 1) / 2)
        *x = (map_width + 1) / 2;
    if (*y < (map_height + 1) / 2)
        *y = (map_height + 1) / 2;
#ifdef TTT
    if (building_id != -1 && *x > 32 * 4 * TILESIZE - (map_width + 1) / 2)
        *x = 32 * 4 * TILESIZE - (map_width + 1) / 2;
#endif
}


void
map_display(int x, int y)
{

    int largetilesize = 4 * 4 * TILESIZE;
    int startx, endx;
    int starty, endy;

    int i, j;
    int xx, yy;


    gui_set_map_area(&map_width, &map_height);
    {
        extern int window_x, window_y;
        map_view_left = window_x;
        map_view_top = window_y;
    }

    /* record what is drawn for the HD renderer */
    {
        DrawCycle cycles[DRAWLIST_MAX_CYCLES];

        drawlist_begin(map_tileset_id, map_id, map_mode, map_mode_param,
                       map_light_mode);
        drawlist_set_cycles(cycles, map_get_cycles(cycles));
    }


    if (combat_get_mode()) {
        /* the fight screen's map is higher than the one the fight began
           on: not past the map's edge */
        if (fight_ui_on())
            map_display_center(&map_last_x, &map_last_y);
        x = map_last_x;
        y = map_last_y;
    } else {
        map_display_center(&x, &y);
        map_last_x = x;
        map_last_y = y;
    }
    drawlist_set_view(x - (map_width + 1) / 2, y - (map_height + 1) / 2);

    /* calculate which tiles to draw */

#ifdef TTT
    if (building_id != -1)
        largetilesize = 4 * TILESIZE;
#endif

    startx = (x - (map_width + 1) / 2) / largetilesize;
    endx = (x + (map_width + 1) / 2) / largetilesize;
    endx += 1;

#ifndef TTT
    if (endx > MAP_WIDTH)
        endx = MAP_WIDTH;
#else
    if (building_id == -1 && endx > MAP_WIDTH)
        endx = MAP_WIDTH;
    if (building_id != -1 && endx > BUILDING_WIDTH)
        endx = BUILDING_WIDTH;
#endif

    starty = (y - (map_height + 1) / 2) / largetilesize;
    endy = (y + (map_height + 1) / 2) / largetilesize;
    endy += 1;


#ifndef TTT
    if (endy > MAP_HEIGHT)
        endy = MAP_HEIGHT;
#else
    if (building_id == -1 && endy > MAP_HEIGHT)
        endy = MAP_HEIGHT;
    if (building_id != -1 && endy > BUILDING_HEIGHT)
        endy = BUILDING_HEIGHT;
#endif


    if (map_seen_fresh && map_characters_num > 0) {
        for (i = 0; i < map_characters_num; ++i)
            map_seen[i] =
                map_is_explored(map_id, map_characters[i][MAP_CHAR_X] / 64,
                                map_characters[i][MAP_CHAR_Y] / 64);
        map_seen_fresh = 0;
    }

    /* everything on screen counts as explored */
#ifdef TTT
    if (building_id == -1)
#endif
        map_explore(startx, starty, endx, endy);

    /*
       draw map
     */

#ifdef TTT
    if (building_id == -1)
#endif
        if (map_mode == MAP_NORMAL || map_mode == MAP_LIGHTED)
            for (j = starty; j < endy; ++j)
                for (i = startx; i < endx; ++i)
                    map_draw_largetile(i, j,
                                       i * largetilesize - (x -
                                                            (map_width +
                                                             1) / 2),
                                       j * largetilesize - (y -
                                                            (map_height +
                                                             1) / 2));


#ifdef TTT
    if (building_id != -1
        && (map_mode == MAP_NORMAL || map_mode == MAP_LIGHTED))
        for (j = starty; j < endy; ++j)
            for (i = startx; i < endx; ++i)
                map_draw_tile(building_desc[i][j],
                              i * largetilesize - (x - (map_width + 1) / 2),
                              j * largetilesize - (y - (map_height + 1) / 2),
                              -1, -1, -1);
#endif


    if (map_mode == MAP_DARK)
        graphics_clear_screen();

    if (map_mode == MAP_FOG)
        graphics_set_screen(map_mode_param);

    drawlist_base();
    fight_ui_ground(x - (map_width + 1) / 2, y - (map_height + 1) / 2);

    /*
       draw spots
     */

    if (gui_if_show_spots()) {
        /* draw normal spots */
        for (i = 0; i < map_num_spots; ++i) {
            if (map_spots[i]->map == map_id) {
                CommandSpot *spot = map_spots[i];
#ifdef TTT
                if (spot->building != building_id)
                    continue;
#endif
                map_draw_spot(spot, x, y, 0x41);
            }
        }
        /* draw python spots */
#ifdef EXTENDED
        for (i = 0; i < map_num_pythonspots; ++i) {
            if (map_pythonspots[i]->map == map_id) {
                CommandSpot *spot = map_pythonspots[i];
#ifdef TTT
                if (spot->building != building_id)
                    continue;
#endif
                map_draw_spot(spot, x, y, 0x48);
            }
        }
#endif
    }



    /*
       draw characters
     */


    map_num_disp_char = 0;
    bzero(map_displayed_characters, sizeof(map_displayed_characters));
    for (i = 0; i < map_characters_num; ++i)
    {
        const int char_id = map_characters[i][MAP_CHAR_ID];
        if (!char_id)
            continue;
        if (!character_exists(char_id)) {
            fprintf(stderr, "lotr: bad map - map_character #%d id=0x%02x does not exist\n", i, char_id);
            exit(1);
        }

        xx = 2 * map_characters[i][MAP_CHAR_X] - (x - (map_width + 1) / 2) + 3 * TILESIZE;
        yy = 2 * map_characters[i][MAP_CHAR_Y] - (y - (map_height + 1) / 2) + 2 * TILESIZE;

        if (map_fled[i] == FLED_PASSING && !combat_get_mode()
            && (xx <= -100 || yy <= -100 || xx >= map_width + 100
                || yy >= map_height + 100)) {
            map_characters[i][MAP_CHAR_ID] = 0;
            continue;
        }

        /* the HD renderer loads who is about to come into view */
        if (xx > -MAP_AHEAD && yy > -MAP_AHEAD && xx < map_width + MAP_AHEAD
            && yy < map_height + MAP_AHEAD)
            drawlist_add_ahead(character_get(char_id)->type_id);

        if (xx > -100 && yy >= -100 && xx < map_width + 100 && yy < map_height + 100) {
            if (map_num_disp_char == MAX_DISPLAYED_CHARACTERS) {
                fprintf(stderr, "Too many chracters displayed at once\n");
                exit(1);
            }

#ifdef DEBUG
            printf("map display character: 0x%02x at %04d,%04d\n", map_characters[i][MAP_CHAR_ID], map_characters[i][MAP_CHAR_X], map_characters[i][MAP_CHAR_Y]);
#endif
            map_displayed_characters[map_num_disp_char * 5] = xx;
            map_displayed_characters[map_num_disp_char * 5 + 1] = yy;
            map_displayed_characters[map_num_disp_char * 5 + 2] = map_characters[i][MAP_CHAR_ID];
            map_displayed_characters[map_num_disp_char * 5 + 3] = map_characters[i][MAP_CHAR_DIR];
            map_displayed_characters[map_num_disp_char * 5 + 4] = i;
            if (xx >= 0 && yy >= 0 && xx < map_width && yy < map_height
                && !combat_get_mode())
                map_seen[i] = 1;
            ++map_num_disp_char;
        }
    }

    qsort(map_displayed_characters, map_num_disp_char, sizeof(int) * 5, map_compar_char_pos);

    for (i = 0; i < map_num_disp_char; ++i) {
        int id = map_displayed_characters[i * 5 + 2];

        /* the HD renderer can look up art per character */
        drawlist_set_character(character_exists(id)
                               ? character_get(id)->type_id : -1);
        {
            int dx = 0, dy = 0, sure;

            /* where it will be at the next game tick, if that is sure */
            sure = character_exists(id)
                && game_next_move(character_get(id), &dx, &dy);
            drawlist_set_motion(sure, dx, dy);
        }
        drawlist_set_anchor(1, map_displayed_characters[i * 5 + 0],
                            map_displayed_characters[i * 5 + 1]);
        drawlist_set_party(character_exists(id)
                           && game_in_party(character_get(id)));
        shape_bounds_begin();
        character_draw(id,
                       map_displayed_characters[i * 5 + 0],
                       map_displayed_characters[i * 5 + 1],
                       map_displayed_characters[i * 5 + 3]);
        shape_bounds_end(map_displayed_boxes + 4 * i,
                         map_displayed_boxes + 4 * i + 1,
                         map_displayed_boxes + 4 * i + 2,
                         map_displayed_boxes + 4 * i + 3);
        drawlist_set_character(-1);
        drawlist_set_anchor(0, 0, 0);
        drawlist_set_party(0);
        drawlist_set_motion(0, 0, 0);
    }

    drawlist_end();

    gui_set_full_window();

    if ((combat_get_mode() && screen_width > SCREEN_WIDTH)
        || gui_party_bar_shown()) {
        /* Must redraw menu for large screens because
           it overlaps with the map; the party bar is always there, and
           its life numbers change as the party walks */
        main_menu_draw();
    }
}


/*
  palette cycling groups map_animate_frame() rotates on this map, in the
  order water, underground water, lava, fire; returns how many
*/

int
map_get_cycles(DrawCycle *cycles)
{
    int n = 0;

#ifdef TTT
    if (building_id != -1)
        return 0;
#endif

    if (map_id % 2 == 0) {
        cycles[n].first = 0x09;
        cycles[n++].last = 0x0e;
        cycles[n].first = 0x3c;
        cycles[n++].last = 0x3f;
    } else {
        cycles[n].first = 0x31;
        cycles[n++].last = 0x35;
#ifndef TTT
        if (map_id == 9 || map_id == 0xd) {
            cycles[n].first = 0x1c;
            cycles[n++].last = 0x1e;
        }
        cycles[n].first = 0x3c;
        cycles[n++].last = 0x3f;
#endif
    }
    return n;
}



/*
  map set frame
*/

void
map_set_frame(int frame)
{
    map_frame = frame;
    if (map_id % 2 == 0 && map_is_night())
        map_set_fade(NIGHT_FADE);
    else
        map_set_fade(DAY_FADE);
}



/*
  map get frame
*/

int
map_get_frame(void)
{
    return map_frame;
}



/*
  map is night
*/

int
map_is_night(void)
{
    return map_frame % 0x800 < 0x400;
}



/*
  map animate frame
*/

void
map_animate_frame(void)
{

    /* no animations in buildings */
#ifdef TTT
    if (building_id != -1)
        return;
    if (gui_mode() == DIALOG_BOOK)
        return;
#endif

    /* animate day/night changes */

    /* time goes on underground too, as in the original: hunger */
    if (map_id % 2 != 0 && !gui_mode())
        ++map_frame;

    if (map_id % 2 == 0 && !gui_mode()) {
        ++map_frame;
        if (map_fade != NIGHT_FADE && map_fade != DAY_FADE) {
            if (map_is_night())
                map_set_fade(map_fade - MAP_FADE_STEP);
            else
                map_set_fade(map_fade + MAP_FADE_STEP);
        }

        if (map_fade == NIGHT_FADE && !map_is_night())
            map_set_fade(map_fade + MAP_FADE_STEP);

        if (map_fade == DAY_FADE && map_is_night())
            map_set_fade(map_fade - MAP_FADE_STEP);
    }

    if ((map_anim_frame++) % 8 != 0)
        return;

    ++map_cycle_step;
    drawlist_set_palette_state(map_fade, map_cycle_step);

    if (map_id % 2 == 0) {
        /* water animation */
        graphics_rotate_palette_leftHidden(0x9, 0xe);
        graphics_fade_palette(map_fade, 0x9, 0xe - 0x9 + 1);

        /* fire animation */
        graphics_rotate_palette_left(0x3c, 0x3f);
    } else {
        /* underground water */
        graphics_rotate_palette_left(0x31, 0x35);

#ifndef TTT
        /* lava in Moria and Dol-Guldur */
        if (map_id == 9 || map_id == 0xd)
            graphics_rotate_palette_left(0x1c, 0x1e);

        /* fire animation */
        graphics_rotate_palette_left(0x3c, 0x3f);
#endif
    }

}





/*
  adds character to the map
*/

void
map_add_character(Character *character)
{
    int i = map_characters_num;

    /* full, after dozens of fights without leaving the map (the statues of
       12:7d are five each time): the place of somebody gone, else of the
       first a script made who is out of the way */
    if (i == MAX_CHARACTERS) {
        for (i = 0; i < MAX_CHARACTERS; ++i)
            if (!map_characters[i][MAP_CHAR_ID])
                break;
        if (i == MAX_CHARACTERS)
            for (i = 0; i < MAX_CHARACTERS; ++i)
                if (map_characters[i][MAP_CHAR_ID] < 0x100
                    && !character_has_place(map_characters[i][MAP_CHAR_ID],
                                            map_id, map_places[i][0],
                                            map_places[i][1]))
                    break;
        if (i == MAX_CHARACTERS) {
            fprintf(stderr, "lotr: too many characters\n");
            exit(1);
        }
    }
#ifdef DEBUG
    printf("map add character: 0x%02x %s at %04d,%04d\n", character->id, character->name, character->x, character->y);
#endif

    map_characters[i][MAP_CHAR_ID] = character->id;
    map_seen[i] = 0;
    map_places[i][0] = character->x;
    map_places[i][1] = character->y;
    map_fled[i] = 0;
    character->map_id = i;
    if (i == map_characters_num)
        ++map_characters_num;
    character->map = map_id;
    map_character_update(character);
}


/*
  adds unique character to the map
*/

void
map_unique_add_character(Character *character)
{
    int i;
    for (i = 0; i < map_characters_num; ++i)
        if (map_characters[i][MAP_CHAR_ID] == character->id) {
            character->map_id = i;
            character->map = map_id;
            map_character_update(character);
            return;
        }

    if (i == map_characters_num)
        map_add_character(character);

}


/*
  remove all characters
*/

void
map_remove_all_characters(void)
{
    map_characters_num = 0;
    bzero(map_characters, sizeof(map_characters));
}



/* the party ran from this foe (a copy, in the fight): it stays where it
   stands, as in the original */
void
map_foe_stays(const Character *foe)
{
    const int i = foe->map_id, id = foe->type_id;

    if (i < 0 || i >= map_characters_num
        || map_characters[i][MAP_CHAR_ID] != foe->id)
        return;
    map_characters[i][MAP_CHAR_ID] = id;
    map_characters[i][MAP_CHAR_X] = foe->x;
    map_characters[i][MAP_CHAR_Y] = foe->y;
    map_characters[i][MAP_CHAR_DIR] = foe->direction;
    character_get(id)->map_id = i;
    map_fled[i] = character_has_place(id, map_id, foe->place_x, foe->place_y)
                  ? FLED_STAYS : FLED_PASSING;
}


/*
  removes character from the map
*/

void
map_remove_character(int id)
{
    int i;

    for (i = 0; i < map_characters_num; ++i)
        if (map_characters[i][MAP_CHAR_ID] == id)
            map_characters[i][MAP_CHAR_ID] = 0;
}



/*
  updates character position
*/

void
map_character_update(Character *character)
{
    int id = character->map_id;
    map_characters[id][MAP_CHAR_X] = character->x;
    map_characters[id][MAP_CHAR_Y] = character->y;
    map_characters[id][MAP_CHAR_DIR] = character->direction;
}







/*
  get terrain type
*/

int
terrain_get(int x, int y)
{

    int largetile;
    int tile;
    int basictile;

    if (x < 0 || y < 0)
        return 0;

#ifndef TTT
    if (x >= MAP_WIDTH * 16 || y >= MAP_HEIGHT * 16)
        return 0;
    largetile = map_desc[x / 16][y / 16];
    /* the maps have cells of no large tile (0xffff) where there is nothing */
    if (largetile < 0 || largetile >= LARGETILENUM)
        return 1;
    tile = largetiles[largetile][(x % 16) / 4][(y % 16) / 4];
#else
    if (building_id == -1) {
        if (x >= MAP_WIDTH * 16 || y >= MAP_HEIGHT * 16)
            return 0;
        largetile = map_desc[x / 16][y / 16];
        tile = largetiles[largetile][(x % 16) / 4][(y % 16) / 4];
    } else {
        if (x >= BUILDING_WIDTH * 4 || y >= BUILDING_HEIGHT * 4)
            return 0;
        tile = building_desc[x / 4][y / 4];
    }
#endif

    basictile = tiles[tile][x % 4][y % 4];

    return tileterrain[basictile];

}





/*
  the original lets one walk on all ice: also out of the ice cave into the
  mass around it, surely not meant. Here only on the two thin places in the
  floor of the cave before Caradhras's bird (spot 7:72), where it breaks
  (7:71).
*/
static int
map_thin_ice(int x, int y)
{
    return map_id == 7 && x >= 430 && x < 470 && y >= 45 && y < 70;
}


/* would someone on cell x, y stand on thin ice: clicked walks go round it */
int
map_on_thin_ice(int x, int y)
{
    int i;

    if (map_id != 7)
        return 0;
    for (i = 0; i < 3; ++i)
        if (terrain_get(x + i, y + 1) == TERRAIN_ICE)
            return 1;
    return 0;
}


/*
  is terrain passable?
*/

int
terrain_free(int x, int y)
{

    switch (terrain_get(x, y)) {
        case TERRAIN_PATH:
            return 1;
        case TERRAIN_INPASSABLE:
            return 0;
        case TERRAIN_SWAMP:
            return 1;
        case TERRAIN_ROCK:
            return map_climb_mode;
        case TERRAIN_DOWN:
            return 1;
        case TERRAIN_UP:
            return 1;
        case TERRAIN_PIT:
            return 0;
        case TERRAIN_STAIRS_DOWN:
            return 1;
        case TERRAIN_EASY:
            return 1;
        case TERRAIN_HARD:
            return 1;
        case TERRAIN_HARDER:
            return 1;
        case TERRAIN_ICE:
            return map_thin_ice(x, y);
        case TERRAIN_ICEPATH:
            return 1;
        case TERRAIN_WATER:
            return 0;
        case TERRAIN_WATER2:
            return 0;
    }

    return 0;

}


static int map_ground_free(int x, int y, int trees);


/*
  can character move to (x,y)?
*/

int
map_can_move_to(Character *character, int x, int y)
{
    int i, id;
    int isleader;
    isleader = (character == game_get_leader());

    for (i = 0; i < map_num_disp_char; ++i) {
        if (!combat_get_mode() && isleader &&
            game_in_party(character_get(map_displayed_characters[5 * i + 2])))
            continue;
        id = map_displayed_characters[5 * i + 4];
        if (id == character->map_id
            || (map_fled[id] && !combat_get_mode()))
            continue;

        if (abs(x * 4 - map_characters[id][MAP_CHAR_X]) < 4
            && abs(y * 4 - map_characters[id][MAP_CHAR_Y]) < 4) {
            /* whoever the leader stands on already (sent away in a narrow
               doorway) does not hold them there */
            if (!combat_get_mode() && isleader
                && abs(character->x - map_characters[id][MAP_CHAR_X]) < 4
                && abs(character->y - map_characters[id][MAP_CHAR_Y]) < 4)
                continue;
            return 0;
        }
    }

    if (map_terrain_free(x, y))
        return 1;

    /* under an HD tree when the look went back to the original's: out */
    if (!map_ground_free(character->x / 4, character->y / 4, 0))
        return map_ground_free(x, y, 1);

    /* where the HD furniture is, when it came back or a script put them
       there: out, over the original's ground */
    return !map_terrain_free(character->x / 4, character->y / 4)
        && map_ground_free(x, y, 0);
}


/* the three cells someone on cell x, y stands on; trees: as the HD props
   have it, free under the crowns of trees and not where furniture is */
static int
map_ground_free(int x, int y, int trees)
{
    int i;

    for (i = 0; i < 3; ++i)
        if (terrain_free(x + i, y + 1)
            ? trees && lotr_hd_furniture(map_id, x + i, y + 1)
            : !(trees && lotr_hd_under_tree(map_id, x + i, y + 1)))
            return 0;

    return 1;
}


/* could anyone stand on cell x, y as far as the ground goes (the
   terrain half of map_can_move_to, characters not counted) */
int
map_terrain_free(int x, int y)
{
    return map_ground_free(x, y, lotr_hd() && lotr_hd_props());
}


/*
  where a script puts somebody: from blocked ground a cell at a time
  slantwise to where the leader stands, as the original does, to the first
  place one can stand on (the original's ground, whatever the look). It has no
  end in the original; here they stay where the script said after 64.
*/
void
map_place_towards(const Character *to, int *px, int *py)
{
    int x = *px, y = *py;
    int dx = x < to->x ? 4 : -4;
    int dy = y < to->y ? 4 : -4;
    int i;

    for (i = 0; i < 64; ++i, x += dx, y += dy)
        if (map_ground_free(x / 4, y / 4, 0)) {
            *px = x;
            *py = y;
            return;
        }
}


/*
  get number of command spots for a map
*/
int
map_get_num_spots()
{
    return map_num_spots;
}

/*
  returns a spot on address it contains
*/
CommandSpot *
map_get_spot_by_addr(int address)
{
    int i;

    for (i = 0; i < map_num_spots; ++i) {
        CommandSpot *spot = map_spots[i];
        if (spot->label_start <= address
            && address <= spot->label_start + spot->data_size) {
            return spot;
        }
    }

    return NULL;
}


/*
  returns a spot character is standing in
*/
CommandSpot *
map_get_spot(Character *character)
{
    int i;
    int w = 0x1000, h = 0x1000;
    int ww, hh;

    CommandSpot *spot = NULL;

    for (i = 0; i < map_num_spots; ++i)
        if (map_is_in_spot(character, map_spots[i], &ww, &hh)) {
            if (ww < w && hh < h) {
                /* we are choosing the smallest spot */
                w = ww;
                h = hh;
                spot = map_spots[i];
            }
        }
#ifdef EXTENDED
    for (i = 0; i < map_num_pythonspots; ++i)
        if (map_is_in_spot(character, map_pythonspots[i], &ww, &hh)) {
            if (ww < w && hh < h) {
                /* we are choosing the smallest spot */
                w = ww;
                h = hh;
                spot = map_pythonspots[i];
            }
        }
#endif
    return spot;
}


/*
  get a spot by its number
*/

CommandSpot *
map_get_spot_number(int index)
{
    if (index < 0 || index >= map_num_spots) {
        fprintf(stderr, "lotr: no such spot (index=%d)\n", index);
        exit(1);
    }

    return map_spots[index];
}





/*
  is character standing in the spot?
*/

int
map_is_in_spot(Character *character, CommandSpot *spot, int *w, int *h)
{

    int sx, sy, sh, sw;
    int i;

    if (spot == NULL)
        return 0;
#ifndef TTT
    if (!spot->flag)
        return 0;
#else /* in TTT spot is valid even after disable */
    if (!spot->flag && spot != game_get_actual_spot())
        return 0;
#endif

    if (spot->map != map_id)
        return 0;

#ifdef TTT
    if (spot->building != building_id)
        return 0;
#endif

    i = 5;
    while (i + 6 < spot->headersize) {
        sx = spot->data[i] + 0x100 * spot->data[i + 1];
        sy = spot->data[i + 2] + 0x100 * spot->data[i + 3];
        sw = spot->data[i + 4];
        sh = spot->data[i + 5];

#ifdef TTT
        if (spot->building != -1)
            sy += spot->floor * 32 * 4 * TILESIZE / 2;
#endif

        if (sh != 0 && sw != 0 && character->x >= sx
            && character->x <= sx + sw && character->y >= sy
            && character->y <= sy + sh) {
            *w = sw;
            *h = sh;
            return 1;
        }
        i += 6;
    }

    return 0;
}




#define SPOT_ROOM   56          /* larger both ways: a room, not a thing */

/*
  how little a click near a spot can be meant for it: 0 it tells something or
  waits for the party to do something, 1 a way elsewhere, 2 none of these,
  3 it starts a fight; 4 more if it is as large as a room
*/

static int
map_spot_click_rank(CommandSpot *spot, int w, int h)
{
    int flags, n, types[1], whats[1], rank;

    n = spot_scan(spot, &flags, types, whats, 1);
    if (flags & SPOT_SCAN_FIGHT)
        rank = 3;
    else if (flags & SPOT_SCAN_DANGER)
        rank = 1;
    else
        rank = n == 0 && !(flags & SPOT_SCAN_TEXT) ? 2 : 0;
    return w > SPOT_ROOM && h > SPOT_ROOM ? rank + 4 : rank;
}


/*
  mouse: the enabled spot of this map that a click at character position x, y
  is meant for, with a rectangle within slack of it: by
  map_spot_click_rank(), then the nearest, then the smallest; its rectangle
  in rect (x, y, w, h, as map_is_in_spot() tests them: x..x+w, y..y+h).
  NULL if none
*/

CommandSpot *
map_spot_near(int x, int y, int slack, int rect[4])
{
    CommandSpot *spot, *found = NULL;
    int i, j, sx, sy, sw, sh, dx, dy, score, best = 0;

    for (i = 0; i < map_num_spots; ++i) {
        spot = map_spots[i];
        if (!spot->flag || spot->map != map_id)
            continue;
#ifdef TTT
        if (spot->building != building_id)
            continue;
#endif
        for (j = 5; j + 6 < spot->headersize; j += 6) {
            sx = spot->data[j] + 0x100 * spot->data[j + 1];
            sy = spot->data[j + 2] + 0x100 * spot->data[j + 3];
            sw = spot->data[j + 4];
            sh = spot->data[j + 5];
#ifdef TTT
            if (spot->building != -1)
                sy += spot->floor * 32 * 4 * TILESIZE / 2;
#endif
            dx = x < sx ? sx - x : x > sx + sw ? x - sx - sw : 0;
            dy = y < sy ? sy - y : y > sy + sh ? y - sy - sh : 0;
            if (sw == 0 || sh == 0 || dx > slack || dy > slack)
                continue;
            score = ((map_spot_click_rank(spot, sw, sh) << 8)
                     + (dx > dy ? dx : dy)) * 0x10000 + sw * sh;
            if (found == NULL || score < best) {
                found = spot;
                best = score;
                rect[0] = sx;
                rect[1] = sy;
                rect[2] = sw;
                rect[3] = sh;
            }
        }
    }
    return found;
}


#define DOOR_UP     18          /* a door as high as the hobbit holes' */
#define DOOR_SIDE   6
#define DOOR_MAT    10          /* the light on the floor before an exit */

CommandSpot *
map_door_near(int x, int y, int blocked, int rect[4])
{
    CommandSpot *spot, *found = NULL;
    int i, d, best = 0, side, up, sx, sy, sw, sh;

    for (i = 0; i < map_num_spots; ++i) {
        spot = map_spots[i];
        if (!spot->flag || spot->map != map_id || spot->headersize <= 11)
            continue;
        sx = spot->data[5] + 0x100 * spot->data[6];
        sy = spot->data[7] + 0x100 * spot->data[8];
        sw = spot->data[9];
        sh = spot->data[10];
        side = blocked ? DOOR_SIDE : 0;
        up = blocked ? DOOR_UP : 0;
        if (sw > sh && sh <= 4) {
            if (map_id % 2 == 0) {
                /* in the open: what is behind the door is under its
                   picture, whether one can stand there or not */
                side = DOOR_SIDE;
                up = DOOR_UP;
            } else if (!blocked) {
                side = 4;
                up = DOOR_MAT;
            }
        }
        if (x < sx - side || x > sx + sw + side || y < sy - up
            || y > sy + sh + (blocked ? DOOR_SIDE : 0)
            || !spot_is_door(spot))
            continue;
        /* of two next to each other the nearer */
        d = abs(2 * x - 2 * sx - sw) + abs(2 * y - 2 * sy - sh);
        if (found == NULL || d < best) {
            found = spot;
            best = d;
            rect[0] = sx;
            rect[1] = sy;
            rect[2] = sw;
            rect[3] = sh;
        }
    }
    return found;
}


/* the spot where character id, standing at x, y (character position),
   sells something; NULL if none. *rect gets the part of it nearest them */
CommandSpot *
map_shop_spot(int id, int x, int y, int rect[4])
{
    CommandSpot *found = NULL;
    int i, j, best = MAP_SHOP_REACH + 1;

    for (i = 0; i < map_num_spots; ++i) {
        CommandSpot *spot = map_spots[i];

        if (!spot->flag || spot->map != map_id || spot_seller(spot, id) <= 0)
            continue;
        for (j = 5; j + 6 < spot->headersize; j += 6) {
            int sx = spot->data[j] + 0x100 * spot->data[j + 1];
            int sy = spot->data[j + 2] + 0x100 * spot->data[j + 3];
            int sw = spot->data[j + 4], sh = spot->data[j + 5];
            int dx = x < sx ? sx - x : x > sx + sw ? x - sx - sw : 0;
            int dy = y < sy ? sy - y : y > sy + sh ? y - sy - sh : 0;
            int d = dx > dy ? dx : dy;

            if (sw == 0 || sh == 0 || d >= best)
                continue;
            best = d;
            found = spot;
            rect[0] = sx;
            rect[1] = sy;
            rect[2] = sw;
            rect[3] = sh;
        }
    }
    return found;
}



/*
  get npcs who stand near the given character
*/

int
map_npc_stay_near(Character *character, int codes[10], int in_party)
{
    int i;
    int n = 0;

    for (i = 0; i < map_characters_num && n < 10; ++i) {
        if (map_characters[i][MAP_CHAR_ID] &&
            map_characters[i][MAP_CHAR_ID] != character->id &&
            !game_is_walking_off(map_characters[i][MAP_CHAR_ID]) &&
            (in_party
             ||
             !game_in_party(character_get(map_characters[i][MAP_CHAR_ID])))) {
            if (!in_party && combat_get_mode()
                && !combat_get_enemy(map_characters[i][MAP_CHAR_ID]))
                continue;

            if (abs(character->x - map_characters[i][MAP_CHAR_X]) <
                MAP_NEAR_DISTANCE
                && abs(character->y - map_characters[i][MAP_CHAR_Y]) <
                MAP_NEAR_DISTANCE) {
                codes[n++] = map_characters[i][MAP_CHAR_ID];
            }
        }
    }

    return n;

}




/*
  get map register
*/

int
map_get_register(int index)
{
    int r;
    if (index < 0 || index > 0x79) {
        fprintf(stderr, "lotr: wrong register index %02x\n", index);
        exit(1);
    }

    r = map_registers[index / 8];
    return 1 & (r >> (7 - (index % 8)));

}


/*
  get map obejcts
*/

extern Uint8 *
map_get_objects(void)
{
    return map_objects;
}



/*
  set register
*/

void
map_set_register(int index, int value)
{
    int i, r;
    r = map_get_register(index);
    if (value)
        value = 1;
    if (r == value)
        return;

    i = index / 8;
    r = 1 << (7 - (index % 8));

    if (value)
        map_registers[i] += r;
    else
        map_registers[i] -= r;

}



/* the nameless ones of number id near the leader are gone for good */
static void
map_kind_away(int id)
{
    const Character *leader = game_get_leader();
    int i;

    for (i = 0; i < map_characters_num; ++i)
        if (map_characters[i][MAP_CHAR_ID] == id
            && abs(map_characters[i][MAP_CHAR_X] - leader->x) < 120
            && abs(map_characters[i][MAP_CHAR_Y] - leader->y) < 75) {
            character_place_gone(id, map_id, map_places[i][0],
                                 map_places[i][1]);
            map_characters[i][MAP_CHAR_ID] = 0;
        }
}


/*
  teleport character
*/
void
map_character_teleport(Character *character, int rel, int x, int y, int dir,
                       int map)
{

    Character *leader;

    leader = game_get_leader();

    /* sent off the map, with others like them elsewhere: those in sight go */
    if (!rel && x >= 0x8000 && y >= 0x8000 && map == map_id
        && character_is_kind(character->id)) {
        map_kind_away(character->id);
        return;
    }

    character->actived = 1;

    if (rel) {
        if (x == 0xffff)       /* this one stays */
            character->x = leader->x;
        else if (x > 0x8000)   /* 16 bits, signed */
            character->x = leader->x + x - 0x10000;
        else
            character->x = leader->x + x;

        if (y == 0xffff)       /* this one stays */
            character->y = leader->y;
        else if (y > 0x8000)   /* 16 bits, signed */
            character->y = leader->y + y - 0x10000;
        else
            character->y = leader->y + y;

    } else {
        if (x != 0xffff)
            character->x = x;
        else
            character->x = leader->x;

        if (y != 0xffff)
            character->y = y;
        else
            character->y = leader->y;
    }

    if (dir != 0xff)
        character->direction = dir;

    if ((map != 0xff && map != map_id) ||
        (map == 0xff && character->map != map_id)) {
        character->map = map;
        map_remove_character(character->id);
    } else {
        character->map = map_id;
        map_unique_add_character(character);
    }

    if (character->x < 0)
        character->x = 0;
    if (character->x % 4 != 0) {
        character->x /= 4;
        character->x *= 4;
    }

    if (character->y < 0)
        character->y = 0;
    if (character->y % 4 != 0) {
        character->y /= 4;
        character->y *= 4;
    }

}


int
map_toward(int from_x, int from_y, int to_x, int to_y)
{
    int dir;
    if (abs(from_x - to_x) > abs(from_y - to_y)) {
        if (to_x < from_x)
            dir = CHARACTER_LEFT;
        else
            dir = CHARACTER_RIGHT;
    } else {
        if (to_y < from_y)
            dir = CHARACTER_UP;
        else
            dir = CHARACTER_DOWN;
    }
    return dir;
}



/*
  turn character
*/

void
map_character_turn_to(int character_id, int x, int y)
{
    int char_map_id;
    int xx, yy;
    int dir;
    char_map_id = character_get(character_id)->map_id;
    xx = map_characters[char_map_id][MAP_CHAR_X];
    yy = map_characters[char_map_id][MAP_CHAR_Y];

    dir = map_toward(xx, yy, x, y);

    map_characters[char_map_id][MAP_CHAR_DIR] = dir;

}



/*
  move character
*/

int
map_character_move(int character_id, int x, int y, int dir)
{
    Character *character;
    int char_map_id;

    if (character_id < 0xf0)
        character = character_get(character_id);
    else
        character = game_get_leader();

    character_frame(character);

    if (character->action == CHARACTER_STAY) {
        character->actived = 1;
        char_map_id = character->map_id;

        character->x = map_characters[char_map_id][MAP_CHAR_X];
        character->y = map_characters[char_map_id][MAP_CHAR_Y];
        character->direction = map_characters[char_map_id][MAP_CHAR_DIR];

        if (x > 0x8000)
            x = x - 0xffff + character->x;

        if (y > 0x8000)
            y = y - 0xffff + character->y;



        if (abs(x - character->x) < 4 && abs(y - character->y) < 4) {
            if (dir >= 0 && dir < 4)
                character->direction = dir;
            map_character_update(character);
            return 0;
        }

        if (character->y != y) {
            if (y < character->y)
                character_move_up(character);
            else
                character_move_down(character);
        } else {
            if (x < character->x)
                character_move_left(character);
            else
                character_move_right(character);
        }

    }

    if (character == game_get_leader())
        game_follow_leader();

    return 1;

}


/*
  set map mode
*/

void
map_set_mode(int mode, int param)
{
    map_mode = mode;
    map_mode_param = param;
    map_display(game_get_leader()->x * 2, game_get_leader()->y * 2);
}



/*
  get map id
*/

int
map_get_id(void)
{
    return map_id;
}




/*
  set attacking character
*/

void
map_attacking_character(int id)
{
    int i, new_id;
    int x, y, dir;
    Character *character;
    /* in the original who is on its screen joins the fight; a wide window
       must not bring in people from further away */
    int width = map_width < SCREEN_WIDTH ? map_width : SCREEN_WIDTH;

    character = character_get(id);

    for (i = 0; i < map_characters_num; ++i)
        if (map_characters[i][MAP_CHAR_ID] == id) {
            x = map_characters[i][MAP_CHAR_X];
            y = map_characters[i][MAP_CHAR_Y];
            dir = map_characters[i][MAP_CHAR_DIR];

            if (2 * x - map_last_x > -3 * (width + 1) / 4 &&
                2 * x - map_last_x < 3 * (width + 1) / 4 &&
                2 * y - map_last_y > -3 * (map_height + 1) / 4 &&
                2 * y - map_last_y < 3 * (map_height + 1) / 4) {
                if (combat_enemies_full())
                    return;
                new_id = combat_enemy(character, x, y, dir, i,
                                      map_places[i][0], map_places[i][1]);
                map_fled[i] = 0;
                map_characters[i][MAP_CHAR_ID] = new_id;
            }
        }

}




/*
  in the original orcs, trolls, wolves and the like are hostile from the
  start: any of them in sight joins when a fight begins, named by the
  script or not. The orcs on guard in Moria (9:6d) never are: it names
  Uruks, of whom there are none.
*/

void
map_attacking_by_nature(void)
{
#ifndef TTT
    int i, id;

    for (i = 0; i < map_characters_num; ++i) {
        id = map_characters[i][MAP_CHAR_ID];
        if (id > 0 && id < 0x100 && character_exists(id)
            && character_get(id)->hostile)
            map_attacking_character(id);
    }
#endif
}




/*
  set climb mode
*/

void
map_skill_used(int skill)
{
    /* climbing goes on until they swim or jump, as in the original */
    if (skill >= 0x48 && skill <= 0x4a)
        map_climb_mode = skill == 0x48;
}


/* whoever stands where only a climber can, after loading a game or coming
   to another map, is climbing: they could not take a step otherwise */
void
map_climb_where_stands(const Character *c)
{
    int x = c->x / 4, y = c->y / 4;

    if (map_climb_mode || map_terrain_free(x, y))
        return;
    map_climb_mode = 1;
    map_climb_mode = map_terrain_free(x, y);
}



/*
  set map light mode
*/

void
map_set_light(int mode)
{

    if (map_light_mode == 0 || map_light_mode == 1 || mode == 2)
        map_light_mode = mode;

    if (map_light_mode && map_mode == MAP_DARK)
        map_mode = MAP_LIGHTED;

    if (!map_light_mode && map_mode == MAP_LIGHTED)
        map_mode = MAP_DARK;

}

/*
  set dark map
 */

void
map_set_dark(void)
{
    map_mode = MAP_DARK;
    map_set_light(map_light_mode);
}


/*
  is map dark?
*/

int
map_is_dark(void)
{
    return map_mode == MAP_DARK;
}


/*
  get map center
*/

void
map_set_fight_center(int x, int y)
{
    gui_set_map_area(&map_width, &map_height);
    map_display_center(&x, &y);
    map_last_x = x;
    map_last_y = y;
}


void
map_get_center(int *x, int *y)
{
    *x = map_last_x;
    *y = map_last_y;
}



int
map_in_fog(void)
{
    return map_mode == MAP_FOG;
}



/*
  get map building_id
*/

int
map_get_building_id(void)
{
    return building_id;
}



#ifdef EXTENDED
/*
  add new python spot
*/
void
map_add_pythonspot(int map, int x, int y, int w, int h)
{
    CommandSpot *spot;

    if (map_num_pythonspots == MAX_PYTHON_SPOTS) {
        fprintf(stderr, "lotr: too many python spots.");
        exit(1);
    }

    spot = lotr_malloc(sizeof(CommandSpot));

    spot->id = map_num_pythonspots;
    spot->pythonspot = 1;
    spot->flag = 1;
    spot->map = map;
    spot->building = -1;
    spot->floor = 0;
    spot->not_parsed = 0;
    spot->pos = 0;
    spot->commands_num = 0;

    spot->data_size = 12;
    spot->headersize = 12;
    spot->data = lotr_malloc(12);
    spot->data[0] = 0xc;
    spot->data[1] = 0;
    spot->data[2] = 0xc;
    spot->data[3] = 0;
    spot->data[4] = map;
    spot->data[5] = x % 0x100;
    spot->data[6] = x / 0x100;
    spot->data[7] = y % 0x100;
    spot->data[8] = y / 0x100;
    spot->data[9] = w;
    spot->data[10] = h;
    spot->data[11] = 0xff;

    map_pythonspots[map_num_pythonspots] = spot;
    map_num_pythonspots++;

}


/*
   get python spot
*/
CommandSpot *
map_get_pythonspot(int id)
{
    return map_pythonspots[id];
}

#endif



/*
  tile set: the graphics loaded by the last map_set_tiles(); the id is
  set by the caller (game_load_map: the map's graphics entry in
  game_maps, i.e. 0x100 * archive (map0/map1) + first resource index)
*/

void
map_set_tileset_id(int id)
{
    map_tileset_id = id;
}

int
map_get_tileset_id(void)
{
    return map_tileset_id;
}


/* raw tile tables of the current tile set (ids are not range checked by
   the data: callers clamp) */

Pixmap *
map_get_basictile(int id)
{
    if (id < 0 || id >= BASICTILENUM)
        return NULL;
    return basictiles[id];
}

int
map_get_tile_part(int tile, int col, int row)
{
    if (tile < 0 || tile >= TILENUM || col < 0 || col > 3 || row < 0
        || row > 3)
        return -1;
    return tiles[tile][col][row];
}

int
map_get_largetile_part(int largetile, int col, int row)
{
    if (largetile < 0 || largetile >= LARGETILENUM || col < 0 || col > 3
        || row < 0 || row > 3)
        return -1;
    return largetiles[largetile][col][row];
}

int
map_get_desc(int x, int y)
{
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT)
        return -1;
    return map_desc[x][y];
}

const Palette *
map_get_palette(void)
{
    return map_palette;
}
