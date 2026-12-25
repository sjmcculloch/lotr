/****************************************************************************

    character.h
    game character (playable & non-playable)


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


#ifndef _CHARACTER_H
#define _CHARACTER_H


#include "shape.h"
#include <stdio.h>
#include <libxml/parser.h>


#define CHARACTER_UP          0
#define CHARACTER_RIGHT       1
#define CHARACTER_DOWN        2
#define CHARACTER_LEFT        3
#define CHARACTER_ATTACK      4
#define CHARACTER_STAY        5


#ifdef CD_VERSION
#define CD_NORTH   1
#define CD_EAST    2
#define CD_SOUTH   4
#define CD_WEST    8
#endif

#define CHARACTERS_NUM     240

/* people carry ten things, ponies thirty */
#define CHARACTER_ITEMS_MAX 30
#define CHARACTER_TALK_LEN 169

typedef struct
{
    int x, y;
    int map;
    int display_x, display_y;
    int x_offset, y_offset;
    int direction;
    int action;
    int state;
    int shape_id;
    int composite_shape;
    int horse_shape_id;
    Shape *shapes[(CHARACTER_STAY + 1) * 2];
    int weapon_shape_id;
    int portrait;
    int dex, end, life, str, luck, will, ap;
    int fight_style;            /* COMBAT_STYLE_*: how they attack */
    int fight_guard;            /* the style in force against attacks on
                                   them, until their next turn */
    int silver;
    int last_eat;
    int last_drink;             /* ale: apart from food */
    int items[CHARACTER_ITEMS_MAX];
    int item_used[CHARACTER_ITEMS_MAX];
    int items_num;              /* at most character_carries() */
    int spells[10];
    int spells_num;
    int skills[10];
    int skills_num;
    int id;
    int type_id;                /* character this is (a copy of): combat
                                   enemies are copies with ids >= 0x100 */
    int map_id;
    int party_id;               /* used in TTT for multiple party implementation */
    int willing_join;
    int place_x, place_y;       /* a foe in a fight: where it stood */
    int hostile;                /* by nature: orcs, trolls, wolves... */
    int ring_mode;
    int actived;
    int converted;
    char name[20];
    char original_name[20];
    char texts[CHARACTER_TALK_LEN];
    int pythontexts;
} Character;



/* init characters */
extern void characters_init();

/* close characters */
extern void characters_close();

/* save characters */
extern void characters_save(xmlNodePtr node);

/* load characters */
extern int characters_complete(xmlNodePtr node);

/* nameless people, several under one number (ghosts, men, trolls...), and
   the places they are missing from for good */
#define CHARACTER_PLACES_SIZE 40
extern int character_is_kind(int id);
extern void character_place_gone(int id, int map_num, int x, int y);
/* the foe (a copy, in a fight) is dead, the one of number id deleted by a
   script: not to be placed on the map again */
extern void character_foe_dead(const Character *foe, int map_num);
extern void character_deleted(int id, int map_num);
/* does a new visit to the map bring them back, from this place or where a
   script sent them */
extern int character_has_place(int id, int map_num, int x, int y);
extern void character_places_reset(void);
extern void character_places_save(xmlNodePtr root);
extern void character_places_load(xmlNodePtr root);
extern void characters_load(xmlNodePtr node);

#ifdef TTT
/* convert character */
extern void character_convert(xmlNodePtr node, int index);
#endif

/* character type exists*/
extern int character_exists(int i);

/* get character type */
extern Character *character_get(int i);



/* put characters to the map */
extern void character_fill_map(int map_num, int building);

/* draw character */
extern void character_draw(int index, int x, int y, int dir);


/* set character attack */
extern void character_attack(Character *character, int direction);


/* set characters moving direction */
extern void character_move_left(Character *character);
extern void character_move_right(Character *character);
extern void character_move_up(Character *character);
extern void character_move_down(Character *character);

/* next characters frame */
extern void character_frame(Character *character);

/* game pixels the next character_frame() moves a walking character on the
   map; 0 if it is not walking */
extern int character_next_move(Character *character, int *dx, int *dy);


/* discards character item */
extern void character_discard_item(Character *character, int index);

/* adds character item */
extern int character_carries(const Character *character);
extern int character_add_item(Character *character, int item);

/* somebody with ten things leaves one; what it was, or -1 */
extern int character_make_room(Character *character);

/* adds character spell */
extern int character_add_spell(Character *character, int item);

/* adds character skill */
extern int character_add_skill(Character *character, int item);

/* perform COMMAND_NPC_INIT */
extern void character_command_npc_init(Character *character, int type,
                                       int value);

/* let character use object */
extern void character_use(Character *character, int index);

/* whether food (or ale) does them no good yet: once a day */
extern int character_is_full(const Character *character, int item);

/* what a leaf of athelas would do in their hands */
#define ATHELAS_NO_LORE    0
#define ATHELAS_NOT_HURT   1
#define ATHELAS_HEALS      2
extern int character_athelas(const Character *character);

/* get ringbearer */
extern Character *character_get_ringbearer();

/* set party with given identifier */
extern void character_set_party(int id);

/* get CHARACTER_TALK_LEN */
extern int character_get_talk_len(void);

/* check whether a character is using bow */
extern int character_using_bow(Character *character);

/*
  keyword table (texts + 1, filled by the map scripts): entries are a
  keyword of question letters (A-Z, space, - and '), a 0 unless it has 10
  letters, and an answer id; 0xff ends it. An empty keyword is the
  default reply.
*/

/* entry at *pos (start with 0): keyword is len characters at
   texts + 1 + *start; *pos moves to the next entry; 0 at the end */
extern int character_question_entry(const Character *character, int *pos,
                                    int *start, int *len, int *answer);

/* answer to a question as the original game finds it: the first entry
   whose keyword the question starts with; the default reply ends the
   search; 0x100 for "I don't know". *keyword_len is the matched keyword's
   length (0 for the default reply or none), *keyword_start its offset as
   in character_question_entry() */
extern int character_question_answer(const Character *character,
                                     const char *question,
                                     int *keyword_start, int *keyword_len);

#endif /* _CHARACTER_H */
