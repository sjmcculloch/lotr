/****************************************************************************

    topics.h
    topics to click in the question dialog


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/


#ifndef _TOPICS_H
#define _TOPICS_H

#include "character.h"

#define TOPICS_ALL  0           /* every topic the character answers */
#define TOPICS_SEEN 1           /* only those the player has come across */

#define TOPICS_MAX  24          /* more than any table holds (19) */
#define TOPIC_LEN   24

typedef struct {
    char keyword[TOPIC_LEN];    /* sent as the question: the character's own
                                   keyword, so it always matches */
    char label[TOPIC_LEN];      /* shown: upper case, a cut-off keyword
                                   completed to the word the player read */
    int answer;
} Topic;


/*
  the text the player has read (journal: paragraphs, conversations,
  script messages), kept as upper case words separated by single blanks;
  topics_corpus_sync() brings it up to date with the journal, reading
  paragraph n with paragraph_text(n) (a malloc'ed string or NULL)
*/
extern void topics_corpus_reset(void);
extern void topics_corpus_add(const char *text);
extern void topics_corpus_sync(char *(*paragraph_text)(int));
extern const char *topics_corpus(void);

/*
  does the text (as topics_corpus() keeps it) contain a word sequence
  starting with keyword? Keywords of one or two letters must be whole
  words. If full is not NULL it gets the keyword completed to the end of
  the word read (the shortest such completion; the keyword itself if it
  is read as a whole word)
*/
extern int topics_find(const char *text, const char *keyword, char *full,
                       int full_size);

/*
  the topics to offer for character: reachable keywords in table order
  (up to the default reply), each one the matcher really answers with its
  own entry; a keyword that is a prefix of another with the same answer
  is shown once, as the longer. In TOPICS_SEEN only what was asked of
  anyone before or read, and NEWS always. Order: asked of this character,
  NEWS, the rest.
  Labels are at most label_width characters. Returns how many.
*/
extern int topics_list(const Character *character, int mode,
                       int label_width, Topic *out, int max);

#endif /* _TOPICS_H */
