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
SUMMARY_CHARS = 100
CELL_SPLIT = re.compile(r"(?<!\\)\|")
DONE_WORD = re.compile(r"\bFEITO\b")
ITEM_ID = re.compile(r"\bP\d+\b")


def cells(line: str) -> list[str]:
    return [cell.strip() for cell in CELL_SPLIT.split(line.strip().removeprefix("|").removesuffix("|"))]


def tables(text: str) -> list[list[tuple[int, str]]]:
    """Each Markdown table as its (line number, line) list: header, separator, rows."""
    found: list[list[tuple[int, str]]] = []
    current: list[tuple[int, str]] = []
    for number, line in enumerate(text.splitlines(), 1):
        if line.startswith("|"):
            current.append((number, line))
        elif current:
            found.append(current)
            current = []
    if current:
        found.append(current)
    return found


def open_rows(text: str) -> list[tuple[int, list[str]]]:
    """(line number, cells) of the "Fila aberta" rows, header and separator left out."""
    rows: list[tuple[int, list[str]]] = []
    inside = False
    for number, line in enumerate(text.splitlines(), 1):
        if line.startswith("#"):
            if inside:
                break
            inside = line.startswith(OPEN_HEADING)
        elif inside and line.startswith("|") and not line.startswith("|---") and cells(line)[0] != "ID":
            rows.append((number, cells(line)))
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


def problems_of(backlog: str, done: str) -> list[str]:
    problems: list[str] = []
    for name, text in ((BACKLOG, backlog), (DONE, done)):
        for table in tables(text):
            width = len(cells(table[0][1]))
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
            continue
        item, status = row[0], row[4]
        if item in seen:
            problems.append(f"{BACKLOG}:{number}: {item} repetido (primeiro na linha {seen[item]})")
        seen.setdefault(item, number)
        if not status.startswith(OPEN_STATUSES):
            problems.append(f"{BACKLOG}:{number}: {item} com status '{status[:40]}'; aberto comeca com {', '.join(OPEN_STATUSES)}"
                            f" (item concluido vai para {DONE})")
        elif status.startswith("ABERTO") and DONE_WORD.search(status):
            problems.append(f"{BACKLOG}:{number}: {item} diz ABERTO e FEITO no status: e PARCIAL (ou concluido)")
    done_ids = {found for table in tables(done) for _, line in table[2:] for found in ITEM_ID.findall(cells(line)[0])}
    problems += [f"{BACKLOG}:{n}: {row[0]} esta aberto e tambem em {DONE}" for n, row in rows if row[0] in done_ids]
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
    done = Path(DONE).read_text(encoding="utf-8") if Path(DONE).is_file() else ""
    problems = problems_of(backlog, done)
    for problem in problems:
        print(problem)
    if problems:
        return 1
    print(f"backlog_check: {len(open_rows(backlog))} itens abertos, indice em dia, tabelas inteiras")
    return 0


if __name__ == "__main__":
    sys.exit(main())
