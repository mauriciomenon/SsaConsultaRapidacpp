#!/usr/bin/env bash
# Contracts of the POSIX build and package scripts: clean and lazy builds, macdeployqt, release set.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir -p "${repo_root}/build"
test_root="$(mktemp -d "${repo_root}/build/ssa-build-contracts.XXXXXX")"
trap 'rm -rf "${test_root}"' EXIT

fixture_repo="${test_root}/gitlab_repo/ssa_consulta_rapida_cpp"
# shellcheck disable=SC1091
source "${repo_root}/scripts/debian-paths.sh"
# The build scripts pick the folder by machine architecture (amd64 or arm64).
build_dir="$(debian_build_dir "${fixture_repo}" dev)"
fake_bin="${test_root}/bin"
mkdir -p "${fixture_repo}/scripts/lazy_scripts" "${fixture_repo}/scripts/lib" "${fixture_repo}/tools" \
  "${build_dir}" "${fake_bin}"
cp "${repo_root}/scripts/build-debian.sh" "${fixture_repo}/scripts/"
cp "${repo_root}/scripts/lazy_scripts/build-debian.sh" \
  "${fixture_repo}/scripts/lazy_scripts/"
cp "${repo_root}/scripts/debian-paths.sh" "${fixture_repo}/scripts/"
cp "${repo_root}/scripts/lib/native_host_guard.sh" "${fixture_repo}/scripts/lib/"

printf 'stale\n' > "${build_dir}/stale-output.txt"
cat > "${fixture_repo}/tools/configure-dev.sh" <<'EOF_CONFIGURE'
#!/usr/bin/env bash
set -euo pipefail
mkdir -p "${SSA_BUILD_DIR:?SSA_BUILD_DIR is required}"
EOF_CONFIGURE
cat > "${fake_bin}/cmake" <<'EOF_CMAKE'
#!/usr/bin/env bash
if [[ "${PWD}" != "${SSA_EXPECTED_CWD}" ]]; then
  echo "cmake was invoked from ${PWD}, expected ${SSA_EXPECTED_CWD}" >&2
  exit 87
fi
exit 0
EOF_CMAKE
chmod +x "${fixture_repo}/tools/configure-dev.sh" "${fake_bin}/cmake" \
  "${fixture_repo}/scripts/lib/native_host_guard.sh"

HOME="${test_root}" SSA_EXPECTED_CWD="${fixture_repo}" PATH="${fake_bin}:${PATH}" \
  "${fixture_repo}/scripts/build-debian.sh"
if [[ -e "${build_dir}/stale-output.txt" ]]; then
  echo "build-debian.sh reused stale output by default." >&2
  exit 1
fi

printf 'keep\n' > "${build_dir}/incremental-output.txt"
HOME="${test_root}" SSA_EXPECTED_CWD="${fixture_repo}" PATH="${fake_bin}:${PATH}" \
  "${fixture_repo}/scripts/lazy_scripts/build-debian.sh"
if [[ ! -e "${build_dir}/incremental-output.txt" ]]; then
  echo "lazy Debian build did not preserve the explicit incremental cache." >&2
  exit 1
fi

# macdeployqt must come from the Qt the build used, never from PATH: a Homebrew
# macdeployqt of another Qt version produced a bundle without qt.conf.
# shellcheck disable=SC1091
source "${repo_root}/scripts/lib/package_common.sh"
build_qt="${test_root}/Qt/6.11.2/macos"
deploy_build="${test_root}/build-release"
path_qt_bin="${test_root}/path-qt/bin"
mkdir -p "${build_qt}/bin" "${build_qt}/lib/cmake/Qt6" "${deploy_build}" "${path_qt_bin}"
printf '#!/usr/bin/env bash\n' > "${build_qt}/bin/macdeployqt"
printf '#!/usr/bin/env bash\n' > "${path_qt_bin}/macdeployqt"
chmod +x "${build_qt}/bin/macdeployqt" "${path_qt_bin}/macdeployqt"
printf 'Qt6_DIR:PATH=%s/lib/cmake/Qt6\n' "${build_qt}" > "${deploy_build}/CMakeCache.txt"
resolved="$(PATH="${path_qt_bin}:${PATH}" package_resolve_macdeployqt "${deploy_build}")"
if [[ "${resolved}" != "${build_qt}/bin/macdeployqt" ]]; then
  echo "macdeployqt resolved to ${resolved}, expected the build Qt." >&2
  exit 1
fi
rm -f "${build_qt}/bin/macdeployqt"
if PATH="${path_qt_bin}:${PATH}" package_resolve_macdeployqt "${deploy_build}" >/dev/null 2>&1; then
  echo "macdeployqt fell back to PATH when the build Qt has none." >&2
  exit 1
fi

# P136: one rule for "the build has the SAM tabs", shared by the Debian and macOS --release gates.
sam_build="${test_root}/build-sam"
mkdir -p "${sam_build}"
printf 'Qt6WebEngineQuick_DIR:PATH=Qt6WebEngineQuick_DIR-NOTFOUND\n' > "${sam_build}/CMakeCache.txt"
if package_build_has_sam_tabs "${sam_build}"; then
  echo "A NOTFOUND WebEngine in the CMake cache counted as a build with the SAM tabs." >&2
  exit 1
fi
# Audit 2026-12-01 (E4b): an empty value is no WebEngine either.
printf 'Qt6WebEngineQuick_DIR:PATH=\n' > "${sam_build}/CMakeCache.txt"
if package_build_has_sam_tabs "${sam_build}"; then
  echo "An empty WebEngine path in the CMake cache counted as a build with the SAM tabs." >&2
  exit 1
fi
printf 'Qt6WebEngineQuick_DIR:PATH=/opt/qt/lib/cmake/Qt6WebEngineQuick\n' > "${sam_build}/CMakeCache.txt"
if ! package_build_has_sam_tabs "${sam_build}"; then
  echo "A found WebEngine in the CMake cache did not count as a build with the SAM tabs." >&2
  exit 1
fi

# Processors, free KiB and the compilers expected: all of them, as many as fit, never less than one.
for case in "4 3508048 4" "16 3508048 4" "4 1700000 2" "4 100000 1"; do
  read -r processors available_kib expected_jobs <<<"${case}"
  jobs="$(package_build_jobs "${processors}" "${available_kib}")"
  if [[ "${jobs}" != "${expected_jobs}" ]]; then
    echo "package_build_jobs ${processors} ${available_kib} gave ${jobs}, expected ${expected_jobs}." >&2
    exit 1
  fi
done

if ! command -v dpkg >/dev/null 2>&1; then
  echo "build contracts: OK (package checks skipped: they need dpkg, a Debian host)"
  exit 0
fi
native_arch="$(dpkg --print-architecture)"
if [[ "${native_arch}" == "amd64" ]]; then
  foreign_arch="arm64"
else
  foreign_arch="amd64"
fi
foreign_output="$(
  PATH="${fake_bin}:${PATH}" "${repo_root}/scripts/package-debian.sh" \
    --project-root "${fixture_repo}" --version 1.2.3 \
    --dist-dir "${test_root}/foreign-dist" --arch "${foreign_arch}" \
    --skip-tests 2>&1 || true
)"
if [[ "${foreign_output}" != *"does not match native architecture"* ]]; then
  echo "Debian package accepted or misdiagnosed a foreign architecture." >&2
  exit 1
fi

dist_root="${test_root}/dist/linux/amd64/gcc"
stage_root="${test_root}/stage"
mkdir -p "${dist_root}/final" "${stage_root}"
printf 'previous\n' > "${dist_root}/final/previous-release.txt"
printf '{"release":"old"}\n' > "${dist_root}/current.json"
printf 'app\n' > "${stage_root}/ssa_consulta_rapida"

required=(
  "ssa_consulta_rapida"
  "ssa_consulta_rapida.deb"
  "ssa_consulta_rapida.zip"
  "ssa_consulta_rapida-standalone/ssa_consulta_rapida"
)
qt_kit='C:\Qt "fixture"'
if package_publish_release_set "${stage_root}" "${dist_root}" "1.2.3" \
  "abc123" "debian" "amd64" "gcc" "release" "${qt_kit}" "${fixture_repo}" \
  "gcc" "test" "ld" "test" "false" "${required[@]}"; then
  echo "Incomplete release set was accepted." >&2
  exit 1
fi
grep -Fxq "previous" "${dist_root}/final/previous-release.txt"
grep -Fq '"release":"old"' "${dist_root}/current.json"

mkdir -p "${stage_root}/ssa_consulta_rapida-standalone"
printf 'deb\n' > "${stage_root}/ssa_consulta_rapida.deb"
printf 'zip\n' > "${stage_root}/ssa_consulta_rapida.zip"
printf 'standalone\n' \
  > "${stage_root}/ssa_consulta_rapida-standalone/ssa_consulta_rapida"
package_publish_release_set "${stage_root}" "${dist_root}" "1.2.3" \
  "abc123" "debian" "amd64" "gcc" "release" "${qt_kit}" "${fixture_repo}" \
  "gcc" "test" "ld" "test" "false" "${required[@]}"

for required_path in "${required[@]}" release.json SHA256SUMS; do
  if [[ ! -e "${dist_root}/final/${required_path}" ]]; then
    echo "Promoted release is missing: ${required_path}" >&2
    exit 1
  fi
done
grep -Fq '"release": "1.2.3-abc123-debian-amd64-gcc"' "${dist_root}/current.json"
grep -Fq '"toolchain": "gcc"' "${dist_root}/current.json"
grep -Fq '"compiler": "gcc"' "${dist_root}/current.json"
grep -Fq '"qtKit": "C:\\Qt \"fixture\""' "${dist_root}/current.json"
if [[ -e "${dist_root}/.publish.lock" || -e "${stage_root}" ]]; then
  echo "Release publication left transient files." >&2
  exit 1
fi

second_stage="${test_root}/stage-second"
invalid_release="${dist_root}/releases/manual-copy"
mkdir -p "${second_stage}/ssa_consulta_rapida-standalone" "${invalid_release}"
printf 'app2\n' > "${second_stage}/ssa_consulta_rapida"
printf 'deb2\n' > "${second_stage}/ssa_consulta_rapida.deb"
printf 'zip2\n' > "${second_stage}/ssa_consulta_rapida.zip"
printf 'standalone2\n' > "${second_stage}/ssa_consulta_rapida-standalone/ssa_consulta_rapida"
printf '{"release":"manual-copy","platform":"debian"}\n' > "${invalid_release}/release.json"

package_publish_release_set "${second_stage}" "${dist_root}" "1.2.4" \
  "def456" "debian" "amd64" "gcc" "release" "${qt_kit}" "${fixture_repo}" \
  "gcc" "test" "ld" "test" "false" "${required[@]}"

grep -Fq '"release": "1.2.3-abc123-debian-amd64-gcc"' "${dist_root}/previous.json"
grep -Fq '"release": "1.2.4-def456-debian-amd64-gcc"' "${dist_root}/current.json"
[[ -f "${dist_root}/previous/ssa_consulta_rapida" ]]
[[ ! -e "${dist_root}/releases/1.2.3-abc123-debian-amd64-gcc" ]]
[[ -f "${invalid_release}/release.json" ]]

failure_stage="${test_root}/stage-failure"
release_dir="${dist_root}/releases/1.2.4-def456-debian-amd64-gcc"
mkdir -p "${failure_stage}/ssa_consulta_rapida-standalone" "${release_dir}"
printf 'app3\n' > "${failure_stage}/ssa_consulta_rapida"
printf 'deb3\n' > "${failure_stage}/ssa_consulta_rapida.deb"
printf 'zip3\n' > "${failure_stage}/ssa_consulta_rapida.zip"
printf 'standalone3\n' > "${failure_stage}/ssa_consulta_rapida-standalone/ssa_consulta_rapida"
printf 'different-hash\n' > "${release_dir}/SHA256SUMS"
cp "${dist_root}/current.json" "${test_root}/current-before.json"
cp "${dist_root}/previous.json" "${test_root}/previous-before.json"

if package_publish_release_set "${failure_stage}" "${dist_root}" "1.2.4" \
  "def456" "debian" "amd64" "gcc" "release" "${qt_kit}" "${fixture_repo}" \
  "gcc" "test" "ld" "test" "true" "${required[@]}"; then
  echo "Conflicting tagged release was accepted." >&2
  exit 1
fi
cmp -s "${test_root}/current-before.json" "${dist_root}/current.json"
cmp -s "${test_root}/previous-before.json" "${dist_root}/previous.json"
[[ -f "${dist_root}/previous/ssa_consulta_rapida" ]]

integrity_dist="${test_root}/dist-integrity"
integrity_stage="${test_root}/stage-integrity"
integrity_stage_retry="${test_root}/stage-integrity-retry"
for integrity_root in "${integrity_stage}" "${integrity_stage_retry}"; do
  mkdir -p "${integrity_root}/ssa_consulta_rapida-standalone"
  printf 'app\n' > "${integrity_root}/ssa_consulta_rapida"
  printf 'deb\n' > "${integrity_root}/ssa_consulta_rapida.deb"
  printf 'zip\n' > "${integrity_root}/ssa_consulta_rapida.zip"
  printf 'standalone\n' \
    > "${integrity_root}/ssa_consulta_rapida-standalone/ssa_consulta_rapida"
done
package_publish_release_set "${integrity_stage}" "${integrity_dist}" "1.2.5" \
  "fed789" "debian" "amd64" "gcc" "release" "${qt_kit}" "${fixture_repo}" \
  "gcc" "test" "ld" "test" "true" "${required[@]}"
printf 'tampered\n' \
  > "${integrity_dist}/releases/1.2.5-fed789-debian-amd64-gcc/ssa_consulta_rapida"
if package_publish_release_set "${integrity_stage_retry}" "${integrity_dist}" \
  "1.2.5" "fed789" "debian" "amd64" "gcc" "release" "${qt_kit}" \
  "${fixture_repo}" "gcc" "test" "ld" "test" "true" "${required[@]}"; then
  echo "Corrupted immutable Debian release was reused." >&2
  exit 1
fi

# External audit 2026-11-30 (release lot ordered by the owner); design choice from the audit,
# not asked to the owner: the 0.9.105 package was built before HEAD was the tag and left no
# releases/ folder. With --release the script stops before building unless HEAD is the tag.
# It runs from the fixture, the only clone the native guard accepts under this HOME.
cp "${repo_root}/scripts/package-debian.sh" "${repo_root}/scripts/package-macos.sh" \
  "${fixture_repo}/scripts/"
cp "${repo_root}/scripts/lib/package_common.sh" "${fixture_repo}/scripts/lib/"
# The fake configure writes a CMake cache with the line the test sets: --release also needs a
# build with the SAM tabs (Qt WebEngine). Written before the commit, so the tree stays clean.
cat > "${fixture_repo}/tools/configure-dev.sh" <<'EOF_RELEASE_CONFIGURE'
#!/usr/bin/env bash
set -euo pipefail
mkdir -p "${SSA_BUILD_DIR:?SSA_BUILD_DIR is required}"
printf '%s\n' "${SSA_TEST_FAKE_CACHE:-}" > "${SSA_BUILD_DIR}/CMakeCache.txt"
EOF_RELEASE_CONFIGURE
printf 'build/\n' > "${fixture_repo}/.gitignore"
git -C "${fixture_repo}" init -q
git -C "${fixture_repo}" add -A
# Plumbing commit: no user hooks run, so the result does not depend on the machine.
release_commit="$(git -C "${fixture_repo}" -c user.name=test -c user.email=test@example.invalid \
  commit-tree "$(git -C "${fixture_repo}" write-tree)" -m fixture)"
git -C "${fixture_repo}" update-ref HEAD "${release_commit}"
release_run() {
  HOME="${test_root}" PATH="${fake_bin}:${PATH}" "${fixture_repo}/scripts/package-debian.sh" \
    --version 1.2.3 --dist-dir "${test_root}/release-dist" --skip-tests --release 2>&1 || true
}
release_output="$(release_run)"
if [[ "${release_output}" != *"--release needs a clean working tree with HEAD at tag v1.2.3"* ]]; then
  echo "Debian --release went on from a commit that is not the version tag: ${release_output}" >&2
  exit 1
fi
git -C "${fixture_repo}" tag v1.2.3
release_output="$(SSA_TEST_FAKE_CACHE='Qt6_DIR:PATH=/opt/qt/lib/cmake/Qt6' release_run)"
if [[ "${release_output}" != *"--release needs a build with the SAM tabs (Qt WebEngine)"* ||
  "${release_output}" == *"clean working tree"* ]]; then
  echo "Debian --release at the tag accepted a build without the SAM tabs: ${release_output}" >&2
  exit 1
fi
release_output="$(SSA_TEST_FAKE_CACHE='Qt6WebEngineQuick_DIR:PATH=/opt/qt/lib/cmake/Qt6WebEngineQuick' \
  release_run)"
if [[ "${release_output}" == *"--release needs"* ]]; then
  echo "Debian --release refused HEAD at the version tag with the SAM tabs: ${release_output}" >&2
  exit 1
fi

# P136: package-macos.sh has the same --release gate. On this host it runs only up to the gate:
# after it the fake cmake fails the build, which the last case does not look at.
mac_release_run() {
  HOME="${test_root}" PATH="${fake_bin}:${PATH}" "${fixture_repo}/scripts/package-macos.sh" \
    --version 1.2.4 --dist-dir "${test_root}/mac-release-dist" --skip-tests --release 2>&1 || true
}
release_output="$(mac_release_run)"
if [[ "${release_output}" != *"--release needs a clean working tree with HEAD at tag v1.2.4"* ]]; then
  echo "macOS --release went on from a commit that is not the version tag: ${release_output}" >&2
  exit 1
fi
git -C "${fixture_repo}" tag v1.2.4
release_output="$(SSA_TEST_FAKE_CACHE='Qt6_DIR:PATH=/opt/qt/lib/cmake/Qt6' mac_release_run)"
if [[ "${release_output}" != *"--release needs a build with the SAM tabs (Qt WebEngine)"* ||
  "${release_output}" == *"clean working tree"* ]]; then
  echo "macOS --release at the tag accepted a build without the SAM tabs: ${release_output}" >&2
  exit 1
fi
release_output="$(SSA_TEST_FAKE_CACHE='Qt6WebEngineQuick_DIR:PATH=/opt/qt/lib/cmake/Qt6WebEngineQuick' \
  mac_release_run)"
if [[ "${release_output}" == *"--release needs"* ]]; then
  echo "macOS --release refused HEAD at the version tag with the SAM tabs: ${release_output}" >&2
  exit 1
fi

# scripts/dev-build-dir.sh (used by the cppcheck and qmllint hooks): a repository with no build/ folder fails with
# its message (P170: under pipefail it exited 1 with no message; PR #19 review asked for this test). The refusal of
# a Windows clone seen from WSL needs a /mnt path and is checked by hand (P170 proofs).
bare_repo="${test_root}/bare_repo"
mkdir -p "${bare_repo}/scripts"
cp "${repo_root}/scripts/dev-build-dir.sh" "${bare_repo}/scripts/"
if build_dir_output="$(env -u WSL_DISTRO_NAME bash "${bare_repo}/scripts/dev-build-dir.sh" 2>&1)"; then
  echo "dev-build-dir.sh found a build in a repository without build/: ${build_dir_output}" >&2
  exit 1
fi
if [[ "${build_dir_output}" != *"no configured dev build for"* ]]; then
  echo "dev-build-dir.sh failed without its message: ${build_dir_output}" >&2
  exit 1
fi

echo "Build and packaging contract tests passed."
