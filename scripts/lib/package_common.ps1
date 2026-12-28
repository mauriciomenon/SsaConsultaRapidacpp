. (Join-Path $PSScriptRoot "windows_build_layout.ps1")

function Resolve-PackageVersion {
    param(
        [Parameter(Mandatory)]
        [string]$RepoRoot,
        [string]$ExplicitVersion = ""
    )

    if ($ExplicitVersion) {
        return $ExplicitVersion
    }

    $cmakeLists = Join-Path $RepoRoot "CMakeLists.txt"
    if (Test-Path $cmakeLists) {
        $cmakeContent = Get-Content -LiteralPath $cmakeLists -Raw
        $versionMatch = [regex]::Match(
            $cmakeContent,
            '(?m)^[ \t]*project\(\s*SSAConsultaRapidaCpp\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)'
        )
        if ($versionMatch.Success) {
            return $versionMatch.Groups[1].Value
        }
    }

    throw "Could not read project version from CMakeLists.txt. Use -Version."
}

function Test-ExactReleaseTag {
    param(
        [Parameter(Mandatory)]
        [string]$RepoRoot,
        [Parameter(Mandatory)]
        [string]$Version
    )

    & git -C $RepoRoot diff --quiet --
    if ($LASTEXITCODE -ne 0) {
        return $false
    }
    & git -C $RepoRoot diff --cached --quiet --
    if ($LASTEXITCODE -ne 0) {
        return $false
    }
    $untracked = @(& git -C $RepoRoot ls-files --others --exclude-standard)
    if ($LASTEXITCODE -ne 0 -or $untracked.Count -ne 0) {
        return $false
    }
    $tags = @(& git -C $RepoRoot tag --points-at HEAD --list "v$Version")
    return $LASTEXITCODE -eq 0 -and $tags -contains "v$Version"
}

function Get-ReleaseSha256Manifest {
    param(
        [Parameter(Mandatory)]
        [string]$Root
    )

    return @(Get-ChildItem -LiteralPath $Root -File -Recurse |
        Where-Object { $_.Name -ne "SHA256SUMS" } |
        Sort-Object FullName |
        ForEach-Object {
            $relativePath = $_.FullName.Substring($Root.Length).TrimStart('\', '/').Replace('\', '/')
            $hash = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
            "$hash  $relativePath"
        })
}

# Startup lot ordered by the owner 2026-11-30; measure and fix are a design choice, not asked to
# the owner: extracting the ~400 MB app to TEMP on every start took 11.7 s of the 12.8 s
# to the first frame. The portable now extracts each build once into <CacheRoot>\<ContentId>, and
# later starts and relaunches (SSA_PORTABLE_LAUNCHER) run from there. CacheRoot is NSIS text
# ('$LOCALAPPDATA\...' in the package); ContentId names one build.
function Get-PortableNsisScript {
    param(
        [Parameter(Mandatory)]
        [string]$ArtifactDir,
        [Parameter(Mandatory)]
        [string]$OutFile,
        [Parameter(Mandatory)]
        [string]$CacheRoot,
        [Parameter(Mandatory)]
        [string]$ContentId
    )

    # Audit 2026-12-01 (E2.1): a copy missing a file (antivirus, a cleanup tool) is extracted
    # again. Each packaged file is looked up by name: a file count took a file the program writes
    # beside itself (the WebEngine debug.log) for a packaged one that was missing (review of PR 13).
    $artifactRoot = (Get-Item -LiteralPath $ArtifactDir).FullName
    $fileChecks = @(Get-ChildItem -LiteralPath $ArtifactDir -Recurse -File | ForEach-Object {
            $relativePath = $_.FullName.Substring($artifactRoot.Length).TrimStart('\')
            'IfFileExists "$3\{0}" 0 broken_copy' -f $relativePath.Replace('$', '$$')
        }) -join "`r`n"
    $ownPartial = "partial-$ContentId-"
    return @"
!include "FileFunc.nsh"
Name "SSA Consulta Rapida Cpp Portable"
OutFile "$OutFile"
RequestExecutionLevel user
SilentInstall silent
AutoCloseWindow true
Icon "$ArtifactDir\app_icon.ico"
SetCompressor /SOLID lzma
Section
StrCpy `$2 "$CacheRoot"
StrCpy `$3 "`$2\$ContentId"
IfFileExists "`$3\ssa_consulta_rapida.exe" check_copy
; A folder left without its program runs nothing and would block the rename below on every start.
RMDir /r "`$3"
extract:
; Extracted aside and published with one rename, so no start runs a half-written copy.
System::Call 'Kernel32::GetCurrentProcessId() i .r4'
ClearErrors
SetOutPath "`$2\$ownPartial`$4"
File /r "$ArtifactDir\*.*"
SetOutPath "`$2"
; A silent File only sets the error flag on a file it could not write (disk full, antivirus).
IfErrors drop_partial
Rename "`$2\$ownPartial`$4" "`$3"
IfErrors 0 ready
drop_partial:
; Extraction failed, or another start of this build published first: run its copy, if any.
RMDir /r "`$2\$ownPartial`$4"
IfFileExists "`$3\ssa_consulta_rapida.exe" ready
; No /SD: the portable is always silent, so a default answer would hide this from every user.
MessageBox MB_ICONSTOP "Nao foi possivel preparar o programa em `$3"
SetErrorLevel 2
Quit
check_copy:
; Only a missing file means a broken copy: a file the program writes beside itself (the WebEngine
; debug.log) must not extract it again on every start (audit 2026-12-01 night, C1).
$fileChecks
Goto ready
broken_copy:
; A copy another start of this build is running is never deleted under it: it runs as it is.
ClearErrors
FileOpen `$8 "`$3\ssa_consulta_rapida.exe" a
IfErrors ready
FileClose `$8
RMDir /r "`$3"
Goto extract
ready:
; The copies of other builds go once their program is closed: a running program cannot be
; opened for writing. This build's own partial-* folders go too: its copy is published, so no
; start of it can publish another. A partial-* folder of another build stays.
FindFirst `$5 `$6 "`$2\*"
clean_loop:
StrCmp `$6 "" clean_done
StrCmp `$6 "." clean_next
StrCmp `$6 ".." clean_next
StrCmp `$6 "$ContentId" clean_next
StrCpy `$7 `$6 $($ownPartial.Length)
StrCmp `$7 "$ownPartial" clean_remove
StrCpy `$7 `$6 8
StrCmp `$7 "partial-" clean_next
; A folder without the program runs nothing; FileOpen "a" would create an empty one (E2.2).
IfFileExists "`$2\`$6\ssa_consulta_rapida.exe" 0 clean_remove
ClearErrors
FileOpen `$8 "`$2\`$6\ssa_consulta_rapida.exe" a
IfErrors clean_next
FileClose `$8
clean_remove:
RMDir /r "`$2\`$6"
clean_next:
FindNext `$5 `$6
Goto clean_loop
clean_done:
FindClose `$5
`${GetParameters} `$0
System::Call 'Kernel32::SetEnvironmentVariable(t "SSA_PORTABLE_LAUNCHER", t "`$EXEPATH") i'
SetOutPath "`$3"
ExecWait '"`$3\ssa_consulta_rapida.exe" `$0' `$1
SetErrorLevel `$1
SectionEnd
"@
}

function Publish-WindowsReleaseSet {
    param(
        [Parameter(Mandatory)]
        [string]$StageDir,
        [Parameter(Mandatory)]
        [string]$DistRoot,
        [Parameter(Mandatory)]
        [string]$Version,
        [Parameter(Mandatory)]
        [string]$CommitSha,
        [Parameter(Mandatory)]
        [string]$RepoRoot,
        [Parameter(Mandatory)]
        [string]$Platform,
        [Parameter(Mandatory)]
        [string]$Architecture,
        [Parameter(Mandatory)]
        [ValidateSet("msvc", "llvm", "mingw")]
        [string]$Toolchain,
        [Parameter(Mandatory)]
        [bool]$TaggedRelease,
        [Parameter(Mandatory)]
        [string]$Preset,
        [Parameter(Mandatory)]
        [string]$QtKit,
        [Parameter(Mandatory)]
        [string]$Compiler,
        [string]$CompilerVersion = "",
        [Parameter(Mandatory)]
        [string]$Linker,
        [string]$QtVersion = "",
        [string]$CMakeVersion = "",
        [string]$NinjaVersion = ""
    )
    # Every move and delete below must stop the swap on failure, whatever the caller's preference.
    $ErrorActionPreference = "Stop"
    # Folders move with [System.IO.Directory]::Move, a single rename that fails whole. When the
    # rename fails (an app running from final\), PowerShell 7 Move-Item moves the items one by one
    # and stops at the busy one: the 0.9.101 package run on 2026-11-16 left final\ split and the
    # cleanup deleted the installer, release.json and SHA256SUMS. All folders are under $DistRoot.

    if (-not (Test-Path -LiteralPath $StageDir -PathType Container)) {
        throw "Windows release set is incomplete: stage directory not found."
    }

    $portableFiles = @(Get-ChildItem -LiteralPath $StageDir -File -Filter "*.exe" |
        Where-Object { $_.Name -notlike "*-installer.exe" })
    $installerFiles = @(Get-ChildItem -LiteralPath $StageDir -File -Filter "*-installer.exe")
    $zipFiles = @(Get-ChildItem -LiteralPath $StageDir -File -Filter "*.zip")
    $standaloneDirs = @(Get-ChildItem -LiteralPath $StageDir -Directory -Filter "*-standalone")
    $standaloneExecutables = if ($standaloneDirs.Count -eq 1 -and $portableFiles.Count -eq 1) {
        @(Get-ChildItem -LiteralPath $standaloneDirs[0].FullName -File |
            Where-Object { $_.Name -eq $portableFiles[0].Name })
    } else {
        @()
    }
    if ($portableFiles.Count -ne 1 -or $installerFiles.Count -ne 1 -or
        $zipFiles.Count -ne 1 -or $standaloneDirs.Count -ne 1 -or
        $standaloneExecutables.Count -ne 1) {
        throw "Windows release set is incomplete: portable, installer, zip and standalone are required."
    }

    foreach ($identityPart in @($Version, $CommitSha, $Platform, $Architecture, $Toolchain)) {
        if ($identityPart -notmatch '^[A-Za-z0-9._-]+$') {
            throw "Windows release identity contains an unsupported value: $identityPart"
        }
    }
    if ($Platform -ne "windows" -or $Architecture -notin @("amd64", "arm64")) {
        throw "Windows release identity is invalid: platform=$Platform architecture=$Architecture"
    }

    $releaseId = "$Version-$CommitSha-$Platform-$Architecture-$Toolchain"
    $releaseRecord = [ordered]@{
        version = $Version
        commit = $CommitSha
        release = $releaseId
        platform = $Platform
        architecture = $Architecture
        toolchain = $Toolchain
        preset = $Preset
        qtKit = $QtKit
        compiler = $Compiler
        compilerVersion = $CompilerVersion
        linker = $Linker
        qtVersion = $QtVersion
        cmakeVersion = $CMakeVersion
        ninjaVersion = $NinjaVersion
    }
    $releaseRecord | ConvertTo-Json |
        Set-Content -LiteralPath (Join-Path $StageDir "release.json") -Encoding UTF8

    $hashLines = @(Get-ReleaseSha256Manifest -Root $StageDir)
    $hashLines | Set-Content -LiteralPath (Join-Path $StageDir "SHA256SUMS") -Encoding ASCII

    $releasesRoot = Join-Path $DistRoot "releases"
    $releaseDir = Join-Path $releasesRoot $releaseId
    $finalDir = Join-Path $DistRoot "final"
    $previousDir = Join-Path $DistRoot "previous"
    $nextFinalDir = Join-Path $DistRoot ".final-$PID-staging"
    $nextPreviousDir = Join-Path $DistRoot ".previous-$PID-staging"
    $priorFinalDir = Join-Path $DistRoot ".final-$PID-prior"
    $priorPreviousDir = Join-Path $DistRoot ".previous-$PID-prior"
    $currentPath = Join-Path $DistRoot "current.json"
    $previousPath = Join-Path $DistRoot "previous.json"
    $nextCurrentPath = Join-Path $DistRoot ".current-$PID.json"
    $nextPreviousPath = Join-Path $DistRoot ".previous-$PID.json"
    $priorCurrentPath = Join-Path $DistRoot ".current-$PID-prior.json"
    $priorPreviousPath = Join-Path $DistRoot ".previous-$PID-prior.json"
    $lockPath = Join-Path $DistRoot ".publish.lock"
    $lockStream = $null
    $finalMoved = $false
    $currentMoved = $false
    $newFinalPlaced = $false
    $newCurrentPlaced = $false
    $previousMoved = $false
    $previousRecordMoved = $false
    $previousPromoted = $false
    $previousRecordPromoted = $false
    $publicationError = $null
    $cleanupErrors = @()
    try {
        try {
            $lockStream = [System.IO.File]::Open(
                $lockPath,
                [System.IO.FileMode]::OpenOrCreate,
                [System.IO.FileAccess]::ReadWrite,
                [System.IO.FileShare]::None
            )
        }
        catch [System.IO.IOException] {
            throw "Another Windows release publication is already running for: $DistRoot"
        }

        New-Item -ItemType Directory -Path $releasesRoot -Force | Out-Null
        $publicationSource = $StageDir
        if ($TaggedRelease -and (Test-Path -LiteralPath $releaseDir -PathType Container)) {
            $existingHashes = @(Get-Content -LiteralPath (Join-Path $releaseDir "SHA256SUMS"))
            $actualHashes = @(Get-ReleaseSha256Manifest -Root $releaseDir)
            if (($existingHashes -join "`n") -ne ($actualHashes -join "`n")) {
                throw "Immutable Windows release integrity check failed: $releaseId"
            }
            if (($existingHashes -join "`n") -ne ($hashLines -join "`n")) {
                throw "Immutable Windows release already exists with different hashes: $releaseId"
            }
            $publicationSource = $releaseDir
        } elseif ($TaggedRelease) {
            [System.IO.Directory]::Move($StageDir, $releaseDir)
            $publicationSource = $releaseDir
        }

        Get-Item -LiteralPath $nextFinalDir, $nextPreviousDir, $priorFinalDir, $priorPreviousDir -Force -ErrorAction SilentlyContinue |
            Remove-Item -Recurse -Force
        Get-Item -LiteralPath $nextCurrentPath, $nextPreviousPath, $priorCurrentPath, $priorPreviousPath -Force -ErrorAction SilentlyContinue |
            Remove-Item -Force
        Copy-Item -LiteralPath $publicationSource -Destination $nextFinalDir -Recurse
        $releaseRecord | ConvertTo-Json |
            Set-Content -LiteralPath $nextCurrentPath -Encoding UTF8
        if (Test-Path -LiteralPath $finalDir -PathType Container) {
            Copy-Item -LiteralPath $finalDir -Destination $nextPreviousDir -Recurse
            if (Test-Path -LiteralPath $currentPath -PathType Leaf) {
                Copy-Item -LiteralPath $currentPath -Destination $nextPreviousPath
            } elseif (Test-Path -LiteralPath (Join-Path $finalDir "release.json") -PathType Leaf) {
                Copy-Item -LiteralPath (Join-Path $finalDir "release.json") -Destination $nextPreviousPath
            } else {
                Remove-Item -LiteralPath $nextPreviousDir -Recurse -Force
            }
        }

        try {
            if (Test-Path -LiteralPath $finalDir -PathType Container) {
                [System.IO.Directory]::Move($finalDir, $priorFinalDir)
                $finalMoved = $true
                if (Test-Path -LiteralPath $currentPath -PathType Leaf) {
                    Move-Item -LiteralPath $currentPath -Destination $priorCurrentPath
                    $currentMoved = $true
                }
            }
            [System.IO.Directory]::Move($nextFinalDir, $finalDir)
            $newFinalPlaced = $true
            Move-Item -LiteralPath $nextCurrentPath -Destination $currentPath -Force
            $newCurrentPlaced = $true
            if ($finalMoved -and (Test-Path -LiteralPath $nextPreviousDir -PathType Container) -and
                (Test-Path -LiteralPath $nextPreviousPath -PathType Leaf)) {
                if (Test-Path -LiteralPath $previousDir -PathType Container) {
                    [System.IO.Directory]::Move($previousDir, $priorPreviousDir)
                    $previousMoved = $true
                }
                if (Test-Path -LiteralPath $previousPath -PathType Leaf) {
                    Move-Item -LiteralPath $previousPath -Destination $priorPreviousPath
                    $previousRecordMoved = $true
                }
                [System.IO.Directory]::Move($nextPreviousDir, $previousDir)
                $previousPromoted = $true
                Move-Item -LiteralPath $nextPreviousPath -Destination $previousPath
                $previousRecordPromoted = $true
            }
        }
        catch {
            # Remove only what this run placed: when the first move fails, final\ and current.json
            # are still the previous delivery (P76: they used to be deleted here).
            if ($newFinalPlaced) {
                Get-Item -LiteralPath $finalDir -Force -ErrorAction SilentlyContinue |
                    Remove-Item -Recurse -Force
            }
            if ($newCurrentPlaced) {
                Get-Item -LiteralPath $currentPath -Force -ErrorAction SilentlyContinue |
                    Remove-Item -Force
            }
            if ($finalMoved -and (Test-Path -LiteralPath $priorFinalDir -PathType Container)) {
                [System.IO.Directory]::Move($priorFinalDir, $finalDir)
                $finalMoved = $false
            }
            if ($currentMoved -and (Test-Path -LiteralPath $priorCurrentPath -PathType Leaf)) {
                Move-Item -LiteralPath $priorCurrentPath -Destination $currentPath
                $currentMoved = $false
            }
            if ($previousPromoted) {
                Get-Item -LiteralPath $previousDir -Force -ErrorAction SilentlyContinue |
                    Remove-Item -Recurse -Force
            }
            if ($previousRecordPromoted) {
                Get-Item -LiteralPath $previousPath -Force -ErrorAction SilentlyContinue |
                    Remove-Item -Force
            }
            if ($previousMoved -and (Test-Path -LiteralPath $priorPreviousDir -PathType Container)) {
                [System.IO.Directory]::Move($priorPreviousDir, $previousDir)
                $previousMoved = $false
            }
            if ($previousRecordMoved -and (Test-Path -LiteralPath $priorPreviousPath -PathType Leaf)) {
                Move-Item -LiteralPath $priorPreviousPath -Destination $previousPath
                $previousRecordMoved = $false
            }
            throw
        }

        if (-not $TaggedRelease) {
            # The delivery is already published: a locked stage file (antivirus) is a warning, not a
            # failure that would make a rerun push this same commit into previous\.
            try {
                Remove-Item -LiteralPath $StageDir -Recurse -Force -ErrorAction Stop
            }
            catch {
                Write-Warning "Published, but the stage folder could not be removed: $StageDir ($($_.Exception.Message))"
            }
        }
        foreach ($candidate in @(Get-ChildItem -LiteralPath $releasesRoot -Directory -ErrorAction SilentlyContinue)) {
            $manifestPath = Join-Path $candidate.FullName "release.json"
            if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
                continue
            }
            try {
                $record = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
                $validIdentity = $record.release -eq $candidate.Name -and
                    $record.platform -eq $Platform -and $record.architecture -eq $Architecture -and
                    $record.toolchain -eq $Toolchain -and $record.release -eq "$($record.version)-$($record.commit)-$Platform-$Architecture-$Toolchain"
                if (-not $validIdentity) {
                    Write-Warning "Preserving release with invalid identity: $($candidate.FullName)"
                    continue
                }
                $releaseTags = @(& git -C $RepoRoot tag --points-at $record.commit --list "v$($record.version)")
                if ($LASTEXITCODE -ne 0) {
                    Write-Warning "Preserving release because tag verification failed: $($candidate.FullName)"
                    continue
                }
                if ($releaseTags -notcontains "v$($record.version)") {
                    Remove-Item -LiteralPath $candidate.FullName -Recurse -Force
                }
            }
            catch {
                Write-Warning "Preserving release with unreadable manifest: $($candidate.FullName)"
                continue
            }
        }
    }
    catch {
        $publicationError = $_
    }
    finally {
        if ($lockStream) {
            try {
                $lockStream.Dispose()
                Remove-Item -LiteralPath $lockPath -Force -ErrorAction Stop
            }
            catch {
                $cleanupErrors += "lock cleanup failed: $($_.Exception.Message)"
            }
        }
        # After a failure, a prior* copy whose restore did not finish is the only copy left of the
        # previous delivery: keep it for manual recovery instead of deleting it.
        $unrestored = @()
        if ($publicationError) {
            $unrestored = @(
                $(if ($finalMoved) { $priorFinalDir }),
                $(if ($currentMoved) { $priorCurrentPath }),
                $(if ($previousMoved) { $priorPreviousDir }),
                $(if ($previousRecordMoved) { $priorPreviousPath })
            ) | Where-Object { $_ }
        }
        foreach ($temporaryPath in @(
                $nextFinalDir,
                $nextPreviousDir,
                $priorFinalDir,
                $priorPreviousDir,
                $nextCurrentPath,
                $nextPreviousPath,
                $priorCurrentPath,
                $priorPreviousPath
            )) {
            if ($unrestored -contains $temporaryPath) {
                $cleanupErrors += "kept for manual recovery: $temporaryPath"
                continue
            }
            try {
                if (Test-Path -LiteralPath $temporaryPath -ErrorAction Stop) {
                    Remove-Item -LiteralPath $temporaryPath -Recurse -Force -ErrorAction Stop
                }
            }
            catch {
                $cleanupErrors += "temporary cleanup failed for ${temporaryPath}: $($_.Exception.Message)"
            }
        }
    }

    if ($publicationError) {
        if ($cleanupErrors.Count -ne 0) {
            throw "$($publicationError.Exception.Message) Cleanup also failed: $($cleanupErrors -join '; ')"
        }
        throw $publicationError
    }
    if ($cleanupErrors.Count -ne 0) {
        throw "Windows release publication cleanup failed: $($cleanupErrors -join '; ')"
    }
}
