[CmdletBinding()]
param(
    [string]$ProjectRoot = "",
    [switch]$DryRun,
    [switch]$Help
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = if ($ProjectRoot) {
    (Resolve-Path $ProjectRoot).Path
} else {
    (Resolve-Path (Join-Path $scriptDir "..")).Path
}
. (Join-Path $scriptDir 'lib\native_host_guard.ps1')
Assert-SsaWindowsHost -RepoRoot $repoRoot -ExpectedRoot (Get-SsaWindowsRepoRoot)
$buildRoot = Join-Path $repoRoot "build"

if ($Help) {
    Write-Output @"
Usage:
  .\scripts\make_clean.ps1 [-DryRun] [-ProjectRoot <path>]
  .\make_clean.ps1 [-DryRun]

Remove generated CMake artifacts under <repo>\build.
Preserves .deps-cache, data, dist, packaging, config, and source files.
"@
    return
}

$presetFile = Join-Path $repoRoot "CMakePresets.json"
$cleanScript = Join-Path $repoRoot "scripts\make_clean.ps1"
if (-not (Test-Path -LiteralPath $presetFile -PathType Leaf) -or
    -not (Test-Path -LiteralPath $cleanScript -PathType Leaf)) {
    throw "ProjectRoot is not an SSA Consulta Rapida repository: $repoRoot"
}

if ($DryRun) {
    Write-Output "Would remove: $buildRoot"
    return
}

if (Test-Path -LiteralPath $buildRoot -PathType Container) {
    # A held "<buildDir>.lock" is a build or package running now: deleting under it breaks that run.
    foreach ($lock in @(Get-ChildItem -LiteralPath $buildRoot -Filter "*.lock" -File -Recurse -ErrorAction SilentlyContinue)) {
        try {
            [System.IO.File]::Open($lock.FullName, 'Open', 'ReadWrite', 'None').Dispose()
        } catch {
            throw "A build is running ($($lock.FullName)); clean after it finishes."
        }
    }
    Write-Output "Cleaning all CMake build artifacts: $buildRoot"
    Remove-Item -LiteralPath $buildRoot -Recurse -Force
} else {
    Write-Output "Skipping build cleanup: $buildRoot not present."
}
