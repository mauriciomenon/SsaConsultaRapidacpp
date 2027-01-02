# 3.25: CMakePresets.json uses schema version 6.
cmake_minimum_required(VERSION 3.25)

# cl prints its /showIncludes notes in the Visual Studio UI language, and ninja records header
# dependencies only for the prefix detected at configure time. A localized cl (PT-BR) on any
# build path skipped every header change (stale objects, heap corruption 2026-11-09, P45), so
# detection and every compile run in English whatever shell starts the build.
if(WIN32)
  set(ENV{VSLANG} 1033)
endif()

project(
  SSAConsultaRapidaCpp
  VERSION 0.9.123
  LANGUAGES CXX)

if(MSVC
   AND CMAKE_GENERATOR MATCHES "Ninja"
   AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
  set(CMAKE_CXX_COMPILER_LAUNCHER "${CMAKE_COMMAND}" -E env VSLANG=1033)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

if(UNIX AND NOT APPLE)
  # Allow packaged binaries to resolve bundled libraries from a sibling lib/.
  set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
  set(CMAKE_BUILD_RPATH "$ORIGIN/../lib;$ORIGIN/lib")
  set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib;$ORIGIN/lib")
endif()

option(SSA_BUILD_TESTS "Build tests" ON)
option(SSA_BUILD_ARROW_TOOL "Build the optional read-only Arrow inspector" OFF)
option(SSA_ENABLE_WINDOWS_UNC_CONTRACT
       "Enable the external Windows UNC import contract test" OFF)
# Local startup measurement with qmlprofiler (audit 2026-12-01, lot C); never on in a package.
option(SSA_QML_PROFILE "Enable the QML debugger services for qmlprofiler" OFF)

find_package(
  Qt6 6.6 REQUIRED
  COMPONENTS Concurrent
             Core
             Gui
             Qml
             Quick
             QuickControls2
             Sql)
if(SSA_BUILD_TESTS)
  find_package(Qt6 6.6 REQUIRED COMPONENTS QuickTest Test)
endif()
# P126: the SAM tabs of the main window use Qt WebEngine, on Windows MSVC, Linux and (P136) macOS.
# Builds without it keep opening the SAM in the browser only, and say so loudly, because a
# Qt kit without WebEngine installed would drop the SAM tabs unnoticed.
set(SSA_SAM_PAGE OFF)
if(MSVC OR UNIX)
  # Not QUIET: a missing WebEngine dependency (Positioning, WebChannel) must name itself.
  find_package(Qt6 6.6 OPTIONAL_COMPONENTS WebEngineQuick)
  if(TARGET Qt6::WebEngineQuick)
    set(SSA_SAM_PAGE ON)
  else()
    message(WARNING "Qt WebEngine not found in this Qt kit: the build has no SAM tabs")
  endif()
endif()
message(STATUS "SAM tabs inside the app (Qt WebEngine): ${SSA_SAM_PAGE}")
# macOS links Homebrew SQLite, which macdeployqt copies into the .app: the OS
# library (3.54.0) fails BEGIN IMMEDIATE beside read-only connections.
if(APPLE)
  if(NOT SQLite3_ROOT)
    execute_process(
      COMMAND brew --prefix sqlite
      OUTPUT_VARIABLE SQLite3_ROOT
      OUTPUT_STRIP_TRAILING_WHITESPACE
      RESULT_VARIABLE ssa_brew_sqlite_result
      ERROR_QUIET)
    if(NOT ssa_brew_sqlite_result EQUAL 0)
      message(FATAL_ERROR "Homebrew sqlite not found: run brew install sqlite "
                          "or pass -DSQLite3_ROOT=<prefix>")
    endif()
  endif()
endif()
find_package(SQLite3 REQUIRED)
if(APPLE AND NOT SQLite3_LIBRARY MATCHES "^${SQLite3_ROOT}/")
  message(
    FATAL_ERROR
      "SQLite3_LIBRARY is ${SQLite3_LIBRARY}, outside ${SQLite3_ROOT}: "
      "reconfigure with cmake --fresh")
endif()

if(TARGET SQLite3::SQLite3)
  set(SSA_SQLITE_TARGET SQLite3::SQLite3)
elseif(TARGET SQLite::SQLite3)
  set(SSA_SQLITE_TARGET SQLite::SQLite3)
else()
  add_library(ssa_sqlite3 UNKNOWN IMPORTED)
  set_target_properties(
    ssa_sqlite3
    PROPERTIES IMPORTED_LOCATION "${SQLite3_LIBRARIES}"
               INTERFACE_INCLUDE_DIRECTORIES "${SQLite3_INCLUDE_DIRS}")
  set(SSA_SQLITE_TARGET ssa_sqlite3)
endif()

if(WIN32)
  get_filename_component(SSA_SQLITE_LIBRARY_DIR "${SQLite3_LIBRARY}" DIRECTORY)
  get_filename_component(SSA_SQLITE_PREFIX "${SSA_SQLITE_LIBRARY_DIR}"
                         DIRECTORY)
  set(SSA_SQLITE_RUNTIME "${SSA_SQLITE_PREFIX}/bin/sqlite3.dll")
  if(NOT EXISTS "${SSA_SQLITE_RUNTIME}")
    message(FATAL_ERROR "SQLite runtime DLL not found: ${SSA_SQLITE_RUNTIME}")
  endif()
endif()

include(cmake/Dependencies.cmake)

# libc++ 19 (the system library of FreeBSD 15.1, whatever clang compiles) hides std::jthread and
# std::stop_token behind -fexperimental-library. Added only where the plain compile fails.
block() # The settings of the two checks end here; the options are of the directory and stay.
  if(NOT MSVC)
    include(CheckCXXSourceCompiles)
    set(ssa_stop_token_source
        "#include <stop_token>
        #include <thread>
        int main() { std::jthread worker{[](std::stop_token) {}}; }")
    # Compile only: linking a thread needs -pthread there, which has nothing to do with the question.
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    check_cxx_source_compiles("${ssa_stop_token_source}" SSA_HAS_STOP_TOKEN)
    if(NOT SSA_HAS_STOP_TOKEN)
      set(CMAKE_REQUIRED_FLAGS -fexperimental-library)
      check_cxx_source_compiles("${ssa_stop_token_source}" SSA_HAS_EXPERIMENTAL_STOP_TOKEN)
      if(SSA_HAS_EXPERIMENTAL_STOP_TOKEN)
        add_compile_options(-fexperimental-library)
        add_link_options(-fexperimental-library)
      endif()
    endif()
  endif()
endblock()

# After the fetched dependencies, so only project code gets the warning level.
if(MSVC)
  add_compile_options(/W4)
  # C4702 fires inside Qt headers (qjsengine.h, qvariant.h, qmetatype.h) after inlining, also in
  # the Release qmlcache sources of the package; /external:W0 does not cover code-generation
  # warnings. Debug already dropped it (1c37006); Release now too.
  add_compile_options(/wd4702)
  # getenv is used for plain opt-in switches; the secure variant buys nothing here.
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
  # Brace initialization that leaves trailing members at their defaults is the house style.
  add_compile_options(-Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
endif()
# Debug builds (dev preset, CI) fail on any project warning; release packaging is not blocked by
# optimizer-only false positives. Opt out locally with `cmake --compile-no-warning-as-error`.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
endif()

qt_standard_project_setup(REQUIRES 6.6)
qt_policy(SET QTP0004 NEW)

find_package(Git REQUIRED)
execute_process(
  COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  OUTPUT_VARIABLE SSA_GIT_COMMIT
  OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY)
# Owner 2026-12-18: Help > About shows the abbreviated commit as git prints it, the same text
# the package file names carry (scripts/package-windows.ps1, scripts/package-debian.sh).
execute_process(
  COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  OUTPUT_VARIABLE SSA_GIT_COMMIT_SHORT
  OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY)
# A new commit writes the HEAD reflog, so the build reconfigures and the commit and build
# time in BuildInfo stay current. Only when it exists: a missing file would reconfigure always.
execute_process(
  COMMAND "${GIT_EXECUTABLE}" rev-parse --git-path logs/HEAD
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  OUTPUT_VARIABLE SSA_GIT_HEAD_LOG
  OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY)
get_filename_component(SSA_GIT_HEAD_LOG "${SSA_GIT_HEAD_LOG}" ABSOLUTE BASE_DIR
                       "${CMAKE_CURRENT_SOURCE_DIR}")
if(EXISTS "${SSA_GIT_HEAD_LOG}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SSA_GIT_HEAD_LOG}")
endif()
get_target_property(SSA_QT_PATHS_EXECUTABLE Qt6::qtpaths LOCATION)
execute_process(
  COMMAND "${SSA_QT_PATHS_EXECUTABLE}" --query QT_INSTALL_PREFIX
  OUTPUT_VARIABLE SSA_QT_KIT
  OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY)
# The user's home folder (HOME, or USERPROFILE on Windows): no binary may carry it.
set(SSA_USER_HOME "$ENV{HOME}")
if(WIN32)
  set(SSA_USER_HOME "$ENV{USERPROFILE}")
endif()
file(TO_CMAKE_PATH "${SSA_USER_HOME}" SSA_USER_HOME)
# Help > About and --version name the Qt kit as ~/... when it sits in the home folder.
set(SSA_QT_KIT_LABEL "${SSA_QT_KIT}")
if(SSA_USER_HOME)
  cmake_path(IS_PREFIX SSA_USER_HOME "${SSA_QT_KIT}" NORMALIZE SSA_QT_KIT_IN_HOME)
  if(SSA_QT_KIT_IN_HOME)
    cmake_path(RELATIVE_PATH SSA_QT_KIT_LABEL BASE_DIRECTORY "${SSA_USER_HOME}")
    set(SSA_QT_KIT_LABEL "~/${SSA_QT_KIT_LABEL}")
  endif()
endif()
string(TIMESTAMP SSA_BUILD_TIMESTAMP "%Y-%m-%dT%H:%M:%SZ" UTC)
configure_file(cmake/BuildInfoConfig.h.in generated/BuildInfoConfig.h
               @ONLY ESCAPE_QUOTES)

add_library(
  ssa_domain STATIC
  src/domain/ActivityAnalyticsTypes.cpp
  src/domain/ColumnCatalog.cpp
  src/domain/ColumnValuePriorityPolicy.cpp
  src/domain/DerivationGraph.cpp
  src/domain/SsaEventRecords.cpp
  src/domain/SsaTimeline.cpp
  src/domain/SsaImportGroup.cpp
  src/domain/SsaImportPolicy.cpp
  src/domain/SsaRelationGraph.cpp
  src/domain/SamReportCatalog.cpp
  src/domain/SsaFieldRanks.cpp
  src/domain/SsaRankedMerge.cpp
  src/domain/SsaSourceValues.cpp
  src/domain/TextFilterToken.cpp)
target_include_directories(ssa_domain PUBLIC src)

add_library(ssa_ports INTERFACE)
target_include_directories(ssa_ports INTERFACE src)
target_link_libraries(ssa_ports INTERFACE ssa_domain)

add_library(
  ssa_query STATIC
  src/query/ActivityAnalyticsSqlBuilder.cpp
  src/query/SearchParser.cpp
  src/query/AdvancedFilterSqlCompiler.cpp
  src/query/SqlPredicateBuilder.cpp
  src/query/SqlQueryBuilder.cpp
  src/query/SqlQueryText.cpp
  src/query/SsaQueryService.cpp
  src/query/TextFilterSqlCompiler.cpp)
target_include_directories(ssa_query PUBLIC src)
target_link_libraries(ssa_query PUBLIC ssa_domain ssa_ports)

add_library(ssa_core INTERFACE)
target_include_directories(ssa_core INTERFACE src)
target_link_libraries(ssa_core INTERFACE ssa_domain ssa_ports ssa_query)

add_library(
  ssa_application STATIC
  src/application/ActivityAnalyticsChartModelBuilder.cpp
  src/application/ActivityAnalyticsService.cpp
  src/application/FilterPresetService.cpp
  src/application/SsaColumnLabelCatalog.cpp
  src/application/SsaBrowseService.cpp
  src/application/SsaExecutadasReportService.cpp
  src/application/SsaWorkflowService.cpp
  src/application/UnavailableWorkflowPort.cpp)
target_include_directories(ssa_application PUBLIC src)
target_link_libraries(ssa_application PUBLIC ssa_domain ssa_ports)

add_library(ssa_platform_process STATIC src/platform/SupervisedProcess.cpp)
target_include_directories(ssa_platform_process PUBLIC src)
target_link_libraries(ssa_platform_process PUBLIC Qt6::Core)
if(SSA_BUILD_TESTS)
  target_compile_definitions(ssa_platform_process
                             PRIVATE SSA_SUPERVISED_PROCESS_TESTING=1)
endif()

# The whole access to the SAM API and the limit in front of it: only the desktop
# wiring links it, so another API replaces this module alone.
add_library(ssa_sam_api STATIC src/application/HoldTheDoor.cpp
                               src/platform/ScrapReportSamRefreshPort.cpp)
target_include_directories(ssa_sam_api PUBLIC src)
target_link_libraries(ssa_sam_api PUBLIC ssa_domain ssa_ports ssa_platform_process Qt6::Core)

add_library(
  ssa_infra STATIC
  src/infra/export/CsvExportPort.cpp
  src/infra/import/CancelableFileCopy.cpp
  src/infra/import/SourceFileCapture.cpp
  src/infra/import/DataSetupPort.cpp
  src/infra/import/DerivadasSourceReader.cpp
  src/infra/import/ImportFileConsolidator.cpp
  src/infra/import/ImportFileStager.cpp
  src/infra/import/ImportPathValidation.cpp
  src/infra/import/LegacySpreadsheetConverter.cpp
  src/infra/import/SamSpreadsheetAdapter.cpp
  src/infra/import/SpreadsheetImportWorkflowPort.cpp
  src/infra/import/SsaImportConflictResolver.cpp
  src/infra/import/SsaSpreadsheetHeaderCatalog.cpp
  src/infra/import/SsaSpreadsheetMapper.cpp
  src/infra/import/XlsxPackage.cpp
  src/infra/import/XlsxWorkbookReader.cpp
  src/infra/sqlite/SqliteActivityAnalyticsInitializer.cpp
  src/infra/sqlite/SqliteConnection.cpp
  src/infra/sqlite/SqliteActivityAnalyticsProjection.cpp
  src/infra/sqlite/SqliteSsaAnalyticsPort.cpp
  src/infra/sqlite/SqliteDatabaseBackup.cpp
  src/infra/sqlite/SqliteDatabaseValidator.cpp
  src/infra/sqlite/SqliteDerivadasPort.cpp
  src/infra/sqlite/SqliteDerivadasSync.cpp
  src/infra/sqlite/SqliteDerivationGraphReader.cpp
  src/infra/sqlite/SqliteDerivedCountSummary.cpp
  src/infra/sqlite/SqliteMaintenancePort.cpp
  src/infra/sqlite/SqliteSamActionLog.cpp
  src/infra/sqlite/SqliteRescanChangeClassifier.cpp
  src/infra/sqlite/SqliteSsaEventRecordWriter.cpp
  src/infra/sqlite/SqliteSsaTimelinePort.cpp
  src/infra/sqlite/SqliteStageIndicatorPort.cpp
  src/infra/sqlite/SqliteSsaSourceValueWriter.cpp
  src/infra/sqlite/SqliteImportRegistry.cpp
  src/infra/sqlite/SqliteSsaImportWriter.cpp
  src/infra/sqlite/SqliteSsaRepository.cpp
  src/infra/sqlite/SqliteFrozenSearchPort.cpp
  src/infra/sqlite/SqliteSearchIndex.cpp
  src/infra/preferences/JsonUserPreferencesStore.cpp
  src/infra/preferences/JsonFilterPresetStore.cpp
  src/infra/preferences/JsonLinesSamSavedFilesStore.cpp
  src/infra/preferences/FilterPreferencesJsonCodec.cpp
  src/infra/preferences/FilterPresetJsonCodec.cpp
  src/infra/preferences/UserPreferencesJsonCodec.cpp)
target_include_directories(ssa_infra PUBLIC src)
target_link_libraries(ssa_infra PUBLIC ssa_domain ssa_ports ssa_query
                                       ${SSA_SQLITE_TARGET} Qt6::Core miniz)

add_library(ssa_build_info STATIC app/BuildInfo.cpp app/HelpText.cpp)
# User help shown by Ajuda > Ajuda: plain .txt files, compiled in and read in name order.
qt_add_resources(
  ssa_build_info
  "ssa_help"
  PREFIX
  "/help"
  BASE
  resources/help
  FILES
  resources/help/01-visao-geral.txt
  resources/help/02-pastas-e-arquivos.txt
  resources/help/03-importar.txt
  resources/help/04-busca-e-filtros.txt
  resources/help/05-situacoes.txt
  resources/help/06-divisoes-e-setores.txt)
target_include_directories(ssa_build_info PUBLIC app
                           PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(ssa_build_info PRIVATE SSA_BUILD_TYPE="$<CONFIG>")
target_link_libraries(ssa_build_info PUBLIC Qt6::Core PRIVATE ssa_infra)

# Byte copies of the Python app's DDL (config/schema.sql and the
# derivadas_schema.py statements): both apps run the same DDL text.
qt_add_resources(
  ssa_infra
  "ssa_schema"
  PREFIX
  "/sql"
  BASE
  src/infra/sqlite/sql
  FILES
  src/infra/sqlite/sql/schema.sql
  src/infra/sqlite/sql/derivadas_schema.sql)

if(SSA_BUILD_ARROW_TOOL)
  find_package(Arrow CONFIG REQUIRED)
  add_executable(ssa_arrow_snapshot_inspector
                 tools/ssa_arrow_snapshot_inspector.cpp)
  target_link_libraries(ssa_arrow_snapshot_inspector
                        PRIVATE ${SSA_SQLITE_TARGET} Arrow::arrow_shared)
endif()

add_library(
  ssa_platform STATIC
  src/platform/AppPaths.cpp
  src/platform/ExclusiveFilePublisher.cpp
  src/platform/RotatingLogWriter.cpp
  src/platform/DesktopApplicationLauncher.cpp
  src/platform/DesktopExternalCommandPort.cpp
  src/platform/LocalOpenCommandHandler.cpp
  src/platform/OpenPathPolicy.cpp
  src/platform/SystemThemeResolver.cpp
  src/platform/SamCommandHandler.cpp
  src/platform/SamSite.cpp
  src/platform/SamUrlBuilder.cpp
  src/platform/SupervisedProcessRunner.cpp
  src/platform/StartupOptions.cpp
  src/platform/Utf8ConsoleOutput.cpp)
target_include_directories(ssa_platform PUBLIC src)
target_link_libraries(
  ssa_platform PUBLIC ssa_domain ssa_ports ssa_platform_process Qt6::Core
                      Qt6::Gui)

add_library(
  ssa_presentation_tables STATIC
  src/presentation/SsaColumnDisplayCatalog.cpp
  src/presentation/SsaTableColumnManager.cpp
  src/presentation/SsaTableDisplayCache.cpp
  src/presentation/SsaTablePageFormatter.cpp
  src/presentation/SsaRecordValueFormatter.cpp
  src/presentation/DetailsFieldsModel.cpp
  src/presentation/DetailsFieldOrderModel.cpp
  src/presentation/SsaTableModel.cpp)
target_include_directories(ssa_presentation_tables PUBLIC src)
target_link_libraries(
  ssa_presentation_tables
  PUBLIC ssa_domain Qt6::Core Qt6::Gui
  PRIVATE ssa_application)

add_library(
  ssa_presentation_models STATIC
  src/presentation/BrowseQueryState.cpp
  src/presentation/BrowseInputCoordinator.cpp
  src/presentation/BrowseOrchestrator.cpp
  src/presentation/BrowseSelectionCoordinator.cpp
  src/presentation/BrowseRequestCoordinator.cpp
  src/presentation/BrowsePageLifecycleCoordinator.cpp
  src/presentation/BrowseViewModel.cpp
  src/presentation/SearchTabsViewModel.cpp
  src/presentation/ActivityAnalyticsViewModel.cpp
  src/presentation/ColumnFilterViewModel.cpp
  src/presentation/ColumnSettingsModel.cpp
  src/presentation/CurrentWeekViewModel.cpp
  src/presentation/DataSetupViewModel.cpp
  src/presentation/DatabaseSwitchViewModel.cpp
  src/presentation/DesktopActionsViewModel.cpp
  src/presentation/SearchViewModel.cpp
  src/presentation/AdvancedTextFilterColumnStore.cpp
  src/presentation/AdvancedTextFilterRowModelFactory.cpp
  src/presentation/AdvancedTextFilterSnapshotSynchronizer.cpp
  src/presentation/AdvancedDerivationFilterViewModel.cpp
  src/presentation/AdvancedMacroFilterViewModel.cpp
  src/presentation/AdvancedTextFilterViewModel.cpp
  src/presentation/AdvancedWeekFilterViewModel.cpp
  src/presentation/FilterPanelAdvancedViewModel.cpp
  src/presentation/FilterPanelColumnValueOptions.cpp
  src/presentation/FilterPanelViewModel.cpp
  src/presentation/FilterPanelDistinctValueFetcher.cpp
  src/presentation/FilterPanelDistinctValuesController.cpp
  src/presentation/FilterPanelDistinctValueRequestBuilder.cpp
  src/presentation/FilterPanelSectorViewModel.cpp
  src/presentation/FilterPanelAdvancedState.cpp
  src/presentation/FilterPanelCanonicalizer.cpp
  src/presentation/FilterPreferencesNormalizer.cpp
  src/presentation/FilterPanelStateHelpers.cpp
  src/presentation/FilterPanelState.cpp
  src/presentation/DetailsViewModel.cpp
  src/presentation/SsaTimelineViewModel.cpp
  src/presentation/StageIndicatorsViewModel.cpp
  src/presentation/DerivadasGraphModel.cpp
  src/presentation/StatusViewModel.cpp
  src/presentation/CommandViewModel.cpp
  src/presentation/SamPageViewModel.cpp
  src/presentation/SamReportsViewModel.cpp
  src/presentation/MainColumnFlowCoordinator.cpp
  src/presentation/MainPreferenceFlowCoordinator.cpp
  src/presentation/MainSelectionFlowCoordinator.cpp
  src/presentation/ActionStatusCoordinator.cpp
  src/presentation/ExportViewModel.cpp
  src/presentation/UiSettingsViewModel.cpp
  src/presentation/WorkflowCommandRunner.cpp
  src/presentation/WorkflowCommandViewModel.cpp
  src/presentation/PageQueryCoordinator.cpp
  src/presentation/RecentLogModel.cpp
  src/presentation/UserPreferencesCoordinator.cpp
  src/presentation/MainViewModel.cpp)
target_include_directories(ssa_presentation_models PUBLIC src)
target_link_libraries(
  ssa_presentation_models PUBLIC ssa_application ssa_presentation_tables
                                 Qt6::Concurrent Qt6::Core Qt6::Gui)

add_library(ssa_presentation INTERFACE)
target_include_directories(ssa_presentation INTERFACE src)
target_link_libraries(ssa_presentation INTERFACE ssa_presentation_models
                                                 ssa_presentation_tables)

set(SSA_DESKTOP_PLATFORM_SOURCES)
if(WIN32)
  configure_file(app/desktop/ssa_consulta_rapida.manifest.in
                 ssa_consulta_rapida.manifest @ONLY)
  list(APPEND SSA_DESKTOP_PLATFORM_SOURCES
       "${CMAKE_CURRENT_BINARY_DIR}/ssa_consulta_rapida.manifest")
endif()

qt_add_executable(
  ssa_consulta_rapida
  ${SSA_DESKTOP_PLATFORM_SOURCES}
  app/desktop/DesktopApplicationRuntime.cpp
  app/desktop/DesktopLogSink.cpp
  app/desktop/DesktopMainViewModelFactory.cpp
  app/DerivadasPortFactory.cpp
  app/desktop/DesktopSmokeCapture.cpp
  app/desktop/DesktopSmokeCaptureFileSystem.cpp
  app/desktop/DesktopSmokeObjectNames.cpp
  app/desktop/DesktopSmokeScreenshotCapture.cpp
  app/desktop/DesktopSmokeWindowLocator.cpp
  app/desktop/DesktopSmokeWindowWaiter.cpp
  app/desktop/main.cpp)
target_include_directories(ssa_consulta_rapida PRIVATE app/desktop)

set_source_files_properties(app/desktop/qml/Theme.qml
                            PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Main.qml loads SamArea.qml by file name, so builds without Qt WebEngine leave both out.
set(SSA_SAM_PAGE_QML_FILES)
if(SSA_SAM_PAGE)
  set(SSA_SAM_PAGE_QML_FILES app/desktop/qml/components/SamArea.qml
                             app/desktop/qml/components/SamPage.qml)
endif()

qt_add_qml_module(
  ssa_consulta_rapida
  URI
  SsaConsultaRapida
  VERSION
  1.0
  QML_FILES
  app/desktop/qml/Main.qml
  app/desktop/qml/Theme.qml
  app/desktop/qml/analytics/AnalyticsChart.qml
  app/desktop/qml/analytics/AnalyticsChartCanvas.qml
  app/desktop/qml/analytics/AnalyticsChartLegend.qml
  app/desktop/qml/analytics/AnalyticsChartSnapshot.qml
  app/desktop/qml/analytics/AnalyticsChartTable.qml
  app/desktop/qml/analytics/AnalyticsChartTooltip.qml
  app/desktop/qml/analytics/AnalyticsChartCard.qml
  app/desktop/qml/analytics/AnalyticsCustomAnalysis.qml
  app/desktop/qml/analytics/AnalyticsDashboard.qml
  app/desktop/qml/analytics/AnalyticsWindow.qml
  app/desktop/qml/analytics/PercentStackedBarChart.qml
  app/desktop/qml/analytics/SimpleBarChart.qml
  app/desktop/qml/analytics/StackedBarChart.qml
  app/desktop/qml/analytics/TrendLineChart.qml
  app/desktop/qml/components/ActionButton.qml
  app/desktop/qml/components/AboutDialog.qml
  app/desktop/qml/components/AppCheckBox.qml
  app/desktop/qml/components/AppComboBox.qml
  app/desktop/qml/components/AppMenu.qml
  app/desktop/qml/components/AppScrollBar.qml
  app/desktop/qml/components/AppSpinBox.qml
  app/desktop/qml/components/AppTextField.qml
  app/desktop/qml/components/AdvancedFilterPanel.qml
  app/desktop/qml/components/AdvancedCardSelectorPopup.qml
  app/desktop/qml/components/AdvancedCardChoiceList.qml
  app/desktop/qml/components/PageSizeSpinBox.qml
  app/desktop/qml/components/SamRefreshSettings.qml
  app/desktop/qml/components/SamTabBar.qml
  app/desktop/qml/components/AdvancedMacroFilterCard.qml
  app/desktop/qml/components/AdvancedReprogrammingFilterCard.qml
  app/desktop/qml/components/AdvancedDerivationFilterCard.qml
  app/desktop/qml/components/ReprogrammingValuePopup.qml
  app/desktop/qml/components/AdvancedTextValuePopup.qml
  app/desktop/qml/components/ValueOptionsStatus.qml
  app/desktop/qml/components/AdvancedTextFilterCard.qml
  app/desktop/qml/components/AdvancedTextFilterGrid.qml
  app/desktop/qml/components/AdvancedWeekEmissionCard.qml
  app/desktop/qml/components/AdvancedWeekExecutionCard.qml
  app/desktop/qml/components/AdvancedWeekRangeCard.qml
  app/desktop/qml/components/DetailsPanel.qml
  app/desktop/qml/components/DetailsFieldMenu.qml
  app/desktop/qml/components/ExportBackgroundMenu.qml
  app/desktop/qml/components/DetailsFieldOrderList.qml
  app/desktop/qml/components/DetailsRelationNavigator.qml
  app/desktop/qml/components/SsaTimelineView.qml
  app/desktop/qml/components/SsaTransitionsDiagram.qml
  app/desktop/qml/components/DerivadasGraph.qml
  app/desktop/qml/components/ColumnFilterPanel.qml
  app/desktop/qml/components/ColumnFilterRow.qml
  app/desktop/qml/components/ColumnSelectorPopup.qml
  app/desktop/qml/components/DataSetupWizard.qml
  app/desktop/qml/components/FilterCard.qml
  app/desktop/qml/components/FilterNameBox.qml
  app/desktop/qml/components/FileWorkflowDialogs.qml
  app/desktop/qml/components/FilterTabButton.qml
  app/desktop/qml/components/FilterPanel.qml
  app/desktop/qml/components/FilterSummaryBar.qml
  app/desktop/qml/components/HelpDialog.qml
  app/desktop/qml/components/IconButton.qml
  app/desktop/qml/components/LogHistoryDialog.qml
  app/desktop/qml/components/WorkflowProgressDialog.qml
  app/desktop/qml/components/WorkflowProgressBar.qml
  app/desktop/qml/components/ColumnConfigList.qml
  app/desktop/qml/components/OrderableListRow.qml
  app/desktop/qml/components/PagerQuickFilters.qml
  app/desktop/qml/components/PreferencesDialog.qml
  app/desktop/qml/components/PreferencesAppearanceTab.qml
  app/desktop/qml/components/PreferencesDetailsTab.qml
  app/desktop/qml/components/PreferencesTableTab.qml
  app/desktop/qml/components/PopupWindowFollower.qml
  app/desktop/qml/components/PreferencesAdvancedFiltersTab.qml
  app/desktop/qml/components/PreferencesSamTab.qml
  app/desktop/qml/components/PreferencesAnalyticsTab.qml
  app/desktop/qml/components/PreferencesOtherTab.qml
  app/desktop/qml/components/WorkflowConfirmDialog.qml
  app/desktop/qml/components/RescanFullConfirmDialog.qml
  app/desktop/qml/components/CompactDatabaseConfirmDialog.qml
  app/desktop/qml/components/ReplaceDerivationsConfirmDialog.qml
  app/desktop/qml/components/SettingsLabel.qml
  app/desktop/qml/components/SlowLoadingTimer.qml
  app/desktop/qml/components/SettingsPartTitle.qml
  app/desktop/qml/components/RestoreListConfirm.qml
  app/desktop/qml/components/SamReportsPanel.qml
  app/desktop/qml/components/SavedFilterControls.qml
  app/desktop/qml/components/SamRefreshDialog.qml
  app/desktop/qml/components/SearchAndPager.qml
  app/desktop/qml/components/FrozenSearchTabBar.qml
  app/desktop/qml/components/BrowserTabBar.qml
  app/desktop/qml/components/TabFace.qml
  app/desktop/qml/components/SummaryTag.qml
  app/desktop/qml/components/StageIndicatorStrip.qml
  app/desktop/qml/components/SplitBar.qml
  app/desktop/qml/components/SmokeCaptureBridge.qml
  app/desktop/qml/components/SsaTable.qml
  app/desktop/qml/components/StatusPill.qml
  app/desktop/qml/components/SsaDetailsWindow.qml
  app/desktop/qml/components/ThemeDialog.qml
  app/desktop/qml/components/ThemeColorsEditor.qml
  app/desktop/qml/components/ToolTipWidthPolicy.qml
  ${SSA_SAM_PAGE_QML_FILES}
  RESOURCES
  app/desktop/qml/icons/arrow-left.svg
  app/desktop/qml/icons/arrow-right.svg
  app/desktop/qml/icons/backspace.svg
  app/desktop/qml/icons/chevron-down.svg
  app/desktop/qml/icons/chevron-left.svg
  app/desktop/qml/icons/chevron-right.svg
  app/desktop/qml/icons/chevron-up.svg
  app/desktop/qml/icons/close.svg
  app/desktop/qml/icons/contrast.svg
  app/desktop/qml/icons/copy.svg
  app/desktop/qml/icons/download.svg
  app/desktop/qml/icons/enter.svg
  app/desktop/qml/icons/export-csv.svg
  app/desktop/qml/icons/export-png.svg
  app/desktop/qml/icons/export-svg.svg
  app/desktop/qml/icons/external.svg
  app/desktop/qml/icons/globe.svg
  app/desktop/qml/icons/graph.svg
  app/desktop/qml/icons/help.svg
  app/desktop/qml/icons/list.svg
  app/desktop/qml/icons/minus.svg
  app/desktop/qml/icons/more.svg
  app/desktop/qml/icons/plus.svg
  app/desktop/qml/icons/reload.svg
  app/desktop/qml/icons/select-all.svg
  app/desktop/qml/icons/settings.svg
  app/desktop/qml/icons/table.svg
  app/desktop/qml/icons/undo.svg
  SOURCES
  app/desktop/ChartImageExport.cpp)

target_link_libraries(
  ssa_consulta_rapida PRIVATE ssa_presentation ssa_infra ssa_platform ssa_sam_api
                              ssa_build_info Qt6::Concurrent Qt6::Quick Qt6::QuickControls2)
if(SSA_SAM_PAGE)
  target_link_libraries(ssa_consulta_rapida PRIVATE Qt6::WebEngineQuick)
  target_compile_definitions(ssa_consulta_rapida PRIVATE SSA_SAM_PAGE)
endif()
if(SSA_QML_PROFILE)
  target_compile_definitions(ssa_consulta_rapida PRIVATE QT_QML_DEBUG)
endif()
if(APPLE)
  set_source_files_properties(resources/app_icon.icns
                              PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(ssa_consulta_rapida PRIVATE resources/app_icon.icns)
endif()
if(WIN32)
  target_sources(ssa_consulta_rapida PRIVATE app/desktop/ssa_consulta_rapida.rc)
endif()
target_compile_definitions(ssa_consulta_rapida
                           PRIVATE SSA_PROJECT_VERSION="${PROJECT_VERSION}")

add_library(
  ssa_cli STATIC
  app/cli/SsaCliController.cpp app/cli/SsaCliDatabasePath.cpp
  app/cli/SsaCliImportPaths.cpp app/cli/SsaCliPrinter.cpp
  app/cli/SsaCliRequestMapper.cpp app/cli/SsaCliWorkflowRunner.cpp)
target_include_directories(ssa_cli PUBLIC app/cli)
target_link_libraries(ssa_cli PUBLIC ssa_application Qt6::Core PRIVATE ssa_build_info)

add_executable(ssa_prefetch_benchmark tools/prefetch_benchmark.cpp)
target_link_libraries(ssa_prefetch_benchmark PRIVATE ssa_presentation Qt6::Core)
if(WIN32)
  target_link_libraries(ssa_prefetch_benchmark PRIVATE Psapi)
endif()

add_custom_target(
  run_prefetch_benchmark_30
  COMMAND $<TARGET_FILE:ssa_prefetch_benchmark> --samples 30 --output
          ${CMAKE_BINARY_DIR}/prefetch-benchmark-30.json
  DEPENDS ssa_prefetch_benchmark
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL)

add_executable(ssa_sqlite_read_connection_benchmark
               tools/sqlite_read_connection_benchmark.cpp)
target_link_libraries(ssa_sqlite_read_connection_benchmark PRIVATE ssa_infra
                                                                   Qt6::Core)
if(WIN32)
  target_link_libraries(ssa_sqlite_read_connection_benchmark PRIVATE Psapi)
endif()

add_custom_target(
  run_sqlite_read_connection_benchmark_30
  COMMAND
    $<TARGET_FILE:ssa_sqlite_read_connection_benchmark> --samples 30 --rows
    250000 --operations 100 --threads 4 --reads-per-thread 20 --output
    ${CMAKE_BINARY_DIR}/sqlite-read-connection-benchmark-30.json
  DEPENDS ssa_sqlite_read_connection_benchmark
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL)

add_custom_target(
  run_sqlite_status_last_benchmark_30
  COMMAND
    $<TARGET_FILE:ssa_sqlite_read_connection_benchmark> --status-last --samples
    30 --rows 250000 --output
    ${CMAKE_BINARY_DIR}/sqlite-status-last-benchmark-30.json
  DEPENDS ssa_sqlite_read_connection_benchmark
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL)

add_executable(ssa_filename_timestamp_benchmark
               tools/filename_timestamp_benchmark.cpp)
target_link_libraries(ssa_filename_timestamp_benchmark PRIVATE ssa_domain
                                                               Qt6::Core)

add_executable(ssa_table_page_format_benchmark
               tools/table_page_format_benchmark.cpp)
target_link_libraries(ssa_table_page_format_benchmark
                      PRIVATE ssa_presentation_tables Qt6::Core)

add_custom_target(
  run_table_page_format_benchmark_30
  COMMAND
    $<TARGET_FILE:ssa_table_page_format_benchmark> --samples 30 --iterations 10
    --output ${CMAKE_BINARY_DIR}/table-page-format-benchmark-30.json
  DEPENDS ssa_table_page_format_benchmark
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL)

add_custom_target(
  run_filename_timestamp_benchmark_30
  COMMAND
    $<TARGET_FILE:ssa_filename_timestamp_benchmark> --samples 30 --iterations
    100 --output ${CMAKE_BINARY_DIR}/filename-timestamp-benchmark-30.json
  DEPENDS ssa_filename_timestamp_benchmark
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL)

add_executable(ssa_import_normalization_benchmark
               tools/ssa_import_normalization_benchmark.cpp)
target_link_libraries(ssa_import_normalization_benchmark PRIVATE ssa_infra
                                                                 Qt6::Core)
target_include_directories(ssa_import_normalization_benchmark
                           PRIVATE tests/integration)
if(WIN32)
  target_link_libraries(ssa_import_normalization_benchmark PRIVATE Psapi)
endif()

add_custom_target(
  run_import_writer_idempotent_reopen_benchmark_30
  COMMAND $<TARGET_FILE:ssa_import_normalization_benchmark> --samples 30 --rows
          250000 --phase idempotent-reopen
  DEPENDS ssa_import_normalization_benchmark
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL)

add_custom_target(
  run_import_normalization_first_pass_benchmark_30
  COMMAND $<TARGET_FILE:ssa_import_normalization_benchmark> --samples 30 --rows
          250000 --phase first-pass
  DEPENDS ssa_import_normalization_benchmark
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL)

add_executable(
  ssa_consulta_rapida_cli app/cli/CliServiceFactory.cpp app/DerivadasPortFactory.cpp
                          app/cli/SsaCliApplicationRuntime.cpp app/cli/main.cpp)
target_link_libraries(ssa_consulta_rapida_cli PRIVATE ssa_cli ssa_infra
                                                      ssa_platform)
# app/DerivadasPortFactory.h, shared with the desktop target (2026-12-18).
target_include_directories(ssa_consulta_rapida_cli PRIVATE app)
target_compile_definitions(ssa_consulta_rapida_cli
                           PRIVATE SSA_PROJECT_VERSION="${PROJECT_VERSION}")

if(WIN32)
  foreach(SSA_WINDOWS_EXECUTABLE IN ITEMS ssa_consulta_rapida
                                          ssa_consulta_rapida_cli)
    add_custom_command(
      TARGET ${SSA_WINDOWS_EXECUTABLE}
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SSA_SQLITE_RUNTIME}"
              "$<TARGET_FILE_DIR:${SSA_WINDOWS_EXECUTABLE}>/sqlite3.dll"
      COMMENT "Staging SQLite runtime beside ${SSA_WINDOWS_EXECUTABLE}")
  endforeach()
endif()

set_target_properties(
  ssa_consulta_rapida
  PROPERTIES MACOSX_BUNDLE TRUE
             MACOSX_BUNDLE_GUI_IDENTIFIER br.menon.ssa-consulta-rapida
             MACOSX_BUNDLE_BUNDLE_NAME "SSA Consulta Rapida"
             MACOSX_BUNDLE_ICON_FILE app_icon.icns
             MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
             MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
             WIN32_EXECUTABLE TRUE)

install(
  TARGETS ssa_consulta_rapida
  BUNDLE DESTINATION .
  RUNTIME DESTINATION bin)

install(TARGETS ssa_consulta_rapida_cli RUNTIME DESTINATION bin)

if(UNIX AND NOT APPLE)
  install(FILES resources/app_icon.png
          DESTINATION share/icons/hicolor/512x512/apps)
  install(FILES resources/app_icon.svg
          DESTINATION share/icons/hicolor/scalable/apps)
  install(FILES resources/ssa-consulta-rapida.desktop
          DESTINATION share/applications)
endif()
if(WIN32)
  install(FILES resources/app_icon.ico DESTINATION .)
endif()

install(FILES THIRD_PARTY_NOTICES.md third_party/tinted-themes/LICENSE
        DESTINATION share/doc/ssa-consulta-rapida)

if(SSA_BUILD_TESTS)
  enable_testing()
  # The two longest GUI programs run in parts, at the same time as other tests
  # (cmake/RunQtTestPart.cmake): one after the other they took 596 of the 1049 s
  # of the Windows CI tests (run 52658391655, 2026-12-29).
  set(SSA_HELP_ABOUT_TESTS
      ssa_qml_help_about_tests_part1 ssa_qml_help_about_tests_part2
      ssa_qml_help_about_tests_part3 ssa_qml_help_about_tests_part4)
  set(SSA_FROZEN_SEARCH_TESTS ssa_qml_frozen_search_tests_part1
                              ssa_qml_frozen_search_tests_part2)
  # ssa_add_qttest_parts(<program> <test>...) adds one test for each name; together
  # they run every function of the QtTest program once.
  function(ssa_add_qttest_parts program)
    list(LENGTH ARGN parts)
    set(part 0)
    foreach(name IN LISTS ARGN)
      math(EXPR part "${part} + 1")
      add_test(
        NAME ${name}
        COMMAND
          ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${program}> -DPART=${part}
          -DPARTS=${parts} -P
          ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunQtTestPart.cmake)
    endforeach()
  endfunction()

  # Owner 2026-12-14: the seven slow GUI programs have no fixed TIMEOUT. Each has a
  # base in seconds at speed factor 1, and ctest multiplies it by the speed the
  # test runner measured (SSA_TEST_SPEED_PERCENT, tests/slow_gui_timeouts).
  # A part keeps the base of its whole program: the limit only stops a hang.
  # Windows base: 2 times the slowest Debug run of the Windows CI normalized by
  # the reference test of the runner, rounded up to 10 s, at least 30 s. The 2
  # covers the speed change inside one run (reference 6.7 s at the start and
  # 12.45 s at the end of a local run). Linux and macOS CI run them without the
  # runner: 3 times the slowest run, rounded up to 10 s, at least 30 s. A base
  # above its rule is kept. Same order as SSA_SLOW_TESTS.
  # Recalculated 2026-12-19 from the CI runs of 2026-12-15 to 2026-12-19 (ci.yml,
  # 34 to 47 passed runs per test and system), slowest in this order: Windows
  # normalized 487, 190, 83, 69, 13, 1.3 and 8.6 s, and frozen_search also timed
  # out at 347 s with factor 1.65 on 2026-12-18 (over 210 s normalized, so 430);
  # Linux 62, 23, 9.4, 21, 5.3, 0.2 and 1.3 s; macOS 41, 12.5, 5.5, 25, 20, 1.7
  # and 5 s. Before: Windows 530 210 130 110 40 30 30, macOS 100 30 30 60 50 30
  # 30, Linux 120 40 30 50 30 30 30, from the CI of PR #19 (2026-12-15, commit
  # 4be6715e; help_about normalized up to 261 s on Windows).
  set(SSA_SLOW_TESTS
      ${SSA_HELP_ABOUT_TESTS}
      ${SSA_FROZEN_SEARCH_TESTS}
      ssa_qml_activity_analytics_window_tests
      ssa_qml_analytics_charts_tests
      ssa_qml_advanced_popup_tests
      ssa_qml_activity_analytics_tests
      ssa_qml_workflow_progress_dialog_tests)
  if(WIN32)
    set(SSA_SLOW_TEST_BASE_SECONDS 980 980 980 980 430 430 170 140 40 30 30)
  elseif(APPLE)
    set(SSA_SLOW_TEST_BASE_SECONDS 130 130 130 130 40 40 30 80 60 30 30)
  else()
    set(SSA_SLOW_TEST_BASE_SECONDS 190 190 190 190 70 70 30 70 30 30 30)
  endif()
  # P194: these keep their fixed TIMEOUT, and a wait inside each of them follows
  # the same measured speed (cmake/RunHermeticGuiSmoke.cmake and
  # tests/smoke/MeasuredWait.h), so the Windows test runner measures the speed
  # for them too.
  set(SSA_MEASURED_WAIT_TESTS
      ssa_qml_popup_smoke_1580 ssa_qml_popup_smoke_1180
      ssa_qml_layout_smoke_1180x760 ssa_qml_theme_gallery_tests)
  add_subdirectory(tests/slow_gui_timeouts)
  include(CTest)
  include(Catch)
  if(WIN32)
    # ctest runs every test with the Qt and SQLite DLLs this tree was configured with, whatever the
    # shell PATH holds (2026-11-11: tests built with Qt 6.11.3 loaded the 6.11.1 in the machine PATH).
    file(TO_NATIVE_PATH "${SSA_QT_KIT}/bin" SSA_TEST_QT_BIN)
    file(TO_NATIVE_PATH "${SSA_SQLITE_PREFIX}/bin" SSA_TEST_SQLITE_BIN)
    file(WRITE "${CMAKE_BINARY_DIR}/ssa_test_path.cmake"
         "set(_ssa_test_dll_dirs [==[${SSA_TEST_QT_BIN};${SSA_TEST_SQLITE_BIN}]==])\n"
         "set(ENV{PATH} \"\${_ssa_test_dll_dirs};\$ENV{PATH}\")\n")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
                                           "${CMAKE_BINARY_DIR}/ssa_test_path.cmake")
  endif()

  add_executable(
    ssa_unit_tests
    tests/unit/ApplicationTests.cpp
    tests/unit/ActivityAnalyticsChartModelBuilderTests.cpp
    tests/unit/ActivityAnalyticsDomainTests.cpp
    tests/unit/ActivityAnalyticsServiceTests.cpp
    tests/unit/CliControllerTests.cpp
    tests/unit/DerivationGraphTests.cpp
    tests/unit/DomainTests.cpp
    tests/unit/HelpTextTests.cpp
    tests/unit/HoldTheDoorTests.cpp
    tests/unit/SamReportCatalogTests.cpp
    tests/unit/SsaEventRecordsTests.cpp
    tests/unit/SsaTimelineTests.cpp
    tests/unit/SsaImportGroupTests.cpp
    tests/unit/SsaImportPolicyTests.cpp
    tests/unit/SsaFieldRanksTests.cpp
    tests/unit/SsaRankedMergeTests.cpp
    tests/unit/SearchParserTests.cpp
    tests/unit/SqlQueryBuilderTests.cpp
    tests/unit/StartupOptionsTests.cpp
    tests/unit/TextFilterTokenTests.cpp)
  target_link_libraries(ssa_unit_tests PRIVATE ssa_cli ssa_core ssa_platform ssa_sam_api
                                               ssa_build_info Catch2::Catch2WithMain)
  add_library(ssa_theme_lab_core STATIC tools/theme_lab/ThemePaletteLab.cpp)
  target_include_directories(ssa_theme_lab_core
                             PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(ssa_theme_lab_core PUBLIC Qt6::Core Qt6::Gui)

  add_executable(ssa_theme_lab tools/theme_lab/ThemePaletteLabMain.cpp)
  target_link_libraries(ssa_theme_lab PRIVATE ssa_theme_lab_core)

  add_executable(ssa_theme_lab_tests tests/unit/ThemePaletteLabTests.cpp)
  target_link_libraries(ssa_theme_lab_tests PRIVATE ssa_theme_lab_core
                                                    Catch2::Catch2WithMain)
  catch_discover_tests(
    ssa_theme_lab_tests
    TEST_PREFIX
    "presentation."
    PROPERTIES
    TIMEOUT
    15
    LABELS
    presentation)

  add_test(
    NAME ssa_theme_lab_cli_generates_report
    COMMAND
      $<TARGET_FILE:ssa_theme_lab> --input
      ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/theme_lab --output
      ${CMAKE_CURRENT_BINARY_DIR}/theme-lab-cli-report.json --limit 1
      --source-commit test-fixture)
  set_tests_properties(
    ssa_theme_lab_cli_generates_report
    PROPERTIES LABELS "cli" TIMEOUT 15 PASS_REGULAR_EXPRESSION
               "THEME_LAB input=1 accepted=1 rejected=0 shortlisted=1")

  add_executable(ssa_sqlite_import_crash_probe
                 tests/integration/SqliteImportCrashProbe.cpp)
  target_link_libraries(ssa_sqlite_import_crash_probe PRIVATE ssa_infra)

  add_executable(
    ssa_integration_tests
    tests/integration/ExportPortTests.cpp
    tests/integration/DerivadasImportTests.cpp
    tests/integration/DerivadasExternalSurvivalTests.cpp
    tests/integration/DerivationGraphReaderTests.cpp
    tests/integration/ActivityAnalyticsInitializerTests.cpp
    tests/integration/ActivityAnalyticsProjectionTests.cpp
    tests/integration/DataSetupBootstrapTests.cpp
    tests/integration/JsonPreferencesStoreTests.cpp
    tests/integration/RotatingLogWriterTests.cpp
    tests/integration/SqliteReadTransactionTests.cpp
    tests/integration/SqliteSamActionLogTests.cpp
    tests/integration/SqliteSsaSourceValueWriterTests.cpp
    tests/integration/SqliteSsaTimelinePortTests.cpp
    tests/integration/SqliteSsaAnalyticsPortTests.cpp
    tests/integration/StageIndicatorPortTests.cpp
    tests/integration/SpreadsheetImportWorkflowPortTests.cpp
    tests/integration/SsaSpreadsheetHeaderCatalogTests.cpp
    tests/integration/XlsxWorkbookReaderTests.cpp
    tests/integration/SqliteDatabaseValidatorTests.cpp
    tests/integration/SqliteRepositoryTests.cpp
    tests/integration/SqliteFrozenSearchTests.cpp
    tests/integration/SqliteSearchIndexTests.cpp)
  target_link_libraries(
    ssa_integration_tests PRIVATE ssa_application ssa_infra ssa_platform
                                  Catch2::Catch2WithMain)
  target_compile_definitions(
    ssa_integration_tests
    PRIVATE
      SSA_SQLITE_CRASH_PROBE_PATH="$<TARGET_FILE:ssa_sqlite_import_crash_probe>"
  )
  add_dependencies(ssa_integration_tests ssa_sqlite_import_crash_probe)
  # SpreadsheetImportWorkflowPortTests.cpp exceeds the default COFF section
  # limit in MSVC arm64 release builds (C1128).
  target_compile_options(ssa_integration_tests
                         PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)
  # Filename tags partition mixed Catch2 executables without changing binaries.
  # Rows: layer|area|source basename (without .cpp).
  set(_ssa_label_sources)
  foreach(
    test_group IN
    ITEMS "application||ApplicationTests"
          "application|sam|HoldTheDoorTests"
          "application|analytics|ActivityAnalyticsChartModelBuilderTests"
          "application|analytics|ActivityAnalyticsServiceTests"
          "cli||CliControllerTests"
          "cli|help|HelpTextTests"
          "domain||DomainTests"
          "domain||SamReportCatalogTests"
          "domain||SsaEventRecordsTests"
          "domain||SsaTimelineTests"
          "domain|analytics|ActivityAnalyticsDomainTests"
          "domain|derivadas|DerivationGraphTests"
          "domain|import|SsaImportGroupTests"
          "domain|import|SsaFieldRanksTests"
          "domain|import|SsaRankedMergeTests"
          "domain|import|SsaImportPolicyTests"
          "domain|search|TextFilterTokenTests"
          "platform||StartupOptionsTests"
          "query|search|SearchParserTests"
          "query|search|SqlQueryBuilderTests"
          "infra||ExportPortTests"
          "infra||RotatingLogWriterTests"
          "infra||SqliteReadTransactionTests"
          "infra|sam|SqliteSamActionLogTests"
          "infra|import|SqliteSsaSourceValueWriterTests"
          "infra||SqliteSsaTimelinePortTests"
          "infra||SqliteDatabaseValidatorTests"
          "infra||SqliteRepositoryTests"
          "infra|search|SqliteFrozenSearchTests"
          "infra|import|DataSetupBootstrapTests"
          "infra|import|SpreadsheetImportWorkflowPortTests"
          "infra|import|SsaSpreadsheetHeaderCatalogTests"
          "infra|import|XlsxWorkbookReaderTests"
          "infra|derivadas|DerivadasImportTests"
          "infra|derivadas|DerivadasExternalSurvivalTests"
          "infra|derivadas|DerivationGraphReaderTests"
          "infra|analytics|ActivityAnalyticsInitializerTests"
          "infra|analytics|ActivityAnalyticsProjectionTests"
          "infra|analytics|SqliteSsaAnalyticsPortTests"
          "infra|analytics|StageIndicatorPortTests"
          "infra|prefs|JsonPreferencesStoreTests"
          "infra|search|SqliteSearchIndexTests")
    string(REPLACE "|" ";" test_group "${test_group}")
    list(GET test_group 0 _ssa_test_layer)
    list(GET test_group 1 _ssa_test_area)
    list(GET test_group 2 _ssa_test_source)
    list(APPEND _ssa_label_sources "${_ssa_test_source}")
    if(_ssa_test_layer STREQUAL infra)
      set(_ssa_test_target ssa_integration_tests)
      # 3x: with every core busy a volume test (40 MB of shared strings, 129 files) took over 30 s
      set(_ssa_test_timeout 90)
    else()
      set(_ssa_test_target ssa_unit_tests)
      set(_ssa_test_timeout 15)
    endif()
    set(_ssa_test_labels "${_ssa_test_layer}")
    if(_ssa_test_area)
      string(APPEND _ssa_test_labels "\\\\\\\\\\\\\\\\;${_ssa_test_area}")
    endif()
    # Catch2 3.8.1 reparses lists in both Catch.cmake and CatchAddTests.cmake.
    # Preserve the CLI separator and the LABELS list through those expansions.
    catch_discover_tests(
      ${_ssa_test_target}
      TEST_SPEC
      "--filenames-as-tags\\\\\\\\\\;[#${_ssa_test_source}]~[windows-unc]~[.]~[benchmark]"
      TEST_PREFIX
      "${_ssa_test_layer}."
      PROPERTIES
      TIMEOUT
      ${_ssa_test_timeout}
      LABELS
      "${_ssa_test_labels}")
  endforeach()
  set(_ssa_stale_sources ${_ssa_label_sources})
  set(_ssa_missing_sources)
  foreach(test_target IN ITEMS ssa_unit_tests ssa_integration_tests)
    get_target_property(_ssa_sources ${test_target} SOURCES)
    foreach(test_source IN LISTS _ssa_sources)
      if(test_source MATCHES "\\.cpp$")
        file(STRINGS "${test_source}" _ssa_cases
             REGEX "(TEST_CASE|SCENARIO)[A-Z_]*[ \t]*\\(")
        if(_ssa_cases)
          get_filename_component(_ssa_basename "${test_source}" NAME_WE)
          if(NOT _ssa_basename IN_LIST _ssa_label_sources)
            list(APPEND _ssa_missing_sources "${test_source}")
          endif()
          list(REMOVE_ITEM _ssa_stale_sources "${_ssa_basename}")
        endif()
      endif()
    endforeach()
  endforeach()
  if(_ssa_missing_sources OR _ssa_stale_sources)
    message(FATAL_ERROR
      "Catch2 label list mismatch: missing sources: ${_ssa_missing_sources}; "
      "stale entries: ${_ssa_stale_sources}")
  endif()
  if(WIN32)
    if(SSA_ENABLE_WINDOWS_UNC_CONTRACT)
      if("$ENV{SSA_WINDOWS_UNC_TEST_ROOT}" STREQUAL "")
        message(
          FATAL_ERROR
            "SSA_ENABLE_WINDOWS_UNC_CONTRACT=ON requires SSA_WINDOWS_UNC_TEST_ROOT to name a writable UNC share."
        )
      endif()
      add_test(NAME ssa_windows_unc_import_contract
               COMMAND $<TARGET_FILE:ssa_integration_tests> "[windows-unc]")
      set_tests_properties(
        ssa_windows_unc_import_contract
        PROPERTIES TIMEOUT
                   120
                   RUN_SERIAL
                   TRUE
                   LABELS
                   "infra;external;windows;unc;import"
                   ENVIRONMENT
                   "SSA_WINDOWS_UNC_TEST_ROOT=$ENV{SSA_WINDOWS_UNC_TEST_ROOT}")
    else()
      message(
        STATUS
          "Windows UNC import contract disabled; enable with -DSSA_ENABLE_WINDOWS_UNC_CONTRACT=ON."
      )
    endif()
  endif()

  add_executable(ssa_qt_frozen_search_tests tests/integration/SearchTabsViewModelTests.cpp)
  target_link_libraries(ssa_qt_frozen_search_tests PRIVATE ssa_presentation ssa_query Qt6::Test)
  add_test(NAME ssa_qt_frozen_search_tests COMMAND ssa_qt_frozen_search_tests)
  set_tests_properties(ssa_qt_frozen_search_tests PROPERTIES LABELS "presentation;search" TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  add_executable(ssa_qml_frozen_search_tests
    app/desktop/DesktopSmokeObjectNames.cpp tests/smoke/FrozenSearchQmlTest.cpp)
  target_include_directories(ssa_qml_frozen_search_tests PRIVATE app/desktop)
  target_compile_definitions(ssa_qml_frozen_search_tests PRIVATE
    SSA_BUILD_DIR="${CMAKE_BINARY_DIR}" SSA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ssa_qml_frozen_search_tests PRIVATE ssa_presentation ssa_query
    Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test)
  ssa_add_qttest_parts(ssa_qml_frozen_search_tests ${SSA_FROZEN_SEARCH_TESTS})
  set_tests_properties(${SSA_FROZEN_SEARCH_TESTS} PROPERTIES LABELS "qml;search"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")
  add_executable(ssa_qt_presentation_tests
                 tests/smoke/PresentationSmokeTest.cpp)
  target_link_libraries(ssa_qt_presentation_tests PRIVATE ssa_presentation
                                                          ssa_query Qt6::Test)
  add_test(NAME ssa_qt_presentation_tests COMMAND ssa_qt_presentation_tests)
  # The CI runs several tests at once: a fixed TIMEOUT only stops a hang, so it is
  # at least 5 times the slowest CI run of the test alone (38 s for this one).
  set_tests_properties(ssa_qt_presentation_tests
                       PROPERTIES LABELS "presentation" TIMEOUT 300)

  add_test(NAME ssa_prefetch_benchmark_smoke
           COMMAND $<TARGET_FILE:ssa_prefetch_benchmark> --samples 1 --output
                   ${CMAKE_CURRENT_BINARY_DIR}/prefetch-benchmark-smoke.json)
  set_tests_properties(
    ssa_prefetch_benchmark_smoke PROPERTIES LABELS "benchmark;presentation"
                                            TIMEOUT 15 RUN_SERIAL TRUE)

  add_test(
    NAME ssa_sqlite_read_connection_benchmark_smoke
    COMMAND
      $<TARGET_FILE:ssa_sqlite_read_connection_benchmark> --samples 1 --rows
      1000 --operations 100 --threads 4 --reads-per-thread 20 --output
      ${CMAKE_CURRENT_BINARY_DIR}/sqlite-read-connection-benchmark-smoke.json)
  set_tests_properties(
    ssa_sqlite_read_connection_benchmark_smoke
    PROPERTIES LABELS "benchmark;infra" TIMEOUT 60 RUN_SERIAL TRUE)

  add_test(
    NAME ssa_sqlite_status_last_benchmark_smoke
    COMMAND
      $<TARGET_FILE:ssa_sqlite_read_connection_benchmark> --status-last
      --samples 1 --rows 1000 --output
      ${CMAKE_CURRENT_BINARY_DIR}/sqlite-status-last-benchmark-smoke.json)
  set_tests_properties(
    ssa_sqlite_status_last_benchmark_smoke
    PROPERTIES LABELS "benchmark;infra" TIMEOUT 60 RUN_SERIAL TRUE)

  add_test(
    NAME ssa_filename_timestamp_benchmark_smoke
    COMMAND
      $<TARGET_FILE:ssa_filename_timestamp_benchmark> --samples 1 --iterations
      1000 --output
      ${CMAKE_CURRENT_BINARY_DIR}/filename-timestamp-benchmark-smoke.json)
  set_tests_properties(
    ssa_filename_timestamp_benchmark_smoke
    PROPERTIES LABELS "benchmark;domain;import" TIMEOUT 90 RUN_SERIAL TRUE)

  add_test(
    NAME ssa_table_page_format_benchmark_smoke
    COMMAND
      $<TARGET_FILE:ssa_table_page_format_benchmark> --samples 1 --iterations 1
      --output
      ${CMAKE_CURRENT_BINARY_DIR}/table-page-format-benchmark-smoke.json)
  set_tests_properties(
    ssa_table_page_format_benchmark_smoke
    PROPERTIES LABELS "benchmark;presentation" TIMEOUT 30 RUN_SERIAL TRUE)

  add_test(NAME ssa_import_normalization_benchmark_first_pass_smoke
           COMMAND $<TARGET_FILE:ssa_import_normalization_benchmark> --samples
                   1 --rows 1000 --phase first-pass)
  set_tests_properties(
    ssa_import_normalization_benchmark_first_pass_smoke
    PROPERTIES LABELS "benchmark;infra;import" TIMEOUT 240 RUN_SERIAL TRUE)
  add_test(NAME ssa_import_writer_idempotent_reopen_benchmark_smoke
           COMMAND $<TARGET_FILE:ssa_import_normalization_benchmark> --samples
                   1 --rows 1000 --phase idempotent-reopen)
  set_tests_properties(
    ssa_import_writer_idempotent_reopen_benchmark_smoke
    PROPERTIES LABELS "benchmark;infra;import" TIMEOUT 240 RUN_SERIAL TRUE)

  add_executable(ssa_qt_desktop_log_tests tests/smoke/DesktopLogSinkTest.cpp
                                          app/desktop/DesktopLogSink.cpp)
  target_include_directories(ssa_qt_desktop_log_tests PRIVATE app/desktop)
  target_link_libraries(ssa_qt_desktop_log_tests PRIVATE ssa_presentation
                                                         ssa_platform Qt6::Test)
  add_test(NAME ssa_qt_desktop_log_tests COMMAND ssa_qt_desktop_log_tests)
  set_tests_properties(ssa_qt_desktop_log_tests
                       PROPERTIES LABELS "presentation" TIMEOUT 10)

  add_executable(
    ssa_qml_screenshot_boundary_tests
    tests/smoke/DesktopSmokeScreenshotCaptureTest.cpp
    app/desktop/DesktopSmokeScreenshotCapture.cpp)
  target_include_directories(ssa_qml_screenshot_boundary_tests
                             PRIVATE app/desktop)
  target_link_libraries(ssa_qml_screenshot_boundary_tests
                        PRIVATE Qt6::Quick Qt6::Concurrent Qt6::Test)
  target_compile_definitions(ssa_qml_screenshot_boundary_tests
                             PRIVATE SSA_DESKTOP_CAPTURE_TESTING=1)
  add_test(NAME ssa_qml_screenshot_boundary_tests
           COMMAND ssa_qml_screenshot_boundary_tests)
  set_tests_properties(
    ssa_qml_screenshot_boundary_tests
    PROPERTIES LABELS "qml" TIMEOUT 120 ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

  add_executable(ssa_qt_presentation_filter_tests
                 tests/smoke/PresentationFilterSmokeTest.cpp)
  target_link_libraries(ssa_qt_presentation_filter_tests
                        PRIVATE ssa_presentation ssa_query Qt6::Test)
  add_test(NAME ssa_qt_presentation_filter_tests
           COMMAND ssa_qt_presentation_filter_tests)
  set_tests_properties(ssa_qt_presentation_filter_tests
                       PROPERTIES LABELS "presentation;search" TIMEOUT 120)

  add_executable(ssa_qt_workflow_runner_tests
                 tests/smoke/WorkflowCommandRunnerTest.cpp)
  target_link_libraries(ssa_qt_workflow_runner_tests PRIVATE ssa_presentation
                                                             Qt6::Test)
  add_test(NAME ssa_qt_workflow_runner_tests
           COMMAND ssa_qt_workflow_runner_tests)
  set_tests_properties(ssa_qt_workflow_runner_tests
                       PROPERTIES LABELS "presentation" TIMEOUT 60)

  add_executable(ssa_qt_sam_refresh_tests
                 tests/integration/SamRefreshWorkflowTests.cpp)
  target_link_libraries(
    ssa_qt_sam_refresh_tests PRIVATE ssa_application ssa_platform ssa_sam_api
                                     Qt6::Concurrent Qt6::Test)
  target_compile_definitions(ssa_qt_sam_refresh_tests
                             PRIVATE SSA_SUPERVISED_PROCESS_TESTING=1)
  add_test(NAME ssa_qt_sam_refresh_tests COMMAND ssa_qt_sam_refresh_tests)
  set_tests_properties(ssa_qt_sam_refresh_tests
                       PROPERTIES LABELS "application;sam" TIMEOUT 60)

  add_executable(ssa_qt_database_switch_tests
                 tests/smoke/DatabaseSwitchViewModelTest.cpp)
  target_link_libraries(ssa_qt_database_switch_tests PRIVATE ssa_presentation
                                                             Qt6::Test)
  add_test(NAME ssa_qt_database_switch_tests
           COMMAND ssa_qt_database_switch_tests)
  set_tests_properties(ssa_qt_database_switch_tests
                       PROPERTIES LABELS "presentation" TIMEOUT 10)

  add_executable(ssa_qt_data_setup_tests tests/smoke/DataSetupViewModelTest.cpp)
  target_link_libraries(ssa_qt_data_setup_tests PRIVATE ssa_presentation
                                                        ssa_platform Qt6::Test)
  add_test(NAME ssa_qt_data_setup_tests COMMAND ssa_qt_data_setup_tests)
  set_tests_properties(ssa_qt_data_setup_tests
                       PROPERTIES LABELS "presentation;import" TIMEOUT 10)

  add_executable(ssa_qt_current_week_tests
                 tests/smoke/CurrentWeekViewModelTest.cpp)
  target_link_libraries(ssa_qt_current_week_tests PRIVATE ssa_presentation
                                                          Qt6::Test)
  add_test(NAME ssa_qt_current_week_tests COMMAND ssa_qt_current_week_tests)
  set_tests_properties(ssa_qt_current_week_tests
                       PROPERTIES LABELS "presentation" TIMEOUT 10)

  add_executable(ssa_qt_stage_indicators_tests tests/smoke/StageIndicatorsViewModelTest.cpp)
  target_link_libraries(ssa_qt_stage_indicators_tests PRIVATE ssa_presentation Qt6::Test)
  add_test(NAME ssa_qt_stage_indicators_tests COMMAND ssa_qt_stage_indicators_tests)
  set_tests_properties(ssa_qt_stage_indicators_tests PROPERTIES LABELS "presentation" TIMEOUT 60)

  add_executable(ssa_qt_sam_page_tests tests/smoke/SamPageViewModelTest.cpp)
  # ssa_platform: the "Abrir" rule is tested through the real SamSite, never a stand-in.
  target_link_libraries(ssa_qt_sam_page_tests PRIVATE ssa_presentation ssa_platform Qt6::Test)
  add_test(NAME ssa_qt_sam_page_tests COMMAND ssa_qt_sam_page_tests)
  set_tests_properties(ssa_qt_sam_page_tests PROPERTIES LABELS "presentation"
                                                        TIMEOUT 10)

  add_executable(ssa_qt_sam_reports_tests tests/smoke/SamReportsViewModelTest.cpp)
  target_link_libraries(ssa_qt_sam_reports_tests PRIVATE ssa_presentation Qt6::Test)
  add_test(NAME ssa_qt_sam_reports_tests COMMAND ssa_qt_sam_reports_tests)
  set_tests_properties(ssa_qt_sam_reports_tests PROPERTIES LABELS "presentation" TIMEOUT 10)

  add_executable(ssa_qt_commands_tests tests/smoke/CommandViewModelTest.cpp)
  # ssa_platform: what each command opens is tested through the real desktop port.
  target_link_libraries(ssa_qt_commands_tests PRIVATE ssa_presentation ssa_platform Qt6::Test)
  add_test(NAME ssa_qt_commands_tests COMMAND ssa_qt_commands_tests)
  set_tests_properties(ssa_qt_commands_tests PROPERTIES LABELS "presentation" TIMEOUT 30)

  # P126: the SAM tabs offscreen, on local pages, with Qt WebEngine (builds that have it).
  if(SSA_SAM_PAGE)
    add_executable(ssa_qml_sam_tabs_tests tests/qml/sam/SamTabsQuickTest.cpp)
    target_compile_definitions(
      ssa_qml_sam_tabs_tests
      PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml/sam"
              SSA_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/app/desktop/qml"
              SSA_QML_COMPONENTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/app/desktop/qml/components")
    # Network (a WebEngine dependency already): the local server that answers HTTP 401 (P132 c).
    find_package(Qt6 6.6 REQUIRED COMPONENTS Network)
    target_link_libraries(
      ssa_qml_sam_tabs_tests
      PRIVATE ssa_presentation ssa_platform Qt6::QuickTest Qt6::Qml Qt6::Quick
              Qt6::QuickControls2 Qt6::WebEngineQuick Qt6::Network)
    add_test(NAME ssa_qml_sam_tabs_tests COMMAND ssa_qml_sam_tabs_tests)
    set_tests_properties(
      ssa_qml_sam_tabs_tests
      # P144: lowered from 540 after T1 reduced Windows debug runtime from 146 s to ~8-12 s.
      PROPERTIES LABELS "qml;sam" TIMEOUT 120 RUN_SERIAL TRUE ENVIRONMENT
                 "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")
  endif()

  add_executable(ssa_qt_preference_lifecycle_tests
                 tests/smoke/PreferenceLifecycleTest.cpp)
  target_link_libraries(ssa_qt_preference_lifecycle_tests
                        PRIVATE ssa_presentation ssa_query Qt6::Test)
  add_test(NAME ssa_qt_preference_lifecycle_tests
           COMMAND ssa_qt_preference_lifecycle_tests)
  set_tests_properties(ssa_qt_preference_lifecycle_tests
                       PROPERTIES LABELS "presentation;prefs" TIMEOUT 60)

  add_executable(ssa_qt_filter_panel_tests tests/smoke/FilterPanelSmokeTest.cpp)
  target_link_libraries(ssa_qt_filter_panel_tests
                       PRIVATE ssa_presentation ssa_infra ssa_query Qt6::Test)
  add_test(NAME ssa_qt_filter_panel_tests COMMAND ssa_qt_filter_panel_tests)
  set_tests_properties(ssa_qt_filter_panel_tests
                       PROPERTIES LABELS "presentation;search" TIMEOUT 30)

  add_executable(ssa_qml_advanced_popup_tests
                 app/desktop/ChartImageExport.cpp tests/smoke/AdvancedPopupQmlTest.cpp)
  target_include_directories(ssa_qml_advanced_popup_tests PRIVATE app/desktop)
  target_link_libraries(
    ssa_qml_advanced_popup_tests
    PRIVATE ssa_presentation ssa_query Qt6::Qml Qt6::Quick Qt6::QuickControls2
            Qt6::Test)
  add_test(NAME ssa_qml_advanced_popup_tests
           COMMAND ssa_qml_advanced_popup_tests)
  set_tests_properties(
    ssa_qml_advanced_popup_tests
    PROPERTIES LABELS
               "qml"
               ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")

  add_executable(ssa_qml_activity_analytics_tests
                 tests/smoke/ActivityAnalyticsQmlTest.cpp)
  target_link_libraries(
    ssa_qml_activity_analytics_tests PRIVATE Qt6::Qml Qt6::Quick
                                             Qt6::QuickControls2 Qt6::Test)
  add_test(NAME ssa_qml_activity_analytics_tests
           COMMAND ssa_qml_activity_analytics_tests)
  set_tests_properties(
    ssa_qml_activity_analytics_tests
    PROPERTIES LABELS
               "qml;analytics"
               RUN_SERIAL
               TRUE
               ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")

  add_executable(ssa_qml_analytics_charts_tests
                 tests/smoke/AnalyticsChartsQmlQuickTest.cpp)
  target_compile_definitions(
    ssa_qml_analytics_charts_tests
    PRIVATE
      QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/app/desktop/qml/analytics"
  )
  target_link_libraries(
    ssa_qml_analytics_charts_tests PRIVATE Qt6::QuickTest Qt6::Qml Qt6::Quick
                                           Qt6::QuickControls2)
  add_test(NAME ssa_qml_analytics_charts_tests
           COMMAND ssa_qml_analytics_charts_tests)
  set_tests_properties(
    ssa_qml_analytics_charts_tests
    PROPERTIES LABELS
               "qml;analytics"
               ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")

  add_executable(ssa_qt_activity_analytics_view_model_tests
                 tests/smoke/ActivityAnalyticsViewModelTest.cpp)
  target_link_libraries(ssa_qt_activity_analytics_view_model_tests
                        PRIVATE ssa_presentation ssa_query Qt6::Test)
  add_test(NAME ssa_qt_activity_analytics_view_model_tests
           COMMAND ssa_qt_activity_analytics_view_model_tests)
  set_tests_properties(
    ssa_qt_activity_analytics_view_model_tests
    PROPERTIES LABELS "presentation;analytics" TIMEOUT 60 ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen")

  add_executable(ssa_qml_activity_analytics_window_tests
                 tests/smoke/ActivityAnalyticsWindowQmlTest.cpp)
  # ssa_domain: the fake view model reads the domain warning window range (P130 item 4).
  target_link_libraries(
    ssa_qml_activity_analytics_window_tests
    PRIVATE ssa_domain Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test)
  add_test(NAME ssa_qml_activity_analytics_window_tests
           COMMAND ssa_qml_activity_analytics_window_tests)
  set_tests_properties(
    ssa_qml_activity_analytics_window_tests
    PROPERTIES LABELS
               "qml;analytics"
               ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")

  add_executable(ssa_qml_workflow_progress_dialog_tests
                 tests/smoke/WorkflowProgressDialogQmlTest.cpp)
  target_link_libraries(
    ssa_qml_workflow_progress_dialog_tests
    PRIVATE ssa_presentation Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test)
  add_test(NAME ssa_qml_workflow_progress_dialog_tests
           COMMAND ssa_qml_workflow_progress_dialog_tests)
  set_tests_properties(
    ssa_qml_workflow_progress_dialog_tests
    PROPERTIES LABELS
               "qml"
               RUN_SERIAL
               TRUE
               ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")

  add_executable(ssa_qml_theme_gallery_tests
                 tests/smoke/ThemeGallerySmokeTest.cpp)
  target_link_libraries(
    ssa_qml_theme_gallery_tests PRIVATE Qt6::Qml Qt6::Quick Qt6::QuickControls2
                                        Qt6::Test)
  add_test(NAME ssa_qml_theme_gallery_tests COMMAND ssa_qml_theme_gallery_tests)
  set_tests_properties(ssa_qml_theme_gallery_tests
                       PROPERTIES LABELS "qml" TIMEOUT 120 RUN_SERIAL TRUE)
  set_property(
    TEST ssa_qml_theme_gallery_tests
    PROPERTY ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
             "QT_QUICK_CONTROLS_STYLE=Fusion" "QT_SCALE_FACTOR=1")

  add_executable(
    ssa_qml_help_about_tests app/desktop/DesktopSmokeObjectNames.cpp
                             tests/smoke/HelpAboutQmlTest.cpp)
  target_include_directories(ssa_qml_help_about_tests PRIVATE app/desktop)
  target_compile_definitions(
    ssa_qml_help_about_tests
    PRIVATE SSA_BUILD_DIR="${CMAKE_BINARY_DIR}"
            SSA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
            SSA_GUI_EXECUTABLE="$<TARGET_FILE:ssa_consulta_rapida>"
            SSA_CLI_EXECUTABLE="$<TARGET_FILE:ssa_consulta_rapida_cli>"
            SSA_EXPECTED_PROJECT_VERSION="${PROJECT_VERSION}"
            SSA_EXPECTED_GIT_COMMIT="${SSA_GIT_COMMIT_SHORT}"
            SSA_EXPECTED_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
            SSA_EXPECTED_CXX_STANDARD="${CMAKE_CXX_STANDARD}"
            SSA_EXPECTED_QT_KIT="${SSA_QT_KIT_LABEL}"
            SSA_EXPECTED_BUILD_TYPE="$<CONFIG>")
  target_link_libraries(
    ssa_qml_help_about_tests PRIVATE ssa_presentation ssa_query ssa_infra ssa_build_info
                                     Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::QuickTest
                                     Qt6::Test)
  add_dependencies(ssa_qml_help_about_tests ssa_consulta_rapida ssa_consulta_rapida_cli)
  ssa_add_qttest_parts(ssa_qml_help_about_tests ${SSA_HELP_ABOUT_TESTS})
  set_tests_properties(
    ${SSA_HELP_ABOUT_TESTS}
    PROPERTIES LABELS
               "qml"
               ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Fusion")

  # These programs measure rows of text. Without a font directory the offscreen
  # platform finds no font on Windows and a row that fits on screen does not fit
  # the test window (2026-12-03: the chart area of the analytics window;
  # 2026-12-04: the search row of tst_SearchBar.qml in the analytics runner;
  # 2026-12-18: the button texts of the progress window, owner rule 38, where the
  # fallback font drew "Exportar" 96 px wide for 45).
  if(WIN32)
    set_property(
      TEST ssa_qml_theme_gallery_tests ${SSA_HELP_ABOUT_TESTS}
           ssa_qml_activity_analytics_window_tests
           ssa_qml_analytics_charts_tests ssa_qml_workflow_progress_dialog_tests
      APPEND
      PROPERTY ENVIRONMENT "QT_QPA_FONTDIR=$ENV{WINDIR}/Fonts")
  endif()

  add_executable(ssa_icon_artifact_tests tests/smoke/IconArtifactTest.cpp)
  target_compile_definitions(ssa_icon_artifact_tests
                             PRIVATE SSA_BUILD_DIR="${CMAKE_BINARY_DIR}")
  target_link_libraries(ssa_icon_artifact_tests PRIVATE Qt6::Test)
  add_test(NAME ssa_icon_artifact_tests COMMAND ssa_icon_artifact_tests)
  # A QSKIP ends with code 0: off macOS the test read as passed without checking anything.
  set_tests_properties(
    ssa_icon_artifact_tests
    PROPERTIES LABELS "presentation" TIMEOUT 10 SKIP_REGULAR_EXPRESSION
               "macOS bundle test only")

  add_test(NAME ssa_gui_version COMMAND ssa_consulta_rapida --version)
  set_tests_properties(
    ssa_gui_version
    PROPERTIES LABELS
               "presentation"
               TIMEOUT
               10
               PASS_REGULAR_EXPRESSION
               "SSA Consulta Rapida ${PROJECT_VERSION}"
               ENVIRONMENT
               "QT_QPA_PLATFORM=offscreen")

  add_test(NAME ssa_cli_version COMMAND ssa_consulta_rapida_cli --version)
  set_tests_properties(
    ssa_cli_version PROPERTIES LABELS "cli" TIMEOUT 10 PASS_REGULAR_EXPRESSION
                               "ssa_consulta_rapida_cli ${PROJECT_VERSION}")
  # Release 0.9.104: the build information names the Qt kit, which on Linux sits in the user's
  # home folder; the binary must not carry that path.
  if(SSA_USER_HOME)
    add_test(NAME ssa_cli_version_without_user_home COMMAND ssa_consulta_rapida_cli --version)
    set_tests_properties(
      ssa_cli_version_without_user_home
      PROPERTIES LABELS "cli" TIMEOUT 10 PASS_REGULAR_EXPRESSION "Kit Qt: "
                 FAIL_REGULAR_EXPRESSION "${SSA_USER_HOME}/")
  endif()

  # With PASS_REGULAR_EXPRESSION ctest ignores the exit code, and RunHermeticGuiSmoke.cmake
  # repeats the output of the program, success mark included, in the error of a failed run:
  # FAIL_REGULAR_EXPRESSION, which wins over the other, is what makes that run fail.
  foreach(popup_width IN ITEMS 1580 1180)
    add_test(
      NAME ssa_qml_popup_smoke_${popup_width}
      COMMAND
        ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_consulta_rapida>
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/popup-smoke-${popup_width}
        -DWIDTH=${popup_width} -DHEIGHT=940 -DMODE=popup -P
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunHermeticGuiSmoke.cmake)
    set_tests_properties(
      ssa_qml_popup_smoke_${popup_width}
      PROPERTIES LABELS
                 "qml"
                 TIMEOUT
                 540
                 RUN_SERIAL
                 TRUE
                 PASS_REGULAR_EXPRESSION
                 "QML_POPUP_SMOKE.*\"success\":true"
                 FAIL_REGULAR_EXPRESSION
                 "CMake Error at")
  endforeach()

  add_test(
    NAME ssa_qml_layout_smoke_1180x760
    COMMAND
      ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_consulta_rapida>
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/layout-smoke-1180x760 -DWIDTH=1180
      -DHEIGHT=760 -DMODE=layout -P
      ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunHermeticGuiSmoke.cmake)
  set_tests_properties(
    ssa_qml_layout_smoke_1180x760
    PROPERTIES LABELS
               "qml"
               TIMEOUT
               540
               RUN_SERIAL
               TRUE
               PASS_REGULAR_EXPRESSION
               "QML_LAYOUT_SMOKE.*\"success\":true"
               FAIL_REGULAR_EXPRESSION
               "CMake Error at")

  add_executable(ssa_qml_details_legacy_tests
                 tests/smoke/DetailsWindowSmokeTest.cpp)
  target_link_libraries(
    ssa_qml_details_legacy_tests PRIVATE ssa_domain ${SSA_SQLITE_TARGET}
                                         Qt6::Gui Qt6::Test)
  target_compile_definitions(
    ssa_qml_details_legacy_tests
    PRIVATE SSA_DESKTOP_EXECUTABLE="$<TARGET_FILE:ssa_consulta_rapida>")
  add_dependencies(ssa_qml_details_legacy_tests ssa_consulta_rapida)
  add_test(NAME ssa_qml_details_legacy_tests
           COMMAND ssa_qml_details_legacy_tests)
  set_tests_properties(ssa_qml_details_legacy_tests
                       PROPERTIES LABELS "qml" TIMEOUT 120 RUN_SERIAL TRUE)

  add_test(
    NAME ssa_qml_details_timeout
    COMMAND
      ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_consulta_rapida>
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/details-timeout-smoke -P
      ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunDetailsTimeoutSmoke.cmake)
  set_tests_properties(ssa_qml_details_timeout PROPERTIES LABELS "qml" TIMEOUT
                                                          540 RUN_SERIAL TRUE)

  add_test(
    NAME ssa_startup_failure_is_logged
    COMMAND
      ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_consulta_rapida>
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/startup-failure-smoke -P
      ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunStartupFailureSmoke.cmake)
  set_tests_properties(
    ssa_startup_failure_is_logged
    PROPERTIES LABELS
               "presentation"
               TIMEOUT
               15
               RUN_SERIAL
               TRUE
               PASS_REGULAR_EXPRESSION
               "STARTUP_FAILURE_SMOKE logged")

  if(NOT WIN32)
    add_executable(ssa_advanced_popup_memory_probe
                   tools/advanced_popup_memory_probe.cpp)
    target_compile_definitions(
      ssa_advanced_popup_memory_probe
      PRIVATE SSA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ssa_advanced_popup_memory_probe
                          PRIVATE Qt6::Qml Qt6::Quick Qt6::QuickControls2)
    add_test(
      NAME ssa_qml_popup_rss
      COMMAND
        ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:ssa_advanced_popup_memory_probe>
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunPopupRssComparison.cmake)
    set_tests_properties(
      ssa_qml_popup_rss PROPERTIES LABELS "benchmark;qml" TIMEOUT 540 RUN_SERIAL
                                   TRUE)

    add_executable(ssa_import_memory_probe tools/ssa_import_memory_probe.cpp)
    target_link_libraries(ssa_import_memory_probe PRIVATE ssa_infra Qt6::Core)
    add_custom_target(
      run_activity_analytics_benchmark_250k
      COMMAND $<TARGET_FILE:ssa_import_memory_probe> --activity
      DEPENDS ssa_import_memory_probe
      WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
      USES_TERMINAL)
    # It measures the memory of its own worker, not speed, so other tests can run
    # beside it. The longest test of Linux and macOS: the COST starts it first.
    add_test(NAME ssa_import_rss_250k COMMAND ssa_import_memory_probe)
    set_tests_properties(
      ssa_import_rss_250k PROPERTIES LABELS "benchmark;infra;import" TIMEOUT
                                     960 COST 960)

    add_executable(ssa_mem_stress tools/mem_stress.cpp)
    target_link_libraries(ssa_mem_stress PRIVATE ssa_presentation ssa_infra
                                                 Qt6::Core)
    add_test(
      NAME ssa_mem_stress_rejects_invalid_pages
      COMMAND
        ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_mem_stress> -DOPTION=--pages
        -DVALUE=abc -DEXPECTED=error:\ --pages\ must\ be\ a\ positive\ integer
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunMemStressArgumentFailure.cmake)
    set_tests_properties(ssa_mem_stress_rejects_invalid_pages
                         PROPERTIES LABELS "cli" TIMEOUT 10)
    add_test(
      NAME ssa_mem_stress_rejects_invalid_page_size
      COMMAND
        ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_mem_stress>
        -DOPTION=--page-size -DVALUE=0
        -DEXPECTED=error:\ --page-size\ must\ be\ a\ positive\ integer -P
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunMemStressArgumentFailure.cmake)
    set_tests_properties(ssa_mem_stress_rejects_invalid_page_size
                         PROPERTIES LABELS "cli" TIMEOUT 10)
    set(MEM_STRESS_MAX_DELTA_ERROR
        "error: --max-footprint-delta-kb must be a positive integer")
    add_test(
      NAME ssa_mem_stress_rejects_invalid_max_delta
      COMMAND
        ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_mem_stress>
        -DOPTION=--max-footprint-delta-kb -DVALUE=0
        "-DEXPECTED=${MEM_STRESS_MAX_DELTA_ERROR}" -P
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunMemStressArgumentFailure.cmake)
    set_tests_properties(ssa_mem_stress_rejects_invalid_max_delta
                         PROPERTIES LABELS "cli" TIMEOUT 10)
    add_test(
      NAME ssa_mem_stress_rejects_warmup_without_measured_pages
      COMMAND
        ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ssa_mem_stress>
        -DOPTION=--warmup-pages -DVALUE=200
        "-DEXPECTED=error: --warmup-pages must be smaller than --pages" -P
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunMemStressArgumentFailure.cmake)
    set_tests_properties(ssa_mem_stress_rejects_warmup_without_measured_pages
                         PROPERTIES LABELS "cli" TIMEOUT 10)
  endif()

  if(APPLE)
    add_test(
      NAME ssa_macos_smoke_core_contract
      COMMAND
        bash
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/macos-smoke-core-tests.sh)
    set_tests_properties(ssa_macos_smoke_core_contract
                         PROPERTIES LABELS "platform" TIMEOUT 15)
  endif()

  # Contracts of the entry points, the host guard, Qt detection and build/packaging shell
  # scripts. The packaging half of the last one needs dpkg and says so when it is
  # skipped.
  if(NOT WIN32)
    add_test(
      NAME ssa_script_entrypoint_parity
      COMMAND bash
              ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/EntrypointParity.Tests.sh)
    add_test(
      NAME ssa_script_native_host_guard
      COMMAND bash
              ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/NativeHostGuard.Tests.sh
    )
    add_test(
      NAME ssa_script_qt_detection
      COMMAND bash
              ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/qt-detection-tests.sh)
    add_test(
      NAME ssa_script_build_packaging
      COMMAND
        bash
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/BuildPackagingContracts.Tests.sh
    )
    set_tests_properties(
      ssa_script_entrypoint_parity ssa_script_native_host_guard ssa_script_qt_detection
      ssa_script_build_packaging PROPERTIES LABELS "platform" TIMEOUT 120)
  endif()
  # The FreeBSD port covers the program, not the developer tools: the benchmarks read memory and
  # processor time from /proc, and the Qt detection script of the other hosts expects /bin/bash.
  # ctest lists them as "Not Run (Disabled)".
  if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    set_tests_properties(
      ssa_prefetch_benchmark_smoke
      ssa_sqlite_read_connection_benchmark_smoke
      ssa_sqlite_status_last_benchmark_smoke
      ssa_import_normalization_benchmark_first_pass_smoke
      ssa_import_writer_idempotent_reopen_benchmark_smoke
      ssa_import_rss_250k
      ssa_script_qt_detection
      PROPERTIES DISABLED TRUE)
  endif()
endif()
