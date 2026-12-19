/****************************************************************************

    dumpart.c
    dump the map tiles and character shapes of the game data to PNG files,
    with a census of what the maps use


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    This code is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Lesser General Public License for more details.

*****************************************************************************/

/*
  usage: dumpart <output-dir>

  The art belongs to Interplay and this repository is public, so the
  output directory must not be inside a git work tree (nor inside the
  source tree or the game data).  Run with LOTR_DATA pointing at the
  game data; SDL runs headless (dummy drivers) unless told otherwise.

  Output:
    basic/<set>/<id>.png    8x8 basic tiles
    tiles/<set>/<id>.png    32x32 tiles (4x4 basic tiles)
    large/<set>/<id>.png    128x128 large tiles (4x4 tiles)
    shapes/<id>_<frame>.png character shape frames, transparent 0x9e
    maps/<map>.txt          the map's layout in tiles: a line
                            "<map> <set> <width> <height>" (256 256),
                            then one line of tile ids per tile row, as
                            the engine draws them
    maps/<map>_cells.txt    the same in map cells (large tiles): a line
                            "<map> <set> <width> <height>" (64 64), then
                            one line of large tile ids per row, as
                            map_get_desc() gives them: the <large> in
                            HD map-cell art names (hd/maps/<map>/
                            <cx>_<cy>_<large>.png)
    census.txt, census.csv

  <set> is map_get_tileset_id(): the map's graphics entry in game_maps,
  0x100 * archive (0 map0, 1 map1) + first resource index.
*/

#include "lotr.h"
#include "character.h"
#include "init.h"
#include "map.h"
#include "shape.h"
#include "game.h"
#include "utils.h"

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>

#include "stb_image_write.h"

/* game.c */
extern int game_maps[][4];
/* graphics.c: current (unfaded) palette, 6 bit VGA components */
extern Uint8 main_palette[0x300];
/* shape.c */
extern Palette *shapes_palette;
/* character.c (characters_pos.h): x, y, map, character id, ... */
#ifndef TTT
extern int characters_pos[][6];
#define MAX_MAP 13
#else
extern int characters_pos[][10];
#define MAX_MAP 15
#endif

#define SHAPES_NUM 700          /* as shape.c */
#define SHAPE_TRANSPARENT 0x9e

#define NBASIC MAP_BASICTILE_NUM
#define NTILE  MAP_TILE_NUM
#define NLARGE MAP_LARGETILE_NUM
#define TS     MAP_TILESIZE

#define MAX_MAPS (MAX_MAP + 1)
#define MAX_SETS MAX_MAPS

/* palette cycling groups of map_animate_frame() */
enum
{
    CYC_WATER = 1,              /* surface water 0x09..0x0e */
    CYC_FIRE = 2,               /* fire 0x3c..0x3f */
    CYC_UWATER = 4,             /* underground water 0x31..0x35 */
    CYC_LAVA = 8                /* lava 0x1c..0x1e, maps 9 and 13 */
};
static const char *cyc_names[] = { "water", "fire", "underground_water",
    "lava"
};

#define NCYC 4

typedef struct
{
    int id;                     /* tile set id */
    int maps[MAX_MAPS];
    int nmaps;
    Uint64 hash;                /* tiles, tables and palette */
    Uint64 pal_hash;            /* the 64 map colours */
    int identical_to;           /* index of an earlier identical set, -1 */
    int cyc_active;             /* groups cycled on some map using it */
    int tile_cyc[NTILE];        /* colour groups present in each tile */
    int large_cyc[NLARGE];
    Uint8 used_large[NLARGE], used_tile[NTILE], used_basic[NBASIC];
    int bad_tile_refs;          /* large tile -> tile >= NTILE */
    int bad_basic_refs;         /* tile -> basic tile >= NBASIC */
    int high_pixels;            /* basic tile pixels >= 0x40 */
    int basic_high[NBASIC];     /* the same per basic tile */
    int high_min, high_max;     /* their colour range */
} TileSet;

typedef struct
{
    int map;
    int set;                    /* index into sets */
    int nlarge, ntile, nbasic;
    int bad_large;              /* map_desc entries >= NLARGE */
    int shapes[SHAPES_NUM];     /* statically placed characters' shapes */
} MapInfo;

static TileSet *sets[MAX_SETS];
static int nsets;
static MapInfo maps[MAX_MAPS];
static int nmaps;

static char outdir[PATH_MAX];
static int files_written[4];    /* basic, tiles, large, shapes */
static FILE *csv;


static void
die(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    fputs("dumpart: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    exit(1);
}


/* snprintf that treats truncation as an error */
static void xsnprintf(char *buf, size_t size, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

static void
xsnprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= size)
        die("path too long");
}


/* FNV-1a */
static Uint64
hash_bytes(Uint64 h, const void *data, size_t n)
{
    const Uint8 *p = data;

    while (n--) {
        h ^= *p++;
        h *= 0x100000001b3ULL;
    }
    return h;
}

#define HASH_INIT 0xcbf29ce484222325ULL


/* ---------------------------------------------------------------------
   output directory safety
   --------------------------------------------------------------------- */

/*
  is path (absolute, resolved) equal to or below dir? Compared by device
  and inode, not by name, so a case-insensitive file system (/mnt/c)
  cannot hide it; parts of path that do not exist yet are skipped
*/
static int
path_inside(const char *path, const char *dir)
{
    char p[PATH_MAX];
    struct stat d, st;
    char *slash;

    if (stat(dir, &d) != 0)
        return 0;
    xsnprintf(p, sizeof(p), "%s", path);
    for (;;) {
        if (stat(p, &st) == 0 && st.st_dev == d.st_dev
            && st.st_ino == d.st_ino)
            return 1;
        if (strcmp(p, "/") == 0)
            return 0;
        slash = strrchr(p, '/');
        if (slash == NULL)
            return 0;
        if (slash == p)
            p[1] = 0;
        else
            *slash = 0;
    }
}

/*
  resolve path: realpath() of the nearest existing ancestor, with the
  components that do not exist yet appended
*/
static void
resolve_path(const char *arg, char *out)
{
    char abs[PATH_MAX * 2];
    char head[PATH_MAX * 2];
    char tail[PATH_MAX * 2] = "";
    char real[PATH_MAX];
    char *slash;
    struct stat st;

    if (arg[0] == '/') {
        xsnprintf(abs, sizeof(abs), "%s", arg);
    } else {
        char cwd[PATH_MAX];

        if (!getcwd(cwd, sizeof(cwd)))
            die("can not get the current directory");
        xsnprintf(abs, sizeof(abs), "%s/%s", cwd, arg);
    }

    xsnprintf(head, sizeof(head), "%s", abs);
    for (;;) {
        /* strip trailing slashes */
        size_t n = strlen(head);

        while (n > 1 && head[n - 1] == '/')
            head[--n] = 0;

        if (stat(head, &st) == 0)
            break;
        slash = strrchr(head, '/');
        if (!slash)
            die("can not resolve %s", arg);
        {
            char t[PATH_MAX * 2];

            if (strcmp(slash + 1, "..") == 0 || strcmp(slash + 1, ".") == 0)
                die("%s: '.' or '..' after a directory that does not exist",
                    arg);
            xsnprintf(t, sizeof(t), "%s%s%s", slash + 1, tail[0] ? "/" : "",
                     tail);
            xsnprintf(tail, sizeof(tail), "%s", t);
        }
        if (slash == head)
            head[1] = 0;
        else
            *slash = 0;
    }

    if (!S_ISDIR(st.st_mode))
        die("%s is not a directory", head);
    if (!realpath(head, real))
        die("can not resolve %s: %s", head, strerror(errno));

    if (tail[0])
        xsnprintf(out, PATH_MAX, "%s%s%s", real,
                 strcmp(real, "/") ? "/" : "", tail);
    else
        xsnprintf(out, PATH_MAX, "%s", real);
}

/* refuse output inside a git work tree, the source tree or the data */
static void
check_outdir(const char *dir)
{
    char p[PATH_MAX];
    char git[PATH_MAX + 8];
    char real[PATH_MAX];
    struct stat st;
    char *slash;

    /* walk up looking for .git (directory or file) */
    xsnprintf(p, sizeof(p), "%s", dir);
    for (;;) {
        xsnprintf(git, sizeof(git), "%s%s.git", p, strcmp(p, "/") ? "/" : "");
        if (stat(git, &st) == 0)
            die("refusing to write into %s: it is inside the git work tree "
                "%s.\nThe art is Interplay's; write it outside any "
                "repository.", dir, p);
        if (strcmp(p, "/") == 0)
            break;
        slash = strrchr(p, '/');
        if (slash == p)
            p[1] = 0;
        else
            *slash = 0;
    }

#ifdef DUMPART_SRCDIR
    if (realpath(DUMPART_SRCDIR, real) && path_inside(dir, real))
        die("refusing to write into %s: it is inside the source tree %s",
            dir, real);
#endif

    if (realpath(lotr_data_directory(), real) && path_inside(dir, real))
        die("refusing to write into %s: it is inside the game data %s",
            dir, real);
}

static void
mkdir_p(const char *dir)
{
    char p[PATH_MAX];
    char *s;

    xsnprintf(p, sizeof(p), "%s", dir);
    for (s = p + 1; *s; ++s)
        if (*s == '/') {
            *s = 0;
            if (mkdir(p, 0777) && errno != EEXIST)
                die("can not create %s: %s", p, strerror(errno));
            *s = '/';
        }
    if (mkdir(p, 0777) && errno != EEXIST)
        die("can not create %s: %s", p, strerror(errno));
}


/* ---------------------------------------------------------------------
   PNG output
   --------------------------------------------------------------------- */

/* 6 bit VGA component to 8 bit, as lotr_system_set_palette() */
static Uint8
vga8(Uint8 c)
{
    return (Uint8)(c * 4);
}

static void
write_png(int kind, const char *rel, int w, int h, const Uint8 *rgba)
{
    char path[PATH_MAX + 64];

    xsnprintf(path, sizeof(path), "%s/%s", outdir, rel);
    if (!stbi_write_png(path, w, h, 4, rgba, w * 4))
        die("can not write %s", path);
    files_written[kind]++;
}

/* RGBA of colour c: 0x00..0x3f from pal (map colours), the rest from
   the main palette */
static void
put_rgba(Uint8 *o, const Uint8 *pal, int c)
{
    const Uint8 *rgb = pal + 3 * c;

    o[0] = vga8(rgb[0]);
    o[1] = vga8(rgb[1]);
    o[2] = vga8(rgb[2]);
    o[3] = 255;
}


/* ---------------------------------------------------------------------
   tiles
   --------------------------------------------------------------------- */

/* clamped like the engine: large ids >= NLARGE draw large tile 0
   (map_draw_largetile); tile and basic ids out of range wrap (as
   map_render_overview does; map_draw_tile does not check at all) */
static int
clamp_large(int id)
{
    return (id < 0 || id >= NLARGE) ? 0 : id;
}

static int
tile_ref(TileSet *s, int large, int col, int row)
{
    int t = map_get_largetile_part(large, col, row);

    if (t < 0 || t >= NTILE) {
        if (s)
            s->bad_tile_refs++;
        t = ((t % NTILE) + NTILE) % NTILE;
    }
    return t;
}

static int
basic_ref(TileSet *s, int tile, int col, int row)
{
    int b = map_get_tile_part(tile, col, row);

    if (b < 0 || b >= NBASIC) {
        if (s)
            s->bad_basic_refs++;
        b = ((b % NBASIC) + NBASIC) % NBASIC;
    }
    return b;
}

static int
color_groups(int c)
{
    int g = 0;

    if (c >= 0x09 && c <= 0x0e)
        g |= CYC_WATER;
    if (c >= 0x3c && c <= 0x3f)
        g |= CYC_FIRE;
    if (c >= 0x31 && c <= 0x35)
        g |= CYC_UWATER;
    if (c >= 0x1c && c <= 0x1e)
        g |= CYC_LAVA;
    return g;
}

/* palette for the map tiles: map colours over the main palette */
static void
tile_palette(Uint8 *pal)
{
    const Palette *mp = map_get_palette();

    memcpy(pal, main_palette, 0x300);
    if (mp)
        memcpy(pal, mp->colors, 3 * 0x40);
}

static void
draw_basic(Uint8 *rgba, int stride, int x, int y, int id, const Uint8 *pal)
{
    Pixmap *p = map_get_basictile(id);
    int i, j;

    for (j = 0; j < TS; ++j)
        for (i = 0; i < TS; ++i)
            put_rgba(rgba + ((y + j) * stride + x + i) * 4, pal,
                     p->data[j * TS + i]);
}

static void
draw_tile(TileSet *s, Uint8 *rgba, int stride, int x, int y, int tile,
          const Uint8 *pal)
{
    int i, j;

    /* tiles[tile][col][row], as map_draw_tile */
    for (j = 0; j < 4; ++j)
        for (i = 0; i < 4; ++i)
            draw_basic(rgba, stride, x + i * TS, y + j * TS,
                       basic_ref(s, tile, i, j), pal);
}

static void
dump_tileset(TileSet *s)
{
    static Uint8 rgba[4 * TS * 4 * 4 * TS * 4 * 4];
    Uint8 pal[0x300];
    char rel[PATH_MAX];
    int id, i, j, k;
    Uint64 h = HASH_INIT;

    tile_palette(pal);

    xsnprintf(rel, sizeof(rel), "%s/basic/%d", outdir, s->id);
    mkdir_p(rel);
    xsnprintf(rel, sizeof(rel), "%s/tiles/%d", outdir, s->id);
    mkdir_p(rel);
    xsnprintf(rel, sizeof(rel), "%s/large/%d", outdir, s->id);
    mkdir_p(rel);

    for (id = 0; id < NBASIC; ++id) {
        Pixmap *p = map_get_basictile(id);

        h = hash_bytes(h, p->data, TS * TS);
        for (k = 0; k < TS * TS; ++k)
            if (p->data[k] >= 0x40) {
                s->high_pixels++;
                s->basic_high[id]++;
                if (s->high_pixels == 1 || p->data[k] < s->high_min)
                    s->high_min = p->data[k];
                if (p->data[k] > s->high_max)
                    s->high_max = p->data[k];
            }
        draw_basic(rgba, TS, 0, 0, id, pal);
        xsnprintf(rel, sizeof(rel), "basic/%d/%d.png", s->id, id);
        write_png(0, rel, TS, TS, rgba);
    }

    for (id = 0; id < NTILE; ++id) {
        int g = 0;

        for (j = 0; j < 4; ++j)
            for (i = 0; i < 4; ++i) {
                int raw = map_get_tile_part(id, i, j);
                Pixmap *p = map_get_basictile(basic_ref(s, id, i, j));

                h = hash_bytes(h, &raw, sizeof(raw));
                for (k = 0; k < TS * TS; ++k)
                    g |= color_groups(p->data[k]);
            }
        s->tile_cyc[id] = g;
        draw_tile(NULL, rgba, 4 * TS, 0, 0, id, pal);
        xsnprintf(rel, sizeof(rel), "tiles/%d/%d.png", s->id, id);
        write_png(1, rel, 4 * TS, 4 * TS, rgba);
    }

    for (id = 0; id < NLARGE; ++id) {
        int g = 0;

        for (j = 0; j < 4; ++j)
            for (i = 0; i < 4; ++i) {
                int raw = map_get_largetile_part(id, i, j);
                int t = tile_ref(s, id, i, j);

                h = hash_bytes(h, &raw, sizeof(raw));
                g |= s->tile_cyc[t];
                draw_tile(NULL, rgba, 16 * TS, i * 4 * TS, j * 4 * TS, t,
                          pal);
            }
        s->large_cyc[id] = g;
        xsnprintf(rel, sizeof(rel), "large/%d/%d.png", s->id, id);
        write_png(2, rel, 16 * TS, 16 * TS, rgba);
    }

    s->pal_hash = hash_bytes(HASH_INIT, pal, 3 * 0x40);
    s->hash = hash_bytes(h, pal, 3 * 0x40);
}

/* which large tiles / tiles / basic tiles the current map uses */
static void
census_map(MapInfo *m, TileSet *s)
{
    static Uint8 ul[NLARGE], ut[NTILE], ub[NBASIC];
    int x, y, i, j, k, l;

    memset(ul, 0, sizeof(ul));
    memset(ut, 0, sizeof(ut));
    memset(ub, 0, sizeof(ub));

    for (y = 0; y < MAP_HEIGHT; ++y)
        for (x = 0; x < MAP_WIDTH; ++x) {
            int d = map_get_desc(x, y);

            if (d < 0 || d >= NLARGE)
                m->bad_large++;
            ul[clamp_large(d)] = 1;
        }

    for (i = 0; i < NLARGE; ++i)
        if (ul[i])
            for (j = 0; j < 4; ++j)
                for (k = 0; k < 4; ++k)
                    ut[tile_ref(NULL, i, k, j)] = 1;

    for (i = 0; i < NTILE; ++i)
        if (ut[i])
            for (j = 0; j < 4; ++j)
                for (k = 0; k < 4; ++k)
                    ub[basic_ref(NULL, i, k, j)] = 1;

    m->nlarge = m->ntile = m->nbasic = 0;
    for (l = 0; l < NLARGE; ++l) {
        m->nlarge += ul[l];
        s->used_large[l] |= ul[l];
    }
    for (l = 0; l < NTILE; ++l) {
        m->ntile += ut[l];
        s->used_tile[l] |= ut[l];
    }
    for (l = 0; l < NBASIC; ++l) {
        m->nbasic += ub[l];
        s->used_basic[l] |= ub[l];
    }
}

/* maps/<map>.txt and maps/<map>_cells.txt: the current map's layout */
static int maps_written;

static void
dump_map_layout(int map, int set)
{
    char path[PATH_MAX + 64];
    FILE *f;
    int x, y;

    xsnprintf(path, sizeof(path), "%s/maps/%d.txt", outdir, map);
    if ((f = fopen(path, "w")) == NULL)
        die("can not write %s", path);
    fprintf(f, "%d %d %d %d\n", map, set, 4 * MAP_WIDTH, 4 * MAP_HEIGHT);
    for (y = 0; y < 4 * MAP_HEIGHT; ++y)
        for (x = 0; x < 4 * MAP_WIDTH; ++x)
            fprintf(f, "%d%c", map_get_largetile_part(clamp_large(
                        map_get_desc(x / 4, y / 4)), x % 4, y % 4),
                    x == 4 * MAP_WIDTH - 1 ? '\n' : ' ');
    if (fclose(f))
        die("can not write %s", path);

    xsnprintf(path, sizeof(path), "%s/maps/%d_cells.txt", outdir, map);
    if ((f = fopen(path, "w")) == NULL)
        die("can not write %s", path);
    fprintf(f, "%d %d %d %d\n", map, set, MAP_WIDTH, MAP_HEIGHT);
    for (y = 0; y < MAP_HEIGHT; ++y)
        for (x = 0; x < MAP_WIDTH; ++x)
            fprintf(f, "%d%c", map_get_desc(x, y),
                    x == MAP_WIDTH - 1 ? '\n' : ' ');
    if (fclose(f))
        die("can not write %s", path);
    maps_written++;
}

/* cycle groups map_animate_frame() runs on a map */
static int
map_cycles(int map)
{
    if (map % 2 == 0)
        return CYC_WATER | CYC_FIRE;
#ifndef TTT
    if (map == 9 || map == 0xd)
        return CYC_UWATER | CYC_FIRE | CYC_LAVA;
    return CYC_UWATER | CYC_FIRE;
#else
    return CYC_UWATER;
#endif
}

/* shapes of the characters characters_pos places on a map at start */
static void
census_map_shapes(MapInfo *m)
{
    int i, k;

    for (i = 0; characters_pos[i][0] != 0xffff; ++i) {
        Character *c;
        int base, n;

        if (characters_pos[i][2] != m->map)
            continue;
        if (!character_exists(characters_pos[i][3]))
            continue;
        c = character_get(characters_pos[i][3]);

        base = 6 * c->shape_id;
        n = c->composite_shape ? 12 : 6;
        for (k = 0; k < n; ++k)
            if (base + k >= 0 && base + k < SHAPES_NUM && shape_get(base + k))
                m->shapes[base + k] = 1;

        if (c->horse_shape_id != 0xff) {
            base = 6 * c->horse_shape_id;
            for (k = 0; k < 12; ++k)
                if (base + k >= 0 && base + k < SHAPES_NUM
                    && shape_get(base + k))
                    m->shapes[base + k] = 1;
        }
    }
}


/* ---------------------------------------------------------------------
   shapes
   --------------------------------------------------------------------- */

typedef struct
{
    int w, h, frames;
    int outline;                /* pixels of colour 0x00 */
    int foreign;                /* other pixels outside 0x80..0xbf */
} ShapeInfo;

static ShapeInfo shapeinfo[SHAPES_NUM];

static void
dump_shapes(void)
{
    Uint8 pal[0x300];
    char rel[PATH_MAX];
    int i, f, k;

    memcpy(pal, main_palette, 0x300);
    memcpy(pal + 3 * 0x80, shapes_palette->colors + 3 * 0x80, 3 * 0x40);

    xsnprintf(rel, sizeof(rel), "%s/shapes", outdir);
    mkdir_p(rel);

    for (i = 0; i < SHAPES_NUM; ++i) {
        Shape *s = shape_get(i);

        if (!s)
            continue;
        shapeinfo[i].frames = s->pixmaps_num;
        for (f = 0; f < s->pixmaps_num && f < 4; ++f) {
            Pixmap *p = s->pixmaps[f];
            Uint8 *rgba;

            if (!p)
                continue;
            shapeinfo[i].w = p->width;
            shapeinfo[i].h = p->height;
            rgba = lotr_malloc(p->width * p->height * 4);
            for (k = 0; k < p->width * p->height; ++k) {
                Uint8 c = p->data[k];

                if (c == SHAPE_TRANSPARENT) {
                    memset(rgba + 4 * k, 0, 4);
                    continue;
                }
                if (c == 0)
                    shapeinfo[i].outline++;
                else if (c < 0x80 || c > 0xbf)
                    shapeinfo[i].foreign++;
                put_rgba(rgba + 4 * k, pal, c);
            }
            xsnprintf(rel, sizeof(rel), "shapes/%d_%d.png", i, f);
            write_png(3, rel, p->width, p->height, rgba);
            free(rgba);
        }
    }
}


/* ---------------------------------------------------------------------
   census
   --------------------------------------------------------------------- */

static int
count(const Uint8 *a, int n)
{
    int i, c = 0;

    for (i = 0; i < n; ++i)
        c += a[i];
    return c;
}

/* print ids where pred holds as ranges: "1-5 9 12-13" */
static void
print_ranges(FILE *f, const int *v, int n, int mask)
{
    int i = 0, first = 1;

    while (i < n) {
        int j;

        if (!(v[i] & mask)) {
            ++i;
            continue;
        }
        for (j = i; j + 1 < n && (v[j + 1] & mask); ++j);
        fprintf(f, "%s%d", first ? "" : " ", i);
        if (j > i)
            fprintf(f, "-%d", j);
        first = 0;
        i = j + 1;
    }
    if (first)
        fputs("none", f);
}

static void
csv_row(const char *type, const char *id, const char *attr,
        const char *fmt, ...)
{
    va_list ap;

    fprintf(csv, "%s,%s,%s,", type, id, attr);
    va_start(ap, fmt);
    vfprintf(csv, fmt, ap);
    va_end(ap);
    fputc('\n', csv);
}

/*
  characters: id (the folder name for per-character HD art,
  hd/shapes/<id>/), name and the shapes they are drawn with
*/
static void
census_characters(FILE *t)
{
    char id[32], name[64];
    int i, j, n = 0;

    fprintf(t, "\nCharacters\n----------\n"
            "  Per-character HD art goes in hd/shapes/<id>/<shape>_<frame>.png"
            "\n  (looked up before the shared hd/shapes/<shape>_<frame>.png)."
            "\n  Body shapes are 6*shape_id .. +5 (+6..11 for the composite "
            "Balrog);\n  riders also use horse shapes 6*horse .. +11. "
            "Combat enemies are copies\n  of these and use the same id. "
            "Weapon shapes in combat are not listed.\n\n");
    fprintf(t, "   id  name              shape_id  body shapes  horse "
            "shapes\n");
    for (i = 0; i < CHARACTERS_NUM; ++i) {
        Character *c;
        char *p;

        if (!character_exists(i))
            continue;
        c = character_get(i);
        xsnprintf(name, sizeof(name), "%s", c->name);
        for (p = name; *p; ++p)
            if (*p == '"' || *p == ',' || (unsigned char)*p < ' ')
                *p = ' ';
        ++n;
        fprintf(t, "  %3d  %-16s  ", i, name);
        xsnprintf(id, sizeof(id), "%d", i);
        csv_row("character", id, "name", "\"%s\"", name);
        if (c->shape_id == 0xff) {
            fprintf(t, "   -      -");
            csv_row("character", id, "shape_id", "none");
        } else {
            int last = 6 * c->shape_id + (c->composite_shape ? 11 : 5);
            fprintf(t, "%6d    %3d-%-3d", c->shape_id, 6 * c->shape_id, last);
            csv_row("character", id, "shape_id", "%d", c->shape_id);
            for (j = 6 * c->shape_id; j <= last; ++j)
                csv_row("character", id, "shape", "%d", j);
        }
        if (c->horse_shape_id != 0xff) {
            fprintf(t, "     %3d-%-3d", 6 * c->horse_shape_id,
                    6 * c->horse_shape_id + 11);
            csv_row("character", id, "horse_shape_id", "%d",
                    c->horse_shape_id);
        }
        fputc('\n', t);
    }
    fprintf(t, "  %d characters\n", n);
}


static void
write_census(void)
{
    char path[PATH_MAX + 32];
    char id[32];
    FILE *t;
    int i, j, g, nshapes = 0, nframes = 0;

    xsnprintf(path, sizeof(path), "%s/census.txt", outdir);
    t = fopen(path, "w");
    if (!t)
        die("can not write %s", path);
    xsnprintf(path, sizeof(path), "%s/census.csv", outdir);
    csv = fopen(path, "w");
    if (!csv)
        die("can not write %s", path);

    for (i = 0; i < SHAPES_NUM; ++i)
        if (shapeinfo[i].frames) {
            nshapes++;
            nframes += shapeinfo[i].frames;
        }

    fprintf(csv, "type,id,attribute,value\n");

    fprintf(t, "LOTR art census (dumpart)\n=========================\n\n");
    fprintf(t, "Tile set id = the map's graphics entry in game_maps "
            "(liblotr/game.c):\n0x100 * archive (0 = map0, 1 = map1) + "
            "first resource index\n(basic tiles; +1 tiles, +2 large tiles, "
            "+3 palette, +4 terrain).\nSame id as map_get_tileset_id().\n\n");

    fprintf(t, "Files written\n-------------\n");
    fprintf(t, "  basic tiles (8x8)     %6d  (%d per set)\n",
            files_written[0], NBASIC);
    fprintf(t, "  tiles (32x32)         %6d  (%d per set)\n",
            files_written[1], NTILE);
    fprintf(t, "  large tiles (128x128) %6d  (%d per set)\n",
            files_written[2], NLARGE);
    fprintf(t, "  shape frames          %6d  (%d non-empty shapes of %d)\n",
            files_written[3], nshapes, SHAPES_NUM);
    fprintf(t, "  tile sets %d, maps %d\n\n", nsets, nmaps);
    csv_row("total", "-", "tile_sets", "%d", nsets);
    csv_row("total", "-", "maps", "%d", nmaps);
    csv_row("total", "-", "basic_png", "%d", files_written[0]);
    csv_row("total", "-", "tile_png", "%d", files_written[1]);
    csv_row("total", "-", "large_png", "%d", files_written[2]);
    csv_row("total", "-", "shape_png", "%d", files_written[3]);
    csv_row("total", "-", "shapes_nonempty", "%d", nshapes);

    fprintf(t, "Maps\n----\n");
    fprintf(t, "  map  set  palette           large tiles basic  "
            "bad-ids  static shapes\n");
    for (i = 0; i < nmaps; ++i) {
        MapInfo *m = &maps[i];
        TileSet *s = sets[m->set];
        int ns = 0;

        for (j = 0; j < SHAPES_NUM; ++j)
            ns += m->shapes[j];
        fprintf(t, "  %3d  %3d  %016llx  %5d %5d %5d  %7d  %d\n", m->map,
                s->id, (unsigned long long)s->pal_hash, m->nlarge, m->ntile,
                m->nbasic, m->bad_large, ns);
        xsnprintf(id, sizeof(id), "%d", m->map);
        csv_row("map", id, "tileset", "%d", s->id);
        csv_row("map", id, "palette_hash", "%016llx",
                (unsigned long long)s->pal_hash);
        csv_row("map", id, "large_used", "%d", m->nlarge);
        csv_row("map", id, "tiles_used", "%d", m->ntile);
        csv_row("map", id, "basic_used", "%d", m->nbasic);
        csv_row("map", id, "large_ids_out_of_range", "%d", m->bad_large);
        csv_row("map", id, "cycle_groups", "%d", map_cycles(m->map));
        fprintf(csv, "map,%s,static_shapes,", id);
        for (j = 0, g = 0; j < SHAPES_NUM; ++j)
            if (m->shapes[j])
                fprintf(csv, "%s%d", g++ ? " " : "", j);
        fputc('\n', csv);
    }
    fprintf(t, "\n  palette is a hash of the 64 map colours (0x00-0x3f); "
            "each set has its own\n  palette resource, so palette and set "
            "go together.\n  large/tiles/basic: distinct ids reached from map_desc."
            "\n  bad-ids: map_desc entries >= %d "
            "(drawn as large tile 0, as the engine does).\n\n", NLARGE);

    fprintf(t, "Tile sets\n---------\n");
    for (i = 0; i < nsets; ++i) {
        TileSet *s = sets[i];
        int ncyc = 0, nlcyc = 0, nhigh_used = 0;

        for (j = 0; j < NTILE; ++j)
            if (s->tile_cyc[j] & s->cyc_active)
                ncyc++;
        for (j = 0; j < NLARGE; ++j)
            if (s->large_cyc[j] & s->cyc_active)
                nlcyc++;
        for (j = 0; j < NBASIC; ++j)
            if (s->used_basic[j])
                nhigh_used += s->basic_high[j];

        xsnprintf(id, sizeof(id), "%d", s->id);
        fprintf(t, "  set %d (0x%x, archive map%d, resources %d-%d)\n",
                s->id, s->id, s->id >> 8, s->id & 0xff, (s->id & 0xff) + 4);
        fprintf(t, "    maps:");
        fprintf(csv, "set,%s,maps,", id);
        for (j = 0; j < s->nmaps; ++j) {
            fprintf(t, " %d", s->maps[j]);
            fprintf(csv, "%s%d", j ? " " : "", s->maps[j]);
        }
        fputc('\n', csv);
        fprintf(t, "\n    used by any map: %d large, %d tiles, %d basic\n",
                count(s->used_large, NLARGE), count(s->used_tile, NTILE),
                count(s->used_basic, NBASIC));
        fprintf(t, "    hash %016llx%s", (unsigned long long)s->hash,
                s->identical_to >= 0 ? "" : "\n");
        if (s->identical_to >= 0)
            fprintf(t, "  IDENTICAL to set %d\n",
                    sets[s->identical_to]->id);
        fprintf(t, "    out of range refs (wrapped): %d large->tile, "
                "%d tile->basic\n", s->bad_tile_refs, s->bad_basic_refs);
        fprintf(t, "    basic tile pixels >= 0x40 (not map colours): %d, "
                "%d in used basic tiles", s->high_pixels, nhigh_used);
        if (s->high_pixels)
            fprintf(t, ", colours 0x%02x-0x%02x", s->high_min, s->high_max);
        fputc('\n', t);
        fprintf(t, "    tiles with cycling colours: %d (large tiles: %d)\n",
                ncyc, nlcyc);
        for (g = 0; g < NCYC; ++g) {
            if (!(s->cyc_active & (1 << g)))
                continue;
            fprintf(t, "      %s: ", cyc_names[g]);
            print_ranges(t, s->tile_cyc, NTILE, 1 << g);
            fputc('\n', t);
        }
        fputc('\n', t);

        csv_row("set", id, "large_used", "%d", count(s->used_large, NLARGE));
        csv_row("set", id, "tiles_used", "%d", count(s->used_tile, NTILE));
        csv_row("set", id, "basic_used", "%d", count(s->used_basic, NBASIC));
        csv_row("set", id, "hash", "%016llx", (unsigned long long)s->hash);
        csv_row("set", id, "palette_hash", "%016llx",
                (unsigned long long)s->pal_hash);
        csv_row("set", id, "identical_to", "%d",
                s->identical_to >= 0 ? sets[s->identical_to]->id : -1);
        csv_row("set", id, "tile_refs_out_of_range", "%d", s->bad_tile_refs);
        csv_row("set", id, "basic_refs_out_of_range", "%d",
                s->bad_basic_refs);
        csv_row("set", id, "basic_pixels_not_map_colour", "%d",
                s->high_pixels);
        csv_row("set", id, "used_basic_pixels_not_map_colour", "%d",
                nhigh_used);
        csv_row("set", id, "cycle_groups", "%d", s->cyc_active);
        csv_row("set", id, "tiles_cycling", "%d", ncyc);
        csv_row("set", id, "large_cycling", "%d", nlcyc);
        for (j = 0; j < NTILE; ++j)
            if (s->tile_cyc[j] & s->cyc_active) {
                char tid[32];
                int first = 1;

                xsnprintf(tid, sizeof(tid), "%d/%d", s->id, j);
                fprintf(csv, "tile,%s,cycle,", tid);
                for (g = 0; g < NCYC; ++g)
                    if (s->tile_cyc[j] & s->cyc_active & (1 << g)) {
                        fprintf(csv, "%s%s", first ? "" : "|", cyc_names[g]);
                        first = 0;
                    }
                fputc('\n', csv);
                csv_row("tile", tid, "used", "%d", s->used_tile[j]);
            }
    }
    fprintf(t, "  Cycle groups (map_animate_frame): water 0x09-0x0e "
            "(surface maps), fire\n  0x3c-0x3f (all maps), underground "
            "water 0x31-0x35 (underground maps),\n  lava 0x1c-0x1e (maps 9 "
            "and 13 only). A set lists the groups of the maps\n  that use "
            "it; a tile counts if it contains any colour of an active "
            "group.\n  Colours >= 0x40 in tiles are drawn with the main palette "
            "as loaded at\n  dump time (interface colours), as the engine "
            "would.\n  Tile sets also contain unused entries (tables are "
            "fixed size); all are dumped.\n\n");

    fprintf(t, "Shapes\n------\n");
    fprintf(t, "  %d non-empty of %d, %d frames. Transparent colour 0x%x "
            "is alpha 0.\n  Shape colours are 0x80-0xbf (shapes.pal); "
            "'outline' counts colour 0x00\n  (map colour 0: black in every "
            "tile set), 'foreign' other pixels outside\n  0x80-0xbf "
            "(drawn with the main palette as loaded at dump time).\n\n",
            nshapes, SHAPES_NUM, nframes, SHAPE_TRANSPARENT);
    fprintf(t, "   id      w x h  frames  outline  foreign\n");
    for (i = 0; i < SHAPES_NUM; ++i) {
        ShapeInfo *s = &shapeinfo[i];

        if (!s->frames)
            continue;
        fprintf(t, "  %3d  %4d x %-4d  %d  %7d  %7d\n", i, s->w, s->h,
                s->frames, s->outline, s->foreign);
        xsnprintf(id, sizeof(id), "%d", i);
        csv_row("shape", id, "width", "%d", s->w);
        csv_row("shape", id, "height", "%d", s->h);
        csv_row("shape", id, "frames", "%d", s->frames);
        csv_row("shape", id, "outline_pixels", "%d", s->outline);
        csv_row("shape", id, "foreign_pixels", "%d", s->foreign);
    }

    census_characters(t);

    fprintf(t, "\nPer-map shapes: what is and is not covered\n"
            "------------------------------------------\n"
            "  Covered: characters placed on a map at the start by "
            "characters_pos.h\n  (their shape_id: shapes 6*id..6*id+5, "
            "+6..11 for the composite Balrog,\n  and the horse shape "
            "6*horse..+11 when they ride).\n"
            "  NOT covered: NPCs placed, re-shaped or moved by map scripts "
            "at run time\n  (spot commands), party members who join later, "
            "weapon shapes chosen in\n  combat (shape_get_weapon_shape_id), "
            "and shapes only used by cartoons.\n  So the per-map shape "
            "lists are a lower bound.\n");

    fclose(t);
    fclose(csv);
}


int
main(int argc, char **argv)
{
    int i, j;

    if (argc != 2 || !argv[1][0]) {
        fprintf(stderr, "usage: dumpart <output-dir>\n"
                "  dumps map tiles and character shapes from the game "
                "data (LOTR_DATA)\n  to PNG files plus census.txt/csv. "
                "The output must be outside any\n  git work tree: the "
                "art is Interplay's.\n");
        return 1;
    }

    resolve_path(argv[1], outdir);
    check_outdir(outdir);
    mkdir_p(outdir);
    {
        char maps_dir[PATH_MAX + 8];

        xsnprintf(maps_dir, sizeof(maps_dir), "%s/maps", outdir);
        mkdir_p(maps_dir);
    }

    setenv("SDL_VIDEODRIVER", "dummy", 0);
    setenv("SDL_RENDER_DRIVER", "software", 0);
    setenv("SDL_AUDIODRIVER", "dummy", 0);

    lotr_init();

    for (i = 0; i <= MAX_MAP; ++i) {
        MapInfo *m;
        TileSet *s = NULL;
        int sid;

        if (!game_maps[i][0])
            continue;

        game_load_map(i);
        sid = map_get_tileset_id();

        for (j = 0; j < nsets; ++j)
            if (sets[j]->id == sid)
                s = sets[j];
        if (!s) {
            s = lotr_malloc(sizeof(TileSet));
            memset(s, 0, sizeof(TileSet));
            s->id = sid;
            s->identical_to = -1;
            sets[nsets++] = s;
            printf("tile set %d (first used by map %d)\n", sid, i);
            dump_tileset(s);
            for (j = 0; j < nsets - 1; ++j)
                if (sets[j]->hash == s->hash) {
                    s->identical_to = j;
                    break;
                }
        }
        for (j = 0; s != sets[j]; ++j);

        m = &maps[nmaps++];
        memset(m, 0, sizeof(MapInfo));
        m->map = i;
        m->set = j;
        s->maps[s->nmaps++] = i;
        s->cyc_active |= map_cycles(i);
        census_map(m, s);
        census_map_shapes(m);
        dump_map_layout(i, sid);
    }

    dump_shapes();
    write_census();

    printf("wrote %d basic, %d tile, %d large tile and %d shape PNGs, "
           "%d tile sets, %d maps\nto %s (see census.txt)\n",
           files_written[0], files_written[1], files_written[2],
           files_written[3], nsets, nmaps, outdir);
    printf("wrote the layouts of %d maps to %s/maps\n", maps_written,
           outdir);
    return 0;
}
