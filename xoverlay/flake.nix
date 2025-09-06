{
  description = "C++ X11 overlay application";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = nixpkgs.legacyPackages.${system};
      in
      {
        packages.default = pkgs.stdenv.mkDerivation {
          pname = "xoverlay";
          version = "0.1.0";

          src = ./.;

          nativeBuildInputs = with pkgs; [
            gcc
            pkg-config
          ];

          buildInputs = with pkgs; [
            xorg.libX11
            xorg.libXext
            xorg.libXfixes
            xorg.libXcomposite
          ];

          buildPhase = ''
            runHook preBuild
            g++ -o xoverlay main.cpp \
              $(pkg-config --cflags --libs x11 xext xfixes xcomposite) \
              -std=c++11
            runHook postBuild
          '';

          installPhase = ''
            runHook preInstall
            mkdir -p $out/bin
            cp xoverlay $out/bin/
            runHook postInstall
          '';

          meta = with pkgs.lib; {
            description = "X11 overlay application";
            license = licenses.gpl3Only;
            platforms = platforms.linux;
          };
        };

        devShells.default = pkgs.mkShell {
          buildInputs = with pkgs; [
            gcc
            gdb
            pkg-config
            xorg.libX11
            xorg.libXext
            xorg.libXfixes
            xorg.libXcomposite
          ];

          shellHook = ''
            echo "Development environment for C++ X11 overlay"
            echo "To build: g++ -o xoverlay main.cpp \$(pkg-config --cflags --libs x11 xext xfixes xcomposite) -std=c++11"
            echo "To run: ./xoverlay"
          '';
        };

        apps.default = {
          type = "app";
          program = "${self.packages.${system}.default}/bin/xoverlay";
        };
      });
}