/*
  what the tests share: say what was checked, remember what failed
*/
#ifndef _CHECK_H
#define _CHECK_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
check_text(const char *what, const char *got, const char *want)
{
    int same = got != NULL && !strcmp(got, want);

    if (!same)
        failed = 1;
    printf("%-4s %s", same ? "ok" : "FAIL", what);
    if (!same)
        printf(": \"%s\", expected \"%s\"", got ? got : "(none)", want);
    printf("\n");
}


/* a home folder of the test's own, so that nobody's saves and settings are
   touched; call it before anything else */
static char check_home[200];

static void
check_make_home(void)
{
    snprintf(check_home, sizeof(check_home), "%s/lotr-test-XXXXXX",
             getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    if (mkdtemp(check_home) == NULL || setenv("HOME", check_home, 1) != 0) {
        perror("no folder to test in");
        exit(99);
    }
}


/* the test's file name in ~/.lotr */
static const char *
check_path(const char *name)
{
    static char path[300];

    snprintf(path, sizeof(path), "%s/.lotr/%s", check_home, name);
    return path;
}


static void
check_write(const char *name, const char *text)
{
    FILE *f = fopen(check_path(name), "wb");

    if (f == NULL || fputs(text, f) < 0 || fclose(f) != 0) {
        perror(check_path(name));
        exit(99);
    }
}


static const char *
check_read(const char *name)
{
    static char text[20000];
    FILE *f = fopen(check_path(name), "rb");
    size_t n;

    if (f == NULL)
        return NULL;
    n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = 0;
    fclose(f);
    return text;
}


/* the end of main(); files are those to take away */
static int
check_end(const char *const *files)
{
    for (; *files; ++files)
        unlink(check_path(*files));
    rmdir(check_path(""));
    rmdir(check_home);
    return failed;
}

#endif
