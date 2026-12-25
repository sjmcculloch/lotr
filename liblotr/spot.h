/****************************************************************************

    spot.h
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


#ifndef _SPOT_H
#define _SPOT_H


#include <SDL_types.h>
#include "character.h"

#define MAX_COMMAND_SPOTS 256
#define MAX_PYTHON_SPOTS 1024
#ifndef TTT
#define SPOT_MAX_COMMANDS 128
#else
#define SPOT_MAX_COMMANDS 512
#endif


/* game command spot */
typedef struct
{
    int id;
    int pythonspot;
    int map;
    int building;
    int floor;
    int flag;
    int not_parsed;
    int pos;
    int headersize;
    Uint8 *data;
    int data_size;
    int commands_num;
    int label_start;
    int if_result;
    int command_start[SPOT_MAX_COMMANDS];
    int command_level[SPOT_MAX_COMMANDS];
} CommandSpot;

/* Spot:
 * |-------|-------|-------|-------|-------|-------|-------|-------|
 * |       |       |       |       |       |       |       |       |
 * |-------|-------|-------|-------|-------|-------|-------|-------|
 * | size          | header size   | map # | ... header ...         
 * |-------|-------|-------|-------|-------|-------|-------|-------|
 * | ... header ...                                                |
 * |-------|-------|-------|-------|-------|-------|-------|-------|
 * | cmd   | ... cmd data ...                                      |
 * |-------|-------|-------|-------|-------|-------|-------|-------|
 * | cmd   | ... cmd data ...                                      |
 * |-------|-------|-------|-------|-------|-------|-------|-------|
 */

#define SPOT_ACTION_OBJECT 0
#define SPOT_ACTION_SKILL  1
#define SPOT_ACTION_MAGIC  3
#define SPOT_ACTION_MOVE   5
#define SPOT_ACTION_TIMER  6
#define SPOT_ACTION_TRADE  7
#define SPOT_ACTION_ATTACK 8
#define SPOT_ACTION_GET    9
#define SPOT_ACTION_DISCARD  0xa
#define SPOT_ACTION_QUESTION 0xb
#define SPOT_ACTION_BUY    0xc
#define SPOT_ACTION_TALK   0xd



/* parse command spots */
extern void spot_parse(Uint8 *data, int size,
                       CommandSpot *spots[], int *spots_num);


/* free command spot */
extern void spot_free(CommandSpot *spot);


/* print command spot to a buffer */
extern char *spot_get_string(const CommandSpot *spot);

/* print command spot */
extern void spot_print(const CommandSpot *spot);

/* start running command spot */
extern int spot_start(CommandSpot *spot);

/* continue running command spot */
extern int spot_continue(CommandSpot *spot);

/* a script waits a moment (command 0x19); and end that wait early */
extern int spot_pausing(void);
extern void spot_pause_end(void);

/* spot action */
extern int spot_action(CommandSpot *spot, int type, int what, int on_who);

/* can do an action on this spot */
extern int spot_has_action(CommandSpot *spot, int type, int what, int on_who);

/* the things lying here, if the script told something on the way; NULL if
   not. Ask when it has come to rest: it forgets what it told */
extern Uint8 *spot_told_of(void);

/* the things (0xff left out) the spot's script waits to be given to
   somebody (whos; 0xff anybody); at most max, 0 if none */
extern int spot_waiting_trades(CommandSpot *spot, int *whats, int *whos,
                               int max);

/* the actions (type, what; 0xff = any) the spot's script waits for now,
   the ones spot_action() would match; at most max, 0 if none */
extern int spot_waiting_actions(CommandSpot *spot, int *types, int *whats,
                                int max);

/* is it a door or an exit: teleports on entry, by an absolute position, to
   another map or (caves, stairs) elsewhere on this one, starts no fight and
   has one narrow rectangle. Not in Dol Guldur within the map: its traps
   look the same */
extern int spot_is_door(CommandSpot *spot);

/* the way one must face for a door to let one in (CHARACTER_UP, ...), or
   -1 if its script does not ask */
extern int spot_door_direction(CommandSpot *spot);

/* start a spot without the plain message it opens with (what stands in
   front of a door just clicked): it waits at its ACTION as after reading.
   Returns 0, with nothing done, if its script does anything else first */
extern int spot_start_quiet(CommandSpot *spot);

/* the whole script, whatever path it takes: flags SPOT_SCAN_TEXT (shows
   text or a paragraph), SPOT_SCAN_DANGER (starts a fight, or teleports
   before its first ACTION, i.e. on entry);
   every ACTION entry (type, what), at most max; returns their number */
#define SPOT_SCAN_TEXT   1
#define SPOT_SCAN_DANGER 2
#define SPOT_SCAN_FIGHT   4      /* the danger is a fight */
extern int spot_scan(CommandSpot *spot, int *flags, int *types, int *whats,
                     int max);

/* does it move people elsewhere (TELEPORT) on entry, before any ACTION? */
extern int spot_moves_on_entry(CommandSpot *spot);

/* does it carry the leader over something (a ford, a gap) who steps in
   heading direction (CHARACTER_LEFT...)? the n-th way it does, by dx, dy */
extern int spot_crossing(CommandSpot *spot, int n, int *direction, int *dx,
                         int *dy);

/* return objects on spot */
extern Uint8 *spot_get_objects(CommandSpot *spot, int *to_buy);

/* does character id sell there: 1, 0, or -1 if the script names nobody */
extern int spot_seller(CommandSpot *spot, int id);


/* set if result */
extern void spot_if_result(CommandSpot *spot, int result);

/* valid letter in a question */
extern int spot_question_letter(Uint8 c);

/* return character
  (including special characters like leader/ ringbearer, etc...) */
extern Character *spot_character_get(int id);

/* who the scripts' last choice of people were: forget (new game), and for
   the save game (returns the size used) */
#define SPOT_PEOPLE_SAVED (5 + 2 * LOTR_PARTY_SIZE)
extern void spot_people_clear(void);
extern int spot_people_save(Uint8 buf[SPOT_PEOPLE_SAVED]);
extern void spot_people_load(const Uint8 *buf, int size);


#endif /* _SPOT_H */
