#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
if [ "$#" -ne 1 ] || [ ! -f "$1/libdiscover/backends/CMakeLists.txt" ]; then
    printf 'Usage: %s DISCOVER_SOURCE_DIR\n' "$0" >&2
    exit 1
fi
backends="$1/libdiscover/backends"
install -Dm644 "$here/BndBackend.cpp" "$backends/BndBackend/BndBackend.cpp"
install -Dm644 "$here/CMakeLists.txt" "$backends/BndBackend/CMakeLists.txt"
if ! grep -Fxq 'add_subdirectory(BndBackend)' "$backends/CMakeLists.txt"; then
    printf '\nadd_subdirectory(BndBackend)\n' >> "$backends/CMakeLists.txt"
fi
