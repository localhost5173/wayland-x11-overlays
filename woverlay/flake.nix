{
  description = "C++ Wayland overlay application";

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
          pname = "woverlay";
          version = "0.1.0";

          src = ./.;

          nativeBuildInputs = with pkgs; [
            gcc
            pkg-config
            wayland-scanner
          ];

          buildInputs = with pkgs; [
            wayland
            wayland-protocols
            wlr-protocols
            libGL
            mesa
            libxkbcommon
          ];

          # Generate protocol headers
          preBuild = ''
            # Generate XDG shell protocol headers
            wayland-scanner client-header \
              ${pkgs.wayland-protocols}/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml \
              xdg-shell-client-protocol.h

            wayland-scanner private-code \
              ${pkgs.wayland-protocols}/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml \
              xdg-shell-client-protocol.c

            # Generate layer shell protocol headers (wlr-protocols)
            wayland-scanner client-header \
              ${pkgs.wlr-protocols}/share/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml \
              wlr-layer-shell-unstable-v1-client-protocol.h

            wayland-scanner private-code \
              ${pkgs.wlr-protocols}/share/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml \
              wlr-layer-shell-unstable-v1-client-protocol.c

            # Fix C++ keyword conflicts by replacing 'namespace' with 'ns'
            sed -i 's/namespace/ns/g' wlr-layer-shell-unstable-v1-client-protocol.h
            sed -i 's/namespace/ns/g' wlr-layer-shell-unstable-v1-client-protocol.c

            # Compile protocol files as C to avoid visibility issues
            gcc -c xdg-shell-client-protocol.c -o xdg-shell-client-protocol.o \
              $(pkg-config --cflags wayland-client)
            gcc -c wlr-layer-shell-unstable-v1-client-protocol.c -o wlr-layer-shell-unstable-v1-client-protocol.o \
              $(pkg-config --cflags wayland-client)
          '';

          buildPhase = ''
            runHook preBuild
            
            # Build the main application linking with pre-compiled protocol objects
            g++ -o woverlay main.cpp \
              xdg-shell-client-protocol.o \
              wlr-layer-shell-unstable-v1-client-protocol.o \
              $(pkg-config --cflags --libs wayland-client wayland-egl egl gl) \
              -std=c++11
              
            runHook postBuild
          '';

          installPhase = ''
            runHook preInstall
            mkdir -p $out/bin
            cp woverlay $out/bin/
            runHook postInstall
          '';

          meta = with pkgs.lib; {
            description = "Wayland countdown timer overlay application";
            license = licenses.gpl3Only;
            platforms = platforms.linux;
            maintainers = [ ];
          };
        };

        devShells.default = pkgs.mkShell {
          buildInputs = with pkgs; [
            gcc
            pkg-config
            wayland-scanner
            wayland
            wayland-protocols
            wlr-protocols
            libGL
            mesa
            libxkbcommon
            
            # Development tools
            gdb
            valgrind
          ];

          shellHook = ''
              echo "To build: g++ -o woverlay main.cpp xdg-shell-client-protocol.o wlr-layer-shell-unstable-v1-client-protocol.o \$(pkg-config --cflags --libs wayland-client wayland-egl egl gl) -std=c++11"
              echo "To run: ./woverlay"
            
            # Generate protocol headers for development
            if [ ! -f xdg-shell-client-protocol.h ]; then
              echo "Generating protocol headers..."
              
              wayland-scanner client-header \
                ${pkgs.wayland-protocols}/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml \
                xdg-shell-client-protocol.h

              wayland-scanner private-code \
                ${pkgs.wayland-protocols}/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml \
                xdg-shell-client-protocol.c

              wayland-scanner client-header \
                ${pkgs.wlr-protocols}/share/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml \
                wlr-layer-shell-unstable-v1-client-protocol.h

              wayland-scanner private-code \
                ${pkgs.wlr-protocols}/share/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml \
                wlr-layer-shell-unstable-v1-client-protocol.c

              # Fix C++ keyword conflicts
              sed -i 's/namespace/ns/g' wlr-layer-shell-unstable-v1-client-protocol.h
              sed -i 's/namespace/ns/g' wlr-layer-shell-unstable-v1-client-protocol.c

              # Compile protocol files as C objects for easier linking
              gcc -c xdg-shell-client-protocol.c -o xdg-shell-client-protocol.o \
                $(pkg-config --cflags wayland-client)
              gcc -c wlr-layer-shell-unstable-v1-client-protocol.c -o wlr-layer-shell-unstable-v1-client-protocol.o \
                $(pkg-config --cflags wayland-client)
                
              echo "Protocol headers and objects generated!"
            fi
          '';
        };

        apps.default = {
          type = "app";
          program = "${self.packages.${system}.default}/bin/woverlay";
        };
      });
}