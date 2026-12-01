#!/usr/bin/env bash
set -euo pipefail

show_help() {
  cat <<'EOF'
Usage:
  ./scripts/package-macos.sh [--preset <preset>] [--arch <arch>] [--dist-dir <dir>] [--project-root <dir>] [--version <version>] [--skip-tests] [--release]

Build and package macOS release artifacts with no arguments.

Defaults:
  Preset: release
  Architecture: uname -m (arm64 or x86_64)
  Artifact dir: dist/macos/<arch>/

Parameters:
  --preset <preset>
  --arch <arch>
  --dist-dir <dir>
  --project-root <dir>
  --version <version>
  --skip-tests
  --release      stop before building unless the working tree is clean and HEAD is tag
                 v<version>, and unless the configured build has the SAM tabs (Qt WebEngine)

Generated files:
  - dist/macos/<arch>/<repo>-macos-<arch>-<version>.zip and .dmg
  - dist/macos/<arch>/<repo>-macos-<arch>-<version>/ (artifact root)
  - dist/macos/<arch>/final/<repo>.app, .zip and .dmg
  (<repo> is the name of the checkout folder)
EOF
}

require_option_value() {
  local option="$1"
  local value="${2-}"
  if [[ -z "${value}" || "${value}" == --* ]]; then
    echo "${option} requires a value." >&2
    show_help >&2
    exit 1
  fi
}

if [[ "${1-}" == "--help" || "${1-}" == "-h" ]]; then
  show_help
  exit 0
fi
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=scripts/lib/package_common.sh
source "${script_dir}/lib/package_common.sh"
repo_root="$(package_repo_root_from_script "${BASH_SOURCE[0]}")"
preset="release"
run_tests="true"
arch="$(uname -m)"
dist_root=""
version=""
dmg_stage_root=""
codesign_identity="${SSA_MACOS_CODESIGN_IDENTITY:--}"
release="false"

while [[ $# -gt 0 ]]; do
  case "${1}" in
    --preset)
      require_option_value "${1}" "${2-}"
      preset="${2}"
      shift 2
      ;;
    --arch)
      require_option_value "${1}" "${2-}"
      arch="${2}"
      shift 2
      ;;
    --dist-dir)
      require_option_value "${1}" "${2-}"
      dist_root="${2}"
      shift 2
      ;;
    --project-root)
      require_option_value "${1}" "${2-}"
      repo_root="${2}"
      shift 2
      ;;
    --version)
      require_option_value "${1}" "${2-}"
      version="${2}"
      shift 2
      ;;
    --skip-tests)
      run_tests="false"
      shift
      ;;
    --release)
      release="true"
      shift
      ;;
    --help|-h)
      show_help
      exit 0
      ;;
    *)
      echo "Unknown argument: ${1}" >&2
      show_help >&2
      exit 1
      ;;
  esac
done

case "${preset}" in
  dev|release) ;;
  *)
    echo "Unsupported preset: ${preset}. Expected dev or release." >&2
    exit 1
    ;;
esac

if [[ -z "${dist_root}" ]]; then
  dist_root="${repo_root}/dist/macos/${arch}"
fi

if [[ -z "${version}" ]]; then
  version="$(package_project_version "${repo_root}")"
fi
if [[ -z "${version}" ]]; then
  echo "Could not read project version from ${repo_root}/CMakeLists.txt." >&2
  exit 1
fi
# Same release gate as package-debian.sh: a release package is built at the tag.
if [[ "${release}" == "true" ]] && ! package_is_exact_release_tag "${repo_root}" "${version}"; then
  echo "--release needs a clean working tree with HEAD at tag v${version}" >&2
  exit 1
fi
build_dir="${repo_root}/build/${preset}"
repo_name="$(package_repo_name "${repo_root}")"
artifact_name="${repo_name}-macos-${arch}-${version}"
artifact_root="${dist_root}/${artifact_name}"
zip_path="${dist_root}/${artifact_name}.zip"
dmg_path="${dist_root}/${artifact_name}.dmg"
final_root="${dist_root}/final"
staging_id="${artifact_name}.$$.staging"
staged_artifact_root="${dist_root}/.${staging_id}"
staged_zip_path="${dist_root}/.${staging_id}.zip"
staged_dmg_path="${dist_root}/.${staging_id}.dmg"
dmg_stage_root="${staged_artifact_root}/dmg"

cleanup_package_stage() {
  if [[ -n "${dmg_stage_root}" && "${dmg_stage_root}" == "${staged_artifact_root}/dmg" ]]; then
    rm -rf "${dmg_stage_root}"
  fi
  rm -rf "${staged_artifact_root}"
  rm -f "${staged_zip_path}" "${staged_dmg_path}"
  rm -rf "${build_dir}"
}
trap cleanup_package_stage EXIT

rm -rf "${build_dir}"
SSA_BUILD_DIR="${build_dir}" "${repo_root}/tools/configure-dev.sh" "${preset}"
# P136: a release package has the SAM tabs; a Qt kit without WebEngine (6.12.1 from aqtinstall
# in 2026-11) builds without them and only a CMake warning says so. Checked before compiling.
if [[ "${release}" == "true" ]] && ! package_build_has_sam_tabs "${build_dir}"; then
  echo "--release needs a build with the SAM tabs (Qt WebEngine), and this Qt kit has none" >&2
  exit 1
fi
(cd "${repo_root}"
if [[ "${run_tests}" == "true" ]]; then
  cmake --build "${build_dir}"
  ctest --test-dir "${build_dir}" --output-on-failure
else
  cmake --build "${build_dir}" --target ssa_consulta_rapida ssa_consulta_rapida_cli
fi)

executable="${build_dir}/ssa_consulta_rapida.app/Contents/MacOS/ssa_consulta_rapida"
app_bundle="${build_dir}/ssa_consulta_rapida.app"
if [[ ! -x "${executable}" ]]; then
  echo "Binary not found: ${executable}" >&2
  exit 1
fi
if ! command -v lipo >/dev/null 2>&1; then
  echo "lipo not found. Cannot verify packaged binary architecture." >&2
  exit 1
fi
binary_arches="$(lipo -archs "${executable}")"
if [[ " ${binary_arches} " != *" ${arch} "* ]]; then
  echo "Requested architecture ${arch}, but ${executable} contains: ${binary_arches}" >&2
  exit 1
fi

mkdir -p "${dist_root}"
rm -rf "${staged_artifact_root}"
rm -f "${staged_zip_path}" "${staged_dmg_path}"
mkdir -p "${staged_artifact_root}"
cp -R "${app_bundle}" "${staged_artifact_root}/"
bundle_copy="${staged_artifact_root}/ssa_consulta_rapida.app"
notices_dir="${bundle_copy}/Contents/Resources/licenses"
mkdir -p "${notices_dir}"
cp "${repo_root}/THIRD_PARTY_NOTICES.md" "${notices_dir}/"
cp "${repo_root}/third_party/tinted-themes/LICENSE" \
  "${notices_dir}/TINTED_SCHEMES_LICENSE.txt"
# Help > Guia de instalacao opens this copy (AppPaths::installationGuidePath).
mkdir -p "${bundle_copy}/Contents/Resources/doc"
cp "${repo_root}/docs/instalacao.txt" "${bundle_copy}/Contents/Resources/doc/"

qml_module_dir="${build_dir}/SsaConsultaRapida"
if [[ ! -d "${qml_module_dir}" ]]; then
  echo "Generated QML module not found: ${qml_module_dir}" >&2
  exit 1
fi

if macdeploy_tool="$(package_resolve_macdeployqt "${build_dir}")"; then
  if "${macdeploy_tool}" "${bundle_copy}" -qmldir="${qml_module_dir}"; then
    :
  else
    echo "macdeployqt returned non-zero. Generated bundle may not be self sufficient." >&2
    exit 1
  fi
else
  echo "macdeployqt not found. Self contained macOS package cannot be generated." >&2
  exit 1
fi
if [[ ! -f "${bundle_copy}/Contents/Resources/qt.conf" ]]; then
  echo "macdeployqt left no Contents/Resources/qt.conf: the app would not find its plugins." >&2
  exit 1
fi

bundle_icon="${bundle_copy}/Contents/Resources/app_icon.icns"
if [[ ! -f "${bundle_icon}" ]]; then
  echo "Application icon missing from macOS bundle: ${bundle_icon}" >&2
  exit 1
fi

sql_drivers_dir="${bundle_copy}/Contents/PlugIns/sqldrivers"
if [[ -d "${sql_drivers_dir}" ]]; then
  while IFS= read -r -d '' sql_driver; do
    if [[ "$(basename "${sql_driver}")" != "libqsqlite.dylib" ]]; then
      rm -f -- "${sql_driver}"
    fi
  done < <(find "${sql_drivers_dir}" -maxdepth 1 -type f -name 'libqsql*.dylib' -print0)
fi
# The NMEA position plugin needs QtSerialPort, which is not shipped (the macdeployqt rpath ERROR),
# so it never loads; owner 2026-12-01: leave it out, the app uses no position source.
rm -f -- "${bundle_copy}/Contents/PlugIns/position/libqtposition_nmea.dylib"

frameworks_dir="${bundle_copy}/Contents/Frameworks"
if [[ -d "${frameworks_dir}" ]]; then
  (
    shopt -s nullglob
    rm -f -- "${frameworks_dir}"/libiodbc*.dylib
    rm -f -- "${frameworks_dir}"/libpq*.dylib
    rm -f -- "${frameworks_dir}"/libmimer*.dylib
  )
fi

# P136: with the SAM tabs the bundle must carry the WebEngine runtime, or the tabs never open.
webengine_core="${frameworks_dir}/QtWebEngineCore.framework"
if package_build_has_sam_tabs "${build_dir}" &&
  { [[ ! -d "${webengine_core}" ]] ||
    [[ -z "$(find "${webengine_core}" -type d -name QtWebEngineProcess.app -print)" ]]; }; then
  echo "The build has the SAM tabs, but the bundle has no QtWebEngineCore.framework with" \
    "QtWebEngineProcess.app: macdeployqt did not deploy the Qt WebEngine runtime." >&2
  exit 1
fi

# The app must load the bundled Homebrew SQLite, never the OS library.
bundle_executable="${bundle_copy}/Contents/MacOS/ssa_consulta_rapida"
# awk reads the whole listing: grep -q under pipefail can fail a good bundle by SIGPIPE (b658754).
if ! otool -L "${bundle_executable}" |
  awk '/@executable_path\/\.\.\/Frameworks\/libsqlite3/ { found = 1 } END { exit !found }'; then
  echo "Bundled SQLite missing: ${bundle_executable} does not load Frameworks/libsqlite3." >&2
  exit 1
fi

# Probe the bundled SQLite before publishing ZIP and DMG artifacts.
DYLD_LIBRARY_PATH="${frameworks_dir}${DYLD_LIBRARY_PATH:+:${DYLD_LIBRARY_PATH}}" \
  "${build_dir}/ssa_consulta_rapida_cli" --check-fts5

codesign --force --deep --sign "${codesign_identity}" "${bundle_copy}"
# P136b (audit 2026-11-30): --deep must leave every nested part signed, the WebEngine helper
# QtWebEngineProcess.app included.
codesign --verify --deep --strict "${bundle_copy}"

# The packaged app must load its interface from the bundle alone, as in package-debian.sh. Its
# project, database and config go to a temp folder (AGENTS: HOME alone does not isolate). perl
# alarm stands in for timeout, which macOS does not ship.
smoke_root="$(mktemp -d)"
if ! QT_QPA_PLATFORM=offscreen perl -e 'alarm shift; exec @ARGV' 120 \
  "${bundle_copy}/Contents/MacOS/ssa_consulta_rapida" \
  --project-root "${smoke_root}" --db "${smoke_root}/missing.db" \
  --config-dir "${smoke_root}/config" --screenshot "${smoke_root}/start.png" \
  --screenshot-delay-ms 1000 >"${smoke_root}/start.log" 2>&1 ||
  [[ ! -s "${smoke_root}/start.png" ]]; then
  echo "The packaged app did not load its interface:" >&2
  cat "${smoke_root}/start.log" >&2
  rm -rf "${smoke_root}"
  exit 1
fi
rm -rf "${smoke_root}"

ditto -c -k --sequesterRsrc --keepParent "${bundle_copy}" "${staged_zip_path}"

if ! command -v hdiutil >/dev/null 2>&1; then
  echo "hdiutil not found. Cannot generate required macOS DMG artifact." >&2
  exit 1
fi
rm -rf "${dmg_stage_root}"
mkdir -p "${dmg_stage_root}"
cp -R "${bundle_copy}" "${dmg_stage_root}/"
ln -s /Applications "${dmg_stage_root}/Applications"
hdiutil create -volname "SSA Consulta Rapida Cpp" -srcfolder "${dmg_stage_root}" -ov -format UDZO "${staged_dmg_path}" >/dev/null
rm -rf "${dmg_stage_root}"
dmg_stage_root=""

cat > "${staged_artifact_root}/run-ssa_consulta_rapida.sh" <<'EOF_RUN'
#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
"${SCRIPT_DIR}/ssa_consulta_rapida.app/Contents/MacOS/ssa_consulta_rapida" "$@"
EOF_RUN
chmod +x "${staged_artifact_root}/run-ssa_consulta_rapida.sh"

rm -rf "${artifact_root}"
mv "${staged_artifact_root}" "${artifact_root}"
mv -f "${staged_zip_path}" "${zip_path}"
mv -f "${staged_dmg_path}" "${dmg_path}"
final_bundle="${artifact_root}/ssa_consulta_rapida.app"

package_set_latest_link "${dist_root}" "${artifact_name}"
package_set_latest_alias "${dist_root}" "latest.zip" "${artifact_name}.zip"
package_set_latest_alias "${dist_root}" "latest.dmg" "${artifact_name}.dmg"
package_set_latest_alias "${dist_root}" "latest-binary" "${artifact_name}/ssa_consulta_rapida.app/Contents/MacOS/ssa_consulta_rapida"
package_set_latest_alias "${dist_root}" "latest.app" "${artifact_name}/ssa_consulta_rapida.app"
package_set_latest_alias "${dist_root}" "latest-run.sh" "${artifact_name}/run-ssa_consulta_rapida.sh"

tagged_release="false"
if package_is_exact_release_tag "${repo_root}" "${version}"; then
  tagged_release="true"
fi
package_publish_final_artifact \
  "${zip_path}" "${final_root}" "${repo_name}.zip" \
  "${repo_name}-${version}.zip" "${tagged_release}"
package_publish_final_artifact \
  "${dmg_path}" "${final_root}" "${repo_name}.dmg" \
  "${repo_name}-${version}.dmg" "${tagged_release}"
package_publish_final_artifact \
  "${final_bundle}" "${final_root}" "${repo_name}.app" \
  "${repo_name}-${version}.app" "${tagged_release}"

cat <<EOF_REPORT
macOS artifacts generated:
  project_root: ${repo_root}
  version: ${version}
  preset: ${preset}
  architecture: ${arch}
  bundle: ${final_bundle}
  zip: ${zip_path}
  dmg: ${dmg_path}
  latest_zip: ${dist_root}/latest.zip
  latest_dmg: ${dist_root}/latest.dmg
  latest_binary: ${dist_root}/latest-binary
  latest_app: ${dist_root}/latest.app
  latest_run: ${dist_root}/latest-run.sh
  latest: ${dist_root}/latest
  final_root: ${final_root}
  tagged_release: ${tagged_release}
EOF_REPORT
