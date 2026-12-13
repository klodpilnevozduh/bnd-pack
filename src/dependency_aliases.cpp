#include "dependencies.hpp"

#include <glib.h>

#include <algorithm>
#include <initializer_list>
#include <utility>

std::string dependency_key(std::string key) {
    std::ranges::transform(key, key.begin(), [](char c) { return g_ascii_tolower(c); });
    return key;
}

const std::map<std::string, std::string> &dependency_aliases() {
    static const auto aliases = [] {
        std::map<std::string, std::string> result;
        const auto add = [&](std::string_view alias, std::string_view target) {
            auto key = dependency_key(std::string(alias));
            if (key + ":core" != target) result.insert_or_assign(std::move(key), target);
        };
        const auto group = [&](std::string_view target, std::initializer_list<std::string_view> names) {
            for (const auto name : names) add(name, target);
        };
        for (const auto &[alias, target] : dependency_detail::package_aliases()) {
            if (!target.empty() && alias != "util-linux" && alias != "mesalib") add(alias, target);
        }

        group("glibc:core", {"libc6:core", "libc.so.6", "gnu-libc", "libm.so.6", "libdl.so.2",
                            "libpthread.so.0", "librt.so.1", "libresolv.so.2", "ld-linux.so.2",
                            "ld-linux-x86-64.so.2", "ld-linux-aarch64.so.1", "ld-linux-armhf.so.3",
                            "ld-linux-riscv64-lp64d.so.1"});
        group("musl:core", {"musl-libc", "libc.musl-x86_64.so.1", "libc.musl-aarch64.so.1",
                           "ld-musl-x86_64.so.1", "ld-musl-aarch64.so.1"});
        group("libstdc++:core", {"libstdc++.so.6", "gcc-libs"});
        group("libgcc:core", {"libgcc_s.so.1"});
        group("libatomic:core", {"libatomic.so.1"});
        group("libxcrypt:compat", {"libcrypt.so.1"});
        group("qt5:base", {"qt5-base", "qt5.qtbase"});
        group("qt6:base", {"qt6-base", "qt6.qtbase"});
        group("qt5:core", {"libqt5core5", "libQt5Core.so.5"});
        group("qt6:core", {"libqt6core6", "libQt6Core.so.6"});
        group("qt5:widgets", {"libqt5widgets5", "libQt5Widgets.so.5"});
        group("qt6:gui", {"libQt6Gui.so.6"});
        group("qt6:dbus", {"libQt6DBus.so.6"});
        group("qt6:widgets", {"libQt6Widgets.so.6", "qt6-qtbase-gui", "qt6-qtbase-x11"});
        group("qt5:network", {"qt5-qtbase", "libqt5network5", "libQt5Network.so.5"});
        group("qt6:network", {"qt6-qtbase", "libQt6Network.so.6"});
        group("qt5:svg", {"libQt5Svg.so.5"});
        group("qt6:svg", {"libQt6Svg.so.6"});
        group("qt5:desktop", {"pyqt5", "python3-qt5", "python3-pyqt5", "python-pyqt5"});
        group("qt6:desktop", {"pyqt6", "python3-qt6", "python3-pyqt6", "python-pyqt6"});
        group("gtk2:core", {"gtk-2", "gtk+2", "libgtk2.0-0", "libgtk-x11-2.0.so.0", "libgdk-x11-2.0.so.0"});
        group("gtk3:core", {"gtk-3", "gtk+3", "libgtk-3", "libgtk-3.so.0", "libgdk-3.so.0"});
        group("gtk4:core", {"gtk-4", "libgtk-4.so.1"});
        group("gdk-pixbuf:core", {"libgdk-pixbuf2.0-0", "libgdk_pixbuf-2.0.so.0"});
        group("glib:core", {"glib2", "libglib2.0-0", "libglib-2.0.so.0", "libgobject-2.0.so.0", "libgio-2.0.so.0"});
        group("gio:cli", {"gio"});
        group("openssl:core", {"openssl-libs", "libcrypto3", "libcrypto.so.3", "libssl.so.3"});
        group("curl:core", {"libcurl.so.4"});
        group("sqlite:core", {"libsqlite3.so.0"});
        group("zlib:core", {"libz", "libz.so.1"});
        group("zstd:core", {"libzstd.so.1"});
        group("libpng:core", {"libpng16", "libpng16.so.16"});
        group("freetype:core", {"libfreetype", "libfreetype.so.6"});
        group("fontconfig:core", {"libfontconfig1", "libfontconfig.so.1"});
        group("dbus:core", {"libdbus-1.so.3"});
        group("alsa:core", {"libasound.so.2"});
        group("pulseaudio:core", {"libpulse.so.0"});
        group("pipewire:core", {"libpipewire-0.3-0", "libpipewire-0.3.so.0"});
        group("vulkan:core", {"libvulkan.so.1"});
        group("opengl:core", {"gl", "libGL.so.1", "libGLX.so.0"});
        group("libnotify:core", {"libnotify.so.4"});
        group("nss:core", {"libnss3.so", "libnssutil3.so", "libsmime3.so", "libssl3.so"});
        group("atspi:core", {"libatspi2.0-0", "libatspi.so.0"});
        group("drm:core", {"libdrm.so.2"});
        group("gbm:core", {"libgbm.so.1"});
        group("xcb:core", {"libxcb", "libxcb.so.1"});
        group("xcb:dri3", {"libxcb-dri3.so.0"});
        group("x11:core", {"libX11.so.6"});
        group("libsm:core", {"libSM.so.6"});
        group("xcomposite:core", {"libXcomposite.so.1"});
        group("xdamage:core", {"libXdamage.so.1"});
        group("xext:core", {"libXext.so.6"});
        group("xfixes:core", {"libXfixes.so.3"});
        group("xrandr:core", {"libXrandr.so.2"});
        group("xkbcommon:core", {"libxkbcommon.so.0"});
        group("atk:core", {"libatk-1.0.so.0", "libatk-bridge-2.0.so.0", "at-spi2-atk",
                           "libatk1.0-0", "libatk1.0-0t64", "libatk-bridge2.0-0", "libatk-bridge2.0-0t64",
                           "libatk-1_0-0", "libatk-bridge-2_0-0", "libatk-1.0", "libatk-bridge-2.0"});
        group("cairo:core", {"libcairo.so.2"});
        group("cups:core", {"libcups.so.2", "libcups2"});
        group("expat:core", {"libexpat.so.1"});
        group("nspr:core", {"libnspr4.so", "libplc4.so", "libplds4.so"});
        group("pango:core", {"libpango-1.0.so.0", "libpango-1_0-0"});
        group("pango:cairo", {"libpangocairo-1.0.so.0"});
        group("pango:ft2", {"libpangoft2-1.0.so.0"});
        group("udev:core", {"libudev.so.1"});
        group("liberation-fonts:core", {"liberation-fonts-all", "fonts-liberation"});
        group("wget:cli", {"wget", "wget2-wget"});
        group("libsecret:core", {"libsecret-1.so.0"});
        group("xtst:core", {"libXtst.so.6"});
        group("uuid:core", {"libuuid.so.1"});
        group("egl:core", {"libegl1", "libEGL.so.1", "libglvnd-egl"});
        group("gles:core", {"libgles2", "libGLESv2-2", "libGLESv2.so.2", "libglvnd-gles"});
        group("ca-certificates:core", {"cacert"});
        group("ayatana-appindicator:gtk3", {"libayatana-appindicator", "libayatana-appindicator3-1",
                                           "libayatana-appindicator-gtk3", "libayatana-appindicator3.so.1"});
        group("ayatana-ido:gtk3", {"ayatana-ido", "libayatana-ido-gtk3", "libayatana-ido3-0.4-0",
                                  "libayatana-ido3-0.4.so.0"});
        group("xz:cli", {"xz", "xz-utils"});
        group("sdl3:core", {"libsdl3-0", "libSDL3.so.0"});
        group("sdl3:i686", {"sdl3.i686", "libsdl3-0:i386"});
        group("glibc:i686", {"glibc.i686", "libc6:i386"});
        group("libstdc++:i686", {"libstdc++.i686", "libstdc++6:i386", "libgcc.i686", "libgcc-s1:i386"});
        group("udev:i686", {"systemd-libs.i686", "libudev1:i386"});
        group("nss:i686", {"nss.i686", "libnss3:i386"});
        group("x11:i686", {"libX11.i686", "libXext.i686", "libXinerama.i686", "libxcb.i686",
                            "libx11-6:i386", "libxext6:i386", "libxinerama1:i386", "libxcb1:i386"});
        group("xtst:i686", {"libXtst.i686", "libxtst6:i386"});
        group("drm:i686", {"libdrm.i686", "libdrm2:i386"});
        group("opengl:i686", {"libglvnd-glx.i686", "libgl1:i386"});
        group("vulkan:i686", {"vulkan-loader.i686", "libvulkan1:i386"});
        group("pulseaudio:i686", {"pulseaudio-libs.i686", "libpulse0:i386"});
        group("pipewire:i686", {"pipewire-libs.i686", "libpipewire-0.3-0:i386", "libpipewire-0.3-0t64:i386"});
        group("steam:devices", {"steam-devices"});
        return result;
    }();
    return aliases;
}

std::string canonical_dependency(const std::string &name) {
    auto key = dependency_key(name);
    const auto &aliases = dependency_aliases();
    if (const auto match = aliases.find(key); match != aliases.end()) return match->second;
    if (key.find(':') == std::string::npos) return key + ":core";
    return key;
}
