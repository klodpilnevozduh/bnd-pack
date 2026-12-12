# BND dependencies

`bnd deps` lists dependency names and their system package mappings on the
current distribution. `bnd deps qt6:widgets` shows a single mapping.
`bnd install --dry-run application.bnd` shows the plan for a specific
archive. On NixOS, it lists the nixpkgs attributes that BND will pass to
the installation command.

Declare the libraries your application needs in the manifest.

```json
{
  "dependencies": ["qt6:widgets", "qt6:svg", "openssl", "zlib"]
}
```

A name without a variant defaults to `:core`. For example, `zlib` and
`zlib:core` are equivalent. BND resolves `libc6` and `libc6:core` to
`glibc:core`.

`bnd deps --aliases` lists all aliases. In a manifest or on the command
line with `bnd deps NAME`, you can use system package names and some
library names, such as `libqt6widgets6`, `libasound2t64`, `openssl-libs`,
and `libssl.so.3`. BND resolves each alias to its canonical name before
looking up the package for the current system. For new manifests, use the
canonical names from the right-hand column of `bnd deps --aliases`.

| Purpose | BND names |
| --- | --- |
| Core libraries | `glibc`, `musl`, `libstdc++`, `libgcc`, `glib`, `dbus`, `uuid` |
| User interface | `qt5`, `qt6`, `gtk3`, `gtk4` |
| Networking and databases | `openssl` (ABI 3), `curl`, `sqlite` |
| Compression and images | `zlib`, `zstd`, `libpng` |
| Font libraries | `freetype`, `fontconfig` |
| Chrome libraries | `x11`, `xcomposite`, `xdamage`, `xext`, `xfixes`, `xrandr`, `xkbcommon`, `atk`, `cairo`, `cups`, `expat`, `nspr`, `pango`, `udev` |
| Fonts and downloads | `liberation-fonts`, `wget:cli` |
| Audio | `alsa`, `pulseaudio`, `pipewire` |
| Graphics | `opengl`, `vulkan`, `egl`, `gles`, `drm`, `gbm`, `xcb`, `xcb:dri3` |
| Desktop | `libnotify`, `nss`, `atspi`, `libsecret`, `xtst`, `xdg-utils`, `xdg-user-dirs`, `xdg-portal`, `xdg-portal:gtk`, `ayatana-appindicator:gtk3`, `ayatana-ido:gtk3` |
| Utilities and certificates | `gio:cli`, `ca-certificates`, `file`, `lsof`, `xz:cli`, `zenity` |
| Examples and app profiles | `chess`, `freesm:runtime`, `localsend:runtime`, `freellmapi:runtime`, `qbittorrent:runtime`, `etcher:runtime` |

Both Qt 5 and Qt 6 offer `core`, `widgets`, `network`, and `svg`.
`lite` maps to `widgets`, `base` includes Widgets and Network, and
`meta` adds SVG. The legacy `desktop` variant still maps to PyQt. When a
distribution groups several modules in one package, BND installs that package
in full.

The catalog maps BND names to distribution packages. The manifest declares
which ones a particular app needs. The `opengl:core` and `vulkan:core`
variants provide the graphics API loaders. Available names vary by
distribution. Run `./bnd deps` after building BND or `bnd deps` after
installing it.

## Version and ABI compatibility

The `dependencies` array can contain both strings and objects. An object
takes `name`, which can be a canonical name or an alias, and at least one of
`min_version` and `abi`.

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

- `min_version` is a minimum release version written as dot-separated
  numbers. BND compares the numeric release of each matching system package.
  For example, `6.10` is newer than `6.8`, and `6.8~rc1` sorts before
  `6.8`.
- `abi` maps ELF shared library names (SONAMEs) to exact symbol version
  names. An empty array checks the architecture and SONAME. For `:i686`
  variants, BND looks for a 32-bit x86 library. The library must belong to
  one of the system packages mapped to `name`. This check requires GNU
  `readelf` from `binutils`. Run `readelf -W -V path/to/program` and look
  under **Version needs** for the library names and symbol versions that the
  binary expects. [GNU readelf manual](https://www.sourceware.org/binutils/docs/binutils/readelf.html)

Fedora, openSUSE, Debian, Arch, Void, ALT Linux, and Gentoo support dependency objects. Use
string dependencies on Alpine, Solus, and NixOS, where BND reports version
and ABI constraints as unsupported.

When an installed library is incompatible, BND stops before invoking the
system package manager and reports the expected version or ABI. If a package
is missing, `--dry-run` marks its checks as pending. After it installs the
dependencies, BND repeats those checks before creating the application and
its launcher. System packages installed during this process stay on the
system if a later check fails. The compatibility checks cover requirements
declared in the manifest. Run the application on target systems to verify
transitive libraries, plugins, and runtime behavior.

## Distribution adapters

| Distribution | Dependency installation |
| --- | --- |
| Fedora | `dnf install` |
| Debian, Ubuntu, and Linux Mint | `apt-get install` |
| Arch Linux | `pacman -S --needed` |
| Void Linux | `xbps-install -S` |
| openSUSE Leap, Tumbleweed, and Slowroll | `zypper install` |
| Alpine Linux | `apk add` |
| Solus | `eopkg install` |
| ALT Linux | `apt-get install` (APT-RPM) |
| Gentoo | `emerge --oneshot` |
| NixOS | `nix-build` |

### openSUSE, Alpine, and Solus

Run `./install.sh` from the project directory. To install manually, install
the packages below and run `make install-cli`. The `bnd build` command
requires GNU tar and the selected compressor (`xz`, `zstd`, or `gzip`).

| Distribution | BND build dependencies |
| --- | --- |
| openSUSE | `gcc-c++ make pkg-config json-glib-devel libarchive-devel` |
| Alpine | `build-base pkgconf json-glib-dev libarchive-dev tar xz` |
| Solus | The `system.devel` group and the `json-glib-devel` and `libarchive-devel` packages |

The openSUSE adapter requires a system that uses standard `zypper`. On Leap
15.x, the installer selects `gcc13-c++`. For a manual build on Leap 15.x,
pass `CXX=g++-13` to `make`.

On Alpine, enable `community` for JSON-GLib and Qt. Build dynamically linked
applications against musl and declare `musl` in the manifest. A declared
glibc dependency stops installation on Alpine. BND uses `doas` on Alpine
when available or `sudo` to obtain privileges for system packages.

### ALT Linux and Gentoo

Run `./install.sh` from the project directory. On ALT Linux, the installer
uses the configured APT-RPM repositories. On Gentoo, start with a configured
Portage repository and a working C++20 toolchain. The installer uses Portage
to install JSON-GLib, libarchive with XZ and Zstandard support, pkg-config
and Zstandard.

Use `bnd deps` to see the mappings for your system. On Gentoo, Qt 6 mappings
use slot 6 and request the USE flags needed by each component. If Portage
reports a USE flag conflict, configure the flags in `/etc/portage/package.use`
and retry. Qt 5 mappings are currently unavailable on Gentoo.

### NixOS

Enable `programs.nix-ld.enable = true;` in your NixOS configuration and
apply it with `sudo nixos-rebuild switch`. From the project directory, install
BND into your user profile.

```sh
./install.sh
bnd install application.bnd
```

Both `nix-env` and dependency installation use `<nixpkgs>`. If you use
flakes, set `NIX_PATH` to point to your nixpkgs source. Ensure `bnd` is
available on `PATH` in your desktop session.

The NixOS adapter supports `native` packages. BND resolves the specified
libraries from the shared Nix Store and passes their paths to the app at
launch. `bnd remove` drops the app's reference. Nix garbage collection
reclaims the space once the dependencies are no longer in use. Prebuilt
binaries must still match the target architecture and ABI.
[nix-ld documentation](https://wiki.nixos.org/wiki/Nix-ld)

## Application profiles

On Fedora, the available Steam dependencies include `sdl3:core`,
`sdl3:i686`, `glibc:i686`, `libstdc++:i686`, `udev:i686`, `nss:i686`,
`x11:i686`, `xtst:i686`, `drm:i686`, `opengl:i686`, `vulkan:i686`,
`pulseaudio:i686`, and `pipewire:i686`. The catalog also includes
`steam:devices` for controllers and `mesa:drivers` and `mesa:drivers-i686`
for Mesa. Install the required NVIDIA libraries alongside the proprietary
driver.

Fedora, Debian, and Void also provide `ayatana-appindicator:gtk3`,
`ayatana-ido:gtk3`, `egl:core`, `gles:core`, and `xdg-user-dirs:core`.
The converter writes `localsend:runtime` to the LocalSend manifest. The
profile is available on Fedora, Debian, and glibc-based Void systems.
