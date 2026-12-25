/****************************************************************************

    game.c
    manages the gaming system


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
#include "character.h"
#include "cartoon.h"
#include "combat.h"
#include "fightui.h"
#include "game.h"
#include "graphics.h"
#include "gui.h"
#include "deeds.h"
#include "journal.h"
#include "lotr_sdl.h"
#include "map.h"
#include "note.h"
#include "object.h"
#include "spot.h"
#include "sound.h"
#include "utils.h"
#include "drawlist.h"
#include "timing.h"
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <libxml/xmlmemory.h>
#include <libxml/parser.h>




Character *leader;
Character *game_original_leader;
Character *game_tmp_leader;
int game_must_dismiss_tmp_leader;

int saved_position_x = -1;
int saved_position_y = -1;
int saved_position_dir = -1;
int saved_position_map = -1;

Character *game_party[LOTR_PARTY_SIZE];
int game_party_size;

/* game registers */
Uint8 game_registers[256];

/* actual map id */
int game_map_id = 0;

/* actual map description */
int game_map_desc = 0;
int game_map_text = 0;
int game_map_gr = 0;


int loaded_map_desc = -1;
int loaded_map_spots = -1;
int loaded_map_graphics = -1;


#ifndef TTT
/* map_desc, map_spots+map_texts, map_graphics */
int game_maps[][4] = { {0x7, 0x0, 0x2},
{0xf, 0x0, 0xa},
{0x107, 0x100, 0x2},
{0x10f, 0x100, 0xa},
{0x117, 0x110, 0x2},
{0x11f, 0x110, 0xa},
{0x127, 0x120, 0x122},
{0x12f, 0x120, 0xa},
{0x0, 0x130, 0},
{0x13f, 0x130, 0x13a},
{0x147, 0x140, 0x142},
{0x14f, 0x140, 0xa},
{0x157, 0x150, 0x122},
{0x15f, 0x150, 0x13a}
};
#else
int game_maps[][4] = { {0x7, 0x0, 0x2},
{0xf, 0x0, 0xa},
{0x107, 0x100, 0x102},
{0x10f, 0x100, 0x10a},
{0x117, 0x110, 0x112},
{0x11f, 0x110, 0x11a},
{0x127, 0x120, 0x122},
{0x12f, 0x120, 0xa},
{0x137, 0x130, 0x132},
{0x13f, 0x130, 0x13a},
{0x147, 0x140, 0x142},
{0x14f, 0x140, 0x14a},
{0x157, 0x150, 0x152},
{0x15f, 0x150, 0x15a},
{0x167, 0x160, 0x162},
{0x16f, 0x160, 0x16a}
};
#endif



Uint8 game_map_saves[8][256];
int game_map_saved[8];


/* spot commands are running */
int game_spot_running = 0;

/* a new map was entered, autosave once the game is idle */
static int game_autosave_pending = 0;

/* ticks walked since the last save; every timed_save_ticks of them the game
   saves itself (setting timed_saves = minutes, 0 off) */
static int timed_save_walked = 0;
static int timed_save_ticks = -1;

/* game_closing() saves after so many: 20 seconds */
#define CLOSING_SAVE_WALKED (20000 / FRAME_TIME)

static int walk_off_id = -1, walk_off_x, walk_off_y;       /* game_walk_off() */

#ifndef TTT
static void game_ring_weighs(void);
#endif

/* game timer */
int game_timer = -1;


/* group silver */
int silver_pennies = 0;

/* if party can move */
int game_moving = 1;

/* if party follows leader */
int game_follow = 1;


/* game texts */
#define GAME_TEXTS_MAX 512
Uint8 *game_text_data = NULL;
char *game_texts[GAME_TEXTS_MAX];
int game_text_num;
char game_par_text[256];



/* actual spot */
CommandSpot *game_actual_spot;

#ifdef DEMO
int demo_state = 0;
#endif



/*
  parse game texts
*/

void
game_parse_texts(Archive *archive, int index)
{
    int size;
    int i;

    if (game_text_data)
        free(game_text_data);

    game_text_data = decompress_ndxarchive(archive, index, &size);

    i = 0;
    game_text_num = 0;
    while (i < size) {
        if ((Uint8)game_text_data[i] == 0xff)
            break;
        if (game_text_num == GAME_TEXTS_MAX) {
            fprintf(stderr, "lotr: too many game texts\n");
            exit(1);
        }
#ifdef DEBUG
        printf("text 0x%02x: %s\n", game_text_num, game_text_data + i);
#endif

        game_texts[game_text_num++] = (char *)game_text_data + i;
        while (game_text_data[i])
            ++i;
        ++i;
    }

}






/*
  loads a map
*/

void
game_load_map(int map)
{
    Archive *archive;
    int i;
#ifdef DEMO
    int only_one_map = 1;
#else
    int only_one_map = 0;
#endif

#ifndef TTT
    if (map < 0 || map > 13 || !game_maps[map][0]
        || (only_one_map && map > 0))
#else
    if (map < 0 || map > 15 || !game_maps[map][0]
        || (only_one_map && map > 0))
#endif
    {
        fprintf(stderr, "lotr: not existing map index=%d\n", map);
        exit(1);
    }

    if (game_map_id >= 0 && map != game_map_id)
        game_autosave_pending = 1;
    game_walk_cancel();
    walk_off_id = -1;

#ifdef TTT
    map_exit_building();
#endif

    graphics_set_window(0, 0, screen_width - 1, screen_height - 1);
    graphics_clear_screen();
    graphics_update_screen();
    lotr_reset_keyboard();

    if (game_maps[map][0] != loaded_map_desc) {
#ifndef DEMO
        if (game_maps[map][0] > 0xff)
            archive = archive_ndx_open("map1");
        else
            archive = archive_ndx_open("map0");
#else
        archive = archive_ndx_open("demo");
#endif
        map_set_map(archive, map, game_maps[map][0] % 0x100);
        archive_close(archive);
        loaded_map_desc = game_maps[map][0];
    }


    if (game_maps[map][1] != loaded_map_spots) {
#ifndef DEMO
        if (game_maps[map][1] > 0xff)
            archive = archive_ndx_open("map1");
        else
            archive = archive_ndx_open("map0");
#else
        archive = archive_ndx_open("demo");
#endif

        game_parse_texts(archive, game_maps[map][1] % 0x100 + 1);

        if (game_map_id >= 0) {
            map_save(game_map_saves[game_map_id / 2]);
            game_map_saved[game_map_id / 2] = 1;
        }
        map_set_spots(archive, game_maps[map][1] % 0x100);
        if (game_map_saved[map / 2])
            map_load(game_map_saves[map / 2]);

        archive_close(archive);
        loaded_map_spots = game_maps[map][1];
        game_actual_spot = NULL;
        game_spot_running = 0;
    }


    game_map_id = map;

    if (game_maps[map][2] != loaded_map_graphics) {
#ifndef DEMO
        if (game_maps[map][2] > 0xff)
            archive = archive_ndx_open("map1");
        else
            archive = archive_ndx_open("map0");
#else
        archive = archive_ndx_open("demo");
#endif
        map_set_tiles(archive, game_maps[map][2] % 0x100,
                      game_maps[map][2] % 0x100 + 1,
                      game_maps[map][2] % 0x100 + 2,
                      game_maps[map][2] % 0x100 + 4);
        map_set_palette_resource(archive, game_maps[map][2] % 0x100 + 3);
        archive_close(archive);
        map_set_tileset_id(game_maps[map][2]);
        loaded_map_graphics = game_maps[map][2];
    }

    character_fill_map(map, 0xff);

    for (i = 0; i < game_party_size; ++i)
        map_unique_add_character(game_party[i]);

    game_timer = -1;

#ifdef EXTENDED
    pythonspot_init_map(map);
#endif

    gui_clear();

}


/*
  starts a new game
*/

void
game_new(void)
{

    int i;

    play_music();

    for (i = 0; i < 8; ++i)
        game_map_saved[i] = 0;
    character_places_reset();
    loaded_map_spots = loaded_map_desc = loaded_map_graphics = -1;
    game_map_id = -1;

#ifndef TTT
    game_load_map(0);
#else
    game_load_map(6);
#endif

#ifdef DEMO
    map_set_frame(0x400);
#else
    map_set_frame(0x200);
#endif


    game_party_size = 0;
    silver_pennies = 0;
    game_moving = 1;
    game_follow = 1;

    saved_position_x = -1;
    saved_position_y = -1;
    saved_position_dir = -1;
    saved_position_map = -1;

    for (i = 0; i < 256; ++i)
        game_registers[i] = 0;
    spot_people_clear();

#ifndef TTT
    /* Frodo is the leader */
    leader = character_get(0xa0);
#else
    leader = NULL;
    game_party_activate(1);
#endif

    game_recruit(leader, 1);

    game_original_leader = NULL;
    game_tmp_leader = NULL;

    journal_clear();
    deeds_clear();
    map_explored_clear();

    game_autosave_pending = 0;
}







/*
  file name of save slot n
*/

static void
game_save_name(int n, char *name, size_t size)
{
#ifndef TTT
    const char *base = "savegame";
#else
    const char *base = "savegame2";
#endif

    if (n == GAME_SLOT_QUICK)
        snprintf(name, size, "%s.quick", base);
    else if (n == GAME_SLOT_AUTO)
        snprintf(name, size, "%s.auto", base);
    else if (n == GAME_SLOT_TIMED)
        snprintf(name, size, "%s.timed", base);
    else if (n == GAME_SLOT_FIGHT)
        snprintf(name, size, "%s.fight", base);
    else
        snprintf(name, size, "%s.%d", base, n);
}



/*
  name of the region a map belongs to; maps come in pairs (surface and
  below ground) that share their spots
*/

const char *
game_map_name(int map)
{
    static char unknown[16];
#ifndef TTT
    static const char *names[] = {
        "Shire", "Old Forest", "Bree", "Rivendell", "Moria", "Lothlorien",
        "Dol Guldur"
    };

    if (map == 11)              /* the lowest deeps, left into Lothlorien */
        return names[4];
    if (map >= 0 && map / 2 < (int)(sizeof(names) / sizeof(names[0])))
        return names[map / 2];
#endif

    snprintf(unknown, sizeof(unknown), "Map %d", map);
    return unknown;
}



/*
  the houses and caves the indoor maps are made of, by what stands in them
  and where their doors lead (character positions). Only what the player
  can tell on entering; elsewhere the region's name
*/

const char *
game_place_name(void)
{
#ifndef TTT
    static const struct {
        int map, x0, y0, x1, y1;
        const char *name;
    } places[] = {
        {1, 520, 0, 1080, 160, "Bag End"},
        {1, 72, 256, 168, 384, "Hobbit hole"},
        {1, 72, 512, 168, 640, "Hobbit hole"},
        {1, 100, 736, 200, 1072, "Hobbit hole"},
        {1, 1176, 68, 1584, 512, "Cave"},
        {1, 196, 2240, 504, 2468, "Cave"},
        {1, 1232, 2512, 1376, 2660, "Cave"},
        {1, 2788, 2512, 2920, 2668, "Brandy Hall"},
        {1, 2748, 2744, 2808, 2796, "Buckland Gate"},
        {3, 72, 1220, 488, 1332, "Barrow"},
        {3, 2456, 1668, 2760, 1892, "Barrow"},
        {3, 72, 1924, 232, 2060, "Barrow"},
        {3, 1596, 2240, 1776, 2388, "Old Man Willow"},
        {3, 2492, 2448, 3216, 2836, "Withywindle's cavern"},
        {5, 84, 0, 168, 160, "Tom Pickthorn's house"},
        {5, 1412, 0, 1512, 128, "Willie Bank's house"},
        {5, 1604, 0, 1704, 128, "Ned Bushdock's house"},
        {5, 1828, 32, 1928, 176, "Rayf Brogan's house"},
        {5, 2020, 32, 2104, 112, "Nick Underhill's house"},
        {7, 456, 2628, 1192, 3124, "Barrow"},
        {7, 1348, 136, 1888, 556, "Cave"},
        {7, 3012, 1344, 3120, 1468, "Cave"},
        {7, 2436, 1728, 2544, 2044, "Cave"}
    };
    int i;

    for (i = 0; leader != NULL
         && i < (int)(sizeof(places) / sizeof(places[0])); ++i)
        if (places[i].map == game_map_id && leader->x >= places[i].x0
            && leader->x <= places[i].x1 && leader->y >= places[i].y0
            && leader->y <= places[i].y1)
            return places[i].name;
#endif
    return game_map_name(game_map_id);
}



/*
  is the game in a state that can be saved
  scripts and combat keep state that a save game does not hold
*/

int
game_can_save(void)
{
    return leader != NULL && game_map_id >= 0 && !game_spot_running
        && !combat_get_mode();
}



/*
  parses save slot n and checks everything game_load relies on,
  so a damaged file is rejected before the running game is touched
  return NULL if the file is missing or not valid
*/

static xmlDocPtr
game_open_save(int n, int *exists)
{
    char name[20];
    char path[1024];
    FILE *file;
    xmlDocPtr doc;
    xmlNodePtr root, node, subnode;
    int map, i;
    Uint8 buf[LOTR_PARTY_SIZE];
    int party_size;
    const char *why = NULL;

    static const char *party_props[] =
        { "silver", "moving", "follow", "party", "leader" };
    static const char *map_props[] =
        { "frame", "mode", "mode_param", "light_mode" };
    static const char *place_props[] = { "x", "y", "dir", "map" };

    game_save_name(n, name, sizeof(name));
    snprintf(path, sizeof(path), "%s", lotr_homedir_filename(name));

    *exists = 0;
    file = fopen(path, "rb");
    if (file == NULL)
        return NULL;
    fclose(file);
    *exists = 1;

#if LIBXML_VERSION >= 21400
    /* older Linux builds wrote gzip compressed saves */
    doc = xmlReadFile(path, NULL, XML_PARSE_UNZIP);
#else
    doc = xmlParseFile(path);
#endif
    if (doc == NULL) {
        why = "not readable XML";
        goto bad;
    }

    root = xmlDocGetRootElement(doc);
    if (root == NULL
        || xmlStrcmp(root->name, (const xmlChar *)"lotr_savegame")) {
        why = "not a save game";
        goto bad;
    }

#ifndef TTT
    if (lotr_load_prop_int_default(root, "vol", 1) != 1) {
#else
    if (lotr_load_prop_int_default(root, "vol", 1) != 2) {
#endif
        why = "save game of the other volume";
        goto bad;
    }

    node = lotr_get_subnode(root, (const xmlChar *)"characters", 0);
    if (node == NULL || xmlFirstElementChild(node) == NULL) {
        why = "no characters";
        goto bad;
    }
    if (!characters_complete(node)) {
        why = "an incomplete character";
        goto bad;
    }

    node = lotr_get_subnode(root, (const xmlChar *)"map_saves", 0);
    if (node == NULL) {
        why = "no map_saves";
        goto bad;
    }
    for (subnode = xmlFirstElementChild(node); subnode != NULL;
         subnode = xmlNextElementSibling(subnode)) {
        i = lotr_load_prop_int_default(subnode, "map_num", -1);
        if (i < 0 || i >= 8
            || !lotr_get_subnode(subnode, (const xmlChar *)"map_data", 0)) {
            why = "bad map_saves entry";
            goto bad;
        }
    }

    map = lotr_load_prop_int_default(root, "game_map_id", -1);
    if (map < 0 || map >= (int)(sizeof(game_maps) / sizeof(game_maps[0]))
        || !game_maps[map][0]) {
        why = "bad game_map_id";
        goto bad;
    }

    node = lotr_get_subnode(root, (const xmlChar *)"map", 0);
    for (i = 0; node != NULL
         && i < (int)(sizeof(map_props) / sizeof(map_props[0])); ++i)
        if (!lotr_get_subnode(node, (const xmlChar *)map_props[i], 0))
            node = NULL;
    if (node == NULL) {
        why = "missing or incomplete map mode";
        goto bad;
    }

    node = lotr_get_subnode(root, (const xmlChar *)"party", 0);
    for (i = 0; node != NULL
         && i < (int)(sizeof(party_props) / sizeof(party_props[0])); ++i)
        if (!lotr_get_subnode(node, (const xmlChar *)party_props[i], 0))
            node = NULL;
    if (node == NULL) {
        why = "missing or incomplete party";
        goto bad;
    }

    subnode = lotr_get_subnode(root, (const xmlChar *)"saved_position", 0);
    for (i = 0; subnode != NULL && i < 4; ++i)
        if (!lotr_get_subnode(subnode, (const xmlChar *)place_props[i], 0)) {
            why = "incomplete saved_position";
            goto bad;
        }

    party_size = lotr_load_prop_field(node, "party", buf, LOTR_PARTY_SIZE);
    for (i = 0; i < party_size; ++i)
        if (!character_exists(buf[i])) {
            why = "unknown party member";
            goto bad;
        }
    if (!character_exists(lotr_load_prop_int(node, "leader"))) {
        why = "unknown leader";
        goto bad;
    }

    return doc;

bad:
    fprintf(stderr, "lotr: can not use save game %s: %s\n", path, why);
    if (doc != NULL)
        xmlFreeDoc(doc);
    return NULL;
}



/*
  describe save slot n without touching the running game
*/

int
game_save_info(int n, int *map, int *leader_id, time_t *mtime)
{
    char name[20];
    struct stat st;
    xmlDocPtr doc;
    xmlNodePtr root;
    int exists;

    doc = game_open_save(n, &exists);
    if (doc == NULL)
        return exists ? -1 : 0;

    root = xmlDocGetRootElement(doc);
    *map = lotr_load_prop_int(root, "game_map_id");
    *leader_id = lotr_load_prop_int(
        lotr_get_subnode(root, (const xmlChar *)"party", 1), "leader");
    xmlFreeDoc(doc);

    game_save_name(n, name, sizeof(name));
    if (stat(lotr_homedir_filename(name), &st) == 0)
        *mtime = st.st_mtime;
    else
        *mtime = 0;

    return 1;
}



/*
  save game
*/

static int
game_save_path(const char *path, int backup)
{

    char tmp[1100];
    int i;


    Uint8 people[SPOT_PEOPLE_SAVED];
    Uint8 buf[10];

    xmlDocPtr doc;
    xmlNodePtr root;
    xmlNodePtr node;
    xmlNodePtr subnode;

    /* plain XML: libxml2 2.14+ no longer reads gzip without being asked,
       and the Windows build has no zlib at all */
    doc = xmlNewDoc((const xmlChar *)"1.0");
    xmlSetDocCompressMode(doc, 0);


    root = xmlNewNode(NULL, (const xmlChar *)"lotr_savegame");
    xmlDocSetRootElement(doc, root);

#ifndef TTT
    lotr_save_prop_int(root, "vol", 1);
#else
    lotr_save_prop_int(root, "vol", 2);
#endif


    node = xmlNewNode(NULL, (const xmlChar *)"characters");
    xmlAddChild(root, node);

    characters_save(node);
    character_places_save(root);


    node = xmlNewNode(NULL, (const xmlChar *)"map_saves");
    xmlAddChild(root, node);

    map_save(game_map_saves[game_map_id / 2]);
    game_map_saved[game_map_id / 2] = 1;

    for (i = 0; i < 8; ++i)
        if (game_map_saved[i]) {
            subnode = xmlNewNode(NULL, (const xmlChar *)"map");
            lotr_save_prop_int(subnode, "map_num", i);
            lotr_save_prop_field(subnode, "map_data", game_map_saves[i],
                                 0x100);
            xmlAddChild(node, subnode);
        }



    lotr_save_prop_int(root, "game_map_id", game_map_id);




    node = xmlNewNode(NULL, (const xmlChar *)"map");
    xmlAddChild(root, node);

    map_save_mode(node);



    lotr_save_prop_field(root, "game_registers", game_registers, 256);
    lotr_save_prop_field(root, "spot_people", people,
                         spot_people_save(people));


    node = xmlNewNode(NULL, (const xmlChar *)"party");
    xmlAddChild(root, node);

    lotr_save_prop_int(node, "silver", silver_pennies);
    lotr_save_prop_int(node, "moving", game_moving);
    lotr_save_prop_int(node, "follow", game_follow);

    lotr_save_prop_int(node, "follow", game_follow);

    for (i = 0; i < game_party_size; ++i)
        buf[i] = game_party[i]->id;

    lotr_save_prop_field(node, "party", buf, game_party_size);

    lotr_save_prop_int(node, "leader", leader->id);

    node = xmlNewNode(NULL, (const xmlChar *)"journal");
    xmlAddChild(root, node);
    journal_save(node);

    node = xmlNewNode(NULL, (const xmlChar *)"topics");
    xmlAddChild(root, node);
    journal_topics_save(node);

    node = xmlNewNode(NULL, (const xmlChar *)"deeds");
    xmlAddChild(root, node);
    deeds_save(node);

    /* explored parts of each map that has any */
    node = xmlNewNode(NULL, (const xmlChar *)"explored");
    xmlAddChild(root, node);
    for (i = 0; i < MAP_EXPLORED_MAPS; ++i) {
        Uint8 *bits = map_explored_data(i);
        int k;

        for (k = 0; k < MAP_EXPLORED_SIZE && !bits[k]; ++k)
            ;
        if (k == MAP_EXPLORED_SIZE)
            continue;
        subnode = xmlNewNode(NULL, (const xmlChar *)"map");
        lotr_save_prop_int(subnode, "map_num", i);
        lotr_save_prop_field(subnode, "bits", bits, MAP_EXPLORED_SIZE);
        xmlAddChild(node, subnode);
    }

    node = xmlNewNode(NULL, (const xmlChar *)"saved_position");
    xmlAddChild(root, node);

    lotr_save_prop_int(node, "x", saved_position_x);
    lotr_save_prop_int(node, "y", saved_position_y);
    lotr_save_prop_int(node, "dir", saved_position_dir);
    lotr_save_prop_int(node, "map", saved_position_map);


    /* write a temporary file first so a failed write never damages
       the slot */
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);

    if (xmlSaveFormatFileEnc(tmp, doc, "ascii", 1) < 0) {
        fprintf(stderr, "lotr: can not write %s\n", tmp);
        remove(tmp);
        xmlFreeDoc(doc);
        return 0;
    }

    xmlFreeDoc(doc);

    if (!lotr_replace_file(tmp, path, backup))
        return 0;

    fprintf(stderr, "lotr: saved %s\n", path);
    return 1;
}


int
game_save(int n)
{
    char name[20];
    char path[1024];

    game_save_name(n, name, sizeof(name));
    snprintf(path, sizeof(path), "%s", lotr_homedir_filename(name));
    /* the player's own slots also keep a .bak of the old save */
    if (!game_save_path(path, n >= 1 && n <= GAME_SLOT_MAX))
        return 0;
    timed_save_walked = 0;
    return 1;
}


/* to a file of its own, whatever goes on (F12) */
int
game_save_file(const char *path)
{
    if (leader == NULL || game_map_id < 0)
        return 0;
    return game_save_path(path, 0);
}


int
game_script_runs(void)
{
    return game_spot_running;
}


/*
  load game
*/

int
game_load(int n)
{

    int i;
    int exists;

    Uint8 people[SPOT_PEOPLE_SAVED];
    Uint8 buf[LOTR_PARTY_SIZE];

    xmlDocPtr doc;
    xmlNodePtr root;
    xmlNodePtr node;
    xmlNodePtr subnode;

    doc = game_open_save(n, &exists);
    if (doc == NULL)
        return 0;

    root = xmlDocGetRootElement(doc);

    node = lotr_get_subnode(root, (const xmlChar *)"characters", 1);
    characters_load(node);
    character_places_load(root);
    /* loaded in the middle of a scene somebody else led */
    game_original_leader = game_tmp_leader = NULL;


    node = lotr_get_subnode(root, (const xmlChar *)"map_saves", 1);

    for (i = 0; i < 8; ++i)
        game_map_saved[i] = 0;

    subnode = node->xmlChildrenNode;

    while (subnode != NULL) {
        if (xmlNodeIsText(subnode)) {
            subnode = subnode->next;
            continue;
        }
        i = lotr_load_prop_int(subnode, "map_num");
        if (i >= 0 && i < 8) {
            game_map_saved[i] = 1;
            lotr_load_prop_field(subnode, "map_data", game_map_saves[i],
                                 0x100);
        }

        subnode = subnode->next;
    }



    loaded_map_spots = loaded_map_desc = loaded_map_graphics = -1;
    game_map_id = -1;

    game_load_map(lotr_load_prop_int(root, "game_map_id"));


    node = lotr_get_subnode(root, (const xmlChar *)"map", 1);
    map_load_mode(node);


    if (lotr_get_subnode(root, (const xmlChar *)"game_registers", 0))
        lotr_load_prop_field(root, "game_registers", game_registers, 256);
    else
        for (i = 0; i < 256; ++i)
            game_registers[i] = 0;

    if (lotr_get_subnode(root, (const xmlChar *)"spot_people", 0))
        spot_people_load(people,
                         lotr_load_prop_field(root, "spot_people", people,
                                              sizeof(people)));
    else
        spot_people_clear();


    node = lotr_get_subnode(root, (const xmlChar *)"party", 1);

    silver_pennies = lotr_load_prop_int(node, "silver");
    /* saved while a script held the party in place (the Ford, the webs in
       Moria): it starts anew as they stand in its spot, which only happens
       if they can move; "moving" itself is not used any more */
    game_moving = 1;
    game_follow = lotr_load_prop_int(node, "follow");

    game_party_size = lotr_load_prop_field(node, "party", buf, LOTR_PARTY_SIZE);

    for (i = 0; i < game_party_size; ++i)
        game_party[i] = character_get(buf[i]);


    leader = character_get(lotr_load_prop_int(node, "leader"));

    for (i = 0; i < game_party_size; ++i)
        if (game_party[i]->map == game_map_id)
            map_climb_where_stands(game_party[i]);

    node = lotr_get_subnode(root, (const xmlChar *)"saved_position", FALSE);

    if (node) {
        saved_position_x = lotr_load_prop_int(node, "x");
        saved_position_y = lotr_load_prop_int(node, "y");
        saved_position_dir = lotr_load_prop_int(node, "dir");
        saved_position_map = lotr_load_prop_int(node, "map");
    } else {
        saved_position_x = -1;
        saved_position_y = -1;
        saved_position_dir = -1;
        saved_position_map = -1;
    }


    journal_load(lotr_get_subnode(root, (const xmlChar *)"journal", 0));
    journal_topics_load(lotr_get_subnode(root, (const xmlChar *)"topics", 0));
    deeds_load(lotr_get_subnode(root, (const xmlChar *)"deeds", 0));

    /* explored parts; older saves have none */
    map_explored_clear();
    node = lotr_get_subnode(root, (const xmlChar *)"explored", 0);
    for (subnode = node ? xmlFirstElementChild(node) : NULL; subnode;
         subnode = xmlNextElementSibling(subnode)) {
        Uint8 *bits = map_explored_data(
            lotr_load_prop_int_default(subnode, "map_num", -1));
        if (bits && lotr_get_subnode(subnode, (const xmlChar *)"bits", 0))
            lotr_load_prop_field(subnode, "bits", bits, MAP_EXPLORED_SIZE);
    }

    xmlFreeDoc(doc);

    game_autosave_pending = 0;
    timed_save_walked = 0;

    return 1;
}





#ifdef TTT
/*
  convert vol. I characters to vol. II
*/

void
game_convert(int game_id)
{
    char name[20];
    int vol;
    xmlDocPtr doc;
    xmlNodePtr root;
    xmlNodePtr node;
    Uint8 buf[10];
    int i;

    int party_size;

    snprintf(name, sizeof(name), "savegame.%d", game_id);

    doc = xmlParseFile(lotr_homedir_filename(name));
    if (doc == NULL)
        return;

    root = xmlDocGetRootElement(doc);
    if (root == NULL)
        return;

    vol = lotr_load_prop_int_default(root, "vol", 1);
    if (vol != 1)
        return;

    node = lotr_get_subnode(root, (const xmlChar *)"party", 1);
    /* give silver to Aragorn */
    character_get(0xa4)->silver = lotr_load_prop_int(node, "silver");

    party_size = lotr_load_prop_field(node, "party", buf, LOTR_PARTY_SIZE);

    node = lotr_get_subnode(root, (const xmlChar *)"characters", 1);

    character_convert(node, 0xa0);
    for (i = 0; i < party_size; ++i)
        if (buf[i] >= 0xa1 && buf[i] <= 0xa7 && buf[i] != 0xa5)
            character_convert(node, buf[i]);

    xmlFreeDoc(doc);


}
#endif







/*
  walking to a clicked spot

  A click on the map sets a goal; a breadth first search over the
  terrain cells around the party (map_can_move_to(), the same test the
  arrow keys use) finds the way, and game_leader_movement() then takes it
  one step at a time exactly as if the arrow keys were pressed, so map
  scripts fire as usual. If the goal can not be reached the party walks as
  close as it can. Keys, a dialog, a script or anything that moves the
  party stops the walk; holding the button down keeps following the
  pointer.

  A click on someone (game_walk_to_character_at) takes the shortest way to
  a cell from which they can be talked to (game_talk_near: the test of
  TALK TO WHO), following them if they move, and talks to them once the
  walk is done (gui_talk_to: as if chosen in TALK TO WHO). If there is no
  such way the party does not move: "You cannot reach <Name>." A script
  message on the way only pauses the walk, unless the script also moved
  the party.

  The search covers WALK_MAX_SIDE cells square around start and goal
  (never cells off the map); a plan visits at most that many cells, and
  is made again only when the way is blocked or the person walked to
  moves to another cell. A plain click whose goal can not be reached
  goes only as near as the box around start and goal (plus WALK_MARGIN)
  allows, not round the whole square. Plans start from the cell the
  leader stands in once the step under way ends.

  One character id can stand in several places of a map (generic people:
  a "Hobbit" in each room); only the last one placed is at the
  character's x, y, so the walk follows the one clicked by its slot in
  the map's character list (map_character_slot_at, map_slot_position).
*/

#define WALK_MARGIN 12          /* plain walks: cells beyond start and goal */
#define WALK_MAX_SIDE 160
#define WALK_LAST_X (MAP_WIDTH * 16 - 3)        /* map_can_move_to() tests */
#define WALK_LAST_Y (MAP_HEIGHT * 16 - 2)       /* cells x..x+2, y+1 */
#define WALK_MAX_PATH (WALK_MAX_SIDE * WALK_MAX_SIDE)
#define TALK_CLOSE 8            /* walk up to two cells from them ... */
#define TALK_DETOUR 8           /* ... if that is at most 8 steps more */

static int walk_active = 0;
static int travel_on = 0;       /* on a way planned by game_travel_to() */

/* HD in-between frames: game_draw_map() is called by game_next_frame(),
   which knows the next game frame of the party; the frame just shown
   (draw list generation) may be shown again part of the way there */
static int predict_next = 0;
static int between_ok = 0;
static unsigned between_generation = 0;
static int between_cost = 0;      /* ms the last in-between present took */
static int walk_follow = 0;     /* the button is still held */
/* a way over a crossing (spot_crossing()): 1 on the way to it, 2 stepping
   in; then on to its goal */
static int cross_on = 0;
static int cross_dir, cross_x, cross_y, cross_wait;
static int cross_goal_x, cross_goal_y;
static int walk_goal_x, walk_goal_y;
static int walk_spot = 0;       /* the goal is inside walk_spot_rect */
static int walk_spot_rect[4];   /* x, y, w, h in character positions */
static CommandSpot *walk_spot_target = NULL;    /* that spot: HERE there */
static int walk_door = 0;       /* it is a door: go in */
static int walk_shop_id = -1;   /* ... or talk to its seller */
static int walk_shop_slot = -1;
#define WALK_SPOT_SLACK 8       /* a blocked click this near a spot ... */
static int walk_path[WALK_MAX_PATH];    /* directions */
static int walk_path_len, walk_path_pos;
static int walk_x, walk_y;      /* cell the party should be on */
static int talk_target = -1;    /* walking to talk to this character */
static int talk_slot = -1;      /* ... the one in this map character slot */
static int talk_paused = 0;     /* a dialog interrupted that walk */


/*
  somebody on their way out (Lobelia with her key): the script has gone on,
  and for it and for saves they are gone already (map -1)
*/

int
game_is_walking_off(int id)
{
    return id >= 0 && id == walk_off_id;
}

static void
game_walk_off_end(void)
{
    /* (unless a script has put them somewhere again) */
    if (walk_off_id >= 0 && character_get(walk_off_id)->map == -1)
        map_remove_character(walk_off_id);
    walk_off_id = -1;
}

void
game_walk_off(int id, int x, int y)
{
    game_walk_off_end();
    if (!character_exists(id))
        return;
    walk_off_id = id;
    walk_off_x = x;
    walk_off_y = y;
    character_get(id)->map = -1;
}

static void
game_walk_off_frame(void)
{
    if (walk_off_id < 0)
        return;
    if (character_get(walk_off_id)->map != -1
        || !map_character_move(walk_off_id, walk_off_x, walk_off_y, 0xff))
        game_walk_off_end();
}


/* stop walking, but remember whom to talk to */
static void
game_walk_stop(void)
{
    walk_active = 0;
    walk_follow = 0;
}


void
game_walk_cancel(void)
{
    game_walk_stop();
    walk_spot_target = NULL;
    walk_door = 0;
    walk_shop_id = -1;
    talk_target = -1;
    talk_slot = -1;
    talk_paused = 0;
    travel_on = 0;
    cross_on = 0;
}


void
game_talk_cancel(void)
{
    if (talk_target >= 0 || travel_on || cross_on)
        game_walk_cancel();
}


/* where the character walked to is (character x, y); 0 if gone */
static int
game_talk_position(int *x, int *y)
{
    return talk_target >= 0
        && map_slot_position(talk_slot, talk_target, x, y);
}


/* could the leader, at character position lx, ly, talk to someone at
   x, y? The test TALK TO WHO makes (map_npc_stay_near) */
static int
game_talk_near(int lx, int ly, int x, int y)
{
    return abs(lx - x) < MAP_NEAR_DISTANCE && abs(ly - y) < MAP_NEAR_DISTANCE;
}


/* where the leader stands, or will stand once the step under way ends
   (a step takes two frames; the cell is x / 4 only when standing) */
static void
game_leader_stand(int *x, int *y)
{
    *x = leader->x;
    *y = leader->y;
    switch (leader->action) {
        case CHARACTER_LEFT:
            *x = (*x + 3) / 4 * 4 - 4;
            break;
        case CHARACTER_RIGHT:
            *x = *x / 4 * 4 + 4;
            break;
        case CHARACTER_UP:
            *y = (*y + 3) / 4 * 4 - 4;
            break;
        case CHARACTER_DOWN:
            *y = *y / 4 * 4 + 4;
            break;
    }
}


/* how far a plain walk standing at character position px, py (cell cx,
   cy) is from its goal: cells to the goal cell, or with walk_spot to the
   spot's rectangle (0 inside, where map_is_in_spot() finds the leader) */
static int
game_walk_distance(int cx, int cy, int px, int py)
{
    int dx = 0, dy = 0;

    if (!walk_spot)
        return abs(cx - walk_goal_x) + abs(cy - walk_goal_y);
    if (px < walk_spot_rect[0])
        dx = walk_spot_rect[0] - px;
    else if (px > walk_spot_rect[0] + walk_spot_rect[2])
        dx = px - walk_spot_rect[0] - walk_spot_rect[2];
    if (py < walk_spot_rect[1])
        dy = walk_spot_rect[1] - py;
    else if (py > walk_spot_rect[1] + walk_spot_rect[3])
        dy = py - walk_spot_rect[1] - walk_spot_rect[3];
    return (dx + 3) / 4 + (dy + 3) / 4;
}


static int walk_prev[WALK_MAX_PATH];    /* index of the cell we came from */
static int walk_queue[WALK_MAX_PATH];
static int walk_steps[WALK_MAX_PATH];   /* from the start */

/*
  breadth first search over the cells of the area x0, y0, w x h (cells
  off the map are never visited) from the leader, standing at character
  position lx, ly (cell sx, sy), toward the goal; for a talk walk (talk),
  toward someone at character position tx, ty. Returns the index of the
  best cell reached, its distance in *bestd: for a talk walk 2 out of
  range, 1 in range, 0 close; else the cells' distance to the goal
*/
static int
game_walk_search(int x0, int y0, int w, int h, int lx, int ly,
                 int talk, int tx, int ty, int *bestd)
{
    int sx = lx / 4, sy = ly / 4, limit = -1;
    int head = 0, tail = 0, best, d, i, c, n, x, y, px, py;
    static const int dx[4] = { -1, 1, 0, 0 };
    static const int dy[4] = { 0, 0, -1, 1 };

    for (i = 0; i < w * h; ++i)
        walk_prev[i] = -2;      /* not reached */

    c = (sy - y0) * w + (sx - x0);
    walk_prev[c] = -1;
    walk_steps[c] = 0;
    walk_queue[tail++] = c;
    best = c;
    if (talk)
        *bestd = game_talk_near(lx, ly, tx, ty) ? 0 : 2;
    else
        *bestd = game_walk_distance(sx, sy, lx, ly);

    while (head < tail && *bestd > 0) {
        c = walk_queue[head++];
        if (limit >= 0 && walk_steps[c] >= limit)
            break;              /* close is too far round: in range will do */
        for (i = 0; i < 4 && *bestd > 0; ++i) {
            x = c % w + dx[i];
            y = c / w + dy[i];
            if (x < 0 || y < 0 || x >= w || y >= h
                || x0 + x > WALK_LAST_X || y0 + y > WALK_LAST_Y)
                continue;
            n = y * w + x;
            if (walk_prev[n] != -2
                || !map_can_move_to(leader, x0 + x, y0 + y))
                continue;
            /* on thin ice only if that is where they clicked, or to get off */
            if (map_on_thin_ice(x0 + x, y0 + y)
                && (talk || !map_on_thin_ice(walk_goal_x, walk_goal_y))
                && !map_on_thin_ice(x0 + c % w, y0 + c / w))
                continue;
            walk_prev[n] = c;
            walk_steps[n] = walk_steps[c] + 1;
            walk_queue[tail++] = n;
            /* each step moves the leader by 4 */
            px = lx + 4 * (x0 + x - sx);
            py = ly + 4 * (y0 + y - sy);
            if (talk) {
                d = !game_talk_near(px, py, tx, ty) ? 2
                    : abs(px - tx) > TALK_CLOSE
                    || abs(py - ty) > TALK_CLOSE;
                if (d < 2 && limit < 0)
                    limit = walk_steps[n] + TALK_DETOUR;
            } else
                d = game_walk_distance(x0 + x, y0 + y, px, py);
            if (d < *bestd) {
                *bestd = d;
                best = n;
            }
        }
    }
    return best;
}


/*
  path from the party to the goal cell, or as near it as possible; when
  walking to someone (talk_target), the shortest path to a cell from
  which they can be talked to, or none; the way up close to them
  (TALK_CLOSE) if it is not much longer. Plans from where the leader
  stands once the step under way (if any) ends. Returns 1 if there are
  steps to take.

  A plain walk first searches the bounding box of start and goal plus
  WALK_MARGIN, then the whole WALK_MAX_SIDE square; if the goal can not be
  reached in either, it walks to the cell of the box nearest the goal (so
  no long detour toward an unreachable goal).
*/
static int
game_walk_plan(void)
{
    int lx, ly, sx, sy, tx = 0, ty = 0, talk;
    int x0, y0, w, h, bx0, by0, bx1, by1, bw = 0, bh = 0;
    int best = 0, bestd, d, i, c, n, dir;
    static const int dx[4] = { -1, 1, 0, 0 };
    static const int dy[4] = { 0, 0, -1, 1 };
    static const int dirs[4] = { CHARACTER_LEFT, CHARACTER_RIGHT,
        CHARACTER_UP, CHARACTER_DOWN
    };

    game_leader_stand(&lx, &ly);
    sx = lx / 4;
    sy = ly / 4;
    walk_path_len = walk_path_pos = 0;
    walk_x = sx;
    walk_y = sy;
    if (sx < 0 || sy < 0 || sx > WALK_LAST_X || sy > WALK_LAST_Y)
        return 0;

    talk = talk_target >= 0;
    if (talk && !game_talk_position(&tx, &ty))
        return 0;

    /* a square of WALK_MAX_SIDE cells centred on start and goal */
    if (abs(sx - walk_goal_x) >= WALK_MAX_SIDE - 8
        || abs(sy - walk_goal_y) >= WALK_MAX_SIDE - 8)
        return 0;
    w = h = WALK_MAX_SIDE;
    x0 = (sx + walk_goal_x) / 2 - WALK_MAX_SIDE / 2;
    y0 = (sy + walk_goal_y) / 2 - WALK_MAX_SIDE / 2;
    if (x0 > WALK_LAST_X + 1 - w)
        x0 = WALK_LAST_X + 1 - w;
    if (y0 > WALK_LAST_Y + 1 - h)
        y0 = WALK_LAST_Y + 1 - h;
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;

    if (talk) {
        best = game_walk_search(x0, y0, w, h, lx, ly, 1, tx, ty, &bestd);
        if (bestd > 1)
            return 0;           /* never near enough: do not walk */
    } else {
        /* the box around start and goal (as plain walks always had) */
        bx0 = (sx < walk_goal_x ? sx : walk_goal_x) - WALK_MARGIN;
        by0 = (sy < walk_goal_y ? sy : walk_goal_y) - WALK_MARGIN;
        bx1 = (sx > walk_goal_x ? sx : walk_goal_x) + WALK_MARGIN;
        by1 = (sy > walk_goal_y ? sy : walk_goal_y) + WALK_MARGIN;
        if (bx0 < 0)
            bx0 = 0;
        if (by0 < 0)
            by0 = 0;
        if (bx1 > WALK_LAST_X)
            bx1 = WALK_LAST_X;
        if (by1 > WALK_LAST_Y)
            by1 = WALK_LAST_Y;
        bw = bx1 - bx0 + 1;
        bh = by1 - by0 + 1;
        if (bw > WALK_MAX_SIDE || bh > WALK_MAX_SIDE)
            bw = bh = 0;        /* too big: the square only */

        bestd = 1;
        if (bw > 0)
            best = game_walk_search(bx0, by0, bw, bh, lx, ly, 0, 0, 0,
                                    &bestd);
        if (bestd > 0) {
            /* not in the box: a way round, further out? */
            best = game_walk_search(x0, y0, w, h, lx, ly, 0, 0, 0, &bestd);
            if (bestd > 0) {
                /* none: as near as the box allows */
                if (bw == 0)
                    return 0;
                best = game_walk_search(bx0, by0, bw, bh, lx, ly, 0, 0, 0,
                                        &bestd);
                x0 = bx0;
                y0 = by0;
                w = bw;
            }
        } else {
            x0 = bx0;
            y0 = by0;
            w = bw;
        }
    }

    /* walk back from the best cell, then reverse */
    for (c = best; walk_prev[c] >= 0; c = walk_prev[c]) {
        n = walk_prev[c];
        for (dir = 0; dir < 4; ++dir)
            if (n % w + dx[dir] == c % w && n / w + dy[dir] == c / w)
                break;
        walk_path[walk_path_len++] = dirs[dir];
    }
    for (i = 0; i < walk_path_len / 2; ++i) {
        d = walk_path[i];
        walk_path[i] = walk_path[walk_path_len - 1 - i];
        walk_path[walk_path_len - 1 - i] = d;
    }

    return walk_path_len > 0;
}


/* screen pixel sx, sy -> goal cell of the party's feet */
static int
game_walk_goal(int sx, int sy, int *gx, int *gy)
{
    int mx, my;

    if (!map_screen_to_map(sx, sy, &mx, &my))
        return 0;
    /* the feet are cells x..x+2 of row y+1, centred 12 map pixels in */
    *gx = (mx - 12) / 8;
    *gy = (my - 12) / 8;
    return *gx >= 0 && *gy >= 0;
}


CommandSpot *
game_click_door(int sx, int sy)
{
    int gx, gy, rect[4];

    if (leader == NULL || combat_get_mode()
        || !game_walk_goal(sx, sy, &gx, &gy))
        return NULL;
    return map_door_near(gx * 4 + 2, gy * 4 + 2, !map_terrain_free(gx, gy),
                         rect);
}


CommandSpot *
game_click_spot(int sx, int sy)
{
    int gx, gy, rect[4];

    if (leader == NULL || combat_get_mode()
        || !game_walk_goal(sx, sy, &gx, &gy) || map_terrain_free(gx, gy))
        return NULL;
    return map_spot_near(gx * 4 + 2, gy * 4 + 2, WALK_SPOT_SLACK, rect);
}


static int game_cross_to(int gx, int gy);

void
game_walk_to(int sx, int sy, int spots)
{
    travel_on = 0;
    cross_on = 0;
    talk_target = -1;           /* a new click: forget whom to talk to */
    talk_slot = -1;
    talk_paused = 0;
    walk_spot = 0;
    walk_door = 0;
    walk_shop_id = -1;
    walk_spot_target = NULL;
    if (leader == NULL || combat_get_mode()
        || !game_walk_goal(sx, sy, &walk_goal_x, &walk_goal_y))
        return;
    /* a click on something the party can not stand on (a sign, a door, a
       chest) next to a spot: into the spot, so its script runs as when
       walking in */
    /* the same tests as game_click_door() and game_click_spot() */
    if (spots
        && (walk_spot_target =
            map_door_near(walk_goal_x * 4 + 2, walk_goal_y * 4 + 2,
                          !map_terrain_free(walk_goal_x, walk_goal_y),
                          walk_spot_rect)) != NULL)
        walk_spot = walk_door = 1;
    else if (spots && !map_terrain_free(walk_goal_x, walk_goal_y)
        && (walk_spot_target =
            map_spot_near(walk_goal_x * 4 + 2, walk_goal_y * 4 + 2,
                          WALK_SPOT_SLACK, walk_spot_rect)) != NULL)
        walk_spot = 1;
    /* over the ford or a gap, if that is the only way */
    if (spots && !walk_spot && map_terrain_free(walk_goal_x, walk_goal_y)
        && game_cross_to(walk_goal_x, walk_goal_y))
        return;
    walk_active = 1;
    walk_follow = 1;
    walk_path_len = walk_path_pos = 0;  /* planned at the next step */
}


/*
  next step of a walk: sets one of the direction wishes; called when the
  party stands still
*/

static void
game_walk_step(int *left, int *right, int *up, int *down)
{
    int sx, sy, gx, gy, dir, nx, ny;

    /* holding the button: follow the pointer */
    if (walk_follow) {
        if (lotr_mouse_held(&sx, &sy)) {
            if (game_walk_goal(sx, sy, &gx, &gy)
                && (gx != walk_goal_x || gy != walk_goal_y)) {
                walk_spot = 0;  /* dragged off it */
                walk_door = 0;
                walk_spot_target = NULL;
                walk_goal_x = gx;
                walk_goal_y = gy;
                walk_path_len = walk_path_pos = 0;
            }
        } else {
            walk_follow = 0;
        }
    }

    /* moved by something else (a script, a teleport): stop; a walk to
       someone knows where the party is from the start */
    if ((walk_path_len > 0 || talk_target >= 0)
        && (leader->x / 4 != walk_x || leader->y / 4 != walk_y)) {
        game_walk_cancel();
        return;
    }

    /* walking to someone: plan again whenever they change cells */
    if (talk_target >= 0) {
        if (!game_talk_position(&gx, &gy)) {
            game_walk_cancel();
            return;
        }
        if (gx / 4 != walk_goal_x || gy / 4 != walk_goal_y) {
            walk_goal_x = gx / 4;
            walk_goal_y = gy / 4;
            walk_path_len = walk_path_pos = 0;
        }
    }

    if (walk_path_pos >= walk_path_len && !game_walk_plan()) {
        if (!walk_follow)
            game_walk_stop();
        return;
    }

    dir = walk_path[walk_path_pos];
    nx = walk_x + (dir == CHARACTER_LEFT ? -1 : dir == CHARACTER_RIGHT);
    ny = walk_y + (dir == CHARACTER_UP ? -1 : dir == CHARACTER_DOWN);

    /* someone stepped in the way: find another way, once */
    if (!map_can_move_to(leader, nx, ny)) {
        if (!game_walk_plan()) {
            game_walk_stop();
            return;
        }
        dir = walk_path[0];
        nx = walk_x + (dir == CHARACTER_LEFT ? -1 : dir == CHARACTER_RIGHT);
        ny = walk_y + (dir == CHARACTER_UP ? -1 : dir == CHARACTER_DOWN);
    }

    *left = dir == CHARACTER_LEFT;
    *right = dir == CHARACTER_RIGHT;
    *up = dir == CHARACTER_UP;
    *down = dir == CHARACTER_DOWN;

    walk_path_pos++;
    walk_x = nx;
    walk_y = ny;
    if (walk_path_pos >= walk_path_len && !walk_follow)
        walk_active = 0;        /* this is the last step */
}



/* "You cannot reach <Name>." */
static void
game_talk_unreachable(int id)
{
    char message[64];

    snprintf(message, sizeof(message), "You cannot reach %s.",
             character_get(id)->name);
    gui_message(message, 1);
}


int
game_walk_to_character_at(int id, int slot)
{
    int x, y, lx, ly;

    game_walk_cancel();
    if (leader == NULL || combat_get_mode())
        return 1;               /* nothing to do, nor for a walk */
    if (id == leader->id || !map_slot_position(slot, id, &x, &y)
        || game_in_party(character_get(id)))
        return 0;

    if (game_talk_near(leader->x, leader->y, x, y)) {
        gui_talk_to(id);
        return 1;
    }

    talk_target = id;
    talk_slot = slot;
    walk_goal_x = x / 4;
    walk_goal_y = y / 4;
    walk_follow = 0;
    game_leader_stand(&lx, &ly);
    if (game_talk_near(lx, ly, x, y)) {
        /* in range once the step under way ends: game_talk_arrival */
        walk_x = lx / 4;
        walk_y = ly / 4;
        return 1;
    }
    if (!game_walk_plan()) {
        /* no way to them: stay */
        game_walk_cancel();
        game_talk_unreachable(id);
        return 1;
    }
    walk_active = 1;
    return 1;
}


/* someone who sells what a spot offers: into that spot, where their goods
   are, then talk to them. Returns 0 if they sell nothing or the party is
   there already */
int
game_walk_to_shop(int id, int slot)
{
    CommandSpot *spot;
    int x, y, rect[4];

    if (leader == NULL || combat_get_mode() || game_spot_running
        || !map_slot_position(slot, id, &x, &y)
        || (spot = map_shop_spot(id, x, y, rect)) == NULL
        || spot == game_actual_spot)
        return 0;
    game_walk_cancel();
    walk_spot = 1;
    memcpy(walk_spot_rect, rect, sizeof(walk_spot_rect));
    walk_spot_target = spot;
    walk_shop_id = id;
    walk_shop_slot = slot;
    walk_goal_x = (rect[0] + rect[2] / 2) / 4;
    walk_goal_y = (rect[1] + rect[3] / 2) / 4;
    walk_active = 1;
    walk_follow = 0;
    walk_path_len = walk_path_pos = 0;
    return 1;
}


/*
  walking to someone, once no script runs and the party stands still:
  talk when the walk is done (or was interrupted) near enough, go on after
  an interruption, and give up if they cannot be reached
*/

static void
game_talk_arrival(void)
{
    int id = talk_target, x, y;

    if (id < 0 || walk_active || game_spot_running || leader == NULL
        || leader->action != CHARACTER_STAY || gui_mode())
        return;

    if (!game_talk_position(&x, &y)) {
        game_walk_cancel();     /* they left */
        return;
    }

    /* walk_x, walk_y is where the last step led (a dialog can open in the
       middle of one): anywhere else, a script moved the party */
    if (leader->x / 4 != walk_x || leader->y / 4 != walk_y) {
        game_walk_cancel();
        return;
    }

    if (game_talk_near(leader->x, leader->y, x, y)) {
        game_walk_cancel();
        gui_talk_to(id);
        return;
    }

    if (talk_paused) {
        talk_paused = 0;
    } else if (x / 4 == walk_goal_x && y / 4 == walk_goal_y) {
        /* the plan found no way (any more) */
        game_walk_cancel();
        game_talk_unreachable(id);
        return;
    }

    /* paused, or they moved after the walk ended: walk on */
    walk_goal_x = x / 4;
    walk_goal_y = y / 4;
    walk_active = 1;
    walk_follow = 0;
    walk_path_len = walk_path_pos = 0;
}


/* does the leader stand in front of the door just clicked, in spot */
static int
game_door_front(CommandSpot *spot)
{
    int w, h;

    return map_is_in_spot(leader, spot, &w, &h)
        && leader->x >= walk_spot_rect[0] - WALK_SPOT_SLACK
        && leader->x <= walk_spot_rect[0] + walk_spot_rect[2] + WALK_SPOT_SLACK
        && leader->y >= walk_spot_rect[1] - WALK_SPOT_SLACK
        && leader->y <= walk_spot_rect[1] + walk_spot_rect[3]
        + WALK_SPOT_SLACK;
}


/*
  a walk into a clicked spot (a bookshelf, a chest) ended: standing in it,
  with its script done or waiting, show what can be done there (HERE).
  Called like game_talk_arrival()
*/
static void
game_spot_arrival(void)
{
    CommandSpot *spot = walk_spot_target;
    int door = walk_door, dir, type, what;

    if (spot == NULL || walk_active || game_spot_running || leader == NULL
        || leader->action != CHARACTER_STAY || gui_mode())
        return;
    walk_spot_target = NULL;
    walk_spot = walk_door = 0;
    if (walk_shop_id >= 0) {
        int id = walk_shop_id;

        walk_shop_id = -1;
        if (game_actual_spot == spot)
            gui_talk_to(id);
        else                    /* no way in: up to them, then */
            game_walk_to_character_at(id, walk_shop_slot);
        return;
    }
    /* a script took the party elsewhere (a door): nothing more */
    if (door && game_actual_spot == spot
        && (dir = spot_door_direction(spot)) >= 0
        && leader->direction != dir
        && spot_waiting_actions(spot, &type, &what, 1) == 0) {
        /* the last step into it was sideways: face the door */
        leader->direction = dir;
        walk_spot_target = spot;
        walk_door = 1;
        game_spot_running = spot_start(spot);
    } else if (game_actual_spot == spot)
        gui_here_arrived();
    /* a locked door kept them out: what can be done in front of it (a
       key) */
    else if (door && game_actual_spot != NULL && spot->map == game_map_id
             && game_door_front(game_actual_spot))
        gui_here_arrived();
}


/*
  walking far (a click on the map overview): the steps from every cell to
  the goal are counted once, outward from the goal and over explored ground
  only, and the way down that slope is walked in legs of an ordinary walk's
  length. Doors and other spots that move the party are gone round.
*/

extern CommandSpot *map_spots[];
extern int map_num_spots;

#define TRAVEL_W (MAP_WIDTH * 16)
#define TRAVEL_H (MAP_HEIGHT * 16)
#define TRAVEL_LEG 100          /* steps; WALK_MAX_SIDE to walk round people */
#define TRAVEL_REACH 12         /* cells round the click */
#define TRAVEL_NONE 0           /* steps are counted from 2 */
#define TRAVEL_SHUT 1

static int *travel_steps = NULL;
static int *travel_queue = NULL;
static int travel_tries, travel_best;


static int
travel_free(int x, int y)
{
    return x >= 0 && y >= 0 && x <= WALK_LAST_X && y <= WALK_LAST_Y
        && map_is_explored(game_map_id, (x + 1) / 16, (y + 1) / 16)
        && map_terrain_free(x, y)
        && (!map_on_thin_ice(x, y)
            || map_on_thin_ice(leader->x / 4, leader->y / 4));
}


/* shut what would take the party elsewhere, unless they want to go there or
   stand in it */
static void
travel_shut_doors(int gx, int gy, int sx, int sy)
{
    int i, j, x, y, x0, y0, x1, y1;

    for (i = 0; i < map_num_spots; ++i) {
        CommandSpot *spot = map_spots[i];

        if (!spot->flag || spot->map != game_map_id
            || !spot_moves_on_entry(spot))
            continue;
        for (j = 5; j + 6 < spot->headersize; j += 6) {
            x0 = spot->data[j] + 0x100 * spot->data[j + 1];
            y0 = spot->data[j + 2] + 0x100 * spot->data[j + 3];
            x1 = (x0 + spot->data[j + 4]) / 4;
            y1 = (y0 + spot->data[j + 5]) / 4;
            x0 /= 4;
            y0 /= 4;
            if ((gx >= x0 && gx <= x1 && gy >= y0 && gy <= y1)
                || (sx >= x0 && sx <= x1 && sy >= y0 && sy <= y1))
                continue;
            for (y = y0; y <= y1 && y < TRAVEL_H; ++y)
                for (x = x0; x <= x1 && x < TRAVEL_W; ++x)
                    if (travel_steps[y * TRAVEL_W + x] == TRAVEL_NONE)
                        travel_steps[y * TRAVEL_W + x] = TRAVEL_SHUT;
        }
    }
}


/* count the steps to the goal cell, until the leader's cell is reached */
static int
travel_plan(int gx, int gy, int sx, int sy)
{
    static const int dx[4] = { -1, 1, 0, 0 }, dy[4] = { 0, 0, -1, 1 };
    int head = 0, tail = 0, i, x, y, c, n;

    travel_steps[gy * TRAVEL_W + gx] = 2;
    travel_queue[tail++] = gy * TRAVEL_W + gx;
    while (head < tail) {
        c = travel_queue[head++];
        if (c == sy * TRAVEL_W + sx)
            return 1;
        for (i = 0; i < 4; ++i) {
            x = c % TRAVEL_W + dx[i];
            y = c / TRAVEL_W + dy[i];
            n = y * TRAVEL_W + x;
            /* (the party may stand where nobody could walk to) */
            if (x < 0 || y < 0 || x >= TRAVEL_W || y >= TRAVEL_H
                || travel_steps[n] != TRAVEL_NONE
                || (n != sy * TRAVEL_W + sx && !travel_free(x, y)))
                continue;
            travel_steps[n] = travel_steps[c] + 1;
            travel_queue[tail++] = n;
        }
    }
    return 0;
}


#define TRAVEL_SIZE (TRAVEL_W * TRAVEL_H * sizeof(int))

static void
travel_room(void)
{
    if (travel_steps == NULL) {
        travel_steps = lotr_malloc(TRAVEL_SIZE);
        travel_queue = lotr_malloc(TRAVEL_SIZE);
    }
}

static void
travel_begin(void)
{
    travel_on = 1;
    travel_tries = 0;
    travel_best = TRAVEL_W * TRAVEL_H;
}


/*
  crossings: spots that carry the party over water or a gap when they step
  in from one side. The steps from the goal are counted (travel_steps), and
  the leader's cell is not among them: is there a crossing that lands them
  there? Then the way to the cell before it is planned, game_cross_frame()
  steps in and goes on to the goal from the other side
*/

#define CROSS_MAX 24
#define CROSS_NEAR 80           /* steps to it, for a click on the screen */

static int
travel_cross(int gx, int gy, int sx, int sy)
{
    struct {
        int x, y, dir, cost;
    } way[CROSS_MAX], w;
    int ways = 0, i, j, k, n, x, y, x0, y0, x1, y1, dir, dx, dy, lx, ly;
    int px, py, steps;

    for (i = 0; i < map_num_spots; ++i) {
        CommandSpot *spot = map_spots[i];

        if (!spot->flag || spot->map != game_map_id)
            continue;
        for (n = 0; spot_crossing(spot, n, &dir, &dx, &dy); ++n)
            for (j = 5; j + 6 < spot->headersize; j += 6) {
                /* the cells a leader standing on whole cells is in it */
                x0 = spot->data[j] + 0x100 * spot->data[j + 1];
                y0 = spot->data[j + 2] + 0x100 * spot->data[j + 3];
                x1 = (x0 + spot->data[j + 4]) / 4;
                y1 = (y0 + spot->data[j + 5]) / 4;
                x0 = (x0 + 3) / 4;
                y0 = (y0 + 3) / 4;
                /* the best cell of the edge they step in over */
                w.cost = -1;
                for (y = y0; y <= y1; ++y)
                    for (x = x0; x <= x1; ++x) {
                        if ((dir == CHARACTER_LEFT && x != x1)
                            || (dir == CHARACTER_RIGHT && x != x0)
                            || (dir == CHARACTER_UP && y != y1)
                            || (dir == CHARACTER_DOWN && y != y0))
                            continue;
                        px = x + (dir == CHARACTER_LEFT)
                            - (dir == CHARACTER_RIGHT);
                        py = y + (dir == CHARACTER_UP)
                            - (dir == CHARACTER_DOWN);
                        lx = x + dx / 4;
                        ly = y + dy / 4;
                        if (lx < 0 || ly < 0 || lx > WALK_LAST_X
                            || ly > WALK_LAST_Y || !travel_free(x, y)
                            || !travel_free(px, py))
                            continue;
                        steps = travel_steps[ly * TRAVEL_W + lx];
                        if (steps < 2)
                            continue;
                        steps += abs(px - sx) + abs(py - sy);
                        if (w.cost < 0 || steps < w.cost) {
                            w.x = px;
                            w.y = py;
                            w.dir = dir;
                            w.cost = steps;
                        }
                    }
                if (w.cost < 0 || ways == CROSS_MAX)
                    continue;
                for (k = ways++; k > 0 && way[k - 1].cost > w.cost; --k)
                    way[k] = way[k - 1];
                way[k] = w;
            }
    }

    for (k = 0; k < ways; ++k) {
        memset(travel_steps, 0, TRAVEL_SIZE);
        travel_shut_doors(way[k].x, way[k].y, sx, sy);
        if (!travel_plan(way[k].x, way[k].y, sx, sy))
            continue;
        cross_on = 1;
        cross_wait = 0;
        cross_dir = way[k].dir;
        cross_x = way[k].x;
        cross_y = way[k].y;
        cross_goal_x = gx;
        cross_goal_y = gy;
        travel_begin();
        return 1;
    }
    return 0;
}


/* a click on ground that can only be reached over a crossing */
static int
game_cross_to(int gx, int gy)
{
    int i, sx, sy, dir, dx, dy;

    if (gui_mode() || game_spot_running)
        return 0;
    for (i = 0; i < map_num_spots; ++i)
        if (map_spots[i]->flag && map_spots[i]->map == game_map_id
            && spot_crossing(map_spots[i], 0, &dir, &dx, &dy))
            break;
    game_leader_stand(&sx, &sy);
    sx /= 4;
    sy /= 4;
    if (i == map_num_spots || sx < 0 || sy < 0 || sx > WALK_LAST_X
        || sy > WALK_LAST_Y || !travel_free(gx, gy))
        return 0;
    travel_room();
    memset(travel_steps, 0, TRAVEL_SIZE);
    if (travel_plan(gx, gy, sx, sy) || !travel_cross(gx, gy, sx, sy))
        return 0;
    if (travel_steps[sy * TRAVEL_W + sx] > CROSS_NEAR) {
        travel_on = cross_on = 0;       /* no trek for a click nearby */
        return 0;
    }
    return 1;
}


int
game_travel_to(int mx, int my)
{
    int gx, gy, sx, sy, r, x, y, pass, tried = 0, found = 0;

    game_walk_cancel();
    if (leader == NULL || combat_get_mode() || game_spot_running)
        return 0;
    travel_room();
    /* the feet, as game_walk_goal() */
    gx = (mx - 12) / 8;
    gy = (my - 12) / 8;
    game_leader_stand(&sx, &sy);
    sx /= 4;
    sy /= 4;
    if (sx < 0 || sy < 0 || sx > WALK_LAST_X || sy > WALK_LAST_Y)
        return 0;

    /* the free cell nearest the click: is there only a way over a crossing? */
    for (r = 0; r <= TRAVEL_REACH && !found; ++r)
        for (y = gy - r; y <= gy + r && !found; ++y)
            for (x = gx - r; x <= gx + r && !found;
                 x += abs(y - gy) == r || r == 0 ? 1 : 2 * r)
                if (travel_free(x, y)) {
                    found = 1;
                    memset(travel_steps, 0, TRAVEL_SIZE);
                    if (!travel_plan(x, y, sx, sy)
                        && travel_cross(x, y, sx, sy))
                        return 1;
                }

    for (pass = 0; pass < 2; ++pass) {
        /* the free cell nearest the click that can be walked to */
        memset(travel_steps, 0, TRAVEL_SIZE);
        if (pass == 0)
            travel_shut_doors(gx, gy, sx, sy);
        for (r = 0; r <= TRAVEL_REACH && tried < 24; ++r)
            for (y = gy - r; y <= gy + r; ++y)
                for (x = gx - r; x <= gx + r;
                     x += abs(y - gy) == r || r == 0 ? 1 : 2 * r)
                    if (travel_free(x, y)
                        && travel_steps[y * TRAVEL_W + x] == TRAVEL_NONE) {
                        ++tried;
                        if (travel_plan(x, y, sx, sy)) {
                            travel_begin();
                            return 1;
                        }
                    }
    }

    return 0;
}


/* before the crossing: step in; carried over: on to the goal */
static void
game_cross_frame(void)
{
    int x, y, gx, gy;

    if (!cross_on || travel_on || walk_active || game_spot_running
        || leader == NULL || leader->action != CHARACTER_STAY || gui_mode())
        return;
    x = leader->x / 4;
    y = leader->y / 4;
    if (cross_on == 1) {
        if (x != cross_x || y != cross_y) {
            cross_on = 0;       /* did not get there */
            return;
        }
        cross_on = 2;
        walk_x = x;
        walk_y = y;
        walk_path[0] = cross_dir;
        walk_path_len = 1;
        walk_path_pos = 0;
        walk_goal_x = x + (cross_dir == CHARACTER_RIGHT)
            - (cross_dir == CHARACTER_LEFT);
        walk_goal_y = y + (cross_dir == CHARACTER_DOWN)
            - (cross_dir == CHARACTER_UP);
        walk_spot = walk_door = 0;
        walk_spot_target = NULL;
        walk_shop_id = -1;
        walk_follow = 0;
        walk_active = 1;
        return;
    }
    if (abs(x - cross_x) + abs(y - cross_y) <= 2) {
        /* the script starts once they stand in it, or keeps them here */
        if (++cross_wait > 6)
            cross_on = 0;
        return;
    }
    gx = cross_goal_x;
    gy = cross_goal_y;
    game_walk_cancel();
    memset(travel_steps, 0, TRAVEL_SIZE);
    travel_shut_doors(gx, gy, x, y);
    if (travel_plan(gx, gy, x, y))
        travel_begin();
}


/* the next leg, when the last one is walked or was interrupted */
static void
game_travel_frame(void)
{
    static const int dx[4] = { -1, 1, 0, 0 }, dy[4] = { 0, 0, -1, 1 };
    static const int dirs[4] = { CHARACTER_LEFT, CHARACTER_RIGHT,
        CHARACTER_UP, CHARACTER_DOWN
    };
    int x, y, c, i, k, dir = 0;

    if (!travel_on || walk_active || game_spot_running || leader == NULL
        || leader->action != CHARACTER_STAY || gui_mode())
        return;

    x = leader->x / 4;
    y = leader->y / 4;
    c = y * TRAVEL_W + x;
    if (travel_steps[c] <= 2) {
        travel_on = 0;          /* there, or off the way */
        return;
    }
    /* somebody stands in the way: a few tries */
    if (travel_steps[c] < travel_best) {
        travel_best = travel_steps[c];
        travel_tries = 0;
    } else if (++travel_tries > 20) {
        travel_on = 0;
        return;
    }

    walk_x = x;
    walk_y = y;
    walk_path_len = walk_path_pos = 0;
    while (walk_path_len < TRAVEL_LEG && travel_steps[c] > 2) {
        /* straight on where that is as short */
        for (k = 0; k < 4; ++k) {
            i = (dir + k) % 4;
            if (x + dx[i] >= 0 && x + dx[i] < TRAVEL_W && y + dy[i] >= 0
                && y + dy[i] < TRAVEL_H
                && travel_steps[c + dy[i] * TRAVEL_W + dx[i]]
                == travel_steps[c] - 1)
                break;
        }
        if (k == 4)
            break;
        dir = i;
        x += dx[i];
        y += dy[i];
        c = y * TRAVEL_W + x;
        walk_path[walk_path_len++] = dirs[i];
    }
    if (walk_path_len == 0) {
        travel_on = 0;
        return;
    }
    /* (round somebody in the way: an ordinary walk to the leg's end, which
       must be within its reach) */
    walk_goal_x = x;
    walk_goal_y = y;
    walk_spot = walk_door = 0;
    walk_spot_target = NULL;
    walk_shop_id = -1;
    walk_follow = 0;
    walk_active = 1;
}


/*
  how often the game saves by itself, in ticks of walking; 0 never
*/

static int
game_timed_save_ticks(void)
{
    char v[16];
    int minutes = 3;

    if (timed_save_ticks < 0) {
        if (lotr_setting_get("timed_saves", v, sizeof(v)))
            minutes = atoi(v);
        if (minutes < 0 || minutes > 600)
            minutes = 0;
        timed_save_ticks = minutes * (60000 / FRAME_TIME);
    }
    return timed_save_ticks;
}



/*
  the party has just walked into a spot whose script can start a fight:
  save the game as it was a step earlier, so that who loads it can still
  get ready, or turn back
*/

static void
game_fight_save(CommandSpot *spot)
{
    static const int dx[4] = { 0, 4, 0, -4 }, dy[4] = { -4, 0, 4, 0 };
    int flags, type, what, x = leader->x, y = leader->y;
    int walked = timed_save_walked;

    if (spot == NULL || game_timed_save_ticks() == 0)
        return;
    spot_scan(spot, &flags, &type, &what, 1);
    if (!(flags & SPOT_SCAN_FIGHT) || !game_can_save() || gui_game_over()
        || walk_off_id >= 0)
        return;

    leader->x -= dx[leader->direction & 3];
    leader->y -= dy[leader->direction & 3];
    if (!map_terrain_free(leader->x / 4, leader->y / 4)
        || map_get_spot(leader) == spot) {
        leader->x = x;
        leader->y = y;
    }
    game_save(GAME_SLOT_FIGHT);
    leader->x = x;
    leader->y = y;
    timed_save_walked = walked;
}


/*
  parse keyboard movement input
*/


void
game_leader_movement(void)
{

    int w, h;
    CommandSpot *spot;
    int left, right, up, down;

    if (leader == NULL || leader->action != CHARACTER_STAY)
        return;

#ifdef DEMO
    if (demo_state < 0x100)
        return;
#endif

#ifdef ENABLE_CHEATS
    if (lotr_key_shift() || lotr_key_ctrl())
#else
    if (0)
#endif
    {
        if (lotr_key_ctrl()) {
            if (lotr_key_left() && leader->x >= 4)
                leader->x -= 4;
            if (lotr_key_right() && leader->x < MAP_WIDTH * 16 * 4 - 20)
                leader->x += 4;
            if (lotr_key_up() && leader->y >= 4)
                leader->y -= 4;
            if (lotr_key_down() && leader->y < MAP_HEIGHT * 16 * 4 - 20)
                leader->y += 4;
            map_character_update(leader);
        } else {
            if (lotr_key_left() && leader->x >= 0x20)
                leader->x -= 0x20;
            if (lotr_key_right()
                && leader->x < MAP_WIDTH * 16 * 4 - 20 - 0x20)
                leader->x += 0x20;
            if (lotr_key_up() && leader->y >= 0x20)
                leader->y -= 0x20;
            if (lotr_key_down()
                && leader->y < MAP_HEIGHT * 16 * 4 - 20 - 0x20)
                leader->y += 0x20;
            map_character_update(leader);
        }
    } else {

        if (!map_is_in_spot(leader, game_actual_spot, &w, &h))
            game_actual_spot = NULL;

#ifndef DEMO
        spot = map_get_spot(leader);
#else
        spot = NULL;
#endif

        if (game_actual_spot != spot) {
            game_timer = -1;

            game_actual_spot = spot;

            if (gui_if_show_spots())
                spot_print(game_actual_spot);

            /* on the way in: no "You are in front of the door" */
            if (walk_door && walk_spot_target != NULL && spot != NULL
                && spot != walk_spot_target
                && walk_spot_target->map == game_map_id
                && game_door_front(spot) && spot_start_quiet(spot))
                game_spot_running = 0;
            else {
                game_fight_save(spot);
                game_spot_running = spot_start(game_actual_spot);
            }

        }

        /* arrow keys, or the next step of a walk to a clicked spot */
        left = lotr_key_left();
        right = lotr_key_right();
        up = lotr_key_up();
        down = lotr_key_down();
        if (left || right || up || down)
            game_walk_cancel();
        else if (walk_active && !game_spot_running)
            game_walk_step(&left, &right, &up, &down);

        if (left
            && map_can_move_to(leader, leader->x / 4 - 1, leader->y / 4))
            character_move_left(leader);

        if (right
            && map_can_move_to(leader, leader->x / 4 + 1, leader->y / 4))
            character_move_right(leader);

        if (up
            && map_can_move_to(leader, leader->x / 4, leader->y / 4 - 1))
            character_move_up(leader);

        if (down
            && map_can_move_to(leader, leader->x / 4, leader->y / 4 + 1))
            character_move_down(leader);

        if (leader->action != CHARACTER_STAY && game_actual_spot != NULL)
            spot_action(game_actual_spot, SPOT_ACTION_MOVE, leader->action,
                        0xff);


    }

}








/*
  the ways to the leader: steps from each cell round them, over ground the
  party can walk on (people in the way who are not in the party count as
  walls). Searched outward from the leader only until everyone in the party
  who stands is reached, so in the open it is a handful of cells
*/

#define FOLLOW_STEPS 40         /* further than this is no way */
#define FOLLOW_SIDE  (2 * FOLLOW_STEPS + 1)
#define FOLLOW_FAR   0x7fff
#define FOLLOW_ROUND 6          /* steps; with nothing between, someone who
                                   need not come nearer is within this */

static short follow_steps[FOLLOW_SIDE * FOLLOW_SIDE];
static int follow_x0, follow_y0;

static int
game_follow_steps(int x, int y)
{
    x -= follow_x0;
    y -= follow_y0;
    if (x < 0 || y < 0 || x >= FOLLOW_SIDE || y >= FOLLOW_SIDE)
        return FOLLOW_FAR;
    return follow_steps[y * FOLLOW_SIDE + x];
}


static void
game_follow_search(void)
{
    static short queue[FOLLOW_SIDE * FOLLOW_SIDE];
    static const int dx[4] = { -1, 1, 0, 0 };
    static const int dy[4] = { 0, 0, -1, 1 };
    int head = 0, tail = 0, i, c, n, x, y, lx, ly, left = 0;

    for (i = 0; i < FOLLOW_SIDE * FOLLOW_SIDE; ++i)
        follow_steps[i] = FOLLOW_FAR;
    game_leader_stand(&lx, &ly);
    follow_x0 = lx / 4 - FOLLOW_STEPS;
    follow_y0 = ly / 4 - FOLLOW_STEPS;
    for (i = 0; i < game_party_size; ++i)
        if (game_party[i] != leader
            && game_party[i]->action == CHARACTER_STAY)
            ++left;

    c = FOLLOW_STEPS * FOLLOW_SIDE + FOLLOW_STEPS;
    follow_steps[c] = 0;
    queue[tail++] = (short) c;
    while (head < tail) {
        c = queue[head++];
        x = c % FOLLOW_SIDE;
        y = c / FOLLOW_SIDE;
        for (i = 0; i < game_party_size; ++i)
            if (game_party[i] != leader
                && game_party[i]->action == CHARACTER_STAY
                && game_party[i]->x / 4 == follow_x0 + x
                && game_party[i]->y / 4 == follow_y0 + y)
                --left;
        if (left <= 0)
            break;
        if (follow_steps[c] >= FOLLOW_STEPS)
            continue;
        for (i = 0; i < 4; ++i) {
            int mx = follow_x0 + x + dx[i], my = follow_y0 + y + dy[i];

            if (x + dx[i] < 0 || y + dy[i] < 0 || x + dx[i] >= FOLLOW_SIDE
                || y + dy[i] >= FOLLOW_SIDE || mx < 0 || my < 0
                || mx > WALK_LAST_X || my > WALK_LAST_Y)
                continue;
            n = c + dy[i] * FOLLOW_SIDE + dx[i];
            if (follow_steps[n] != FOLLOW_FAR
                || !map_can_move_to(leader, mx, my))
                continue;
            follow_steps[n] = follow_steps[c] + 1;
            queue[tail++] = (short) n;
        }
    }
}


/*
  nobody in the party stands on anybody else: on the way to the leader
  those behind wait until who is ahead of them is FOLLOW_APART cells away,
  and once the leader stands still, who is too close to someone steps aside.
  The first on the way never waits, so nobody is held up for good
*/

#define FOLLOW_APART (game_party_size > 5 ? 2 : 3)
#define FOLLOW_LEADER_APART 2   /* where following stops */
#define FOLLOW_STILL 4          /* game frames the leader stands before */
#define ASIDE_STEPS  8          /* so far to step aside */
#define ASIDE_SIDE   (2 * ASIDE_STEPS + 1)

static int follow_still;

/* where they are going when they step aside, in cells */
static struct {
    Character *who;
    int x, y;
} follow_aside[LOTR_PARTY_SIZE];


/* the cell someone stands on, or is about to */
static void
game_follow_cell(int i, int *x, int *y)
{
    const Character *c = game_party[i];

    if (follow_aside[i].who == c) {
        *x = follow_aside[i].x;
        *y = follow_aside[i].y;
        return;
    }
    *x = (c->x + (c->action == CHARACTER_LEFT ? 3 : 0)) / 4
        + (c->action == CHARACTER_RIGHT) - (c->action == CHARACTER_LEFT);
    *y = (c->y + (c->action == CHARACTER_UP ? 3 : 0)) / 4
        + (c->action == CHARACTER_DOWN) - (c->action == CHARACTER_UP);
}


static int
game_follow_apart(int i, int x, int y)
{
    int cx, cy;

    game_follow_cell(i, &cx, &cy);
    return SDL_max(abs(cx - x), abs(cy - y));
}


/* would party member i, steps from the leader, be too close to another at
   x, y? */
static int
game_follow_waits(int i, int steps, int x, int y)
{
    int j, cx, cy, other;

    for (j = 0; j < game_party_size; ++j) {
        if (j == i || game_party[j] == leader
            || game_follow_apart(j, x, y) >= FOLLOW_APART)
            continue;
        /* near a leader who stands, everybody counts, or two would take
           turns; on the way only who is ahead */
        if (follow_still >= FOLLOW_STILL && steps <= 2 * FOLLOW_ROUND)
            return 1;
        game_follow_cell(j, &cx, &cy);
        other = game_follow_steps(cx, cy);
        if (other < steps || (other == steps && j < i))
            return 1;
    }
    return 0;
}


/* is there room for party member i at x, y? (all: beside everybody, not
   only those who do not make way for them) */
static int
game_follow_room(int i, int x, int y, int all)
{
    int j;

    if (SDL_max(abs(leader->x - 4 * x), abs(leader->y - 4 * y))
        < 4 * FOLLOW_LEADER_APART)
        return 0;
    for (j = 0; j < game_party_size; ++j)
        if (game_party[j] != leader && (all ? j != i : j < i)
            && game_follow_apart(j, x, y) < FOLLOW_APART)
            return 0;
    return 1;
}


/* someone who stands too close to another: a step towards the nearest
   ground with room, through the party if need be */
static void
game_follow_aside(int i)
{
    static const int dx[4] = { -1, 1, 0, 0 };
    static const int dy[4] = { 0, 0, -1, 1 };
    signed char from[ASIDE_SIDE * ASIDE_SIDE];
    short queue[ASIDE_SIDE * ASIDE_SIDE];
    Character *c = game_party[i];
    int x0 = c->x / 4 - ASIDE_STEPS, y0 = c->y / 4 - ASIDE_STEPS;
    int head = 0, tail = 0, start = ASIDE_STEPS * ASIDE_SIDE + ASIDE_STEPS;
    int at, k, n, x, y;

    follow_aside[i].who = NULL;
    if (game_follow_room(i, c->x / 4, c->y / 4, 0))
        return;

    memset(from, -1, sizeof(from));
    from[start] = 4;
    queue[tail++] = (short) start;
    while (head < tail) {
        at = queue[head++];
        x = at % ASIDE_SIDE;
        y = at / ASIDE_SIDE;
        if (at != start && game_follow_room(i, x0 + x, y0 + y, 1)) {
            follow_aside[i].who = c;
            follow_aside[i].x = x0 + x;
            follow_aside[i].y = y0 + y;
            while (at != start) {
                k = from[at];
                at -= dy[k] * ASIDE_SIDE + dx[k];
            }
            if (k == 0)
                character_move_left(c);
            else if (k == 1)
                character_move_right(c);
            else if (k == 2)
                character_move_up(c);
            else
                character_move_down(c);
            return;
        }
        for (k = 0; k < 4; ++k) {
            int nx = x + dx[k], ny = y + dy[k];

            if (nx < 0 || ny < 0 || nx >= ASIDE_SIDE || ny >= ASIDE_SIDE
                || x0 + nx < 0 || y0 + ny < 0 || x0 + nx > WALK_LAST_X
                || y0 + ny > WALK_LAST_Y)
                continue;
            n = ny * ASIDE_SIDE + nx;
            if (from[n] >= 0 || !map_can_move_to(leader, x0 + nx, y0 + ny))
                continue;
            from[n] = (signed char) k;
            queue[tail++] = (short) n;
        }
    }
}


/* a step of someone standing along the way to the leader, the longer
   distance first; 0 if there is no way */
static int
game_follow_step(int i)
{
    Character *c = game_party[i];
    int x = c->x / 4, y = c->y / 4, steps = game_follow_steps(x, y);
    int dx = leader->x - c->x, dy = leader->y - c->y, k, way = 0;
    int across = dx > 0 ? CHARACTER_RIGHT : CHARACTER_LEFT;
    int along = dy < 0 ? CHARACTER_UP : CHARACTER_DOWN;
    int order[4];

    order[0] = abs(dx) > abs(dy) ? across : along;
    order[1] = abs(dx) > abs(dy) ? along : across;
    order[2] = order[1] == CHARACTER_UP ? CHARACTER_DOWN
        : order[1] == CHARACTER_DOWN ? CHARACTER_UP
        : order[1] == CHARACTER_LEFT ? CHARACTER_RIGHT : CHARACTER_LEFT;
    order[3] = order[0] == CHARACTER_UP ? CHARACTER_DOWN
        : order[0] == CHARACTER_DOWN ? CHARACTER_UP
        : order[0] == CHARACTER_LEFT ? CHARACTER_RIGHT : CHARACTER_LEFT;

    for (k = 0; k < 4; ++k) {
        int nx = x + (order[k] == CHARACTER_RIGHT)
            - (order[k] == CHARACTER_LEFT);
        int ny = y + (order[k] == CHARACTER_DOWN)
            - (order[k] == CHARACTER_UP);

        if (game_follow_steps(nx, ny) >= steps)
            continue;
        way = 1;
        if (map_can_move_to(c, nx, ny)
            && !game_follow_waits(i, steps, nx, ny)) {
            switch (order[k]) {
                case CHARACTER_LEFT:
                    character_move_left(c);
                    break;
                case CHARACTER_RIGHT:
                    character_move_right(c);
                    break;
                case CHARACTER_UP:
                    character_move_up(c);
                    break;
                default:
                    character_move_down(c);
            }
            break;
        }
    }
    return way || steps != FOLLOW_FAR;
}


/*
  all party charcaters follow the leader
*/


void
game_follow_leader(void)
{

    int i, searched = 0;

    if (!game_follow)
        return;

    if (leader->action != CHARACTER_STAY || walk_active) {
        follow_still = 0;
        memset(follow_aside, 0, sizeof(follow_aside));
    } else if (follow_still < FOLLOW_STILL)
        ++follow_still;

    for (i = 0; i < game_party_size; ++i) {
        if (game_party[i] == leader)
            continue;

        character_frame(game_party[i]);

        /* (first, or it and walking up to the leader would take turns) */
        if (game_party[i]->action == CHARACTER_STAY
            && follow_still >= FOLLOW_STILL)
            game_follow_aside(i);

        if (game_party[i]->action == CHARACTER_STAY
            && (game_party[i]->x != leader->x
                || game_party[i]->y != leader->y)) {
            int away = abs(game_party[i]->x - leader->x) > 8
                || abs(game_party[i]->y - leader->y) > 8;
            int steps;

            if (!searched)
                game_follow_search();
            searched = 1;
            steps = game_follow_steps(game_party[i]->x / 4,
                                      game_party[i]->y / 4);

            /* near, but round a wall, counts as far */
            if ((away || (steps > FOLLOW_ROUND && steps != FOLLOW_FAR))
                && !game_follow_step(i)
                && (abs(game_party[i]->x - leader->x) > 4 * 16
                    || abs(game_party[i]->y - leader->y) > 4 * 8)) {
                /* no way to walk there */
                game_party[i]->x = leader->x;
                game_party[i]->y = leader->y;
                game_party[i]->direction = leader->direction;
                map_character_update(game_party[i]);
            }
        }
    }

}




#ifdef DEMO
void demo_frame(void);
#endif


/*
  save by the clock, while nothing goes on
*/

static void
game_timed_save(void)
{
    if (game_timed_save_ticks() == 0)
        return;
    if (leader->action != CHARACTER_STAY)
        ++timed_save_walked;
    else if (timed_save_walked >= timed_save_ticks && game_can_save()
             && walk_off_id < 0)
        game_save(GAME_SLOT_TIMED);
}



/*
  the program is about to end: what was walked since the last save goes to
  the timed one, unless it is hardly anything
*/

void
game_closing(void)
{
    if (game_timed_save_ticks() == 0 || !game_can_save() || gui_game_over()
        || timed_save_walked < CLOSING_SAVE_WALKED)
        return;
    game_save(GAME_SLOT_TIMED);
}


static void game_frame(void);

/*
  proceed to the next game frame
*/

static jmp_buf frame_start;
static int frame_running = 0;

void
game_next_frame(void)
{
    /* game_leave_frame() comes back here */
    if (setjmp(frame_start) == 0) {
        frame_running = 1;
        game_frame();
    }
    frame_running = 0;
}


int
game_can_leave_frame(void)
{
    return frame_running;
}


/*
  the party is dead and a game was loaded: drop the script or the fight they
  died in, wherever in it we are, and go on with the next frame
*/

void
game_leave_frame(void)
{
    if (frame_running)
        longjmp(frame_start, 1);
}


static void
game_frame(void)
{
    int map_shown = 0;

    between_ok = 0;
    note_frame();
    gui_look_frame();
    if (combat_get_mode())
        game_talk_cancel();

    predict_next = combat_get_mode();
    if (combat_frame()) {
        predict_next = 0;
        /* the fight screen moves as smoothly as the map */
        map_shown = fight_ui_on() && gui_mode() == MAIN_MENU;
        goto end_next_frame;
    }
    predict_next = 0;

    if (game_spot_running && !gui_mode() && spot_pausing()) {
        /* no menus in the middle of a script; Space or a click goes on */
        int key = lotr_get_key(), x, y;

        if (lotr_get_mouse(&x, &y) || key == ' ' || key == KEY_ENTER
            || key == 27)
            spot_pause_end();
    } else if (gui_frame()) {
        /* a dialog stops a walk; one to talk to someone only pauses */
        if (talk_target >= 0 && (walk_active || talk_paused))
            talk_paused = 1;
        /* so does a script's message on the way into a clicked spot (a
           porch in front of the door clicked); moved meanwhile, the walk
           stops (game_walk_step) */
        if ((walk_spot || travel_on) && walk_active
            && (game_spot_running || gui_mode() == DIALOG_MESSAGE
                || gui_mode() == DIALOG_PARAGRAPH))
            walk_follow = 0;
        else
            game_walk_stop();
        goto end_next_frame;
    }

    if (game_actual_spot == NULL)
        game_spot_running = 0;

    game_walk_off_frame();

#ifdef DEMO
    if (demo_state < 0x100) {
        demo_frame();
        if (!gui_mode())
            game_draw_map();
        goto end_next_frame;
    }
#endif

    if (!game_spot_running) {
        if (leader == NULL)
            goto end_next_frame;

        /* autosave once the scripts that brought us to a new map are done */
        if (game_autosave_pending && game_can_save()) {
            game_autosave_pending = 0;
            game_save(GAME_SLOT_AUTO);
        }
        game_timed_save();

        if (game_timer > 0) {
            game_timer--;
            if (game_timer == 0 && game_actual_spot != NULL)
                spot_action(game_actual_spot, SPOT_ACTION_TIMER, 0xff, 0xff);
        }

        character_frame(leader);

#ifdef TTT
        if (leader->action == CHARACTER_STAY)
#ifdef ENABLE_CHEATS
            if (!lotr_key_shift() && !lotr_key_ctrl())
#endif
            {
                int terrain;
                int building;
                terrain = terrain_get(leader->x / 4 + 2, leader->y / 4 + 1);
                if (terrain != TERRAIN_DOWN &&
                    terrain != TERRAIN_UP && terrain != TERRAIN_STAIRS_DOWN)
                    terrain =
                        terrain_get(leader->x / 4 + 1, leader->y / 4 + 1);
                if (terrain != TERRAIN_DOWN && terrain != TERRAIN_UP
                    && terrain != TERRAIN_STAIRS_DOWN)
                    terrain = terrain_get(leader->x / 4, leader->y / 4 + 1);

                building = map_get_building_id();


                if (building == -1) {
                    if (terrain == TERRAIN_DOWN) {
                        building =
                            map_get_building(game_map_id, leader->x,
                                             leader->y);
                        if (building != -1) {
                            int x, y;
                            map_enter_building(building);
                            for (y = 0; y < BUILDING_HEIGHT * 4; ++y)
                                for (x = 0; x < BUILDING_WIDTH * 4; ++x)
                                    if (terrain_get(x, y) == TERRAIN_UP)
                                        goto exit_found;
exit_found:
                            if (terrain_free(x - 1, y) &&
                                terrain_free(x - 1, y + 1) &&
                                terrain_get(x, y + 1) == TERRAIN_UP)
                                game_leader_teleport(0, x * 4 - 8, y * 4 + 8,
                                                     0xff, 0xff);
                            else
                                game_leader_teleport(0, x * 4 + 12,
                                                     y * 4 - 8, 0xff, 0xff);
                        }
                    }
                } else {
                    if (terrain == TERRAIN_DOWN)
                        game_leader_teleport(1, 0, 32 * 4 * 4, 0xff, 0xff);

                    if (terrain == TERRAIN_STAIRS_DOWN && leader->y > 0x200)
                        game_leader_teleport(1, 0, -32 * 4 * 4, 0xff, 0xff);

                    if (terrain == TERRAIN_UP) {
                        int x, y;
                        map_exit_building();
                        map_building_enter_coords(building, &x, &y);
                        game_leader_teleport(0, x, y, 0xff, 0xff);
                    }
                }
            }
#endif

        if (game_moving) {
            game_travel_frame();
            game_cross_frame();
            game_leader_movement();
            game_follow_leader();
        }

        game_talk_arrival();
        game_spot_arrival();

    } else {                    /* if( !game_spot_running  ) */

        game_spot_running = spot_continue(game_actual_spot);
        /* it told of things to take, or waits for something the party has */
        if (!game_spot_running && !gui_mode() && !combat_get_mode())
            gui_script_rests();
    }

    if (!gui_mode()) {
        predict_next = !game_spot_running;
        game_draw_map();
        predict_next = 0;
        map_shown = !game_spot_running;
#ifndef TTT
        if (map_shown && !combat_get_mode())
            game_ring_weighs();
#endif
    }

end_next_frame:

    map_animate_frame();
    lotr_hd_idle_actions(map_shown && !combat_get_mode());
    gui_hover_begin(map_shown);
    graphics_update_screen();
    gui_hover_end();

    /* also while nothing moves but a live 3D character on screen, which
       animates by itself (standing) */
    if (map_shown && (drawlist_moving() || lotr_hd_animating())) {
        between_ok = 1;
        between_generation = drawlist_get()->generation;
    }
}



/*
  HD in-between frames
*/

int
game_next_move(Character *character, int *dx, int *dy)
{
    *dx = *dy = 0;
    if (!predict_next || character == NULL || leader == NULL)
        return 0;
    if (combat_get_mode()) {
        /* in a fight only whose turn it is moves, a step to its end */
        if (character != combat_get_active())
            return 0;
        character_next_move(character, dx, dy);
        return 1;
    }
    /* the leader takes its step in every game frame, the party follows
       it (game_follow_leader()) */
    if (character != leader && !game_is_walking_off(character->id)
        && !(game_follow && game_moving && game_in_party(character)))
        return 0;
    character_next_move(character, dx, dy);
    return 1;
}


void
game_frame_wait(int delay)
{
    const DrawList *list = drawlist_get();
    int parts, k, t0, at, now;

    /* parts of a game frame shown: 4 at the normal 50 ms */
    parts = delay / 12;
    if (parts > 4)
        parts = 4;
    if (parts < 2 || !between_ok || !list->valid
        || list->generation != between_generation
        || !lotr_can_show_between()) {
        lotr_timer(delay);
        return;
    }

    /* spaced evenly from when this frame was shown; none that would
       end well after the frame's time (slow presents, e.g. a software
       renderer on a big window, must not slow the game down) */
    t0 = lotr_timer_elapsed();
    for (k = 1; k < parts; ++k) {
        at = t0 + k * delay / parts;
        if (at >= delay)
            break;
        now = lotr_timer_elapsed();
        if (SDL_max(now, at) + between_cost > delay + 4)
            break;
        if (now < at)
            lotr_sleep(at - now);
        now = lotr_timer_elapsed();
        gui_hover_begin(1);
        graphics_update_screen_between(k * 256 / parts);
        gui_hover_end();
        between_cost = lotr_timer_elapsed() - now;
    }
    between_ok = 0;
    lotr_timer(delay);
}









/*
  draws the map
*/

void
game_draw_map(void)
{
    int x, y;
    if (leader) {
        x = leader->x * 2;
        y = leader->y * 2;
    } else {
        map_get_center(&x, &y);
    }
    map_display(x, y);

    /* where the view goes in the next game frame, if that is sure */
    if (predict_next && leader != NULL && !combat_get_mode()) {
        int dx, dy, nx, ny;

        if (character_next_move(leader, &dx, &dy)) {
            nx = x + dx;
            ny = y + dy;
            map_display_center(&x, &y);
            map_display_center(&nx, &ny);
            drawlist_set_scroll(nx - x, ny - y);
        }
    }
}












/*
  init the graphics
*/

void
game_init_graphics(void)
{
    graphics_set_window(0, 0, screen_width - 1, screen_height - 1);
    graphics_clear_screen();

    gui_clear();

    gui_set_palette();
    map_set_palette();
    shapes_set_palette();

}











/*
  get leader character
*/

Character *
game_get_leader(void)
{
    return leader;
}









/*
  set leader character
*/

int
game_set_leader(Character *character)
{
    int i;

    for (i = 0; i < game_party_size; ++i)
        if (game_party[i] == character)
            break;

    if (i == game_party_size)
        return 0;

    /* they swap places, with the step either is taking, so the old leader
       does not stand on the new one (it would not move off: it is already
       at the leader) */
    if (character != leader && character->action != CHARACTER_ATTACK
        && leader->action != CHARACTER_ATTACK) {
        int x = character->x, y = character->y, d = character->direction;
        int action = character->action, state = character->state;

        character->x = leader->x;
        character->y = leader->y;
        character->direction = leader->direction;
        character->action = leader->action;
        character->state = leader->state;
        leader->x = x;
        leader->y = y;
        leader->direction = d;
        leader->action = action;
        leader->state = state;
        map_character_update(leader);
    } else {
        character->x = leader->x;
        character->y = leader->y;
        character->direction = leader->direction;
    }

    map_character_update(character);

    leader = character;

    return 1;

}


/*
  set how much siver pennies has the group
*/

void
game_set_silver(int amount)
{
    silver_pennies = amount;
}


/*
  get how much siver pennies has the group
*/

int
game_get_silver()
{
    return silver_pennies;
}


/*
  group pays silver
*/

int
game_pay_silver(int amount)
{
    if (amount > silver_pennies)
        return 0;
    silver_pennies -= amount;
    return 1;
}


/*
  group gets silver
*/

void
game_add_silver(int amount)
{
    silver_pennies += amount;
}




/*
  returns game text
*/

char *
game_get_text(int index)
{
    if (index < 0 || index >= game_text_num)
        return "<null>";
    return game_texts[index];
}


/*
  returns game paragraph text
*/

char *
game_get_paragraph_text(int index, int question)
{
    if (!PIXEL_PRECISE && question)
        snprintf(game_par_text, sizeof(game_par_text), "See paragraph number %d. (Y/N)", index);
    else
        snprintf(game_par_text, sizeof(game_par_text), "See paragraph number %d.", index);
    return game_par_text;
}




/*
  is character in the party?
*/

int
game_in_party(Character *character)
{
    int i;
    for (i = 0; i < game_party_size; ++i)
        if (game_party[i] == character)
            return 1;
    return 0;
}


/*
  get the game party
*/

int
game_get_party(int codes[10])
{
    int i, s;
    s = game_party_size;
    if (s > 10)
        s = 10;

    if (codes)
        for (i = 0; i < s; ++i)
            codes[i] = game_party[i]->id;

    return s;
}



/*
  get the game party characters
*/

int
game_get_party_characters(Character *party[LOTR_PARTY_SIZE])
{
    int i;

    for (i = 0; i < game_party_size; ++i)
        party[i] = game_party[i];

    return game_party_size;
}


/*
  set game party characters
*/

void
game_set_party_characters(Character *party[LOTR_PARTY_SIZE], int size)
{
    int i;
    int has_leader = 0;

    game_party_size = 0;
    if (leader == NULL)
        leader = party[0];

    if (size == 0) {
        fprintf(stderr, "lotr: empty party - no characters to play\n");
        exit(1);
    }

    for (i = 0; i < size; ++i) {
        game_recruit(party[i], 1);
        if (party[i] == leader)
            has_leader = 1;
    }

    if (!has_leader)
        leader = party[0];

}



/*
  activate party
*/

void
game_party_activate(int id)
{
    character_set_party(id);
    game_load_map(leader->map);
}



/*
  recruit character to the party
*/

int
game_recruit(Character *character, int force)
{

    int i;

    if (game_party_size >= 10)
        return 0;
    if (game_in_party(character))
        return 0;
    if (!force && !character->willing_join)
        return 0;
    character->willing_join = 1;
    game_party[game_party_size++] = character;

    if (!character->actived && !character->converted) {
        for (i = 0; i < character->items_num; ++i)
            if (object_is_weapon(character->items[i])) {
                character_use(character, i);
                break;
            }

        for (i = 0; i < character->items_num; ++i)
            if (object_is_armour(character->items[i])) {
                character_use(character, i);
                break;
            }

        for (i = 0; i < character->items_num; ++i)
            if (object_is_shield(character->items[i])) {
                character_use(character, i);
                break;
            }
    }

    silver_pennies += character->silver;
    character->silver = 0;
    character->actived = 1;

    character->action = CHARACTER_STAY;
#ifdef TTT
    if (character->party_id != leader->party_id)
        fprintf(stderr, "lotr: WARNING recruiting to a wrong party?\n");
    character->party_id = leader->party_id;
#endif

    game_check_light();
    return 1;
}











/*
  dismiss character
*/

int
game_dismiss(Character *character)
{
    int i;

    for (i = 0; i < game_party_size; ++i)
        if (game_party[i] == character)
            break;

    if (i == game_party_size)
        return 0;

    character->action = CHARACTER_STAY;
    character->party_id = 0xff;
    game_party[i] = NULL;

    for (; i + 1 < game_party_size; ++i)
        game_party[i] = game_party[i + 1];

    game_party_size--;

    for (; i < LOTR_PARTY_SIZE; ++i)
        game_party[i] = NULL;

    if (character == leader) {
        leader = game_party[0];
    }

    game_check_light();

    return 1;
}







#ifndef TTT
/*
  The Ring wears down who wears it, as in LORD.EXE (0x446, 0x6916): a point
  of will when it is put on (character_use()) and one every seven hours of
  its clock, 46 seconds; with none left the game is over. The warnings are
  ours. Called once a tick while the map is shown and nothing runs.
*/
#define RING_HOURS (46000 / FRAME_TIME)

static int ring_ticks = 0;      /* worn since the last point */
static int ring_warned = -1;    /* the will they were last warned at */

static void
game_ring_weighs(void)
{
    Character *who = character_get_ringbearer();
    char text[120];

    if (who == NULL || who->ring_mode != 2 || !game_in_party(who)) {
        ring_ticks = 0;
        return;
    }

    if (++ring_ticks >= RING_HOURS) {
        ring_ticks = 0;
        who->will--;
    }

    if (who->will <= 0) {
        who->will = 0;
        ring_ticks = 0;
        gui_died_show("The ringbearer has become evil.", FALSE);
        return;
    }

    if (who->will != ring_warned
        && (who->will == 10 || who->will == 5 || who->will == 2)) {
        snprintf(text, sizeof(text), who->will == 10
                 ? "The Ring weighs heavily on %s."
                 : "%s can hardly bear the Ring any more. Take it off!",
                 who->name);
        gui_message(text, 1);
    }
    ring_warned = who->will;
}
#endif


/*
  somebody of the party is dead: their things go to the others, and they are
  gone, also when the map is entered again or the game loaded
*/
void
game_character_dead(Character *character)
{
    gui_player_dead(character, 1);
    map_remove_character(character->id);
    character->map = -1;
    character->willing_join = 0;
    game_dismiss(character);
}


/*
  teleport leader
*/

int
game_leader_teleport(int rel, int x, int y, int dir, int map)
{

    int i;
    int result = 0;

    leader->action = CHARACTER_STAY;

    if (map != 0xff && map != game_map_id) {
        game_load_map(map);
        for (i = 0; i < game_party_size; ++i)
            map_unique_add_character(game_party[i]);
        result = 1;
    }


    map_character_teleport(leader, rel, x, y, dir, map);


    for (i = 0; i < game_party_size; ++i) {
        game_party[i]->x = leader->x;
        game_party[i]->y = leader->y;
        game_party[i]->direction = leader->direction;
        map_character_update(game_party[i]);
    }
    map_climb_where_stands(leader);

    return result;

}





/*
  save current position for further reference
 */
void
game_save_position()
{
    saved_position_x = leader->x;
    saved_position_y = leader->y;
    saved_position_dir = leader->direction;
    saved_position_map = game_map_id;
}



/*
  teleport to the saved position
  return true if map was changed
 */
int
game_load_position()
{
    if (saved_position_x < 0) {
        fprintf(stderr, "lotr: Trying to load a saved position whiile none was saved\n");
        return FALSE;
    }

    return game_leader_teleport(FALSE, saved_position_x, saved_position_y, saved_position_dir, saved_position_map);
}



/*
  gets actual game spot
*/

CommandSpot *
game_get_actual_spot(void)
{
    return game_actual_spot;
}




/*
  continue command spot
*/

void
game_continue_spot(void)
{
    if (game_actual_spot != NULL)
        game_spot_running = 1;
}










/*
  get game register
*/

const Uint8 *
game_map_saved_data(int pair)
{
    if (pair < 0 || pair >= 8 || !game_map_saved[pair])
        return NULL;
    return game_map_saves[pair];
}


int
game_get_register(int index)
{

    if (index < 0 || index >= 256) {
        fprintf(stderr, "lotr: wrong game register (index=%x)\n", index);
        exit(1);
    }

    return game_registers[index];
}









/*
  set game register
*/

void
game_set_register(int index, int value)
{
    /* check that we are in good range */
    game_get_register(index);

    game_registers[index] = value;

}


/*
  set game timer
*/

void
game_set_timer(int ticks)
{
    game_timer = ticks;
}


/*
  set game tmp leader
 */

void
game_set_tmp_leader(Character *tmp_leader)
{
    if (game_tmp_leader) {
        fprintf(stderr, "lotr: game tmp leader already active\n");
        game_dismiss_tmp_leader();
    }

    game_must_dismiss_tmp_leader = 0;

    if (!game_in_party(tmp_leader)) {
        game_must_dismiss_tmp_leader = 1;
        /* we have one extra slot for tmp leader so no check needed */
        game_party[game_party_size++] = tmp_leader;
        tmp_leader->actived = 1;
        tmp_leader->action = CHARACTER_STAY;
    }

    game_original_leader = leader;
    leader = game_tmp_leader = tmp_leader;

}


/*
  dismiss game tmp leader
 */

void
game_dismiss_tmp_leader(void)
{
    if (!game_tmp_leader) {
        fprintf(stderr, "lotr: game tmp leader not active\n");
        return;
    }

    if (game_must_dismiss_tmp_leader)
        game_dismiss(game_tmp_leader);

    leader = game_original_leader;
    game_tmp_leader = NULL;

}



/*
  check if we have torch lit
*/

void
game_check_light(void)
{
    int i, j;

    for (i = 0; i < game_party_size; ++i)
        for (j = 0; j < game_party[i]->items_num; ++j)
            if (game_party[i]->items[j] == OBJECT_TORCH &&
                game_party[i]->item_used[j]) {
                map_set_light(1);
                return;
            }

    map_set_light(0);
}




/*
  set if characters can move
*/

void
game_set_moving(int moving)
{
    game_moving = moving;
}

/*
  get if characters can move
*/

int
game_get_moving(void)
{
    return game_moving;
}


/*
  set if party is following leader
*/

void
game_set_follow(int follow)
{
    game_follow = follow;
}



#ifdef DEMO
void
demo_frame(void)
{

    Character *character;

    switch (demo_state) {
        case 0:
            gui_message(game_texts[0], 0);
            ++demo_state;
            break;

        case 1:
            if (!map_character_move(leader->id, 0x21c, 0xc8, 0xff))
                ++demo_state;
            break;

        case 2:
            gui_message
                ("You remember what Gandalf said: \"But I do not think you need go alone. Not if you know of anyone you can trust.\"",
                 0);
            ++demo_state;
            break;

        case 3:
            game_recruit(character_get(0xa1), 1);
            game_recruit(character_get(0xa2), 1);
            ++demo_state;
            break;

        case 4:
            game_follow_leader();
            if (character_get(0xa2)->action == CHARACTER_STAY)
                ++demo_state;
            break;

        case 5:
            if (!map_character_move(leader->id, 0x1a0, 0xd8, 0xff))
                ++demo_state;
            break;

        case 6:
            ++demo_state;
            cartoon_play("democrt1");
            graphics_clear_screen();
            gui_set_palette();
            gui_clear();
            map_set_palette();
            shapes_set_palette();
            lotr_reset_keyboard();
            break;

        case 7:
            if (!map_character_move(leader->id, 0xdc, 0xd8, 0xff))
                ++demo_state;
            break;

        case 8:
            gui_message
                ("You said you are leaving to Buckland. But the truth is you are leaving Shire.",
                 0);
            ++demo_state;
            break;

        case 9:
            if (!map_character_move(leader->id, 0xdc, 0x170, 0xff))
                ++demo_state;
            break;

        case 10:
            gui_message
                ("Bag End, widely renowned as the most comfortable Hole in Hobbiton, was until today home of the Baggins Family. Now you have sold it to your relatives - Sackville-Baggins.",
                 0);
            ++demo_state;
            break;

        case 11:
            gui_message(game_texts[1], 0);
            ++demo_state;
            break;

        case 12:
            gui_message("You do it only reluctantly.", 0);
            ++demo_state;
            break;

        case 13:
            gui_message(game_texts[2], 0);
            ++demo_state;
            break;

        case 14:
            if (!map_character_move(0xb0, 0xffff, 0x120, 0xff))
                demo_state = 32;
            break;

        case 32:
            game_leader_teleport(0, 0x494, 0x914, 1, 0xff);
            ++demo_state;
            break;

        case 33:
            if (!map_character_move(leader->id, 0x4b8, 0xffff, 0xff))
                ++demo_state;
            break;

        case 34:
            character = character_get(0x95);
            character->x = leader->x + 4 * 4;
            character->y = leader->y - 2 * 4;
            character->map = 0;
            character->direction = 3;

            map_unique_add_character(character);

            gui_message("Black riders will chase you.", 0);
            ++demo_state;
            break;

        case 35:
            character = character_get(0xa4);
            character->x = leader->x - 2 * 4;
            character->y = leader->y - 2 * 4;
            character->map = 0;
            character->direction = 2;

            map_add_character(character);

            gui_message("But you will meet unexpected friends.", 0);
            ++demo_state;
            break;

        case 36:
            if (!map_character_move(0x95, 0x510, 0xffff, 0xff))
                demo_state = 64;
            break;


        case 64:
            game_leader_teleport(0, 0x95c, 0xb58, 1, 0xff);
            ++demo_state;
            break;

        case 65:
            if (!map_character_move(leader->id, 0x97c, 0xffff, 0xff))
                ++demo_state;
            break;

        case 66:
            gui_message
                ("At the Buckland Ferry you meet Merry. He joins your Quest.",
                 0);
            ++demo_state;
            break;

        case 67:
            game_recruit(character_get(0xa3), 1);
            demo_state = 96;
            break;


        case 96:
            game_leader_teleport(0, 0xc34, 0xaa4, 1, 0xff);
            ++demo_state;
            break;

        case 97:
            if (!map_character_move(leader->id, 0xc88, 0xffff, 0xff))
                ++demo_state;
            break;

        case 98:
            gui_message("After many perils...", 0);
            ++demo_state;
            break;

        case 99:
            cartoon_play("democrt2");
            graphics_clear_screen();
            gui_set_palette();
            gui_clear();
            map_set_palette();
            shapes_set_palette();
            demo_state = 128;
            lotr_reset_keyboard();
            break;

        case 128:
            game_leader_teleport(0, 0x21c, 0xb0, 2, 0xff);
            ++demo_state;
            break;

        case 129:
            gui_message
                ("Here the official demo ends. You can explore Shire on your own. Many things are not working - this was originally non-playable demo.",
                 0);
            ++demo_state;
            break;


        default:
            demo_state = 0x100;
            break;
    }

}
#endif
