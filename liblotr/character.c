/****************************************************************************

    character.c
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


#include "lotr.h"
#include "archive.h"
#include "character.h"
#include "combat.h"
#include "game.h"
#include "map.h"
#include "object.h"
#include "shape.h"
#include "spot.h"
#include "utils.h"
#include "drawlist.h"
#include "fightui.h"
#include "sound.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libxml/parser.h>


#ifndef TTT
#include "characters_pos.h"
#else
#include "characters_pos_ttt.h"
#endif

Character *lotr_characters[CHARACTERS_NUM] = { NULL };



typedef struct
{
    Uint8 unknown1[6];
    Uint8 shape;                /* 6 */
    Uint8 unknown6[3];          /* 7 */
    Uint8 direction;            /* 10 */
    Uint8 flags;                /* 11 */
    Uint8 unknown7;             /* 12 */
    Uint8 silver;               /* 13 */
    Uint8 horse_shape;          /* 14 */
    Uint8 unknown8;             /* 15 */
    Uint8 dex;                  /* 16 */
    Uint8 life;                 /* 17 */
    Uint8 str;                  /* 18 */
    Uint8 will;                 /* 19 */
    Uint8 unknown4;             /* 20 */
    Uint8 luck;                 /* 21 */
    Uint8 end;                  /* 22 */
    Uint8 unknown3;             /* 23 */
    Uint8 items[10];            /* 24 */
    Uint8 skills[10];           /* 34 */
    Uint8 spells[10];           /* 44 */
    Uint8 name[16];             /* 54 */
    Uint8 id;                   /* 70 */
    Uint8 unknown2[9];          /* 71 */
    Uint8 portrait;             /* 80 */
    Uint8 unknown5[6];          /* 81 */
    Uint8 talks[CHARACTER_TALK_LEN];    /* 87 */
} NpcsDatEntry;



int weapon_offsets[36][4][2] = { {{7, -3}, {10, 1}, {3, 5}, {0, 4},},   /*  0 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /*  1 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /*  2 */
{{1, -6}, {6, 2}, {-1, 4}, {-3, 3},},   /*  3 */
{{6, -5}, {10, -3}, {3, 3}, {1, -4},},  /*  4 */
{{6, -4}, {9, -2}, {2, 3}, {-1, 0},},   /*  5 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /*  6 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /*  7 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /*  8 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /*  9 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 10 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 11 */
{{7, -4}, {8, 2}, {2, 3}, {-2, 4},},    /* 12 */
{{6, -2}, {7, -1}, {0, 1}, {0, 2},},    /* 13 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 14 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 15 */
{{8, 2}, {7, 3}, {3, 8}, {1, 4},},      /* 16 */
{{8, 0}, {9, 2}, {3, 5}, {0, 4},},      /* 17 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 18 */
{{8, -2}, {14, 1}, {2, 6}, {1, 4},},    /* 19 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 20 */
{{4, -8}, {4, 0}, {-2, 1}, {-9, -5},},  /* 21 */
{{9, -1}, {8, 3}, {2, 6}, {1, 3},},     /* 22 */
{{9, 1}, {11, 1}, {2, 6}, {4, 3},},     /* 23 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 24 */
{{7, -4}, {9, 3}, {4, 5}, {0, 3},},     /* 25 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 26 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 27 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 28 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 29 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 30 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 31 */
{{9, -2}, {7, 2}, {3, 4}, {0, 4},},     /* 32 */
{{0, 0}, {0, 0}, {0, 0}, {0, 0},},      /* 33 */
{{9, -3}, {8, 0}, {0, 2}, {0, 2},},     /* 34 */
{{7, -3}, {6, 4}, {2, 4}, {-3, 1},}
};                              /* 35 */




void
character_set_shape(Character *character, int character_id, int shape_id)
{
    character->shape_id = shape_id;
    character->shapes[0] = shape_get(6 * shape_id + 0);
    character->shapes[1] = shape_get(6 * shape_id + 1);
    character->shapes[2] = shape_get(6 * shape_id + 2);
    character->shapes[3] = shape_get(6 * shape_id + 3);
    character->shapes[4] = shape_get(6 * shape_id + 4);
    character->shapes[5] = shape_get(6 * shape_id + 5);

    int is_composite = FALSE;
#ifndef TTT
    is_composite = (character_id == 0xc3); /* Balrog */
#else
    is_composite = (character_id == 0x23)  /* Mumak */
                || (character_id == 0xb6); /* Dragon */
#endif
    character->composite_shape = is_composite;
    if (is_composite) {
        character->shapes[6] =  shape_get(6 * shape_id + 6);
        character->shapes[7] =  shape_get(6 * shape_id + 7);
        character->shapes[8] =  shape_get(6 * shape_id + 8);
        character->shapes[9] =  shape_get(6 * shape_id + 9);
        character->shapes[10] = shape_get(6 * shape_id + 10);
        character->shapes[11] = shape_get(6 * shape_id + 11);
    } else {
        character->shapes[6] =  NULL;
        character->shapes[7] =  NULL;
        character->shapes[8] =  NULL;
        character->shapes[9] =  NULL;
        character->shapes[10] = NULL;
        character->shapes[11] = NULL;
    }
}


/*
  init characters & portraits
*/

void
characters_init()
{

    int i, j;
    NpcsDatEntry *chardata;

    Archive *archive;

#ifndef DEMO
    archive = archive_ndx_open("nnpcs");
#else
    archive = archive_ndx_open("npcs");
#endif

    if (archive->size != CHARACTERS_NUM) {
        fprintf(stderr, "lotr: expecting %d game characters (%d found)\n",
                CHARACTERS_NUM, archive->size);
        exit(1);
    }


    if (sizeof(NpcsDatEntry) != 256) {
        fprintf(stderr, "lotr: internal error\n");
        exit(1);
    }

    for (i = 0; i < CHARACTERS_NUM; ++i) {

        if (archive_data_size(archive, i) != 256) {
            lotr_characters[i] = NULL;
            continue;
        }

        chardata = (NpcsDatEntry *) archive_read(archive, i);

        lotr_characters[i] = lotr_malloc(sizeof(Character));
        lotr_characters[i]->x = -1;
        lotr_characters[i]->y = -1;
        lotr_characters[i]->direction = CHARACTER_DOWN;
        lotr_characters[i]->action = CHARACTER_STAY;
        lotr_characters[i]->state = 0;
        lotr_characters[i]->x_offset = 0;
        lotr_characters[i]->y_offset = 0;

        character_set_shape(lotr_characters[i], i, chardata->shape);
        lotr_characters[i]->horse_shape_id = chardata->horse_shape;
        lotr_characters[i]->portrait = chardata->portrait;
        lotr_characters[i]->direction = chardata->direction;
#ifdef CD_VERSION
        /* directions in npc data seem to be in range 0--4, strange... */
        if (lotr_characters[i]->direction == 4)
            lotr_characters[i]->direction = CHARACTER_DOWN;
#endif

        /* 0xef: a thing (door, raft, swan ship), no flags */
        lotr_characters[i]->hostile = chardata->flags != 0xef
            && (chardata->flags & 0x04) != 0;

        lotr_characters[i]->silver = chardata->silver;
        lotr_characters[i]->dex = chardata->dex;
        lotr_characters[i]->end = chardata->end;
        lotr_characters[i]->life = chardata->life;
        lotr_characters[i]->str = chardata->str;
        lotr_characters[i]->luck = chardata->luck;
        lotr_characters[i]->will = chardata->will;

        lotr_characters[i]->id = i;     /* chardata->id; */
        lotr_characters[i]->type_id = i;
        lotr_characters[i]->party_id = 0xff;
        lotr_characters[i]->actived = 0;
        lotr_characters[i]->converted = 0;
        lotr_characters[i]->last_eat = -0x1000;
        lotr_characters[i]->last_drink = -0x1000;

        lotr_characters[i]->texts[0] = 0x0;
        lotr_characters[i]->texts[1] = 0xff;

        lotr_characters[i]->willing_join = (i >= 0xa0 && i <= 0xa3) ||  /* hobbits */
            i == 0xa5 ||        /* Gandalf */
            i == 0xa6 ||        /* Gimli */
            i == 0xa7 ||        /* Legolas */
#ifndef TTT
            i == 0xa8 ||        /* Boromir */
            i == 0x01 ||        /* Kiri */
            i == 0xbe ||        /* Bilbo */
            i == 0xc5 ||        /* Celeborn */
            i == 0xca ||        /* Athelwyn */
            i == 0xef ||        /* false Radagast */
#else
#endif
            i == 0xff;



        strncpy(lotr_characters[i]->name, (char *)chardata->name, 16);
        lotr_characters[i]->name[16] = 0;
        strncpy(lotr_characters[i]->original_name, (char *)chardata->name, 16);
        lotr_characters[i]->original_name[16] = 0;
#ifdef TTT
        if (strncmp(lotr_characters[i]->name, "door", 19) == 0
            || strncmp(lotr_characters[i]->name, "Door", 19) == 0)
        {
            lotr_characters[i]->x_offset = -15;
            lotr_characters[i]->y_offset = -5;
        }
#endif

        lotr_characters[i]->ring_mode = 0;

        for (j = 0; j < 10 && chardata->items[j] != 0xff; ++j) {
            lotr_characters[i]->items[j] = chardata->items[j];
            lotr_characters[i]->item_used[j] = 0;
            if (object_is_ring(lotr_characters[i]->items[j]))
                lotr_characters[i]->ring_mode = 1;
        }

        lotr_characters[i]->items_num = j;


        for (j = 0; j < 10 && chardata->spells[j] != 0xff; ++j)
            lotr_characters[i]->spells[j] = chardata->spells[j];

        lotr_characters[i]->spells_num = j;


        for (j = 0; j < 10 && chardata->skills[j] != 0xff; ++j)
            lotr_characters[i]->skills[j] = chardata->skills[j];

        lotr_characters[i]->skills_num = j;

#ifdef DEBUG
        printf("char 0x%02x(0x%02x) -- %-20s", i, lotr_characters[i]->id, lotr_characters[i]->name);
        if (lotr_characters[i]->items_num) {
            printf(" (");
            for (j = 0; j < lotr_characters[i]->items_num; ++j) {
                printf("%s", object_name(lotr_characters[i]->items[j]));
                if (j + 1 < lotr_characters[i]->items_num)
                    printf(", ");
                else
                    printf(")");
            }
        }
        printf("\n");
#endif



    }

    archive_close(archive);

#ifdef TTT
    for (i = 0; characters_pos[i][0] != 0xffff; ++i) {
        lotr_characters[characters_pos[i][3]]->party_id =
            characters_pos[i][8];
        lotr_characters[characters_pos[i][3]]->x = characters_pos[i][0];
        lotr_characters[characters_pos[i][3]]->y = characters_pos[i][1];
        lotr_characters[characters_pos[i][3]]->map = characters_pos[i][2];
    }
#endif



}




/*
  save characters
*/

void
characters_save(xmlNodePtr node)
{
    int i;
    int k;
    Uint8 buf[CHARACTER_ITEMS_MAX];

    xmlNodePtr cur;

    for (i = 0; i < CHARACTERS_NUM; ++i)
        if (lotr_characters[i]) {
            cur = xmlNewNode(NULL, (const xmlChar *)"character");

            lotr_save_prop_int(cur, "id", i);

            xmlNewTextChild(cur, NULL, (const xmlChar *)"name",
                            (const xmlChar *)lotr_characters[i]->name);

            lotr_save_prop_int(cur, "x", lotr_characters[i]->x);
            lotr_save_prop_int(cur, "y", lotr_characters[i]->y);
            lotr_save_prop_int(cur, "map", lotr_characters[i]->map);
            lotr_save_prop_int(cur, "dir", lotr_characters[i]->direction);
            lotr_save_prop_int(cur, "action", lotr_characters[i]->action);
            lotr_save_prop_int(cur, "state", lotr_characters[i]->state);
            lotr_save_prop_int(cur, "shape", lotr_characters[i]->shape_id);
            lotr_save_prop_int(cur, "horse_shape",
                               lotr_characters[i]->horse_shape_id);
            lotr_save_prop_int(cur, "portrait", lotr_characters[i]->portrait);

            lotr_save_prop_int(cur, "silver", lotr_characters[i]->silver);
            lotr_save_prop_int(cur, "dex", lotr_characters[i]->dex);
            lotr_save_prop_int(cur, "end", lotr_characters[i]->end);
            lotr_save_prop_int(cur, "life", lotr_characters[i]->life);
            lotr_save_prop_int(cur, "str", lotr_characters[i]->str);
            lotr_save_prop_int(cur, "luck", lotr_characters[i]->luck);
            lotr_save_prop_int(cur, "will", lotr_characters[i]->will);

#ifdef TTT
            lotr_save_prop_int(cur, "party", lotr_characters[i]->party_id);
#endif
            lotr_save_prop_int(cur, "actived", lotr_characters[i]->actived);
            lotr_save_prop_int(cur, "last_eat", lotr_characters[i]->last_eat);
            lotr_save_prop_int(cur, "last_drink",
                               lotr_characters[i]->last_drink);
            lotr_save_prop_int(cur, "willing_join",
                               lotr_characters[i]->willing_join);
            lotr_save_prop_int(cur, "ring_mode",
                               lotr_characters[i]->ring_mode);

            lotr_save_prop_field(cur, "texts",
                                 (Uint8 *)lotr_characters[i]->texts,
                                 CHARACTER_TALK_LEN);

            for (k = 0; k < CHARACTER_ITEMS_MAX; ++k)
                buf[k] = lotr_characters[i]->items[k];
            lotr_save_prop_field(cur, "items", buf,
                                 lotr_characters[i]->items_num);
            for (k = 0; k < CHARACTER_ITEMS_MAX; ++k)
                buf[k] = lotr_characters[i]->item_used[k];
            lotr_save_prop_field(cur, "item_used", buf,
                                 lotr_characters[i]->items_num);

            for (k = 0; k < 10; ++k)
                buf[k] = lotr_characters[i]->skills[k];
            lotr_save_prop_field(cur, "skills", buf,
                                 lotr_characters[i]->skills_num);

            for (k = 0; k < 10; ++k)
                buf[k] = lotr_characters[i]->spells[k];
            lotr_save_prop_field(cur, "spells", buf,
                                 lotr_characters[i]->spells_num);

            xmlAddChild(node, cur);
        }
}


/*
  read a number that has to lie between low and high: a damaged save game
  must not lead anywhere outside the tables
*/

static int
load_within(xmlNodePtr node, char *name, int low, int high, int otherwise)
{
    int value = lotr_load_prop_int(node, name);

    return value < low || value > high ? otherwise : value;
}


/*
  has everybody all that characters_load() needs? It would close the game
  over anything missing; so a damaged save is refused before it is loaded.
*/
int
characters_complete(xmlNodePtr node)
{
    static const char *props[] = {
        "id", "name", "x", "y", "map", "dir", "action", "state", "shape",
        "horse_shape", "portrait", "silver", "dex", "end", "life", "str",
        "luck", "will", "actived", "last_eat", "willing_join", "ring_mode",
        "texts", "items", "item_used", "skills", "spells",
#ifdef TTT
        "party",
#endif
    };
    xmlNodePtr cur;
    int i;

    for (cur = xmlFirstElementChild(node); cur != NULL;
         cur = xmlNextElementSibling(cur))
        for (i = 0; i < (int) (sizeof(props) / sizeof(props[0])); ++i)
            if (!lotr_get_subnode(cur, (const xmlChar *) props[i], 0))
                return 0;
    return 1;
}


/*
  load characters
 */

void
characters_load(xmlNodePtr node)
{
    xmlNodePtr cur;
    int i, k;
    Uint8 buf[CHARACTER_ITEMS_MAX];
    char *name;

    cur = node->xmlChildrenNode;

    while (cur != NULL) {
        if (xmlNodeIsText(cur)) {
            cur = cur->next;
            continue;
        }
        i = lotr_load_prop_int(cur, "id");
        if (i >= 0 && i < CHARACTERS_NUM && lotr_characters[i]) {

            name = (char *)
                xmlNodeGetContent(lotr_get_subnode
                                  (cur, (const xmlChar *)"name", 1));
            if (strncmp(name, "Aragorn", 19) && strncmp(name, "Radagast", 19)
                && strncmp(name, "Werewolf", 19))
                strncpy(lotr_characters[i]->name,
                        lotr_characters[i]->original_name, 20);
            else
                strncpy(lotr_characters[i]->name, name, 19);
            xmlFree(name);

            lotr_characters[i]->x = lotr_load_prop_int(cur, "x");
            lotr_characters[i]->y = lotr_load_prop_int(cur, "y");
            lotr_characters[i]->map = lotr_load_prop_int(cur, "map");
            lotr_characters[i]->direction =
                load_within(cur, "dir", 0, 3, CHARACTER_DOWN);
            lotr_characters[i]->action =
                load_within(cur, "action", 0, CHARACTER_STAY, CHARACTER_STAY);
            lotr_characters[i]->state = load_within(cur, "state", 0, 3, 0);

            character_set_shape(lotr_characters[i], i,
                                load_within(cur, "shape", 0, 0xff, 0xff));

            lotr_characters[i]->horse_shape_id =
                load_within(cur, "horse_shape", 0, 0xff, 0xff);
            lotr_characters[i]->portrait =
                lotr_load_prop_int(cur, "portrait");

            lotr_characters[i]->silver = lotr_load_prop_int(cur, "silver");
            lotr_characters[i]->dex = lotr_load_prop_int(cur, "dex");
            lotr_characters[i]->end = lotr_load_prop_int(cur, "end");
            lotr_characters[i]->life = lotr_load_prop_int(cur, "life");
            lotr_characters[i]->str = lotr_load_prop_int(cur, "str");
            lotr_characters[i]->luck = lotr_load_prop_int(cur, "luck");
            lotr_characters[i]->will = lotr_load_prop_int(cur, "will");

#ifdef TTT
            lotr_characters[i]->party_id = lotr_load_prop_int(cur, "party");
#endif
            lotr_characters[i]->actived = lotr_load_prop_int(cur, "actived");
            lotr_characters[i]->last_eat =
                lotr_load_prop_int(cur, "last_eat");
            lotr_characters[i]->last_drink =
                lotr_load_prop_int_default(cur, "last_drink", -0x1000);
            lotr_characters[i]->willing_join =
                lotr_load_prop_int(cur, "willing_join");
            lotr_characters[i]->ring_mode =
                lotr_load_prop_int(cur, "ring_mode");

            lotr_load_prop_field(cur, "texts",
                                 (Uint8 *)lotr_characters[i]->texts,
                                 CHARACTER_TALK_LEN);


            lotr_characters[i]->items_num =
                lotr_load_prop_field(cur, "items", buf,
                                     CHARACTER_ITEMS_MAX);
            for (k = 0; k < lotr_characters[i]->items_num; ++k)
                lotr_characters[i]->items[k] = buf[k];
            lotr_characters[i]->items_num =
                lotr_load_prop_field(cur, "item_used", buf,
                                     CHARACTER_ITEMS_MAX);
            for (k = 0; k < lotr_characters[i]->items_num; ++k)
                lotr_characters[i]->item_used[k] = buf[k];

            lotr_characters[i]->skills_num =
                lotr_load_prop_field(cur, "skills", buf, 10);
            for (k = 0; k < lotr_characters[i]->skills_num; ++k)
                lotr_characters[i]->skills[k] = buf[k];

            lotr_characters[i]->spells_num =
                lotr_load_prop_field(cur, "spells", buf, 10);
            for (k = 0; k < lotr_characters[i]->spells_num; ++k)
                lotr_characters[i]->spells[k] = buf[k];

        }

        cur = cur->next;

    }
}



#ifdef TTT
/*
  convert character
*/

void
character_convert(xmlNodePtr node, int index)
{
    xmlNodePtr cur;
    Uint8 item_buf[CHARACTER_ITEMS_MAX];
    Uint8 item_used_buf[CHARACTER_ITEMS_MAX];
    int i, k, l;

    cur = node->xmlChildrenNode;

    while (cur != NULL) {
        if (xmlNodeIsText(cur)) {
            cur = cur->next;
            continue;
        }
        i = lotr_load_prop_int(cur, "id");
        if (i == index) {
            if (i >= 0 && i < CHARACTERS_NUM && lotr_characters[i]) {
                lotr_characters[i]->dex = lotr_load_prop_int(cur, "dex");
                lotr_characters[i]->end = lotr_load_prop_int(cur, "end");
                lotr_characters[i]->life = lotr_characters[i]->end;
                lotr_characters[i]->str = lotr_load_prop_int(cur, "str");
                lotr_characters[i]->luck = lotr_load_prop_int(cur, "luck");
                lotr_characters[i]->will = lotr_load_prop_int(cur, "will");

                lotr_characters[i]->converted = 1;

                lotr_characters[i]->items_num =
                    lotr_load_prop_field(cur, "items", item_buf,
                                     CHARACTER_ITEMS_MAX);
                lotr_load_prop_field(cur, "item_used", item_used_buf,
                                     CHARACTER_ITEMS_MAX);

                for (k = 0, l = 0; k < lotr_characters[i]->items_num; ++k) {
                    if (object_transferable(item_buf[k])) {
                        lotr_characters[i]->items[l] = item_buf[k];
                        lotr_characters[i]->item_used[l] = item_used_buf[k];
                        ++l;
                    }
                }

                lotr_characters[i]->items_num = l;

            }
            return;
        }

        cur = cur->next;

    }

}
#endif



/*
  close characters
 */

void
characters_close()
{

    int i;

    for (i = 0; i < CHARACTERS_NUM; ++i)
        if (lotr_characters[i])
            free(lotr_characters[i]);

}




/*
  character type exists
*/

int
character_exists(int i)
{

    if (i >= 0x100)
        return combat_get_enemy(i) != NULL;

    if (i < 0 || i >= CHARACTERS_NUM || lotr_characters[i] == NULL)
        return 0;
    return 1;
}



/*
  get character type
*/

Character *
character_get(int i)
{

    if (!character_exists(i)) {
        fprintf(stderr, "lotr: no such character: 0x%02x\n", i);
        exit(1);
    }

    if (i >= 0x100)
        return combat_get_enemy(i);

    return lotr_characters[i];
}



/* the places of characters_pos[] whose nameless one (a ghost, a man) was
   sent away for good, a bit each */
static Uint8 places_gone[CHARACTER_PLACES_SIZE];


/* nameless people, several under one number: what happens to one of them
   says nothing about the others */
int
character_is_kind(int id)
{
#ifndef TTT
    int i, n = 0;

    if (id < 0x81 || id > 0x9f)
        return 0;
    for (i = 0; characters_pos[i][0] != 0xffff; ++i)
        n += characters_pos[i][3] == id;
    return n > 1;
#else
    return 0;
#endif
}


/* the one of kind id placed at x, y is not to come back */
void
character_place_gone(int id, int map_num, int x, int y)
{
    int i;

    for (i = 0; characters_pos[i][0] != 0xffff
         && i < 8 * CHARACTER_PLACES_SIZE; ++i)
        if (characters_pos[i][3] == id && characters_pos[i][2] == map_num
            && characters_pos[i][0] == x && characters_pos[i][1] == y)
            places_gone[i / 8] |= 1 << (i % 8);
}


/* the original wrote 0 into the flags of their place */
void
character_foe_dead(const Character *foe, int map_num)
{
    Character *who = lotr_characters[foe->type_id];

    character_place_gone(foe->type_id, map_num, foe->place_x, foe->place_y);
    /* somebody with a name, who has been moved: no place to come back to */
    if ((foe->type_id < 0x81 || foe->type_id > 0x9f) && who->actived
        && who->map == map_num && !game_in_party(who)) {
        who->map = -1;
        who->willing_join = 0;
    }
}


void
character_deleted(int id, int map_num)
{
    int i;

    for (i = 0; characters_pos[i][0] != 0xffff; ++i)
        if (characters_pos[i][3] == id)
            character_place_gone(id, map_num, characters_pos[i][0],
                                 characters_pos[i][1]);
}


int
character_has_place(int id, int map_num, int x, int y)
{
    int i;

    if (lotr_characters[id]->actived)
        return 1;
    for (i = 0; characters_pos[i][0] != 0xffff; ++i)
        if (characters_pos[i][3] == id && characters_pos[i][2] == map_num
            && characters_pos[i][0] == x && characters_pos[i][1] == y)
            return 1;
    return 0;
}


void
character_places_reset(void)
{
    memset(places_gone, 0, sizeof(places_gone));
}


void
character_places_save(xmlNodePtr root)
{
    lotr_save_prop_field(root, "places_gone", places_gone,
                         sizeof(places_gone));
}


/* after characters_load() */
void
character_places_load(xmlNodePtr root)
{
    int i, id, map_num;

    character_places_reset();
    if (lotr_get_subnode(root, (const xmlChar *)"places_gone", 0))
        lotr_load_prop_field(root, "places_gone", places_gone,
                             sizeof(places_gone));

    /* older saves: one sent away was taken for all of the kind, on every
       map. They are back, but for the ghost of Brandy Hall and, if that was
       the last, the three of Moria who ask Balin's question */
    for (id = 0x81; id <= 0x9f; ++id) {
        if (!character_exists(id) || !character_is_kind(id)
            || !lotr_characters[id]->actived)
            continue;
        lotr_characters[id]->actived = 0;
        if (id != 0x93)
            continue;
        for (i = 0; characters_pos[i][0] != 0xffff; ++i) {
            map_num = characters_pos[i][2];
            if (characters_pos[i][3] == id
                && (map_num == 0 || (map_num == 9
                                     && lotr_characters[id]->map == 9
                                     && characters_pos[i][0] == 0x864)))
                character_place_gone(id, map_num, characters_pos[i][0],
                                     characters_pos[i][1]);
        }
    }
}


/*
  put characters to the map
*/

void
character_fill_map(int map_num, int building)
{
    int i;
    Character *character;

    map_remove_all_characters();

    for (i = 0; characters_pos[i][0] != 0xffff; ++i) {
        const int id = characters_pos[i][3];
        character = lotr_characters[id];
        if (i < 8 * CHARACTER_PLACES_SIZE
            && (places_gone[i / 8] & (1 << (i % 8))))
            continue;
        if (!character->actived && characters_pos[i][2] == map_num)
#ifdef TTT
            if (characters_pos[i][6] == building)
#endif
            {
                character->x = characters_pos[i][0];
                character->y = characters_pos[i][1];
#ifdef TTT
                if (building != 0xff)
                    character->y += characters_pos[i][7] * 4 * 4 * 32;
#endif
                character->map = characters_pos[i][2];
                map_add_character(character);
            }
        /* saves of older versions keep the dead of the party on the map */
        if (character->actived && character->life <= 0 && character->end > 0
            && character->party_id == 0xff && character->map == map_num)
            character->map = -1;
        if (character->actived && character->map == map_num) {
            map_unique_add_character(character);
        }
    }

}



/*
  draw character
*/


void
character_draw(int id, int x, int y, int dir)
{
    int frame;
    Character *character;
    Shape *horse1;
    Shape *horse2;
    int horse, xoffset, yoffset;
    int char_shape;

#ifdef DEBUG
    printf("drawing map character: 0x%02x at %04d,%04d\n", id, x, y);
#endif

    if (character_exists(id)) {
        character = character_get(id);
    } else {
#ifdef DEBUG
        printf("bad map character: 0x%02x at %04d,%04d, using tentacles!\n", id, x, y);
        character = character_get(0x9e);
        draw_rectangle(0x48, x-9, y-9, x+1, y+1);
        draw_rectangle(0x48, x-8, y-8, x,   y);
        draw_rectangle(0x48, x-7, y-7, x-1, y-1);
#else
        fprintf(stderr, "lotr: bad map character: 0x%02x at %04d,%04d\n", id, x, y);
        exit(1);
#endif
    }

    if (dir < 0 || dir > 3) {
        fprintf(stderr, "lotr: wrong direction in character_draw.\n");
        exit(1);
    }


    if (character->horse_shape_id != 0xff) {
        horse = character->horse_shape_id * 6;
        if (character->action == CHARACTER_STAY) {
            horse = horse + CHARACTER_STAY;
            frame = dir;
        } else if (character->action == CHARACTER_ATTACK) {
            horse = horse + dir;
            frame = dir;
        } else {
            horse = horse + dir;
            frame = character->state;
        }

        horse1 = shape_get(horse);
        horse2 = shape_get(horse + 6);

        xoffset = yoffset = 0;

        switch (dir) {
            case CHARACTER_UP:
            case CHARACTER_DOWN:
                xoffset = 2;
                yoffset = -4;
                break;

            case CHARACTER_RIGHT:
            case CHARACTER_LEFT:
                xoffset = -10;
                yoffset = 4;
                break;
        }

        shape_draw(horse1, frame, x + xoffset, y + yoffset);
        if (dir == CHARACTER_UP)
            shape_draw(horse2, frame, x + xoffset,
                       y + yoffset + horse2->pixmaps[frame]->height);
        if (dir == CHARACTER_DOWN)
            shape_draw(horse2, frame, x + xoffset,
                       y + yoffset + horse2->pixmaps[frame]->height);
        if (dir == CHARACTER_LEFT)
            shape_draw(horse2, frame,
                       x + xoffset + horse2->pixmaps[frame]->width,
                       y + yoffset);
        if (dir == CHARACTER_RIGHT)
            shape_draw(horse2, frame,
                       x + xoffset + horse2->pixmaps[frame]->width,
                       y + yoffset);


    }


    if (character->ring_mode == 2 || character->shape_id == 0xff)
        return;

    if (character->action == CHARACTER_ATTACK) {
        if (character->weapon_shape_id < 0) {
            drawlist_set_attack(1);
            shape_draw(character->shapes[dir], 2, x, y);
            drawlist_set_attack(0);
        } else {
            if (dir == CHARACTER_DOWN || dir == CHARACTER_RIGHT)
                shape_draw(character->shapes[CHARACTER_ATTACK], dir, x, y);

            char_shape = character->shape_id;

#ifdef TTT
            if (char_shape == 98 || char_shape == 17 || char_shape == 115)
                char_shape = 0;
            if (char_shape == 110)
                char_shape = 4;
            if (char_shape == 101)
                char_shape = 3;
#endif

            if (char_shape > 35)
                char_shape = 0;

            shape_draw(shape_get(character->weapon_shape_id + dir),
                       character->state / 2,
                       x + weapon_offsets[char_shape][dir][0],
                       y + weapon_offsets[char_shape][dir][1]);

            if (dir == CHARACTER_UP || dir == CHARACTER_LEFT)
                shape_draw(character->shapes[CHARACTER_ATTACK], dir, x, y);
        }
        return;
    }

    int draw_action = character->action;
    if (character->shapes[draw_action] == NULL)
        draw_action = CHARACTER_STAY;

    if (draw_action == CHARACTER_STAY)
        frame = dir;
    else
        frame = character->state;

    int xx = x + character->x_offset;
    int yy = y + character->y_offset;
    /* a step is two game ticks, a walking frame one step: how far into
       it, for HD in-between frames */
    if (draw_action != CHARACTER_STAY)
        drawlist_set_walk(((draw_action == CHARACTER_LEFT
                            || draw_action == CHARACTER_RIGHT
                            ? character->x : character->y) & 3) * 64, 128);
    shape_draw(character->shapes[draw_action], frame, xx, yy);
    if (character->composite_shape) {
#ifndef TTT
        if (dir == CHARACTER_UP || dir == CHARACTER_DOWN) {
            int off = character->shapes[draw_action]->pixmaps[frame]->width;
            shape_draw(character->shapes[draw_action + 6], frame, xx + off, yy);
        } else {
            int off = character->shapes[draw_action]->pixmaps[frame]->width;
            shape_draw(character->shapes[draw_action + 6], frame, xx, yy + off);
        }
#else
        if (dir == CHARACTER_UP || dir == CHARACTER_DOWN) {
            int off = character->shapes[draw_action]->pixmaps[frame]->height;
            shape_draw(character->shapes[draw_action + 6], frame, xx, yy - off);
        } else {
            int off = character->shapes[draw_action]->pixmaps[frame]->width;
            shape_draw(character->shapes[draw_action + 6], frame, xx + off, yy);
        }
#endif
    }
    drawlist_set_walk(-1, 0);
}





/*
  set character attack
*/

void
character_attack(Character *character, int direction)
{
    int i, weapon;
    if (character->action == CHARACTER_STAY) {
        character->direction = direction;
        character->action = CHARACTER_ATTACK;
        character->state = -1;
        map_character_update(character);
        weapon = 0;
        for (i = 0; i < character->items_num; ++i)
            if (object_is_weapon(character->items[i])
                && character->item_used[i]) {
                weapon = object_weapon_class(character->items[i]);
                break;
            }
        character->weapon_shape_id =
            shape_get_weapon_shape_id(character->shape_id, weapon);
    }
}



/*
  set characters moving direction
*/

void
character_move(Character *character, int direction)
{
    if (character->action == CHARACTER_STAY) {
        character->x /= 4;
        character->x *= 4;
        character->y /= 4;
        character->y *= 4;
        character->direction = direction;
        character->action = direction;
        map_character_update(character);
    }
}



void
character_move_left(Character *character)
{
    character_move(character, CHARACTER_LEFT);
}

void
character_move_right(Character *character)
{
    character_move(character, CHARACTER_RIGHT);
}

void
character_move_up(Character *character)
{
    character_move(character, CHARACTER_UP);
}

void
character_move_down(Character *character)
{
    character_move(character, CHARACTER_DOWN);
}



/*
  next characters frame
*/

void
character_frame(Character *character)
{

    switch (character->action) {

        case CHARACTER_STAY:
            return;

        case CHARACTER_ATTACK:
            character->state++;
            if (character->weapon_shape_id < 0) {
                if (character->state >= 2) {
                    character->state = 0;
                    character->action = CHARACTER_STAY;
                }
                return;
            }


            if (character->state / 2 >=
                shape_get(character->weapon_shape_id +
                          character->direction)->pixmaps_num) {
                character->state = 0;
                character->action = CHARACTER_STAY;
            }
            return;

        case CHARACTER_LEFT:
            character->x -= 2;
            map_character_update(character);
            if (character->x % 4 == 0) {
                character->state++;
                character->action = CHARACTER_STAY;
            }
            break;

        case CHARACTER_RIGHT:
            character->x += 2;
            map_character_update(character);
            if (character->x % 4 == 0) {
                character->state++;
                character->action = CHARACTER_STAY;
            }
            break;

        case CHARACTER_UP:
            character->y -= 2;
            map_character_update(character);
            if (character->y % 4 == 0) {
                character->state++;
                character->action = CHARACTER_STAY;
            }
            break;

        case CHARACTER_DOWN:
            character->y += 2;
            map_character_update(character);
            if (character->y % 4 == 0) {
                character->state++;
                character->action = CHARACTER_STAY;
            }
            break;

    }

    if (character->state == 4)
        character->state = 0;


}



int
character_next_move(Character *character, int *dx, int *dy)
{
    /* character_frame() moves 2 position units, drawn 2 pixels each */
    *dx = *dy = 0;
    switch (character->action) {
        case CHARACTER_LEFT:
            *dx = -4;
            return 1;
        case CHARACTER_RIGHT:
            *dx = 4;
            return 1;
        case CHARACTER_UP:
            *dy = -4;
            return 1;
        case CHARACTER_DOWN:
            *dy = 4;
            return 1;
    }
    return 0;
}



/*
  discards character item
*/

void
character_discard_item(Character *character, int index)
{
    if (index >= 0 && index <= character->items_num) {
        for (; index + 1 < character->items_num; ++index) {
            character->items[index] = character->items[index + 1];
            character->item_used[index] = character->item_used[index + 1];
        }
        character->items_num--;
    }
}

/*
  how many things they can carry: the ponies of the Shire, Bree and
  Rivendell thirty, as in LORD.EXE (0x17912)
*/

int
character_carries(const Character *character)
{
#ifndef TTT
    if (character->type_id >= 0x0c && character->type_id <= 0x0e)
        return CHARACTER_ITEMS_MAX;
#endif
    return 10;
}

/*
  adds character item
*/

int
character_add_item(Character *character, int item)
{

    if (!object_is_item(item))
        return 0;
    if (character->items_num >= character_carries(character))
        return 0;

    character->items[character->items_num] = item;
    character->item_used[character->items_num] = 0;

    if (object_is_ring(item))
        character->ring_mode = 1;

    character->items_num++;

    return 1;
}


/*
  somebody with ten things leaves one, for what must not be lost (the Ring):
  arms they do not use rather than what a riddle may need. What it was, or -1
*/
int
character_make_room(Character *character)
{
    int i, item;

    if (character->items_num < character_carries(character))
        return -1;
    for (i = character->items_num - 1; i >= 0; --i)
        if (!character->item_used[i]
            && (object_is_weapon(character->items[i])
                || object_is_armour(character->items[i])
                || object_is_shield(character->items[i])))
            break;
    if (i < 0)
        for (i = character->items_num - 1; i > 0 && character->item_used[i];
             --i);
    item = character->items[i];
    character_discard_item(character, i);
    return item;
}


/*
  adds character spell
*/

int
character_add_spell(Character *character, int spell)
{

    int i;

    if (!object_is_spell(spell))
        return 0;
    if (character->spells_num == 10)
        return 0;

    if (object_name(spell)[0] != '!') {
        for (i = 0; i < character->spells_num; ++i)
            if (character->spells[i] == spell)
                return 0;
    }

    character->spells[character->spells_num] = spell;

    character->spells_num++;

    return 1;
}



/*
  adds character skill
*/

int
character_add_skill(Character *character, int skill)
{

    int i;

    if (!object_is_skill(skill))
        return 0;
    if (character->skills_num == 10)
        return 0;

    for (i = 0; i < character->skills_num; ++i)
        if (character->skills[i] == skill)
            return 0;

    character->skills[character->skills_num] = skill;

    character->skills_num++;

    return 1;
}





/*
  perform COMMAND_NPC_INIT
*/

void
character_command_npc_init(Character *character, int type, int value)
{

    /* we set characters parameter at position <type> in original lotr
       npc structure */

    switch (type) {
        case 0x57:             /* text */
            character->texts[0] = value;
            character->pythontexts = 0;
            break;

        case 0x2c:             /* spell */
            if (character->spells_num < 10)
                character->spells[character->spells_num++] = value;
            break;

        case 0x22:             /* skill */
            character_add_skill(character, value);
            break;

        case 0x0a:             /* direction */
            character->direction = value;
            map_character_update(character);
            break;

        case 0x06:             /* shape */
            if (value != 0xff) {
                character_set_shape(character, character->id, value);
            }
            game_draw_map();
            break;

        case 0x0e:             /* horse shape */
            character->horse_shape_id = value;
            game_draw_map();
            break;

        case 0x50:             /* portrait */
            character->portrait = value;
            break;

        default:
            fprintf(stderr, "lotr: unknown NPC_INIT type %02x\n", type);
    }
}




/*
  character don't use object anymore
*/

int
character_unuse(Character *character, int index)
{
    int item, i;

    item = character->items[index];

    if (object_is_armour(item)) {
        for (i = 0; i < character->items_num; ++i)
            if (object_is_armour(character->items[i]))
                character->item_used[i] = 0;

        return 1;
    }


    if (object_is_shield(item)) {
        for (i = 0; i < character->items_num; ++i)
            if (object_is_shield(character->items[i]))
                character->item_used[i] = 0;

        return 1;
    }


    if (object_is_weapon(item)) {
        for (i = 0; i < character->items_num; ++i)
            if (object_is_weapon(character->items[i]))
                character->item_used[i] = 0;

        return 1;
    }

    return 0;

}


/*
  whether they had food (or, for ale, a drink) too short a time ago for
  this one to do them good
*/

int
character_is_full(const Character *character, int item)
{
    return map_get_frame() - (item == OBJECT_ALE ? character->last_drink
                              : character->last_eat) <= 0x800;
}


/*
  what athelas would do in their hands, as in LORD.EXE (0x160ec): with herb
  lore a leaf heals everybody in the party. Unlike there it is not used up
  when nobody is hurt.
*/

int
character_athelas(const Character *character)
{
    Character *party[LOTR_PARTY_SIZE];
    int i, n;

    for (i = 0; i < character->skills_num; ++i)
        if (character->skills[i] == SKILL_HERB_LORE)
            break;
    if (i == character->skills_num)
        return ATHELAS_NO_LORE;

    n = game_get_party_characters(party);
    for (i = 0; i < n; ++i)
        if (party[i]->life > 0 && party[i]->life < party[i]->end)
            return ATHELAS_HEALS;
    return ATHELAS_NOT_HURT;
}

static void
character_use_athelas(Character *character, int index)
{
    Character *party[LOTR_PARTY_SIZE];
    char text[60];
    int i, n, amount;

    if (character_athelas(character) != ATHELAS_HEALS)
        return;

    character_discard_item(character, index);
    music_spell_performed();
    n = game_get_party_characters(party);
    for (i = 0; i < n; ++i) {
        if (party[i]->life <= 0 || party[i]->life >= party[i]->end)
            continue;
        amount = lotr_rnd(6);
        if (amount > party[i]->end - party[i]->life)
            amount = party[i]->end - party[i]->life;
        party[i]->life += amount;
        if (combat_get_mode())
            fight_ui_healed(party[i], amount);
    }
    if (combat_get_mode()) {
        snprintf(text, sizeof(text), "%s heals all with athelas.",
                 character->name);
        fight_ui_say(text);
    }
}


/*
  let character use object
*/

void
character_use(Character *character, int index)
{

    int item, i;

    item = character->items[index];

    /* weak characters can not wield heavy weapons */
    if (object_is_weapon(item)
        && object_weapon_weight(item) > character->str)
        return;


    if (character->item_used[index]) {
        character->item_used[index] = 0;
        if (object_is_ring(item))
            character->ring_mode = 1;
        character_unuse(character, index);
        if (item == OBJECT_TORCH)       /* torch */
            game_check_light();
    } else {
        if (object_is_ring(item)) {
            for (i = 0; i < character->items_num; ++i)
                if (object_is_ring(character->items[i]))
                    character->item_used[i] = 0;

            character->item_used[index] = 1;
            character->ring_mode = 2;
#ifndef TTT
            /* game_ring_weighs() has the rest */
            if (character->will > 0)
                character->will--;
#endif
        }

        if (character_unuse(character, index))
            character->item_used[index] = 1;

        if (item == OBJECT_TORCH)       /* torch */
            map_set_light(1);

        if (item == OBJECT_ATHELAS)
            character_use_athelas(character, index);
        else if (object_food_value(item) > 0) {
            character_discard_item(character, index);
            if (!character_is_full(character, item)) {
                if (item == OBJECT_ALE)
                    character->last_drink = map_get_frame();
                else
                    character->last_eat = map_get_frame();
                character->life += object_food_value(item);
                if (character->life > character->end)
                    character->life = character->end;
            }
        }
    }
}




/*
  get ringbearer
*/

Character *
character_get_ringbearer()
{
    int i;
    for (i = 0; i < CHARACTERS_NUM; ++i)
        if (lotr_characters[i] && lotr_characters[i]->ring_mode)
            return lotr_characters[i];
    return 0;
}


/*
  set party with given identifier
*/

void
character_set_party(int id)
{
    int size, i;
    Character *party[LOTR_PARTY_SIZE];

    for (i = 0, size = 0; size < 10 && i < CHARACTERS_NUM; ++i)
        if (lotr_characters[i] != NULL && lotr_characters[i]->party_id == id)
            party[size++] = lotr_characters[i];

    game_set_party_characters(party, size);

}


/*
  get CHARACTER_TALK_LEN
*/
int
character_get_talk_len(void)
{
    return CHARACTER_TALK_LEN;
}

/*
  check whether a character is using bow
 */
int
character_using_bow(Character *character)
{
    int i;

    for (i = 0; i < character->items_num; ++i) {
        if (character->item_used[i] &&
            object_weapon_class(character->items[i]) == 8)
        {
            return 1;
        }
    }

    return 0;
}




/*
  one entry of the keyword table, parsed as the original game does
  (keywords are read up to 20 letters, so a 10 letter keyword followed
  by an answer id that is a letter runs on); never reads past the table
*/
int
character_question_entry(const Character *character, int *pos, int *start,
                         int *len, int *answer)
{
    const Uint8 *texts = (const Uint8 *)character->texts + 1;
    const int max = CHARACTER_TALK_LEN - 1;
    int i = *pos, n = 0, j;

    if (i < 0 || i >= max
        || !(spot_question_letter(texts[i]) || texts[i] == 0))
        return 0;

    while (i + n < max && spot_question_letter(texts[i + n]) && n < 20)
        ++n;

    if (n == 20) {
        j = i + n;
        --n;
    } else if (i + n < max && texts[i + n] == 0)
        j = i + n + 2;
    else
        j = i + n + 1;

    if (j - 1 >= max)
        return 0;

    *start = i;
    *len = n;
    *answer = texts[j - 1];
    *pos = j;
    return 1;
}


int
character_question_answer(const Character *character, const char *question,
                          int *keyword_start, int *keyword_len)
{
    const char *texts = character->texts + 1;
    int pos = 0, start, len, ans;
    int answer = 0x100;

    *keyword_start = 0;
    *keyword_len = 0;

    while (character_question_entry(character, &pos, &start, &len, &ans)) {
        if (len == 0)
            answer = ans;

        if (!strncmp(texts + start, question, len)) {
            answer = ans;
            if (len > 0) {      /* len 0 is the default reply */
                *keyword_start = start;
                *keyword_len = len;
            }
            break;
        }
    }

    return answer;
}
