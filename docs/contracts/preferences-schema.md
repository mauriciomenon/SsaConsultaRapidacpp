# Preferences Schema

## Version 14

(P128, 2026-11-29: this title said "Version 13" while `kCurrentUserPreferencesSchemaVersion`
in `src/ports/IUserPreferencesStore.h` is 14 since `d4d4d9b`, 2026-07-19.)

Runtime file: `ssa_cpp_preferences.json`.

Current fields:

- `schema_version`: integer.
- `page_size`: integer from 10 to 500.
- `theme`: one of the values accepted by `UserPreferenceDefaults`, including `system`,
  `ssa-dark`, `light`, `dark`, and `gruvbox`.
- `density`: `compact`, `normal`, or `comfortable`.
- `details_visible`: boolean controlling the right details panel.
- `details_panel_width`: integer from 320 to 1200.
  Since 2026-11-12 (control list item 15) it is again the width of the SSA details area in the
  bottom pane, the rest of the row going to the filters: default 560, set by "Largura detalhes"
  in Preferencias or by dragging the handle between the two areas. The layout bounds it to half
  of the window width without changing the saved value. Same key and range, no schema change.
- `details_field_order`: optional ordered list of column keys (added 2026-11-11, no schema
  version change). Order of the SSA fields in the details panel and in the details window; one
  list for both views, because both show the same field set. A field outside the list is shown
  after the listed ones, in record order.
- `advanced_filter_hidden_cards`: optional list of advanced filter card keys the user chose not
  to show (added 2026-11-12, no schema version change). One list for every search tab; it is a
  display preference and is not part of the filter state or of saved filters. Empty or missing
  shows every card.
- `sort_column_key`: column key used by the current table sort.
- `sort_ascending`: boolean direction for the current table sort.
- `visible_columns`: ordered list of column keys.
- `column_widths`: object keyed by column key with integer widths.
- `quick_sector`: string used by the executor shortcut filter. The default startup value is
  `IEE3`. Empty means no quick sector filter only when the user or a saved manual state explicitly
  clears it. Distinct value lists still prioritize known sector families in display order without
  hiding other values.
- `exclude_sca_ses_ste`: boolean for the `SCA/SES/STE` exclusion.
- `column_filters`: object keyed by column key with filter text.
- `advanced_text_filters`: object keyed by column key with advanced filter text.
- `advanced_week_column_key`: week column key used by advanced week/year filters.
- `advanced_year`: string year filter, empty when disabled.
- `advanced_week`: string week filter, empty when disabled.
- `issue_year`: string issue year filter over `semana_cadastro`, empty when disabled.
- `execution_year`: string execution year filter over `semana_executada`, empty when disabled.
- `reprogramming_mode`: `eq`, `lte`, or `gte` comparison for selected values.
- `reprogramming_values`: comma-separated reprogramming counts, empty when disabled.
- `issue_week_start`: string lower bound for issue `AnoSemana`, empty when disabled.
- `issue_week_end`: string upper bound for issue `AnoSemana`, empty when disabled.
- `execution_week_start`: string lower bound for execution `AnoSemana`, empty when disabled.
- `execution_week_end`: string upper bound for execution `AnoSemana`, empty when disabled.
- `derivation_mode`: `all`, `root`, or `derived`.
- `only_reprogrammed`: boolean for reprogrammed-only filter.
- `saved_filters`: ordered array of named filter snapshots.
- `sam_refresh`: optional object with the local SAM REST refresh settings:
  - `scrap_report_root`: local path to the `scrap_report` project.
  - `ca_file`: local path to the CA certificate file.
  - `base_url`: HTTPS SAM REST base URL without credentials, query, or fragment.
  - `executor_sectors`: comma-separated uppercase executor sectors.
  - `scope`: fixed to `consulta` in 0.9.2.
  - `interval_minutes`: integer from 1 to 30000.
  - `enabled`: master feature switch, false by default.
  - `auto_refresh_enabled`: persisted timer switch, false by default.

## Rules

- Code defaults are the source of fallback.
- Runtime preferences override defaults only when valid.
- Invalid files must fail clearly at the persistence boundary. The desktop app
  does not start with in-memory defaults over an invalid file: it writes
  `Startup failed: <reason>` to `<config>/logs/ssa.log` and exits with code 2,
  leaving the file untouched for the user to fix or remove.
- Missing, non-integer, non-positive, and future schema versions are invalid.
- Preference and filter preset JSON files are limited to 1 MiB.
- At most 200 saved filters are accepted. Names are limited to 128 characters and filter
  expressions are limited to 4096 characters.
- Missing `sam_refresh` uses safe defaults during migration. The feature and
  its timer remain disabled.
- SAM preferences may store local paths, the URL, sectors, scope, and interval.
  They must never store a password, token, cookie, authorization header, or
  other secret.
- `interval_minutes` is clamped to 1 through 30000. Runtime preflight still
  validates the referenced project, CA file, URL, sectors, and scope before
  starting a process.
- Column widths are clamped by the presentation model to the supported UI range.
- Visible column preferences must be reconciled against `ColumnCatalog`.
- Duplicate visible column keys are invalid.
- Column filter preferences must be reconciled against `ColumnCatalog`.
- Advanced text filter preferences must be reconciled against `ColumnCatalog`.
- Sort column preferences must be reconciled against `ColumnCatalog`.
- Advanced week column preferences must be reconciled against `ColumnCatalog`.
- `system` theme is persisted as a stable value and follows the platform color scheme when Qt
  exposes it.
- Density changes table row height, table header height, and detail panel text sizing only.
- Detail panel width is clamped by UI policy in presentation and enforced by both persistence load and presentation.
- Empty `visible_columns` is treated as invalid and falls back to defaults because the table
  requires at least one visible column.
- Future migrations require an ADR.
- `details_field_order` is reconciled against `ColumnCatalog` on load and on save: unknown keys,
  `id`, `valores_originais`, repeated keys and non-string entries are dropped; the default
  fields (`ColumnCatalog::defaultDetailsFieldKeys`) missing from the saved list are appended in
  default order. A missing key or a value that is not a list means the default order and never
  invalidates the file. Older builds ignore the key.
- `advanced_filter_hidden_cards` is reconciled against `ColumnCatalog::advancedFilterCardKeys`
  on load and on save: the valid keys are the advanced text filter columns
  (`ColumnCatalog::advancedFilterKeys`) followed by `macro`, `reprogramming`, `week_emission`,
  `week_execution` and `derivation`. Unknown keys, repeated keys and non-string entries are
  dropped and the list is written in card order. A missing key or a value that is not a list
  means no hidden card and never invalidates the file. Older builds ignore the key. A card with
  an active filter is shown even when listed, so a hidden card never filters unseen; the list
  itself is kept.
- `reprogramming_equals` is accepted only while reading legacy schema 12 documents. When
  `reprogramming_values` is empty, its value is migrated to that field. Values take priority over
  the legacy field and `only_reprogrammed`; new documents never write `reprogramming_equals`.
- The current default visible table order is:
  `numero_ssa`, `situacao`, `localizacao_codigo`, `setor_emissor`, `setor_executor`,
  `qtd_derivadas`, `descricao_ssa`, `semana_cadastro`, `solicitante`, `derivada_de`,
  `responsavel_programacao`, `responsavel_execucao`, `semana_programada`, `semana_executada`,
  `descricao_execucao`.
- `data_cadastro` remains a valid catalog column, but it is no longer visible by default.
- `derivada_de` is displayed as `Der. de`, uses tooltip `Derivada da SSA:`, and defaults to
  width 88 so an ordinary SSA number is not elided.

## Migrations

- Version 3 to 4: restores the default `quick_sector=IEE3` when a saved empty quick sector is the
  only active filter. Manual states with other filters keep their quick sector state.
- Version 10 to 11: migrates only exact old default visible column lists to the current default
  order, removes `data_cadastro` from default visibility, moves `derivada_de` after
  `solicitante`, and raises legacy default `derivada_de` width from 62 to 88. Manual column order
  and non-default widths remain user-owned.
- Version 11 to 12: removes `data_cadastro` from the legacy default visibility and places
  `semana_cadastro`, `solicitante`, and `derivada_de` in the current default order.
- Version 12 to 13: adds the optional `sam_refresh` object. Existing documents
  receive the canonical HTTPS base URL, scope `consulta`, interval 30000, empty
  local paths and sectors, and disabled feature and timer switches.
- Version 13 to 14: adds the `import_execution` object with `rows_per_chunk` (1 to 1000,
  default 1000) and `sqlite_busy_wait_ms` (0 to 3000 in steps of 5, default 3000). A missing
  or invalid value reads as the default (`UserPreferencesJsonCodec.cpp`,
  `readImportExecutionPreferences`).
