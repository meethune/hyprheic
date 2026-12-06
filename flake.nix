{
  description = "Dynamic HEIF wallpaper plugin for Hyprland";

  inputs = {
    hyprland.url = "github:hyprwm/Hyprland/11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947"; # v0.57.2
    nixpkgs.follows = "hyprland/nixpkgs";
    systems.follows = "hyprland/systems";
  };

  outputs =
    { self, hyprland, nixpkgs, systems }:
    let
      eachSystem = nixpkgs.lib.genAttrs (import systems);
      pkgsFor = eachSystem (
        system:
        import nixpkgs {
          localSystem.system = system;
          overlays = [ hyprland.overlays.hyprland-packages ];
        }
      );
    in
    {
      packages = eachSystem (
        system:
        let
          pkgs = pkgsFor.${system};
          plugin = pkgs.hyprlandPlugins.mkHyprlandPlugin {
            pluginName = "hyprheic";
            version = "0.1.0";
            src = pkgs.lib.fileset.toSource {
              root = ./.;
              fileset = pkgs.lib.fileset.unions [
                ./CMakeLists.txt
                ./LICENSE
                ./src
                ./tests
              ];
            };
            nativeBuildInputs = [ pkgs.cmake ];
            buildInputs = [ pkgs.libheif ];
            doCheck = true;
            checkPhase = ''
              runHook preCheck
              ctest --output-on-failure --no-tests=error
              runHook postCheck
            '';
            postInstall = ''
              test -f "$out/lib/libhyprheic.so"
            '';
            meta = {
              description = "Dynamic HEIF wallpaper plugin for Hyprland";
              license = pkgs.lib.licenses.bsd3;
            };
          };
        in
        {
          default = plugin;
          hyprheic = plugin;
        }
      );

      checks = eachSystem (system: { inherit (self.packages.${system}) hyprheic; });

      devShells = eachSystem (
        system:
        let
          pkgs = pkgsFor.${system};
        in
        {
          default = (pkgs.mkShell.override { inherit (pkgs.hyprland) stdenv; }) {
            inputsFrom = [ self.packages.${system}.hyprheic ];
          };
        }
      );
    };
}
