/*
  Talking: which keyword of a character a question is taken for, as in the
  original. Needs no game data.
*/

/* lotr.h must be included first */
#include "lotr.h"
#include "character.h"
#include "check.h"

/* keywords as the map scripts store them: letters, 0 and the text's number,
   or (20 letters) the number at once; 0xff ends the list */
static void
keywords(Character *c, const char *bytes, int n)
{
    memset(c, 0, sizeof(*c));
    memset(c->texts, 0xff, sizeof(c->texts));
    memcpy(c->texts + 1, bytes, n);
}

static void
ask(const Character *c, const char *question, int answer, const char *keyword)
{
    char what[100], found[40];
    int start, len, got;

    got = character_question_answer(c, question, &start, &len);
    snprintf(what, sizeof(what), "\"%s\" is answered with", question);
    check(what, got, answer);
    snprintf(found, sizeof(found), "%.*s", len, c->texts + 1 + start);
    snprintf(what, sizeof(what), "\"%s\" is taken for \"%s\"", question,
             keyword);
    check_text(what, found, keyword);
}

int
main(void)
{
    static const char some[] = "RING\0\x05" "RINGWRAITH\0\x06" "OLD FOREST\0\x07"
        "BAGGINS'\0\x08\xff";
    static const char other[] = "NEWS\0\x02" "\0\x09" "RING\0\x05\xff";
    Character c;
    int pos, start, len, answer, n;

    keywords(&c, some, sizeof(some) - 1);
    ask(&c, "RING", 5, "RING");
    ask(&c, "OLD FOREST", 7, "OLD FOREST");
    ask(&c, "OLD", 0x100, "");
    ask(&c, "BAGGINS'", 8, "BAGGINS'");
    ask(&c, "", 0x100, "");
    ask(&c, "GANDALF", 0x100, "");
    /* the first one the question starts with, not the best */
    ask(&c, "RINGWRAITH", 5, "RING");
    ask(&c, "RINGS", 5, "RING");
    ask(&c, "THE RING", 0x100, "");

    /* an empty keyword answers all that comes after it */
    keywords(&c, other, sizeof(other) - 1);
    ask(&c, "NEWS", 2, "NEWS");
    ask(&c, "GANDALF", 9, "");
    ask(&c, "RING", 9, "");

    n = pos = 0;
    while (character_question_entry(&c, &pos, &start, &len, &answer))
        ++n;
    check("keywords in the list", n, 3);

    /* a list that fills everything and never ends */
    memset(&c, 0, sizeof(c));
    memset(c.texts, 'A', sizeof(c.texts));
    n = pos = 0;
    while (character_question_entry(&c, &pos, &start, &len, &answer)
           && n < 1000)
        ++n;
    check("a list without an end ends", n < 1000, 1);
    check("within the character", pos < CHARACTER_TALK_LEN, 1);

    return failed;
}
