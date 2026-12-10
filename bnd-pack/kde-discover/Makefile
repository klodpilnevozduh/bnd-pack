DATA_HOME ?= $(if $(XDG_DATA_HOME),$(XDG_DATA_HOME),$(HOME)/.local/share)
CONFIG_HOME ?= $(if $(XDG_CONFIG_HOME),$(XDG_CONFIG_HOME),$(HOME)/.config)

.PHONY: mime
mime:
	mkdir -p "$(CONFIG_HOME)"
	install -Dm644 ../gnome-software/bnd.xml "$(DATA_HOME)/mime/packages/bnd.xml"
	install -Dm644 bnd-discover.desktop "$(DATA_HOME)/applications/bnd-discover.desktop"
	update-mime-database "$(DATA_HOME)/mime"
	xdg-mime default bnd-discover.desktop application/x-bnd
