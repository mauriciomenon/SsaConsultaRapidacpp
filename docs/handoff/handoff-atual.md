# Handoff (atualizado 2026-12-03), branch `dev` (criada da master 54fd883 com autorizacao do dono)

Nota 2026-12-15: o titulo acima e de 2026-12-03 e fica como registro; o ramo atual e `v0.9.112-dev` e vale a secao
ESTADO do topo. Este arquivo guarda so o estado corrente; a fila esta em `RECOVERY_BACKLOG.md` e o detalhe da rodada em
`ROUND_STATUS.md`.

## ESTADO 2026-12-16 11h10 (acrescentado; vale esta secao)
- Publicado `e1d0871f`. Proximas acoes da proxima conversa: `RECOVERY_BACKLOG.md` P179 (pedidos do dono das 11h: PR #19,
  portatil para o teste do almoco, larguras padronizadas em Preferencias, P177 (3)-(5), nomes de coluna longos nas
  Preferencias, botao compacto/normal nos detalhes). P168 resolvido (dono) e movido para `docs/backlog/concluidos.md`.
- Pacote do `e1d0871f` iniciado as 11h05 (log no scratchpad da sessao, `package_almoco.txt`); ao terminar, copiar o
  portatil para `Downloads\Temp\binarios_recentes` para o dono testar depois das 11h30.

## ESTADO 2026-12-16 10h50 (acrescentado; vale esta secao)
- `v0.9.112-dev` publicado em `510e4256` (GitLab = GitHub) com as PRs #20 e #21 mescladas (complexidade de
  `rescanInternal` e passos de baixo risco de `importDiscoveredFiles`, P175); suite completa 599/599 depois da fusao.
  Os dois ramos foram apagados (ordem do dono); nenhuma worktree. PR #19 (`v0.9.112-dev` -> `master`) segue aberta.
- Proximo, a tarde (dono): proxima versao com os passos de risco medio de `importDiscoveredFiles` e o P166 (d).
  Detalhe: `ROUND_STATUS.md`, secao de 2026-12-16 10h50.

## ESTADO 2026-12-15 23h (acrescentado; vale esta secao)
- Portatil aberto na copia do banco sem erro; revisao externa do dia feita e corrigida; P167 (2) feito; plano do P166 (d)
  em `docs/plans/2026-12-15-p166d-copias.md`. Detalhe: `ROUND_STATUS.md`, secao de 2026-12-15 23h.

## ESTADO 2026-12-15 19h45 (acrescentado; vale esta secao)
- Publicado `376aec60` (GitLab = GitHub); portatil de `d17921f7` em `Downloads\Temp\binarios_recentes`. Estado, provas e
  proximos passos: `ROUND_STATUS.md`, secao de 2026-12-15 19h45; fila: indice do `RECOVERY_BACKLOG.md`.

## ESTADO 2026-12-15 16h45 (acrescentado; vale esta secao)
- Foco so no Windows nesta versao (dono 16h0x: "ignore build debian").
- Hooks dos lotes 1-3 resolvidos (shellcheck, cppcheck, jscpd), P132 (f) instavel corrigido (trava no Windows) e testes
  do SAM 42/42. Estado e motivos em `ROUND_STATUS.md`, secao de 2026-12-15 16h45, e no `RECOVERY_BACKLOG.md` (P71, P132,
  P140, notas de 16h45). Proximo: commits, push, reorganizacao dos controles (decidida pelo dono).

## ESTADO 2026-12-15 15h55 (acrescentado; vale esta secao)
- Historico publicado reescrito (P176): GitLab = GitHub = `892e3ce2`; clones de outros hosts precisam de fetch e
  realinhamento. 0.9.112 nao publicada; PR #19 aberta.
- Lotes 1-3 da fila sem commit (hooks shellcheck, cppcheck e jscpd falharam); estado e ordem em `ROUND_STATUS.md`,
  secao de 2026-12-15 15h55, e no `RECOVERY_BACKLOG.md` (notas de 2026-12-15).

## ESTADO 2026-12-15 11h20 (acrescentado; vale esta secao)
- Ramo `v0.9.112-dev` (0.9.112), PR #19 aberta para o `master`; publicado ate `18f8e92f` (GitLab = GitHub).
- Estado e proximas acoes: `ROUND_STATUS.md`, secao de 2026-12-15 11h20; fila aberta: `RECOVERY_BACKLOG.md` P173 a P177.

## ESTADO 2026-12-14 16h05 (acrescentado; vale esta secao)
- Ramo `v0.9.112-dev` (0.9.112), aberto do `master` depois do merge da PR #18 (`201136a9`). Release 0.9.111 publicada
  (tag `v0.9.111` em `492fad11`).
- Estado do git, o que falta e a ordem das proximas acoes: `ROUND_STATUS.md`, secao de 2026-12-14 16h05.
- Ferramentas novas: `scripts/checks/trava_remocao_testes.py` (teste ou assert removido sem aprovacao falha; aprovacoes em
  `docs/development/approved-test-removals.md`); limite dos testes lentos em `tests/slow_gui_timeouts/` com o runner
  `scripts/lazy_scripts/test-windows.ps1`; pre-commit instalado neste clone (cppcheck e jscpd em todo commit; nota 2026-12-15: so nos commits que alteram
  arquivos C/C++, QML ou JS, pelos filtros `files:` do `.pre-commit-config.yaml`). Regras em
  `AGENTS.md`, secao "Testes".

Secoes anteriores (ate 2026-12-14), palavra por palavra: `docs/handoff/historico/handoff-atual-ate-2026-12-14.md`.
