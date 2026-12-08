#!/usr/bin/env bash
set -euo pipefail

if [[ "$EUID" -ne 0 ]]; then
    echo "Запусти установщик через sudo."
    exit 1
fi

WORKDIR="$(mktemp -d)"
trap 'rm -rf "$WORKDIR"' EXIT

echo "[BND] Определение дистрибутива..."

source /etc/os-release

case "${ID}" in
    debian|ubuntu|linuxmint)
        apt-get update
        apt-get install -y g++ make pkg-config \
            libjson-glib-dev libarchive-dev python3 \
            curl xz-utils zstd
        ;;
    fedora)
        dnf install -y gcc-c++ make pkgconf-pkg-config \
            json-glib-devel libarchive-devel python3 \
            curl xz zstd
        ;;
    arch|manjaro|endeavouros)
        pacman -Syu --needed --noconfirm \
            base-devel pkgconf json-glib libarchive \
            python curl xz zstd
        ;;
    opensuse*|opensuse-tumbleweed)
        zypper --non-interactive install \
            gcc-c++ make pkg-config json-glib-devel \
            libarchive-devel python3 curl xz zstd
        ;;
    void)
        xbps-install -Sy base-devel pkg-config \
            json-glib-devel libarchive-devel python3 \
            curl xz zstd
        ;;
    *)
        echo "Неподдерживаемый дистрибутив: $ID"
        exit 1
        ;;
esac

echo "[BND] Загрузка исходников..."

curl -fL \
    https://github.com/klodpilnevozduh/bnd-pack/archive/refs/heads/main.tar.gz \
    -o "$WORKDIR/bnd-pack.tar.gz"

mkdir "$WORKDIR/source"
tar -xzf "$WORKDIR/bnd-pack.tar.gz" \
    -C "$WORKDIR/source" --strip-components=1

cd "$WORKDIR/source"

echo "[BND] Сборка..."

make clean
make

echo "[BND] Установка..."

make install-cli PREFIX=/usr/local
make install-converter PREFIX=/usr/local

echo "[BND] Проверка..."

command -v bnd
command -v bnd-convert

echo
echo "BND успешно установлен!"
