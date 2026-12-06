{
  description = "Dynamic HEIF wallpaper plugin for Hyprland";

  # Use the Nixpkgs Hyprland package, not the upstream Hyprland overlay.
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/dd3cfcafd3168dacca0c76edcb40f60247041ade";

  outputs =
    { self, nixpkgs }:
    let
      eachSystem = nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ];
      pkgsFor = nixpkgs.legacyPackages;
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
