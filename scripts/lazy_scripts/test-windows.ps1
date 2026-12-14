[CmdletBinding()]
param(
    [string]$Preset = "dev",
    [string]$Arch = "",
    [string]$QtDir = "",
    [string]$QtSubdir = "",
    [ValidateSet("auto", "msvc", "llvm", "mingw", "llvm-mingw")]
    [string]$Toolchain = "auto",
    [string]$ProjectRoot = "",
    [string]$Label = "",
    [string]$Regex = "",
    [int]$SlowTestTimeout = 0,
    [string]$BuildDir = "",
    [string[]]$CtestExtraArgs = @(),
    [switch]$Help
)

# Runs the tests of an existing build. Owner 2026-12-14: the slow GUI tests have no fixed TIMEOUT in CMake;
# this script measures the machine (power source, CPU, free memory) and passes ctest --timeout, so a run on
# battery or on a busy machine is not reported as a hang. Without this script ctest uses the CMake default
# SSA_SLOW_TEST_TIMEOUT.

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = if ($ProjectRoot) { (Resolve-Path $ProjectRoot).Path } else { (Resolve-Path (Join-Path $scriptDir "..\..")).Path }

if ($Help) {
    Write-Output "Usage:"
    Write-Output "  .\scripts\lazy_scripts\test-windows.ps1 [-Preset <preset>] [-Label <ctest label regex>] [-Regex <test name regex>] [-SlowTestTimeout <seconds>] [-Toolchain ...] [-Arch ...] [-QtSubdir ...] [-Help]"
    Write-Output ""
    Write-Output "Runs ctest on the build of the preset (build it first with scripts\lazy_scripts\build-windows.ps1)."
    Write-Output "  -SlowTestTimeout  Optional. Time limit in seconds of the slow GUI tests. Default: the CMake default"
    Write-Output "                    scaled by the measured speed (a short reference test) and load (battery, CPU, memory)."
    Write-Output "  -BuildDir         Optional. Build folder to test instead of the one of the preset (CI)."
    Write-Output "  -CtestExtraArgs   Optional. More ctest arguments, for example -T Test (CI)."
    return
}

. (Join-Path $repoRoot "scripts\lib\windows_build_layout.ps1")
. (Join-Path $repoRoot "scripts\lib\host_load.ps1")

if ($BuildDir) {
    $buildDir = (Resolve-Path $BuildDir).Path
}
else {
    $layout = Resolve-WindowsBuildLayout -RepoRoot $repoRoot -Preset $Preset -Arch $Arch `
        -QtDir $QtDir -QtSubdir $QtSubdir -Toolchain $Toolchain
    $buildDir = $layout.BuildDir
}
$dartConfig = Join-Path $buildDir "DartConfiguration.tcl"

$load = Get-HostLoad
Write-HostLoadWarning -Load $load
if ((Get-ConfiguredTestCount -BuildDir $buildDir) -eq 0) {
    # Owner 2026-12-14: no tests is a framed warning, not a failure (the build is already a test).
    Write-NoTestsBanner -BuildDir $buildDir
    Write-Output "Build first with scripts\lazy_scripts\build-windows.ps1 -Preset $Preset, with SSA_BUILD_TESTS on."
    exit 0
}
$timeout = $SlowTestTimeout
if ($timeout -le 0) {
    $match = Select-String -Path $dartConfig -Pattern '^TimeOut:\s*(\d+)' | Select-Object -First 1
    if (-not $match) {
        throw "TimeOut missing from $dartConfig."
    }
    $timeout = Get-SlowTestTimeout -DefaultSeconds ([int]$match.Matches[0].Groups[1].Value) -Load $load `
        -SpeedFactor (Measure-HostSpeedFactor -BuildDir $buildDir)
}
Write-Host "Limite dos testes lentos de tela: $timeout s"

$ctestArgs = @("--test-dir", $buildDir, "--output-on-failure", "--no-tests=error", "--timeout", "$timeout")
if ($Label) { $ctestArgs += @("-L", $Label) }
if ($Regex) { $ctestArgs += @("-R", $Regex) }
$ctestArgs += $CtestExtraArgs
& ctest @ctestArgs
exit $LASTEXITCODE
