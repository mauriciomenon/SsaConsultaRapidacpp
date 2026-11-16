#!/usr/bin/env bash
# Prints the configured "dev" build directory of THIS host.
# A tree another host left under build/ (for example build/dev made from WSL, whose
# compile_commands.json names /mnt/c paths) is never used: each host only reads its own.
set -euo pipefail

case "$(uname -s)" in
MINGW* | MSYS* | CYGWIN*) host=w ;;
Darwin) host=darwin ;;
Linux) host=linux ;;
*)
  echo "unsupported host: $(uname -s)" >&2
  exit 1
  ;;
esac

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# build/w/amd64/msvc/msvc22/dev (scripts/build-windows.ps1, short names since 2026-11-12) or
# build/<Host>/native/dev (CMakePresets.json).
database="$(find "${root}/build" -type f -ipath "${root}/build/${host}/*/dev/compile_commands.json" 2>/dev/null | head -n 1)"
if [[ -z "${database}" ]]; then
  echo "no configured dev build for ${host} under build/; run the build script of this host" >&2
  exit 1
fi
# Relative to the repository root: native tools on Windows do not read /c/... paths.
relative="${database#"${root}"/}"
dirname "${relative}"
