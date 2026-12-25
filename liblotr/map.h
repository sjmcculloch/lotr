/****************************************************************************

    map.h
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


#ifndef _MAP_H
#define _MAP_H

#include "archive.h"
#include "character.h"
#include "spot.h"
#include "drawlist.h"
#include <libxml/parser.h>


/* map dimens */
#define MAP_WIDTH 64
#define MAP_HEIGHT 64

/* explored large tiles: one bit each, for every map */
#define MAP_EXPLORED_MAPS 16
#define MAP_EXPLORED_SIZE (MAP_WIDTH * MAP_HEIGHT / 8)

/* map graphics: basic tiles are 8x8 pixels, tiles 4x4 basic tiles,
   large tiles 4x4 tiles */
#define MAP_TILESIZE         8
#define MAP_BASICTILE_NUM 1280
#define MAP_TILE_NUM      1280
#define MAP_LARGETILE_NUM  768

/* building dimens */
#define BUILDING_WIDTH 32
#define BUILDING_HEIGHT 128

/* map modes */
#define MAP_DARK    0
#define MAP_NORMAL  1
#define MAP_LIGHTED 2
#define MAP_FOG     4

#define MAP_NEAR_DISTANCE 0x11

/* a seller stands at most so far from the spot their goods are in */
#define MAP_SHOP_REACH 40


/* terrain types */

#define TERRAIN_PATH        0
#define TERRAIN_INPASSABLE  1
#define TERRAIN_SWAMP       2
#define TERRAIN_ROCK        3
#define TERRAIN_DOWN        4
#define TERRAIN_UP          5
#define TERRAIN_PIT         6
#define TERRAIN_STAIRS_DOWN 7
#define TERRAIN_WATER2      8

#define TERRAIN_EASY	   10
#define TERRAIN_HARD	   11
#define TERRAIN_HARDER	   12
#define TERRAIN_ICE	   13
#define TERRAIN_ICEPATH	   14
#define TERRAIN_WATER	   15



/* init map */
extern void map_init(void);

/* close map */
extern void map_close(void);

/* save map mode */
extern void map_save_mode(xmlNodePtr node);

/* load map mode */
extern void map_load_mode(xmlNodePtr node);


/* set the map palette */
extern void map_set_palette(void);

/* set map graphics */
extern void map_set_tiles(Archive *archive, int basictileindex,
                          int tileindex,
                          int largetileindex, int tiletypeindex);

/* set map palette */
extern void map_set_palette_resource(Archive *archive, int paletteindex);

/* set map description */
extern void map_set_map(Archive *archive, int id, int mapindex);


#ifdef TTT
/* enter building in TTT */
extern void map_enter_building(int id);

/* exit building int TTT */
extern void map_exit_building();

/* building enter coordinates */
extern void map_building_enter_coords(int id, int *x, int *y);

/* get building id */
extern int map_get_building(int map, int x, int y);
#endif

/* get map building_id */
extern int map_get_building_id(void);



/* set map command spots */
extern void map_set_spots(Archive *archive, int index);

/* load map */
extern void map_load(Uint8 *data);

/* save map */
extern void map_save(Uint8 *data);

/* display map - center at x, y */
extern void map_display(int x, int y);

/* the centre map_display(x, y) would use (kept off the map's top and
   left edges); map_display() must have run once */
extern void map_display_center(int *x, int *y);


/* map animate frame */
extern void map_animate_frame(void);

/* map set frame */
extern void map_set_frame(int frame);

/* map get frame */
extern int map_get_frame(void);

/* map is night */
extern int map_is_night(void);

/* adds character to the map */
extern void map_add_character(Character *character);

/* adds unique character to the map */
extern void map_unique_add_character(Character *character);

/* remove all characters */
extern void map_remove_all_characters(void);

/* removes character from the map */
extern void map_remove_character(int id);

/* updates character position */
extern void map_character_update(Character *character);




/* get terrain type */
extern int terrain_get(int x, int y);


/* is terrain passable? */
extern int terrain_free(int x, int y);

/* can character move to (x,y)? */
extern int map_can_move_to(Character *character, int x, int y);


/* get number of command spots for a map */
extern int map_get_num_spots();

/* returns a spot based on address it contains */
extern CommandSpot *map_get_spot_by_addr(int address);

/* returns a spot character is standing in */
extern CommandSpot *map_get_spot(Character *character);

/* get a spot by its number */
extern CommandSpot *map_get_spot_number(int index);


/* is character standing in the spot? */
extern int map_is_in_spot(Character *character, CommandSpot *spot, int *w,
                          int *h);


/* get npcs who stand near the given character */
extern int map_npc_stay_near(Character *character, int codes[10],
                             int in_party);


/* get map obejcts */
extern Uint8 *map_get_objects(void);
extern void map_foe_stays(const Character *foe);

/* get map register */
extern int map_get_register(int index);

/* set register */
extern void map_set_register(int index, int value);


/* teleport character */
extern void map_character_teleport(Character *character, int rel, int x,
                                   int y, int dir, int map);

/* find direction from one point to another */
extern int map_toward(int from_x, int from_y, int to_x, int to_y);

/* turn character */
extern void map_character_turn_to(int character_id, int x, int y);

/* move character */
extern int map_character_move(int character_id, int x, int y, int dir);


/* set map mode */
extern void map_set_mode(int mode, int param);

/* get map id */
extern int map_get_id(void);

/* set attacking character */
extern void map_attacking_character(int id);

/* those hostile by nature near enough, whom no script has to name */
extern void map_attacking_by_nature(void);

/* return if a character at this position is in displayed area */
extern int map_is_displayed(int x, int y);

/* set climb mode */
extern void map_skill_used(int skill);
extern void map_climb_where_stands(const Character *c);

/* set map light mode */
extern void map_set_light(int mode);

/* set dark map */
extern void map_set_dark(void);

/* set normal map */
extern void map_set_normal(void);

/* is map dark? */
extern int map_is_dark(void);

/* get map center */
/* the map pixel the view of a fight is centred on */
extern void map_set_fight_center(int x, int y);

extern void map_get_center(int *x, int *y);

/* mist, or blindfolded: nothing to be seen but the party */
extern int map_in_fog(void);

#ifdef EXTENDED
/* add new python spot */
extern void map_add_pythonspot(int map, int x, int y, int w, int h);

/* get python spot */
extern CommandSpot *map_get_pythonspot(int id);
#endif



/* map pixel under a screen pixel of the last map_display(); 0 if none */
extern int map_screen_to_map(int sx, int sy, int *mx, int *my);

/* the character drawn under a screen pixel by the last map_display(),
   front-most first: its id if it is someone to talk to (shown, not in the
   party, not in combat), -1 if it is nobody or a party member */
extern int map_character_at(int sx, int sy);

/* the same, and in *slot (if not NULL) which entry of the map's character
   list was hit: generic people ("Hobbit") stand in several places under
   one id, and only the last one placed is where the character's x, y say */
extern int map_character_slot_at(int sx, int sy, int *slot);

/* mouse hover: who is drawn under screen pixel sx, sy (party members
   too), -1 if no one; box: x, y, w, h of the sprite in screen pixels */
extern int map_character_hover(int sx, int sy, int *box);

/* could anyone stand on cell x, y as far as the ground goes (the terrain
   test of map_can_move_to, characters not counted) */
extern int map_terrain_free(int x, int y);
extern int map_on_thin_ice(int x, int y);

/* a place a script puts somebody: off blocked ground, towards "to" */
extern void map_place_towards(const Character *to, int *px, int *py);

/* mouse: the smallest enabled spot of this map with a rectangle within
   slack of character position x, y; rect gets that rectangle (x, y, w,
   h: x..x+w, y..y+h, as a character's x, y is tested). NULL if none */
extern CommandSpot *map_spot_near(int x, int y, int slack, int rect[4]);

/* mouse: the door (spot_is_door) whose picture is at character position x,
   y, or NULL. A door's picture stands above its spot, so with blocked (the
   party can not stand at x, y) it reaches up and a little to the sides */
extern CommandSpot *map_door_near(int x, int y, int blocked, int rect[4]);
extern CommandSpot *map_shop_spot(int id, int x, int y, int rect[4]);

/* the box around a character as last displayed, in screen pixels; 0 if
   it was not (or is not to be seen) */
extern int map_character_box(int id, int *box);

/* the map window as last displayed, in screen pixels */
extern void map_view_area(int *x, int *y, int *w, int *h);

/* position (as character x, y) of a character on the current map; 0 if
   the character is not on it */
extern int map_character_position(int id, int *x, int *y);

/* position of entry slot of the map's character list, if it still is
   character id; 0 otherwise */
extern int map_slot_position(int slot, int id, int *x, int *y);

/* explored parts of the maps (kept in save games) */
extern void map_explored_clear(void);
extern Uint8 *map_explored_data(int map);      /* MAP_EXPLORED_SIZE bytes */
extern int map_is_explored(int map, int x, int y);   /* large tiles */

/* the people the party has come across on this map, itself and what
   nobody talks to (orcs, trolls, a raft) left out: x, y (map pixels, the
   feet) and id; how many */
extern int map_people(int (*out)[3], int max);

/* the whole current map shrunk to w x h map colours, unexplored parts in
   colour unexplored */
extern void map_render_overview(Uint8 *out, int w, int h, int unexplored);

/* the whole map in true colours, size x size (2048: 4 map pixels each) */
extern void map_render_whole(Uint32 *out, int size);

/* tile set of the current map graphics (stable id, also used to find
   replacement art); -1 before any map is loaded */
extern void map_set_tileset_id(int id);
extern int map_get_tileset_id(void);

/* palette cycling groups map_animate_frame() rotates on this map (water,
   underground water, lava, fire order); returns how many, at most
   DRAWLIST_MAX_CYCLES */
extern int map_get_cycles(DrawCycle *cycles);

/* raw tile tables of the current tile set; out of range arguments give
   NULL / -1, entries themselves may be out of range */
extern Pixmap *map_get_basictile(int id);
extern int map_get_tile_part(int tile, int col, int row);  /* basic id */
extern int map_get_largetile_part(int largetile, int col, int row); /* tile */
extern int map_get_desc(int x, int y);  /* large tile id */
extern const Palette *map_get_palette(void);   /* unfaded, 6 bit VGA */

#endif /* _MAP_H */
