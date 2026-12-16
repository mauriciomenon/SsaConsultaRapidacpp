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
# The Windows clone seen from WSL (P170, 2026-12-14): a Windows PATH that lists the WSL bash.exe before Git's bash
# sends pre-commit hooks here. Each host builds and checks only its own clone (AGENTS.md, host isolation).
# WSL_DISTRO_NAME, not the kernel name: a Docker container on the WSL2 kernel shares "microsoft" in uname -r.
if [[ "${host}" == linux && -n "${WSL_DISTRO_NAME:-}" && "${root}" == /mnt/* ]]; then
  printf '%s\n' "this is a Windows clone seen from WSL (${root}): run pre-commit from Git Bash," \
    'or in PowerShell put C:\Program Files\Git\bin first in PATH' >&2
  exit 1
fi
# build/w/amd64/msvc/msvc22/dev (scripts/build-windows.ps1, short names since 2026-11-12) or
# build/<Host>/native/dev (CMakePresets.json).
# "|| true": with no build/ folder find fails, and pipefail + set -e ended the script with no message (P170,
# 2026-12-14); the empty test below reports it, next to the error find prints (missing or unreadable build/).
database="$(find "${root}/build" -type f -ipath "${root}/build/${host}/*/dev/compile_commands.json" | head -n 1)" || true
if [[ -z "${database}" ]]; then
  echo "no configured dev build for ${host} under build/; run the build script of this host" >&2
  exit 1
fi
# Relative to the repository root: native tools on Windows do not read /c/... paths.
relative="${database#"${root}"/}"
dirname "${relative}"
