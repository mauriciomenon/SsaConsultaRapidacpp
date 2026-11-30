# Pester tests of the Windows build layout: preset name checks and the short build\w folder names.
$ErrorActionPreference = "Stop"

# Build review 2026-11-11 (Codex F04): "-Preset .." resolved the build folder to the parent of every
# preset (build\windows\amd64\msvc\<kit>), and the build script deletes that folder before CMake runs.
Describe "Windows build layout names" {
    BeforeAll {
        . (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/lib/windows_build_layout.ps1")
        $script:repoRoot = Join-Path (Get-PSDrive -Name TestDrive).Root "repo"
    }

    It "rejects the special folder name <Preset>" -TestCases @(
        @{ Preset = "." }, @{ Preset = ".." }, @{ Preset = ".hidden" }
    ) {
        param($Preset)
        { Resolve-WindowsBuildLayout -RepoRoot $script:repoRoot -Preset $Preset -Arch amd64 -Toolchain msvc } |
            Should -Throw "Invalid CMake preset name: $Preset"
    }

    # Owner 2026-11-12: short names keep the qmlcache object paths under CMAKE_OBJECT_PATH_MAX.
    It "builds <Arch> <Toolchain> <Preset> in build\w\<Expected>" -TestCases @(
        @{ Arch = "amd64"; Toolchain = "msvc"; Preset = "release"; Expected = "amd64\msvc\msvc22\rel" },
        @{ Arch = "amd64"; Toolchain = "llvm"; Preset = "release"; Expected = "amd64\llvm\msvc22\rel" },
        @{ Arch = "amd64"; Toolchain = "msvc"; Preset = "dev"; Expected = "amd64\msvc\msvc22\dev" },
        @{ Arch = "arm64"; Toolchain = "msvc"; Preset = "dev"; Expected = "arm64\msvc\msvc22\dev" }
    ) {
        param($Arch, $Toolchain, $Preset, $Expected)
        $layout = Resolve-WindowsBuildLayout -RepoRoot $script:repoRoot -Preset $Preset -Arch $Arch -Toolchain $Toolchain
        $layout.BuildDir | Should -Be (Join-Path $script:repoRoot "build\w\$Expected")
        $layout.QtKit | Should -Match '^msvc2022_(64|arm64)$'
    }

    It "keeps every accepted preset inside its own folder" {
        $layout = Resolve-WindowsBuildLayout -RepoRoot $script:repoRoot -Preset "dev.local-1" -Arch amd64 -Toolchain msvc
        Split-Path -Leaf $layout.BuildDir | Should -Be "dev.local-1"
    }
}
