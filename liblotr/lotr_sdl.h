/****************************************************************************

    lotr_sdl.h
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


#ifndef _LORD_SDL_H
#define _LORD_SDL_H

#include <SDL.h>

#if SDL_MAJOR_VERSION == 2
#  include <SDL_keyboard.h>
#else
#  include <SDL_keysym.h>
#endif


#define KEY_ENTER       SDLK_RETURN
#define KEY_BACKSPACE   SDLK_BACKSPACE

#define KEY_LEFT        SDLK_LEFT
#define KEY_RIGHT       SDLK_RIGHT
#define KEY_UP          SDLK_UP
#define KEY_DOWN        SDLK_DOWN
#define KEY_PAGEUP      SDLK_PAGEUP
#define KEY_PAGEDOWN    SDLK_PAGEDOWN
#define KEY_HOME        SDLK_HOME
#define KEY_END         SDLK_END
#define KEY_TAB         SDLK_TAB

#define KEY_QUICKSAVE   SDLK_F5
#define KEY_QUICKLOAD   SDLK_F9


/* initialize SDL */
extern void lotr_system_init(void);

/* quit SDL */
extern void lotr_system_close(void);


/* play sound sample */
extern void play_sample(Uint8 *data, int size);
extern void play_sample_part(Uint8 *data, int size, int from_ms, int ms,
                             int percent);

/* 8 bit, 22 kHz, mono sound to the mixer's format, SAMPLE_GROWTH times as
   many bytes; and playing sound that is in it already */
#define SAMPLE_GROWTH 8
extern void sample_convert(Uint8 *out, const Uint8 *data, int size, int from,
                           int to, int is_signed);
extern void play_sample_converted(Uint8 *pcm, int size);

/* a .wav file in the mixer's format (SDL_free() it), NULL if there is none
   that can be read; and playing part of it, as play_sample_part() */
extern Uint8 *sample_load_wav(const char *path, int *size);
extern void play_sample_converted_part(const Uint8 *pcm, int size,
                                       int from_ms, int ms, int percent);

/* stop sample */
extern void stop_sample(Uint8 *data);

/* are we playing a sound? */
extern int playing_sample(void);


/* polls all pending events */
extern void lotr_poll_events(void);

/* resets keyboard status */
extern void lotr_reset_keyboard(void);

/* was a key pressed? */
extern int lotr_kb_hit(void);

/* get last pressed key - return 0 if none */
extern int lotr_get_key(void);

/* mouse: next click or wheel turn, 0 if none; x, y in screen pixels
   (320x200) */
#define LOTR_MOUSE_LEFT       1
#define LOTR_MOUSE_RIGHT      2
#define LOTR_MOUSE_WHEEL_UP   3
#define LOTR_MOUSE_WHEEL_DOWN 4
extern int lotr_get_mouse(int *x, int *y);

/* is the left button held down? where, in screen pixels */
extern int lotr_mouse_held(int *x, int *y);

/* where the pointer is over the game's screen (screen pixels, like
   clicks); 0 if it is outside, hidden for being still, or has not moved
   since the game started or a key was pressed */
extern int lotr_mouse_position(int *x, int *y);

/* pointer shape */
#define LOTR_POINTER_ARROW 0
#define LOTR_POINTER_HAND  1
#define LOTR_POINTER_DOOR  2     /* the hand, with the system's pointers */
#define LOTR_POINTER_TALK  3     /* likewise */
#define LOTR_POINTERS      4
extern void lotr_mouse_pointer(int shape);

/* the game's own pointers (drawn arrow and hand) rather than the
   system's; on by default, remembered in settings.txt (cursor =
   game|system); the system's are used if SDL can't make them */
extern int lotr_cursor_game(void);
extern void lotr_set_cursor_game(int on);

/* disable keyboard input */
extern void lotr_input_disable(void);

/* enable keyboard input */
extern void lotr_input_enable(void);



/* W A S D are the arrow keys while this is on (the map, the menu bar, a
   fight); the game turns it off where letters are letters. A key held
   since it was on stays an arrow until it is let go */
extern void lotr_letters_walk(int on);

/* return key states (arrow keys, or W A S D) */
extern int lotr_key_left();
extern int lotr_key_right();
extern int lotr_key_up();
extern int lotr_key_down();
extern int lotr_key_esc();
extern int lotr_key_shift();
extern int lotr_key_ctrl();




#if SDL_MAJOR_VERSION >= 2
/* renderer, for drawing movies straight to the window */
extern SDL_Renderer *lotr_sdl_renderer(void);
#endif

/* shows a new screen */
extern void lotr_show_screen(Uint8 *newscreen);


/* display filters applied when a screen is shown (F10 cycles them) */
#define LOTR_DISPLAY_SHARP   0
#define LOTR_DISPLAY_SMOOTH  1
#define LOTR_DISPLAY_CRT     2
#define LOTR_DISPLAY_FILTERS 3

/* current display filter */
extern int lotr_display_filter(void);

/* name of the current display filter, as stored in settings.txt */
extern const char *lotr_display_filter_name(void);

/* select a display filter */
extern void lotr_display_filter_set(int filter);

/* step through the display filters and remember the one chosen */
extern void lotr_display_filter_step(int delta);

/* picture shape: pixels 1.2 times taller as on a 4:3 monitor, and a
   game screen as wide as the monitor; both remembered in settings.txt */
extern int lotr_aspect_43(void);
extern void lotr_set_aspect_43(int on);
extern int lotr_widescreen(void);
extern void lotr_set_widescreen(int on);   /* graphics_apply_screen_mode() */

/* width of the game's screen the current settings want */
extern int lotr_screen_width_wanted(void);

/* the game's screen changed size */
extern void lotr_system_set_screen_size(int w, int h);

/* HD presentation (F8): the map drawn at the window's resolution from
   map_display()'s draw list, with art from the "hd" pack if present;
   remembered in settings.txt */
extern int lotr_hd(void);
extern void lotr_set_hd(int on);
extern void lotr_show_hd(int on);       /* keeps the pack as it was read */
/* called once when the window is closed, before the program ends */
extern void lotr_set_close_hook(void (*hook)(void));
extern int lotr_look_pressed(void);     /* F7: flip the look */

/* F12: 1 once the window's picture was taken; it must then be written to a
   PNG (in the background) or, with NULL, dropped */
extern int lotr_note_pressed(void);
extern void lotr_note_picture(const char *path);

/* HD live 3D characters (hd/models/<character>.glb) on or off; on by
   default, remembered in settings.txt (hd_models) */
extern int lotr_hd_models(void);
extern void lotr_set_hd_models(int on);

/* HD props (hd/props/<map>/props.txt: scenery sprites stood on the map)
   on or off; on by default, remembered in settings.txt (hd_props) */
extern int lotr_hd_props(void);
extern void lotr_set_hd_props(int on);

/* terrain cell x, y of a map lies under the crown of an HD tree, clear of
   its trunk: free to walk while the trees are shown (HD and its props) */
extern int lotr_hd_under_tree(int map, int x, int y);

/* furniture that only the HD props have stands on it: in the way while
   they are shown */
extern int lotr_hd_furniture(int map, int x, int y);

/* HD in-between frames: can the frame just shown be shown again part of
   the way to the next game tick? Only while HD draws the map and the
   pack has in-between walking frames (hd/shapes/<character>/
   <id>_<frame>_<sub>.png) or a live 3D character is on screen */
extern int lotr_can_show_between(void);

/* is a live 3D character on screen (it moves by itself, so the frame is
   worth showing again between game ticks even if nothing else moves)? */
extern int lotr_hd_animating(void);

/* the map is shown normally (no dialog, spot script or combat): live
   3D characters standing still may play their idle actions */
extern void lotr_hd_idle_actions(int on);

/* as lotr_show_screen(), t/256 of a game tick later: what the draw list
   expects to move is drawn that far along, walking frames from the
   pack's in-betweens; the 8-bit screen is not touched */
extern void lotr_show_screen_between(Uint8 *newscreen, int t);

/* fullscreen on? */
extern int lotr_fullscreen(void);

/* switch fullscreen and remember it in settings.txt */
extern void lotr_set_fullscreen(int on);

/* sound effect and music volume, 0-100 */
extern void lotr_set_effects_volume(int percent);
extern void lotr_set_music_volume(int percent);


/* sets palette */
extern void lotr_system_set_palette(Uint8 *palette, int firstcolor,
                                    int ncolors);




#endif /* _LORD_SDL_H */
