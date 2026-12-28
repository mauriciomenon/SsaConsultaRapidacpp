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
- `details_panel_width_percent`: optional integer (added for 0.9.104, no schema version change;
  2026-11-30 audit, item F5). 0 or a missing key keeps the fixed `details_panel_width`; 1 to 50
  makes the details area that share of the window ("Acompanhar a janela" in Preferencias >
  Detalhes). Values above 50 are read as 50 and negative values as 0
  (`ports::clampDetailsPanelWidthPercent`).
- `details_relations_shown`: optional boolean, default true (added 2026-12-01, lot E, no schema
  version change; recorded here on 2026-12-03, review of pull request 13). Whether the relations
  diagram of the details panel starts open. Collapsing it in the panel lasts only for the
  session and is not saved.
- `details_relations_below`: optional boolean, default false (same lot, no schema version
  change). Places the relations diagram below the fields instead of above them.
- `details_compact_fields`: optional boolean, default false (same lot, no schema version
  change). Lays the detail fields out in columns by the panel width. A value that is not a
  boolean keeps the default in the three keys. Since 2026-12-03 (owner item A01) the columns form
  a grid: every field takes one cell of the same width, a long text or a value with a line break
  takes the whole row, and every label has one width so the values of a column start at the same
  x.
  [2026-12-09] Since 2026-12-08 only the four long texts (Descricao SSA, Descricao Execucao,
  Justificativa, Parciais) take a whole row, in their place, and the cell before them stretches to
  the end of its row; a value with a line break keeps its cell (owner 2026-12-08 (item 14)). The
  label width is the widest label, never wrapped and with no 40% cap (owner 2026-12-08 (item 13)).
  The columns are the choice of `details_compact_columns` below. The standard mode did not change.
- `bottom_pane_height`: optional integer (added 2026-12-03, no schema version change). Height of
  the bottom pane of the main window (details and filters) left by dragging the handle under the
  table. 0, a negative value or a missing key keeps the pane following the window. A positive
  value is read between 200 and 2000 (`ports::clampBottomPaneHeight`). The layout bounds it so
  the table keeps its minimum height, without changing the saved value.
  [2026-12-20, P157 (9)] Also set in Preferencias > Aparencia ("Faixa de baixo": "Segue a janela"
  writes 0, "Fixa em px" the height shown; "Altura da faixa (px)" a height from 200 to the room the
  window leaves). Set there, it waits for "Aplicar" and "Descartar" puts it back, as
  `filters_visible`; still outside every section (no restore or import changes it).
- `filters_visible`: optional boolean, default true (added 2026-12-03, no schema version
  change). "Mostrar filtros" in the Exibir menu: whether the filter panel of the main window is
  shown. "Abrir filtros avancados" and "Filtrar coluna" set it back to true. In this key and in
  `bottom_pane_height`, a value of another type keeps the default and the key is named in the
  warning (P114 rule below).
- Optional keys added 2026-12-03 (owner, A25, A26, A32-A34; no schema version change):
  - `font_size`: "small" | "normal" | "large" | "larger". Default "normal". An unknown value
    reads as "normal"; a wrong type is named in ignoredKeys.
    [2026-12-20, P157 (13)] Fifth value "largest" (1.45 times the normal letter, "Muito grande"),
    no schema version change (still 14); a build before it reads "largest" as "normal".
  - `main_layout`: "today" | "a" | "b" (the split of the work area). Default "a". An unknown value
    reads as "a"; a wrong type is named in ignoredKeys.
    Correction 2026-12-08: `"b2"` was added on 2026-12-04 as a fourth valid value.
  - `details_compact_field_order`: list of field keys for the compact grid of the details panel.
    It is independent of `details_field_order` and reconciled the same way: unknown keys,
    duplicates, "id" and "valores_originais" are dropped, and the missing default fields are
    appended.
  - [2026-12-09] Optional keys added 2026-12-08, no schema version change (still 14):
    - `details_compact_columns`: integer, columns of the compact grid of the details panel. 2 or 3
      are kept; any other value, and a missing key, read as 0 = automatic (the panel width
      chooses, 1 to 3 columns) (`ports::normalizedDetailsCompactColumns`). Default 0. Owner
      2026-12-08 (item 11): "Automatico, 2 ou 3", only for the compact fields.
    - `details_hidden_fields` and `details_compact_hidden_fields`: lists of the field keys left
      unchecked in "Campos padrao" and "Campos compactos" (Preferencias > Detalhes). Every catalog
      column but `id` is valid; unknown and repeated keys and non-string entries are dropped and
      the list is written in catalog order (`ColumnCatalog::normalizedHiddenDetailsFields`).
      Empty or missing shows every field. They are kept apart from the two order lists, so hiding
      a field never moves it; the details window follows `details_hidden_fields`. The box per
      field is the coordinator's reading of the owner's item 15 note and of his message of
      2026-12-08, not an option he picked; keeping the hidden list apart from the order and the
      details window following the standard list are Claude choice, not asked to the owner.
    - A wrong type in any of the three is named in ignoredKeys (P114 rule below). The three belong
      to the `details` section, also inside `user_defaults` and `factory_defaults`.
  - `user_defaults` ("meu padrao"): an object keyed by section. Each value is an object with the
    keys of that section, read like the same keys at the top of the file. A section that is not
    an object, and each wrong-typed key inside one, is named in ignoredKeys (for example
    "user_defaults.appearance.theme"). Keys outside the section are ignored. Written only when at
    least one section was saved.
  - `factory_defaults`: the same shape, holding the code defaults. Written on every save, for
    reference only, never read or type-checked.
  - The file holds three blocks: the selected values (top-level keys), `user_defaults` and
    `factory_defaults`. Sections: appearance = theme, density, font_size, main_layout; details =
    details_visible, details_panel_width, details_panel_width_percent, details_relations_shown,
    details_relations_below, details_compact_fields, details_field_order,
    details_compact_field_order; table = page_size, visible_columns, sort_column_key,
    sort_ascending; advanced_filters = advanced_filter_hidden_cards; import = import_execution.
    A restore or an import never changes saved_filters, column_widths, sam_refresh, the filter
    state keys, bottom_pane_height or filters_visible.
    [2026-12-09] Since 2026-12-08 there are six sections: details has eleven keys (also
    details_compact_columns, details_hidden_fields, details_compact_hidden_fields);
    advanced_filters has two (see `column_filter_hidden_columns` below); the sixth, sam_browser =
    sam_page_mode, sam_zoom_percent, sam_column_width (`ports::kPreferenceSections` in
    `src/ports/IUserPreferencesStore.h`). The "Navegador do SAM" tab is owner 2026-12-08 (item
    17); a section of its own for its three options is Claude choice, not asked to the owner (X6
    recommendation 5).
    [2026-12-09] The window changed, the file did not: "Navegador do SAM" is now the top part of
    the "SAM" tab, above "Atualizacao do SAM", and "Restaurar tudo" sits in the "Outros" tab with
    "Importar planilhas" (owner 2026-12-09). The six sections and their keys are the same.
    [2026-12-13] Seven sections since 2026-12-08: the seventh, analytics = analytics_options, the
    Analises tab (owner 2026-12-08, items 18 and 19; `src/ports/IUserPreferencesStore.h:202-211`).
    analytics_options is an object with one integer per key of `ports::kAnalyticsOptions`
    (`src/ports/UserPreferenceDefaults.h:183`, 18 keys), always all of them; a missing,
    wrong-typed or out-of-range value reads as its default, and a wrong-typed one is named in
    ignoredKeys (`UserPreferencesJsonCodec.cpp:809-815`, was :782-788; the wrong-typed name comes from `appendWrongTypeKeys`, :737-753). In sam_browser, sam_column_width above
    is sam_column_percent since 2026-12-10 (bullet of 2026-12-10 in the sam_browser keys below).
    [2026-12-18] advanced_filters has four keys since P181 (3): also advanced_filter_card_order and
    column_filter_order (bullets of 2026-12-18 below), so "Restaurar padrao", "meu padrao" and
    "Descartar" of the section carry the two filter orders.
  - "Restaurar tudo" first copies the file beside itself as `<name>.backup-<yyyyMMdd-HHmmss>.json`,
    under the same lock file as a save; a copy that already exists is never overwritten. If the
    copy fails, or there is no file, nothing changes. Then the five sections take the code
    defaults and `user_defaults` is kept.
    Correction 2026-12-08 (P148 o1, 2026-12-04): when there is no saved preferences file yet,
    there is nothing to copy, so "Restaurar tudo" applies the program defaults and reports
    "Nenhuma preferencia salva; padrao do programa aplicado." (gui-behavior.md:192-194; [2026-12-13] now gui-behavior.md:265-270).
    [2026-12-09] "the five sections" above are six since 2026-12-08: "Restaurar tudo" also puts
    the page, the zoom and the column width of the SAM browser back to their defaults (Claude
    choice, not asked to the owner: a consequence of the sam_browser section, X6 recommendation
    5).
  - "Recuperar de arquivo" reads the file with this version's codec. It refuses a file that is
    unreadable, of a newer schema, or has any wrong-typed key, and then nothing changes.
    Otherwise it applies the five sections, and also the file's `user_defaults` when it has any.
    [2026-12-09] Six sections since 2026-12-08 (sam_browser included).
    [2026-12-13] Seven since 2026-12-08 (analytics included): "Restaurar tudo" and "Recuperar de
    arquivo" apply every section of `ports::kPreferenceSections`
    (`MainPreferenceFlowCoordinator.cpp:731`).
    [2026-12-24] "Recuperar de arquivo" also adds the user themes of the file that are missing
    here, before the sections, which may put one of them on screen (bullet of `user_themes` below).
- `details_field_order`: optional ordered list of column keys (added 2026-11-11, no schema
  version change). Order of the SSA fields in the details panel and in the details window; one
  list for both views, because both show the same field set. A field outside the list is shown
  after the listed ones, in record order.
- `advanced_filter_hidden_cards`: optional list of advanced filter card keys the user chose not
  to show (added 2026-11-12, no schema version change). One list for every search tab; it is a
  display preference and is not part of the filter state or of saved filters. Empty or missing
  shows every card.
- `column_filter_hidden_columns`: optional list of column keys whose per-column filter line the
  user chose not to show (added 2026-12-06, owner: "Campos..." on the per-column tab as on the
  advanced one; no schema version change). Same rules as `advanced_filter_hidden_cards`, and it
  belongs to the `advanced_filters` section with it (so that section now has two keys: the
  section list above, written before this key, names only the first).
  [correcao 2026-12-09: do dono e so o "Campos..." nos filtros por coluna como nos avancados; a
  secao `advanced_filters` onde a chave mora foi escolha do agente (Claude), nao do dono; fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:145 (D08)]
- [2026-12-18] `advanced_filter_card_order` and `column_filter_order`: optional ordered lists of
  the advanced filter cards and of the per-column filter lines, hidden ones included, in the order
  the user chose in Preferencias > Filtros avancados (owner 2026-12-09 and 2026-12-16, P181 (3):
  "reorganizar filtros avancados (a ordem deles) alem da opcao de exibir ou nao"; no schema
  version change). Both belong to the `advanced_filters` section, which now has four keys; the
  section holding them is a Claude choice, as for `column_filter_hidden_columns`. Empty or missing
  means the default order (`ColumnCatalog::advancedFilterCardKeys` and
  `ColumnCatalog::orderedFilterColumnKeys`).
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
  (Superseded in part, 2026-11-30 audit item F5: the accepted values are also `has`, SSAs with
  at least one derived SSA, and `closed`, SSAs whose derived SSAs are all closed;
  `src/domain/SsaDerivationMode.h`. An unknown value is read as `all`.)
- `only_reprogrammed`: boolean for reprogrammed-only filter.
- `saved_filters`: ordered array of named filter snapshots.
- [2026-12-09] `user_themes`: optional object, the themes of the user by name (owner 2026-12-09:
  "os temas hardcoded nao podem ser sobrescritos; se alterar as cores deve sempre oferecer para
  salvar"). No schema version change (still 14). Each entry is `{"base": <theme of the program>,
  "colors": {<palette key>: "#rrggbb"}}`: the theme it starts from and the colors it changes.
  Limits in `src/ports/UserPreferenceDefaults.h`: at most 50 themes, a name of 1 to 40 bytes, not
  the name of a theme of the program, without spaces at either end; the base is a theme of the
  program other than "system"; the palette keys are the 20 colors of a palette of `Theme.qml`
  (`kThemeColorKeys`). On reading, an entry or a color outside these rules is left out and the
  rest stays; an entry of another type is not named in the ignored keys (Claude choice, as
  `saved_filters` drops an entry without a name). `theme` may name one of these themes. Like
  `saved_filters`, no section holds the key: a restore, an import or "Descartar" never removes a
  theme, and "Salvar" in the colors box writes it at once, also while Preferencias is open (the
  other options there still wait for "Aplicar"). Two windows merge the object by theme name. [2026-12-13, owner: "porque e invalido se o usuario usa o programa? ... nao valida deixa dar merda e depois apaga"; replaces the Claude choice above, kept as written] A theme left out on reading, whole or in part (another type included), is named in the ignored keys as `user_themes.<name>`, so the startup notice tells the user, and it stays in the file: the store keeps only the themes read in its baseline (`JsonUserPreferencesStore::load`), so no save takes the others out (before, the next save deleted them). Saving through the program already refuses each rule above (`UiSettingsViewModel::saveUserTheme`); a theme it saved can still be left out after an update (a new theme of the program with its name, a base or a palette key taken out) or when two windows merge past 50 themes. Tests: `JsonPreferencesStoreTests.cpp`, "json preferences keep the user themes and leave out the invalid ones" and "json preferences keep in the file the user themes they cannot read". [2026-12-13 23h40, PR #18 review, owner "corrija tudo"] A theme read only in part and then edited by the user keeps in the file the colors and keys this version did not read: `user_themes` merges by theme and then by color (`JsonUserPreferencesStore.cpp`, `mergeEntries` with depth 2); a color the user takes out still leaves the file, and a `colors` value of another type is replaced by the colors the user saves. "Recuperar de arquivo" no longer refuses a file whose only ignored keys are `user_themes.<name>`: the rest is applied and the message ends with "Temas nao lidos: <names>." (Claude choice of wording; `MainPreferenceFlowCoordinator::finishRead` and `finishBackup`); any other ignored key still refuses the file. In the ignored key, a control character of the name shows as `?` and a name over 40 characters is cut with `...` (`ignoredThemeKey`), because the key reaches the startup notice and the log. Tests: "json preferences keep the unread colors of a user theme the user edits", "json preferences name an unread user theme without control characters or excess" (`JsonPreferencesStoreTests.cpp`) and `options_import_applies_a_file_with_an_unread_user_theme_and_names_it` (`PresentationSmokeTest.cpp`).
  [2026-12-24] Correction of "no section holds the key: a restore, an import or "Descartar" never
  removes a theme": still true, and since this date "Recuperar de arquivo" adds the themes of the
  file that are missing here (`UiSettingsViewModel::addUserThemes`). A theme with the same name stays
  as it is here. Past the 50 themes, the ones that do not fit are named in the same "Temas nao lidos"
  sentence of the message (Claude choice). "Restaurar" and "Descartar" do not add any. Tests:
  `options_import_adds_the_missing_user_themes` and
  `options_import_names_the_user_themes_over_the_limit` (`PresentationSmokeTest.cpp`).
- `sam_refresh`: optional object with the local SAM REST refresh settings:
  - `scrap_report_root`: local path to the `scrap_report` project.
  - `ca_file`: local path to the CA certificate file.
  - `base_url`: HTTPS SAM REST base URL without credentials, query, or fragment.
  - `executor_sectors`: comma-separated uppercase executor sectors.
  - `scope`: fixed to `consulta` in 0.9.2.
  - `interval_minutes`: integer from 1 to 30000.
  - `enabled`: master feature switch, false by default.
  - `auto_refresh_enabled`: persisted timer switch, false by default.
  - [2026-12-10] `interval_minutes` is 30 by default (owner, questionnaire P158 f, F2; it was
    30000 since commit 4bd33c7e). A saved interval is read as saved.
- `import_execution`: object added by schema 14 (see Migrations, 2026-11-30 audit item F5):
  - `rows_per_chunk`: integer from 1 to 1000, default 1000.
  - `sqlite_busy_wait_ms`: integer from 0 to 3000 in steps of 5, default 3000.
- [2026-12-09] Optional keys of the SAM browser, added 2026-12-08, no schema version change
  (still 14); section `sam_browser`:
  - `sam_page_mode`: "theme" | "light" | "dark", default "theme" (the page follows the theme of
    the program). A missing or unknown value reads as "theme"; a wrong type is named in
    ignoredKeys (`ports::isSamPageModeValid`).
  - `sam_zoom_percent`: integer, zoom of the SAM pages, 25 to 500 (`ports::clampSamZoomPercent`),
    default 100.
  - `sam_column_width`: integer, width of the SAM column of the main window. 0 (default), a
    negative value or a missing key is half of the window; a positive value is read between 480
    and 3840 (`ports::clampSamColumnWidth`).
  - Owner 2026-12-08 (item 17): a "Navegador do SAM" tab with the page (follow the theme, always
    light, always dark), the zoom and the column width, saved. Owner 2026-12-08 (item 19): a
    change on screen is saved and the Preferences show it: the contrast button and the zoom of the
    SAM bar and the drag of the SAM column write these keys. Claude choice, not asked to the
    owner: 0 = half of the window, the limits 25-500 and 480-3840, the contrast button writing the
    look opposite to the one on screen ("light" or "dark") (X6 recommendations 4 and 8).
  - In Preferencias > Navegador do SAM a step down from 480 gives 0 and a step up from 0 gives 480;
    a small width typed over a wider one becomes 480, the narrowest column; only a step down from
    480 goes to 0 (`UiSettingsViewModel::setSamColumnWidth`, changed 2026-12-09; Claude choice,
    not asked to the owner, X6 recommendation 8).
  - [2026-12-10] `sam_column_percent` replaces `sam_column_width` in the section `sam_browser`
    (owner: "0,50 corresponde a metade ... deixar faixa entre 30% e 70%"): integer, the share of
    the main window the SAM column takes, read between 30 and 70 (`ports::clampSamColumnPercent`),
    default 50; a wrong type keeps 50 and is named in ignoredKeys. A `sam_column_width` saved
    before has no share to map to: it is not read and not named; the file keeps it as written, as
    every key this version does not write (`JsonUserPreferencesStore`, merge on save). The two
    bullets above on `sam_column_width` stay as the record of 2026-12-08 and 2026-12-09.

## Rules

- Code defaults are the source of fallback.
- Runtime preferences override defaults only when valid.
- (Superseded in part by the P114 rule below, owner decision 2026-11-10; kept as written.)
  Invalid files must fail clearly at the persistence boundary. The desktop app
  does not start with in-memory defaults over an invalid file: it writes
  `Startup failed: <reason>` to `<config>/logs/ssa.log` and exits with code 2,
  leaving the file untouched for the user to fix or remove.
- P114 (owner decisions 2026-11-10 and 2026-11-25): an unreadable preferences file is moved
  aside as `<file>.invalido-<yyyyMMdd-HHmmss>` (`JsonUserPreferencesStore::setAsideUnreadable`),
  the app opens with the defaults and says so on screen with the reason and the kept file, so a
  later save never overwrites it. Only a file written by a newer schema version stays in place,
  and startup still fails with code 2 as above. If the move fails, startup fails too. A key whose
  value has another type than the one this version writes uses its default, and the app names
  the key in a warning (`UserPreferencesSnapshot::ignoredKeys`, never saved).
- Missing, non-integer, non-positive, and future schema versions are invalid.
- Preference and filter preset JSON files are limited to 1 MiB.
- [2026-12-24] A preferences file over 1 MiB is unreadable and is moved aside under the P114 rule
  above, whatever schema version it says: no version writes one that large. Before, the size check
  failed inside `setAsideUnreadable` too, the file stayed in place and the app did not open.
  (Review of pull request 25) The rule is for the file the app reads when it opens. A file over the
  limit chosen in "Recuperar de arquivo" is only refused and stays where it is
  (`JsonUserPreferencesStore::loadFile`).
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
- `column_filter_hidden_columns` is reconciled the same way against
  `ColumnCatalog::orderedFilterColumnKeys` (the per-column filter lines: every catalog column but
  `id` and the derived count, `situacao` first) and written in that order. A line with an active
  filter, or the line a column header asked to filter, is shown even when listed.
- [2026-12-18] `advanced_filter_card_order` and `column_filter_order` are reconciled on load and
  on save (`ColumnCatalog::normalizedAdvancedFilterCardOrder` and
  `normalizedColumnFilterOrder`): the known keys of the saved list come first, once each, in the
  saved order; unknown keys, repeated keys and non-string entries are dropped; the cards or lines
  missing from the list follow in default order, so a card added by a later version always shows.
  An order equal to the default is written as `[]`, so a later change of the default order reaches
  a user who never reordered. A value that is not a list reads as the default order and is named
  in `ignoredKeys`. Older builds ignore the keys.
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

Owner screen rules: all of them in docs/local/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
