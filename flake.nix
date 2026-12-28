# Sisyphus — Atari System 1 (68010, bare metal).
# Copyright (C) 2026.
# SPDX-License-Identifier: GPL-2.0-or-later
{
  description = "Sisyphus — hermetic m68010 bare-metal cross toolchain";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-linux"
        "aarch64-darwin"
        "x86_64-darwin"
      ];

      # Bare-metal toolchain, built from upstream sources (see
      # nix/toolchain.nix). Borrowed from project-skyhook: nixpkgs only
      # ships the m68k Linux cross (m68k-unknown-linux-gnu), whose single
      # libgcc multilib targets GCC's default m68k CPU (68020) and holds
      # 68020-only instructions. Ours configures --with-arch=m68k
      # --with-cpu=m68010, so 68010 is the default for everything,
      # libgcc included.
      toolchainFor = system:
        import ./nix/toolchain.nix {
          pkgs = import nixpkgs { inherit system; };
        };

      beadsFor = system:
        import ./nix/beads.nix {
          pkgs = import nixpkgs { inherit system; };
        };

      forEachSystem = f:
        nixpkgs.lib.genAttrs systems (system: f system);

    in
    {
      devShells = forEachSystem (system:
        let
          pkgs = import nixpkgs { inherit system; };
          toolchain = toolchainFor system;
          isLinux = pkgs.stdenv.hostPlatform.isLinux;
          # What the level editor's window needs AT RUN TIME.
          #
          # winit OPENS THESE BY NAME RATHER THAN LINKING THEM, so a
          # missing one is not a build failure: the editor compiles,
          # starts, and dies on `WaylandError(Connection(NoWaylandLib))`
          # with the session advertising a compositor it cannot reach.
          # Nothing here is a dependency of the cartridge build; the
          # whole list exists so `cargo run -p level-editor-gui` works
          # from this shell.
          #
          # Both display protocols, because which one is used is the
          # session's choice and not ours: Wayland where the session
          # offers it, and the X libraries for an X session or XWayland.
          guiLibs = pkgs.lib.optionals isLinux [
            pkgs.wayland
            pkgs.libxkbcommon
            pkgs.libGL
            pkgs.libx11
            pkgs.libxcursor
            pkgs.libxrandr
            pkgs.libxi
          ];
        in
        {
          default = pkgs.mkShell {
            packages = [
              toolchain.gcc
              toolchain.binutils
              pkgs.gnumake
              # Rust toolchain. Two consumers now: running Phosphor
              # harnesses (flat-poke boot checks) from this shell, and
              # building level-editor/, the standalone level tool,
              # which has its own cargo workspace at the top level.
              #
              # rustfmt and clippy are SEPARATE PACKAGES and both are
              # required, because `make check-editor` runs
              # `cargo fmt --check` and `cargo clippy -D warnings` as
              # part of the gate. Without them here the gate passes
              # only on a machine whose ambient profile happens to
              # carry them, which is how it first passed for us: cargo
              # and rustc came from the store while fmt and clippy came
              # from /etc/profiles. They track the same nixpkgs pin as
              # rustc, which is what keeps clippy's driver compatible.
              pkgs.cargo
              pkgs.rustc
              pkgs.rustfmt
              pkgs.clippy
              (pkgs.python3.withPackages (ps: [ ps.pillow ]))
              # Node for running marble-love's differential parity
              # harness as a third-signal oracle (its engines need
              # node >= 22). npm installs its deps into the ignored
              # node_modules/ dir inside the submodule; nothing TS
              # ships in this repo.
              pkgs.nodejs
              # Disassembler/decompiler for the 68010 analysis work.
              # ROM dumps analyzed with it stay out of the repo (see
              # README.md); only our own clean-room sources get committed.
              # Emulation lives next door in phosphor-emulator (its own
              # repo and flake), so no emulator packages belong here.
              pkgs.ghidra
              # Host GDB for debugging the host-side test
              # binaries (make check). The m68k target itself
              # is debugged through Phosphor, not here.
              pkgs.gdb
              # Python lint and format gate (make lint-python)
              # over the owned scripts and cross-models.
              pkgs.ruff
              # Issue tracker CLI (`br`/`bd`), pinned in
              # nix/beads.nix instead of inherited from the
              # workstation environment.
              (beadsFor system)
              # Git for the audit tripwire (`make audit` shells
              # out to `git ls-files`).
              pkgs.git
              # phosphor-script stays external on purpose: it is
              # built from the sibling phosphor-emulator checkout
              # (a private repo, so neither nixpkgs nor a portable
              # flake input can carry it).
              # Static analysis for `make lint-c`: cppcheck and
              # clang-tidy, both host-only (this nixpkgs clang has
              # no M68k LLVM backend, so clang-tidy cannot be
              # pointed at the real cross target; it is a secondary
              # signal alongside `make analyze`'s cross -fanalyzer
              # pass, not a replacement for it).
              pkgs.cppcheck
              pkgs.clang-tools
            ] ++ guiLibs;

            # The same list again, because being in the shell's packages
            # puts a library's headers where a build can find them and
            # says nothing about where a running program looks. winit
            # resolves these through the loader at run time.
            LD_LIBRARY_PATH = pkgs.lib.makeLibraryPath guiLibs;

            # -m68010 stays explicit on every invocation even though the
            # toolchain defaults to it: belt and braces, and it documents
            # the one CPU this game runs on.
            M68K_CC = "m68k-none-elf-gcc";
            M68K_CFLAGS = "-m68010 -ffreestanding -nostdlib -nostartfiles";

            shellHook = ''
              echo "Sisyphus m68010 toolchain"
              m68k-none-elf-gcc --version | head -n 1 || true
              echo "Target: m68k-none-elf (bare-metal, no libc)"
              echo "Default CPU: 68010 (--with-cpu=m68010 at build time)"
            '';
          };
        });

      packages = forEachSystem (system:
        let
          toolchain = toolchainFor system;
          beads = beadsFor system;
        in
        {
          default = toolchain.gcc;
          gcc = toolchain.gcc;
          binutils = toolchain.binutils;
          beads-rust = beads;
        });
    };
}
