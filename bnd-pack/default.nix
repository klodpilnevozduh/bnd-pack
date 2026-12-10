{ pkgs ? import <nixpkgs> {} }:

pkgs.stdenv.mkDerivation {
  pname = "bnd";
  version = "0.1";

  src = pkgs.lib.fileset.toSource {
    root = ./.;
    fileset = pkgs.lib.fileset.unions [ ./src ./Makefile ./tools/bnd-convert ];
  };

  nativeBuildInputs = with pkgs; [ pkg-config makeWrapper ];
  buildInputs = with pkgs; [ json-glib libarchive python3 ];

  installPhase = ''
    runHook preInstall
    make install-cli install-converter PREFIX="$out"
    patchShebangs --host "$out/bin/bnd-convert"
    wrapProgram "$out/bin/bnd" \
      --prefix PATH : "${pkgs.lib.makeBinPath (with pkgs; [ gnutar gzip xz zstd ])}"
    wrapProgram "$out/bin/bnd-convert" \
      --prefix PATH : "$out/bin:${pkgs.lib.makeBinPath (with pkgs; [ binutils zstd ])}"
    runHook postInstall
  '';
}
