# BND в KDE Discover

Этот модуль рассчитан на Discover 6.8.4 в Fedora 45. Discover использует
внутренний API, поэтому для сборки бери исходники той версии, которую
показывает `rpm -q plasma-discover`. Модуль передаёт чтение, установку,
запуск и удаление пакетов менеджеру BND.

Из каталога BND собери актуальный менеджер. Установи его в путь, который
используют оба центра приложений:

```sh
make
sudo install -Dm755 ./bnd /usr/local/libexec/bnd-gnome-software/bnd
```

Установи инструменты и зависимости сборки Discover. Для команды
`dnf builddep` должны быть доступны исходные пакеты Fedora.

```sh
sudo dnf install cmake gcc-c++ extra-cmake-modules
sudo dnf builddep plasma-discover
```

Скачай и распакуй [исходники Discover 6.8.4](https://download.kde.org/stable/plasma/6.8.4/discover-6.8.4.tar.xz).
Ниже предполагается, что они находятся в `~/Downloads/discover-6.8.4`.
Сценарий добавляет модуль в дерево исходников. Сборка создаёт модуль для
штатного Discover.

```sh
discover_src="$HOME/Downloads/discover-6.8.4"
discover_build="$discover_src/build-bnd"
./kde-discover/prepare.sh "$discover_src"
cmake -S "$discover_src" -B "$discover_build" -DBUILD_TESTING=OFF -DCMAKE_SKIP_RPATH=ON
cmake --build "$discover_build" --target bnd-backend --parallel 2
backend=$(find "$discover_build" -type f -name bnd-backend.so -print -quit)
test -n "$backend" && sudo install -Dm755 "$backend" "$(qtpaths6 --plugin-dir)/discover/bnd-backend.so"
```

Для другого пути к помощнику передай `-DBND_COMMAND=/путь/к/bnd` при
конфигурации CMake.

Закрой Discover перед повторным открытием. Зарегистрируй тип `application/x-bnd`,
чтобы Qt отличал файл BND от обычного tar.xz. Команда также назначает
Discover обработчиком для двойного щелчка:

```sh
make -C kde-discover mime
plasma-discover --listbackends
./bnd build --checksum example chess.bnd
plasma-discover --local-filename "$PWD/chess.bnd"
```

В списке модулей должен появиться `bnd-backend`. Системные зависимости при
установке в Fedora подтверждаются в графическом диалоге Polkit.
Приложение BND устанавливается для текущего пользователя.
