# GUI Behavior Contract

## Main Surface

- Toolbar with SAM, refresh, and cancel actions.
- Menus or command surfaces for import, rescan, derivadas, export, database maintenance, settings,
  help, and folder opening must call view model commands backed by ports.
- General search row with apply, clear, page navigation, and page size.
- A simple undo action before the search input, plus a Filters menu for undoing
  multiple levels and copying the textual history.
- Filter panel with `SCA/SES/STE` exclusion, quick executor, column filter, emission and
  execution week ranges, derivation mode, and reprogramming filter.
- Table with the current SQL page only.
- Table header labels and widths come from `ColumnCatalog`.
- Header width edits are applied through `ColumnSettingsModel`, persisted by column key, and do not
  reload the SQL page.
- Header click sorts by that column and cycles ascending, descending, then no explicit sort.
  [2026-12-28] The sorted column draws the up or down chevron of the icon set right after its title
  (owner 2026-12-28; it was "^" or "v"); a cut title leaves it room.
- Sorting by column `numero_ssa` applies status-last ordering before SSA ordering by design.
  Owner 2026-11-24: status-last moves the closed statuses `SCA`, `SCC`, `SES` and `STE` to the
  end, as the Python GUI does since 2026-10-23; before, only `STE` moved.
  [2026-12-17, owner: "ordenar por reprogramacoes nao listou corretamente"] Sorting by any other
  column puts empty values (NULL) last in both directions and orders equal values by `numero_ssa`
  in the same direction, so pages neither repeat nor skip rows. Columns whose numbers are kept as
  the SAM text (`ColumnCatalog::isNumericTextColumn`: hours and TPE/TEX/TPO totals, partial count)
  sort by numeric value, in the grid and in the value lists of the filters. The stored text is not
  changed. The duration texts (`tempo_disponivel`, `tempo_total`, `tempo_excedido`) still sort as
  text (`docs/local/RECOVERY_BACKLOG.md` P197). [Update 2026-12-17 23h5x, P197] They now sort by their minutes:
  `domain::samDurationMinutes` reads "2a, 10m, 24d 7h : 28mi" and ISO "P7M8DT10H58M" (a year 365
  days, a month 30, only as a sort key), through the SQL function `ssa_duration_minutes` every
  `SqliteConnection` registers; another text ("Fora de Prazo") sorts with the empty ones; since
  2026-12-28 in the value lists of the filters too.
- Header right-click exposes column filter focus, hide-current-column, and column selector actions.
- The column selector is parented to `Overlay.overlay`, right-aligned to the
  actual menu item that opened it, and clamped on both axes. Position and size
  are recalculated together while the popup remains visible during resize.
- Details panel for the selected SSA. [2026-12-28] It shows the whole record, as the details window
  does, whatever columns the table shows (owner 2026-12-28): a page carries every column of the
  table plus `qtd_derivadas` and `acao_pendente` (`SqlQueryBuilder::build`). The field order and the
  hidden fields of Preferencias > Detalhes still apply.
- Preferences dialog with theme selection, visual density, visible column selection, column width
  editing, select all, defaults reset, detail panel visibility, detail panel width, local column
  filtering, apply, and close actions.
- The round theme button beside Preferences opens the theme dialog (apply or cancel),
  like the Python "Tema" button. A click never switches or persists the theme by itself.
- Status bar with loading, error, and row/page information.
- Help and About dialogs loaded only while open. About displays the runtime
  application version derived from `PROJECT_VERSION`.
- A FileDialog for selecting another SQLite database and a SAM refresh settings
  dialog backed by view-model commands.

### Table gestures, checkable menu entries and Preferences window (owner 2026-12-02, 0.9.107)

[correcao 2026-12-09: o pedido de gestos da tabela e do dono (2026-12-02); quais cliques fazem o que
(duplo clique so na celula do numero, clique em "derivada de" na aba do programa, menu SAM) foi
escolha do agente (Claude), nao do dono, tomada sem perguntar (docs/handoff/historico/round-status-ate-2026-12-14.md:1036-1041 (was ROUND_STATUS.md:1067-1072), was :1059-1064, :1048-1053, :1033-1038); fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:665 (D45)]

Added on 2026-12-03; the lines above stay as they were written.

- SSA number cell of the table: a left click copies the number and opens nothing (until 0.9.106
  it opened the SSA in the system browser). A double click on the number opens the SSA in a SAM
  tab inside the program; a double click on any other cell still opens the details window.
  Correction 2026-12-03 (review of pull request 13): the "derivada de" link and the derived
  count act on the single click and ignore the double click, so "any other cell" leaves those
  two out; and only the left button counts as a double click (a second right press belongs to
  the cell menu).
- Right click on any cell of a row: "Abrir SSA no programa" (SAM tab) and "Abrir SSA no
  navegador externo" (system browser). In builds without the SAM tabs (no Qt WebEngine: macOS,
  MinGW) the menu keeps the single entry "Abrir SAM", the double click opens the system browser
  and nothing else changes.
  Correction 2026-12-08 (P136): CMake enables Qt WebEngine on macOS too (`MSVC OR UNIX`, green
  arm64 CI with WebEngine and `tst_SamArea`; opening a SAM tab inside `.app` on a real Mac is
  still pending). Builds without Qt WebEngine (such as MinGW) keep the single browser entry.
- Correction 2026-12-03 (owner items A18-A20): the two entries are now "Abrir no SAM" and "Abrir
  no SAM (navegador)". The cell menu opens with "Abrir no SAM", "Abrir no SAM (navegador)" and
  "Abrir tela de detalhes", then "Filtrar igual" and "Filtrar diferente" (the text no longer
  shows the value, which was cut on long cells; the filter still uses the whole cell value), then
  the four copy entries and "Alterar colunas visiveis". Without the SAM tabs the single entry is
  still "Abrir SAM". objectNames and action ids did not change.
- Opening inside the program is the default wherever the table opens an SSA, the "derivada de"
  link included. The SAM menu and the toolbar are unchanged.
- Checkable menu entries ("Mostrar detalhes" in Exibir, "Atualizacao automatica" in SAM) start
  their label where the plain entries start and draw the check box at the right edge of the row,
  in the colors of the menu.
- Preferences window: six tabs, each as wide as its own title; the window is centered once and
  then stays where the user puts it (resizing does not move it); it does not ask for a minimize
  button, because it is modal (Windows draws the button disabled beside maximize); the label and control columns start at the left of each card; every tab
  sits in a card with `Theme.cardPadding`; Tema and Densidade are as wide as their longest choice
  and Densidade lists "Compacta", "Normal" and "Confortavel" (stored values unchanged); the
  column width box shows the four digits of the widest width.
- Views inside hidden containers hold no rows (P144): the "Erros e avisos" list of the import
  window while the log covers it, the relations diagram while collapsed and the saved filter
  menus while closed. The table is told that its headers changed only when they did.

### Bottom pane height and "Mostrar filtros" (owner 2026-12-03)

Added on 2026-12-03; the lines above stay as they were written.

- Bottom pane (details and filters) of the main window: until the user drags the handle under
  the table, its height follows the window (`Theme.bottomPaneHeight`: 34% of the window height,
  between 280 and 380). A drag saves the height it leaves (`bottom_pane_height`) and the pane
  opens with it the next time. A click on the handle that moves nothing saves nothing. A saved
  height that would leave the table under its minimum (200 up to a window 820 high, 280 above)
  is shown bounded; the saved value stays and comes back when the window grows. There is no
  control yet that returns to the height that follows the window: removing the key or saving 0
  does it.
- Exibir menu: "Mostrar filtros", checkable like "Mostrar detalhes" and right under it, saved as
  `filters_visible`. With the filters hidden the details take the whole row; with the details
  hidden too the bottom pane goes away and the table takes its height. "Abrir filtros avancados"
  (menu Filtros) and "Filtrar coluna" (table header menu) show the filters again. With a SAM tab
  open nothing changes: the SAM column already takes the place of the filters.

### Interface wave of 2026-12-03 (owner items A01-A35, approved mockups)

[correcao 2026-12-09: "approved mockups" vale so para o MOCKUP 1 e o das areas; o MOCKUP 2
(Preferencias) e o MOCKUP 3 (campos compactos e caixa de relacoes) nunca foram feitos e A01 e A25
entraram direto no codigo, escolha do agente (Claude), nao do dono; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:146 (D09)]

Added on 2026-12-03; the lines above stay as they were written and this list says what changed.

- [2026-12-10 23h, external audits] "Arquivo > Carregar dados" also counts the stage cards
  again, once, with the filters of the page it brings; every count logs its time ("Stage
  indicators counted in N ms"). Analises: a database another program holds at startup leaves the
  analytics to be prepared again when the Analises menu opens (never closed for the session);
  "Cancelar tudo" and the exit stop that wait, and a stopped preparation also runs again from the
  menu. Preferencias: the window is 800 px wide at the letters Pequena and Normal, 920 at Grande and
  1040 at Maior (owner: "certificar que existem limites, e eles sao razoaveis"), never wider or
  taller than the work area less `Theme.windowEdgeMargin` on each side, except that it is never
  narrower than 800 px (on a work area under 848 px it fills it, as before; Claude choice). Esc
  still closes it without a message (P158 J1).
- [2026-12-10] Menus: "Preferencias" now sits left of "Ajuda", and "Ajuda" is the last entry
  again (owner: "corrija deixando na esquerda de ajuda"). The theme window ("Personalizar tema")
  opens at the size of its content. The stage cards count again when the day changes with the
  program open and after every data refresh request. The item below keeps its 2026-12-03 wording.
- Menus (A05-A07): "Preferencias" is an entry of its own in the menu bar, right of "Ajuda", with
  no menu; one click opens the window (on the native macOS menu bar an entry without a menu is
  not documented by Qt: the "Preferencias" button of the search bar stays there). Exibir lists,
  in order: "Exibir/Ocultar Detalhes das SSAs", "Exibir/Ocultar Filtros" (off while a SAM tab is
  in front), "Janela de detalhes (grafo)", "Abrir SAM no programa" (moved from the SAM menu; only
  in builds with the SAM tabs) and "Abrir pesquisa em nova aba" (moved from Arquivo). The
  show/hide entries have no check box and say what a click does, so of the checkable entries
  above only "Atualizacao automatica" stays. Note 2026-12-16 (P177 (3)-(4), owner): the entries read
  "Exibir/Ocultar detalhes das SSAs" and "Exibir/Ocultar filtros" (only the first letter in capitals,
  as the other menu texts), and "Compactar DB" of Manutencao reads "Compactar banco". "Filtrar coluna" with a SAM tab in front closes the
  SAM column and shows the filters.
  [2026-12-17, owner items a, b, e, f, g, h, i] Every menu of the application uses `AppMenu.qml`:
  its width is the larger of the style background width and the widest item plus menu paddings,
  capped at half the window width (items past the cap elide). Importacao: "Atualizar dados" reads
  "Importar planilhas novas"; "Reescaneamento completo" reads "Reimportar tudo (recria o banco)"
  and opens a confirmation dialog ("Reimportar tudo" / "Cancelar") before running `rescanFull()`.
  Manutencao: its copies of "Atualizar dados", "Reescaneamento completo" and "Contar referencias
  orfas" are removed (they stay in Importacao only); "Compactar banco" opens a confirmation dialog
  ("Compactar" / "Cancelar") before running `compactDatabase()`; "Cancelar consulta" reads
  "Cancelar tudo". SAM: while `samRefreshEnabled` is false, "Atualizar agora" reads "Atualizar
  agora (desligado em Preferencias > SAM)" and stays disabled; the "Atualizacao automatica" check
  item is removed from the SAM menu (the switch stays in Preferencias > SAM and in the "Atualizacao
  SAM" window). Filtros (menu bar and `SavedFilterControls.qml` menu): "Salvar preferencias" is
  removed because preferences save automatically. (Confirmation dialog width 500 px follows
  `forceShutdownDialog`: Claude choice, not asked to the owner.)
- [2026-12-20, P151 (26), UI rule 32] Closing the program: when the final save of the options
  fails, the window stays open and `forceShutdownDialog` asks "Preferencias nao gravadas": "Tentar
  de novo" writes the same options again, "Fechar sem gravar" closes without them. The message
  names no file or error code (`PreferenceLifecycleTest`, safe message). Before, the failure went
  only to the log and the window closed. `MainViewModel::finalPreferencesSaveFailed` holds
  `checkShutdownReady`; a close by the title bar opens the question again. Wording and one box for
  both questions are Claude choices, not asked to the owner. Tests:
  `failed_final_save_waits_for_retry_or_close`,
  `main_shutdown_waits_for_the_answer_to_a_failed_final_save` (`PreferenceLifecycleTest.cpp`).
- Search tabs (A12-A14): browser-style tabs with the close mark inside each tab (hint "Fechar
  aba", like the SAM tabs, same spacing); "Pesquisa atual" has none. What works on a search tab
  and what stays off is listed in `docs/contracts/frozen-search.md`; exporting a tab writes its
  own rows.
- Search bar (A08-A11): "+ Aba" right of the theme button; the same gap on both sides of
  "xx/xx SSAs"; applied filters in `Theme.chipFontSize` with one chip or many; their scroll bar
  shows only when they overflow, and without it the bar gives that room back to the table;
  "Filtros" centered in its box; "Preferencias" and "+ Aba" as secondary buttons and the theme
  button as an icon box with a sample of the theme color (gallery section 4).
- "Alterar colunas visiveis" (A21) is a window of its own: native close button, centered over the
  main window on every opening, non modal, Esc closes it, and closing without "Aplicar" discards
  the staged columns as the popup did. "Restaurar padrao" and "Reverter" are icon buttons; no
  "Colunas" heading (the title bar names the window). Opening Preferences closes it first.
  [2026-12-28] So does a search tab that opens or closes (`Main.qml`, `onEntriesChanged`): the
  window never goes on with the columns of another tab. A click on the tab already in front leaves
  it open.
  [2026-12-09] Since 2026-12-08 "Restaurar padrao" of this window, of Preferencias > Tabela and of
  the two field lists of Preferencias > Detalhes asks first: "Restaurar o padrao desta lista?"
  with "Cancelar" and "Restaurar"; only "Restaurar" resets the list (owner 2026-12-08 (item 21);
  `RestoreListConfirm.qml`). "Cancelar" first and "Restaurar" at the corner, without the danger
  color, and the Detalhes lists showing every field again on a reset: Claude choice, not asked
  to the owner (X6 recommendation 7, X5).
- Icon buttons (A15-A17): the one-character buttons of the advanced filters, the pager, the
  sector retry and the saved filter, and the copy/PNG buttons of the transitions diagram and of
  the details window graph are `IconButton`s with a short hint; the accessible name keeps the
  filter name. A drawing alone is shown even when a text is given with it.
  [2026-12-09] The arrows of a number box, the up and down buttons of the column list and the
  arrow between two relations are chevron drawings of the icon set, never letters; in the column
  list they are small icon buttons with the hints Subir and Descer and the accessible names Mover
  coluna para cima / para baixo. (Owner 2026-12-08 (item 15, note): up/down buttons and side
  arrows in the SVG standard and its size; the number box and the relation arrow under the same
  rule: Claude choice, not asked to the owner.)
  [note 2026-12-09 07:14] The relation arrow went back to the text "->" of 9f66ac28: the drawing
  moved 3524 pixels of the normal details, and the owner's rule is that the normal mode does not
  change (questionnaire of 2026-12-08, Q11). Claude choice, to the owner in questionnaire 2.
- Details (A01-A04): no "Relacoes (n)" header; the graph button, the relation pager and a
  show/hide button sit inside the relations box at its top right corner; collapsed, the box keeps
  only that row. [2026-12-27] Expanded, the pager is in a second line below the buttons (owner 2026-12-26).
  Compact fields form a grid with one label width.
  [2026-12-09] Compact fields since 2026-12-08 (the standard mode did not change): the columns are
  the choice of Preferencias > Detalhes, box "Colunas" (Automatico, 2, 3; automatic = as many
  smallest cells as fit, 1 to 3) (owner 2026-12-08 (item 11)); every label has the width of the
  widest label and never wraps (owner 2026-12-08 (item 13)); vertical and horizontal lines in the
  soft border color, the horizontal one continuous from edge to edge (owner 2026-12-08 (item
  12)); a long text takes a whole row in its place and the cell before it stretches to the end of
  its row (owner 2026-12-08 (item 14)); a hidden field does not change the order. Claude
  recommendation, pending owner questionnaire F2-Q1 to F2-Q4: the labels measured are those of
  every field a record can show, the floor of the value width, one column in a narrow panel, and
  the last cell stretching too. The label column is measured with the font the label really
  draws and measures again when the label size changes (2026-12-09; Claude choice, not asked to
  the owner). [2026-12-13] F2-Q1 to F2-Q4 still open with the owner: docs/local/RECOVERY_BACKLOG.md P162.
  [2026-12-28] The 2 or 3 chosen columns hold while each cell shows an SSA number on one line beside
  its label; a narrower panel gets fewer columns (owner 2026-12-28).
- SAM bar (gallery section 7): back, forward, reload, zoom out, zoom in, downloads and open in
  the browser are icon buttons with hints; the zoom percent is a label that still returns to
  100% on a click; the downloads count sits beside its button in muted micro text and hides at
  zero ("Downloads (n)" above names that button). The zoom hints no longer show the shortcuts;
  the shortcuts did not change.
- Font size (A25): one option moves the whole family of font sizes (`Theme.fontSize`, bound to
  `vm.ui.fontSize`); the smallest size is 11 px.
  [2026-12-19, P157 (13)] The SSA table follows it too (before, only the density moved it): text =
  density size (12/13/14) x `Theme.fontScale`, at least 11 px; row and title heights = density
  height x `Theme.fontGrowth` (the scale, never below 1); a column at its default width is widened by
  `Theme.fontGrowth` (`Theme.columnDisplayWidth`), a width the user set stays, and the width box of
  Preferencias > Tabela shows the width the table shows. The "f" mark of a filtered column is at
  least 11 px (it was 9 px at the compact density). At "normal" nothing changes.
  [2026-12-28] Every text follows it: the menus and the texts with no size of their own take
  `Theme.fontSizeBody` from the font of the four `ApplicationWindow`s (`Main`, details, analytics,
  import report); the texts of the other windows (Ajuda, log, columns, themes, field lists) name it.
- [2026-12-28] The text selected in a field reads at 4.5 or more against its mark in every theme
  (`AppTextField.qml`, `AppSpinBox.qml`); it was light on light in most of them. "Salvar filtro" has
  the colors of the theme and "Cancelar" / "Salvar", as the other questions.
  [2026-12-20, P157 (13), owner "e logico que sim" to the recommendation] A fifth step,
  "largest" ("Muito grande", 1.45; its name is a Claude choice, not asked to the owner), one above
  "larger"; none below "small" (the 11 px floor leaves almost nothing to shrink). The Preferencias
  window is 1160 px at it, capped by the screen.
- [2026-12-20, P157 (9), owner "e logico que sim"] Options that changed only on the screen now
  also have their place in Preferencias (UI rule 48):
  - Aparencia, under the screen split: "Faixa de baixo" ("Segue a janela" or "Fixa em px") and
    "Altura da faixa (px)", the height a drag of the band handle saves (`bottom_pane_height`), in
    the form of "Largura dos detalhes" (UI rule 19; no 0 that means "follows", UI rule 94). The
    number shows the height of the band now, also while it follows the window; from 200 to the
    room the window leaves the band. Both are off with the details at the right ("b", "b2"),
    where no height is kept. Set there, the height waits for "Aplicar" like "Filtros".
  - Tabela, above the column list: "Ordenar por" (every display column by its whole name) and
    "Ordem" (Crescente, Decrescente), each box as wide as its longest choice: the sort of the header click,
    applied at once and put back by "Descartar", like "Linhas por pagina". With no sort chosen
    the table shows the SSA number descending, and the boxes show that.
  - Aparencia, colors box: "Renomear" (to the name typed beside the buttons; off while colors are
    typed and not saved) and "Apagar" (asks first, with the question of "Restaurar padrao") for a
    theme of the user on screen. Renamed, the screen keeps it under the new name; deleted, the
    screen takes the theme of the program it was made from. The theme Preferencias opened with
    and "meu padrao" follow, and the file is written at once, as for "Salvar". The name box and
    the five buttons now sit in a row of their own under "Cores do tema" and its message, still at
    the right (in one row they passed the box by 44 px at the normal letter). Placement of the
    rows and the names of the choices are Claude choices, not asked to the owner.
- Owner 2026-12-04, search bar (added; the "Search bar" line above stays as written): the search
  field and the applied filters bar have one height (`barHeight` of `SearchAndPager.qml`). The
  search is the only filled box (accent border while typing, placeholder "Buscar"); the applied
  filters bar has no fill and shows a frame only while something is applied. Undo, clear and
  apply of the search, the clear-all button of the applied filters, "Importar XLSX" and
  "Preferencias" are `IconButton`s with hints (drawings `undo`, `backspace`, `enter`, `close`,
  `download`, `settings`); "+ Aba" stays a text button as tall as them. A tag of the applied
  filters is as wide as its text, with the small close drawing right after the text (the tags no
  longer stretch to fill the bar). The current week uses the font of the SSA count and has the
  hint "Semana atual"; the search, the week, the count and the import button stand
  `Theme.spacingLg` (16 px) apart.
- Owner 2026-12-04, main window: every split view handle is `SplitBar.qml`, a bar a shade darker
  than the window with a lighter middle line (`Theme.splitHandle`, `Theme.splitHandleSheen`),
  accent colors while hovered or dragged. Beside the details column (splits "b" and "b2") the
  table keeps `Theme.gap` from the handle, as the blocks under it. In split "b" the filters band
  is `Theme.filterBandHeight` plus one table row. "Campos..." of the advanced filters has the
  height and the font of the state buttons, centered on the tabs line. A click on a handle beside
  the details, with no drag, saves no width; "Ocultar Filtros" also hides the filters of the right
  column in split "b2".
  Owner 2026-12-17: the accent colors were too strong; hovered or dragged, the bar takes the
  discreet tone of the scroll bar handle when the mouse is over it (palette.mid at 0.75), with no
  change of size.
- Owner 2026-12-04, advanced filter cards (added; the one-line card lines above stay as written):
  no label column. The first box of a card (`FilterNameBox.qml`) shows the field name in the muted
  placeholder color: whole when it fits unelided, else its short form (`labelShort` of the column
  catalog, "Reprog." for "Reprogramacoes"). The box no longer shows "Valor" nor the applied value;
  an applied filter gives it the accent fill and the strong accent border of an included state
  button, and its tooltip shows the whole name and, under it, the applied value. The grid keeps in
  every card the room of the widest short name. The week cards keep the short name ("Emissao",
  "Execucao") before their "De"/"Ate" fields, which take the same applied look one by one.
  [2026-12-09] The filter name box shows the whole name when it fits between its paddings, else
  the short form, and asks for the width of its short form (the paddings are no longer counted
  twice: owner 2026-12-08 (item 7), "vale para todas").
  [2026-12-17] Owner decision (questionnaire answer, 17h2x): an applied `FilterNameBox` is marked by
  the accent border only, with the background and text of the free boxes. Not implemented yet
  (`docs/local/RECOVERY_BACKLOG.md` P193): the box keeps the accent fill described above until then, and the
  change must measure the border contrast in every theme and keep focus and applied apart (in
  `kanagawa-dragon` `accent` and `accentStrong` are the same color).
  [2026-12-18] Implemented (`d8b4782e`): an applied `FilterNameBox`, and an applied week bound of
  `AdvancedWeekRangeCard`, keep the fill and text of a free box (`panelRaised`, or `rowAlt` when
  disabled; muted text in the name box) and get the `accentStrong` border at
  `Theme.appliedBorderWidth` (2 px); focus keeps the 1 px `accent` border (`Theme.borderWidth`),
  so the width tells them apart in the 18 themes where `accent` equals `accentStrong`. Measured
  border contrast against `panelRaised`: at least 3:1 in all 39 themes once the ayu-light
  `accentStrong` went from #5d92b8 (2.63:1) to #5687ab (3.03:1). The text does not move when a
  filter is applied (the border is drawn inside the box; paddings unchanged).

### Preferences window in seven tabs (owner 2026-12-03, A22-A34)

Added on 2026-12-03; the Preferences lines above stay as they were written.

- Every opening centers the window on the work area of the main window's screen; moved by hand it
  stays until closed; resizing does not move it.
- Seven tabs: Aparencia, Detalhes, Tabela, Filtros avancados, Importar planilhas, Atualizacao SAM,
  Padroes globais; the first six keep their index. Titles and labels in `fontSizeLabel`, controls
  in `fontSizeBody`; the label/control grid sits at the left and the lists fill the card.
  [2026-12-09] Eight tabs since 2026-12-08: "Navegador do SAM" is the seventh, between "Atualizacao
  SAM" and "Padroes globais" (the tab: owner 2026-12-08 (item 17); its place, and the side
  padding of the tab titles cut from `Theme.cardGap` to `Theme.spacingSm` so the eight titles fit
  the smallest window: Claude choice, not asked to the owner, X6 recommendations 2 and 3). A check
  box shows its text in `fontSizeBody` and its box on a whole pixel (Claude choice, not asked to
  the owner, to follow "controls in `fontSizeBody`" above). The text of a combo box has no padding
  of its own: it is centered between the left padding and the arrow, and the box keeps its width
  (owner 2026-12-08 (item 7)).
- Aparencia: Tema, Densidade, Tamanho da fonte (Pequena/Normal/Grande/Maior = small/normal/large/
  larger) and the theme list beside its colors. "Personalizar tema..." is gone; the theme button
  of the main window still opens the theme window with OK/Cancelar.
- Detalhes: the field order list is inside the tab; "Campos padrao" / "Campos compactos" chooses
  which order it edits (the compact grid of the panel has its own order, A26; the details window
  keeps the standard one).
- Filtros avancados: no explanatory sentence; a "Todos" box replaces "Mostrar todos" (the filter
  panel popup keeps its button).
  [2026-12-18] Owner 2026-12-09 and 2026-12-16 (P181 (3)): both lists of this tab ("Por coluna" and
  "Avancados") also set the order of the per-column lines and of the advanced cards of the filter
  panel. Each entry is the row of Preferencias > Tabela (`OrderableListRow.qml`: check box, drag
  handle, arrows; `Theme.listRowHeight`), without the row lines and the zebra, in two columns filled
  top to bottom; up/down and drag move by key, hidden entries included; "Restaurar padrao" asks
  (`RestoreListConfirm`) and brings back the default order with every entry shown. The "Campos"
  popup of the filter panel keeps its check boxes. "Por coluna" went from three columns to two (the
  handle and the arrows do not fit three in the tab width; Claude reading of the owner's "adotar o
  layout de duas colunas", the order of 2026-12-09 allowed three there). Keys:
  preferences-schema.md, `advanced_filter_card_order` and `column_filter_order`.
- [2026-12-18] Tabela (owner 2026-12-16, P181 (2), "linhas por pagina ... deve diminuir"): "Linhas
  por pagina" with its box sits on the right of the column search field, in the same row, the box
  at the width its values need (no longer `Theme.settingsNumberWidth`); the column selector popup
  keeps its search field alone in the row.
- Importar planilhas: the default beside each box, the explanation on hover.
- Each option tab ends with "Salvar meu padrao", "Usar meu padrao" (enabled only with a saved user
  default) and "Usar padrao do programa", with the last message under them.
  Owner 2026-12-04 (P148 o8): the labels are now "Salvar como padrao do usuario", "Aplicar padrao
  do usuario" and "Aplicar padrao do programa", and the messages say "padrao do usuario" ("Padrao
  do usuario salvo", "Padrao do usuario aplicado", "Nenhum padrao do usuario salvo nesta secao").
  [2026-12-09] "Padrao do usuario aplicado" and "Nenhum padrao do usuario salvo nesta secao" no
  longer exist: the four per-section default functions left without a caller were removed (owner
  2026-12-08 (item 25)); "Carregar padrao" says "Padrao do usuario carregado".
- Owner 2026-12-04 (P148 o10): the Tabela tab acts on the search tab on screen. Saving keeps the
  column list as the tab shows it (applied or not) with the page size and sort of that search
  tab; applying a default on a search tab changes that tab only, and the current search and the
  saved options keep theirs. On the current search it works as before.
  [2026-12-28] Preferencias opened on a search tab: every save, also the one at the exit, writes the
  table of the current search, and "Descartar" gives the table back to the tab of the opening, in
  front or not (`MainPreferenceFlowCoordinator`, `editedTab_`).
- Padroes globais: a warning in the danger color; "Restaurar tudo..." asks first in a confirmation
  inside the window, copies the options file and restores the five sections; "Recuperar de
  arquivo..." reads a JSON options file (schema: preferences-schema.md).
  [2026-12-09] Six sections since 2026-12-08: "Restaurar tudo" also puts the page, the zoom and the
  column width of the SAM browser back to their defaults (Claude choice, not asked to the owner,
  X6 recommendation 5; preferences-schema.md, section sam_browser).
  [2026-12-13] Seven sections since 2026-12-08: the seventh is analytics = `analytics_options`, the
  Analises tab (owner 2026-12-08, item 18; `ports::kPreferenceSections`,
  `src/ports/IUserPreferencesStore.h:202-211`). "Restaurar tudo" and "Recuperar de arquivo" apply
  every section of that list (`MainPreferenceFlowCoordinator.cpp:731`); the lines above stay as
  written.
- Owner 2026-12-04 (P148 o1, o2, o7): the copy and the reading of a file run on a worker, never on
  the GUI thread; the sections change when they are done, and a second request meanwhile only
  says "Aguarde: a operacao anterior ainda esta em andamento". The options on screen are saved
  before the copy, so it holds the last change. [2026-12-28] The changes of an open Preferencias
  that still wait for "Aplicar" are not among them, and a save that fails stops the restore.
  Without an options file "Restaurar tudo" has
  nothing to copy, applies the program defaults and says "Nenhuma preferencia salva; padrao do
  programa aplicado."

Added on 2026-12-07 (owner questionnaire, items 3 and 4); the lines above stay as written.

[correcao 2026-12-09: dos itens 3 e 4 sao do dono as abas ate o fim, "Divisao da tela" e "Filtros"
em Aparencia, so a caixa do Tema, aplicar ou descartar, salvar e carregar o padrao do usuario e
restaurar o padrao a parte com aviso; o rascunho mostrado na hora, o rodape unico, a retirada da
barra de padrao por aba e "Restaurar tudo" que sobrevive ao fechar foram escolha do agente (Claude),
nao do dono; fonte: .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:142
(D05)]

- The tabs reach the end of the bar: each one is its title plus an equal share of the free width
  (the last takes the rounding rest). The bar takes the width it is given; the window does not
  widen.
- Aparencia: the theme is chosen in the "Tema" box only (the theme list is gone from this tab; the
  theme window keeps it). "Divisao da tela" (the four names of the Exibir menu) and "Filtros" with
  an "Exibir" box are rows of the grid, on `vm.ui.mainLayout` and `vm.ui.filtersVisible`.
- The per-tab default bar is gone, and so are "Aplicar colunas", "Reverter colunas" and "Fechar".
  One footer: "Salvar como padrao" (every section as the user's default, the Tabela list as it
  shows), "Carregar padrao" (enabled with a saved default; every saved section, the Tabela one on
  the search tab on screen), the last message, "Descartar" and "Aplicar".
- Each change shows at once as a draft. "Aplicar" applies the column list and closes; "Descartar"
  and the window close put back every section and the "Filtros" switch as they were at the
  opening (the table only when it changed, since it loads the first page again). A restore or an
  import of Padroes globais had its own confirmation and stays.
- The program default is only "Restaurar tudo..." of Padroes globais, behind its confirmation; the
  result message shows in the footer.

Added later on 2026-12-07 (external review of the round); the lines above stay as written.

[correcao 2026-12-09: "external review" = revisores de IA (agy, omp e opencode na rodada 2; agy, omp
e pi na rodada 3); as correcoes abaixo foram aplicadas pelo agente (Claude) sem aprovacao do dono
item a item, foi escolha do agente (Claude), nao do dono; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:143 (D06) e
.clawness/work/review_2026-12-08/fable_G1_auditoria_decisoes_codigo_2026-12-08.md:62]

- "Descartar" also puts back the options of the SAM tab. A close with nothing changed applies and
  saves nothing. "Carregar padrao" puts every saved section on screen in one pass.
- The "Filtros" switch is in no section (preferences-schema.md: a restore or an import never
  changes `filters_visible`): "Descartar" puts it back; "Salvar como padrao", "Carregar padrao" and
  "Restaurar tudo" leave it.
- The footer message is one line, so the footer keeps the height of its buttons; a cut message
  shows whole under the mouse.
- Status bar (owner general rule): the busy indicator and the loading message show only after about
  1 s of loading; a quicker load keeps the last message. Another search tab in front shows its own
  message, and a load already running there, or when the bar is created, counts its 1 s anew.
  [2026-12-28] A message wider than the bar shows its start, and whole under the mouse.
- [2026-12-28] A chart with no data (`available: false`) has its title at the top and the reason
  once, in the middle of its card (`AnalyticsChartSnapshot.qml`).
- Windows only: native text rendering (owner questionnaire item 1); Linux and macOS keep the Qt
  default.
  [correcao 2026-12-09: o texto nativo so no Windows foi escolha do agente (Claude), nao do dono
  (ver a correcao logo abaixo); fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:138 (D01)]
  Correction 2026-12-07 23h: "owner questionnaire item 1" above is wrong. The owner made no choice
  (answer: check Linux and macOS before deciding); the native text was the developer's choice, it
  cuts "Campos..." (P155), and the decision stays open (RECOVERY_BACKLOG P154 item 1, P155).
  [correcao 2026-12-09: "developer" acima = o agente de IA (Claude); foi escolha do agente
  (Claude), nao do dono; fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:139 (D02)]
  Correction 2026-12-08 (owner "reverter"): Windows native text rendering was reverted in
  `app/desktop/main.cpp`; Windows, Linux and macOS all use the Qt default text rendering.

Added on 2026-12-09 (owner message of 2026-12-09); the lines above stay as written, and where they
differ this list says what changed.

- Six tabs: Aparencia, Detalhes, Tabela, Filtros avancados, SAM, Outros. "SAM" holds "Navegador
  do SAM" above "Atualizacao do SAM" (with "Atualizar agora" at the bottom right of the card);
  "Outros" holds "Importar planilhas" above "Padroes globais" (owner). The two parts of a tab are
  plain muted names with a soft line between them, and the boxes of both parts start at one x
  (Claude choice, not asked to the owner). The red sentence of Padroes globais became the tip of
  "Restaurar tudo..." (owner: help text in tips).
  [2026-12-13] Seven tabs since 2026-12-08: Aparencia, Detalhes, Tabela, Filtros avancados, SAM,
  Analises, Outros (`tabTitles`, `app/desktop/qml/components/PreferencesDialog.qml:47`). The footer
  on screen says "Salvar como padrao", "Carregar padrao", "Descartar" and "Aplicar", with accents
  (`PreferencesDialog.qml:281,291,321,332`), as the footer bullet of 2026-12-07 above; the P148
  labels "Salvar como padrao do usuario" and "Aplicar padrao do usuario" are history. The list
  above stays as written.
- Every tab always has the same width, on every tab and at every font size (owner, repeated).
  The width is the widest title plus `Theme.gap` on each side; the window opens as wide as that bar
  (not wider than the screen), so the boxes no longer stretch to a far right edge (owner: "porque
  a janela tao larga?"). The size of that window and the `Theme.gap` padding are Claude choices,
  not asked to the owner. Widened by hand, the tabs share the width equally; the window follows a
  font size change while open (Claude choice). This replaces "each one is its title plus an equal
  share of the free width" of 2026-12-07.
- Option names inside the tabs are plain text in the letter of the check box texts
  (`SettingsLabel`: `fontSizeBody`, not bold); this replaces "Titles and labels in
  `fontSizeLabel`" of 2026-12-03 for the names of options (owner: no bold names).
- Help sentences are tips: "Colunas visiveis e largura da tabela" became the tips of the column
  check box and width box; "Campos em cinza ficam no fim, na ordem do registro." became the tip of
  a gray field name; the two lines of Atualizacao do SAM became the tip of "Habilitar atualizacao
  SAM" (owner; where each tip sits is a Claude choice).
- Detalhes: three columns. "Campos compactos" with its column box and "colunas" after it; "Largura
  detalhes" and "Proporcao detalhes" start where the check box texts start, in the same letter,
  with their boxes under the column box; "% da largura da janela" and "Acompanhar a janela" after
  the percent box (owner: same letter, rows lined up; the three columns are a Claude choice).
- Number boxes of Tabela, Outros and Atualizacao do SAM have `Theme.settingsNumberWidth`
  (the SAM interval was 140 px: Claude choice to line them up).
- [2026-12-10] Questionnaire P158 (owner answers of 2026-12-10). Detalhes (H3): no check box is
  left; "Mostrar detalhes" and the two diagram options are Nao/Sim boxes; "Campos" is one box
  (Padrao, Compactos (automatico), Compactos (2 colunas), Compactos (3 colunas); [2026-12-18] now
  "Compacto (auto)", "Compacto (2 colunas)", "Compacto (3 colunas)", rule 99 of
  docs/local/development/ui-rules-checklist.md, P181 (4)) on the keys
  `details_compact_fields` and `details_compact_columns`, "Padrao" keeping the columns chosen
  before; "Largura dos detalhes" (Fixa em px, Proporcao da janela) at the top of the right part
  replaces "Usar a proporcao", and both number boxes stay open (a share typed while the width is
  fixed turns the share on, as `details_panel_width_percent` above 0 always meant). One grid of five
  columns, "Campos" reaching under the width part so the window keeps its width; the Nao/Sim boxes
  as wide as the number boxes, "Campos" and "Largura dos detalhes" one width (Claude choices, not
  asked to the owner). Atualizacao do SAM (E2, also in the SAM window): "Habilitar atualizacao SAM"
  and "Executar automaticamente" are Nao/Sim boxes in the grid, as wide as "Pagina", the second
  dimmed while the first is "Nao"; "Intervalo (minutos)" shows "Padrao: 30" (F2); the example of
  the collector folder is "/caminho/para/coletor_sam" and the tip has no "scrap_report" (G1).
  The two lines of "Detalhes: three columns" above stay as the record of 2026-12-09.

### Split of the work area and stage indicators (owner 2026-12-03, tests/smoke/LayoutLab.qml)

- Exibir > "Divisao da tela" (after the filters entry) chooses `vm.ui.mainLayout` ("today", "a"
  default, "b"), one entry always marked. "today": the bottom band of before
  (`Theme.bottomPaneHeight`, minimum 200/280). "a": the same panes, band
  `Theme.bottomPaneCompactHeight` (minimum `Theme.bottomPaneCompactMinHeight`);
  `bottom_pane_height` is shared by both and a drag still saves it. "b": the details
  (`mainDetailsSidePane`) at the right in the whole height with the details width option (its
  handle saves `details_panel_width`), the filters alone in a band under the table
  (`Theme.filterBandHeight`, minimum `Theme.filterBandMinHeight`, a drag is not saved; the table
  column is never narrower than the filter panel); with a SAM page in front the SAM column takes
  the right side and no details are shown.
- Stage indicators (`StageIndicatorStrip`, `vm.stageIndicators`): in splits "a" and "b", under
  the filters of the live search only (a search tab is a snapshot the live database does not
  hold), four cards Emissao, Planejamento, Programacao, Execucao. Rules:
  docs/contracts/sam-ssa-analytics.md 10.7. A count failure shows its message in muted text
  under the cards. The count runs off the GUI thread, again only when the filters change or after
  an import; Cancel All and shutdown stop it. Review 2026-12-04: hidden cards (split "today",
  filters hidden, a search tab in front) count nothing and showing them again counts the search
  in front (`vm.stageIndicators.shown`, bound to the strip's visibility); while a new count runs
  the cards keep the earlier numbers at half opacity.
- Owner 2026-12-04 (added; the two items above stay as the record of 2026-12-03): Main.qml
  `splitPlaces` says where the details, the filters and the indicators go in each split ("band"
  under the table, "side" in the right column `mainSideColumn`, "none"); one filter panel and one
  indicator block move between the places and keep their state. "b" now puts the indicators under
  the details, in a grid of at most three cards per row whose rows share the cards evenly (four
  are two rows of two); the filters stay alone under the table. New "b2" ("Detalhes e filtros na
  lateral direita"): the filters under the details (`Theme.bottomPaneCompactHeight`), the
  indicators alone in one row under the table, a band as tall as they are. The right column
  exists only with the details shown and no SAM page in front; otherwise its blocks go back under
  the table (band of split "a" when filters and indicators share it). The indicators show and
  count with the filters (`vm.stageIndicators.shown` is bound to `indicatorsShown`); without a
  database their message takes their place. Blocks beside the right column keep `Theme.gap` from
  its handle. Each card has a stripe of its stage's color (the chart palette without its red).
  Owner 2026-12-04 (replaces the sentence above, kept for history): the stripe tells the state of
  the data, from the number of the late line (`lateCount` of `StageIndicatorsViewModel`): green
  (`Theme.stateOk`) with none late or in deviation, red (`Theme.stateLate`) with some, blue
  (`Theme.stateNone`) on a card whose late line has no number (no late rule for the stage, "sem
  dado", or a search without rows). The trend bars are blue: a trend is not a state. The late line
  is red only with SSAs late or in deviation; "0 em desvio" and "sem dado" are muted. Light yellow
  and light orange between green and red wait for the owner's thresholds; most indicators follow
  the data, a few may keep a fixed color.
  Note 2026-12-17 (owner, P157): the number of a card of a search without rows says "Sem dados" (was "sem dado"),
  as the empty list of the card; muted as before.

### Details tabs, column filters, quick reports by period and SAM reports (owner 2026-12-03)

- Details tabs of the panel and of the details window are browser-style tabs (`BrowserTabBar`,
  the face of the SAM tabs), each as wide as its title, `Theme.tabSpacing` apart.
- Column filters: one line per column, the name (widest name width) and one box with the field
  and the "Limpar" and "Aplicar" icons; two columns of lines when two fit; the box border takes
  the accent color while it has a value; the field keeps the focus after apply or clear. Enter
  still applies.
  [2026-12-14, owner ("voltaram os textos curtos ... Sit. Loc. Emis.", "mega distancia entre o
  texto identificador do campo e o campo", "no ssa e emis ainda ficam grudados na caixa de texto
  alheia", "diminuir o padding do conteudo dos filtros abaixo na tela de avancados"): each line
  shows the whole name of the details panel (`SsaColumnDisplayCatalog::wholeLabel`), right-aligned
  in the name column so it sits `Theme.gap` from its box (right alignment: Claude choice, not asked
  to the owner); only the visible lines set the width of the names; the two columns of lines stand
  `Theme.listColumnGap` apart, the gap of the two columns of the "Campos" lists. The advanced cards
  have no inner padding, and both tabs keep `Theme.filterPanelMargin` inside.]
  [2026-12-14 22h, owner questionnaire on the "Campos" list (his answer "A": the "aba gigante" was
  that list, one column up to the top of the window): "3 colunas, metade da janela" on "Por
  coluna" and "2 colunas" on "Avancados"; the list is never taller than half the window and
  scrolls. Its entries are the row names, so the "Por coluna" list shows the whole names too.]
- Owner 2026-12-06, column filters (added; the line above stays as written): "Campos..." also
  shows on the "Por coluna" tab, at the same place, and opens the same list as on "Avancados"
  (`AdvancedCardSelectorPopup` with `columnFilters`): one entry per filter column, in
  `orderedFilterColumnKeys` order, and "Mostrar todos". A hidden line still shows while its
  filter has a value, and a header request to filter a hidden column shows and focuses its line.
  The choice is saved in `advanced_filters.column_filter_hidden_columns`
  (`preferences-schema.md`), apart from the hidden advanced cards.
  [correcao 2026-12-09: do dono e o mesmo botao "Campos..." com a mesma lista nos filtros por
  coluna; a linha escondida que volta com filtro ativo ou pedido do cabecalho, a chave guardada na
  secao `advanced_filters` e "so o popup" foram escolha do agente (Claude), nao do dono; fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:144 (D07)]
  [2026-12-09, owner ("tambem corrigir em filtros avancados/por coluna"): the list of "Campos"
  starts with the "Todos" box of Preferencias, in place of the "Mostrar todos" button, on both
  tabs; the button "Campos" has no "..." since 2026-12-09. "Limpar todos" of the "Por coluna" tab
  is the icon of the clear button of the applied filters ("Limpar todos os filtros"); the
  "Grafico" button of the macro card is the graph icon. Every fixed tab bar gives its tabs the
  width of the widest title (owner 2026-12-09, docs/local/development/ui-rules-checklist.md rule 80).]
- Advanced filters: one line per card, the label (one width for all cards: the widest label plus
  `Theme.gap`, at most 180) and the card's controls in their old order; the applied value shows
  in the value box and whole in its tooltip (week cards: at the end of the line); the clear icon
  shows only while the card has a value; the macro "Grafico" button sits in the header of its
  report rows. Columns: as many as hold the label plus `Theme.filterCardMinWidth` less
  `Theme.iconBoxSmall`, at most `Theme.filterCardMaxColumns`; `Theme.cardPadding` between
  columns, `Theme.gap` between rows; a card is `Theme.filterRowHeight` plus its padding high, the
  macro row 132 while its report shows.
- Custom analysis, quick reports: "Juntos" (default, the five buttons as before) or "Por periodo"
  ("Prazo das pendentes por area" and the rows Semanais, Mensais, Anuais, each with "Por setor"
  and "Setor/pessoa"). Each button only fills the selection, as before; the choice is not saved.
- Custom analysis widths come from the texts (period fields and shortcuts, chart options), so a
  larger font widens them; the shortcuts stand beside their line whenever the whole line fits, and
  the chart commands go under the options when the row does not hold both.
  [2026-12-09] Since 2026-12-08 the Period is a bubble as wide as its fields, the month by its
  whole name (owner 2026-12-08 (items 6 and 8)), with icon arrows (owner 2026-12-08 (item 15,
  note)); the four period shortcuts are in a bubble of their own, one under the other, and only
  "Mostrar calendario" stays with the fields (owner 2026-12-08 (item 6, note and menospior.png)).
  The shortcuts bubble under the Period in a narrow window and the calendar under the weeks when
  it does not fit beside them: Claude choice, not asked to the owner (X1b). The tabs "Painel do
  relatorio / Analise customizada" and "Juntos / Por periodo" are the tabs of the search and of the details (`BrowserTabBar`; owner 2026-12-08 (item
  10)). The period shortcuts never trade the chosen divisions and sectors for the default scope
  (owner 2026-12-08 (item 4) and owner 2026-12-03, "Ano ate agora" stops clearing); only a quick
  report none of whose kept divisions is in the new lists falls back to the default scope, open
  with the owner (decision 6 in .clawness/work/review_2026-12-08/transferencia_agy_2026-12-09.md).
  The other three shortcuts keeping the selection like "Ano ate agora": Claude recommendation,
  pending owner questionnaire A (3.2 point 5).
- SAM reports (activity B, B-R3a): a list button in the SAM bar (shown when the SAM area has the
  reports view model) opens a popup with the SAM reports by family, the five main ones in bold.
  "Abrir" opens the report page in a new SAM tab; a report without a known page has the button
  disabled. A finished SAM download sets the time of its report in the list (this session only).
  No import from this list.

## Cancellation And Shutdown

- Cancelable view models expose `running`, `canceling`, `canCancel`, and an
  idempotent `cancel()` operation. Execution states are `Idle`, `Running`, and
  `Canceling`.
- A cancellation request changes visible status to `Cancelando...`; `Canceled`
  is terminal only after the worker, SQLite operation, and external process
  tree have finished.
- The contextual status action requests cancellation from every active
  cancelable owner. No new operation starts while its owner is canceling.
- The first window close request keeps the event loop active and requests all
  cancellations. The window closes automatically after every terminal.
- After 10 seconds, another close request opens the force-shutdown dialog.
  Confirmation requests process-tree termination without blocking the GUI.
- Public errors never contain raw SQLite messages, exception text, or local
  paths. The corresponding diagnostic is written only to the application log.
  [2026-12-24] Until this date seven places broke it: exports, the commands that
  open a folder, a file or a page, the relations of the details, the macro
  report, a refused analysis, the reason of an analysis without data, and an
  import with no progress window. Three places still show the technical text, and
  tests fix each one: the notice of an options file that cannot be read ("Motivo:
  ..."), the refusal of "Recuperar de arquivo" ("Arquivo recusado: ..."), and
  "Erros e avisos" of the progress window when the run has no report by file.
- If applying filter state B fails, the controls keep B for retry or undo while
  the table continues showing the last successful result with an explicit
  failure message.
- Note 2026-12-16 (P180 (1), owner: "deveria permitir o uso normal"): the import and
  rescan progress window has no transient parent. A click on the main window brings it in
  front during the run; the progress window opens centered on the main window
  (`WorkflowProgressDialog.centerWindow`) and stays non-modal. Test:
  `WorkflowProgressDialogQmlTest.cpp`, `window_opens_centered_on_its_owner`.
  Open point (P180 (2)): while the import writes the database (69 s in the 37-file run of
  2026-12-16), a table or details query of the main window waits 3 s and then shows
  "Falha ao acessar o banco de dados"; the rollback journal blocks readers during the write.
- Note 2026-12-24 (P204, owner on a run of 178 files: "esse monte de erro e isso aqui nao ta
  legal nao"): the report of an import, by file (the screen texts carry accents; here ASCII).
  The "Status" column has three texts: "OK" (read and written), "Ignorado" (the file is not
  an SSA workbook: `Ignored` with `header_not_recognized`; nothing written, not an error) and
  "Erro" (every other file not applied, the damaged workbook a rescan sets aside included).
  An "Ignorado" row is not bold and stays out of "Erros e avisos", unless the port sent a
  notice for that file. The column is as wide as the widest of its texts and of its title, so
  the width never follows the rows. A run that applied files and failed on
  others (`Failed` with `accepted > 0` and `failed > 0`) ends as "Importacao parcial
  concluida" in the title of the window, in the status bar and in the log, with the number of
  files that failed; the status of the port and the exit code of the command line stay a
  failure, and the table reloads when rows were written, as before. With nothing applied it
  is still "Falha ao importar arquivos".
  Each open row newer than a terminal one is one line of "Erros e avisos", "SSA N: A traz
  a situacao X, com data posterior a de B, que trouxe STE; continua STE" ("vazia" for an
  empty situation: "open" there is every situation but STE and SCA,
  `SsaImportPolicy::isOpenAfterTerminal`, so the line does not call it open; external review
  of 2026-12-24), and past the examples of the summary, "e mais N SSAs abertas mais novas que
  STE/SCA (no log)". Changed the same day (second external review): the line ends with
  "; vale S" in place of "; continua STE", S being the situation the SSA is left with
  (`ImportOpenAfterTerminal::finalSituation`). The newest terminal row decides it, and it is
  not always the row the line names: with STE, then the open row, then SCA, the line is
  "... que trouxe STE; vale SCA". "Vale" is the verb the help of the window already uses
  ("Vale a versao mais recente"). An SSA is one line and counts once. Corrected the same day
  (second external review): that now holds also for a selection of more than 64 files, which
  is written in batches (before, the SSA counted once for each batch that warned of it, and
  the line kept the situation the first of those batches left). Such a run reads the
  situation again when it ends; when it cannot (database in use) the line has no "; vale S"
  and ends at "... que trouxe STE". A failed derivadas
  synchronization after the SSA sheets were written is
  such a partial run too (`Failed` stays, owner decision of 2026-11-11); a run undone before
  its commit has `accepted` 0 (`markUncommitted`) and stays "Falha". Claude
  choice, not asked to the owner: the word "Ignorado", the use of "Importacao parcial
  concluida" for this case and the wording of the lines (reserve: the owner sees them before
  the package). The slot of the QML test also pins that line in the window. Not
  changed: the warning flag of the port for an ignored workbook, so the status bar still says
  "com avisos" there. Tests: `WorkflowCommandRunnerTest.cpp`,
  `a_sheet_that_is_not_of_ssa_is_ignored_and_no_issue`,
  `an_import_that_applied_files_and_failed_on_others_is_partial_not_a_failure`,
  `an_open_ssa_newer_than_a_terminal_one_names_the_ssa_and_the_files` and
  `the_line_of_an_open_ssa_ends_with_the_situation_the_ssa_is_left_with` (two data rows: the
  situation a newer terminal row decided, and the one the run could not read);
  `WorkflowProgressDialogQmlTest.cpp`,
  `report_shows_ignorado_whole_and_names_the_open_ssa_newer_than_a_terminal_one`.
  Found with that slot and fixed: the widths of the fixed columns were measured once, so a
  font size option changed with the window alive left them at the old size
  (`columnSizes` now reads the font). Not changed: in a window too narrow for the fixed
  columns (`fixedColumnsMaxWidthRatio`), `columnWidth` scales them down and their texts are
  cut, titles included; at the opening size (1120 x 700) and the "larger" font the slot
  checks that "Ignorado" is whole, and no other text. The lines of an SSA come last in
  "Erros e avisos", and that list is at most 17% of the height of the window
  (`issuesMaxHeightRatio`): its scroll bar now stays in sight while lines are below the fold
  (the same rule as the table and the log; pinned by the same slot).

## Preserved Behavior

- General search keeps the Python semantics documented in `query-contract.md`.
- Closed statuses `SCA`, `SES`, and `STE` can be excluded.
- Resetting filters restores the default, which shows `SCA`, `SES`, and `STE` (the
  `SCA/SES/STE` exclusion checkbox starts unchecked).
- Owner 2026-12-04 (added; the two lines above stay as written): the filter panel no longer has
  the `SCA/SES/STE` exclusion checkbox beside "Campos...". The exclusion stays in the engine, in
  the preferences (`exclude_sca_ses_ste`), in saved filters and in the CLI; when a saved filter
  or a preference turns it on, the applied filters show the removable "Exc: SCA, SES, STE" tag.
  The state buttons (AAD ...) are unchanged.
- Advanced filters are query parameters, not QML logic:
  the emission card is a `YYYYWW` range on `semana_cadastro` and the execution card a
  `YYYYWW` range on `semana_executada`, as the two week ranges of the Python GUI; the
  derivation card picks one mode: `all` (Todas), `root` (So raiz), `derived` (So derivadas),
  `has` (Possui derivadas: the SSA is the `derivada_de` of at least one SSA) or `closed`
  (Derivadas encerradas: the SSA has derived SSAs and all of them are in `SCA`, `SCC`, `SES`
  or `STE`, case-insensitive). This closed set follows the Python GUI and includes `SCC`; it is
  separate from the `SCA/SES/STE` exclusion. The Python multi-select combination of these
  options is not preserved;
  the reprogramming card filters by reprogramming count or any reprogramming. The
  generic week/year query parameters stay in the query layer without a GUI control.
- Details are read from the selected row and can open the selected SSA externally.
- External actions return explicit command results: success, not implemented, rejected, or failed.
- The GUI reports errors visibly instead of silently self-healing.
- Queries run outside the GUI thread. Cancel invalidates the active request and prevents stale
  results from replacing the current screen state.
- Filter history stores only applied search, column, advanced, and exclusion
  conditions. It keeps at most 10 previously applied states and never stores
  filtered rows. Reapplying the current identical state does not add an entry;
  older non-consecutive states may repeat.
- Undo restores one or more filter states, resets to page 1, requests one
  preference save, and starts one query. Reapplying the restored state remains
  protected by the normal latest-wins query contract.
- Clearing general search starts one query rather than a duplicated clear plus
  apply sequence.
- Column visibility, column widths, page size, filters, advanced filters, detail panel visibility,
  detail panel width, density, and theme are persisted through `IUserPreferencesStore`.
- The table must keep the main screen useful on a desktop viewport: toolbar and search stay
  visible, the table owns the central area, and details stay on the right.
- Future tabs, graph views, and alternate result views must reuse the same query/use-case contracts.

## Banco alternativo

- A GUI accepts only a local file selected by the user.
- Validation runs outside the GUI thread and opens SQLite read-only.
- The file must be regular, pass `PRAGMA quick_check(1)`, contain `ssa_table`,
  provide the compatible storage schema, and contain at least one record.
- A valid selection starts a new application instance with `--db`. The current
  instance exits only after the replacement process reports that it started.
- Validation or launch failure keeps the current session intact and displays
  an objective error.

## Consolidacao de entrada

- SSA import and rescan accept only `.xlsx`. Legacy `.xls` remains pending and
  is never converted automatically.
- A consolidation manifest is assembled only after the SQLite write session
  commits successfully.
- Only source files associated with the committed import are eligible.
- Sources with valid rows move to `processadas/`; sources without valid rows
  move to `processadas/nosurvivor/`.
- Unknown, failed, pending, or uncommitted files stay visible in the input
  directory.
- Existing destinations are never overwritten. A unique name and an atomic
  no-replace rename are used for each move.
- Cancellation or a post-commit move failure remains visible as a warning and
  does not hide the successful database commit.
- The journal is committed with the database mutation. Restart resumes only
  unfinished moves and never replays an already completed destination.

## Atualizacao SAM REST

- The feature is disabled by default. Manual and automatic refresh require the
  explicit enable switch.
- Settings persist through `IUserPreferencesStore`; passwords, tokens, and
  secrets are not accepted or stored.
- Preflight requires an executable `uv`, a complete local `scrap_report`
  project, a non-empty regular CA file, an HTTPS URL without credentials,
  query, or fragment, unique uppercase executor sectors, and scope `consulta`.
- Each refresh requests the REST `panorama` profile with TLS verification,
  details enabled, four years, and a limit of 200 records per sector.
- Every sector must return a strict successful manifest and one fresh non-empty
  XLSX. A partial batch is rejected and nothing from it is imported.
- All sector artifacts are staged before the atomic import session opens. Each
  workbook is validated against the SSA schema and its manifest and physical
  row counts inside the single transaction. Commit occurs only after every
  sector passes. A response with exactly 200 rows is rejected as potentially
  truncated. The feature remains disabled by default until the user enables it
  explicitly.
- Temporary artifact cleanup is attempted on every terminal path. A cleanup
  failure remains visible and becomes a warning when a primary operation has
  already committed successfully.
- Only one SAM refresh runs per application instance. A second trigger while
  it is running is a no-op. Shutdown requests cancellation and waits for the
  worker to finish.
- Refresh success reloads the GUI only after the spreadsheet import commits.
  Stale or canceled operations cannot publish a terminal result.
- [2026-12-17, owner items f, h] In the SAM menu, while `samRefreshEnabled` is false, "Atualizar
  agora" reads "Atualizar agora (desligado em Preferencias > SAM)" and stays disabled; the
  "Atualizacao automatica" check item was removed from the SAM menu (it stays in Preferencias >
  SAM and the "Atualizacao SAM" window).

## SAM dentro do programa (P126, first slice 2026-11-29)

- Only builds with Qt WebView (Windows MSVC, WebView2) show the SAM menu items
  "Abrir SAM no programa" and "Abrir SSA selecionada no programa"; other builds
  remove them and keep only the browser items, which are unchanged.
- Owner 2026-12-07 (P153, added; the lines around stay as written for their date): with the SAM
  tabs, the SAM menu reads "Abrir SAM no programa", "Abrir SAM no navegador externo", "Abrir SSA
  selecionada no programa", "Abrir SSA selecionada no navegador externo"; without them it keeps
  "Abrir SAM" and "Abrir SSA selecionada". "Abrir SAM no programa" stays in Exibir as well.
  Ctrl+Shift+S opens the SAM home in a tab (builds with the tabs). A globe after the last SAM tab
  (`newSamTabButton`) opens the home in a new tab in front. Each SAM page is drawn dark through
  `WebEngineSettings.forceDarkMode` when the theme is dark (`Theme.dark`); the contrast button of
  the bar (`samPageDarkButton`, hint "Pagina escura" or "Pagina clara") turns every tab to the
  other look until the program closes, and a theme change still flips them. Nothing is saved.
  [correcao 2026-12-09: o rotulo "Owner 2026-12-07" deste item cobre tambem escolhas do agente
  (Claude), nao do dono (ver a correcao logo abaixo); fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:140 (D03)]
  Correction 2026-12-07 23h: not all of the item above is the owner's. The owner chose the two
  "Abrir SAM" names, the dark page tied to the theme with a clean switch (Qt's own dark mode) and
  the globe (2026-12-07 00h27 and 00h37). The two "Abrir SSA selecionada ..." names and their
  order, Ctrl+Shift+S, the contrast drawing and "until the program closes, nothing is saved" were
  the developer's choices (P153).
  [correcao 2026-12-09: "developer" acima = o agente de IA (Claude); foi escolha do agente
  (Claude), nao do dono; o dono respondeu em 2026-12-08: tirar o Ctrl+Shift+S e deixar o botao
  (item 26) e opcoes da pagina gravadas nas Preferencias (item 17); fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:141 (D04)]
  [2026-12-09] Ctrl+Shift+S was removed on the owner's order (owner 2026-12-08 (item 26): "Tirar o
  atalho", "deixar botao"); the globe (`newSamTabButton`, hint "Nova aba do SAM") and the menu
  entries stay. The page look and the zoom are no longer for the session only: they are saved
  options of Preferencias > Navegador do SAM (owner 2026-12-08 (items 17 and 19);
  preferences-schema.md, section sam_browser). The contrast button writes "light" or "dark", the
  look opposite to the one on screen, so a theme change no longer flips a page set by the button
  and "Seguir o tema" comes back only from the Preferences (Claude choice, not asked to the owner,
  X6 recommendation 4).
- Both items load the page into one SAM window for the whole session: the SAM
  home (`--sam-url`) or the same `SSAPublicView.aspx` URL the browser item opens.
  The window does not follow the table selection (owner Q4 c).
- The page stays on the SAM host (http or https). A page on another host or
  scheme is stopped and named in the bar; "Abrir no navegador" hands the
  current page (or the stopped one) to the browser, http and https only.
- Closing the window minimizes it. A hidden window ends the WebView2 behind it
  (Qt 6.12: the next call fails with ERROR_INVALID_STATE, measured), and the
  SAM login with it.
- First show: maximized on a monitor other than the main window's, or the right
  half of the only monitor below a 40 px title bar allowance.

### SAM em abas da janela principal (P126, 2026-11-29, substitui a janela acima)

Owner 2026-11-29: tabs instead of new windows, inside the main window; Qt
WebEngine instead of Qt WebView. The window rules above describe the first
slice and no longer apply.

- Only builds with Qt WebEngine (Windows MSVC or clang-cl, the `if(MSVC)` branch; today Qt
  6.12.0, chosen with
  `-QtDir`, because WebEngine is not yet published for 6.12.1) show the two
  "no programa" SAM items. An MSVC build without WebEngine says so in a CMake
  warning. QML reaches the SAM rules only through `SamPageViewModel`
  (presentation) over `ISamSitePort` and `ISamSavedFilesPort`; the browser
  hand-off is the `OpenWebPage` external command.
- 2026-11-30 (owner: the Debian version equivalent): Linux too, `if(MSVC OR (UNIX AND NOT
  APPLE))`. Qt 6.12.1 for Linux has no WebEngine either, so the Debian package with the tabs uses
  Qt 6.11.1 plus qtwebengine, qtpositioning and qtwebchannel. The Linux bundle carries
  `libexec/QtWebEngineProcess`, `resources/` and `translations/qtwebengine_locales` beside `lib/`
  (the relocatable Qt finds them there) and the `QtWebEngine` and `QtWebChannel` imports.
- Each item opens a new SAM tab. Browser-style tabs (owner 2026-11-29: real
  tabs, not buttons) appear above the search only while a SAM tab is open:
  "Consulta" first and never closed, then one tab per SAM page with its title
  and a close mark inside; the active SAM tab joins its page. With a SAM tab in
  front the search, pager and table are hidden and the status line stays. Each
  SAM page has one slim bar: back, forward, reload, the address (or what was
  refused or saved) and "Abrir no navegador". The tabs do not follow the table
  selection. (Extended 2026-11-30, 0.9.105: the bar also has the zoom and the
  downloads list; see the last bullets of this section.)
  Note 2026-12-24 (Claude finding, not asked by the owner): the title of
  "Consulta" has the text color and the body font of the theme, as the titles
  of the SAM tabs and of every other tab. Left to the style, it took the button
  text color of the system (black on a dark tab) and did not follow the font
  size option. Test: `tst_SamArea.qml`,
  `test_9p_the_consulta_tab_title_has_the_color_and_the_font_of_the_theme`, and
  `test_9q_the_consulta_tab_title_follows_the_font_size_option` (external review
  of the same day: the first test read the size under the normal font only,
  where a fixed 12 px passed it).
- A link or form that opens a new window (`target=_blank`, `window.open`) opens
  a new SAM tab, POST data included; `window.close()` closes its tab.
- Only the SAM origin loads in a tab: the scheme, host and port of `--sam-url`
  and no user name in the address (owner decision A); `about:blank` too. Any
  other main-frame navigation, redirects included, is refused before it loads
  and named in the bar; "Abrir no navegador" hands it (or the current page) to
  the system browser, http or https with a host only, and a refusal shows in
  the bar.
- One web profile on disk (`storageName` "sam") keeps the SAM cookies; the app
  stores no password and does not offer to save one. A second window of the
  program cannot use the same profile and says so in the tab.
- Downloads and attachments go to the downloads folder; printing (`window.print`)
  saves a PDF there named after the page title and the time. Each saved file is
  appended to `sam_saved_files.jsonl` in the configuration folder (time, kind,
  SAM address, path): the list the SAM report automation reads later.
- A certificate error is refused and named in the bar.
- Review 2026-11-30 (Gemini): downloads are accepted only from the SAM origin (or a page saved
  here); others are cancelled and named in the bar. A new window off the SAM opens no tab: the
  page that asked names it for "Abrir no navegador". PDFs download instead of opening in a
  viewer. A failure to write the saved files list shows a fixed text; the details go to the log.
  (Superseded in part 2026-11-30, 0.9.105: that fixed text is a notice of the tab that saved,
  not a failed state of every tab; see below.)
- 2026-11-30 (owner, 0.9.105, review items 5, 7, 8, 9b, 9d, 9g, 19):
  - A new window off the SAM is refused by the page that asked, and named in that page's bar,
    whichever tab (or "Consulta") is in front.
  - A failure to write the saved files list is a notice: a PDF's on its own tab, a download's
    on the SAM area notice. The file itself is on disk. The notice goes away on the next load;
    no tab turns red for it.
  - The PDF path is in the system's own spelling (`\` on Windows), in the bar and in the list.
  - Iframes are not checked: only the main frame, new windows and downloads follow the SAM
    origin rule.
  - A download or PDF print still writing counts as work in progress: closing the program waits
    for it (the usual shutdown wait, with the forced close after 10 s).
  - A SAM tab that does not open (no valid SSA number, or the SAM tabs failed to load) says so in
    a dialog, besides the log.
  - A failed hand-off to the browser says "o sistema nao abriu o endereco" (Linux has the tabs
    too).
  - Zoom: "-", the percent (a click returns to 100%) and "+" in the bar, steps of 10% from 25%
    to 500%; Ctrl++ or Ctrl+=, Ctrl+- and Ctrl+0 act only while a SAM tab is in front. One zoom
    for all SAM tabs, not kept after the session.
    [2026-12-09] Since 2026-12-08 the zoom is kept: it is `sam_zoom_percent` (25 to 500, default
    100), changed by the bar or by Preferencias > Navegador do SAM, which shows the same value
    (owner 2026-12-08 (items 17 and 19)).
  - "Downloads (n)" in the bar opens a popup with this session's downloads and saved PDFs: name,
    progress or state, "Abrir" and "Abrir pasta". Nothing opens by itself. Both go through the
    `OpenPath` external command (`CommandViewModel.openPath`). "Abrir" is off for a program,
    script, installer or launcher (`SamPageViewModel.canOpenFile`, rule in
    `domain/RunnableFile.h`: `.exe`, `.msi`, `.bat`, `.cmd`, `.ps1`, `.vbs`, `.js`, `.scr`,
    `.com`, `.sh`, `.AppImage`, `.deb`, `.dmg`, `.pkg` and others, any case), which offers only
    its folder; `OpenPath` refuses the same files. The downloads folder is an allowed root of
    `OpenPath`.
    2026-11-30 (owner, after the external audit): "Abrir" is on only for the types that open
    (the list in `docs/contracts/external-commands.md`, `OpenPath`), asked through the SAM site
    port (`ISamSitePort::canOpenFile`, the same `platform` rule as `OpenPath`, execute permission
    included); other files show "(tipo que o programa nao abre: so a pasta)". A long name is cut
    in the middle and the state and buttons stay in the popup; the list keeps the last 100
    entries and never drops one still downloading. A second PDF request while one is being
    written shows "Ja ha um PDF sendo gerado nesta aba: aguarde ele terminar". Closing the
    program while a SAM download or PDF is still writing waits for it (the file is not cut)
    and the status shows "Fechando quando o download ou o PDF do SAM terminar".
- 2026-12-01 (owner, P132 h): the PDF name rule (characters a Windows file name cannot hold
  become `_`, at most 80 characters, no trailing dot or space, "SAM" when empty) is asked
  through the SAM site port (`ISamSitePort::fileNameStem`, `platform/SamSite`); the view model
  only joins folder, name and time. Same names as before.
- 2026-12-01 (owner, P132 c): a site password request (HTTP 401) is refused without the WebEngine
  dialog and named in the bar: "Pedido de senha do site recusado: <address> - use Abrir no
  navegador". The SAM logs in by its own form and the app stores no password. A proxy password
  request keeps the WebEngine dialog.
- 2026-12-01 (owner, lot E, option A): with a SAM page in front the SAM no longer takes the whole
  window. The search bar, the table and the details stay on the left; the SAM tabs and page take a
  column on the right in the whole height below the search, with a draggable divider; the filter
  panel steps aside meanwhile and the details take the bottom width. "Consulta" puts back the usual
  layout, with the SAM tabs on top to return. (Supersedes "With a SAM tab in front the search,
  pager and table are hidden" above.)
  [2026-12-09] Since 2026-12-08 a drag of the divider saves the width of the SAM column
  (`sam_column_width`), also shown in Preferencias > Navegador do SAM (owner 2026-12-08 (items 17
  and 19)); 0, the default, is half of the window and 480 is the narrowest column (Claude choice,
  not asked to the owner, X6 recommendation 8; preferences-schema.md).
  [2026-12-10] The SAM column is a share of the split instead (owner: "0,50 corresponde a metade
  nao precisa de texto sujando a interface ... deixar faixa entre 30% e 70%"): 30% to 70%, 50 by
  default, `sam_column_percent`; a drag of the divider saves the share it leaves (whole percent)
  and the column keeps that share when the window changes size; the left side keeps its own
  minimum, so a narrow window gives the SAM less than 70%. Preferencias > SAM: "Largura da coluna
  (%)", 30 to 70 in steps of 5, "Padrao: 50" beside it. No control gives the SAM 0% or 100%; hiding
  it is the "Consulta" tab of the SAM bar (owner: the extremes belong to the screen, decided later
  with a drawing).

## Importacao de derivadas

- Orphan cleanup and source import are separate commands and report separate
  outcomes.
- 2026-11-11 (owner decision A1): the orphan menu item reads "Contar referencias
  orfas" and only reports the count. The database is unchanged. The `derivada_de`
  link still opens the parent SSA in SAM.
  [2026-12-17, owner item b] The duplicate entry in Manutencao was removed; "Contar referencias
  orfas" stays in Importacao only.
- Explicit import accepts CSV, TXT, TSV, XLSX, and XLSM. Legacy XLS requires an
  explicit selection and visible LibreOffice availability preflight.
- The workflow rejects self-loops, conflicting multiple parents, and missing
  children, deduplicates repeated edges, and preserves existing parents not
  present in a partial batch.
- Text parsing and workbook traversal observe cancellation. SQLite publication
  is transactional and a canceled or failed batch leaves the prior graph
  intact.

## Visual Customization

- Theme values are accepted by `UserPreferenceDefaults`, including `system`, `ssa-dark`, `light`,
  `dark`, and `gruvbox`. `system` follows the platform color scheme when Qt exposes it.
- Density values are `compact`, `normal`, and `comfortable`; density changes presentation sizing,
  not query behavior.
- Visible columns are ordered by `ColumnCatalog`; preferences only choose inclusion and width.
- The GUI must not use column customization to introduce query aliases or business synonyms.
- At least one visible column must remain selected.
- Width edits are stored by column key, not by visual index.
- Toolbar column selection opens a popup with staged changes; only its explicit apply action
  persists through `IUserPreferencesStore`.
- Header hide actions apply immediately and persist through `IUserPreferencesStore`.
- Closing the preferences dialog without applying discards pending column visibility and width
  edits.
- Detail panel visibility is applied immediately because it is a screen layout preference, not a
  query preference.
- Detail panel width is applied immediately and does not trigger a query reload.

## Not Preserved

- Python mixins.
- Global DataFrame filtering.
- Retired worker global lists.
- Hidden fallback behavior.

Owner screen rules: all of them in docs/local/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
