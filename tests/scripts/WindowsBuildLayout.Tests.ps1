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

    It "keeps every accepted preset inside its own folder" {
        $layout = Resolve-WindowsBuildLayout -RepoRoot $script:repoRoot -Preset "dev.local-1" -Arch amd64 -Toolchain msvc
        Split-Path -Leaf $layout.BuildDir | Should -Be "dev.local-1"
    }
}
