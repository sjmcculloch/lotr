/****************************************************************************

    lotr_sdl.c
    system dependent part via SDL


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
#include "lotr_sdl.h"
#include "midi.h"
#include "cdmusic.h"
#include "hqx.h"
#include "hd.h"
#include "overlay.h"
#include "hd3d.h"
#include "hdprops.h"
#include "utils.h"
#include "stb_image_write.h"
#include <SDL.h>
#ifdef HAVE_LIBSDL_MIXER
#include <SDL_mixer.h>
#endif
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>


/* main window */
static SDL_Window *main_window = NULL;
static SDL_Renderer *main_window_renderer = NULL;

/* palette */
SDL_Color active_palette[256];

/* display filter, see lotr_show_screen() */
static int display_filter = LOTR_DISPLAY_SHARP;
static const char *display_filter_names[LOTR_DISPLAY_FILTERS] =
    { "sharp", "smooth", "crt" };

/* filtered frame: streaming texture and its pixels */
static SDL_Texture *filter_texture = NULL;
static int filter_texture_w, filter_texture_h;
static Uint32 *filter_pixels = NULL;

/* HD presentation (F8), see hd.c; drawn into this texture when the
   picture is not shown at a whole scale with square pixels */
static int hd_on = 0;
static int look_pressed = 0;            /* lotr_look_pressed() */
static void (*close_hook)(void) = NULL; /* lotr_set_close_hook() */
static int note_state = 0;      /* F12: 1 pressed, 2 picture taken */
static SDL_Surface *note_shot = NULL;
static SDL_Thread *note_thread = NULL;
static int hd_between = 0;      /* lotr_show_screen_between() */
static SDL_Texture *hd_texture = NULL;
static int hd_texture_w, hd_texture_h;
static int hd_failed_w = 0, hd_failed_h = 0;  /* target size that failed */

/* CRT scanline overlay, built for one whole-number window scale */
static SDL_Texture *scanline_texture = NULL;
static int scanline_scale = 0;

/* CRT: the frame is enlarged this much with sharp pixels, then smoothly to
   the window, which softens pixel edges by about a third of a pixel */
#define CRT_PRESCALE 3

static void lotr_apply_fullscreen(int on);
static void lotr_apply_view(void);
static int lotr_view_height(void);
static int lotr_view_to_screen(int lx, int ly, int *x, int *y);
static void lotr_mouse_push(int button, int x, int y);
static void lotr_update_title(void);

/* CRT: brighten by this many 256ths to make up for the light the
   scanlines take away (about 1/8) */
#define CRT_BOOST 292

/* size of the game's screen: 320x200, wider in widescreen */
static int fb_w = SCREEN_WIDTH, fb_h = SCREEN_HEIGHT;

/* show pixels 1.2 times taller than wide, as a 1990 4:3 monitor did */
static int aspect_43 = 0;
static int widescreen = 0;

/* widest game screen widescreen will use: enough for a 32:9 monitor
   with 4:3 pixels (853) */
#define WIDESCREEN_MAX 864

/* sharp pixels at a non-whole scale: enlarged by whole numbers (at most
   this much) with sharp edges, then smoothly to the exact size */
#define SHARP_PRESCALE_MAX 6

/* keyboard buffer */
#define KEYBOARDBUFFERESIZE 16
static int lotr_keybufferpos = 0;
static int lotr_keybuffer[KEYBOARDBUFFERESIZE];


/* mouse buffer: clicks and wheel turns, in 320x200 screen coordinates */
#define MOUSEBUFFERSIZE 8
static int lotr_mousebufferpos = 0;
static struct {
    int button, x, y;
} lotr_mousebuffer[MOUSEBUFFERSIZE];

/* the cursor hides itself when the mouse has not moved for a while */
#define CURSOR_HIDE_MS 3000
static Uint32 lotr_mouse_moved_ticks = 0;
static int lotr_cursor_shown = 1;

/* where the pointer is, in the renderer's logical coordinates; only
   once it has moved, and not since a key was pressed or it left */
static int lotr_pointer_valid = 0;
static int lotr_pointer_lx, lotr_pointer_ly;

/* pointer shapes (lotr_mouse_pointer()); NULL if SDL has none */
static SDL_Cursor *lotr_cursor_arrow = NULL, *lotr_cursor_hand = NULL;
static int lotr_cursor_shape = LOTR_POINTER_ARROW;
static SDL_Cursor *lotr_cursor_current = NULL;    /* the one set */

/* the game's own pointers (lotr_mouse_pointer(), setting cursor) */
static int cursor_game = 1;             /* the setting */
static int cursor_game_failed = 0;      /* SDL could not make them */
static SDL_Cursor *cursor_game_made[LOTR_POINTERS] = { NULL, NULL };
static int cursor_game_scale = 0;
static void cursor_game_free(void);


#ifdef HAVE_LIBSDL_MIXER
Mix_Chunk *sound_samples[MIX_CHANNELS];
static const void *sound_sources[MIX_CHANNELS]; /* what was asked for */
#endif


/* indicates which keys were pressed */

static int lotr_input_disabled = 0;

static int lotr_key_left_pressed;
static int lotr_key_right_pressed;
static int lotr_key_up_pressed;
static int lotr_key_down_pressed;

/* W A S D as arrow keys: is it on, which are held as such, and which of
   those count as pressed (lotr_reset_keyboard() clears that, as it does the
   arrow keys', until the key repeats) */
static const struct {
    int letter, arrow;
} walk_keys[4] = {
    { SDLK_a, SDLK_LEFT }, { SDLK_d, SDLK_RIGHT },
    { SDLK_w, SDLK_UP }, { SDLK_s, SDLK_DOWN }
};
static int walk_letters;
static int walk_held[4];
static int walk_pressed[4];

static int lotr_key_esc_pressed;
static int lotr_key_shift_pressed;
static int lotr_key_ctrl_pressed;


/*
  audio
*/

#ifdef HAVE_LIBSDL_MIXER
void
hook_channel_finished(int channel)
{
    if (channel < 0 || channel >= MIX_CHANNELS || !sound_samples[channel]) {
        fprintf(stderr,
                "Non-existend or non-playing sound channel finished?\n");
        return;
    }

    Mix_FreeChunk(sound_samples[channel]);
    sound_samples[channel] = 0;
    sound_sources[channel] = NULL;
}
#endif

/*
  initialize SDL
*/
void
lotr_system_init(void)
{
    int i;

    SDL_AudioSpec desired;

#ifdef DEBUG
    if ((SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_NOPARACHUTE) ==
         -1))
#else
    if ((SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) == -1))
#endif
    {
        printf("Could not initialize SDL: %s.\n", SDL_GetError());
        exit(-1);
    }

    unsigned win_flags = 0;
    int win_fact = SCREEN_FACT;

#ifdef FULLSCREEN
    win_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
    win_flags |= SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;

    /* Sharp pixels rather than bilinear blur when the image is scaled up */
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");

    {
        char v[16];
        if (lotr_setting_get("aspect", v, sizeof(v)))
            aspect_43 = !SDL_strcasecmp(v, "4:3");
        if (lotr_setting_get("widescreen", v, sizeof(v)))
            widescreen = !SDL_strcasecmp(v, "on");
    }
    fb_w = lotr_screen_width_wanted() * win_fact;
    fb_h = SCREEN_HEIGHT * win_fact;

    /* Open the window at the largest whole multiple of the picture that
       fits in roughly 85% of the desktop, instead of a postage stamp */
    int win_w = fb_w;
    int win_h = lotr_view_height();
    {
        SDL_DisplayMode dm;
        if (SDL_GetDesktopDisplayMode(0, &dm) == 0) {
            int sx = (dm.w * 85 / 100) / win_w;
            int sy = (dm.h * 85 / 100) / win_h;
            int s = sx < sy ? sx : sy;
            if (s > 1) {
                win_w *= s;
                win_h *= s;
            }
        }
    }

    main_window =
        SDL_CreateWindow("Lord of the Rings",
                SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                win_w, win_h,
                win_flags);

    if (main_window == NULL) {
        fprintf(stderr, "Couldn't create window: %s\n", SDL_GetError());
        exit(1);
    }

    main_window_renderer = SDL_CreateRenderer(main_window, -1, SDL_RENDERER_ACCELERATED);
    if (main_window_renderer == NULL) {
        fprintf(stderr, "Couldn't get window renderer: %s\n", SDL_GetError());
        exit(1);
    }
    lotr_apply_view();

    memset(active_palette, '\0', sizeof(active_palette));

    {
        char name[32];
        int i;

        if (lotr_setting_get("display", name, sizeof(name)))
            for (i = 0; i < LOTR_DISPLAY_FILTERS; ++i)
                if (!SDL_strcasecmp(name, display_filter_names[i]))
                    lotr_display_filter_set(i);
        if (lotr_setting_get("fullscreen", name, sizeof(name)))
            lotr_apply_fullscreen(!SDL_strcasecmp(name, "on"));
        if (lotr_setting_get("hd", name, sizeof(name)))
            hd_on = !SDL_strcasecmp(name, "on");
        if (lotr_setting_get("hd_models", name, sizeof(name)))
            hd3d_set_enabled(SDL_strcasecmp(name, "off") != 0);
        if (lotr_setting_get("hd_props", name, sizeof(name)))
            hdprops_set_enabled(SDL_strcasecmp(name, "off") != 0);
        if (lotr_setting_get("cursor", name, sizeof(name)))
            cursor_game = SDL_strcasecmp(name, "system") != 0;
        lotr_update_title();
    }

    lotr_reset_keyboard();

    /* The game's sounds are 8 bit, 22 kHz, mono; sample_convert() turns them
       into this. The ripped CD music is played as it is. The mixer converts
       further if the sound card wants something else. */
    desired.freq = 44100;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 2048;     /* 46 ms: hits are heard when they are seen */
    desired.userdata = NULL;

#ifdef HAVE_LIBSDL_MIXER
    if (Mix_OpenAudio(desired.freq, desired.format, desired.channels,
                      desired.samples) < 0) {
        fprintf(stderr, "lotr: could not initialize mixer: %s\n",
                SDL_GetError());
        fprintf(stderr, "lotr: sfx and music disabled\n");
        midi_disabled = 1;
    }

    for (i = 0; i < MIX_CHANNELS; ++i)
        sound_samples[i] = 0;

    Mix_ChannelFinished(hook_channel_finished);
#endif

    lotr_input_disabled = 0;

    srand(time(NULL));
}



/*
  quit SDL
*/
void
lotr_system_close(void)
{
#ifdef HAVE_LIBSDL_MIXER
    if (!midi_disabled)
        Mix_CloseAudio();
#endif

    /* the last note's picture */
    SDL_WaitThread(note_thread, NULL);
    note_thread = NULL;
    if (note_shot) {
        SDL_FreeSurface(note_shot);
        note_shot = NULL;
    }

    hd_flush();
    overlay_close();
    if (hd_texture)
        SDL_DestroyTexture(hd_texture);
    /* SDL puts its default back if the one shown is freed */
    if (lotr_cursor_hand)
        SDL_FreeCursor(lotr_cursor_hand);
    if (lotr_cursor_arrow)
        SDL_FreeCursor(lotr_cursor_arrow);
    lotr_cursor_hand = lotr_cursor_arrow = NULL;
    cursor_game_free();
    lotr_cursor_current = NULL;
    if (filter_texture)
        SDL_DestroyTexture(filter_texture);
    if (scanline_texture)
        SDL_DestroyTexture(scanline_texture);
    free(filter_pixels);

    /* Shutdown all subsystems */
    SDL_DestroyWindow(main_window);
    SDL_Quit();
}



/*
  8 bit, 22 kHz, mono samples `from' to `to' of data (size of them in all)
  to the mixer's 16 bit, 44 kHz, stereo: SAMPLE_GROWTH bytes for each
*/
void
sample_convert(Uint8 *out, const Uint8 *data, int size, int from, int to,
               int is_signed)
{
    Sint16 *dst = (Sint16 *) (void *)out + 4 * from;
    int i, k, v[4], between;

    for (i = from; i < to; ++i) {
        for (k = 0; k < 4; ++k) {
            int j = i - 1 + k;
            j = j < 0 ? 0 : j >= size ? size - 1 : j;
            v[k] = is_signed ? (Sint8) data[j] : data[j] - 128;
        }
        /* the sample, then a cubic's value half way to the next */
        between = (9 * (v[1] + v[2]) - v[0] - v[3]) * 16;
        between = between < -32768 ? -32768 : between > 32767 ? 32767
            : between;
        *dst++ = (Sint16) (v[1] * 256);
        *dst++ = (Sint16) (v[1] * 256);
        *dst++ = (Sint16) between;
        *dst++ = (Sint16) between;
    }
}


#ifdef HAVE_LIBSDL_MIXER
/* pcm is in the mixer's format; owned: freed when it has been played */
static void
play_pcm(Uint8 *pcm, int size, const void *source, int owned)
{
    Mix_Chunk *sample;
    int channel;

    if ((sample = Mix_QuickLoad_RAW(pcm, (Uint32) size)) == NULL) {
        fprintf(stderr, "Can not load sound sample: %s\n", Mix_GetError());
        if (owned)
            SDL_free(pcm);
        return;
    }
    sample->allocated = owned;

    if ((channel = Mix_PlayChannel(-1, sample, 0)) < 0) {
        fprintf(stderr, "Can not play sound sample: %s\n", Mix_GetError());
        Mix_FreeChunk(sample);
        return;
    }

    if (channel >= MIX_CHANNELS) {
        fprintf(stderr, "Mix_PlayChannel returned too big channel number\n");
        return;
    }

    sound_samples[channel] = sample;
    sound_sources[channel] = source;
}
#endif


#ifdef HAVE_LIBSDL_MIXER
/* some files still have their .voc header: find the sound in them */
static void
sample_find(Uint8 **data, int *size)
{
    Uint8 *d = *data;
    int pos;

    if (*size <= 26 || memcmp(d, "Creative Voice File\x1a", 20))
        return;
    pos = d[20] | d[21] << 8;
    while (pos + 6 < *size && d[pos] != 0) {
        int len = d[pos + 1] | d[pos + 2] << 8 | d[pos + 3] << 16;

        if (d[pos] == 1 && len > 2) {
            *size = SDL_min(len - 2, *size - pos - 6);
            *data = d + pos + 6;
            return;
        }
        pos += 4 + len;
    }
}
#endif


#ifdef HAVE_LIBSDL_MIXER
/* plays n frames of pcm (made for this, freed when played) that percent
   loud; cut: the sound went on after them, so they are faded out */
static void
play_pcm_part(Uint8 *pcm, int n, int percent, int cut, const void *source)
{
    Sint16 *s = (Sint16 *) (void *)pcm;
    int i, fade = cut ? SDL_min(n, 44 * 80) : 0;

    if (percent != 100 || fade)
        for (i = 0; i < 2 * n; ++i) {
            int v = s[i] * percent / 100, left = n - 1 - i / 2;

            s[i] = (Sint16) (left < fade ? v * left / fade : v);
        }
    play_pcm(pcm, n * 4, source, 1);
}
#endif


/*
  play part of a sound sample (8 bit unsigned, 22 kHz, or a Creative voice
  file of that): ms milliseconds from from_ms on, percent of its loudness;
  a part that ends before the sound does is faded out
*/
void
play_sample_part(Uint8 *data, int size, int from_ms, int ms, int percent)
{
#ifdef HAVE_LIBSDL_MIXER
    const Uint8 *source = data;
    Uint8 *pcm;
    int from, n;

    /* Do not play non-existent or too short samples */
    if (data == NULL || size <= 0)
        return;
    sample_find(&data, &size);

    from = from_ms * 22 + from_ms / 20;         /* 22050 a second */
    if (from >= size)
        return;
    n = ms > 0 ? SDL_min(ms * 22 + ms / 20, size - from) : size - from;
    if (n <= 0 || (pcm = SDL_malloc((size_t) n * SAMPLE_GROWTH)) == NULL)
        return;
    sample_convert(pcm, data + from, n, 0, n, 0);

    play_pcm_part(pcm, 2 * n, percent, from + n < size, source);
#endif
}


void
play_sample_converted_part(const Uint8 *pcm, int size, int from_ms, int ms,
                           int percent)
{
#ifdef HAVE_LIBSDL_MIXER
    int frames = size / 4;
    int from = from_ms * 44 + from_ms / 10;     /* 44100 a second */
    int n;
    Uint8 *part;

    if (pcm == NULL || from >= frames)
        return;
    n = ms > 0 ? SDL_min(ms * 44 + ms / 10, frames - from) : frames - from;
    if (n <= 0 || (part = SDL_malloc((size_t) n * 4)) == NULL)
        return;
    memcpy(part, pcm + (size_t) from * 4, (size_t) n * 4);
    play_pcm_part(part, n, percent, from + n < frames, pcm);
#endif
}


Uint8 *
sample_load_wav(const char *path, int *size)
{
    SDL_AudioSpec spec;
    SDL_AudioCVT cvt;
    Uint8 *data, *out = NULL;
    Uint32 len;

    if (SDL_LoadWAV(path, &spec, &data, &len) == NULL)
        return NULL;
    if (len > 0 && len < 64 * 1024 * 1024
        && SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq,
                             AUDIO_S16SYS, 2, 44100) >= 0
        && (out = SDL_malloc((size_t) len * cvt.len_mult)) != NULL) {
        memcpy(out, data, len);
        cvt.buf = out;
        cvt.len = (int) len;
        cvt.len_cvt = (int) len;
        if (cvt.needed && SDL_ConvertAudio(&cvt) < 0) {
            SDL_free(out);
            out = NULL;
        } else
            *size = cvt.len_cvt & ~3;
    }
    SDL_FreeWAV(data);
    return out;
}


void
play_sample(Uint8 *data, int size)
{
    play_sample_part(data, size, 0, 0, 100);
}


/*
  play sound already in the mixer's format, which the caller keeps, may still
  be adding to, and stops with stop_sample() before freeing it
*/
void
play_sample_converted(Uint8 *pcm, int size)
{
#ifdef HAVE_LIBSDL_MIXER
    if (pcm != NULL && size > 0)
        play_pcm(pcm, size, pcm, 0);
#endif
}


/*
   stop sound sample
 */
void
stop_sample(Uint8 *data)
{
#ifdef HAVE_LIBSDL_MIXER
    int i;
    for (i = 0; i < MIX_CHANNELS; ++i)
        if (sound_samples[i] && sound_sources[i] == data)
            Mix_HaltChannel(i);
#endif
}

/*
   are we playing a sound?
*/
int
playing_sample(void)
{
    int res = 0;

#ifdef HAVE_LIBSDL_MIXER
    int i;
    for (i = 0; i < MIX_CHANNELS; ++i) {
        if (sound_samples[i]) {
            res = 1;
            break;
        }
    }
#endif

    return res;
}



void
lotr_letters_walk(int on)
{
    walk_letters = on;
}


/* a key went down: the arrow key it stands for, itself if none, 0 to
   leave it out */
static int
walk_key_down(int keysym, int repeat, int mod)
{
    int i;

    for (i = 0; i < 4 && walk_keys[i].letter != keysym; ++i);
    if (i == 4)
        return keysym;

    if (!repeat)
        walk_held[i] = walk_letters && !(mod & (KMOD_CTRL | KMOD_ALT));
    if (walk_held[i]) {
        walk_pressed[i] = 1;
        /* a scroll opened on the way: it is not meant for that */
        return walk_letters ? walk_keys[i].arrow : 0;
    }
    /* the last letter typed into a scroll, still down */
    return repeat && walk_letters ? 0 : keysym;
}


static void
walk_key_up(int keysym)
{
    int i;

    for (i = 0; i < 4; ++i)
        if (walk_keys[i].letter == keysym)
            walk_held[i] = walk_pressed[i] = 0;
}


/* the key a key of the number pad stands for: digits with Num Lock on, arrows
   and the like without, as on a DOS keyboard; other keys are themselves */
static int
pad_key(int keysym, int mod)
{
    static const struct {
        int pad, digit, other;
    } keys[] = {                /* (SDL has 0 after 9) */
        { SDLK_KP_0, '0', 0 }, { SDLK_KP_1, '1', SDLK_END },
        { SDLK_KP_2, '2', SDLK_DOWN }, { SDLK_KP_3, '3', SDLK_PAGEDOWN },
        { SDLK_KP_4, '4', SDLK_LEFT }, { SDLK_KP_5, '5', 0 },
        { SDLK_KP_6, '6', SDLK_RIGHT }, { SDLK_KP_7, '7', SDLK_HOME },
        { SDLK_KP_8, '8', SDLK_UP }, { SDLK_KP_9, '9', SDLK_PAGEUP },
        { SDLK_KP_ENTER, SDLK_RETURN, SDLK_RETURN }
    };
    unsigned int i;

    for (i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i)
        if (keys[i].pad == keysym)
            return mod & KMOD_NUM ? keys[i].digit : keys[i].other;
    return keysym;
}


/*
  polls all pending events
*/
void
lotr_poll_events(void)
{
    SDL_Event event;

    cdmusic_update();           /* next CD music track when one ends */

    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_KEYDOWN:

                /* Alt+Enter or F11 toggles fullscreen; never reaches the game */
                if (event.key.keysym.sym == SDLK_F11 ||
                    (event.key.keysym.sym == SDLK_RETURN &&
                     (event.key.keysym.mod & KMOD_ALT))) {
                    if (!event.key.repeat)
                        lotr_set_fullscreen(!lotr_fullscreen());
                    break;
                }

                /* F10 cycles the display filter; never reaches the game */
                if (event.key.keysym.sym == SDLK_F10) {
                    if (!event.key.repeat)
                        lotr_display_filter_step(1);
                    break;
                }

                /* F8 switches HD on and off; never reaches the game */
                if (event.key.keysym.sym == SDLK_F8) {
                    if (!event.key.repeat)
                        lotr_set_hd(!hd_on);
                    break;
                }

                /* F7 flips the look: the game does it when it can */
                if (event.key.keysym.sym == SDLK_F7) {
                    if (!event.key.repeat)
                        look_pressed = !look_pressed;
                    break;
                }

                /* F12 keeps a note of what is on the screen (note.c) */
                if (event.key.keysym.sym == SDLK_F12) {
                    if (!event.key.repeat && note_state == 0)
                        note_state = 1;
                    break;
                }

                /* a key: the keyboard is in charge until the mouse moves */
                lotr_pointer_valid = 0;

                if (lotr_input_disabled)
                    break;

                event.key.keysym.sym = pad_key(event.key.keysym.sym,
                                               event.key.keysym.mod);
                {
                    int keysym = walk_key_down(event.key.keysym.sym,
                                               event.key.repeat,
                                               event.key.keysym.mod);

                    if (keysym && lotr_keybufferpos < KEYBOARDBUFFERESIZE)
                        lotr_keybuffer[lotr_keybufferpos++] = keysym;
                }

                switch (event.key.keysym.sym) {
                    case SDLK_ESCAPE:
                        lotr_key_esc_pressed = 1;
                        break;
                    case SDLK_LEFT:
                        lotr_key_left_pressed = 1;
                        break;
                    case SDLK_RIGHT:
                        lotr_key_right_pressed = 1;
                        break;
                    case SDLK_UP:
                        lotr_key_up_pressed = 1;
                        break;
                    case SDLK_DOWN:
                        lotr_key_down_pressed = 1;
                        break;
                    case SDLK_LSHIFT:
                    case SDLK_RSHIFT:
                        lotr_key_shift_pressed = 1;
                        break;
                    case SDLK_LCTRL:
                    case SDLK_RCTRL:
                        lotr_key_ctrl_pressed = 1;
                        break;

                    default:
                        break;
                }

                break;


            case SDL_KEYUP:
                walk_key_up(event.key.keysym.sym);
                /* (Num Lock may have changed since it went down) */
                event.key.keysym.sym = pad_key(event.key.keysym.sym, 0);
                switch (event.key.keysym.sym) {
                    case SDLK_LEFT:
                        lotr_key_left_pressed = 0;
                        break;
                    case SDLK_RIGHT:
                        lotr_key_right_pressed = 0;
                        break;
                    case SDLK_UP:
                        lotr_key_up_pressed = 0;
                        break;
                    case SDLK_DOWN:
                        lotr_key_down_pressed = 0;
                        break;
                    case SDLK_LSHIFT:
                    case SDLK_RSHIFT:
                        lotr_key_shift_pressed = 0;
                        break;
                    case SDLK_LCTRL:
                    case SDLK_RCTRL:
                        lotr_key_ctrl_pressed = 0;
                        break;
                    case SDLK_ESCAPE:
                        /* esc can be only reseted */
                        break;
                    default:
                        break;
                }

                break;

            case SDL_MOUSEMOTION:
                lotr_mouse_moved_ticks = SDL_GetTicks();
                lotr_pointer_valid = 1;
                lotr_pointer_lx = event.motion.x;
                lotr_pointer_ly = event.motion.y;
                if (!lotr_cursor_shown) {
                    SDL_ShowCursor(SDL_ENABLE);
                    lotr_cursor_shown = 1;
                }
                break;

            case SDL_MOUSEBUTTONDOWN:
                lotr_mouse_moved_ticks = SDL_GetTicks();
                if (lotr_input_disabled)
                    break;
                /* the renderer's logical size makes these screen pixels;
                   clicks on the black bars around the picture are dropped */
                {
                    int mx, my;
                    if (!lotr_view_to_screen(event.button.x, event.button.y,
                                             &mx, &my))
                        break;
                    if (event.button.button == SDL_BUTTON_LEFT)
                        lotr_mouse_push(LOTR_MOUSE_LEFT, mx, my);
                    else if (event.button.button == SDL_BUTTON_RIGHT)
                        lotr_mouse_push(LOTR_MOUSE_RIGHT, mx, my);
                }
                break;

            case SDL_MOUSEWHEEL:
                if (lotr_input_disabled || event.wheel.y == 0)
                    break;
                {
                    int up = event.wheel.y > 0;
                    if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                        up = !up;
                    lotr_mouse_push(up ? LOTR_MOUSE_WHEEL_UP
                                    : LOTR_MOUSE_WHEEL_DOWN, 0, 0);
                }
                break;

            case SDL_WINDOWEVENT:
                /* the pointer left, or what it pointed at moved */
                if (event.window.event == SDL_WINDOWEVENT_LEAVE
                    || event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED
                    || event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                    lotr_pointer_valid = 0;
                /* the game's pointer follows the window's scale */
                if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                    lotr_mouse_pointer(lotr_cursor_shape);
                break;

            /* the renderer lost its textures (Direct3D) */
            case SDL_RENDER_DEVICE_RESET:
                hd_flush();
                if (hd_texture)
                    SDL_DestroyTexture(hd_texture);
                hd_texture = NULL;
                hd_failed_w = hd_failed_h = 0;
                break;

                /* SDL_QUIT event (window close) */
            case SDL_QUIT:
                if (close_hook != NULL) {
                    void (*hook)(void) = close_hook;
                    close_hook = NULL;
                    hook();
                }
                exit(0);
                break;

            default:
                break;
        }

    }

}


/*
  what to do before the program ends because its window is closed
*/

void
lotr_set_close_hook(void (*hook)(void))
{
    close_hook = hook;
}



/*
  resets keyboard status
*/
void
lotr_reset_keyboard(void)
{
    lotr_poll_events();

    lotr_keybufferpos = 0;
    lotr_mousebufferpos = 0;

    lotr_key_left_pressed = 0;
    lotr_key_right_pressed = 0;
    lotr_key_up_pressed = 0;
    lotr_key_down_pressed = 0;
    memset(walk_pressed, 0, sizeof(walk_pressed));

    lotr_key_esc_pressed = 0;

}


/*
  was a key pressed?
*/
int
lotr_kb_hit(void)
{
    lotr_poll_events();

    /* a click counts as a key ("press any key", skipping films) */
    return lotr_keybufferpos != 0 || lotr_mousebufferpos != 0;
}


/*
  get last pressed key - return 0 if none
*/
int
lotr_get_key(void)
{
    int i;
    int key;

    lotr_poll_events();

    if (lotr_keybufferpos == 0)
        return 0;

    key = lotr_keybuffer[0];
    lotr_keybufferpos--;

    for (i = 0; i < lotr_keybufferpos; ++i)
        lotr_keybuffer[i] = lotr_keybuffer[i + 1];

    return key;

}


/*
  mouse
*/

static void
lotr_mouse_push(int button, int x, int y)
{
    if (lotr_mousebufferpos >= MOUSEBUFFERSIZE)
        return;
    lotr_mousebuffer[lotr_mousebufferpos].button = button;
    lotr_mousebuffer[lotr_mousebufferpos].x = x;
    lotr_mousebuffer[lotr_mousebufferpos].y = y;
    lotr_mousebufferpos++;
}


int
lotr_get_mouse(int *x, int *y)
{
    int button, i;

    lotr_poll_events();

    if (lotr_mousebufferpos == 0)
        return 0;

    button = lotr_mousebuffer[0].button;
    *x = lotr_mousebuffer[0].x;
    *y = lotr_mousebuffer[0].y;
    lotr_mousebufferpos--;
    for (i = 0; i < lotr_mousebufferpos; ++i)
        lotr_mousebuffer[i] = lotr_mousebuffer[i + 1];

    return button;
}


int
lotr_mouse_held(int *x, int *y)
{
    int wx, wy;
    float lx, ly;

    if (lotr_input_disabled || main_window_renderer == NULL
        || !(SDL_GetMouseState(&wx, &wy) & SDL_BUTTON_LMASK))
        return 0;

    SDL_RenderWindowToLogical(main_window_renderer, wx, wy, &lx, &ly);
    return lotr_view_to_screen((int)lx, (int)ly, x, y);
}


int
lotr_mouse_position(int *x, int *y)
{
    lotr_poll_events();

    /* a pointer hidden for being still points at nothing */
    if (!lotr_pointer_valid || !lotr_cursor_shown || lotr_input_disabled)
        return 0;
    return lotr_view_to_screen(lotr_pointer_lx, lotr_pointer_ly, x, y);
}


/*
  the game's own pointers (setting cursor = game|system): an arrow and a
  pointing hand drawn here as pixel art in the menu's gold and browns,
  given to SDL as colour cursors (so never part of the frame), each art
  pixel a square of the window's whole-number scale
*/

#define CURSOR_ART_W 18
#define CURSOR_ART_H 17
#define CURSOR_MAX_SCALE 8

static const char *const cursor_art[LOTR_POINTERS][CURSOR_ART_H] = {
    {                           /* LOTR_POINTER_ARROW */
     "K.............",
     "KK............",
     "KLK...........",
     "KLGK..........",
     "KLGGK.........",
     "KLGGGK........",
     "KLGGGGK.......",
     "KLGGGGGK......",
     "KLGGGGGGK.....",
     "KLGGGGGGGK....",
     "KLGGGGKKKKK...",
     "KLGKGGK.......",
     "KLK.KGDK......",
     "KK..KGDK......",
     "K....KGDK.....",
     ".....KGDK.....",
     "......KK......",
     },
    {                           /* LOTR_POINTER_HAND */
     ".....KK.......",
     "....KLGK......",
     "....KLGK......",
     "....KLGK......",
     "....KLGKKK....",
     "....KLGKLGKK..",
     "..KKKLGKLGKLK.",
     ".KLGKLGKLGKLGK",
     ".KLGKLGGGGGGGK",
     ".KLGGGGGGGGGDK",
     "..KGGGGGGGGGDK",
     "..KGGGGGGGGGDK",
     "...KGGGGGGGDK.",
     "...KDGGGGGDDK.",
     "....KDDDDDDK..",
     "....KKKKKKKK..",
     "..............",
     },
    {                           /* LOTR_POINTER_DOOR */
     "..KKKKKKKKK...",
     ".KDDDDDDDDDK..",
     "KDDKKKKKKKDDK.",
     "KDKLLLLLLLKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGKGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKLGGDGGGKDK.",
     "KDKGGGGGGGKDK.",
     "KKKKKKKKKKKKK.",
     "..............",
     },
    {                           /* LOTR_POINTER_TALK */
     "....KKKKKK........",
     "..KKDDDDDDK.......",
     ".KDDDDDDDDDK......",
     "KDDDDDDLLLLK......",
     "KDDDDDLLLLLK......",
     "KDDDDLLLKLLK...K..",
     "KDDDGLLLKLLK..KLK.",
     "KDDGLGLLLLLLK..KLK",
     "KDDGGLLLLLLLK...KK",
     ".KDDGLLLLLKK..KKK.",
     ".KDDGLLLLKDK.KLLLK",
     "..KDGGLLLKDK..KKK.",
     "...KGGGLLLKK....KK",
     "...KGGGGLLLK...KLK",
     "...KGGKKGGGK..KLK.",
     "...KGGK.KKK....K..",
     "...KKKK...........",
     },
};

/* hot spot in half art pixels: the arrow's tip, the finger's tip,
   the middle of the door */
static const int cursor_hot2[LOTR_POINTERS][2] = {
    {0, 0}, {11, 1}, {13, 16}, {17, 21}
};


static int lotr_view_height(void);

static Uint32
cursor_colour(char c)
{
    switch (c) {
        case 'K':
            return 0xff180c00;  /* outline: near black, warm */
        case 'D':
            return 0xff602000;  /* dark brown */
        case 'G':
            return 0xfff0a000;  /* the menu border's gold */
        case 'L':
            return 0xfff8e070;  /* light gold */
        default:
            return 0;           /* see-through */
    }
}

/* whole-number scale of the window over the picture (game pixels), 1..8 */
static int
cursor_window_scale(void)
{
    int w, h, s;

    if (main_window == NULL)
        return 1;
    SDL_GetWindowSize(main_window, &w, &h);
    s = w / fb_w;
    if (h / lotr_view_height() < s)
        s = h / lotr_view_height();
    if (s < 1)
        s = 1;
    if (s > CURSOR_MAX_SCALE)
        s = CURSOR_MAX_SCALE;
    return s;
}

static void
cursor_game_free(void)
{
    int i;

    for (i = 0; i < LOTR_POINTERS; ++i) {
        if (cursor_game_made[i] == lotr_cursor_current)
            lotr_cursor_current = NULL;
        if (cursor_game_made[i])
            SDL_FreeCursor(cursor_game_made[i]);
        cursor_game_made[i] = NULL;
    }
    cursor_game_scale = 0;
}

/* the game's pointers at the window's scale; 0 if SDL can't make them */
static int
cursor_game_ready(void)
{
    SDL_Surface *surface;
    Uint32 *row, colour;
    int s, i, x, y;

    if (!cursor_game || cursor_game_failed)
        return 0;
    s = cursor_window_scale();
    if (s == cursor_game_scale)
        return 1;
    cursor_game_free();

    for (i = 0; i < LOTR_POINTERS; ++i) {
        surface = SDL_CreateRGBSurfaceWithFormat(0, CURSOR_ART_W * s,
                                                 CURSOR_ART_H * s, 32,
                                                 SDL_PIXELFORMAT_ARGB8888);
        if (surface == NULL)
            break;
        for (y = 0; y < CURSOR_ART_H * s; ++y) {
            row = (Uint32 *)((Uint8 *)surface->pixels + y * surface->pitch);
            for (x = 0; x < CURSOR_ART_W * s; ++x) {
                /* (rows may be shorter) */
                colour = x / s < (int) strlen(cursor_art[i][y / s])
                    ? cursor_colour(cursor_art[i][y / s][x / s]) : 0;
                row[x] = colour;
            }
        }
        cursor_game_made[i] = SDL_CreateColorCursor(surface,
                                                    cursor_hot2[i][0] * s / 2,
                                                    cursor_hot2[i][1] * s / 2);
        SDL_FreeSurface(surface);
        if (cursor_game_made[i] == NULL)
            break;
    }
    if (i < LOTR_POINTERS) {
        fprintf(stderr, "lotr: game pointer: %s; using the system's\n",
                SDL_GetError());
        cursor_game_free();
        cursor_game_failed = 1;
        return 0;
    }
    cursor_game_scale = s;
    return 1;
}


void
lotr_mouse_pointer(int shape)
{
    SDL_Cursor *cursor;

    if (shape < 0 || shape >= LOTR_POINTERS)
        shape = LOTR_POINTER_ARROW;
    if (cursor_game_ready()) {
        cursor = cursor_game_made[shape];
    } else {
        if (shape == LOTR_POINTER_DOOR || shape == LOTR_POINTER_TALK)
            shape = LOTR_POINTER_HAND;
        if (shape == LOTR_POINTER_HAND && lotr_cursor_hand == NULL)
            lotr_cursor_hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
        if (shape == LOTR_POINTER_ARROW && lotr_cursor_arrow == NULL)
            lotr_cursor_arrow =
                SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
        cursor = shape == LOTR_POINTER_HAND ? lotr_cursor_hand
            : lotr_cursor_arrow;
        /* never leave the hand up for want of an arrow; SDL owns the
           default cursor, so it is not kept in lotr_cursor_arrow */
        if (cursor == NULL && shape == LOTR_POINTER_ARROW)
            cursor = SDL_GetDefaultCursor();
        if (cursor == NULL)
            return;             /* no such pointer here: keep what is shown */
    }
    if (cursor == lotr_cursor_current)
        return;
    SDL_SetCursor(cursor);
    lotr_cursor_shape = shape;
    lotr_cursor_current = cursor;
}


int
lotr_cursor_game(void)
{
    return cursor_game;
}


void
lotr_set_cursor_game(int on)
{
    cursor_game = on != 0;
    lotr_setting_set("cursor", cursor_game ? "game" : "system");
    lotr_mouse_pointer(lotr_cursor_shape);
}


/* hide the cursor once the mouse has been still for a while */
static void
lotr_update_cursor(void)
{
    if (lotr_cursor_shown
        && SDL_GetTicks() - lotr_mouse_moved_ticks > CURSOR_HIDE_MS) {
        SDL_ShowCursor(SDL_DISABLE);
        lotr_cursor_shown = 0;
    }
}



/*
  disable keyboard input
*/
void
lotr_input_disable(void)
{
    lotr_input_disabled = 1;
}

/*
  enable keyboard input
*/
void
lotr_input_enable(void)
{
    lotr_input_disabled = 0;
}


/*
  shows a new screen
*/
SDL_Renderer *
lotr_sdl_renderer(void)
{
    return main_window_renderer;
}


/*
  picture shape: the 4:3 aspect and widescreen
*/

/* height of the picture as shown, in game pixels: 1.2 times the game's
   screen with the 4:3 aspect */
static int
lotr_view_height(void)
{
    return aspect_43 ? fb_h * 6 / 5 : fb_h;
}


/* point lx, ly of the shown picture -> game pixel; 0 if outside */
static int
lotr_view_to_screen(int lx, int ly, int *x, int *y)
{
    if (lx < 0 || ly < 0 || lx >= fb_w || ly >= lotr_view_height())
        return 0;
    *x = lx;
    *y = ly * fb_h / lotr_view_height();
    return 1;
}


/* the renderer shows the picture at its shape, letterboxed; square
   pixels keep whole-number scaling, which 1.2 times taller rows can't */
static void
lotr_apply_view(void)
{
    if (main_window_renderer == NULL)
        return;
    SDL_RenderSetLogicalSize(main_window_renderer, fb_w, lotr_view_height());
    SDL_RenderSetIntegerScale(main_window_renderer,
                              aspect_43 ? SDL_FALSE : SDL_TRUE);
    scanline_scale = 0;
    lotr_mouse_pointer(lotr_cursor_shape);      /* its scale may change */
    /* the pointer is kept in logical coordinates, which a new logical
       size makes stale: it points at nothing until it moves again */
    lotr_pointer_valid = 0;
}


int
lotr_screen_width_wanted(void)
{
    SDL_DisplayMode dm;
    int w;

    if (!widescreen || SDL_GetDesktopDisplayMode(0, &dm) != 0 || dm.h <= 0)
        return SCREEN_WIDTH;

    /* as wide as the monitor's shape, counting taller 4:3 pixels, in
       whole 8 pixel steps (the size of the interface pieces) */
    w = (int)((double)SCREEN_HEIGHT * dm.w / dm.h * (aspect_43 ? 1.2 : 1.0));
    w -= w % 8;
    if (w < SCREEN_WIDTH)
        w = SCREEN_WIDTH;
    if (w > WIDESCREEN_MAX)
        w = WIDESCREEN_MAX;
    return w;
}


void
lotr_system_set_screen_size(int w, int h)
{
    fb_w = w;
    fb_h = h;
    lotr_apply_view();
}


int
lotr_aspect_43(void)
{
    return aspect_43;
}


void
lotr_set_aspect_43(int on)
{
    aspect_43 = on;
    lotr_apply_view();
    lotr_setting_set("aspect", on ? "4:3" : "square");
}


int
lotr_widescreen(void)
{
    return widescreen;
}


void
lotr_set_widescreen(int on)
{
    widescreen = on;
    lotr_setting_set("widescreen", on ? "on" : "off");
}



/*
  display filters
*/

int
lotr_display_filter(void)
{
    return display_filter;
}


const char *
lotr_display_filter_name(void)
{
    return display_filter_names[display_filter];
}


/* the window title says which filter is on and HD, unless default */
static void
lotr_update_title(void)
{
    char title[64];

    if (main_window == NULL)
        return;
    if (display_filter == LOTR_DISPLAY_SHARP)
        snprintf(title, sizeof(title), "Lord of the Rings%s",
                 hd_on ? " (HD)" : "");
    else
        snprintf(title, sizeof(title), "Lord of the Rings (%s%s)",
                 display_filter == LOTR_DISPLAY_SMOOTH ? "smooth" : "CRT",
                 hd_on ? ", HD" : "");
    SDL_SetWindowTitle(main_window, title);
}


void
lotr_display_filter_set(int filter)
{
    if (filter < 0 || filter >= LOTR_DISPLAY_FILTERS)
        return;
    display_filter = filter;
    lotr_update_title();
}


void
lotr_display_filter_step(int delta)
{
    lotr_display_filter_set((display_filter + delta + LOTR_DISPLAY_FILTERS)
                            % LOTR_DISPLAY_FILTERS);
    lotr_setting_set("display", lotr_display_filter_name());
    fprintf(stderr, "lotr: display filter: %s\n", lotr_display_filter_name());
}



/*
  HD presentation, remembered in settings.txt
*/

int
lotr_hd(void)
{
    return hd_on;
}


/* on or off without reading the pack again */
void
lotr_show_hd(int on)
{
    hd_on = on != 0;
    lotr_update_title();
    lotr_setting_set("hd", hd_on ? "on" : "off");
}


/* F7 pressed (an odd number of times) since the last call that took it */
int
lotr_look_pressed(void)
{
    int pressed = look_pressed;

    look_pressed = 0;
    return pressed;
}


/*
  F12: the window's picture for note.c
*/

/* before it is presented, at the window's own resolution */
static void
lotr_note_take(void)
{
    int w, h, lw, lh;

    note_state = 2;
    if (SDL_GetRendererOutputSize(main_window_renderer, &w, &h) != 0)
        return;
    note_shot = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24,
                                               SDL_PIXELFORMAT_RGB24);
    if (note_shot == NULL)
        return;
    /* all of the window, the bars beside the picture too */
    SDL_RenderGetLogicalSize(main_window_renderer, &lw, &lh);
    SDL_RenderSetLogicalSize(main_window_renderer, 0, 0);
    if (SDL_RenderReadPixels(main_window_renderer, NULL,
                             SDL_PIXELFORMAT_RGB24, note_shot->pixels,
                             note_shot->pitch) != 0) {
        fprintf(stderr, "lotr: note: no picture: %s\n", SDL_GetError());
        SDL_FreeSurface(note_shot);
        note_shot = NULL;
    }
    SDL_RenderSetLogicalSize(main_window_renderer, lw, lh);
}


int
lotr_note_pressed(void)
{
    return note_state == 2;
}


typedef struct {
    SDL_Surface *shot;
    char path[1100];
} NoteWrite;

static int
lotr_note_write(void *data)
{
    NoteWrite *n = data;

    if (!stbi_write_png(n->path, n->shot->w, n->shot->h, 3, n->shot->pixels,
                        n->shot->pitch))
        fprintf(stderr, "lotr: note: can not write %s\n", n->path);
    SDL_FreeSurface(n->shot);
    free(n);
    return 0;
}


void
lotr_note_picture(const char *path)
{
    NoteWrite *n;
    SDL_Surface *shot = note_shot;

    note_state = 0;
    note_shot = NULL;
    if (shot == NULL)
        return;
    if (path == NULL || (n = malloc(sizeof(*n))) == NULL) {
        SDL_FreeSurface(shot);
        return;
    }
    n->shot = shot;
    snprintf(n->path, sizeof(n->path), "%s", path);

    /* a big window's takes a second: not while the game waits */
    SDL_WaitThread(note_thread, NULL);
    note_thread = SDL_CreateThread(lotr_note_write, "note", n);
    if (note_thread == NULL)
        lotr_note_write(n);
}


void
lotr_set_hd(int on)
{
    /* switching on reads the pack again, for artists trying it out */
    if (on && !hd_on)
        hd_flush();
    hd_on = on != 0;
    lotr_update_title();
    lotr_setting_set("hd", hd_on ? "on" : "off");
    fprintf(stderr, "lotr: hd: %s\n", hd_on ? "on" : "off");
}



/* live 3D characters in HD (hd/models), remembered in settings.txt */
int
lotr_hd_models(void)
{
    return hd3d_enabled();
}


void
lotr_set_hd_models(int on)
{
    hd3d_set_enabled(on);
    lotr_setting_set("hd_models", on ? "on" : "off");
    fprintf(stderr, "lotr: hd: 3D models %s\n", on ? "on" : "off");
}


/* HD props (hd/props), remembered in settings.txt */
int
lotr_hd_props(void)
{
    return hdprops_enabled();
}


void
lotr_set_hd_props(int on)
{
    hdprops_set_enabled(on);
    lotr_setting_set("hd_props", on ? "on" : "off");
    fprintf(stderr, "lotr: hd: props %s\n", on ? "on" : "off");
}


int
lotr_hd_under_tree(int map, int x, int y)
{
    return hdprops_under_tree(map, x, y);
}


int
lotr_hd_furniture(int map, int x, int y)
{
    return hdprops_furniture(map, x, y);
}


void
lotr_hd_idle_actions(int on)
{
    hd3d_set_actions(on);
}


int
lotr_hd_animating(void)
{
    return main_window_renderer != NULL && hd_on && hd_ready(fb_w, fb_h)
        && (hd3d_drawn() || hd_water_shown());
}



/*
  fullscreen, remembered in settings.txt
*/

int
lotr_fullscreen(void)
{
    return main_window != NULL && (SDL_GetWindowFlags(main_window)
                                   & SDL_WINDOW_FULLSCREEN_DESKTOP);
}


static void
lotr_apply_fullscreen(int on)
{
    if (main_window == NULL)
        return;
    SDL_SetWindowFullscreen(main_window,
                            on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}


void
lotr_set_fullscreen(int on)
{
    lotr_apply_fullscreen(on);
    lotr_setting_set("fullscreen", on ? "on" : "off");
}



/*
  volumes in percent
*/

void
lotr_set_effects_volume(int percent)
{
#ifdef HAVE_LIBSDL_MIXER
    Mix_Volume(-1, percent * MIX_MAX_VOLUME / 100);
#else
    (void)percent;
#endif
}


void
lotr_set_music_volume(int percent)
{
#ifdef HAVE_LIBSDL_MIXER
    Mix_VolumeMusic(percent * MIX_MAX_VOLUME / 100);
#else
    (void)percent;
#endif
}


/*
  streaming texture of the given size for a filtered frame, drawn with
  smooth scaling; filter_pixels can hold one frame of it
*/

static SDL_Texture *
lotr_filter_texture(int w, int h)
{
    if (filter_texture != NULL
        && (filter_texture_w != w || filter_texture_h != h)) {
        SDL_DestroyTexture(filter_texture);
        filter_texture = NULL;
        free(filter_pixels);
        filter_pixels = NULL;
    }

    if (filter_texture == NULL) {
        filter_texture = SDL_CreateTexture(main_window_renderer,
                                           SDL_PIXELFORMAT_ARGB8888,
                                           SDL_TEXTUREACCESS_STREAMING, w, h);
        filter_pixels = malloc((size_t)w * h * sizeof(Uint32));
        if (filter_texture == NULL || filter_pixels == NULL) {
            fprintf(stderr, "lotr: display filter disabled: %s\n",
                    SDL_GetError());
            if (filter_texture != NULL)
                SDL_DestroyTexture(filter_texture);
            filter_texture = NULL;
            free(filter_pixels);
            filter_pixels = NULL;
            display_filter = LOTR_DISPLAY_SHARP;
            return NULL;
        }
        SDL_SetTextureScaleMode(filter_texture, SDL_ScaleModeLinear);
        filter_texture_w = w;
        filter_texture_h = h;
    }

    return filter_texture;
}


/*
  darkened lines between the rows of game pixels, one texture row per
  window pixel row; needs at least 3 window pixels per game pixel
*/

static void
lotr_draw_scanlines(void)
{
    float sx, sy;
    int n, rows, i, r;
    Uint32 *line;
    Uint8 alpha;

    /* window pixels per game row (1.2 times more with the 4:3 aspect) */
    SDL_RenderGetScale(main_window_renderer, &sx, &sy);
    sy = sy * lotr_view_height() / fb_h;
    n = (int)(sy + 0.5f);
    if (n < 3)
        return;

    if (scanline_texture == NULL || scanline_scale != n * 10000 + fb_h) {
        if (scanline_texture != NULL)
            SDL_DestroyTexture(scanline_texture);
        rows = fb_h * n;
        scanline_texture = SDL_CreateTexture(main_window_renderer,
                                             SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STATIC, 1,
                                             rows);
        line = malloc(rows * sizeof(Uint32));
        if (scanline_texture == NULL || line == NULL) {
            free(line);
            scanline_scale = 0;
            return;
        }

        /* the last row of each game pixel is darkest, the one before it
           a little dark on large windows: transparent black otherwise */
        for (i = 0; i < rows; ++i) {
            r = i % n;
            if (r == n - 1)
                alpha = 0x80;
            else if (n >= 5 && r == n - 2)
                alpha = 0x30;
            else
                alpha = 0;
            line[i] = (Uint32)alpha << 24;
        }
        SDL_UpdateTexture(scanline_texture, NULL, line, sizeof(Uint32));
        free(line);
        SDL_SetTextureBlendMode(scanline_texture, SDL_BLENDMODE_BLEND);
        /* rows match window rows only at a whole scale */
        SDL_SetTextureScaleMode(scanline_texture,
                                sy == (float)n ? SDL_ScaleModeNearest
                                : SDL_ScaleModeLinear);
        scanline_scale = n * 10000 + fb_h;
    }

    SDL_RenderCopy(main_window_renderer, scanline_texture, NULL, NULL);
}


/*
  smooth: hq4x, then smooth scaling to the window
*/

static void
lotr_present_smooth(SDL_Surface *frame)
{
    SDL_Texture *texture;

    texture = lotr_filter_texture(fb_w * 4, fb_h * 4);
    if (texture == NULL)
        return;

    hq4x_32((const uint32_t *)frame->pixels, filter_pixels,
            fb_w, fb_h);
    SDL_UpdateTexture(texture, NULL, filter_pixels,
                      fb_w * 4 * sizeof(Uint32));
    SDL_RenderCopy(main_window_renderer, texture, NULL, NULL);
}


/*
  CRT: slightly soft pixels and scanlines
*/

static void
lotr_present_crt(SDL_Surface *frame)
{
    SDL_Texture *texture;
    const Uint32 *src;
    Uint32 *dst;
    Uint32 c;
    int x, y, i, w;
    static Uint8 boost[256];

    if (boost[255] == 0)
        for (i = 0; i < 256; ++i)
            boost[i] = i * CRT_BOOST / 256 > 255 ? 255 : i * CRT_BOOST / 256;

    w = fb_w * CRT_PRESCALE;
    texture = lotr_filter_texture(w, fb_h * CRT_PRESCALE);
    if (texture == NULL)
        return;

    for (y = 0; y < fb_h; ++y) {
        src = (const Uint32 *)((const Uint8 *)frame->pixels
                               + y * frame->pitch);
        dst = filter_pixels + (size_t)y * CRT_PRESCALE * w;
        for (x = 0; x < fb_w; ++x) {
            c = 0xff000000u | (Uint32)boost[(src[x] >> 16) & 0xff] << 16
                | (Uint32)boost[(src[x] >> 8) & 0xff] << 8
                | boost[src[x] & 0xff];
            for (i = 0; i < CRT_PRESCALE; ++i)
                *dst++ = c;
        }
        for (i = 1; i < CRT_PRESCALE; ++i)
            memcpy(filter_pixels + ((size_t)y * CRT_PRESCALE + i) * w,
                   filter_pixels + (size_t)y * CRT_PRESCALE * w,
                   w * sizeof(Uint32));
    }

    SDL_UpdateTexture(texture, NULL, filter_pixels, w * sizeof(Uint32));
    SDL_RenderCopy(main_window_renderer, texture, NULL, NULL);
    lotr_draw_scanlines();
}


/*
  sharp pixels at a non-whole scale (the 4:3 aspect): enlarge by whole
  numbers with sharp edges, then smoothly to the exact size, so every
  row and column looks the same and only their edges blend
*/

/* whole numbers at or above the window pixels per game pixel, at most
   max (none if 0) */
static void
lotr_prescale(int *pkx, int *pky, int max)
{
    float sx, sy;
    int kx, ky;

    SDL_RenderGetScale(main_window_renderer, &sx, &sy);
    sy = sy * lotr_view_height() / fb_h;
    kx = (int)sx;
    if (kx < sx)
        kx++;
    ky = (int)sy;
    if (ky < sy)
        ky++;
    if (kx < 1)
        kx = 1;
    if (ky < 1)
        ky = 1;
    if (max > 0 && kx > max)
        kx = max;
    if (max > 0 && ky > max)
        ky = max;
    *pkx = kx;
    *pky = ky;
}


static void
lotr_present_sharp_scaled(SDL_Surface *frame)
{
    SDL_Texture *texture;
    const Uint32 *src;
    Uint32 *dst;
    int kx, ky, w, x, y, i;

    lotr_prescale(&kx, &ky, SHARP_PRESCALE_MAX);
    w = fb_w * kx;
    texture = lotr_filter_texture(w, fb_h * ky);
    if (texture == NULL)
        return;

    for (y = 0; y < fb_h; ++y) {
        src = (const Uint32 *)((const Uint8 *)frame->pixels
                               + y * frame->pitch);
        dst = filter_pixels + (size_t)y * ky * w;
        for (x = 0; x < fb_w; ++x)
            for (i = 0; i < kx; ++i)
                *dst++ = src[x];
        for (i = 1; i < ky; ++i)
            memcpy(filter_pixels + ((size_t)y * ky + i) * w,
                   filter_pixels + (size_t)y * ky * w, w * sizeof(Uint32));
    }

    SDL_UpdateTexture(texture, NULL, filter_pixels, w * sizeof(Uint32));
    SDL_RenderCopy(main_window_renderer, texture, NULL, NULL);
}


/*
  HD: the map from the draw list at the window's resolution (hd.c), the
  rest of the screen over it. With square pixels at a whole scale it is
  drawn straight to the window; otherwise into a texture at whole
  multiples of the game's pixels, then smoothly to the window as the
  sharp filter does. Smooth (hq4x) is not used; CRT keeps its brightness
  and scanlines. Returns 0 if it could not draw.
*/

static int
lotr_present_hd(Uint8 *newscreen)
{
    int kx, ky;

    if (!aspect_43 && display_filter != LOTR_DISPLAY_CRT) {
        hd_draw(main_window_renderer, newscreen, active_palette, 1, 1,
                hd_between);
        return 1;
    }

    if (!SDL_RenderTargetSupported(main_window_renderer))
        return 0;

    /* at least the window's resolution (no sharp-filter cap), as far as
       the renderer's largest texture allows */
    lotr_prescale(&kx, &ky, 0);
    {
        SDL_RendererInfo info;

        if (SDL_GetRendererInfo(main_window_renderer, &info) == 0) {
            if (info.max_texture_width > 0)
                while (kx > 1 && fb_w * kx > info.max_texture_width)
                    --kx;
            if (info.max_texture_height > 0)
                while (ky > 1 && fb_h * ky > info.max_texture_height)
                    --ky;
        }
    }
    if (fb_w * kx == hd_failed_w && fb_h * ky == hd_failed_h)
        return 0;
    if (hd_texture != NULL
        && (hd_texture_w != fb_w * kx || hd_texture_h != fb_h * ky)) {
        SDL_DestroyTexture(hd_texture);
        hd_texture = NULL;
    }
    if (hd_texture == NULL) {
        hd_texture = SDL_CreateTexture(main_window_renderer,
                                       SDL_PIXELFORMAT_ARGB8888,
                                       SDL_TEXTUREACCESS_TARGET,
                                       fb_w * kx, fb_h * ky);
        if (hd_texture == NULL) {
            /* remembered, so it is not tried again every frame */
            fprintf(stderr, "lotr: hd: cannot draw at %dx%d: %s\n",
                    fb_w * kx, fb_h * ky, SDL_GetError());
            hd_failed_w = fb_w * kx;
            hd_failed_h = fb_h * ky;
            return 0;
        }
        SDL_SetTextureScaleMode(hd_texture, SDL_ScaleModeLinear);
        hd_texture_w = fb_w * kx;
        hd_texture_h = fb_h * ky;
        fprintf(stderr, "lotr: hd: drawing at %dx%d\n", hd_texture_w,
                hd_texture_h);
    }

    if (SDL_SetRenderTarget(main_window_renderer, hd_texture) != 0)
        return 0;
    SDL_RenderClear(main_window_renderer);
    hd_draw(main_window_renderer, newscreen, active_palette, kx, ky,
            hd_between);
    SDL_SetRenderTarget(main_window_renderer, NULL);

    SDL_RenderCopy(main_window_renderer, hd_texture, NULL, NULL);
    if (display_filter == LOTR_DISPLAY_CRT) {
        /* brighter by CRT_BOOST / 256, as lotr_present_crt() */
        Uint8 m = (CRT_BOOST - 256) * 255 / 256;
        SDL_SetTextureBlendMode(hd_texture, SDL_BLENDMODE_ADD);
        SDL_SetTextureColorMod(hd_texture, m, m, m);
        SDL_RenderCopy(main_window_renderer, hd_texture, NULL, NULL);
        SDL_SetTextureColorMod(hd_texture, 255, 255, 255);
        SDL_SetTextureBlendMode(hd_texture, SDL_BLENDMODE_NONE);
        lotr_draw_scanlines();
    }
    return 1;
}


/*
  shows a new screen
*/

void
lotr_show_screen(Uint8 *newscreen)
{
    SDL_Surface *src;
    SDL_Surface *frame;
    SDL_Texture *texture;

    if (main_window_renderer == NULL)
        return;

    /* convert pixels to 8-bit SDL surface */
    src = SDL_CreateRGBSurfaceFrom(
        newscreen, fb_w, fb_h, 8, fb_w, 0, 0, 0, 0);
    SDL_SetPaletteColors(src->format->palette, active_palette, 0, 256);

    SDL_RenderClear(main_window_renderer);

    if (hd_on && hd_ready(fb_w, fb_h) && lotr_present_hd(newscreen)) {
        /* drawn */
    } else if (display_filter == LOTR_DISPLAY_SHARP && !aspect_43) {
        texture = SDL_CreateTextureFromSurface(main_window_renderer, src);
        SDL_RenderCopy(main_window_renderer, texture, NULL, NULL);
        SDL_DestroyTexture(texture);
    } else {
        /* the filters work on 32-bit pixels */
        frame = SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ARGB8888, 0);
        if (frame != NULL) {
            if (display_filter == LOTR_DISPLAY_SMOOTH)
                lotr_present_smooth(frame);
            else if (display_filter == LOTR_DISPLAY_CRT)
                lotr_present_crt(frame);
            else
                lotr_present_sharp_scaled(frame);
            SDL_FreeSurface(frame);
        }
    }

    /* over everything, at the window's resolution */
    overlay_draw(main_window_renderer, OVERLAY_TOP, 1,
                 (float)lotr_view_height() / fb_h);

    if (note_state == 1)
        lotr_note_take();

    SDL_RenderPresent(main_window_renderer);

    SDL_FreeSurface(src);

    lotr_update_cursor();
}


/*
  HD in-between frames
*/

int
lotr_can_show_between(void)
{
    return main_window_renderer != NULL && hd_on && hd_ready(fb_w, fb_h)
        && hd_has_between();
}


void
lotr_show_screen_between(Uint8 *newscreen, int t)
{
    if (!lotr_can_show_between())
        return;
    hd_between = t > 0 && t < 256 ? t : 0;
    lotr_show_screen(newscreen);
    hd_between = 0;
}


/*
  return key states
*/

int
lotr_key_left()
{
    return lotr_key_left_pressed || walk_pressed[0];
}

int
lotr_key_right()
{
    return lotr_key_right_pressed || walk_pressed[1];
}

int
lotr_key_up()
{
    return lotr_key_up_pressed || walk_pressed[2];
}

int
lotr_key_down()
{
    return lotr_key_down_pressed || walk_pressed[3];
}

int
lotr_key_esc()
{
    return lotr_key_esc_pressed;
}

int
lotr_key_shift()
{
    return lotr_key_shift_pressed;
}

int
lotr_key_ctrl()
{
    return lotr_key_ctrl_pressed;
}


/*
  sets palette
*/
void
lotr_system_set_palette(Uint8 *palette, int firstcolor, int ncolors)
{
    int i, c;

    if (ncolors > 0x100)
        return;

    for (i = 0; i < ncolors; ++i) {
        c = firstcolor + i;
        active_palette[c].r = palette[3 * (i + firstcolor) + 0] * 4;
        active_palette[c].g = palette[3 * (i + firstcolor) + 1] * 4;
        active_palette[c].b = palette[3 * (i + firstcolor) + 2] * 4;
    }
}
