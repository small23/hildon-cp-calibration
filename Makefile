# Калибровка сенсорного экрана: апплет панели настроек и утилита,
# применяющая сохранённую матрицу при входе в сессию.
GETTEXT_PACKAGE = hildon-cp-calibration

PKGS     = gtk+-2.0 hildon-1 libosso hildon-control-panel xi x11
CFLAGS  += -Wall -g -O2 -fPIC \
	   -DGETTEXT_PACKAGE=\"$(GETTEXT_PACKAGE)\" -DLOCALEDIR=\"$(localedir)\" \
	   $(shell pkg-config --cflags $(PKGS))
LDLIBS  += $(shell pkg-config --libs $(PKGS)) -lm

LIB      = libtscalibrate.so
TOOL     = screen-calibration-apply
COMMON   = src/calibmath.o src/calibdev.o src/calibstore.o

prefix   ?= /usr
bindir    = $(prefix)/bin
localedir = $(prefix)/share/locale
sessiondir = /etc/X11/Xsession.d
plugindir  = $(shell pkg-config hildon-control-panel --variable=pluginlibdir)
entrydir   = $(shell pkg-config hildon-control-panel --variable=plugindesktopentrydir)

POFILES  = $(wildcard po/*.po)
MOFILES  = $(POFILES:.po=.mo)

all: $(LIB) $(TOOL) $(MOFILES)

$(LIB): src/calibrate.o $(COMMON)
	$(CC) -shared $(LDFLAGS) $^ $(LDLIBS) -o $@

$(TOOL): src/apply-main.o $(COMMON)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

src/%.o: src/%.c src/calibmath.h src/calibdev.h src/calibstore.h
	$(CC) $(CFLAGS) -c $< -o $@

po/%.mo: po/%.po
	msgfmt -o $@ $<

pot:
	xgettext --keyword=_ --keyword=N_ --from-code=UTF-8 \
		--package-name=$(GETTEXT_PACKAGE) -o po/$(GETTEXT_PACKAGE).pot src/*.c

install: all
	install -d $(DESTDIR)$(plugindir) $(DESTDIR)$(entrydir) \
		$(DESTDIR)$(bindir) $(DESTDIR)$(sessiondir)
	install -m 644 $(LIB) $(DESTDIR)$(plugindir)
	install -m 644 data/tscalibrate.desktop $(DESTDIR)$(entrydir)
	install -m 755 $(TOOL) $(DESTDIR)$(bindir)
	install -m 644 data/60screen-calibration $(DESTDIR)$(sessiondir)
	for f in $(MOFILES); do \
		lang=`basename $$f .mo`; \
		install -d $(DESTDIR)$(localedir)/$$lang/LC_MESSAGES; \
		install -m 644 $$f $(DESTDIR)$(localedir)/$$lang/LC_MESSAGES/$(GETTEXT_PACKAGE).mo; \
	done

clean:
	rm -f src/*.o $(LIB) $(TOOL) po/*.mo

.PHONY: all install clean pot
