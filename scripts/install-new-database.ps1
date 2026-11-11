# Installs a re-read database (ssas.db + ssas.analytics.db, plus ssas.import.db when the re-read
# has one) in place of the operational one.
# Nothing is deleted: the current files are renamed to *.bak-<stamp>; ssas.search.db is renamed
# too and the app rebuilds it on the next search. Dry run by default; -Apply does it.
# Usage: pwsh -NoProfile -File scripts/install-new-database.ps1 -NewDir <folder with the new files>
#        pwsh -NoProfile -File scripts/install-new-database.ps1 -NewDir <folder> -Apply
param(
    [Parameter(Mandatory)] [string]$NewDir,
    [string]$DataDir = (Join-Path $env:USERPROFILE '.ssaconsultarapida\data'),
    [switch]$Apply
)
$ErrorActionPreference = 'Stop'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'

function Query([string]$Path, [string]$Sql) {
    $result = sqlite3 "file:${Path}?mode=ro" $Sql
    if ($LASTEXITCODE -ne 0) { throw "sqlite3 failed on ${Path}: $Sql" }
    return $result
}

function Assert-NotInUse([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return }
    foreach ($suffix in '-wal', '-shm', '-journal') {
        if (Test-Path -LiteralPath "$Path$suffix") {
            throw "$Path$suffix exists: close the C++ app and the Python app (or let SQLite checkpoint) first"
        }
    }
    try {
        $stream = [IO.File]::Open($Path, 'Open', 'ReadWrite', 'None')
        $stream.Dispose()
    } catch {
        throw "$Path is open in another program (C++ app, CLI or Python app): close it first"
    }
}

function Analytics-State([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return [pscustomobject]@{ Weeks = 0; Warning = '' } }
    $weeks = Query $Path 'SELECT count(DISTINCT observed_iso_week) FROM activity_analytics_snapshot;'
    $warning = Query $Path "SELECT COALESCE(warning_window_days, '') FROM activity_analytics_meta WHERE dataset='SSA';"
    return [pscustomobject]@{ Weeks = [int]$weeks; Warning = "$warning" }
}

$newDb = Join-Path $NewDir 'ssas.db'
$newAnalytics = Join-Path $NewDir 'ssas.analytics.db'
$currentDb = Join-Path $DataDir 'ssas.db'
$currentAnalytics = Join-Path $DataDir 'ssas.analytics.db'
$currentSearch = Join-Path $DataDir 'ssas.search.db'
# P103: the import registry travels with its database; a database without one rebuilds it.
$newRegistry = Join-Path $NewDir 'ssas.import.db'
$currentRegistry = Join-Path $DataDir 'ssas.import.db'
$hasRegistry = Test-Path -LiteralPath $newRegistry

foreach ($file in $newDb, $newAnalytics) {
    if (-not (Test-Path -LiteralPath $file)) { throw "missing $file" }
    Assert-NotInUse $file
}
foreach ($file in $currentDb, $currentAnalytics, $currentSearch, $currentRegistry, $newRegistry) { Assert-NotInUse $file }
if (Get-Process -Name 'ssa_consulta_rapida', 'ssa_consulta_rapida_cli' -ErrorAction SilentlyContinue) {
    throw 'The C++ app or its CLI is running: close it first.'
}

foreach ($file in $newDb, $newAnalytics) {
    $check = Query $file 'PRAGMA quick_check;'
    if ($check -ne 'ok') { throw "quick_check of ${file}: $check" }
}
$newCount = Query $newDb 'SELECT count(*) FROM ssa_table;'
$currentCount = if (Test-Path -LiteralPath $currentDb) { Query $currentDb 'SELECT count(*) FROM ssa_table;' } else { 0 }
"new database: $newCount SSAs (current: $currentCount), quick_check ok"

# The analytics file keeps weekly snapshots no re-read can rebuild and the user's warning window.
$before = Analytics-State $currentAnalytics
$after = Analytics-State $newAnalytics
"analytics weeks: current $($before.Weeks), new $($after.Weeks); warning_window_days: current '$($before.Warning)', new '$($after.Warning)'"
if ($after.Weeks -lt $before.Weeks) { throw 'the new analytics file has fewer weekly snapshots than the current one' }
if ($before.Warning -ne '' -and $after.Warning -ne $before.Warning) {
    throw 'the new analytics file lost the configured warning_window_days'
}

if ($hasRegistry) {
    $check = Query $newRegistry 'PRAGMA quick_check;'
    if ($check -ne 'ok') { throw "quick_check of ${newRegistry}: $check" }
    $link = Query $newDb 'SELECT generation FROM ssa_import_link;'
    $meta = Query $newRegistry 'SELECT generation FROM import_meta;'
    if ("$link" -ne "$meta") { throw "the new ssas.import.db belongs to another database (generation '$meta', ssas.db '$link')" }
    "import registry: generation $meta matches the new ssas.db"
} else {
    "import registry: none in $NewDir; the current one is set aside and the next import rebuilds it"
}

$hashes = @{}
foreach ($file in @($newDb, $newAnalytics) + @($newRegistry | Where-Object { $hasRegistry })) {
    $hashes[$file] = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
}

$plan = @(
    @{ Current = $currentDb; New = $newDb },
    @{ Current = $currentAnalytics; New = $newAnalytics },
    @{ Current = $currentSearch; New = $null },
    @{ Current = $currentRegistry; New = $(if ($hasRegistry) { $newRegistry } else { $null }) }
)
foreach ($step in $plan) {
    "rename $($step.Current) -> $(Split-Path -Leaf $step.Current).bak-$stamp"
    if ($step.New) { "copy   $($step.New) -> $($step.Current)" }
}
if (-not $Apply) {
    'dry run only: pass -Apply to do it'
    return
}

$renamed = @()
$copied = @()
try {
    foreach ($step in $plan) {
        if (Test-Path -LiteralPath $step.Current) {
            Rename-Item -LiteralPath $step.Current -NewName "$(Split-Path -Leaf $step.Current).bak-$stamp"
            $renamed += $step.Current
        }
    }
    foreach ($step in $plan | Where-Object { $_.New }) {
        # Listed before the copy: a copy that fails midway leaves a partial file to discard.
        $copied += $step.Current
        Copy-Item -LiteralPath $step.New -Destination $step.Current
        if ((Get-FileHash -LiteralPath $step.Current -Algorithm SHA256).Hash -ne $hashes[$step.New]) {
            throw "SHA-256 of the copied $($step.Current) differs from the source"
        }
    }
} catch {
    # Put the previous files back exactly as they were; only our own copies are discarded.
    foreach ($file in $copied) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file -Force }
    }
    foreach ($file in $renamed) {
        Rename-Item -LiteralPath "$file.bak-$stamp" -NewName (Split-Path -Leaf $file)
    }
    throw "install failed and was rolled back: $_"
}
$final = Query $currentDb 'PRAGMA quick_check; SELECT count(*) FROM ssa_table;'
"installed. check: $($final -join ' / ')"
"rollback: delete the new ssas.db, ssas.analytics.db and ssas.import.db, then rename the *.bak-$stamp files back"
