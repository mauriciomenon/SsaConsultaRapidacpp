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
    [ValidateRange(100, 300)]
    [int]$SpeedPercent = 0,
    [string]$BuildDir = "",
    [string[]]$CtestExtraArgs = @(),
    [ValidateRange(1, 64)]
    [int]$Jobs = [Math]::Max(2, [int]([Environment]::ProcessorCount / 2)),
    [switch]$Quick,
    [switch]$Help
)

# Runs the tests of an existing build. Owner 2026-12-14: the seven slow GUI tests have no fixed TIMEOUT. When the
# selection holds one of them, this script measures the speed of the machine (a short reference test run twice, a
# floor on battery) and passes it to ctest in
# SSA_TEST_SPEED_PERCENT; ctest multiplies each slow test base (CMakeLists.txt, SSA_SLOW_TEST_BASE_SECONDS) by it, through
# cmake/SsaSlowTestTimeouts.cmake.in. Without this script the factor is 1 and the bases apply. The same factor reaches
# the waits inside the GUI tests of SSA_MEASURED_WAIT_TESTS, whose TIMEOUT stays fixed (P194).

$ErrorActionPreference = "Stop"
# Owner 2026-12-14 (P167 (2)): two tests read real data; when the selection holds one of them, scripts/lib/real_data_tests.ps1
# points them at copies of the operational sheet and database of this host.
$realDataTests = 'derivadas import of a real SAM sheet|derivation engine reproduces the Python sync tables'
# The speed is measured with one test alone; beside other tests each one takes longer.
$sharedMachineFactor = 2
$maxPercent = 300 # the ceiling of scripts/lib/host_load.ps1 and cmake/SsaMeasuredSeconds.cmake
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = if ($ProjectRoot) { (Resolve-Path $ProjectRoot).Path } else { (Resolve-Path (Join-Path $scriptDir "..\..")).Path }

if ($Help) {
    Write-Output "Usage:"
    Write-Output "  .\scripts\lazy_scripts\test-windows.ps1 [-Preset <preset>] [-Label <ctest label regex>] [-Regex <test name regex>] [-SpeedPercent <percent>] [-BuildDir <dir>] [-CtestExtraArgs <args>] [-Jobs <count>] [-Quick] [-Toolchain ...] [-Arch ...] [-QtSubdir ...] [-Help]"
    Write-Output ""
    Write-Output "Runs ctest on the build of the preset (build it first with scripts\lazy_scripts\build-windows.ps1)."
    Write-Output "  -SpeedPercent     Optional, 100 to 300. Speed factor in percent for the slow GUI tests (100 = their base)."
    Write-Output "                    Default: measured with a short reference test, floor 250 on battery, ceiling 300."
    Write-Output "  -BuildDir         Optional. Build folder to test instead of the one of the preset (CI)."
    Write-Output "  -CtestExtraArgs   Optional. More ctest arguments, for example -T Test (CI)."
    Write-Output "  -Jobs             Optional. How many tests run at the same time. Default: half of the processors."
    Write-Output "  -Quick            Optional. Leaves out the slow GUI tests (a check for each change); the full"
    Write-Output "                    suite still runs before a push or a package."
    return
}

. (Join-Path $repoRoot "scripts\lib\windows_build_layout.ps1")
. (Join-Path $repoRoot "scripts\lib\host_load.ps1")
. (Join-Path $repoRoot "scripts\lib\real_data_tests.ps1")

if ($BuildDir) {
    $buildDir = (Resolve-Path $BuildDir).Path
}
else {
    $layout = Resolve-WindowsBuildLayout -RepoRoot $repoRoot -Preset $Preset -Arch $Arch `
        -QtDir $QtDir -QtSubdir $QtSubdir -Toolchain $Toolchain
    $buildDir = $layout.BuildDir
}

$load = Get-HostLoad
Write-HostLoadWarning -Load $load
if ((Get-ConfiguredTestCount -BuildDir $buildDir) -eq 0) {
    # Owner 2026-12-14: no tests is a framed warning, not a failure (the build is already a test).
    Write-NoTestsBanner -BuildDir $buildDir
    Write-Output "Build first with scripts\lazy_scripts\build-windows.ps1 -Preset $Preset, with SSA_BUILD_TESTS on."
    exit 0
}
$selection = @()
if ($Label) { $selection += @("-L", $Label) }
if ($Regex) { $selection += @("-R", $Regex) }

# Owner 2026-12-14: the measured limit is only for the long GUI tests. A selection without them runs at once, with no
# speed probe; every other test keeps its own TIMEOUT. The list comes from SSA_SLOW_TESTS (CMakeLists.txt).
# P194 (2026-12-24): a selection with a test of SSA_MEASURED_WAIT_TESTS (CMakeLists.txt) is measured too. Those tests
# keep their fixed TIMEOUT, but a wait inside them follows the measured speed (cmake/RunHermeticGuiSmoke.cmake,
# tests/smoke/MeasuredWait.h); the quick level holds them and ran without the measure, so on battery the base killed them.
$listDir = Join-Path $buildDir 'tests\slow_gui_timeouts'
$slowListPath = Join-Path $listDir 'slow_gui_tests.txt'
$measuredWaitListPath = Join-Path $listDir 'measured_wait_tests.txt'
foreach ($listPath in $slowListPath, $measuredWaitListPath) {
    if (-not (Test-Path -LiteralPath $listPath)) {
        throw "Missing $listPath; build again with scripts\lazy_scripts\build-windows.ps1 -Preset $Preset."
    }
}
$slowTests = @(Get-Content -LiteralPath $slowListPath)
$measuredWaitTests = @(Get-Content -LiteralPath $measuredWaitListPath)
if ($Quick) {
    # Owner 2026-12-17 (test levels: quick, the area, full): the quick level leaves out the slow GUI tests.
    # Measured 2026-12-17 on 8 processors (4 jobs): 611 tests in 151 s.
    # The pattern goes in its own variable: in @("-E", "a" + "b") the comma binds first.
    $slowPattern = "^(" + ($slowTests -join '|') + ")$"
    $selection += @("-E", $slowPattern)
}
# Only -Label, -Regex and -Quick decide what is measured: a selector inside -CtestExtraArgs (-R, -L, -E) is not seen
# here. Alone, it still gets the measure (every test is listed); beside -Label or -Regex it may select a GUI test that
# then runs on its base. Select the tests with -Label or -Regex.
$selected = & ctest --test-dir $buildDir -N @selection | Select-String -Pattern 'Test\s+#\d+: (.+?)\s*$' |
    ForEach-Object { $_.Matches[0].Groups[1].Value }
$slowSelected = @($selected | Where-Object { $_ -in $slowTests })
$measuredWaitSelected = @($selected | Where-Object { $_ -in $measuredWaitTests })
$percent = 0
if ($slowSelected.Count + $measuredWaitSelected.Count -eq 0) {
    Write-Output "Nenhum teste de tela que segue a velocidade medida nesta selecao: sem medicao de velocidade."
}
else {
    $percent = $SpeedPercent
    if ($percent -eq 0) {
        $percent = Measure-HostSpeedPercent -BuildDir $buildDir -Load $load
        if ($Jobs -gt 1) { $percent = [Math]::Min($maxPercent, $percent * $sharedMachineFactor) }
    }
    Write-Output "Limite dos $($slowSelected.Count) testes lentos de tela da selecao: base do CMakeLists.txt x $percent%"
    Write-Output "Esperas internas dos $($measuredWaitSelected.Count) testes de tela de limite fixo da selecao: base x $percent%"
}

$realDataVariables = @()
$ctestArgs = @("--test-dir", $buildDir, "--output-on-failure", "--no-tests=error", "-j", "$Jobs") + $selection + $CtestExtraArgs
# The factor lives only for this ctest: a plain ctest later in the same shell uses the bases again.
if ($percent -gt 0) { $env:SSA_TEST_SPEED_PERCENT = "$percent" }
# Without a console window (CI) QtTest logs to OutputDebugString and a failed Qt test prints nothing;
# this sends its log to stdout. Set only for this ctest, unless the caller already chose a value.
$setStderrLogging = -not $env:QT_FORCE_STDERR_LOGGING
if ($setStderrLogging) { $env:QT_FORCE_STDERR_LOGGING = "1" }
try {
    if ($selected -match $realDataTests) {
        $realDataVariables = @(Set-RealDataTestCopies -BuildDir $buildDir)
    }
    & ctest @ctestArgs
}
finally {
    Remove-Item Env:SSA_TEST_SPEED_PERCENT -ErrorAction SilentlyContinue
    if ($setStderrLogging) { Remove-Item Env:QT_FORCE_STDERR_LOGGING }
    foreach ($name in $realDataVariables) { Remove-Item "Env:$name" }
}
exit $LASTEXITCODE
