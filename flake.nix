{
  description = "Play and create games on Roblox";

  # Stud, Rosemary and WPE WebKit ready-made, filled by .github/workflows/nix-cache.yml.
  nixConfig = {
    extra-substituters = [ "https://stud.cachix.org" ];
    extra-trusted-public-keys = [ "stud.cachix.org-1:fWwb+mbCTLo6pVPp+wzlU+HHe75O0Of8tRJvQvPKUug=" ];
  };

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    # Rosemary, built from source by its own flake: Stud's fork, branch stud.
    # On the same nixpkgs, so Stud and Rosemary share one glibc.
    rosemary = {
      url = "github:CatPieLeaf/rosemary-stud/stud";
      inputs.nixpkgs.follows = "nixpkgs";
    };
    # OpenFG's frame generation layer.
    openfg = {
      url = "github:sky-is-green/openfg";
      flake = false;
    };
  };

  outputs =
    { self, nixpkgs, rosemary, openfg }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      inherit (pkgs) lib;
      # Stud with one of Rosemary's packages beside it.
      mkStud = rosemaryPackage: (pkgs.stdenvAdapters.useMoldLinker pkgs.clangStdenv).mkDerivation rec {
        pname = "stud";
        version = "2.1.6";

        src = pkgs.fetchurl {
          url = "https://github.com/CatPieLeaf/Stud/archive/refs/tags/2.1.6.tar.gz";
          sha256 = "201b7f4f921d144d51ada880d37a483be41a5b0b44355314c0688ab05d3ad265";
        };

        miniz = pkgs.fetchFromGitHub {
          owner = "richgel999";
          repo = "miniz";
          rev = "3.1.2";
          hash = "sha256-/MAJWZXZ+pbelFduGE75rK/x9qEzxSFEj8RJWe3JUv0=";
        };

        nativeBuildInputs = with pkgs; [
          cmake
          ninja
          pkg-config
          qt6.wrapQtAppsHook
          qt6.qttools
          shaderc
          glslang
          python3
        ];

        buildInputs = with pkgs; [
          qt6.qtbase
          qt6.qtwayland
          qt6.qtsvg
          qt6.qtmultimedia
          openssl
          libsecret
          kdePackages.kwindowsystem
          kdePackages.layer-shell-qt
          wayland
          vulkan-headers
        ];

        cmakeFlags = [
          "-DSTUD_BUILD_ROSEMARY=OFF"
          "-DSTUD_BUILD_TESTS=OFF"
          "-DSTUD_VERSION=${version}"
          "-DFETCHCONTENT_FULLY_DISCONNECTED=ON"
          "-DFETCHCONTENT_SOURCE_DIR_MINIZ=${miniz}"
          "-DFETCHCONTENT_SOURCE_DIR_MIMALLOC=${pkgs.mimalloc.src}"
          "-DFETCHCONTENT_SOURCE_DIR_OPENFG=${openfg}"
        ];

        dontWrapQtApps = true;

        # Rosemary where Stud looks for it, beside its own binary. Its
        # package carries what it opens at runtime: SDL3, Vulkan, EGL,
        # FFmpeg and the rest.
        postInstall = ''
          mkdir -p $out/libexec/stud
          ln -s ${lib.getExe rosemaryPackage} $out/libexec/stud/rosemary
          # The name Discord knows Roblox by, where the locked Rosemary has it.
          if [ -e ${rosemaryPackage}/libexec/roblox.app ]; then
            ln -s ${rosemaryPackage}/libexec/roblox.app $out/libexec/stud/roblox.app
          fi
          install -Dm644 ${rosemary}/LICENSE $out/share/licenses/stud/rosemary/LICENSE-Rosemary.txt
          patchelf --add-rpath ${lib.makeLibraryPath [ pkgs.vulkan-loader ]} $out/bin/stud
        '';

        postFixup = ''
          wrapQtApp $out/bin/stud
        '';

        qtWrapperArgs = [
          "--prefix PATH : ${
            lib.makeBinPath (
              with pkgs;
              [
                wl-clipboard
                xdg-utils
              ]
            )
          }"
        ];

        meta = {
          description = "Play and create games on Roblox";
          homepage = "https://github.com/CatPieLeaf/Stud";
          license = lib.licenses.agpl3Plus;
          sourceProvenance = [ lib.sourceTypes.fromSource ];
          platforms = [ "x86_64-linux" ];
          mainProgram = "stud";
        };
      };
    in
    {
      packages.${system} = rec {
        stud = mkStud rosemary.packages.${system}.default;
        # With WPE WebKit, for Roblox's sign-in and web pages. nixpkgs has none yet: without the
        # cache above this compiles it, which takes an hour or more.
        stud-wpe = mkStud rosemary.packages.${system}.rosemary-wpe;
        default = stud;
      };

      # pkgs.stud and pkgs.stud-wpe, for a NixOS configuration that wants them in nixpkgs:
      # nixpkgs.overlays = [ inputs.stud.overlays.default ];
      overlays.default = final: prev: {
        inherit (self.packages.${final.stdenv.hostPlatform.system}) stud stud-wpe;
      };
    };
}
