#!/usr/bin/env bash
# pre-commit hook "qmllint": builds the all_qmllint target of this host's dev build; findings fail the hook.
# A script file, not "bash -c", for the reason in scripts/checks/cppcheck-changed.sh (P170, 2026-12-14).
set -euo pipefail

case "$(uname -s)" in
MINGW* | MSYS* | CYGWIN*)
  pwsh -NoProfile -File scripts/lazy_scripts/build-windows.ps1 -Preset dev -Target all_qmllint
  ;;
*)
  builddir="$(bash scripts/dev-build-dir.sh)" || exit 1
  cmake --build "${builddir}" --target all_qmllint
  ;;
esac
