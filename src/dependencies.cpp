#include "dependencies.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

namespace fs = std::filesystem;
using Strings = std::vector<std::string>;

constexpr std::array<std::string_view, 8> families = {
    "fedora", "debian", "arch", "void", "opensuse", "alpine", "solus", "nixos"
};

struct RuntimeDependency {
    const char *name;
    std::array<const char *, families.size()> packages;
};

constexpr RuntimeDependency runtime_catalog[] = {
    //                              Fedora                  Debian 13+           Arch               Void
    //                              openSUSE                Alpine               Solus              NixOS
    {"glibc:core",      {"glibc",                 "libc6",               "glibc",          "glibc",
                        "glibc",                nullptr,               "glibc",           "glibc"}},
    {"libstdc++:core",   {"libstdc++",             "libstdc++6",          "libstdc++",       "libstdc++",
                        "libstdc++6",           "libstdc++",            "libstdc++",        "stdenv.cc.cc.lib"}},
    {"libgcc:core",      {"libgcc",                "libgcc-s1",           "libgcc",          "libgcc",
                        "libgcc_s1",            "libgcc",               "libgcc",          "stdenv.cc.cc.lib"}},
    {"libatomic:core",  {"libatomic",             "libatomic1",          "libatomic",      "libatomic",
                        "libatomic1",            "libatomic",           "libgcc",         "stdenv.cc.cc.lib"}},
    {"libxcrypt:compat", {"libxcrypt-compat",      "libcrypt1",           "libxcrypt-compat", "libxcrypt-compat",
                        "libcrypt1",             nullptr,              "libxcrypt-compat", "libxcrypt-legacy"}},
    {"qt5:core",        {"qt5-qtbase",            "libqt5core5t64",       "qt5-base",       "qt5-core",
                        "libQt5Core5",          "qt5-qtbase",          "qt5-base",        "qt5.qtbase"}},
    {"qt6:core",        {"qt6-qtbase",            "libqt6core6t64",       "qt6-base",       "qt6-core",
                        "libQt6Core6",          "qt6-qtbase",          "qt6-base",        "qt6.qtbase"}},
    {"qt6:gui",         {"qt6-qtbase-gui",        "libqt6gui6",         "qt6-base",       "qt6-gui",
                        "libQt6Gui6",           "qt6-qtbase-x11",      "qt6-base",       "qt6.qtbase"}},
    {"qt6:dbus",        {"qt6-qtbase",            "libqt6dbus6",        "qt6-base",       "qt6-dbus",
                        "libQt6DBus6",          "qt6-qtbase",          "qt6-base",       "qt6.qtbase"}},
    {"qt5:widgets",     {"qt5-qtbase-gui",        "libqt5widgets5t64",    "qt5-base",       "qt5-widgets",
                        "libQt5Widgets5",       "qt5-qtbase-x11",      "qt5-base",        "qt5.qtbase"}},
    {"qt6:widgets",     {"qt6-qtbase-gui",        "libqt6widgets6",       "qt6-base",       "qt6-widgets",
                        "libQt6Widgets6",       "qt6-qtbase-x11",      "qt6-base",        "qt6.qtbase"}},
    {"qt5:svg",         {"qt5-qtsvg",             "libqt5svg5",           "qt5-svg",        "qt5-svg",
                        "libQt5Svg5",           "qt5-qtsvg",           "qt5-svg",         "qt5.qtsvg"}},
    {"qt6:svg",         {"qt6-qtsvg",             "libqt6svg6",           "qt6-svg",        "qt6-svg",
                        "libQt6Svg6",           "qt6-qtsvg",           "qt6-svg",         "qt6.qtsvg"}},
    {"qt5:network",     {"qt5-qtbase",            "libqt5network5t64",    "qt5-base",       "qt5-network",
                        "libQt5Network5",       "qt5-qtbase",          "qt5-base",        "qt5.qtbase"}},
    {"qt6:network",     {"qt6-qtbase",            "libqt6network6",       "qt6-base",       "qt6-network",
                        "libQt6Network6",       "qt6-qtbase",          "qt6-base",        "qt6.qtbase"}},
    {"gtk2:core",       {"gtk2",                  "libgtk2.0-0t64",       nullptr,          "gtk+",
                        "libgtk-2_0-0",         "gtk+2.0",              nullptr,          "gtk2"}},
    {"gtk3:core",       {"gtk3",                  "libgtk-3-0t64",        "gtk3",           "gtk+3",
                        "libgtk-3-0",           "gtk+3.0",             "gtk3",            "gtk3"}},
    {"gtk4:core",       {"gtk4",                  "libgtk-4-1",           "gtk4",           "gtk4",
                        "libgtk-4-1",           "gtk4.0",              "libgtk-4",        "gtk4"}},
    {"gdk-pixbuf:core", {"gdk-pixbuf2",           "libgdk-pixbuf-2.0-0",  "gdk-pixbuf2",    "gdk-pixbuf",
                        "libgdk_pixbuf-2_0-0",   "gdk-pixbuf",           "gdk-pixbuf",      "gdk-pixbuf"}},
    {"glib:core",       {"glib2",                 "libglib2.0-0t64",      "glib2",          "glib",
                        "libglib-2_0-0",        "glib",                "glib2",           "glib"}},
    {"openssl:core",    {"openssl3-libs",         "libssl3t64",           "openssl",        "libssl3",
                        "libopenssl3",          "libssl3",             "openssl",         "openssl"}},
    {"curl:core",       {"libcurl",               "libcurl4t64",          "curl",           "libcurl",
                        "libcurl4",             "libcurl",             "curl",            "curl"}},
    {"sqlite:core",     {"sqlite-libs",           "libsqlite3-0",         "sqlite",         "sqlite",
                        "libsqlite3-0",         "sqlite-libs",         "sqlite3",         "sqlite"}},
    {"zlib:core",       {"zlib-ng-compat",        "zlib1g",               "zlib",           "zlib",
                        "libz1",                "zlib",                "zlib",            "zlib"}},
    {"zstd:core",       {"libzstd",               "libzstd1",             "zstd",           "libzstd",
                        "libzstd1",             "zstd-libs",           "zstd",            "zstd"}},
    {"libpng:core",     {"libpng",                "libpng16-16t64",       "libpng",         "libpng",
                        "libpng16-16",          "libpng",              "libpng",          "libpng"}},
    {"freetype:core",   {"freetype",              "libfreetype6",         "freetype2",      "freetype",
                        "libfreetype6",         "freetype",            "freetype2",       "freetype"}},
    {"fontconfig:core", {"fontconfig",            "fontconfig",          "fontconfig",     "fontconfig",
                        "fontconfig",           "fontconfig",          "fontconfig",      "fontconfig"}},
    {"dbus:core",       {"dbus-libs",             "libdbus-1-3",          "dbus",           "dbus-libs",
                        "libdbus-1-3",          "dbus-libs",           "dbus",            "dbus"}},
    {"alsa:core",       {"alsa-lib",              "libasound2t64",        "alsa-lib",       "alsa-lib",
                        "libasound2",           "alsa-lib",            "alsa-lib",        "alsa-lib"}},
    {"pulseaudio:core", {"pulseaudio-libs",       "libpulse0",            "libpulse",       "libpulseaudio",
                        "libpulse0",            "libpulse",            "pulseaudio",      "libpulseaudio"}},
    {"pipewire:core",   {"pipewire-libs",         "libpipewire-0.3-0t64", "libpipewire",    "libpipewire",
                        "libpipewire-0_3-0",    "pipewire-libs",       "pipewire",        "pipewire"}},
    {"vulkan:core",     {"vulkan-loader",         "libvulkan1",           "vulkan-icd-loader", "vulkan-loader",
                        "libvulkan1",           "vulkan-loader",       "vulkan",          "vulkan-loader"}},
    {"opengl:core",     {"libglvnd-glx",          "libgl1",               "libglvnd",       "libglvnd",
                        "libGL1",               "libglvnd-glx",        "libglvnd",        "libglvnd"}},
    {"libnotify:core",  {"libnotify",             "libnotify4",           nullptr,          nullptr,
                        "libnotify4",           "libnotify",           "libnotify",       "libnotify"}},
    {"nss:core",        {"nss",                   "libnss3",              nullptr,          nullptr,
                        "mozilla-nss",          "nss",                 "nss",             "nss"}},
    {"xdg-utils:core",  {"xdg-utils",             "xdg-utils",            nullptr,          nullptr,
                        "xdg-utils",            "xdg-utils",           "xdg-utils",       "xdg-utils"}},
    {"atspi:core",      {"at-spi2-core",           "libatspi2.0-0t64",     nullptr,          nullptr,
                        "libatspi0",            "at-spi2-core",        "at-spi2",         "at-spi2-core"}},
    {"drm:core",        {"libdrm",                "libdrm2",              nullptr,          nullptr,
                        "libdrm2",              "libdrm",              "libdrm",          "libdrm"}},
    {"gbm:core",        {"mesa-libgbm",           "libgbm1",              nullptr,          nullptr,
                        "libgbm1",              "mesa-gbm",            "mesalib",         "libgbm"}},
    {"xcb:core",        {"libxcb",                "libxcb1",             "libxcb",         "libxcb",
                        "libxcb1",              "libxcb",              "libxcb",          "libxcb"}},
    {"xcb:dri3",        {"libxcb",                "libxcb-dri3-0",        nullptr,          nullptr,
                        "libxcb-dri3-0",        "libxcb",              "libxcb",          "libxcb"}},
    {"x11:core",        {"libX11",                "libx11-6",            "libx11",         "libX11",
                        "libX11-6",             "libx11",              "libx11",          "libx11"}},
    {"libsm:core",      {"libSM",                 "libsm6",              "libsm",          "libSM",
                        "libSM6",               "libsm",               "libsm",           "libsm"}},
    {"xcomposite:core", {"libXcomposite",         "libxcomposite1",      "libxcomposite",  "libXcomposite",
                        "libXcomposite1",       "libxcomposite",       "libxcomposite",   "libxcomposite"}},
    {"xdamage:core",    {"libXdamage",            "libxdamage1",         "libxdamage",     "libXdamage",
                        "libXdamage1",          "libxdamage",          "libxdamage",      "libxdamage"}},
    {"xext:core",       {"libXext",               "libxext6",            "libxext",        "libXext",
                        "libXext6",             "libxext",             "libxext",         "libxext"}},
    {"xfixes:core",     {"libXfixes",             "libxfixes3",          "libxfixes",       "libXfixes",
                        "libXfixes3",           "libxfixes",           "libxfixes",       "libxfixes"}},
    {"xrandr:core",     {"libXrandr",             "libxrandr2",          "libxrandr",       "libXrandr",
                        "libXrandr2",           "libxrandr",           "libxrandr",       "libxrandr"}},
    {"xkbcommon:core",  {"libxkbcommon",          "libxkbcommon0",       "libxkbcommon",   "libxkbcommon",
                        "libxkbcommon0",        "libxkbcommon",        "libxkbcommon",   "libxkbcommon"}},
    {"cairo:core",      {"cairo",                 "libcairo2",           "cairo",          "cairo",
                        "libcairo2",            "cairo",               "cairo",          "cairo"}},
    {"cups:core",       {"cups-libs",             "libcups2t64",         "libcups",        "libcups",
                        "libcups2",             "cups-libs",           "cups",           "cups"}},
    {"expat:core",      {"expat",                 "libexpat1",           "expat",          "expat",
                        "libexpat1",            "expat",               "expat",          "expat"}},
    {"nspr:core",       {"nspr",                  "libnspr4",            "nspr",           "nspr",
                        "mozilla-nspr",         "nspr",                "nspr",           "nspr"}},
    {"pango:core",      {"pango",                 "libpango-1.0-0",      "pango",          "pango",
                        "libpango-1_0-0",       "pango",               "pango",          "pango"}},
    {"pango:cairo",     {"pango",                 "libpangocairo-1.0-0", "pango",          "pango",
                        "libpango-1_0-0",       "pango",               "pango",          "pango"}},
    {"pango:ft2",       {"pango",                 "libpangoft2-1.0-0",   "pango",          "pango",
                        "libpango-1_0-0",       "pango",               "pango",          "pango"}},
    {"udev:core",       {"systemd-libs",          "libudev1",            "systemd-libs",   "eudev-libudev",
                        "libudev1",             "eudev-libs",          "systemd",        "udev"}},
    {"libsecret:core",  {"libsecret",             "libsecret-1-0",        nullptr,          nullptr,
                        "libsecret-1-0",        "libsecret",           "libsecret",       "libsecret"}},
    {"gio:cli",         {"glib2",                 "libglib2.0-bin",       nullptr,          nullptr,
                        "glib2-tools",          "glib",                "glib2",           "glib.bin"}},
    {"xtst:core",       {"libXtst",               "libxtst6",             nullptr,          nullptr,
                        "libXtst6",             "libxtst",             "libxtst",         "libxtst"}},
    {"uuid:core",       {"libuuid",               "libuuid1",             nullptr,          nullptr,
                        "libuuid1",             "libuuid",             "util-linux",      "util-linux"}},
    {"xdg-portal:core", {"xdg-desktop-portal",     "xdg-desktop-portal",   nullptr,          nullptr,
                        "xdg-desktop-portal", "xdg-desktop-portal", "xdg-desktop-portal", "xdg-desktop-portal"}},
    {"xdg-portal:gtk",  {"xdg-desktop-portal-gtk", "xdg-desktop-portal-gtk", nullptr,        nullptr,
                        "xdg-desktop-portal-gtk", "xdg-desktop-portal-gtk", "xdg-desktop-portal-gtk", "xdg-desktop-portal-gtk"}},
};

const std::map<std::string, Backend> &system_backends() {
    static const Strings freesm_runtime = {"ca-certificates", "fontconfig", "xdg-utils"};
    static const std::map<std::string, Backend> backends = {
        {"fedora", {{"dnf", "install"}, {
            {"freesm:runtime", freesm_runtime},
            {"ayatana-appindicator:gtk3", {"libayatana-appindicator-gtk3"}},
            {"ayatana-ido:gtk3", {"libayatana-ido-gtk3"}},
            {"egl:core", {"libglvnd-egl"}},
            {"gles:core", {"libglvnd-gles"}},
            {"xdg-user-dirs:core", {"xdg-user-dirs"}},
            {"ca-certificates:core", {"ca-certificates"}},
            {"atk:core", {"atk", "at-spi2-atk"}},
            {"liberation-fonts:core", {"liberation-fonts-all"}},
            {"wget:cli", {"wget2-wget"}},
            {"file:core", {"file"}},
            {"lsof:core", {"lsof"}},
            {"xz:cli", {"xz"}},
            {"zenity:core", {"zenity"}},
            {"sdl3:core", {"SDL3"}},
            {"sdl3:i686", {"SDL3.i686"}},
            {"glibc:i686", {"glibc.i686"}},
            {"libstdc++:i686", {"libstdc++.i686", "libgcc.i686"}},
            {"udev:i686", {"systemd-libs.i686"}},
            {"nss:i686", {"nss.i686"}},
            {"x11:i686", {"libX11.i686", "libXext.i686", "libXinerama.i686", "libxcb.i686"}},
            {"xtst:i686", {"libXtst.i686"}},
            {"drm:i686", {"libdrm.i686"}},
            {"opengl:i686", {"libglvnd-glx.i686"}},
            {"vulkan:i686", {"vulkan-loader.i686"}},
            {"mesa:drivers", {"mesa-dri-drivers", "mesa-vulkan-drivers"}},
            {"mesa:drivers-i686", {"mesa-dri-drivers.i686", "mesa-vulkan-drivers.i686"}},
            {"pulseaudio:i686", {"pulseaudio-libs.i686"}},
            {"pipewire:i686", {"pipewire-libs.i686"}},
            {"steam:devices", {"steam-devices"}},
            {"localsend:runtime", {}},
            {"qt5:desktop", {"python3-qt5"}}, {"qt6:desktop", {"python3-pyqt6"}},
            {"chess:core", {"python3-pip"}},
            {"freellmapi:runtime", {"gtk3", "nss", "at-spi2-core", "libXScrnSaver", "libnotify", "libXtst", "libuuid", "xdg-utils"}},
            {"qbittorrent:runtime", {"qt6-qtbase-gui", "qt6-qtsvg", "rb_libtorrent", "openssl-libs", "zlib-ng-compat"}},
            {"etcher:runtime", {"alsa-lib", "at-spi2-core", "cairo", "cups-libs", "dbus-libs", "gtk3",
                "libdrm", "libxkbcommon", "libX11", "libXcomposite", "libXdamage", "libXext", "libXfixes",
                "libXrandr", "libxcb", "mesa-libgbm", "nspr", "nss", "pango", "polkit", "systemd-libs",
                "util-linux", "xdg-utils"}}
        }}},
        {"debian", {{"apt-get", "install"}, {
            {"freesm:runtime", freesm_runtime},
            {"ayatana-appindicator:gtk3", {"libayatana-appindicator3-1"}},
            {"ayatana-ido:gtk3", {"libayatana-ido3-0.4-0"}},
            {"egl:core", {"libegl1"}},
            {"gles:core", {"libgles2"}},
            {"xdg-user-dirs:core", {"xdg-user-dirs"}},
            {"ca-certificates:core", {"ca-certificates"}},
            {"atk:core", {"libatk1.0-0t64", "libatk-bridge2.0-0t64"}},
            {"liberation-fonts:core", {"fonts-liberation"}},
            {"wget:cli", {"wget"}},
            {"localsend:runtime", {}},
            {"qt5:desktop", {"python3-pyqt5"}}, {"qt6:desktop", {"python3-pyqt6"}}, {"chess:core", {"python3-pip"}}
        }}},
        {"arch", {{"pacman", "-S", "--needed"}, {
            {"freesm:runtime", freesm_runtime},
            {"atk:core", {"at-spi2-core"}},
            {"qt5:desktop", {"python-pyqt5"}}, {"qt6:desktop", {"python-pyqt6"}}, {"chess:core", {"python-pip"}}
        }}},
        {"void", {{"xbps-install", "-S"}, {
            {"freesm:runtime", freesm_runtime},
            {"atk:core", {"atk", "at-spi2-atk"}},
            {"ayatana-appindicator:gtk3", {"libayatana-appindicator"}},
            {"ayatana-ido:gtk3", {"ayatana-ido"}},
            {"egl:core", {"libglvnd"}},
            {"gles:core", {"libglvnd"}},
            {"xdg-user-dirs:core", {"xdg-user-dirs"}},
            {"localsend:runtime", {"libstdc++", "libgcc", "xdg-utils"}},
            {"qt5:desktop", {"python3-pyqt5"}}, {"qt6:desktop", {"python3-pyqt6"}}, {"chess:core", {"python3-pip"}}
        }}},
        {"opensuse", {{"zypper", "install"}, {
            {"freesm:runtime", freesm_runtime},
            {"atk:core", {"libatk-1_0-0", "libatk-bridge-2_0-0"}},
            {"egl:core", {"libEGL1"}}, {"gles:core", {"libGLESv2-2"}},
            {"ca-certificates:core", {"ca-certificates"}}, {"xdg-user-dirs:core", {"xdg-user-dirs"}}
        }}},
        {"alpine", {{"apk", "add"}, {
            {"musl:core", {"musl"}},
            {"atk:core", {"libatk-1.0", "libatk-bridge-2.0"}},
            {"egl:core", {"libglvnd-egl"}}, {"gles:core", {"libglvnd-gles"}},
            {"ca-certificates:core", {"ca-certificates"}}, {"xdg-user-dirs:core", {"xdg-user-dirs"}}
        }}},
        {"solus", {{"eopkg", "install"}, {
            {"freesm:runtime", freesm_runtime},
            {"egl:core", {"libglvnd"}}, {"gles:core", {"libglvnd"}},
            {"ca-certificates:core", {"ca-certificates"}}, {"xdg-user-dirs:core", {"xdg-user-dirs"}}
        }}},
        {"altlinux", {{"apt-get", "install"}, {
            {"glibc:core", {"glibc-core"}},
            {"libstdc++:core", {"libstdc++6"}},
            {"libgcc:core", {"libgcc1"}},
            {"qt5:core", {"libqt5-core"}},
            {"qt5:widgets", {"libqt5-widgets"}},
            {"qt5:network", {"libqt5-network"}},
            {"qt5:svg", {"libqt5-svg"}},
            {"qt6:core", {"libqt6-core"}},
            {"qt6:gui", {"libqt6-gui"}},
            {"qt6:dbus", {"libqt6-dbus"}},
            {"qt6:widgets", {"libqt6-widgets"}},
            {"qt6:network", {"libqt6-network"}},
            {"qt6:svg", {"libqt6-svg"}},
            {"gtk2:core", {"libgtk+2"}},
            {"gtk3:core", {"libgtk+3"}},
            {"gtk4:core", {"libgtk4"}},
            {"glib:core", {"glib2", "libgio"}},
            {"gio:cli", {"glib2"}},
            {"curl:core", {"libcurl"}},
            {"sqlite:core", {"libsqlite3"}},
            {"zlib:core", {"zlib"}},
            {"zstd:core", {"libzstd"}},
            {"libpng:core", {"libpng16"}},
            {"freetype:core", {"libfreetype"}},
            {"fontconfig:core", {"libfontconfig"}},
            {"dbus:core", {"libdbus"}},
            {"alsa:core", {"libalsa"}},
            {"drm:core", {"libdrm"}},
            {"x11:core", {"libX11"}},
            {"xcb:core", {"libxcb"}},
            {"xcb:dri3", {"libxcb"}},
            {"cairo:core", {"libcairo"}},
            {"pango:core", {"libpango"}},
            {"pango:cairo", {"libpango"}},
            {"pango:ft2", {"libpango"}},
            {"xdg-utils:core", {"xdg-utils"}},
            {"ca-certificates:core", {"ca-certificates"}}
        }, true}},
        {"gentoo", {{"emerge", "--oneshot"}, {
            {"glibc:core", {"sys-libs/glibc"}},
            {"libstdc++:core", {"sys-devel/gcc"}},
            {"libgcc:core", {"sys-devel/gcc"}},
            {"libatomic:core", {"sys-devel/gcc"}},
            {"libxcrypt:compat", {"sys-libs/libxcrypt"}},
            {"qt6:core", {"dev-qt/qtbase:6"}},
            {"qt6:gui", {"dev-qt/qtbase:6[gui]"}},
            {"qt6:dbus", {"dev-qt/qtbase:6[dbus]"}},
            {"qt6:widgets", {"dev-qt/qtbase:6[gui,widgets]"}},
            {"qt6:network", {"dev-qt/qtbase:6[network]"}},
            {"qt6:svg", {"dev-qt/qtsvg:6"}},
            {"gtk3:core", {"x11-libs/gtk+:3"}},
            {"gtk4:core", {"gui-libs/gtk:4"}},
            {"gdk-pixbuf:core", {"x11-libs/gdk-pixbuf"}},
            {"glib:core", {"dev-libs/glib:2"}},
            {"gio:cli", {"dev-libs/glib:2"}},
            {"openssl:core", {"dev-libs/openssl"}},
            {"curl:core", {"net-misc/curl"}},
            {"sqlite:core", {"dev-db/sqlite:3"}},
            {"zlib:core", {"sys-libs/zlib"}},
            {"zstd:core", {"app-arch/zstd"}},
            {"libpng:core", {"media-libs/libpng"}},
            {"freetype:core", {"media-libs/freetype"}},
            {"fontconfig:core", {"media-libs/fontconfig"}},
            {"dbus:core", {"sys-apps/dbus"}},
            {"alsa:core", {"media-libs/alsa-lib"}},
            {"pulseaudio:core", {"media-libs/libpulse"}},
            {"pipewire:core", {"media-video/pipewire"}},
            {"vulkan:core", {"media-libs/vulkan-loader"}},
            {"opengl:core", {"media-libs/libglvnd"}},
            {"egl:core", {"media-libs/libglvnd"}},
            {"gles:core", {"media-libs/libglvnd"}},
            {"libnotify:core", {"x11-libs/libnotify"}},
            {"nss:core", {"dev-libs/nss"}},
            {"nspr:core", {"dev-libs/nspr"}},
            {"xdg-utils:core", {"x11-misc/xdg-utils"}},
            {"atspi:core", {"app-accessibility/at-spi2-core"}},
            {"drm:core", {"x11-libs/libdrm"}},
            {"xcb:core", {"x11-libs/libxcb"}},
            {"xcb:dri3", {"x11-libs/libxcb"}},
            {"x11:core", {"x11-libs/libX11"}},
            {"libsm:core", {"x11-libs/libSM"}},
            {"xcomposite:core", {"x11-libs/libXcomposite"}},
            {"xdamage:core", {"x11-libs/libXdamage"}},
            {"xext:core", {"x11-libs/libXext"}},
            {"xfixes:core", {"x11-libs/libXfixes"}},
            {"xrandr:core", {"x11-libs/libXrandr"}},
            {"xkbcommon:core", {"x11-libs/libxkbcommon"}},
            {"xtst:core", {"x11-libs/libXtst"}},
            {"cairo:core", {"x11-libs/cairo"}},
            {"cups:core", {"net-print/cups"}},
            {"expat:core", {"dev-libs/expat"}},
            {"pango:core", {"x11-libs/pango"}},
            {"pango:cairo", {"x11-libs/pango"}},
            {"pango:ft2", {"x11-libs/pango"}},
            {"libsecret:core", {"app-crypt/libsecret"}},
            {"uuid:core", {"sys-apps/util-linux"}},
            {"ca-certificates:core", {"app-misc/ca-certificates"}}
        }}},
        {"lfs", {}},
        {"nixos", {{"nix-build"}, {
            {"atk:core", {"at-spi2-core"}},
            {"egl:core", {"libglvnd"}}, {"gles:core", {"libglvnd"}},
            {"ca-certificates:core", {"cacert"}}, {"xdg-user-dirs:core", {"xdg-user-dirs"}}
        }}},
    };
    return backends;
}

} // namespace

Backend system_backend(std::string_view os_release) {
    const auto &backends = system_backends();
    static const std::map<std::string, std::string> aliases = {
        {"alt", "altlinux"},
        {"ubuntu", "debian"}, {"linuxmint", "debian"}, {"pop", "debian"},
        {"manjaro", "arch"}, {"endeavouros", "arch"}, {"cachyos", "arch"},
        {"opensuse-tumbleweed", "opensuse"}, {"opensuse-leap", "opensuse"}, {"opensuse-slowroll", "opensuse"}
    };
    std::ifstream os{fs::path(os_release)};
    if (!os && os_release == "/etc/os-release") os.open("/usr/lib/os-release");
    if (!os) {
        if (os_release == "/etc/os-release" && fs::is_regular_file("/etc/lfs-release")) return backends.at("lfs");
        throw std::runtime_error("не удалось прочитать os-release");
    }
    std::string id, similar, version, line;
    while (std::getline(os, line)) {
        const auto split = line.find('=');
        if (split == std::string::npos) continue;
        auto value = line.substr(split + 1);
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
            value = value.substr(1, value.size() - 2);
        if (line.substr(0, split) == "ID") id = value;
        if (line.substr(0, split) == "ID_LIKE") similar = value;
        if (line.substr(0, split) == "VERSION_ID") version = value;
    }
    if (id == "opensuse-microos" || id == "opensuse-aeon" || id == "opensuse-kalpa" ||
        id == "opensuse-leap-micro" || id == "leap-micro" || id == "aeon" || id == "kalpa")
        throw std::runtime_error("адаптер openSUSE требует систему с обычным zypper: " + id);
    std::istringstream names(id + ' ' + similar);
    std::string name;
    while (names >> name) {
        if (auto match = aliases.find(name); match != aliases.end()) name = match->second;
        const auto match = backends.find(name);
        if (match == backends.end()) continue;
        auto backend = match->second;
        if (backend.command.empty()) return backend;
        const auto column = std::ranges::find(families, name) - families.begin();
        const auto release = std::strtol(version.c_str(), nullptr, 10);
        const bool debian_before_t64 = (id == "debian" && release > 0 && release < 13) ||
            ((id == "ubuntu" || id == "pop") && release > 0 && release < 24) ||
            (id == "linuxmint" && release > 0 && release < 22);
        for (const auto &dependency : runtime_catalog) {
            if (column == families.size() || !dependency.packages[column]) continue;
            std::string package = dependency.packages[column];
            if (name == "fedora" && release > 0 && release < 45 && package == "openssl3-libs")
                package = "openssl-libs";
            if (name == "debian" && debian_before_t64 && package.ends_with("t64"))
                package.resize(package.size() - 3);
            backend.packages.emplace(dependency.name, Strings{package});
        }
        if (name == "debian" && debian_before_t64) {
            for (auto &package : backend.packages.at("atk:core"))
                package.resize(package.size() - 3);
        }
        for (const std::string qt : {"qt5", "qt6"}) {
            const auto widgets = backend.packages.find(qt + ":widgets");
            if (widgets == backend.packages.end()) continue;
            backend.packages.emplace(qt + ":lite", widgets->second);
            auto base = widgets->second;
            const auto append = [&](const char *part) {
                const auto component = backend.packages.find(qt + part);
                if (component == backend.packages.end()) return;
                for (const auto &package : component->second)
                    if (std::ranges::find(base, package) == base.end()) base.push_back(package);
            };
            append(":network");
            backend.packages.emplace(qt + ":base", base);
            append(":svg");
            backend.packages.emplace(qt + ":meta", std::move(base));
        }
#ifndef __GLIBC__
        if (name == "void" || name == "gentoo") {
            backend.packages.erase("glibc:core");
            backend.packages.erase("libxcrypt:compat");
            backend.packages.erase("localsend:runtime");
            backend.packages.emplace("musl:core", Strings{name == "gentoo" ? "sys-libs/musl" : "musl"});
        }
#endif
        if (auto runtime = backend.packages.find("localsend:runtime"); runtime != backend.packages.end()) {
            auto &packages = runtime->second;
            for (const auto *part : {"glibc:core", "gtk3:core", "ayatana-appindicator:gtk3", "ayatana-ido:gtk3",
                                     "egl:core", "gles:core", "xdg-user-dirs:core"}) {
                for (const auto &package : backend.packages.at(part))
                    if (std::ranges::find(packages, package) == packages.end()) packages.push_back(package);
            }
        }
        return backend;
    }
    throw std::runtime_error("неподдерживаемый дистрибутив: " + id);
}

std::map<std::string, std::string_view> dependency_detail::package_aliases() {
    std::map<std::string, std::string_view> candidates;
    const auto candidate = [&](std::string_view package, std::string_view target) {
        auto key = dependency_key(std::string(package));
        const auto [it, inserted] = candidates.try_emplace(std::move(key), target);
        if (!inserted && it->second != target) it->second = {};
    };
    for (const auto &entry : runtime_catalog)
        for (const auto *package : entry.packages)
            if (package) candidate(package, entry.name);

    for (const auto *family : {"altlinux", "gentoo"})
        for (const auto &[target, packages] : system_backends().at(family).packages)
            for (const auto &package : packages)
                candidate(package, target);
    return candidates;
}

std::map<std::string, std::string> dependency_catalog() {
    auto catalog = dependency_aliases();
    const auto add = [&](std::string_view name) {
        catalog.try_emplace(std::string(name), name);
        if (name.ends_with(":core")) catalog.try_emplace(std::string(name.substr(0, name.size() - 5)), name);
    };
    for (const auto &entry : runtime_catalog) add(entry.name);
    for (const auto &[family, backend] : system_backends()) {
        for (const auto &[name, packages] : backend.packages) add(name);
    }
    return catalog;
}
