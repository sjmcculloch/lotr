AM_CPPFLAGS = -I../liblotr $(SDL_CFLAGS) $(XML2_CFLAGS)
LDADD = ../liblotr/liblotr.la $(SDL_LIBS) $(XML2_LIBS)

# run with "make check"; no game data needed
check_PROGRAMS = combat_rules keys saves settings talk
TESTS = $(check_PROGRAMS)

combat_rules_SOURCES = combat_rules.c
keys_SOURCES = keys.c check.h
saves_SOURCES = saves.c check.h
settings_SOURCES = settings.c check.h
talk_SOURCES = talk.c check.h
