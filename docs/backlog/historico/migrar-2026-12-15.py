# /// script
# requires-python = ">=3.11"
# ///
"""One-time reorganization of RECOVERY_BACKLOG.md (owner 2026-12-15). Run from the repository root:

  uv run --script <this file> <classificacao.tsv> <manifest.md>

Moves, without changing a byte, the finished rows of the "Fila aberta" and the "Entregue" section to
docs/backlog/concluidos.md, and the old lists and historical sections to docs/backlog/historico/backlog-ate-2026-12-15.md.
In the rows that stay, the only changes are: the canonical status put in front of the old status text, the row
"P153 (correcao)" joined into P153, and the "|" inside the P154 item escaped. Then it proves that every line of the old
file is in one of the new files (whole, or inside its changed row) and writes the manifest with the SHA-256 of each block.
"""

import csv
import hashlib
import re
import sys
from pathlib import Path

BACKLOG = Path("RECOVERY_BACKLOG.md")
DONE = Path("docs/backlog/concluidos.md")
HISTORY = Path("docs/backlog/historico/backlog-ate-2026-12-15.md")
CELL_SPLIT = re.compile(r"(?<!\\)\|")
OPEN_STATUSES = ("EM ANDAMENTO", "ABERTO", "PARCIAL", "BLOQUEADO")


def cells(line):
    return [c.strip() for c in CELL_SPLIT.split(line.strip().removeprefix("|").removesuffix("|"))]


def row(parts):
    return "| " + " | ".join(parts) + " |"


def sha(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def find(lines, prefix, start=0):
    return next(i for i in range(start, len(lines)) if lines[i].startswith(prefix))


def main():
    decisions = {int(r["linha"]): r for r in csv.DictReader(open(sys.argv[1], encoding="utf-8"), delimiter="\t")}
    manifest_path = Path(sys.argv[2])
    old_text = BACKLOG.read_text(encoding="utf-8")
    lines = old_text.split("\n")

    first_list = find(lines, "## Lista integrada das pendencias abertas - 2026-12-13")
    plan = find(lines, "## Plano ativo")
    open_heading = find(lines, "### Fila aberta")
    delivered = find(lines, "### Entregue")
    markers = find(lines, "### Mapa dos marcadores antigos")
    header, separator = lines[open_heading + 2], lines[open_heading + 3]
    table_end = next(i for i in range(open_heading + 4, len(lines)) if not lines[i].startswith("|"))

    kept, moved, changed = [], [], {}
    p153 = None
    for index in range(open_heading + 4, table_end):
        number, line = index + 1, lines[index]
        parts = cells(line)
        decision = decisions[number]["decisao"].strip().upper()
        if parts[0] == "P154" and len(parts) == 7:
            parts = [parts[0], parts[1], parts[2] + " \\| " + parts[3], *parts[4:]]
        if parts[0] == "P153 (correcao)":
            continue  # joined into P153 below
        if parts[0] == "P153":
            p153 = len(kept) if decision != "CONCLUIDO" else ("moved", len(moved))
        if decision == "CONCLUIDO":
            moved.append((number, row(parts) if parts[0] == "P154" else line))
            continue
        if decision not in OPEN_STATUSES:
            raise SystemExit(f"linha {number}: decisao desconhecida {decision!r}")
        if not parts[4].startswith(decision):
            parts[4] = f"{decision}. {parts[4]}"
            kept.append((number, row(parts)))
        else:
            kept.append((number, row(parts) if parts[0] == "P154" else line))

    correction_index = next(i for i in range(open_heading + 4, table_end) if lines[i].startswith("| P153 (correcao)"))
    correction = cells(lines[correction_index])
    joined = (
        f" [linha 'P153 (correcao)' juntada a esta em 2026-12-15, texto inteiro: {correction[2]}; status: "
        f"{correction[4]}; evidencia: {correction[5]}]"
    )
    target = moved if isinstance(p153, tuple) else kept
    position = p153[1] if isinstance(p153, tuple) else p153
    number, text = target[position]
    parts = cells(text)
    parts[2] += joined
    target[position] = (number, row(parts))

    for number, text in kept + moved:
        if text != lines[number - 1]:
            changed[number] = text

    blocks = {
        "lista 2026-12-13 e lista 2026-12-07 (historico)": (first_list, plan),
        "Entregue": (delivered, markers),
        "secoes historicas (Mapa dos marcadores antigos ate o fim)": (markers, len(lines)),
    }
    history = [
        "# Backlog: listas antigas e secoes historicas (ate 2026-12-15)",
        "",
        "Movido de `RECOVERY_BACKLOG.md` em 2026-12-15 (ordem do dono: reorganizacao dos controles), palavra por",
        "palavra. Linhas de origem e SHA-256 de cada bloco: `docs/backlog/historico/manifesto-2026-12-15.md`. Registro:",
        "o status de cada item esta na fila aberta de `RECOVERY_BACKLOG.md` ou em `docs/backlog/concluidos.md`.",
        "",
        *lines[first_list:plan],
        *lines[markers:],
    ]
    done = [
        "# Itens concluidos do backlog",
        "",
        "Movidos de `RECOVERY_BACKLOG.md` em 2026-12-15 (ordem do dono: reorganizacao dos controles), linha por linha,",
        "sem mudar o texto. Um ID que nao esta na fila aberta de `RECOVERY_BACKLOG.md` esta aqui ou nas listas antigas",
        "de `docs/backlog/historico/backlog-ate-2026-12-15.md`. Linhas de origem e SHA-256:",
        "`docs/backlog/historico/manifesto-2026-12-15.md`. Conferido por `scripts/checks/backlog_check.py`.",
        "",
        "## Itens da fila aberta concluidos (movidos em 2026-12-15)",
        "",
        header,
        separator,
        *[text for _, text in moved],
        "",
        "## Entregue (secao do RECOVERY_BACKLOG.md ate 2026-12-15)",
        "",
        *lines[delivered:markers],
    ]
    while done[-1] == "":
        done.pop()
    new_backlog = [
        lines[0],
        "",
        "Fila das pendencias abertas. Reorganizado em 2026-12-15 (ordem do dono): os itens concluidos estao em",
        "`docs/backlog/concluidos.md`; as listas antigas e as secoes historicas, palavra por palavra, em",
        "`docs/backlog/historico/backlog-ate-2026-12-15.md`. Um ID que nao esta no indice abaixo esta num desses",
        "arquivos. Nao existe P15: a numeracao pula de P14 para P16 desde a tabela Entregue (causa nao registrada; os IDs",
        "nao foram renumerados). O indice e a tabela sao conferidos por `scripts/checks/backlog_check.py` (hook",
        "backlog-check do pre-commit e job de mesmo nome no CI); depois de mudar a tabela, rode",
        "`uv run --script scripts/checks/backlog_check.py --write-index`.",
        "",
        "## Indice da fila aberta (gerado da tabela; nao editar a mao)",
        "",
        "<!-- indice:inicio -->",
        "<!-- indice:fim -->",
        "",
        *lines[plan : open_heading],
        "Atualizacao 2026-12-15 (reorganizacao dos controles, ordem do dono): o status de uma linha aberta comeca com",
        "ABERTO, PARCIAL, BLOQUEADO ou EM ANDAMENTO (o texto anterior do status segue depois dele); a linha concluida",
        "sai para `docs/backlog/concluidos.md`. Os paragrafos acima ficam como registro.",
        "",
        lines[open_heading],
        "",
        header,
        separator,
        *[text for _, text in kept],
        "",
    ]
    outputs = {BACKLOG: "\n".join(new_backlog), DONE: "\n".join(done) + "\n", HISTORY: "\n".join(history)}

    # Every old line is in a new file: whole, or (a changed row) inside its new row.
    everything = "\n".join(outputs.values())
    new_lines = set(everything.split("\n"))
    missing = []
    for number, line in enumerate(lines, 1):
        if not line.strip() or line in new_lines:
            continue
        if number in changed or line.startswith("| P153 (correcao)"):
            if all(cell in everything for cell in cells(line)):
                continue
            if line.startswith("| P154") and all(c in everything for c in cells(line.replace(" | obs:", " \\| obs:"))):
                continue
        missing.append(number)
    if missing:
        raise SystemExit(f"linhas do arquivo antigo sem lugar nos novos: {missing[:20]} ({len(missing)})")

    for path, text in outputs.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8", newline="\n")

    report = [
        "# Manifesto da reorganizacao do backlog (2026-12-15)",
        "",
        f"Arquivo antigo: `RECOVERY_BACKLOG.md`, {len(lines)} linhas, SHA-256 `{sha(old_text)}`.",
        "Conferido pelo script da mudanca: cada linha nao vazia do arquivo antigo esta inteira num dos arquivos novos, ou",
        "(linha de tabela mudada) cada celula dela esta no arquivo novo.",
        "",
        "| Bloco | Linhas de origem | Destino | SHA-256 do bloco de origem |",
        "|---|---|---|---|",
    ]
    for name, (start, end) in blocks.items():
        destination = DONE if name == "Entregue" else HISTORY
        report.append(f"| {name} | {start + 1}-{end} | `{destination.as_posix()}` | `{sha(chr(10).join(lines[start:end]))}` |")
    report += [
        "",
        f"Linhas da fila aberta movidas para `{DONE.as_posix()}`: {len(moved)}; ficaram: {len(kept)}.",
        "",
        "| Linha de origem | ID | Destino | SHA-256 da linha de origem | Mudanca |",
        "|---|---|---|---|---|",
    ]
    for number, text in sorted(kept + moved):
        where = "fila aberta" if (number, text) in kept else "concluidos"
        note = "status canonico na frente" if number in changed else "nenhuma"
        if cells(text)[0] == "P153":
            note = "linha 'P153 (correcao)' juntada no item"
        if cells(text)[0] == "P154":
            note = "'|' do item escapado"
        report.append(f"| {number} | {cells(text)[0]} | {where} | `{sha(lines[number - 1])}` | {note} |")
    report.append(f"| {correction_index + 1} | P153 (correcao) | juntada ao P153 | `{sha(lines[correction_index])}` | - |")
    for path, text in outputs.items():
        report.append(f"\nArquivo novo `{path.as_posix()}`: SHA-256 `{sha(text)}`.")
    manifest_path.write_text("\n".join(report) + "\n", encoding="utf-8", newline="\n")
    print(f"movidas {len(moved)}, ficaram {len(kept)}, mudadas {len(changed)}; manifesto {manifest_path}")


main()
