CC ?= cc
PKGS = gnome-software json-glib-1.0 appstream gio-unix-2.0
BND_COMMAND ?=
PLUGIN = libgs_plugin_bnd.so
PLUGIN_DIR ?= $(shell pkg-config --variable=plugindir gnome-software)
DATA_HOME ?= $(if $(XDG_DATA_HOME),$(XDG_DATA_HOME),$(HOME)/.local/share)
TEST_SOURCE ?= ../.github/tests/gnome-software.c
GS_CPPFLAGS = -DI_KNOW_THE_GNOME_SOFTWARE_API_IS_SUBJECT_TO_CHANGE \
	$(shell pkg-config --atleast-version=49 gnome-software || printf '%s' -DBND_GS_LEGACY_API)

.PHONY: all check-deps install install-plugin uninstall mime
all: $(PLUGIN)

check-deps:
	pkg-config --exists --print-errors 'gnome-software >= 48' $(filter-out gnome-software,$(PKGS))

$(PLUGIN): gs-plugin-bnd.c Makefile | check-deps
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wall -Wextra -Wno-unused-parameter -Werror=incompatible-pointer-types -fPIC -shared \
		$(GS_CPPFLAGS) \
		$(if $(BND_COMMAND),'-DBND_COMMAND="$(BND_COMMAND)"') $$(pkg-config --cflags $(PKGS)) \
		$(LDFLAGS) -o $@ $< $$(pkg-config --libs $(PKGS))

test-plugin: $(TEST_SOURCE) Makefile | check-deps
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wall -Wextra $(GS_CPPFLAGS) \
		$$(pkg-config --cflags gnome-software gio-2.0 gmodule-2.0) \
		$(LDFLAGS) -o $@ $< $$(pkg-config --libs gnome-software gio-2.0 gmodule-2.0) \
		-Wl,-rpath,"$$(pkg-config --variable=gs_private_libdir gnome-software)"

install: install-plugin

install-plugin: $(PLUGIN)
	@test -n "$(PLUGIN_DIR)" || { echo 'Set PLUGIN_DIR to the GNOME Software plugin directory.' >&2; exit 1; }
	install -Dm755 "$(PLUGIN)" "$(DESTDIR)$(PLUGIN_DIR)/$(PLUGIN)"

uninstall:
	@test -n "$(PLUGIN_DIR)" || { echo 'Set PLUGIN_DIR to the GNOME Software plugin directory.' >&2; exit 1; }
	rm -f "$(DESTDIR)$(PLUGIN_DIR)/$(PLUGIN)"

mime:
	install -Dm644 bnd.xml "$(DATA_HOME)/mime/packages/bnd.xml"
	install -Dm644 bnd-open.desktop "$(DATA_HOME)/applications/bnd-open.desktop"
	update-mime-database "$(DATA_HOME)/mime"
	xdg-mime default bnd-open.desktop application/x-bnd
