PREFIX     ?= /usr
HACKDIR    ?= $(PREFIX)/lib/xscreensaver
CONFIGDIR  ?= $(PREFIX)/share/xscreensaver/config
BINDIR     ?= $(PREFIX)/bin
APPDIR     ?= $(PREFIX)/share/applications

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra
CFLAGS  += -std=gnu11 $(shell pkg-config --cflags cairo cairo-xlib x11)
LDLIBS  += $(shell pkg-config --libs cairo cairo-xlib x11) -lm -lpthread

SRC = code/main.c code/render.c code/backgrounds.c code/fireworks.c code/weather.c code/util.c code/video.c
OBJ = $(SRC:.c=.o)

all: flipclock

flipclock: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $(OBJ) $(LDLIBS)

code/%.o: code/%.c code/flipclock.h code/namedays.h
	$(CC) $(CFLAGS) -c -o $@ $<

install: flipclock
	install -Dm755 flipclock $(DESTDIR)$(HACKDIR)/flipclock
	install -Dm644 flipclock.xml $(DESTDIR)$(CONFIGDIR)/flipclock.xml
	install -dm755 $(DESTDIR)$(BINDIR)
	ln -sf $(HACKDIR)/flipclock $(DESTDIR)$(BINDIR)/flipclock
	install -Dm644 flipclock.desktop $(DESTDIR)$(APPDIR)/flipclock.desktop

uninstall:
	rm -f $(DESTDIR)$(HACKDIR)/flipclock $(DESTDIR)$(CONFIGDIR)/flipclock.xml \
	      $(DESTDIR)$(BINDIR)/flipclock $(DESTDIR)$(APPDIR)/flipclock.desktop

clean:
	rm -f flipclock $(OBJ)

.PHONY: all install uninstall clean
