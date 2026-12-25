# Pester tests of the Windows package script: build failure, VC++ runtimes, release set publication.
$ErrorActionPreference = "Stop"

Describe "Windows package build failure" {
    BeforeEach {
        $script:originalGuardTestRoot = $env:SSA_NATIVE_GUARD_TEST_ROOT
        $env:SSA_NATIVE_GUARD_TEST_ROOT = (Get-PSDrive -Name TestDrive).Root
    }

    AfterEach {
        $env:SSA_NATIVE_GUARD_TEST_ROOT = $script:originalGuardTestRoot
    }

    It "keeps the NSIS source path short inside each transactional run" {
        $packageScript = Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/package-windows.ps1"
        $scriptText = Get-Content -LiteralPath $packageScript -Raw

        $scriptText | Should -Match ([regex]::Escape("ToString('N').Substring(0, 8)"))
        $scriptText | Should -Match ([regex]::Escape('$artifactDir = Join-Path $runStage "app"'))
    }

    It "aborts before cleaning a previous release when the build fails" {
        $testRoot = (Get-PSDrive -Name TestDrive).Root
        $repoRoot = Join-Path $testRoot "repo"
        $scriptsDir = Join-Path $repoRoot "scripts"
        $distDir = Join-Path $testRoot "dist"
        $artifactDir = Join-Path $distDir "amd64/repo-windows-amd64-1.2.3"
        $sentinel = Join-Path $artifactDir "previous-release.txt"
        $buildDir = Join-Path $repoRoot "build/w/amd64/msvc/msvc22/rel"
        $nsisDir = Join-Path $testRoot "nsis"
        $packageScript = Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/package-windows.ps1"
        $originalNsisHome = $env:NSIS_HOME

        New-Item -ItemType Directory -Path $scriptsDir, $artifactDir, $buildDir, $nsisDir -Force | Out-Null
        Copy-Item -LiteralPath $env:ComSpec -Destination (Join-Path $nsisDir "makensis.exe")
        $env:NSIS_HOME = $nsisDir
        Set-Content -LiteralPath $sentinel -Value "keep" -Encoding ASCII
        New-Item -ItemType File -Path (Join-Path $buildDir "ssa_consulta_rapida.exe"), (Join-Path $buildDir "sqlite3.dll") | Out-Null
@'
$global:LASTEXITCODE = 23
'@ | Set-Content -LiteralPath (Join-Path $scriptsDir "build-windows.ps1") -Encoding ASCII
        @'
placeholder
'@ | Set-Content -LiteralPath (Join-Path $repoRoot "CMakeLists.txt") -Encoding ASCII

        try {
            $failure = $null
            try {
                & $packageScript -ProjectRoot $repoRoot -Arch amd64 -DistDir $distDir -Version "1.2.3" -SkipTests
            }
            catch {
                $failure = $_
            }

            (Test-Path -LiteralPath $sentinel -PathType Leaf) | Should -BeTrue
            (Test-Path -LiteralPath $buildDir) | Should -BeFalse
            $failure.Exception.Message | Should -Match "build.*exit code 23"
        }
        finally {
            if ($null -eq $originalNsisHome) {
                Remove-Item Env:NSIS_HOME -ErrorAction SilentlyContinue
            }
            else {
                $env:NSIS_HOME = $originalNsisHome
            }
        }
    }

    It "stops a -Release run unless HEAD is exactly the version tag and the build has the SAM tabs" {
        # External audit 2026-11-30 (release lot ordered by the owner); Claude choice from the
        # audit, not asked to the owner: the 0.9.105 package was built off the tag and left
        # releases\ empty; the audit asked that a release package never come out without the SAM
        # tabs.
        $testRoot = (Get-PSDrive -Name TestDrive).Root
        $repoRoot = Join-Path $testRoot "release-repo"
        $nsisDir = Join-Path $testRoot "release-nsis"
        $buildMarker = Join-Path $testRoot "release-build-ran.txt"
        $buildDir = Join-Path $repoRoot "build/w/amd64/msvc/msvc22/rel"
        $packageScript = Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/package-windows.ps1"
        $originalNsisHome = $env:NSIS_HOME
        $originalFakeCache = $env:SSA_TEST_FAKE_CACHE
        New-Item -ItemType Directory -Path (Join-Path $repoRoot "scripts"), $nsisDir -Force | Out-Null
        Copy-Item -LiteralPath $env:ComSpec -Destination (Join-Path $nsisDir "makensis.exe")
        $env:NSIS_HOME = $nsisDir
        # The fake build leaves a marker and a CMake cache with the line the test sets.
        Set-Content -LiteralPath (Join-Path $repoRoot "scripts/build-windows.ps1") -Encoding ASCII -Value @"
Set-Content -LiteralPath '$buildMarker' -Value ran
New-Item -ItemType Directory -Force -Path '$buildDir' | Out-Null
Set-Content -LiteralPath '$buildDir\CMakeCache.txt' -Value `$env:SSA_TEST_FAKE_CACHE
`$global:LASTEXITCODE = 0
"@
        Set-Content -LiteralPath (Join-Path $repoRoot "CMakeLists.txt") -Value "placeholder" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $repoRoot ".gitignore") -Value "build/" -Encoding ASCII
        # Plumbing commit: no user hooks run, so the result does not depend on the machine.
        & git -C $repoRoot init -q
        & git -C $repoRoot add -A
        $tree = & git -C $repoRoot write-tree
        $commit = & git -C $repoRoot -c user.name=test -c user.email=test@example.invalid commit-tree $tree -m fixture
        & git -C $repoRoot update-ref HEAD $commit
        $run = { & $packageScript -ProjectRoot $repoRoot -Arch amd64 -DistDir (Join-Path $testRoot "release-dist") -Version "1.2.3" -SkipTests -Release }

        try {
            $run | Should -Throw -ExpectedMessage "-Release needs a clean working tree with HEAD at tag v1.2.3"
            (Test-Path -LiteralPath $buildMarker) | Should -BeFalse

            & git -C $repoRoot tag v1.2.3
            $env:SSA_TEST_FAKE_CACHE = "Qt6_DIR:PATH=C:/Qt/6.12.1/msvc2022_64/lib/cmake/Qt6"
            $run | Should -Throw -ExpectedMessage "-Release needs a build with the SAM tabs (Qt WebEngine), and this Qt kit has none"
            (Test-Path -LiteralPath $buildMarker) | Should -BeTrue

            # With WebEngine the run goes on (and stops later, at the fake build's missing tools).
            $env:SSA_TEST_FAKE_CACHE = "Qt6WebEngineQuick_DIR:PATH=C:/Qt/6.12.0/msvc2022_64/lib/cmake/Qt6WebEngineQuick"
            $later = $null
            try { & $run } catch { $later = $_.Exception.Message }
            $later | Should -Not -BeLike "-Release needs*"
        }
        finally {
            if ($null -eq $originalNsisHome) {
                Remove-Item Env:NSIS_HOME -ErrorAction SilentlyContinue
            }
            else {
                $env:NSIS_HOME = $originalNsisHome
            }
            if ($null -eq $originalFakeCache) {
                Remove-Item Env:SSA_TEST_FAKE_CACHE -ErrorAction SilentlyContinue
            }
            else {
                $env:SSA_TEST_FAKE_CACHE = $originalFakeCache
            }
        }
    }

    It "packages matching MSVC and LLVM runtimes from their authoritative toolsets" {
        $testRoot = (Get-PSDrive -Name TestDrive).Root
        $repoRoot = Join-Path $testRoot "repo"
        $scriptsDir = Join-Path $repoRoot "scripts"
        $buildDir = Join-Path $repoRoot "build/w/amd64/msvc/msvc22/rel"
        $llvmBuildDir = Join-Path $repoRoot "build/w/amd64/llvm/msvc22/rel"
        $qtPrefix = Join-Path $testRoot "Qt/6.11.1/msvc2022_64"
        $qtCmakeDir = Join-Path $qtPrefix "lib/cmake/Qt6"
        $qtBinDir = Join-Path $qtPrefix "bin"
        $nsisDir = Join-Path $testRoot "nsis"
        $packageScript = Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/package-windows.ps1"
        $originalNsisHome = $env:NSIS_HOME
        $originalPathExt = $env:PATHEXT
        $originalPath = $env:Path
        $originalVcToolsInstallDir = $env:VCToolsInstallDir
        $originalVcToolsVersion = $env:VCToolsVersion
        $fakeBin = Join-Path $testRoot "bin"
        $buildMarker = Join-Path $testRoot "build-arch.txt"
        $ctestLog = Join-Path $testRoot "ctest-called.txt"
        $toolsetVersion = "14.51.36231"
        $toolsetRoot = Join-Path $testRoot "Visual Studio/VC/Tools/MSVC/$toolsetVersion"
        $runtimeDir = Join-Path $testRoot "Visual Studio/VC/Redist/MSVC/$toolsetVersion/x64/Microsoft.VC145.CRT"

        New-Item -ItemType Directory -Path $scriptsDir, $buildDir, (Join-Path $buildDir "SsaConsultaRapida"), $qtBinDir, $nsisDir, $fakeBin, $runtimeDir,
            (Join-Path $repoRoot "data"), (Join-Path $repoRoot "resources"), (Join-Path $repoRoot "third_party/tinted-themes") -Force | Out-Null
        $fakeTool = Join-Path $fakeBin "package-tool.exe"
        # Owner decision 2026-11-11 (A): the package now checks the deployed Qt6Core.dll version against
        # the build's Qt, so the fake windeployqt copies this versioned tool as Qt6Core.dll.
        Add-Type -TypeDefinition @'
using System;
using System.IO;
[assembly: System.Reflection.AssemblyFileVersion("6.11.1.0")]
[assembly: System.Reflection.AssemblyInformationalVersion("6.11.1.0")]

public static class PackageTool
{
    public static int Main(string[] args)
    {
        var tool = Path.GetFileNameWithoutExtension(Environment.GetCommandLineArgs()[0]).ToLowerInvariant();
        if (tool == "ninja") {
            Console.WriteLine("1.12.1");
            return 0;
        }
        if (tool == "windeployqt") {
            if (args.Length == 0 || args[0] != "--no-compiler-runtime") return 13;
            var executable = args[args.Length - 1];
            File.Copy(System.Reflection.Assembly.GetExecutingAssembly().Location,
                      Path.Combine(Path.GetDirectoryName(executable), "Qt6Core.dll"), true);
            // 2026-11-30: extra deployed files (the Qt WebEngine runtime), relative to the executable.
            var deployFiles = Environment.GetEnvironmentVariable("SSA_TEST_DEPLOY_FILES");
            if (!String.IsNullOrEmpty(deployFiles)) {
                foreach (var relative in deployFiles.Split(';')) {
                    var target = Path.Combine(Path.GetDirectoryName(executable), relative);
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    File.WriteAllText(target, "");
                }
            }
            return 0;
        }
        if (tool == "ssa_consulta_rapida") {
            // 2026-11-30: the packaged app started by the package check; it records its platform
            // environment and writes the screenshot unless told to fail.
            var smokeLog = Environment.GetEnvironmentVariable("SSA_TEST_SMOKE_LOG");
            if (!String.IsNullOrEmpty(smokeLog)) {
                File.AppendAllText(smokeLog, Environment.GetEnvironmentVariable("QT_QPA_PLATFORM") + "|" +
                    Environment.GetEnvironmentVariable("QT_QPA_PLATFORM_PLUGIN_PATH") + Environment.NewLine);
            }
            if (Environment.GetEnvironmentVariable("SSA_TEST_SMOKE_FAIL") == "1") return 4;
            for (var index = 0; index + 1 < args.Length; index++) {
                if (args[index] != "--screenshot") continue;
                File.WriteAllText(args[index + 1], "png");
                return 0;
            }
            return 5;
        }
        if (args.Length > 0 && args[0] == "/imports") {
            Console.WriteLine("    MSVCP140.dll");
            Console.WriteLine("    MSVCP140_ATOMIC_WAIT.dll");
            Console.WriteLine("    VCRUNTIME140.dll");
            // ARM64 MSVC executables have no x64 FH4 import.
            if (Environment.GetEnvironmentVariable("SSA_TEST_IMPORT_ARCH") != "arm64") {
                Console.WriteLine("    VCRUNTIME140_1.dll");
            }
            return 0;
        }
        if (tool == "robocopy") {
            // Copies <source> into <target> and honors /XF; shortcut: only "*suffix" patterns,
            // the form the package script uses.
            var excluded = new System.Collections.Generic.List<string>();
            for (var index = 2; index + 1 < args.Length; index++) {
                if (args[index] == "/XF") excluded.Add(args[index + 1].TrimStart('*'));
            }
            foreach (var file in Directory.GetFiles(args[0], "*", SearchOption.AllDirectories)) {
                var name = Path.GetFileName(file);
                if (excluded.Exists(suffix => name.EndsWith(suffix, StringComparison.OrdinalIgnoreCase))) continue;
                var target = Path.Combine(args[1], file.Substring(args[0].Length).TrimStart('\\', '/'));
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                File.Copy(file, target, true);
            }
            return 1;
        }
        if (tool == "makensis") {
            foreach (var line in File.ReadAllLines(args[0])) {
                if (!line.StartsWith("OutFile \"", StringComparison.Ordinal)) continue;
                var output = line.Substring(9).TrimEnd('\"');
                Directory.CreateDirectory(Path.GetDirectoryName(output));
                File.WriteAllText(output, "nsis");
                return 0;
            }
            return 1;
        }
        if (tool == "tar") {
            for (var index = 0; index + 1 < args.Length; index++) {
                if (args[index] != "-f") continue;
                File.WriteAllText(args[index + 1], "zip");
                return 0;
            }
            return 1;
        }
        return 0;
    }
}
'@ -OutputAssembly $fakeTool -OutputType ConsoleApplication
        Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $nsisDir "makensis.exe")
        Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $qtBinDir "windeployqt.exe")
        Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $fakeBin "tar.exe")
        Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $fakeBin "robocopy.exe")
        # The package probes the CLI (--check-fts5), builds it under -SkipTests and reads the Qt version.
        Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $buildDir "ssa_consulta_rapida_cli.exe")
        Set-Content -LiteralPath (Join-Path $fakeBin "cmake.cmd") -Value "@exit /b 0" -Encoding ASCII
        # The release record reads compiler, CMake and Ninja versions from the build tree.
        $fakeNinja = Join-Path $fakeBin "ninja.exe"
        Copy-Item -LiteralPath $fakeTool -Destination $fakeNinja
        $addToolVersions = {
            param([string]$TreeDir)
            New-Item -ItemType Directory -Path (Join-Path $TreeDir "CMakeFiles/3.30.5") -Force | Out-Null
            Set-Content -LiteralPath (Join-Path $TreeDir "CMakeFiles/3.30.5/CMakeCXXCompiler.cmake") `
                -Value 'set(CMAKE_CXX_COMPILER_VERSION "19.51.36231.0")'
            Add-Content -LiteralPath (Join-Path $TreeDir "CMakeCache.txt") -Encoding ASCII -Value @(
                "CMAKE_CACHE_MAJOR_VERSION:INTERNAL=3", "CMAKE_CACHE_MINOR_VERSION:INTERNAL=30",
                "CMAKE_CACHE_PATCH_VERSION:INTERNAL=5", "CMAKE_MAKE_PROGRAM:FILEPATH=$($fakeNinja.Replace('\', '/'))")
        }
        foreach ($kitCmakeDir in @($qtCmakeDir, (Join-Path $testRoot "Qt/6.11.1/msvc2022_arm64/lib/cmake/Qt6"))) {
            New-Item -ItemType Directory -Path $kitCmakeDir -Force | Out-Null
            Set-Content -LiteralPath (Join-Path $kitCmakeDir "Qt6ConfigVersionImpl.cmake") -Value 'set(PACKAGE_VERSION "6.11.1")'
            # 2026-11-30: the start check of the packaged app takes the offscreen plugin from the build Qt.
            $kitPlatforms = Join-Path (Split-Path (Split-Path (Split-Path $kitCmakeDir))) "plugins/platforms"
            New-Item -ItemType Directory -Path $kitPlatforms -Force | Out-Null
            New-Item -ItemType File -Path (Join-Path $kitPlatforms "qoffscreen.dll") -Force | Out-Null
        }
        $dumpbinDir = Join-Path $toolsetRoot "bin/Hostx64/x64"
        New-Item -ItemType Directory -Path $dumpbinDir -Force | Out-Null
        Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $dumpbinDir "dumpbin.exe")
        $env:NSIS_HOME = $nsisDir
        $env:PATHEXT = [Environment]::GetEnvironmentVariable("PATHEXT", "Machine")
        $env:Path = "$fakeBin;$originalPath"
        New-Item -ItemType File -Path (Join-Path $buildDir "ssa_consulta_rapida.exe"), (Join-Path $buildDir "sqlite3.dll"), (Join-Path $repoRoot "data/ssas.db"),
            (Join-Path $repoRoot "resources/app_icon.ico"), (Join-Path $repoRoot "THIRD_PARTY_NOTICES.md"), (Join-Path $repoRoot "docs/instalacao.txt"),
            (Join-Path $repoRoot "third_party/tinted-themes/LICENSE") -Force | Out-Null
        # 2026-11-30: the package starts the packaged app, so the built app is the fake tool, not an empty file.
        Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $buildDir "ssa_consulta_rapida.exe") -Force
        $smokeLog = Join-Path $testRoot "smoke.log"
        $env:SSA_TEST_SMOKE_LOG = $smokeLog
        foreach ($runtimeFile in @("MSVCP140.dll", "MSVCP140_ATOMIC_WAIT.dll", "VCRUNTIME140.dll", "VCRUNTIME140_1.dll")) {
            New-Item -ItemType File -Path (Join-Path $runtimeDir $runtimeFile) | Out-Null
        }
        @(
            "Qt6_DIR:PATH=$($qtCmakeDir.Replace('\', '/'))"
            "CMAKE_CXX_COMPILER:FILEPATH=$($toolsetRoot.Replace('\', '/'))/bin/Hostx64/x64/cl.exe"
            "CMAKE_LINKER:FILEPATH=$($toolsetRoot.Replace('\', '/'))/bin/Hostx64/x64/link.exe"
        ) | Set-Content -LiteralPath (Join-Path $buildDir "CMakeCache.txt") -Encoding ASCII
        & $addToolVersions $buildDir
        # 2026-11-30: the QML module folder of the build ships, but not its dir map .qrc, which names
        # the build folder (the user's path on a local build).
        Set-Content -LiteralPath (Join-Path $buildDir "SsaConsultaRapida/qmldir") -Value "module SsaConsultaRapida" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $buildDir "SsaConsultaRapida/ssa_consulta_rapida_qml_module_dir_map.qrc") `
            -Value "<file>$($buildDir.Replace('\', '/'))/SsaConsultaRapida</file>" -Encoding ASCII
@'
param([string]$Arch)
Set-Content -LiteralPath $env:SSA_TEST_BUILD_ARCH -Value $Arch
$global:LASTEXITCODE = 0
'@ | Set-Content -LiteralPath (Join-Path $scriptsDir "build-windows.ps1") -Encoding ASCII
@'
@echo off
echo QT_FORCE_STDERR_LOGGING=%QT_FORCE_STDERR_LOGGING% %*>>"%SSA_TEST_CTEST_LOG%"
exit /b 0
'@ | Set-Content -LiteralPath (Join-Path $fakeBin "ctest.cmd") -Encoding ASCII
@'
@echo off
echo %* | findstr /C:"rev-parse" >nul
if not errorlevel 1 echo abc123def456
exit /b 0
'@ | Set-Content -LiteralPath (Join-Path $fakeBin "git.cmd") -Encoding ASCII
        $env:SSA_TEST_BUILD_ARCH = $buildMarker
        $env:SSA_TEST_CTEST_LOG = $ctestLog
        $originalStderrLogging = $env:QT_FORCE_STDERR_LOGGING
        Remove-Item Env:QT_FORCE_STDERR_LOGGING -ErrorAction SilentlyContinue

        try {
            $failure = $null
            try {
                & $packageScript -ProjectRoot $repoRoot -Arch amd64 -DistDir (Join-Path $testRoot "dist") -Version "1.2.3"
            }
            catch {
                $failure = $_
            }

            (Get-Content -LiteralPath $buildMarker) | Should -Be "amd64"
            (Get-Content -LiteralPath $ctestLog) | Should -Match ([regex]::Escape("--test-dir $buildDir"))
            # 2026-12-25: without a console a failed Qt test printed nothing; the variable lives only for the suite.
            $suiteRuns = @(Get-Content -LiteralPath $ctestLog | Where-Object { $_ -match "--output-on-failure" })
            $suiteRuns.Count | Should -Be 1
            $suiteRuns[0] | Should -Match "^QT_FORCE_STDERR_LOGGING=1 "
            $env:QT_FORCE_STDERR_LOGGING | Should -BeNullOrEmpty
            $failure | Should -BeNullOrEmpty
            $finalDir = Join-Path $testRoot "dist/amd64/msvc/final"
            foreach ($runtimeFile in @("MSVCP140.dll", "MSVCP140_ATOMIC_WAIT.dll", "VCRUNTIME140.dll", "VCRUNTIME140_1.dll")) {
                (Get-ChildItem -LiteralPath $finalDir -Filter $runtimeFile -File -Recurse).Count | Should -BeGreaterThan 0
            }
            (Test-Path -LiteralPath (Join-Path $testRoot "dist/amd64/.staging")) | Should -BeFalse
            # The workspace has data/ssas.db, but the package must not carry it.
            @(Get-ChildItem -LiteralPath $finalDir -Filter "ssas.db" -File -Recurse).Count | Should -Be 0
            @(Get-ChildItem -LiteralPath $finalDir -Filter "qmldir" -File -Recurse).Count | Should -BeGreaterThan 0
            @(Get-ChildItem -LiteralPath $finalDir -Filter "*_qml_module_dir_map.qrc" -File -Recurse).Count | Should -Be 0
            # 2026-11-30: the packaged app was started once, offscreen, with the build Qt platform plugins.
            $smokeRuns = @(Get-Content -LiteralPath $smokeLog)
            $smokeRuns.Count | Should -Be 1
            ($smokeRuns[0] -replace '/', '\') | Should -Be "offscreen|$(Join-Path $qtPrefix 'plugins\platforms')"

            $env:VCToolsInstallDir = $toolsetRoot
            Remove-Item Env:VCToolsVersion -ErrorAction SilentlyContinue
            New-Item -ItemType Directory -Path $llvmBuildDir, (Join-Path $llvmBuildDir "SsaConsultaRapida") -Force | Out-Null
            New-Item -ItemType File -Path (Join-Path $llvmBuildDir "ssa_consulta_rapida.exe"), (Join-Path $llvmBuildDir "sqlite3.dll") -Force | Out-Null
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $llvmBuildDir "ssa_consulta_rapida_cli.exe")
            @(
                "Qt6_DIR:PATH=$($qtCmakeDir.Replace('\', '/'))"
                "VCToolsInstallDir:PATH=C:/stale/VC/Tools/MSVC/14.52.00000"
                "CMAKE_CXX_COMPILER:FILEPATH=C:/LLVM/bin/clang-cl.exe"
                "CMAKE_LINKER:FILEPATH=C:/LLVM/bin/lld-link.exe"
            ) | Set-Content -LiteralPath (Join-Path $llvmBuildDir "CMakeCache.txt") -Encoding ASCII
            & $addToolVersions $llvmBuildDir
            {
                & $packageScript -ProjectRoot $repoRoot -Arch amd64 -Toolchain llvm -DistDir (Join-Path $testRoot "llvm-missing-version") -Version "1.2.3" -SkipTests
            } | Should -Throw -ExpectedMessage "*requires VCToolsVersion*"
            (Test-Path -LiteralPath (Join-Path $testRoot "llvm-missing-version/amd64/llvm/final") -PathType Container) | Should -BeFalse

            $env:VCToolsVersion = "14.52.00000"
            New-Item -ItemType Directory -Path $llvmBuildDir, (Join-Path $llvmBuildDir "SsaConsultaRapida") -Force | Out-Null
            New-Item -ItemType File -Path (Join-Path $llvmBuildDir "ssa_consulta_rapida.exe"), (Join-Path $llvmBuildDir "sqlite3.dll") -Force | Out-Null
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $llvmBuildDir "ssa_consulta_rapida_cli.exe")
            @(
                "Qt6_DIR:PATH=$($qtCmakeDir.Replace('\', '/'))"
                "VCToolsInstallDir:PATH=C:/stale/VC/Tools/MSVC/14.52.00000"
                "CMAKE_CXX_COMPILER:FILEPATH=C:/LLVM/bin/clang-cl.exe"
                "CMAKE_LINKER:FILEPATH=C:/LLVM/bin/lld-link.exe"
            ) | Set-Content -LiteralPath (Join-Path $llvmBuildDir "CMakeCache.txt") -Encoding ASCII
            & $addToolVersions $llvmBuildDir
            {
                & $packageScript -ProjectRoot $repoRoot -Arch amd64 -Toolchain llvm -DistDir (Join-Path $testRoot "llvm-mismatch") -Version "1.2.3" -SkipTests
            } | Should -Throw -ExpectedMessage "*VCToolsInstallDir and VCToolsVersion disagree*"

            $env:VCToolsVersion = $toolsetVersion
            New-Item -ItemType Directory -Path $llvmBuildDir, (Join-Path $llvmBuildDir "SsaConsultaRapida") -Force | Out-Null
            New-Item -ItemType File -Path (Join-Path $llvmBuildDir "ssa_consulta_rapida.exe"), (Join-Path $llvmBuildDir "sqlite3.dll") -Force | Out-Null
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $llvmBuildDir "ssa_consulta_rapida.exe") -Force
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $llvmBuildDir "ssa_consulta_rapida_cli.exe")
            @(
                "Qt6_DIR:PATH=$($qtCmakeDir.Replace('\', '/'))"
                "VCToolsInstallDir:PATH=C:/stale/VC/Tools/MSVC/14.52.00000"
                "CMAKE_CXX_COMPILER:FILEPATH=C:/LLVM/bin/clang-cl.exe"
                "CMAKE_LINKER:FILEPATH=C:/LLVM/bin/lld-link.exe"
            ) | Set-Content -LiteralPath (Join-Path $llvmBuildDir "CMakeCache.txt") -Encoding ASCII
            & $addToolVersions $llvmBuildDir
            $llvmFailure = $null
            try {
                & $packageScript -ProjectRoot $repoRoot -Arch amd64 -Toolchain llvm -DistDir (Join-Path $testRoot "llvm") -Version "1.2.3" -SkipTests
            }
            catch {
                $llvmFailure = $_
            }
            $llvmFailure | Should -BeNullOrEmpty
            ((Get-Content -LiteralPath (Join-Path $testRoot "llvm/amd64/llvm/current.json") -Raw | ConvertFrom-Json).compiler) | Should -Match "clang-cl.exe$"

            # 2026-11-30 (17d): a Qt WebEngine build must ship the whole WebEngine runtime, and a
            # packaged app that does not start fails the package before anything is promoted.
            $webEngineRuntime = "Qt6WebEngineCore.dll;QtWebEngineProcess.exe"
            $webEngineCases = @(
                @{ Name = "webengine-partial"; Files = $webEngineRuntime; StartFails = "0"; Message = "*did not copy resources\icudtl.dat*" },
                @{ Name = "start-failure"; StartFails = "1"; Message = "*did not load its interface (exit code 4)*"
                    Files = "$webEngineRuntime;resources\icudtl.dat;resources\qtwebengine_resources.pak;" +
                        "translations\qtwebengine_locales\pt-BR.pak;qml\QtWebEngine\qmldir;qml\QtWebChannel\qmldir" }
            )
            foreach ($case in $webEngineCases) {
                New-Item -ItemType Directory -Path $llvmBuildDir, (Join-Path $llvmBuildDir "SsaConsultaRapida") -Force | Out-Null
                New-Item -ItemType File -Path (Join-Path $llvmBuildDir "sqlite3.dll") -Force | Out-Null
                Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $llvmBuildDir "ssa_consulta_rapida.exe") -Force
                Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $llvmBuildDir "ssa_consulta_rapida_cli.exe") -Force
                @(
                    "Qt6_DIR:PATH=$($qtCmakeDir.Replace('\', '/'))"
                    "Qt6WebEngineQuick_DIR:PATH=$($qtPrefix.Replace('\', '/'))/lib/cmake/Qt6WebEngineQuick"
                    "CMAKE_CXX_COMPILER:FILEPATH=C:/LLVM/bin/clang-cl.exe"
                    "CMAKE_LINKER:FILEPATH=C:/LLVM/bin/lld-link.exe"
                ) | Set-Content -LiteralPath (Join-Path $llvmBuildDir "CMakeCache.txt") -Encoding ASCII
                & $addToolVersions $llvmBuildDir
                $env:SSA_TEST_DEPLOY_FILES = $case.Files
                $env:SSA_TEST_SMOKE_FAIL = $case.StartFails
                $caseDist = Join-Path $testRoot $case.Name
                {
                    & $packageScript -ProjectRoot $repoRoot -Arch amd64 -Toolchain llvm -DistDir $caseDist -Version "1.2.3" -SkipTests
                } | Should -Throw -ExpectedMessage $case.Message
                (Test-Path -LiteralPath (Join-Path $caseDist "amd64/llvm/final") -PathType Container) | Should -BeFalse
            }
            Remove-Item Env:SSA_TEST_DEPLOY_FILES, Env:SSA_TEST_SMOKE_FAIL -ErrorAction SilentlyContinue

            $arm64BuildDir = Join-Path $repoRoot "build/w/arm64/msvc/msvc22/rel"
            $arm64QtPrefix = Join-Path $testRoot "Qt/6.11.1/msvc2022_arm64"
            $arm64RuntimeDir = Join-Path $testRoot "Visual Studio/VC/Redist/MSVC/$toolsetVersion/arm64/Microsoft.VC145.CRT"
            $arm64DumpbinDir = Join-Path $toolsetRoot "bin/Hostx64/arm64"
            New-Item -ItemType Directory -Path (Join-Path $arm64BuildDir "SsaConsultaRapida"), (Join-Path $arm64QtPrefix "bin"), $arm64RuntimeDir, $arm64DumpbinDir -Force | Out-Null
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $arm64QtPrefix "bin/windeployqt.exe")
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $arm64DumpbinDir "dumpbin.exe")
            New-Item -ItemType File -Path (Join-Path $arm64BuildDir "ssa_consulta_rapida.exe"), (Join-Path $arm64BuildDir "sqlite3.dll") -Force | Out-Null
            # On an amd64 host the start check is skipped for arm64; an arm64 host starts this fake.
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $arm64BuildDir "ssa_consulta_rapida.exe") -Force
            Copy-Item -LiteralPath $fakeTool -Destination (Join-Path $arm64BuildDir "ssa_consulta_rapida_cli.exe")
            foreach ($runtimeFile in @("MSVCP140.dll", "MSVCP140_ATOMIC_WAIT.dll", "VCRUNTIME140.dll", "VCRUNTIME140_1.dll")) {
                New-Item -ItemType File -Path (Join-Path $arm64RuntimeDir $runtimeFile) -Force | Out-Null
            }
            @(
                "Qt6_DIR:PATH=$((Join-Path $arm64QtPrefix 'lib/cmake/Qt6').Replace('\', '/'))"
                "CMAKE_CXX_COMPILER:FILEPATH=$($toolsetRoot.Replace('\', '/'))/bin/Hostx64/arm64/cl.exe"
                "CMAKE_LINKER:FILEPATH=$($toolsetRoot.Replace('\', '/'))/bin/Hostx64/arm64/link.exe"
            ) | Set-Content -LiteralPath (Join-Path $arm64BuildDir "CMakeCache.txt") -Encoding ASCII
            & $addToolVersions $arm64BuildDir
            $env:SSA_TEST_IMPORT_ARCH = "arm64"
            $arm64Failure = $null
            try {
                & $packageScript -ProjectRoot $repoRoot -Arch arm64 -Toolchain msvc -DistDir (Join-Path $testRoot "arm64") -Version "1.2.3" -SkipTests
            }
            catch {
                $arm64Failure = $_
            }
            $arm64Failure | Should -BeNullOrEmpty
            (Get-ChildItem -LiteralPath (Join-Path $testRoot "arm64/arm64/msvc/final") -Filter "VCRUNTIME140.dll" -File -Recurse).Count | Should -BeGreaterThan 0
        }
        finally {
            if ($null -eq $originalNsisHome) {
                Remove-Item Env:NSIS_HOME -ErrorAction SilentlyContinue
            }
            else {
                $env:NSIS_HOME = $originalNsisHome
            }
            $env:PATHEXT = $originalPathExt
            $env:Path = $originalPath
            if ($null -eq $originalVcToolsInstallDir) {
                Remove-Item Env:VCToolsInstallDir -ErrorAction SilentlyContinue
            }
            else {
                $env:VCToolsInstallDir = $originalVcToolsInstallDir
            }
            if ($null -eq $originalVcToolsVersion) {
                Remove-Item Env:VCToolsVersion -ErrorAction SilentlyContinue
            }
            else {
                $env:VCToolsVersion = $originalVcToolsVersion
            }
            if ($null -ne $originalStderrLogging) { $env:QT_FORCE_STDERR_LOGGING = $originalStderrLogging }
            Remove-Item Env:SSA_TEST_BUILD_ARCH, Env:SSA_TEST_CTEST_LOG, Env:SSA_TEST_IMPORT_ARCH -ErrorAction SilentlyContinue
            Remove-Item Env:SSA_TEST_SMOKE_LOG, Env:SSA_TEST_DEPLOY_FILES, Env:SSA_TEST_SMOKE_FAIL -ErrorAction SilentlyContinue
        }
    }

    It "fails before package promotion when the matching Visual C++ runtime is absent" {
        $testRoot = (Get-PSDrive -Name TestDrive).Root
        $repoRoot = Join-Path $testRoot "repo"
        $scriptsDir = Join-Path $repoRoot "scripts"
        $buildDir = Join-Path $repoRoot "build/w/amd64/msvc/msvc22/rel"
        $qtPrefix = Join-Path $testRoot "Qt/6.11.1/msvc2022_64"
        $qtCmakeDir = Join-Path $qtPrefix "lib/cmake/Qt6"
        $qtBinDir = Join-Path $qtPrefix "bin"
        $nsisDir = Join-Path $testRoot "nsis"
        $fakeBin = Join-Path $testRoot "bin"
        $packageScript = Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/package-windows.ps1"
        $originalNsisHome = $env:NSIS_HOME
        $originalPathExt = $env:PATHEXT
        $toolsetRoot = Join-Path $testRoot "Visual Studio/VC/Tools/MSVC/14.52.00000"
        $missingRuntimeDistDir = Join-Path $testRoot "missing-runtime-dist"

        New-Item -ItemType Directory -Path $scriptsDir, $buildDir, (Join-Path $buildDir "SsaConsultaRapida"), $qtBinDir, $nsisDir, $fakeBin,
            (Join-Path $repoRoot "data"), (Join-Path $repoRoot "resources"), (Join-Path $repoRoot "third_party/tinted-themes") -Force | Out-Null
        Copy-Item -LiteralPath $env:ComSpec -Destination (Join-Path $nsisDir "makensis.exe")
        $qtDeployMock = Join-Path $fakeBin "windeployqt.exe"
        # Owner decision 2026-11-11 (A): versioned Qt6Core.dll, a CLI probe that succeeds, a fake cmake for
        # the -SkipTests CLI build and the Qt version file, so the run reaches the runtime check again.
        Add-Type -TypeDefinition @'
using System;
using System.IO;
[assembly: System.Reflection.AssemblyFileVersion("6.11.1.0")]
[assembly: System.Reflection.AssemblyInformationalVersion("6.11.1.0")]

public static class QtDeployMock
{
    public static int Main(string[] args)
    {
        if (args.Length == 1 && args[0] == "--check-fts5") return 0;
        File.Copy(System.Reflection.Assembly.GetExecutingAssembly().Location,
                  Path.Combine(Path.GetDirectoryName(args[args.Length - 1]), "Qt6Core.dll"), true);
        return 0;
    }
}
'@ -OutputAssembly $qtDeployMock -OutputType ConsoleApplication
        Copy-Item -LiteralPath $qtDeployMock -Destination (Join-Path $qtBinDir "windeployqt.exe")
        Copy-Item -LiteralPath $qtDeployMock -Destination (Join-Path $buildDir "ssa_consulta_rapida_cli.exe")
        Set-Content -LiteralPath (Join-Path $fakeBin "cmake.cmd") -Value "@exit /b 0" -Encoding ASCII
        New-Item -ItemType Directory -Path $qtCmakeDir -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $qtCmakeDir "Qt6ConfigVersionImpl.cmake") -Value 'set(PACKAGE_VERSION "6.11.1")'
        $env:NSIS_HOME = $nsisDir
        $originalPath = $env:Path
        $env:PATHEXT = [Environment]::GetEnvironmentVariable("PATHEXT", "Machine")
        $env:Path = "$fakeBin;$originalPath"
        New-Item -ItemType File -Path (Join-Path $buildDir "ssa_consulta_rapida.exe"), (Join-Path $buildDir "sqlite3.dll"), (Join-Path $repoRoot "data/ssas.db"),
            (Join-Path $repoRoot "resources/app_icon.ico"), (Join-Path $repoRoot "THIRD_PARTY_NOTICES.md"), (Join-Path $repoRoot "docs/instalacao.txt"),
            (Join-Path $repoRoot "third_party/tinted-themes/LICENSE") -Force | Out-Null
        @(
            "Qt6_DIR:PATH=$($qtCmakeDir.Replace('\', '/'))"
            "CMAKE_CXX_COMPILER:FILEPATH=$($toolsetRoot.Replace('\', '/'))/bin/Hostx64/x64/cl.exe"
            "CMAKE_LINKER:FILEPATH=$($toolsetRoot.Replace('\', '/'))/bin/Hostx64/x64/link.exe"
        ) | Set-Content -LiteralPath (Join-Path $buildDir "CMakeCache.txt") -Encoding ASCII
@'
$global:LASTEXITCODE = 0
'@ | Set-Content -LiteralPath (Join-Path $scriptsDir "build-windows.ps1") -Encoding ASCII
@'
@echo off
echo %* | findstr /C:"rev-parse" >nul
if not errorlevel 1 echo abc123def456
exit /b 0
'@ | Set-Content -LiteralPath (Join-Path $fakeBin "git.cmd") -Encoding ASCII

        try {
            {
                & $packageScript -ProjectRoot $repoRoot -Arch amd64 -Toolchain msvc -DistDir $missingRuntimeDistDir -Version "1.2.3" -SkipTests
            } | Should -Throw -ExpectedMessage "*Matching Visual C++ runtime*"

            (Test-Path -LiteralPath (Join-Path $missingRuntimeDistDir "amd64/msvc/final") -PathType Container) | Should -BeFalse
        }
        finally {
            if ($null -eq $originalNsisHome) {
                Remove-Item Env:NSIS_HOME -ErrorAction SilentlyContinue
            }
            else {
                $env:NSIS_HOME = $originalNsisHome
            }
            $env:PATHEXT = $originalPathExt
            $env:Path = $originalPath
        }
    }
}

Describe "Windows release set publication" {
    BeforeEach {
        $script:testRoot = (Get-PSDrive -Name TestDrive).Root
        $script:distRoot = Join-Path $script:testRoot "dist/windows/amd64/msvc"
        $script:stageDir = Join-Path $script:distRoot ".staging/run-123"
        $script:finalDir = Join-Path $script:distRoot "final"
        $script:currentPath = Join-Path $script:distRoot "current.json"
        $script:releaseMetadata = @{
            Preset = "release"
            QtKit = "msvc2022_64"
            Compiler = "C:\\tool\\cl.exe"
            CompilerVersion = "test"
            Linker = "C:\\tool\\link.exe"
        }
        Remove-Item -LiteralPath $script:distRoot -Recurse -Force -ErrorAction SilentlyContinue
        . (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/lib/package_common.ps1")
    }

    It "preserves the current release when the staged set is incomplete" {
        New-Item -ItemType Directory -Path $script:finalDir, $script:stageDir -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $script:finalDir "previous-release.txt") -Value "keep" -Encoding ASCII
        Set-Content -LiteralPath $script:currentPath -Value '{"version":"1.0.0","commit":"old"}' -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida.exe") -Value "incomplete" -Encoding ASCII

        {
            Publish-WindowsReleaseSet -StageDir $script:stageDir -DistRoot $script:distRoot -Version "1.2.3" -CommitSha "abc123" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $false @script:releaseMetadata
        } | Should -Throw -ExpectedMessage "*incomplete*"

        (Get-Content -LiteralPath (Join-Path $script:finalDir "previous-release.txt")) | Should -Be "keep"
        (Get-Content -LiteralPath $script:currentPath) | Should -Be '{"version":"1.0.0","commit":"old"}'
    }

    It "promotes a complete staged set with immutable hashes" {
        New-Item -ItemType Directory -Path $script:finalDir, (Join-Path $script:stageDir "ssa_consulta_rapida-standalone") -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $script:finalDir "previous-release.txt") -Value "replace" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida.exe") -Value "portable" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida-installer.exe") -Value "installer" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida.zip") -Value "zip" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida-standalone/ssa_consulta_rapida.exe") -Value "standalone" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida-standalone/vc_redist.x64.exe") -Value "runtime" -Encoding ASCII

        Publish-WindowsReleaseSet -StageDir $script:stageDir -DistRoot $script:distRoot -Version "1.2.3" -CommitSha "abc123" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $false @script:releaseMetadata

        $releaseDir = Join-Path $script:distRoot "releases/1.2.3-abc123-windows-amd64-msvc"
        (Test-Path -LiteralPath (Join-Path $script:finalDir "previous-release.txt")) | Should -BeFalse
        (Test-Path -LiteralPath (Join-Path $script:finalDir "ssa_consulta_rapida-standalone/ssa_consulta_rapida.exe")) | Should -BeTrue
        (Test-Path -LiteralPath $releaseDir) | Should -BeFalse
        (Get-Content -LiteralPath $script:currentPath -Raw) | Should -Match "1.2.3"
        (Get-Content -LiteralPath $script:currentPath -Raw) | Should -Match "abc123"
        ((Get-Content -LiteralPath $script:currentPath -Raw | ConvertFrom-Json).toolchain) | Should -Be "msvc"
        ((Get-Content -LiteralPath $script:currentPath -Raw | ConvertFrom-Json).compiler) | Should -Be $script:releaseMetadata.Compiler
        (Test-Path -LiteralPath (Join-Path $script:distRoot ".publish.lock")) | Should -BeFalse
    }

    It "rejects a different immutable release manifest without replacing current" {
        $releaseDir = Join-Path $script:distRoot "releases/1.2.3-abc123-windows-amd64-msvc"
        New-Item -ItemType Directory -Path $script:finalDir, (Join-Path $script:stageDir "ssa_consulta_rapida-standalone"), $releaseDir -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $script:finalDir "previous-release.txt") -Value "keep" -Encoding ASCII
        Set-Content -LiteralPath $script:currentPath -Value '{"version":"1.0.0","commit":"old"}' -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $releaseDir "SHA256SUMS") -Value "old-hash" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida.exe") -Value "portable" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida-installer.exe") -Value "installer" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida.zip") -Value "zip" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida-standalone/ssa_consulta_rapida.exe") -Value "standalone" -Encoding ASCII

        {
            Publish-WindowsReleaseSet -StageDir $script:stageDir -DistRoot $script:distRoot -Version "1.2.3" -CommitSha "abc123" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $true @script:releaseMetadata
        } | Should -Throw -ExpectedMessage "*integrity check failed*"

        (Get-Content -LiteralPath (Join-Path $script:finalDir "previous-release.txt")) | Should -Be "keep"
        (Get-Content -LiteralPath $script:currentPath) | Should -Be '{"version":"1.0.0","commit":"old"}'
    }

    It "rejects a corrupted immutable release even when its hash manifest is unchanged" {
        foreach ($stageRoot in @($script:stageDir, (Join-Path $script:distRoot ".staging/run-retry"))) {
            New-Item -ItemType Directory -Path (Join-Path $stageRoot "ssa_consulta_rapida-standalone") -Force | Out-Null
            Set-Content -LiteralPath (Join-Path $stageRoot "ssa_consulta_rapida.exe") -Value "portable" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $stageRoot "ssa_consulta_rapida-installer.exe") -Value "installer" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $stageRoot "ssa_consulta_rapida.zip") -Value "zip" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $stageRoot "ssa_consulta_rapida-standalone/ssa_consulta_rapida.exe") -Value "standalone" -Encoding ASCII
        }

        Publish-WindowsReleaseSet -StageDir $script:stageDir -DistRoot $script:distRoot -Version "1.2.5" -CommitSha "fed789" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $true @script:releaseMetadata
        $currentBefore = Get-Content -LiteralPath $script:currentPath -Raw
        $releaseDir = Join-Path $script:distRoot "releases/1.2.5-fed789-windows-amd64-msvc"
        Set-Content -LiteralPath (Join-Path $releaseDir "ssa_consulta_rapida.exe") -Value "tampered" -Encoding ASCII
        $retryStage = Join-Path $script:distRoot ".staging/run-retry"

        {
            Publish-WindowsReleaseSet -StageDir $retryStage -DistRoot $script:distRoot -Version "1.2.5" -CommitSha "fed789" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $true @script:releaseMetadata
        } | Should -Throw -ExpectedMessage "*integrity*"

        (Get-Content -LiteralPath $script:currentPath -Raw) | Should -Be $currentBefore
    }

    It "preserves current release when another publication holds the lock" {
        $lockPath = Join-Path $script:distRoot ".publish.lock"
        New-Item -ItemType Directory -Path $script:finalDir, (Join-Path $script:stageDir "ssa_consulta_rapida-standalone") -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $script:finalDir "previous-release.txt") -Value "keep" -Encoding ASCII
        Set-Content -LiteralPath $script:currentPath -Value '{"version":"1.0.0","commit":"old"}' -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida.exe") -Value "portable" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida-installer.exe") -Value "installer" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida.zip") -Value "zip" -Encoding ASCII
        Set-Content -LiteralPath (Join-Path $script:stageDir "ssa_consulta_rapida-standalone/ssa_consulta_rapida.exe") -Value "standalone" -Encoding ASCII
        $lock = [System.IO.File]::Open($lockPath, [System.IO.FileMode]::OpenOrCreate, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::None)

        try {
            {
                Publish-WindowsReleaseSet -StageDir $script:stageDir -DistRoot $script:distRoot -Version "1.2.3" -CommitSha "abc123" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $false @script:releaseMetadata
            } | Should -Throw -ExpectedMessage "*already running*"
        }
        finally {
            $lock.Dispose()
        }

        (Get-Content -LiteralPath (Join-Path $script:finalDir "previous-release.txt")) | Should -Be "keep"
        (Get-Content -LiteralPath $script:currentPath) | Should -Be '{"version":"1.0.0","commit":"old"}'
    }

    It "keeps identical version and commit releases isolated by toolchain" {
        $llvmRoot = Join-Path $script:testRoot "dist/windows/amd64/llvm"
        $llvmStage = Join-Path $llvmRoot ".staging/run-llvm"
        New-Item -ItemType Directory -Path (Join-Path $script:stageDir "ssa_consulta_rapida-standalone"), (Join-Path $llvmStage "ssa_consulta_rapida-standalone") -Force | Out-Null
        foreach ($root in @($script:stageDir, $llvmStage)) {
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida.exe") -Value "portable" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida-installer.exe") -Value "installer" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida.zip") -Value "zip" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida-standalone/ssa_consulta_rapida.exe") -Value "standalone" -Encoding ASCII
        }

        Publish-WindowsReleaseSet -StageDir $script:stageDir -DistRoot $script:distRoot -Version "1.2.3" -CommitSha "abc123" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $false @script:releaseMetadata
        Publish-WindowsReleaseSet -StageDir $llvmStage -DistRoot $llvmRoot -Version "1.2.3" -CommitSha "abc123" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain llvm -TaggedRelease $false @script:releaseMetadata

        (Test-Path -LiteralPath (Join-Path $script:distRoot "final/ssa_consulta_rapida.exe")) | Should -BeTrue
        (Test-Path -LiteralPath (Join-Path $llvmRoot "final/ssa_consulta_rapida.exe")) | Should -BeTrue
    }

    It "retains the prior release and preserves invalid release identities during pruning" {
        $secondStage = Join-Path $script:distRoot ".staging/run-456"
        $invalidRelease = Join-Path $script:distRoot "releases/manual-copy"
        foreach ($root in @($script:stageDir, $secondStage)) {
            New-Item -ItemType Directory -Path (Join-Path $root "ssa_consulta_rapida-standalone") -Force | Out-Null
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida.exe") -Value $root -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida-installer.exe") -Value "installer" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida.zip") -Value "zip" -Encoding ASCII
            Set-Content -LiteralPath (Join-Path $root "ssa_consulta_rapida-standalone/ssa_consulta_rapida.exe") -Value "standalone" -Encoding ASCII
        }
        New-Item -ItemType Directory -Path $invalidRelease -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $invalidRelease "release.json") -Value '{"release":"manual-copy","platform":"windows"}' -Encoding ASCII

        Publish-WindowsReleaseSet -StageDir $script:stageDir -DistRoot $script:distRoot -Version "1.2.3" -CommitSha "abc123" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $false @script:releaseMetadata
        Publish-WindowsReleaseSet -StageDir $secondStage -DistRoot $script:distRoot -Version "1.2.4" -CommitSha "def456" -RepoRoot $script:testRoot -Platform windows -Architecture amd64 -Toolchain msvc -TaggedRelease $false @script:releaseMetadata

        ((Get-Content -LiteralPath (Join-Path $script:distRoot "previous.json") -Raw | ConvertFrom-Json).release) | Should -Be "1.2.3-abc123-windows-amd64-msvc"
        ((Get-Content -LiteralPath (Join-Path $script:distRoot "current.json") -Raw | ConvertFrom-Json).release) | Should -Be "1.2.4-def456-windows-amd64-msvc"
        (Test-Path -LiteralPath (Join-Path $script:distRoot "previous/ssa_consulta_rapida.exe")) | Should -BeTrue
        (Test-Path -LiteralPath (Join-Path $invalidRelease "release.json")) | Should -BeTrue
    }
}

# Startup lot ordered by the owner 2026-11-30; measure and fix are a Claude choice, not asked to
# the owner: the portable spent 11.7 s extracting on every start. It runs a real NSIS
# build, so it is skipped where NSIS is not installed (the CI test job).
Describe "Windows portable wrapper" {
    BeforeDiscovery {
        # Same places as Resolve-MakeNsisPath; built step by step because Windows PowerShell 5.1
        # dropped every element of the one-expression array form. Audit 2026-12-01 (T4): it did not
        # look in ProgramFiles(x86), where choco puts NSIS on the CI runner. P146 (i): nor in NSISDIR,
        # so a host with NSIS found only there skipped these tests while the package script used it.
        $candidates = @("C:\Tools\NSIS\makensis.exe")
        if (${env:ProgramFiles(x86)}) { $candidates = @(Join-Path ${env:ProgramFiles(x86)} "NSIS\makensis.exe") + $candidates }
        if ($env:ProgramFiles) { $candidates = @(Join-Path $env:ProgramFiles "NSIS\makensis.exe") + $candidates }
        if ($env:NSISDIR) { $candidates = @(Join-Path $env:NSISDIR "makensis.exe") + $candidates }
        if ($env:NSIS_HOME) { $candidates = @(Join-Path $env:NSIS_HOME "makensis.exe") + $candidates }
        $command = Get-Command makensis.exe -ErrorAction SilentlyContinue
        if ($command) { $candidates = @($command.Source) + $candidates }
        $makensisPath = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    }

    BeforeAll {
        . (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "scripts/lib/package_common.ps1")
        # Owner 2026-12-03: the stand-in for the program was a copy of cmd.exe. The launcher is a
        # windowed process, so a console program it starts gets a new console, which Windows hands to
        # the default terminal: every start opened and closed a terminal tab on the owner's desktop
        # (measured: 11 per run of this block). A windowed stand-in has no console, like the program.
        # "exit N" ends with code N; "wait N" stays N seconds first.
        $standIn = Join-Path (Get-PSDrive -Name TestDrive).Root "stand-in.exe"
        Add-Type -TypeDefinition @'
public static class StandIn
{
    public static int Main(string[] args)
    {
        int code = 0;
        for (int index = 0; index + 1 < args.Length; ++index)
        {
            if (args[index] == "wait") System.Threading.Thread.Sleep(int.Parse(args[index + 1]) * 1000);
            if (args[index] == "exit") code = int.Parse(args[index + 1]);
        }
        return code;
    }
}
'@ -OutputAssembly $standIn -OutputType WindowsApplication
    }

    It "extracts a build once and removes only the closed copies of other builds" -Skip:(-not $makensisPath) -ForEach @(@{ Makensis = $makensisPath }) {
        $root = (Get-PSDrive -Name TestDrive).Root
        $artifact = Join-Path $root "app"
        $cache = Join-Path $root "cache"
        # Audit 2026-12-01 (E2.3): a dead start's partial folder of this build goes, another build's stays.
        New-Item -ItemType Directory -Force -Path $artifact, (Join-Path $cache "build-old"), (Join-Path $cache "build-busy"), (Join-Path $cache "partial-1"), (Join-Path $cache "partial-build-new-999") | Out-Null
        # E2.2: an old build folder without its program goes and gets no empty program created.
        New-Item -ItemType Directory -Force -Path (Join-Path $cache "build-noexe") | Out-Null
        Copy-Item -LiteralPath (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "resources/app_icon.ico") -Destination (Join-Path $artifact "app_icon.ico")
        # The windowed stand-in is the program: "/c exit 7" shows the exit code passes on.
        Copy-Item -LiteralPath $standIn -Destination (Join-Path $artifact "ssa_consulta_rapida.exe")
        Set-Content -LiteralPath (Join-Path $artifact "extra.txt") -Value "extracted" -Encoding ASCII
        Copy-Item -LiteralPath $env:ComSpec -Destination (Join-Path $cache "build-old/ssa_consulta_rapida.exe")
        $busyExe = Join-Path $cache "build-busy/ssa_consulta_rapida.exe"
        Copy-Item -LiteralPath (Join-Path $env:SystemRoot "System32/PING.EXE") -Destination $busyExe
        # A running program cannot be deleted anyway; its other files show whether it was spared.
        $busyData = Join-Path $cache "build-busy/data.txt"
        Set-Content -LiteralPath $busyData -Value "in use" -Encoding ASCII
        $portable = Join-Path $root "portable.exe"
        $nsi = Join-Path $root "portable.nsi"
        Set-Content -LiteralPath $nsi -Encoding UTF8 -Value (Get-PortableNsisScript -ArtifactDir $artifact -OutFile $portable -CacheRoot $cache -ContentId "build-new")
        & $Makensis $nsi | Out-Null
        $LASTEXITCODE | Should -Be 0

        $busy = Start-Process -FilePath $busyExe -ArgumentList "-n 30 127.0.0.1" -WindowStyle Hidden -PassThru
        try {
            $first = Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden
            $first.ExitCode | Should -Be 7
            (Test-Path -LiteralPath (Join-Path $cache "build-new/extra.txt")) | Should -BeTrue
            (Test-Path -LiteralPath (Join-Path $cache "build-old")) | Should -BeFalse
            (Test-Path -LiteralPath $busyData) | Should -BeTrue
            @(Get-ChildItem -LiteralPath $cache -Directory -Filter "partial-*" | ForEach-Object Name) | Should -Be @("partial-1")
            (Test-Path -LiteralPath (Join-Path $cache "build-noexe")) | Should -BeFalse

            # The second start runs the published copy and does not extract it again.
            # Last write, not creation: NTFS gives a folder recreated under the same name within
            # seconds its old creation time (tunneling), so only a write time shows a new extraction.
            $published = (Get-Item -LiteralPath (Join-Path $cache "build-new")).LastWriteTimeUtc
            $second = Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden
            $second.ExitCode | Should -Be 7
            (Get-Item -LiteralPath (Join-Path $cache "build-new")).LastWriteTimeUtc | Should -Be $published

            # Audit 2026-12-01 (E2.1): a copy missing a file is extracted again (it was kept broken).
            Remove-Item -LiteralPath (Join-Path $cache "build-new/extra.txt")
            $third = Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden
            $third.ExitCode | Should -Be 7
            (Test-Path -LiteralPath (Join-Path $cache "build-new/extra.txt")) | Should -BeTrue
        } finally {
            if (-not $busy.HasExited) { $busy.Kill() }
            $busy.WaitForExit()
        }
    }

    # Audit 2026-12-01 night (C1): an extra file in the copy (WebEngine debug.log) extracted it again
    # on every start, and a missing file deleted the copy even while another start was running it.
    It "keeps a copy with an extra file and never deletes a copy that is running" -Skip:(-not $makensisPath) -ForEach @(@{ Makensis = $makensisPath }) {
        $root = (Get-PSDrive -Name TestDrive).Root
        $artifact = Join-Path $root "app-c1"
        $cache = Join-Path $root "cache-c1"
        New-Item -ItemType Directory -Force -Path $artifact, $cache | Out-Null
        Copy-Item -LiteralPath (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "resources/app_icon.ico") -Destination (Join-Path $artifact "app_icon.ico")
        Copy-Item -LiteralPath $standIn -Destination (Join-Path $artifact "ssa_consulta_rapida.exe")
        Set-Content -LiteralPath (Join-Path $artifact "extra.txt") -Value "extracted" -Encoding ASCII
        $portable = Join-Path $root "portable-c1.exe"
        $nsi = Join-Path $root "portable-c1.nsi"
        Set-Content -LiteralPath $nsi -Encoding UTF8 -Value (Get-PortableNsisScript -ArtifactDir $artifact -OutFile $portable -CacheRoot $cache -ContentId "build-c1")
        & $Makensis $nsi | Out-Null
        $LASTEXITCODE | Should -Be 0
        $copy = Join-Path $cache "build-c1"

        (Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden).ExitCode | Should -Be 7
        Set-Content -LiteralPath (Join-Path $copy "debug.log") -Value "written by the program" -Encoding ASCII
        $published = (Get-Item -LiteralPath $copy).LastWriteTimeUtc
        (Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden).ExitCode | Should -Be 7
        (Get-Item -LiteralPath $copy).LastWriteTimeUtc | Should -Be $published
        (Test-Path -LiteralPath (Join-Path $copy "debug.log")) | Should -BeTrue

        # A start still running this copy: the next start finds a file missing but keeps the copy.
        $running = Start-Process -FilePath (Join-Path $copy "ssa_consulta_rapida.exe") -ArgumentList "wait 30" -WindowStyle Hidden -PassThru
        try {
            Remove-Item -LiteralPath (Join-Path $copy "extra.txt")
            (Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden).ExitCode | Should -Be 7
            (Test-Path -LiteralPath (Join-Path $copy "debug.log")) | Should -BeTrue
        } finally {
            if (-not $running.HasExited) { $running.Kill() }
            $running.WaitForExit()
        }
    }

    # External audit 2026-11-30: a silent File only sets the error flag, and the portable published
    # the half-written copy as the cache of the build (measured: exit 0, empty build-new kept).
    It "never publishes a copy it could not extract" -Skip:(-not $makensisPath) -ForEach @(@{ Makensis = $makensisPath }) {
        if (-not ("OffscreenDesktop" -as [type])) { Add-Type -Path (Join-Path $PSScriptRoot "OffscreenDesktop.cs") }
        $root = (Get-PSDrive -Name TestDrive).Root
        $artifact = Join-Path $root "app-fail"
        $cache = Join-Path $root "cache-fail"
        New-Item -ItemType Directory -Force -Path $artifact, $cache | Out-Null
        Copy-Item -LiteralPath (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "resources/app_icon.ico") -Destination (Join-Path $artifact "app_icon.ico")
        Copy-Item -LiteralPath $standIn -Destination (Join-Path $artifact "ssa_consulta_rapida.exe")
        $portable = Join-Path $root "portable-fail.exe"
        $nsi = Join-Path $root "portable-fail.nsi"
        Set-Content -LiteralPath $nsi -Encoding UTF8 -Value (Get-PortableNsisScript -ArtifactDir $artifact -OutFile $portable -CacheRoot $cache -ContentId "build-new")
        & $Makensis $nsi | Out-Null
        $LASTEXITCODE | Should -Be 0

        # No file can be created below the cache root, as with a full disk or an antivirus lock.
        $acl = Get-Acl -LiteralPath $cache
        $user = [System.Security.Principal.WindowsIdentity]::GetCurrent().User
        $deny = New-Object System.Security.AccessControl.FileSystemAccessRule($user, "CreateFiles", "ContainerInherit", "InheritOnly", "Deny")
        $acl.AddAccessRule($deny)
        Set-Acl -LiteralPath $cache -AclObject $acl

        # Hidden desktop: the failure message box is read and closed, never shown on screen.
        $failed = [OffscreenDesktop]::Run("`"$portable`" /c exit 7", 15000)
        $failed.Killed | Should -BeFalse
        $failed.ExitCode | Should -Be 2
        ($failed.Texts -join " ") | Should -Match "Nao foi possivel preparar o programa"
        @(Get-ChildItem -LiteralPath $cache -Force | ForEach-Object Name) | Should -Be @()

        # With the cause gone, the next start extracts and runs the program.
        $acl.RemoveAccessRule($deny) | Out-Null
        Set-Acl -LiteralPath $cache -AclObject $acl
        $fixed = [OffscreenDesktop]::Run("`"$portable`" /c exit 7", 15000)
        $fixed.ExitCode | Should -Be 7
        (Test-Path -LiteralPath (Join-Path $cache "build-new/ssa_consulta_rapida.exe")) | Should -BeTrue
    }

    # Audit 2026-12-02 (E2.2): prove clean_loop skips FileOpen "a" when ssa_consulta_rapida.exe is
    # absent (neither failing removal when file creation is denied nor creating a 0-byte exe when
    # deletion is denied).
    It "removes an old build folder without an executable and never creates an empty one" -Skip:(-not $makensisPath) -ForEach @(@{ Makensis = $makensisPath }) {
        $root = (Get-PSDrive -Name TestDrive).Root
        $artifact = Join-Path $root "app-e22"
        $cache = Join-Path $root "cache-e22"
        $denyCreateDir = Join-Path $cache "noexe-deny-create"
        $denyDeleteDir = Join-Path $cache "noexe-deny-delete"
        New-Item -ItemType Directory -Force -Path $artifact, $cache, $denyCreateDir, $denyDeleteDir | Out-Null
        Copy-Item -LiteralPath (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "resources/app_icon.ico") -Destination (Join-Path $artifact "app_icon.ico")
        Copy-Item -LiteralPath $standIn -Destination (Join-Path $artifact "ssa_consulta_rapida.exe")
        $portable = Join-Path $root "portable-e22.exe"
        $nsi = Join-Path $root "portable-e22.nsi"
        Set-Content -LiteralPath $nsi -Encoding UTF8 -Value (Get-PortableNsisScript -ArtifactDir $artifact -OutFile $portable -CacheRoot $cache -ContentId "build-e22")
        & $Makensis $nsi | Out-Null
        $LASTEXITCODE | Should -Be 0

        $user = [System.Security.Principal.WindowsIdentity]::GetCurrent().User
        $denyCreateRule = New-Object System.Security.AccessControl.FileSystemAccessRule($user, "CreateFiles", "None", "None", "Deny")
        $denyDeleteRule = New-Object System.Security.AccessControl.FileSystemAccessRule($user, "DeleteSubdirectoriesAndFiles,Delete", "ContainerInherit,ObjectInherit", "None", "Deny")
        $createAcl = Get-Acl -LiteralPath $denyCreateDir
        $createAcl.AddAccessRule($denyCreateRule)
        Set-Acl -LiteralPath $denyCreateDir -AclObject $createAcl
        $deleteAcl = Get-Acl -LiteralPath $denyDeleteDir
        $deleteAcl.AddAccessRule($denyDeleteRule)
        Set-Acl -LiteralPath $denyDeleteDir -AclObject $deleteAcl
        try {
            (Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden).ExitCode | Should -Be 7
            # Without IfFileExists, FileOpen "a" fails on Deny CreateFiles and leaves the folder behind.
            (Test-Path -LiteralPath $denyCreateDir) | Should -BeFalse
            # Without IfFileExists, FileOpen "a" creates a 0-byte exe and RMDir cannot remove it.
            (Test-Path -LiteralPath (Join-Path $denyDeleteDir "ssa_consulta_rapida.exe")) | Should -BeFalse
        } finally {
            if (Test-Path -LiteralPath $denyCreateDir) {
                $createAcl.RemoveAccessRule($denyCreateRule) | Out-Null
                Set-Acl -LiteralPath $denyCreateDir -AclObject $createAcl
            }
            if (Test-Path -LiteralPath $denyDeleteDir) {
                $deleteAcl.RemoveAccessRule($denyDeleteRule) | Out-Null
                Set-Acl -LiteralPath $denyDeleteDir -AclObject $deleteAcl
            }
        }
    }

    # Review of pull request 13: a cache folder left without its program (antivirus, an interrupted
    # cleanup) blocked the rename of the new copy, so every later start ended with exit 2.
    It "extracts again when the cache folder of the build lost its program" -Skip:(-not $makensisPath) -ForEach @(@{ Makensis = $makensisPath }) {
        if (-not ("OffscreenDesktop" -as [type])) { Add-Type -Path (Join-Path $PSScriptRoot "OffscreenDesktop.cs") }
        $root = (Get-PSDrive -Name TestDrive).Root
        $artifact = Join-Path $root "app-noprogram"
        $cache = Join-Path $root "cache-noprogram"
        New-Item -ItemType Directory -Force -Path $artifact, $cache | Out-Null
        Copy-Item -LiteralPath (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "resources/app_icon.ico") -Destination (Join-Path $artifact "app_icon.ico")
        Copy-Item -LiteralPath $standIn -Destination (Join-Path $artifact "ssa_consulta_rapida.exe")
        Set-Content -LiteralPath (Join-Path $artifact "extra.txt") -Value "extracted" -Encoding ASCII
        $portable = Join-Path $root "portable-noprogram.exe"
        $nsi = Join-Path $root "portable-noprogram.nsi"
        Set-Content -LiteralPath $nsi -Encoding UTF8 -Value (Get-PortableNsisScript -ArtifactDir $artifact -OutFile $portable -CacheRoot $cache -ContentId "build-noprogram")
        & $Makensis $nsi | Out-Null
        $LASTEXITCODE | Should -Be 0
        $program = Join-Path $cache "build-noprogram/ssa_consulta_rapida.exe"

        # Hidden desktop: a failure message box is read and closed, never shown on screen.
        ([OffscreenDesktop]::Run("`"$portable`" /c exit 7", 15000)).ExitCode | Should -Be 7
        Remove-Item -LiteralPath $program
        $again = [OffscreenDesktop]::Run("`"$portable`" /c exit 7", 15000)
        $again.Killed | Should -BeFalse
        $again.ExitCode | Should -Be 7
        (Test-Path -LiteralPath $program) | Should -BeTrue
    }

    # Review of pull request 13: the file count took a file the program wrote beside itself
    # (debug.log) for a packaged file that was missing, and ran the broken copy.
    It "extracts again a copy missing a packaged file even with an extra file beside it" -Skip:(-not $makensisPath) -ForEach @(@{ Makensis = $makensisPath }) {
        $root = (Get-PSDrive -Name TestDrive).Root
        $artifact = Join-Path $root "app-offset"
        $cache = Join-Path $root "cache-offset"
        New-Item -ItemType Directory -Force -Path (Join-Path $artifact "sub"), $cache | Out-Null
        Copy-Item -LiteralPath (Join-Path (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path "resources/app_icon.ico") -Destination (Join-Path $artifact "app_icon.ico")
        Copy-Item -LiteralPath $standIn -Destination (Join-Path $artifact "ssa_consulta_rapida.exe")
        Set-Content -LiteralPath (Join-Path $artifact "sub/extra.txt") -Value "extracted" -Encoding ASCII
        $portable = Join-Path $root "portable-offset.exe"
        $nsi = Join-Path $root "portable-offset.nsi"
        Set-Content -LiteralPath $nsi -Encoding UTF8 -Value (Get-PortableNsisScript -ArtifactDir $artifact -OutFile $portable -CacheRoot $cache -ContentId "build-offset")
        & $Makensis $nsi | Out-Null
        $LASTEXITCODE | Should -Be 0
        $copy = Join-Path $cache "build-offset"

        (Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden).ExitCode | Should -Be 7
        Set-Content -LiteralPath (Join-Path $copy "debug.log") -Value "written by the program" -Encoding ASCII
        Remove-Item -LiteralPath (Join-Path $copy "sub/extra.txt")
        (Start-Process -FilePath $portable -ArgumentList "/c exit 7" -Wait -PassThru -WindowStyle Hidden).ExitCode | Should -Be 7
        (Test-Path -LiteralPath (Join-Path $copy "sub/extra.txt")) | Should -BeTrue
    }
}
