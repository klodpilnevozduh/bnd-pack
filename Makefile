CXX ?= g++
CXXFLAGS ?= -O2
PREFIX ?= $(HOME)/.local
BND_OUTPUT ?= bnd
BND_SOURCES := src/bnd.cpp src/dependencies.cpp src/dependency_aliases.cpp
JSON_CFLAGS := $(shell pkg-config --cflags json-glib-1.0)
JSON_LIBS := $(shell pkg-config --libs json-glib-1.0)
ARCHIVE_LIBS := $(shell pkg-config --libs libarchive 2>/dev/null || echo '-l:libarchive.so.13')

.PHONY: all install-cli
all: bnd

bnd: $(BND_SOURCES) src/dependencies.hpp src/archive_api.hpp Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++20 -Wall -Wextra $(JSON_CFLAGS) \
		$(LDFLAGS) -o "$(BND_OUTPUT)" $(BND_SOURCES) $(JSON_LIBS) $(ARCHIVE_LIBS)

install-cli: bnd
	install -Dm755 bnd "$(DESTDIR)$(PREFIX)/bin/bnd"

.PHONY: install-converter
install-converter:
	install -Dm755 tools/bnd-convert "$(DESTDIR)$(PREFIX)/bin/bnd-convert"
