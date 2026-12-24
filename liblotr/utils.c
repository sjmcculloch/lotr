/****************************************************************************

    utils.c
    various utilities
    (memory management, file manipulation, etc... )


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
#include "utils.h"
#include <string.h>
#include <stdlib.h>
#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>
#include <math.h>
#include <SDL.h>
#ifdef WIN32
#include <direct.h>
#include <windows.h>
#endif

#ifdef WIN32
#define HOME_DIR_STR "<game folder>/saves/"
#else
#define HOME_DIR_STR "$HOME/.lotr/"
#endif

char lotr_filename[1024];


/*
  directory containing the executable, with trailing separator
*/
static const char *
lotr_base_path(void)
{
    static char *base = NULL;

    if (base == NULL) {
        base = SDL_GetBasePath();
        if (base == NULL)
            base = SDL_strdup("./");
    }

    return base;
}


static int
lotr_dir_has_arts(const char *dir)
{
    char test[1100];
    FILE *f;

    snprintf(test, sizeof(test), "%s/arts.dat", dir);
    f = fopen(test, "rb");
    if (f == NULL)
        return 0;
    fclose(f);
    return 1;
}


/*
  allocates memory, exits on error
*/
void *
lotr_malloc(int size)
{
    void *result;
    result = malloc(size);

    if (result == NULL) {
        char message[128];
        snprintf(message, sizeof(message),
                 "lotr: can not allocate %d bytes of memory", size);
        perror(message);
        exit(1);
    }
    memset(result, 0, size);

    return result;

}




/*
  return full path to $HOME/.lotr/<name>
*/

extern char *
lotr_homedir_filename(const char *name)
{
#ifdef WIN32
    /* saves live in a "saves" folder next to the executable */
    char savedir[1024];

    snprintf(savedir, sizeof(savedir), "%ssaves", lotr_base_path());
    _mkdir(savedir);            /* fails harmlessly if it already exists */
    snprintf(lotr_filename, sizeof(lotr_filename), "%s/%s", savedir, name);
    return lotr_filename;
#else
    char cwd[1024];
#if !defined(AMIGA_OS4) && !defined(WIN32)
    char *home = getenv("HOME");

    if (home == NULL) {
        fprintf(stderr,
                "lotr: HOME variable not set (can not find users homedir)\n");
        exit(1);
    }

    snprintf(lotr_filename, sizeof(lotr_filename), "%s/.lotr/", home);
#else
    snprintf(lotr_filename, sizeof(lotr_filename), "saves/");
#endif
    if (getcwd(cwd, 1024) == NULL) {
        perror("cannot get current directory");
        exit(1);
    }
#ifndef WIN32 /* TODO : Do the check */
    if (chdir(lotr_filename)) { /* Somewhat stupid test for dir existence */
        if (mkdir(lotr_filename, S_IRWXU)) {
            perror("cannot create directory " HOME_DIR_STR);
            exit(1);
        }
    }
#endif
    if (chdir(cwd) < 0) {
        perror("cannot change directory");
        exit(1);
    }

#if !defined(AMIGA_OS4) && !defined(WIN32)
    snprintf(lotr_filename, sizeof(lotr_filename), "%s/.lotr/%s", home, name);
#else
    snprintf(lotr_filename, sizeof(lotr_filename), "saves/%s", name);
#endif

    return lotr_filename;
#endif /* WIN32 */
}



/*
  opens a file, exits on error
*/

FILE *
lotr_fopen(const char *path, const char *mode)
{
    FILE *result;

    lotr_homedir_filename(path);

    result = fopen(lotr_filename, mode);

    if (result != NULL)
        return result;

    if (mode[0] == 'w') {
        perror("can not write to directory " HOME_DIR_STR);
        exit(1);
    }

    snprintf(lotr_filename, sizeof(lotr_filename), "%s/%s",
             lotr_data_directory(), path);

    result = fopen(lotr_filename, mode);

    if (result == NULL) {
        char message[2048];
        snprintf(message, sizeof(message), "lotr: can not open file %s", lotr_filename);
        perror(message);
        exit(1);
    }

    return result;
}



/*
   check if file exists
*/

int
lotr_file_exists(const char *path)
{
    FILE *testfile;

    lotr_homedir_filename(path);

    testfile = fopen(lotr_filename, "rb");

    if (testfile != NULL) {
        fclose(testfile);
        return 1;
    }

    snprintf(lotr_filename, sizeof(lotr_filename), "%s/%s",
             lotr_data_directory(), path);

    testfile = fopen(lotr_filename, "rb");
    if (testfile != NULL) {
        fclose(testfile);
        return 1;
    }

    return 0;
}



/*
  adds suffix to a filename
*/

char *
lotr_add_suffix(const char *name, const char *suffix)
{
    int len;
    char *result;

    len = strlen(name) + strlen(suffix) + 2;

    result = lotr_malloc(len);

    snprintf(result, len, "%s.%s", name, suffix);

    return result;

}




/*
  returns file length, -1 if file==NULL
*/

long
lotr_filelen(FILE *file)
{
    long currpos;               /* current position */
    long result;

    if (file == NULL)
        return -1;
    currpos = ftell(file);

    fseek(file, 0, SEEK_END);

    result = ftell(file);

    fseek(file, currpos, SEEK_SET);

    return result;

}


/*
  random number
*/

int
lotr_rnd(int n)
{
    int k;
    k = ((double)n) * rand() / (RAND_MAX + 1.0);
    if (k < 0)
        k = 0;
    ++k;
    if (k > n)
        k = n;
    return k;
}



/*
  add integer property node to a given xml node
*/

void
lotr_save_prop_int(xmlNodePtr node, char *name, int value)
{
    char buf[16];

    snprintf(buf, sizeof(buf), "%d", value);

    xmlNewTextChild(node, NULL, (const xmlChar *)name, (const xmlChar *)buf);
}


/*
  add field property node to a given xml node
*/

void
lotr_save_prop_field(xmlNodePtr node, char *name, Uint8 *value, int len)
{
    int i, d, e;
    char *buf;

    buf = lotr_malloc(2 * len + 1);

    for (i = 0; i < len; ++i) {
        d = value[i];
        e = d / 0x10;
        if (e < 10)
            buf[2 * i] = e + '0';
        else
            buf[2 * i] = e - 10 + 'a';

        e = d % 0x10;
        if (e < 10)
            buf[2 * i + 1] = e + '0';
        else
            buf[2 * i + 1] = e - 10 + 'a';
    }

    buf[2 * len] = 0;

    xmlNewTextChild(node, NULL, (const xmlChar *)name, (const xmlChar *)buf);

    free(buf);

}



/*
  gets node with a given name
 */

xmlNodePtr
lotr_get_subnode(xmlNodePtr node, const xmlChar *name, int force)
{
    xmlNodePtr cur = node->xmlChildrenNode;
    while (cur != NULL) {
        if (!xmlStrcmp(cur->name, name))
            break;
        cur = cur->next;
    }

    if (force && cur == NULL) {
        fprintf(stderr, "lotr: can not get node named %s\n", name);
        exit(1);
    }

    return cur;

}


/*
  copies file src to dst, return 1 on success
*/

static int
lotr_copy_file(const char *src, const char *dst)
{
    FILE *in, *out;
    char buf[8192];
    size_t n;
    int ok = 1;

    in = fopen(src, "rb");
    if (in == NULL)
        return 0;
    out = fopen(dst, "wb");
    if (out == NULL) {
        fclose(in);
        return 0;
    }

    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
        if (fwrite(buf, 1, n, out) != n) {
            ok = 0;
            break;
        }

    if (ferror(in))
        ok = 0;
    fclose(in);
    if (fclose(out) != 0)
        ok = 0;

    return ok;
}


/*
  replaces file path with the freshly written file tmp in one step;
  with backup the old path is first copied to <path>.bak
  return 1 on success, on failure path is left untouched
*/

int
lotr_replace_file(const char *tmp, const char *path, int backup)
{
    char bak[1100];
    FILE *old;

    if (backup && (old = fopen(path, "rb")) != NULL) {
        fclose(old);
        snprintf(bak, sizeof(bak), "%s.bak", path);
        if (!lotr_copy_file(path, bak)) {
            fprintf(stderr, "lotr: can not back up %s to %s\n", path, bak);
            remove(tmp);
            return 0;
        }
    }

#ifdef WIN32
    if (!MoveFileExA(tmp, path,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fprintf(stderr, "lotr: can not replace %s (error %lu)\n", path,
                (unsigned long)GetLastError());
        remove(tmp);
        return 0;
    }
#else
    if (rename(tmp, path) != 0) {
        perror("lotr: can not replace save file");
        remove(tmp);
        return 0;
    }
#endif

    return 1;
}



/*
  settings.txt: player settings as "key = value" lines, '#' starts a comment
  it lives next to the exe on Windows and in ~/.lotr elsewhere
*/

static const char *
lotr_settings_path(void)
{
    static char path[1100];

#ifdef WIN32
    snprintf(path, sizeof(path), "%ssettings.txt", lotr_base_path());
#else
    snprintf(path, sizeof(path), "%s", lotr_homedir_filename("settings.txt"));
#endif
    return path;
}


/*
  if line sets key, return a pointer to its value (whitespace trimmed,
  line is modified), else NULL
*/

static char *
lotr_setting_match(char *line, const char *key)
{
    char *eq, *end, *value;
    size_t keylen = strlen(key);

    while (*line == ' ' || *line == '\t')
        ++line;
    if (*line == '#' || SDL_strncasecmp(line, key, keylen) != 0)
        return NULL;

    eq = line + keylen;
    while (*eq == ' ' || *eq == '\t')
        ++eq;
    if (*eq != '=')
        return NULL;

    value = eq + 1;
    while (*value == ' ' || *value == '\t')
        ++value;
    end = value + strlen(value);
    while (end > value && (end[-1] == '\n' || end[-1] == '\r'
                           || end[-1] == ' ' || end[-1] == '\t'))
        *--end = 0;

    return value;
}


/*
  read setting key into value, return 1 if it is set
*/

int
lotr_setting_get(const char *key, char *value, int size)
{
    FILE *file;
    char line[256];
    char *v;
    int found = 0;
    int start = 1, ends;        /* line is the start, the end of one */

    file = fopen(lotr_settings_path(), "r");
    if (file == NULL)
        return 0;

    while (!found && fgets(line, sizeof(line), file) != NULL) {
        ends = strchr(line, '\n') != NULL;
        if (start && (v = lotr_setting_match(line, key)) != NULL) {
            snprintf(value, size, "%s", v);
            found = 1;
        }
        start = ends;
    }

    fclose(file);
    return found;
}


static int settings_held = 0;

void
lotr_setting_hold(int on)
{
    settings_held = on;
}


/*
  store setting key, keeping every other line of the file as it was
  return 1 on success
*/

int
lotr_setting_set(const char *key, const char *value)
{
    char tmp[1200];
    char line[256];
    char copy[256];
    FILE *in, *out;
    int done = 0;
    int start = 1, ends;        /* line is the start, the end of one */

    if (settings_held)
        return 1;

    snprintf(tmp, sizeof(tmp), "%s.tmp", lotr_settings_path());
    out = fopen(tmp, "w");
    if (out == NULL) {
        fprintf(stderr, "lotr: can not write %s\n", tmp);
        return 0;
    }

    in = fopen(lotr_settings_path(), "r");
    if (in != NULL) {
        while (fgets(line, sizeof(line), in) != NULL) {
            memcpy(copy, line, sizeof(line));
            ends = strchr(line, '\n') != NULL;
            if (!done && start && lotr_setting_match(copy, key) != NULL) {
                fprintf(out, "%s = %s\n", key, value);
                done = 1;
                /* the rest of a very long line goes with it */
                while (!ends && fgets(line, sizeof(line), in) != NULL)
                    ends = strchr(line, '\n') != NULL;
                ends = 1;
            } else {
                fputs(line, out);
            }
            start = ends;
        }
        fclose(in);
        /* an editor may leave the last line without its end */
        if (!start)
            fputc('\n', out);
    }

    if (!done)
        fprintf(out, "%s = %s\n", key, value);

    if (fclose(out) != 0) {
        remove(tmp);
        return 0;
    }

    return lotr_replace_file(tmp, lotr_settings_path(), 0);
}



/*
  the number a node holds
*/

static int
node_int(xmlNodePtr node)
{
    xmlChar *text = xmlNodeGetContent(node);
    int value = text ? atoi((char *)text) : 0;

    xmlFree(text);
    return value;
}


/*
  read integer property from node
*/

int
lotr_load_prop_int(xmlNodePtr node, char *name)
{
    xmlNodePtr cur;
    cur = lotr_get_subnode(node, (const xmlChar *)name, 1);

    return node_int(cur);
}


/*
  read integer property from node, return default if no such node
*/

int
lotr_load_prop_int_default(xmlNodePtr node, char *name, int default_value)
{
    xmlNodePtr cur;
    cur = lotr_get_subnode(node, (const xmlChar *)name, 0);

    if (cur == NULL)
        return default_value;

    return node_int(cur);
}


/*
  read field property node from a given xml node
*/

int
lotr_load_prop_field(xmlNodePtr node, char *name, Uint8 *value, int maxlen)
{
    xmlChar *buf;
    int len;
    int i;
    int d, r;

    xmlNodePtr cur;
    cur = lotr_get_subnode(node, (const xmlChar *)name, 1);

    buf = xmlNodeGetContent(cur);
    len = xmlStrlen(buf) / 2;
    if (len > maxlen)
        len = maxlen;

    for (i = 0; i < len; ++i) {
        r = 0;
        d = buf[2 * i];
        if (d >= '0' && d <= '9')
            r = d - '0';
        if (d >= 'a' && d <= 'f')
            r = d - 'a' + 10;

        r = r * 0x10;

        d = buf[2 * i + 1];
        if (d >= '0' && d <= '9')
            r += d - '0';
        if (d >= 'a' && d <= 'f')
            r += d - 'a' + 10;

        value[i] = r;

    }

    xmlFree(buf);
    return len;
}




/*
  return data directory
*/
char *
lotr_data_directory(void)
{
    /*
       Search order:
         1. $LOTR_DATA
         2. <folder containing the executable>/<DATA_SUBDIR>  (e.g. ./cd)
         3. compiled-in DATA_DIRECTORY
       The first one containing arts.dat wins; otherwise the first one
       that is set (so error messages point somewhere sensible).
     */
    static char dir[1024] = "";

    if (dir[0] == 0) {
        const char *env = getenv("LOTR_DATA");
        char local[1024];

        snprintf(local, sizeof(local), "%s%s", lotr_base_path(), DATA_SUBDIR);

        if (env != NULL && env[0] && lotr_dir_has_arts(env))
            snprintf(dir, sizeof(dir), "%s", env);
        else if (lotr_dir_has_arts(local))
            snprintf(dir, sizeof(dir), "%s", local);
        else if (lotr_dir_has_arts(DATA_DIRECTORY))
            snprintf(dir, sizeof(dir), "%s", DATA_DIRECTORY);
#ifdef WIN32
        else
            snprintf(dir, sizeof(dir), "%s", local);
#else
        else
            snprintf(dir, sizeof(dir), "%s", DATA_DIRECTORY);
#endif
    }

    return dir;
}



/*
  folder of the HD art pack: $LOTR_HD, else "hd" next to the executable
*/
const char *
lotr_hd_directory(void)
{
    static char dir[1024] = "";

    if (dir[0] == 0) {
        const char *env = getenv("LOTR_HD");

        if (env != NULL && env[0])
            snprintf(dir, sizeof(dir), "%s", env);
        else
            snprintf(dir, sizeof(dir), "%shd", lotr_base_path());
    }

    return dir;
}
