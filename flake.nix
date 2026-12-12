{
  description = "BND — a prototype Linux application package format";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
    flake-parts.url = "github:hercules-ci/flake-parts";
  };

  outputs =
    inputs@{ flake-parts, ... }:
    flake-parts.lib.mkFlake { inherit inputs; } {
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];

      perSystem =
        { pkgs, ... }:
        {
          packages.default = import ./default.nix { inherit pkgs; };

          devShells.default = pkgs.mkShell {
            packages = with pkgs; [
              gnumake
              pkg-config
              json-glib
              libarchive
              python3
            ];
          };

          formatter = pkgs.nixfmt-rfc-style;
        };

      flake.overlays.default = import ./plugins.nix;
    };
}
