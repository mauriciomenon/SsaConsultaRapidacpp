#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck disable=SC1091
# shellcheck source=macos-paths.sh
source "${script_dir}/macos-paths.sh"

run_macos_app() {
  local project_root="${1}"
  local preset="${2}"
  local db_path="${3}"
  local config_dir="${4}"
  local screenshot="${5}"
  local launch_mode="${6:-open}"
  local runtime_dir="${7:-}"
  local executable
  executable="$(macos_app_executable "${project_root}" "${preset}")"

  if [[ ! -x "${executable}" ]]; then
    echo "Binary not found: ${executable}" >&2
    return 1
  fi

  print_macos_run_paths "${project_root}" "${preset}" "${db_path}" "${config_dir}" "${runtime_dir}" \
    "${screenshot}"

  local args=(--project-root "${project_root}" --db "${db_path}")
  if [[ -n "${config_dir}" ]]; then
    args+=(--config-dir "${config_dir}")
  fi

  case "${launch_mode}" in
    screenshot)
      if [[ -z "${screenshot}" ]]; then
        echo "Screenshot path is required in screenshot launch mode." >&2
        return 2
      fi
      QT_QPA_PLATFORM=offscreen "${executable}" "${args[@]}" --screenshot "${screenshot}"
      ;;
    open)
      "${executable}" "${args[@]}"
      ;;
    *)
      echo "Unknown macOS launch mode: ${launch_mode}" >&2
      return 2
      ;;
  esac
}

prepare_macos_build_dir() {
  local project_root="${1}"
  local preset="${2}"
  local clean_requested="${3}"
  local build_dir="${project_root}/build/${preset}"
  local configure_script="${project_root}/tools/configure-dev.sh"

  if [[ "${clean_requested}" == "true" ]]; then
    if [[ -e "${build_dir}/.ninja_lock" ]]; then
      echo "Build directory is in use; wait for the active Ninja build before cleaning: ${build_dir}" >&2
      return 1
    fi
    if ! rm -rf "${build_dir}"; then
      echo "Build directory cleanup failed; another process may have started using it: ${build_dir}" >&2
      return 1
    fi
    "${configure_script}" "${preset}"
  elif [[ ! -f "${build_dir}/CMakeCache.txt" ]]; then
    "${configure_script}" "${preset}"
  fi
}

run_macos_smoke_core() {
  local project_root="${1}"
  local preset="${2}"
  local db_path="${3}"
  local runtime_dir="${4}"
  local config_dir="${5}"
  local screenshot="${6}"
  local clean_requested="${7}"
  local preferences_src="${8}"
  local launch_mode="${9:-screenshot}"
  local allow_missing_db="${10:-false}"
  local source_db_exists="false"

  if [[ -f "${db_path}" ]]; then
    source_db_exists="true"
  elif [[ "${allow_missing_db}" != "true" ]]; then
    echo "Database file not found: ${db_path}" >&2
    return 1
  fi

  if ! rm -f "${screenshot}"; then
    echo "Unable to remove stale smoke screenshot: ${screenshot}" >&2
    return 1
  fi
  if [[ ! -f "${preferences_src}" ]]; then
    echo "Smoke preferences template not found: ${preferences_src}" >&2
    return 1
  fi

  if ! prepare_macos_build_dir "${project_root}" "${preset}" "${clean_requested}"; then
    echo "Smoke build preparation failed for preset: ${preset}" >&2
    return 1
  fi
  if ! (cd "${project_root}" && cmake --build "${project_root}/build/Darwin/native/${preset}"); then
    echo "Build failed for preset: ${preset}" >&2
    return 1
  fi
  if ! (cd "${project_root}" && ctest --test-dir "${project_root}/build/Darwin/native/${preset}" --output-on-failure); then
    echo "Tests failed for preset: ${preset}" >&2
    return 1
  fi

  if ! mkdir -p "${runtime_dir}" "${config_dir}"; then
    echo "Unable to create smoke runtime directories: ${runtime_dir}" >&2
    return 1
  fi
  if ! rm -f "${runtime_dir}/ssas.db"; then
    echo "Unable to remove stale smoke database: ${runtime_dir}/ssas.db" >&2
    return 1
  fi
  if [[ "${source_db_exists}" == "true" ]]; then
    if ! cp "${db_path}" "${runtime_dir}/ssas.db"; then
      echo "Unable to copy smoke database: ${db_path}" >&2
      return 1
    fi
  fi
  if ! cp "${preferences_src}" "${config_dir}/$(macos_preferences_filename)"; then
    echo "Unable to copy smoke preferences: ${preferences_src}" >&2
    return 1
  fi

  if [[ "${launch_mode}" == "open" ]]; then
    if ! run_macos_app "${project_root}" "${preset}" "${runtime_dir}/ssas.db" \
      "${config_dir}" "${screenshot}" "screenshot" "${runtime_dir}"; then
      echo "Offscreen smoke launch failed." >&2
      return 1
    fi
    if [[ ! -s "${screenshot}" ]]; then
      echo "Smoke screenshot was not produced: ${screenshot}" >&2
      return 1
    fi
  fi

  if ! run_macos_app "${project_root}" "${preset}" "${runtime_dir}/ssas.db" \
    "${config_dir}" "${screenshot}" "${launch_mode}" "${runtime_dir}"; then
    echo "macOS smoke launch failed in ${launch_mode} mode." >&2
    return 1
  fi
  if [[ "${launch_mode}" == "screenshot" && ! -s "${screenshot}" ]]; then
    echo "Smoke screenshot was not produced: ${screenshot}" >&2
    return 1
  fi
}
