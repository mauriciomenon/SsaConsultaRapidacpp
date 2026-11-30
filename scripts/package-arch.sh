#!/usr/bin/env bash
set -euo pipefail

show_help() {
  cat <<'EOF'
Usage:
  ./scripts/package-arch.sh [--preset <preset>] [--arch <arch>] [--dist-dir <dir>] [--project-root <dir>] [--version <version>] [--skip-tests]

Build and package an Arch Linux (.pkg.tar.zst) release artifact.

Defaults:
  Preset: release
  Architecture: uname -m (x86_64 or aarch64)
  Artifact dir: dist/linux/<arch>/

Parameters:
  --preset <preset>
  --arch <arch>
  --dist-dir <dir>
  --project-root <dir>
  --version <version>
  --skip-tests

Generated files:
  - ssa_consulta_rapida-<version>-<arch>-linux.pkg.tar.zst
  - latest.pkg.tar.zst points to the newest package for this architecture
  - dist/linux/<arch>/ssa_consulta_rapida-<version>-<arch>-linux/ (extracted bundle)

Requirements (Arch/Artix host):
  - makepkg, zstd (pacman package)
  - Qt6 runtime, sqlite (same as build)
EOF
}

if [[ "${1-}" == "--help" || "${1-}" == "-h" ]]; then
  show_help
  exit 0
fi

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=scripts/lib/native_host_guard.sh
source "${script_dir}/lib/native_host_guard.sh"
entry_repo_root="$(cd "${script_dir}/.." && pwd -P)"
ssa_native_guard_repo "$entry_repo_root" || exit 1
ssa_native_guard_tool uname || exit 1
# shellcheck source=scripts/lib/package_common.sh
source "${script_dir}/lib/package_common.sh"
repo_root="$(package_repo_root_from_script "${BASH_SOURCE[0]}")"
preset="release"
version=""
run_tests="true"
arch="$(uname -m)"
dist_root=""

# Capturar args originais ANTES do parser consumi-los (para re-exec como builder).
SSA_ORIGINAL_ARGS=("$@")

while [[ $# -gt 0 ]]; do
  case "${1}" in
    --preset)
      preset="${2}"
      shift 2
      ;;
    --arch)
      arch="${2}"
      shift 2
      ;;
    --dist-dir)
      dist_root="${2}"
      shift 2
      ;;
    --project-root)
      repo_root="${2}"
      shift 2
      ;;
    --version)
      version="${2}"
      shift 2
      ;;
    --skip-tests)
      run_tests="false"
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
# Absolute, so the build_dir used inside "cd repo_root" below still points at the same tree.
repo_root="$(cd "${repo_root}" && pwd -P)" || exit 1

ssa_native_guard_repo "$repo_root" || exit 1
ssa_native_guard_tools cmake ctest rm mkdir cp chown || exit 1

if [[ -z "${dist_root}" ]]; then
  dist_root="${repo_root}/dist/linux/${arch}"
fi
ssa_native_guard_path "$dist_root" "$repo_root" || exit 1

if [[ -z "${version}" ]]; then
  version="$(package_project_version "${repo_root}")"
fi
if [[ -z "${version}" ]]; then
  echo "Could not read project version from ${repo_root}/CMakeLists.txt. Use --version to force a value." >&2
  exit 1
fi

if ! command -v makepkg >/dev/null 2>&1; then
  echo "makepkg not found. This script must run on an Arch/Artix host." >&2
  exit 1
fi
ssa_native_guard_tool makepkg || exit 1
if ! command -v zstd >/dev/null 2>&1; then
  echo "zstd not found. Install it (pacman -S zstd)." >&2
  exit 1
fi
ssa_native_guard_tool zstd || exit 1

# makepkg se recusa a rodar como root. Se somos root, re-executa este script
# como usuario builder nao-root, preservando o diretorio, os argumentos e as
# variaveis de ambiente relevantes (CMAKE_PREFIX_PATH, QT_DIR, PATH).
if [[ "$(id -u)" -eq 0 ]]; then
  if ! id builder >/dev/null 2>&1; then
    echo "Creating non-root builder user for makepkg." >&2
    useradd -m -s /bin/bash builder
  fi
  chown -R builder:builder "${repo_root}"
  # Passar args via variavel de ambiente para evitar problemas de quoting do
  # su -c "...". 'runuser -l' cria shell de login limpo, entao reexportamos
  # as vars necessarias explicitamente.
  # P114: each argument is shell-quoted and re-parsed by eval, so "/tmp/a b" stays one word.
  SSA_REEXEC_ARGS=""
  if ((${#SSA_ORIGINAL_ARGS[@]} > 0)); then
    SSA_REEXEC_ARGS="$(printf '%q ' "${SSA_ORIGINAL_ARGS[@]}")"
  fi
  export SSA_REEXEC_ARGS
  exec runuser -u builder -- env \
    CMAKE_PREFIX_PATH="${CMAKE_PREFIX_PATH-}" \
    QT_DIR="${QT_DIR-}" \
    PATH="${PATH}" \
    SSA_REEXEC_ARGS="${SSA_REEXEC_ARGS-}" \
    bash -lc "cd $(printf '%q' "${repo_root}") && eval \"bash $(printf '%q' "${BASH_SOURCE[0]}") \${SSA_REEXEC_ARGS}\""
fi

build_dir="${repo_root}/build/${preset}"
artifact_name="ssa_consulta_rapida-${version}-${arch}-linux"
artifact_root="${dist_root}/${artifact_name}"
pkg_path="${dist_root}/${artifact_name}.pkg.tar.zst"

"${repo_root}/tools/configure-dev.sh" "${preset}"
(cd "${repo_root}"
cmake --build "${build_dir}"
if [[ "${run_tests}" == "true" ]]; then
  ctest --test-dir "${build_dir}" --output-on-failure
fi)

binary="${build_dir}/ssa_consulta_rapida"
if [[ ! -x "${binary}" ]]; then
  echo "Binary not found: ${binary}" >&2
  exit 1
fi

# Build via a temporary PKGBUILD using makepkg, pointing at the freshly built
# binary so we produce a self-contained package without rebuilding from source.
pkgbuild_root="${build_dir}/_arch_stage"
rm -rf "${pkgbuild_root}"
# src/lib: package_copy_qt_resources writes the plugin and Qt WebEngine libraries there.
mkdir -p "${pkgbuild_root}/src/lib"
cp "${binary}" "${pkgbuild_root}/src/ssa_consulta_rapida"
cp "${repo_root}/THIRD_PARTY_NOTICES.md" "${pkgbuild_root}/src/"
cp "${repo_root}/docs/instalacao.txt" "${pkgbuild_root}/src/"
cp "${repo_root}/third_party/tinted-themes/LICENSE" \
  "${pkgbuild_root}/src/TINTED_SCHEMES_LICENSE.txt"
cp "${repo_root}/resources/app_icon.png" "${pkgbuild_root}/src/"
cp "${repo_root}/resources/app_icon.svg" "${pkgbuild_root}/src/"
cp "${repo_root}/resources/ssa-consulta-rapida.desktop" "${pkgbuild_root}/src/"
package_copy_runtime_libraries "${binary}" "${pkgbuild_root}/src/lib"
# Deploy de plugins Qt + imports QML (bundle autocontido).
package_copy_qt_resources "${binary}" "${pkgbuild_root}/src"

cat > "${pkgbuild_root}/PKGBUILD" <<EOF_PKGBUILD
# Maintainer: Mauricio Menon <mauriciomenon@users.noreply.github.com>
pkgname=ssa-consulta-rapida
pkgver=${version}
pkgrel=1
epoch=
pkgdesc="Consulta rapida de SSAs (ordens de servico)"
arch=('${arch}')
url="https://github.com/mauriciomenon/SSA_Consulta_Rapida_Cpp"
license=('MIT')
# Bundle autocontido em Qt/QML; depende das libs de sistema de display/font
# que os plugins Qt (xcb/wayland) carregam dinamicamente.
depends=('glibc' 'sqlite' 'libgl' 'libegl' 'libxkbcommon' 'dbus' 'fontconfig' 'freetype2')
makedepends=()
checkdepends=()
optdepends=()
provides=('ssa-consulta-rapida')
conflicts=()
replaces=()
backup=()
options=()
install=
changelog=
source=()
noextract=()
sha256sums=()
validpgpkeys=()

build() {
  return 0
}

package() {
  install -Dm0755 "\${srcdir}/ssa_consulta_rapida" "\${pkgdir}/usr/lib/ssa_consulta_rapida/bin/ssa_consulta_rapida"
  install -Dm0644 "\${srcdir}/instalacao.txt" "\${pkgdir}/usr/lib/ssa_consulta_rapida/bin/doc/instalacao.txt"
  # libexec, resources and translations exist only with the SAM tabs (Qt WebEngine); the
  # relocatable Qt looks for them beside lib/, as in the Debian package.
  for runtime_dir in lib plugins qml libexec resources translations; do
    if [[ -d "\${srcdir}/\${runtime_dir}" ]]; then
      cp -R "\${srcdir}/\${runtime_dir}" "\${pkgdir}/usr/lib/ssa_consulta_rapida/\${runtime_dir}"
    fi
  done
  install -d "\${pkgdir}/usr/bin"
  cat > "\${pkgdir}/usr/bin/ssa_consulta_rapida" <<'LAUNCHER'
#!/usr/bin/env bash
set -euo pipefail
APP_DIR="/usr/lib/ssa_consulta_rapida"
export LD_LIBRARY_PATH="\${APP_DIR}/lib\${LD_LIBRARY_PATH+:}\${LD_LIBRARY_PATH-}"
[[ -d "\${APP_DIR}/plugins" ]] && export QT_PLUGIN_PATH="\${APP_DIR}/plugins"
[[ -d "\${APP_DIR}/qml" ]] && export QML_IMPORT_PATH="\${APP_DIR}/qml" QML2_IMPORT_PATH="\${APP_DIR}/qml"
exec "\${APP_DIR}/bin/ssa_consulta_rapida" "\$@"
LAUNCHER
  chmod 0755 "\${pkgdir}/usr/bin/ssa_consulta_rapida"
  install -d "\${pkgdir}/usr/share/applications"
  install -Dm0644 "\${srcdir}/ssa-consulta-rapida.desktop" \
    "\${pkgdir}/usr/share/applications/ssa-consulta-rapida.desktop"
  install -Dm0644 "\${srcdir}/app_icon.png" \
    "\${pkgdir}/usr/share/icons/hicolor/512x512/apps/ssa-consulta-rapida.png"
  install -Dm0644 "\${srcdir}/app_icon.svg" \
    "\${pkgdir}/usr/share/icons/hicolor/scalable/apps/ssa-consulta-rapida.svg"
  install -Dm0644 "\${srcdir}/THIRD_PARTY_NOTICES.md" \
    "\${pkgdir}/usr/share/doc/ssa-consulta-rapida/THIRD_PARTY_NOTICES.md"
  install -Dm0644 "\${srcdir}/TINTED_SCHEMES_LICENSE.txt" \
    "\${pkgdir}/usr/share/licenses/ssa-consulta-rapida/TINTED_SCHEMES_LICENSE.txt"
}
EOF_PKGBUILD

(
  cd "${pkgbuild_root}"
  makepkg --syncdeps --noconfirm --skipinteg --skippgpcheck \
          --force --noextract --nocolor
)

# Locate the produced package inside the staging dir.
produced="$(find "${pkgbuild_root}" -maxdepth 1 -name 'ssa-consulta-rapida-*.pkg.tar.zst' -print -quit || true)"
if [[ -z "${produced}" || ! -f "${produced}" ]]; then
  echo "makepkg did not produce a package under ${pkgbuild_root}." >&2
  exit 1
fi

mkdir -p "${dist_root}"
rm -f "${pkg_path}"
cp "${produced}" "${pkg_path}"

# Keep an extracted copy of the installed tree for convenience.
rm -rf "${artifact_root}"
mkdir -p "${artifact_root}"
tar -C "${artifact_root}" -xf "${pkg_path}" usr share 2>/dev/null || \
  tar -C "${artifact_root}" -xf "${pkg_path}"

package_set_latest_link "${dist_root}" "${artifact_name}"
package_set_latest_alias "${dist_root}" "latest.pkg.tar.zst" "${artifact_name}.pkg.tar.zst"
package_set_latest_alias "${dist_root}" "latest-binary" \
  "${artifact_name}/usr/bin/ssa_consulta_rapida"

rm -rf "${pkgbuild_root}"

cat <<EOF_REPORT
Arch release artifacts generated:
  project_root: ${repo_root}
  version: ${version}
  preset: ${preset}
  architecture: ${arch}
  package: ${pkg_path}
  artifact_root: ${artifact_root}
  latest_pkg: ${dist_root}/latest.pkg.tar.zst
  latest_binary: ${dist_root}/latest-binary
  latest: ${dist_root}/latest
EOF_REPORT
