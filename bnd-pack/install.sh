#!/bin/sh
set -ef

fail() {
    printf 'install.sh: %s\n' "$*" >&2
    exit 1
}

usage() {
    printf '%s\n' \
        'Использование: ./install.sh [--skip-deps]' \
        'Собирает и устанавливает bnd и bnd-convert из этого каталога.' \
        'По умолчанию команды ставятся в ~/.local/bin, на NixOS — в профиль Nix.' \
        'PREFIX задаёт другой каталог установки вне NixOS.' \
        '--skip-deps пропускает команды системного пакетного менеджера.'
}

skip_deps=false
for arg do
    case "$arg" in
        -h|--help) usage; exit 0 ;;
        --skip-deps) skip_deps=true ;;
        *) fail "неизвестный параметр $arg (см. --help)" ;;
    esac
done

CDPATH='' cd -- "$(dirname -- "$0")"
[ -f Makefile ] && [ -f src/bnd.cpp ] && [ -f tools/bnd-convert ] ||
    fail 'запусти скрипт из распакованного архива с исходниками BND'

ID= ID_LIKE= VERSION_ID=
if [ -r /etc/os-release ]; then
    . /etc/os-release
elif [ -r /usr/lib/os-release ]; then
    . /usr/lib/os-release
else
    fail 'не удалось прочитать os-release'
fi

case "$ID" in
    opensuse-microos|opensuse-aeon|opensuse-kalpa|opensuse-leap-micro|leap-micro|aeon|kalpa)
        fail "адаптер openSUSE требует систему с обычным zypper ($ID)" ;;
esac

# Как в адаптере BND, сначала проверяем ID, затем значения ID_LIKE.
family=
for name in "$ID" $ID_LIKE; do
    case "$name" in
        fedora|debian|arch|void|opensuse|alpine|solus|nixos) family=$name ;;
        ubuntu|linuxmint|pop) family=debian ;;
        manjaro|endeavouros|cachyos) family=arch ;;
        opensuse-leap|opensuse-tumbleweed|opensuse-slowroll) family=opensuse ;;
    esac
    [ -z "$family" ] || break
done
[ -n "$family" ] || fail "дистрибутив ${ID:-неизвестен} не поддерживается"

if [ "$family" = nixos ]; then
    command -v nix-env >/dev/null 2>&1 || fail 'не найдена команда nix-env'
    nix-env --install --file ./default.nix
    printf '%s\n' 'bnd и bnd-convert установлены в профиль Nix.'
    exit 0
fi

compiler=${CXX:-g++}
suse_cxx_package=gcc-c++
case "$family:$VERSION_ID" in
    opensuse:15.*)
        suse_cxx_package=gcc13-c++
        compiler=${CXX:-g++-13}
        ;;
esac

install_packages() {
    command -v "$1" >/dev/null 2>&1 || fail "не найдена команда $1"
    if [ -n "$elevate" ]; then
        "$elevate" "$@"
    else
        "$@"
    fi
}

if [ "$skip_deps" = false ]; then
    elevate=
    if [ "$(id -u)" != 0 ]; then
        if [ "$family" = alpine ] && command -v doas >/dev/null 2>&1; then
            elevate=doas
        elif command -v sudo >/dev/null 2>&1; then
            elevate=sudo
        elif command -v doas >/dev/null 2>&1; then
            elevate=doas
        else
            fail 'для установки системных зависимостей нужен sudo или doas. Если зависимости установлены, используй --skip-deps'
        fi
    fi

    case "$family" in
        fedora)
            install_packages dnf install gcc-c++ make pkgconf-pkg-config json-glib-devel \
                libarchive-devel binutils tar gzip xz zstd python3 ;;
        debian)
            install_packages apt-get update
            install_packages apt-get install g++ make pkg-config libjson-glib-dev \
                libarchive-dev binutils tar gzip xz-utils zstd python3 ;;
        arch)
            install_packages pacman -S --needed gcc make pkgconf json-glib libarchive \
                binutils tar gzip xz zstd python ;;
        void)
            install_packages xbps-install -S gcc make pkg-config json-glib-devel \
                libarchive-devel binutils tar gzip xz zstd python3 ;;
        opensuse)
            install_packages zypper install "$suse_cxx_package" make pkg-config \
                json-glib-devel libarchive-devel binutils tar gzip xz zstd python3 ;;
        alpine)
            install_packages apk add build-base pkgconf json-glib-dev libarchive-dev \
                tar gzip xz zstd python3 ;;
        solus)
            install_packages eopkg install -c system.devel
            install_packages eopkg install json-glib-devel libarchive-devel tar gzip xz zstd ;;
    esac
fi

prefix=${PREFIX:-"$HOME/.local"}
bin_dir=${DESTDIR:-}$prefix/bin
mkdir -p -- "$bin_dir"
staging_dir=$(mktemp -d -- "$bin_dir/.bnd-install.XXXXXX")
trap 'rm -rf -- "$staging_dir"' EXIT
trap 'exit 1' HUP INT TERM
mkdir -- "$staging_dir/bin"

make -B bnd install-converter "CXX=$compiler" \
    "BND_OUTPUT=$staging_dir/bin/bnd" "PREFIX=$staging_dir" DESTDIR=
chmod 755 "$staging_dir/bin/bnd"
mv -f -- "$staging_dir/bin/bnd" "$staging_dir/bin/bnd-convert" "$bin_dir/"

printf 'bnd и bnd-convert установлены в %s\n' "$bin_dir"
case ":$PATH:" in
    *":$bin_dir:"*) ;;
    *) printf 'Добавь %s в PATH или запускай команды по полному пути.\n' "$bin_dir" ;;
esac
