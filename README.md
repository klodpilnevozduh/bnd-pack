# BND

BND (Bundle) — прототип формата установочных пакетов для Linux. Автор
приложения указывает зависимости в манифесте, а BND сопоставляет их с
пакетами текущего дистрибутива. Приложение устанавливается в пользовательский
каталог, появляется в меню и использует общие библиотеки системы без
контейнера.

## Сборка и установка

Для сборки нужны компилятор с C++20, GNU Make, pkg-config, JSON-GLib и
libarchive. Для сборки самих архивов нужны GNU tar и выбранный компрессор.

```sh
# Fedora
sudo dnf install gcc-c++ make pkgconf-pkg-config json-glib-devel libarchive-devel xz zstd

# Debian / Ubuntu
sudo apt install g++ make pkg-config libjson-glib-dev libarchive-dev xz-utils zstd
```

```sh
make
make install-cli
make install-converter
```

Команды устанавливаются в `~/.local/bin`. Добавь этот каталог в `PATH`
или запускай менеджер из папки проекта через `./bnd`. Конвертеру нужен
Python 3.12 или новее.

Адаптеры установки есть для Fedora, Debian и производных, Arch и
производных, Void, openSUSE, Solus, Alpine и NixOS. Для Alpine собирай
приложение под musl. На NixOS для готовых динамических Linux-бинарников
нужен `nix-ld`. Команды сборки и перечень зависимостей смотри в
[DEPENDENCIES.md](DEPENDENCIES.md).

## Быстрый старт

В репозитории есть шахматы на PyQt6 для двух игроков за одним компьютером.
На Fedora, Debian, Arch и Void их можно использовать для проверки
установки. Примеру также нужен доступ к PyPI для библиотеки `chess`.

```sh
./bnd build example chess.bnd
./bnd inspect chess.bnd
./bnd install chess.bnd
./bnd run bnd-chess
./bnd remove bnd-chess
```

Установка зависимостей через системный менеджер может запросить права
администратора. `bnd remove` удаляет приложение и ярлык. Системные
библиотеки остаются доступны другим приложениям.

## Формат пакета

Архив `.bnd` содержит `manifest.json` и каталог `files/`. По умолчанию
`bnd build` использует XZ. Флаг `--compression` также принимает `zstd`
и `gzip`.

```json
{
  "id": "org.example.hello",
  "name": "Hello",
  "version": "1.0",
  "kind": "native",
  "entry": "bin/hello",
  "dependencies": ["qt6:widgets", "qt6:svg"]
}
```

`entry` и необязательный `icon` считаются относительно `files/`. Для
`native` файл запуска должен быть исполняемым. Для готового бинарника
можно указать `architecture`, например `x86_64`. Проверь совместимость
архитектуры и ABI на целевых системах. В прототипе пока нет проверки
подписей пакетов и автоматического обновления.

## Конвертер DEB и RPM

После `make install-converter` используй `bnd-convert`. Для DEB нужны
`ar` и, при сжатии Zstandard, `zstd`. Для RPM нужны `rpm` и `rpm2archive`.
Конвертер вызывает `bnd` через `PATH`.

```sh
bnd-convert приложение.deb приложение.bnd --dependency qt6:widgets
bnd-convert приложение.rpm приложение.bnd --dependency gtk3
```

Конвертер переносит название, исполняемый файл и иконку из ярлыка.
`--desktop` позволяет выбрать ярлык, а `--entry` — указать файл запуска.
У известных приложений есть готовые профили. Для остальных повторяй
`--dependency` для каждого имени BND или укажи `--no-dependencies`,
если зависимости уже обеспечены. Исходные требования DEB или RPM
видны в поле `source_dependencies`, а BND устанавливает пакеты из
`dependencies`. Скрипты установки и удаления исходного пакета
конвертер не вызывает.
