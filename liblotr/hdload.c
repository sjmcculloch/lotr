/****************************************************************************

    hdload.c
    the HD pack's pictures, read ahead by a thread, for hd.c and hdprops.c


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

#include "lotr.h"
#include "hdload.h"
#include "stb_image.h"
#include <SDL.h>
#include <stdlib.h>
#include <string.h>


#define SLOTS   192             /* pictures asked for or ready, at most */
#define BUDGET  (96 << 20)      /* bytes of pixels kept ready, about */
#define KEEP    40              /* frames a picture is kept unasked */

enum { SLOT_FREE, SLOT_ASKED, SLOT_READING, SLOT_READY };

typedef struct {
    int state;
    int dropped;                /* while being read: not wanted any more */
    char *path;
    HdLoadWork work;
    unsigned char *data;
    int w, h;
    unsigned asked;             /* frame */
    unsigned order;             /* first asked, first read */
} Slot;

/* all under lock, but for a slot's path and work while it is read */
static Slot slots[SLOTS];
static size_t ready_bytes = 0;
static unsigned frame = 0, order = 0;
static int quit = 0;

static SDL_Thread *thread = NULL;
static SDL_mutex *lock = NULL;
static SDL_cond *wake = NULL;   /* the thread: there is work */
static SDL_cond *done = NULL;   /* the game: a picture is ready */
static int no_thread = 0;


static void
slot_free(Slot *s)
{
    if (s->data != NULL) {
        ready_bytes -= (size_t)s->w * s->h * 4;
        stbi_image_free(s->data);
    }
    free(s->path);
    memset(s, 0, sizeof(*s));
}


static unsigned char *
picture_read(const char *path, HdLoadWork work, int *w, int *h)
{
    int n;
    unsigned char *data = stbi_load(path, w, h, &n, 4);

    if (data != NULL && work != NULL)
        work(data, *w, *h);
    return data;
}


static int SDLCALL
reader(void *unused)
{
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    SDL_LockMutex(lock);
    while (!quit) {
        Slot *s = NULL;
        unsigned char *data;
        int i, w = 0, h = 0;

        if (ready_bytes < BUDGET)
            for (i = 0; i < SLOTS; ++i)
                if (slots[i].state == SLOT_ASKED
                    && (s == NULL || (int)(slots[i].order - s->order) < 0))
                    s = &slots[i];
        if (s == NULL) {
            SDL_CondWait(wake, lock);
            continue;
        }
        s->state = SLOT_READING;
        SDL_UnlockMutex(lock);
        data = picture_read(s->path, s->work, &w, &h);
        SDL_LockMutex(lock);
        s->data = data;
        s->w = w;
        s->h = h;
        if (data != NULL)
            ready_bytes += (size_t)w * h * 4;
        s->state = SLOT_READY;
        if (s->dropped)
            slot_free(s);
        SDL_CondBroadcast(done);
    }
    SDL_UnlockMutex(lock);
    return 0;
}


static int
thread_start(void)
{
    if (thread != NULL)
        return 1;
    if (no_thread)
        return 0;
    if (lock == NULL)
        lock = SDL_CreateMutex();
    if (wake == NULL)
        wake = SDL_CreateCond();
    if (done == NULL)
        done = SDL_CreateCond();
    quit = 0;
    if (lock != NULL && wake != NULL && done != NULL)
        thread = SDL_CreateThread(reader, "hd pictures", NULL);
    if (thread == NULL) {
        no_thread = 1;          /* pictures are read when they are drawn */
        return 0;
    }
    return 1;
}


static Slot *
slot_find(const char *path)
{
    int i;

    for (i = 0; i < SLOTS; ++i)
        if (slots[i].state != SLOT_FREE && !slots[i].dropped
            && strcmp(slots[i].path, path) == 0)
            return &slots[i];
    return NULL;
}


void
hdload_frame(void)
{
    int i;

    if (thread == NULL)
        return;
    SDL_LockMutex(lock);
    ++frame;
    for (i = 0; i < SLOTS; ++i)
        if (slots[i].state != SLOT_FREE && frame - slots[i].asked > KEEP) {
            if (slots[i].state == SLOT_READING)
                slots[i].dropped = 1;
            else
                slot_free(&slots[i]);
        }
    SDL_CondSignal(wake);       /* there may be room again */
    SDL_UnlockMutex(lock);
}


void
hdload_ask(const char *path, HdLoadWork work)
{
    Slot *s;
    int i;

    if (!thread_start())
        return;
    SDL_LockMutex(lock);
    if ((s = slot_find(path)) == NULL) {
        for (i = 0; i < SLOTS && slots[i].state != SLOT_FREE; ++i)
            ;
        if (i < SLOTS && (slots[i].path = malloc(strlen(path) + 1))) {
            s = &slots[i];
            strcpy(s->path, path);
            s->work = work;
            s->order = order++;
            s->state = SLOT_ASKED;
            SDL_CondSignal(wake);
        }
    }
    if (s != NULL)
        s->asked = frame;
    SDL_UnlockMutex(lock);
}


unsigned char *
hdload_get(const char *path, HdLoadWork work, int *w, int *h)
{
    unsigned char *data = NULL;
    Slot *s;

    if (thread != NULL) {
        SDL_LockMutex(lock);
        if ((s = slot_find(path)) != NULL) {
            /* the slot stays this picture's: only this thread frees one
               that is not dropped */
            while (s->state == SLOT_READING)
                SDL_CondWait(done, lock);
            if (s->state == SLOT_READY && s->data != NULL
                && s->work == work) {
                data = s->data;
                *w = s->w;
                *h = s->h;
                ready_bytes -= (size_t)s->w * s->h * 4;
                s->data = NULL;
            }
            slot_free(s);
            SDL_CondSignal(wake);
        }
        SDL_UnlockMutex(lock);
    }
    return data != NULL ? data : picture_read(path, work, w, h);
}


void
hdload_flush(void)
{
    int i;

    if (thread == NULL)
        return;
    SDL_LockMutex(lock);
    quit = 1;
    SDL_CondSignal(wake);
    SDL_UnlockMutex(lock);
    SDL_WaitThread(thread, NULL);
    thread = NULL;
    for (i = 0; i < SLOTS; ++i)
        slot_free(&slots[i]);
}
