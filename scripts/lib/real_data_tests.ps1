# Owner 2026-12-14 (P167 (2)): two tests read real data and skip unless SSA_DERIVADAS_REAL_SHEET and
# SSA_DERIVADAS_EQUIVALENCE_DB are set. Set-RealDataTestCopies points them at copies of the operational sheet and
# database of this host in <build>\real_data (never at the originals); a host without them (CI) skips the two tests
# and the function says so. Used by scripts/lazy_scripts/test-windows.ps1 and scripts/package-windows.ps1, so the
# package tests run them on the build that is published.

# Returns the names of the variables it set; the caller removes them after ctest. A variable already set is kept.
function Set-RealDataTestCopies {
    param([Parameter(Mandatory)][string]$BuildDir)
    $operationalDir = Join-Path $HOME '.ssaconsultarapida'
    $realSheetFilter = 'SSAs Derivadas e Relacionadas*.xlsx'
    $copyDir = Join-Path $BuildDir 'real_data'
    $sheetDir = Join-Path $operationalDir 'docs_entrada'
    $database = Join-Path $operationalDir 'data\ssas.db'
    $setNames = @()
    if (-not $env:SSA_DERIVADAS_REAL_SHEET -and (Test-Path -LiteralPath $sheetDir)) {
        $sheet = Get-ChildItem -LiteralPath $sheetDir -Filter $realSheetFilter | Sort-Object LastWriteTime -Descending |
            Select-Object -First 1
        if ($sheet) {
            New-Item -ItemType Directory -Force -Path $copyDir | Out-Null
            $env:SSA_DERIVADAS_REAL_SHEET = Join-Path $copyDir 'derivadas.xlsx'
            Copy-Item -LiteralPath $sheet.FullName -Destination $env:SSA_DERIVADAS_REAL_SHEET -Force
            $setNames += 'SSA_DERIVADAS_REAL_SHEET'
            Write-Host "Planilha real das derivadas: copia de $($sheet.FullName)"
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
            $setNames += 'SSA_DERIVADAS_EQUIVALENCE_DB'
            Write-Host "Banco real para a equivalencia das derivadas: copia de $database"
        }
    }
    foreach ($name in @('SSA_DERIVADAS_REAL_SHEET', 'SSA_DERIVADAS_EQUIVALENCE_DB')) {
        if (-not (Test-Path -LiteralPath "Env:$name")) {
            Write-Warning "$name sem valor: o teste com dados reais que depende dela se pula (dados procurados em $operationalDir)."
        }
    }
    return $setNames
}
