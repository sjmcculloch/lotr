/****************************************************************************

    deeds.c
    puzzles solved and good deeds done, with points


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/*
  The original remembers what the party did only where a later script asks,
  and rarely says so. Here each puzzle beside the main road is a deed worth
  points. It is done when a map script runs the command that only somebody
  who solved it gets to.

  All of them can be had in one game. What the story does by itself is left
  out, and so is what needs somebody who may be dead by then.
*/

#include "lotr.h"

#include "deeds.h"
#include "game.h"
#include "journal.h"
#include "map.h"
#include "utils.h"

int deeds_shown = 0;

/* how older saves tell that a deed was done */
#define BY_NOTHING   -1
#define BY_REG(r)    (0x000 + (r))      /* register of its maps */
#define BY_GAME(r)   (0x100 + (r))      /* game register */
#define BY_PAR(p)    (0x200 + (p))      /* paragraph in the journal */
#define BY_SPOT(s)   (0x300 + (s))      /* the script is switched off */

typedef struct {
    int area;
    int points;
    const char *name;
    int by;
    int map, spot;
    int address[4];             /* of the commands, 0 = no more */
    int map2, spot2, address2;  /* another place, address2 0 = none */
} Deed;

/* saved games keep the numbers: new ones go to the end */
static const Deed deeds[] = {
#if defined(CD_VERSION) && !defined(TTT)
    /* the Shire */
    { 0, 5, "Bilbo's chest opened", BY_REG(0x0f), 1, 0x10, { 0x54c } },
    { 0, 5, "Gandalf's letter found", BY_SPOT(0x7d), 1, 0x7d, { 0x1e3d } },
    { 0, 10, "Mill machine wrecked", BY_GAME(0x10), 0, 0x15, { 0x6d5 } },
    { 0, 5, "Taffy comforted", BY_REG(0x02), 0, 0x23, { 0x9ed, 0x9fe } },
    { 0, 10, "Freddi saved", BY_REG(0x03), 1, 0x2d, { 0xbf9 } },
    { 0, 10, "Druin's search ended", BY_NOTHING, 0, 0x1b, { 0x881 } },
    { 0, 5, "Star door opened", BY_SPOT(0x2c), 1, 0x2c, { 0xbc4 } },
    { 0, 10, "Ghost-King's trust won", BY_GAME(0x18), 1, 0x31, { 0xc8a } },
    { 0, 10, "Maggot's boy healed", BY_REG(0x0c), 0, 0x42, { 0x10ce } },
    { 0, 5, "Brown bird met", BY_REG(0x11), 1, 0x48, { 0x118a } },
    { 0, 10, "Library ghost at rest", BY_REG(0x12), 0, 0x4f, { 0x1412 } },
    { 0, 5, "Lost dog brought home", BY_NOTHING, 0, 0x7a, { 0x1dab } },
    /* the Old Forest */
    { 1, 5, "Red acorn returned", BY_NOTHING, 2, 0x1f, { 0xcd1 } },
    { 1, 10, "Snared bird set free", BY_REG(0x10), 2, 0x50, { 0x1633 } },
    { 1, 10, "Goldberry healed", BY_REG(0x14), 2, 0x0f, { 0x7b5 } },
    { 1, 10, "Withywindle's favour won", BY_REG(0x17), 3, 0x2d, { 0xf60 } },
    { 1, 10, "Barrow wights foiled", BY_PAR(125), 3, 0x51, { 0x16a5 },
      2, 0x44, 0x12f9 },
    { 1, 15, "Ghost-King's oath kept", BY_GAME(0x1a), 3, 0x22, { 0xd9e },
      12, 0x00, 0x32e },
    { 1, 5, "Smugglers' chest opened", BY_REG(0x0d), 3, 0x66, { 0x197b } },
    { 1, 5, "Grimbosh's letter read", BY_PAR(190), 3, 0x1a, { 0xb7e } },
    { 1, 5, "Accursed book burned", BY_NOTHING, 3, 0x77, { 0x1c33 } },
    { 1, 15, "Nob freed", BY_GAME(0x11), 3, 0x6b, { 0x1a30 } },
    /* Bree */
    { 2, 5, "Secret word told", BY_REG(0x02), 4, 0x10, { 0x651 } },
    { 2, 5, "Hidden parchment found", BY_REG(0x05), 4, 0x1e, { 0x9fb } },
    { 2, 5, "Ned Bushdock found", BY_NOTHING, 5, 0x1b, { 0x8db } },
    { 2, 10, "Gandalf's second page", BY_REG(0x1a), 5, 0x2a, { 0xcc4 } },
    { 2, 10, "Healer of Archet freed", BY_REG(0x1d), 4, 0x39, { 0x1364 } },
    { 2, 5, "Fourth skull in place", BY_NOTHING, 5, 0x3e, { 0x14f8 } },
    { 2, 5, "Galadriel's token dug up", BY_PAR(253), 5, 0x43, { 0x1587 } },
    { 2, 10, "Thadred released", BY_NOTHING, 5, 0x57, { 0x1818 } },
    { 2, 5, "Shard of a sword found", BY_NOTHING, 5, 0x64, { 0x1a26 } },
    { 2, 10, "Torc of Maladan won", BY_REG(0x0e), 5, 0x6c,
      { 0x1b3b, 0x1b50, 0x1b9f } },
    /* Rivendell */
    { 3, 10, "News for Elladrien", BY_REG(0x14), 6, 0x06,
      { 0x3d5, 0x3e4 } },
    { 3, 5, "Scroll of the troll cave", BY_PAR(151), 7, 0x17, { 0x641 } },
    { 3, 10, "Dolcarak dug up", BY_NOTHING, 6, 0x21, { 0x91d } },
    { 3, 15, "Broken sword reforged", BY_NOTHING, 6, 0x25, { 0x9e2 } },
    { 3, 5, "Old Winyards found", BY_REG(0x16), 7, 0x33, { 0xd24 } },
    { 3, 10, "Pelissar's ring laid down", BY_PAR(65), 7, 0x34, { 0xd4d } },
    { 3, 5, "Bilbo's scrolls read", BY_NOTHING, 6, 0x3a, { 0xe35 } },
    { 3, 5, "Gift for Arwen", BY_NOTHING, 6, 0x3c, { 0xed7 } },
    { 3, 10, "Spirit of the ring broken", BY_REG(0x06), 7, 0x5b,
      { 0x144d } },
    { 3, 15, "Bird of spring set free", BY_REG(0x05), 7, 0x74, { 0x17dc } },
    { 3, 5, "Song of Beren heard", BY_NOTHING, 7, 0x77, { 0x184f } },
    /* Moria */
    { 4, 5, "Altar cleansed", BY_REG(0x3a), 9, 0x17, { 0x896 } },
    { 4, 5, "Snaga won over", BY_NOTHING, 9, 0x1c, { 0xabc } },
    { 4, 5, "Balin's question asked", BY_SPOT(0x22), 9, 0x22, { 0xd62 } },
    { 4, 10, "Sign of Seven learned", BY_SPOT(0x26), 9, 0x26, { 0xe16 } },
    { 4, 5, "Golden hammer returned", BY_NOTHING, 9, 0x39, { 0x11f2 } },
    { 4, 5, "Golden chisel returned", BY_NOTHING, 9, 0x3a, { 0x120d } },
    { 4, 5, "Golden anvil returned", BY_NOTHING, 9, 0x4e, { 0x15ae } },
    { 4, 10, "Granite dwarf answered", BY_REG(0x10), 9, 0x48,
      { 0x1411, 0x142b } },
    { 4, 15, "Durin's Axe won", BY_REG(0x1e), 9, 0x4c, { 0x14a4 } },
    { 4, 5, "Mithril found", BY_REG(0x38), 9, 0x53, { 0x1775 } },
    { 4, 5, "Buried bird set free", BY_REG(0x19), 9, 0x60, { 0x1bdb } },
    { 4, 10, "Oin and Ori released", BY_REG(0x33), 9, 0x6a, { 0x1e1c } },
    { 4, 10, "Three traps disarmed", BY_REG(0x14), 9, 0x6c, { 0x1fa2 } },
    /* Lothlorien */
    { 5, 5, "Silver horn found", BY_REG(0x00), 10, 0x09, { 0x3ba } },
    { 5, 5, "Elfstone found", BY_REG(0x08), 10, 0x1b, { 0x74a } },
    { 5, 5, "Starlit water drawn", BY_REG(0x0a), 10, 0x12, { 0x56c },
      10, 0x22, 0x95d },
    { 5, 5, "Scabbard found", BY_REG(0x0e), 10, 0x27, { 0xad5 } },
    { 5, 5, "Crown of elanor given", BY_REG(0x10), 10, 0x4a,
      { 0x11ac, 0x11e9 } },
    { 5, 10, "Smith's ring melted down", BY_NOTHING, 10, 0x32, { 0xcfe } },
    { 5, 10, "Great battle won", BY_NOTHING, 10, 0x6a, { 0x1783 } },
    { 5, 5, "Gem of the sinkhole", BY_REG(0x16), 10, 0x6c,
      { 0x17e6, 0x17f4, 0x1802, 0x1810 } },
    { 5, 5, "Race round the hill", BY_REG(0x11), 10, 0x6d, { 0x1847 } },
    { 5, 5, "Wrestling match won", BY_REG(0x14), 10, 0x73,
      { 0x1ab2, 0x1acf } },
    { 5, 5, "Walled-in bird set free", BY_REG(0x17), 11, 0x5f, { 0x15d4 } },
    { 5, 10, "Stone eagle woken", BY_REG(0x18), 11, 0x64, { 0x1682 } },
    /* Dol Guldur */
    { 6, 10, "Gollum caught", BY_NOTHING, 12, 0x71, { 0x1726 },
      12, 0x08, 0x44d },
    { 6, 10, "Champion of Rhun bested", BY_NOTHING, 13, 0x0e, { 0x643 } },
    { 6, 5, "Drawbridge lowered", BY_REG(0x04), 13, 0x23, { 0x9ba } },
    { 6, 5, "Bridofin freed", BY_REG(0x06), 13, 0x2c, { 0xb2c } },
    { 6, 5, "Hain freed", BY_REG(0x07), 13, 0x2d, { 0xbae } },
    { 6, 5, "Wooden orcs released", BY_SPOT(0x63), 13, 0x63, { 0x1410 } },
    { 6, 5, "Caged beasts set free", BY_REG(0x08), 13, 0x6c, { 0x155c } },
    { 6, 10, "Werewolf unmasked", BY_REG(0x0d), 13, 0x6f,
      { 0x163d, 0x165e } },
    { 6, 15, "Radagast set free", BY_REG(0x0b), 13, 0x6f, { 0x1668 } }
#else
    /* (the addresses are those of the CD edition's scripts) */
    { 0, 0, "", BY_NOTHING, -1, 0, { 0 } }
#endif
};

#define DEEDS_NUM ((int)(sizeof(deeds) / sizeof(deeds[0])))

static Uint8 done[sizeof(deeds) / sizeof(deeds[0])];
static Uint8 told[sizeof(deeds) / sizeof(deeds[0])];


int
deeds_size(void)
{
    return DEEDS_NUM;
}


const char *
deed_name(int deed)
{
    return deeds[deed].name;
}


int
deed_points(int deed)
{
    return deeds[deed].points;
}


int
deed_area(int deed)
{
    return deeds[deed].area;
}


int
deed_done(int deed)
{
    return done[deed];
}


const char *
deed_area_name(int area)
{
    static const char *names[DEED_AREAS] = {
        "The Shire", "The Old Forest", "Bree", "Rivendell", "Moria",
        "Lothlorien", "Dol Guldur"
    };

    return names[area];
}


static int
deeds_sum(int area, int all)
{
    int i, sum = 0;

    for (i = 0; i < DEEDS_NUM; ++i)
        if ((area < 0 || deeds[i].area == area) && (all || done[i]))
            sum += deeds[i].points;
    return sum;
}


int
deeds_score(int area)
{
    return deeds_sum(area, 0);
}


int
deeds_total(int area)
{
    return deeds_sum(area, 1);
}


int
deed_area_seen(int area)
{
    /* the caves under Lothlorien are on Moria's map 11 */
    static const int maps[DEED_AREAS][2] = {
        { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 9, 9 }, { 10, 10 },
        { 12, 13 }
    };
    int i, k;

    if (deeds_score(area) > 0)
        return 1;
    for (i = 0; i < 2; ++i) {
        const Uint8 *bits = map_explored_data(maps[area][i]);

        for (k = 0; bits && k < MAP_EXPLORED_SIZE; ++k)
            if (bits[k])
                return 1;
    }
    return 0;
}


int
deeds_step(int i, int *deed, int *map, int *spot, int *address)
{
    int d, k;

    for (d = 0; d < DEEDS_NUM; ++d) {
        *deed = d;
        *map = deeds[d].map;
        *spot = deeds[d].spot;
        for (k = 0; k < 4 && deeds[d].address[k]; ++k)
            if (i-- == 0) {
                *address = deeds[d].address[k];
                return 1;
            }
        if (deeds[d].address2 && i-- == 0) {
            *map = deeds[d].map2;
            *spot = deeds[d].spot2;
            *address = deeds[d].address2;
            return 1;
        }
    }
    return 0;
}


void
deeds_command(int map, int spot, int address)
{
    char text[80];
    int i, k;

    for (i = 0; i < DEEDS_NUM; ++i) {
        const Deed *d = deeds + i;
        int hit = d->address2 == address && d->map2 == map
            && d->spot2 == spot && address;

        if (done[i])
            continue;
        if (d->map == map && d->spot == spot)
            for (k = 0; k < 4 && d->address[k]; ++k)
                hit |= d->address[k] == address;
        if (!hit)
            continue;

        done[i] = 1;
        if (deeds_shown) {
            snprintf(text, sizeof(text), "* %s: %d points", d->name,
                     d->points);
            journal_add_deed(text);
        } else {
            told[i] = 1;        /* no news once they are switched on */
        }
    }
}


int
deeds_next_notice(void)
{
    int i;

    for (i = 0; i < DEEDS_NUM; ++i)
        if (done[i] && !told[i]) {
            told[i] = 1;
            return i;
        }
    return -1;
}


void
deeds_clear(void)
{
    memset(done, 0, sizeof(done));
    memset(told, 0, sizeof(told));
}


/* <deeds><done>010001...</done></deeds>, a byte for each */
void
deeds_save(xmlNodePtr node)
{
    lotr_save_prop_field(node, "done", done, DEEDS_NUM);
}


static int
deed_known(const Deed *d)
{
    const Uint8 *saved = game_map_saved_data(d->map / 2);
    int n = d->by & 0xff, i;

    if (d->by == BY_NOTHING)
        return 0;
    switch (d->by >> 8) {
        case 0:
            return saved && (saved[0x80 + n / 8] >> (7 - n % 8) & 1);
        case 1:
            return game_get_register(n) != 0;
        case 2:
            for (i = 0; i < journal_size(); ++i)
                if (journal_entry(i)->type == JOURNAL_PARAGRAPH
                    && journal_entry(i)->paragraph == n)
                    return 1;
            return 0;
        default:
            return saved && saved[n] == 0;
    }
}


void
deeds_load(xmlNodePtr node)
{
    int i;

    deeds_clear();
    if (node)
        lotr_load_prop_field(node, "done", done, DEEDS_NUM);
    for (i = 0; i < DEEDS_NUM; ++i) {
        done[i] = node ? done[i] == 1 : deed_known(deeds + i);
        told[i] = done[i];
    }
}
