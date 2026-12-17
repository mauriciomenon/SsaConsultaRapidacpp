# Status Da Rodada

## Branch `v0.9.113-dev` - 2026-12-16 18h05 (vale esta secao)

- Release 0.9.112 publicado: tag `v0.9.112` (-> `b0e15d5d`), merge da PR #19 `1353d3b3` no `master` (GitLab = GitHub),
  `gh release` Latest so Windows 11; resultado inteiro em `docs/release-notes-v0.9.112.md`, secao "Resultado do release
  0.9.112". CI do `master` no conteudo do release: 7 jobs verdes (run 49893383211).
- Ramos: so `master` e `v0.9.113-dev` (criado do `master` com ordem do dono); os mortos foram apagados nos dois
  remotos e no clone.
- Primeiros commits do `v0.9.113-dev`: versao 0.9.113, `*.bkp` no `.gitignore`, resultado do release.
- Fila da 0.9.113: P181 (pedidos do dono de 16/12 16h: unidade no rotulo, "Linhas por pagina", ordem dos filtros,
  textos curtos, compacto automatico e o piso de 136 px no primeiro build de teste, espaco entre as metades de
  Detalhes), as copias do jscpd (`docs/plans/2026-12-15-p166d-copias.md`), P157 (texto do popup "sem dado"), P143 N8.

## O que a 0.9.112 trouxe e por que (para nao regredir)

- Nomes inteiros e com acento na tela; cards de etapa com a lista das SSAs (P157 (2)); a tabela espera a gravacao de
  uma importacao em vez de falhar em 3 s e a barra anda na gravacao (P180 (b), (d); WAL fora por contrato,
  `docs/contracts/sqlite-schema.md:247-248`); janela de progresso sem dona (P180 (1)); Preferencias com duas larguras
  padrao e rotulos de Detalhes numa linha (P179 (2), regra 99 do `docs/development/ui-rules-checklist.md`); log do
  QtTest visivel no CI do Windows (`QT_FORCE_STDERR_LOGGING`). Lista inteira: `CHANGELOG.md`, secao 0.9.112.

Secoes de 2026-12-14 16h05 a 2026-12-16 16h10, palavra por palavra:
`docs/handoff/historico/round-status-2026-12-14-a-2026-12-16.md`. Anteriores (ate 2026-12-14):
`docs/handoff/historico/round-status-ate-2026-12-14.md`.
