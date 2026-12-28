# SSA XLSX Import Contract

## Supported Input

- Main SSA import, incremental rescan, and full rescan accept only `.xlsx`.
- `.xls` is inventoried as pending but never parsed or converted by the SSA
  workflow. The legacy LibreOffice converter remains isolated for an explicit
  future workflow.
- Full discovery freezes root plus `processadas/`, excludes `nosurvivor/`, and
  processes each file sequentially without a corpus cap. The 64-file guard is
  limited to explicit external selection. Known gap (open item P86): the
  preflight still sums the sizes of the whole corpus against 1 GiB
  (`ImportFileStager.cpp`), so a full rescan is refused above that total; only the
  128 MiB per-file cap belongs to the rescan. Two ways to close it, both recorded
  until the owner picks one: (A) apply the total only to explicit external
  selections and keep the per-file cap for the rescan (matches this contract,
  recommended); (B) keep a total for the rescan too and raise it to a documented
  value, which postpones the failure instead of removing it.
  P86 closed on 2026-11-08 with option A (owner order; the text above is kept as
  the record): the 1 GiB total applies only to explicit external selections
  (`stageExternalFiles`). Import from the input folder and both rescans list the
  input and `processadas/` files without a total; each file keeps the 128 MiB cap.
  Test: `P86 rescan staging has no total size limit across the input and processed
  folders`.
- Every worksheet is read in workbook order. A cover sheet may precede a data
  sheet; every data sheet must satisfy the same validation contract.

## Header And Row Validity

- The source contract lists 184 labels. Normalization collapses them into 168
  executable alias keys mapped to 77 canonical SSA fields.
- Repeated semantic families are resolved by documented position. An overflow,
  collision, or unresolved ambiguity rejects the file.
- A position keeps the meaning its report gives it, as in the Python import:
  `desde` is the Tempo Excedido start in "Pendentes de Programar" and the
  Tempo Total start in "SSAs em Desvio" (the only `Desde` of that report).
- Per-event reports (parcial, desvio historico, espera) carry the event's
  responsible, description, times and justification under the SSA field
  aliases, so the retained event row writes those SSA fields, as in Python.
- Minimum header schema is `numero_ssa`, `descricao_ssa`, and `data_cadastro`
  (a workbook without those columns is rejected).
- Row validity (user decision R8, same rule as Python): only a row without a
  valid `numero_ssa` is dropped. Every other row is kept as the sheet has it;
  an invalid field (date, `semana_*`, integer) is stored as NULL and its raw
  text goes to `valores_originais`. A missing description or date does not
  drop the row. A workbook is rejected only when it has no valid row.
  Exception pinned by tests: a fractional or int64-overflowing value in
  `num_reprogramacoes`, `total_de_reprogramacoes` or `numero_desvios` rejects the
  whole file (`SsaSpreadsheetMapper.cpp`); in a full rescan that fails the
  publication (open item P88, OWNER DECISION PENDING, two options recorded:
  (A) keep it: a malformed count rejects the file, which protects the data but
  lets one bad cell in an old sheet block a full rescan; (B) treat it like the
  other integer columns: store NULL and keep the raw text in `valores_originais`,
  which never blocks a rescan but turns a bad count into a missing one).
  P88 closed on 2026-11-08 with option B (owner decision; the text above is kept
  as the record, and the exception no longer holds for spreadsheets). An invalid
  count is a value that looks like a number but is not an exact 64-bit integer: a
  non-zero fraction (`2.5`, `1e-1`) or a value past +/-9223372036854775807. In
  `num_reprogramacoes`, `total_de_reprogramacoes` and `numero_desvios` it is stored
  NULL, its sheet text goes to `valores_originais`, and an invalid
  `num_reprogramacoes` is not backfilled from the total (only an empty one is).
  The import shows one warning per file on screen and in the log: `Importacao: N
  contagem(ns) invalida(s) gravada(s) vazia(s) (texto original em
  valores_originais) em <file>: aba <S> linha <R> <coluna>='<raw>'`. Not invalid,
  unchanged: `3`, `3.0`, `3e0` store 3; text that is not a number (`abc`,
  `Reprogramacao #1`, `Desvio #1`) is stored NULL without that warning. This
  differs from Python, where `astype("Int64")` raises on a fraction
  (`extracao/extractor.py:648-653`). (Update 2026-11-26, P117: the Python survey of 2026-11-24
  says Python now also stores NULL with the original text; not rechecked in the Python code.) Still rejecting: a count value of that kind
  already stored in an old database, met when the SSA is updated (writer path,
  test "sqlite legacy deviation counts use the same numeric coercion"); no case
  exists in the current data. Tests: "P88 SSA spreadsheet mapper stores an invalid
  integer count empty and keeps the file", "P88 spreadsheet invalid count is stored
  empty with its original and shown", "P88 SSA import count with an invalid key
  list stores it empty without backfill".
- SSA number normalizes spaces, `YYYY-XXXXX`, and Excel `.0`, then must contain
  exactly nine digits. Letters, ambiguity, and out-of-contract values drop the
  row.
- `data_cadastro` is never filled from another column (user decision U3): an
  empty or invalid "Emitida Em" stays NULL.
- Null rule (user decision P13): a cell is NULL only when it is empty after
  trim. Typed `-`, `N/A`, `NULL`, `None`, `nan`, `<NA>` and the like stay text
  (also as derivadas relation labels); in a typed column they are invalid
  fields (NULL plus original). Text is trimmed; the spaced original goes to
  `valores_originais`.
- An Excel error cell (`t="e"`) is stored as the text Excel shows (`#N/A`,
  `#REF!`, `#VALUE!`); in a typed column it follows the invalid-field rule
  (user decision U2).
- One warning per workbook and kind, in the Python format: `Importacao: N
  linha(s) descartada(s) em <file>: aba <S> linha <R>: numero_ssa='<raw>'
  (numero invalido)`, `Importacao: N SSA(s) sem data_cadastro em <file>:
  <numero>='<raw>'` and `Importacao: N campo(s) invalido(s) em <file>: aba <S>
  linha <R> <coluna>='<raw>'` (`<raw>` as Python `repr`). A kept SSA without a
  date is logged, not a run warning.
- Excel 1900 and 1904 date systems are supported. A formula without cached
  value is rejected instead of being evaluated or accepted as empty. Date
  serials past 9999-12-31 reject the workbook.
- Row labels of per-event SAM reports are not counts: `Reprogramacao #N`
  (`num_reprogramacoes`) and `Desvio #N` (`numero_desvios`) yield no value, so
  the count from the reprogramming / `Numero de Desvios` count headers is kept. Legacy
  `Desvio #N` text becomes NULL when the SSA is updated.
- A continuation row of those reports (values, but no SSA number and no
  description) is not imported and counts as `skipped`; a blank row counts as
  nothing.
- `desde`, `desde_1`, `desde_2`, `ate`, `ate_1`, `ate_2` are stored as
  `YYYY-MM-DD HH:MM:SS` (column type `DateTimeText`) and shown as stored.
- The SAM "SSAs Legadas" report (`SAAs_*.xlsx`, alphanumeric numbers) is a
  known family that is ignored, like the derivation report.

## Snapshot And Merge Policy

Snapshot precedence follows the Python tuple `(data_planilha, file date)`:

1. spreadsheet date (`data_planilha`) decides first;
2. equal spreadsheet dates are broken by the file date: date and time encoded
   in the original source name, else source file modification time, else file
   creation time; a row without a file date sorts before any row with one, so
   the order is total and never depends on the order rows are read;
3. rows still equal are resolved by content, never rejected and never by read
   order: the row with more non-empty fields wins, then the larger canonical
   JSON serialization (sorted keys, ASCII escapes, trimmed values, numbers as
   exact decimals, dates as `YYYY-MM-DD HH:MM:SS`, coded fields lowercased);
   identical rows are one; the loser only fills empty fields; the repeat is
   journaled at Info level;
4. registration date is the last fallback for a row with no other date; it
   never breaks a tie between rows that carry a spreadsheet or file date.

Value equality is canonical: the same date in another format, the same number
in another spelling (`1.0` and `1`, compared exactly, never as floating point)
and a case-only difference in a coded field are not changes; the stored
spelling is kept. This is the same rule as the Python importer.

Creation time comes last because a staged copy carries a fresh one; it is
transient metadata and never manufactures a persisted update by itself. A row
without any date never wins over a dated one and is not a conflict; a dated row,
or a tie without dates, updates an undated one. An older snapshot changes
nothing. An equal snapshot preserves `situacao` except that a terminal `STE` may
finalize a transient state, and may complete only empty fields or allowed
operational indicators. A newer snapshot updates only fields present and
non-empty in the input. Missing fields never erase stored values. `STE` (final
execution) and `SCA` (approved cancellation) are terminal; `SCS` remains
transient. A terminal record never reopens: `situacao` and where it came from
(`arquivo_origem`, `data_planilha`, `data_arquivo_origem`, `data_criacao_arquivo`)
are decided by one row (a terminal row over an open one, otherwise the newest);
every other field keeps following the newest observation that has a value for it
(slice 4, `campos_rank`), and an empty value never erases. Previous wording, kept:
"A terminal record is never overwritten by a newer snapshot, not even its
indicators or metadata." Coded fields (`situacao`,
`setor_emissor`, `setor_executor`, `localizacao_codigo`,
`grau_prioridade_emissao`, `grau_prioridade_planejamento`, `execucao_simples`)
compare without case: a case-only difference is neither a change nor a conflict.

Source names are classified as `Executadas`, `DerivadasRelacionadas`, `Desvios`,
or `Geral`. Executadas is the strongest evidence for final STE rows. Derivadas
and related workbooks and files with `desvio` in the name are separate profiles;
their richer execution, delay, partial-run, waiting, deviation, scheduling,
and rescheduling fields may enrich an eligible snapshot without regressing the
status. This profile classification is domain metadata, not a second database
schema.

The current schema has one `descricao_execucao` column, so a valid incoming
execution overwrites that column as before. `ExecutionHistoryPolicy` already
selects `descricao_execucao_2`, `descricao_execucao_3`, and later columns when
they exist; adding those columns is deferred until schema stabilization. Sparse
workbooks preserve previously stored rich fields, while a richer equal snapshot
may fill or improve them.

Equal snapshots and repeated rows:

- Filename timestamps have minute resolution; ISO names with a time
  (`2026-07-15T10.00`) use it. There is no extra modification-time tie-break:
  rows of the same instant are resolved by content (Snapshot precedence, item 3).
- The same rule covers an SSA repeated inside one workbook, across worksheets
  and across workbooks of the same instant: nothing is rejected, the winner is
  chosen by content, its `situacao` applies (a terminal promotion always wins),
  and the repeat is logged at Info as `Import repeated SSA, resolved by content`
  with SSA, first differing field, both values and both files.
- Numbers compare by exact decimal value (`1.0`, `1`, `1e0`), except codes with
  leading zeros or an explicit sign, which stay text (`007` differs from `7`).
- The rows of a run are folded per SSA before anything is written
  (`SsaImportGroup`), and each stored field carries its owner (`campos_rank`), so
  the same sheets give the same database in any order or batch split (slices 4
  and 5, proven on the two real 2026-07-01 sheets in three orders). Known limit
  (L1): rows with the same precedence and different content that land in
  different batches of 64 files are settled by the larger text, not by content;
  files of the same date are kept in one batch to avoid it.
- Previous text, kept (superseded by slices 4-5): "Known limits, pending an owner
  decision: rows are merged in read order against the session state, so a terminal
  row of the batch and a newer open row of the same SSA can end differently
  depending on order; a whole-run consolidation per SSA (as planned in the Python
  importer) would remove it."

## Atomicity And Results

- Incremental import commits each accepted file atomically through selective
  merge. Full rescan commits the complete accepted corpus in one transaction.
- A mixed or rejected full corpus preserves the complete previous database. A
  workbook with no SSA number column is not an SSA export: it is ignored and
  preserved in `docs_entrada`, and the rest of the rescan proceeds (`6c8e080`).
  Stated explicitly on 2026-11-08 (same behavior, read from code and tests): three
  cases differ. (1) No SSA number column: ignored and preserved, the rescan goes
  on. (2) An SSA number column but another required column missing: the batch is
  rejected. (3) A workbook that cannot be read (not a zip package, damaged): that
  file is `Failed`, the others `Rejected` ("lote revertido"), and a full or
  incremental rescan publishes nothing, so the previous database stays (P43,
  test "P43 failed rescan distinguishes the unreadable file from the rejected
  batch"). One damaged workbook in `processadas/` therefore blocks every full
  rescan until it is removed or replaced.
  Changed on 2026-11-08 by owner decision P99 (case 3 above is kept as the
  record of the previous rule): in a full or incremental rescan, a workbook
  whose content is not a usable XLSX (not a zip, empty, truncated, a missing
  part, damaged XML, an invalid shared string, a size past the reader limits;
  the reader's `XlsxFormatError`) is set aside like case 1: status `Ignored`,
  reason `damaged_workbook` with the reader's message as detail, kept where it
  is (never consolidated), a warning on the result, and the rest of the rescan
  is published. I/O, database, cancellation and source-changed (deferred)
  errors still fail the run. External import and SAM refresh keep reporting a
  damaged workbook as `Failed`. Tests: "P99 rescan sets a damaged workbook aside
  and publishes the others" (9 kinds of damage x full/incremental, plus the
  file inside `processadas/`), "P99 external import still reports a damaged
  workbook as failed". Trimmed the same day at the owner's request (lean tests):
  5 kinds, one per reader layer (not a zip, empty, truncated, worksheet XML,
  shared string), x full (file in `processadas/`) and incremental (file in the
  input folder). The "P99 external import" test was then removed as a repeat of
  "spreadsheet import workflow reports xlsx read failure cause", which pins the
  same external `Failed` result.
  Noted on 2026-11-09: the tests "P43 failed rescan distinguishes the unreadable
  file from the rejected batch" and "spreadsheet import workflow reports xlsx read
  failure cause" named above no longer exist (removed in the lean-tests cuts of
  2026-11-08), so the external `Failed` result had no test. It is pinned again by
  "P99 external import still reports a damaged workbook as failed": with one
  readable and one damaged workbook picked, the run is `Failed`, the damaged file
  is `Failed`, and the readable file is still `Applied` and written (observed
  behavior; unlike case 3 of the rescan, the other file is not "lote revertido").
  Owner decision 2026-11-09: this is the wanted behavior; the readable workbook is
  written and the damaged one is reported `Failed`.
- Public workflow status includes `NoChanges`. Per-file status is `Applied`,
  `NoChanges`, `NoValidRows`, `Rejected`, `Failed`, or `Canceled`.
- [2026-12-24] The reason of a file that was not applied (`damaged_workbook` and
  the others) and the code of the lock that stopped a run have one list,
  `src/ports/WorkflowCodes.h`. The log and the command line show the code; the
  screen shows the text that `WorkflowCommandViewModel.cpp` gives to it. Tests:
  `every_reason_of_a_file_not_applied_has_a_text` and
  `a_lock_message_gives_back_the_process_it_names`.
- [2026-12-24] (P204) The per-file status also has `Ignored` (the workbook with no
  SSA number column and the damaged workbook of P99); the list above is kept as
  it was written.
- [2026-12-24] (P204, owner: a good import looked like a failure) A sheet that is
  not of SSA is read only until that is known. Once its header is not recognized
  and it has a filled row below the header, the reader leaves the rest of that
  sheet (`XlsxWorkbookReader::readSheetChunks`, `skipRestOfSheet`, asked after
  each chunk) and goes on to the next sheet. The decision for the file does not
  change (ignored, rejected, required columns missing): the other sheets are
  still read. What changes: `skippedRows` of that file counts only the rows that
  were read, and a defect in the rest of that sheet (rows out of order, more than
  `kMaxXmlTokens` elements) no longer ends the file as `Failed`. The package
  still decompresses the sheet to its end; only the XML parse stops. Tests: "P204
  xlsx reader leaves the rest of a sheet its consumer does not want" and "P204 a
  workbook that is not of SSA is ignored without the rest of its sheet".
  Changed the same day (review of pull request 25): the reader asks as the row
  after the chunk starts, before it reads that row. Before, that row was read
  and checked first, so a defect in that very row still ended the file as
  `Failed`. One case still reads a row first: a gap in the row numbers that
  fills the chunk with empty rows is known only from the row after the gap.
  Test: "P204 xlsx reader asks its consumer before it reads the row after a
  full chunk".
- [2026-12-24] (P204) `ImportSummary::openAfterTerminalExamples` names the first
  `ImportSummary::kMaxExamples` (20) open rows dated after a terminal row of the
  same SSA: the SSA, the situation and the file of the open row, the situation
  and the file of the terminal row. `openAfterTerminalRows` keeps the real total
  and the log line "Import open row newer than terminal" is unchanged; the
  terminal row still wins. Test: "P204 the import summary names the SSA and the
  files of an open row newer than a terminal one" (in one run and in two).
  Changed the same day (external review of the lines above): each example also
  has `finalSituation`, the situation the SSA ends the run with. The newest
  terminal row decides it, and that is not always the row the example names
  (STE on day 5, open on day 10, SCA on day 15: the example names the STE row
  and ends with SCA). An SSA is counted and named once per run. Before, the
  rows of the run among themselves and the stored row each added one, so an
  SSA already in the database could count twice, with two examples. The writer
  does the three comparisons (the rows of the run, the newest open row of the
  run against a stored terminal row, a stored open row against the oldest
  terminal row of the run) and logs each one that holds; the resolver no longer
  logs or counts. Tests: "P204 the import summary tells the situation the SSA
  ends with when a newer terminal row decides it" (in one run and in two) and
  "P204 an SSA with an open row newer than a terminal one is counted and named
  once when the database already has a row of it" (stored terminal, stored
  open).
  Corrected the same day (second external review): "counted and named once per
  run" and "the resolver no longer logs", above, held only in part. A selection
  of more than `kMaxImportFilesPerBatch` (64) files is written in batches
  (`importExternalFiles`), each with its own resolve, write and commit, and the
  summaries are added: the SSA counted once for each batch that warned of it,
  and its example kept the situation the first of those batches left. Now the
  port counts and names an SSA once in the whole run
  (`ProgressContext::openAfterTerminalSsas`; the list of one write is not cut at
  `kMaxExamples`, the list of the run is), and a run in batches reads `situacao`
  of the named SSAs from the database when it ends (`refreshFinalSituations`). A
  situation it cannot read stays empty and is logged (a database in use is not
  waited for), and the report line then ends without it. The resolver logs the
  pair of the rows of one run again, before the database is read: the writer
  may refuse the run at a stored row (a `campos_rank` it cannot read), and the
  pair was then left out of the log. The writer still counts and names that
  pair and does not log it a second time. Tests: "P204 an import in batches
  counts an SSA once and tells the situation the last batch leaves" and "P204 an
  open row newer than a terminal one of the same run is logged before the
  database is written".
  Corrected the same day (third external review): the set of the run was filled
  inside the batch, before the summary of the batch was safe. A batch that
  committed and then ended by an exception (`runBatch` returns a new summary for
  it) left its SSAs in the set, and no later batch counted them. Now
  `importDiscoveredFiles` only hands out the number of every SSA its write
  counted (`SsaImportWriteSummary::openAfterTerminalSsas`, through
  `ProgressContext::openAfterTerminalSsas`), and the batch loop of
  `importExternalFiles` removes the repeats when it adds the summary of the
  batch (`dropRepeatedOpenAfterTerminal`, `SsaImportData.h`); a batch whose
  summary counts none leaves the set as it was. The list of one write stops at
  `kMaxExamples` again (above, "is not cut" no longer holds): the numbers are
  enough to count, and the list of the run is still as full as it can be. The
  writer does not log a line equal to the one the log already has for the SSA:
  a stored row that is a row of the run (the same file imported again) made the
  same pair, and the line came twice (it did before P204 too). Tests: "P204 a
  pair of an open row and a terminal row is logged once" (one run, and the same
  files imported again), "P204 an import in batches counts once each SSA beyond
  the ones the report lists" (21 SSAs in two batches) and "P204 the SSAs of a
  batch enter the count of the run only with the summary of the batch". Not
  tested: a batch that throws after its commit; the port has no seam for it,
  and the third test covers the function with the summary such a batch gets.
  The fourth reading of the same day found no defect in the code and one hole
  in the tests: the test in batches cannot see the list of one write lose its
  limit, because the sum of the batches cuts the list too. Test added: "P204
  one import counts every SSA and lists the first of them" (21 SSAs in one
  write: 21 counted, 20 listed).
- `ImportSummary` reconciles discovered, accepted, rejected, pending,
  preserved, valid/invalid rows, inserts, updates, verified rows, unchanged
  rows, conflicts, consolidation, and no-survivor counts with the committed
  SQLite result. `verified` counts rows rewritten only to record a newer source
  (`arquivo_origem`, `data_arquivo_origem`, `data_criacao_arquivo`,
  `data_planilha`); `updates` counts business value changes.
- A full rescan rebuilds the table, so before publication it classifies each
  SSA of the candidate against the database it replaces (new, updated,
  verified, unchanged), as Python `_classify_candidate_against_primary`. The
  message keeps the write counts and adds `ssa_inserted`, `ssa_updated`,
  `ssa_verified` and `ssa_unchanged`.
- A failed incremental rescan publishes nothing and reports every file as not
  applied.
- Initial data setup with XLSX is all-or-nothing. It imports into a private
  area; a rejected workbook or a warning fails the setup and publishes neither
  the database nor any processed copy. The private input area lives inside
  `docs_entrada`, so the move stays on one volume. On success the processed
  copies move to `docs_entrada` before the database is published, never over
  an existing file (a taken name gets the next free one, `name__1`, as the
  import consolidation does), and a failed publication takes them back.
  Which warnings fail the setup: a repeat of an SSA that the run folded without
  losing content (the later snapshot wins) and a new SAM sector are notices
  (`informationalWarningOnly`) and do not fail it; a repeat whose differing content
  was dropped (`discardedRepeatRows`: same precedence, different content), an
  invalid row, an open row after a terminal one, an ignored workbook and a failed
  copy still do. Previous wording, kept: "a rejected workbook or a warning fails
  the setup" (any repeat of an SSA counted as a warning, so two weekly exports of
  the same SSA failed the setup; fixed 2026-11-07, test "initial data setup
  accepts a later snapshot of an SSA an earlier workbook holds").
- The setup destination `data/ssas.db`: a regular file of 0 bytes (what a failed first
  write leaves, because SQLite creates the file on open) counts as no database; the
  app opens the setup and the setup removes it and goes on. A file with any content
  is never touched and the setup answers "O banco de destino ja existe".
  Updated 2026-11-08 (P96 item 3, owner option A; the sentence above is kept as the
  record and still holds for a SQLite file): a file with content that does not start
  with the 16-byte SQLite header is not a database either. The app opens the setup;
  the setup builds the new database and, just before publishing it, renames that file
  to `ssas.db.corrompido-<yyyyMMdd-HHmmss>` without overwriting anything. Its bytes
  are kept, the diagnostic (log) names the kept file, and a setup that fails or is
  canceled before that point leaves it where it was. A SQLite file that is damaged
  inside (valid header) is not detected here and is still refused. Test: "P96
  DataSetupPort keeps a destination that is not SQLite under another name".
- The setup removes its private folders on every exit. Another process (an antivirus, an
  indexer) can hold a file of the private area open for a moment on Windows ("being used by
  another process"), so the removal retries up to 10 times, 100 ms apart, and only after a
  failure. A folder that still stays is reported in the diagnostic ("cannot remove private
  data setup directory") and the next setup clears it; it is never silent.
- Consolidation of an identical workbook (user decision U1): when the archive
  name in `processadas/` (or `nosurvivor/`) already holds a file with the same
  size and SHA-256, the source is removed from `docs_entrada` instead of
  archived as `name__N`, and the removal is logged (`Arquivo identico ja
  arquivado; origem removida: <source> == <archived>`). It is never journaled;
  an archived copy changed after planning keeps the source. A different file
  still takes `name__N`.
- Only committed `Applied`, `NoChanges`, and validated `NoValidRows` entries can
  enter the consolidation journal.
- A journal row that no run can finish leaves the journal with a warning in the
  log, and the import goes on (owner decision 2026-11-11): the source and the
  destination are both gone or both present, the source changed, or the
  archived file is no longer the one that was moved. No file is moved or
  removed; a source still in `docs_entrada` is read again by the next run. A
  folder or a file that cannot be read now is a failure of this run, and the
  row stays.
- A `docs_entrada` file whose identity, size or modification time changed
  between discovery and the consolidation plan (a sync client or a fixed-name
  export replacing it) fails the run: nothing is published and the file stays
  in `docs_entrada` for the next rescan.

## Cancellation, Scale, And Recovery

- Workbook XML is consumed incrementally in bounded chunks. The default is
  1,000 rows and a rescan CLI request may select 1 through 1,000 rows with
  `--import-chunk-rows`. Parser, mapper, copy, lock, SQLite, and consolidation
  observe cancellation between bounded units of work.
- A rescan CLI request may select a SQLite busy wait from 0 through 3,000 ms in
  5 ms steps with `--sqlite-busy-wait-ms`; the default is 3,000 ms. Both import
  controls are validated before staging or acquiring the import lock and are
  propagated through full, incremental, external, and recovery paths.
- Cancellation before commit rolls back. Cancellation after commit preserves
  success and reports an optional-stage warning.
- A cross-process lock serializes discovery and import decisions.
- The SQLite journal is committed with the primary mutation. Post-commit moves
  are idempotent and resume after restart without overwriting destinations.
- The 250,000-row regression fixture permits at most 256 MiB additional RSS.

## Related Explicit Workflows

- SAM refresh stages every sector artifact before opening the atomic SQLite
  write session. Each workbook schema and its manifest and physical row counts
  are validated inside the single transaction, and commit occurs only after
  every sector passes. A result at the configured 200-row limit is rejected as
  potentially truncated. The feature remains disabled by default.
- Derivadas import is separate from orphan cleanup. CSV, TXT, TSV, XLSX, and
  XLSM are supported directly. Legacy XLS is accepted only by explicit user
  selection after a visible LibreOffice availability preflight; it never
  participates in SSA discovery or rescan.
- Derivadas edges reject self-loops and conflicting parents, skip edges whose
  child SSA is absent from the database, deduplicate repeated edges, and
  preserve existing parents absent from a partial batch.
- Correction (2026-11-26, P117): an edge whose child SSA is absent is not skipped
  either: it stays in the matrix and counts in `orphan_child_count`
  (`src/domain/DerivationGraph.cpp:393-400`).
- Correction (2026-11-09): "conflicting parents" above is not what the code
  does. As in Python, a child with two parents keeps both edges and the run
  counts it in `multiparent_count` (test "derivadas import keeps every parent of
  a child as Python"). Self-loops are still skipped (test "derivadas import
  skips invalid rows and self loops as Python").
- Correction (2026-12-17, owner, P189 d; differs from Python on purpose): the
  edges of relation reports (source `sheet_derivadas`, from "Importar
  derivadas" and from the "SSAs Derivadas e Relacionadas" sheets a rescan reads)
  only add up. A report can be partial ("relatorios parciais de relacoes ... nao
  incluem varios tipos de relacao"), so an edge it lacks is no longer
  deactivated; before, every load deactivated the sheet edges it did not bring,
  and the next "Atualizar dados" dropped the edges of an "Importar derivadas"
  from a file outside docs_entrada. Only the `db_field` source (derivada_de of
  every SSA row, a complete source) still deactivates what it no longer has.
  Replacing the relation report edges becomes a separate, explicit action
  (P191, not built yet). Tests: "derivadas import keeps sheet edges absent from
  a later import", "derivadas imported from a file outside docs_entrada survive
  the next incremental rescan", "relations of the SSA reports and of the
  relation report stay together after a rescan".
- Addition (2026-12-18, owner 2026-12-17, P191): the separate action exists in
  the port. `ImportDerivationsRequest::mode` is `Add` (the import above, only
  adds), `PreviewReplace` (reads the files and the database, writes nothing,
  and returns in `WorkflowResult::derivationsReplacement` the active relations
  that stay, the new ones and the (parent, child) relations that would leave:
  a `sheet_derivadas` edge the files lack that the `derivada_de` field of the
  SSAs does not keep) or `Replace` (the sync also manages `sheet_derivadas`, so
  those edges go inactive). No documented rule tells a complete relation report
  from a partial one, so replacing is the user's explicit choice after the
  preview. Tests: "derivadas replacement previews what would leave and replaces
  only the sheet edges". Known limit: "Reimportar tudo" reads every relation
  report kept in docs_entrada and adds them up, so it brings back the edges a
  replacement removed. Fixed the same day: only a SAM relation report can
  replace, and the replacement moves the other reports of docs_entrada and
  processadas to `docs_entrada/derivadas/substituidos`, which no rescan reads.
  The preview also counts the relations that would leave by relation type
  (`relation_raw_label`; an edge stored without type shows as "Sem tipo").
- Addition (2026-12-18, owner 2026-12-17 "estamos perdendo rastreabilidade",
  P191 (1)): after a successful import of derivadas each chosen file not yet in
  docs_entrada is kept there: a relation report under its SAM name ("SSAs
  Derivadas e Relacionadas*.xlsx") in docs_entrada itself, so the rescans read
  it again like the reports already there; any other name in
  `docs_entrada/derivadas`, which the SSA rescan never lists. The same name and
  bytes are not copied again; another file of the same name gets `_2`, `_3`. A
  failed copy is a warning of the import, which stays. Test: "derivadas import
  keeps each chosen file in docs_entrada".
