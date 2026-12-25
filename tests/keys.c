/*
  the number pad: digits with Num Lock on, arrows and the like without, as on
  a DOS keyboard. Needs no game data, no screen and no sound.
*/

/* lotr.h must be included first */
#include "lotr.h"
#include "lotr_sdl.h"
#include "check.h"

#include <SDL.h>

static void
press(SDL_Keycode sym, int mod, int down)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.keysym.sym = sym;
    e.key.keysym.mod = mod;
    SDL_PushEvent(&e);
}

/* the key the game gets from a press */
static int
gets(SDL_Keycode sym, int mod)
{
    int key;

    press(sym, mod, 1);
    press(sym, mod, 0);
    key = lotr_get_key();
    while (lotr_get_key());
    return key;
}

int
main(void)
{
    static const SDL_Keycode pad[10] = {
        SDLK_KP_0, SDLK_KP_1, SDLK_KP_2, SDLK_KP_3, SDLK_KP_4,
        SDLK_KP_5, SDLK_KP_6, SDLK_KP_7, SDLK_KP_8, SDLK_KP_9
    };
    static const char *const files[] = { NULL };
    char what[60];
    int i;

    check_make_home();
    setenv("SDL_VIDEODRIVER", "dummy", 1);
    setenv("SDL_AUDIODRIVER", "dummy", 1);
    setenv("SDL_RENDER_DRIVER", "software", 1);
    lotr_system_init();
    while (lotr_get_key());

    for (i = 0; i < 10; ++i) {
        snprintf(what, sizeof(what), "Num Lock on, %d", i);
        check(what, gets(pad[i], KMOD_NUM), '0' + i);
    }
    check("the row above the letters", gets('7', KMOD_NONE), '7');
    check("off, 8", gets(SDLK_KP_8, KMOD_NONE), KEY_UP);
    check("off, 2", gets(SDLK_KP_2, KMOD_NONE), KEY_DOWN);
    check("off, 4", gets(SDLK_KP_4, KMOD_NONE), KEY_LEFT);
    check("off, 6", gets(SDLK_KP_6, KMOD_NONE), KEY_RIGHT);
    check("off, 9", gets(SDLK_KP_9, KMOD_NONE), KEY_PAGEUP);
    check("off, 3", gets(SDLK_KP_3, KMOD_NONE), KEY_PAGEDOWN);
    check("off, 7", gets(SDLK_KP_7, KMOD_NONE), KEY_HOME);
    check("off, 1", gets(SDLK_KP_1, KMOD_NONE), KEY_END);
    check("Enter", gets(SDLK_KP_ENTER, KMOD_NUM), KEY_ENTER);

    /* walking: held as long as the key is */
    press(SDLK_KP_8, KMOD_NONE, 1);
    lotr_poll_events();
    check("8 held walks up", lotr_key_up(), 1);
    press(SDLK_KP_8, KMOD_NONE, 0);
    lotr_poll_events();
    check("and stops", lotr_key_up(), 0);
    press(SDLK_KP_4, KMOD_NONE, 1);
    press(SDLK_KP_4, KMOD_NUM, 0);
    lotr_poll_events();
    check("also if Num Lock was pressed meanwhile", lotr_key_left(), 0);
    press(SDLK_KP_6, KMOD_NUM, 1);
    lotr_poll_events();
    check("a digit does not walk", lotr_key_right(), 0);
    press(SDLK_KP_6, KMOD_NUM, 0);
    press(SDLK_UP, KMOD_NONE, 1);
    lotr_poll_events();
    check("the arrow keys as ever", lotr_key_up(), 1);
    press(SDLK_UP, KMOD_NONE, 0);
    lotr_poll_events();
    check("and let go", lotr_key_up(), 0);

    lotr_system_close();
    return check_end(files);
}
