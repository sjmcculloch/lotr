/****************************************************************************

    topics.c
    topics to click in the question dialog


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    The question dialog can offer the keywords a character answers as
    rows to click. A row sends the character's own stored keyword through
    the same matcher as typing it would, so nothing about the answer
    changes. Keyword tables are full of stems and near repeats
    ("THISTLEWOO", "BLACK RI", "BLACK RIDER") and a keyword can be
    shadowed by an earlier, shorter one; the list shows each answer that
    can really be reached once, under the fullest name the player has
    read.

*****************************************************************************/

#include "lotr.h"
#include "character.h"
#include "journal.h"
#include "topics.h"
#include "utils.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


/*
  the text read so far
*/

static char *corpus = NULL;
static size_t corpus_len = 0, corpus_max = 0;
static int corpus_epoch = -1;           /* journal_epoch() it was built for */
static int corpus_entries = 0;          /* journal entries in it */


void
topics_corpus_reset(void)
{
    corpus_len = 0;
    corpus_entries = 0;
    corpus_epoch = -1;
    if (corpus)
        corpus[0] = 0;
}


static void
topics_corpus_put(char c)
{
    if (corpus_len + 2 > corpus_max) {
        corpus_max = corpus_max ? 2 * corpus_max : 4096;
        corpus = realloc(corpus, corpus_max);
        if (corpus == NULL) {
            fprintf(stderr, "lotr: out of memory for the topics\n");
            exit(1);
        }
    }
    corpus[corpus_len++] = c;
    corpus[corpus_len] = 0;
}


/* upper case words, one blank between them, one at each end */
void
topics_corpus_add(const char *text)
{
    unsigned char c;

    if (text == NULL)
        return;
    if (corpus_len == 0)
        topics_corpus_put(' ');

    for (; *text; ++text) {
        c = (unsigned char)*text;
        if (isalpha(c) || isdigit(c) || c == '\'' || c == '-')
            topics_corpus_put(toupper(c));
        else if (corpus[corpus_len - 1] != ' ')
            topics_corpus_put(' ');
    }
    if (corpus[corpus_len - 1] != ' ')
        topics_corpus_put(' ');
}


void
topics_corpus_sync(char *(*paragraph_text)(int))
{
    const JournalEntry *e;
    char *text;

    if (corpus_epoch != journal_epoch() || corpus_entries > journal_size()) {
        topics_corpus_reset();
        corpus_epoch = journal_epoch();
    }

    for (; corpus_entries < journal_size(); ++corpus_entries) {
        e = journal_entry(corpus_entries);
        if (e->type == JOURNAL_PARAGRAPH) {
            text = paragraph_text ? paragraph_text(e->paragraph) : NULL;
            topics_corpus_add(text);
            free(text);
        } else
            topics_corpus_add(e->text);
    }
}


const char *
topics_corpus(void)
{
    return corpus ? corpus : "";
}


int
topics_find(const char *text, const char *keyword, char *full, int full_size)
{
    const char *p, *best = NULL;
    int klen = strlen(keyword);
    int ext, best_ext = -1;
    int completes;

    if (klen == 0 || text == NULL)
        return 0;
    /* only a keyword ending in a letter can be a cut-off word */
    completes = isalpha((unsigned char)keyword[klen - 1]);

    for (p = strstr(text, keyword); p != NULL; p = strstr(p + 1, keyword)) {
        if (p > text && p[-1] != ' ' && p[-1] != '-')
            continue;           /* not the start of a word */
        ext = 0;
        if (completes)
            while (isalpha((unsigned char)p[klen + ext]))
                ++ext;
        if (klen <= 2 && (ext > 0 || isalnum((unsigned char)p[klen])))
            continue;           /* "WE" is not "WEST" */
        if (best_ext < 0 || ext < best_ext) {
            best = p;
            best_ext = ext;
            if (ext == 0)
                break;
        }
    }

    if (best == NULL)
        return 0;
    if (full)
        snprintf(full, full_size, "%.*s", klen + best_ext, best);
    return 1;
}


/* dst = src, cut to a topic's size */
static void
topics_copy(char *dst, const char *src)
{
    snprintf(dst, TOPIC_LEN, "%.*s", TOPIC_LEN - 1, src);
}


/* asked about a and about b: the same topic (one a stem of the other) */
static int
topics_same(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    size_t n = la < lb ? la : lb;

    if (la == lb)
        return !strcmp(a, b);
    if (n < 3)
        return 0;
    return !strncmp(a, b, n);
}


/* index of a group: keywords that bring the same entry's answer */
typedef struct {
    int send;                   /* entry the matcher answers with */
    int answer;
    char label[TOPIC_LEN];      /* longest keyword of the group */
    int members[TOPICS_MAX];
    int members_num;
    int dropped;
} TopicGroup;


/* was a keyword of the group asked about (of who, or of anyone if who < 0) */
static int
topics_asked(const TopicGroup *g, char keywords[][TOPIC_LEN], int who)
{
    const JournalTopic *t;
    int i, k;

    for (i = 0; i < journal_topics_size(); ++i) {
        t = journal_topic(i);
        if (who >= 0 && t->who != who)
            continue;
        for (k = 0; k < g->members_num; ++k)
            if (topics_same(t->keyword, keywords[g->members[k]]))
                return 1;
    }
    return 0;
}


/* the group NEWS brings */
static int
topics_is_news(const TopicGroup *g, char keywords[][TOPIC_LEN])
{
    return !strcmp(keywords[g->send], "NEWS");
}


int
topics_list(const Character *character, int mode, int label_width,
            Topic *out, int max)
{
    char keywords[TOPICS_MAX][TOPIC_LEN];
    int starts[TOPICS_MAX];
    TopicGroup groups[TOPICS_MAX];
    int order[TOPICS_MAX];
    int n = 0, groups_num = 0, order_num = 0;
    int pos = 0, start, len, ans;
    int i, j, g, pass, mstart, mlen;
    char full[TOPIC_LEN];
    const char *text = topics_corpus();

    /* the reachable entries: up to the default reply */
    while (n < TOPICS_MAX
           && character_question_entry(character, &pos, &start, &len, &ans)
           && len > 0) {
        snprintf(keywords[n], TOPIC_LEN, "%.*s", len,
                 character->texts + 1 + start);
        starts[n] = start;
        ++n;
    }

    /* what each keyword really gets when sent: the first entry it starts
       with (an earlier stem shadows it) */
    for (i = 0; i < n; ++i) {
        ans = character_question_answer(character, keywords[i], &mstart,
                                        &mlen);
        for (j = 0; j < n && starts[j] != mstart; ++j)
            ;
        if (mlen == 0 || j == n)
            continue;           /* cannot happen: it matches itself */

        for (g = 0; g < groups_num && groups[g].send != j; ++g)
            ;
        if (g == groups_num) {
            groups[g].send = j;
            groups[g].answer = ans;
            groups[g].members_num = 0;
            groups[g].dropped = 0;
            topics_copy(groups[g].label, keywords[j]);
            groups_num++;
        }
        groups[g].members[groups[g].members_num++] = i;
        if (strlen(keywords[i]) > strlen(groups[g].label))
            topics_copy(groups[g].label, keywords[i]);
    }

    /* "BLACK RI" and "BLACK RIDER" with the same answer: one row */
    for (i = 0; i < groups_num; ++i)
        for (j = i + 1; j < groups_num; ++j) {
            TopicGroup *a = groups + i, *b = groups + j;
            size_t la, lb;

            if (a->dropped || b->dropped || a->answer != b->answer)
                continue;
            la = strlen(a->label);
            lb = strlen(b->label);
            if (strncmp(a->label, b->label, la < lb ? la : lb))
                continue;
            if (lb > la)
                topics_copy(a->label, b->label);
            for (g = 0; g < b->members_num && a->members_num < TOPICS_MAX;
                 ++g)
                a->members[a->members_num++] = b->members[g];
            b->dropped = 1;
        }

    /* which to show; NEWS, the opener anyone answers, gives nothing away */
    for (i = 0; i < groups_num; ++i) {
        if (groups[i].dropped)
            continue;
        if (mode == TOPICS_SEEN && !topics_is_news(groups + i, keywords)
            && !topics_asked(groups + i, keywords, -1)) {
            for (g = 0; g < groups[i].members_num; ++g)
                if (topics_find(text, keywords[groups[i].members[g]], NULL,
                                0))
                    break;
            if (g == groups[i].members_num)
                continue;       /* never asked, never read */
        }
        order[order_num++] = i;
    }

    /* asked of this character first, then NEWS, then the rest */
    n = 0;
    for (pass = 0; pass < 3; ++pass)
        for (i = 0; i < order_num && n < max; ++i) {
            TopicGroup *t = groups + order[i];
            int asked = topics_asked(t, keywords, character->id);
            int news = topics_is_news(t, keywords);

            if ((pass == 0 && !asked) || (pass == 1 && (asked || !news))
                || (pass == 2 && (asked || news)))
                continue;

            topics_copy(out[n].keyword, keywords[t->send]);
            if (topics_find(text, t->label, full, sizeof(full)))
                snprintf(out[n].label, TOPIC_LEN, "%.*s", label_width, full);
            else
                snprintf(out[n].label, TOPIC_LEN, "%.*s", label_width,
                         t->label);
            out[n].answer = t->answer;
            ++n;
        }

    return n;
}
