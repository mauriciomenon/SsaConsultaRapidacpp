# Owner 2026-11-12: short folder names keep the qmlcache object paths under CMAKE_OBJECT_PATH_MAX
# (250); "build\windows\...\msvc2022_64\release" already reached 251. The arch is in the path,
# so msvc2022_64 and msvc2022_arm64 both become msvc22; release becomes rel.
function Get-ShortBuildName {
    param([string]$QtKit, [string]$Preset)

    $kit = $QtKit -replace '^msvc20(\d\d)_(64|arm64)$', 'msvc$1' -replace '^mingw_64$', 'mingw'
    $presetName = if ($Preset -eq "release") { "rel" } else { $Preset }
    return "$kit\$presetName"
}

function Resolve-WindowsArch {
    param([string]$RequestedArch = "")

    $arch = if ($RequestedArch) {
        $RequestedArch.ToLowerInvariant()
    } else {
        $primary = [Environment]::GetEnvironmentVariable("PROCESSOR_ARCHITECTURE")
        $wow = [Environment]::GetEnvironmentVariable("PROCESSOR_ARCHITEW6432")
        if ($primary -eq "ARM64" -or $wow -eq "ARM64") {
            "arm64"
        } elseif ($primary -eq "AMD64" -or $primary -eq "X64" -or $wow -eq "AMD64" -or $wow -eq "X64") {
            "amd64"
        } else {
            $primary
        }
    }

    if ($arch -eq "x64" -or $arch -eq "x86_64") {
        $arch = "amd64"
    }
    if ($arch -ne "amd64" -and $arch -ne "arm64") {
        throw "Unsupported architecture: $arch. Use amd64 or arm64."
    }
    return $arch
}

function Resolve-WindowsBuildLayout {
    param(
        [Parameter(Mandatory)]
        [string]$RepoRoot,
        [Parameter(Mandatory)]
        [string]$Preset,
        [string]$Arch = "",
        [string]$QtDir = "",
        [string]$QtSubdir = "",
        [ValidateSet("auto", "msvc", "llvm", "mingw", "llvm-mingw")]
        [string]$Toolchain = "auto"
    )

    $resolvedArch = Resolve-WindowsArch -RequestedArch $Arch
    $effectiveToolchain = if ($Toolchain -eq "auto") { "msvc" } else { $Toolchain }
    $toolchainKit = switch ($effectiveToolchain) {
        "msvc" {
            if ($resolvedArch -eq "arm64") { "msvc2022_arm64" } else { "msvc2022_64" }
        }
        "llvm" {
            if ($resolvedArch -eq "arm64") {
                throw "Toolchain 'llvm' is not available for Windows arm64."
            }
            "msvc2022_64"
        }
        "mingw" {
            if ($resolvedArch -eq "arm64") {
                throw "Toolchain 'mingw' is not available for Windows arm64."
            }
            "mingw_64"
        }
        "llvm-mingw" {
            throw "Toolchain 'llvm-mingw' is unsupported: its Qt libc++17 runtime lacks std::jthread. Use 'llvm' (clang-cl + lld-link) or 'msvc'."
        }
        default {
            if ($resolvedArch -eq "arm64") { "msvc2022_arm64" } else { "msvc2022_64" }
        }
    }
    $explicitQtKit = if ($QtSubdir) {
        $QtSubdir
    } elseif ($QtDir) {
        $normalizedQtDir = $QtDir.Trim().Trim('"').Trim("'").TrimEnd('\', '/')
        if ($normalizedQtDir -match '^(.*)[\\/]lib[\\/]cmake[\\/]Qt6$') {
            $normalizedQtDir = $matches[1]
        }
        Split-Path $normalizedQtDir -Leaf
    } else {
        ""
    }
    if ($Toolchain -ne "auto" -and $explicitQtKit -and $explicitQtKit -ne $toolchainKit) {
        throw "Toolchain '$effectiveToolchain' requires Qt kit '$toolchainKit', but '$explicitQtKit' was requested."
    }
    $qtKit = if ($explicitQtKit) { $explicitQtKit } else { $toolchainKit }

    # Both names become folder names that the build script deletes: "." and ".." would point at a
    # parent folder, so a name starts with a letter or digit.
    if ($Preset -notmatch '^[A-Za-z0-9][A-Za-z0-9_.-]*$') {
        throw "Invalid CMake preset name: $Preset"
    }
    if ($qtKit -notmatch '^[A-Za-z0-9][A-Za-z0-9_.-]*$') {
        throw "Invalid Qt kit name: $qtKit"
    }
    $qtKitIsArm64 = $qtKit -match '(?i)(^|_)arm64($|_)'
    if (($resolvedArch -eq "arm64" -and -not $qtKitIsArm64) -or
        ($resolvedArch -eq "amd64" -and $qtKitIsArm64)) {
        throw "Qt kit '$qtKit' is incompatible with Windows architecture '$resolvedArch'."
    }

    return [PSCustomObject]@{
        Arch = $resolvedArch
        QtKit = $qtKit
        RequestedToolchain = $Toolchain
        EffectiveToolchain = $effectiveToolchain
        BuildDir = Join-Path $RepoRoot "build\w\$resolvedArch\$effectiveToolchain\$(Get-ShortBuildName $qtKit $Preset)"
    }
}
