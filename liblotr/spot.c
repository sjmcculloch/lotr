/****************************************************************************

    spot.c
    game command spots handling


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
#include "cartoon.h"
#include "combat.h"
#include "character.h"
#include "game.h"
#include "gui.h"
#include "deeds.h"
#include "journal.h"
#include "lotr_sdl.h"
#include "map.h"
#include "object.h"
#include "spot.h"
#include "shape.h"
#include "sound.h"
#include "utils.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef CD_VERSION
#include "av.h"
#endif


#define IGNORE_UNKNOWN 0

#define COMMAND_NPC_RECRUIT     0x00
#define COMMAND_NPC_INIT        0x01
#define COMMAND_NPC_SET_FLAGS   0x04
#define COMMAND_NPC_CREATE      0x11
#define COMMAND_NPC_CHANGE_STAT 0x17
#define COMMAND_NPC_QUESTIONS   0x1c
#define COMMAND_NPC_DISMISS     0x1d
#define COMMAND_NPC_MOVE        0x2a
#define COMMAND_NPC_DELETE      0x2c
#define COMMAND_NPC_TURN_TO_ME  0x2d
#define COMMAND_NPC_SET_NAME    0x36

#define COMMAND_IF_RANDOM       0x25

#define COMMAND_IF_DAY          0x08

#define COMMAND_IF_REGISTER     0x0a
#define COMMAND_REGISTER_OFF    0x0b
#define COMMAND_REGISTER_ON     0x20

#define COMMAND_IF_OBJECTS_HERE 0x06
#define COMMAND_IF_OBJECTS_AT_LEAST 0x07
#define COMMAND_OBJECTS_HERE    0x10
#define COMMAND_OBJECT_INC      0x12
#define COMMAND_OBJECT_DEC      0x0d
#define COMMAND_OBJECTS_TO_BUY  0x1f
#define COMMAND_SET_OBJECT      0x21

#define COMMAND_SKILLS_HERE     0x37

#define COMMAND_IF_PARTY        0x05
#define IF_PARTY_CONDITION_STAT        0x00
#define IF_PARTY_CONDITION_HAS_SKILL   0x01
#define IF_PARTY_CONDITION_HAS_ITEM    0x02
#define IF_PARTY_CONDITION_IN_PARTY    0x0a
#define IF_PARTY_CONDITION_SIZE        0x0b
#define IF_PARTY_CONDITION_HAVE_SILVER 0x0d

#define COMMAND_IF_DIRECTION    0x09

#define COMMAND_IF_GAME_REG     0x33
#define COMMAND_GAME_REG_ON     0x35
#define COMMAND_GAME_REG_OFF    0x34


#define COMMAND_FALSE_THEN      0x13
#define COMMAND_TRUE_THEN       0x14

#define COMMAND_ELSE            0x0e
#define COMMAND_ENDIF           0x0f

#define COMMAND_GOTO            0x15

#define COMMAND_DISABLE_SPOT    0x16
#define COMMAND_TEXT            0x1a
#define COMMAND_TEXT_PAR        0x18
#define COMMAND_QUESTION        0x1b
#define COMMAND_QUESTION_PAR    0x29
#define COMMAND_CARTOON         0x03
#define COMMAND_SOUND           0x23
#define COMMAND_END             0x24
#define COMMAND_TELEPORT        0x26
#define COMMAND_ACTION          0x27
#define COMMAND_DIE             0x28
#define COMMAND_SAVE_POSITION   0x2e
#define COMMAND_LOAD_POSITION   0x2f
#define COMMAND_SET_SILVER      0x3e
#define COMMAND_PLAY_AV         0x41
#define COMMAND_EXIT_BUILDING   0x46

#define COMMAND_SET_TIMER       0x22

#define COMMAND_SET_TMP_LEADER     0x3c
#define COMMAND_DISMISS_TMP_LEADER 0x3d

#define COMMAND_MAP_NORMAL      0x1e
#define COMMAND_MAP_FOG         0x0c
#define COMMAND_MAP_DARK        0x39
#define COMMAND_MAP_LIGHT       0x3a
#define COMMAND_IF_MAP_DARK     0x3b

#define COMMAND_COMBAT          0x38

#define COMMAND_CAN_NOT_MOVE    0x31
#define COMMAND_CAN_MOVE        0x30

#ifdef TTT
#define COMMAND_ACTIVATE_PARTY  0x42
#else
#define COMMAND_UNKNOWN42	0x42
#endif

#define COMMAND_02              0x02    /* choose people, see spot_who() */
#ifdef TTT
#define COMMAND_43              0x43
#define COMMAND_END_OF_GAME     0x4c
#define COMMAND_IF_PARTY_ACTIVE 0x48
#else
#define COMMAND_UNKNOWNg        0x48
#define COMMAND_UNKNOWNf        0x4c
#define COMMAND_END_OF_GAME     0x43
#endif
#define COMMAND_47              0x47

#define COMMAND_UNKNOWN1        0x32
#define COMMAND_PAUSE           0x19    /* ticks of 1/18.2 s */
#define COMMAND_UNKNOWN7        0x4e
#define COMMAND_PARAGRAPHS      0x44    /* several, one after the other */
#define COMMAND_UNKNOWNc        0x49
#define COMMAND_UNKNOWNe        0x4b
#define COMMAND_UNKNOWNi        0x4a
#define COMMAND_UNKNOWNl        0xff
#define COMMAND_UNKNOWNm        0x3f
#define COMMAND_UNKNOWNn        0xc7


Uint8 *spot_objects;
Uint8 *buy_objects;


#ifdef TTT
char *spot_chapter_texts[15] = {
    "Meanwhile Frodo and Sam are descending the cliffs around the Dead Marshes.",
    "While others face danger, far away, the Ringbearer treks through an even more perilous country.",
    "The Ringbearer is entering the greatest danger he has faced so far -- Morgul Vale, valley of the Witch-King.",
    "Having survived the perils of Minas Morgul, the Ringbearer prepares to enter the pass of Cirith Ungol, the only way to Mordor.",
    "West of the Great River, south of Fangorn, the search continues for the members of the Fellowship who were captured by the orcs.",
    "Meanwhile, members of the Fellowship search for the messenger orcs of Isengard before they can deliver news to their master.",
    "The Fellowship heads to Edoras, the chief city of Rohan, where all is not well...",
    "Theoden is cured, but a desperate search must take place before the Rohirrim heads to battle.",
    "All eyes are drawn to the Rohirrim fortress of Helm's Deep, where Saruman makes his final assault on the forces of Rohan.",
    "Having bested Saruman at Helm's Deep, the Fellowship marches to parley with Saruman at his fortress of Isengard.",
    "Fleeing from the orcs into the forest of Fangorn, the newly freed members of the Fellowship are about to have a very strange meeting...",
    "Meanwhile, in the forest of Fangorn, members of the Fellowship seek to bring word from Skinbark and Leaflock to the Entmoot.",
    "Treebeard and the Ents of Fangorn are marching toward Saruman's terrible fortress of Isengard.",
    "As the orcs converge on Helm's Deep, one of your members searches for the lost armies of Rohan to bolster its defenses.",
    "Meanwhile, a desperate search is taking place, as the Fellowship looks for help in defeating the legions of Saruman."
};

static int end_game_text_displayed = 0;
#endif


#ifdef CD_VERSION

int
cddir_to_dir(int dir)
{
    switch (dir) {
        case CD_NORTH:
            return CHARACTER_UP;
        case CD_EAST:
            return CHARACTER_RIGHT;
        case CD_SOUTH:
            return CHARACTER_DOWN;
        case CD_WEST:
            return CHARACTER_LEFT;
        case 0xff:
            return 0xff;
    }
    /* error return something sensible */
    return CHARACTER_UP;
}

int
dir_to_cddir(int dir)
{
    switch (dir) {
        case CHARACTER_UP:
            return CD_NORTH;
        case CHARACTER_RIGHT:
            return CD_EAST;
        case CHARACTER_DOWN:
            return CD_SOUTH;
        case CHARACTER_LEFT:
            return CD_WEST;
        case 0xff:
            return 0xff;
    }
    /* error return something sensible */
    return CD_NORTH;
}

#endif



/*
  read int
*/

static inline int
readint(const Uint8 *data)
{
    return data[0] + 0x100 * data[1];
}


/*
  valid letter in a question
*/

int
spot_question_letter(Uint8 c)
{
    return (c >= 'A' && c <= 'Z') || c == ' ' || c == '-' || c == '\'';
}


/*
  Check that goto addr points to a valid command in spot
  return  0 -- address in spot
          1 -- address outside of spot
         -1 -- address is spot range but not parsed as command start
 */
static int
spot_check_addr_in_spot(CommandSpot *spot, int addr)
{
    int i;

    /* taking into account only addresses in this spot */
    if (addr >= spot->label_start
        && addr < spot->label_start + spot->data_size) {
        for (i = 0; i < spot->commands_num; ++i)
            if (spot->command_start[i] + spot->label_start == addr)
                return 0;

        return -1;
    }

    return 1;
}

/*
  a script that does not add up: an ACTION may list one choice less than it
  has (Buckland Gate: picking its lock). Counts the first such choice in;
  returns 1 if there was one
*/

static int
spot_repair_action(CommandSpot *spot)
{
    int k, i, addr;

    for (k = 0; k < spot->commands_num; ++k) {
        i = spot->command_start[k];
        if (spot->data[i] != COMMAND_ACTION)
            continue;
        i += 2 + 5 * spot->data[i + 1];
        if (i + 5 > spot->data_size || spot->data[i] != SPOT_ACTION_SKILL
            || spot->data[i + 2] != 0xff)
            continue;
        addr = readint(spot->data + i + 3);
        if (addr < spot->label_start + i + 5
            || addr >= spot->label_start + spot->data_size)
            continue;
        ++spot->data[spot->command_start[k] + 1];
        return 1;
    }
    return 0;
}


/*
  init spot commands
*/
void
spot_init_commands(CommandSpot *spot)
{
    int i = 0, j, k, n = 0;
    int unknown = 0;
    int level = 0;
    int next_level = 0;
#ifdef TTT
    int negative_level = 0;
#endif
    int last_commands_num;

    i = spot->headersize;
    spot->not_parsed = 0;
    spot->commands_num = 0;

    /* we have not decoded DEMO spots */
#ifdef DEMO
    if (1)
        return;
#endif

new_parsing:
    last_commands_num = spot->commands_num;
    unknown = 0;
    while (i < spot->data_size && n < SPOT_MAX_COMMANDS) {
        spot->command_start[n] = i;
        switch (spot->data[i]) {

            case COMMAND_UNKNOWNl:
                i = spot->data_size;
                break;

#ifdef TTT
            case COMMAND_43:
                spot->building =
                    map_get_building(spot->map, readint(spot->data + i + 1),
                                     readint(spot->data + i + 3));
                spot->floor = spot->data[i + 7];
                i += 8;
                break;
#endif

            case COMMAND_PARAGRAPHS:
                i += 6;
                break;

            case COMMAND_UNKNOWNm:
                i += 5;
                break;

            case COMMAND_PAUSE:
                i += 3;
                break;

            case COMMAND_GAME_REG_OFF:
            case COMMAND_UNKNOWNc:
#ifndef TTT
            case COMMAND_UNKNOWNg:
#endif
                i += 2;
                break;

            case COMMAND_UNKNOWN1:
            case COMMAND_UNKNOWN7:
            case COMMAND_UNKNOWNe:
#ifndef TTT
            case COMMAND_UNKNOWNf:
#endif
            case COMMAND_UNKNOWNi:
            case COMMAND_UNKNOWNn:
                i += 1;
                break;

            case COMMAND_NPC_CREATE:
                if (spot->data[i + 5])
                    i += 6 + spot->data[i + 4] * 4;
                else {
                    spot->data[i] = -1;
                    goto unknown_command;
                }
                break;

            case COMMAND_TELEPORT:
                i += 9;
                break;

            case COMMAND_NPC_MOVE:
                i += 7;
                break;

            case COMMAND_NPC_CHANGE_STAT:
                i += 6;
                break;

            case COMMAND_IF_PARTY:
            case COMMAND_02:
                i += 5;
                break;

            case COMMAND_NPC_INIT:
#ifndef TTT
                i += 4;
#else
                if (spot->data[i + 2] == 0)
                    i += 5;
                else
                    i += 4;
#endif
                break;


            case COMMAND_IF_OBJECTS_HERE:
            case COMMAND_IF_OBJECTS_AT_LEAST:
            case COMMAND_NPC_SET_FLAGS:
                i += 4;
                break;

            case COMMAND_OBJECTS_HERE:
            case COMMAND_SET_OBJECT:
            case COMMAND_SKILLS_HERE:
            case COMMAND_GOTO:
            case COMMAND_SET_TIMER:
            case COMMAND_NPC_DISMISS:
                i += 3;
                break;

#ifdef TTT
            case COMMAND_IF_PARTY_ACTIVE:
                i += 2;
                break;

            case COMMAND_ACTIVATE_PARTY:
                i += 3;
                break;
#else
            case COMMAND_UNKNOWN42:
                i += 1;
                break;
#endif

            case COMMAND_SET_SILVER:
#ifndef TTT
                i += 3;
#else
                i += 2;
#endif
                break;

            case COMMAND_NPC_RECRUIT:
#ifndef TTT
                i += 2;
#else
                i += 3;
#endif
                break;

            case COMMAND_DISABLE_SPOT:
            case COMMAND_TEXT:
            case COMMAND_TEXT_PAR:
            case COMMAND_QUESTION:
            case COMMAND_QUESTION_PAR:
            case COMMAND_IF_RANDOM:
            case COMMAND_IF_REGISTER:
            case COMMAND_REGISTER_OFF:
            case COMMAND_REGISTER_ON:
            case COMMAND_IF_GAME_REG:
            case COMMAND_GAME_REG_ON:
            case COMMAND_NPC_TURN_TO_ME:
            case COMMAND_NPC_DELETE:
            case COMMAND_SOUND:
            case COMMAND_CARTOON:
            case COMMAND_PLAY_AV:
            case COMMAND_OBJECT_INC:
            case COMMAND_OBJECT_DEC:
            case COMMAND_SET_TMP_LEADER:
            case COMMAND_MAP_FOG:
                i += 2;
                break;

            case COMMAND_IF_DIRECTION:
                ++i;
                /* HACK direction 0x14 appears in a crypt under lonely stone in Breeland */
                if (i < spot->data_size && spot->data[i] != 0x13
                    && spot->data[i] != 0x14) {
                    ++i;
                }
                break;

            case COMMAND_DIE:
            case COMMAND_END:
            case COMMAND_IF_DAY:
            case COMMAND_DISMISS_TMP_LEADER:
            case COMMAND_MAP_NORMAL:
            case COMMAND_MAP_DARK:
            case COMMAND_MAP_LIGHT:
            case COMMAND_IF_MAP_DARK:
            case COMMAND_COMBAT:
            case COMMAND_CAN_NOT_MOVE:
            case COMMAND_CAN_MOVE:
            case COMMAND_SAVE_POSITION:
            case COMMAND_LOAD_POSITION:
            case COMMAND_EXIT_BUILDING:
            case COMMAND_47:
            case COMMAND_END_OF_GAME:
                i += 1;
                break;


            case COMMAND_TRUE_THEN:
            case COMMAND_FALSE_THEN:
                next_level = level + 1;
                i += 1;
                break;

            case COMMAND_ELSE:
                next_level = level;
                level--;
                i += 1;
                break;

            case COMMAND_ENDIF:
                level--;
                next_level = level;
                i += 1;
                break;

            case COMMAND_NPC_QUESTIONS:
                i += 2;
                while (spot->data[i] != 0xff) {
                    j = 0;
                    while (spot_question_letter(spot->data[i]) && j < 20) {
                        ++i;
                        ++j;
                    }
                    if (spot->data[i] == 0)
                        ++i;
                    else if (spot->data[i] == 0xff)
                        --i;
                    ++i;
                }
                ++i;
                break;

            case COMMAND_NPC_SET_NAME:
                i += 2;
                while (spot->data[i])
                    ++i;
                ++i;
                break;

            case COMMAND_OBJECTS_TO_BUY:
                i += 1;
                while (spot->data[i] != 0xff && i < spot->data_size - 1)
                    ++i;
                ++i;
                break;

            case COMMAND_ACTION:
                j = i;
                i += 2 + 5 * spot->data[i + 1];

                while (j + 5 < i &&
                       (i > spot->data_size ||
                        readint(spot->data + i - 2) < spot->label_start ||
                        readint(spot->data + i - 2) >=
                        spot->label_start + spot->data_size)) {
                    i -= 5;
                }

                if (i != j + 2 + 5 * spot->data[j + 1]) {
                    fprintf(stderr,
                            "lotr: WARNING: action command size changed from %d to %d\n",
                            spot->data[j + 1], (i - j - 2) / 5);
                    spot->data[j + 1] = (i - j - 2) / 5;
                }
                break;

            default:
unknown_command:
                unknown = 1;
                i = spot->data_size;
        }

        if (level < 0) {
            spot->commands_num = n;
            spot->not_parsed = 1;
            level = 0;
#ifndef TTT
            spot_print(spot);
            fprintf(stderr, "lotr: error: negative level\n");
            exit(1);
#else
            negative_level = 1;
#endif
        }

        spot->command_level[n] = level;
        level = next_level;

        ++n;
        if (unknown)
            break;
    }

    spot->commands_num = n;
    spot->not_parsed = spot->not_parsed || unknown;

    /* Check that all gotos point at valid command */
    for (j = 0; j < n; ++j) {
        k = spot->command_start[j];

        if (spot->data[k] == COMMAND_GOTO) {
            int addr = readint(spot->data + k + 1);

            if (spot_check_addr_in_spot(spot, addr) == -1) {
                i = addr - spot->label_start;
                if (spot->commands_num > last_commands_num)
                    goto new_parsing;
            }
        } else if (spot->data[k] == COMMAND_ACTION) {
            int num_actions = spot->data[k + 1];
            int l;
            for (l = 0; l < num_actions; ++l) {
                int addr = readint(spot->data + k + 1 + l * 5 + 4);
                if (spot_check_addr_in_spot(spot, addr) == -1) {
                    i = addr - spot->label_start;
                    if (spot->commands_num > last_commands_num)
                        goto new_parsing;
                }
            }
        }
    }

#ifdef TTT
    if (negative_level) {
        spot_print(spot);
        fprintf(stderr, "lotr: error: negative level\n");
        return;
    }
#endif

    if (i < spot->data_size) {
        fprintf(stderr, "lotr: too many commands in the spot\n");
        spot->not_parsed = 1;
        spot_print(spot);
#ifndef TTT
        exit(1);
#else
        return;
#endif
    }

    if (!unknown && i > spot->data_size) {
        if (spot->commands_num)
            spot->commands_num--;
        spot->not_parsed = 1;
        spot_print(spot);
        fprintf(stderr, "lotr: wrongly parsed spot i=0x%04x, size=%04d\n", i,
                spot->data_size);
        exit(1);
    }

    if (!unknown && level != 0 && spot_repair_action(spot)) {
        spot_init_commands(spot);
        return;
    }

    if (!unknown && level != 0) {
        spot->not_parsed = 1;
        spot_print(spot);
        fprintf(stderr, "lotr: spot command does not end at level 0\n");
    }

    if (unknown) {
        spot->not_parsed = 1;
        spot_print(spot);
        fprintf(stderr, "lotr: spot was not parsed completely\n");
#ifndef CD_VERSION
        /* TODO remove CDHACK */
        exit(1);
#endif
    }
#ifdef DEBUG
    spot_print(spot);
#endif


}



/*
  parse command spots
*/

void
spot_parse(Uint8 *data, int size, CommandSpot *spots[], int *spots_num)
{
    int s;
    int n;
    int i;
    CommandSpot *spot;


#ifndef TTT
#ifndef CD_VERSION
    if (size <= 0x100)
        goto corrupted;
    i = 0x100;
#else
    if (size <= 0x300)
        goto corrupted;
    i = 0x300;
#endif
#else
    if (size <= 0x300)
        goto corrupted;
    i = 0x300;
#endif
    n = 0;

    while (i < size) {
        s = readint(data + i);
        if (s == 0xffff)
            break;
        if (i + s > size)
            goto corrupted;

        spot = lotr_malloc(sizeof(CommandSpot));

        spot->headersize = readint(data + i + 2);
        if (spot->headersize > s)
            goto corrupted;

        spot->pythonspot = 0;

        spot->map = data[i + 4];
        spot->building = -1;

        spot->id = n;
        spot->flag = data[n];

        spot->data = lotr_malloc(s);
        memcpy(spot->data, data + i, s);
        spot->data_size = s;

        spot->label_start = i;
        spot_init_commands(spot);

        spots[n++] = spot;

        i += s;
    }

    *spots_num = n;

    return;

corrupted:
    fprintf(stderr, "lotr: corrupted game description data\n");
    exit(1);

}





/*
  free command spot
*/

void
spot_free(CommandSpot *spot)
{
    free(spot->data);
    free(spot);
}




/*
  return character name
  (including special characters like leader/ ringbearer, etc...)
*/


char *
spot_character_name(int id)
{
    if (id >= 0 && id < 0xf0) {
        if (character_exists(id))
            return character_get(id)->name;
        else
            return "null";
    }

    if (id == 0xf0)
        return "all";

    if (id == 0xf4)
        return "leader";

    if (id == 0xf7)
        return "Ringbearer";

    if (id == 0xfa || id == 0xfb)
        return "anybody except leader";

    if (id == 0xfe)
        return "choosed";

    if (id == 0xff)
        return "anybody";

    return "???";
}




/*
  return character
  (including special characters like leader/ ringbearer, etc...)
*/


Character *
spot_character_get(int id)
{

    Character *party[LOTR_PARTY_SIZE];
    int party_size;
    int i;

    if (id >= 0 && id < 0xf0) {
        if (character_exists(id))
            return character_get(id);
        else
            return NULL;
    }

    if (id == 0xf0) {
        fprintf(stderr,
                "lotr: WARNING - spot_character_get got parameter 0xf0 (whole party) this should not happen!");
        return NULL;
    }

    if (id == 0xf4) {
        return game_get_leader();
    }

    if (id == 0xf7) {
        party_size = game_get_party_characters(party);
        for (i = 0; i < party_size; ++i)
            if (party[i]->ring_mode != 0)
                return party[i];
        return character_get_ringbearer();
    }

    if (id == 0xfa || id == 0xfb) {
        party_size = game_get_party_characters(party);
        for (i = 0; i < party_size; ++i)
            if (party[i] != game_get_leader() && party[i]->map == game_get_leader()->map)       /*needed for Barrow Downs */
                return party[i];
        return NULL;
    }

    return NULL;
}


/*
  The people a script means. Besides people by number (below 0xf0) the
  original's interpreter knows groups, and command 0x02 sorts one of them
  by a test: who passes is 0xfa from then on, who does not 0xfb (0xfc and
  0xfd: one of these, by chance). The original takes the taken (inside Old
  Man Willow, in the barrow) out of the party for a while; here they stay
  in it, but on another map.
*/

static int spot_people[2][LOTR_PARTY_SIZE];     /* passed, did not */
static int spot_people_num[2];
static int spot_people_known;   /* 0x02 ran */
static int spot_people_one;     /* it chose among people picked by chance */
static int spot_doer = -1;      /* who did what the script waited for */

static int spot_pause = 0;      /* ticks a script still waits (0x19) */

void
spot_people_clear(void)
{
    spot_pause = 0;
    spot_people_known = 0;
    spot_people_num[0] = spot_people_num[1] = 0;
    spot_people_one = 0;
    spot_doer = -1;
}

int
spot_pausing(void)
{
    return spot_pause > 0;
}

void
spot_pause_end(void)
{
    if (spot_pause > 1)
        spot_pause = 1;
}

/* for the save game: known, one, doer, how many in each, their numbers */
int
spot_people_save(Uint8 buf[SPOT_PEOPLE_SAVED])
{
    int i, k, n = 0;

    buf[n++] = spot_people_known;
    buf[n++] = spot_people_one;
    buf[n++] = spot_doer & 0xff;
    buf[n++] = spot_people_num[0];
    buf[n++] = spot_people_num[1];
    for (k = 0; k < 2; ++k)
        for (i = 0; i < spot_people_num[k]; ++i)
            buf[n++] = spot_people[k][i];
    return n;
}

void
spot_people_load(const Uint8 *buf, int size)
{
    int i, k, n = 5;

    spot_people_clear();
    if (size < n || buf[3] > LOTR_PARTY_SIZE || buf[4] > LOTR_PARTY_SIZE
        || size != n + buf[3] + buf[4])
        return;
    for (k = 0; k < 2; ++k)
        for (i = 0; i < buf[3 + k]; ++i, ++n) {
            if (!character_exists(buf[n])) {
                spot_people_clear();
                return;
            }
            spot_people[k][spot_people_num[k]++] = buf[n];
        }
    spot_people_known = buf[0];
    spot_people_one = buf[1];
    spot_doer = character_exists(buf[2]) ? buf[2] : -1;
}


static int
spot_who(int id, Character *who[LOTR_PARTY_SIZE])
{
    Character *party[LOTR_PARTY_SIZE];
    Character *leader = game_get_leader();
    int i, k, n = 0, size, one = 0;

    if (id < 0xf0) {
        if (character_exists(id))
            who[n++] = character_get(id);
        return n;
    }

    size = game_get_party_characters(party);

    if (id >= 0xfa && id <= 0xfd) {
        k = (id == 0xfb || id == 0xfd);
        one = id >= 0xfc;
        if (spot_people_known) {
            for (i = 0; i < spot_people_num[k]; ++i)
                who[n++] = character_get(spot_people[k][i]);
        } else {
            /* an older save: those who are away, else all but the leader */
            for (i = 0; i < size; ++i)
                if (party[i] != leader && party[i]->map != leader->map)
                    who[n++] = party[i];
            if (n == 0)
                for (i = 0; i < size; ++i)
                    if (party[i] != leader)
                        who[n++] = party[i];
        }
    } else {
        for (i = 0; i < size; ++i) {
            int here = party[i]->map == leader->map && party[i]->life > 0;
            int ok = 0;

            switch (id) {
                case 0xf0:
                    ok = 1;
                    break;
                case 0xf1:
                    ok = here;
                    one = 1;
                    break;
                case 0xf4:
                    ok = party[i] == leader;
                    break;
                case 0xf6:
                    one = 1;
                    /* fall through */
                case 0xf5:
                    ok = here && party[i] != leader;
                    break;
                case 0xf7:
                    break;
                case 0xf9:
                    one = 1;
                    /* fall through */
                case 0xf8:
                    ok = here && !party[i]->ring_mode;
                    break;
                case 0xfe:
                    ok = party[i]->id == spot_doer;
                    break;
                case 0xff:
                    ok = here && party[i]->id != spot_doer;
                    break;
            }
            if (ok)
                who[n++] = party[i];
        }
        if (id == 0xf7) {
            who[0] = spot_character_get(id);
            n = who[0] != NULL;
        }
    }

    if (one && n > 1) {
        who[0] = who[lotr_rnd(n) - 1];
        n = 1;
    }
    return n;
}


/* who leaves by a script or turns on the others must not take the Ring
   along: nobody could go on */
static void
spot_keep_ring(Character *from)
{
    Character *party[LOTR_PARTY_SIZE];
    int i, j, size;

    for (i = 0; i < from->items_num; ++i)
        if (object_is_ring(from->items[i]))
            break;
    if (i == from->items_num)
        return;

    size = game_get_party_characters(party);
    for (j = 0; j < 2 * size; ++j) {
        Character *to = party[j % size];

        /* the living first */
        if (to == from || (j < size && to->life <= 0))
            continue;
        if (character_add_item(to, from->items[i])) {
            character_discard_item(from, i);
            from->ring_mode = 0;
            return;
        }
    }

    /* nobody has room for it */
    for (j = 0; j < 2 * size; ++j) {
        Character *to = party[j % size];

        if (to == from || (j < size && to->life <= 0))
            continue;
        character_make_room(to);
        character_add_item(to, from->items[i]);
        character_discard_item(from, i);
        from->ring_mode = 0;
        game_check_light();
        return;
    }
}


/* what a leaver does not wear goes to the others, as much as they can
   carry; the text for it, or "" */
static void
spot_hand_over(Character *from, char *text, int size)
{
    Character *party[LOTR_PARTY_SIZE];
    int i, j, n;

    text[0] = '\0';
    n = game_get_party_characters(party);
    for (i = 0; i < from->items_num;) {
        for (j = 0; j < n; ++j)
            if (!from->item_used[i] && party[j] != from
                && party[j]->life > 0
                && character_add_item(party[j], from->items[i]))
                break;
        if (j == n) {
            ++i;
            continue;
        }
        snprintf(text + strlen(text), size - strlen(text), "%s%s",
                 text[0] ? ", " : "", object_name(from->items[i]));
        character_discard_item(from, i);
    }
}


/* leaves the party and fights it */
static void
spot_turn_hostile(Character *character)
{
    if (game_in_party(character)) {
        spot_keep_ring(character);
        game_dismiss(character);
        character->willing_join = 0;
    }
    map_attacking_character(character->id);
}


/*
  Helper for printing spot strings to a resizeable buffer
 */
static char *spot_string = 0;
static int spot_string_size = 0;
static int spot_string_pos = 0;
#define SPOT_LINE_SIZE 1024

static void spot_string_print(const char *format, ...) ATTRIBUTE_PRINTF_1;

static void
spot_string_print(const char *format, ...)
{
    va_list va;
    int r;

    if (!spot_string) {
        spot_string_size = 16 * SPOT_LINE_SIZE;
        spot_string = lotr_malloc(spot_string_size);
    }

    if (spot_string_size - spot_string_pos <= SPOT_LINE_SIZE) {
        spot_string_size += 16 * SPOT_LINE_SIZE;
        spot_string = realloc(spot_string, spot_string_size);
        if (!spot_string) {
            fprintf(stderr, "lotr: can't rallocate memory\n");
            exit(1);
        }
    }

    va_start(va, format);
    r = vsnprintf(spot_string + spot_string_pos, SPOT_LINE_SIZE, format, va);
    va_end(va);
    if (r >= SPOT_LINE_SIZE) {
        fprintf(stderr,
                "lotr: trying to print too much at once during spot printing\n");
        exit(1);
    }
    spot_string_pos += r;
}


/*
  convert spot action to a readable string
*/
static const char *
spot_action_to_string(int id)
{
    switch (id) {
        case SPOT_ACTION_OBJECT:
            return "USE";
        case SPOT_ACTION_SKILL:
            return "SKILL";
        case SPOT_ACTION_MAGIC:
            return "MAGIC";
        case SPOT_ACTION_MOVE:
            return "MOVE";
        case SPOT_ACTION_TIMER:
            return "TIMER";
        case SPOT_ACTION_TRADE:
            return "TRADE";
        case SPOT_ACTION_ATTACK:
            return "ATTACK";
        case SPOT_ACTION_GET:
            return "GET";
        case SPOT_ACTION_DISCARD:
            return "DISCARD";
        case SPOT_ACTION_QUESTION:
            return "QUESTION";
        case SPOT_ACTION_BUY:
            return "BUY";
        case SPOT_ACTION_TALK:
            return "TALK";
        default:
            return "UNKNOWN";
    }
}


/*
  convert direction to a readable string
*/
static const char *
spot_direction_to_string(int dir)
{
#ifdef CD_VERSION
    dir = cddir_to_dir(dir);
#endif
    switch (dir) {
        case CHARACTER_UP:
            return "NORTH";
        case CHARACTER_LEFT:
            return "WEST";
        case CHARACTER_DOWN:
            return "SOUTH";
        case CHARACTER_RIGHT:
            return "EAST";
        case 0xff:
            return "ANY";
        default:
            return "UNKNOWN";
    }
}

/*
  convert direction to a readable string
*/
static const char *
spot_if_party_condition_to_string(int id)
{
    switch (id) {
        case IF_PARTY_CONDITION_HAS_SKILL:
            return "has_skill";
        case IF_PARTY_CONDITION_HAS_ITEM:
            return "has_item";
        case IF_PARTY_CONDITION_IN_PARTY:
            return "in_party";
        case IF_PARTY_CONDITION_SIZE:
            return "party_size";
        case IF_PARTY_CONDITION_HAVE_SILVER:
            return "have_silver";
        default:
            return "unknown";
    }
}

/*
  print command spot to a buffer
*/
char *
spot_get_string(const CommandSpot *spot)
{

    int i, j, jj, k, endcom, not_parsed;
    char question_key[21];
    spot_string_pos = 0;
    not_parsed = 0;

    if (spot == NULL)
        return "NULL\n";

    spot_string_print("command spot 0x%02x:\n", spot->id);

    i = 5;
    while (i + 6 < spot->headersize) {
        spot_string_print("   x=%04d y=%04d w=%d h=%d\n",
                          readint(spot->data + i),
                          readint(spot->data + i + 2), spot->data[i + 4],
                          spot->data[i + 5]);
        i += 6;
    }

    spot_string_print("header: ");
    for (i = 0; i < spot->headersize; ++i)
        spot_string_print("%02x ", spot->data[i]);
    spot_string_print(" (hex)\n");

    for (k = 0; k < spot->commands_num; ++k) {
        int command;

        i = spot->command_start[k];
        command = spot->data[i];

        spot_string_print("0x%04x: ", i + spot->label_start);
        for (j = 0; j < spot->command_level[k] * 2; ++j)
            spot_string_print(" ");

        switch (command) {

            case COMMAND_UNKNOWN1:
            case COMMAND_UNKNOWN7:
            case COMMAND_PARAGRAPHS:
            case COMMAND_UNKNOWNc:
            case COMMAND_UNKNOWNe:
            case COMMAND_UNKNOWNi:
            case COMMAND_UNKNOWNm:
#ifndef TTT
            case COMMAND_UNKNOWNg:
            case COMMAND_UNKNOWNf:
            case COMMAND_UNKNOWN42:
#endif

                if (k + 1 < spot->commands_num)
                    endcom = spot->command_start[k + 1];
                else
                    endcom = spot->data_size;

                spot_string_print("UNKNOWN: ");
                for (j = i; j < endcom; ++j)
                    spot_string_print("%02x ", spot->data[j]);
                spot_string_print(" (hex)");


                break;

            case COMMAND_PAUSE:
                spot_string_print("PAUSE: %d", readint(spot->data + i + 1));
                break;

            case COMMAND_NPC_INIT:
                spot_string_print("NPC_INIT: %s(0x%02x), type=0x%02x, val=0x%02x ",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1],
                                  spot->data[i + 2], spot->data[i + 3]);
                if (spot->data[i + 2] == 0x57)
                    spot_string_print("\"%s\"",
                                      game_get_text(spot->data[i + 3]));
                else
                    spot_string_print("(%s)", object_name(spot->data[i + 3]));

                break;

            case COMMAND_NPC_QUESTIONS:
                spot_string_print("NPC_QUESTIONS: %s(0x%02x)",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1]);

                j = i + 2;
                while (spot->data[j] != 0xff) {
                    spot_string_print("\n         ");
                    jj = 0;
                    while (spot_question_letter(spot->data[j]) && jj < 20) {
                        ++j;
                        ++jj;
                    }

                    strncpy(question_key, (char *)spot->data + j - jj, jj);
                    question_key[jj] = 0;

                    if (spot->data[j] == 0)
                        ++j;
                    else if (spot->data[j] == 0xff)
                        --j;
                    spot_string_print("%s \"%s\"", question_key,
                                      game_get_text(spot->data[j]));
                    ++j;
                }

                break;

            case COMMAND_NPC_SET_NAME:
                spot_string_print("NPC_SET_NAME: %s(0x%02x), %s",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1], spot->data + i + 2);
                break;

            case COMMAND_NPC_TURN_TO_ME:
                spot_string_print("NPC_TURN_TO_ME: %s(0x%02x)",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1]);
                break;

            case COMMAND_NPC_RECRUIT:
                spot_string_print("NPC_RECRUIT: %s(0x%02x)",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1]);
#ifdef TTT
                spot_string_print(", %02x", spot->data[i + 2]);
#endif
                break;

            case COMMAND_NPC_DISMISS:
                spot_string_print("NPC_DISMISS: %s(0x%02x), 0x%02x",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1], spot->data[i + 2]);
                break;

            case COMMAND_SET_TMP_LEADER:
                spot_string_print("SET_TMP_LEADER: %s(0x%02x)",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1]);
                break;

            case COMMAND_DISMISS_TMP_LEADER:
                spot_string_print("DISMISS_TMP_LEADER");
                break;

            case COMMAND_NPC_MOVE:
                spot_string_print("NPC_MOVE: %s(0x%02x), direction=0x%02x, x=%04d, y=%04d",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1],
                                  spot->data[i + 2],
                                  readint(spot->data + i + 3),
                                  readint(spot->data + i + 5));
                break;

            case COMMAND_NPC_CREATE:
                spot_string_print
                    ("NPC_CREATE: %s(0x%02x), relative=0x%02x, direction=0x%02x, unknown=%d%%, n=%d",
                     spot_character_name(spot->data[i + 5]),
                     spot->data[i + 5], spot->data[i + 1], spot->data[i + 2],
                     spot->data[i + 3], spot->data[i + 4]);

                for (j = 0; j < spot->data[i + 4]; ++j)
                    spot_string_print("\n                   x=%04d, y=%04d",
                                      readint(spot->data + i + 4 * j + 6),
                                      readint(spot->data + i + 4 * j + 8));

                break;

            case COMMAND_NPC_CHANGE_STAT:
                spot_string_print
                    ("NPC_CHANGE_STAT: npc=0x%02x, stat=0x%02x, +-=0x%02x, value=%02d, 0x%02x",
                     spot->data[i + 1], spot->data[i + 2], spot->data[i + 3],
                     spot->data[i + 4], spot->data[i + 5]);
                break;

            case COMMAND_NPC_DELETE:
                spot_string_print("NPC_DELETE: %s(0x%02x)",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1]);
                break;

            case COMMAND_MAP_FOG:
                spot_string_print("MAP_FOG: 0x%02x", spot->data[i + 1]);
                break;

            case COMMAND_MAP_NORMAL:
                spot_string_print("MAP_NORMAL");
                break;

            case COMMAND_MAP_DARK:
                spot_string_print("MAP_DARK");
                break;

            case COMMAND_MAP_LIGHT:
                spot_string_print("MAP_LIGHT");
                break;

            case COMMAND_IF_MAP_DARK:
                spot_string_print("IF_MAP_DARK");
                break;

            case COMMAND_GOTO:
                spot_string_print("GOTO: 0x%04x", readint(spot->data + i + 1));
                break;

            case COMMAND_DISABLE_SPOT:
                spot_string_print("DISABLE_SPOT: 0x%02x", spot->data[i + 1]);
                break;

            case COMMAND_TEXT:
                spot_string_print("TEXT: \"%s\"",
                                  game_get_text(spot->data[i + 1]));
                break;

            case COMMAND_QUESTION:
                spot_string_print("QUESTION: \"%s\"",
                                  game_get_text(spot->data[i + 1]));
                break;

            case COMMAND_TEXT_PAR:
                spot_string_print("TEXT_PAR: %d", spot->data[i + 1]);
                break;

            case COMMAND_QUESTION_PAR:
                spot_string_print("QUESTION_PAR: %d", spot->data[i + 1]);
                break;

            case COMMAND_ACTION:
                spot_string_print("ACTION: 0x%02x", spot->data[i + 1]);
                for (j = 0; j < spot->data[i + 1]; ++j) {
                    int action = spot->data[i + 2 + j * 5];
                    int param1 = spot->data[i + 3 + j * 5];
                    int param2 = spot->data[i + 4 + j * 5];
                    const char *param1_str = object_name(param1);
                    const char *param2_str = spot_character_name(param2);

                    if (action == SPOT_ACTION_MOVE)
                        param1_str = spot_direction_to_string(param1);
                    if (param2 == 0xff)
                        param2_str = "";

                    spot_string_print
                        ("\n           %s(0x%02x) %s(0x%02x), %s(0x%02x): goto 0x%04x",
                         spot_action_to_string(action), action,
                         param1_str, param1, param2_str, param2,
                         readint(spot->data + i + 5 + j * 5));
                }
                break;

            case COMMAND_IF_PARTY:
                spot_string_print
                    ("IF_PARTY: %s(0x%02x), %s(0x%02x), %s(0x%02x), 0x%02x",
                     spot_character_name(spot->data[i + 1]),
                     spot->data[i + 1],
                     spot_if_party_condition_to_string(spot->data[i + 2]),
                     spot->data[i + 2], object_name(spot->data[i + 3]),
                     spot->data[i + 3], spot->data[i + 4]);
                break;

            case COMMAND_02:
                spot_string_print("COMMAND_02: %s(0x%02x), 0x%02x, 0x%02x, 0x%02x",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1],
                                  spot->data[i + 2], spot->data[i + 3],
                                  spot->data[i + 4]);
                break;

            case COMMAND_NPC_SET_FLAGS:
                spot_string_print("NPC_SET_FLAGS: %s(0x%02x), %s(0x%02x), 0x%02x",
                                  spot_character_name(spot->data[i + 1]),
                                  spot->data[i + 1],
                                  spot_character_name(spot->data[i + 2]),
                                  spot->data[i + 2], spot->data[i + 3]);
                break;

#ifdef TTT
            case COMMAND_43:
                spot_string_print
                    ("COMMAND_43: building=%02x, %02x, %02x, floor=%d\n",
                     spot->building, spot->data[i + 5], spot->data[i + 6],
                     spot->data[i + 7]);
                break;
#endif

            case COMMAND_47:
                spot_string_print("COMMAND_47\n");
                break;

            case COMMAND_IF_RANDOM:
                spot_string_print("IF_RANDOM: %02x", spot->data[i + 1]);
                break;

            case COMMAND_IF_DIRECTION:
                spot_string_print("IF_DIRECTION: %s(%02x)",
                                  spot_direction_to_string(spot->data[i + 1]),
                                  spot->data[i + 1]);
                break;

            case COMMAND_IF_DAY:
                spot_string_print("IF_DAY");
                break;

            case COMMAND_END_OF_GAME:
                spot_string_print("END_OF_GAME");
                break;

            case COMMAND_GAME_REG_OFF:
                spot_string_print("GAME_REG_OFF: 0x%02x", spot->data[i + 1]);
                break;

            case COMMAND_IF_REGISTER:
                spot_string_print("IF_REGISTER: 0x%02x", spot->data[i + 1]);
                if (map_get_register(spot->data[i + 1]))
                    spot_string_print(" (true)");
                else
                    spot_string_print(" (false)");
                break;

            case COMMAND_REGISTER_OFF:
                spot_string_print("REGISTER_OFF: 0x%02x", spot->data[i + 1]);
                break;

            case COMMAND_REGISTER_ON:
                spot_string_print("REGISTER_ON: 0x%02x", spot->data[i + 1]);
                break;


            case COMMAND_IF_GAME_REG:
                spot_string_print("IF_GAME_REG: 0x%02x", spot->data[i + 1]);
                break;

            case COMMAND_GAME_REG_ON:
                spot_string_print("GAME_REG_ON: 0x%02x", spot->data[i + 1]);
                break;

            case COMMAND_TRUE_THEN:
                spot_string_print(" TRUE_THEN");
                break;

            case COMMAND_FALSE_THEN:
                spot_string_print(" FALSE_THEN");
                break;

            case COMMAND_ELSE:
                spot_string_print(" ELSE");
                break;

            case COMMAND_ENDIF:
                spot_string_print(" ENDIF");
                break;

            case COMMAND_TELEPORT:
                spot_string_print
                    ("TELEPORT: %02x, dir=%02x, x=%04d, y=%04d, map=%d, %02x",
                     spot->data[i + 1], spot->data[i + 2],
                     readint(spot->data + i + 3), readint(spot->data + i + 5),
                     spot->data[i + 7], spot->data[i + 8]);
                break;

            case COMMAND_SOUND:
                spot_string_print("SOUND: index=0x%04x", spot->data[i + 1]);
                break;

            case COMMAND_CARTOON:
                spot_string_print("CARTOON: cartoon=%d",
                                  spot->data[i + 1] + 1);
                break;

            case COMMAND_PLAY_AV:
                spot_string_print("PLAY_AV: av=%d", spot->data[i + 1] + 1);
                break;

            case COMMAND_COMBAT:
                spot_string_print("COMBAT");
                break;

            case COMMAND_SET_SILVER:
#ifndef TTT
                spot_string_print("SET_SILVER: amount=%04d",
                                  readint(spot->data + i + 1));
#else
                spot_string_print("ADD_SILVER: amount=%02d",
                                  spot->data[i + 1]);
#endif
                break;

            case COMMAND_OBJECTS_HERE:
                spot_string_print("OBJECTS_HERE: index=%04x",
                                  readint(spot->data + i + 1));
                break;

            case COMMAND_OBJECT_INC:
                spot_string_print("OBJECT_INC: index=%02x",
                                  spot->data[i + 1]);
                break;

            case COMMAND_OBJECT_DEC:
                spot_string_print("OBJECT_DEC: index=%02x",
                                  spot->data[i + 1]);
                break;

            case COMMAND_SET_OBJECT:
                spot_string_print("SET_OBJECT: index=%02x, value=%02x",
                                  spot->data[i + 1], spot->data[i + 2]);
                break;

            case COMMAND_IF_OBJECTS_HERE:
                spot_string_print("IF_OBJECTS_HERE: index=%04x, %02x",
                                  readint(spot->data + i + 1),
                                  spot->data[i + 3]);
                break;

            case COMMAND_IF_OBJECTS_AT_LEAST:
                spot_string_print("IF_OBJECTS_AT_LEAST: index=%04x, %02x",
                                  readint(spot->data + i + 1),
                                  spot->data[i + 3]);
                break;

            case COMMAND_OBJECTS_TO_BUY:
                spot_string_print("OBJECTS_TO_BUY: ");
                for (j = i + 1; spot->data[j] != 0xff; ++j)
                    spot_string_print("(%s), ", object_name(spot->data[j]));
                break;

            case COMMAND_SKILLS_HERE:
                spot_string_print("SKILLS_HERE: index=%04x",
                                  readint(spot->data + i + 1));
                break;

            case COMMAND_END:
                spot_string_print("END");
                break;

            case COMMAND_DIE:
                spot_string_print("DIE");
                break;

#ifdef TTT
            case COMMAND_IF_PARTY_ACTIVE:
                spot_string_print("IF_PARTY_ACTIVE %d", spot->data[i + 1]);
                break;

            case COMMAND_ACTIVATE_PARTY:
                spot_string_print("ACTIVATE_PARTY %d, text=\"%s\"",
                                  spot->data[i + 1],
                                  spot_chapter_texts[spot->data[i + 2]]);
                break;
#endif

            case COMMAND_CAN_NOT_MOVE:
                spot_string_print("CAN_NOT_MOVE");
                break;

            case COMMAND_CAN_MOVE:
                spot_string_print("CAN_MOVE");
                break;

            case COMMAND_SAVE_POSITION:
                spot_string_print("SAVE_POSITION");
                break;

            case COMMAND_LOAD_POSITION:
                spot_string_print("LOAD_POSITION");
                break;

            case COMMAND_EXIT_BUILDING:
                spot_string_print("EXIT_BUILDING");
                break;

            case COMMAND_SET_TIMER:
                spot_string_print("SET_TIMER: %04x",
                                  readint(spot->data + i + 1));
                break;

            default:
                spot_string_print("UNKNOWN (len): ");
                for (; i < spot->data_size; ++i)
                    spot_string_print("%02x ", spot->data[i]);

                not_parsed = 1;
        }

        spot_string_print("\n");

    }

    if (not_parsed) {
        spot_string_print("\nCOMPLETE LIST: ");
        for (i = 0; i < spot->data_size; ++i)
            spot_string_print("%02x ", spot->data[i]);
    }

    if (spot->pythonspot)
        spot_string_print("PYTHON SPOT id=%d\n", spot->id);

    return spot_string;
}

/*
  print command spot
*/

void
spot_print(const CommandSpot *spot)
{
    printf("\n\n");
    puts(spot_get_string(spot));
}


/*
  start running command spot
*/

int
spot_start(CommandSpot *spot)
{
    spot->pos = 0;
    spot_objects = NULL;
    buy_objects = NULL;
#ifdef EXTENDED
    if (spot->pythonspot)
        pythonspot_start(spot->id);
#endif
    return spot_continue(spot);
}


/*
  proceed to the next command on the same level
 */

void
spot_next_on_level(CommandSpot *spot)
{
    int level = spot->command_level[spot->pos];
    spot->pos++;
    while (spot->pos < spot->commands_num &&
           spot->command_level[spot->pos] != level)
        spot->pos++;

    if (!spot->not_parsed && spot->pos >= spot->commands_num) {
        fprintf(stderr, "lotr: wrong spot command IF/ELSE/ENDIF nesting\n");
        exit(1);
    }

}



/*
  goto address
  return: -1 nothing important - proceed in script
           0 script should end immediately
           1 script should wait for user interaction
 */
int
spot_goto(CommandSpot *spot, int address)
{
    int i;

    if (address < spot->label_start
        || address >= spot->label_start + spot->data_size) {
        CommandSpot *spot = map_get_spot_by_addr(address);
        int r;

        if (!spot)
            goto invalid_address;

        r = spot_goto(spot, address);
        if (r < 0)
            return spot_continue(spot);

        return r;
    }

    for (i = 0; i < spot->commands_num; ++i)
        if (spot->command_start[i] + spot->label_start == address) {
            spot->pos = i;
            return -1;
        }

invalid_address:
    spot_print(spot);
    fprintf(stderr, "lotr: could not find address %04x\n", address);
    return 0;
}



/*
   change characters stat, as the original does: between 0 and 100; who has
   no life, endurance or will left is dead and gone, while a lesser wound
   leaves at least 6, so that nobody is knocked out by a script
*/

void
spot_change_stat(Character *character, int stat, int sign, int value)
{
    int *what;

    if (sign == 0xff)
        value = -value;
    if (sign != 0xff && sign != 1)
        fprintf(stderr, "lotr: WARNING unknown change stat sign=%02x\n",
                sign);

    switch (stat) {
        case 0x10:
            what = &character->dex;
            break;
        case 0x11:
            what = &character->life;
            break;
        case 0x12:
            what = &character->str;
            break;
        case 0x13:
            what = &character->will;
            break;
        case 0x15:
            what = &character->luck;
            break;
        case 0x16:
            what = &character->end;
            if (value > 0)
                character->life += value;
            break;
        default:
            fprintf(stderr, "lotr: WARNING unknown stat number=%02x\n", stat);
            return;
    }

    *what += value;
    if (*what > 100)
        *what = 100;
    if (*what <= 0) {
        *what = 0;
        if (value < 0 && (stat == 0x11 || stat == 0x13 || stat == 0x16))
            character->life = 0;
    } else if (stat == 0x11 && value < 0 && *what < 6)
        *what = 6;

    if (character->life > character->end)
        character->life = character->end;

    if (character->life <= 0) {
        character->life = 0;
        if (game_in_party(character))
            game_character_dead(character);
        else {
            map_remove_character(character->id);
            character->map = -1;
        }
    }

}


/*
   spot if party command
*/

int
spot_if_party(Character *character, int a, int b, int c)
{

    int i;
    int codes[10];

    if (character == NULL) {
        fprintf(stderr, "lotr: spot_if_party got NULL character\n");
        return 0;
    }

    switch (a) {

        case IF_PARTY_CONDITION_STAT:  /* a stat, against chance: b is what
                                           (as NPC_CHANGE_STAT's), c how
                                           hard it is */
            switch (b) {
                case 0x10:
                    i = character->dex;
                    break;
                case 0x11:
                    i = character->life;
                    break;
                case 0x12:
                    i = character->str;
                    break;
                case 0x13:
                    i = character->will;
                    break;
                case 0x15:
                    i = character->luck;
                    break;
                case 0x16:
                    i = character->end;
                    break;
                default:
                    return 0;
            }
            return i > c + lotr_rnd(101) - 1;

        case IF_PARTY_CONDITION_HAS_SKILL:     /* if has skill */
            for (i = 0; i < character->skills_num; ++i)
                if (character->skills[i] == b)
                    return 1;
            return 0;

        case IF_PARTY_CONDITION_HAS_ITEM:      /* if has item */
            for (i = 0; i < character->items_num; ++i)
                if (character->items[i] == b)
                    return 1;
            return 0;

        case IF_PARTY_CONDITION_IN_PARTY:      /* if is in party */
            if (b == 0x08)
                return character == game_get_leader();

            if (b == 0x20)
                return game_in_party(character);

            if (b == 0x80)      /* is there at all */
                return 1;

            fprintf(stderr, "lotr: WARNING unknown IF_PARTY type=%02x %02x\n",
                    a, b);
            return 0;


        case IF_PARTY_CONDITION_SIZE:  /* the party size equals */
            return game_get_party(codes) == b;

        case IF_PARTY_CONDITION_HAVE_SILVER:   /* the party has some silver */
            return game_get_silver() > 0;

        default:
            fprintf(stderr, "lotr: WARNING unknown IF_PARTY type=%02x\n", a);
            return 0;
    }

    return 1;
}


/*
  set if result
 */

void
spot_if_result(CommandSpot *spot, int result)
{
#ifdef EXTENDED
    if (spot->pythonspot)
        pythonspot_if_result(result);
#endif
    spot->if_result = result;
}


/* the script has shown a text since it began, or since this was asked */
static int spot_told = 0;

Uint8 *
spot_told_of(void)
{
    int told = spot_told;

    spot_told = 0;
    return told && spot_objects && *spot_objects != 0xff ? spot_objects : NULL;
}


/* is the walk that command k (NPC_MOVE) starts nobody's concern: the one
   who walks is taken away at its end, and only a sound comes between */
static int
spot_walks_off(CommandSpot *spot, int k)
{
    int id = spot->data[spot->command_start[k] + 1];

    if (id >= 0xf0 || combat_get_mode())
        return 0;
    while (++k < spot->commands_num) {
        const Uint8 *data = spot->data + spot->command_start[k];

        if (data[0] == COMMAND_NPC_DELETE)
            return data[1] == id;
        if (data[0] != COMMAND_SOUND)
            return 0;
    }
    return 0;
}


/*
  continue running command spot
*/

int
spot_continue(CommandSpot *spot)
{
    int i, j, jj, n;
    int x, y;
    int r;
    int relative;
    Character *character = NULL;
    Character *leader;
    char name[20];
    char text[300], message[400];

    Character *party[LOTR_PARTY_SIZE];
    Character *who[LOTR_PARTY_SIZE];
    int party_size;
    static int spot_paragraph;  /* of COMMAND_PARAGRAPHS: shown so far */

    if (spot == NULL)
        return 0;

#ifdef EXTENDED
    if (spot->pythonspot)
        return pythonspot_continue(spot->id);
#endif

    if (spot_pause > 0 && --spot_pause > 0)
        return 1;

    party_size = game_get_party_characters(party);

    while (spot->pos < spot->commands_num) {
        i = spot->command_start[spot->pos];

        deeds_command(spot->map, spot->id, spot->label_start + i);

        /* (for spot_told_of()) */
        if (spot->data[i] == COMMAND_TEXT
            || spot->data[i] == COMMAND_TEXT_PAR)
            spot_told = 1;

        switch (spot->data[i]) {

            case COMMAND_47:
                spot->pos++;
                break;

            case COMMAND_02:
                spot->pos++;
                n = spot_who(spot->data[i + 1], who);
                /* only one of them can be meant */
                spot_people_one = spot->data[i + 1] == 0xf6
                    || spot->data[i + 1] == 0xfc
                    || spot->data[i + 1] == 0xfd;
                spot_people_num[0] = spot_people_num[1] = 0;
                for (j = 0; j < n; ++j) {
                    int out;

                    if (who[j]->map != game_get_leader()->map)
                        continue;
                    out = !spot_if_party(who[j], spot->data[i + 2],
                                         spot->data[i + 3],
                                         spot->data[i + 4]);
                    spot_people[out][spot_people_num[out]++] = who[j]->id;
                }
                spot_people_known = 1;
                break;

            case COMMAND_PARAGRAPHS:
                if (spot_paragraph < spot->data[i + 1]) {
                    journal_add_paragraph(spot->data[i + 2 + spot_paragraph]);
                    gui_paragraph(spot->data[i + 2 + spot_paragraph]);
                    ++spot_paragraph;
                    return 1;
                }
                spot_paragraph = 0;
                spot->pos++;
                break;

#ifdef TTT
            case COMMAND_43:
                spot->pos++;
                spot_if_result(spot, 1);
                break;
#endif

            case COMMAND_UNKNOWN1:
#ifndef TTT
            case COMMAND_UNKNOWN42:
            case COMMAND_UNKNOWNm:
#endif
                spot->pos++;
                break;


            case COMMAND_PAUSE:
                /* the map is shown as it is now, in mist mostly */
                spot->pos++;
                spot_pause = (readint(spot->data + i + 1) * 11 + 5) / 10;
                if (spot_pause > 0)
                    return 1;
                break;

            case COMMAND_NPC_INIT:
                spot->pos++;
                if (spot->data[i + 1] == 0xf0) {
                    for (j = 0; j < party_size; ++j)
#ifdef CD_VERSION
                        /* cd version uses different direction codes */
                        if (spot->data[i + 2] == 0xa)   /* direction */
                            character_command_npc_init(party[j],
                                                       spot->data[i + 2],
                                                       cddir_to_dir(spot->data
                                                                    [i + 3]));
                        else
#endif
                            character_command_npc_init(party[j],
                                                       spot->data[i + 2],
                                                       spot->data[i + 3]);
                    break;
                }

                character = spot_character_get(spot->data[i + 1]);

                if (character) {
#ifdef CD_VERSION
                    /* cd version uses different direction codes */
                    if (spot->data[i + 2] == 0xa)       /* direction */
                        character_command_npc_init(character,
                                                   spot->data[i + 2],
                                                   cddir_to_dir(spot->data
                                                                [i + 3]));
                    else
#endif
                        character_command_npc_init(character,
                                                   spot->data[i + 2],
                                                   spot->data[i + 3]);
                }
                break;

            case COMMAND_NPC_SET_NAME:
                spot->pos++;
                character = spot_character_get(spot->data[i + 1]);
                if (character == NULL)
                    break;
                strncpy(character->name, (char *)spot->data + i + 2, 19);
                character->name[19] = 0;
                break;

            case COMMAND_NPC_QUESTIONS:
                spot->pos++;
                character = spot_character_get(spot->data[i + 1]);
                character->pythontexts = 0;
                if (character == NULL)
                    break;
                j = 1;
                i += 2;
                while (spot->data[i] != 0xff) {
                    jj = 0;
                    while (spot->data[i] && jj < 10) {
                        character->texts[j++] = spot->data[i++];
                        ++jj;
                    }
                    if (!spot->data[i])
                        character->texts[j++] = spot->data[i++];
                    character->texts[j++] = spot->data[i++];
                }
                character->texts[j++] = spot->data[i++];
                break;

            case COMMAND_NPC_TURN_TO_ME:
                spot->pos++;
                character = game_get_leader();
                map_character_turn_to(spot->data[i + 1], character->x,
                                      character->y);
                break;

            case COMMAND_NPC_CHANGE_STAT:
                spot->pos++;
                n = spot_who(spot->data[i + 1], who);
                for (j = 0; j < n; ++j) {
                    /* by chance between the two, for each anew */
                    int most = spot->data[i + 4], least = spot->data[i + 5];

                    if (least < most)
                        most = least + lotr_rnd(most - least + 1) - 1;
                    spot_change_stat(who[j], spot->data[i + 2],
                                     spot->data[i + 3], most);
                }
                break;

            case COMMAND_NPC_MOVE:
                /* the game goes on while they leave */
                if (spot_walks_off(spot, spot->pos)) {
                    spot->pos++;
                    game_walk_off(spot->data[i + 1],
                                  readint(spot->data + i + 3),
                                  readint(spot->data + i + 5));
                    break;
                }
                lotr_input_disable();
                lotr_reset_keyboard();
#ifndef CD_VERSION
                if (map_character_move
                    (spot->data[i + 1], readint(spot->data + i + 3),
                     readint(spot->data + i + 5), spot->data[i + 2]))
#else
                if (map_character_move
                    (spot->data[i + 1], readint(spot->data + i + 3),
                     readint(spot->data + i + 5),
                     cddir_to_dir(spot->data[i + 2])))
#endif
                    return 1;
                else
                    spot->pos++;
                lotr_input_enable();
                break;

            case COMMAND_NPC_DELETE:
                spot->pos++;
                /* (on their way out: taken off the map at the end) */
                if (!game_is_walking_off(spot->data[i + 1]))
                    map_remove_character(spot->data[i + 1]);
                character = character_get(spot->data[i + 1]);
                character->map = -1;
                character_deleted(spot->data[i + 1], map_get_id());
                /* FIXME
                   character->actived = 1; */
                break;

            case COMMAND_NPC_RECRUIT:
                spot->pos++;
                if (spot->data[i + 1] == 0xfa) {
                    game_set_follow(1);
                    n = spot_who(0xfa, who);
                    for (j = 0; j < n && spot_people_one; ++j)
                        game_recruit(who[j], 1);
                    break;
                }
                if (spot->data[i + 1] < 0xf0) {
                    character = character_get(spot->data[i + 1]);
                    character->party_id = spot->data[i + 2];
                    game_recruit(character_get(spot->data[i + 1]), 1);
                }
                break;

            case COMMAND_NPC_DISMISS:
                spot->pos++;
                if (spot->data[i + 1] == 0xfa) {
                    if (!spot_people_known || !spot_people_one) {
                        game_set_follow(0);
                        break;
                    }
                    /* one who loses their mind */
                    n = spot_who(0xfa, who);
                    for (j = 0; j < n; ++j) {
                        spot_keep_ring(who[j]);
                        game_dismiss(who[j]);
                    }
                    break;
                }
                character = spot_character_get(spot->data[i + 1]);
                if (spot->data[i + 1] == 0xfb)
                    character = NULL;
                if (character != NULL) {
                    text[0] = '\0';
                    if (spot->data[i + 1] != 0xf7
                        && game_in_party(character)) {
                        spot_keep_ring(character);
                        /* the original let one choose what they give back */
                        if (spot->data[i + 2])
                            spot_hand_over(character, text, sizeof(text));
                    }
                    game_dismiss(character);
#ifndef TTT
                    /* Gandalf falls at the bridge of Moria: Galadriel asks
                       for him (10:52) if this is set. No script does; the
                       original forgot, and nobody ever saw it */
                    if (character->id == 0xa5 && spot->map == 9
                        && spot->id == 0x1e)
                        game_set_register(0x14, 1);
#endif
                    /* the original leaves them as willing as they were: the
                       ponies can be fetched from their stables, Bilbo from
                       his room */
                    if (character->id != 0x0c && character->id != 0x0d
                        && character->id != 0xbe)
                        character->willing_join = 0;
                    if (text[0]) {
                        snprintf(message, sizeof(message),
                                 "%s leaves you: %s.", character->name, text);
                        gui_message(message, 0);
                        return 1;
                    }
                }
                break;

            case COMMAND_SET_TMP_LEADER:
                spot->pos++;
                character = spot_character_get(spot->data[i + 1]);
                if (character != NULL)
                    game_set_tmp_leader(character);
                break;

            case COMMAND_DISMISS_TMP_LEADER:
                spot->pos++;
                game_dismiss_tmp_leader();
                break;

            case COMMAND_DISABLE_SPOT:
                spot->pos++;
                map_get_spot_number(spot->data[i + 1])->flag = 0;
                break;

            case COMMAND_ACTION:
                return 0;

            case COMMAND_TELEPORT:
                spot->pos++;
                if (spot->data[i + 8] >= 0xfa) {
                    n = spot_who(spot->data[i + 8], who);
                    for (j = 0; j < n; ++j)
                        map_character_teleport(who[j], spot->data[i + 1],
                                               readint(spot->data + i + 3),
                                               readint(spot->data + i + 5),
#ifndef CD_VERSION
                                               spot->data[i + 2],
#else
                                               cddir_to_dir(spot->data[i + 2]),
#endif
                                               spot->data[i + 7]);
                    spot_if_result(spot, n > 0);
                    if (n > 0)
                        return 1;
                    break;
                }
                if (spot->data[i + 8] != 0xf0)
                    character = spot_character_get(spot->data[i + 8]);
                if (spot->data[i + 8] == 0xf0
                    || character == game_get_leader()) {
                    /* first: with a map of other spots this one is gone */
                    spot_if_result(spot, 1);
#ifndef CD_VERSION
                    game_leader_teleport(spot->data[i + 1],
                                         readint(spot->data + i + 3),
                                         readint(spot->data + i + 5),
                                         spot->data[i + 2],
                                         spot->data[i + 7]);
#else
                    game_leader_teleport(spot->data[i + 1],
                                         readint(spot->data + i + 3),
                                         readint(spot->data + i + 5),
                                         cddir_to_dir(spot->data[i + 2]),
                                         spot->data[i + 7]);
#endif
                    return 1;
                }
                if (character != NULL) {
#ifndef CD_VERSION
                    map_character_teleport(character, spot->data[i + 1],
                                           readint(spot->data + i + 3),
                                           readint(spot->data + i + 5),
                                           spot->data[i + 2],
                                           spot->data[i + 7]);
#else
                    map_character_teleport(character, spot->data[i + 1],
                                           readint(spot->data + i + 3),
                                           readint(spot->data + i + 5),
                                           cddir_to_dir(spot->data[i + 2]),
                                           spot->data[i + 7]);
#endif
                    spot_if_result(spot, 1);
                    return 1;
                }

                spot_if_result(spot, 0);
                break;

            case COMMAND_REGISTER_ON:
                spot->pos++;
                map_set_register(spot->data[i + 1], 1);
                break;

            case COMMAND_REGISTER_OFF:
                spot->pos++;
                map_set_register(spot->data[i + 1], 0);
                break;

            case COMMAND_IF_REGISTER:
                spot->pos++;
                spot_if_result(spot, map_get_register(spot->data[i + 1]));
                break;

            case COMMAND_IF_GAME_REG:
                spot->pos++;
                spot_if_result(spot, game_get_register(spot->data[i + 1]));
                break;

            case COMMAND_GAME_REG_ON:
                spot->pos++;
                game_set_register(spot->data[i + 1], 1);
                break;

            case COMMAND_GAME_REG_OFF:
                spot->pos++;
                game_set_register(spot->data[i + 1], 0);
                break;

            case COMMAND_IF_PARTY:
                spot->pos++;
                if (spot->data[i + 1] == 0xf0) {
                    for (j = 0; j < party_size; ++j)
                        if (spot_if_party
                            (party[j], spot->data[i + 2], spot->data[i + 3],
                             spot->data[i + 4]))
                            break;

                    spot_if_result(spot, j < party_size);
                    break;
                }
                /* Hack for two broken spots, in the barrow hills (Ranger
                   lore) and by the road to the Buckland Ferry (Hobbit
                   lore): a skill where somebody's number belongs */
                if ((spot->data[i + 1] == 0x5c || spot->data[i + 1] == 0x59)
                    && spot->data[i + 2] == 0x0a
                    && spot->data[i + 3] == 0x20
                    && spot->data[i + 4] == 0xff) {
                    for (j = 0; j < party_size; ++j)
                        if (spot_if_party
                            (party[j], IF_PARTY_CONDITION_HAS_SKILL,
                             spot->data[i + 1],
                             0x00))
                            break;

                    spot_if_result(spot, j < party_size);
                    break;
                }


                n = spot_who(spot->data[i + 1], who);
                for (j = 0; j < n; ++j)
                    if (spot_if_party(who[j], spot->data[i + 2],
                                      spot->data[i + 3], spot->data[i + 4]))
                        break;
                spot_if_result(spot, j < n);
                break;

            case COMMAND_IF_OBJECTS_HERE:
                spot->pos++;
                j = readint(spot->data + i + 1);
                spot_if_result(spot,
                               map_get_objects()[j] == spot->data[i + 3]);
                break;

            case COMMAND_IF_OBJECTS_AT_LEAST:
                spot->pos++;
                j = readint(spot->data + i + 1);
                spot_if_result(spot,
                               map_get_objects()[j] >= spot->data[i + 3]);
                break;

            case COMMAND_OBJECT_INC:
                spot->pos++;
                j = spot->data[i + 1];
                map_get_objects()[j]++;
                break;

            case COMMAND_OBJECT_DEC:
                spot->pos++;
                j = spot->data[i + 1];
                map_get_objects()[j]--;
                break;

            case COMMAND_SET_OBJECT:
                spot->pos++;
                j = spot->data[i + 1];
                map_get_objects()[j] = spot->data[i + 2];
                break;

            case COMMAND_SKILLS_HERE:
            case COMMAND_OBJECTS_HERE:
                spot->pos++;
                j = readint(spot->data + i + 1);
                spot_objects = map_get_objects() + j;
#ifdef TTT
                if (spot->data[i] == COMMAND_OBJECTS_HERE) {
                    gui_message("You see items here you might use.", 0);
                    return 1;
                }
#endif
                break;

            case COMMAND_OBJECTS_TO_BUY:
                spot->pos++;
                buy_objects = spot->data + i + 1;
                break;

            case COMMAND_SET_SILVER:
                spot->pos++;
#ifndef TTT
                game_set_silver(readint(spot->data + i + 1));
#else
                game_add_silver(spot->data[i + 1]);
#endif
                break;

            case COMMAND_TRUE_THEN:
                if (!spot->if_result) {
                    spot_next_on_level(spot);
                    spot->pos++;
                } else
                    spot->pos++;
                break;

            case COMMAND_IF_DAY:
                spot->pos++;
                spot_if_result(spot, !map_is_night());
                break;

            case COMMAND_IF_RANDOM:
                spot->pos++;
                spot_if_result(spot, lotr_rnd(99) < spot->data[i + 1]);
                break;

            case COMMAND_IF_DIRECTION:
                spot->pos++;
#ifndef CD_VERSION
                spot_if_result(spot,
                               game_get_leader()->direction ==
                               spot->data[i + 1]);
#else
                spot_if_result(spot,
                               game_get_leader()->direction ==
                               cddir_to_dir(spot->data[i + 1]));
#endif
                /* HACK for a crypt under lonely stone in Breeland */
                if (spot->data[i + 1] == 0x14)
                    spot_if_result(spot, game_get_leader()->direction == CHARACTER_DOWN);

                break;

            case COMMAND_FALSE_THEN:
                if (spot->if_result) {
                    spot_next_on_level(spot);
                    spot->pos++;
                } else
                    spot->pos++;
                break;

            case COMMAND_ENDIF:
                spot->pos++;
                break;

            case COMMAND_ELSE:
                spot_next_on_level(spot);
                break;

            case COMMAND_GOTO:
                r = spot_goto(spot, readint(spot->data + i + 1));
                if (r >= 0)
                    return r;
                break;

            case COMMAND_TEXT:
                journal_add_text(game_get_text(spot->data[i + 1]));
                gui_message(game_get_text(spot->data[i + 1]), 0);
                spot->pos++;
                return 1;

            case COMMAND_QUESTION:
                gui_question(game_get_text(spot->data[i + 1]));
                spot->pos++;
                return 1;

            case COMMAND_TEXT_PAR:
                journal_add_paragraph(spot->data[i + 1]);
                gui_paragraph(spot->data[i + 1]);
                spot->pos++;
                return 1;

            case COMMAND_QUESTION_PAR:
                journal_add_paragraph(spot->data[i + 1]);
                gui_paragraph_question(spot->data[i + 1]);
                spot->pos++;
                return 1;

            case COMMAND_SOUND:
                sound_play(spot->data[i + 1]);
                spot->pos++;
                return 1;

            case COMMAND_SET_TIMER:
                game_set_timer(readint(spot->data + i + 1) + 1);
                spot->pos++;
                return 1;

            case COMMAND_CARTOON:
#ifndef DEMO
                snprintf(name, sizeof(name), "cart%d", spot->data[i + 1] + 1);
                play_music();
#else
                snprintf(name, sizeof(name), "democrt%d", spot->data[i + 1] + 1);
#endif
                cartoon_play(name);

                if (spot->data[i + 1] + 1 == 11)
                    exit(0);    /* You have won */

                graphics_clear_screen();
                gui_set_palette();
                gui_clear();
                map_set_palette();
                shapes_set_palette();

                spot->pos++;
                return 1;

            case COMMAND_PLAY_AV:

#ifdef CD_VERSION

                av_playnum(spot->data[i + 1]);

                graphics_clear_screen();
                gui_set_palette();
                gui_clear();
                map_set_palette();
                shapes_set_palette();

                spot->pos++;
                return 1;
#else
                fprintf(stderr, "lotr: PLAY_AV command not implemented\n");
                fprintf(stderr, "(recompile with CD_VERSION support)\n");
                spot->pos++;
                break;
#endif


            case COMMAND_MAP_FOG:
                map_set_mode(MAP_FOG, spot->data[i + 1]);
                spot->pos++;
                break;

            case COMMAND_MAP_LIGHT:
            case COMMAND_MAP_NORMAL:
                map_set_mode(MAP_NORMAL, 0);
                spot->pos++;
                break;

            case COMMAND_MAP_DARK:
                map_set_dark();
                game_check_light();
                spot->pos++;
                break;

            case COMMAND_IF_MAP_DARK:
                spot->pos++;
                spot_if_result(spot, map_is_dark());
                break;

            case COMMAND_NPC_CREATE:
                spot->pos++;

                character = character_get(spot->data[i + 5]);
                relative = spot->data[i + 1];

#ifndef CD_VERSION
                if (spot->data[i + 2] < 5)
                    character->direction = spot->data[i + 2];
#else
                if (spot->data[i + 2] < 9)
                    character->direction = cddir_to_dir(spot->data[i + 2]);
#endif
                /* this is probably not right
                   character->life=character->end*spot->data[i+3]/100;
                 */
                character->life = character->end;

                leader = game_get_leader();

                n = spot->data[i + 4];
                for (j = 0; j < n; ++j) {
                    x = readint(spot->data + i + 4 * j + 6);
                    y = readint(spot->data + i + 4 * j + 8);
                    if (relative) {
                        /* 16 bits, signed */
                        if (x > 0x8000)
                            x = x - 0x10000;
                        if (y > 0x8000)
                            y = y - 0x10000;
                        x += leader->x;
                        y += leader->y;
                    }
                    /* tentacles come out of the water; nobody else is put
                       into a wall or the like: towards the leader, then */
                    if (character->type_id != 0x9e)
                        map_place_towards(leader, &x, &y);
                    character->x = x;
                    character->y = y;

                    character->map = map_get_id();
                    map_add_character(character);
                }
                break;

            case COMMAND_SAVE_POSITION:
                spot->pos++;
                game_save_position();
                break;

            case COMMAND_LOAD_POSITION:
                spot->pos++;
                game_load_position();
                break;

            case COMMAND_CAN_NOT_MOVE:
                game_set_moving(0);
                spot->pos++;
                break;

            case COMMAND_CAN_MOVE:
                game_set_moving(1);
                spot->pos++;
                break;

            case COMMAND_NPC_SET_FLAGS:
                /* the original: flags = flags & second | third (0x20 in
                   the party, 0x10 willing to join, 0x08 leader, 0x04
                   hostile). What the scripts need of it: */
                if ((spot->data[i + 2] == 0xff && spot->data[i + 3] == 0x4)
                    || (spot->data[i + 2] == 0 && spot->data[i + 3] == 0x84)) {
                    /* attack me */
                    if (spot->data[i + 1] >= 0xf0
                        || spot->data[i + 2] == 0) {
                        n = spot_who(spot->data[i + 1], who);
                        for (j = 0; j < n; ++j)
                            spot_turn_hostile(who[j]);
                    } else if (spot->data[i + 1])
                        map_attacking_character(spot->data[i + 1]);
                }
                if (spot->data[i + 2] == 0xff && spot->data[i + 3] == 0x10) {
                    /* willing to join */
                    if (character_exists(spot->data[i + 1]))
                        character_get(spot->data[i + 1])->willing_join = 1;
                }
                if ((spot->data[i + 2] == 0x7f || spot->data[i + 2] == 0xd7)
                    && spot->data[i + 3] == 0x00) {
                    /* they are no more: killed by the barrow wight (0x7f),
                       the leader turned to stone (0xd7) */
                    n = spot_who(spot->data[i + 1], who);
                    for (j = 0; j < n; ++j)
                        game_character_dead(who[j]);
                }
                if (spot->data[i + 1] == 0xf4 && spot->data[i + 2] >= 0xf0
                    && spot->data[i + 3] == 0x00) {
                    /* set leader */
                    character = spot_character_get(spot->data[i + 2]);
                    if (character != NULL)
                        game_set_leader(character);
                }
                if (spot->data[i + 2] == 0xff && spot->data[i + 3] == 0x20) {
                    /* join */
                    n = spot_who(spot->data[i + 1], who);
                    for (j = 0; j < n; ++j)
                        game_recruit(who[j], 1);
                }
                spot->pos++;
                break;


            case COMMAND_COMBAT:
                spot->pos++;
                map_attacking_by_nature();
                combat_start();
                return 1;

#ifdef TTT
            case COMMAND_EXIT_BUILDING:
                spot->pos++;
                map_exit_building();
                break;
#endif


            case COMMAND_DIE:
                gui_died_show(NULL, FALSE);
                return 0;

            case COMMAND_END:
#ifndef TTT
                /* The last fight of the game, won after using the wizard
                   staff: the original's script stops there and nothing
                   happens. Go on with the ending the other ways to win have. */
                if (spot->map == 13 && spot->pos >= 2
                    && spot->data[spot->command_start[spot->pos - 1]]
                    == COMMAND_SOUND
                    && spot->data[spot->command_start[spot->pos - 2]]
                    == COMMAND_COMBAT) {
                    for (j = 2; j < spot->commands_num; ++j)
                        if (spot->data[spot->command_start[j]]
                            == COMMAND_END_OF_GAME)
                            break;
                    if (j < spot->commands_num) {
                        spot->pos = j - 2;      /* film and pictures first */
                        break;
                    }
                }
#endif
                return 0;

            case COMMAND_END_OF_GAME:
#ifdef TTT
                if (!end_game_text_displayed) {
                    gui_message("The game ends here. Now, go grab the books and read the rest of the story.", 0);
                    end_game_text_displayed = 1;
                    return 1;
                }
#endif
                exit(0);

#ifdef TTT
            case COMMAND_IF_PARTY_ACTIVE:
                spot->pos++;
                spot_if_result(spot, game_get_leader()->party_id == spot->data[i + 1]);
                break;

            case COMMAND_ACTIVATE_PARTY:
                j = spot->data[i + 2];
                game_party_activate(spot->data[i + 1]);
                gui_book(spot_chapter_texts[j]);
                return 0;
#endif

            default:
                spot_print(spot);
                fprintf(stderr, "lotr: unknown spot command %02x\n",
                        spot->data[i]);
                spot->pos++;
        }
    }

    return 0;
}



/*
  spot action
*/

int
spot_action(CommandSpot *spot, int type, int what, int on_who)
{
    int i;
    int index;
    int s_type;
    int s_what;
    int s_on_who;

    if (spot == NULL)
        return 0;

#ifdef EXTENDED
    if (spot->pythonspot) {
        if (pythonspot_has_action(spot->id, type, what, on_who)) {
            quit_menu();
            game_continue_spot();
            pythonspot_action(spot->id, type, what, on_who);
            return 1;
        } else {
            return 0;
        }
    }
#endif

    if (spot->pos >= spot->commands_num)
        return 0;
    index = spot->command_start[spot->pos];

    if (spot->data[index] != COMMAND_ACTION)
        return 0;

    for (i = 0; i < spot->data[index + 1]; ++i) {
        s_type = spot->data[index + 2 + i * 5];
        s_what = spot->data[index + 2 + i * 5 + 1];
#ifdef CD_VERSION
        if (s_type == SPOT_ACTION_MOVE)
            s_what = cddir_to_dir(s_what);
#endif
        s_on_who = spot->data[index + 2 + i * 5 + 2];

        if ((s_type == 0xff || s_type == type) &&
            (s_what == 0xff || s_what == what) &&
            (s_on_who == 0xff || s_on_who == on_who)) {
            spot_doer = game_get_leader()->id;
            if (type <= SPOT_ACTION_MAGIC && gui_choosed() != NULL
                && game_in_party(gui_choosed()))
                spot_doer = gui_choosed()->id;
            spot_goto(spot, readint(spot->data + index + 2 + i * 5 + 3));

            quit_menu();
            game_continue_spot();

            return 1;
        }
    }


    return 0;
}


/*
  the actions the spot's script waits for right now (the ACTION command
  spot_action() would match): up to max (type, what) pairs, as the
  script lists them (0xff = any). 0 if it waits for none
*/

int
spot_waiting_actions(CommandSpot *spot, int *types, int *whats, int max)
{
    int i, n, index;

    if (spot == NULL)
        return 0;
#ifdef EXTENDED
    if (spot->pythonspot)
        return 0;
#endif
    /* spot_action's test */
    if (spot->pos >= spot->commands_num)
        return 0;
    index = spot->command_start[spot->pos];
    if (spot->data[index] != COMMAND_ACTION)
        return 0;

    for (i = 0, n = 0; i < spot->data[index + 1] && n < max; ++i) {
        types[n] = spot->data[index + 2 + i * 5];
        whats[n] = spot->data[index + 2 + i * 5 + 1];
#ifdef CD_VERSION
        if (types[n] == SPOT_ACTION_MOVE)
            whats[n] = cddir_to_dir(whats[n]);
#endif
        ++n;
    }
    return n;
}


int
spot_waiting_trades(CommandSpot *spot, int *whats, int *whos, int max)
{
    int i, n = 0, index;
    const Uint8 *entry;

    if (spot == NULL || spot->pos >= spot->commands_num)
        return 0;
#ifdef EXTENDED
    if (spot->pythonspot)
        return 0;
#endif
    index = spot->command_start[spot->pos];
    if (spot->data[index] != COMMAND_ACTION)
        return 0;
    for (i = 0; i < spot->data[index + 1] && n < max; ++i) {
        entry = spot->data + index + 2 + i * 5;
        if (entry[0] != SPOT_ACTION_TRADE || entry[1] == 0xff)
            continue;
        whats[n] = entry[1];
        whos[n++] = entry[2];
    }
    return n;
}


/*
  what the whole script could do, whatever path it takes: SPOT_SCAN_TEXT
  if it shows text or a paragraph, SPOT_SCAN_DANGER if it starts a fight
  anywhere (SPOT_SCAN_FIGHT too), or teleports anyone before its first ACTION (on entry: a door,
  an exit; a hole one climbs down after choosing Climb is not); every
  ACTION entry (type, what) in types / whats,
  up to max; returns their number
*/

int
spot_scan(CommandSpot *spot, int *flags, int *types, int *whats, int max)
{
    int k, i, index, n = 0, action = 0;

    *flags = 0;
    if (spot == NULL)
        return 0;
#ifdef EXTENDED
    if (spot->pythonspot)
        return 0;
#endif
    for (k = 0; k < spot->commands_num; ++k) {
        index = spot->command_start[k];
        switch (spot->data[index]) {
            case COMMAND_TEXT:
            case COMMAND_TEXT_PAR:
                *flags |= SPOT_SCAN_TEXT;
                break;
            case COMMAND_COMBAT:
                *flags |= SPOT_SCAN_DANGER | SPOT_SCAN_FIGHT;
                break;
            case COMMAND_TELEPORT:
                if (!action)
                    *flags |= SPOT_SCAN_DANGER;
                break;
            case COMMAND_ACTION:
                action = 1;
                for (i = 0; i < spot->data[index + 1] && n < max; ++i) {
                    types[n] = spot->data[index + 2 + i * 5];
                    whats[n] = spot->data[index + 2 + i * 5 + 1];
                    ++n;
                }
                break;
        }
    }
    return n;
}


int
spot_moves_on_entry(CommandSpot *spot)
{
    int k, who;

#ifdef EXTENDED
    if (spot->pythonspot)
        return 0;
#endif
    for (k = 0; k < spot->commands_num; ++k)
        switch (spot->data[spot->command_start[k]]) {
            case COMMAND_ACTION:
                return 0;
            case COMMAND_TELEPORT:
                /* (not somebody who only appears there) */
                who = spot->data[spot->command_start[k] + 8];
                if (who >= 0xf0 || (game_get_leader() != NULL
                                    && who == game_get_leader()->id))
                    return 1;
                break;
        }
    return 0;
}


int
spot_crossing(CommandSpot *spot, int n, int *direction, int *dx, int *dy)
{
    int k, index, x, y, dir, asked = -1, found = 0;

#ifdef EXTENDED
    if (spot->pythonspot)
        return 0;
#endif
    for (k = 0; k < spot->commands_num; ++k) {
        index = spot->command_start[k];
        if (spot->data[index] == COMMAND_ACTION
            || spot->data[index] == COMMAND_COMBAT)
            break;
        if (spot->data[index] == COMMAND_IF_DIRECTION) {
            asked = spot->data[index + 1];
#ifdef CD_VERSION
            asked = asked == 1 || asked == 2 || asked == 4 || asked == 8
                ? cddir_to_dir(asked) : -2;
#endif
        }
        if (spot->data[index] != COMMAND_TELEPORT
            || spot->data[index + 1] != 1
            || spot->data[index + 7] != spot->map
            || (spot->data[index + 8] != 0xf0
                && spot->data[index + 8] != 0xf4))
            continue;
        x = (Sint16) readint(spot->data + index + 3);
        y = (Sint16) readint(spot->data + index + 5);
        if (x == -1)
            x = 0;
        if (y == -1)
            y = 0;
        /* over something: straight on, further than a step or two (the
           others push back who may not pass) */
        if ((x != 0) == (y != 0) || abs(x + y) < 16)
            continue;
        dir = x < 0 ? CHARACTER_LEFT : x > 0 ? CHARACTER_RIGHT
            : y < 0 ? CHARACTER_UP : CHARACTER_DOWN;
        if (asked != -1 && asked != dir
#ifdef CD_VERSION
            && cddir_to_dir(spot->data[index + 2]) != dir
#endif
            )
            continue;
        if (found++ == n) {
            *direction = dir;
            *dx = x;
            *dy = y;
            return 1;
        }
    }
    return 0;
}


int
spot_is_door(CommandSpot *spot)
{
    int k, index, w, h, to, door = 0, action = 0;

    if (spot == NULL)
        return 0;
#ifdef EXTENDED
    if (spot->pythonspot)
        return 0;
#endif
    /* one rectangle, narrow at least one way */
    if (spot->headersize <= 11 || spot->headersize > 17)
        return 0;
    w = spot->data[9];
    h = spot->data[10];
    if (w == 0 || h == 0 || w > 56 || h > 56 || (w > 20 && h > 20))
        return 0;

    for (k = 0; k < spot->commands_num; ++k) {
        index = spot->command_start[k];
        switch (spot->data[index]) {
            case COMMAND_COMBAT:
                return 0;
            case COMMAND_ACTION:
                action = 1;
                break;
            case COMMAND_TELEPORT:
                if (action || spot->data[index + 1] != 0
                    || (spot->data[index + 4] == 0x80
                        && spot->data[index + 6] == 0x80))
                    break;
                to = spot->data[index + 7];
                if (to != spot->map || (spot->map != 13 && w <= 24
                                        && h <= 24))
                    door = 1;
                break;
        }
    }
    return door;
}


int
spot_door_direction(CommandSpot *spot)
{
    int k, index, dir;

    for (k = 0; k < spot->commands_num; ++k) {
        index = spot->command_start[k];
        if (spot->data[index] == COMMAND_TELEPORT)
            break;
        if (spot->data[index] != COMMAND_IF_DIRECTION)
            continue;
        dir = spot->data[index + 1];
        if (dir == 0x14)        /* see COMMAND_IF_DIRECTION */
            return CHARACTER_DOWN;
#ifdef CD_VERSION
        if (dir != 1 && dir != 2 && dir != 4 && dir != 8)
            return -1;
        dir = cddir_to_dir(dir);
#endif
        return dir;
    }
    return -1;
}


int
spot_start_quiet(CommandSpot *spot)
{
    int k, op;

    if (spot == NULL)
        return 0;
#ifdef EXTENDED
    if (spot->pythonspot)
        return 0;
#endif
    for (k = 0; k < spot->commands_num; ++k) {
        op = spot->data[spot->command_start[k]];
        if (op == COMMAND_ACTION) {
            spot->pos = k;
            spot_objects = NULL;
            buy_objects = NULL;
            return 1;
        }
        if (op != COMMAND_TEXT)
            return 0;
    }
    return 0;
}


/*
  can do an action on this spot
*/

int
spot_has_action(CommandSpot *spot, int type, int what, int on_who)
{
    int i;
    int index;
    int s_type;
    int s_what;
    int s_on_who;

    if (spot == NULL)
        return 0;

#ifdef EXTENDED
    if (spot->pythonspot)
        return pythonspot_has_action(spot->id, type, what, on_who);
#endif

    if (spot->pos > spot->commands_num)
        return 0;
    index = spot->command_start[spot->pos];

    if (spot->data[index] != COMMAND_ACTION)
        return 0;

    for (i = 0; i < spot->data[index + 1]; ++i) {
        s_type = spot->data[index + 2 + i * 5];
        s_what = spot->data[index + 2 + i * 5 + 1];
#ifdef CD_VERSION
        if (s_type == SPOT_ACTION_MOVE)
            s_what = cddir_to_dir(s_what);
#endif
        s_on_who = spot->data[index + 2 + i * 5 + 2];
        if ((s_type == 0xff || s_type == type) &&
            (s_what == 0xff || s_what == what) &&
            (s_on_who == 0xff || s_on_who == on_who))
            return 1;
    }

    return 0;
}



/*
  return objects on spot
*/

/* does character id sell what this spot offers? -1 if its script names
   nobody. Scripts do not say who sells: a bartender, shopkeeper or
   blacksmith if there is one, else whoever is named last before the goods
   (or, if nobody is, after them) */
int
spot_seller(CommandSpot *spot, int id)
{
    int i, k, who, goods = 0, last = -1, keeper = 0, sells = 0;

    if (spot == NULL || spot->pythonspot)
        return -1;
    for (k = 0; k < spot->commands_num; ++k) {
        i = spot->command_start[k];
        if (spot->data[i] == COMMAND_OBJECTS_TO_BUY)
            goods = 1;
        if (spot->data[i] != COMMAND_NPC_INIT
            && spot->data[i] != COMMAND_NPC_QUESTIONS)
            continue;
        who = spot->data[i + 1];
        if (who == 0 || who >= 0xf0)
            continue;           /* the party, whoever was chosen, ... */
        if (who == 0x81 || who == 0x8a || who == 0xd9) {
            keeper = 1;
            sells |= who == id;
        }
        if (!goods || last < 0)
            last = who;
    }
    if (!goods)
        return 0;
    return keeper ? sells : last < 0 ? -1 : last == id;
}


Uint8 *
spot_get_objects(CommandSpot *spot, int *to_buy)
{
    if (!spot_objects || *spot_objects == 0xff) {
        if (!buy_objects || *buy_objects == 0xff)
            return NULL;
        *to_buy = 1;
        return buy_objects;
    }
    *to_buy = 0;
    return spot_objects;
}
