# Pester tests of make_clean.ps1: no cleaning while a build holds its lock.
$ErrorActionPreference = "Stop"

# Build review 2026-11-11 (Fable B3): make_clean deleted build\ while a build held its lock.
Describe "make_clean and running builds" {
    BeforeEach {
        $testRoot = (Get-PSDrive -Name TestDrive).Root
        $script:repoRoot = Join-Path $testRoot ([guid]::NewGuid().ToString("N"))
        $script:buildDir = Join-Path $script:repoRoot "build/w/amd64/msvc/msvc22/dev"
        New-Item -ItemType Directory -Path $script:buildDir, (Join-Path $script:repoRoot "scripts") -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $script:repoRoot "CMakePresets.json") -Value "{}"
        Set-Content -LiteralPath (Join-Path $script:repoRoot "scripts/make_clean.ps1") -Value ""
        Set-Content -LiteralPath (Join-Path $script:buildDir "build.ninja") -Value ""
        $script:cleanScript = Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/make_clean.ps1"
        $script:originalGuardTestRoot = $env:SSA_NATIVE_GUARD_TEST_ROOT
        $env:SSA_NATIVE_GUARD_TEST_ROOT = $testRoot
    }

    AfterEach {
        $env:SSA_NATIVE_GUARD_TEST_ROOT = $script:originalGuardTestRoot
    }

    It "refuses to clean while a build lock is held" {
        $held = [System.IO.File]::Open("$script:buildDir.lock", 'OpenOrCreate', 'ReadWrite', 'None')
        try {
            { & $script:cleanScript -ProjectRoot $script:repoRoot } | Should -Throw "A build is running*"
        }
        finally {
            $held.Dispose()
        }
        Test-Path -LiteralPath (Join-Path $script:buildDir "build.ninja") | Should -BeTrue
    }

    It "cleans when no lock is held" {
        Set-Content -LiteralPath "$script:buildDir.lock" -Value ""
        & $script:cleanScript -ProjectRoot $script:repoRoot | Out-Null
        Test-Path -LiteralPath (Join-Path $script:repoRoot "build") | Should -BeFalse
    }
}
