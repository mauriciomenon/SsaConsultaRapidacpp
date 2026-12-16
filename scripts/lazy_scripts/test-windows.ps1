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
    [switch]$Help
)

# Runs the tests of an existing build. Owner 2026-12-14: the seven slow GUI tests have no fixed TIMEOUT. When the
# selection holds one of them, this script measures the speed of the machine (a short reference test run twice, a
# floor on battery) and passes it to ctest in
# SSA_TEST_SPEED_PERCENT; ctest multiplies each slow test base (CMakeLists.txt, SSA_SLOW_TEST_BASE_SECONDS) by it, through
# cmake/SsaSlowTestTimeouts.cmake.in. Without this script the factor is 1 and the bases apply.

$ErrorActionPreference = "Stop"
# Owner 2026-12-14 (P167 (2)): two tests read real data and skip unless these variables are set. This script points
# them at copies of the operational sheet and database of this host (never at the originals); a host without them
# (CI) skips the two tests and the script says so.
$realDataTests = 'derivadas import of a real SAM sheet|derivation engine reproduces the Python sync tables'
$operationalDir = Join-Path $HOME '.ssaconsultarapida'
$realSheetFilter = 'SSAs Derivadas e Relacionadas*.xlsx'
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = if ($ProjectRoot) { (Resolve-Path $ProjectRoot).Path } else { (Resolve-Path (Join-Path $scriptDir "..\..")).Path }

if ($Help) {
    Write-Output "Usage:"
    Write-Output "  .\scripts\lazy_scripts\test-windows.ps1 [-Preset <preset>] [-Label <ctest label regex>] [-Regex <test name regex>] [-SpeedPercent <percent>] [-BuildDir <dir>] [-CtestExtraArgs <args>] [-Toolchain ...] [-Arch ...] [-QtSubdir ...] [-Help]"
    Write-Output ""
    Write-Output "Runs ctest on the build of the preset (build it first with scripts\lazy_scripts\build-windows.ps1)."
    Write-Output "  -SpeedPercent     Optional, 100 to 300. Speed factor in percent for the slow GUI tests (100 = their base)."
    Write-Output "                    Default: measured with a short reference test, floor 250 on battery, ceiling 300."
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
$slowListPath = Join-Path $buildDir 'tests\slow_gui_timeouts\slow_gui_tests.txt'
if (-not (Test-Path -LiteralPath $slowListPath)) {
    throw "Missing $slowListPath; build again with scripts\lazy_scripts\build-windows.ps1 -Preset $Preset."
}
$slowTests = @(Get-Content -LiteralPath $slowListPath)
$selected = & ctest --test-dir $buildDir -N @selection | Select-String -Pattern 'Test\s+#\d+: (.+?)\s*$' |
    ForEach-Object { $_.Matches[0].Groups[1].Value }
$slowSelected = @($selected | Where-Object { $_ -in $slowTests })
$percent = 0
if ($slowSelected.Count -eq 0) {
    Write-Output "Nenhum teste lento de tela nesta selecao: sem medicao de velocidade."
}
else {
    $percent = if ($SpeedPercent -gt 0) { $SpeedPercent } else { Measure-HostSpeedPercent -BuildDir $buildDir -Load $load }
    Write-Output "Limite dos $($slowSelected.Count) testes lentos de tela da selecao: base do CMakeLists.txt x $percent%"
}

$realDataVariables = @()
if ($selected -match $realDataTests) {
    $copyDir = Join-Path $buildDir 'real_data'
    $sheetDir = Join-Path $operationalDir 'docs_entrada'
    $database = Join-Path $operationalDir 'data\ssas.db'
    if (-not $env:SSA_DERIVADAS_REAL_SHEET -and (Test-Path -LiteralPath $sheetDir)) {
        $sheet = Get-ChildItem -LiteralPath $sheetDir -Filter $realSheetFilter | Sort-Object LastWriteTime -Descending |
            Select-Object -First 1
        if ($sheet) {
            New-Item -ItemType Directory -Force -Path $copyDir | Out-Null
            $env:SSA_DERIVADAS_REAL_SHEET = Join-Path $copyDir 'derivadas.xlsx'
            Copy-Item -LiteralPath $sheet.FullName -Destination $env:SSA_DERIVADAS_REAL_SHEET -Force
            $realDataVariables += 'SSA_DERIVADAS_REAL_SHEET'
            Write-Output "Planilha real das derivadas: copia de $($sheet.FullName)"
        }
    }
    if (-not $env:SSA_DERIVADAS_EQUIVALENCE_DB -and (Test-Path -LiteralPath $database)) {
        New-Item -ItemType Directory -Force -Path $copyDir | Out-Null
        $databaseCopy = Join-Path $copyDir 'ssas.db'
        $source = Get-Item -LiteralPath $database
        $copy = if (Test-Path -LiteralPath $databaseCopy) { Get-Item -LiteralPath $databaseCopy }
        # A writer leaves a -wal or -journal file next to the database; a plain copy then misses or tears pages.
        $writing = (Test-Path -LiteralPath "$database-wal") -or (Test-Path -LiteralPath "$database-journal")
        $stale = -not $copy -or $copy.Length -ne $source.Length -or $copy.LastWriteTime -ne $source.LastWriteTime
        if ($stale -and -not $writing) {
            Copy-Item -LiteralPath $database -Destination $databaseCopy -Force
            if ((Get-Item -LiteralPath $database).LastWriteTime -ne $source.LastWriteTime) {
                Remove-Item -LiteralPath $databaseCopy
                Write-Warning "O banco $database mudou durante a copia; o teste de equivalencia se pula nesta rodada."
            }
        }
        elseif ($stale) {
            Write-Warning "O banco $database esta sendo gravado (arquivo -wal ou -journal); a copia anterior, se houver, vale."
        }
        if (Test-Path -LiteralPath $databaseCopy) {
            $env:SSA_DERIVADAS_EQUIVALENCE_DB = $databaseCopy
            $realDataVariables += 'SSA_DERIVADAS_EQUIVALENCE_DB'
            Write-Output "Banco real para a equivalencia das derivadas: copia de $database"
        }
    }
    foreach ($name in @('SSA_DERIVADAS_REAL_SHEET', 'SSA_DERIVADAS_EQUIVALENCE_DB')) {
        if (-not (Test-Path -LiteralPath "Env:$name")) {
            Write-Warning "$name sem valor: o teste com dados reais que depende dela se pula (dados procurados em $operationalDir)."
        }
    }
}

$ctestArgs = @("--test-dir", $buildDir, "--output-on-failure", "--no-tests=error") + $selection + $CtestExtraArgs
# The factor lives only for this ctest: a plain ctest later in the same shell uses the bases again.
if ($percent -gt 0) { $env:SSA_TEST_SPEED_PERCENT = "$percent" }
try {
    & ctest @ctestArgs
}
finally {
    Remove-Item Env:SSA_TEST_SPEED_PERCENT -ErrorAction SilentlyContinue
    foreach ($name in $realDataVariables) { Remove-Item "Env:$name" }
}
exit $LASTEXITCODE
