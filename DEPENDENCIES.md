# Зависимости BND

`bnd deps` показывает имена зависимостей и системные пакеты для текущего
дистрибутива. `bnd deps qt6:widgets` показывает одно соответствие.
`bnd install --dry-run приложение.bnd` показывает план для конкретного
архива. На NixOS этот режим выводит атрибуты nixpkgs, которые BND
передаст при установке.

В манифесте укажи, какие библиотеки нужны приложению:

```json
"dependencies": ["qt6:widgets", "qt6:svg", "openssl", "zlib"]
```

Имя без варианта означает `:core`. Например, `zlib` и `zlib:core`
эквивалентны. `libc6` и `libc6:core` распознаются как `glibc:core`.

`bnd deps --aliases` показывает все алиасы. В манифесте и при вызове
`bnd deps ИМЯ` можно использовать имена системных пакетов и некоторые
имена библиотек, например `libqt6widgets6`, `libasound2t64`,
`openssl-libs` и `libssl.so.3`. BND сначала сводит их к каноническому
имени, затем смотрит пакет для текущей системы. Для новых манифестов
предпочтительны канонические имена из правой колонки `--aliases`.

| Назначение | Имена BND |
|---|---|
| Базовые библиотеки | `glibc`, `musl`, `libstdc++`, `libgcc`, `glib`, `dbus`, `uuid` |
| Интерфейс | `qt5`, `qt6`, `gtk3`, `gtk4` |
| Сеть и база данных | `openssl` (ABI 3), `curl`, `sqlite` |
| Сжатие и изображения | `zlib`, `zstd`, `libpng` |
| Шрифты | `freetype`, `fontconfig` |
| Библиотеки для Chrome | `x11`, `xcomposite`, `xdamage`, `xext`, `xfixes`, `xrandr`, `xkbcommon`, `atk`, `cairo`, `cups`, `expat`, `nspr`, `pango`, `udev` |
| Шрифты и загрузка | `liberation-fonts`, `wget:cli` |
| Звук | `alsa`, `pulseaudio`, `pipewire` |
| Графика | `opengl`, `vulkan`, `egl`, `gles`, `drm`, `gbm`, `xcb`, `xcb:dri3` |
| Рабочий стол | `libnotify`, `nss`, `atspi`, `libsecret`, `xtst`, `xdg-utils`, `xdg-user-dirs`, `xdg-portal`, `xdg-portal:gtk`, `ayatana-appindicator:gtk3`, `ayatana-ido:gtk3` |
| Утилиты и сертификаты | `gio:cli`, `ca-certificates`, `file`, `lsof`, `xz:cli`, `zenity` |
| Примеры и профили | `chess`, `freesm:runtime`, `localsend:runtime`, `freellmapi:runtime`, `qbittorrent:runtime`, `etcher:runtime` |

Для Qt 5 и Qt 6 доступны `core`, `widgets`, `network` и `svg`.
`lite` означает `widgets`, `base` включает Widgets и Network,
а `meta` добавляет к ним SVG.
Прежний вариант `desktop` сохраняет значение PyQt. Если дистрибутив кладёт
несколько модулей в один системный пакет, устанавливается этот пакет целиком.

Каталог сопоставляет имена BND с пакетами дистрибутива. Требования
конкретного приложения задаёт автор в манифесте. Имена `opengl:core` и `vulkan:core`
подключают загрузчики графических API. Набор доступных имён зависит от
дистрибутива. Смотри результат `./bnd deps` после сборки или `bnd deps`
после установки менеджера.

## Совместимость версий и ABI

В `dependencies` можно смешивать строки и объекты. Объект принимает `name`
(каноническое имя или алиас), `min_version`, `abi` либо оба ограничения.

```json
{
  "dependencies": [
    {"name": "glibc", "min_version": "2.38", "abi": {"libc.so.6": ["GLIBC_2.38"]}},
    {"name": "qt6:core", "min_version": "6.8", "abi": {"libQt6Core.so.6": ["Qt_6.8"]}},
    {"name": "qt6:widgets", "abi": {"libQt6Widgets.so.6": []}},
    "zlib"
  ]
}
```

- `min_version` — минимальная версия релиза из чисел через точку. BND
  сравнивает числовую часть версии каждого соответствующего системного
  пакета. Например, `6.10` новее `6.8`, а `6.8~rc1` ниже `6.8`.
- `abi` — карта имён ELF-библиотек (SONAME) и точных имён версий символов.
  Пустой массив проверяет архитектуру и SONAME. Для вариантов `:i686`
  BND ищет 32-битную библиотеку x86. Библиотека должна
  входить в один из системных пакетов, соответствующих `name`.
  Для этой проверки нужен GNU `readelf` из `binutils`. Посмотри
  `readelf -W -V путь/к/программе` и найди раздел **Version needs**
  с именами библиотек и версиями, которые ожидает бинарник.
  [Справка readelf](https://www.sourceware.org/binutils/docs/binutils/readelf.html)

Объекты поддерживаются адаптерами Fedora, openSUSE, Debian, Arch и Void.
На Alpine, Solus и NixOS BND сообщит, что проверка ограничений пока
не поддерживается. Строковый формат доступен на всех прежних адаптерах.

На уже установленной несовместимой библиотеке BND останавливается
до вызова установки и сообщает, какую версию или ABI ждёт. Если
системного пакета пока нет, `--dry-run` помечает проверку как отложенную.
После установки зависимостей BND повторяет проверку перед созданием
приложения и ярлыка. Системные пакеты, поставленные менеджером, при
неудачной проверке остаются в системе. Проверка охватывает указанные
в манифесте требования. Транзитивные библиотеки, плагины и поведение
приложения стоит проверять запуском на целевых системах.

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

Из каталога проекта запусти `./install.sh`. Для ручной установки поставь
пакеты из таблицы и выполни `make install-cli`. Для сборки архивов командой
`bnd build` нужны GNU tar и подходящий компрессор (`xz`, `zstd` или `gzip`).

| Дистрибутив | Зависимости для сборки BND |
|---|---|
| openSUSE | `gcc-c++ make pkg-config json-glib-devel libarchive-devel` |
| Alpine | `build-base pkgconf json-glib-dev libarchive-dev tar xz` |
| Solus | группа `system.devel`, пакеты `json-glib-devel libarchive-devel` |

openSUSE поддерживается на системах с обычным `zypper`. На Leap 15.x
скрипт выбирает `gcc13-c++`. При ручной сборке на Leap 15.x укажи
`CXX=g++-13` в вызове `make`. Для JSON-GLib и Qt в Alpine требуется
репозиторий `community`. Для
динамической сборки под Alpine укажи `musl` вместо `glibc` и собери само
приложение под musl. BND останавливает установку при заявленной
зависимости от glibc. Для получения прав на установку пакетов BND
использует `doas` на Alpine при его наличии или `sudo`.

### NixOS

Добавь `programs.nix-ld.enable = true;` в конфигурацию NixOS и примени
конфигурацию через `sudo nixos-rebuild switch`. Затем из каталога проекта
установи BND в пользовательский профиль.

```sh
./install.sh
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
