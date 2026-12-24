/*
  settings.txt: what the game changes, and that it leaves the rest of the
  player's file alone. Needs no game data.
*/

/* lotr.h must be included first */
#include "lotr.h"
#include "utils.h"
#include "check.h"

static void
get(const char *what, const char *key, const char *want)
{
    char value[100] = "";

    check_text(what, lotr_setting_get(key, value, sizeof(value))
               ? value : NULL, want);
}

int
main(void)
{
    static const char *const files[] = { "settings.txt", NULL };
    char value[100], text[2000], want[2100];

    check_make_home();

    check("nothing set without a file",
          lotr_setting_get("hd", value, sizeof(value)), 0);
    check("a first setting", lotr_setting_set("hd", "on"), 1);
    check_text("makes the file", check_read("settings.txt"), "hd = on\n");

    check_write("settings.txt",
                "# mine\n\n  Display=crt  \nnot a setting\n"
                "hd_models = off\nhd = on\n#hd = maybe\n");
    get("blanks and capitals", "display", "crt");
    get("not the longer key", "hd", "on");
    get("the longer key", "hd_models", "off");
    check("no comment is a setting",
          lotr_setting_get("mine", value, sizeof(value)), 0);

    lotr_setting_set("hd", "off");
    check_text("only that line changes", check_read("settings.txt"),
               "# mine\n\n  Display=crt  \nnot a setting\n"
               "hd_models = off\nhd = off\n#hd = maybe\n");

    /* as Notepad leaves it */
    check_write("settings.txt", "hd = on\ndisplay = crt");
    lotr_setting_set("wasd", "off");
    check_text("a last line without its end", check_read("settings.txt"),
               "hd = on\ndisplay = crt\nwasd = off\n");
    check_write("settings.txt", "hd = on\ndisplay = crt");
    lotr_setting_set("display", "sharp");
    check_text("changing that line", check_read("settings.txt"),
               "hd = on\ndisplay = sharp\n");

    /* a long comment is one line, whatever is in the middle of it */
    memset(text, '-', sizeof(text));
    text[0] = '#';
    strcpy(text + 255, "hd = on\ndisplay = crt\n");
    check_write("settings.txt", text);
    check("nothing is set in a long comment",
          lotr_setting_get("hd", value, sizeof(value)), 0);
    lotr_setting_set("hd", "off");
    snprintf(want, sizeof(want), "%shd = off\n", text);
    check_text("nor changed there", check_read("settings.txt"), want);

    lotr_setting_hold(1);
    lotr_setting_set("hd", "on");
    lotr_setting_hold(0);
    get("a look only shown is not written", "hd", "off");

    return check_end(files);
}
