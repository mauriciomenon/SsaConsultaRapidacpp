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

## 3. The check before delivering a screen change

1. List the rules of section 2 that the change touches.
2. Search the whole `app/desktop/qml` tree for the same pattern (for example `FilterTabButton`,
   `font.bold`, a `Label` without `SettingsLabel`, a combo width per box), not only the file of
   the request; fix or report every hit.
3. Render every screen and tab the change can reach (offscreen, `QT_QPA_PLATFORM=offscreen`,
   `QT_QPA_FONTDIR`) and compare with the last package; look at the images before saying done.
4. Pin the rule with a test in the area suite (a new test case, never a looser old one).
5. In the report, name each rule checked and each Claude choice.
</content>
</invoke>
