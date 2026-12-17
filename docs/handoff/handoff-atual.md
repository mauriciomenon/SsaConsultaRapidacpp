# Handoff (atualizado 2026-12-03), branch `dev` (criada da master 54fd883 com autorizacao do dono)

Nota 2026-12-15: o titulo acima e de 2026-12-03 e fica como registro; o ramo atual e `v0.9.112-dev` e vale a secao
ESTADO do topo. Este arquivo guarda so o estado corrente; a fila esta em `RECOVERY_BACKLOG.md` e o detalhe da rodada em
`ROUND_STATUS.md`.

Nota 2026-12-17: o ramo atual e `v0.9.113-dev`; o mapa "Onde ler" abaixo diz o que cada arquivo guarda (regra do dono
de 2026-12-17).

## ESTADO 2026-12-17 11h25 (acrescentado; vale esta secao junto com a de 08h46)
- Copias do jscpd feitas e publicadas (`714ccd58` a `8e30717e`); a 40 fica (motivo no plano). Proxima acao, ordem do
  dono de 11h1x: P182 e P183 (com imagens das escolhas visuais: duas linhas da Descricao, icones do navegador), mais
  coisas baratas (P184 "5. b", P181 (1)), compilar, gerar o pacote, depois seguir o plano (P181, P157, P143 N8).
- Telas: QML pelo agy, o Claude confere (regra do dono de 2026-12-09).
- Nota 13h3x: P182 (2), (3) e a largura do (1), P157 "Sem dados", P183, P184 e P181 (1) e (6) commitados (lista em
  `ROUND_STATUS.md`, nota da mesma hora); pacote, push e PR para o `master` com a sessao principal. Perguntas abertas
  ao dono no questionario `Downloads\Temp\questionario_p182_p183_2026-12-17\questionario.html`.

## ESTADO 2026-12-17 08h46 (acrescentado)
- Release 0.9.112 publicado: tag `v0.9.112`, merge da PR #19 = `1353d3b3`; resultado em `docs/release-notes-v0.9.112.md`.
  Ramos: so `master` e `v0.9.113-dev` (versao 0.9.113), iguais no GitLab e no GitHub. Nenhuma worktree.
- Proxima acao: as copias do jscpd pelo plano `docs/plans/2026-12-15-p166d-copias.md` (ordem do dono de 2026-12-14:
  primeira tarefa da 0.9.113), um commit por linha do plano, build e testes da area em cada um. Depois P182 (lista que
  abre ao clicar num card de etapa) e P183 (abrir a SSA no SAM pelo grafo de derivadas), pedidos do dono de
  2026-12-17, e P181 (Preferencias e ordem dos filtros); P157 e P143 N8 seguem na fila.
- Perguntas ao dono no comeco da sessao (regra: perguntas juntas no comeco): o "pior caso" das etapas sem regra de
  atraso escrita (P182 (3)); as duas linhas da Descricao na lista dos cards (P182 (1)) e as duas variantes do icone de
  navegador do grafo (P183), as duas em questionario com imagem; o texto do popup quando a busca nao tem linhas (P157).
- Antes de cada tag, pacote, merge ou push: `git status --short`; arquivo fora do Git bloqueia ate ser resolvido.

## Onde ler (o que cada arquivo guarda)

No comeco da sessao:
- `docs/handoff/handoff-atual.md` (este arquivo, versionado; Codex, agy e outros): estado corrente, proxima acao,
  perguntas abertas e este mapa. O Claude tem o mesmo em `.clawness/handoff.md` (fora do Git).
- `ROUND_STATUS.md`: estado do ramo, do release e do CI; o que a ultima versao trouxe e por que (para nao regredir).
- `RECOVERY_BACKLOG.md`: fila aberta. Ler o indice do topo (ID, status, inicio do texto) e a linha inteira so do item
  da vez; depois de mudar a tabela, `uv run --script scripts/checks/backlog_check.py --write-index`.
- `AGENTS.md` e `docs/development/agent-review-rules.md`: regras do projeto; o segundo tem as regras de revisao e o
  bloco `Review Summary`, obrigatorias.

So quando a tarefa pede:
- `docs/plans/2026-12-15-p166d-copias.md`: plano das copias do jscpd (proxima tarefa).
- `docs/plans/2026-12-16-complexidade-import.md`: plano da complexidade de `rescanInternal` e `importDiscoveredFiles`
  (P175).
- `docs/development/ui-rules-checklist.md`: regras de tela do dono, com data; ler antes de mudar QML e rodar a secao 3.
- `docs/contracts/sam-ssa-analytics.md`: regras de negocio do SAM (o que cada card de etapa conta, prazos, R01-R12,
  classes de prazo 9.7).
- `docs/contracts/sqlite-schema.md`: esquema e contrato do banco; `docs/contracts/functional-coverage.md`: paridade
  com a GUI Python.
- `docs/development/windows-vm.md`: rotina do host Windows (pre-requisitos, dados, artefatos, limpeza).
- `docs/development/approved-test-removals.md`: remocoes de teste aprovadas pelo dono (a trava do CI le este arquivo);
  `docs/development/rules-history.md`: texto antigo de regras trocadas.
- `CHANGELOG.md` (152 KB: ler so a secao da versao) e `docs/release-notes-v0.9.112.md`: o que cada versao entregou e o
  resultado do ultimo release.
- `%USERPROFILE%\FERRAMENTAS.md`: ferramentas instaladas, versao e caminho;
  `%USERPROFILE%\git\.clawness\tools\trava_remocao_testes\TESTES.md`: regras de teste e de teste visual.

Historico (ninguem le no comeco; procurar ali um ID ou uma decisao antiga):
- `docs/backlog/concluidos.md`: itens concluidos, cada um com a nota do que entregou.
- `docs/backlog/historico/`: o backlog ate 2026-12-15 palavra por palavra (`backlog-ate-2026-12-15.md`), as linhas
  inteiras dos itens encurtados (`linhas-completas-2026-12-15.md`) e o manifesto da reorganizacao.
- `docs/handoff/historico/`: secoes antigas deste arquivo e do `ROUND_STATUS.md`, palavra por palavra.
- `docs/plans/`: planos antigos; `2026-11-04-control-list.md` (secoes B e D) e
  `2026-08-06-sam-ssa-analytics-alignment.md` (decisoes D-01 a D-16) foram varridos para o backlog em 2026-12-04
  (P151).

Secoes de 2026-12-14 16h05 a 2026-12-16 11h10, palavra por palavra:
`docs/handoff/historico/handoff-atual-2026-12-14-a-2026-12-16.md`.

Secoes anteriores (ate 2026-12-14), palavra por palavra: `docs/handoff/historico/handoff-atual-ate-2026-12-14.md`.
