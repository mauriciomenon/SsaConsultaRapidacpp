#!/usr/bin/env bash
# Tests of the POSIX Qt detection in configure-dev.sh: WSL guard, Qt prefix choice, cache refresh.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
configure_script="${repo_root}/tools/configure-dev.sh"
# Same WSL detection as scripts/lib/native_host_guard.sh.
is_wsl=false
if [[ -r /proc/sys/kernel/osrelease ]] && grep -qi microsoft /proc/sys/kernel/osrelease; then
  is_wsl=true
fi
# The fixture HOME hides the host ~/Qt. On WSL the guard admits only an ext4 clone at
# $HOME/gitlab_repo/ssa_consulta_rapida_cpp and WSL /tmp is tmpfs, so the fixture lives in the
# ext4 build tree there.
if [[ "${is_wsl}" == true ]]; then
  mkdir -p "${repo_root}/build"
  fixture_root="$(cd "$(mktemp -d "${repo_root}/build/qt-detection.XXXXXX")" && pwd -P)"
else
  fixture_root="$(mktemp -d)"
fi
trap 'rm -rf "${fixture_root}"' EXIT

# Every run uses a copy of configure-dev.sh in a clone at the canonical place for the fixture
# HOME, so the host guard really runs and passes on every host, and the host's own build
# cache never leaks into the test.
fixture_repo="${fixture_root}/gitlab_repo/ssa_consulta_rapida_cpp"
fixture_configure="${fixture_repo}/tools/configure-dev.sh"
mkdir -p "${fixture_repo}/tools" "${fixture_repo}/build/dev" "${fixture_repo}/scripts/lib"
cp "${configure_script}" "${fixture_configure}"
cp "${repo_root}/tools/qt-detect.conf" "${fixture_repo}/tools/qt-detect.conf"
# configure-dev.sh refuses to run without the native host guard next to it.
cp "${repo_root}/scripts/lib/native_host_guard.sh" "${fixture_repo}/scripts/lib/"

create_qt_prefix() {
  local version="$1"
  local subdir="$2"
  local prefix="${fixture_root}/Qt/${version}/${subdir}"
  mkdir -p "${prefix}/lib/cmake/Qt6"
  printf '%s\n' '# fake Qt config' >"${prefix}/lib/cmake/Qt6/Qt6Config.cmake"
  printf 'set(PACKAGE_VERSION "%s")\n' "${version}" \
    >"${prefix}/lib/cmake/Qt6/Qt6ConfigVersionImpl.cmake"
}

fail() {
  printf 'FAIL: %s\n' "$1" >&2
  exit 1
}

create_qt_prefix 6.11.0 macos
create_qt_prefix 6.11.1 macos
create_qt_prefix 6.12.0 macos

# On WSL the guard must still refuse a clone outside $HOME/gitlab_repo (here the real clone,
# seen from the fixture HOME); natively it does not check the clone location.
if [[ "${is_wsl}" == true ]]; then
  if guard_output="$(HOME="${fixture_root}" "${configure_script}" --print-qt-prefix 2>&1)"; then
    fail "WSL guard must block a clone outside \$HOME/gitlab_repo"
  fi
  grep -q 'clone WSL invalido' <<<"${guard_output}" || \
    fail "WSL guard must name the invalid clone: ${guard_output}"
fi

selected="$(
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/Qt" \
    QT_DIR='' \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    "${fixture_configure}" --print-qt-prefix
)"
[[ "${selected}" == "${fixture_root}/Qt/6.11.1/macos" ]] || \
  fail "expected latest Qt 6.11.x, got ${selected}"

rm -f "${fixture_root}/Qt/6.11.1/macos/lib/cmake/Qt6/Qt6Config.cmake"
selected="$(
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/Qt" \
    QT_DIR='' \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    "${fixture_configure}" --print-qt-prefix
)"
[[ "${selected}" == "${fixture_root}/Qt/6.11.0/macos" ]] || \
  fail "expected fallback to Qt 6.11.0, got ${selected}"

mock_bin="${fixture_root}/bin"
cmake_args="${fixture_root}/cmake-args.txt"
mkdir -p "${mock_bin}"
for command_name in ninja c++; do
  printf '%s\n' '#!/usr/bin/env bash' 'exit 0' >"${mock_bin}/${command_name}"
  chmod +x "${mock_bin}/${command_name}"
done
cat >"${mock_bin}/cmake" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$@" >"${QT_TEST_CMAKE_ARGS:?}"
EOF
chmod +x "${mock_bin}/cmake"
# The restricted PATH hides a Homebrew pkg-config: answer for sqlite3 like a real one.
cat >"${mock_bin}/pkg-config" <<'EOF'
#!/usr/bin/env bash
case "$1" in
  --modversion) printf '%s\n' 3.45.0 ;;
  --variable=includedir) printf '%s\n' /mock/include ;;
esac
exit 0
EOF
chmod +x "${mock_bin}/pkg-config"
# Install hints differ by host: brew on macOS, pacman or apt on Linux.
host_system="$(uname -s)"
real_pacman="$(PATH=/usr/bin:/bin command -v pacman || true)"

HOME="${fixture_root}" \
  QT_INSTALL_ROOT="${fixture_root}/Qt" \
  QT_DIR='' \
  Qt6_DIR='' \
  CMAKE_PREFIX_PATH='' \
  QT_TEST_CMAKE_ARGS="${cmake_args}" \
  PATH="${mock_bin}:/usr/bin:/bin" \
  "${fixture_configure}" dev >/dev/null 2>&1
grep -Fxq -- "-DQt6_DIR=${selected}/lib/cmake/Qt6" "${cmake_args}" || \
  fail "configure must replace a cached Qt6_DIR with the selected prefix"
grep -Fxq -- '-UQt6*_DIR' "${cmake_args}" || \
  fail "configure must invalidate cached Qt component directories"
grep -Fxq -- '-U*DEPLOYQT_EXECUTABLE' "${cmake_args}" || \
  fail "configure must invalidate cached Qt deployment tools"

cat >"${fixture_repo}/build/dev/CMakeCache.txt" <<'EOF'
CMAKE_CACHEFILE_DIR:INTERNAL=C:/foreign/project/build/dev
CMAKE_GENERATOR:INTERNAL=Ninja
CMAKE_MAKE_PROGRAM:FILEPATH=C:/Qt/Tools/Ninja/ninja.exe
EOF
: >"${cmake_args}"
HOME="${fixture_root}" \
  QT_INSTALL_ROOT="${fixture_root}/Qt" \
  QT_DIR='' \
  Qt6_DIR='' \
  CMAKE_PREFIX_PATH='' \
  QT_TEST_CMAKE_ARGS="${cmake_args}" \
  PATH="${mock_bin}:/usr/bin:/bin" \
  "${fixture_configure}" dev >/dev/null 2>&1
grep -Fxq -- '--fresh' "${cmake_args}" || \
  fail "configure must refresh a foreign Windows cache"

# agy audit 2026-11-30, item 17a (AI reviewer); this existing fixture was changed by Claude,
# reported to the owner, no answer on record (configure-dev.sh follows the 2026-11-29 rule of
# configure-dev.ps1, as QtDetection.Tests.ps1 did): was QT_DIR=.../6.12.0/macos with
# "explicit Qt 6.12.0 must be rejected by the 6.11 family contract"; an explicit 6.12.0 is now
# accepted with a warning (case at the end), so this contract covers an older minor, still refused.
create_qt_prefix 6.10.2 macos
if HOME="${fixture_root}" \
  QT_INSTALL_ROOT="${fixture_root}/Qt" \
  QT_DIR="${fixture_root}/Qt/6.10.2/macos" \
  Qt6_DIR='' \
  CMAKE_PREFIX_PATH='' \
  "${fixture_configure}" --print-qt-prefix >"${fixture_root}/stdout" 2>"${fixture_root}/stderr"; then
  fail "explicit Qt 6.10.2 must be rejected by the 6.11 family contract"
fi
grep -q '6\.11' "${fixture_root}/stderr" || \
  fail "family rejection must explain the required Qt 6.11 family"

cache_snapshot="${fixture_root}/CMakeCache.snapshot"
cp "${fixture_repo}/build/dev/CMakeCache.txt" "${cache_snapshot}"
check_output="$({
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/Qt" \
    QT_DIR='' \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    PATH="${mock_bin}:/usr/bin:/bin" \
    "${fixture_configure}" --check dev
} 2>&1)" || fail "dependency check must pass with the detected development tools: ${check_output}"
grep -Eq "^OK qt path=${fixture_root}/Qt/6\.11\.0/macos version=6\.11\.0$" <<<"${check_output}" || \
  fail "check must report the detected Qt path and version"
grep -Eq '^OK (cmake|ninja|compiler|sqlite) path=.+ version=.+$' <<<"${check_output}" || \
  fail "check must emit deterministic OK records"
cmp -s "${cache_snapshot}" "${fixture_repo}/build/dev/CMakeCache.txt" || \
  fail "check must leave CMakeCache.txt unchanged"

# agy audit 2026-11-30, item 17a (AI reviewer); this existing fixture was changed by Claude,
# reported to the owner, no answer on record: was QT_DIR=.../6.12.0/macos expecting
# "UNSUPPORTED qt path=.../6.12.0/macos version=6.12.0"; 6.12.0 is now an accepted explicit choice.
if unsupported_output="$({
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/Qt" \
    QT_DIR="${fixture_root}/Qt/6.10.2/macos" \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    PATH="${mock_bin}:/usr/bin:/bin" \
    "${fixture_configure}" --check dev
} 2>&1)"; then
  fail "check must fail for an explicit Qt outside the supported family"
fi
grep -Eq "^UNSUPPORTED qt path=${fixture_root}/Qt/6\.10\.2/macos version=6\.10\.2$" \
  <<<"${unsupported_output}" || fail "check must distinguish unsupported Qt from missing Qt"

printf '%s\n' '#!/usr/bin/env bash' 'exit 0' >"${mock_bin}/pacman"
chmod +x "${mock_bin}/pacman"
if arch_output="$({
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/missing-qt" \
    QT_DIR='' \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    PATH="${mock_bin}:/usr/bin:/bin" \
    "${fixture_configure}" --check-package dev
} 2>&1)"; then
  fail "package check must fail when Qt is missing"
fi
grep -q '^MISSING qt path=- version=-$' <<<"${arch_output}" || \
  fail "package check must report missing Qt deterministically"
if [[ "${host_system}" == Darwin ]]; then
  grep -q 'brew install' <<<"${arch_output}" || fail "macOS checks must print a brew hint"
else
  grep -q 'sudo pacman -S' <<<"${arch_output}" || \
    fail "Arch and Artix checks must print a pacman installation hint"
fi
rm -f "${mock_bin}/pacman"

if debian_output="$({
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/missing-qt" \
    QT_DIR='' \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    PATH="${mock_bin}:/usr/bin:/bin" \
    "${fixture_configure}" --check dev
} 2>&1)"; then
  fail "dependency check must fail when Qt is missing"
fi
if [[ "${host_system}" == Darwin ]]; then
  grep -q 'brew install' <<<"${debian_output}" || fail "macOS checks must print a brew hint"
elif [[ -n "${real_pacman}" ]]; then
  # A host pacman in /usr/bin cannot be hidden from the check: the apt case needs a host
  # without pacman (Debian, Devuan).
  printf 'SKIP: apt hint case on a host with pacman (%s)\n' "${real_pacman}"
else
  grep -q 'sudo apt install' <<<"${debian_output}" || \
    fail "Debian checks must print an apt installation hint: ${debian_output}"
fi
cmp -s "${cache_snapshot}" "${fixture_repo}/build/dev/CMakeCache.txt" || \
  fail "all check modes must leave CMakeCache.txt unchanged"

# Owner decision 2026-11-24: Qt 6.12 from 6.12.1 on is preferred over any 6.11 (6.12.0 is not).
create_qt_prefix 6.11.3 macos
create_qt_prefix 6.12.1 macos
selected="$(
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/Qt" \
    QT_DIR='' \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    "${fixture_configure}" --print-qt-prefix
)"
[[ "${selected}" == "${fixture_root}/Qt/6.12.1/macos" ]] || \
  fail "expected the preferred Qt 6.12.1 over the 6.11 fallback, got ${selected}"

# Owner decisions 2026-11-11 and 2026-11-29 (same rule as configure-dev.ps1): an explicit
# QT_DIR with 6.12.0 (Qt WebEngine, the SAM tabs) or a newer minor is taken with a warning;
# discovery never picks either.
create_qt_prefix 6.13.0 macos
selected="$(
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/Qt" \
    QT_DIR='' \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    "${fixture_configure}" --print-qt-prefix
)"
[[ "${selected}" == "${fixture_root}/Qt/6.12.1/macos" ]] || \
  fail "discovery must skip the newer minor 6.13.0, got ${selected}"
for explicit_case in '6.12.0:older than the reference 6\.12\.1' \
  '6.13.0:the preferred family is 6\.12'; do
  explicit_version="${explicit_case%%:*}"
  selected="$(
    HOME="${fixture_root}" \
      QT_INSTALL_ROOT="${fixture_root}/Qt" \
      QT_DIR="${fixture_root}/Qt/${explicit_version}/macos" \
      Qt6_DIR='' \
      CMAKE_PREFIX_PATH='' \
      "${fixture_configure}" --print-qt-prefix 2>"${fixture_root}/stderr"
  )" || fail "explicit Qt ${explicit_version} must be accepted: $(cat "${fixture_root}/stderr")"
  [[ "${selected}" == "${fixture_root}/Qt/${explicit_version}/macos" ]] || \
    fail "explicit Qt ${explicit_version} must be selected, got ${selected}"
  grep -Eq "^WARNING: .*${explicit_case#*:}" "${fixture_root}/stderr" || \
    fail "explicit Qt ${explicit_version} must warn: $(cat "${fixture_root}/stderr")"
done
check_output="$({
  HOME="${fixture_root}" \
    QT_INSTALL_ROOT="${fixture_root}/Qt" \
    QT_DIR="${fixture_root}/Qt/6.12.0/macos" \
    Qt6_DIR='' \
    CMAKE_PREFIX_PATH='' \
    PATH="${mock_bin}:/usr/bin:/bin" \
    "${fixture_configure}" --check dev
} 2>&1)" || fail "check must accept an explicit Qt 6.12.0: ${check_output}"
grep -Eq "^OK qt path=${fixture_root}/Qt/6\.12\.0/macos version=6\.12\.0$" <<<"${check_output}" || \
  fail "check must report the explicit Qt 6.12.0 as OK: ${check_output}"

printf 'PASS: POSIX Qt family detection\n'
