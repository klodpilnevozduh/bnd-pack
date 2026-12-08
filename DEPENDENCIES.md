# Зависимости BND

`bnd deps` показывает имена зависимостей и системные пакеты для текущего
дистрибутива. `bnd deps qt6:widgets` показывает одно соответствие.

В манифесте укажи, какие библиотеки нужны приложению:

```json
"dependencies": ["qt6:widgets", "qt6:svg", "openssl", "zlib"]
```

Имя без варианта означает `:core`. Например, `zlib` и `zlib:core`
эквивалентны. `libc6` и `libc6:core` распознаются как `glibc:core`.

| Назначение | Имена BND |
|---|---|
| Базовые библиотеки | `glibc`, `musl`, `glib`, `dbus`, `uuid` |
| Интерфейс | `qt5`, `qt6`, `gtk3`, `gtk4` |
| Сеть и база данных | `openssl` (ABI 3), `curl`, `sqlite` |
| Сжатие и изображения | `zlib`, `zstd`, `libpng` |
| Шрифты | `freetype`, `fontconfig` |
| Звук | `alsa`, `pulseaudio`, `pipewire` |
| Графика | `opengl`, `vulkan`, `egl`, `gles`, `drm`, `gbm`, `xcb:dri3` |
| Рабочий стол | `libnotify`, `nss`, `atspi`, `libsecret`, `xtst`, `xdg-utils`, `xdg-user-dirs`, `xdg-portal`, `xdg-portal:gtk`, `ayatana-appindicator:gtk3`, `ayatana-ido:gtk3` |
| Утилиты и сертификаты | `gio:cli`, `ca-certificates`, `file`, `lsof`, `xz:cli`, `zenity` |
| Примеры и профили | `chess`, `freesm:runtime`, `localsend:runtime`, `freellmapi:runtime`, `qbittorrent:runtime`, `etcher:runtime` |

Для Qt 5 и Qt 6 доступны `core`, `widgets`, `network` и `svg`.
`lite` означает `widgets`, а `meta` включает Widgets, Network и SVG.
Прежний вариант `desktop` сохраняет значение PyQt. Если дистрибутив кладёт
несколько модулей в один системный пакет, устанавливается этот пакет целиком.

Каталог сопоставляет имена BND с пакетами дистрибутива. Минимальные версии
библиотек в каталоге пока отсутствуют. Имена `opengl:core` и `vulkan:core`
подключают загрузчики графических API. Набор доступных имён зависит от
дистрибутива. Смотри результат `./bnd deps` после сборки или `bnd deps`
после установки менеджера.

| Дистрибутив | Установка зависимостей |
|---|---|
| Fedora | `dnf install` |
| Debian, Ubuntu и Linux Mint | `apt-get install` |
| Arch Linux | `pacman -S --needed` |
| Void Linux | `xbps-install -S` |
| openSUSE Leap, Tumbleweed и Slowroll | `zypper install` |
| Alpine Linux | `apk add` |
| Solus | `eopkg install` |
| NixOS | `nix-build` |

### openSUSE, Alpine и Solus

Из каталога проекта установи зависимости для сборки менеджера и выполни
`make install-cli`. Для сборки архивов командой `bnd build` нужны GNU tar
и подходящий компрессор (`xz`, `zstd` или `gzip`).

| Дистрибутив | Зависимости для сборки BND |
|---|---|
| openSUSE | `gcc-c++ make pkg-config json-glib-devel libarchive-devel` |
| Alpine | `build-base pkgconf json-glib-dev libarchive-dev tar xz` |
| Solus | группа `system.devel`, пакеты `json-glib-devel libarchive-devel` |

openSUSE поддерживается на системах с обычным `zypper`. Для части пакетов
Alpine, включая Qt, требуется включить репозиторий `community`. Для
динамической сборки под Alpine укажи `musl` вместо `glibc` и собери само
приложение под musl. BND останавливает установку при заявленной
зависимости от glibc. Для получения прав на установку пакетов BND
использует `doas` на Alpine при его наличии или `sudo`.

### NixOS

Добавь `programs.nix-ld.enable = true;` в конфигурацию NixOS и примени
конфигурацию через `sudo nixos-rebuild switch`. Затем из каталога проекта
установи BND в пользовательский профиль.

```sh
nix-env -if ./default.nix
bnd install приложение.bnd
```

`nix-env` и установка зависимостей читают `<nixpkgs>`. Если используешь
flakes, задай `NIX_PATH` со ссылкой на свой источник nixpkgs. В сеансе
рабочего стола команда `bnd` должна быть доступна через `PATH`.

Адаптер NixOS рассчитан на пакеты типа `native`. BND получает указанные
библиотеки из общего Nix Store и передаёт их пути приложению при запуске.
`bnd remove` снимает ссылку этого приложения. Освобождением места
управляет сборщик мусора Nix с учётом остальных пользователей и пакетов.
Для готовых бинарников сохраняются требования к архитектуре и ABI.
[Документация nix-ld](https://wiki.nixos.org/wiki/Nix-ld)

### Профили приложений

В Fedora для Steam доступны `sdl3:core`, `sdl3:i686`, `glibc:i686`,
`libstdc++:i686`, `udev:i686`, `nss:i686`, `x11:i686`, `xtst:i686`,
`drm:i686`, `opengl:i686`, `vulkan:i686`, `pulseaudio:i686`
и `pipewire:i686`. В каталоге также есть `steam:devices` для контроллеров,
`mesa:drivers` и `mesa:drivers-i686` для драйверов Mesa. Для проприетарного
драйвера NVIDIA нужные библиотеки следует устанавливать вместе с драйвером.
Для Fedora, Debian и Void также доступны `ayatana-appindicator:gtk3`,
`ayatana-ido:gtk3`, `egl:core`, `gles:core` и `xdg-user-dirs:core`.
Конвертер записывает `localsend:runtime` в манифест LocalSend. Профиль
доступен на Fedora, Debian и Void с glibc.
