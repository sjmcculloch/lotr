/****************************************************************************

    hdprops.c
    HD props: pre-rendered scenery sprites (trees, hedges, hobbit holes)
    stood on the map and sorted with the characters, for hd.c


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/*
  The original draws all scenery flat into the tiles and every character
  over it. With a props list for a map, HD stands sprites on the ground
  (rendered offline in the same oblique view as the character sprites)
  and draws them in the shape pass, each one before the first character
  standing in front of it, so a hobbit north of a tree is partly hidden
  by it and one south of it is drawn over it. Presentation only: where
  the party can walk is the engine's, as always.

  hd/props/<map>/props.txt, one entry per line, '#' starts a comment:

    image <name> <file> <ax> <ay> <ppg> [sort <dx> <dy> [<dx> <dy> ...]]
        a sprite: <file> a PNG in the same folder (plain name, ".png");
        <ax>, <ay> the pixel of the image on the ground point (anchor);
        <ppg> image pixels per game pixel (8: eight times the original);
        sort: the sort line, points in game pixels from the anchor (at
        scale 1), at most 16; default the anchor alone (a level line)
    prop <name> <x> <y> [scale <s>] [sorty <dy>]
        a placement of image <name>, its anchor on map pixel <x>, <y>
        (decimals allowed); scale: drawn <s> times its size (default 1);
        sorty: its sort line moved <dy> game pixels down

  Order: a character's feet are 12 px left of and 4 px above the point
  character_draw() was given (the 24x24 frames' feet; party members and
  everyone else alike). A character is in front of a prop if its feet
  are at or below the prop's sort line at the feet's x (the line's ends
  continue level). The prop is drawn just before the first character (in
  the original's own order, which is never changed) in front of it, or
  after all of them; props due at the same place go north to south. A
  wide prop (a hobbit hole's hill) wants a sort line along its front.

  Map-cell art painted with the objects the props replace can have a
  clean twin, hd/maps/<map>/<cx>_<cy>_<large>_clean.png, used instead
  while the map's props are shown (hd.c). Shadows of props belong in
  that clean art (they then fall under the characters too).

  Image sizes come from sizes.txt beside the list ("<file> <width>
  <height>" lines, made by tools/hdpack/prop_sizes.py): opening thousands of
  files takes seconds on Windows. An image not in it has its PNG header read
  when the list is read, and one whose size is not what it says gets its real
  size when it is loaded. Pixels are read when nearly in view; textures are kept for the current map only, at
  most PROPS_BUDGET bytes of them (the least recently drawn go first). A
  sprite at least twice as fine as the screen needs is halved on load
  (alpha-weighted), and transparent pixels take their neighbours'
  colour, so linear scaling has no dark fringes. Bad lines and files are
  reported once and skipped.

  A prop drawn over a party member fades (to FADE_ALPHA, over FADE_MS,
  back as it stops) so the party is never lost behind a tree: over means
  drawn after the character's shape and covering at least FADE_COVER of
  its pixels (the original shape's pixels against the prop's opaque
  pixels, one per game pixel), where the character is at that present.
*/

#include "lotr.h"
#include "hdprops.h"
#include "hdload.h"
#include "map.h"
#include "utils.h"
#include "hd3d.h"
#include "stb_image.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define PROPS_MAP_IDS   64      /* as hd.c's HD_MAP_IDS */
#define PROPS_SORT      16      /* sort line points, at most */
#define PROPS_NAME      64
#define PROPS_ERRORS    10      /* messages per file, then a summary */
#define PROPS_MAX       65536   /* placements per map */
#define FOOT_DX         12      /* feet from the character_draw() point */
#define FOOT_DY         4
#define WALK_CELLS      1024    /* a map is so many 8x8 cells wide, high */
#define PROPS_AHEAD     128     /* map pixels beyond the window read ahead */
#define PROPS_BUDGET    (256 << 20)  /* texture bytes kept, at most */
#define FADE_ALPHA      0.4f    /* a prop over a party member, faded */
#define FADE_MS         150.0f  /* time to fade (and to come back) */
#define FADE_COVER      0.4f    /* of the character's pixels covered */

typedef struct
{
    char name[PROPS_NAME];
    char file[PROPS_NAME];
    float ax, ay, ppg;
    int w, h;                   /* image size, from its header */
    int nsort;
    float sort[2 * PROPS_SORT]; /* x, y pairs, game px from the anchor,
                                   x ascending */
    int failed;                 /* could not be loaded: never again */
    int level;                  /* halvings of the texture */
    SDL_Texture *texture;
    size_t bytes;               /* the texture's pixels */
    Uint32 used;                /* frame it was last drawn in */
    Uint8 *mask;                /* opaque, one per game pixel at scale 1 */
    int mw, mh;
} PropImage;

typedef struct
{
    int image;
    float x, y, scale, sorty;
    float x0, y0, x1, y1;       /* box on the map, map pixels */
} Prop;

typedef struct
{
    int nimages, nprops;
    PropImage *images;
    Prop *props;
    float *fade;                /* per prop: 0 clear .. 1 faded */
    int *fading;                /* props with fade > 0 */
    int nfading;
    Uint8 *walk;                /* a bit per cell: ground under a crown */
    Uint8 *stop;                /* the same: ground under furniture */
} PropMap;

/* a prop in the frame being drawn */
typedef struct
{
    int prop;
    int slot;                   /* draw-list item it goes before */
    int over;                   /* covers a party member */
    Uint8 alpha;
    SDL_FRect dst;
} Visible;

static int enabled = 1;
static Uint8 indexed[PROPS_MAP_IDS];
static PropMap *maps[PROPS_MAP_IDS];   /* NULL: none or unusable */
static int textures_map = -1;          /* map whose textures are loaded */
static size_t texture_bytes = 0;
static Uint32 frame_clock = 0;
static double fade_time = -1;          /* clock at the last frame, ms */

/* the frame */
static SDL_Renderer *f_renderer;
static int f_map = -1;
static Visible *visible = NULL;
static int nvisible = 0, visible_size = 0;
static int next_visible = 0;
static int f_k = 1;
static Uint8 f_mod = 255;
static int drawn = 0;
/* character shapes: draw-list index, feet x, y (map pixels * 256) */
static int *feet = NULL;
static int feet_size = 0;


void
hdprops_set_enabled(int on)
{
    enabled = on != 0;
}


int
hdprops_enabled(void)
{
    return enabled;
}


/*
  the list
*/

/* next whitespace-separated token of *p, NUL-terminated in place */
static char *
props_token(char **p)
{
    char *s = *p, *t;

    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
        ++s;
    if (*s == 0 || *s == '#') {
        *p = s;
        return NULL;
    }
    t = s;
    while (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n'
           && *s != '#')
        ++s;
    if (*s == '#')
        *s = 0;                 /* "a#b": the comment starts at '#' */
    else if (*s)
        *s++ = 0;
    *p = s;
    return t;
}


/* a finite number with nothing after it */
static int
props_number(const char *s, float *v)
{
    char *end;
    double d;

    if (s == NULL)
        return 0;
    d = strtod(s, &end);
    if (end == s || *end != 0 || !(d > -1e6 && d < 1e6))
        return 0;
    *v = (float)d;
    return 1;
}


/* letters, digits, '_', '-', '.'; not empty, fits, not "." or ".." */
static int
props_name_ok(const char *s)
{
    size_t i, n = strlen(s);

    if (n == 0 || n >= PROPS_NAME || !strcmp(s, ".") || !strcmp(s, ".."))
        return 0;
    for (i = 0; i < n; ++i)
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z')
              || (s[i] >= '0' && s[i] <= '9') || s[i] == '_'
              || s[i] == '-' || s[i] == '.'))
            return 0;
    return 1;
}


/*
  names found quickly: while a list is read
*/
typedef struct
{
    char name[PROPS_NAME];
    int a, b;                   /* an image's number; or a width, height */
} Named;

typedef struct
{
    Named *item;
    int n, size;
    int *slot;                  /* 2 * size of them: item + 1, 0 free */
} Names;

static Names image_names, sizes;

static unsigned
names_hash(const char *s)
{
    unsigned h = 2166136261u;

    while (*s)
        h = (h ^ (Uint8)*s++) * 16777619u;
    return h;
}


static const Named *
names_find(const Names *t, const char *name)
{
    unsigned i;

    if (t->size == 0)
        return NULL;
    for (i = names_hash(name) % (2 * t->size); t->slot[i];
         i = (i + 1) % (2 * t->size))
        if (!strcmp(t->item[t->slot[i] - 1].name, name))
            return &t->item[t->slot[i] - 1];
    return NULL;
}


static void
names_place(Names *t, int k)
{
    unsigned i = names_hash(t->item[k].name) % (2 * t->size);

    while (t->slot[i])
        i = (i + 1) % (2 * t->size);
    t->slot[i] = k + 1;
}


static int
names_add(Names *t, const char *name, int a, int b)
{
    int k;

    if (t->n == t->size) {
        int size = t->size ? 2 * t->size : 1024;
        Named *item = realloc(t->item, size * sizeof(Named));
        int *slot;

        if (item == NULL)
            return 0;
        t->item = item;
        if ((slot = calloc(2 * size, sizeof(int))) == NULL)
            return 0;
        free(t->slot);
        t->slot = slot;
        t->size = size;
        for (k = 0; k < t->n; ++k)
            names_place(t, k);
    }
    snprintf(t->item[t->n].name, PROPS_NAME, "%s", name);
    t->item[t->n].a = a;
    t->item[t->n].b = b;
    names_place(t, t->n++);
    return 1;
}


static void
names_free(Names *t)
{
    free(t->item);
    free(t->slot);
    memset(t, 0, sizeof(*t));
}


/* sizes.txt, if there is one */
static void
props_read_sizes(const char *dir)
{
    char path[1200], buf[256], name[PROPS_NAME];
    FILE *f;
    int w, h;

    snprintf(path, sizeof(path), "%s/sizes.txt", dir);
    if ((f = fopen(path, "rb")) == NULL)
        return;
    while (fgets(buf, sizeof(buf), f) != NULL)
        if (sscanf(buf, "%63s %d %d", name, &w, &h) == 3 && w > 0 && h > 0
            && w <= 4096 && h <= 4096 && names_find(&sizes, name) == NULL)
            names_add(&sizes, name, w, h);
    fclose(f);
}


/* the number of image name, -1 if there is none */
static int
props_find_image(const char *name)
{
    const Named *k = names_find(&image_names, name);

    return k ? k->a : -1;
}


static void
props_error(const char *path, int line, const char *what, int *errors)
{
    if (++*errors <= PROPS_ERRORS)
        fprintf(stderr, "lotr: hd: %s:%d: %s, line skipped\n", path, line,
                what);
}


/* "image ..." */
static void
props_parse_image(PropMap *pm, char **p, const char *dir, const char *path,
                  int line, int *errors)
{
    PropImage im;
    char *name = props_token(p), *file = props_token(p), *t;
    char full[1400];
    const Named *size;
    int n, i, j;

    memset(&im, 0, sizeof(im));
    if (name == NULL || file == NULL || !props_name_ok(name)
        || !props_name_ok(file)
        || strlen(file) < 5 || strcmp(file + strlen(file) - 4, ".png")) {
        props_error(path, line, "bad image name or file", errors);
        return;
    }
    if (props_find_image(name) >= 0) {
        props_error(path, line, "image named twice", errors);
        return;
    }
    if (!props_number(props_token(p), &im.ax)
        || !props_number(props_token(p), &im.ay)
        || !props_number(props_token(p), &im.ppg) || im.ppg < 0.25f
        || im.ppg > 64) {
        props_error(path, line, "bad anchor or pixels per game pixel",
                    errors);
        return;
    }
    if ((t = props_token(p)) != NULL) {
        if (strcmp(t, "sort")) {
            props_error(path, line, "unknown word", errors);
            return;
        }
        while ((t = props_token(p)) != NULL) {
            if (im.nsort == PROPS_SORT
                || !props_number(t, &im.sort[2 * im.nsort])
                || !props_number(props_token(p), &im.sort[2 * im.nsort + 1])) {
                props_error(path, line, "bad sort line", errors);
                return;
            }
            ++im.nsort;
        }
        if (im.nsort == 0) {
            props_error(path, line, "empty sort line", errors);
            return;
        }
        /* x ascending */
        for (i = 1; i < im.nsort; ++i)
            for (j = i; j > 0 && im.sort[2 * j] < im.sort[2 * j - 2]; --j) {
                float x = im.sort[2 * j], y = im.sort[2 * j + 1];
                im.sort[2 * j] = im.sort[2 * j - 2];
                im.sort[2 * j + 1] = im.sort[2 * j - 1];
                im.sort[2 * j - 2] = x;
                im.sort[2 * j - 1] = y;
            }
    } else {
        im.nsort = 1;           /* level through the anchor */
    }

    snprintf(full, sizeof(full), "%s/%s", dir, file);
    if ((size = names_find(&sizes, file)) != NULL) {
        im.w = size->a;
        im.h = size->b;
    } else if (!stbi_info(full, &im.w, &im.h, &n) || im.w <= 0
               || im.h <= 0) {
        if (++*errors <= PROPS_ERRORS)
            fprintf(stderr, "lotr: hd: %s:%d: cannot read %s: %s\n", path,
                    line, full, stbi_failure_reason());
        return;
    }
    snprintf(im.name, sizeof(im.name), "%s", name);
    snprintf(im.file, sizeof(im.file), "%s", file);
    im.level = -1;

    if (pm->nimages % 16 == 0) {
        PropImage *a = realloc(pm->images,
                               (pm->nimages + 16) * sizeof(PropImage));
        if (a == NULL)
            return;
        pm->images = a;
    }
    if (!names_add(&image_names, im.name, pm->nimages, 0))
        return;
    pm->images[pm->nimages++] = im;
}


/* where on the map it is drawn */
static void
props_box(Prop *pr, const PropImage *im)
{
    pr->x0 = pr->x - im->ax * pr->scale / im->ppg;
    pr->y0 = pr->y - im->ay * pr->scale / im->ppg;
    pr->x1 = pr->x0 + im->w * pr->scale / im->ppg;
    pr->y1 = pr->y0 + im->h * pr->scale / im->ppg;
}


/* "prop ..." */
static void
props_parse_prop(PropMap *pm, char **p, const char *path, int line,
                 int *errors)
{
    Prop pr;
    char *t;

    memset(&pr, 0, sizeof(pr));
    pr.scale = 1;
    if ((t = props_token(p)) == NULL
        || (pr.image = props_find_image(t)) < 0) {
        props_error(path, line, "no such image (images go first)", errors);
        return;
    }
    if (!props_number(props_token(p), &pr.x)
        || !props_number(props_token(p), &pr.y)) {
        props_error(path, line, "bad position", errors);
        return;
    }
    while ((t = props_token(p)) != NULL) {
        if (!strcmp(t, "scale")) {
            if (!props_number(props_token(p), &pr.scale) || pr.scale < 0.05f
                || pr.scale > 20) {
                props_error(path, line, "bad scale", errors);
                return;
            }
        } else if (!strcmp(t, "sorty")) {
            if (!props_number(props_token(p), &pr.sorty)) {
                props_error(path, line, "bad sorty", errors);
                return;
            }
        } else {
            props_error(path, line, "unknown word", errors);
            return;
        }
    }
    if (pm->nprops == PROPS_MAX) {
        props_error(path, line, "too many props", errors);
        return;
    }
    props_box(&pr, &pm->images[pr.image]);

    if (pm->nprops % 256 == 0) {
        Prop *a = realloc(pm->props, (pm->nprops + 256) * sizeof(Prop));
        if (a == NULL)
            return;
        pm->props = a;
    }
    pm->props[pm->nprops++] = pr;
}


static void
props_free_map(PropMap *pm)
{
    int i;

    if (pm == NULL)
        return;
    for (i = 0; i < pm->nimages; ++i) {
        if (pm->images[i].texture)
            SDL_DestroyTexture(pm->images[i].texture);
        free(pm->images[i].mask);
    }
    free(pm->images);
    free(pm->props);
    free(pm->fade);
    free(pm->fading);
    free(pm->walk);
    free(pm->stop);
    free(pm);
}


/* read hd/props/<map>/walk.txt ("free <x> <y> <width>", cells): the
   ground under the crowns of the trees, where one can walk while the
   trees are shown (made by tools/hdpack/walk_trees.py); and "stop <x> <y>
   <width>": furniture the original does not have, in the way while it is
   shown */
static void
props_read_walk(PropMap *pm, const char *dir)
{
    char path[1200], buf[256];
    FILE *f;
    Uint8 *bits;
    int x, y, w, errors = 0;

    snprintf(path, sizeof(path), "%s/walk.txt", dir);
    if ((f = fopen(path, "rb")) == NULL)
        return;
    pm->walk = calloc(WALK_CELLS, WALK_CELLS / 8);
    pm->stop = calloc(WALK_CELLS, WALK_CELLS / 8);
    if (pm->walk == NULL || pm->stop == NULL) {
        fclose(f);
        return;
    }
    while (fgets(buf, sizeof(buf), f) != NULL) {
        if (buf[0] == '#' || buf[0] == '\n' || buf[0] == '\r')
            continue;
        bits = pm->walk;
        if (!strncmp(buf, "stop", 4))
            bits = pm->stop;
        if (sscanf(buf, "%*4[a-z] %d %d %d", &x, &y, &w) != 3
            || (bits == pm->walk && strncmp(buf, "free", 4))
            || x < 0 || y < 0 || w < 1 || y >= WALK_CELLS || x >= WALK_CELLS
            || w > WALK_CELLS - x) {
            ++errors;
            continue;
        }
        for (; w > 0; --w, ++x)
            bits[y * (WALK_CELLS / 8) + x / 8] |= 1 << (x & 7);
    }
    fclose(f);
    if (errors)
        fprintf(stderr, "lotr: hd: %s: %d bad lines\n", path, errors);
}


/* read hd/props/<map>/props.txt, once per map */
static void
props_index(int map)
{
    char dir[1100], path[1200], buf[1024];
    FILE *f;
    PropMap *pm;
    int line = 0, errors = 0;

    indexed[map] = 1;
    snprintf(dir, sizeof(dir), "%s/props/%d", lotr_hd_directory(), map);
    snprintf(path, sizeof(path), "%s/props.txt", dir);
    if ((f = fopen(path, "rb")) == NULL)
        return;                 /* no props for this map: say nothing */
    if ((pm = calloc(1, sizeof(PropMap))) == NULL) {
        fclose(f);
        return;
    }
    props_read_sizes(dir);
    while (fgets(buf, sizeof(buf), f) != NULL) {
        char *p = buf, *t;
        size_t n = strlen(buf);

        ++line;
        if (n == sizeof(buf) - 1 && buf[n - 1] != '\n') {
            int c;

            props_error(path, line, "line too long", &errors);
            while ((c = fgetc(f)) != EOF && c != '\n')
                ;
            continue;
        }
        if ((t = props_token(&p)) == NULL)
            continue;
        if (!strcmp(t, "image"))
            props_parse_image(pm, &p, dir, path, line, &errors);
        else if (!strcmp(t, "prop"))
            props_parse_prop(pm, &p, path, line, &errors);
        else
            props_error(path, line, "unknown entry", &errors);
    }
    fclose(f);
    names_free(&image_names);
    names_free(&sizes);
    if (errors > PROPS_ERRORS)
        fprintf(stderr, "lotr: hd: %s: %d bad lines in all\n", path, errors);
    fprintf(stderr, "lotr: hd: map %d: %d props, %d images in %s\n", map,
            pm->nprops, pm->nimages, path);
    if (pm->nprops == 0) {
        props_free_map(pm);
        return;
    }
    pm->fade = calloc(pm->nprops, sizeof(float));
    pm->fading = calloc(pm->nprops, sizeof(int));
    if (pm->fade == NULL || pm->fading == NULL) {
        props_free_map(pm);
        return;
    }
    props_read_walk(pm, dir);
    maps[map] = pm;
}


int
hdprops_active(int map)
{
    if (!enabled || map < 0 || map >= PROPS_MAP_IDS)
        return 0;
    if (!indexed[map])
        props_index(map);
    return maps[map] != NULL;
}


static int
props_cell(int map, int x, int y, int stop)
{
    const Uint8 *bits;

    if (map < 0 || map >= PROPS_MAP_IDS || x < 0 || y < 0
        || x >= WALK_CELLS || y >= WALK_CELLS)
        return 0;
    if (!indexed[map])
        props_index(map);
    if (maps[map] == NULL)
        return 0;
    bits = stop ? maps[map]->stop : maps[map]->walk;
    return bits != NULL && (bits[y * (WALK_CELLS / 8) + x / 8] >> (x & 7) & 1);
}


int
hdprops_under_tree(int map, int x, int y)
{
    return props_cell(map, x, y, 0);
}


int
hdprops_furniture(int map, int x, int y)
{
    return props_cell(map, x, y, 1);
}


/*
  textures
*/

/* transparent pixels take the colour of their opaque neighbours */
static void
props_bleed(unsigned char *d, int w, int h)
{
    int x, y, dx, dy;

    for (y = 0; y < h; ++y)
        for (x = 0; x < w; ++x) {
            unsigned char *p = d + 4 * (y * w + x);
            int r = 0, g = 0, b = 0, n = 0;

            if (p[3])
                continue;
            for (dy = -1; dy <= 1; ++dy)
                for (dx = -1; dx <= 1; ++dx) {
                    const unsigned char *q;

                    if (x + dx < 0 || x + dx >= w || y + dy < 0
                        || y + dy >= h)
                        continue;
                    q = d + 4 * ((y + dy) * w + x + dx);
                    if (q[3]) {
                        r += q[0];
                        g += q[1];
                        b += q[2];
                        ++n;
                    }
                }
            if (n) {
                p[0] = (unsigned char)(r / n);
                p[1] = (unsigned char)(g / n);
                p[2] = (unsigned char)(b / n);
            }
        }
}


/* half the size, colours weighted by alpha; in place */
static void
props_halve(unsigned char *d, int *w, int *h)
{
    int nw = (*w + 1) / 2, nh = (*h + 1) / 2, x, y, i, j;

    for (y = 0; y < nh; ++y)
        for (x = 0; x < nw; ++x) {
            unsigned r = 0, g = 0, b = 0, a = 0, n = 0;
            unsigned char *o = d + 4 * (y * nw + x);

            for (j = 0; j < 2; ++j)
                for (i = 0; i < 2; ++i) {
                    const unsigned char *q;

                    if (2 * x + i >= *w || 2 * y + j >= *h)
                        continue;
                    q = d + 4 * ((2 * y + j) * *w + 2 * x + i);
                    r += q[0] * q[3];
                    g += q[1] * q[3];
                    b += q[2] * q[3];
                    a += q[3];
                    ++n;
                }
            /* o is at or before every pixel read: rows 2y.. of the old
               image start at or after row y of the new one */
            if (a) {
                o[0] = (unsigned char)(r / a);
                o[1] = (unsigned char)(g / a);
                o[2] = (unsigned char)(b / a);
            } else {
                o[0] = o[1] = o[2] = 0;
            }
            o[3] = (unsigned char)(a / n);
        }
    *w = nw;
    *h = nh;
}


/* the opaque game pixels of an image (at scale 1): more than half of
   the block's alpha */
static void
props_mask(PropImage *im, const unsigned char *d, int w, int h)
{
    int k = (int)(im->ppg + 0.5f), x, y, i, j;

    if (k < 1)
        k = 1;
    im->mw = (w + k - 1) / k;
    im->mh = (h + k - 1) / k;
    if ((im->mask = calloc((size_t)im->mw * im->mh, 1)) == NULL)
        return;
    for (y = 0; y < im->mh; ++y)
        for (x = 0; x < im->mw; ++x) {
            unsigned sum = 0, n = 0;

            for (j = y * k; j < y * k + k && j < h; ++j)
                for (i = x * k; i < x * k + k && i < w; ++i) {
                    sum += d[4 * (j * w + i) + 3];
                    ++n;
                }
            im->mask[y * im->mw + x] = n && sum > n * 127;
        }
}


/* forget an image's texture (and its mask) */
static void
props_drop(PropImage *im)
{
    if (im->texture != NULL) {
        SDL_DestroyTexture(im->texture);
        texture_bytes -= im->bytes;
    }
    im->texture = NULL;
    im->bytes = 0;
    im->level = -1;
    free(im->mask);
    im->mask = NULL;
}


static void
props_free_textures(void)
{
    PropMap *pm;
    int i;

    if (textures_map >= 0 && (pm = maps[textures_map]) != NULL)
        for (i = 0; i < pm->nimages; ++i)
            props_drop(&pm->images[i]);
    textures_map = -1;
    texture_bytes = 0;
}


static int
props_compare_used(const void *a, const void *b)
{
    const PropImage *ia = *(PropImage * const *)a;
    const PropImage *ib = *(PropImage * const *)b;

    return ia->used < ib->used ? -1 : ia->used > ib->used;
}


/* over budget: drop the textures drawn longest ago (not this frame's)
   until a quarter of the budget is free */
static void
props_trim(PropMap *pm)
{
    PropImage **a;
    int i, n = 0;

    if (texture_bytes <= PROPS_BUDGET)
        return;
    if ((a = malloc(pm->nimages * sizeof(PropImage *))) == NULL)
        return;
    for (i = 0; i < pm->nimages; ++i)
        if (pm->images[i].texture != NULL && pm->images[i].used != frame_clock)
            a[n++] = &pm->images[i];
    qsort(a, n, sizeof(PropImage *), props_compare_used);
    for (i = 0; i < n && texture_bytes > PROPS_BUDGET / 4 * 3; ++i)
        props_drop(a[i]);
    free(a);
}


static void
props_path(char *path, size_t size, int map, const PropImage *im)
{
    snprintf(path, size, "%s/props/%d/%s", lotr_hd_directory(), map,
             im->file);
}


/* the texture of an image, halved while it stays at least k pixels per
   game pixel; NULL if it cannot be had */
static SDL_Texture *
props_texture(PropImage *im, int map, int k)
{
    char path[1400];
    unsigned char *data;
    int level = 0, w, h, n;

    while (level < 6 && im->ppg / (float)(2 << level) >= k)
        ++level;
    if (im->texture != NULL && im->level == level)
        return im->texture;
    if (im->failed)
        return NULL;
    props_drop(im);
    im->level = level;
    props_path(path, sizeof(path), map, im);
    data = hdload_get(path, props_bleed, &w, &h);
    if (data == NULL) {
        fprintf(stderr, "lotr: hd: cannot read %s: %s\n", path,
                stbi_failure_reason());
        im->failed = 1;
        return NULL;
    }
    if (w != im->w || h != im->h) {
        PropMap *pm = maps[map];        /* sizes.txt is not up to date */

        fprintf(stderr, "lotr: hd: %s is %dx%d, not %dx%d\n", path, w, h,
                im->w, im->h);
        im->w = w;
        im->h = h;
        for (n = 0; n < pm->nprops; ++n)
            if (&pm->images[pm->props[n].image] == im)
                props_box(&pm->props[n], im);
    }
    props_mask(im, data, w, h); /* props_bleed() leaves the alpha */
    for (n = 0; n < level; ++n)
        props_halve(data, &w, &h);
    im->texture = SDL_CreateTexture(f_renderer, SDL_PIXELFORMAT_RGBA32,
                                    SDL_TEXTUREACCESS_STATIC, w, h);
    if (im->texture == NULL) {
        fprintf(stderr, "lotr: hd: cannot use %s: %s\n", path,
                SDL_GetError());
        im->failed = 1;
        stbi_image_free(data);
        return NULL;
    }
    SDL_UpdateTexture(im->texture, NULL, data, w * 4);
    SDL_SetTextureBlendMode(im->texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(im->texture, SDL_ScaleModeLinear);
    stbi_image_free(data);
    im->bytes = (size_t)w * h * 4;
    texture_bytes += im->bytes;
    return im->texture;
}


/*
  frame
*/

/* the sort line of a prop at map x, map pixels */
static float
props_sort_y(const Prop *pr, const PropImage *im, float x)
{
    const float *s = im->sort;
    float lx = (x - pr->x) / pr->scale;     /* game px from the anchor */
    float y;
    int i;

    if (im->nsort == 1 || lx <= s[0])
        y = s[1];
    else if (lx >= s[2 * im->nsort - 2])
        y = s[2 * im->nsort - 1];
    else {
        for (i = 1; i < im->nsort - 1 && lx > s[2 * i]; ++i)
            ;
        if (s[2 * i] - s[2 * i - 2] > 0)
            y = s[2 * i - 1] + (s[2 * i + 1] - s[2 * i - 1])
                * (lx - s[2 * i - 2]) / (s[2 * i] - s[2 * i - 2]);
        else
            y = s[2 * i + 1];
    }
    return pr->y + y * pr->scale + pr->sorty;
}


static int
props_compare(const void *a, const void *b)
{
    const Visible *va = a, *vb = b;
    const Prop *pa, *pb;

    if (va->slot != vb->slot)
        return va->slot < vb->slot ? -1 : 1;
    pa = &maps[f_map]->props[va->prop];
    pb = &maps[f_map]->props[vb->prop];
    if (pa->y != pb->y)
        return pa->y < pb->y ? -1 : 1;
    if (pa->x != pb->x)
        return pa->x < pb->x ? -1 : 1;
    return va->prop - vb->prop;
}


/* does the prop cover at least FADE_COVER of the shape's pixels (the
   shape at map px sx, sy)? */
static int
props_covers(const Prop *pr, PropImage *im, const DrawItem *it, float sx,
             float sy)
{
    int x, y, n = 0, hit = 0;

    if (im->mask == NULL && props_texture(im, f_map, f_k) == NULL)
        return 0;
    im->used = frame_clock;     /* about to be drawn */
    if (im->mask == NULL || it->pixels == NULL)
        return 0;
    for (y = 0; y < it->h; ++y)
        for (x = 0; x < it->w; ++x) {
            int mx, my;

            if (it->pixels[y * it->w + x] == it->alpha)
                continue;
            ++n;
            mx = (int)floorf((sx + x + 0.5f - pr->x0) / pr->scale);
            my = (int)floorf((sy + y + 0.5f - pr->y0) / pr->scale);
            if (mx >= 0 && my >= 0 && mx < im->mw && my < im->mh
                && im->mask[my * im->mw + mx])
                ++hit;
        }
    return n > 0 && hit >= FADE_COVER * n;
}


/* which props are over a party member, and how faded each one is */
static void
props_fade(const DrawList *list, int t)
{
    PropMap *pm = maps[f_map];
    double now = hd3d_clock();
    float step;
    int i, k;

    step = fade_time < 0 ? 0 : (float)((now - fade_time) / FADE_MS);
    if (!(step >= 0))
        step = 0;
    if (step > 1)
        step = 1;
    fade_time = now;

    /* the party's shapes against the props drawn after them */
    for (i = 0; i < list->n; ++i) {
        const DrawItem *it = &list->items[i];
        float sx, sy;

        if (it->type != DRAWLIST_SHAPE || !it->party)
            continue;
        sx = it->x + list->view_x + it->dx * t / 256.0f;
        sy = it->y + list->view_y + it->dy * t / 256.0f;
        for (k = 0; k < nvisible; ++k) {
            Visible *v = &visible[k];
            const Prop *pr = &pm->props[v->prop];

            if (v->over || v->slot <= i || pr->x1 <= sx
                || pr->x0 >= sx + it->w || pr->y1 <= sy
                || pr->y0 >= sy + it->h)
                continue;
            v->over = props_covers(pr, &pm->images[pr->image], it, sx, sy);
        }
    }

    /* fade the props over the party in, everything else out */
    for (k = 0; k < nvisible; ++k) {
        Visible *v = &visible[k];
        float *f = &pm->fade[v->prop];

        if (v->over) {
            if (*f == 0)
                pm->fading[pm->nfading++] = v->prop;
            *f = *f + step > 1 ? 1 : *f + step;
            if (*f == 0)
                *f = 1e-6f;     /* the first present: listed, not yet faded */
        }
    }
    for (k = 0; k < pm->nfading;) {
        int p = pm->fading[k];
        int over = 0, j;

        for (j = 0; j < nvisible; ++j)
            if (visible[j].prop == p) {
                over = visible[j].over;
                break;
            }
        if (!over) {
            pm->fade[p] -= step;
            if (pm->fade[p] <= 0) {
                pm->fade[p] = 0;
                pm->fading[k] = pm->fading[--pm->nfading];
                continue;
            }
        }
        ++k;
    }
    for (k = 0; k < nvisible; ++k) {
        float f = pm->fade[visible[k].prop];

        f = f * f * (3 - 2 * f);       /* eased */
        visible[k].alpha = (Uint8)(255 * (1 - (1 - FADE_ALPHA) * f) + 0.5f);
    }
}


void
hdprops_frame(SDL_Renderer *renderer, const DrawList *list, int kx, int ky,
              int ox, int oy, int t, Uint8 mod)
{
    PropMap *pm;
    float vx0, vy0, vx1, vy1, sx = 1, sy = 1;
    int i, nfeet = 0;
    int bx, by;

    nvisible = next_visible = 0;
    drawn = 0;
    ++frame_clock;              /* this frame's textures stay */
    f_renderer = renderer;
    f_map = -1;
    if (list->mode != MAP_NORMAL && list->mode != MAP_LIGHTED)
        return;                 /* dark or fog: no map to stand on */
    if (!hdprops_active(list->map_id))
        return;
    if (textures_map != list->map_id) {
        props_free_textures();  /* another map's */
        textures_map = list->map_id;
    }
    pm = maps[list->map_id];
    f_map = list->map_id;
    /* target pixels per unit: kx, ky are 1 when hd_draw() draws in the
       renderer's logical coordinates, which it scales to the window */
    if (kx == 1 && ky == 1) {
        SDL_RenderGetScale(renderer, &sx, &sy);
        if (!(sx >= 1 && sx < 1000) || !(sy >= 1 && sy < 1000))
            sx = sy = 1;
    }
    f_k = (int)ceilf(kx * sx > ky * sy ? kx * sx : ky * sy);
    f_mod = mod;

    /* the character shapes' feet, map pixels * 256, where they are
       t/256 of a tick on */
    if (list->n * 3 > feet_size) {
        int *a = realloc(feet, list->n * 3 * sizeof(int));
        if (a == NULL)
            return;
        feet = a;
        feet_size = list->n * 3;
    }
    for (i = 0; i < list->n; ++i) {
        const DrawItem *it = &list->items[i];

        if (it->type != DRAWLIST_SHAPE || !it->anchor)
            continue;
        feet[3 * nfeet] = i;
        feet[3 * nfeet + 1] = (it->anchor_x - FOOT_DX + list->view_x) * 256
            + it->dx * t;
        feet[3 * nfeet + 2] = (it->anchor_y - FOOT_DY + list->view_y) * 256
            + it->dy * t;
        ++nfeet;
    }

    /* the window on the map, with room for the in-between offset */
    vx0 = (float)list->view_x - 32;
    vy0 = (float)list->view_y - 32;
    vx1 = (float)(list->view_x + list->w) + 32;
    vy1 = (float)(list->view_y + list->h) + 32;
    /* the ground's offset on the target: map pixel m is at
       bx + m * kx (as hd_draw() places the tiles) */
    bx = (list->x - list->view_x) * kx + ox;
    by = (list->y - list->view_y) * ky + oy;

    for (i = 0; i < pm->nprops; ++i) {
        const Prop *pr = &pm->props[i];
        const PropImage *im = &pm->images[pr->image];
        Visible *v;
        int k, slot;

        if (pr->x1 < vx0 || pr->x0 > vx1 || pr->y1 < vy0 || pr->y0 > vy1
            || im->failed)
            continue;
        /* the first character shape in front of it */
        slot = list->n;
        for (k = 0; k < nfeet; ++k) {
            float ly = props_sort_y(pr, im, feet[3 * k + 1] / 256.0f);

            if (feet[3 * k + 2] >= (int)floorf(ly * 256.0f)) {
                slot = feet[3 * k];
                break;
            }
        }
        if (nvisible == visible_size) {
            int size = visible_size ? 2 * visible_size : 64;
            Visible *a = realloc(visible, size * sizeof(Visible));
            if (a == NULL)
                break;
            visible = a;
            visible_size = size;
        }
        v = &visible[nvisible++];
        v->prop = i;
        v->slot = slot;
        v->over = 0;
        v->alpha = 255;
        /* whole window pixels from the ground's offset: moves exactly
           with the ground */
        v->dst.x = bx + roundf(pr->x0 * kx * sx) / sx;
        v->dst.y = by + roundf(pr->y0 * ky * sy) / sy;
        v->dst.w = roundf((pr->x1 - pr->x0) * kx * sx) / sx;
        v->dst.h = roundf((pr->y1 - pr->y0) * ky * sy) / sy;
    }
    if (nvisible > 1)
        qsort(visible, nvisible, sizeof(Visible), props_compare);
    props_fade(list, t);
}


void
hdprops_draw_until(int i)
{
    PropMap *pm;

    if (f_map < 0 || (pm = maps[f_map]) == NULL)
        return;
    while (next_visible < nvisible && visible[next_visible].slot <= i) {
        const Visible *v = &visible[next_visible++];
        PropImage *im = &pm->images[pm->props[v->prop].image];
        SDL_Texture *tex = props_texture(im, f_map, f_k);

        if (tex == NULL)
            continue;
        im->used = frame_clock;
        props_trim(pm);
        SDL_SetTextureColorMod(tex, f_mod, f_mod, f_mod);
        SDL_SetTextureAlphaMod(tex, v->alpha);
        SDL_RenderCopyF(f_renderer, tex, NULL, &v->dst);
        ++drawn;
    }
}


/* have the sprites just outside the window read (hdload.c) before they are
   walked up to */
void
hdprops_ahead(const DrawList *list)
{
    char path[1400];
    PropMap *pm;
    float vx0, vy0, vx1, vy1;
    int i;

    if (f_map < 0 || (pm = maps[f_map]) == NULL)
        return;
    vx0 = (float)list->view_x - PROPS_AHEAD;
    vy0 = (float)list->view_y - PROPS_AHEAD;
    vx1 = (float)(list->view_x + list->w) + PROPS_AHEAD;
    vy1 = (float)(list->view_y + list->h) + PROPS_AHEAD;
    for (i = 0; i < pm->nprops; ++i) {
        const Prop *pr = &pm->props[i];
        const PropImage *im = &pm->images[pr->image];

        if (pr->x1 < vx0 || pr->x0 > vx1 || pr->y1 < vy0 || pr->y0 > vy1
            || im->failed || im->texture != NULL)
            continue;
        props_path(path, sizeof(path), f_map, im);
        hdload_ask(path, props_bleed);
    }
}


int
hdprops_drawn(void)
{
    return drawn;
}


size_t
hdprops_texture_bytes(void)
{
    return texture_bytes;
}


void
hdprops_flush(void)
{
    int i;

    for (i = 0; i < PROPS_MAP_IDS; ++i) {
        props_free_map(maps[i]);
        maps[i] = NULL;
    }
    memset(indexed, 0, sizeof(indexed));
    textures_map = -1;
    texture_bytes = 0;
    fade_time = -1;
    f_map = -1;
    nvisible = next_visible = 0;
    free(visible);
    visible = NULL;
    visible_size = 0;
    free(feet);
    feet = NULL;
    feet_size = 0;
}
