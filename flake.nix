{
  description = "Dynamic HEIF wallpaper plugin for Hyprland";

  # Use the Nixpkgs Hyprland package, not the upstream Hyprland overlay.
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/dd3cfcafd3168dacca0c76edcb40f60247041ade";

  outputs =
    { self, nixpkgs }:
    let
      eachSystem = nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ];
      h24Overlay = final: prev: {
        # Keep this override private to hyprheic so Hyprland retains its original SDK.
        hyprheicLibplist =
          if prev.lib.versionAtLeast prev.libplist.version "2.8.1" then
            prev.libplist
          else
            prev.libplist.overrideAttrs {
              version = "2.8.1";
              src = final.fetchFromGitHub {
                owner = "libimobiledevice";
                repo = "libplist";
                rev = "2.8.1";
                hash = "sha256-ZKFN8FVUNj3SiYY3lpFMYYBJ2Ji6hCxye69ROJO/pK0=";
              };
              preAutoreconf = "export RELEASE_VERSION=2.8.1";
            };
      };
      pkgsFor = eachSystem (system: import nixpkgs { inherit system; overlays = [ h24Overlay ]; });
    in
    {
      packages = eachSystem (
        system:
        let
          pkgs = pkgsFor.${system};
          plugin = pkgs.hyprlandPlugins.mkHyprlandPlugin {
            pluginName = "hyprheic";
            version = "0.1.0";
            outputs = [ "out" "tools" ];
            src = pkgs.lib.fileset.toSource {
              root = ./.;
              fileset = pkgs.lib.fileset.unions [
                ./CMakeLists.txt
                ./LICENSE
                ./src
                ./tests
              ];
            };
            nativeBuildInputs = [ pkgs.cmake pkgs.pkg-config pkgs.wrapGAppsHook4 ];
            nativeCheckInputs = [ pkgs.dbus ];
            buildInputs = [ pkgs.libheif pkgs.glib pkgs.gtk4 pkgs.json-glib pkgs.libxml2 pkgs.hyprheicLibplist ];
            cmakeFlags = [ "-DHYPRHEIC_BUILD_SELECTOR=ON" ];
            dontWrapGApps = true;
            doCheck = true;
            checkPhase = ''
              runHook preCheck
              ctest --output-on-failure --no-tests=error
              runHook postCheck
            '';
            postInstall = ''
              test -f "$out/lib/libhyprheic.so"
              mkdir -p "$tools/bin"
              mv "$out/bin/heic-inspect" "$out/bin/hyprheic-select" "$tools/bin/"
              rmdir "$out/bin"
            '';
            preFixup = ''
              wrapGApp "$tools/bin/hyprheic-select" \
                --suffix PATH : ${pkgs.lib.makeBinPath [ pkgs.hyprland ]}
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
          hyprheic-tools = plugin.tools;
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
