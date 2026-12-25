/****************************************************************************

    combat.c
    combat system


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
#include "gui.h"
#include "lotr_sdl.h"
#include "map.h"
#include "object.h"
#include "sound.h"
#include "timing.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define COMBAT_MOVE_COST 15
#define COMBAT_ATTACK_COST 30


#define COMBAT_MAX_ENEMIES 10

Character *combat_enemies[COMBAT_MAX_ENEMIES];
int combat_enemies_num = 0;

Character *combat_party[LOTR_PARTY_SIZE];
int combat_party_size;

Character *active_character;

int combat_mode = 0;

/* fights of the last third of the story are harder (setting late_fights =
   original|harder) */
int combat_late_harder = 0;

/* what every foe there gains against a full party of nine, less with fewer:
   life, and strength (12 is 9 percent to hit and 2 points of damage). The
   same for all, so that the many small ones, no danger to anybody at this
   point, gain most. */
#define COMBAT_LATE_LIFE 15
#define COMBAT_LATE_STR  18
#define COMBAT_LATE_PARTY 9


/* size of combat area */
#define COMBAT_WIDTH  38
#define COMBAT_HEIGHT 16
#define COMBAT_IN_AREA(xx,yy) ((xx) >= 0 && (xx) < COMBAT_WIDTH && (yy) >= 0 && (yy) < COMBAT_HEIGHT)

/* center of combat area */
#define COMBAT_C_X    19
#define COMBAT_C_Y     8


#define COMBAT_AREA_BLOCKED 0
#define COMBAT_AREA_MOVE 1
#define COMBAT_AREA_OPEN 1000

/* how far a foe steps aside at the start (combat_spread()), in cells */
#define COMBAT_SPREAD 9

#define COMBAT_PARTY_AP(c) \
    ((c && c->life >= 6 && combat_character_in_bounds(c)) ? c->ap : -1)


int combat_area[COMBAT_WIDTH][COMBAT_HEIGHT];
int combat_stack[COMBAT_WIDTH * COMBAT_HEIGHT][2];
int combat_stack_start;
int combat_stack_size;

int combat_x, combat_y;
int combat_leader_x;
int combat_leader_y;


char combat_result_text[1024];

int ring_not_working;

/* the message on screen is about the turn: it ends when it is closed */
static int combat_turn_message = 0;

/* fight screen (fightui.c): messages go to its log, and the fight waits
   a moment instead of for a key */
#define COMBAT_PAUSE_RESULT 9   /* game ticks after an attack */
#define COMBAT_PAUSE_ENEMY  5   /* before an enemy starts */
#define COMBAT_STRIKE       4   /* fight screen: an attack's tick when it
                                   lands (the 3D figures' blades are out) */
static int combat_pause_result = 0;
static int combat_pause_enemy = 0;

/* what the mouse asked for: a way to walk, then an attack */
#define COMBAT_PLAN_MAX 64
static int plan_path[COMBAT_PLAN_MAX][2];
static int plan_n = 0, plan_i = 0;
static int plan_enemy = -1;     /* id, -1 none */

/* fight screen: the attack under way, not landed yet */
static Character *strike_who = NULL, *strike_whom = NULL;
static int strike_ticks = 0;

static void combat_strike(Character *who, Character *whom);

static void
combat_plan_clear(void)
{
    plan_n = plan_i = 0;
    plan_enemy = -1;
}


/* their turn starts */
static void
combat_set_active(Character *character)
{
    active_character = character;
    combat_plan_clear();
    character->fight_guard = COMBAT_STYLE_ATTACK;
    combat_pause_enemy = game_in_party(character) ? 0 : COMBAT_PAUSE_ENEMY;
    gui_set_choosed(character);
}


static inline
int combat_character_in_bounds(const Character* character)
{
    int x = character->x / 4 - combat_x;
    int y = character->y / 4 - combat_y;
    return COMBAT_IN_AREA(x, y);
}


/*
  combat was loosed
*/

void
combat_loosed(void)
{
    combat_mode = 0;
    fprintf(stderr, "lotr: combat - lost\n");
    gui_died_show
        ("Entire party is dead. Sauron has finally recovered the Ring. Your quest is Over.",
         TRUE);
}



/*
  the game is over or another is loaded: nothing of the fight stays
*/

void
combat_abandon(void)
{
    int i;

    for (i = 0; i < combat_enemies_num; ++i) {
        map_remove_character(combat_enemies[i]->id);
        free(combat_enemies[i]);
        combat_enemies[i] = NULL;
    }
    combat_enemies_num = 0;
    combat_party_size = 0;
    combat_mode = 0;
    active_character = NULL;
    combat_plan_clear();
    strike_who = strike_whom = NULL;
    strike_ticks = 0;
    combat_pause_result = 0;
}



/*
  combat was won
*/

void
combat_done(void)
{
    int i;
    int leader_x, leader_y;

    fprintf(stderr, "lotr: combat - done\n");
    combat_mode = 0;

    combat_party_size = game_get_party_characters(combat_party);
    if (combat_party_size == 0)
    {
        combat_loosed();
        return;
    }

    if (combat_character_in_bounds(game_get_leader())) {
        leader_x = game_get_leader()->x;
        leader_y = game_get_leader()->y;
    } else {
        leader_x = combat_leader_x;
        leader_y = combat_leader_y;
    }

    for (i = 0; i < combat_party_size; ++i) {
        fprintf(stderr, "lotr: combat - done, restoring %s\n", combat_party[i]->name);
        if (combat_party[i]->life < 6)
            combat_party[i]->life = 6;
        if (!combat_character_in_bounds(combat_party[i])) {
            combat_party[i]->x = leader_x;
            combat_party[i]->y = leader_y;
        }
        map_unique_add_character(combat_party[i]);
    }

    if (combat_enemies_num == 0)
    {
        music_combat_won();
    }
    else
    {
        music_combat_fled();
        for (i = 0; i < combat_enemies_num; ++i)
        {
            map_foe_stays(combat_enemies[i]);
            free(combat_enemies[i]);
            combat_enemies[i] = NULL;
        }
        combat_enemies_num = 0;
    }

    map_character_update(game_get_leader());

    quit_menu();
}



/*
  remove enemy
 */

void
combat_enemy_remove(Character *character)
{
    int i;
    for (i = 0; i < combat_enemies_num; ++i)
        if (combat_enemies[i] == character)
            break;

    if (i == combat_enemies_num)
        return;

    map_remove_character(character->id);
    free(character);
    combat_enemies[i] = NULL;

    for (; i + 1 < combat_enemies_num; ++i)
        combat_enemies[i] = combat_enemies[i + 1];

    combat_enemies_num--;

    for (; i < COMBAT_MAX_ENEMIES; ++i)
        combat_enemies[i] = NULL;

}




/*
  remove character
 */

void
combat_character_remove(Character *character)
{
    int i;

    character->ap = 0;
    character->action = CHARACTER_STAY;

    if (!game_in_party(character)) {
        combat_enemy_remove(character);
        return;
    }


    for (i = 0; i < combat_party_size; ++i)
        if (combat_party[i] == character)
            break;

    if (i == combat_party_size)
        return;

    map_remove_character(character->id);
    combat_party[i] = NULL;

    for (; i + 1 < combat_party_size; ++i)
        combat_party[i] = combat_party[i + 1];

    combat_party_size--;

    for (; i < LOTR_PARTY_SIZE; ++i)
        combat_party[i] = NULL;

}


void
combat_character_killed(Character *character)
{
    fprintf(stderr, "lotr: combat - %s killed\n", character->name);
    if (character->id >= 0x100)
        character_foe_dead(character, map_get_id());
    combat_character_remove(character);
    if (game_in_party(character)) {
        fprintf(stderr, "lotr: combat - %s dismissed\n", character->name);
        game_character_dead(character);
    }
    if (combat_party_size == 0 && game_get_party(NULL) == 0)
        fprintf(stderr, "lotr: combat - all dead or out cold\n");
}



/*
  next combat turn
*/

void
combat_next_turn(void)
{
    int i, max_action = -1;
    int active_chars;

    fprintf(stderr, "lotr: combat - next turn\n");

    for (i = 0; i < combat_enemies_num; ++i) {
        if (combat_enemies[i]->life <= 0) {
            combat_character_killed(combat_enemies[i]);
            i = -1;             /* the list moved up: start again */
        }
    }
    if (combat_enemies_num <= 0) {
        combat_done();
        return;
    }

    active_chars = 0;
    for (i = 0; i < combat_party_size; ++i) {
        if (combat_party[i]->life < 6) {
            combat_party[i]->life--;
            fprintf(stderr, "lotr: combat - %s life drops to %d\n", combat_party[i]->name, combat_party[i]->life);
        } else if (combat_character_in_bounds(combat_party[i])) {
            active_chars++;
        }
    }

    for (i = 0; i < combat_party_size; ++i) {
        if (combat_party[i]->life <= 0 || active_chars <= 0) {
            combat_character_killed(combat_party[i]);
            i = -1;             /* the list moved up: start again */
        }
    }
    for (i = 0; i < combat_party_size; ++i)
        if (combat_party[i]->life < 6)
            fight_ui_bleeds(combat_party[i]);

    active_character = NULL;
    for (i = 0; i < combat_party_size; ++i) {
        if (combat_party[i]->life < 6 || !combat_character_in_bounds(combat_party[i])) {
            combat_party[i]->ap = -1;
        } else {
            combat_party[i]->ap = combat_party[i]->dex;
        }
        fprintf(stderr, "lotr: combat - character: %s - ap %d\n", combat_party[i]->name, combat_party[i]->ap);
        if (combat_party[i]->ap > max_action) {
            max_action = combat_party[i]->ap;
            active_character = combat_party[i];
        }
        while (combat_party[i]->action != CHARACTER_STAY)
        {
            character_frame(combat_party[i]);
            map_display(0, 0);
        }
    }

    for (i = 0; i < combat_enemies_num; ++i) {
        combat_enemies[i]->ap = combat_enemies[i]->dex;
        fprintf(stderr, "lotr: combat - enemy: %s - ap %d\n", combat_enemies[i]->name, combat_enemies[i]->ap);
        if (combat_enemies[i]->ap > max_action) {
            max_action = combat_enemies[i]->ap;
            active_character = combat_enemies[i];
        }
    }

    if (active_character) {
        fprintf(stderr, "lotr: combat - active character: %s (ap %d)\n", active_character->name, active_character->ap);
        combat_set_active(active_character);
    } else {
        combat_done();
    }
}

/*
   init combat area
*/

void
combat_area_init(void)
{
    int i, j;
    int x, y;

    for (i = 0; i < COMBAT_WIDTH; ++i)
        for (j = 0; j < COMBAT_HEIGHT; ++j) {
            x = combat_x + i;
            y = combat_y + j;
            if (map_terrain_free(x, y))
                combat_area[i][j] = COMBAT_AREA_OPEN;
            else
                combat_area[i][j] = COMBAT_AREA_BLOCKED;
        }
}







/*
  finds distances in the combat_area
 */

void
combat_area_compute_distances(void)
{
    int x, y, d;
    while (combat_stack_start < combat_stack_size) {
        x = combat_stack[combat_stack_start][0];
        y = combat_stack[combat_stack_start][1];
        if (COMBAT_IN_AREA(x, y))
            d = combat_area[x][y] + 1;
        else
            d = COMBAT_AREA_MOVE;
#define UPDATE(xx,yy,dd) \
        if (COMBAT_IN_AREA(xx, yy) && combat_area[xx][yy] > dd) { \
            combat_area[xx][yy] = dd; \
            combat_stack[combat_stack_size][0] = xx; \
            combat_stack[combat_stack_size][1] = yy; \
            combat_stack_size++; \
        }
        UPDATE(x - 1, y, d);
        UPDATE(x, y - 1, d);
        UPDATE(x + 1, y, d);
        UPDATE(x, y + 1, d);
#undef UPDATE
        combat_stack_start++;
    }
}



/*
  moves character to the same area as leader
*/

void
combat_move_to_area(Character *character)
{
    int xx = -1, yy = -1, d;
    int x, y;
    int i, j;

    x = character->x / 4 - combat_x;
    y = character->y / 4 - combat_y;

    if (!combat_character_in_bounds(character)) {
        if (x < 0)
            x = 0;
        if (y < 0)
            y = 0;
        if (x >= COMBAT_WIDTH)
            x = COMBAT_WIDTH - 1;
        if (y >= COMBAT_HEIGHT)
            y = COMBAT_HEIGHT - 1;
    } else {
        /* character can reach target */
        if (combat_area[x][y] != COMBAT_AREA_BLOCKED && combat_area[x][y] < COMBAT_AREA_OPEN)
            return;
    }

    d = COMBAT_AREA_OPEN;
    for (i = 0; i < COMBAT_WIDTH; ++i) {
        for (j = 0; j < COMBAT_HEIGHT; ++j) {
            if (combat_area[i][j] == COMBAT_AREA_BLOCKED || combat_area[i][j] == COMBAT_AREA_OPEN)
                continue;
            if (abs(i - x) + abs(j - y) < d) {
                d = abs(i - x) + abs(j - y);
                xx = i;
                yy = j;
            }
        }
    }

    if (xx < 0) {
        character->x = game_get_leader()->x;
        character->y = game_get_leader()->y;
        fprintf(stderr, "lotr: combat - moved %s to leader\n", character->name);
    } else {
        character->x = (combat_x + xx) * 4;
        character->y = (combat_y + yy) * 4;
        combat_area[xx][yy] = COMBAT_AREA_BLOCKED;
        fprintf(stderr, "lotr: combat - moved %s near leader\n", character->name);
    }

    map_character_update(character);
    /* we must do it, otherwise map_can_move_to() does not work */
    map_display(0, 0);

}



/*
  new fight screen: the scripts put foes where the leader's friends stand, or
  on one another. Whoever stands so steps aside to the nearest ground that can
  be reached and has room, three cells from everybody, else two; without any
  they stay. The party keeps its places.
*/
static int
combat_has_room(const Character *who, int x, int y, int foes, int apart)
{
    int i;

    for (i = 0; i < combat_party_size + foes; ++i) {
        const Character *c = i < combat_party_size ? combat_party[i]
            : combat_enemies[i - combat_party_size];
        if (c != who && abs(c->x / 4 - x) < apart && abs(c->y / 4 - y) < apart)
            return 0;
    }
    return 1;
}

static void
combat_spread(void)
{
    int n, i, j, d, best, x, y, bx = 0, by = 0, apart;

    /* first let the party end their steps, as combat_next_turn() does */
    for (i = 0; i < combat_party_size; ++i)
        while (combat_party[i]->action != CHARACTER_STAY) {
            character_frame(combat_party[i]);
            map_display(0, 0);
        }

    for (n = 0; n < combat_enemies_num; ++n) {
        Character *c = combat_enemies[n];

        x = c->x / 4;
        y = c->y / 4;
        if (!strcmp(c->name, "Tentacles") || combat_has_room(c, x, y, n, 2))
            continue;
        best = COMBAT_SPREAD * COMBAT_SPREAD + 1;
        for (apart = 3; apart >= 2 && best > COMBAT_SPREAD * COMBAT_SPREAD;
             --apart)
            for (i = 0; i < COMBAT_WIDTH; ++i)
                for (j = 0; j < COMBAT_HEIGHT; ++j) {
                    int dx = combat_x + i - x, dy = combat_y + j - y;

                    d = dx * dx + dy * dy;
                    if (d < best && combat_area[i][j] < COMBAT_AREA_OPEN
                        && combat_area[i][j] != COMBAT_AREA_BLOCKED
                        && combat_has_room(c, combat_x + i, combat_y + j,
                                           combat_enemies_num, apart)) {
                        best = d;
                        bx = combat_x + i;
                        by = combat_y + j;
                    }
                }
        if (best > COMBAT_SPREAD * COMBAT_SPREAD)
            continue;
        c->x = bx * 4;
        c->y = by * 4;
        map_character_update(c);
        /* as in combat_move_to_area() */
        map_display(0, 0);
    }
}



/*
  harder late fights: the foes, copies made for this fight, are stronger in
  Moria (maps 9 and 11) and Dol Guldur (12, 13). Not their dexterity, which
  is also how often they act. Friends who turn on the party stay as they are.
*/
void
combat_harden(Character **foes, int foes_num, int standing, int map_id)
{
#ifndef TTT
    int i;

    if (!combat_late_harder
        || (map_id != 9 && map_id != 11 && map_id != 12 && map_id != 13))
        return;
    if (standing > COMBAT_LATE_PARTY)
        standing = COMBAT_LATE_PARTY;

    for (i = 0; i < foes_num; ++i) {
        Character *c = foes[i];
        if (c->willing_join || (c->type_id >= 0xa0 && c->type_id <= 0xa8))
            continue;
        c->life += COMBAT_LATE_LIFE * standing / COMBAT_LATE_PARTY;
        c->end += COMBAT_LATE_LIFE * standing / COMBAT_LATE_PARTY;
        c->str += COMBAT_LATE_STR * standing / COMBAT_LATE_PARTY;
    }
#else
    (void) foes;
    (void) foes_num;
    (void) standing;
    (void) map_id;
#endif
}



/*
  start combat
*/

void
combat_start(void)
{

    int i, j;
    int leader_x, leader_y;

    /* moved here and not drawn yet: the fight would be where the last
       picture was, and the party with it
       (before combat_mode: the view stays in a fight) */
    map_get_center(&combat_x, &combat_y);
    if (abs(combat_x / 8 - game_get_leader()->x / 4) > COMBAT_C_X
        || abs(combat_y / 8 - game_get_leader()->y / 4) > COMBAT_C_Y)
        game_draw_map();

    fprintf(stderr, "lotr: combat - start\n");
    combat_mode = 1;
    music_combat_started();
    quit_menu();
    combat_result_text[0] = '\0';

    map_get_center(&combat_x, &combat_y);

    combat_x /= 8;
    combat_y /= 8;

    combat_x -= COMBAT_C_X;
    combat_y -= COMBAT_C_Y;


    combat_party_size = game_get_party_characters(combat_party);

    combat_leader_x = game_get_leader()->x;
    leader_x = combat_leader_x / 4 - combat_x;
    combat_leader_y = game_get_leader()->y;
    leader_y = combat_leader_y / 4 - combat_y;

    if (leader_x < 0)
        leader_x = 0;
    if (leader_y < 0)
        leader_y = 0;
    if (leader_x >= COMBAT_WIDTH)
        leader_x = COMBAT_WIDTH - 1;
    if (leader_y >= COMBAT_HEIGHT)
        leader_y = COMBAT_HEIGHT - 1;


    combat_area_init();

    combat_area[leader_x][leader_y] = COMBAT_AREA_MOVE;
    combat_stack[0][0] = leader_x;
    combat_stack[0][1] = leader_y;
    combat_stack_size = 1;
    combat_stack_start = 0;
    combat_area_compute_distances();


    for (i = 0; i < combat_party_size; ++i)
        combat_move_to_area(combat_party[i]);

    ring_not_working = 0;

    for (i = 0; i < combat_enemies_num; ++i) {
        /* somewhat stupid */
        if (!strcmp(combat_enemies[i]->name, "Nazgul") ||
            !strcmp(combat_enemies[i]->name, "Witch-King") ||
            !strcmp(combat_enemies[i]->name, "Ghostking") ||
            !strcmp(combat_enemies[i]->name, "Ghost") ||
            !strcmp(combat_enemies[i]->name, "Balrog") ||
            !strcmp(combat_enemies[i]->name, "Barrow Wight") ||
            !strcmp(combat_enemies[i]->name, "Werewolf"))
            ring_not_working = 1;

        if (strcmp(combat_enemies[i]->name, "Tentacles"))
            combat_move_to_area(combat_enemies[i]);

        for (j = 0; j < combat_enemies[i]->items_num; ++j)
            combat_enemies[i]->item_used[j] = 0;

        for (j = 0; j < combat_enemies[i]->items_num; ++j)
            if (object_is_weapon(combat_enemies[i]->items[j])) {
                combat_enemies[i]->item_used[j] = 1;
                break;
            }

        for (j = 0; j < combat_enemies[i]->items_num; ++j)
            if (object_is_armour(combat_enemies[i]->items[j])) {
                combat_enemies[i]->item_used[j] = 1;
                break;
            }

        for (j = 0; j < combat_enemies[i]->items_num; ++j)
            if (object_is_shield(combat_enemies[i]->items[j])) {
                combat_enemies[i]->item_used[j] = 1;
                break;
            }

    }

    if (fight_ui_on())
        combat_spread();

    for (i = j = 0; i < combat_party_size; ++i)
        j += combat_party[i]->life >= 6;
    combat_harden(combat_enemies, combat_enemies_num, j, map_get_id());

    for (i = 0; i < combat_party_size; ++i)
        combat_party[i]->fight_style = combat_party[i]->fight_guard = 0;
    for (i = 0; i < combat_enemies_num; ++i)
        combat_enemies[i]->fight_style = combat_enemies[i]->fight_guard = 0;
    combat_pause_result = 0;
    combat_turn_message = 0;
    strike_who = strike_whom = NULL;
    fight_ui_start(combat_enemies, combat_enemies_num);
    if (combat_enemies_num > 0)
        sound_creature(combat_enemies[0]->type_id, CREATURE_COMES);

    combat_next_turn();

}




/*
  genocide monsters
*/

void
combat_genocide(void)
{
    while (combat_enemies_num)
        combat_character_killed(combat_enemies[0]);
}



int
combat_enemies_full(void)
{
    return combat_enemies_num >= COMBAT_MAX_ENEMIES;
}


/*
  add new enemy -- returns new id
*/

int
combat_enemy(Character *character, int x, int y, int dir, int map_id,
             int place_x, int place_y)
{
    Character *new_character;

    if (combat_enemies_num == COMBAT_MAX_ENEMIES) {
        fprintf(stderr, "lotr: Too many enemies!\n");
        exit(1);
    }

    new_character = lotr_malloc(sizeof(Character));
    memcpy(new_character, character, sizeof(Character));

    new_character->id = 0x100 + combat_enemies_num;
    new_character->x = x;
    new_character->y = y;
    new_character->direction = dir;
    new_character->map_id = map_id;
    new_character->place_x = place_x;
    new_character->place_y = place_y;

    combat_enemies[combat_enemies_num++] = new_character;

    fprintf(stderr, "lotr: combat - add enemy: %s (id %d)\n", new_character->name, new_character->id);
    return new_character->id;
}



/*
  return enemy
*/

Character *
combat_get_enemy(int id)
{
    int i;
    for (i = 0; i < combat_enemies_num; ++i)
        if (combat_enemies[i]->id == id)
            return combat_enemies[i];

    return NULL;
}





/*
  is combat mode?
*/

int
combat_get_mode()
{
    return combat_mode;
}



int combat_select_target()
{
    int j;
    int first_char;
    int is_using_bow;
    int active_chars;

    if (combat_party_size <= 0 || active_character == NULL)
        return -1;

    is_using_bow = character_using_bow(active_character);
    first_char = lotr_rnd(combat_party_size) - 1;

    active_chars = 0;
    for (j = 0; j < combat_party_size; ++j) {
        int i = (first_char + j) % combat_party_size;
        if (combat_party[i]->life < 6 || !combat_character_in_bounds(combat_party[i]))
            continue;
        active_chars++;

        int is_near = abs(active_character->x - combat_party[i]->x) < MAP_NEAR_DISTANCE;
        is_near = is_near && abs(active_character->y - combat_party[i]->y) < MAP_NEAR_DISTANCE;

        if ((is_near || is_using_bow)
            && (combat_party[i]->ring_mode != 2 || ring_not_working))
        {
            fprintf(stderr, "lotr: combat - %s targets %s\n", active_character->name, combat_party[i]->name);
            return i;
        }
    }

    return active_chars ? -1 : -2;
}


int
combat_check_in_bounds()
{
    if (!combat_character_in_bounds(active_character))
    {
        if (game_in_party(active_character)) {
            snprintf(combat_result_text, sizeof(combat_result_text), "%s has escaped.",
                     active_character->name);
        } else {
            snprintf(combat_result_text, sizeof(combat_result_text), "%s abandons the battle.",
                     active_character->name);
        }
        fprintf(stderr, "lotr: combat - %s\n", combat_result_text);
        return 0;
    }
    return 1;
}


/*
  player moves
 */


static void
combat_player_step(int left, int right, int up, int down)
{
    int x = active_character->x / 4, y = active_character->y / 4;

    if (left && map_can_move_to(active_character, x - 1, y))
        character_move_left(active_character);
    else if (right && map_can_move_to(active_character, x + 1, y))
        character_move_right(active_character);
    else if (up && map_can_move_to(active_character, x, y - 1))
        character_move_up(active_character);
    else if (down && map_can_move_to(active_character, x, y + 1))
        character_move_down(active_character);
    else
        return;
    active_character->ap -= COMBAT_MOVE_COST;
}


void
combat_player_move()
{
    combat_player_step(lotr_key_left(), lotr_key_right(), lotr_key_up(),
                       lotr_key_down());
}


/* the next step of what the mouse asked for, or its attack */
static void
combat_plan_step(void)
{
    int x = active_character->x / 4, y = active_character->y / 4;
    Character *enemy;

    if (plan_i < plan_n) {
        int nx = plan_path[plan_i][0], ny = plan_path[plan_i][1];

        ++plan_i;
        combat_player_step(nx < x, nx > x, ny < y, ny > y);
        if (active_character->action == CHARACTER_STAY)
            combat_plan_clear();        /* something is in the way */
        return;
    }

    enemy = combat_get_enemy(plan_enemy);
    combat_plan_clear();
    if (enemy != NULL && active_character->ap > 0)
        combat_attack(active_character, enemy);
}





/*
  enemy moves
 */


void
combat_enemy_move()
{

    int i, v, x, y;
    int leave;

    /* choose whom to attack */

    i = combat_select_target();

    if (i >= 0) {
        combat_attack(active_character, combat_party[i]);
        return;
    }

    fprintf(stderr, "lotr: combat - %s moves\n", active_character->name);


    /* choose a shortest path to our opponent */

    combat_area_init();
    for (i = 0; i < combat_enemies_num; ++i) {
        if (active_character == combat_enemies[i])
            continue;
        x = combat_enemies[i]->x / 4 - combat_x;
        y = combat_enemies[i]->y / 4 - combat_y;
        if (COMBAT_IN_AREA(x, y))
            combat_area[x][y] = COMBAT_AREA_BLOCKED;
    }

    combat_stack_size = 0;
    combat_stack_start = 0;
    leave = 0;

    for (i = 0; i < combat_party_size; ++i) {
        if (!combat_character_in_bounds(combat_party[i]) ||
            (combat_party[i]->ring_mode == 2 && !ring_not_working))
            continue;
        x = combat_party[i]->x / 4 - combat_x;
        y = combat_party[i]->y / 4 - combat_y;
        if (COMBAT_IN_AREA(x, y))
            combat_area[x][y] = COMBAT_AREA_BLOCKED;
        if (combat_party[i]->life < 6)
            continue;
        combat_stack[combat_stack_size][0] = x;
        combat_stack[combat_stack_size][1] = y;
        combat_stack_size++;
    }

    if (combat_stack_size == 0) {
        x = active_character->x / 4 - combat_x;
        y = active_character->y / 4 - combat_y;
        combat_stack[combat_stack_size][0] = -1;
        combat_stack[combat_stack_size][1] = y;
        combat_stack_size++;
        combat_stack[combat_stack_size][0] = COMBAT_WIDTH;
        combat_stack[combat_stack_size][1] = y;
        combat_stack_size++;
        combat_stack[combat_stack_size][0] = x;
        combat_stack[combat_stack_size][1] = -1;
        combat_stack_size++;
        combat_stack[combat_stack_size][0] = x;
        combat_stack[combat_stack_size][1] = COMBAT_HEIGHT;
        combat_stack_size++;
        active_character->ap = COMBAT_MOVE_COST * (COMBAT_WIDTH + COMBAT_HEIGHT + 1);
	leave = 1;
    }

    combat_area_compute_distances();




    x = active_character->x / 4 - combat_x;
    y = active_character->y / 4 - combat_y;

    if (COMBAT_IN_AREA(x, y))
        v = combat_area[x][y];
    else
        v = COMBAT_AREA_OPEN;

#define IS_CLOSER(xx,yy) \
    ((COMBAT_IN_AREA(xx,yy) && \
     combat_area[xx][yy] < v && \
     map_can_move_to(active_character, combat_x + xx, combat_y + yy)) \
     || \
     (leave && !COMBAT_IN_AREA(xx,yy)))

    if (IS_CLOSER(x - 1, y)) {
        character_move_left(active_character);
        active_character->ap -= COMBAT_MOVE_COST;
        return;
    }

    if (IS_CLOSER(x + 1, y)) {
        character_move_right(active_character);
        active_character->ap -= COMBAT_MOVE_COST;
        return;
    }

    if (IS_CLOSER(x, y - 1)) {
        character_move_up(active_character);
        active_character->ap -= COMBAT_MOVE_COST;
        return;
    }

    if (IS_CLOSER(x, y + 1)) {
        character_move_down(active_character);
        active_character->ap -= COMBAT_MOVE_COST;
        return;
    }

#undef IS_CLOSER


    /* we do not know what to do */
    active_character->ap = 0;

}


/* fight screen: a step has just ended; the next one starts in the same
   tick, so that nobody halts at every cell */
static void
combat_walk_on(void)
{
    if (!fight_ui_on() || gui_mode() != MAIN_MENU
        || active_character->action != CHARACTER_STAY
        || active_character->ap <= 0 || combat_result_text[0]
        || !combat_character_in_bounds(active_character))
        return;
    if (!game_in_party(active_character))
        combat_enemy_move();
    else if (plan_n > 0 || plan_enemy >= 0)
        combat_plan_step();
    else if (game_get_moving())
        combat_player_move();
}


/*
  combat mode frame
*/

int
combat_frame()
{
    int finished = 0;

    if (!combat_mode)
        return 0;

    if (active_character->action != CHARACTER_STAY) {
        int walking = active_character->action != CHARACTER_ATTACK;

        character_frame(active_character);
        if (strike_who != NULL
            && (++strike_ticks >= COMBAT_STRIKE
                || active_character->action == CHARACTER_STAY)) {
            Character *who = strike_who;

            strike_who = NULL;
            combat_strike(who, strike_whom);
        }
        if (walking)
            combat_walk_on();
        map_display(0, 0);
    }

    else if (gui_mode() == DIALOG_MESSAGE) {
        if (gui_frame() != DIALOG_MESSAGE) {
            /* (help does not end a turn) */
            finished = combat_turn_message;
            combat_turn_message = 0;
        }
    }

    else if (combat_pause_result > 0) {
        /* fight screen: time to see what happened */
        map_display(0, 0);
        if (--combat_pause_result == 0)
            finished = 1;
    }

    else if (combat_result_text[0] || !combat_check_in_bounds()) {
        if (fight_ui_on()) {
            /* attacks are in its log already */
            if (!combat_character_in_bounds(active_character))
                fight_ui_say(combat_result_text);
            combat_pause_result = COMBAT_PAUSE_RESULT;
        } else {
            gui_message(combat_result_text, 1);
            combat_turn_message = 1;
        }
	combat_result_text[0] = '\0';
    }

    else if (active_character->ap <= 0) {
        finished = 1;
    }

    else {
        if (game_in_party(active_character)) {
            if (plan_n > 0 || plan_enemy >= 0) {
                combat_plan_step();
            } else if (gui_frame() == MAIN_MENU) {
                if (plan_n > 0 || plan_enemy >= 0)
                    combat_plan_step();
                else if (game_get_moving())
                    combat_player_move();
            }
        } else if (fight_ui_on() && combat_pause_enemy > 0) {
            --combat_pause_enemy;
        } else {
            combat_enemy_move();
        }
        /* the fight screen marks cells on the map */
        if (combat_mode && fight_ui_on() && gui_mode() == MAIN_MENU)
            map_display(0, 0);
    }

    map_animate_frame();

    if (finished)
        combat_character_finished();

    return combat_mode;
}


void
combat_center_view(void)
{
    map_set_fight_center((combat_x + COMBAT_C_X) * 8,
                         (combat_y + COMBAT_C_Y) * 8);
}


/*
  the fight screen's questions
*/

Character *
combat_get_active(void)
{
    return combat_mode ? active_character : NULL;
}


int
combat_is_busy(void)
{
    return !combat_mode || active_character == NULL
        || !game_in_party(active_character)
        || active_character->action != CHARACTER_STAY
        || active_character->ap <= 0
        || combat_pause_result > 0 || combat_result_text[0]
        || plan_n > 0 || plan_enemy >= 0;
}


int
combat_order(Character **list, int max)
{
    Character *all[LOTR_PARTY_SIZE + COMBAT_MAX_ENEMIES], *c;
    int key[LOTR_PARTY_SIZE + COMBAT_MAX_ENEMIES];
    int i, j, k, n = 0;

    for (i = 0; i < combat_party_size + combat_enemies_num; ++i) {
        c = i < combat_party_size ? combat_party[i]
            : combat_enemies[i - combat_party_size];
        k = c == active_character ? 10000
            : c->life < (i < combat_party_size ? 6 : 1) ? -2
            : c->ap > 0 ? c->ap : 0;
        /* (the first of equals acts first) */
        for (j = n++; j > 0 && key[j - 1] < k; --j) {
            key[j] = key[j - 1];
            all[j] = all[j - 1];
        }
        key[j] = k;
        all[j] = c;
    }
    if (n > max)
        n = max;
    memcpy(list, all, n * sizeof(*list));
    return n;
}


int
combat_cell_in_area(int x, int y)
{
    return COMBAT_IN_AREA(x - combat_x, y - combat_y);
}


int
combat_can_attack_after(int n)
{
    return active_character != NULL
        && active_character->ap - n * COMBAT_MOVE_COST > 0;
}


int
combat_reach(CombatReach *reach)
{
    static const int dirs[4][2] = { {0, -1}, {1, 0}, {0, 1}, {-1, 0} };
    int queue[COMBAT_REACH_SIZE * COMBAT_REACH_SIZE][2];
    int head = 0, tail = 0, i, dx, dy, n;

    for (dy = 0; dy < COMBAT_REACH_SIZE; ++dy)
        for (dx = 0; dx < COMBAT_REACH_SIZE; ++dx)
            reach->steps[dy][dx] = -1;
    if (active_character == NULL)
        return 0;

    reach->x = active_character->x / 4;
    reach->y = active_character->y / 4;
    reach->steps[COMBAT_REACH][COMBAT_REACH] = 0;
    queue[tail][0] = queue[tail][1] = COMBAT_REACH;
    ++tail;
    while (head < tail) {
        int cx = queue[head][0], cy = queue[head][1];

        ++head;
        n = reach->steps[cy][cx];
        /* a step can be taken while anything is left of the turn; past
           the area's edge they are gone */
        if (!combat_can_attack_after(n) || !game_get_moving()
            || !combat_cell_in_area(reach->x + cx - COMBAT_REACH,
                                    reach->y + cy - COMBAT_REACH))
            continue;
        for (i = 0; i < 4; ++i) {
            dx = cx + dirs[i][0];
            dy = cy + dirs[i][1];
            if (dx < 0 || dy < 0 || dx >= COMBAT_REACH_SIZE
                || dy >= COMBAT_REACH_SIZE || reach->steps[dy][dx] >= 0
                || !map_can_move_to(active_character,
                                    reach->x + dx - COMBAT_REACH,
                                    reach->y + dy - COMBAT_REACH))
                continue;
            reach->steps[dy][dx] = n + 1;
            queue[tail][0] = dx;
            queue[tail][1] = dy;
            ++tail;
        }
    }
    return tail;
}


int
combat_reach_steps(const CombatReach *reach, int x, int y)
{
    x += COMBAT_REACH - reach->x;
    y += COMBAT_REACH - reach->y;
    if (x < 0 || y < 0 || x >= COMBAT_REACH_SIZE || y >= COMBAT_REACH_SIZE)
        return -1;
    return reach->steps[y][x];
}


int
combat_attack_cell(const CombatReach *reach, const Character *enemy, int *x,
                   int *y)
{
    int dx, dy, n, best = -1, d, bestd = 0;

    if (active_character == NULL || active_character->ap <= 0)
        return 0;
    if (character_using_bow(active_character)) {
        *x = reach->x;
        *y = reach->y;
        return 1;
    }
    for (dy = 0; dy < COMBAT_REACH_SIZE; ++dy)
        for (dx = 0; dx < COMBAT_REACH_SIZE; ++dx) {
            int cx = reach->x + dx - COMBAT_REACH;
            int cy = reach->y + dy - COMBAT_REACH;

            n = reach->steps[dy][dx];
            if (n < 0 || !combat_can_attack_after(n)
                || !combat_cell_in_area(cx, cy)
                || abs(4 * cx - enemy->x) >= MAP_NEAR_DISTANCE
                || abs(4 * cy - enemy->y) >= MAP_NEAR_DISTANCE)
                continue;
            /* the fewest steps, then the closest */
            d = abs(4 * cx - enemy->x) + abs(4 * cy - enemy->y);
            if (best < 0 || n < best || (n == best && d < bestd)) {
                best = n;
                bestd = d;
                *x = cx;
                *y = cy;
            }
        }
    return best >= 0;
}


int
combat_reach_path(const CombatReach *reach, int x, int y, int path[][2],
                  int max)
{
    int n = combat_reach_steps(reach, x, y), i;

    if (n < 0 || n > max)
        return 0;
    for (i = n; i > 0; --i) {
        path[i - 1][0] = x;
        path[i - 1][1] = y;
        if (combat_reach_steps(reach, x - 1, y) == i - 1)
            --x;
        else if (combat_reach_steps(reach, x + 1, y) == i - 1)
            ++x;
        else if (combat_reach_steps(reach, x, y - 1) == i - 1)
            --y;
        else
            ++y;
    }
    return n;
}


int
combat_plan(int x, int y, Character *enemy)
{
    CombatReach reach;

    if (combat_is_busy())
        return 0;
    combat_reach(&reach);
    if (enemy != NULL && !combat_attack_cell(&reach, enemy, &x, &y))
        return 0;
    plan_i = 0;
    plan_n = combat_reach_path(&reach, x, y, plan_path, COMBAT_PLAN_MAX);
    plan_enemy = enemy != NULL ? enemy->id : -1;
    return plan_n > 0 || enemy != NULL;
}


void
combat_dodge(void)
{
    if (combat_is_busy()
        || !combat_style_allowed(active_character, COMBAT_STYLE_DODGE))
        return;
    active_character->fight_guard = COMBAT_STYLE_DODGE;
    fprintf(stderr, "lotr: combat - %s dodges\n", active_character->name);
    active_character->ap = 0;
    combat_character_finished();
}








/*
  combat character finished turn
*/

void
combat_character_finished()
{
    int i, max_action = 0;

    fprintf(stderr, "lotr: combat - %s turn finished\n", active_character->name);

    if (active_character->ap < 0)
        active_character->ap = 0;

    while (active_character->action != CHARACTER_STAY) {
        character_frame(active_character);
        map_display(0, 0);
    }

    if (!combat_character_in_bounds(active_character))
        combat_character_remove(active_character);

    active_character = NULL;
    combat_plan_clear();
    combat_pause_result = 0;

    /* everybody got away: the fight is over. (It used to go on until each
       foe had walked off too, for ever if one could not) */
    if (combat_enemies_num > 0 && combat_party_size == 0
        && game_get_party(NULL) > 0) {
        fprintf(stderr, "lotr: combat - everybody escaped\n");
        combat_done();
        return;
    }

    /* nobody left standing: the fight is lost, as in the original. Those
       knocked out die; those who escaped live on */
    if (combat_enemies_num > 0 && combat_party_size > 0) {
        for (i = 0; i < combat_party_size; ++i)
            if (combat_party[i]->life >= 6)
                break;
        if (i == combat_party_size) {
            fprintf(stderr, "lotr: combat - nobody left standing\n");
            /* nobody escaped: no handing things on from one to the next */
            if (combat_party_size == game_get_party(NULL)) {
                combat_loosed();
                return;
            }
            while (combat_party_size > 0)
                combat_character_killed(combat_party[0]);
            combat_done();
            return;
        }
    }

    for (i = 0; i < combat_party_size; ++i)
        if (combat_party[i]->life >= 6 && combat_party[i]->ap > max_action) {
            max_action = combat_party[i]->ap;
            active_character = combat_party[i];
        }

    for (i = 0; i < combat_enemies_num; ++i)
        if (combat_enemies[i]->ap > max_action) {
            max_action = combat_enemies[i]->ap;
            active_character = combat_enemies[i];
        }

    lotr_reset_keyboard();
    if (active_character && combat_enemies_num > 0) {
        fprintf(stderr, "lotr: combat - next active character: %s\n", active_character->name);
        combat_set_active(active_character);
    } else {
        combat_next_turn();
    }


}




/*
  The rules of an attack, as in the CD edition's LORD.EXE: the attack
  rating less the defence rating is the chance to hit in percent. Its
  fighting styles (WHICH COMBAT MOVE?) are offered by the fight screen
  (fightui.c) only; the dodge skill, which there only unlocks a style, also
  gives that style's original defence bonus all the time.
*/

#define COMBAT_SKILL_BRAWL 0x40
#define COMBAT_SKILL_DODGE 0x46


/* the item in use that fits, or -1 */
static int
combat_item_used(const Character *c, int (*fits)(int))
{
    int i;
    for (i = 0; i < c->items_num; ++i)
        if (c->item_used[i] && fits(c->items[i]))
            return c->items[i];
    return -1;
}


static int
combat_has_skill(const Character *c, int skill)
{
    int i;
    for (i = 0; i < c->skills_num; ++i)
        if (c->skills[i] == skill)
            return 1;
    return 0;
}


/* the armour worn, or a creature's own hide; -1 none */
static int
combat_armour(const Character *c)
{
    /* character, skin / hide / scales or as good as an armour */
    static const int natural[][2] = {
        {0x91, 0x86}, {0x92, 0x86}, {0x93, 0x87}, {0x95, 0x87},
        {0x96, 0x87}, {0x97, 0x87}, {0x98, 0x81}, {0x9a, 0x86},
        {0x9c, 0x80}, {0x9d, 0x87}, {0x9e, 0x85}, {0xe4, 0x87},
        {0xc8, 0x87}, {0xcf, 0x82}, {0xc3, 0x87}
    };
    int armour = combat_item_used(c, object_is_armour);
#ifndef TTT
    size_t i;

    if (armour < 0)
        for (i = 0; i < sizeof(natural) / sizeof(natural[0]); ++i)
            if (c->type_id == natural[i][0])
                return natural[i][1];
#else
    (void) natural;
#endif
    return armour;
}


int
combat_attack_rating(const Character *who)
{
    int weapon = combat_item_used(who, object_is_weapon);
    int skill = COMBAT_SKILL_BRAWL;
    int rating = who->str / 4 + who->dex / 2;

    if (weapon >= 0) {
        skill = object_weapon_skill(weapon);
        rating += object_weapon_to_hit(weapon);
    }
    if (skill != 0 && combat_has_skill(who, skill))
        rating += 4;

    return 3 * rating;
}


int
combat_defence_rating(const Character *whom)
{
    int i;
    int rating = (whom->dex + whom->luck) / 3;

    /* only what is worn slows down, not a creature's own hide */
    rating += object_defence(combat_item_used(whom, object_is_armour));
    rating += object_defence(combat_item_used(whom, object_is_shield));

    for (i = 0; i < whom->items_num; ++i)
        rating += object_carried_defence(whom->items[i]);

    if (combat_has_skill(whom, COMBAT_SKILL_DODGE))
        rating += 3;

    return rating;
}


/* what a hit adds to (or takes from) the weapon's roll of 1..*roll */
void
combat_weapon_damage(const Character *c, int weapon, int *least, int *most)
{
    int bonus = c->str > 8 ? (c->str - 8) / 6 : 0;

    *most = 4;
    if (weapon >= 0) {
        *most = object_weapon_damage(weapon);
        bonus += object_weapon_to_hit(weapon);
    }
    *least = 1 + bonus;
    *most += bonus;
}


int
combat_damage_bonus(const Character *who, const Character *whom, int *roll)
{
    int weapon = combat_item_used(who, object_is_weapon);
    int bonus = 0;

    *roll = 4;                  /* bare hands */
    if (weapon >= 0) {
        *roll = object_weapon_damage(weapon);
        bonus += object_weapon_to_hit(weapon);
    }
    if (who->str > 8)
        bonus += (who->str - 8) / 6;

    return bonus - object_armour_reduced(combat_armour(whom));
}


/*
  fighting styles. Who may use which, and Swing and Aim, are the
  original's; its Dodge (3 percent less to be hit, for the whole attack)
  and Block (-6 to hit, -2 damage for 2 percent) were not worth using, so
  their guard is stronger here.
*/

static const struct {
    int skill;                  /* 0: none needed */
    int hit, guard, damage;
} combat_styles[COMBAT_STYLES] = {
    {0, 0, 0, 0},               /* Attack */
    {COMBAT_SKILL_DODGE, 0, 30, 0},     /* Dodge; original guard 3 */
    {0x41, -6, 15, -2},         /* Block, swords; original guard 2 */
    {0x42, -3, -2, 5},          /* Swing, axes */
    {0x45, 6, -3, 3}            /* Aim, bows */
};


void
combat_style_effect(int style, int *hit, int *guard, int *damage)
{
    if (style < 0 || style >= COMBAT_STYLES)
        style = COMBAT_STYLE_ATTACK;
    *hit = combat_styles[style].hit;
    *guard = combat_styles[style].guard;
    *damage = combat_styles[style].damage;
}


int
combat_style_allowed(const Character *c, int style)
{
    int weapon;

    if (style == COMBAT_STYLE_ATTACK)
        return 1;
    if (style < 0 || style >= COMBAT_STYLES
        || !combat_has_skill(c, combat_styles[style].skill))
        return 0;
    if (style == COMBAT_STYLE_DODGE)
        return 1;
    weapon = combat_item_used(c, object_is_weapon);
    return weapon >= 0
        && object_weapon_skill(weapon) == combat_styles[style].skill;
}


/* the style they attack with now (they may have changed weapons) */
static int
combat_style_now(const Character *c)
{
    return c->fight_style != COMBAT_STYLE_DODGE
        && combat_style_allowed(c, c->fight_style)
        ? c->fight_style : COMBAT_STYLE_ATTACK;
}


/* percent, may be below 0 or above 100 */
static int
combat_raw_chance(const Character *who, const Character *whom)
{
    int hit, guard, damage, chance;

    chance = combat_attack_rating(who) - combat_defence_rating(whom);
    combat_style_effect(combat_style_now(who), &hit, &guard, &damage);
    chance += hit;
    combat_style_effect(whom->fight_guard, &hit, &guard, &damage);
    return chance - guard;
}


int
combat_chance(const Character *who, const Character *whom, int *least,
              int *most)
{
    int hit, guard, damage, roll, bonus;
    int chance = combat_raw_chance(who, whom);

    combat_style_effect(combat_style_now(who), &hit, &guard, &damage);
    bonus = combat_damage_bonus(who, whom, &roll) + damage;
    *least = 1 + bonus > 0 ? 1 + bonus : 0;
    *most = roll + bonus > 0 ? roll + bonus : 0;
    return chance < 0 ? 0 : chance > 100 ? 100 : chance;
}


/* one attack: 1 if it hits, and the damage (may be 0) */
int
combat_roll(const Character *who, const Character *whom, int *damage)
{
    int roll, bonus, hit, guard, style_damage;

    *damage = 0;
    if (lotr_rnd(100) > combat_raw_chance(who, whom))
        return 0;

    combat_style_effect(combat_style_now(who), &hit, &guard, &style_damage);
    bonus = combat_damage_bonus(who, whom, &roll) + style_damage;
    *damage = lotr_rnd(roll) + bonus;
    if (*damage < 0)
        *damage = 0;
    return 1;
}




/*
  get enemies in bow range
*/

/*
  spells, from the original's magic routine: all others do nothing in a
  fight there either
*/

#define COMBAT_NAZGUL 0x95

static const struct {
    int spell, kind, least, most;
} combat_spells[] = {
    {0x01, COMBAT_SPELL_LIGHT, 0, 0},   /* Illuminate */
    {0x03, COMBAT_SPELL_DAMAGE, 3, 18}, /* Firefinger */
    {0x07, COMBAT_SPELL_DAMAGE, 2, 12}, /* Vinecrush */
    {0x0a, COMBAT_SPELL_HEAL, 1, 6},    /* Healing Hand */
    {0x0b, COMBAT_SPELL_DAMAGE, 2, 12}, /* Winterchill */
    {0x11, COMBAT_SPELL_BANISH, 0, 0}   /* Elbereth */
};


int
combat_spell(int spell, int *least, int *most)
{
    size_t i;

    *least = *most = 0;
    for (i = 0; i < sizeof(combat_spells) / sizeof(combat_spells[0]); ++i)
        if (combat_spells[i].spell == spell) {
            *least = combat_spells[i].least;
            *most = combat_spells[i].most;
            return combat_spells[i].kind;
        }
    return COMBAT_SPELL_NONE;
}


int
combat_spell_target(int spell, const Character *enemy)
{
    int least, most, kind = combat_spell(spell, &least, &most);

    return kind == COMBAT_SPELL_DAMAGE
        || (kind == COMBAT_SPELL_BANISH && enemy->type_id == COMBAT_NAZGUL);
}


int
combat_can_cast(const Character *c, int spell)
{
    /* it costs 1-4 and more than 5 must be left */
    return object_name(spell)[0] == '!' ? c->life > 5 : c->life > 6;
}


int
combat_cast(int index, Character *target)
{
    Character *who = active_character;
    int spell, kind, least, most, amount, cost, i;

    if (combat_is_busy() || index < 0 || index >= who->spells_num)
        return 0;
    spell = who->spells[index];
    kind = combat_spell(spell, &least, &most);
    if (kind == COMBAT_SPELL_NONE || !combat_can_cast(who, spell))
        return 0;
    if ((kind == COMBAT_SPELL_DAMAGE || kind == COMBAT_SPELL_BANISH)
        && (target == NULL || !combat_spell_target(spell, target)))
        return 0;

    if (object_name(spell)[0] != '!') {
        cost = lotr_rnd(4);
        if (who->life - 5 <= cost) {
            /* too weak for it after all: costs nothing */
            music_spell_failed();
            fight_ui_say("The spell fails: too little life left.");
            return 0;
        }
        who->life -= cost;
    }
    music_spell_performed();

    if (kind == COMBAT_SPELL_LIGHT) {
        /* takes no time */
        map_set_light(2);
        fight_ui_say("There is light.");
        return 1;
    }

    who->ap -= COMBAT_ATTACK_COST;
    if (kind == COMBAT_SPELL_HEAL) {
        for (i = 0; i < combat_party_size; ++i) {
            if (combat_party[i] == who || combat_party[i]->life <= 0)
                continue;
            amount = least - 1 + lotr_rnd(most - least + 1);
            if (amount > combat_party[i]->end - combat_party[i]->life)
                amount = combat_party[i]->end - combat_party[i]->life;
            if (amount <= 0)
                continue;
            combat_party[i]->life += amount;
            fight_ui_healed(combat_party[i], amount);
        }
        snprintf(combat_result_text, sizeof(combat_result_text),
                 "%s heals the others.", who->name);
        fight_ui_say(combat_result_text);
    } else {
        character_attack(who, map_toward(who->x, who->y, target->x,
                                         target->y));
        if (kind == COMBAT_SPELL_BANISH) {
            /* a word of power is used up */
            for (i = index; i + 1 < who->spells_num; ++i)
                who->spells[i] = who->spells[i + 1];
            who->spells_num--;
            snprintf(combat_result_text, sizeof(combat_result_text),
                     "%s flees from the name of Elbereth.", target->name);
            fight_ui_say(combat_result_text);
            combat_character_remove(target);
        } else {
            amount = least - 1 + lotr_rnd(most - least + 1);
            target->life -= amount;
            if (target->life < 0)
                target->life = 0;
            fight_ui_attacked(who, target, 1, amount);
            if (target->life == 0) {
                snprintf(combat_result_text, sizeof(combat_result_text),
                         "%s kills %s with %s.", who->name, target->name,
                         object_name(spell));
                target->ap = 0;
                combat_character_killed(target);
            } else
                snprintf(combat_result_text, sizeof(combat_result_text),
                         "%s hits %s with %s for %d points of damage.",
                         who->name, target->name, object_name(spell),
                         amount);
        }
    }
    fprintf(stderr, "lotr: combat - %s\n", combat_result_text);
    return 1;
}


int
combat_in_bow_range(Character *character, int codes[10])
{
    int i;

    if (!character_using_bow(character))
        return 0;

    for (i = 0; i < combat_enemies_num; ++i)
        codes[i] = combat_enemies[i]->id;

    return combat_enemies_num;

}




/*
  character attack another character
 */


void
combat_attack(Character *who, Character *whom)
{

    int dir;

    who->ap -= COMBAT_ATTACK_COST;
    who->fight_guard = combat_style_now(who);

    dir = map_toward(who->x, who->y, whom->x, whom->y);

    character_attack(who, dir);
    if (!game_in_party(who))
        sound_creature(who->type_id, CREATURE_ATTACKS);

    if (fight_ui_on()) {
        /* it lands when the blow is seen to: combat_frame() */
        strike_who = who;
        strike_whom = whom;
        strike_ticks = 0;
    } else
        combat_strike(who, whom);
}


/* what comes of an attack */
static void
combat_strike(Character *who, Character *whom)
{
    int hits, damage;
    const char *attack_type;

    attack_type = character_using_bow(who) ? "fires" : "swings";

    hits = combat_roll(who, whom, &damage);
    if (hits) {
        whom->life -= damage;
        if (whom->life < 0)
            whom->life = 0;
    }
    /* before the fallen are taken away */
    fight_ui_attacked(who, whom, hits, damage);


    if (hits) {
        if (damage > 0) {
            if (whom->life == 0) {
                if (!game_in_party(whom))
                    sound_creature(whom->type_id, CREATURE_DIES);
                snprintf(combat_result_text, sizeof(combat_result_text), "%s kills %s.", who->name,
                         whom->name);
                whom->ap = 0;
                combat_character_killed(whom);

            } else {
                if (whom->life >= 6 || !game_in_party(whom)) {
                    snprintf(combat_result_text, sizeof(combat_result_text),
                             "%s hits %s for %d point%s of damage.", who->name,
                             whom->name, damage, damage == 1 ? "" : "s");
                } else {
                    snprintf(combat_result_text, sizeof(combat_result_text),
                             "%s hits %s for %d point%s of damage, knocking %s out cold.",
                             who->name, whom->name, damage,
                             damage == 1 ? "" : "s", whom->name);
                    whom->ap = 0;
                    fprintf(stderr, "lotr: combat - %s knocked out\n", whom->name);
                }
            }
        } else {
            snprintf(combat_result_text, sizeof(combat_result_text), "%s hits %s but does no damage.",
                     who->name, whom->name);
        }
    } else {
        snprintf(combat_result_text, sizeof(combat_result_text), "%s %s at and misses %s.", who->name,
                 attack_type, whom->name);
    }
    fprintf(stderr, "lotr: combat - %s\n", combat_result_text);

#ifndef CD_VERSION
    if (hits)
        sound_play(10);
    else
        sound_play(11);
#else
    /* CD numbering: 10 and 11 would be music cues; the CD edition plays
       one of HIT1-4 (13-16) or MISS1-3 (17-19) */
    if (hits)
        sound_play(12 + lotr_rnd(4));   /* lotr_rnd(n) is 1..n */
    else
        sound_play(16 + lotr_rnd(3));
#endif

}



/*
  proceed all combat frames
*/
void
combat_proceed_frames(void)
{
    while (combat_frame()) {
        map_animate_frame();
        graphics_update_screen();
        lotr_timer(FRAME_TIME);
        lotr_poll_events();
    }
}
