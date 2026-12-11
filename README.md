# BND

BND (Bundle) is a prototype Linux application package format. An application
ships its files and a manifest that names its dependencies. BND maps those
names to packages for the current distribution, installs the application for
the current user, and adds a desktop launcher. Applications use shared system
libraries and run directly on the host.

## Install BND

Clone the repository or extract the source archive, then run the installer
from the project directory as your regular user.

```sh
git clone https://github.com/klodpilnevozduh/bnd-pack.git
cd bnd-pack
chmod +x install.sh
./install.sh
```

The installer detects the distribution from `os-release`, installs build
dependencies through its package manager, and builds `bnd` and
`bnd-convert` in a temporary directory. System package installation uses
`sudo` or `doas` when needed. On Alpine, enable the `community` repository.
On Arch and its derivatives, the installer uses the existing package databases.

The default location is `~/.local/bin`. Add it to your current shell if the
commands are unavailable after installation.

```sh
export PATH="$HOME/.local/bin:$PATH"
```

Use `./install.sh --skip-deps` when the build dependencies are already
installed. If direct execution fails with `Permission denied` in an older
checkout, run `sh ./install.sh`. Outside NixOS, `PREFIX` selects a different
installation prefix. On NixOS, the installer uses `<nixpkgs>` to install BND
into your user profile.

### Build manually

You need a C++20 compiler, GNU Make, pkg-config, JSON-GLib, and libarchive.
Building archives also requires GNU tar and the selected compressor.
`bnd-convert` requires Python 3.12 or later.

```sh
make
make install-cli install-converter
```

Run `./bnd` directly from the project directory after building.
BND has package manager adapters for Fedora, Debian and derivatives, Arch
and derivatives, Void, openSUSE, Solus, Alpine, and NixOS. For platform
requirements, including musl on Alpine and nix-ld on NixOS, see the
[dependency guide](DEPENDENCIES.md).

## Quick start

The repository includes a two-player PyQt6 chess app. Use it to try BND on
Fedora, Debian, Arch, or Void. The app uses the `chess` library from PyPI.

```sh
bnd build --checksum example chess.bnd
bnd inspect chess.bnd
bnd install --dry-run chess.bnd
bnd install chess.bnd
bnd run bnd-chess
bnd remove bnd-chess
```

`--dry-run` reads the manifest and the local system package database. It
shows how dependencies map to system packages, which packages are already
installed, and which direct dependencies are needed. BND checks declared
versions and ABIs for installed libraries. Checks that require missing
libraries continue during installation. See
[version and ABI compatibility](DEPENDENCIES.md#version-and-abi-compatibility).

`bnd remove` removes the application and its desktop launcher. The system
package manager continues to manage shared libraries. To install a newer
version of an app, remove the installed package and install the new archive.

## Package format

A `.bnd` archive starts with `manifest.json` and contains the application
payload under `files/`. `bnd build` uses XZ by default. To use another
compressor, pass `--compression zstd` or `--compression gzip`.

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

The `entry` path and optional `icon` path are relative to `files/`. For a
`native` package, the entry file must be executable. For a prebuilt binary,
you can specify an `architecture` such as `x86_64`. Check the architecture
and ABI on the systems you plan to support.

## SHA-256 checksums

```sh
bnd build --checksum example chess.bnd
bnd verify chess.bnd
```

`--checksum` writes `chess.bnd.sha256` next to the archive. Rebuilding the
archive also updates an existing checksum file. Both `bnd install` and
`bnd install --dry-run` automatically verify a checksum file when present
and stop on a mismatch. Archives without a checksum file can still be
installed.

`bnd checksum chess.bnd` prints the SHA-256 digest. To supply an expected
digest from a trusted source, use `bnd verify chess.bnd SHA256` or
`bnd install --sha256 SHA256 chess.bnd`. A digest checks that the bytes match
an expected value. Authenticating the publisher requires a digital signature.

## Convert DEB, RPM, and TAR.XZ packages

`bnd-convert` calls `bnd` through `PATH`. DEB conversion requires `ar`
and uses `zstd` for Zstandard-compressed members. RPM conversion requires
`rpm` and `rpm2archive`. ELF dependency detection uses `readelf` from
`binutils`.

```sh
bnd-convert --checksum application.deb application.bnd
bnd install application.bnd
```

Use the same command with an `.rpm` input. To convert a prebuilt Linux
application from a `.tar.xz` archive, run a command like this.

```sh
bnd-convert FileZilla_3.72.1_x86_64-linux-gnu.tar.xz filezilla.bnd
```

For `.tar.xz` inputs, the converter reads the version from the archive name.
Pass `--version` to specify it explicitly. If a tarball has no desktop
entry, the converter looks for an executable matching the application name.

The converter reads the app name, executable, and icon from its desktop
entry. If several desktop entries exist, it uses the one visible entry
when there is exactly one. Use `--desktop` to select an entry manually or
`--entry` to set the executable path.

The converter uses application profiles or reads DEB `Depends` and
`Pre-Depends` fields or RPM `Requires`. For alternatives, it selects the
first match in the BND catalog. If the resulting list is empty, the
converter looks up ELF dependencies with `readelf` and excludes libraries
bundled with the application. For `.tar.xz` inputs, it scans ELF files
directly. Run `bnd deps --aliases` to see recognized names.

During installation, BND resolves manifest dependencies for the target
distribution. The converter reports unmatched requirements and preserves
the original requirements, including version constraints, in
`source_dependencies`. Use `--deps` to override the dependency list or
`--no-dependencies` to leave it empty. Conversion skips the source package's
installation and removal scripts.

## Desktop integration

| App center | Installer flag | Guide |
| --- | --- | --- |
| GNOME Software 48 or later | `--gnome-software` | [GNOME Software](gnome-software/README.md) |
| KDE Discover on Plasma 6 | `--kde-discover` | [KDE Discover](kde-discover/README.md) |

Use the flags individually or together. The installer builds the plugins
as your regular user and requests system privileges to copy them into the
plugin directories.

```sh
./install.sh --gnome-software --kde-discover
```

GNOME Software discovers its plugin directory through pkg-config. Discover
uses the Qt 6 plugin directory. Both plugins look for `bnd` in
`~/.local/bin`, then in `PATH`. Both can open local BND packages and show
installed apps. Installations use the checksum file when available.

The installer can fetch the matching Discover sources on Fedora and
Debian. To provide sources or a prebuilt backend for your Discover version,
use `--discover-source DIRECTORY` or `--discover-plugin FILE` respectively.

### NixOS

Add the repository's overlay to your NixOS configuration and select your app
center. The overlay builds it with the BND plugin and uses the CLI from the
Nix Store.

```nix
{ pkgs, ... }:
{
  nixpkgs.overlays = [ (import /etc/nixos/bnd-pack/plugins.nix) ];
  environment.systemPackages = with pkgs; [ gnome-software ];
}
```

Use `plasma6Packages.discover` for Plasma.
