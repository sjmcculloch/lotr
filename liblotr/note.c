/****************************************************************************

    note.c
    F12: something looks wrong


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


/*
  The player goes on playing; whoever looks into it later finds in
  <saves>/notes/<date-time>/
    picture.png   the window as it was when F12 was pressed
    savegame.1    the game at that moment (in the middle of a fight or a
                  script too, where F5 refuses); copied into the saves
                  folder it loads like any other
    note.txt      where and what
  Nothing of the game changes, the player's own saves neither.
*/

#include "lotr.h"
#include "character.h"
#include "combat.h"
#include "fightui.h"
#include "game.h"
#include "graphics.h"
#include "gui.h"
#include "lotr_sdl.h"
#include "map.h"
#include "note.h"
#include "parchment.h"
#include "partybar.h"
#include "utils.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#ifdef WIN32
#include <direct.h>
#endif


static int
note_mkdir(const char *path)
{
#ifdef WIN32
    return _mkdir(path) == 0;
#else
    return mkdir(path, S_IRWXU) == 0;
#endif
}


/* a new folder for this note */
static int
note_folder(char *dir, size_t size, char *when, size_t when_size)
{
    char base[900];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int i;

    if (tm == NULL || !strftime(when, when_size, "%Y-%m-%d_%H-%M-%S", tm))
        snprintf(when, when_size, "note");
    snprintf(base, sizeof(base), "%s", lotr_homedir_filename("notes"));
    note_mkdir(base);           /* fails harmlessly if it is there */

    /* two within a second */
    for (i = 1; i < 10; ++i) {
        if (i == 1)
            snprintf(dir, size, "%s/%s", base, when);
        else
            snprintf(dir, size, "%s/%s_%d", base, when, i);
        if (note_mkdir(dir))
            return 1;
    }
    return 0;
}


static void
note_text(const char *path, const char *when, int saved)
{
    Character *leader = game_get_leader();
    Character *party[LOTR_PARTY_SIZE];
    FILE *file = fopen(path, "w");
    int i, n = game_get_party_characters(party);

    if (file == NULL)
        return;
    fprintf(file, "time       %s\n", when);
    fprintf(file, "saved      %s\n", saved ? "yes" : "no");
    fprintf(file, "dialog     %d\n", gui_mode());
    fprintf(file, "fight      %s\n", combat_get_mode() ? "yes" : "no");
    fprintf(file, "script     %s\n", game_script_runs() ? "running" : "no");
    if (leader != NULL) {
        fprintf(file, "map        %d %s\n", map_get_id(), game_place_name());
        fprintf(file, "leader     %s at %d,%d facing %d\n", leader->name,
                leader->x, leader->y, leader->direction);
        for (i = 0; i < n; ++i)
            fprintf(file, "party      %d %s life %d at %d,%d\n",
                    party[i]->id, party[i]->name, party[i]->life,
                    party[i]->x, party[i]->y);
    }
    fprintf(file, "look       hd %d models %d display %s 4:3 %d wide %d"
            " bar %d fight screen %d parchment %d\n", lotr_hd(),
            lotr_hd_models(), lotr_display_filter_name(), lotr_aspect_43(),
            lotr_widescreen(), gui_party_bar_setting(), fight_ui_enabled,
            parchment_enabled);
    fclose(file);
}


void
note_frame(void)
{
    char dir[1000], path[1100], when[40];
    int saved;

    if (!lotr_note_pressed())
        return;
    if (!note_folder(dir, sizeof(dir), when, sizeof(when))) {
        fprintf(stderr, "lotr: note: no folder for it\n");
        lotr_note_picture(NULL);
        fight_ui_mark("Could not keep a note", 40);
        return;
    }
    snprintf(path, sizeof(path), "%s/picture.png", dir);
    lotr_note_picture(path);
    snprintf(path, sizeof(path), "%s/savegame.1", dir);
    saved = game_get_leader() != NULL && game_save_file(path);
    snprintf(path, sizeof(path), "%s/note.txt", dir);
    note_text(path, when, saved);
    /* also finds the place in the log */
    fprintf(stderr, "lotr: note: %s\n", dir);
    fight_ui_mark("Noted", 30);
}
