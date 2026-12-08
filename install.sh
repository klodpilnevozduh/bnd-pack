#!/usr/bin/env bash
set -Eeuo pipefail

if [[ "${EUID}" -ne 0 ]]; then
    echo "Ошибка: установщик необходимо запускать через sudo." >&2
    echo "Пример: curl -fsSL https://raw.githubusercontent.com/klodpilnevozduh/bnd-pack/main/install.sh | sudo bash" >&2
    exit 1
fi

if [[ ! -r /etc/os-release ]]; then
    echo "Ошибка: не найден /etc/os-release." >&2
    exit 1
fi
# shellcheck disable=SC1091
source /etc/os-release

WORKDIR="$(mktemp -d)"
cleanup() { rm -rf "$WORKDIR"; }
trap cleanup EXIT

install_build_dependencies() {
    case "${ID}" in
        debian|ubuntu|linuxmint|pop)
            export DEBIAN_FRONTEND=noninteractive
            apt-get update
            apt-get install -y build-essential make pkg-config \
                libjson-glib-dev libarchive-dev python3
            ;;
        fedora)
            dnf install -y gcc-c++ make pkgconf-pkg-config \
                json-glib-devel libarchive-devel python3
            ;;
        arch|manjaro|endeavouros|cachyos)
            pacman -S --needed --noconfirm base-devel pkgconf \
                json-glib libarchive python
            ;;
        void)
            xbps-install -Sy base-devel pkg-config \
                json-glib-devel libarchive-devel python3
            ;;
        opensuse*|opensuse-tumbleweed|opensuse-leap|opensuse-slowroll)
            zypper --non-interactive refresh
            zypper --non-interactive install gcc-c++ make pkg-config \
                json-glib-devel libarchive-devel python3
            ;;
        alpine)
            apk add build-base make pkgconf json-glib-dev libarchive-dev python3
            ;;
        solus)
            eopkg install -y gcc make pkg-config json-glib-devel libarchive-devel python3
            ;;
        *)
            echo "Ошибка: дистрибутив '${ID}' пока не поддерживается установщиком." >&2
            echo "Поддерживаются Debian/Ubuntu, Fedora, Arch, Void, openSUSE, Alpine и Solus." >&2
            exit 1
            ;;
    esac
}

echo "[BND] Установка зависимостей сборки для ${PRETTY_NAME:-$ID}..."
install_build_dependencies

echo "[BND] Загрузка исходников..."
curl -fL --retry 3 \
    https://github.com/klodpilnevozduh/bnd-pack/archive/refs/heads/main.tar.gz \
    -o "$WORKDIR/bnd-pack.tar.gz"

mkdir "$WORKDIR/source"
tar -xzf "$WORKDIR/bnd-pack.tar.gz" \
    -C "$WORKDIR/source" --strip-components=1

cd "$WORKDIR/source"

echo "[BND] Сборка..."
make -j"$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"

echo "[BND] Установка в /usr/local..."
make install PREFIX=/usr/local

echo "[BND] Проверка..."
test -x /usr/local/bin/bnd
test -x /usr/local/bin/bnd-convert
test -x /usr/local/libexec/bnd-archive
/usr/local/bin/bnd --help >/dev/null 2>&1 || true

echo
echo "BND успешно установлен."
echo "Команды: bnd, bnd-convert"
echo "Помощник libarchive: /usr/local/libexec/bnd-archive"
echo
echo "Примечание: для чтения метаданных RPM конвертеру также нужна команда rpm."
