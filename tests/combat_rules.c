/*
  The combat rules against values worked out by hand from the CD edition's
  LORD.EXE (its attack routine and item tables). Needs no game data.
*/

/* lotr.h must be included first */
#include "lotr.h"
#include "character.h"
#include "combat.h"
#include "object.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* spot.c */
extern void spot_change_stat(Character *character, int stat, int sign,
                             int value);

static int failed = 0;

static void
check(const char *what, int got, int want)
{
    if (got != want)
        failed = 1;
    printf("%-4s %s: %d", got == want ? "ok" : "FAIL", what, got);
    if (got != want)
        printf(", expected %d", want);
    printf("\n");
}

static void
fighter(Character *c, int dex, int str, int luck)
{
    memset(c, 0, sizeof(*c));
    c->dex = dex;
    c->str = str;
    c->luck = luck;
    c->life = 1000;
}

static void
give(Character *c, int item, int used)
{
    c->item_used[c->items_num] = used;
    c->items[c->items_num++] = item;
}

/* hits and damage of many attacks, against the ratings */
static void
check_rolls(const Character *a, const Character *d)
{
    int i, n = 200000, hits = 0, lowest = 1000, highest = -1, damage, roll;
    int chance = combat_attack_rating(a) - combat_defence_rating(d);
    int bonus = combat_damage_bonus(a, d, &roll);

    srand(1);
    for (i = 0; i < n; ++i)
        if (combat_roll(a, d, &damage)) {
            hits++;
            if (damage < lowest)
                lowest = damage;
            if (damage > highest)
                highest = damage;
        }
    check("hits, percent", (int) (100.0 * hits / n + 0.5), chance);
    check("least damage", lowest, bonus + 1 < 0 ? 0 : bonus + 1);
    check("most damage", highest, bonus + roll < 0 ? 0 : bonus + roll);
}

int
main(void)
{
    Character a, d;
    int roll;

    fighter(&a, 15, 15, 10);
    fighter(&d, 15, 15, 10);
    check("bare hands, attack", combat_attack_rating(&a), 30);
    check("no armour, defence", combat_defence_rating(&d), 8);
    check("bare hands, bonus", combat_damage_bonus(&a, &d, &roll), 1);
    check("bare hands, roll", roll, 4);

    a.skills[a.skills_num++] = 0x40;
    check("brawl, attack", combat_attack_rating(&a), 42);
    give(&a, 0x71, 1);
    check("sword, not skilled", combat_attack_rating(&a), 39);
    a.skills[a.skills_num++] = 0x41;
    check("sword, skilled", combat_attack_rating(&a), 51);
    check("sword, bonus", combat_damage_bonus(&a, &d, &roll), 4);
    check("sword, roll", roll, 8);
    check_rolls(&a, &d);

    /* the defender's own armour counts, and only what is worn */
    give(&d, 0x84, 0);
    give(&d, 0x88, 0);
    check("mithril and shield carried", combat_defence_rating(&d), 8);
    check("mithril carried", combat_damage_bonus(&a, &d, &roll), 4);
    d.item_used[0] = d.item_used[1] = 1;
    check("mithril and shield worn", combat_defence_rating(&d), 13);
    check("mithril worn", combat_damage_bonus(&a, &d, &roll), -1);
    check_rolls(&a, &d);
    d.items[0] = 0x82;
    check("chain mail and shield", combat_defence_rating(&d), 7);
    check("chain mail", combat_damage_bonus(&a, &d, &roll), 1);

    /* the attacker's armour changes nothing for the defender */
    give(&a, 0x84, 1);
    check("attacker in mithril", combat_damage_bonus(&a, &d, &roll), 1);
    check("attacker in mithril, attack", combat_attack_rating(&a), 51);

    /* luck and carried charms are on the defender's side */
    fighter(&d, 15, 15, 40);
    check("luck", combat_defence_rating(&d), 18);
    give(&d, 0xcc, 0);
    check("reforge-ring", combat_defence_rating(&d), 26);

    /* a creature's hide; the special swords have no special enemies */
    fighter(&d, 15, 15, 10);
    d.type_id = 0x93;
    check("scales", combat_damage_bonus(&a, &d, &roll), 1);
    d.type_id = 0;
    a.items[0] = 0x64;
    strcpy(d.name, "Spider");
    check("Spider Sword, spider", combat_damage_bonus(&a, &d, &roll), 2);
    strcpy(d.name, "Wolf");
    check("Spider Sword, wolf", combat_damage_bonus(&a, &d, &roll), 2);

    /* no chance at all */
    fighter(&a, 0, 0, 0);
    check("never hits", combat_roll(&a, &d, &roll), 0);
    check("never hits, damage", roll, 0);

    /* fighting styles: who may use them, and what they do */
    fighter(&a, 60, 40, 10);
    fighter(&d, 30, 15, 30);
    give(&a, 0x71, 1);          /* a sword */
    check("block without the skill",
          combat_style_allowed(&a, COMBAT_STYLE_BLOCK), 0);
    {
        int chance, least, most, least2, most2;

        chance = combat_chance(&a, &d, &least, &most);
        a.fight_style = COMBAT_STYLE_BLOCK;
        check("a style not allowed changes nothing",
              combat_chance(&a, &d, &least2, &most2), chance);
        a.skills[a.skills_num++] = 0x41;
        check("block with sword and skill",
              combat_style_allowed(&a, COMBAT_STYLE_BLOCK), 1);
        check("swing needs an axe",
              combat_style_allowed(&a, COMBAT_STYLE_SWING), 0);
        check("aim needs a bow",
              combat_style_allowed(&a, COMBAT_STYLE_AIM), 0);
        a.str = a.dex = 20;
        d.dex = d.luck = 0;
        a.fight_style = COMBAT_STYLE_ATTACK;
        chance = combat_chance(&a, &d, &least, &most);
        a.fight_style = COMBAT_STYLE_BLOCK;
        check("block, percent", combat_chance(&a, &d, &least2, &most2),
              chance - 6);
        check("block, most damage", most2, most - 2);
        d.fight_guard = COMBAT_STYLE_DODGE;
        check("against dodge, percent",
              combat_chance(&a, &d, &least2, &most2), chance - 6 - 30);
        d.skills[d.skills_num++] = 0x46;
        check("dodge with the skill",
              combat_style_allowed(&d, COMBAT_STYLE_DODGE), 1);
    }

    /* spells in a fight */
    {
        int least, most;

        check("Firefinger", combat_spell(0x03, &least, &most),
              COMBAT_SPELL_DAMAGE);
        check("Firefinger, least", least, 3);
        check("Firefinger, most", most, 18);
        check("Firestorm does nothing", combat_spell(0x04, &least, &most),
              COMBAT_SPELL_NONE);
        d.type_id = 0x91;
        check("Elbereth, wolf", combat_spell_target(0x11, &d), 0);
        d.type_id = 0x95;
        check("Elbereth, Nazgul", combat_spell_target(0x11, &d), 1);
        a.life = 6;
        check("too weak for a spell", combat_can_cast(&a, 0x03), 0);
        check("not for a word", combat_can_cast(&a, 0x11), 1);
    }

    /* harder late fights */
    {
        Character *foes[2];

        foes[0] = &a;
        foes[1] = &d;
        fighter(&a, 48, 16, 30);
        fighter(&d, 48, 16, 30);
        a.type_id = 0x94;
        a.life = a.end = 15;
        d.type_id = 0xa7;       /* a friend who turned on the party */
        combat_harden(foes, 2, 9, 9);
        check("late fights off, life", a.life, 15);
        combat_late_harder = 1;
        combat_harden(foes, 2, 9, 2);
        check("late fights, Old Forest, life", a.life, 15);
        combat_harden(foes, 2, 9, 9);
        check("late fights, Moria, life", a.life, 30);
        check("late fights, Moria, most life", a.end, 30);
        check("late fights, Moria, strength", a.str, 34);
        check("late fights, Moria, dexterity", a.dex, 48);
        check("late fights, a friend's life", d.life, 1000);
        a.life = a.end = 15;
        a.str = 16;
        combat_harden(foes, 1, 3, 13);
        check("late fights, three standing, life", a.life, 20);
        check("late fights, three standing, strength", a.str, 22);
        combat_late_harder = 0;
    }

    /* what a script does to somebody (LORD.EXE's command 0x17) */
    {
        Character c;

        fighter(&c, 50, 50, 99);
        c.life = 9;
        c.end = 15;
        c.will = 30;
        spot_change_stat(&c, 0x11, 0xff, 5);
        check("script, a wound leaves at least 6", c.life, 6);
        spot_change_stat(&c, 0x11, 1, 100);
        check("script, healed to endurance", c.life, 15);
        spot_change_stat(&c, 0x16, 0xff, 2);
        check("script, less endurance, life", c.life, 13);
        spot_change_stat(&c, 0x15, 1, 9);
        check("script, luck at most 100", c.luck, 100);
        spot_change_stat(&c, 0x10, 0xff, 60);
        check("script, dexterity not under 0", c.dex, 0);
        check("script, dexterity 0 does not kill", c.life, 13);
    }

    /* food, as in LORD.EXE's table; ale counts for itself */
    {
        Character c;

        check("rations", object_food_value(0xa4), 2);
        check("red fungus", object_food_value(0xec), 3);
        check("lembas", object_food_value(0xf5), 6);
        fighter(&c, 50, 50, 50);
        c.last_eat = c.last_drink = -0x1000;
        c.life = 3;
        c.end = 30;
        give(&c, 0xa4, 0);
        give(&c, 0xb5, 0);
        give(&c, 0xac, 0);
        give(&c, 0xaa, 0);
        character_use(&c, 0);
        check("rations eaten", c.life, 5);
        character_use(&c, 0);
        check("no second meal", c.life, 5);
        character_use(&c, 0);
        check("but an ale", c.life, 6);
        check("all three gone", c.items_num, 1);
        character_use(&c, 0);
        check("athelas without herb lore stays", c.items_num, 1);
        check("and is told apart", character_athelas(&c), ATHELAS_NO_LORE);
        give(&c, 0x94, 0);
        c.ring_mode = 1;
        c.will = 90;
        character_use(&c, 1);
        check("the Ring on, worn", c.ring_mode, 2);
        check("the Ring on, will", c.will, 89);
        character_use(&c, 1);
        check("the Ring off, will", c.will, 89);
    }

    return failed;
}
