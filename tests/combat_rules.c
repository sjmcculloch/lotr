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

    return failed;
}
