[CmdletBinding()]
param(
    [string]$Preset = "dev",
    [string]$Arch = "",
    [string]$QtDir = "",
    [string]$QtRoot = "",
    [string]$QtSubdir = "",
    [ValidateSet("auto", "msvc", "llvm", "mingw", "llvm-mingw")]
    [string]$Toolchain = "auto",
    [string]$SQLiteRoot = "",
    [string]$ProjectRoot = "",
    [string]$Target = "",
    [string[]]$CmakeExtraArgs = @(),
    [switch]$ReuseBuild,
    [switch]$Help
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = if ($ProjectRoot) { (Resolve-Path $ProjectRoot).Path } else { (Resolve-Path (Join-Path $scriptDir "..")).Path }
. (Join-Path $scriptDir 'lib\native_host_guard.ps1')
Assert-SsaWindowsHost -RepoRoot $repoRoot -ExpectedRoot (Get-SsaWindowsRepoRoot)
$lazyBuildScript = (Resolve-Path (Join-Path $scriptDir "lazy_scripts\build-windows.ps1")).Path
$callerScript = if ($MyInvocation.ScriptName) {
    [IO.Path]::GetFullPath($MyInvocation.ScriptName)
} else {
    ""
}
if ($ReuseBuild -and
    -not $callerScript.Equals($lazyBuildScript, [StringComparison]::OrdinalIgnoreCase)) {
    throw "ReuseBuild is internal. Use scripts\lazy_scripts\build-windows.ps1."
}
. (Join-Path $scriptDir "lib\windows_build_layout.ps1")
. (Join-Path $scriptDir "lib\host_load.ps1")
# Owner 2026-12-14: say at once when the machine is on battery (builds and tests are far slower). Not for -Help.
if (-not $Help) {
    Write-HostLoadWarning -Load (Get-HostLoad)
}
$configureScript = Join-Path $repoRoot "tools\configure-dev.ps1"
$preset = if ($Preset) { $Preset } else { "dev" }
$layout = Resolve-WindowsBuildLayout -RepoRoot $repoRoot -Preset $preset -Arch $Arch `
    -QtDir $QtDir -QtSubdir $QtSubdir -Toolchain $Toolchain
$arch = $layout.Arch
$qtKit = $layout.QtKit
$effectiveToolchain = $layout.EffectiveToolchain
$buildDir = $layout.BuildDir
$cacheFile = Join-Path $buildDir "CMakeCache.txt"
$effectiveCmakeExtraArgs = @($CmakeExtraArgs | Where-Object { $_ })
$defaultTriplet = if ($arch -eq 'arm64') { 'arm64-windows' } else { 'x64-windows' }
$tripletPattern = if ($arch -eq 'arm64') { '^arm64-windows(?:-|$)' } else { '^x64-windows(?:-|$)' }
$tripletArguments = @($effectiveCmakeExtraArgs | Where-Object { $_ -match '^-DVCPKG_TARGET_TRIPLET=(.+)$' })
if ($tripletArguments.Count -gt 0) {
    $targetTriplet = $tripletArguments[-1].Substring($tripletArguments[-1].IndexOf('=') + 1)
    if ($targetTriplet -notmatch $tripletPattern) {
        throw "vcpkg triplet '$targetTriplet' is incompatible with Windows architecture '$arch'."
    }
} else {
    $targetTriplet = $defaultTriplet
    $effectiveCmakeExtraArgs += "-DVCPKG_TARGET_TRIPLET=$targetTriplet"
}

if ($Help) {
    Write-Output @"
Usage:
  .\scripts\build-windows.ps1

Build the Windows target (default preset: dev).

Defaults:
  Build mode: clean. Use scripts\lazy_scripts\build-windows.ps1 for incremental builds.
  Preset: dev
  Architecture: host architecture, or amd64 when Windows reports x64
  Qt kit: msvc2022_64 for amd64; msvc2022_arm64 for arm64
  Repository root: directory that contains this script.

Explicit options can be used through:
  .\scripts\build-windows.ps1 -Toolchain <auto|msvc|llvm|mingw|llvm-mingw> [-Arch <amd64|arm64>] [-Preset <preset>] [-QtDir <qt-dir>] [-QtRoot <root>] [-QtSubdir <kit>] [-SQLiteRoot <path>] [-Target <target>] [-CmakeExtraArgs <args>]

SQLite prerequisite (vcpkg classic mode):
  vcpkg install sqlite3[fts5]:<x64-windows|arm64-windows>

Toolchain examples:
  .\build-windows.ps1 -Toolchain mingw
  .\build-windows.ps1 -Toolchain llvm
  .\build-windows.ps1 -Toolchain msvc

Compiler and linker drivers:
  msvc: cl.exe + link.exe
  llvm: clang-cl.exe + lld-link.exe with the MSVC runtime and Qt msvc2022_64
  mingw: g++.exe + GNU ld.exe
  llvm-mingw: unsupported because the installed libc++17 lacks std::jthread
"@
    return
}

# One build per folder: a second build of the same folder (another console) stops here instead
# of linking against libraries the first one is rewriting (LNK1120 on 2026-11-11). The OS drops
# the lock with the process; a run stopped by Ctrl+C in this console is released by the next run
# in the same console, which cannot be concurrent with it.
$buildLockPath = [System.IO.Path]::GetFullPath("$buildDir.lock")
# package-windows.ps1 holds this folder's lock for its whole run and calls this script in the same
# process: reuse it instead of fighting for it.
$lockHeldByPackage = $global:SsaPackageBuildLock -and $global:SsaPackageBuildLock.Name -eq $buildLockPath
if (-not $lockHeldByPackage) {
    if ($global:SsaBuildLock -and $global:SsaBuildLock.Name -eq $buildLockPath) {
        $global:SsaBuildLock.Dispose()
        $global:SsaBuildLock = $null
    }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $buildLockPath) | Out-Null
    try {
        $global:SsaBuildLock = [System.IO.File]::Open($buildLockPath, 'OpenOrCreate', 'ReadWrite', 'None')
    } catch {
        throw "Another build is running in $buildDir (lock $buildLockPath). Wait for it to finish."
    }
}
trap {
    if ($global:SsaBuildLock) {
        $global:SsaBuildLock.Dispose()
        $global:SsaBuildLock = $null
    }
    break
}

$processPathExt = $env:PATHEXT -split ';'
if (-not ($processPathExt -contains '.EXE')) {
    $machinePathExt = [Environment]::GetEnvironmentVariable('PATHEXT', 'Machine')
    if (-not $machinePathExt -or -not (($machinePathExt -split ';') -contains '.EXE')) {
        throw 'PATHEXT does not contain .EXE in the process or Machine environment.'
    }
    $env:PATHEXT = $machinePathExt
}

$cmakeExecutable = $null
foreach ($pathEntry in ($env:Path -split ';')) {
    foreach ($cmakeName in @('cmake.exe', 'cmake.cmd')) {
        $candidate = Join-Path $pathEntry $cmakeName
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $cmakeExecutable = $candidate
            break
        }
    }
    if ($cmakeExecutable) {
        break
    }
}
if (-not $cmakeExecutable) {
    throw 'CMake was not found in PATH.'
}

if (-not $ReuseBuild) {
    # Nothing is deleted until CMake and the Qt this build would use are known to be usable: a failed
    # check keeps the previous build (build review 2026-11-11).
    # cmake.exe carries its version in the file resource; reading it runs nothing.
    $cmakeVersionText = "$((Get-Item -LiteralPath $cmakeExecutable).VersionInfo.FileVersion)"
    if ($cmakeVersionText -match '^(\d+\.\d+(\.\d+)?)' -and [version]$Matches[1] -lt [version]'3.25') {
        throw "CMake $($Matches[1]) is too old: 3.25 or newer is required (CMakePresets.json schema 6). Nothing was deleted."
    }
    $qtCheck = @{ QtSubdir = $qtKit }
    if ($QtDir) { $qtCheck.QtDir = $QtDir }
    if ($QtRoot) { $qtCheck.QtRoot = $QtRoot }
    & $configureScript @qtCheck -PrintQtSelection | Out-Null
    if (Test-Path -LiteralPath $buildDir -PathType Container) {
        Write-Output "Removing previous Windows build: $buildDir"
        Remove-Item -LiteralPath $buildDir -Recurse -Force
    }
}

$msvcKitSelected = $qtKit -like 'msvc*'
# cl.exe prints its /showIncludes notes in the Visual Studio UI language, while ninja only
# records header dependencies for the English prefix CMake detected (P45).
$env:VSLANG = '1033'

$cacheIsReusable = $false
if (Test-Path -LiteralPath $cacheFile -PathType Leaf) {
    $cacheDirectoryLine = Select-String -LiteralPath $cacheFile -Pattern '^CMAKE_CACHEFILE_DIR:INTERNAL=(.+)$' |
        Select-Object -First 1
    $generatorLine = Select-String -LiteralPath $cacheFile -Pattern '^CMAKE_GENERATOR:INTERNAL=(.+)$' |
        Select-Object -First 1
    $makeProgramLine = Select-String -LiteralPath $cacheFile -Pattern '^CMAKE_MAKE_PROGRAM:FILEPATH=(.+)$' |
        Select-Object -First 1
    if ($cacheDirectoryLine -and $generatorLine -and $makeProgramLine) {
        $cachedBuildDir = $cacheDirectoryLine.Matches[0].Groups[1].Value.Trim().Replace('\', '/')
        $expectedBuildDir = $buildDir.Replace('\', '/')
        $generator = $generatorLine.Matches[0].Groups[1].Value.Trim()
        $makeProgram = $makeProgramLine.Matches[0].Groups[1].Value.Trim()
        $cacheIsReusable = $cachedBuildDir.Equals($expectedBuildDir, [StringComparison]::OrdinalIgnoreCase) -and
            $generator -eq 'Ninja' -and $makeProgram -match '(?i)[\\/]ninja\.exe$' -and
            (Test-Path -LiteralPath (Join-Path $buildDir 'build.ninja') -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $buildDir 'CMakeFiles/rules.ninja') -PathType Leaf)
    }
}

if ($cacheIsReusable) {
    $cachedQtDirectoryLine = Select-String -LiteralPath $cacheFile -Pattern '^Qt6_DIR:[^=]+=(.+)$' |
        Select-Object -First 1
    $cachedQtDirectory = if ($cachedQtDirectoryLine) {
        $cachedQtDirectoryLine.Matches[0].Groups[1].Value.Trim().Replace('\', '/')
    } else {
        ''
    }
    $requestedQtMismatch = if ($QtDir) {
        $requestedQtPrefix = $QtDir.Replace('\', '/').TrimEnd('/')
        -not $cachedQtDirectory.StartsWith("$requestedQtPrefix/", [StringComparison]::OrdinalIgnoreCase)
    } else {
        $cachedQtDirectory -notmatch "(?i)/$([regex]::Escape($qtKit))/"
    }
    if ($requestedQtMismatch) {
        $cacheIsReusable = $false
    }
    # An uninstalled Qt (e.g. an old patch removed) cannot be reused: configure again instead of
    # failing later with missing Qt files.
    $cachedQtPrefix = if ($cachedQtDirectory) {
        Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $cachedQtDirectory))
    } else {
        ''
    }
    if ($cachedQtPrefix -and -not (Test-Path -LiteralPath $cachedQtPrefix -PathType Container)) {
        Write-Output "Cached Qt no longer exists, configuring again: $cachedQtPrefix"
        $cacheIsReusable = $false
    }
}
if ($cacheIsReusable) {
    $cachedTripletLine = Select-String -LiteralPath $cacheFile -Pattern '^VCPKG_TARGET_TRIPLET:[^=]+=(.+)$' |
        Select-Object -First 1
    $cachedTriplet = if ($cachedTripletLine) {
        $cachedTripletLine.Matches[0].Groups[1].Value.Trim()
    } else {
        ''
    }
    if (-not $cachedTriplet.Equals($targetTriplet, [StringComparison]::OrdinalIgnoreCase)) {
        $cacheIsReusable = $false
    }
}

# P201: an update of the Vulkan SDK removes the folder the cache names, and CMake then stops ("Qt6::Gui
# includes non-existent path"). Only those entries leave the cache, so the compiled objects stay valid.
$vulkanIsStale = $false
if ($cacheIsReusable) {
    $cachedVulkanLine = Select-String -LiteralPath $cacheFile -Pattern '^Vulkan_INCLUDE_DIR:[^=]+=(.+)$' |
        Select-Object -First 1
    if ($cachedVulkanLine) {
        $cachedVulkanInclude = $cachedVulkanLine.Matches[0].Groups[1].Value.Trim()
        $vulkanIsStale = $cachedVulkanInclude -notlike '*-NOTFOUND' -and
            -not (Test-Path -LiteralPath $cachedVulkanInclude -PathType Container)
    }
    if ($vulkanIsStale) {
        Write-Output "Cached Vulkan SDK no longer exists, looking for it again: $cachedVulkanInclude"
        $effectiveCmakeExtraArgs = @('-UVulkan_*') + $effectiveCmakeExtraArgs
    }
}

$expectedTargetArch = if ($arch -eq 'arm64') { 'arm64' } else { 'x64' }
$hostArch = Resolve-WindowsArch
$expectedHostArch = if ($hostArch -eq 'arm64') { 'arm64' } else { 'x64' }
# A cl.exe on PATH is not a Developer environment: LIB and INCLUDE come only from
# VsDevCmd, which records the host and target it set up in VSCMD_ARG_HOST_ARCH/TGT_ARCH.
# An emulated x64 shell on an ARM64 host is re-entered so the native compiler runs.
if ($msvcKitSelected -and ($env:VSCMD_ARG_TGT_ARCH -ne $expectedTargetArch -or
        $env:VSCMD_ARG_HOST_ARCH -ne $expectedHostArch)) {
    $devShellPattern = Join-Path $env:ProgramFiles 'Microsoft Visual Studio\*\*\Common7\Tools\Microsoft.VisualStudio.DevShell.dll'
    $devShellModule = Get-ChildItem -Path $devShellPattern -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1
    if (-not $devShellModule) {
        throw 'MSVC was selected, but the Visual Studio Developer PowerShell module was not found.'
    }
    $vsInstallPath = $devShellModule.Directory.Parent.Parent.FullName
    Import-Module $devShellModule.FullName -ErrorAction Stop
    $vsTargetArch = if ($arch -eq 'arm64') { 'arm64' } else { 'amd64' }
    # Use the native compiler: an ARM64 host would otherwise run the x64 one emulated.
    $vsHostArch = if ($hostArch -eq 'arm64') { 'arm64' } else { 'amd64' }
    $sdkBinaryArch = if ($arch -eq 'arm64') { 'arm64' } else { 'x64' }
    $windowsKitsBin = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    $completeSdk = Get-ChildItem -LiteralPath $windowsKitsBin -Directory -ErrorAction SilentlyContinue |
        Where-Object {
            $_.Name -match '^\d+\.\d+\.\d+\.\d+$' -and
            (Test-Path -LiteralPath (Join-Path $_.FullName "$sdkBinaryArch\mt.exe") -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $_.FullName "$sdkBinaryArch\midlrtmd.dll") -PathType Leaf)
        } |
        Sort-Object { [version]$_.Name } -Descending |
        Select-Object -First 1
    if (-not $completeSdk) {
        throw "MSVC was selected, but no complete Windows SDK with mt.exe and midlrtmd.dll was found."
    }
    Write-Output "Using Windows SDK: $($completeSdk.Name)"
    Enter-VsDevShell -VsInstallPath $vsInstallPath -SkipAutomaticLocation -Arch $vsTargetArch `
        -HostArch $vsHostArch -DevCmdArguments "-winsdk=$($completeSdk.Name)"
    if ($env:VSCMD_ARG_HOST_ARCH -ne $expectedHostArch -or $env:VSCMD_ARG_TGT_ARCH -ne $expectedTargetArch -or
        -not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
        throw "MSVC Developer environment initialization failed: host=$env:VSCMD_ARG_HOST_ARCH target=$env:VSCMD_ARG_TGT_ARCH"
    }
}

if ($effectiveToolchain -eq 'llvm') {
    $clangCl = Get-Command 'clang-cl.exe' -ErrorAction SilentlyContinue
    $lldLink = Get-Command 'lld-link.exe' -ErrorAction SilentlyContinue
    if (-not $clangCl -or -not $lldLink) {
        throw "LLVM was selected, but clang-cl.exe and lld-link.exe were not found after MSVC environment initialization."
    }

    $llvmBin = Split-Path -Parent $clangCl.Source
    $env:Path = "$llvmBin;$env:Path"
    $effectiveCmakeExtraArgs += @(
        "-DCMAKE_C_COMPILER=$($clangCl.Source)",
        "-DCMAKE_CXX_COMPILER=$($clangCl.Source)",
        "-DCMAKE_LINKER=$($lldLink.Source)",
        '-DCMAKE_C_FLAGS_INIT=-fuse-ld=lld',
        '-DCMAKE_CXX_FLAGS_INIT=-fuse-ld=lld'
    )
}

if ($msvcKitSelected -and $cacheIsReusable) {
    $requestedCompilerCommand = if ($effectiveToolchain -eq 'llvm') {
        $clangCl
    } else {
        Get-Command 'cl.exe' -ErrorAction SilentlyContinue
    }
    if (-not $requestedCompilerCommand) {
        throw "Compiler for Windows toolchain '$effectiveToolchain' was not found after MSVC environment initialization."
    }

    $cachedCompilerLine = Select-String -LiteralPath $cacheFile -Pattern '^CMAKE_CXX_COMPILER:[^=]+=(.+)$' |
        Select-Object -First 1
    $cachedCompiler = if ($cachedCompilerLine) {
        $cachedCompilerLine.Matches[0].Groups[1].Value.Trim().Replace('\', '/')
    } else {
        ''
    }
    $requestedCompiler = $requestedCompilerCommand.Source.Replace('\', '/')
    if (-not $cachedCompiler.Equals($requestedCompiler, [StringComparison]::OrdinalIgnoreCase)) {
        $cacheIsReusable = $false
    }
}

$configureParams = @{
    Preset = $preset
    BinaryDir = $buildDir
    QtSubdir = $qtKit
}
if ($QtDir) {
    $configureParams.QtDir = $QtDir
} elseif (-not $QtRoot -and $cacheIsReusable -and $cachedQtPrefix) {
    # Owner decision 2026-11-29: the Qt of a reusable cache stays until a new -QtDir or -QtRoot, so
    # an incremental "-Toolchain msvc" build keeps the explicitly configured Qt patch instead of
    # switching automatically.
    $configureParams.QtDir = $cachedQtPrefix
}
if ($QtRoot) { $configureParams.QtRoot = $QtRoot }
if ($SQLiteRoot) { $configureParams.SQLiteRoot = $SQLiteRoot }
if ((Test-Path -LiteralPath $cacheFile -PathType Leaf) -and -not $cacheIsReusable) {
    Write-Output "Refreshing foreign or stale CMake cache: $cacheFile"
    if ($effectiveCmakeExtraArgs -notcontains '--fresh') {
        $effectiveCmakeExtraArgs = @('--fresh') + $effectiveCmakeExtraArgs
    }
}
if ($effectiveCmakeExtraArgs.Count -gt 0) {
    $configureParams.CmakeExtraArgs = $effectiveCmakeExtraArgs
}

$configurationRequested = $QtDir -or $QtRoot -or $QtSubdir -or $Toolchain -ne "auto" -or $SQLiteRoot -or
    @($CmakeExtraArgs | Where-Object { $_ }).Count -gt 0
if ($configurationRequested -or $vulkanIsStale -or -not $cacheIsReusable) {
    & $configureScript @configureParams
    if (-not (Test-Path -LiteralPath $cacheFile -PathType Leaf)) {
        throw "CMake configuration did not produce expected cache: $cacheFile"
    }
}

$qtDirectoryLine = Select-String -LiteralPath $cacheFile -Pattern '^Qt6_DIR:[^=]+=(.+)$' |
    Select-Object -First 1
if ($qtDirectoryLine) {
    $qtCmakeDirectory = $qtDirectoryLine.Matches[0].Groups[1].Value.Trim()
    $qtPrefix = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $qtCmakeDirectory))
    $qtBin = Join-Path $qtPrefix 'bin'
    if (Test-Path -LiteralPath (Join-Path $qtBin 'Qt6Core.dll') -PathType Leaf) {
        $remainingPath = @($env:Path -split ';' | Where-Object {
                $_ -and -not $_.Equals($qtBin, [StringComparison]::OrdinalIgnoreCase)
            })
        $env:Path = (@($qtBin) + $remainingPath) -join ';'
    }
}

$sqliteLibraryLine = Select-String -LiteralPath $cacheFile -Pattern '^SQLite3_LIBRARY:[^=]+=(.+)$' |
    Select-Object -First 1
if ($sqliteLibraryLine) {
    $sqliteLibrary = $sqliteLibraryLine.Matches[0].Groups[1].Value.Trim()
    $sqliteRoot = Split-Path -Parent (Split-Path -Parent $sqliteLibrary)
    $sqliteBin = Join-Path $sqliteRoot 'bin'
    if (Test-Path -LiteralPath (Join-Path $sqliteBin 'sqlite3.dll') -PathType Leaf) {
        $remainingPath = @($env:Path -split ';' | Where-Object {
                $_ -and -not $_.Equals($sqliteBin, [StringComparison]::OrdinalIgnoreCase)
            })
        $env:Path = (@($sqliteBin) + $remainingPath) -join ';'
    }
}

$buildArgs = @("--build", $buildDir)
if ($Target) {
    $buildArgs += @("--target", $Target)
}
& $cmakeExecutable @buildArgs
if ($LASTEXITCODE -ne 0) {
    throw "CMake build failed with exit code $LASTEXITCODE."
}

$binary = Join-Path $buildDir "ssa_consulta_rapida.exe"
if ((-not $Target -or $Target -eq "ssa_consulta_rapida") -and
    (Test-Path -LiteralPath $binary -PathType Leaf)) {
    $commit = (& git.exe -C $repoRoot rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or -not $commit) {
        throw "Git did not return the commit used by the Windows build."
    }
    $binaryInfo = Get-Item -LiteralPath $binary
    $binaryHash = (Get-FileHash -LiteralPath $binary -Algorithm SHA256).Hash.ToLowerInvariant()
    $buildInfo = @(
        "BuildTimestamp=$([DateTimeOffset]::Now.ToString('yyyy-MM-ddTHH:mm:ss.fffzzz'))"
        "Commit=$commit"
        "Executable=$($binaryInfo.Name)"
        "ExecutableLastWriteTime=$($binaryInfo.LastWriteTime.ToString('yyyy-MM-ddTHH:mm:ss.fffzzz'))"
        "SHA256=$binaryHash"
        "Toolchain=$effectiveToolchain"
        "Architecture=$arch"
        "QtKit=$qtKit"
        "Preset=$preset"
        "Qt6Dir=$((Select-String -LiteralPath $cacheFile -Pattern '^Qt6_DIR:[^=]+=(.+)$' | Select-Object -First 1).Matches.Groups[1].Value)"
        # No "| Select-Object -First 1": in Windows PowerShell it stops cmake early and leaves
        # $LASTEXITCODE at -1 (9 of 10 runs, 2026-12-01), which package-windows.ps1 reads as a failed build.
        "CMakeVersion=$(((& $cmakeExecutable --version)[0] -replace '^cmake version\s+', '').Trim())"
    )
    $buildInfoPath = Join-Path $buildDir "BUILD_INFO.txt"
    $buildInfo | Set-Content -LiteralPath $buildInfoPath -Encoding utf8
    Write-Output "Windows build evidence: $buildInfoPath"
    $buildInfo | ForEach-Object { Write-Output "  $_" }
}
if ($global:SsaBuildLock) {
    $global:SsaBuildLock.Dispose()
    $global:SsaBuildLock = $null
}
