# Program Structure: Layers and Threads

Owner request 2026-12-04: one page with the structure of the program, in Mermaid here and in
draw.io in [program-structure.drawio](program-structure.drawio) (open it in draw.io or the VS Code
draw.io extension). The layer rules are in [system-overview.md](system-overview.md) and in
`AGENTS.md`; this page shows how a request crosses them and which thread runs each part.

[correcao 2026-12-09: "Owner request 2026-12-04" acima nao tem fonte escrita; o registro e o plano
do agente ("doc da estrutura (md com Mermaid + .drawio)"); a pagina foi escolha do agente (Claude),
sem registro do pedido do dono; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:719 (D82)]

## 1. Layers

Each arrow is a call into the next layer. Nothing calls upward: results come back by return value
or by Qt signal.

```mermaid
flowchart TB
    subgraph app["app/desktop and app/cli (composition)"]
        qml["QML screens<br/>app/desktop/qml<br/>no SQL, no business rule"]
        factory["DesktopMainViewModelFactory<br/>builds ports and view models"]
        cli["CLI controller<br/>app/cli"]
    end
    subgraph presentation["src/presentation (Qt view models)"]
        vm["MainViewModel and child view models<br/>Browse, Preferences, Analytics, Tabs, ..."]
        coord["Coordinators<br/>PageQueryCoordinator, UserPreferencesCoordinator, ..."]
    end
    subgraph application["src/application (use cases, no Qt)"]
        services["SsaBrowseService, SsaWorkflowService,<br/>ActivityAnalyticsService, FilterPresetService"]
    end
    subgraph core["src/domain and src/query (no Qt)"]
        domain["domain: records, rules, stage levels, deadlines"]
        query["query: search parser, SQL compilation"]
    end
    ports["src/ports (interfaces, no Qt)"]
    subgraph adapters["Adapters"]
        infra["src/infra<br/>SQLite, import/export, JSON preferences"]
        platform["src/platform<br/>OS commands, paths, processes, logs"]
    end
    disk[("ssas.db, sidecars,<br/>preferences JSON, logs")]

    qml -->|"Q_INVOKABLE / properties"| vm
    factory --> vm
    factory --> infra
    factory --> platform
    cli --> services
    vm --> coord
    vm --> services
    coord --> ports
    services --> ports
    services --> query
    services --> domain
    vm --> domain
    infra -.->|implements| ports
    platform -.->|implements| ports
    infra --> query
    infra --> domain
    infra --> disk
    platform --> disk
```

[2026-12-18] The desktop factory and the CLI factory (`app/cli/CliServiceFactory.cpp`) build the
derivadas port with one shared function, `app/DerivadasPortFactory.cpp` (`makeDerivadasPort`),
compiled into both executables: the legacy .xls converter on the supervised process runner, and
docs_entrada for the copy of each imported file (P191 (1)).

## 2. Threads

The GUI thread only draws, reads input and moves values between view models. Files, the database
and processes run on a worker thread (Qt thread pool through `QtConcurrent::run`); the request
goes down the layers with its values copied, and the result comes back as a signal on the GUI
thread (owner rule 2026-12-04, P148 o7).

```mermaid
sequenceDiagram
    autonumber
    participant Q as QML (GUI thread)
    participant V as View model (GUI thread)
    participant W as Worker (thread pool)
    participant P as Port / infra adapter
    participant D as Disk or database

    Q->>V: user action (Q_INVOKABLE)
    V->>V: copy the request, new stop token or generation
    V->>W: QtConcurrent::run(copies, shared task state)
    W->>P: port call with the copied values
    P->>D: SQLite / file / process
    D-->>P: rows, bytes, exit code
    P-->>W: result or exception (caught on the worker)
    W-->>V: QFutureWatcher::finished (queued to the GUI thread)
    V->>V: drop a stale or canceled result
    V-->>Q: property changed signal
```

Close: `MainViewModel` cancels the jobs it can cancel, waits for the ones that write (the
preferences save, an import, a frozen search capture) and closes when they are done or after the
forced-close timer. The table in section 3 gives each job.

## 3. Background jobs

The list of every job that runs off the GUI thread: who starts it, what it takes, how it stops and
what close does with it. Next release (owner 2026-12-04): a shared base class for these jobs, with
the parameters passed through it.
[correcao 2026-12-09: sem fonte escrita do dono; o unico registro e o plano do agente de explicar
ao dono que a classe base fica para o proximo release; foi escolha do agente (Claude), nao do dono,
ate ele confirmar; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:721 (D84)]

Inventory of 2026-12-04 (branch `interface-relatorios`, read from the code; `P` is
`src/presentation`, MVM is `MainViewModel.cpp`). "Close waits" means
`MainViewModel::hasActiveOperations` (MVM 411-421) keeps the window open until the job ends.

| # | Job (run call) | Started by | Stops by | Close |
| --- | --- | --- | --- | --- |
| 1 | `ActivityAnalyticsViewModel::start` (P 1061) | dashboard, custom series, dimensions, warning window | stop source per job; a newer job of the same kind replaces it | cancels and waits |
| 2 | `AdvancedMacroFilterViewModel::buildExecutadasReport` (P 390) | macro filter report | stop source; newest report wins | cancels and waits (browse chain) |
| 3 | `DataSetupViewModel::execute` (P 177) | "Configurar dados" wizard | stop source; one at a time | cancels and waits |
| 4 | `DatabaseSwitchViewModel::openDatabase` (P 76) | "Abrir banco" | stop source; one at a time | cancels and waits |
| 5 | `DetailsViewModel::startRelationQuery` (P 250) | row selection, relations, detached details | stop source; latest id wins | cancels and waits |
| 6 | `ExportViewModel::exportFilteredList` (P 130) | export of the filtered list | stop source; one at a time | cancels and waits |
| 7 | `FilterPanelDistinctValueFetcher::startWorker` (P 118) | value lists of the filters | atomic flag and stop source; one in flight, others queued | cancels and waits |
| 8, 9 | `MainPreferenceFlowCoordinator` export/import of filters (P 382, 419) | filter files | stop source; one at a time | cancels and waits |
| 10 | `PageQueryCoordinator::start` prefetch (P 245) | after a page | atomic flag, stop source | cancels and waits |
| 11 | `PageQueryCoordinator::start` latest page (P 251, own `QThread`) | every search | same; latest id wins | cancels, waits, joined at quit |
| 12 | `SearchTabsViewModel::freeze` (P 107) | "nova aba" | stop source; one at a time | stops and waits |
| 13 | `SsaTimelineViewModel::load` (P 256) | timeline shown or SSA changed | stop source; latest wins | main one waits; per-window copies do not |
| 14 | `StageIndicatorsViewModel::refresh` (P 135) | indicator cards | stop source; latest wins | cancels and waits |
| 15 | `UserPreferencesCoordinator::startFileTaskIfReady` (P 228) | copy before restore or import of options | cannot be canceled; runs after the pending save | not waited (gap found 2026-12-04, fix in the next lot) |
| 16 | `UserPreferencesCoordinator::startSave` (P 315) | 500 ms after a change; final save at close | stop source; saves in order | final save waited |
| 17 | `WorkflowCommandRunner::start` (P 195) | import, derivadas, rescan, compact, SAM refresh | stop source; one at a time | cancels and waits |
| 18 | `SupervisedProcess::run` (`src/platform/SupervisedProcess.cpp`) | inside 17: SAM refresh, .xls conversion | stop token, job object | waited through 17; forced close ends the tree |
| 19 | `SqliteSearchIndex` rebuild (`src/infra/sqlite/SqliteSearchIndex.cpp` 216, `std::jthread`) | stale index during a search or after an import | jthread stop token | joined when its owner is destroyed |
| 20 | shutdown watchdog (`app/desktop/main.cpp` 75) | quit | none | ends the process 20 s after quit |
| 21 | smoke screenshot save (`app/desktop/DesktopSmokeScreenshotCapture.cpp` 58) | `--screenshot` runs only | none | exits from its own handler |
| 22 | `QProcess::startDetached` (`src/platform/DesktopApplicationLauncher.cpp` 23) | database switch, setup | separate process | outlives this one |

Found with the inventory, to handle next: close does not wait for the jobs of a frozen search tab
(only the live browse is checked) nor for job 15; `SearchTabsViewModel::clear` waits for a capture
on the GUI thread when the database is replaced.

Lot 3 (2026-12-04, owner P148 o7), added to the table above:

| # | Job (run call) | Started by | Stops by | Close |
| --- | --- | --- | --- | --- |
| 23 | `runInBackground` (`src/presentation/BackgroundTask.h`): chart PNG/SVG and CSV exports, derivadas graph and transitions PNG, import report, LibreOffice check, new instance launch, SAM saved-file line (one-thread pool, in order), closed-tab snapshot file release | the action itself | cannot be canceled; the answer is dropped when its owner is gone | exit waits (`backgroundTasksRunning`); launches also hold `running`, SAM lines `activeTransfers` |
| 24 | `ActivityAnalyticsViewModel::prepare` (through 23) | program start, when a database exists | not stopped | exit waits; the analytics menu waits for `ready` |
| 25 | first `SqliteFrozenSearchPort::capture` makes the work folder and removes the folders of crashed instances | inside job 12 | as 12 | as 12 |

The gaps of the paragraph above are closed: the exit waits for job 15 and for the tab releases,
and a database switch calls `closeAll`, which no longer waits for a capture (the exit drain does).
Timelines of detached details windows (job 13 copies) are read-only and are not waited.

## 3a. How the GUI-thread sweep is done (owner 2026-12-04)

The first sweep (13 points) started from the C++ callers and missed two files written by QML
itself (`saveToFile` inside a `grabToImage` callback in `DerivadasGraph.qml` and
`SsaTransitionsDiagram.qml`). The sweep now runs two ways that cross-check:

1. Bottom-up: list every I/O primitive in C++ and QML, then follow each one up to a worker lambda
   or a GUI entry point (Q_INVOKABLE, slot, constructor, destructor, timer, QML function, main).
   C++: `QFile`, `QSaveFile`, `QFileInfo`, `QDir`, `QTemporaryDir/File`, `QLockFile`, `QSettings`,
   `QImage`/`QPixmap` save or load, `std::filesystem`, `fstream`, `fopen`, `sqlite3_open`,
   `SqliteConnection`, `QProcess`, `findExecutable`, `QDesktopServices`. QML: `saveToFile`,
   `grabToImage`, `openUrlExternally`, `XMLHttpRequest`, `LocalStorage`, `Settings`, local `Image`
   sources.
2. Top-down at the layer boundary: every call from `src/presentation` and `app/desktop` into a
   port, service or store, marked worker or GUI; each GUI one is followed down to its I/O.

Also counted: destructors doing I/O when the last `shared_ptr` drops on the GUI thread, nested
event loops, and blocking waits (`waitForFinished`) on the GUI thread.

## 4. Work kept on the GUI thread, with the reason

Owner decision 2026-12-04, from the GUI-thread audit of 2026-12-04. Each place also carries the
reason in a code comment.

| Work | Where | Why it stays |
| --- | --- | --- |
| Reading the options file once at startup | `MainViewModel.cpp`, `applyStoredPreferences(preferences_.loadInitial())` | Runs before the first frame, so the window opens with its theme, fonts and layout; from a worker it would open with the defaults and then change. |
| Checking that the database exists and starts with the SQLite header | `DesktopMainViewModelFactory.cpp` (`hasDatabase`), `StartupOptions.cpp` | One metadata query and a 16-byte read before any window exists; they decide which window opens (setup or main). The operational database is on a local disk. |
| Opening a file, folder or page in the system | `LocalOpenCommandHandler.cpp`, `SamCommandHandler.cpp` (`QDesktopServices::openUrl`) | Qt requires `QDesktopServices::openUrl` on the GUI thread; it hands the path to the system and returns. |
| Writing the log | `RotatingLogWriter` | Each line is on disk when the call returns, so the last lines before a crash are kept; a queue to a worker would lose them. |
| Whether a finished SAM download opens here (2026-12-04) | `SamSite::canOpenFile` from `SamArea.qml` `withOpenable` | Part of the open-file checks kept above: the name only on Windows; one status read on Linux and macOS, once per finished download. |

Owner screen rules: all of them in docs/local/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
