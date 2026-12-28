# Qt resilience and workflow progress delivery

Status: ENTREGUE (b27e355).

Date: 2026-11-02. Request: Parts A and B on rev, baseline HEAD 38ba8a3.

## State

(Historical, written against 38ba8a3 with the work still in the working tree; it was committed afterwards in `b27e355` on 2026-11-02.) Original sentence, kept: "Implemented in the working tree only. HEAD remains 38ba8a3." No commit, push, branch,
worktree or PR was created. Existing local .clawness.md and .clawness/ were preserved.
No external CI or remote service proof is claimed.

## Requirements

| Request | Status | Evidence |
| --- | --- | --- |
| A1: Qt GUI boundary inventory | Implemented | [Presentation and workers](qt-boundary-audit.md), [desktop callbacks](desktop-boundary-audit.md); entry point/file/line, throw source and protection tables. |
| A2: Contain reachable service/data exceptions | Implemented and tested | Export factories/catalogs, terminal enums, preferences snapshots, launchers, analytics date selections, clocks, filter summaries and page catalog preparation have safe error paths. Existing current-operation UI error states are retained; worker failures log once even when their result is discarded. |
| A3: Worker/destructor audit | Implemented and tested | SQLite worker and process started callback contain exceptions; process HANDLE ownership is established before registry allocation. Normal operation_canceled remains cancellation; actual errors still log during shutdown. |
| A4: Failure regressions and real desktop smoke | Implemented and tested | New ssa_qml_details_legacy_tests creates an SQLite fixture with valores_originais and unknown_legacy_column, opens --open-details-window, writes details-legacy.png and requires exit 0. New ssa_qml_screenshot_boundary_tests injects standard/unknown worker exceptions and proves logging, survival and successful retry. Existing QtTest/Catch2 suites contain the other regressions. |
| B1: Independent nonmodal progress window | Implemented and tested | ApplicationWindow, Qt.NonModal, native title/system/close flags. WorkflowCommandRunner still uses QtConcurrent; existing busy/cancel semantics are retained. |
| B2: Close and reach report | Implemented and tested | Close hides without cancellation. Background progress/report remains live; Importacao menu reopens it. Explicit cancel remains separate. |
| B3: Larger, resizable and monitor safe | Implemented and tested | Preferred 1120x700; actual QScreen::availableGeometry adjusted by native frame margins. One QML function resolves all bounds, preserves valid user size/position and clamps when workarea changes. Test injects top/left reserved areas and a smaller replacement workarea. |
| B4: Readable report | Implemented and tested | Six dynamically padded columns retain status, source, result, size, duration and modified time; monospace, no wrapping, horizontal scrolling. Report/export controls stay in the existing header corner. Basic themed progress bar avoids a native offscreen paint regression. |
| B5: Before/after evidence | Implemented and inspected | Four exact requested viewport captures, plus default-size captures, saved in the requested directory. Two independent final visual reviewers returned PASS. |

## Local validation

- Requested inc-build.ps1, process-local ExecutionPolicy Bypass because the host blocks unsigned scripts.
- Integrated selection: **25/25 CTests passed, 52.17 s**. This included the presentation,
  presentation filter, workflow runner, desktop log, preferences, database switch, setup,
  analytics view model, current week, SAM refresh, screenshot boundary and progress QML
  suites; seven search-index integration cases; advanced popup, popup/layout, legacy
  details and details timeout smoke tests.
- After the final screen-geometry and cancellation-log fixes: **7/7 affected CTests
  passed, 10.15 s**. Named selection: ssa_qt_workflow_runner_tests,
  ssa_qml_workflow_progress_dialog_tests, ssa_qml_details_legacy_tests,
  ssa_qml_screenshot_boundary_tests, search-index failure/retry, canceled rebuild and
  shutdown/fallback contracts.
- all_qmllint: passed after the final build.
- clang-format --dry-run --Werror: passed; changed C++ files formatted with clang-format -i.
- qmlformat 6.11.2 --newline unix comparison: all three changed QML files clean.
  Explicit Unix newlines avoid doubled stdout lines from the Windows formatter pipeline.
- cmake-format: clean using the already installed Python 3.13 through uv; the default
  Python 3.15 tool failed in re.Scanner before formatting.
- clang-tidy: passed over all 19 changed production .cpp files. Final log:
  build/resilience-clang-tidy-final.log. No user-code diagnostics; system-header
  warnings and existing NOLINT exclusions were reported separately.
- Native cppcheck: 44 diagnostic occurrences (2 error, 1 warning, 15 style,
  26 performance), including repeated header findings across translation units.
  The 2 errors are missingReturn false positives on std::rethrow_exception,
  which is noreturn; one pattern predates this change, the other became visible
  after simplifying the same existing exception translator. The other diagnostics
  concern existing aggregate initialization, Qt value-returning properties,
  naming/shadowing and const suggestions. No new runtime defect was demonstrated.
  The configured pre-commit hook could not run its scanner because it hardcodes
  build/dev/compile_commands.json; the native run used the actual Windows database.
  Logs: build/resilience-{precommit,cppcheck-final}.log.
- Gitleaks: src/presentation, src/platform, app and tests clean.
- detect-secrets-hook: changed C++/QML files and both new tests clean.
- Semgrep: inconclusive. Both default and legacy engine attempts fail with
  CertOpenSystemStore returned NULL before a usable scan result.
- TruffleHog filesystem and git: inconclusive, exit 1 without usable findings.
  Neither scanner is claimed successful.

Earlier validation failures were resolved: duplicate fixture id, fixture sector
not matching the initial IEE3 filter, three obsolete warning expectations after
producer logging, missing offscreen fonts, hand-padded screenshot fixture columns
and native progress fill. Independent reviews found two medium blockers
(cancellation could suppress an index error log; workarea origin could hide
native chrome); both were fixed and re-reviewed clean.

## Screenshots

Directory:
local session scratchpad (`ext/ui_shots/`, outside Git; screenshots are never versioned).

- progress-before-1580x940.png
- progress-after-1580x940.png
- progress-before-1180x760.png
- progress-after-1180x760.png

Before captures load the HEAD component from a separate build artifact, without
rolling back working-tree files. After captures use the final component. Exact
viewport captures deliberately resize the real QQuickWindow; supplementary
.default.png files record the actual default geometry clamped to the offscreen
monitor (796x700 with an 800-pixel virtual screen). Native window decorations are
not rendered by the offscreen plugin.

Legacy details evidence:
build/windows/amd64/msvc/msvc2022_64/dev/details-legacy.png

Final CTest evidence:
build/windows/amd64/msvc/msvc2022_64/dev/Testing/Temporary/LastTest.log

## Changed files

- CMakeLists.txt
- app/desktop/DesktopLogSink.cpp
- app/desktop/DesktopSmokeScreenshotCapture.cpp
- app/desktop/DesktopSmokeScreenshotCapture.h
- app/desktop/qml/Main.qml
- app/desktop/qml/Theme.qml
- app/desktop/qml/components/WorkflowProgressDialog.qml
- src/infra/sqlite/SqliteSearchIndex.cpp
- src/platform/SupervisedProcess.cpp
- src/platform/SupervisedProcess.h
- src/presentation/ActivityAnalyticsViewModel.cpp
- src/presentation/ActivityAnalyticsViewModel.h
- src/presentation/AdvancedMacroFilterViewModel.cpp
- src/presentation/CommandViewModel.cpp
- src/presentation/CurrentWeekViewModel.cpp
- src/presentation/DataSetupViewModel.cpp
- src/presentation/DatabaseSwitchViewModel.cpp
- src/presentation/DetailsViewModel.cpp
- src/presentation/ExportViewModel.cpp
- src/presentation/FilterPanelDistinctValueFetcher.cpp
- src/presentation/FilterPanelViewModel.cpp
- src/presentation/MainPreferenceFlowCoordinator.cpp
- src/presentation/PageQueryCoordinator.cpp
- src/presentation/PageQueryCoordinator.h
- src/presentation/UserPreferencesCoordinator.cpp
- src/presentation/WorkflowCommandRunner.cpp
- src/presentation/WorkflowCommandViewModel.cpp
- src/presentation/WorkflowCommandViewModel.h
- tests/integration/SamRefreshWorkflowTests.cpp
- tests/integration/SqliteSearchIndexTests.cpp
- tests/smoke/ActivityAnalyticsViewModelTest.cpp
- tests/smoke/CurrentWeekViewModelTest.cpp
- tests/smoke/DataSetupViewModelTest.cpp
- tests/smoke/DatabaseSwitchViewModelTest.cpp
- tests/smoke/DesktopLogSinkTest.cpp
- tests/smoke/PreferenceLifecycleTest.cpp
- tests/smoke/PresentationFilterSmokeTest.cpp
- tests/smoke/PresentationSmokeTest.cpp
- tests/smoke/WorkflowCommandRunnerTest.cpp
- tests/smoke/WorkflowProgressDialogQmlTest.cpp
- tests/smoke/DetailsWindowSmokeTest.cpp (new)
- tests/smoke/DesktopSmokeScreenshotCaptureTest.cpp (new)
- docs/development/qt-boundary-audit.md (new)
- docs/development/desktop-boundary-audit.md (new)
- docs/development/qt-resilience-progress-report.md (new)
- docs/local/RECOVERY_BACKLOG.md (validation follow-up only)

## Remaining validation and limits

- Native title-bar dragging/close chrome and real multi-monitor transitions need an
  interactive host check. Geometry math, frame containment, background behavior,
  resizing and report reopening were tested offscreen.
- This round ran Windows amd64 only. macOS/Linux/arm64 were not rebuilt.
- Semgrep/TruffleHog and the pre-commit path mismatch remain environment/tool
  dependencies. No dependencies or scanner configuration were changed.
- The index real-error/cancellation race was fixed by exception classification;
  deterministic failure-after-stop ordering has no injection seam. Existing tests
  cover real failure/retry and cancellation separately.
- Recovery applies to reachable C++ data/service exceptions, not arbitrary native
  fail-fast, memory corruption or process-wide resource exhaustion.

## Todo

- [x] Boundary audit, minimal fixes, failure regressions and real legacy details smoke.
- [x] Progress Window behavior, exact workarea geometry and aligned report.
- [x] Focused build/CTest, formatting, static tools and independent visual review.
- [x] Preserve HEAD and local files; do not commit/push.
- [ ] External scanner repair and interactive/cross-platform checks: tracked in docs/local/RECOVERY_BACKLOG.md.

