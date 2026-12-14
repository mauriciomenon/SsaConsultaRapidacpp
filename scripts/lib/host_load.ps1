# Power source and load of this Windows host, read before builds, packages and test runs.
# Owner 2026-12-14: on battery the machine is far slower (a GUI test went from about 200 s to past 540 s), and the
# owner wants to see it at once; the slow tests get their time limit from this state, never from a guessed constant.
# Dot-sourced by build-windows.ps1, package-windows.ps1 and lazy_scripts\test-windows.ps1.

function Get-HostLoad {
    # root/WMI BatteryStatus reports PowerOnline per battery; a desktop has none and is always on AC.
    $battery = Get-CimInstance -Namespace root/WMI -ClassName BatteryStatus -ErrorAction SilentlyContinue |
        Select-Object -First 1
    $charge = Get-CimInstance -ClassName Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
    $cpu = (Get-CimInstance -ClassName Win32_Processor | Measure-Object -Property LoadPercentage -Average).Average
    $os = Get-CimInstance -ClassName Win32_OperatingSystem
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
    $total = & ctest --test-dir $BuildDir -N 2>&1 | Select-String -Pattern 'Total Tests:\s*(\d+)' | Select-Object -First 1
    if ($total) { return [int]$total.Matches[0].Groups[1].Value }
    return 0
}

# Time limit of the slow GUI tests: the default CMake wrote (SSA_SLOW_TEST_TIMEOUT, the slowest measured Debug run
# with a 1.5 margin) scaled by the load. Battery adds 1.5 (measured: about 2.5 times slower), busy CPU up to 1,
# low memory 0.5.
function Get-SlowTestTimeout {
    param(
        [Parameter(Mandatory)] [int]$DefaultSeconds,
        [Parameter(Mandatory)] $Load,
        [double]$SpeedFactor = 1.0
    )
    $batteryExtra = 1.5
    $lowMemoryPercent = 15
    $lowMemoryExtra = 0.5
    $factor = 1.0 + $Load.CpuLoadPercent / 100.0
    if ($Load.OnBattery) { $factor += $batteryExtra }
    if ($Load.FreeMemoryPercent -lt $lowMemoryPercent) { $factor += $lowMemoryExtra }
    return [int][Math]::Ceiling($DefaultSeconds * [Math]::Max($factor, $SpeedFactor))
}

# Speed of this machine right now, measured, not guessed: the time of a short GUI test against its reference time.
# Windows CI Debug measured 5.1, 6.2 and 8.4 s for it while help_about took 255 s, 324 s and over 400 s, so the
# ratio follows the slow tests (a slow CI machine, battery, load). Never below 1.
function Measure-HostSpeedFactor {
    param([Parameter(Mandatory)] [string]$BuildDir)
    $referenceTest = 'ssa_qml_workflow_progress_dialog_tests'
    $referenceSeconds = 5.0
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $null = & ctest --test-dir $BuildDir -R "^$referenceTest$" 2>&1
    $watch.Stop()
    $factor = [Math]::Max(1.0, $watch.Elapsed.TotalSeconds / $referenceSeconds)
    Write-Host ("Velocidade medida: {0} levou {1:N1} s (referencia {2:N1} s), fator {3:N2}" -f `
        $referenceTest, $watch.Elapsed.TotalSeconds, $referenceSeconds, $factor)
    return $factor
}
