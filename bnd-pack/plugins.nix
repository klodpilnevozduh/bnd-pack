final: prev:
let
  bnd = import ./default.nix { pkgs = final; };
in
{
  gnome-software = prev.gnome-software.overrideAttrs (old: {
    postInstall = (old.postInstall or "") + ''
      bndPluginSource="$TMPDIR/bnd-gnome-software"
      mkdir -p "$bndPluginSource"
      cp ${./gnome-software/Makefile} "$bndPluginSource/Makefile"
      cp ${./gnome-software/gs-plugin-bnd.c} "$bndPluginSource/gs-plugin-bnd.c"
      PKG_CONFIG_PATH="$out/lib/pkgconfig''${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}" \
        make -C "$bndPluginSource" BND_COMMAND=${bnd}/bin/bnd install
    '';
  });

  plasma6Packages = prev.plasma6Packages.overrideScope (_: kdePrev: {
    discover = kdePrev.discover.overrideAttrs (old: {
      postPatch = (old.postPatch or "") + ''
        sh ${./kde-discover}/prepare.sh "$PWD"
      '';
      cmakeFlags = (old.cmakeFlags or [ ]) ++ [
        (final.lib.cmakeFeature "BND_COMMAND" "${bnd}/bin/bnd")
      ];
    });
  });
}
