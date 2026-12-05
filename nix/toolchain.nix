# Sisyphus bare-metal m68k toolchain, built from upstream sources with
# the 68010 forced as the default CPU.
#
# Borrowed from project-skyhook's nix/toolchain.nix. nixpkgs only ships
# the m68k Linux cross (m68k-unknown-linux-gnu), whose single libgcc
# multilib is built for GCC's default m68k CPU (68020) and holds
# 68020-only instructions (a BSR.L in __umodsi3 traps the 68010).
# -m68010 fixes our own code but cannot fix that libgcc, so we build the
# toolchain ourselves: --with-arch=m68k omits the ColdFire libraries and
# --with-cpu=m68010 makes 68010 the default for everything, libgcc
# included. Versions and tarballs match the pinned nixpkgs (binutils
# 2.46, GCC 16.2.0).
{ pkgs }:

let
  target = "m68k-none-elf";

  # Shared build tools. Versions come from the flake's nixpkgs, so they
  # are binary-cached; only the two cross builds below compile locally.
  nativeTools = with pkgs; [
    bison
    flex
    texinfo
    perl
    m4
    which
  ];

  binutils = pkgs.stdenv.mkDerivation rec {
    pname = "m68k-none-elf-binutils";
    version = "2.46";

    src = pkgs.fetchurl {
      url = "mirror://gnu/binutils/binutils-with-gold-2.46.tar.bz2";
      hash = "sha256-uMmj15bcCw6OqTXcJMXI1vNF6xd62lrGpbESLHfWIVg=";
    };

    nativeBuildInputs = nativeTools;

    configureFlags = [
      "--target=${target}"
      "--with-cpu=m68010"
      "--disable-nls"
      "--disable-werror"
      "--disable-gdb"
      "--disable-sim"
      "--without-zlib"
    ];

    enableParallelBuilding = true;
    dontStrip = true;
  };

  gcc = pkgs.stdenv.mkDerivation rec {
    pname = "m68k-none-elf-gcc";
    version = "16.2.0";

    src = pkgs.fetchurl {
      url = "mirror://gcc/releases/gcc-16.2.0/gcc-16.2.0.tar.xz";
      hash = "sha256-5nOOKVl/czJwcxqpBgDzf/3ARQed/CfsfoGSzIEIXD4=";
    };

    nativeBuildInputs = nativeTools ++ [
      binutils
      pkgs.gmp.dev
      pkgs.mpfr.dev
      pkgs.libmpc
    ];

    # Clang promotes its stricter -Wformat-security to an error inside
    # gcc/, which --disable-werror alone does not suppress. Demote it.
    NIX_CFLAGS_COMPILE = "-Wno-error=format-security";

    # Out-of-tree build, like nixpkgs: building in-source forces
    # host-prefixed subdirectories (GCC_TOPLEV_SUBDIRS keys off
    # srcdir=. plus the in-tree gcc/ directory), and libgcc's relative
    # gcc_objdir (../../gcc) only resolves with the bare layout.
    preConfigure = ''
      mkdir ../build
      cd ../build
      configureScript=../$sourceRoot/configure
    '';

    configureFlags = [
      "--target=${target}"
      # 68010-first: no ColdFire libraries, 68010 the default CPU.
      "--with-arch=m68k"
      "--with-cpu=m68010"
      "--enable-languages=c"
      # No libc, no threads, no runtime beyond libgcc.
      "--without-headers"
      "--with-newlib"
      "--disable-nls"
      "--disable-shared"
      "--disable-threads"
      "--disable-libssp"
      "--disable-libgomp"
      "--disable-libquadmath"
      "--disable-libitm"
      "--disable-libvtv"
      "--disable-libsanitizer"
      "--disable-lto"
      "--disable-graphite"
      "--disable-bootstrap"
      "--disable-multilib"
      # The gcc/ subdirectory builds with -Werror by default, which trips
      # on clang's stricter format-security warning (nixpkgs does this too).
      "--disable-werror"
      "--without-zlib"
      # Bake in our assembler and linker so the driver never picks
      # host tools, whatever is on PATH.
      "--with-as=${binutils}/bin/${target}-as"
      "--with-ld=${binutils}/bin/${target}-ld"
    ];

    enableParallelBuilding = true;
    dontStrip = true;

    # No bare `make`: without a target libc only the compiler itself
    # and its runtime belong in the output (this mirrors nixpkgs' own
    # no-libc cross builds).
    makeFlags = [
      "all-gcc"
      "all-target-libgcc"
    ];
    installPhase = ''
      runHook preInstall
      make install-gcc install-target-libgcc
      runHook postInstall
    '';
  };
in
{
  inherit binutils gcc;
}
