#!/bin/sh
set -ef

fail() {
    printf 'install.sh: %s\n' "$*" >&2
    exit 1
}

usage() {
    printf '%s\n' \
        'Использование: ./install.sh [--skip-deps] [--gnome-software] [--kde-discover]' \
        'Собирает и устанавливает bnd и bnd-convert из этого каталога.' \
        'По умолчанию команды ставятся в ~/.local/bin, на NixOS — в профиль Nix.' \
        'PREFIX задаёт другой каталог установки вне NixOS.' \
        '--skip-deps пропускает установку зависимостей.' \
        '--gnome-software собирает и устанавливает плагин GNOME Software 48+.' \
        '--kde-discover собирает и устанавливает плагин Discover на Fedora и Debian.' \
        '--discover-source КАТАЛОГ собирает плагин из указанных исходников Discover.' \
        '--discover-plugin ФАЙЛ устанавливает готовый bnd-backend.so для твоей версии Discover.' \
        'DESTDIR переносит файлы установки под указанный корневой каталог.'
}

skip_deps=false
gnome_plugin=false
discover=false
discover_source=
discover_plugin=
while [ "$#" -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --skip-deps) skip_deps=true ;;
        --gnome-software) gnome_plugin=true ;;
        --kde-discover) discover=true ;;
        --discover-source|--discover-plugin)
            [ "$#" -ge 2 ] && [ -n "$2" ] || fail "для $1 нужен путь"
            case "$2" in
                /*) input_path=$2 ;;
                *) input_path=$PWD/$2 ;;
            esac
            if [ "$1" = --discover-source ]; then
                discover_source=$input_path
            else
                discover_plugin=$input_path
            fi
            discover=true
            shift ;;
        *) fail "неизвестный параметр $1 (см. --help)" ;;
    esac
    shift
done

[ -z "$discover_source" ] || [ -z "$discover_plugin" ] ||
    fail 'выбери один параметр из --discover-source и --discover-plugin'
[ -z "$discover_source" ] || [ -f "$discover_source/libdiscover/backends/CMakeLists.txt" ] ||
    fail "в $discover_source нет исходников Discover"
[ -z "$discover_plugin" ] || [ -f "$discover_plugin" ] ||
    fail "файл плагина не найден: $discover_plugin"

CDPATH='' cd -- "$(dirname -- "$0")"
[ -f Makefile ] && [ -f src/bnd.cpp ] && [ -f src/dependencies.hpp ] &&
    [ -f src/dependencies.cpp ] && [ -f src/dependency_aliases.cpp ] && [ -f tools/bnd-convert ] ||
    fail 'запусти скрипт из распакованного архива с исходниками BND'

ID= ID_LIKE= VERSION_ID=
if [ -r /etc/os-release ]; then
    . /etc/os-release
elif [ -r /usr/lib/os-release ]; then
    . /usr/lib/os-release
elif [ -f /etc/lfs-release ]; then
    ID=lfs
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
        fedora|debian|arch|void|opensuse|alpine|solus|nixos|altlinux|gentoo|lfs) family=$name ;;
        alt) family=altlinux ;;
        ubuntu|linuxmint|pop) family=debian ;;
        manjaro|endeavouros|cachyos) family=arch ;;
        opensuse-leap|opensuse-tumbleweed|opensuse-slowroll) family=opensuse ;;
    esac
    [ -z "$family" ] || break
done
[ -n "$family" ] || fail "дистрибутив ${ID:-неизвестен} не поддерживается"

if [ "$family" = nixos ]; then
    [ "$gnome_plugin" = false ] && [ "$discover" = false ] ||
        fail 'для установки плагинов на NixOS подключи оверлей plugins.nix (см. README.md)'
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

as_root() {
    if [ "$(id -u)" = 0 ]; then
        "$@"
    elif [ "$family" = alpine ] && command -v doas >/dev/null 2>&1; then
        doas "$@"
    elif command -v sudo >/dev/null 2>&1; then
        sudo "$@"
    elif command -v doas >/dev/null 2>&1; then
        doas "$@"
    else
        fail 'для записи в системные каталоги нужен sudo или doas'
    fi
}

install_packages() {
    command -v "$1" >/dev/null 2>&1 || fail "не найдена команда $1"
    as_root "$@"
}

if [ "$skip_deps" = false ]; then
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
        altlinux)
            install_packages apt-get update
            install_packages apt-get install gcc-c++ make pkg-config libjson-glib-devel \
                libarchive-devel binutils tar gzip xz zstd python3 ;;
        gentoo)
            install_packages emerge --oneshot virtual/pkgconfig dev-libs/json-glib \
                'app-arch/libarchive[lzma,zstd]' app-arch/zstd ;;
        solus)
            install_packages eopkg install -c system.devel
            install_packages eopkg install json-glib-devel libarchive-devel tar gzip xz zstd ;;
        lfs)
            command -v "$compiler" >/dev/null 2>&1 || fail 'на LFS нужен компилятор C++20'
            command -v make >/dev/null 2>&1 || fail 'на LFS нужен GNU Make'
            command -v pkg-config >/dev/null 2>&1 || fail 'на LFS нужен pkgconf'
            pkg-config --exists --print-errors json-glib-1.0 libarchive ||
                fail 'установи JSON-GLib и libarchive вручную по BLFS' ;;
    esac
fi

prepare_gnome_plugin() {
    if [ "$skip_deps" = false ] &&
        ! pkg-config --exists 'gnome-software >= 48' json-glib-1.0 appstream gio-unix-2.0; then
        case "$family" in
            fedora) install_packages dnf install gnome-software-devel gtk4-devel ;;
            debian) install_packages apt-get install gnome-software gnome-software-dev libgtk-4-dev ;;
            arch) install_packages pacman -S --needed gnome-software gtk4 appstream glib2-devel ;;
            void) install_packages xbps-install -S gnome-software-devel gtk4-devel AppStream-devel \
                glib-devel libxmlb-devel polkit-devel libsoup3-devel ;;
            opensuse) install_packages zypper install gnome-software-devel 'pkgconfig(gtk4)' ;;
            alpine) install_packages apk add gnome-software-dev gtk4.0-dev ;;
        esac
    fi
    pkg-config --exists --print-errors 'gnome-software >= 48' json-glib-1.0 appstream gio-unix-2.0 ||
        fail 'нужны зависимости сборки плагина GNOME Software (см. gnome-software/README.md)'
    gnome_dir=$(pkg-config --variable=plugindir gnome-software)
    [ -n "$gnome_dir" ] || fail 'pkg-config не указал каталог плагинов GNOME Software'
    cp -R gnome-software "$staging_dir/"
    make -C "$staging_dir/gnome-software" -B
}

fetch_discover_source() {
    mkdir -- "$staging_dir/discover"
    case "$family" in
        fedora)
            if [ "$skip_deps" = false ]; then
                install_packages dnf install cmake plasma-discover
                command -v curl >/dev/null 2>&1 || install_packages dnf install curl-minimal
                dnf builddep --help >/dev/null 2>&1 || install_packages dnf install dnf5-plugins
            fi
            version=$(rpm -q --qf '%{VERSION}' plasma-discover) ||
                fail 'нужен установленный пакет plasma-discover'
            case "$version" in
                6.*) ;;
                *) fail "требуется Discover из Plasma 6, установлен $version" ;;
            esac
            if [ "$skip_deps" = false ]; then
                release=$(rpm -q --qf '%{NAME}-%{VERSION}-%{RELEASE}' plasma-discover)
                install_packages dnf builddep "$release"
            fi
            curl -fsSL --retry 3 -o "$staging_dir/discover.tar.xz" \
                "https://download.kde.org/stable/plasma/$version/discover-$version.tar.xz"
            tar -xf "$staging_dir/discover.tar.xz" --strip-components=1 -C "$staging_dir/discover"
            discover_source=$staging_dir/discover ;;
        debian)
            if [ "$skip_deps" = false ]; then
                install_packages apt-get install cmake dpkg-dev plasma-discover
            fi
            release=$(dpkg-query -W -f='${source:Package}=${source:Version}' plasma-discover) ||
                fail 'нужен установленный пакет plasma-discover'
            if [ "$skip_deps" = false ]; then
                install_packages apt-get build-dep "$release" ||
                    fail 'проверь, что в APT включены репозитории исходников deb-src'
            fi
            (cd "$staging_dir/discover" && apt-get source "$release") ||
                fail 'исходники установленной версии должны быть доступны через deb-src или --discover-source'
            discover_source=$(find "$staging_dir/discover" -mindepth 1 -maxdepth 1 -type d -print -quit) ;;
        *) fail 'укажи исходники Discover через --discover-source или готовый модуль через --discover-plugin' ;;
    esac
}

prepare_discover_plugin() {
    if [ -z "$discover_plugin" ]; then
        if [ -z "$discover_source" ]; then
            fetch_discover_source
        else
            mkdir -- "$staging_dir/discover"
            cp -R -- "$discover_source/." "$staging_dir/discover/"
            discover_source=$staging_dir/discover
        fi
        command -v cmake >/dev/null 2>&1 || fail 'для сборки Discover нужен cmake'
        sh kde-discover/prepare.sh "$discover_source"
        CXX=$compiler cmake -S "$discover_source" -B "$staging_dir/discover-build" \
            -DBUILD_TESTING=OFF -DCMAKE_SKIP_RPATH=ON
        cmake --build "$staging_dir/discover-build" --target bnd-backend --parallel 2
        discover_plugin=$(find "$staging_dir/discover-build" -type f -name bnd-backend.so -print -quit)
        [ -n "$discover_plugin" ] || fail 'сборка Discover не создала bnd-backend.so'
    fi

    for qtpaths in qtpaths6 qtpaths-qt6 /usr/lib/qt6/bin/qtpaths /usr/lib64/qt6/bin/qtpaths qtpaths; do
        if command -v "$qtpaths" >/dev/null 2>&1 &&
            qt_version=$("$qtpaths" --qt-version 2>/dev/null); then
            case "$qt_version" in
                6.*)
                    qt_plugin_dir=$("$qtpaths" --plugin-dir)
                    [ -n "$qt_plugin_dir" ] || fail 'Qt 6 не указал каталог плагинов'
                    discover_dir=$qt_plugin_dir/discover
                    return ;;
            esac
        fi
    done
    fail 'для определения каталога плагинов Discover нужен qtpaths от Qt 6'
}

install_plugin() {
    case "$2" in
        /*) destination=${DESTDIR:-}$2 ;;
        *) fail "ожидался абсолютный путь к плагину: $2" ;;
    esac
    if [ -n "${DESTDIR:-}" ]; then
        install -Dm755 -- "$1" "$destination"
    else
        as_root install -Dm755 -- "$1" "$destination"
    fi
    printf 'Плагин установлен в %s\n' "$destination"
}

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

if [ "$gnome_plugin" = true ]; then
    prepare_gnome_plugin
fi
if [ "$discover" = true ]; then
    prepare_discover_plugin
fi

mv -f -- "$staging_dir/bin/bnd" "$staging_dir/bin/bnd-convert" "$bin_dir/"
printf 'bnd и bnd-convert установлены в %s\n' "$bin_dir"

if [ "$gnome_plugin" = true ]; then
    install_plugin "$staging_dir/gnome-software/libgs_plugin_bnd.so" "$gnome_dir/libgs_plugin_bnd.so"
fi
if [ "$discover" = true ]; then
    install_plugin "$discover_plugin" "$discover_dir/bnd-backend.so"
fi

case ":$PATH:" in
    *":$bin_dir:"*) ;;
    *) printf 'Добавь %s в PATH или запускай команды по полному пути.\n' "$bin_dir" ;;
esac
