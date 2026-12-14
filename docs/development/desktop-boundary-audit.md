# Desktop Qt exception boundary audit

Scope: `app/desktop`, reviewed on 2026-11-02 against `38ba8a3` plus the current
working tree. Presentation and platform/worker audits are separate. A "No"
below means no reachable data-dependent C++ throw was found; it does not promise
recovery from process memory exhaustion, OS synchronization failure or undefined
behavior. Qt file APIs normally report failure through their result, not exceptions.

| Entry point (file:line) | Could throw | Fix / existing protection |
| --- | --- | --- |
| `app/desktop/ChartImageExport.cpp:60` `create` singleton factory | Allocation only | Creates QObject; no domain, catalog or filesystem throwing API. |
| `app/desktop/ChartImageExport.cpp:66` `grabItemToFile` | No data-dependent C++ throw found | Validates item/path and image; Qt image/file errors return false to QML. QSaveFile preserves prior file. |
| `app/desktop/ChartImageExport.cpp:78` `grabItemToSvgFile` | No data-dependent C++ throw found | Validates item/path and image; QBuffer/QSaveFile errors return false to QML. |
| `app/desktop/ChartImageExport.cpp:27,28` image-ready/timer callbacks | No | Qt event-loop quit only. |
| 2026-12-04 (owner, no file work on the GUI thread): `app/desktop/ChartImageExport.cpp` `writePng` / `writeSvg` replace `grabItemToFile` / `grabItemToSvgFile` and their event loop (rows above kept as history) | Codec/allocation exceptions on the worker | QML grabs; the encode and the QSaveFile write run in `presentation::writeFileInBackground` (`src/presentation/TextFileWriter.h`), which catches on the worker, logs and answers false, so `QFutureWatcher::result` never rethrows on the GUI thread. The QML callback is dropped when the grabbed item is gone. |
| 2026-12-04 later the same day: the row above now runs through `presentation::runInBackground` (`src/presentation/BackgroundTask.h`); `writeFileInBackground` was removed | Same | `runInBackground` catches every type on the worker, logs it with its context and answers false; it uses a void watcher and a mutex-guarded result, so nothing reads a typed future on the GUI thread. The QML callback runs through `QJSValue::call`, which returns a script error instead of throwing it: that error is now logged ("Chart image export callback failed:", exception sweep F4). |
| 2026-12-13 (rules review): the SVG text of `writeSvg` is written by `infra::exporting::AtomicTextFileWriter` (`src/infra/export/AtomicTextFileWriter.h`); `src/presentation/TextFileWriter.h` was moved there, because the view models wrote files themselves (rows above kept as history) | Same | Same `runInBackground` boundary; the writer keeps the QSaveFile write that never leaves a partial file. The view models get it through `ports::ITextFileWriter`; without one they log and answer false. |
| `app/desktop/DesktopApplicationRuntime.cpp:64,68` replacement signal callbacks | No | Queued QCoreApplication::quit only. |
| `app/desktop/DesktopApplicationRuntime.cpp:71,87,104` forced shutdown signal/timer | Platform process stop result, no throwing operation in caller | requestForceStopAll uses result enum; explicit critical log/failure exit if force-stop cannot drain. The platform audit covers internals. |
| `app/desktop/DesktopApplicationRuntime.cpp:74` system-theme callback | No data-dependent C++ throw found | Qt theme lookup and UI setter, no catalog lookup or filesystem call. |
| `app/desktop/DesktopApplicationRuntime.cpp:115,125` object-created/frame callbacks | Allocation only when startup tracing enabled | Startup trace formats strings; other work is QObject casts/connections. |
| `app/desktop/DesktopApplicationRuntime.cpp:82` destructor | Synchronization only | Detaches live log model before worker shutdown. No throwing filesystem work. |
| `app/desktop/DesktopLogSink.cpp:190` Qt message handler / previous handler call | Yes, arbitrary installed previous handler | Catches standard and unknown exceptions, writes stderr and existing model/file warning without recursive qWarning. Tests inject both exception types. |
| `app/desktop/DesktopLogSink.cpp:67` rotating log append within handler | Yes, filesystem/ofstream runtime errors | Existing standard catch reports to visible log model; now also writes stderr and catches unknown errors. Test creates a directory at the logfile path. |
| `app/desktop/DesktopLogSink.cpp:140` queued model append callback | Allocation only | RecentLogModel owns bounded vector/Qt string formatting; presentation audit covers indexed access. |
| `app/desktop/DesktopLogSink.cpp:176` destructor / Reservation destructor | Synchronization only | Drains in-flight handlers; no I/O or domain work. |
| `app/desktop/DesktopSmokeCapture.cpp:121,151,180` metrics/details-ready callbacks | No data-dependent C++ throw found | Qt map value/JSON calls, pointer guards and capture status. QVariantMap::value is not std::optional::value. |
| `app/desktop/DesktopSmokeCapture.cpp:139,169,208,229,232,292,307,310` timers, object-created, failure callbacks | No data-dependent C++ throw found | Completion uses atomic once guard plus QCoreApplication quit/exit; pointer guards and Qt filesystem errors return status 2. |
| `app/desktop/DesktopSmokeCapture.cpp:248,252,256,260,264,268,272,276,280` controller methods including all invokables | No intrinsic throwing call | Signal forwarding only; connected Qt-owned callbacks listed above. |
| `app/desktop/DesktopSmokeScreenshotCapture.cpp:36` watcher finished callback | Yes, QFutureWatcher::result rethrows worker error | Catches standard/unknown, qWarning with path and returns capture status 2. Test-only injection feeds both standard and unknown worker exceptions, checks warning/path and survival, then saves successfully after resetting the hook. |
| `app/desktop/DesktopSmokeScreenshotCapture.cpp:54` QtConcurrent image saver | Qt codec/allocation exceptions | QtConcurrent stores exception in future; finished GUI boundary catches it. Ordinary writer failure returns false. Failure injection is compiled only into the dedicated test target. |
| `app/desktop/DesktopSmokeScreenshotCapture.cpp:86,129,141,155` grab-ready/frame/timer callbacks | No data-dependent C++ throw found | Pointer/once guards and capture status. No domain/catalog/filesystem throwing calls. |
| `app/desktop/DesktopSmokeObjectNames.h:21,22,23` property getters | Allocation only | Constant QString getters. |
| `app/desktop/main.cpp:97,117` creation-failed/smoke-exit callbacks | No | QCoreApplication exit/quit only. |
| 2026-12-04 line check: the callbacks of the row above are now at `app/desktop/main.cpp:141-146` and `:164` | No | Same. |
| 2026-12-04 `app/desktop/DesktopMainViewModelFactory.cpp` `createAnalyticsService` | Allocation only | The sidecar initializer no longer runs here (and the try/catch around it is gone): the service gets it as a preparation port and `ActivityAnalyticsViewModel` runs it on a worker. Created only when the database exists. The frozen-search port constructor no longer touches the disk. |
| `app/desktop/main.cpp:64-70` aboutToQuit watchdog (detached `std::thread`) | Thread creation only (resource exhaustion) | The thread body sleeps, writes to stderr and calls `std::_Exit(3)`; nothing in it throws. |
| `app/desktop/main.cpp:133-138` runtime construction | Yes, startup filesystem/catalog errors | Standard exceptions were already reported as a startup error; 2026-12-04 (exception sweep) also catches every other type, as `:147-156` does. |

There are no desktop QAbstractItemModel implementations, image-provider
implementations or additional Qt slots. Startup construction/factory filesystem
errors propagate to `main`'s startup exception handler and are logged as startup
failure; they are not GUI event callbacks.

Validation added in `DesktopLogSinkTest`: `failingPreviousHandlerIsReported`
(standard/unknown rows), `rotatingLogFailureIsVisible`; and in
`DesktopSmokeScreenshotCaptureTest`: `failedWriterReportsErrorAndRecovers`
(standard/unknown worker exceptions followed by a successful screenshot).
Build and runtime test
results must be recorded by the integrating parent run; this document alone is
source inspection evidence.
