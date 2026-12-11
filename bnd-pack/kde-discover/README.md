# BND в KDE Discover

Модуль рассчитан на Discover из Plasma 6.3 и более новых выпусков Plasma 6.
Discover использует внутренний API, поэтому модуль нужно собирать из
исходников той же версии, что установлена в системе. Версию можно проверить
командой `QT_QPA_PLATFORM=offscreen plasma-discover --version`.

На Fedora и Debian из каталога BND запусти установщик от своего пользователя.
На Debian должны быть включены репозитории исходников `deb-src`.

```sh
./install.sh --kde-discover
```

Если исходники нужной версии уже распакованы и зависимости сборки
установлены, используй `./install.sh --skip-deps --discover-source /путь/к/исходникам`.
Установщик соберёт модуль во временной копии исходников. Готовый модуль
той же версии можно установить через
`./install.sh --skip-deps --discover-plugin /путь/к/bnd-backend.so`.

### Ручная сборка

Установи CMake, компилятор C++ и зависимости сборки `plasma-discover` из
своего дистрибутива. В Fedora и Debian их можно установить из метаданных
пакета после включения репозиториев исходников.

```sh
# Fedora
sudo dnf install cmake gcc-c++ extra-cmake-modules
sudo dnf builddep plasma-discover

# Debian
sudo apt install cmake g++
sudo apt build-dep plasma-discover
```

Возьми исходники пакета своего дистрибутива. В Debian их распаковывает
`apt source plasma-discover`. Для пакета, собранного из чистого релиза KDE,
подойдёт соответствующий архив из [каталога релизов Plasma](https://download.kde.org/stable/plasma/).
В командах ниже подставь каталог этих исходников.

```sh
discover_src="$HOME/Downloads/discover-ВЕРСИЯ"
discover_build="$discover_src/build-bnd"
sh ./kde-discover/prepare.sh "$discover_src"
cmake -S "$discover_src" -B "$discover_build" \
  -DBUILD_TESTING=OFF -DCMAKE_SKIP_RPATH=ON \
  -DCMAKE_INSTALL_PREFIX=/usr -DKDE_INSTALL_USE_QT_SYS_PATHS=ON
cmake --build "$discover_build" --target bnd-backend --parallel 2
sudo cmake --install "$discover_build/libdiscover/backends/BndBackend"
```

Команда установки берёт каталог плагинов из конфигурации Qt и устанавливает
модуль BND. Для [NixOS](../README.md#nixos) используется оверлей.

Модуль ищет `bnd` в `~/.local/bin`, затем в `PATH`. Для явного пути к команде
передай `-DBND_COMMAND=/путь/к/bnd` при конфигурации CMake. В ранее настроенном
каталоге сборки `-DBND_COMMAND=` возвращает автоматический поиск.

Закрой Discover перед повторным открытием. Зарегистрируй тип `application/x-bnd`,
чтобы Qt отличал файл BND от обычного tar.xz. Команда также назначает
Discover обработчиком для двойного щелчка:

```sh
make -C kde-discover mime
plasma-discover --listbackends
"$HOME/.local/bin/bnd" build --checksum example chess.bnd
plasma-discover --local-filename "$PWD/chess.bnd"
```

В списке модулей должен появиться `bnd-backend`. Установка недостающих
системных зависимостей подтверждается в графическом диалоге Polkit.
Приложение BND устанавливается для текущего пользователя.
