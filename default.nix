{ pkgs ? import <nixpkgs> {} }:

pkgs.stdenv.mkDerivation {
  pname = "bnd";
  version = "0.1";

  src = pkgs.lib.fileset.toSource {
    root = ./.;
    fileset = pkgs.lib.fileset.unions [ ./src ./Makefile ];
  };

  nativeBuildInputs = with pkgs; [ pkg-config makeWrapper ];
  buildInputs = with pkgs; [ json-glib libarchive ];

  installPhase = ''
    runHook preInstall
    make install-cli PREFIX="$out"
    wrapProgram "$out/bin/bnd" \
      --prefix PATH : "${pkgs.lib.makeBinPath (with pkgs; [ gnutar gzip xz zstd ])}"
    runHook postInstall
  '';
}
