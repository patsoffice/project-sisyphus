# beads-rust: the `br`/`bd` issue tracker CLI, pinned to the version
# in use. Uses the upstream prebuilt release binaries (musl-static
# on Linux, so no dynamic loader fixups) instead of building from
# source: one hash per system, no Rust toolchain needed. The `bd`
# name is a shell alias upstream, not a second binary, so only
# `br` ships here.
{ pkgs }:

let
  inherit (pkgs.stdenv.hostPlatform) system;
  asset = {
    x86_64-linux = {
      platform = "linux_musl_amd64";
      hash = "sha256-KLifjyZUCkyeYkKzyfyTvN2J9OwLnJeSiVAoxT9b8r0=";
    };
    aarch64-linux = {
      platform = "linux_musl_arm64";
      hash = "sha256-e26lPRs7g1EVB04Yv2eUyq8zW75bT0X9uAkanPZ8Yzo=";
    };
    x86_64-darwin = {
      platform = "darwin_amd64";
      hash = "sha256-dzKlv6lU9Vm/CCKtoHHzJBa4pG4yrTOBnAfVlCspxG4=";
    };
    aarch64-darwin = {
      platform = "darwin_arm64";
      hash = "sha256-0BpO9mqlzUAVL8ZIG3je97bf79VtobJt0chLOGA95vY=";
    };
  }.${system}
    or (throw "beads-rust: unsupported system ${system}");
in
pkgs.stdenvNoCC.mkDerivation rec {
  pname = "beads-rust";
  version = "0.7.6";

  src = pkgs.fetchurl {
    url = "https://github.com/Dicklesworthstone/beads_rust/releases/download/v${version}/br-${version}-${asset.platform}.tar.gz";
    hash = asset.hash;
  };

  dontBuild = true;
  dontConfigure = true;
  # Flat tarball (br, README.md, LICENSE at top level), no
  # directory for unpackPhase to enter; installPhase extracts
  # the binary itself.
  dontUnpack = true;

  installPhase = ''
    runHook preInstall
    mkdir -p $out/bin
    tar -xzf $src -C $out/bin br
    runHook postInstall
  '';
}
