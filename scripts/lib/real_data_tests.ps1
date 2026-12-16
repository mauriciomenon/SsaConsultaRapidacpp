# Owner 2026-12-14 (P167 (2)): two tests read real data and skip unless SSA_DERIVADAS_REAL_SHEET and
# SSA_DERIVADAS_EQUIVALENCE_DB are set. Set-RealDataTestCopies points them at copies of the operational sheet and
# database of this host in <build>\real_data (never at the originals); a host without them (CI) skips the two tests
# and the function says so. Used by scripts/lazy_scripts/test-windows.ps1 and scripts/package-windows.ps1, so the
# package tests run them on the build that is published.

# Returns the names of the variables it set; the caller removes them after ctest. A variable already set is kept. On an
# error it removes what it set before rethrowing, so a failed copy leaves nothing in the session (validation review of
# Codex, agy and DeepSeek, 2026-12-16).
function Set-RealDataTestCopies {
    param([Parameter(Mandatory)][string]$BuildDir)
    $operationalDir = Join-Path $HOME '.ssaconsultarapida'
    $realSheetFilter = 'SSAs Derivadas e Relacionadas*.xlsx'
    $copyDir = Join-Path $BuildDir 'real_data'
    $sheetDir = Join-Path $operationalDir 'docs_entrada'
    $database = Join-Path $operationalDir 'data\ssas.db'
    $setNames = @()
    try {
        if (-not $env:SSA_DERIVADAS_REAL_SHEET -and (Test-Path -LiteralPath $sheetDir)) {
            $sheet = Get-ChildItem -LiteralPath $sheetDir -Filter $realSheetFilter | Sort-Object LastWriteTime -Descending |
                Select-Object -First 1
            if ($sheet) {
                New-Item -ItemType Directory -Force -Path $copyDir | Out-Null
                $sheetCopy = Join-Path $copyDir 'derivadas.xlsx'
                Copy-Item -LiteralPath $sheet.FullName -Destination $sheetCopy -Force
                $setNames += 'SSA_DERIVADAS_REAL_SHEET'
                $env:SSA_DERIVADAS_REAL_SHEET = $sheetCopy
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
            $current = $copy -and $copy.Length -eq $source.Length -and $copy.LastWriteTime -eq $source.LastWriteTime
            if (-not $current -and $writing) {
                # an older copy would test other data than the database of today: the test skips instead
                Write-Warning "O banco $database esta sendo gravado (arquivo -wal ou -journal); o teste de equivalencia se pula nesta rodada."
            }
            elseif (-not $current) {
                Copy-Item -LiteralPath $database -Destination $databaseCopy -Force
                $after = Get-Item -LiteralPath $database
                $current = $after.LastWriteTime -eq $source.LastWriteTime -and $after.Length -eq $source.Length
                if (-not $current) {
                    Remove-Item -LiteralPath $databaseCopy
                    Write-Warning "O banco $database mudou durante a copia; o teste de equivalencia se pula nesta rodada."
                }
            }
            if ($current) {
                $setNames += 'SSA_DERIVADAS_EQUIVALENCE_DB'
                $env:SSA_DERIVADAS_EQUIVALENCE_DB = $databaseCopy
                Write-Host "Banco real para a equivalencia das derivadas: copia de $database"
            }
        }
    }
    catch {
        foreach ($name in $setNames) { Remove-Item "Env:$name" -ErrorAction SilentlyContinue }
        throw
    }
    foreach ($name in @('SSA_DERIVADAS_REAL_SHEET', 'SSA_DERIVADAS_EQUIVALENCE_DB')) {
        if (-not (Test-Path -LiteralPath "Env:$name")) {
            Write-Warning "$name sem valor: o teste com dados reais que depende dela se pula (dados procurados em $operationalDir)."
        }
    }
    return $setNames
}
