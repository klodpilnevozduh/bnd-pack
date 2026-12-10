CC ?= cc
PKGS = gnome-software json-glib-1.0 appstream gio-unix-2.0
PREFIX ?= /usr/local
BND_COMMAND = $(PREFIX)/libexec/bnd-gnome-software/bnd
PLUGIN = libgs_plugin_bnd.so
PLUGIN_DIR ?= $(shell pkg-config --variable=plugindir gnome-software)
DATA_HOME ?= $(if $(XDG_DATA_HOME),$(XDG_DATA_HOME),$(HOME)/.local/share)

.PHONY: all check-deps install install-plugin install-helper uninstall mime
all: $(PLUGIN)

check-deps:
	pkg-config --exists --print-errors $(PKGS)
	@test "$$(pkg-config --modversion gnome-software | cut -d. -f1)" = 51 || { \
		echo 'This plugin targets GNOME Software 51.' >&2; exit 1; }
	@test -d "$(PLUGIN_DIR)" || { echo "Plugin directory missing: $(PLUGIN_DIR)" >&2; exit 1; }

$(PLUGIN): gs-plugin-bnd.c Makefile | check-deps
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wall -Wextra -Wno-unused-parameter -fPIC -shared \
		-DI_KNOW_THE_GNOME_SOFTWARE_API_IS_SUBJECT_TO_CHANGE \
		'-DBND_COMMAND="$(BND_COMMAND)"' $$(pkg-config --cflags $(PKGS)) \
		$(LDFLAGS) -o $@ $< $$(pkg-config --libs $(PKGS))

install: install-helper install-plugin

install-helper:
	$(MAKE) -C .. bnd
	install -Dm755 ../bnd "$(DESTDIR)$(BND_COMMAND).new"
	mv -f "$(DESTDIR)$(BND_COMMAND).new" "$(DESTDIR)$(BND_COMMAND)"

install-plugin: $(PLUGIN)
	install -Dm755 "$(PLUGIN)" "$(DESTDIR)$(PLUGIN_DIR)/$(PLUGIN)"

uninstall:
	rm -f "$(DESTDIR)$(PLUGIN_DIR)/$(PLUGIN)"

mime:
	install -Dm644 bnd.xml "$(DATA_HOME)/mime/packages/bnd.xml"
	install -Dm644 bnd-open.desktop "$(DATA_HOME)/applications/bnd-open.desktop"
	update-mime-database "$(DATA_HOME)/mime"
	xdg-mime default bnd-open.desktop application/x-bnd
