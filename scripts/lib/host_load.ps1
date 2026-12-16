# Power source and load of this Windows host, read before builds, packages and test runs.
# Owner 2026-12-14: on battery the machine is far slower (a GUI test went from about 200 s to past 540 s), and the
# owner wants to see it at once; the slow tests get their time limit from this state, never from a guessed constant.
# Dot-sourced by build-windows.ps1, package-windows.ps1 and lazy_scripts\test-windows.ps1.

function Get-HostLoad {
    try {
        # root/WMI BatteryStatus reports PowerOnline per battery; a desktop has none and is always on AC.
        $battery = Get-CimInstance -Namespace root/WMI -ClassName BatteryStatus -ErrorAction SilentlyContinue |
            Select-Object -First 1
        $charge = Get-CimInstance -ClassName Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
        $cpu = (Get-CimInstance -ClassName Win32_Processor -ErrorAction Stop |
            Measure-Object -Property LoadPercentage -Average).Average
        $os = Get-CimInstance -ClassName Win32_OperatingSystem -ErrorAction Stop
    }
    catch {
        # The state is only reported, so a host without CIM still builds and tests, with the reason on screen
        # (PR #19 review, cubic: an unavailable WMI aborted the build before compiling).
        Write-Warning "Estado da maquina indisponivel (CIM): $($_.Exception.Message)"
        return [pscustomobject]@{ OnBattery = $false; ChargePercent = $null; CpuLoadPercent = $null; FreeMemoryPercent = $null }
    }
    [pscustomobject]@{
        OnBattery         = $null -ne $battery -and -not $battery.PowerOnline
        ChargePercent     = if ($null -ne $charge) { [int]$charge.EstimatedChargeRemaining } else { $null }
        CpuLoadPercent    = [int]$cpu
        FreeMemoryPercent = [int](100 * $os.FreePhysicalMemory / $os.TotalVisibleMemorySize)
    }
}

function Write-HostLoadWarning {
    param([Parameter(Mandatory)] $Load)
    if ($Load.OnBattery) {
        Write-Warning ("NA BATERIA ({0}%): build, testes e pacote ficam bem mais lentos. Ligue o carregador antes de medir tempo." -f $Load.ChargePercent)
    }
    Write-Host ("Maquina: energia {0}, CPU {1}%, memoria livre {2}%" -f `
        $(if ($Load.OnBattery) { 'bateria' } else { 'tomada' }), $Load.CpuLoadPercent, $Load.FreeMemoryPercent)
}

# Owner 2026-12-14: a build with no tests configured is not a failure (building is already a test), but it must be
# impossible to miss: a framed warning at the start and again at the end of the run.
function Write-NoTestsBanner {
    param([Parameter(Mandatory)] [string]$BuildDir)
    $rule = '#' * 78
    Write-Warning $rule
    Write-Warning "##  NENHUM TESTE CONFIGURADO NESTE BUILD: SO O BUILD FOI CONFERIDO"
    Write-Warning "##  $BuildDir"
    Write-Warning "##  Confira SSA_BUILD_TESTS e a pasta do build antes de confiar no resultado."
    Write-Warning $rule
}

# Number of tests ctest lists for a build folder; 0 when the folder has no CTest configuration.
function Get-ConfiguredTestCount {
    param([Parameter(Mandatory)] [string]$BuildDir)
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir 'DartConfiguration.tcl'))) {
        return 0
    }
    # A failed listing is an error, not "no tests": it ran the suite as test-free and passed (PR #19 review, cubic).
    $listing = & ctest --test-dir $BuildDir -N 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "ctest -N failed for $BuildDir (exit $LASTEXITCODE)."
    }
    $total = $listing | Select-String -Pattern 'Total Tests:\s*(\d+)' | Select-Object -First 1
    if (-not $total) {
        throw "ctest -N printed no 'Total Tests:' line for $BuildDir."
    }
    return [int]$total.Matches[0].Groups[1].Value
}

# Speed of this machine right now, measured, not guessed, as a percent for SSA_TEST_SPEED_PERCENT (100 = factor 1):
# the faster of two runs of a short GUI test against its reference time. Windows CI Debug measured 5.1, 6.2 and
# 8.4 s for it while help_about took 255 s, 324 s and over 400 s, so the ratio follows the slow tests. External
# review on 2026-12-14: two runs (a cold first run inflates it), each with its own limit and exit code checked, a
# floor of 2.5 on battery (this notebook measured 2.5 times slower there: a conscious choice, so a battery run does
# not fail on a slow phase the short probe missed) and a ceiling of 3, so a bad sample never turns into an endless
# limit. Each slow test limit = its base in CMakeLists.txt times this factor.
function Measure-HostSpeedPercent {
    param(
        [Parameter(Mandatory)] [string]$BuildDir,
        [Parameter(Mandatory)] $Load
    )
    $referenceTest = 'ssa_qml_workflow_progress_dialog_tests'
    $referenceSeconds = 5.0
    $probeRuns = 2
    $batteryFloor = 2.5
    $ceiling = 3.0 # cmake/SsaSlowTestTimeouts.cmake.in rejects a percent above 300: change both together
    $percentScale = 100
    # The probe itself runs at the ceiling, so a slow machine is measured instead of killed by its own base limit.
    $env:SSA_TEST_SPEED_PERCENT = "$([int]($ceiling * $percentScale))"
    $best = [double]::MaxValue
    try {
        for ($run = 1; $run -le $probeRuns; $run++) {
            $watch = [Diagnostics.Stopwatch]::StartNew()
            $null = & ctest --test-dir $BuildDir -R "^$referenceTest$" --no-tests=error 2>&1
            $watch.Stop()
            if ($LASTEXITCODE -ne 0) {
                throw "The speed reference test $referenceTest failed (exit $LASTEXITCODE); fix it before the suite."
            }
            $best = [Math]::Min($best, $watch.Elapsed.TotalSeconds)
        }
    }
    finally {
        Remove-Item Env:SSA_TEST_SPEED_PERCENT
    }
    $percent = ConvertTo-HostSpeedPercent -BestSeconds $best -ReferenceSeconds $referenceSeconds `
        -OnBattery ([bool]$Load.OnBattery) -BatteryFloor $batteryFloor -Ceiling $ceiling
    Write-Host ("Velocidade medida: {0} levou {1:N1} s no melhor de {2} (referencia {3:N1} s), fator {4:N2}" -f `
        $referenceTest, $best, $probeRuns, $referenceSeconds, ($percent / $percentScale))
    return $percent
}

# The arithmetic of Measure-HostSpeedPercent, apart so tests/scripts/HostLoad.Tests.ps1 checks it (PR #19 review,
# cubic): factor = best / reference, at least 1, at least the floor on battery, at most the ceiling; percent rounded up.
function ConvertTo-HostSpeedPercent {
    param(
        [Parameter(Mandatory)] [double]$BestSeconds,
        [Parameter(Mandatory)] [double]$ReferenceSeconds,
        [Parameter(Mandatory)] [bool]$OnBattery,
        [Parameter(Mandatory)] [double]$BatteryFloor,
        [Parameter(Mandatory)] [double]$Ceiling
    )
    $factor = [Math]::Max(1.0, $BestSeconds / $ReferenceSeconds)
    if ($OnBattery) { $factor = [Math]::Max($factor, $BatteryFloor) }
    $factor = [Math]::Min($factor, $Ceiling)
    return [int][Math]::Ceiling($factor * 100)
}
