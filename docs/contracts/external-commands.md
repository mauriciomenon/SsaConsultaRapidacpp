# External Commands Contract

## Purpose

External commands are desktop integration operations outside the query and presentation model. They
are exposed through `IExternalCommandPort` so QML and view models never call OS APIs directly.
Import, export, SQLite maintenance, and derivadas synchronization require their own ports.

## Result Model

Every command returns one explicit status:

- `Succeeded`: the command was accepted and completed or was started asynchronously.
- `NotImplemented`: the command is part of the functional roadmap but has no C++ adapter yet.
- `Rejected`: the command request is invalid, incomplete, or unsafe.
- `Failed`: the command was valid but execution failed.

No command may silently ignore unsupported behavior. `NotImplemented` is valid during migration, but
the UI and CLI must be able to show it.

2026-12-24 (code review, items 33 and 34 of the third batch):

- The result carries two texts. `message` is for the screen, in Portuguese, empty on success.
  `diagnostic` is the technical reason, in English, and goes only to the log
  (`CommandViewModel::applyResult`). The English texts quoted below ("path is not a document type the
  program opens", "a macOS application bundle is never opened") are diagnostics since then.
- A command has two steps. `IExternalCommandPort::prepare` checks the request and may wait for the
  disk or the network, so the desktop calls it on a worker. The function it returns opens the address
  and runs on the GUI thread (`QDesktopServices`); on another thread it answers `Failed` (wrong: it
  is `Rejected`, see the correction below) and opens nothing. The function reads the port: who
  calls it keeps the port alive.
  Correction 2026-12-24 (review of pull request 25): on another thread the answer is `Rejected`, not
  `Failed` as written above. The code kept the status it had before the two steps (the diagnostic is
  "external commands must run on the GUI thread"), and the test
  `a_command_of_the_real_port_opens_nothing_outside_the_gui_thread` holds it.

## Command Kinds

- `OpenSamHome`: open the SAM home URL.
- `OpenSsa`: open one SSA in SAM; requires `ssa_number`.
- `OpenPath`: open a local file or directory; requires `path` and an allowed root.
  2026-11-30 (owner, 0.9.105): never a program, script, installer or launcher (rule in
  `domain/RunnableFile.h`, any case, trailing dots and spaces ignored, a name with `:` refused):
  `Rejected`. The allowed roots are the project root, the installation guide folder and the
  downloads folder (where the SAM tabs save); the SAM downloads list opens files and folders
  through it (`CommandViewModel.openPath`).
  2026-11-30 (owner decision a, after the external audit): replaced by a list of the types that
  open, in `platform` (`isOpenableFile` in `platform/OpenPathPolicy.h`; `domain/RunnableFile.h`
  was removed): pdf, xls, xlsx, docx, pptx, csv, txt, png, jpg, jpeg, gif, bmp, tif, tiff, htm,
  html, mhtml, xml, json and zip, any case, trailing dots and spaces ignored, a name with `:`
  refused on Windows; on Linux and macOS a file with an execute permission is refused whatever
  its name. A folder always opens. Anything else: `Rejected`, "path is not a document type the
  program opens".
  Correction 2026-12-03 (review of pull request 13): "A folder always opens" has one exception.
  On macOS an application bundle folder (`x.app` and the like) is `Rejected`, "a macOS
  application bundle is never opened" (audit 2026-12-01, E1). Also since 2026-12-03 the path
  opened is the resolved path the policy checked (`OpenPathPolicy::validate` hands it back); the
  request is not resolved a second time.
- `OpenInputFolder`: open the configured input files folder.
- `OpenProcessedFolder`: open the configured processed-files folder.
- `OpenRedundantFolder`: open the configured redundant-files folder.
- `OpenInstallationGuide`: open the configured installation documentation.
- `OpenWebPage` (P126): hand a page of the SAM tabs to the system browser; requires `url`, an
  `http` or `https` address with a host and no user name, otherwise `Rejected`.

## Specialized Port Families

- `IImportWorkflowPort`: external XLSX import, incremental rescan, full rescan,
  and input consolidation are implemented. SSA discovery never invokes the
  isolated legacy XLS converter. See `ssa-import.md`.
- `IExportPort`: export the full filtered result set to supported output formats, starting at page
  1 of the filtered query. CSV export exists for CLI and GUI through `CsvExportPort`.
- `IDatabaseMaintenancePort`: reset, clean data, vacuum/analyze, and backup.
  SQLite reset, SQLite cleanup, and vacuum/analyze exist for CLI. Backup remains
  a future adapter.
  Since 2026-11-11 (owner decision, supersedes P105) `--reset-db` is total: it empties every
  `ssa_*` table of the main database (SSAs, event history, source values, situation
  observations, derivadas, derived counts, consolidation journal, `ssa_import_link`) and drops
  the analytics sidecar tables; the import database restarts on the next import because its
  generation no longer matches. `--reset-db --keep-history` keeps the previous reset (only
  `ssa_table` and analytics). `--keep-history` without `--reset-db` is rejected. Known limit:
  both resets drop the analytics warning window with the analytics tables.
  2026-12-24 (code review, item 26 of the third batch): that limit is gone. Both resets keep a valid
  warning window (0 to 365 days), as a schema change of the sidecar already did
  (`SqliteActivityAnalyticsProjection::resetSidecarSql`).
  Since 2026-11-24 (P103 step 3) the source values live in `ssas.import.db`; the total reset also
  empties `import_db.source_values`, `source_headers` and `source_files` when that file exists
  (it is never created by the reset). `--keep-history` keeps them. The fingerprint registry
  (`import_files`, `import_row_*`, `import_meta`) is not touched: it restarts by generation.
- `IDatabaseValidator` and `IApplicationLauncher`: validate another database in
  read-only mode and start a replacement application instance with `--db`.
  They are separate from database maintenance because the current connection
  is never switched in place.
- `IDerivadasPort`: orphan-reference cleanup exists. Graph/tree reads use the
  repository/query path. Explicit derivadas source import remains a separate
  pending workflow.
- 2026-11-11 (owner decision A1): `cleanOrphanDerivations` keeps its name but is
  read-only. It counts rows whose `derivada_de` names an SSA outside the database,
  returns `NoChanges`, and never rewrites the SAM column.
- `ISamRefreshPort`: fetches a bounded all-sector REST batch through the local
  `scrap_report` project and discards temporary artifacts. Runtime import stays
  disabled by default until the SAM schema adapter and truncation proof pass
  end to end. Each sector is currently limited to 200 records.

## Layer Rules

- `presentation` can build a command request, but cannot execute OS, SQLite maintenance, import, or
  export logic directly.
- `platform` handles desktop integration such as opening URLs and paths.
- Import, export, DB maintenance, and derivadas adapters must live outside `presentation` and
  be reached through their specialized ports.
- SAM process execution belongs to `platform`; batch acceptance and import
  orchestration belong to `application`; timer and visible settings belong to
  `presentation`.
- QML can only call view model methods. It cannot build command paths, SQL, import rules, or
  derivadas rules.
- Help and About are local presentation surfaces and must not execute network,
  subprocess, database, or Git operations.

## Supervised Process Contract

- Every external process is started through `SupervisedProcess`; direct
  `QProcess` lifecycle ownership is not allowed in presentation or QML.
- Unix and macOS create a dedicated process session and terminate the complete
  process group. Windows assigns the process at creation to a Job Object with
  `KILL_ON_JOB_CLOSE`.
- A start intent is registered before `QProcess::start`; the concrete tree is
  registered on `QProcess::started`, before a fast leader can escape tracking.
  A force request prevents new starts, reports `Pending` until every start and
  tree drains, and never blocks the GUI thread.
- Normal cancellation uses short polling, graceful termination, forced kill,
  and confirmation before publishing `Canceled`.
- Force shutdown reports `Drained` only with zero starts pending and zero active
  trees. Failed termination remains fail-closed and exits with failure after
  the bounded desktop barrier; cleanup failure cannot be reported as safe.
- A cancel or timeout whose tree does not stop returns `FailedToStop` and keeps
  the tree registered. New starts are then refused as `Canceled`, with a
  diagnostic, until a forced stop verifies that every kept tree drained.
- Staged files are copied in blocks to a temporary destination. Publication is
  one rename after complete success; cancel or failure removes the temporary.
