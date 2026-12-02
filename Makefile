CC = gcc
LDFLAGS = -lImlib2 -lX11 -lm -ldl
CFLAGS ?= -O2 -s
GENERATE_ENTRIES ?= 1
PANGO ?= 0
PKG_CONFIG ?= pkg-config

ifeq ($(PANGO),1)
PANGO_CFLAGS = -DXLUNCH_PANGO $(shell $(PKG_CONFIG) --cflags pangocairo pangofc fontconfig)
PANGO_LIBS = $(shell $(PKG_CONFIG) --libs pangocairo pangofc fontconfig)
endif
#CFLAGS ?= -ggdb -g3 # For debugging

all: xlunch
ifeq ($(GENERATE_ENTRIES),1)
all: entries.dsv
endif

install: xlunch
	mkdir -p $(DESTDIR)/etc/xlunch/
	mkdir -p $(DESTDIR)/usr/share/xlunch/svgicons/
	mkdir -p $(DESTDIR)/usr/bin/
	mkdir -p $(DESTDIR)/usr/share/icons/hicolor/48x48/apps
	mkdir -p $(DESTDIR)/usr/share/applications
	cp extra/ghost.png $(DESTDIR)/usr/share/icons/hicolor/48x48/apps/xlunch_ghost.png
	cp docs/logo.png $(DESTDIR)/usr/share/icons/hicolor/48x48/apps/xlunch.png
	cp xlunch $(DESTDIR)/usr/bin/
	cp extra/genentries $(DESTDIR)/usr/bin
	cp extra/gentriesquick $(DESTDIR)/usr/bin/xlunch_genquick
	cp extra/updateentries $(DESTDIR)/usr/bin
	cp extra/genentries.desktop.sh $(DESTDIR)/usr/bin
	cp extra/genentries.desktop $(DESTDIR)/usr/share/applications/
	cp default.conf $(DESTDIR)/etc/xlunch/default.conf
ifeq ($(GENERATE_ENTRIES),1)
	bash extra/genentries --path $(DESTDIR)/usr/share/xlunch/svgicons/ > $(DESTDIR)/etc/xlunch/entries.dsv
endif
	cp -r svgicons/ $(DESTDIR)/usr/share/xlunch/ 2>/dev/null || :
	cp extra/focus.ini.example $(DESTDIR)/usr/share/xlunch/
	cp -r extra/focus-icons $(DESTDIR)/usr/share/xlunch/

remove:
	rm -r $(DESTDIR)/etc/xlunch
	rm -r $(DESTDIR)/usr/share/xlunch
	rm $(DESTDIR)/usr/bin/xlunch
	rm $(DESTDIR)/usr/bin/genentries
	rm $(DESTDIR)/usr/bin/updateentries
	rm $(DESTDIR)/usr/bin/genentries.desktop.sh
	rm $(DESTDIR)/usr/share/icons/hicolor/48x48/apps/xlunch_ghost.png
	rm $(DESTDIR)/usr/share/icons/hicolor/48x48/apps/xlunch.png
	rm $(DESTDIR)/usr/share/applications/genentries.desktop

livetest: xlunch
	./extra/gentriesquick > /tmp/xlunch-tmp.dsv
	./xlunch -g extra/wp.jpg -f "extra/OpenSans-Regular.ttf/10" -i /tmp/xlunch-tmp.dsv -b 140 --iconpadding 20 --textpadding 10 --paddingswap --leastmargin 10 --scroll || true
	rm -f /tmp/xlunch-tmp.dsv

test: xlunch
	./xlunch -g extra/wp.jpg -f "extra/OpenSans-Regular.ttf/10" -i extra/sample_entries.dsv -b 140 --outputonly --iconpadding 20 --textpadding 10 --paddingswap --leastmargin 10 --highlight extra/highlight.png

SOURCES = $(wildcard src/*.c)

xlunch: $(SOURCES) $(wildcard src/*.h) .xlunch-pango
	$(CC) $(CPPFLAGS) $(PANGO_CFLAGS) $(SOURCES) -o $@ $(LDFLAGS) $(PANGO_LIBS) $(CFLAGS)

# Relink when switching the text backend in an existing build.
.PHONY: FORCE
.xlunch-pango: FORCE
	@printf '%s\n' '$(if $(filter 1,$(PANGO)),1,0)' | cmp -s - $@ || printf '%s\n' '$(if $(filter 1,$(PANGO)),1,0)' > $@

entries.dsv:
	bash extra/genentries > entries.dsv

clean:
	rm -f xlunch .xlunch-pango
	rm -f entries.dsv

release:
	bash extra/makerelease
