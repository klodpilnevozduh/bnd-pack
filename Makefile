CXX ?= g++
CXXFLAGS ?= -O2
PREFIX ?= /usr/local
JSON_CFLAGS := $(shell pkg-config --cflags json-glib-1.0)
JSON_LIBS := $(shell pkg-config --libs json-glib-1.0)
ARCHIVE_CFLAGS := $(shell pkg-config --cflags libarchive)
ARCHIVE_LIBS := $(shell pkg-config --libs libarchive)

.PHONY: all install-cli install-converter install-archive-helper install
all: bnd bnd-archive

bnd: src/bnd.cpp src/archive_api.hpp Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++20 -Wall -Wextra $(JSON_CFLAGS) \
		$(LDFLAGS) -o $@ src/bnd.cpp $(JSON_LIBS) $(ARCHIVE_LIBS)

bnd-archive: tools/bnd-archive.cpp Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 -Wall -Wextra $(ARCHIVE_CFLAGS) \
		$(LDFLAGS) -o $@ tools/bnd-archive.cpp $(ARCHIVE_LIBS)

install-cli: bnd
	install -Dm755 bnd "$(DESTDIR)$(PREFIX)/bin/bnd"

install-converter:
	install -Dm755 tools/bnd-convert "$(DESTDIR)$(PREFIX)/bin/bnd-convert"

install-archive-helper: bnd-archive
	install -Dm755 bnd-archive "$(DESTDIR)$(PREFIX)/libexec/bnd-archive"

install: install-cli install-converter install-archive-helper

.PHONY: clean
clean:
	rm -f bnd bnd-archive
