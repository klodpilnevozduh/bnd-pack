# BND в GNOME Software

Исходник поддерживает API GNOME Software 48 и API, введённый в 49.
Собирай плагин с заголовками той версии, которая установлена в системе.
Для сборки нужны `make`, компилятор C и следующие пакеты разработки.

| Дистрибутив | Пакеты |
| --- | --- |
| Fedora | `gnome-software-devel`, `gtk4-devel`, `json-glib-devel`, `appstream-devel`, `glib2-devel` |
| Debian 13 и производные с GNOME Software 48+ | `gnome-software-dev`, `libgtk-4-dev`, `libjson-glib-dev`, `libappstream-dev`, `libglib2.0-dev` |
| Arch и производные | `gnome-software`, `gtk4`, `json-glib`, `appstream`, `glib2-devel` |
| openSUSE Tumbleweed | `gnome-software-devel`, `pkgconfig(gtk4)`, `json-glib-devel`, `AppStream-devel`, `glib2-devel` |
| Void | `gnome-software-devel`, `gtk4-devel`, `json-glib-devel`, `AppStream-devel`, `glib-devel`, `libxmlb-devel`, `polkit-devel`, `libsoup3-devel` |
| Alpine | `gnome-software-dev`, `gtk4.0-dev`, `json-glib-dev`, `appstream-dev`, `glib-dev` |

На Solus и других системах набор можно проверить командой
`pkg-config --exists --print-errors gnome-software json-glib-1.0 appstream gio-unix-2.0`.
Для [NixOS](../README.md#nixos) используется оверлей.

Из каталога BND установи CLI и плагин от своего пользователя.

```sh
./install.sh --gnome-software
gnome-software --quit
```

Плагин устанавливается в каталог из `pkg-config --variable=plugindir gnome-software`.
Он ищет `bnd` в `~/.local/bin`, затем в `PATH`. Для явного пути к команде
передай `BND_COMMAND=/путь/к/bnd` при ручной сборке через
`make -C gnome-software` и установи модуль через `sudo make -C gnome-software install`.
Установка самого плагина системная. Приложения из `.bnd` устанавливаются
для текущего пользователя. Когда BND нужны недостающие системные пакеты,
рабочий стол запрашивает подтверждение через Polkit.

Для установленного приложения можно открыть карточку по ID ярлыка:

```sh
gnome-software --details=bnd-bnd-chess.desktop
```

Если приложения ещё нет в списке установленных, открой сам архив:

```sh
"$HOME/.local/bin/bnd" build --checksum example chess.bnd
gnome-software --local-filename "$PWD/chess.bnd"
```

Плагин также показывает BND в разделе «Установленные». Для открытия
пакетов двойным щелчком выполни `make -C gnome-software mime` от своего
пользователя.
