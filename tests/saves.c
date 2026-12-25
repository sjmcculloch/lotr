/*
  Saved games: people and the journal come back as they were, and a file
  that is not a whole saved game is refused. Needs no game data, so there
  is no map in it.
*/

/* lotr.h must be included first */
#include "lotr.h"
#include "character.h"
#include "game.h"
#include "deeds.h"
#include "journal.h"
#include "utils.h"
#include "check.h"

extern Character *lotr_characters[CHARACTERS_NUM];

static Character *
person(int id, const char *name)
{
    Character *c = calloc(1, sizeof(Character));

    c->id = c->type_id = id;
    strcpy(c->name, name);
    strcpy(c->original_name, name);
    c->shape_id = c->horse_shape_id = 0xff;
    return lotr_characters[id] = c;
}

/* node written to a file and read again, as a save is */
static xmlDocPtr
through_a_file(xmlDocPtr doc)
{
    xmlDocPtr again;

    if (xmlSaveFormatFileEnc(check_path("test.xml"), doc, "ascii", 1) < 0)
        exit(99);
    xmlFreeDoc(doc);
    again = xmlParseFile(check_path("test.xml"));
    if (again == NULL)
        exit(99);
    return again;
}

static xmlDocPtr
new_doc(void)
{
    xmlDocPtr doc = xmlNewDoc((const xmlChar *)"1.0");

    xmlDocSetRootElement(doc, xmlNewNode(NULL, (const xmlChar *)"test"));
    return doc;
}

static void
check_people(void)
{
    Character *c = person(160, "Frodo"), *s = person(164, "Strider"), was;
    xmlDocPtr doc = new_doc();
    int i, same = 1;

    c->x = 1300;
    c->y = 4000;
    c->map = 12;
    c->direction = CHARACTER_LEFT;
    c->action = CHARACTER_UP;
    c->state = 3;
    c->shape_id = 0;
    c->portrait = 45;
    c->silver = 300;
    c->dex = 70;
    c->end = 15;
    c->life = -1;
    c->str = 40;
    c->luck = 100;
    c->will = 33;
    c->actived = 1;
    c->last_eat = -0x1000;
    c->last_drink = 0x1234;
    c->willing_join = 1;
    c->ring_mode = 2;
    for (i = 0; i < 10; ++i) {
        c->items[i] = 0xf0 + i;
        c->item_used[i] = i % 3;
    }
    c->items_num = 10;
    c->skills[0] = 0x41;
    c->skills_num = 1;
    c->spells[0] = 1;
    c->spells[1] = 0xab;
    c->spells_num = 2;
    for (i = 0; i < CHARACTER_TALK_LEN; ++i)
        c->texts[i] = (char)(i * 7 + 200);
    strcpy(s->name, "Aragorn");
    was = *c;

    characters_save(xmlDocGetRootElement(doc));
    doc = through_a_file(doc);

    memset(c->texts, 0, sizeof(c->texts));
    memset(c->items, 0, sizeof(c->items));
    memset(c->item_used, 0, sizeof(c->item_used));
    memset(c->skills, 0, sizeof(c->skills));
    memset(c->spells, 0, sizeof(c->spells));
    c->x = c->y = c->map = c->direction = c->action = c->state = -5;
    c->shape_id = c->portrait = c->silver = c->dex = c->end = c->life = -5;
    c->str = c->luck = c->will = c->actived = c->last_eat = -5;
    c->last_drink = -5;
    c->willing_join = c->ring_mode = -5;
    c->items_num = c->skills_num = c->spells_num = 0;
    strcpy(s->name, "Strider");

    characters_load(xmlDocGetRootElement(doc));
    xmlFreeDoc(doc);

#define SAME(field) check("Frodo's " #field, c->field, was.field)
    SAME(x);
    SAME(y);
    SAME(map);
    SAME(direction);
    SAME(action);
    SAME(state);
    SAME(shape_id);
    SAME(horse_shape_id);
    SAME(portrait);
    SAME(silver);
    SAME(dex);
    SAME(end);
    SAME(life);
    SAME(str);
    SAME(luck);
    SAME(will);
    SAME(actived);
    SAME(last_eat);
    SAME(last_drink);
    SAME(willing_join);
    SAME(ring_mode);
    SAME(items_num);
    SAME(skills_num);
    SAME(spells_num);
    SAME(skills[0]);
    SAME(spells[0]);
    SAME(spells[1]);
    for (i = 0; i < 10; ++i)
        same &= c->items[i] == was.items[i]
            && c->item_used[i] == was.item_used[i];
    check("Frodo's things", same, 1);
    check("what he was told", !memcmp(c->texts, was.texts,
                                      CHARACTER_TALK_LEN), 1);
    check_text("Frodo's name", c->name, "Frodo");
    check_text("Strider is still Aragorn", s->name, "Aragorn");
}

/* ponies carry thirty things, all others ten */
static void
check_pony(void)
{
    Character *pony = person(0x0d, "Pony"), *frodo = character_get(160);
    xmlDocPtr doc = new_doc();
    int i, same = 1;

    pony->items_num = frodo->items_num = 0;
    for (i = 0; i < 40; ++i) {
        character_add_item(pony, 0x60 + i % 30);
        character_add_item(frodo, 0x60);
    }
    check("a pony's things", pony->items_num, 30);
    check("a hobbit's things", frodo->items_num, 10);
    pony->item_used[29] = 1;
    characters_save(xmlDocGetRootElement(doc));
    doc = through_a_file(doc);
    pony->items_num = frodo->items_num = 0;
    memset(pony->items, 0, sizeof(pony->items));
    memset(pony->item_used, 0, sizeof(pony->item_used));
    characters_load(xmlDocGetRootElement(doc));
    xmlFreeDoc(doc);
    check("saved, a pony's", pony->items_num, 30);
    check("saved, a hobbit's", frodo->items_num, 10);
    for (i = 0; i < 30; ++i)
        same &= pony->items[i] == 0x60 + i
            && pony->item_used[i] == (i == 29);
    check("all thirty as they were", same, 1);
    check("room made", character_make_room(pony), 0x60 + 28);
    check("no need for it", character_make_room(pony), -1);
}

static void
check_journal(void)
{
    static const char odd[] =
        "\"Beware <the> Old Forest & its trees,\" he says, 'and do not sleep'.";
    xmlDocPtr doc = new_doc();
    xmlNodePtr journal, topics;
    const JournalEntry *e;

    journal_clear();
    journal_add_talk("Gandalf", "RING", odd);
    journal_add_talk("Gandalf", NULL, "Good morning!");
    journal_add_talk("Gandalf", "RINGS", odd);      /* told before */
    journal_add_topic(165, "RING");
    journal_add_topic(165, "RING");
    journal_add_topic(-1, "BAG END");
    check("entries, no repeats", journal_size(), 2);
    check("topics, no repeats", journal_topics_size(), 2);

    journal = xmlNewChild(xmlDocGetRootElement(doc), NULL,
                          (const xmlChar *)"journal", NULL);
    topics = xmlNewChild(xmlDocGetRootElement(doc), NULL,
                         (const xmlChar *)"topics", NULL);
    journal_save(journal);
    journal_topics_save(topics);
    doc = through_a_file(doc);
    journal_clear();
    check("a new game has none", journal_size(), 0);

    journal_load(lotr_get_subnode(xmlDocGetRootElement(doc),
                                  (const xmlChar *)"journal", 0));
    journal_topics_load(lotr_get_subnode(xmlDocGetRootElement(doc),
                                         (const xmlChar *)"topics", 0));
    xmlFreeDoc(doc);

    check("entries loaded", journal_size(), 2);
    if (journal_size() == 2) {
        e = journal_entry(0);
        check("a talk", e->type, JOURNAL_TALK);
        check_text("who", e->speaker, "Gandalf");
        check_text("about", e->topic, "RING");
        check_text("the words", e->text, odd);
        check_text("a greeting has no topic", journal_entry(1)->topic, "");
    }
    check("topics loaded", journal_topics_size(), 2);
    if (journal_topics_size() == 2) {
        check("asked whom", journal_topic(0)->who, 165);
        check_text("about", journal_topic(0)->keyword, "RING");
        check_text("of nobody known", journal_topic(1)->keyword, "BAG END");
    }
}

/* deeds: done once, kept in the save, worked out for saves without them */
static void
check_deeds(void)
{
    xmlDocPtr doc = new_doc();
    xmlNodePtr node;
    int i, deed, map, spot, address, sum = 0, fits = 1, sure = 1;

    for (i = 0; i < deeds_size(); ++i) {
        fits &= strlen(deed_name(i)) <= 30 && deed_points(i) > 0
            && deed_area(i) >= 0 && deed_area(i) < DEED_AREAS;
        sum += deed_points(i);
    }
    check("names fit, all have points and an area", fits, 1);
    check("the total", deeds_total(-1), sum);
    for (sum = i = 0; i < DEED_AREAS; ++i)
        sum += deeds_total(i);
    check("the areas' totals", sum, deeds_total(-1));

    deeds_clear();
    journal_clear();
    deeds_shown = 1;
    check("nothing yet", deeds_score(-1), 0);
    deeds_step(0, &deed, &map, &spot, &address);
    deeds_command(map, spot, address + 1);
    deeds_command(map, spot + 1, address);
    check("another step is not it", deeds_score(-1), 0);
    deeds_command(map, spot, address);
    deeds_command(map, spot, address);
    check("done, once", deeds_score(-1), deed_points(deed));
    check("a line in the journal", journal_size(), 1);
    check("told", deeds_next_notice(), deed);
    check("told once", deeds_next_notice(), -1);

    for (i = 0; deeds_step(i, &deed, &map, &spot, &address); ++i) {
        deeds_command(map, spot, address);
        sure &= deed_done(deed);
    }
    check("each step does its deed", sure, 1);
    check("all can be done", deeds_score(-1), deeds_total(-1));

    deeds_clear();
    deeds_command(map, spot, address);
    node = xmlNewChild(xmlDocGetRootElement(doc), NULL,
                       (const xmlChar *)"deeds", NULL);
    deeds_save(node);
    doc = through_a_file(doc);
    deeds_clear();
    deeds_load(lotr_get_subnode(xmlDocGetRootElement(doc),
                                (const xmlChar *)"deeds", 0));
    xmlFreeDoc(doc);
    for (sum = i = 0; i < deeds_size(); ++i)
        sum += deed_done(i);
    check("the last one, from the save", deed_done(deeds_size() - 1), 1);
    check("and no other", sum, 1);
    check("no news of it again", deeds_next_notice(), -1);

    journal_clear();
    deeds_load(NULL);
    check("a save without deeds or flags", deeds_score(-1), 0);
    journal_add_paragraph(125);
    deeds_load(NULL);
    check("one the journal tells of", deeds_score(-1) > 0, 1);
    deeds_clear();
    journal_clear();
    deeds_shown = 0;
}

#define WHO \
    "<character><id>160</id><name>Frodo</name><x>8</x><y>8</y>" \
    "<map>0</map><dir>0</dir><action>0</action><state>0</state>" \
    "<shape>0</shape><horse_shape>255</horse_shape><portrait>1</portrait>" \
    "<silver>0</silver><dex>9</dex><end>9</end><life>9</life><str>9</str>" \
    "<luck>9</luck><will>9</will><actived>1</actived><last_eat>0</last_eat>" \
    "<willing_join>0</willing_join><ring_mode>1</ring_mode>" \
    "<texts>00</texts><items>94</items><item_used>00</item_used>" \
    "<skills></skills><spells></spells></character>"

/* the least that is a whole save: two people, a map and a party */
static const char whole[] =
    "<lotr_savegame><vol>1</vol>"
    "<characters>" WHO "</characters>"
    "<map_saves><map><map_num>0</map_num><map_data>00</map_data></map>"
    "</map_saves><game_map_id>0</game_map_id>"
    "<map><frame>0</frame><mode>0</mode><mode_param>0</mode_param>"
    "<light_mode>0</light_mode></map>"
    "<party><silver>5</silver><moving>1</moving><follow>1</follow>"
    "<party>a0a4</party><leader>160</leader></party></lotr_savegame>";

/* the save with from replaced by to: 1 good, -1 refused */
static void
check_save(const char *what, const char *from, const char *to, int want)
{
    char text[4000];
    const char *at = strstr(whole, from);
    int map = -1, leader = -1;
    time_t when;

    if (at == NULL)
        exit(99);
    snprintf(text, sizeof(text), "%.*s%s%s", (int)(at - whole), whole, to,
             at + strlen(from));
    check_write("savegame.3", text);
    check(what, game_save_info(3, &map, &leader, &when), want);
    if (want == 1)
        check("its leader", leader, 160);
}

/* the places of nameless ones gone for good (the ghost of Brandy Hall) */
static void
check_places(void)
{
    xmlNodePtr root = xmlNewNode(NULL, (const xmlChar *)"lotr_savegame");
    xmlNodePtr old = xmlNewNode(NULL, (const xmlChar *)"lotr_savegame");
    Uint8 gone[CHARACTER_PLACES_SIZE];
    int i, bits = 0;

    character_places_reset();
    character_place_gone(0x93, 0, 0x0b54, 0x0a48);
    character_place_gone(0x93, 0, 1, 1);        /* nobody's */
    character_places_save(root);
    character_places_reset();
    character_places_load(root);
    xmlFreeNode(root);
    root = xmlNewNode(NULL, (const xmlChar *)"lotr_savegame");
    character_places_save(root);
    check("places read", lotr_load_prop_field(root, "places_gone", gone,
                                              sizeof(gone)), sizeof(gone));
    for (i = 0; i < 8 * (int) sizeof(gone); ++i)
        bits += (gone[i / 8] >> (i % 8)) & 1;
    check("one place gone", bits, 1);
    character_places_load(old);         /* a save of before: none */
    xmlFreeNode(root);
    root = xmlNewNode(NULL, (const xmlChar *)"lotr_savegame");
    character_places_save(root);
    lotr_load_prop_field(root, "places_gone", gone, sizeof(gone));
    for (bits = i = 0; i < (int) sizeof(gone); ++i)
        bits += gone[i];
    check("none gone in an older save", bits, 0);
    character_places_reset();
    character_deleted(0x82, 1);         /* the star door */
    character_deleted(0x82, 9);         /* there is none there */
    xmlFreeNode(root);
    root = xmlNewNode(NULL, (const xmlChar *)"lotr_savegame");
    character_places_save(root);
    lotr_load_prop_field(root, "places_gone", gone, sizeof(gone));
    for (bits = i = 0; i < 8 * (int) sizeof(gone); ++i)
        bits += (gone[i / 8] >> (i % 8)) & 1;
    check("the door is gone", bits, 1);
    character_places_reset();
    check("ghosts are a kind", character_is_kind(0x93), 1);
    check("Frodo is not", character_is_kind(0xa0), 0);
    xmlFreeNode(root);
    xmlFreeNode(old);
}


int
main(void)
{
    static const char *const files[] = { "test.xml", "savegame.3", NULL };
    char *half;
    int map, leader;
    time_t when;

    check_make_home();
    lotr_homedir_filename("");          /* makes the folder */

    check("no save, no complaint",
          game_save_info(3, &map, &leader, &when), 0);
    check_people();
    check_pony();
    check_journal();
    check_deeds();
    check_places();

    check_save("a whole save", "<vol>1", "<vol>1", 1);
    check_save("of the other volume", "<vol>1", "<vol>2", -1);
    check_save("somebody unknown in the party", "a0a4", "a0a5", -1);
    check_save("an unknown leader", "<leader>160", "<leader>161", -1);
    check_save("a map there is not", "<game_map_id>0", "<game_map_id>99", -1);
    check_save("no silver", "<silver>5</silver>", "", -1);
    check_save("no characters", WHO, "", -1);
    check_save("somebody without life", "<life>9</life>", "", -1);
    check_save("somebody without spells", "<spells></spells>", "", -1);
    check_save("a map number too high", "<map_num>0", "<map_num>8", -1);
    check_save("no light", "<light_mode>0</light_mode>", "", -1);
    check_save("something else", "lotr_savegame>", "html>", -1);

    half = strdup(whole);
    half[strlen(half) / 2] = 0;
    check_write("savegame.3", half);
    check("half a save", game_save_info(3, &map, &leader, &when), -1);
    free(half);
    check_write("savegame.3", "");
    check("an empty file", game_save_info(3, &map, &leader, &when), -1);

    return check_end(files);
}
