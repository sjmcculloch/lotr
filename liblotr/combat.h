/****************************************************************************

    combat.h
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


#ifndef _COMBAT_H
#define _COMBAT_H

#include "character.h"

/* harder fights in Moria and Dol Guldur (setting late_fights) */
extern void combat_abandon(void);
extern int combat_late_harder;

/* make foes on this map stronger if they are to be, for so many of the
   party still standing */
extern void combat_harden(Character **foes, int foes_num, int standing,
                          int map_id);

/* start combat */
extern void combat_start(void);

/* genocide monsters */
extern void combat_genocide(void);

/* no room for another foe */
extern int combat_enemies_full(void);

/* add new enemy, first placed on the map at place_x, place_y -- returns new id */
extern int combat_enemy(Character *character, int x, int y, int dir,
                        int map_id, int place_x, int place_y);

/* return enemy */
extern Character *combat_get_enemy(int id);

/* is combat mode? */
extern int combat_get_mode();

/* whose turn it is; NULL outside a fight */
extern Character *combat_get_active(void);

/* the view changed its size: look at the middle of the fight again */
extern void combat_center_view(void);

/* everyone in the fight in the order they act: whose turn it is, then
   by what is left of their turn, then those done, then the knocked out;
   returns how many */
extern int combat_order(Character **list, int max);

/* the original's fighting styles */
#define COMBAT_STYLE_ATTACK 0
#define COMBAT_STYLE_DODGE  1   /* no attack; needs the dodge skill */
#define COMBAT_STYLE_BLOCK  2   /* a sword and its skill */
#define COMBAT_STYLE_SWING  3   /* an axe and its skill */
#define COMBAT_STYLE_AIM    4   /* a bow and its skill */
#define COMBAT_STYLES       5

/* what a style changes: percent to hit, percent less to be hit, damage */
extern void combat_style_effect(int style, int *hit, int *guard,
                                int *damage);

/* can they fight like this now (skill, weapon in hand)? */
extern int combat_style_allowed(const Character *c, int style);

/* whose turn it is dodges: the turn is over */
extern void combat_dodge(void);

/* percent chance of an attack now, 0-100, and the least and most damage
   a hit does (after armour) */
extern int combat_chance(const Character *who, const Character *whom,
                         int *least, int *most);

/* the cells whose turn it is can get to: x, y in cells of the
   map (character x / 4), steps[] how many steps away, 0 where they
   stand, -1 not in reach. A cell outside the area leaves the fight. */
#define COMBAT_REACH 16         /* cells each way */
#define COMBAT_REACH_SIZE (2 * COMBAT_REACH + 1)
typedef struct
{
    int x, y;                   /* the cell they stand in, on the map */
    int steps[COMBAT_REACH_SIZE][COMBAT_REACH_SIZE];    /* [dy][dx] */
} CombatReach;
extern int combat_reach(CombatReach *reach);

/* steps to a cell of the map, -1 if it is not in reach */
extern int combat_reach_steps(const CombatReach *reach, int x, int y);

/* is a cell of the map inside the fight's area? */
extern int combat_cell_in_area(int x, int y);

/* after n steps, can whose turn it is still attack? */
extern int combat_can_attack_after(int n);

/* the cell to attack an enemy from (nearest; where they stand if it is in
   range already); 0 if it can't be done this turn */
extern int combat_attack_cell(const CombatReach *reach,
                              const Character *enemy, int *x, int *y);

/* the way to a cell in reach, nearest cell first: returns its length */
extern int combat_reach_path(const CombatReach *reach, int x, int y,
                             int path[][2], int max);

/* mouse: walk to a cell, then attack the enemy (or NULL); 0 if it can't
   be done this turn */
extern int combat_plan(int x, int y, Character *enemy);

/* what they would do with a weapon (-1: bare hands) before armour */
extern void combat_weapon_damage(const Character *c, int weapon, int *least,
                                 int *most);

/* what a spell does in a fight, as in the original */
#define COMBAT_SPELL_NONE    0
#define COMBAT_SPELL_DAMAGE  1  /* one enemy: never misses, no armour helps */
#define COMBAT_SPELL_HEAL    2  /* everyone in the fight but the caster */
#define COMBAT_SPELL_LIGHT   3
#define COMBAT_SPELL_BANISH  4  /* one Nazgul leaves the fight */

/* least and most damage or healing for the first two */
extern int combat_spell(int spell, int *least, int *most);

/* can the spell be cast at them? */
extern int combat_spell_target(int spell, const Character *enemy);

/* life left to cast a spell that costs some (words of power do not) */
extern int combat_can_cast(const Character *c, int spell);

/* whose turn it is casts the spell in place index of their list; target
   for damage and banishing. 0: nothing happened, the turn goes on */
extern int combat_cast(int index, Character *target);

/* somebody is walking, attacking or falling: no orders now */
extern int combat_is_busy(void);

/* combat mode frame */
extern int combat_frame();

/* combat character finished turn */
extern void combat_character_finished();

/* the original's rules: attack rating less defence rating is the chance to
   hit in percent; a hit does 1..*roll plus the damage bonus */
extern int combat_attack_rating(const Character *who);
extern int combat_defence_rating(const Character *whom);
extern int combat_damage_bonus(const Character *who, const Character *whom,
                               int *roll);

/* roll one attack: 1 if it hits, and the damage (may be 0) */
extern int combat_roll(const Character *who, const Character *whom,
                       int *damage);

/* character attack another character */
extern void combat_attack(Character *who, Character *whom);

/* get enemies in bow range */
extern int combat_in_bow_range(Character *character, int codes[10]);

/* proceed all combat frames */
extern void combat_proceed_frames(void);



#endif /* _COMBAT_H */
