# BND в GNOME Software 51

Плагин использует API GNOME Software 51. Для сборки нужны пакеты
`gnome-software-devel`, `json-glib-devel`, `appstream-devel` и
`glib2-devel`. Из каталога BND собери CLI и плагин, затем установи их:

```sh
make
make -C gnome-software
sudo make -C gnome-software install
gnome-software --quit
```

Плагин устанавливается в каталог из `pkg-config --variable=plugindir gnome-software`.
Установка самого плагина системная. Приложения из `.bnd` устанавливаются
для текущего пользователя. На Fedora подтверждение через Polkit нужно,
когда BND устанавливает недостающие системные зависимости.

Для установленного приложения можно открыть карточку по ID ярлыка:

```sh
gnome-software --details=bnd-bnd-chess.desktop
```

Если приложения ещё нет в списке установленных, открой сам архив:

```sh
./bnd build --checksum example chess.bnd
gnome-software --local-filename "$PWD/chess.bnd"
```

Плагин также показывает BND в разделе «Установленные». Для открытия
пакетов двойным щелчком выполни `make -C gnome-software mime` от своего
пользователя.
