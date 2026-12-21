AM_CPPFLAGS = -I../liblotr $(SDL_CFLAGS) $(XML2_CFLAGS)

# run with "make check"; no game data needed
check_PROGRAMS = combat_rules
TESTS = $(check_PROGRAMS)

combat_rules_SOURCES = combat_rules.c
combat_rules_LDADD = ../liblotr/liblotr.la $(SDL_LIBS)
