#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# ///
"""Checks the backlog control files, so a finished item, a broken table row or an open item missing from the index is
found by a tool and not by a reader (owner 2026-12-15: reorganization of the controls, "ja foi decidido").

RECOVERY_BACKLOG.md keeps only the open items: the "Fila aberta" table (6 columns) and, at the top, an index made from
it. Finished items live in docs/backlog/concluidos.md. Checks:
  - every Markdown table row of both files has as many cells as its header (a "|" inside a cell breaks the row);
  - every "Fila aberta" status starts with ABERTO, PARCIAL, BLOQUEADO or EM ANDAMENTO, and an ABERTO one says no
    FEITO (then it is PARCIAL);
  - no ID twice in the "Fila aberta", and no open ID in docs/backlog/concluidos.md;
  - the index at the top is the one --write-index makes from the table (no open item missing from it).

Usage:
  backlog_check.py                 check (pre-commit hook backlog-check and the CI job of the same name)
  backlog_check.py --write-index   rewrite the index of RECOVERY_BACKLOG.md from its "Fila aberta" table
  backlog_check.py --self-test
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

BACKLOG = "RECOVERY_BACKLOG.md"
DONE = "docs/backlog/concluidos.md"
OPEN_HEADING = "### Fila aberta"
INDEX_START = "<!-- indice:inicio -->"
INDEX_END = "<!-- indice:fim -->"
OPEN_COLUMNS = 6
OPEN_STATUSES = ("EM ANDAMENTO", "ABERTO", "PARCIAL", "BLOQUEADO")
SUMMARY_CHARS = 70
STATUS_QUOTE_CHARS = 40
HEADING = re.compile(r"^(#+)\s")
SEPARATOR_CELL = re.compile(r":?-+:?")
CELL_SPLIT = re.compile(r"(?<!\\)\|")
DONE_WORD = re.compile(r"\bFEITO\b")
ITEM_ID = re.compile(r"\bP\d+\b")


def cells(line: str) -> list[str]:
    return [cell.strip() for cell in CELL_SPLIT.split(line.strip().removeprefix("|").removesuffix("|"))]


def is_separator(row: list[str]) -> bool:
    return all(SEPARATOR_CELL.fullmatch(cell) for cell in row)


def numbered_lines(text: str) -> list[tuple[int, str, bool]]:
    """(line number, line, inside a ``` code block) of each line; a fence line counts as inside. A code block holds no
    table and no heading (review of MiniMax, 2026-12-15; open_rows too, review of agy, MiniMax and DeepSeek, 2026-12-16)."""
    lines: list[tuple[int, str, bool]] = []
    fenced = False
    for number, line in enumerate(text.splitlines(), 1):
        fence = line.startswith("```")
        lines.append((number, line, fenced or fence))
        fenced ^= fence
    return lines


def tables(text: str) -> list[list[tuple[int, str]]]:
    """Each Markdown table as its (line number, line) list: header, separator, rows."""
    found: list[list[tuple[int, str]]] = []
    current: list[tuple[int, str]] = []
    for number, line, fenced in numbered_lines(text):
        if line.startswith("|") and not fenced:
            current.append((number, line))
        elif current:
            found.append(current)
            current = []
    if current:
        found.append(current)
    return found


def open_rows(text: str) -> list[tuple[int, list[str]]]:
    """(line number, cells) of the "Fila aberta" rows, header and separator left out. The section ends at the next
    heading of its level or above; a subheading inside it does not cut the table (review of omp, 2026-12-15)."""
    rows: list[tuple[int, list[str]]] = []
    open_level = OPEN_HEADING.index(" ")
    inside = False
    for number, line, fenced in numbered_lines(text):
        if fenced:
            continue
        heading = HEADING.match(line)
        if heading and (not inside or len(heading.group(1)) <= open_level):
            if inside:
                break
            inside = line.startswith(OPEN_HEADING)
        elif inside and line.startswith("|"):
            # an aligned separator (|:---|) is no row either (review of agy, 2026-12-16)
            row = cells(line)
            if row[0] != "ID" and not is_separator(row):
                rows.append((number, row))
    return rows


def status_token(status: str) -> str:
    return next((token for token in OPEN_STATUSES if status.startswith(token)), status.split(" ", 1)[0])


def summary(item: str) -> str:
    text = " ".join(item.replace("`", "").split())
    if len(text) <= SUMMARY_CHARS:
        return text
    return text[:SUMMARY_CHARS].rsplit(" ", 1)[0] + " ..."


def index_block(rows: list[tuple[int, list[str]]]) -> str:
    lines = [INDEX_START, "| ID | Status | Tipo | Item (inicio) |", "|---|---|---|---|"]
    lines += [f"| {c[0]} | {status_token(c[4])} | {c[3]} | {summary(c[2])} |" for _, c in rows if len(c) == OPEN_COLUMNS]
    lines.append(INDEX_END)
    return "\n".join(lines)


def current_index(text: str) -> str | None:
    start, end = text.find(INDEX_START), text.find(INDEX_END)
    return text[start : end + len(INDEX_END)] if 0 <= start < end else None


def problems_of(backlog: str, done: str | None) -> list[str]:
    """The problems of both files; done is None when docs/backlog/concluidos.md does not exist."""
    problems: list[str] = []
    if done is None:
        # without it the "open and also finished" check passed on an empty text (review of agy, 2026-12-15)
        problems.append(f"{DONE}: arquivo nao encontrado; os itens concluidos ficam nele")
        done = ""
    for name, text in ((BACKLOG, backlog), (DONE, done)):
        if sum(line.startswith("```") for line in text.splitlines()) % 2:
            # an open fence hides every table after it (review of MiniMax M4, 2026-12-16)
            problems.append(f"{name}: bloco de codigo ``` sem fechamento; as tabelas depois dele nao sao conferidas")
        for table in tables(text):
            width = len(cells(table[0][1]))
            # the separator line was never checked: a wrong one passed (review of Codex, 2026-12-15)
            separator = cells(table[1][1]) if len(table) > 1 else []
            if len(separator) != width or not is_separator(separator):
                problems.append(f"{name}:{table[0][0] + 1}: a linha depois do cabecalho nao e o separador de {width} colunas")
            problems += [
                f"{name}:{number}: {len(cells(line))} celulas, o cabecalho da tabela tem {width} (um '|' dentro da celula?)"
                for number, line in table[2:]
                if len(cells(line)) != width
            ]
    rows = open_rows(backlog)
    if not rows:
        problems.append(f"{BACKLOG}: tabela '{OPEN_HEADING}' nao encontrada ou vazia")
    seen: dict[str, int] = {}
    for number, row in rows:
        if len(row) != OPEN_COLUMNS:
            # a column added to the whole table also passes the cell count above; without this every check below
            # and the index skipped all rows (review of agy, 2026-12-15)
            problems.append(f"{BACKLOG}:{number}: {len(row)} colunas na '{OPEN_HEADING}', o script espera {OPEN_COLUMNS}")
            continue
        item, status = row[0], row[4]
        if item in seen:
            problems.append(f"{BACKLOG}:{number}: {item} repetido (primeiro na linha {seen[item]})")
        seen.setdefault(item, number)
        if not status.startswith(OPEN_STATUSES):
            problems.append(f"{BACKLOG}:{number}: {item} com status '{status[:STATUS_QUOTE_CHARS]}'; aberto comeca com "
                            f"{', '.join(OPEN_STATUSES)} (item concluido vai para {DONE})")
        elif status.startswith("ABERTO") and DONE_WORD.search(status):
            problems.append(f"{BACKLOG}:{number}: {item} diz ABERTO e FEITO no status: e PARCIAL (ou concluido)")
    done_ids = {found for table in tables(done) for _, line in table[2:] for found in ITEM_ID.findall(cells(line)[0])}
    problems += [
        f"{BACKLOG}:{n}: {row[0]} esta aberto e tambem em {DONE}" for n, row in rows if set(ITEM_ID.findall(row[0])) & done_ids
    ]
    if current_index(backlog) != index_block(rows):
        problems.append(
            f"{BACKLOG}: o indice do topo nao e o da tabela '{OPEN_HEADING}' (item novo, status mudado ou indice "
            "editado a mao): rode uv run --script scripts/checks/backlog_check.py --write-index"
        )
    return problems


def write_index(backlog: str) -> str:
    old = current_index(backlog)
    if old is None:
        raise SystemExit(f"{BACKLOG}: sem os marcadores {INDEX_START} e {INDEX_END}")
    return backlog.replace(old, index_block(open_rows(backlog)), 1)


def self_test() -> None:
    header = "| ID | Prazo | Item | Tipo | Status | Evidencia/onde |\n|---|---|---|---|---|---|\n"
    rows = "| P1 | curto | Um `item` | infra | ABERTO | a |\n| P2 | medio | Outro | teste | PARCIAL: (a) FEITO | b |\n"
    body = f"{OPEN_HEADING} (x)\n\n{header}{rows}\n## Fim\n"
    good = f"# B\n\n{INDEX_START}\n{INDEX_END}\n\n{body}"
    good = write_index(good)
    assert "| P1 | ABERTO | infra | Um item |" in good, good
    done = "| ID | Item | Commit | Evidencia |\n|---|---|---|---|\n| P0, P3 | x | y | z |\n"
    assert problems_of(good, done) == [], problems_of(good, done)
    broken = good.replace("| P1 | curto | Um `item` | infra | ABERTO | a |", "| P1 | curto | Um | item | infra | ABERTO | a |")
    assert any("7 celulas" in p for p in problems_of(broken, done))
    contradicted = good.replace("ABERTO | a |", "ABERTO; (b) FEITO | a |")
    assert any("ABERTO e FEITO" in p for p in problems_of(contradicted, done))
    finished = good.replace("| ABERTO | a |", "| FEITO | a |")
    assert any("P1 com status 'FEITO'" in p for p in problems_of(finished, done))
    repeated = good.replace("| P2 | medio |", "| P1 | medio |")
    assert any("P1 repetido" in p for p in problems_of(repeated, done))
    assert any("tambem em" in p for p in problems_of(good, done.replace("P0, P3", "P2")))
    stale = good.replace("| P2 | PARCIAL |", "| P2 | ABERTO |")
    assert any("indice do topo" in p for p in problems_of(stale, done))
    missing = good.replace(rows, rows + "| P9 | curto | Novo | docs | ABERTO | c |\n")
    assert any("indice do topo" in p for p in problems_of(missing, done))
    split = good.replace("| P2 | medio |", "\n#### Parte 2\n\n| P2 | medio |")
    assert [row[0] for _, row in open_rows(split)] == ["P1", "P2"], open_rows(split)
    widened = write_index(good.replace("| a |", "| a | x |").replace("| b |", "| b | y |")
                          .replace("| Evidencia/onde |\n|---|---|---|---|---|---|", "| Evidencia/onde | Mais |\n|---|---|---|---|---|---|---|"))
    assert any("7 colunas" in p for p in problems_of(widened, done)), problems_of(widened, done)
    assert any("tambem em" in p for p in problems_of(good.replace("| P2 | medio |", "| P2 (a) | medio |"), done.replace("P0, P3", "P2")))
    short_separator = good.replace("|---|---|---|---|---|---|\n| P1", "|---|---|---|---|---|\n| P1")
    assert any("separador de 6 colunas" in p for p in problems_of(short_separator, done)), problems_of(short_separator, done)
    fenced = good.replace("## Fim\n", "## Fim\n\n```\n| a | b |\n| c |\n```\n")
    assert problems_of(fenced, done) == [], problems_of(fenced, done)
    # 2026-12-16 (validation of the 2026-12-15 fixes): a code block inside the open section, an open fence, an aligned
    # separator and a missing concluidos.md
    fenced_open = good.replace(rows, rows + "\n```\n| P7 | x |\n# comentario\n```\n")
    assert problems_of(fenced_open, done) == [] and [r[0] for _, r in open_rows(fenced_open)] == ["P1", "P2"], problems_of(fenced_open, done)
    assert any("sem fechamento" in p for p in problems_of(good + "```\n", done))
    aligned = good.replace("|---|---|---|---|---|---|\n| P1", "|:---|---|---|---|---|---:|\n| P1")
    assert problems_of(aligned, done) == [], problems_of(aligned, done)
    assert any("nao encontrado" in p for p in problems_of(good, None))
    assert summary("x " * 80).endswith(" ...") and len(summary("x " * 80)) <= SUMMARY_CHARS + 4
    assert status_token("EM ANDAMENTO desde ontem") == "EM ANDAMENTO"
    print("backlog_check self-test: ok")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--write-index", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    options = parser.parse_args()
    if options.self_test:
        self_test()
        return 0
    backlog = Path(BACKLOG).read_text(encoding="utf-8")
    if options.write_index:
        Path(BACKLOG).write_text(write_index(backlog), encoding="utf-8", newline="\n")
        print(f"backlog_check: indice reescrito com {len(open_rows(backlog))} itens abertos")
        return 0
    done = Path(DONE).read_text(encoding="utf-8") if Path(DONE).is_file() else None
    problems = problems_of(backlog, done)
    for problem in problems:
        print(problem)
    if problems:
        return 1
    print(f"backlog_check: {len(open_rows(backlog))} itens abertos, indice em dia, tabelas inteiras")
    return 0


if __name__ == "__main__":
    sys.exit(main())
