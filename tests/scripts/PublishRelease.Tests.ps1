# Pester tests of the Windows release publication: the previous delivery survives a failed swap.
$ErrorActionPreference = "Stop"

# Build review 2026-11-11 (P76, Codex F01, Fable A1): when final\ could not be moved aside (the app
# open from it, antivirus), the rollback deleted final\ and current.json, the previous delivery.
Describe "Windows release publication" {
    BeforeAll {
        . (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/lib/package_common.ps1")
    }

    BeforeEach {
        $script:root = Join-Path (Get-PSDrive -Name TestDrive).Root ([guid]::NewGuid().ToString("N"))
        $script:dist = Join-Path $script:root "dist"
        $script:stage = Join-Path $script:root "stage"
        $standalone = Join-Path $script:stage "app-standalone"
        New-Item -ItemType Directory -Path $standalone, (Join-Path $script:dist "final") -Force | Out-Null
        foreach ($file in "app.exe", "app-installer.exe", "app.zip", "app-standalone/app.exe") {
            Set-Content -LiteralPath (Join-Path $script:stage $file) -Value "new $file"
        }
        Set-Content -LiteralPath (Join-Path $script:dist "final/old.dll") -Value "old dll"
        Set-Content -LiteralPath (Join-Path $script:dist "final/old.txt") -Value "old text"
        Set-Content -LiteralPath (Join-Path $script:dist "current.json") -Value '{"release":"old"}'
        $script:publish = @{
            StageDir = $script:stage; DistRoot = $script:dist; Version = "1.0.0"; CommitSha = "abc1234"
            RepoRoot = $script:root; Platform = "windows"; Architecture = "amd64"; Toolchain = "msvc"
            TaggedRelease = $false; Preset = "release"; QtKit = "msvc2022_64"; Compiler = "cl.exe"
            Linker = "link.exe"
        }
    }

    It "promotes the new set and keeps the old one as previous" {
        Publish-WindowsReleaseSet @script:publish

        Test-Path (Join-Path $script:dist "final/app.exe") | Should -BeTrue
        Test-Path (Join-Path $script:dist "previous/old.txt") | Should -BeTrue
    }

    It "keeps the previous delivery whole when final cannot be moved aside" {
        # Readable (so it can be copied to previous) but not deletable: the folder cannot be renamed.
        $held = [System.IO.File]::Open((Join-Path $script:dist "final/old.dll"), 'Open', 'Read', 'Read')
        try {
            { Publish-WindowsReleaseSet @script:publish } | Should -Throw
        }
        finally {
            $held.Dispose()
        }

        Get-Content -LiteralPath (Join-Path $script:dist "final/old.txt") | Should -Be "old text"
        Get-Content -LiteralPath (Join-Path $script:dist "current.json") | Should -Be '{"release":"old"}'
        Test-Path (Join-Path $script:dist "final/app.exe") | Should -BeFalse
    }

    It "keeps every file of final when the busy file sorts after the others" {
        # 2026-11-16: an app running from final\ made the rename fail; PowerShell Move-Item then
        # moved the files sorted before it and the cleanup deleted them (installer, release.json).
        Set-Content -LiteralPath (Join-Path $script:dist "final/zz-running.exe") -Value "running app"
        $held = [System.IO.File]::Open((Join-Path $script:dist "final/zz-running.exe"), 'Open', 'Read', 'Read')
        try {
            { Publish-WindowsReleaseSet @script:publish } | Should -Throw
        }
        finally {
            $held.Dispose()
        }

        Get-Content -LiteralPath (Join-Path $script:dist "final/old.dll") | Should -Be "old dll"
        Get-Content -LiteralPath (Join-Path $script:dist "final/old.txt") | Should -Be "old text"
        Get-Content -LiteralPath (Join-Path $script:dist "current.json") | Should -Be '{"release":"old"}'
        Test-Path (Join-Path $script:dist "final/app.exe") | Should -BeFalse
    }

    It "puts the previous delivery back when previous cannot be replaced after the swap" {
        # The new set is already in final\ when the old previous\ refuses to move: undo the swap.
        New-Item -ItemType Directory -Path (Join-Path $script:dist "previous") | Out-Null
        Set-Content -LiteralPath (Join-Path $script:dist "previous/older.txt") -Value "older text"
        Set-Content -LiteralPath (Join-Path $script:dist "previous.json") -Value '{"release":"older"}'
        $held = [System.IO.File]::Open((Join-Path $script:dist "previous/older.txt"), 'Open', 'Read', 'Read')
        try {
            { Publish-WindowsReleaseSet @script:publish } | Should -Throw
        }
        finally {
            $held.Dispose()
        }

        Get-Content -LiteralPath (Join-Path $script:dist "final/old.txt") | Should -Be "old text"
        Get-Content -LiteralPath (Join-Path $script:dist "current.json") | Should -Be '{"release":"old"}'
        Test-Path (Join-Path $script:dist "final/app.exe") | Should -BeFalse
        Get-Content -LiteralPath (Join-Path $script:dist "previous/older.txt") | Should -Be "older text"
        Get-Content -LiteralPath (Join-Path $script:dist "previous.json") | Should -Be '{"release":"older"}'
        @(Get-ChildItem -LiteralPath $script:dist -Force -Filter ".*-prior*").Count | Should -Be 0
    }
}
