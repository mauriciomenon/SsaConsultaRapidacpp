[CmdletBinding()]
param(
    [string]$Preset = "release",
    [switch]$Help,
    [string]$ProjectRoot = "",
    [string]$Arch = "",
    [string]$DistDir = "",
    [string]$Version = "",
    [string]$QtDir = "",
    [string]$QtRoot = "",
    [string]$QtSubdir = "",
    [ValidateSet("auto", "msvc", "llvm", "mingw", "llvm-mingw")]
    [string]$Toolchain = "auto",
    [switch]$SkipTests,
    [switch]$Release,
    [string[]]$CmakeExtraArgs = @()
)

$ErrorActionPreference = "Stop"

function Show-Help {
    [string]$helpText = @"
Usage:
  .\package-windows.ps1
  .\scripts\package-windows.ps1

Build and package Windows release artifacts.

SQLite prerequisite (vcpkg classic mode):
  vcpkg install sqlite3[fts5]:<x64-windows|arm64-windows>

Defaults:
  Preset: release
  Architecture: amd64 (x64-windows) or arm64
  Artifact dir: dist\windows\<arch>\<toolchain>\
  Required build output: build\w\<arch>\<toolchain>\<short qt-kit>\<short preset>\SsaConsultaRapida must exist
  (for example build\w\amd64\msvc\msvc22\rel).
  Optional parameters: -Preset, -ProjectRoot, -Arch, -DistDir, -Version,
    -Toolchain, -QtDir, -QtRoot, -QtSubdir
  Optional switch: -SkipTests
  Optional switch: -Release (stops before building unless the working tree is clean and HEAD is
    tag v<version>, so a release package always gets its releases\ folder, and after the build
    unless it has the SAM tabs, Qt WebEngine)

  Generated files:
  - final\<repo>-<version>-<commit>-windows-<arch>-<toolchain>.exe
  - final\<repo>-<version>-<commit>-windows-<arch>-<toolchain>-installer.exe
  - final\<repo>-<version>-<commit>-windows-<arch>-<toolchain>.zip
  - final\<repo>-<version>-<commit>-windows-<arch>-<toolchain>-standalone\<repo>-<version>-<commit>-windows-<arch>-<toolchain>.exe
  - releases\ contains immutable tagged delivery sets
  - current.json and previous.json identify complete releases
"@
    Write-Output $helpText
}

function Resolve-MakeNsisPath {
    $command = Get-Command "makensis.exe" -ErrorAction SilentlyContinue
    if ($command) {
        return $command.Source
    }

    $candidates = @()
    if ($env:NSIS_HOME) { $candidates += Join-Path $env:NSIS_HOME "makensis.exe" }
    if ($env:NSISDIR) { $candidates += Join-Path $env:NSISDIR "makensis.exe" }
    if ($env:ProgramFiles) { $candidates += Join-Path $env:ProgramFiles "NSIS\makensis.exe" }
    if (${env:ProgramFiles(x86)}) {
        $candidates += Join-Path ${env:ProgramFiles(x86)} "NSIS\makensis.exe"
    }
    $candidates += "C:\Tools\NSIS\makensis.exe"
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            return $candidate
        }
    }
    return $null
}

function Get-CMakeCacheValue {
    param(
        [Parameter(Mandatory)]
        [string]$CachePath,
        [Parameter(Mandatory)]
        [string]$Name
    )

    $line = Select-String -LiteralPath $CachePath -Pattern "^$([regex]::Escape($Name)):[^=]+=(.+)$" |
        Select-Object -First 1
    if ($line) {
        return $line.Matches[0].Groups[1].Value.Trim()
    }
    return ""
}

function Resolve-VisualCppRuntimeDirectory {
    param(
        [Parameter(Mandatory)]
        [string]$CachePath,
        [Parameter(Mandatory)]
        [ValidateSet("amd64", "arm64")]
        [string]$Architecture,
        [Parameter(Mandatory)]
        [ValidateSet("msvc", "llvm")]
        [string]$EffectiveToolchain
    )

    $compiler = Get-CMakeCacheValue -CachePath $CachePath -Name "CMAKE_CXX_COMPILER"
    $compilerLeaf = Split-Path $compiler.Replace('/', '\') -Leaf
    if ($EffectiveToolchain -eq "msvc") {
        if (-not $compilerLeaf.Equals("cl.exe", [StringComparison]::OrdinalIgnoreCase)) {
            throw "MSVC package requires CMAKE_CXX_COMPILER=cl.exe, found: $compiler"
        }
        $compilerMatch = [regex]::Match($compiler.Replace('/', '\'),
            '^(?<toolset>.+\\VC\\Tools\\MSVC\\[^\\]+)\\bin\\',
            [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
        if (-not $compilerMatch.Success) {
            throw "MSVC CMAKE_CXX_COMPILER is outside a Visual C++ toolset: $compiler"
        }
        $toolsetRoot = $compilerMatch.Groups['toolset'].Value
    } else {
        if (-not $compilerLeaf.Equals("clang-cl.exe", [StringComparison]::OrdinalIgnoreCase)) {
            throw "LLVM package requires CMAKE_CXX_COMPILER=clang-cl.exe, found: $compiler"
        }
        if (-not $env:VCToolsInstallDir) {
            throw "LLVM package requires VCToolsInstallDir from the active Developer Shell."
        }
        $toolsetRoot = $env:VCToolsInstallDir
    }

    $runtimeArchitecture = if ($Architecture -eq "amd64") { "x64" } else { "arm64" }
    $normalizedToolset = $toolsetRoot.Replace('/', '\').TrimEnd('\')
    $toolsetMatch = [regex]::Match($normalizedToolset,
        '^(?<vcRoot>.+\\VC)\\Tools\\MSVC\\(?<version>[^\\]+)$',
        [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
    if (-not $toolsetMatch.Success) {
        throw "Visual C++ toolset has an unsupported path: $toolsetRoot"
    }
    if ($EffectiveToolchain -eq "llvm") {
        if (-not $env:VCToolsVersion) {
            throw "LLVM package requires VCToolsVersion from the active Developer Shell."
        }
        if (-not $env:VCToolsVersion.Equals($toolsetMatch.Groups['version'].Value, [StringComparison]::OrdinalIgnoreCase)) {
            throw "Developer Shell VCToolsInstallDir and VCToolsVersion disagree."
        }
    }

    $runtimeDirectory = Join-Path $toolsetMatch.Groups['vcRoot'].Value `
        "Redist\MSVC\$($toolsetMatch.Groups['version'].Value)\$runtimeArchitecture"
    $crtDirectory = Get-ChildItem -LiteralPath $runtimeDirectory -Directory -Filter "Microsoft.VC*.CRT" `
        -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $crtDirectory) {
        throw "Matching Visual C++ runtime for the configured toolset was not found: $runtimeDirectory"
    }
    # MSVC: the dumpbin beside the cl.exe that built the package, whatever the host.
    $dumpbinDirectory = if ($EffectiveToolchain -eq "msvc") {
        Split-Path $compiler.Replace('/', '\')
    } else {
        Join-Path $normalizedToolset "bin\Hostx64\$runtimeArchitecture"
    }
    $dumpbinPath = Join-Path $dumpbinDirectory "dumpbin.exe"
    if (-not (Test-Path -LiteralPath $dumpbinPath -PathType Leaf)) {
        throw "dumpbin.exe for the configured Visual C++ toolset was not found: $dumpbinPath"
    }
    # VCRUNTIME140_1 holds the x64 FH4 exception handler; ARM64 builds never import it.
    $requiredImports = @("MSVCP140.dll", "MSVCP140_ATOMIC_WAIT.dll", "VCRUNTIME140.dll")
    if ($Architecture -eq "amd64") {
        $requiredImports += "VCRUNTIME140_1.dll"
    }
    return [PSCustomObject]@{
        CrtDirectory = $crtDirectory.FullName
        DumpbinPath = $dumpbinPath
        RequiredImports = $requiredImports
    }
}

function Copy-VisualCppRuntime {
    param(
        [Parameter(Mandatory)]
        [PSCustomObject]$Runtime,
        [Parameter(Mandatory)]
        [string]$Destination
    )

    $runtimeFiles = @(Get-ChildItem -LiteralPath $Runtime.CrtDirectory -File -Filter "*.dll")
    if ($runtimeFiles.Count -eq 0) {
        throw "Matching Visual C++ runtime contains no DLLs: $($Runtime.CrtDirectory)"
    }
    $debugRuntimeFiles = @($runtimeFiles | Where-Object { $_.Name -match '(?i)d\.dll$' })
    if ($debugRuntimeFiles.Count -gt 0) {
        throw "Matching Visual C++ runtime contains Debug DLLs: $($debugRuntimeFiles.Name -join ', ')"
    }
    Copy-Item -LiteralPath $runtimeFiles.FullName -Destination $Destination

    $missingRuntimeFiles = @($Runtime.RequiredImports | Where-Object {
            -not (Test-Path -LiteralPath (Join-Path $Destination $_) -PathType Leaf)
        })
    if ($missingRuntimeFiles.Count -gt 0) {
        throw "Matching Visual C++ runtime did not stage required DLLs: $($missingRuntimeFiles -join ', ')"
    }
    foreach ($runtimeFile in $runtimeFiles) {
        $stagedRuntimeFile = Join-Path $Destination $runtimeFile.Name
        $sourceHash = (Get-FileHash -LiteralPath $runtimeFile.FullName -Algorithm SHA256).Hash
        $stagedHash = (Get-FileHash -LiteralPath $stagedRuntimeFile -Algorithm SHA256).Hash
        if ($sourceHash -ne $stagedHash) {
            throw "Staged Visual C++ runtime hash mismatch: $($runtimeFile.Name)"
        }
    }
}

function Test-VisualCppRuntimeImport {
    param(
        [Parameter(Mandatory)]
        [PSCustomObject]$Runtime,
        [Parameter(Mandatory)]
        [string]$Executable
    )

    $imports = @(& $Runtime.DumpbinPath /imports $Executable 2>&1)
    if ($LASTEXITCODE -ne 0) {
        throw "dumpbin failed to inspect Windows runtime imports with exit code $LASTEXITCODE."
    }
    $importText = $imports -join "`n"
    $missingImports = @($Runtime.RequiredImports | Where-Object {
            $importText -notmatch "(?im)^\s*$([regex]::Escape($_))\s*$"
        })
    if ($missingImports.Count -gt 0) {
        throw "Executable is missing required Visual C++ runtime imports: $($missingImports -join ', ')"
    }
    $debugImports = @([regex]::Matches($importText, '(?im)^\s*(?:MSVCP|VCRUNTIME)[^\s]*D\.dll\s*$') |
            ForEach-Object { $_.Value.Trim() })
    if ($debugImports.Count -gt 0) {
        throw "Executable imports Debug Visual C++ runtime DLLs: $($debugImports -join ', ')"
    }
}

if ($Help) {
    Show-Help
    return
}

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = if ($ProjectRoot) { (Resolve-Path $ProjectRoot).Path } else { (Resolve-Path (Join-Path $scriptDir "..")).Path }
. (Join-Path $scriptDir 'lib\native_host_guard.ps1')
Assert-SsaWindowsHost -RepoRoot $repoRoot -ExpectedRoot (Get-SsaWindowsRepoRoot)
$commonHelpers = Join-Path $scriptDir "lib\package_common.ps1"
. $commonHelpers
. (Join-Path $scriptDir "lib\host_load.ps1")
. (Join-Path $scriptDir "lib\real_data_tests.ps1")

$preset = if ($Preset) { $Preset } else { "release" }
$buildScript = Join-Path $repoRoot "scripts\build-windows.ps1"
$version = Resolve-PackageVersion -RepoRoot $repoRoot -ExplicitVersion $Version
if ($version -notmatch '^[A-Za-z0-9._-]+$') {
    throw "Windows release version contains unsupported characters: $version"
}
# External audit 2026-11-30 (release lot ordered by the owner); design choice from the audit, not
# asked to the owner: the 0.9.105 package was built before HEAD was exactly the tag, so releases\
# stayed empty and only "tagged_release: False" at the end said so.
if ($Release -and -not (Test-ExactReleaseTag -RepoRoot $repoRoot -Version $version)) {
    throw "-Release needs a clean working tree with HEAD at tag v$version"
}
$arch = Resolve-WindowsArch -RequestedArch $Arch
$layout = Resolve-WindowsBuildLayout -RepoRoot $repoRoot -Preset $preset -Arch $arch `
    -QtDir $QtDir -QtSubdir $QtSubdir -Toolchain $Toolchain
$buildDir = $layout.BuildDir
$effectiveToolchain = $layout.EffectiveToolchain
$repoName = Split-Path $repoRoot -Leaf
$distRoot = if ($DistDir) { $DistDir } else { Join-Path $repoRoot "dist\windows" }
$artifactRoot = Join-Path (Join-Path $distRoot $arch) $effectiveToolchain
$stagingRoot = Join-Path $artifactRoot ".staging"
$runStage = Join-Path $stagingRoot "$PID-$([guid]::NewGuid().ToString('N').Substring(0, 8))"
$releaseStage = Join-Path $runStage "release"
$artifactDir = Join-Path $runStage "app"
$finalRoot = Join-Path $artifactRoot "final"
$portableNsiPath = Join-Path $runStage "$repoName-portable.nsi"
$installerNsiPath = Join-Path $runStage "$repoName-installer.nsi"
$makeNsisPath = Resolve-MakeNsisPath
if (-not $makeNsisPath) {
    throw "MakeNSIS not found. NSIS is required for the portable EXE and installer."
}

$buildParams = @{
    Preset = $preset
    ProjectRoot = $repoRoot
    Arch = $arch
    Toolchain = $effectiveToolchain
}
if ($QtDir) {
    $buildParams.QtDir = $QtDir
}
if ($QtRoot) {
    $buildParams.QtRoot = $QtRoot
}
if ($QtSubdir) {
    $buildParams.QtSubdir = $QtSubdir
}
if ($CmakeExtraArgs -and $CmakeExtraArgs.Count -gt 0) {
    $buildParams.CmakeExtraArgs = $CmakeExtraArgs
}
if ($SkipTests) {
    $buildParams.Target = "ssa_consulta_rapida"
}
# The package owns its build folder from the build to the cleanup in the finally below, so no other
# build or package deletes or rewrites it meanwhile; build-windows.ps1 reuses this lock.
$packageLockPath = [System.IO.Path]::GetFullPath("$buildDir.lock")
if ($global:SsaPackageBuildLock) {
    # Left by a run of this console stopped with Ctrl+C; it cannot be running now.
    $global:SsaPackageBuildLock.Dispose()
    $global:SsaPackageBuildLock = $null
}
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $packageLockPath) | Out-Null
try {
    $global:SsaPackageBuildLock = [System.IO.File]::Open($packageLockPath, 'OpenOrCreate', 'ReadWrite', 'None')
} catch {
    throw "Another build or package is running in $buildDir (lock $packageLockPath). Wait for it to finish."
}
try {
& $buildScript @buildParams
if ($LASTEXITCODE -ne 0) {
    throw "Windows build failed with exit code $LASTEXITCODE."
}
# External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the audit, not
# asked to the owner: a release package always has the SAM tabs; a Qt kit without WebEngine
# builds without them and only a CMake warning says so. Checked before the tests run.
if ($Release) {
    $releaseWebEngine = Get-CMakeCacheValue -CachePath (Join-Path $buildDir "CMakeCache.txt") -Name "Qt6WebEngineQuick_DIR"
    if (-not $releaseWebEngine -or $releaseWebEngine -match 'NOTFOUND$') {
        throw "-Release needs a build with the SAM tabs (Qt WebEngine), and this Qt kit has none"
    }
}
if ($SkipTests) {
    cmake --build $buildDir --target ssa_consulta_rapida_cli
    if ($LASTEXITCODE -ne 0) {
        throw "SQLite FTS5 probe build failed with exit code $LASTEXITCODE."
    }
}
& (Join-Path $buildDir 'ssa_consulta_rapida_cli.exe') --check-fts5
if ($LASTEXITCODE -ne 0) {
    throw "SQLite FTS5 trigram support is required. Install sqlite3[fts5] for the target vcpkg triplet."
}
$noTestsConfigured = $false
if (-not $SkipTests) {
    # The slow GUI tests take their limit from the machine state (scripts/lib/host_load.ps1).
    $load = Get-HostLoad
    Write-HostLoadWarning -Load $load
    $ctestArgs = @('--test-dir', $buildDir, '--output-on-failure')
    $realDataVariables = @()
    $noTestsConfigured = (Get-ConfiguredTestCount -BuildDir $buildDir) -eq 0
    if ($noTestsConfigured) {
        # Owner 2026-12-14: a build with no tests is not a failure (the build is already a test); a framed warning
        # shows now and again at the end. Until then an empty suite failed the package.
        Write-NoTestsBanner -BuildDir $buildDir
        $ctestArgs += '--no-tests=ignore'
    }
    else {
        # Each slow GUI test limit = its base in CMakeLists.txt times the measured speed (SSA_TEST_SPEED_PERCENT).
        $env:SSA_TEST_SPEED_PERCENT = "$(Measure-HostSpeedPercent -BuildDir $buildDir -Load $load)"
        $ctestArgs += '--no-tests=error'
    }
    # Without a console window a failed Qt test prints nothing, as in scripts/lazy_scripts/test-windows.ps1. Set only
    # for this ctest, unless the caller already chose a value.
    $setStderrLogging = -not $env:QT_FORCE_STDERR_LOGGING
    if ($setStderrLogging) { $env:QT_FORCE_STDERR_LOGGING = '1' }
    try {
        if (-not $noTestsConfigured) {
            # The two real-data tests also run on the build that is published (they skipped here until 2026-12-16).
            $realDataVariables = @(Set-RealDataTestCopies -BuildDir $buildDir)
        }
        ctest @ctestArgs
    }
    finally {
        # The factor lives only for this ctest: a plain ctest later in the same shell uses the bases again.
        Remove-Item Env:SSA_TEST_SPEED_PERCENT -ErrorAction SilentlyContinue
        if ($setStderrLogging) { Remove-Item Env:QT_FORCE_STDERR_LOGGING }
        foreach ($name in $realDataVariables) { Remove-Item "Env:$name" }
    }
    if ($LASTEXITCODE -ne 0) {
        throw "Windows tests failed with exit code $LASTEXITCODE."
    }
}

$commitSha = @(& git -C $repoRoot rev-parse --short HEAD) | Select-Object -First 1
if ($LASTEXITCODE -ne 0 -or -not $commitSha) {
    throw "Could not resolve Git commit for Windows release publication."
}
$commitSha = $commitSha.Trim()
$artifactName = "$repoName-$version-$commitSha-windows-$arch-$effectiveToolchain"
$zipPath = Join-Path $releaseStage "$artifactName.zip"
$installerPath = Join-Path $releaseStage "$artifactName-installer.exe"
$portableStagePath = Join-Path $releaseStage "$artifactName.exe"
$standaloneStagePath = Join-Path $releaseStage "$artifactName-standalone"
$standaloneExecutableName = "$artifactName.exe"

$binary = Join-Path $buildDir "ssa_consulta_rapida.exe"
if (-not (Test-Path $binary)) {
    throw "Binary not found after build: $binary"
}

New-Item -ItemType Directory -Path $artifactDir, $releaseStage -Force | Out-Null

Copy-Item $binary (Join-Path $artifactDir "ssa_consulta_rapida.exe")
$sqliteRuntime = Join-Path $buildDir "sqlite3.dll"
if (-not (Test-Path -LiteralPath $sqliteRuntime -PathType Leaf)) {
    throw "SQLite runtime not found after build: $sqliteRuntime"
}
Copy-Item $sqliteRuntime (Join-Path $artifactDir "sqlite3.dll")
Copy-Item (Join-Path $repoRoot "resources\app_icon.ico") (Join-Path $artifactDir "app_icon.ico")
Copy-Item (Join-Path $repoRoot "THIRD_PARTY_NOTICES.md") $artifactDir
# Help > Guia de instalacao opens this copy (AppPaths::installationGuidePath).
$guideDir = Join-Path $artifactDir "doc"
New-Item -ItemType Directory -Path $guideDir -Force | Out-Null
Copy-Item (Join-Path $repoRoot "docs/instalacao.txt") $guideDir
Copy-Item (Join-Path $repoRoot "third_party\tinted-themes\LICENSE") (Join-Path $artifactDir "TINTED_SCHEMES_LICENSE.txt")
# No database in the package, as on macOS and Debian: a data\ssas.db beside the
# executable would make its folder the project root, and the portable EXE runs from
# a cache folder that the next build deletes. The app uses %USERPROFILE%\.ssaconsultarapida.

$cmakeCache = Join-Path $buildDir "CMakeCache.txt"

# Resolver windeployqt da MESMA Qt usada no build (ler CMakeCache.txt Qt6_DIR),
# para evitar mismatch de versao entre as DLLs copiadas pelo windeployqt e o
# binario. Ordem: CMakeCache (verdade do build) -> Qt6_DIR -> QT_DIR -> PATH.
$qtBinDir = $null
# The cache records Qt6_DIR with any type (configure-dev passes it untyped, so it reads
# "Qt6_DIR:UNINITIALIZED="); a PATH:-only match missed it and windeployqt came from PATH.
$cacheQt6Dir = if (Test-Path $cmakeCache) { Get-CMakeCacheValue -CachePath $cmakeCache -Name "Qt6_DIR" } else { "" }
$buildQtVersion = ""
if ($cacheQt6Dir) {
    $cacheQtDir = (Split-Path (Split-Path (Split-Path $cacheQt6Dir)))
    if (-not (Test-Path -LiteralPath (Join-Path $cacheQtDir "bin\windeployqt.exe") -PathType Leaf)) {
        throw "The Qt used by the build has no windeployqt.exe: $cacheQtDir"
    }
    $qtBinDir = Join-Path $cacheQtDir "bin"
    # Qt 6.11 keeps the version in Qt6ConfigVersionImpl.cmake; older kits in Qt6ConfigVersion.cmake.
    $qtVersionLine = Get-ChildItem -LiteralPath $cacheQt6Dir -Filter "Qt6ConfigVersion*.cmake" -File |
        Select-String -Pattern 'set\(PACKAGE_VERSION "([0-9.]+)"\)' | Select-Object -First 1
    if (-not $qtVersionLine) {
        throw "Cannot read the Qt version of the build from $cacheQt6Dir"
    }
    $buildQtVersion = $qtVersionLine.Matches[0].Groups[1].Value
}
if (-not $qtBinDir -and (Test-Path Env:\Qt6_DIR)) {
    $qt6Dir = $env:Qt6_DIR
    # Qt6_DIR aponta para <prefix>/lib/cmake/Qt6 -> sobe 3 niveis.
    $qt6Prefix = (Split-Path (Split-Path (Split-Path $qt6Dir)))
    if (Test-Path (Join-Path $qt6Prefix "bin\windeployqt.exe")) {
        $qtBinDir = Join-Path $qt6Prefix "bin"
    }
}
if (-not $qtBinDir -and (Test-Path Env:\QT_DIR)) {
    $qtDir = $env:QT_DIR
    if (Test-Path (Join-Path $qtDir "bin\windeployqt.exe")) {
        $qtBinDir = Join-Path $qtDir "bin"
    }
}
if (-not $qtBinDir) {
    $commandCandidate = Get-Command "windeployqt.exe" -ErrorAction SilentlyContinue
    if ($commandCandidate) {
        $qtBinDir = (Split-Path $commandCandidate.Source)
    }
}

if ($qtBinDir -and (Test-Path (Join-Path $qtBinDir "windeployqt.exe"))) {
    $hasQtCore = $false
    $previousPath = $env:Path
    try {
        $env:Path = "$qtBinDir;$previousPath"
        $deployArgs = @((Join-Path $artifactDir "ssa_consulta_rapida.exe"))
        $qmlDir = Join-Path $buildDir "SsaConsultaRapida"
        if (-not (Test-Path $qmlDir)) {
            throw "Generated QML module not found: $qmlDir"
        }
        # The NMEA position plugin needs Qt6SerialPort, which is not shipped, so it never loads
        # (owner 2026-12-01: leave it out; the app uses no position source).
        $deployArgs = @("--no-compiler-runtime", "--exclude-plugins", "qtposition_nmea", "--qmldir", $qmlDir) + $deployArgs
        & (Join-Path $qtBinDir "windeployqt.exe") @deployArgs | Out-Null
        if ($LASTEXITCODE -ne 0) {
            throw "windeployqt failed with exit code $LASTEXITCODE."
        }
        $robocopy = Get-Command "robocopy.exe" -ErrorAction SilentlyContinue
        if (-not $robocopy) {
            throw "robocopy.exe not found. Cannot mirror QML resources efficiently."
        }
        $qmlArtifactDir = Join-Path $artifactDir "SsaConsultaRapida"
        New-Item -ItemType Directory -Path $qmlArtifactDir -Force | Out-Null
        # The dir map .qrc is a build input that names the build folder (the user's path on a
        # local build); the app embeds the module, so the package never needs it.
        & $robocopy.Source $qmlDir $qmlArtifactDir /MIR /XF "*_qml_module_dir_map.qrc" /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -gt 7) {
            throw "robocopy failed while mirroring QML resources with exit code $LASTEXITCODE."
        }
        $hasQtCore = [bool](Get-ChildItem -Path $artifactDir -Filter "Qt6Core*.dll" -File -ErrorAction SilentlyContinue)
        if (-not $hasQtCore) {
            throw "windeployqt did not copy Qt6Core runtime DLLs. Aborting package."
        }
        # The shipped Qt must be the Qt the build compiled and tested against.
        $deployedQtCore = Get-ChildItem -Path $artifactDir -Filter "Qt6Core*.dll" -File | Select-Object -First 1
        $deployedQtVersion = ([version]$deployedQtCore.VersionInfo.ProductVersion).ToString(3)
        if ($buildQtVersion -and $deployedQtVersion -ne $buildQtVersion) {
            throw "Packaged $($deployedQtCore.Name) is Qt $deployedQtVersion, but the build used Qt $buildQtVersion."
        }
        # P126: a build with Qt WebEngine (the SAM tabs) must ship its runtime, or the SAM tabs
        # fail to start on the user's machine.
        $webEngineDir = if (Test-Path $cmakeCache) { Get-CMakeCacheValue -CachePath $cmakeCache -Name "Qt6WebEngineQuick_DIR" } else { "" }
        if ($webEngineDir -and $webEngineDir -notmatch 'NOTFOUND$') {
            foreach ($required in @("Qt6WebEngineCore*.dll", "QtWebEngineProcess*.exe")) {
                if (-not (Get-ChildItem -Path $artifactDir -Filter $required -File -Recurse -ErrorAction SilentlyContinue)) {
                    throw "The build uses Qt WebEngine (SAM tabs), but windeployqt did not copy $required."
                }
            }
            # Where windeployqt puts the rest of the WebEngine runtime (checked on the 0.9.104
            # package); without it the SAM tabs fail to start or render without text.
            foreach ($required in @("resources\icudtl.dat", "resources\qtwebengine_resources*.pak",
                    "translations\qtwebengine_locales\*.pak", "qml\QtWebEngine\qmldir", "qml\QtWebChannel\qmldir")) {
                if (-not (Test-Path -Path (Join-Path $artifactDir $required) -PathType Leaf)) {
                    throw "The build uses Qt WebEngine (SAM tabs), but windeployqt did not copy $required."
                }
            }
        }
    }
    finally {
        $env:Path = $previousPath
    }
} else {
    throw "windeployqt.exe not found. Cannot generate a self contained Windows package."
}

if ($effectiveToolchain -eq "msvc" -or $effectiveToolchain -eq "llvm") {
    $visualCppRuntime = Resolve-VisualCppRuntimeDirectory -CachePath $cmakeCache -Architecture $arch `
        -EffectiveToolchain $effectiveToolchain
    Copy-VisualCppRuntime -Runtime $visualCppRuntime -Destination $artifactDir
    Test-VisualCppRuntimeImport -Runtime $visualCppRuntime -Executable (Join-Path $artifactDir "ssa_consulta_rapida.exe")
}

# The packaged app must load its interface from the package alone, as in package-debian.sh
# (2026-11-30: a missing QML import was found only by opening the package). The package ships only
# qwindows, so the offscreen plugin comes from the build Qt; a missing database is enough, and
# --project-root keeps the run out of the user's profile.
$hostArch = Resolve-WindowsArch
if ($arch -eq "arm64" -and $hostArch -ne "arm64") {
    Write-Warning "Start check of the packaged app skipped: an $hostArch host cannot run an arm64 executable."
} else {
    $offscreenPlugins = Join-Path (Split-Path $qtBinDir) "plugins\platforms"
    if (-not (Test-Path -LiteralPath (Join-Path $offscreenPlugins "qoffscreen.dll") -PathType Leaf)) {
        throw "The build Qt has no offscreen platform plugin for the start check: $offscreenPlugins"
    }
    $smokeRoot = Join-Path $runStage "smoke"
    $smokeImage = Join-Path $smokeRoot "start.png"
    $smokeLog = Join-Path $smokeRoot "start.log"
    New-Item -ItemType Directory -Path $smokeRoot -Force | Out-Null
    $previousPlatform = $env:QT_QPA_PLATFORM
    $previousPlatformPath = $env:QT_QPA_PLATFORM_PLUGIN_PATH
    try {
        $env:QT_QPA_PLATFORM = "offscreen"
        $env:QT_QPA_PLATFORM_PLUGIN_PATH = $offscreenPlugins
        $smoke = Start-Process -FilePath (Join-Path $artifactDir "ssa_consulta_rapida.exe") -PassThru -NoNewWindow `
            -RedirectStandardError $smokeLog -RedirectStandardOutput (Join-Path $smokeRoot "start.out") `
            -ArgumentList @("--project-root", "`"$smokeRoot`"", "--db", "`"$(Join-Path $smokeRoot 'missing.db')`"",
                "--screenshot", "`"$smokeImage`"", "--screenshot-delay-ms", "1000")
        # Reading Handle keeps the exit code available after WaitForExit (Windows PowerShell 5.1).
        $null = $smoke.Handle
        if (-not $smoke.WaitForExit(120000)) {
            $smoke.Kill()
            throw "The packaged app did not exit within 120 s in the start check."
        }
        if ($smoke.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $smokeImage -PathType Leaf) -or
            (Get-Item -LiteralPath $smokeImage).Length -eq 0) {
            throw "The packaged app did not load its interface (exit code $($smoke.ExitCode)):`n$(Get-Content -LiteralPath $smokeLog -Raw)"
        }
    }
    finally {
        $env:QT_QPA_PLATFORM = $previousPlatform
        $env:QT_QPA_PLATFORM_PLUGIN_PATH = $previousPlatformPath
    }
    Remove-Item -LiteralPath $smokeRoot -Recurse -Force
}

Set-Content -Path (Join-Path $artifactDir "run-ssa_consulta_rapida.bat") -Value '@echo off
setlocal
pushd "%~dp0"
ssa_consulta_rapida.exe %*
set "exitCode=%ERRORLEVEL%"
popd
exit /b %exitCode%' -Encoding UTF8

# The portable extracts into a folder named by the content of this build, never an older copy.
$manifestBytes = [Text.Encoding]::UTF8.GetBytes(((Get-ReleaseSha256Manifest -Root $artifactDir) -join "`n"))
$contentHash = (Get-FileHash -InputStream ([IO.MemoryStream]::new($manifestBytes)) -Algorithm SHA256).Hash
$portableNsisScript = Get-PortableNsisScript -ArtifactDir $artifactDir -OutFile $portableStagePath `
    -CacheRoot '$LOCALAPPDATA\SSAConsultaRapida\portable' `
    -ContentId "$version-$($contentHash.Substring(0, 16).ToLowerInvariant())"
Set-Content -Path $portableNsiPath -Value $portableNsisScript -Encoding UTF8
& $makeNsisPath $portableNsiPath | Out-Null
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $portableStagePath -PathType Leaf)) {
    throw "MakeNSIS failed to generate the portable executable: $portableStagePath"
}

$uninstallFileCommands = @(Get-ChildItem -LiteralPath $artifactDir -File -Recurse | ForEach-Object {
        $relativePath = $_.FullName.Substring($artifactDir.Length).TrimStart('\')
        'Delete "$INSTDIR\{0}"' -f $relativePath
    }) -join "`r`n"
$uninstallDirectoryCommands = @(Get-ChildItem -LiteralPath $artifactDir -Directory -Recurse |
    Sort-Object { $_.FullName.Length } -Descending |
    ForEach-Object {
        $relativePath = $_.FullName.Substring($artifactDir.Length).TrimStart('\')
        'RMDir "$INSTDIR\{0}"' -f $relativePath
    }) -join "`r`n"

$nsisScript = @"
!define APP_NAME "SSA Consulta Rapida"
!define APP_VERSION "$version"
!define APP_PUBLISHER "SSA Consulta Rapida"
!define APP_EXE "ssa_consulta_rapida.exe"
!define APP_DIR "$artifactDir"

Name "`${APP_NAME}"
OutFile "$installerPath"
InstallDir "`$PROGRAMFILES64\ssa-consulta-rapida-cpp"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles
Function un.onInit
SetRegView 64
ReadRegStr `$0 HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida" "InstallLocation"
StrCmp `$0 "`$INSTDIR" valid_install
MessageBox MB_ICONSTOP|MB_OK "Installer identity mismatch. Uninstall aborted."
Abort
valid_install:
FunctionEnd
Section
SetOutPath "`$INSTDIR"
File /r "$artifactDir\*.*"
CreateShortCut "`$DESKTOP\\`${APP_NAME}.lnk" "`$INSTDIR\\ssa_consulta_rapida.exe" "" "`$INSTDIR\\app_icon.ico"
WriteUninstaller "`$INSTDIR\\uninstall.exe"
SetRegView 64
WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida" "DisplayName" "`${APP_NAME}"
WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida" "DisplayVersion" "`${APP_VERSION}"
WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida" "Publisher" "`${APP_PUBLISHER}"
WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida" "DisplayIcon" "`$INSTDIR\\app_icon.ico"
WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida" "InstallLocation" "`$INSTDIR"
WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida" "UninstallString" '"`$INSTDIR\\uninstall.exe"'
SectionEnd
Section "Uninstall"
SetRegView 64
Delete "`$DESKTOP\\`${APP_NAME}.lnk"
$uninstallFileCommands
Delete "`$INSTDIR\\uninstall.exe"
DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\SSAConsultaRapida"
$uninstallDirectoryCommands
RMDir "`$INSTDIR"
SectionEnd
"@

if (-not $hasQtCore) {
    throw "Required Qt runtime DLLs were not staged for the installer."
}
Set-Content -Path $installerNsiPath -Value $nsisScript -Encoding UTF8
& $makeNsisPath $installerNsiPath | Out-Null
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $installerPath -PathType Leaf)) {
    throw "MakeNSIS failed to generate the installer: $installerPath"
}

New-Item -ItemType Directory -Path $standaloneStagePath -Force | Out-Null
$standaloneRuntimePath = Join-Path $standaloneStagePath "ssa_consulta_rapida.exe"
Copy-Item -Path (Join-Path $artifactDir "*") -Destination $standaloneStagePath -Recurse
Rename-Item -LiteralPath $standaloneRuntimePath `
    -NewName $standaloneExecutableName
Set-Content -LiteralPath (Join-Path $standaloneStagePath "README.txt") -Encoding UTF8 -Value @"
Native Windows executable. Run:
  .\$standaloneExecutableName --db <path-to-ssas.db>

The Qt, QML and SQLite runtime files must remain beside the executable.
"@

$zipSourceDir = Join-Path $runStage $artifactName
Rename-Item -LiteralPath $artifactDir -NewName $artifactName
$tarCommand = Get-Command "tar.exe" -ErrorAction SilentlyContinue
if (-not $tarCommand) {
    $tarCommand = Get-Command "tar" -ErrorAction SilentlyContinue
}
if (-not $tarCommand) {
    throw "tar.exe not found. Install Windows tar support or use a Developer PowerShell where tar.exe is available."
}
& $tarCommand.Source -a -c -f "$zipPath" -C "$runStage" $artifactName
if ($LASTEXITCODE -ne 0) {
    throw "tar failed to generate the Windows package with exit code $LASTEXITCODE."
}
if (-not (Test-Path -LiteralPath $zipSourceDir -PathType Container)) {
    throw "Windows ZIP source directory was not staged: $zipSourceDir"
}

$compilerLine = Select-String -LiteralPath $cmakeCache -Pattern '^CMAKE_CXX_COMPILER:[^=]+=(.+)$' |
    Select-Object -First 1
$linkerLine = Select-String -LiteralPath $cmakeCache -Pattern '^CMAKE_LINKER:[^=]+=(.+)$' |
    Select-Object -First 1
if (-not $compilerLine -or -not $linkerLine) {
    throw "CMake cache is missing the effective compiler or linker for the Windows package."
}
$compiler = $compilerLine.Matches[0].Groups[1].Value.Trim()
$linker = $linkerLine.Matches[0].Groups[1].Value.Trim()
# CMake keeps the compiler version in CMakeFiles/<cmake version>/CMakeCXXCompiler.cmake, not in the
# cache: the old cache lookup always left compilerVersion empty.
$compilerVersionLine = Get-ChildItem -LiteralPath (Join-Path $buildDir "CMakeFiles") -Filter "CMakeCXXCompiler.cmake" `
    -Recurse -Depth 1 -File -ErrorAction SilentlyContinue |
    Select-String -Pattern 'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"\)' | Select-Object -First 1
$compilerVersion = if ($compilerVersionLine) {
    $compilerVersionLine.Matches[0].Groups[1].Value.Trim()
} else {
    ""
}
# The tools that generated this tree, not whatever comes first in PATH (this machine has three
# CMakes and two Ninjas). An empty field would be a release record that proves nothing.
$cmakeVersion = @("MAJOR", "MINOR", "PATCH" | ForEach-Object {
        Get-CMakeCacheValue -CachePath $cmakeCache -Name "CMAKE_CACHE_$($_)_VERSION" }) -join "."
$ninjaProgram = Get-CMakeCacheValue -CachePath $cmakeCache -Name "CMAKE_MAKE_PROGRAM"
$ninjaVersion = if ($ninjaProgram -and (Test-Path -LiteralPath $ninjaProgram -PathType Leaf)) {
    "$(& $ninjaProgram --version)".Trim()
} else {
    ""
}
foreach ($field in @(@("compilerVersion", $compilerVersion), @("cmakeVersion", $cmakeVersion),
        @("ninjaVersion", $ninjaVersion), @("qtVersion", $buildQtVersion))) {
    if (-not $field[1] -or $field[1] -eq "..") {
        throw "Cannot read $($field[0]) from the build tree $buildDir; the release record would be incomplete."
    }
}
$taggedRelease = Test-ExactReleaseTag -RepoRoot $repoRoot -Version $version
Publish-WindowsReleaseSet -StageDir $releaseStage -DistRoot $artifactRoot `
    -Version $version -CommitSha $commitSha -RepoRoot $repoRoot -Platform "windows" `
    -Architecture $arch -Toolchain $effectiveToolchain -TaggedRelease $taggedRelease `
    -Preset $preset -QtKit $layout.QtKit -Compiler $compiler -CompilerVersion $compilerVersion -Linker $linker `
    -QtVersion $buildQtVersion -CMakeVersion $cmakeVersion -NinjaVersion $ninjaVersion
}
finally {
    Get-Item -LiteralPath $runStage -Force -ErrorAction SilentlyContinue |
        Remove-Item -Recurse -Force
    if ((Test-Path -LiteralPath $stagingRoot -PathType Container) -and
        -not (Get-ChildItem -LiteralPath $stagingRoot -Force | Select-Object -First 1)) {
        Remove-Item -LiteralPath $stagingRoot -Force
    }
    try {
        Get-Item -LiteralPath $buildDir -Force -ErrorAction SilentlyContinue |
            Remove-Item -Recurse -Force
    }
    finally {
        $global:SsaPackageBuildLock.Dispose()
        $global:SsaPackageBuildLock = $null
    }
}

Write-Output "Windows release artifacts generated:"
Write-Output "  project_root: $repoRoot"
Write-Output "  version: $version"
Write-Output "  preset: $preset"
Write-Output "  architecture: $arch"
Write-Output "  toolchain: $effectiveToolchain"
Write-Output "  package: $finalRoot\$artifactName.zip"
Write-Output "  portable: $finalRoot\$artifactName.exe"
Write-Output "  installer: $finalRoot\$artifactName-installer.exe"
Write-Output "  standalone: $finalRoot\$artifactName-standalone\$standaloneExecutableName"
Write-Output "  final_root: $finalRoot"
if ($taggedRelease) {
    Write-Output "  release: $artifactRoot\releases\$version-$commitSha-windows-$arch-$effectiveToolchain"
}
Write-Output "  current: $artifactRoot\current.json"
Write-Output "  tagged_release: $taggedRelease"
if ($noTestsConfigured) {
    Write-NoTestsBanner -BuildDir $buildDir
}
