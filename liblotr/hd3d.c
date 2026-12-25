/****************************************************************************

    hd3d.c
    HD live 3D characters: rigged models drawn by a small software
    renderer into sprites, for hd.c


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/*
  With HD on, a character whose pack has hd/models/<character>.glb is
  drawn from that model instead of the frame PNGs: posed, animated and
  rendered on the CPU into a sprite every time the frame is presented,
  then drawn by hd.c where the pack frame would go, in the same order.
  No GPU API is used: the sprite is an ordinary streaming texture, so
  this works with every SDL renderer.

  The look is that of the pre-rendered hobbit sprites (Blender: toon
  shading, Freestyle lines, outline and drop shadow, see the constants
  below): an orthographic camera 40 degrees above the ground looking
  north, the picture then leaned left (x' = x - 0.4 y'); 13.5 game pixels
  per metre; three flat light bands from a key light at the lower right
  front; dark brown lines on silhouettes (outer and inner, none on faces
  of materials whose name starts with "noline"); a black outline and a
  soft shadow up-left behind the figure, as the trees' and houses'.

  Model (glTF 2.0 binary): one or more meshes, skinned (4 weights) or
  rigid under a node; base colour texture (PNG or JPEG) or a flat colour
  (emissive if set, else the base colour factor). Units metres, +Y up,
  facing +Z (glTF's front) at rest; "down" on screen is +Z. Clips:
    Walking_<d>, else Walking   one walk cycle from phase 0 (the frame
                                 PNGs' frame 0) over the clip's length
    Idle_<d>, else Idle          played while standing, looped
    Act<n>_<d>, else Act<n>      optional idle actions, n = 1..8 (look
                                 around, stretch...): played once now
                                 and then while standing, see below
  d = 0 up, 1 right, 2 down, 3 left (the clips for one direction may
  differ, e.g. the head turned). The clips should keep the figure in
  place, feet on the ground (y = 0) and centred on the origin.

  hd/models/<character>.json (optional):
    "girth":  [u, r, d, l]   horizontal scale per direction (default 1)
    "height": [u, r, d, l]   vertical scale per direction (default 1)
    "anchor": [[x, y] x 4]   where the origin goes, per direction, in
                             quarter game pixels from the centre of the
                             shape's box (as a 96x96 frame PNG would
                             have it from (48, 48)); default [0, 0]
    "walk_shapes": [u, r, d, l]  shape ids of the walking frames
                                 (default 0, 1, 2, 3)
    "stand_shape": n         shape id of the standing frames, the frame
                             being the direction (default 5)
    "attack_shape": n        shape id of the attack frames, the frame
                             being the direction (default 4)
    "shadow_open": n         leave out what of the shadow is thinner than
                             this (default 3; less for thin limbs)
  Attacks: with clips Attack_<d> (else Attack) the attack shape is drawn
  live too: the clip plays once from its start when the attack begins
  (quick blend in, the normal blend out). Mesh nodes named
  weapon_<bank> (rigid, under the right hand) are weapons, hidden except
  during an attack whose weapon overlay shape (bank + direction, see
  character_draw()) is from that bank; hd.c then leaves the original
  overlay out (hd3d_attack_weapon()). Bank 222 (bare hands) needs no
  node. Without the clip, attacks are left to the PNGs / the original.
  An attack with nothing in hand that has no frame of its own (wolves:
  DrawItem.attack, a walking frame) plays the clip too, to its end.

  Animation is driven by what the draw list says: direction from the
  shape (walking) or frame (standing), the walk cycle's position from
  the game's walking frame and how far into it the frame is (so the
  feet keep to the ground and the in-between frames), Idle on a real
  clock. Turning eases over TURN_MS, walk <-> idle cross-fades over
  BLEND_MS. A figure that stands still (same place, direction and
  shape, the map shown normally: hd3d_set_actions(), not fading) for a
  random ACT_MIN_MS..ACT_MAX_MS (its own deterministic random numbers,
  seeded per instance) cross-fades (ACT_BLEND_MS) into one of its Act
  clips, plays it once and cross-fades back to Idle; any change cuts it
  short with the BLEND_MS blend. Each model on screen keeps its own state, matched frame to
  frame by character and nearest position (generic people share ids).
  A sprite is rendered again only when its pose or size changed.
*/

#include "lotr.h"
#include "hd3d.h"
#include "utils.h"
#include "cgltf.h"
#include "stb_image.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


/* look (the pre-rendered sprites' settings) */
#define ELEV_DEG     40.0f      /* camera elevation */
#define LEAN         0.4f       /* x' = x - LEAN * y' */
#define PPM          13.5f      /* game pixels per metre */
#define KEY_X        0.55f      /* key light, toward it (x' right, */
#define KEY_Y        -0.75f     /* y' up the screen, z' toward the */
#define KEY_Z        0.85f      /* camera) */
#define BAND1        0.3f       /* N.L where the bands change */
#define BAND2        0.75f
#define BAND0_V      0.42f      /* light of the bands (x albedo, linear) */
#define BAND1_V      0.8f
#define BAND2_V      1.12f
#define LINE_RGB     0x3a2010   /* silhouette lines */
#define LINE_W       0.28f      /* line width, game pixels (the sprites' 1.6 at 96
                                   reads thinner after their alpha cut) */
#define LINE_BACK    0.05f      /* lines cover the surface this far */
#define LINE_FRONT   0.15f      /* behind / in front of the edge, metres */
#define OUTLINE_PX   2          /* black outline, pixels at 96 */
#define SHADOW_OFF   3.0f       /* shadow up-left, game pixels */
#define SHADOW_DARK  0.42f      /* how dark, as the trees' */
#define SHADOW_SOFT  0.35f      /* its edge blurred by this, game pixels */
#define SHADOW_OPEN_PX 3        /* shadow opened by this, pixels at 96 */
/* squared radius at k pixels per game pixel of a disc of r pixels at 96
   (4 per game pixel; dx^2 + dy^2 <= r^2 + r, as the sprites' dilate) */
#define PX96(r, k)   ((float)((r) * (r) + (r)) * (k) * (k) / 16.0f)

#define SUPER        2          /* supersampling per axis */
#define MIN_SCALE    4          /* sprite pixels per game pixel */
#define MAX_SCALE    6          /* (the PNG frames are 4; more costs time) */
#define MAX_CANVAS   96         /* game pixels, each way */

#define TURN_MS      120.0
#define BLEND_MS     150.0
#define IDLE_FPS     30.0       /* idle pose changes at most this often */
#define DT_MAX_MS    100.0      /* longer gaps (pauses) count as this */
#define ACT_MIN_MS   6000       /* standing this long, at random, before */
#define ACT_MAX_MS   20000      /* an idle action */
#define MAX_ACTS     8          /* Act1..Act8 */
#define ACT_BLEND_MS 400.0      /* into and out of one, when not cut */
#define ATTACK_IN_MS 60.0       /* blend into an attack */
#define MAX_WEAPONS  8
#define FISTS_BANK   222        /* weapon overlays of bare hands */
#define KEEP_FRAMES  60         /* an instance not drawn in this many HD
                                   frames goes (frames, not time: no map
                                   frames are drawn in a pause) */

#define PI_F         3.14159265f

#define HD3D_CHARACTERS 1024
#define MAX_NODES    1024
#define MAX_PALETTE  255
#define MAX_INSTANCES 64

#define MODEL_NONE   0          /* no file */
#define MODEL_FILE   1          /* file, not loaded yet */
#define MODEL_READY  2
#define MODEL_FAILED 3


typedef struct
{
    float t[3], r[4], s[3];     /* translation, rotation (x y z w), scale */
} Trs;

typedef struct
{
    int node;
    int path;                   /* 0 translation, 1 rotation, 2 scale */
    int n;                      /* keys */
    int step;                   /* STEP interpolation */
    const float *times;
    const float *values;        /* n * (3 or 4) */
} Track;

typedef struct
{
    char name[32];
    float start, length;
    int ntracks;
    Track *tracks;
} Clip;

typedef struct
{
    int tex;                    /* texture index, -1 flat colour */
    int noline;
    Uint32 rgb;                 /* flat colour */
} Material;

typedef struct
{
    int w, h;
    Uint8 *rgb;
} Texture;

typedef struct
{
    int state;
    int nnodes;
    int *parent;
    int *order;                 /* parents first */
    Trs *rest;

    int npal;                   /* matrix palette: joints and rigid nodes */
    int *pal_node;
    float (*pal_ibm)[12];

    int nverts;
    float *pos, *nrm, *uv;      /* uv in texels of the vertex's texture */
    Uint8 *joint;               /* 4 per vertex, palette entries */
    float *weight;              /* 4 per vertex */

    int ntris;
    int *idx;                   /* 3 per triangle */
    Uint8 *tri_mat;

    int nedges;                 /* edges between two triangles */
    int *edge;                  /* 4 per edge: vertices a, b, triangles */

    int nmat;
    Material *mat;
    int ntex;
    Texture *tex;

    int nclips;
    Clip *clips;
    float *pool;                /* animation keys */

    int walk_clip[4], idle_clip[4];
    int nacts;
    int act_clip[MAX_ACTS][4];  /* -1 none for that direction */
    int attack_clip[4];

    int nweapons;               /* weapon_<bank> mesh nodes */
    int weapon_bank[MAX_WEAPONS];
    Uint8 *vert_grp, *tri_grp;  /* 0, or weapon index + 1 */

    float girth[4], height[4], anchor[4][2];
    int walk_shapes[4], stand_shape, attack_shape, shadow_open;
} Model;

typedef struct
{
    int used;
    int character;
    int x, y;                   /* item position last drawn (game px) */
    unsigned frame;             /* hd3d frame last drawn */
    double time;                /* clock when last updated (ms) */

    int dir, from_dir;          /* direction, and the one turned from */
    float turn;                 /* 0..1 of the turn done */
    float yaw, from_yaw, to_yaw;
    float from_anchor[2], from_girth, from_height;
    float walk_w;               /* 1 walking, 0 standing */
    float phase;                /* walk cycle, 0..1 */
    double idle_ms;

    /* idle actions */
    Uint32 rng;
    double quiet_ms;            /* standing still, actions allowed */
    double wait_ms;             /* quiet time before the next one */
    int act;                    /* m->act_clip row playing, -1 none */
    int act_out;                /* fading out: 1 at its end, 2 cut */
    double act_ms;              /* time into it */
    float act_w;                /* its weight */

    /* attack */
    int attacking;              /* the attack shape last drawn */
    double atk_ms;              /* time into the attack clip */
    float atk_w;
    int bite;                   /* it goes on after the game's has ended */
    int bite_weapon;            /* with what */
    int weapon;                 /* bank shown, -1 none */

    /* sprite */
    SDL_Texture *texture;
    int tex_w, tex_h;
    int spr_w, spr_h;           /* part of the texture used */
    float spr_x, spr_y;         /* its top left, game px from the box */
    int scale;                  /* sprite pixels per game pixel */
    float key[24];              /* pose it shows */
    int nkey;
} Instance;


static int enabled = 1;
static int actions_on = 0, fading = 0;
static int next_weapon = -1;            /* hd3d_set_weapon() */
static int indexed = 0;
static Uint8 model_state[HD3D_CHARACTERS];
static Model *models[HD3D_CHARACTERS];
static Instance inst[MAX_INSTANCES];
static unsigned frame_no = 0;
static double now_ms = 0;
static double test_clock = -1;
static int frame_scale = MIN_SCALE;
static float frame_kx = 1, frame_ky = 1;
static int drawn_last = 0, drawn_now = 0;
static int stat_renders = 0;
static double stat_ms = 0;

/* render scratch */
static float *zbuf = NULL;
static int *tbuf = NULL;        /* triangle seen, -1 none */
static float *wbuf = NULL;      /* where in it: weights of a and b */
static Uint32 *cbuf = NULL;
static Uint8 *fbuf = NULL;
static Uint8 *mbuf = NULL;      /* scratch masks, sprite resolution */
static Uint8 *mbuf2 = NULL;
static Uint32 *obuf = NULL;     /* sprite */
static int buf_size = 0, obuf_size = 0;
static float *vx = NULL;        /* projected vertices: x, y, z, light */
static int vx_size = 0;
static Uint8 *front = NULL;     /* triangle faces the camera */
static int front_size = 0;
static int *seed = NULL;        /* line pixels on silhouettes */
static float *seed_z;
static int seed_size = 0;

static Uint8 lut[3][256];       /* toon bands, sRGB in -> sRGB out */
static int lut_ready = 0;

/* fbuf bits */
#define F_COVER   1
#define F_NOLINE  2
#define F_EDGE    4
#define F_LINE    8
#define F_OUTLINE 16


/*
  small maths
*/

/* floor and ceiling to int (floorf is a library call on plain x86-64) */
static int
ifloor(float x)
{
    int i = (int)x;
    return i - (x < (float)i);
}


static int
iceil(float x)
{
    int i = (int)x;
    return i + (x > (float)i);
}

static void
quat_mat(const float *q, const float *s, const float *t, float *m)
{
    float x = q[0], y = q[1], z = q[2], w = q[3];

    m[0] = (1 - 2 * (y * y + z * z)) * s[0];
    m[1] = (2 * (x * y - z * w)) * s[1];
    m[2] = (2 * (x * z + y * w)) * s[2];
    m[3] = t[0];
    m[4] = (2 * (x * y + z * w)) * s[0];
    m[5] = (1 - 2 * (x * x + z * z)) * s[1];
    m[6] = (2 * (y * z - x * w)) * s[2];
    m[7] = t[1];
    m[8] = (2 * (x * z - y * w)) * s[0];
    m[9] = (2 * (y * z + x * w)) * s[1];
    m[10] = (1 - 2 * (x * x + y * y)) * s[2];
    m[11] = t[2];
}


/* o = a b (3x4 affine, row major) */
static void
mat_mul(const float *a, const float *b, float *o)
{
    float r[12];
    int i;

    for (i = 0; i < 3; ++i) {
        const float *ar = a + 4 * i;
        r[4 * i + 0] = ar[0] * b[0] + ar[1] * b[4] + ar[2] * b[8];
        r[4 * i + 1] = ar[0] * b[1] + ar[1] * b[5] + ar[2] * b[9];
        r[4 * i + 2] = ar[0] * b[2] + ar[1] * b[6] + ar[2] * b[10];
        r[4 * i + 3] = ar[0] * b[3] + ar[1] * b[7] + ar[2] * b[11] + ar[3];
    }
    memcpy(o, r, sizeof(r));
}


static void
mat_identity(float *m)
{
    memset(m, 0, 12 * sizeof(float));
    m[0] = m[5] = m[10] = 1;
}


/* 3x3 inverse transpose of a 3x4's linear part, into a 3x4 (no move) */
static void
mat_inverse_transpose(const float *m, float *o)
{
    float a = m[0], b = m[1], c = m[2];
    float d = m[4], e = m[5], f = m[6];
    float g = m[8], h = m[9], i = m[10];
    float det = a * (e * i - f * h) - b * (d * i - f * g)
        + c * (d * h - e * g);

    mat_identity(o);
    if (det == 0)
        return;
    /* inverse transpose = cofactor matrix / det */
    o[0] = (e * i - f * h) / det;
    o[1] = -(d * i - f * g) / det;
    o[2] = (d * h - e * g) / det;
    o[4] = -(b * i - c * h) / det;
    o[5] = (a * i - c * g) / det;
    o[6] = -(a * h - b * g) / det;
    o[8] = (b * f - c * e) / det;
    o[9] = -(a * f - c * d) / det;
    o[10] = (a * e - b * d) / det;
}


static float
srgb_to_linear(float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}


static float
linear_to_srgb(float c)
{
    if (c <= 0)
        return 0;
    if (c >= 1)
        return 1;
    return c <= 0.0031308f ? c * 12.92f
        : 1.055f * powf(c, 1 / 2.4f) - 0.055f;
}


static void
make_lut(void)
{
    static const float band[3] = { BAND0_V, BAND1_V, BAND2_V };
    int b, i;

    for (b = 0; b < 3; ++b)
        for (i = 0; i < 256; ++i)
            lut[b][i] = (Uint8)(255 * linear_to_srgb(
                srgb_to_linear(i / 255.0f) * band[b]) + 0.5f);
    lut_ready = 1;
}


/*
  per-character settings: a tiny reader for the few numbers it needs
*/

/* up to max numbers after "key": (one, or an array, nested arrays
   flattened); how many */
static int
json_numbers(const char *text, const char *key, float *out, int max)
{
    char pat[64];
    const char *p;
    int n = 0, depth = 0;

    snprintf(pat, sizeof(pat), "\"%s\"", key);
    if ((p = strstr(text, pat)) == NULL)
        return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        ++p;
    if (*p++ != ':')
        return 0;
    for (; *p; ++p) {
        if (*p == '[')
            ++depth;
        else if (*p == ']') {
            if (--depth <= 0)
                break;
        } else if (*p == '-' || (*p >= '0' && *p <= '9')) {
            char *end;
            double v = strtod(p, &end);

            if (end == p)
                break;
            if (n < max)
                out[n++] = (float)v;
            p = end - 1;
            if (depth == 0)
                break;
        } else if (depth == 0 && *p != ' ' && *p != '\t' && *p != '\r'
                   && *p != '\n')
            break;
    }
    return n;
}


static char *
read_file(const char *path, long max, long *size)
{
    FILE *f = fopen(path, "rb");
    char *data = NULL;
    long n;

    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && n <= max
        && fseek(f, 0, SEEK_SET) == 0 && (data = malloc(n + 1)) != NULL) {
        if (fread(data, 1, n, f) != (size_t)n) {
            free(data);
            data = NULL;
        } else {
            data[n] = 0;
            *size = n;
        }
    }
    fclose(f);
    return data;
}


static void
read_settings(Model *m, const char *path)
{
    float v[8];
    long size;
    char *text;
    int d, n;

    for (d = 0; d < 4; ++d) {
        m->girth[d] = m->height[d] = 1;
        m->anchor[d][0] = m->anchor[d][1] = 0;
        m->walk_shapes[d] = d;
    }
    m->stand_shape = 5;
    m->attack_shape = 4;
    m->shadow_open = SHADOW_OPEN_PX;
    if ((text = read_file(path, 1 << 16, &size)) == NULL)
        return;
    if ((n = json_numbers(text, "girth", v, 4)) == 4)
        for (d = 0; d < 4; ++d)
            m->girth[d] = v[d];
    if ((n = json_numbers(text, "height", v, 4)) == 4)
        for (d = 0; d < 4; ++d)
            m->height[d] = v[d];
    if ((n = json_numbers(text, "anchor", v, 8)) == 8)
        for (d = 0; d < 4; ++d) {
            m->anchor[d][0] = v[2 * d];
            m->anchor[d][1] = v[2 * d + 1];
        }
    if ((n = json_numbers(text, "walk_shapes", v, 4)) == 4)
        for (d = 0; d < 4; ++d)
            m->walk_shapes[d] = (int)v[d];
    if (json_numbers(text, "stand_shape", v, 1) == 1)
        m->stand_shape = (int)v[0];
    if (json_numbers(text, "attack_shape", v, 1) == 1)
        m->attack_shape = (int)v[0];
    if (json_numbers(text, "shadow_open", v, 1) == 1 && v[0] >= 0
        && v[0] <= SHADOW_OPEN_PX)
        m->shadow_open = (int)v[0];
    for (d = 0; d < 4; ++d)
        if (!(m->girth[d] > 0.05f && m->girth[d] < 20)
            || !(m->height[d] > 0.05f && m->height[d] < 20))
            m->girth[d] = m->height[d] = 1;
    free(text);
}


/*
  loading
*/

static void
model_free(Model *m)
{
    int i;

    if (m == NULL)
        return;
    free(m->parent);
    free(m->order);
    free(m->rest);
    free(m->pal_node);
    free(m->pal_ibm);
    free(m->pos);
    free(m->nrm);
    free(m->uv);
    free(m->joint);
    free(m->weight);
    free(m->idx);
    free(m->tri_mat);
    free(m->vert_grp);
    free(m->tri_grp);
    free(m->edge);
    free(m->mat);
    for (i = 0; i < m->ntex; ++i)
        free(m->tex[i].rgb);
    free(m->tex);
    for (i = 0; i < m->nclips; ++i)
        free(m->clips[i].tracks);
    free(m->clips);
    free(m->pool);
    free(m);
}


/* a palette entry for node with inverse bind matrix ibm (NULL: none) */
static int
palette_add(Model *m, int node, const float *ibm16)
{
    float *o;

    if (m->npal >= MAX_PALETTE)
        return -1;
    m->pal_node[m->npal] = node;
    o = m->pal_ibm[m->npal];
    if (ibm16) {
        /* glTF matrices are column major */
        int r, c;
        for (r = 0; r < 3; ++r)
            for (c = 0; c < 4; ++c)
                o[4 * r + c] = ibm16[4 * c + r];
    } else
        mat_identity(o);
    return m->npal++;
}


static int
load_textures(Model *m, cgltf_data *d)
{
    int i;

    m->ntex = (int)d->images_count;
    if (m->ntex == 0)
        return 1;
    if ((m->tex = calloc(m->ntex, sizeof(Texture))) == NULL)
        return 0;
    for (i = 0; i < m->ntex; ++i) {
        const cgltf_image *img = &d->images[i];
        const Uint8 *p;
        int w, h, n;

        if (img->buffer_view == NULL || img->buffer_view->size > 0x7fffffff
            || (p = cgltf_buffer_view_data(img->buffer_view)) == NULL)
            continue;
        m->tex[i].rgb = stbi_load_from_memory(p, (int)img->buffer_view->size,
                                              &w, &h, &n, 3);
        if (m->tex[i].rgb == NULL) {
            fprintf(stderr, "lotr: hd: model texture %d: %s\n", i,
                    stbi_failure_reason());
            continue;
        }
        m->tex[i].w = w;
        m->tex[i].h = h;
    }
    return 1;
}


static Uint32
flat_colour(const float *rgb)
{
    return (Uint32)(255 * linear_to_srgb(rgb[0]) + 0.5f) << 16
        | (Uint32)(255 * linear_to_srgb(rgb[1]) + 0.5f) << 8
        | (Uint32)(255 * linear_to_srgb(rgb[2]) + 0.5f);
}


static int
load_materials(Model *m, cgltf_data *d)
{
    int i;

    m->nmat = (int)d->materials_count + 1;     /* last: none given */
    if ((m->mat = calloc(m->nmat, sizeof(Material))) == NULL)
        return 0;
    for (i = 0; i < m->nmat; ++i) {
        Material *mt = &m->mat[i];

        mt->tex = -1;
        mt->rgb = 0xb0b0b0;
        if (i == m->nmat - 1)
            break;
        {
            const cgltf_material *cm = &d->materials[i];
            const float *e = cm->emissive_factor;

            mt->noline = cm->name != NULL
                && strncmp(cm->name, "noline", 6) == 0;
            if (cm->has_pbr_metallic_roughness) {
                const cgltf_texture *t =
                    cm->pbr_metallic_roughness.base_color_texture.texture;
                mt->rgb = flat_colour(cm->pbr_metallic_roughness
                                      .base_color_factor);
                if (t != NULL && t->image != NULL) {
                    int k = (int)cgltf_image_index(d, t->image);
                    if (k >= 0 && k < m->ntex && m->tex[k].rgb != NULL)
                        mt->tex = k;
                }
            }
            if (mt->tex < 0 && (e[0] > 0 || e[1] > 0 || e[2] > 0))
                mt->rgb = flat_colour(e);
            /* flat colours are details (eyes): no lines round them */
            if (mt->tex < 0)
                mt->noline = 1;
        }
    }
    return 1;
}


/* nodes, rest transforms, drawing order */
static int
load_nodes(Model *m, cgltf_data *d)
{
    int i, n, done, changed;
    Uint8 *in;

    n = m->nnodes = (int)d->nodes_count;
    if (n <= 0 || n > MAX_NODES)
        return 0;
    m->parent = malloc(n * sizeof(int));
    m->order = malloc(n * sizeof(int));
    m->rest = malloc(n * sizeof(Trs));
    in = calloc(n, 1);
    if (m->parent == NULL || m->order == NULL || m->rest == NULL
        || in == NULL) {
        free(in);
        return 0;
    }
    for (i = 0; i < n; ++i) {
        const cgltf_node *nd = &d->nodes[i];
        Trs *r = &m->rest[i];

        m->parent[i] = nd->parent ? (int)cgltf_node_index(d, nd->parent) : -1;
        r->t[0] = r->t[1] = r->t[2] = 0;
        r->r[0] = r->r[1] = r->r[2] = 0;
        r->r[3] = 1;
        r->s[0] = r->s[1] = r->s[2] = 1;
        if (nd->has_matrix) {
            const float *mm = nd->matrix;
            float sx = sqrtf(mm[0] * mm[0] + mm[1] * mm[1] + mm[2] * mm[2]);
            float sy = sqrtf(mm[4] * mm[4] + mm[5] * mm[5] + mm[6] * mm[6]);
            float sz = sqrtf(mm[8] * mm[8] + mm[9] * mm[9] + mm[10] * mm[10]);
            float a, b, c, e, f, g, h, k, l, tr;

            r->t[0] = mm[12];
            r->t[1] = mm[13];
            r->t[2] = mm[14];
            if (sx > 0 && sy > 0 && sz > 0) {
                r->s[0] = sx;
                r->s[1] = sy;
                r->s[2] = sz;
                /* rotation rows from the normalised columns */
                a = mm[0] / sx; e = mm[4] / sy; h = mm[8] / sz;
                b = mm[1] / sx; f = mm[5] / sy; k = mm[9] / sz;
                c = mm[2] / sx; g = mm[6] / sy; l = mm[10] / sz;
                tr = a + f + l;
                if (tr > 0) {
                    float s = sqrtf(tr + 1) * 2;
                    r->r[3] = s / 4;
                    r->r[0] = (g - k) / s;
                    r->r[1] = (h - c) / s;
                    r->r[2] = (b - e) / s;
                } else if (a > f && a > l) {
                    float s = sqrtf(1 + a - f - l) * 2;
                    r->r[3] = (g - k) / s;
                    r->r[0] = s / 4;
                    r->r[1] = (e + b) / s;
                    r->r[2] = (h + c) / s;
                } else if (f > l) {
                    float s = sqrtf(1 + f - a - l) * 2;
                    r->r[3] = (h - c) / s;
                    r->r[0] = (e + b) / s;
                    r->r[1] = s / 4;
                    r->r[2] = (k + g) / s;
                } else {
                    float s = sqrtf(1 + l - a - f) * 2;
                    r->r[3] = (b - e) / s;
                    r->r[0] = (h + c) / s;
                    r->r[1] = (k + g) / s;
                    r->r[2] = s / 4;
                }
            }
        } else {
            if (nd->has_translation)
                memcpy(r->t, nd->translation, sizeof(r->t));
            if (nd->has_rotation)
                memcpy(r->r, nd->rotation, sizeof(r->r));
            if (nd->has_scale)
                memcpy(r->s, nd->scale, sizeof(r->s));
        }
    }
    /* parents before children */
    done = 0;
    do {
        changed = 0;
        for (i = 0; i < n; ++i)
            if (!in[i] && (m->parent[i] < 0 || in[m->parent[i]])) {
                in[i] = 1;
                m->order[done++] = i;
                changed = 1;
            }
    } while (changed && done < n);
    free(in);
    return done == n;
}


/* is node i in the scene drawn? */
static int
node_in_scene(cgltf_data *d, int i)
{
    const cgltf_scene *sc = d->scene ? d->scene
        : d->scenes_count ? &d->scenes[0] : NULL;
    const cgltf_node *nd = &d->nodes[i];
    size_t k;

    if (sc == NULL)
        return 1;
    while (nd->parent)
        nd = nd->parent;
    for (k = 0; k < sc->nodes_count; ++k)
        if (sc->nodes[k] == nd)
            return 1;
    return 0;
}


/* every triangle primitive of every mesh node */
static int
load_meshes(Model *m, cgltf_data *d)
{
    int pass, i, skin_base[64];
    size_t p, a, k;

    /* pass 0 counts, pass 1 fills */
    for (pass = 0; pass < 2; ++pass) {
        int nv = 0, nt = 0;

        for (i = 0; i < 64; ++i)
            skin_base[i] = -1;
        m->npal = 0;
        for (i = 0; i < m->nnodes; ++i) {
            const cgltf_node *nd = &d->nodes[i];
            int rigid = -1, sbase = -1, grp = 0, bank;

            if (nd->mesh == NULL || !node_in_scene(d, i))
                continue;
            if (pass == 1 && nd->skin == NULL && nd->name
                && sscanf(nd->name, "weapon_%d", &bank) == 1
                && m->nweapons < MAX_WEAPONS) {
                m->weapon_bank[m->nweapons++] = bank;
                grp = m->nweapons;
            }
            if (nd->skin) {
                int si = (int)cgltf_skin_index(d, nd->skin);

                if (si < 0 || si >= 64)
                    continue;
                if (skin_base[si] < 0) {
                    skin_base[si] = m->npal;
                    for (k = 0; k < nd->skin->joints_count; ++k) {
                        float ibm[16];
                        int ok = nd->skin->inverse_bind_matrices != NULL
                            && cgltf_accessor_read_float(
                                nd->skin->inverse_bind_matrices, k, ibm, 16);

                        if (pass == 0) {
                            if (++m->npal > MAX_PALETTE)
                                return 0;
                        } else if (palette_add(m, (int)cgltf_node_index(
                                       d, nd->skin->joints[k]),
                                               ok ? ibm : NULL) < 0)
                            return 0;
                    }
                }
                sbase = skin_base[si];
            } else {
                if (pass == 0) {
                    if (++m->npal > MAX_PALETTE)
                        return 0;
                    rigid = m->npal - 1;
                } else if ((rigid = palette_add(m, i, NULL)) < 0)
                    return 0;
            }

            for (p = 0; p < nd->mesh->primitives_count; ++p) {
                const cgltf_primitive *pr = &nd->mesh->primitives[p];
                const cgltf_accessor *pos = NULL, *nrm = NULL, *uv = NULL,
                    *jn = NULL, *wt = NULL;
                int count, ntri, mat;

                if (pr->type != cgltf_primitive_type_triangles)
                    continue;
                for (a = 0; a < pr->attributes_count; ++a) {
                    const cgltf_attribute *at = &pr->attributes[a];

                    if (at->type == cgltf_attribute_type_position)
                        pos = at->data;
                    else if (at->type == cgltf_attribute_type_normal)
                        nrm = at->data;
                    else if (at->type == cgltf_attribute_type_texcoord
                             && at->index == 0)
                        uv = at->data;
                    else if (at->type == cgltf_attribute_type_joints
                             && at->index == 0)
                        jn = at->data;
                    else if (at->type == cgltf_attribute_type_weights
                             && at->index == 0)
                        wt = at->data;
                }
                if (pos == NULL || pos->count == 0 || pos->count > 1000000)
                    continue;
                count = (int)pos->count;
                ntri = pr->indices ? (int)(pr->indices->count / 3)
                    : count / 3;
                if (ntri > 1000000 || nv + count > 2000000)
                    return 0;
                mat = pr->material ? (int)cgltf_material_index(d, pr->material)
                    : m->nmat - 1;
                if (mat < 0 || mat >= m->nmat)
                    mat = m->nmat - 1;
                if (pass == 1) {
                    int v;

                    for (v = 0; v < count; ++v) {
                        float *P = m->pos + 3 * (nv + v);
                        float *N = m->nrm + 3 * (nv + v);
                        float *T = m->uv + 2 * (nv + v);
                        Uint8 *J = m->joint + 4 * (nv + v);
                        float *W = m->weight + 4 * (nv + v);
                        cgltf_uint ji[4];
                        float sum;
                        int j;

                        if (!cgltf_accessor_read_float(pos, v, P, 3))
                            P[0] = P[1] = P[2] = 0;
                        if (nrm == NULL
                            || !cgltf_accessor_read_float(nrm, v, N, 3)) {
                            N[0] = N[2] = 0;
                            N[1] = 1;
                        }
                        if (uv == NULL
                            || !cgltf_accessor_read_float(uv, v, T, 2))
                            T[0] = T[1] = 0;
                        /* in texels of the material's texture */
                        if (m->mat[mat].tex >= 0) {
                            T[0] *= m->tex[m->mat[mat].tex].w;
                            T[1] *= m->tex[m->mat[mat].tex].h;
                        }
                        if (!(T[0] > -1e6f && T[0] < 1e6f
                              && T[1] > -1e6f && T[1] < 1e6f))
                            T[0] = T[1] = 0;
                        if (sbase >= 0 && jn != NULL && wt != NULL
                            && cgltf_accessor_read_uint(jn, v, ji, 4)
                            && cgltf_accessor_read_float(wt, v, W, 4)) {
                            sum = 0;
                            for (j = 0; j < 4; ++j) {
                                if (ji[j] >= nd->skin->joints_count
                                    || !(W[j] > 0))
                                    W[j] = 0, ji[j] = 0;
                                J[j] = (Uint8)(sbase + ji[j]);
                                sum += W[j];
                            }
                            if (sum > 0)
                                for (j = 0; j < 4; ++j)
                                    W[j] /= sum;
                            else
                                W[0] = 1;
                        } else {
                            for (j = 0; j < 4; ++j) {
                                J[j] = (Uint8)(rigid >= 0 ? rigid
                                               : sbase >= 0 ? sbase : 0);
                                W[j] = j == 0;
                            }
                        }
                        m->vert_grp[nv + v] = (Uint8)grp;
                    }
                    for (v = 0; v < ntri; ++v) {
                        int *I = m->idx + 3 * (nt + v);
                        int j;

                        for (j = 0; j < 3; ++j) {
                            size_t q = pr->indices
                                ? cgltf_accessor_read_index(pr->indices,
                                                            3 * v + j)
                                : (size_t)(3 * v + j);
                            I[j] = nv + (q < (size_t)count ? (int)q : 0);
                        }
                        m->tri_mat[nt + v] = (Uint8)(mat < 255 ? mat : 255);
                        m->tri_grp[nt + v] = (Uint8)grp;
                    }
                }
                nv += count;
                nt += ntri;
            }
        }
        if (pass == 0) {
            if (nv == 0 || nt == 0 || m->nmat > 255)
                return 0;
            m->nverts = nv;
            m->ntris = nt;
            m->pos = malloc(nv * 3 * sizeof(float));
            m->nrm = malloc(nv * 3 * sizeof(float));
            m->uv = malloc(nv * 2 * sizeof(float));
            m->joint = malloc(nv * 4);
            m->weight = malloc(nv * 4 * sizeof(float));
            m->idx = malloc(nt * 3 * sizeof(int));
            m->tri_mat = malloc(nt);
            m->vert_grp = malloc(nv);
            m->tri_grp = malloc(nt);
            m->pal_node = malloc(m->npal * sizeof(int));
            m->pal_ibm = malloc(m->npal * sizeof(*m->pal_ibm));
            if (!m->pos || !m->nrm || !m->uv || !m->joint || !m->weight
                || !m->idx || !m->tri_mat || !m->pal_node || !m->pal_ibm
                || !m->vert_grp || !m->tri_grp)
                return 0;
        }
    }
    return 1;
}


static int
load_clips(Model *m, cgltf_data *d)
{
    size_t a, c, total = 0;
    float *pool;
    int d4, n;

    for (a = 0; a < d->animations_count; ++a)
        for (c = 0; c < d->animations[a].channels_count; ++c) {
            const cgltf_animation_channel *ch = &d->animations[a].channels[c];

            if (ch->sampler == NULL || ch->sampler->input == NULL
                || ch->sampler->output == NULL)
                continue;
            total += ch->sampler->input->count
                + cgltf_num_components(ch->sampler->output->type)
                * ch->sampler->output->count;
        }
    if (total > 50000000)
        return 0;
    m->nclips = (int)d->animations_count;
    if (m->nclips == 0)
        goto names;
    m->clips = calloc(m->nclips, sizeof(Clip));
    m->pool = pool = malloc((total + 1) * sizeof(float));
    if (m->clips == NULL || pool == NULL)
        return 0;
    for (a = 0; a < d->animations_count; ++a) {
        const cgltf_animation *an = &d->animations[a];
        Clip *cl = &m->clips[a];
        float t0 = 1e30f, t1 = -1e30f;

        snprintf(cl->name, sizeof(cl->name), "%s", an->name ? an->name : "");
        cl->tracks = calloc(an->channels_count + 1, sizeof(Track));
        if (cl->tracks == NULL)
            return 0;
        for (c = 0; c < an->channels_count; ++c) {
            const cgltf_animation_channel *ch = &an->channels[c];
            const cgltf_animation_sampler *s = ch->sampler;
            Track *tr = &cl->tracks[cl->ntracks];
            int comps, n, k, cubic;
            float *tv, *vv;

            if (s == NULL || s->input == NULL || s->output == NULL
                || ch->target_node == NULL)
                continue;
            if (ch->target_path == cgltf_animation_path_type_translation)
                tr->path = 0, comps = 3;
            else if (ch->target_path == cgltf_animation_path_type_rotation)
                tr->path = 1, comps = 4;
            else if (ch->target_path == cgltf_animation_path_type_scale)
                tr->path = 2, comps = 3;
            else
                continue;
            n = (int)s->input->count;
            cubic = s->interpolation == cgltf_interpolation_type_cubic_spline;
            if (n <= 0 || cgltf_num_components(s->output->type)
                != (size_t)comps
                || s->output->count != (size_t)n * (cubic ? 3 : 1))
                continue;
            tv = pool;
            vv = pool + n;
            for (k = 0; k < n; ++k) {
                if (!cgltf_accessor_read_float(s->input, k, tv + k, 1))
                    tv[k] = 0;
                if (!cgltf_accessor_read_float(s->output,
                                               cubic ? 3 * k + 1 : k,
                                               vv + comps * k, comps))
                    memset(vv + comps * k, 0, comps * sizeof(float));
                if (k > 0 && !(tv[k] >= tv[k - 1]))
                    tv[k] = tv[k - 1];
            }
            pool += (size_t)n * (comps + 1);
            tr->node = (int)cgltf_node_index(d, ch->target_node);
            tr->n = n;
            tr->step = s->interpolation == cgltf_interpolation_type_step;
            tr->times = tv;
            tr->values = vv;
            if (tv[0] < t0)
                t0 = tv[0];
            if (tv[n - 1] > t1)
                t1 = tv[n - 1];
            cl->ntracks++;
        }
        cl->start = cl->ntracks ? t0 : 0;
        cl->length = cl->ntracks && t1 > t0 ? t1 - t0 : 0;
    }

  names:
    for (d4 = 0; d4 < 4; ++d4) {
        static const char *base[2] = { "Walking", "Idle" };
        int *dst[2];
        int b, i;

        dst[0] = &m->walk_clip[d4];
        dst[1] = &m->idle_clip[d4];
        for (b = 0; b < 2; ++b) {
            char name[32];

            *dst[b] = -1;
            snprintf(name, sizeof(name), "%s_%d", base[b], d4);
            for (i = 0; i < m->nclips && *dst[b] < 0; ++i)
                if (!strcmp(m->clips[i].name, name))
                    *dst[b] = i;
            for (i = 0; i < m->nclips && *dst[b] < 0; ++i)
                if (!strcmp(m->clips[i].name, base[b]))
                    *dst[b] = i;
        }
    }
    for (d4 = 0; d4 < 4; ++d4) {
        char name[32];
        int i;

        m->attack_clip[d4] = -1;
        snprintf(name, sizeof(name), "Attack_%d", d4);
        for (i = 0; i < m->nclips && m->attack_clip[d4] < 0; ++i)
            if (!strcmp(m->clips[i].name, name))
                m->attack_clip[d4] = i;
        for (i = 0; i < m->nclips && m->attack_clip[d4] < 0; ++i)
            if (!strcmp(m->clips[i].name, "Attack"))
                m->attack_clip[d4] = i;
    }
    m->nacts = 0;
    for (n = 1; n <= MAX_ACTS; ++n) {
        int *row = m->act_clip[m->nacts], any = 0, i;

        for (d4 = 0; d4 < 4; ++d4) {
            char name[32], plain[32];

            row[d4] = -1;
            snprintf(name, sizeof(name), "Act%d_%d", n, d4);
            snprintf(plain, sizeof(plain), "Act%d", n);
            for (i = 0; i < m->nclips && row[d4] < 0; ++i)
                if (!strcmp(m->clips[i].name, name))
                    row[d4] = i;
            for (i = 0; i < m->nclips && row[d4] < 0; ++i)
                if (!strcmp(m->clips[i].name, plain))
                    row[d4] = i;
            if (row[d4] >= 0 && m->clips[row[d4]].length > 0)
                any = 1;
            else
                row[d4] = -1;
        }
        if (any)
            ++m->nacts;
    }
    return 1;
}


/* weld vertices by position, then pair the triangles sharing each edge
   (silhouettes are where one faces the camera and the other not) */
typedef struct
{
    float p[3];
    int i;
} Weld;

static int
weld_cmp(const void *a, const void *b)
{
    const Weld *v = a, *w = b;
    int i;

    for (i = 0; i < 3; ++i)
        if (v->p[i] != w->p[i])
            return v->p[i] < w->p[i] ? -1 : 1;
    return v->i - w->i;
}

typedef struct
{
    Uint64 key;
    int tri, a, b;
} EdgeKey;

static int
edge_cmp(const void *a, const void *b)
{
    const EdgeKey *p = a, *q = b;

    if (p->key != q->key)
        return p->key < q->key ? -1 : 1;
    return p->tri - q->tri;
}

static int
build_edges(Model *m)
{
    Weld *sorted = malloc(m->nverts * sizeof(Weld));
    int *canon = malloc(m->nverts * sizeof(int));
    EdgeKey *ek = malloc((size_t)m->ntris * 3 * sizeof(EdgeKey));
    int i, j, n = m->ntris * 3, ne = 0;

    if (sorted == NULL || canon == NULL || ek == NULL)
        goto fail;
    for (i = 0; i < m->nverts; ++i) {
        memcpy(sorted[i].p, m->pos + 3 * i, sizeof(sorted[i].p));
        sorted[i].i = i;
    }
    qsort(sorted, m->nverts, sizeof(Weld), weld_cmp);
    for (i = 0; i < m->nverts; ++i) {
        const Weld *v = &sorted[i], *u = v - 1;

        canon[v->i] = i > 0 && u->p[0] == v->p[0] && u->p[1] == v->p[1]
            && u->p[2] == v->p[2] ? canon[u->i] : v->i;
    }
    for (i = 0; i < m->ntris; ++i)
        for (j = 0; j < 3; ++j) {
            int a = m->idx[3 * i + j], b = m->idx[3 * i + (j + 1) % 3];
            Uint32 ca = (Uint32)canon[a], cb = (Uint32)canon[b];
            EdgeKey *e = &ek[3 * i + j];

            e->key = ca < cb ? (Uint64)ca << 32 | cb : (Uint64)cb << 32 | ca;
            e->tri = i;
            e->a = a;
            e->b = b;
        }
    qsort(ek, n, sizeof(EdgeKey), edge_cmp);
    if ((m->edge = malloc((size_t)n * 4 * sizeof(int))) == NULL)
        goto fail;
    for (i = 0; i + 1 < n; ++i)
        if (ek[i].key == ek[i + 1].key && ek[i].tri != ek[i + 1].tri) {
            int *e = m->edge + 4 * ne++;

            e[0] = ek[i].a;
            e[1] = ek[i].b;
            e[2] = ek[i].tri;
            e[3] = ek[i + 1].tri;
        }
    m->nedges = ne;
    free(sorted);
    free(canon);
    free(ek);
    return 1;

  fail:
    free(sorted);
    free(canon);
    free(ek);
    return 0;
}


static Model *
model_load(int c)
{
    char path[1200];
    cgltf_options opt;
    cgltf_data *d = NULL;
    cgltf_result r;
    Model *m;
    char *data;
    long size = 0;
    const char *why = "cannot read the file";

    snprintf(path, sizeof(path), "%s/models/%d.glb", lotr_hd_directory(), c);
    if ((m = calloc(1, sizeof(Model))) == NULL)
        return NULL;
    data = read_file(path, 256L << 20, &size);
    memset(&opt, 0, sizeof(opt));
    if (data == NULL)
        goto fail;
    why = "not a valid glTF file";
    if ((r = cgltf_parse(&opt, data, (cgltf_size)size, &d))
        != cgltf_result_success)
        goto fail;
    why = "its data cannot be read";
    if ((r = cgltf_load_buffers(&opt, d, path)) != cgltf_result_success)
        goto fail;
    why = "invalid glTF data";
    if ((r = cgltf_validate(d)) != cgltf_result_success)
        goto fail;
    why = "out of memory or unusable data";
    if (!load_textures(m, d) || !load_materials(m, d) || !load_nodes(m, d)
        || !load_meshes(m, d) || !load_clips(m, d) || !build_edges(m))
        goto fail;
    cgltf_free(d);
    free(data);
    snprintf(path, sizeof(path), "%s/models/%d.json", lotr_hd_directory(), c);
    read_settings(m, path);
    fprintf(stderr, "lotr: hd: model %d: %d triangles, %d clips\n", c,
            m->ntris, m->nclips);
    return m;

  fail:
    fprintf(stderr, "lotr: hd: model %s not used: %s\n", path, why);
    if (d)
        cgltf_free(d);
    free(data);
    model_free(m);
    return NULL;
}


static void
index_models(void)
{
    char dir[1100];
    DIR *dd;
    struct dirent *e;
    int count = 0;

    indexed = 1;
    memset(model_state, 0, sizeof(model_state));
    snprintf(dir, sizeof(dir), "%s/models", lotr_hd_directory());
    if ((dd = opendir(dir)) == NULL)
        return;
    while ((e = readdir(dd)) != NULL) {
        const char *p = e->d_name;
        int n = 0, digits = 0;

        if (p[0] == '0' && p[1] != '.')
            continue;           /* no leading zeros */
        for (; *p >= '0' && *p <= '9' && digits < 5; ++p, ++digits)
            n = n * 10 + (*p - '0');
        if (digits && strcmp(p, ".glb") == 0 && n < HD3D_CHARACTERS) {
            model_state[n] = MODEL_FILE;
            ++count;
        }
    }
    closedir(dd);
    fprintf(stderr, "lotr: hd: %d models in %s\n", count, dir);
}


/*
  A model takes some 30 ms to load, much of a game frame. Those of people
  just outside the window (list->near) are loaded one at a time by a thread
  of their own, which touches nothing here but its Model.
*/
static SDL_Thread *ahead = NULL;
static int ahead_id;
static Model *ahead_model;
static SDL_atomic_t ahead_done;

static int SDLCALL
ahead_load(void *unused)
{
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    ahead_model = model_load(ahead_id);
    SDL_AtomicSet(&ahead_done, 1);
    return 0;
}


/* take what the thread loaded, waiting for it if need be */
static void
ahead_take(void)
{
    if (ahead == NULL)
        return;
    SDL_WaitThread(ahead, NULL);
    ahead = NULL;
    models[ahead_id] = ahead_model;
    model_state[ahead_id] = ahead_model ? MODEL_READY : MODEL_FAILED;
    ahead_model = NULL;
}


void
hd3d_ahead(const int *ids, int n)
{
    int i;

    if (!enabled || !indexed)
        return;
    if (ahead != NULL && SDL_AtomicGet(&ahead_done))
        ahead_take();
    for (i = 0; i < n && ahead == NULL; ++i) {
        if (ids[i] < 0 || ids[i] >= HD3D_CHARACTERS
            || model_state[ids[i]] != MODEL_FILE)
            continue;
        ahead_id = ids[i];
        SDL_AtomicSet(&ahead_done, 0);
        ahead = SDL_CreateThread(ahead_load, "hd model", NULL);
        if (ahead == NULL)
            return;             /* loaded when it is drawn */
    }
}


static Model *
model_get(int c)
{
    if (c < 0 || c >= HD3D_CHARACTERS)
        return NULL;
    if (!indexed)
        index_models();
    if (ahead != NULL && ahead_id == c)
        ahead_take();
    if (model_state[c] == MODEL_FILE) {
        models[c] = model_load(c);
        model_state[c] = models[c] ? MODEL_READY : MODEL_FAILED;
    }
    return model_state[c] == MODEL_READY ? models[c] : NULL;
}


/*
  posing
*/

/* a track's value at time t */
static void
track_sample(const Track *tr, float t, float *out)
{
    int comps = tr->path == 1 ? 4 : 3;
    int lo = 0, hi = tr->n - 1, i;
    const float *a, *b;
    float f;

    if (t <= tr->times[0] || tr->n == 1) {
        memcpy(out, tr->values, comps * sizeof(float));
        return;
    }
    if (t >= tr->times[hi]) {
        memcpy(out, tr->values + comps * hi, comps * sizeof(float));
        return;
    }
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (tr->times[mid] <= t)
            lo = mid;
        else
            hi = mid;
    }
    a = tr->values + comps * lo;
    b = tr->values + comps * hi;
    f = tr->times[hi] > tr->times[lo]
        ? (t - tr->times[lo]) / (tr->times[hi] - tr->times[lo]) : 0;
    if (tr->step)
        f = 0;
    if (comps == 4) {
        float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
        float sb = dot < 0 ? -1.0f : 1.0f, len;

        for (i = 0; i < 4; ++i)
            out[i] = a[i] * (1 - f) + sb * b[i] * f;
        len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]
                    + out[3] * out[3]);
        if (len > 0)
            for (i = 0; i < 4; ++i)
                out[i] /= len;
    } else
        for (i = 0; i < 3; ++i)
            out[i] = a[i] * (1 - f) + b[i] * f;
}


/* scratch pose */
static Trs *pose_acc = NULL, *pose_one = NULL;
static float (*node_world)[12] = NULL;
static float (*pal_pos)[12] = NULL, (*pal_nrm)[12] = NULL;
static int pose_size = 0, pal_size = 0;

static int
pose_buffers(const Model *m)
{
    if (m->nnodes > pose_size) {
        free(pose_acc);
        free(pose_one);
        free(node_world);
        pose_acc = malloc(m->nnodes * sizeof(Trs));
        pose_one = malloc(m->nnodes * sizeof(Trs));
        node_world = malloc(m->nnodes * sizeof(*node_world));
        pose_size = pose_acc && pose_one && node_world ? m->nnodes : 0;
        if (!pose_size)
            return 0;
    }
    if (m->npal > pal_size) {
        free(pal_pos);
        free(pal_nrm);
        pal_pos = malloc(m->npal * sizeof(*pal_pos));
        pal_nrm = malloc(m->npal * sizeof(*pal_nrm));
        pal_size = pal_pos && pal_nrm ? m->npal : 0;
        if (!pal_size)
            return 0;
    }
    return 1;
}


/* node transforms from clips (index, time in s, weight); -1 clips are
   the rest pose */
static void
pose_blend(const Model *m, const int *clip, const float *time,
           const float *weight, int n)
{
    int i, k, j;
    float total = 0;

    memset(pose_acc, 0, m->nnodes * sizeof(Trs));
    for (k = 0; k < n; ++k) {
        const Clip *cl;

        if (weight[k] <= 0)
            continue;
        total += weight[k];
        memcpy(pose_one, m->rest, m->nnodes * sizeof(Trs));
        if (clip[k] >= 0 && clip[k] < m->nclips) {
            cl = &m->clips[clip[k]];
            for (i = 0; i < cl->ntracks; ++i) {
                const Track *tr = &cl->tracks[i];
                Trs *o = &pose_one[tr->node];

                track_sample(tr, time[k], tr->path == 0 ? o->t
                             : tr->path == 1 ? o->r : o->s);
            }
        }
        for (i = 0; i < m->nnodes; ++i) {
            Trs *a = &pose_acc[i];
            const Trs *b = &pose_one[i];
            const float *ref = m->rest[i].r;
            float w = weight[k];
            float sg = ref[0] * b->r[0] + ref[1] * b->r[1] + ref[2] * b->r[2]
                + ref[3] * b->r[3] < 0 ? -w : w;

            for (j = 0; j < 3; ++j) {
                a->t[j] += w * b->t[j];
                a->s[j] += w * b->s[j];
            }
            for (j = 0; j < 4; ++j)
                a->r[j] += sg * b->r[j];
        }
    }
    if (total <= 0) {
        memcpy(pose_acc, m->rest, m->nnodes * sizeof(Trs));
        return;
    }
    for (i = 0; i < m->nnodes; ++i) {
        Trs *a = &pose_acc[i];
        float len = sqrtf(a->r[0] * a->r[0] + a->r[1] * a->r[1]
                          + a->r[2] * a->r[2] + a->r[3] * a->r[3]);

        for (j = 0; j < 3; ++j) {
            a->t[j] /= total;
            a->s[j] /= total;
        }
        if (len > 0)
            for (j = 0; j < 4; ++j)
                a->r[j] /= len;
        else
            memcpy(a->r, m->rest[i].r, sizeof(a->r));
    }
}


/*
  rendering
*/

static int
render_buffers(int n, int nout)
{
    if (n > buf_size) {
        free(zbuf);
        free(tbuf);
        free(wbuf);
        free(cbuf);
        free(fbuf);
        zbuf = malloc(n * sizeof(float));
        tbuf = malloc(n * sizeof(int));
        wbuf = malloc(n * 2 * sizeof(float));
        cbuf = malloc(n * sizeof(Uint32));
        fbuf = malloc(n);
        buf_size = zbuf && tbuf && wbuf && cbuf && fbuf ? n : 0;
        if (!buf_size)
            return 0;
    }
    if (nout > obuf_size) {
        free(obuf);
        free(mbuf);
        free(mbuf2);
        obuf = malloc(nout * sizeof(Uint32));
        mbuf = malloc(nout);
        mbuf2 = malloc(nout);
        obuf_size = obuf && mbuf && mbuf2 ? nout : 0;
        if (!obuf_size)
            return 0;
    }
    return 1;
}


/* half widths of a disc of radius sqrt(rr), rows -ri..ri; ri */
static int
disc(float rr, int *half, int max)
{
    int ri = (int)sqrtf(rr), dy;

    if (ri > max)
        ri = max;
    for (dy = -ri; dy <= ri; ++dy) {
        float h = rr - (float)(dy * dy);
        half[dy + ri] = h >= 0 ? (int)sqrtf(h) : -1;
    }
    return ri;
}


/* set bit in m (w x h) over a disc of radius sqrt(rr) round every pixel with
   bit `from` that has a 4-neighbour without it (outside counts as with) */
static void
stamp(Uint8 *m, int w, int h, Uint8 from, Uint8 bit, float rr)
{
    int half[129];
    int ri = disc(rr, half, 64);
    int x, y, dy;

    for (y = 0; y < h; ++y) {
        const Uint8 *row = m + y * w;

        for (x = 0; x < w; ++x) {
            if (!(row[x] & from))
                continue;
            if ((x == 0 || (row[x - 1] & from))
                && (x == w - 1 || (row[x + 1] & from))
                && (y == 0 || (row[x - w] & from))
                && (y == h - 1 || (row[x + w] & from)))
                continue;
            for (dy = -ri; dy <= ri; ++dy) {
                int yy = y + dy, x0, x1, xx;
                Uint8 *o;

                if (yy < 0 || yy >= h || half[dy + ri] < 0)
                    continue;
                x0 = x - half[dy + ri];
                x1 = x + half[dy + ri];
                if (x0 < 0)
                    x0 = 0;
                if (x1 > w - 1)
                    x1 = w - 1;
                o = m + yy * w;
                for (xx = x0; xx <= x1; ++xx)
                    o[xx] |= bit;
            }
        }
    }
}


/*
  the pose given, into obuf (ow x oh at scale S, straight alpha); returns
  0 if it cannot. ox, oy: the model's origin in sprite pixels from the
  box's top left; out: sprite's top left in sprite pixels from the box
*/
#define POSE_CLIPS   8          /* per direction (2): walk, idle, action,
                                   attack */

typedef struct
{
    int clip[POSE_CLIPS];
    float time[POSE_CLIPS], weight[POSE_CLIPS];
    float yaw, girth, height;
    float origin_x, origin_y;   /* game px from the box's top left */
    int weapon;                 /* weapon bank shown, -1 none */
} Pose;

static int
render(const Model *m, const Pose *ps, int S, int *ow, int *oh, int *ox0,
       int *oy0)
{
    const int R = S * SUPER;
    float F[12], G[12], C[12], P[12], PIT[12], Z[12], T[12], key[3];
    float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
    float e = ELEV_DEG * PI_F / 180, se = sinf(e), ce = cosf(e);
    float cy = cosf(ps->yaw), sy = sinf(ps->yaw), len;
    int i, v, W, H, OW, OH, i0, j0, x, y;
    Uint32 line_rgb = 0xff000000u | LINE_RGB;
    Uint8 hide[MAX_WEAPONS + 1];        /* per group: not drawn */

    hide[0] = 0;
    for (i = 0; i < MAX_WEAPONS; ++i)
        hide[i + 1] = i >= m->nweapons || m->weapon_bank[i] != ps->weapon;

    if (!lut_ready)
        make_lut();
    if (!pose_buffers(m))
        return 0;
    if (m->nverts > vx_size) {
        free(vx);
        vx = malloc(m->nverts * 4 * sizeof(float));
        vx_size = vx ? m->nverts : 0;
        if (!vx)
            return 0;
    }
    if (m->ntris > front_size) {
        free(front);
        front = malloc(m->ntris);
        front_size = front ? m->ntris : 0;
        if (!front)
            return 0;
    }

    pose_blend(m, ps->clip, ps->time, ps->weight, POSE_CLIPS);
    for (i = 0; i < m->nnodes; ++i) {
        int n = m->order[i];
        const Trs *t = &pose_acc[n];
        float L[12];

        quat_mat(t->r, t->s, t->t, L);
        if (m->parent[n] >= 0)
            mat_mul(node_world[m->parent[n]], L, node_world[n]);
        else
            memcpy(node_world[n], L, sizeof(L));
    }

    /* glTF (+Y up, front +Z) to the sprites' world (+Z up, front -Y,
       +Y north): (x, y, z) -> (x, -z, y) */
    memset(C, 0, sizeof(C));
    C[0] = 1;
    C[6] = -1;
    C[9] = 1;
    /* direction: about the vertical; then girth and height */
    memset(Z, 0, sizeof(Z));
    Z[0] = cy * ps->girth;
    Z[1] = -sy * ps->girth;
    Z[4] = sy * ps->girth;
    Z[5] = cy * ps->girth;
    Z[10] = ps->height;
    /* camera: rows x' = x - LEAN y', y' = y sin e + z cos e, depth */
    memset(P, 0, sizeof(P));
    P[0] = 1;
    P[1] = -LEAN * se;
    P[2] = -LEAN * ce;
    P[5] = se;
    P[6] = ce;
    P[9] = -ce;
    P[10] = se;
    mat_inverse_transpose(P, PIT);
    /* to raster pixels (y down) */
    mat_mul(Z, C, T);
    mat_mul(P, T, F);
    for (i = 0; i < 4; ++i) {
        F[i] *= PPM * R;
        F[4 + i] *= -PPM * R;
    }
    F[3] += ps->origin_x * R;
    F[7] += ps->origin_y * R;
    /* normals: inverse transposes (rotations are their own) */
    memset(Z, 0, sizeof(Z));
    Z[0] = cy / ps->girth;
    Z[1] = -sy / ps->girth;
    Z[4] = sy / ps->girth;
    Z[5] = cy / ps->girth;
    Z[10] = 1 / ps->height;
    mat_mul(Z, C, T);
    mat_mul(PIT, T, G);
    G[3] = G[7] = G[11] = 0;
    len = sqrtf(KEY_X * KEY_X + KEY_Y * KEY_Y + KEY_Z * KEY_Z);
    key[0] = KEY_X / len;
    key[1] = KEY_Y / len;
    key[2] = KEY_Z / len;

    for (i = 0; i < m->npal; ++i) {
        float J[12];

        mat_mul(node_world[m->pal_node[i]], m->pal_ibm[i], J);
        mat_mul(F, J, pal_pos[i]);
        mat_mul(G, J, pal_nrm[i]);
    }

    /* skinning */
    for (v = 0; v < m->nverts; ++v) {
        const float *p = m->pos + 3 * v, *n = m->nrm + 3 * v;
        const Uint8 *J = m->joint + 4 * v;
        const float *w = m->weight + 4 * v;
        float A[12], B[9], *o = vx + 4 * v, nx, ny, nz, nl;
        int k, j;

        for (j = 0; j < 12; ++j)
            A[j] = w[0] * pal_pos[J[0]][j];
        for (j = 0; j < 3; ++j) {
            B[3 * j + 0] = w[0] * pal_nrm[J[0]][4 * j + 0];
            B[3 * j + 1] = w[0] * pal_nrm[J[0]][4 * j + 1];
            B[3 * j + 2] = w[0] * pal_nrm[J[0]][4 * j + 2];
        }
        for (k = 1; k < 4; ++k) {
            if (w[k] <= 0)
                continue;
            for (j = 0; j < 12; ++j)
                A[j] += w[k] * pal_pos[J[k]][j];
            for (j = 0; j < 3; ++j) {
                B[3 * j + 0] += w[k] * pal_nrm[J[k]][4 * j + 0];
                B[3 * j + 1] += w[k] * pal_nrm[J[k]][4 * j + 1];
                B[3 * j + 2] += w[k] * pal_nrm[J[k]][4 * j + 2];
            }
        }
        o[0] = A[0] * p[0] + A[1] * p[1] + A[2] * p[2] + A[3];
        o[1] = A[4] * p[0] + A[5] * p[1] + A[6] * p[2] + A[7];
        o[2] = A[8] * p[0] + A[9] * p[1] + A[10] * p[2] + A[11];
        nx = B[0] * n[0] + B[1] * n[1] + B[2] * n[2];
        ny = B[3] * n[0] + B[4] * n[1] + B[5] * n[2];
        nz = B[6] * n[0] + B[7] * n[1] + B[8] * n[2];
        nl = sqrtf(nx * nx + ny * ny + nz * nz);
        o[3] = nl > 0 ? (nx * key[0] + ny * key[1] + nz * key[2]) / nl : 0;
        if (hide[m->vert_grp[v]])
            continue;
        if (!(o[0] > -1e6f && o[0] < 1e6f && o[1] > -1e6f && o[1] < 1e6f))
            return 0;
        if (o[0] < minx)
            minx = o[0];
        if (o[0] > maxx)
            maxx = o[0];
        if (o[1] < miny)
            miny = o[1];
        if (o[1] > maxy)
            maxy = o[1];
    }

    /* the sprite: the figure, outline and shadow, in whole sprite
       pixels (SUPER raster pixels each) */
    i0 = (int)floorf(minx / SUPER - (SHADOW_OFF + 1.5f) * S);
    j0 = (int)floorf(miny / SUPER - (SHADOW_OFF + 1.5f) * S);
    OW = (int)ceilf(maxx / SUPER + 1.5f * S) - i0;
    OH = (int)ceilf(maxy / SUPER + 1.5f * S) - j0;
    if (OW <= 0 || OH <= 0 || OW > MAX_CANVAS * S || OH > MAX_CANVAS * S)
        return 0;
    W = OW * SUPER;
    H = OH * SUPER;
    if (!render_buffers(W * H, OW * OH))
        return 0;
    for (i = 0; i < W * H; ++i) {
        zbuf[i] = -1e30f;
        tbuf[i] = -1;
    }

    /* triangles: nearest triangle and where in it, per raster pixel */
    {
        float sx0 = (float)(i0 * SUPER), sy0 = (float)(j0 * SUPER);

        for (i = 0; i < m->ntris; ++i) {
            const int *I = m->idx + 3 * i;
            const float *a = vx + 4 * I[0], *b = vx + 4 * I[1],
                *c = vx + 4 * I[2];
            float ax = a[0] - sx0, ay = a[1] - sy0, bx = b[0] - sx0,
                by = b[1] - sy0, cx = c[0] - sx0, cy2 = c[1] - sy0;
            float area = (bx - ax) * (cy2 - ay) - (cx - ax) * (by - ay);
            float inv, dwa, dwb, dwc, za, zb, zc, idwa, idwb, idwc;
            int xa, xb, ya, yb, py;

            /* front faces wind clockwise on screen (y down); hidden
               weapons face nowhere */
            front[i] = area < 0 && !hide[m->tri_grp[i]];
            if (!front[i])
                continue;
            xa = iceil(SDL_min(ax, SDL_min(bx, cx)) - 0.5f);
            xb = ifloor(SDL_max(ax, SDL_max(bx, cx)) - 0.5f);
            ya = iceil(SDL_min(ay, SDL_min(by, cy2)) - 0.5f);
            yb = ifloor(SDL_max(ay, SDL_max(by, cy2)) - 0.5f);
            if (xa < 0)
                xa = 0;
            if (ya < 0)
                ya = 0;
            if (xb > W - 1)
                xb = W - 1;
            if (yb > H - 1)
                yb = H - 1;
            if (xa > xb || ya > yb)
                continue;       /* covers no pixel centre */
            inv = 1 / area;
            dwa = (by - cy2) * inv;     /* d/dx of the weights */
            dwb = (cy2 - ay) * inv;
            dwc = -dwa - dwb;
            idwa = dwa != 0 ? 1 / dwa : 0;
            idwb = dwb != 0 ? 1 / dwb : 0;
            idwc = dwc != 0 ? 1 / dwc : 0;
            za = a[2];
            zb = b[2];
            zc = c[2];
            for (py = ya; py <= yb; ++py) {
                float fy = py + 0.5f, fx = xa + 0.5f;
                /* barycentric weights of a and b at (fx, fy) */
                float wa = ((bx - fx) * (cy2 - fy) - (cx - fx) * (by - fy))
                    * inv;
                float wb = ((cx - fx) * (ay - fy) - (ax - fx) * (cy2 - fy))
                    * inv;
                float wc = 1 - wa - wb;
                int px, x0 = xa, x1 = xb, row = py * W;

                /* wide triangles: only the span of this row where all
                   three are >= 0 */
                if (xb - xa > 6) {
                    float lo = 0, hi = (float)(xb - xa);
#define SPAN(w, dw, idw) \
                    if (dw > 0) { \
                        if (-w * idw > lo) lo = -w * idw; \
                    } else if (dw < 0) { \
                        if (-w * idw < hi) hi = -w * idw; \
                    } else if (w < 0) \
                        hi = -1;
                    SPAN(wa, dwa, idwa)
                    SPAN(wb, dwb, idwb)
                    SPAN(wc, dwc, idwc)
#undef SPAN
                    if (lo > hi)
                        continue;
                    x0 = xa + iceil(lo - 1e-4f);
                    x1 = xa + ifloor(hi + 1e-4f);
                    if (x0 < xa)
                        x0 = xa;
                    if (x1 > xb)
                        x1 = xb;
                    wa += dwa * (x0 - xa);
                    wb += dwb * (x0 - xa);
                }
                for (px = x0; px <= x1; ++px, wa += dwa, wb += dwb) {
                    float z = za * wa + zb * wb + zc * (1 - wa - wb);
                    int q = row + px;

                    if (z <= zbuf[q] || wa < -1e-4f || wb < -1e-4f
                        || wa + wb > 1 + 1e-4f)
                        continue;
                    zbuf[q] = z;
                    tbuf[q] = i;
                    wbuf[2 * q] = wa;
                    wbuf[2 * q + 1] = wb;
                }
            }
        }
    }

    /* colour each pixel once: texture through the light band, or flat */
    for (i = 0; i < W * H; ++i) {
        const int *I;
        const Material *mt;
        float wa, wb, wc;

        if (tbuf[i] < 0) {
            fbuf[i] = 0;
            continue;
        }
        I = m->idx + 3 * tbuf[i];
        mt = &m->mat[m->tri_mat[tbuf[i]]];
        fbuf[i] = (Uint8)(F_COVER | (mt->noline ? F_NOLINE : 0));
        if (mt->tex < 0) {
            cbuf[i] = 0xff000000u | mt->rgb;
            continue;
        }
        wa = wbuf[2 * i];
        wb = wbuf[2 * i + 1];
        wc = 1 - wa - wb;
        {
            const Texture *tx = &m->tex[mt->tex];
            const float *ta = m->uv + 2 * I[0], *tb = m->uv + 2 * I[1],
                *tc = m->uv + 2 * I[2];
            int tu = (int)(wa * ta[0] + wb * tb[0] + wc * tc[0]);
            int tv = (int)(wa * ta[1] + wb * tb[1] + wc * tc[1]);
            float l = wa * vx[4 * I[0] + 3] + wb * vx[4 * I[1] + 3]
                + wc * vx[4 * I[2] + 3];
            int band = l < BAND1 ? 0 : l < BAND2 ? 1 : 2;
            const Uint8 *t;

            if (tu < 0 || tu >= tx->w) {
                tu %= tx->w;
                if (tu < 0)
                    tu += tx->w;
            }
            if (tv < 0 || tv >= tx->h) {
                tv %= tx->h;
                if (tv < 0)
                    tv += tx->h;
            }
            t = tx->rgb + 3 * (tv * tx->w + tu);
            cbuf[i] = 0xff000000u | (Uint32)lut[band][t[0]] << 16
                | (Uint32)lut[band][t[1]] << 8 | lut[band][t[2]];
        }
    }

    /* lines: on the visible silhouette edges (between a triangle facing
       the camera and one facing away; none next to a "noline" face), as
       wide as LINE_W over the surface at about the edge's depth */
    {
        int half[129];
        int ri = disc(LINE_W * LINE_W * R * R, half, 64), dy, ns = 0;
        float sx0 = (float)(i0 * SUPER), sy0 = (float)(j0 * SUPER);

        for (i = 0; i < m->nedges; ++i) {
            const int *E = m->edge + 4 * i;
            const float *a, *b;
            float x, y, z, dx, dz, dyy;
            int steps, k;

            if (front[E[2]] == front[E[3]]
                || m->mat[m->tri_mat[E[2]]].noline
                || m->mat[m->tri_mat[E[3]]].noline)
                continue;
            a = vx + 4 * E[0];
            b = vx + 4 * E[1];
            dx = b[0] - a[0];
            dyy = b[1] - a[1];
            dz = b[2] - a[2];
            steps = iceil(SDL_max(fabsf(dx), fabsf(dyy))) + 1;
            if (steps > 4 * (W + H))
                continue;
            for (k = 0; k <= steps; ++k) {
                float t = (float)k / steps;
                int px, py, q;

                x = a[0] + dx * t - sx0;
                y = a[1] + dyy * t - sy0;
                z = a[2] + dz * t;
                px = ifloor(x);
                py = ifloor(y);
                if (px < 0 || py < 0 || px >= W || py >= H)
                    continue;
                q = py * W + px;
                if (fbuf[q] & F_EDGE)
                    continue;
                /* seen: the triangle facing the camera shows next to it */
                {
                    int tf = front[E[2]] ? E[2] : E[3], seen = 0, yy, xx;

                    for (yy = SDL_max(0, py - 1);
                         yy <= SDL_min(H - 1, py + 1) && !seen; ++yy)
                        for (xx = SDL_max(0, px - 1);
                             xx <= SDL_min(W - 1, px + 1); ++xx)
                            if ((fbuf[yy * W + xx] & F_COVER)
                                && tbuf[yy * W + xx] == tf) {
                                seen = 1;
                                break;
                            }
                    if (!seen)
                        continue;
                }
                /* and it is a contour: something well behind it (or
                   nothing) close by, not a crease in one surface */
                {
                    int yy, xx, behind = 0;
                    float zb = z - LINE_BACK;

                    for (yy = SDL_max(0, py - 2);
                         yy <= SDL_min(H - 1, py + 2) && !behind; ++yy)
                        for (xx = SDL_max(0, px - 2);
                             xx <= SDL_min(W - 1, px + 2); ++xx)
                            if (zbuf[yy * W + xx] < zb) {
                                behind = 1;
                                break;
                            }
                    if (!behind)
                        continue;
                }
                fbuf[q] |= F_EDGE;
                if (ns == seed_size) {
                    int size = seed_size ? 2 * seed_size : 4096;
                    int *ns2 = realloc(seed, size * sizeof(int));
                    float *nz;

                    if (ns2 == NULL)
                        break;
                    seed = ns2;
                    if ((nz = realloc(seed_z, size * sizeof(float))) == NULL)
                        break;
                    seed_z = nz;
                    seed_size = size;
                }
                seed[ns] = q;
                seed_z[ns++] = z;
            }
        }
        for (i = 0; i < ns; ++i) {
            int q = seed[i], sx = q % W, sy = q / W;
            float zlo = seed_z[i] - LINE_BACK, zhi = seed_z[i] + LINE_FRONT;

            for (dy = -ri; dy <= ri; ++dy) {
                int yy = sy + dy, xx, x0, x1;

                if (yy < 0 || yy >= H || half[dy + ri] < 0)
                    continue;
                x0 = SDL_max(0, sx - half[dy + ri]);
                x1 = SDL_min(W - 1, sx + half[dy + ri]);
                for (xx = x0; xx <= x1; ++xx) {
                    int o = yy * W + xx;
                    if ((fbuf[o] & (F_COVER | F_NOLINE)) == F_COVER
                        && zbuf[o] >= zlo && zbuf[o] <= zhi)
                        fbuf[o] |= F_LINE;
                }
            }
        }
    }

    /* black outline round the figure */
    stamp(fbuf, W, H, F_COVER, F_OUTLINE, PX96(OUTLINE_PX, R));

    /* down to sprite pixels; the figure's own coverage to mbuf */
    for (y = 0; y < OH; ++y)
        for (x = 0; x < OW; ++x) {
            Uint32 r = 0, g = 0, b = 0, a = 0, cover = 0;
            int sy2, sx2;

            for (sy2 = 0; sy2 < SUPER; ++sy2)
                for (sx2 = 0; sx2 < SUPER; ++sx2) {
                    int q = (y * SUPER + sy2) * W + x * SUPER + sx2;
                    Uint8 f = fbuf[q];
                    Uint32 c;

                    if (f & F_COVER) {
                        c = f & F_LINE ? line_rgb : cbuf[q];
                        ++cover;
                    } else if (f & F_OUTLINE)
                        c = 0xff000000u;
                    else
                        continue;
                    r += (c >> 16) & 255;
                    g += (c >> 8) & 255;
                    b += c & 255;
                    a += 255;
                }
            /* premultiplied for now */
            obuf[y * OW + x] = (a / (SUPER * SUPER)) << 24
                | (r / (SUPER * SUPER)) << 16 | (g / (SUPER * SUPER)) << 8
                | (b / (SUPER * SUPER));
            mbuf[y * OW + x] = cover * 2 >= SUPER * SUPER ? 1 : 0;
        }

    /* the shadow: the figure opened (no thin spikes), moved up-left */
    {
        int off = (int)(SHADOW_OFF * S + 0.5f);
        float r = PX96(m->shadow_open, S);

        /* erode: what is not figure grows over it */
        for (i = 0; i < OW * OH; ++i)
            mbuf2[i] = mbuf[i] ? 0 : 1;
        stamp(mbuf2, OW, OH, 1, 2, r);
        for (i = 0; i < OW * OH; ++i)
            mbuf2[i] = mbuf[i] && !(mbuf2[i] & 2) ? 1 : 0;
        /* dilate back */
        stamp(mbuf2, OW, OH, 1, 2, r);
        for (y = 0; y < OH; ++y)
            for (x = 0; x < OW; ++x) {
                Uint32 c = obuf[y * OW + x];
                int a = c >> 24;

                if (a < 255) {
                    /* what of the square round it is shadow */
                    int soft = (int)(SHADOW_SOFT * S + 0.5f), n = 0;
                    int side = 2 * soft + 1, xx, yy;

                    for (yy = y + off - soft; yy <= y + off + soft; ++yy)
                        for (xx = x + off - soft; xx <= x + off + soft; ++xx)
                            if (yy >= 0 && yy < OH && xx >= 0 && xx < OW
                                && mbuf2[yy * OW + xx])
                                ++n;
                    /* figure (premultiplied) over black */
                    a += (int)((255 - a) * SHADOW_DARK * n / (side * side)
                               + 0.5f);
                }
                if (a == 0) {
                    obuf[y * OW + x] = 0;
                    continue;
                }
                /* straight alpha */
                obuf[y * OW + x] = (Uint32)a << 24
                    | (Uint32)(((c >> 16) & 255) * 255 / a) << 16
                    | (Uint32)(((c >> 8) & 255) * 255 / a) << 8
                    | (Uint32)((c & 255) * 255 / a);
            }
    }

    *ow = OW;
    *oh = OH;
    *ox0 = i0;
    *oy0 = j0;
    return 1;
}


/*
  instances and drawing
*/

static double
real_ms(void)
{
    return (double)SDL_GetPerformanceCounter() * 1000.0
        / (double)SDL_GetPerformanceFrequency();
}


static double
clock_ms(void)
{
    return test_clock >= 0 ? test_clock : real_ms();
}


void
hd3d_set_clock(double ms)
{
    test_clock = ms;
}


double
hd3d_clock(void)
{
    return clock_ms();
}


void
hd3d_stats(int *renders, double *ms)
{
    *renders = stat_renders;
    *ms = stat_ms;
}


void
hd3d_set_enabled(int on)
{
    enabled = on != 0;
}


int
hd3d_enabled(void)
{
    return enabled;
}


void
hd3d_set_actions(int on)
{
    actions_on = on != 0;
}


void
hd3d_set_fading(int on)
{
    fading = on != 0;
}


void
hd3d_set_weapon(int bank)
{
    next_weapon = bank;
}


int
hd3d_attack_weapon(const DrawItem *body, const DrawItem *overlay)
{
    Model *m;
    int bank, g;

    if (!enabled || body->type != DRAWLIST_SHAPE
        || overlay->type != DRAWLIST_SHAPE || body->character < 0
        || overlay->character != body->character || !body->anchor
        || !overlay->anchor || body->anchor_x != overlay->anchor_x
        || body->anchor_y != overlay->anchor_y || overlay->id == body->id
        || body->frame < 0 || body->frame > 3)
        return 0;
    if (!indexed)
        index_models();
    if (body->character >= HD3D_CHARACTERS
        || model_state[body->character] == MODEL_NONE
        || model_state[body->character] == MODEL_FAILED
        || (m = model_get(body->character)) == NULL
        || body->id != m->attack_shape
        || m->attack_clip[body->frame] < 0)
        return 0;
    bank = overlay->id - body->frame;
    if (bank == FISTS_BANK)
        return 1;
    for (g = 0; g < m->nweapons; ++g)
        if (m->weapon_bank[g] == bank)
            return 1;
    return 0;
}


int
hd3d_drawn(void)
{
    return drawn_last;
}


void
hd3d_frame_begin(SDL_Renderer *renderer, int kx, int ky)
{
    float rsx = 1, rsy = 1, s;

    ++frame_no;
    now_ms = clock_ms();
    drawn_last = drawn_now;
    drawn_now = 0;
    SDL_RenderGetScale(renderer, &rsx, &rsy);
    if (!(rsx > 0) || !(rsy > 0))
        rsx = rsy = 1;
    frame_kx = kx * rsx;
    frame_ky = ky * rsy;
    s = SDL_max(frame_kx, frame_ky);
    frame_scale = (int)ceilf(s - 0.01f);
    if (frame_scale < MIN_SCALE)
        frame_scale = MIN_SCALE;
    if (frame_scale > MAX_SCALE)
        frame_scale = MAX_SCALE;
}


static void
instance_free(Instance *in)
{
    if (in->texture)
        SDL_DestroyTexture(in->texture);
    memset(in, 0, sizeof(*in));
}


/* the state of this character drawn here: the one of that character
   drawn nearest last frame, else a new one */
static Instance *
instance_find(int c, int x, int y, int *fresh)
{
    Instance *best = NULL, *free_one = NULL, *oldest = NULL;
    long bd = 0;
    int i;

    for (i = 0; i < MAX_INSTANCES; ++i) {
        Instance *in = &inst[i];

        if (in->used && frame_no - in->frame > KEEP_FRAMES)
            instance_free(in);
        if (!in->used) {
            if (free_one == NULL)
                free_one = in;
            continue;
        }
        if (in->frame != frame_no
            && (oldest == NULL
                || frame_no - in->frame > frame_no - oldest->frame))
            oldest = in;
        if (in->character == c && in->frame != frame_no) {
            long dx = in->x - x, dy = in->y - y, d = dx * dx + dy * dy;

            if (d <= 32 * 32 && (best == NULL || d < bd)) {
                best = in;
                bd = d;
            }
        }
    }
    *fresh = best == NULL;
    if (best)
        return best;
    if (free_one == NULL && oldest != NULL) {
        instance_free(oldest);
        free_one = oldest;
    }
    return free_one;
}


static float
dir_yaw(int d)
{
    static const float yaw[4] = { PI_F, PI_F / 2, 0,
        -PI_F / 2 };
    return yaw[d & 3];
}


static float
smooth(float t)
{
    return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t);
}


/* the instance's own random numbers (xorshift32) */
static Uint32
rand_next(Instance *in)
{
    Uint32 x = in->rng;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return in->rng = x;
}


static double
act_wait(Instance *in)
{
    return ACT_MIN_MS + rand_next(in) % (ACT_MAX_MS - ACT_MIN_MS + 1);
}


/* idle actions: start one after standing still long enough, play it
   once, fade it out at its end or when anything changes */
static void
act_update(const Model *m, Instance *in, int changed, double dt)
{
    if (changed) {
        in->quiet_ms = 0;
        if (in->act >= 0)
            in->act_out = 2;
    } else if (in->act < 0 && m->nacts > 0 && in->walk_w <= 0
               && in->turn >= 1) {
        in->quiet_ms += dt;
        if (in->quiet_ms >= in->wait_ms) {
            int ok[MAX_ACTS], n = 0, i;

            for (i = 0; i < m->nacts; ++i)
                if (m->act_clip[i][in->dir] >= 0)
                    ok[n++] = i;
            if (n > 0) {
                in->act = ok[rand_next(in) % n];
                in->act_ms = 0;
                in->act_w = 0;
                in->act_out = 0;
            } else {
                in->quiet_ms = 0;
                in->wait_ms = act_wait(in);
            }
            return;             /* starts at its first frame */
        }
    }
    if (in->act < 0)
        return;
    {
        int c = m->act_clip[in->act][in->dir];
        double len = c >= 0 ? m->clips[c].length * 1000.0 : 0;

        in->act_ms += dt;
        if (in->act_ms > len)
            in->act_ms = len;
        if (in->act_ms >= len - ACT_BLEND_MS && !in->act_out)
            in->act_out = 1;
        in->act_w += (float)(dt / (in->act_out == 2 ? -BLEND_MS
                                   : in->act_out ? -ACT_BLEND_MS
                                   : ACT_BLEND_MS));
        if (in->act_w > 1)
            in->act_w = 1;
        if (in->act_out && in->act_w <= 0) {
            in->act_w = 0;
            in->act = -1;
            in->act_out = 0;
            in->quiet_ms = 0;
            in->wait_ms = act_wait(in);
        }
    }
}


int
hd3d_draw(SDL_Renderer *renderer, const DrawItem *item, const SDL_Rect *box,
          int walk)
{
    Model *m;
    Instance *in;
    Pose ps;
    int dir = -1, walking = 0, attacking = 0, fresh, d, k, S, changed;
    int weapon = next_weapon;
    float phase = 0, s, key[24];
    double dt;
    SDL_FRect dst;

    if (!enabled || item->character < 0 || item->w <= 0 || item->h <= 0)
        return 0;
    if (!indexed)
        index_models();
    if (item->character >= HD3D_CHARACTERS
        || model_state[item->character] == MODEL_NONE
        || model_state[item->character] == MODEL_FAILED)
        return 0;
    if ((m = model_get(item->character)) == NULL)
        return 0;
    for (d = 0; d < 4; ++d)
        if (item->id == m->walk_shapes[d]) {
            dir = d;
            walking = 1;
            phase = (item->frame + (walk > 0 ? walk / 256.0f : 0)) / 4;
        }
    if (dir < 0 && item->id == m->stand_shape && item->frame >= 0
        && item->frame < 4)
        dir = item->frame;
    if (dir < 0 && item->id == m->attack_shape && item->frame >= 0
        && item->frame < 4 && m->attack_clip[item->frame] >= 0) {
        dir = item->frame;
        attacking = 1;
    }
    next_weapon = -1;
    if (dir < 0)
        return 0;
    if (item->attack && walking && m->attack_clip[dir] >= 0) {
        walking = 0;
        attacking = 1;
        weapon = -1;
    }
    if ((in = instance_find(item->character, item->x, item->y, &fresh))
        == NULL)
        return 0;

    /* state */
    if (fresh) {
        in->used = 1;
        in->character = item->character;
        in->dir = in->from_dir = dir;
        in->turn = 1;
        in->yaw = in->from_yaw = in->to_yaw = dir_yaw(dir);
        in->walk_w = walking ? 1.0f : 0.0f;
        in->phase = phase;
        in->idle_ms = 0;
        in->time = now_ms;
        in->x = item->x;
        in->y = item->y;
        in->frame = frame_no - 1;
        in->rng = 0x9e3779b9u ^ (Uint32)(in - inst) * 0x85ebca6bu
            ^ (Uint32)item->character * 0xc2b2ae35u
            ^ (Uint32)(item->x * 7919 + item->y * 104729);
        if (in->rng == 0)
            in->rng = 1;
        in->quiet_ms = 0;
        in->wait_ms = act_wait(in);
        in->act = -1;
        in->act_w = 0;
        in->act_out = 0;
        in->attacking = 0;
        in->bite = 0;
        in->atk_w = attacking ? 1.0f : 0.0f;
        in->weapon = -1;
    }
    /* the game's attack is shorter than the clip (with nothing in hand two
       ticks): that goes on to its end, unless they move or turn */
    if (attacking) {
        in->bite = 1;
        in->bite_weapon = weapon;
    } else if (in->bite && !walking && !attacking && dir == in->dir
             && item->x == in->x && item->y == in->y
             && in->atk_ms < m->clips[m->attack_clip[dir]].length * 1000) {
        attacking = 1;
        weapon = in->bite_weapon;
    } else
        in->bite = 0;
    /* anything but standing on, as last frame, in the normal map */
    changed = walking || attacking || dir != in->dir || item->x != in->x
        || item->y != in->y || in->frame + 1 != frame_no || !actions_on
        || fading;
    dt = now_ms - in->time;
    if (dt < 0)
        dt = 0;
    if (dt > DT_MAX_MS)
        dt = DT_MAX_MS;
    in->time = now_ms;
    in->frame = frame_no;
    in->x = item->x;
    in->y = item->y;

    if (dir != in->dir) {
        /* from where the turn so far got to */
        float t = smooth(in->turn), diff;

        in->from_anchor[0] = m->anchor[in->from_dir][0]
            + (m->anchor[in->dir][0] - m->anchor[in->from_dir][0]) * t;
        in->from_anchor[1] = m->anchor[in->from_dir][1]
            + (m->anchor[in->dir][1] - m->anchor[in->from_dir][1]) * t;
        in->from_girth = m->girth[in->from_dir]
            + (m->girth[in->dir] - m->girth[in->from_dir]) * t;
        in->from_height = m->height[in->from_dir]
            + (m->height[in->dir] - m->height[in->from_dir]) * t;
        in->from_dir = t < 0.5f ? in->from_dir : in->dir;
        in->from_yaw = in->yaw;
        in->to_yaw = dir_yaw(dir);
        diff = fmodf(in->to_yaw - in->from_yaw, 2 * PI_F);
        if (diff > PI_F)
            diff -= 2 * PI_F;
        if (diff <= -PI_F)
            diff += 2 * PI_F;
        in->to_yaw = in->from_yaw + diff;
        in->dir = dir;
        /* an attack faces its target at once, as the frames do */
        in->turn = attacking ? 1.0f : 0.0f;
    }
    if (in->turn < 1) {
        in->turn += (float)(dt / TURN_MS);
        if (in->turn > 1)
            in->turn = 1;
    }
    s = smooth(in->turn);
    in->yaw = in->from_yaw + (in->to_yaw - in->from_yaw) * s;
    if (walking) {
        in->walk_w += (float)(dt / BLEND_MS);
        in->phase = phase;
    } else
        in->walk_w -= (float)(dt / BLEND_MS);
    if (in->walk_w > 1)
        in->walk_w = 1;
    if (in->walk_w < 0)
        in->walk_w = 0;
    if (in->walk_w >= 1)
        in->idle_ms = 0;
    else
        in->idle_ms += dt;
    act_update(m, in, changed, dt);
    if (attacking) {
        if (!in->attacking)
            in->atk_ms = 0;     /* a new attack: from the clip's start */
        else
            in->atk_ms += dt;
        in->atk_w += (float)(dt / ATTACK_IN_MS);
        in->weapon = weapon;
    } else
        in->atk_w -= (float)(dt / BLEND_MS);
    if (in->atk_w > 1)
        in->atk_w = 1;
    if (in->atk_w <= 0) {
        in->atk_w = 0;
        in->weapon = -1;
    }
    in->attacking = attacking;

    /* pose */
    memset(&ps, 0, sizeof(ps));
    {
        float wold = in->turn < 1 && in->from_dir != in->dir ? 1 - s : 0;
        int dd[2];
        float wd[2];

        dd[0] = in->dir;
        wd[0] = 1 - wold;
        dd[1] = in->from_dir;
        wd[1] = wold;
        for (k = 0; k < 2; ++k) {
            int wc = m->walk_clip[dd[k]], ic = m->idle_clip[dd[k]];
            int ac = in->act >= 0 ? m->act_clip[in->act][dd[k]] : -1;
            int tc = m->attack_clip[dd[k]];
            float idle_t = 0, aw = ac >= 0 ? in->act_w : 0;
            float tw = tc >= 0 ? in->atk_w : 0, rest = wd[k] * (1 - tw);

            ps.clip[4 * k] = wc;
            ps.weight[4 * k] = rest * in->walk_w;
            if (wc >= 0)
                ps.time[4 * k] = m->clips[wc].start
                    + m->clips[wc].length * (in->phase - floorf(in->phase));
            ps.clip[4 * k + 1] = ic;
            ps.weight[4 * k + 1] = rest * (1 - in->walk_w) * (1 - aw);
            if (ic >= 0 && m->clips[ic].length > 0) {
                /* whole idle frames: no new render for nothing */
                double ms = floor(in->idle_ms * IDLE_FPS / 1000.0)
                    * 1000.0 / IDLE_FPS;
                idle_t = (float)fmod(ms / 1000.0, m->clips[ic].length);
                ps.time[4 * k + 1] = m->clips[ic].start + idle_t;
            } else if (ic >= 0)
                ps.time[4 * k + 1] = m->clips[ic].start;
            ps.clip[4 * k + 2] = ac;
            ps.weight[4 * k + 2] = rest * (1 - in->walk_w) * aw;
            if (ac >= 0) {
                double ms = floor(in->act_ms * IDLE_FPS / 1000.0)
                    * 1000.0 / IDLE_FPS;
                float t = (float)(ms / 1000.0);

                if (t > m->clips[ac].length)
                    t = m->clips[ac].length;
                ps.time[4 * k + 2] = m->clips[ac].start + t;
            }
            ps.clip[4 * k + 3] = tc;
            ps.weight[4 * k + 3] = wd[k] * tw;
            if (tc >= 0) {
                double ms = floor(in->atk_ms * IDLE_FPS / 1000.0)
                    * 1000.0 / IDLE_FPS;
                float t = (float)(ms / 1000.0);

                if (t > m->clips[tc].length)
                    t = m->clips[tc].length;
                ps.time[4 * k + 3] = m->clips[tc].start + t;
            }
        }
        ps.weapon = in->atk_w > 0.3f ? in->weapon : -1;
        ps.yaw = in->yaw;
        if (in->turn < 1) {
            ps.girth = in->from_girth + (m->girth[in->dir] - in->from_girth)
                * s;
            ps.height = in->from_height
                + (m->height[in->dir] - in->from_height) * s;
            ps.origin_x = in->from_anchor[0]
                + (m->anchor[in->dir][0] - in->from_anchor[0]) * s;
            ps.origin_y = in->from_anchor[1]
                + (m->anchor[in->dir][1] - in->from_anchor[1]) * s;
        } else {
            ps.girth = m->girth[in->dir];
            ps.height = m->height[in->dir];
            ps.origin_x = m->anchor[in->dir][0];
            ps.origin_y = m->anchor[in->dir][1];
        }
        ps.origin_x = item->w / 2.0f + ps.origin_x / 4;
        ps.origin_y = item->h / 2.0f + ps.origin_y / 4;
    }

    /* render again only if something changed */
    S = frame_scale;
    for (k = 0; k < POSE_CLIPS; ++k) {
        key[2 * k] = ps.weight[k] > 0 ? (float)ps.clip[k] : -1;
        key[2 * k + 1] = ps.weight[k] > 0 ? ps.time[k] + 1000 * ps.weight[k]
            : 0;
    }
    key[16] = ps.yaw;
    key[17] = ps.girth;
    key[18] = ps.height;
    key[19] = ps.origin_x;
    key[20] = ps.origin_y;
    key[21] = (float)S;
    key[22] = (float)ps.weapon;
    key[23] = 0;
    if (in->texture == NULL || in->scale != S || in->nkey != 24
        || memcmp(key, in->key, sizeof(key))) {
        int ow, oh, ox, oy;
        double t0 = real_ms();

        if (!render(m, &ps, S, &ow, &oh, &ox, &oy))
            return 0;
        if (in->texture == NULL || ow > in->tex_w || oh > in->tex_h) {
            int tw = (ow + 63) & ~63, th = (oh + 63) & ~63;

            if (in->texture)
                SDL_DestroyTexture(in->texture);
            in->texture = SDL_CreateTexture(renderer,
                                            SDL_PIXELFORMAT_ARGB8888,
                                            SDL_TEXTUREACCESS_STREAMING,
                                            tw, th);
            if (in->texture == NULL) {
                in->nkey = 0;
                return 0;
            }
            SDL_SetTextureBlendMode(in->texture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(in->texture, SDL_ScaleModeLinear);
            in->tex_w = tw;
            in->tex_h = th;
        }
        {
            SDL_Rect r;

            r.x = r.y = 0;
            r.w = ow;
            r.h = oh;
            SDL_UpdateTexture(in->texture, &r, obuf, ow * sizeof(Uint32));
        }
        in->spr_w = ow;
        in->spr_h = oh;
        in->spr_x = (float)ox / S;
        in->spr_y = (float)oy / S;
        in->scale = S;
        memcpy(in->key, key, sizeof(key));
        in->nkey = 24;
        stat_ms += real_ms() - t0;
        ++stat_renders;
    }

    {
        SDL_Rect src;
        float kx = box->w / (float)item->w, ky = box->h / (float)item->h;

        src.x = src.y = 0;
        src.w = in->spr_w;
        src.h = in->spr_h;
        dst.x = box->x + in->spr_x * kx;
        dst.y = box->y + in->spr_y * ky;
        dst.w = in->spr_w * kx / in->scale;
        dst.h = in->spr_h * ky / in->scale;
        SDL_RenderCopyF(renderer, in->texture, &src, &dst);
    }
    drawn_now = 1;
    return 1;
}


void
hd3d_flush(void)
{
    int i;

    ahead_take();
    for (i = 0; i < MAX_INSTANCES; ++i)
        instance_free(&inst[i]);
    for (i = 0; i < HD3D_CHARACTERS; ++i) {
        model_free(models[i]);
        models[i] = NULL;
    }
    memset(model_state, 0, sizeof(model_state));
    indexed = 0;
    drawn_now = drawn_last = 0;
    free(zbuf);
    free(tbuf);
    free(wbuf);
    free(cbuf);
    free(fbuf);
    free(obuf);
    free(mbuf);
    free(mbuf2);
    zbuf = NULL;
    tbuf = NULL;
    wbuf = NULL;
    cbuf = NULL;
    obuf = NULL;
    fbuf = mbuf = mbuf2 = NULL;
    buf_size = obuf_size = 0;
    free(vx);
    vx = NULL;
    vx_size = 0;
    free(front);
    front = NULL;
    front_size = 0;
    free(seed);
    free(seed_z);
    seed = NULL;
    seed_z = NULL;
    seed_size = 0;
    free(pose_acc);
    free(pose_one);
    free(node_world);
    free(pal_pos);
    free(pal_nrm);
    pose_acc = pose_one = NULL;
    node_world = NULL;
    pal_pos = pal_nrm = NULL;
    pose_size = pal_size = 0;
}
