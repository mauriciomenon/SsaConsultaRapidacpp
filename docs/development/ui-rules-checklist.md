# UI rules of the owner and the check before any screen change

Written 2026-12-09 at the owner's order, after the filter panel tabs came back as buttons
("quero por escrito na documentacao e onde e porque"). Read this file before changing any QML
window, tab, popup or shared control, and run the check of section 3 before calling the change
done. A rule here applies to the whole program, not only to the screen of the current request.

## 1. Why rules were missed (2026-12-09)

- The owner rules lived in chat answers, questionnaire answers and agent memory, not in one file
  of the repository; nothing made the agent read them before a change.
- A fix covered only the screen the request named; the same pattern elsewhere was not searched
  (lot 3 changed the Analises and Preferencias tabs to browser tabs and left the filter panel
  with FilterTabButton boxes; an executor noted it as "out of scope" and nobody brought it back).
- No test pinned the rule, and no capture of the other screens was compared with the last
  package before delivery.

## 2. The rules (owner, with the date of the order)

1. Tabs are real browser-style tabs: `BrowserTabBar` (or `TabFace`, `SamTabBar`,
   `FrozenSearchTabBar`), never a row of buttons (`FilterTabButton`, `ActionButton`) acting as
   tabs; a close mark inside the tab; only the controls the task needs (2026-11-29, again
   2026-12-09).
2. Icons are clean, in the program's visual language; no text buttons where an icon fits, and no
   icon that looks like another one already on screen (2026-12-07).
3. Comfort space inside every box, panel, popup and bar; corner buttons with a margin, never
   touching the edge; spacing from `Theme`, no loose numbers (2026-12-01).
4. Nothing grows or shrinks with its content (footers, status bars, message lines); a busy
   indicator or "Consultando..." only after about 1 s of loading (2026-12-07).
5. Popups: anchored to the corner of their trigger and clamped to the window, in
   `Overlay.overlay`, X, Y and height resolved together, width from the data, height from the
   number of items (AGENTS.md "Padrao de popup").
6. The tabs of Preferencias always share one width, at every font size; the window is not wider
   than its content; boxes do not stretch to the right edge (2026-12-09, "500x").
7. Option names are plain text in the letter of the check box texts: no bold names, no bigger
   letter; help sentences are tooltips, never lines of text in a tab (2026-12-09).
8. One letter (font family and size) on every line of a section, and the rows of a section line
   up: names at one x, boxes at one x (2026-12-09).
9. Choice boxes of one group share one width; a box whose texts are far longer may keep its own
   (2026-12-09: Tema, Densidade and Tamanho da fonte one width, Divisao da tela its own).
10. Related options sit together: in Preferencias > Detalhes what is shown at the left, the width
    of the panel at the right (2026-12-09).
11. Text shown on screen carries the Portuguese accents and cedilla; code, comments, commits and
    technical text stay ASCII (2026-12-09, "COMO MANDEI").
12. The details panel in normal mode never changes, not by one pixel; only the compact mode may
    change (2026-12-08, questionnaire item 11).
13. Layout and position of existing elements change only on an explicit request; use the whole
    area and follow window resizing (AGENTS.md).
14. A look the owner has to decide (color, background, buttons, lines, screen texts, position)
    goes in a local HTML questionnaire with the image beside each option, never in a text list
    (2026-12-05).
15. A choice the agent made without asking is written as "Claude choice, not asked to the owner"
    in code and docs, never as a developer choice (2026-12-08).

### 2.0 Every other rule, by area (added 2026-12-09)

Added on 2026-12-09 at the owner's order "quero tudo em um unico arquivo e registrar onde nos outros
docs". Rules 1 to 15 above stay as written. Below: where each of them was recorded, then every other
screen rule found in the agent notes, the docs, RECOVERY_BACKLOG.md, ROUND_STATUS.md, the handoff
and the work files, by area, numbered from 16. Each item ends with the owner's date and where it was
recorded; "agent notes" are the agent's memory files. Paths under `.clawness/` are local work files
of the clone, outside Git. Where two sources differ, the newer is written and the older is named
beside it ("replaces ..."). A detail an agent chose is marked "Claude choice, not asked to the
owner". Short names of four sources used below:

- "owner message 2026-12-03": `.clawness/work/sessao-2026-12-03/pedido-dono-2026-12-03-ui-e-relatorios.md:8`.
- "owner answers 2026-12-03, point N": `.clawness/work/sessao-2026-12-03/plano-ui-relatorios-v2.md:503-519`.
- "owner questionnaire 2026-12-07 item N": docs/backlog/historico/backlog-ate-2026-12-15.md:177-179 (was RECOVERY_BACKLOG.md:173-175), was :139-141 and :346.
- "owner questionnaire 2026-12-08 item N": `.clawness/work/review_2026-12-08/contexto_fable_2026-12-08.md:37-69`
  (the owner's message of that day at :33; his corrections at
  `.clawness/work/review_2026-12-08/regras_execucao_2026-12-08.md:8-24`).

Where rules 1 to 15 were recorded:

- 1: owner 2026-11-29 (docs/contracts/gui-behavior.md:676-677, was :664-665 and :619-620; agent notes); again owner
  2026-12-03 (docs/contracts/frozen-search.md:69-72), owner questionnaire 2026-12-08 item 10 and
  owner 2026-12-09 (rule 1 above; the filter panel tabs of commit 622d5fe4,
  .clawness/handoff.md:4-5). Replaces "A aba ativa usa o mesmo destaque das abas do painel de
  filtros (`FilterTabButton`)" (docs/contracts/frozen-search.md:87, 2026-11-03).
- 2: owner message 2026-12-03 ("botoes discretos bonitos com pouco texto ou icones"); owner
  2026-12-07, "confunde com o + de abas, sugiro um globo" (RECOVERY_BACKLOG.md:222, was :382, was :344); owner
  questionnaire 2026-12-07 item 2, "icones svg com o nome do formato ... nao usaremos botoes"
  (docs/backlog/historico/backlog-ate-2026-12-15.md:177-178 (was RECOVERY_BACKLOG.md:173-174), was :139-140); agent notes.
- 3: owner 2026-12-01 (agent notes; the owner's global instructions); "espacos do tema" (owner
  2026-12-04, docs/handoff/historico/round-status-ate-2026-12-14.md:689 (was ROUND_STATUS.md:720), was :712, :701, :686 and :510); "distancia identica dos dois lados de xx/xx SSAs e que nao
  ficasse colado" (owner message 2026-12-03).
- 4: owner 2026-12-07, given as general rules (docs/handoff/historico/round-status-ate-2026-12-14.md:305-306 (was ROUND_STATUS.md:336-337), was :328-329, :317-318, :302-303 and :126-127;
  docs/contracts/gui-behavior.md:313-315, was :294-296; agent notes). The same message asks that table pages
  keep one width while paging (still to study, RECOVERY_BACKLOG.md:223, was :384, was :346).
- 5: AGENTS.md "Padrao de popup"; an earlier wording for the column selector in
  docs/contracts/gui-behavior.md:22-24. That selector is a window of its own with the native X
  since 2026-12-03 (owner answers 2026-12-03, point 6; docs/contracts/gui-behavior.md:140, was :126), so
  the popup rule no longer applies to it.
- 6: owner 2026-12-09, "eu nao falei 500x" (docs/contracts/gui-behavior.md:345-351, was :320-326; agent notes).
  Older wording, owner questionnaire 2026-12-07 item 3: the tabs reach the end of the bar with the
  line under them and the box does not grow wider (still true: the window is as wide as the bar).
  Replaces "each as wide as its own title" (docs/contracts/gui-behavior.md:71) and "its title
  plus an equal share of the free width" of 2026-12-07 (docs/contracts/gui-behavior.md:350-351, was :325-326).
- 7: owner 2026-12-09 (docs/contracts/gui-behavior.md:352-358, was :327-333;
  docs/contracts/functional-coverage.md:100-101); earlier "verborragia" and "texto cringe"
  (owner message 2026-12-03) and owner questionnaire 2026-12-07 item 4. Replaces "Titles and
  labels in `fontSizeLabel`" of 2026-12-03 (docs/contracts/gui-behavior.md:223-224, was :209-210) for the
  names of options.
- 8: owner 2026-12-09 (docs/contracts/gui-behavior.md:359-362, was :334-337); earlier, one label width in the
  compact grid (owner 2026-12-03, A01; docs/contracts/preferences-schema.md:36-39).
- 9: owner 2026-12-09 (rule 9 above; no other written record found). Replaces "Tema and
  Densidade are as wide as their longest choice" (docs/contracts/gui-behavior.md:74-75).
- 10: owner 2026-12-09 (docs/contracts/preferences-schema.md:103-105 for the SAM and Outros tabs).
- 11: owner 2026-12-09, "na parte grafica e somente no texto exibido pode colocar acentos" (agent
  notes; .clawness/handoff.md:8). Replaces "texto de interface em PT-BR sem acento", an agent
  summary of 2026-12-03 (`.clawness/work/sessao-2026-12-03/plano-ui-relatorios-v2.md:96`).
- 12: owner questionnaire 2026-12-08 item 11, "nao mexer na opcao padrao", and the message of that
  day, "nao coloque de jeito nenhum no normal" (agent notes;
  docs/contracts/gui-behavior.md:160-162, was :146-148).
- 13: AGENTS.md; earlier, the plan of 2026-08-06
  (docs/plans/2026-08-06-sam-ssa-analytics-alignment.md:64) and a 24 px button and 8 px gap
  the owner did not ask for, undone on 2026-11-04
  (`.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:413`).
- 14: the owner's global instructions, 2026-12-05 (.clawness/handoff.md:667).
- 15: owner 2026-12-07, "se voce ja tinha tomado essa decisao porque fingir que eu estava
  escolhendo?" (RECOVERY_BACKLOG.md:223, was :384, was :346), and owner questionnaire 2026-12-08 item 26 (agent notes).

### 2.1 General look (rules 2, 3, 4 and 13 above)

16. Buttons are discreet, with little text or an icon; never a big button carrying a sentence, and
    no screen crowded with buttons. "botoes discretos bonitos com pouco texto ou icones" (owner
    message 2026-12-03); "nao quero entupir de botao na interface" (owner 2026-12-06;
    RECOVERY_BACKLOG.md:222, was :382, was :344).
17. Nothing the owner did not ask for: no extra button, counter or keyboard shortcut, above all in
    the prime space of the screen. "nunca pedi que fizesse o botao de relacoes com o numero de
    relacoes" (owner message 2026-12-03); "Tirar o atalho" (owner questionnaire 2026-12-08 item 26).
18. A redesign never drops an existing option. "nao percad demais opcoes" (owner questionnaire
    2026-12-08 item 15).
19. One feature, one form: a control that exists in one place comes in the same form to the
    equivalent places, and a treatment given to one area is checked for the others. "por
    consistencia, com a mesma boa interface" (owner 2026-12-06; docs/backlog/concluidos.md:48 (was RECOVERY_BACKLOG.md:381), was :343); the same
    question for the areas of MOCKUP 1 (owner 2026-12-03; docs/handoff/historico/round-status-ate-2026-12-14.md:907-908 (was ROUND_STATUS.md:938-939), was :930-931, :919-920, :904-905 and :728-729).
20. The controls of one bar have one height and the icon buttons of a group one size; an editable
    field looks different from a field that only shows a value (owner 2026-12-04;
    docs/handoff/historico/round-status-ate-2026-12-14.md:687-691 (was ROUND_STATUS.md:718-722), was :710-714, :699-703, :684-688 and :508-512).
21. Icons stay legible: every icon button keeps one drawing size and a small button only has a
    smaller box. "o pequeno esta muito pequeno" (owner 2026-12-03, about the legibility of the
    small icon; .clawness/handoff.md:1340-1341). The sizes (drawing 16 px, boxes 26 and 20 px)
    are Claude's design.
22. Arrows are chevron drawings of the icon set at the standard size, never letters. "tem certeza
    que obedecem ao apdrao definido com svg?" (owner questionnaire 2026-12-08 item 15;
    `.clawness/work/review_2026-12-08/regras_execucao_2026-12-08.md:13-14`). Where this meets rule
    12 (the arrow between two relations of the normal details), rule 12 wins until the owner
    decides (docs/contracts/gui-behavior.md:160-162, was :146-148).
23. A second window never blocks the main window, and no window stays always on top. "a analise
    nao deve nem pode travar o uso da janela embaixo" (owner questionnaire 2026-12-08 item 18);
    (owner 2026-11-29; .clawness/handoff.md:2297).
24. A window closes with the native X of its title bar, with no big "Fechar" button inside it. "em
    vez de um simples x nativo na janela" (owner message 2026-12-03; owner answers 2026-12-03,
    point 6).
25. A window opens on the screen of the main window; Preferencias centers there on every opening.
    "deveria estar na mesma tela" (owner message 2026-12-03); "pqp ja falei, b nao complique"
    (owner answers 2026-12-03, point 5; docs/contracts/gui-behavior.md:220-221, was :206-207).
26. The screen never freezes: no file, database or process work on the GUI thread, anywhere in the
    program. "na thread da tela pode congelar" (owner 2026-12-04, P148 o7; RECOVERY_BACKLOG.md:217, was :376, was :338;
    docs/handoff/historico/round-status-ate-2026-12-14.md:558-559 (was ROUND_STATUS.md:589-590), was :581-582, :570-571, :555-556 and :379-380; docs/architecture/program-structure.md:65-68).
27. The screen is the filter: nothing the user marked is dropped, cleared or shown empty without a
    notice, and a form never offers choices that contradict each other. "inconsistencia grafica de
    exibicao x dados filtrados" (owner questionnaire 2026-12-08 item 4); "sem escolhas
    contraditorias" (owner 2026-12-01; docs/backlog/concluidos.md:47 (was RECOVERY_BACKLOG.md:375), was :337).
28. An action changes only what is on screen (a default applied on a search tab changes that tab
    only). "se nao esta na tela, nao pode, e erro grave" (owner 2026-12-04, P148 o10;
    RECOVERY_BACKLOG.md:217, was :376, was :338).
29. A trigger that should be automatic gets no button: "Atualizar opcoes" went away and "Tentar de
    novo" shows only after a cancel or a failure (owner questionnaire 2026-12-08 item 9). A costly
    result is not made by itself: "Gerar grafico" stays, "nao pode ficar caro" (owner correction
    2026-12-08 22h40; `.clawness/work/review_2026-12-08/regras_execucao_2026-12-08.md:9`); replaces
    the answer "Gerar sozinho a cada mudanca" of item 3.
30. A required field that is missing or wrong gets a double outline in the accent color, and the
    hint of what is missing sits on the field itself, under the mouse; no red text. "contorno duplo
    ... mas sem texto" (owner 2026-12-08, message, items 1 and 2 and the 22h40 correction;
    docs/contracts/sam-ssa-analytics.md:1059-1062). Replaces the red line "Situacao desconhecida"
    (docs/contracts/sam-ssa-analytics.md:1055-1056) and the hint on "Gerar grafico" of item 2.
31. A message row is one line high; a cut message shows whole under the mouse. "Uma linha, texto
    inteiro ao passar o mouse (hoje)" (owner questionnaire 2026-12-08 item 22).
32. In an unexpected situation the program says what happened and asks; the user decides (owner
    2026-11-09, said of the data setup, P96; RECOVERY_BACKLOG.md:208, was :360, was :322).
33. A report shown in a window is a real table, never text drawn with pipes (owner 2026-11-02, a
    build refused for it; docs/handoff/historico/round-status-ate-2026-12-14.md:1760 (was ROUND_STATUS.md:1791), was :1783, :1772, :1757 and :1581).
34. A copy action shows a visible confirmation (owner request A4, 2026-11-20 to 23;
    .clawness/handoff.md:2781; the texts are Claude's).

### 2.2 Text and fonts (rules 8 and 11 above)

35. No long explanatory text in buttons, boxes or tabs; an either/or choice that needs words is a
    pair of round exclusive buttons (owner questionnaire 2026-12-07 item 4, his observation; no
    versioned copy of the wording); earlier "verborragia", "texto cringe" (owner message
    2026-12-03) and the details window without its explanatory line (owner 2026-11-12;
    docs/plans/2026-11-04-control-list.md:615-617).
36. A hint under the mouse is a hint, never the job of a button; a button says briefly what it
    does. "confunde acoes de dica com mouse over, funcao de botoes" (owner message 2026-12-03).
37. Plain words on screen: internal names stay off it ("congelar", "scrap"); no first person
    ("padrao do usuario", never "meu padrao"); short menu texts ("Abrir no SAM", "Abrir no SAM
    (navegador)"). "congelar" soa estranho (owner 2026-11-03; docs/contracts/frozen-search.md:64-66);
    "nao use esse termo" (owner message 2026-12-03); "salvar meu padrao e cringe" (owner 2026-12-04;
    RECOVERY_BACKLOG.md:217, was :376, was :338); "que texto enfadonho" (owner message 2026-12-03;
    docs/contracts/gui-behavior.md:60-65).
38. Text is never cut and never overlaps: whole names (owner request A3 of 2026-11-20 to 23;
    .clawness/handoff.md:2780; docs/handoff/historico/round-status-ate-2026-12-14.md:1458 (was ROUND_STATUS.md:1489), was :1481, :1470, :1455 and :1279); a
    list box shows its longest choice whole, "Dezembro" (owner questionnaire 2026-12-08 item 8); a
    menu entry does not carry a cell value that can be huge, "texto cortado em filtrar igual"
    (owner message 2026-12-03); "Camp..." was a regression (2026-12-07; docs/backlog/concluidos.md:49 (was RECOVERY_BACKLOG.md:385), was :347).
39. A name that does not fit its box shows its short form, and the tooltip shows the whole name
    (and the applied value of a filter). "formas curtas e dica" (owner 2026-12-04;
    docs/handoff/historico/round-status-ate-2026-12-14.md:692 (was ROUND_STATUS.md:723), was :715, :704, :689 and :513; docs/contracts/gui-behavior.md:204-214, was :190-200).
40. Font size: one option moves the whole family of sizes together; the smallest size is 11 px; a
    font never shrinks without the owner asking. "sim b e lembre que sao familias de tanhos" and
    "a" for 11 px (owner answers 2026-12-03, points 9 and 11); "fontes pequenas demais", "diminuiu
    sem intervencao minha" (owner message 2026-12-03). The four steps of the option are a
    Claude choice, not asked to the owner.
    [2026-12-20, P157 (13)] A fifth step above "Maior", "Muito grande" (1.45), and none below
    "Pequena": the recommendation the owner approved ("e logico que sim", 2026-12-20); the name
    is a Claude choice, not asked to the owner. Tests: `tst_PreferencesLook.qml`
    (`test_font_size_offers_one_step_above_larger`) and `tst_PreferencesWindow.qml`
    (`test_largest_letter_keeps_the_window_limits_and_one_tab_width`).
41. Text is drawn the same way on Windows, Linux and macOS (the Qt default); a visual choice for one
    system is checked on Linux and macOS first and goes to the owner. "verifique como ficaria a
    situacao no linux e mac antes de tomar a decisao" (owner questionnaire 2026-12-07 item 1);
    "reverter" (owner 2026-12-08; docs/handoff/historico/round-status-ate-2026-12-14.md:184-189 (was ROUND_STATUS.md:215-220), was :207-212, :196-201, :181-186 and :5-10; docs/contracts/gui-behavior.md:321-328, was :302-309).

### 2.3 Tabs (rule 1 above)

42. Every tab bar of the program uses the same standard tabs: search, details, SAM, Analises
    ("Painel do relatorio / Analise customizada", "Juntos / Por periodo"), Preferencias and the
    filter panel. "nao usam as abas que padronizamos"; "As mesmas abas da pesquisa e dos detalhes"
    (owner questionnaire 2026-12-08 item 10 and the message of that day).
43. A fixed first tab ("Pesquisa atual", "Consulta") has no close mark; closing the tab in front
    selects its left neighbour, closing another tab keeps the one in front (owner 2026-11-25, P74,
    and 2026-12-03, A12-A14; .clawness/handoff.md:2452; docs/contracts/frozen-search.md:69-72).

### 2.4 Popups, lists and menus (rule 5 above)

44. A show/hide entry of a menu changes its text (Exibir / Ocultar ...) and shows no check box or
    switch. "mostrar detalhes nao deveria exibir uma chave na interface do menu, isso e horrivel"
    (owner message 2026-12-03; docs/contracts/gui-behavior.md:128-129, was :114-115).
45. "Show all" is a "Todos" check box that marks the boxes, never a separate button. "deveria
    simplesmente quando selecionado marcar as caixas de selecao" (owner message 2026-12-03;
    docs/contracts/gui-behavior.md:239-240, was :225-226).
46. Every list of fields has a check box per field to show or hide it, plus "Todos", as in the tab
    that already had it. "nao tem a bolinha de selecao ... como foi bem feito em outra aba" (owner
    2026-12-08, message and questionnaire item 15).
47. Options sit in their place, not in one more box that opens over it. "abre mais uma caixa
    reaproveitada com interface dos anos 90" (owner message 2026-12-03).

### 2.5 Preferencias (rules 6, 7, 9 and 10 above)

48. Every option of the screen also has its place in Preferencias, organized in tabs; an option
    changed on the screen is saved and Preferencias show the new value. "toda opcao interna tambem
    aparece nas Preferencias" (owner 2026-11-13; docs/plans/2026-11-04-control-list.md:624-626);
    "todas as opcoes espalhadas pela interface devem obrigatoriamente ter o seu equivalente em
    settings" (owner 2026-12-08, message); "Grava, e as Preferencias mostram o valor novo" (owner
    questionnaire 2026-12-08 item 19; docs/contracts/preferences-schema.md:213-215, was :201-203).
49. One option, one control: the theme only in the "Tema" box; the view options of the Exibir menu
    are also in Aparencia and stay in the menu. "so a caixa do Tema" (docs/backlog/historico/backlog-ate-2026-12-15.md:178-179 (was RECOVERY_BACKLOG.md:174-175), was :140-141),
    "Tambem na aba Aparencia" (owner questionnaire 2026-12-07 items 4 and 3; RECOVERY_BACKLOG.md:223, was :384, was :346).
50. Preferencias apply or discard: the choices are save as the user's default, load it, apply and
    discard, and closing without "Aplicar" also undoes a loaded default; going back to the program
    defaults always exists and is a separate action with a warning ("Restaurar tudo" warns like a
    nuclear option and keeps a backup; a list's "Restaurar padrao" asks first). "nunca existe opcao
    de voltar para valores padrao, nunca" (owner message 2026-12-03); "restaurar defaults deveria
    ser uma acao separada com o devido aviso" (owner questionnaire 2026-12-07 item 4;
    docs/backlog/historico/backlog-ate-2026-12-15.md:187-188 (was RECOVERY_BACKLOG.md:183-184), was :149-150); "Pergunta antes" (owner questionnaire 2026-12-08 item 21, and
    item 23 for closing without "Aplicar";
    docs/contracts/gui-behavior.md:144-149, was :130-135). The single footer and the draft shown at once are
    Claude choices, not asked to the owner (docs/contracts/gui-behavior.md:274-279, was :255-260).
51. Each option shows its default and has a tip with its effect. "sem mouse over com dica ou
    impacto", "sem valores padrao" (owner message 2026-12-03;
    docs/contracts/gui-behavior.md:241, was :227).
52. Preferencias follow the structure of the screen they set: Filtros avancados with the sub-tabs
    "Avancados" and "Por coluna" as in the filter panel (owner questionnaire 2026-12-08 item 16);
    separate orders for the standard and the compact fields (owner message 2026-12-03).
53. "Preferencias" is an entry of its own in the menu bar, right of "Ajuda", not in Exibir.
    (Position replaced by rule 95, owner 2026-12-10: left of "Ajuda", which stays last.)
    "e nao em exibir, isso e outra inconsistencia basica" (owner message 2026-12-03; "ululante
    sim", owner answers 2026-12-03, point 3; docs/contracts/gui-behavior.md:122-124, was :108-110).

### 2.6 Details panel (rule 12 above)

54. Compact details only: the columns are Automatico, 2 or 3; vertical and horizontal lines in the
    soft border color, the horizontal one from edge to edge; a label is as wide as the widest label
    and never wraps (no 40% cap); a long text takes a whole row in its place and the cell before it
    stretches; the fields keep the chosen order (owner questionnaire 2026-12-08 items 11 to 14 and
    the message of that day; docs/contracts/preferences-schema.md:40-43;
    docs/contracts/gui-behavior.md:166-172, was :152-158).
55. The controls of a box sit inside it: the graph button, the relation arrows and a discreet
    show/hide button inside the relations box, at its top right; no "Relacoes (n)" button. "grafo e
    as setas deveriam estar ancoradas a janela de relacoes" (owner message 2026-12-03;
    docs/contracts/gui-behavior.md:163-165, was :149-151). Two lines since 2026-12-26: "nao precisam ficar lado a
    lado dava muito bem para virar duas linhas com < 1/1 > na parte debaixo"; collapsed, one line (Claude choice: the
    box stays low).

### 2.7 Filters

56. Applied filters: a tag is as wide as its text; a thin horizontal scroll bar shows only when the
    tags do not fit; their font keeps its size (owner message 2026-12-03; owner answers 2026-12-03,
    point 8; owner 2026-12-04, docs/handoff/historico/round-status-ate-2026-12-14.md:689-690 (was ROUND_STATUS.md:720-721), was :712-713, :701-702, :686-687 and :510-511).
57. The per-column filters have the same "Campos..." as the advanced filters (owner 2026-12-06;
    docs/backlog/concluidos.md:48 (was RECOVERY_BACKLOG.md:381), was :343; rule 19). A hidden line that comes back with an active filter, and
    where that choice is saved, are Claude choices, not asked to the owner
    (docs/contracts/gui-behavior.md:450-453, was :438-441 and :399-402).

### 2.8 Analises

58. Natural choices are check boxes, not lists of ready combinations: "Quebra" is three boxes,
    Divisao, Setor and Pessoa, in any combination. "Tres caixas" (owner questionnaire 2026-12-08
    item 5 and the message of that day).
59. Period: the shortcuts in a bubble of their own, one under the other; only "Mostrar calendario"
    stays with the fields; a comfortable spacing that does not fill the row to the right edge,
    because more will come there; the month by its whole name (owner questionnaire 2026-12-08 items
    6 and 8, on the owner's mockup "menospior").
60. Chart labels and numbers are always drawn at a legible size, never hidden and never on top of
    another; when they do not fit they go above the top of the column; a smaller font was refused.
    "so cuida para nao deixar um em cima de outro" (owner 2026-12-08 23h20, C-Q1;
    `.clawness/work/review_2026-12-08/regras_execucao_2026-12-08.md:23-24`;
    docs/plans/2026-11-15-pendencias-pos-0.9.99.md:102-104). Replaces the delivered "Etiquetas de
    grafico so quando cabem" (2026-11-04; docs/plans/2026-11-04-control-list.md:14). The last resort
    that draws one label over another is a Claude choice, open with the owner (RECOVERY_BACKLOG.md
    P162, 2026-12-13).
61. Chart colors after the 12th series: each round turns the hue a little and alternates darker and
    lighter, always at medium luminance (owner questionnaire 2026-12-08 item 20). The band 0.09 to
    0.55 is Claude's reading of "medium", not asked to the owner
    (docs/plans/2026-11-15-pendencias-pos-0.9.99.md:104-106).
62. Charts: legible fonts, twice the height, export in a higher resolution, a plain title of metric
    and period ("SSAs executadas de 202645 a 202648") centered over the data area, and an optional
    legend apart in alphabetical order (owner 2026-12-01, P141 a; docs/backlog/concluidos.md:47 (was RECOVERY_BACKLOG.md:375), was :337;
    .clawness/handoff.md:1753-1756; the centered title: owner 2026-12-04, o9, docs/handoff/historico/round-status-ate-2026-12-14.md:654 (was ROUND_STATUS.md:685), was :677, :666, :651 and :475).
63. Exported images in high resolution on a light or dark background; the transparent background was
    dropped by the owner (owner request A11, 2026-11-20 to 23; .clawness/handoff.md:2788).
64. Export commands are SVG icons with the name of the format, never text buttons. "icones svg com o
    nome do formato ficaria clean ... nao usaremos botoes" (owner questionnaire 2026-12-07 item 2).
65. The Analises window never blocks the main window (rule 23), and its options get a tab of
    Preferencias (owner questionnaire 2026-12-08 item 18; rule 48).

### 2.9 SAM

66. The SAM lives inside the program, in tabs of the main window, never in new windows; a link that
    opens a new window opens a tab; the SAM does not follow the table selection; with a SAM page in
    front, the search, the table and the details stay at the left and the SAM takes a column at the
    right. "nao ter que abrir um monte de janela" (owner 2026-11-29; .clawness/handoff.md:2286-2287;
    RECOVERY_BACKLOG.md:209, was :363, was :325; docs/contracts/gui-behavior.md:660-662, was :648-650 and :603-605); lot E option A (owner
    2026-12-01; docs/contracts/gui-behavior.md:753-758, was :741-746 and :696-701).
67. The dark SAM page uses only Qt's own dark mode, tied to the theme, with a clean icon switch on
    screen; the page look, the zoom and the column width are saved options of Preferencias. "somente
    usar a solucao nativa do proprio qt com escuro" (owner 2026-12-07; RECOVERY_BACKLOG.md:222, was :382, was :344); owner
    questionnaire 2026-12-08 items 17 and 19 (docs/contracts/preferences-schema.md:212-215, was :200-203).
68. Downloads and attachments of the SAM open only when the user asks (owner 2026-11-30, P133;
    RECOVERY_BACKLOG.md:230, was :395, was :351; docs/contracts/gui-behavior.md:728-729, was :716-717 and :671-672).
69. The timeline of an SSA follows the layout of the SAM "Historico de Alteracoes" (owner 2026-11-09;
    docs/audits/2026-11-09-linha-do-tempo-ssa.md:99-100).

### 2.10 Themes and colors (rule 14 above decides any new look)

70. A color tells the state of the data: green with nothing late, red with something late or in
    deviation, blue where there is no number; a trend is not a state, so trend bars are blue (owner
    2026-12-04; docs/handoff/historico/round-status-ate-2026-12-14.md:692-693 (was ROUND_STATUS.md:723-724), was :715-716, :704-705, :689-690 and :513-514; docs/contracts/gui-behavior.md:414-421, was :375-382). The yellow and
    orange limits of 5% and 15% have no owner sentence on record and are not a rule here.
71. Split handles are visible: a bar darker than the window with a lighter middle line, accent colors
    while hovered or dragged (owner 2026-12-04; docs/handoff/historico/round-status-ate-2026-12-14.md:690 (was ROUND_STATUS.md:721), was :713, :702, :687 and :511;
    docs/contracts/gui-behavior.md:196-199, was :182-185). Owner 2026-12-17: the accent colors were
    too strong; hovered or dragged, the bar takes the discreet tone of the scroll bar handle when the
    mouse is over it (palette.mid at 0.75), with no change of size.
72. Theme colors in Aparencia (owner order of 2026-12-09, still open): related color rows together, a
    box with the hex beside each color, the hex under the mouse, a right click copies it, a built-in
    theme is never overwritten, a changed color always offers saving (.clawness/handoff.md:8-10).
    Open in RECOVERY_BACKLOG.md P162 (2026-12-13): rule 82 states the same policy; check the code.
73. ThemePaletteLab, ThemeLab.qml, the theme gallery and their tests stay: they are the visual check
    of the themes (owner 2026-11-09; docs/contracts/sam-ssa-analytics.md:1514-1516; agent notes).

### 2.11 Process before delivery (rules 14 and 15 above; section 3)

74. A fix to a shared control is made in the shared component, for every use. "Corrigir na caixa de
    lista do programa (vale para todas)" (owner questionnaire 2026-12-08 item 7).
75. Before delivering a screen: compile, look at every screen and tab it reaches with captures,
    compare pixel by pixel with the renders of before, and check the quality of the drawing and of
    the fonts. "incluir a verificacao de qualidade grafica e de fontes" (owner 2026-12-03;
    docs/handoff/historico/round-status-ate-2026-12-14.md:834-835 (was ROUND_STATUS.md:865-866), was :857-858, :846-847, :831-832 and :655-656); "compile e verifique visualmente" (owner 2026-12-07;
    docs/handoff/historico/round-status-ate-2026-12-14.md:354 (was ROUND_STATUS.md:385), was :377, :366, :351 and :175); "TESTAR pix a pix isso dai, sem erros" (owner 2026-12-08;
    `.clawness/work/review_2026-12-08/instrucoes_agy_lote3_v2_2026-12-08.md:18`); "achei insuficiente
    a verificacao grafica. amador." (owner 2026-12-08; contexto_fable_2026-12-08.md:72).
76. External models review a screen change against regressions before it is delivered. "cuidado com
    retrocessos chame modelos externos para revisar" (owner 2026-12-07; docs/handoff/historico/round-status-ate-2026-12-14.md:306-307 (was ROUND_STATUS.md:337-338), was :329-330, :318-319, :303-304 and :127-128).
77. A change of the main screen layout: several options studied and drawn to scale, and the owner
    chooses; a mockup is approved before code. "estudar melhores divisoes da tela principal ...
    oferecer algumas opcoes" (owner 2026-12-03; docs/handoff/historico/round-status-ate-2026-12-14.md:881-883 (was ROUND_STATUS.md:912-914), was :904-906, :893-895, :878-880 and :702-704; agent notes).
78. Screen tests run offscreen, with no test window on the owner's screen while he works (owner
    2026-11-29; .clawness/handoff.md:2326-2327); with the owner at the machine, no test that starts a
    console program (owner 2026-12-03; docs/handoff/historico/handoff-atual-ate-2026-12-14.md:112-114 (was docs/handoff/handoff-atual.md:129-131), was :123-125, :119-121, :95-97).
79. Questionnaire answers: an observation the owner typed is his answer, even beside "(sem
    resposta)"; only an observation that defers ("check X before deciding") keeps the item open; the
    options stay within what he complained about; a point he decided is never asked again (owner
    2026-12-08, "sem resposta o que? eu digitei a resposta"; agent notes;
    `.clawness/work/review_2026-12-08/regras_execucao_2026-12-08.md:11`).

### 2.12 Added 2026-12-09 afternoon (owner messages of that afternoon)

80. Every tab of a bar has one width, the width of its widest title, with the title centered;
    it holds for every fixed tab bar (`BrowserTabBar`). "DE NOVO VOCE CRIOU ABAS COM TAMANHOS
    DIFERENTES PUTA QUE APRIU, JUNTOS E POR PERIODO" (owner 2026-12-09). Replaces the contract
    "each tab takes the width of its title, as in a browser" (tst_DetailsTabs.qml before 6586cb8e).
81. Every choice of a screen with a few fixed values is a selection box (combo), every box of a
    group has one width, and the groups use the width of the window in columns: "porque nao
    padronizou tudo com caixa de selecao para manter a interface padronizada"; "espero que tenha
    utilizado melhor colunas em aparencia" (owner 2026-12-09, Aparencia: "Filtros" was a check box).
82. Theme colors: each color shows its hex in a box beside it, the hex on hover and a copy on a
    right click; a typed hex is a draft; "Testar", "Desfazer" and "Salvar" at the top of the colors
    box; a theme of the program is never overwritten; a changed color always offers to save (owner
    2026-12-09; docs/contracts/preferences-schema.md, `user_themes`).
83. A test of the colors that was not saved goes when its window closes (Claude choice
    2026-12-09, shown to the owner with the policy of rule 82; not answered yet; RECOVERY_BACKLOG.md
    P162, 2026-12-13).
84. No text button where an icon fits, in every area, the filter panel included: "porque o botao
    limpar todos ficou imune a alteracoes por simbolos svg em vez de caixas descritivas? nao
    estavamos limpando esses casos?" (owner 2026-12-09). Commands of a dialog (Aplicar, Fechar,
    Cancelar) stay text (Claude reading, shown to the owner).
85. The import arrow points up: "para upload de arquivos importacao a seta e PARA CIMA" (owner
    2026-12-09).
    Replaced 2026-12-16 by the owner: the import arrow points DOWN ("eu estava errado, realmente o icone svg para
    importacao deve ser um icone para baixo e nao para cima"); `SearchAndPager.qml` uses `download` again and
    `tst_SearchBar.qml` pins it.
86. Analises, the period: one box with its fields and the four shortcuts, no box of their own, one
    common outer line; the buttons keep their size; the SOM/ISO calendar always beside it, as high,
    with a scroll bar; "Mes inicial" and "Mes final" in boxes exactly as wide as a year, with the
    same arrows and the short month name; "Selecionar via calendario" is an option (a check box),
    never a command button, with "Data inicial" and "Data final" aligned with the other lines; the
    ISO text says which Thursday ("de sua quinta feira??? de qual delas?"). Owner 2026-12-09.
    Replaces rule 59 (only "Mostrar calendario" with the fields, the shortcuts in a bubble of their
    own).
87. Esc leaves any box without choosing anything (owner 2026-12-09).
88. Analises: "Metricas" holds the data choices, "Grafico" the chart options (the former
    "Quebra", Legenda, Ordenacao, Granularidade and the check boxes), each with a help with a
    scroll bar in the free room at its right; the columns far enough apart ("ta tudo encavalado");
    "Relatorios rapidos" the last box before Divisoes, Setores and Pessoas; Pessoas with a search
    like the others (owner 2026-12-09).

89. Help is never a block of text on the screen: a small "?" beside the title of the box opens it
    in a popup anchored under the "?" (Esc closes). "tire a ajuda voce deixou simplesmente
    horrivel somente deixe uma opcao pequena de ajuda ao lado do titulo como grafico metricas
    etc." (owner 2026-12-09). Replaces the help boxes of rule 88.
90. An option never hides behind a check box that turns it on: "porque caralho selecionar via
    calendario precisa ser selecionado ... coloca a merda de um botao com um simbolo de enter ... e
    deveria estar como primeira opcao" (owner 2026-12-09). In the period: Data inicial / Data final
    first, always open, an Enter icon applies the picks. Replaces the check box of rule 86.
91. A group the owner asked to keep in its own inner box stays a box inside the outer one (the
    period shortcuts, "Atalhos"): "apagou a caixa interna dos atalhos de periodo" (owner 2026-12-09).
92. A status line or report never mixes two facts into one claim: say what was verified and how,
    and keep a guess apart ("voce mistura tudo e joga na interface", owner 2026-12-09, after
    "SMMU/MMU1 removido", which joined the default scope SMIN/IEE3 to the lists of week 202650).

93. Screen fixes are made by agy (accept-edits, a brief with the owner's words); Claude checks:
    diff (removed lines first), focused tests, captures of the REAL window (the image the C++
    window test saves, never a harness without the window font), build and portable; a review by
    agy, omp and pi before calling a screen coherent. "conferir, quem arruma e o agy" (owner
    2026-12-09 20h).

94. A number setting is a real range whose value means itself (50 = half), with its default
    beside it; never a sentinel value (0 = "half of the window") explained in a tip, and never a
    text label added in the box to explain a value. The extremes (0 = hide, 100 = the whole space)
    belong to the screen's own controls, not to the number box. "0,50 corresponde a metade nao
    precisa de texto sujando a interface ... deixar faixa entre 30% e 70%" (owner 2026-12-10,
    SAM "Largura da coluna").

95. The menu bar keeps "Ajuda" as the last entry; "Preferencias" sits left of it ("corrija
    deixando na esquerda de ajuda", owner 2026-12-10).
    Replaces the position "right of 'Ajuda'" of rule 53 (the rest of rule 53, an entry of its own
    and not in Exibir, still holds). Cross-reference added 2026-12-10 after the agy audit.

96. A window sized by a number (Preferencias: 800 px scaled by the letter) has stated limits and
    they are reasonable: checked at every letter size, never wider or taller than the work area
    less `Theme.windowEdgeMargin` on each side (`Theme.clampedWindowDimension`), and tested on a
    wide screen too, not only on the 800 px offscreen test screen ("de acordo mas certificar que
    existem limites, e eles sao razoaveis", owner 2026-12-10).

97. Filter panel (owner 2026-12-14): the per-column lines show whole names, never the short table
    headers ("voltaram os textos curtos ... Sit. Loc. Emis."); a name sits next to its box ("mega
    distancia entre o texto identificador do campo e o campo"); two columns of lines never touch
    ("ainda ficam grudados na caixa de texto alheia"); the "Avancados" tab keeps the spacing of
    "Por coluna" ("diminuir o padding do conteudo dos filtros abaixo na tela de avancados").
    Right-aligned names: Claude choice, not asked to the owner (docs/contracts/gui-behavior.md,
    column filters, note of 2026-12-14). The list of "Campos": 3 columns on "Por coluna", 2 on
    "Avancados", never taller than half the window ("3 colunas, metade da janela"; "2 colunas",
    owner questionnaire 2026-12-14 22h). On those lines this rule goes before rule 39 (short form
    with the whole name in the tooltip), and the right-aligned names line up at their right edge,
    not at one left x as in rule 8; the boxes stay at one x (note of 2026-12-15, PR #19 review).

98. Filter cards (owner 2026-12-16, image "de-para pequeno ajuste.png"): a selection box of a card that does not use
    the "=" and "..." buttons ends where the box with "..." of the same column ends, and starts where the card starts;
    the rule is general for every such box, shown or hidden ("a regra nao era somente para o que era exibido, ela
    deve ser geral para qualquer caixa similar que nao usa os campos = diferente ..."). Today: Derivacao, Macro and
    the two week cards (`7fb23f42`); the "x" of an active card stays in the last column, as in the text cards. Test:
    `app/desktop/qml/analytics/tst_AdvancedFilterLines.qml`, `test_cards_without_more_button_align_right_edge_with_text_card`.

99. Labels and names stay on one line (owner 2026-12-16 15h5x, "a quebra de texto que sempre peco para corrigir e
    sempre cito como uma pratica a ser evitada, a menos que inevitavel"). A line wrap is the last resort: first use
    the room the texts give, shorter choice texts inside the boxes ("Fixa em px", "Proporcao da janela"; in "Campos":
    "Padrao", "Compacto (auto)", and "colunas" as "cols" only if really needed), then shorter labels. Case that
    broke it: `c1bd2795` made two labels of Preferencias > Detalhes wrap and removed the `fitPartsGap` that kept the
    Linux fonts inside the window; the before/after captures showed the wrap and it was committed anyway. Check: in
    the before/after captures of section 3 step 3, look for any text that went from one line to two.

## 3. The check before delivering a screen change

1. List the rules of section 2 that the change touches.
2. Search the whole `app/desktop/qml` tree for the same pattern (for example `FilterTabButton`,
   `font.bold`, a `Label` without `SettingsLabel`, a combo width per box), not only the file of
   the request; fix or report every hit.
3. Render every screen and tab the change can reach (offscreen, `QT_QPA_PLATFORM=offscreen`,
   `QT_QPA_FONTDIR`) and compare with the last package; look at the images before saying done.
4. Pin the rule with a test in the area suite (a new test case, never a looser old one).
5. In the report, name each rule checked and each Claude choice.
