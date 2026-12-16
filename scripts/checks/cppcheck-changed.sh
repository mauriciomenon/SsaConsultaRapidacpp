#!/usr/bin/env bash
# pre-commit hook "cppcheck": analyzes the changed production C/C++ files (the arguments) through the
# compile_commands.json of this host's dev build; a header is analyzed through its .cpp, or through the first .cpp that
# includes it. Fails when the build is missing.
# A script file, not "bash -c": on Windows a PATH that lists the WSL bash.exe before Git's bash dropped the arguments
# and the exit code of the "bash -c" script, and the hook passed without checking anything (P170, 2026-12-14).
set -euo pipefail

builddir="$(bash scripts/dev-build-dir.sh)" || exit 1

# 2026-12-15: a file this host does not build (tools/ssa_import_memory_probe.cpp is built only off Windows) is not in
# the compile database, and cppcheck stopped the commit with "could not find any files matching the filter". Such a
# file is skipped with a note, like a header no .cpp includes. Separators may be / or \\ (Windows JSON).
# 22h40 (review of agy, omp and pi): the path must start after a separator, and a header goes through a .cpp that is
# built. Every src/ and app/ source is built on every host (only tools/ has host-only files, CMakeLists.txt), so one of
# them missing means the build is older than CMakeLists.txt: the hook fails instead of passing unchecked.
in_build() {
  local pattern="${1//./\\.}"
  if grep -qE "[\\\\/]${pattern//\//[\\\\/]+}\"" "${builddir}/compile_commands.json"; then
    return 0
  fi
  if [[ "$1" == src/* || "$1" == app/* ]]; then
    echo "cppcheck: $1 is not in ${builddir}/compile_commands.json; build again first" >&2
    exit 1
  fi
  return 1
}

filters=()
for file in "$@"; do
  case "${file}" in
  *.h | *.hpp)
    source="${file%.*}.cpp"
    if [[ -f "${source}" ]] && in_build "${source}"; then
      filters+=(--file-filter="${source}")
      continue
    fi
    # A header with no built .cpp of its own is analyzed through the first built .cpp that includes it (PR #19
    # review, cubic: header-only changes passed unchecked). tools/ too, for a tools/ header (review of agy, 2026-12-16).
    name="$(basename "${file}")"
    mapfile -t includers < <(grep -rlE --include='*.cpp' "#include [\"<]([^\"<>]*/)?${name//./\\.}[\">]" src app tools || true)
    includer=""
    for candidate in "${includers[@]}"; do
      if in_build "${candidate}"; then
        includer="${candidate}"
        break
      fi
    done
    if [[ -n "${includer}" ]]; then
      filters+=(--file-filter="${includer}")
    else
      echo "cppcheck: no .cpp built on this host includes ${file}; it is not analyzed" >&2
    fi
    ;;
  *)
    if in_build "${file}"; then
      filters+=(--file-filter="${file}")
    else
      echo "cppcheck: ${file} is not built on this host; it is not analyzed" >&2
    fi
    ;;
  esac
done
((${#filters[@]})) || exit 0

case "$(uname -s)" in
Darwin) platform=(-D__APPLE__) ;;
Linux) platform=(-D__linux__) ;;
MINGW* | MSYS* | CYGWIN*) platform=(-D_WIN32) ;;
*)
  echo "cppcheck platform is unsupported for $(uname -s)" >&2
  exit 1
  ;;
esac

# --library=qt: without it every Q_OBJECT class is a false "not initialized" / "no constructor" finding.
# --inline-suppr (2026-12-15): a "// cppcheck-suppress <id>" line, always under a comment that says why the finding is
# false, is honored; without it the hook blocked on cppcheck misreads (std::rethrow_exception seen as returning).
cppcheck --project="${builddir}/compile_commands.json" "${filters[@]}" "${platform[@]}" -Demit= --library=qt --inline-suppr \
  --enable=warning,style --inconclusive --error-exitcode=1 \
  --suppress=missingIncludeSystem --suppress=useStlAlgorithm --suppress=functionStatic \
  --suppress=constParameterReference --suppress=constVariableReference --suppress=unknownMacro
