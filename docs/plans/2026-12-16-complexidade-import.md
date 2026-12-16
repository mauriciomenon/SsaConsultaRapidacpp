# Plano: complexidade de `rescanInternal` e `importDiscoveredFiles` (P175, 2026-12-16)

Ordem do dono (2026-12-16, "ok 1-4, de acordo, mas os worktrees tem que ficar sob controle"): um ramo proprio para cada
funcao, pelo risco (regra global de 2026-12-14). Ramos no clone principal, sem worktree; merge so com ordem do dono.

- Funcoes: `src/infra/import/SpreadsheetImportWorkflowPort.cpp`, `rescanInternal` (linha 1494, complexidade 62 no
  DeepSource, regra R1000) e `importDiscoveredFiles` (linha 1755, 159).
- Planos de 5 revisores, so leitura (agy, MiniMax M4, DeepSeek V4.1 Flash, Codex e um subagente Opus), fora do Git em
  `.clawness/work/plano_complexidade_2026-12-16/saidas/`.
- Contrato: mensagens, diagnosticos, contadores, ordem de efeitos e cancelamento iguais; nenhum teste existente muda.
  Funcao nova no namespace anonimo quando nao usa membro da classe; membro privado quando usa `stager_`,
  `consolidator_`, `writer_` ou `reportProgress`.
- Medida local (o DeepSource so mede no painel): clang-tidy `readability-function-size` com `BranchThreshold` 1, antes
  e depois de cada commit.

## Ramo `v0.9.112-dev-rescan-internal` (5 de 5 revisores concordam nos passos 1 a 3)

| Passo | O que | Risco | Teste |
|---|---|---|---|
| 0 | `TEST_CASE` novo: o rescan apaga a copia `.ssa-rescan-<banco>-*` abandonada ao lado do banco (hoje sem teste) | - | o proprio |
| 1 | `removeAbandonedRescanCopies` (linhas 1574-1592), namespace anonimo | baixo | passo 0 |
| 2 | contagem do rescan completo (1666-1691) numa funcao do namespace anonimo; o `if (replaceAll)` fica | baixo | "P42 import report attributes every SSA to one winning file" |
| 3 | manifesto e arquivos consolidaveis (1634-1650) numa struct com os dois vetores paralelos | baixo-medio | "incremental rescan consolidates only committed input workbooks", "P99 rescan sets a damaged workbook aside and publishes the others" |
| 4 | marcacao dos consolidados e `preserved` (1705-1723), so se o passo 3 nao bastar; NAO unificar com 2543-2563 (logica diferente) | baixo-medio | os do passo 3 |

Fica como esta (3 ou mais revisores): as guardas 1497-1545 (o lock vive ate o fim da funcao), a lambda
`uncommittedResult` (fixa o " committed=0") e os `catch` 1737-1752 (fronteira de erro). Estimativa: 62 para 40-46.

Nota 2026-12-16 08h45, feito no ramo (`e4c62dd8` a `611b8823`, publicado): passos 0 a 3 e, no lugar do 4, a
consolidacao inteira depois da publicacao (`consolidateRescan`: mover, marcar, `preserved`, journal, aviso; proposta
de agy, DeepSeek e Codex). Desvio do plano, escolha do Claude: `consolidateRescan` e funcao do namespace anonimo que
recebe `consolidator_` e `writer_` por referencia, como o `completeJournal` que ja existia, em vez de membro privado;
assim o `.h` nao muda. Teste novo extra: as contagens `ssa_*` na mensagem do rescan completo (antes sem teste). Os 2
testes novos falharam com o codigo sabotado. Medida (clang-tidy): `rescanInternal` 257 -> 169 linhas, 27 -> 19 desvios,
cognitiva 67 -> 44. Validacao externa: Codex, agy e DeepSeek sem diferenca de comportamento; asserts fracos dos testes
novos apontados por agy e DeepSeek, corrigidos (`611b8823`); MiniMax nao rodou (chave da OpenCode vencida).

## Ramo `v0.9.112-dev-import-discovered-files` (depois do primeiro)

Passos de baixo risco com 3 ou mais revisores: avisos do arquivo no log (2101-2160, membro privado estatico), a
condicao de aviso repetida em 2518 e 2574 (uma variavel ou funcao), as guardas antes da sessao (1815-1858, retorno
`std::optional`), os status de mapeamento repetidos (2183-2228). Os passos de risco alto (corpo do laco, escrita
2337-2444, struct com o estado da rodada) dividem os revisores: Codex, agy e DeepSeek propoem uma struct de estado da
rodada; MiniMax e o subagente nao (tende a "God class", proibida no `AGENTS.md`). Esse ponto vai ao dono antes.

Nota 2026-12-16 08h55, DECIDIDO pelo dono ("de acordo", resposta a recomendacao do Claude): no segundo ramo, sem a
struct de estado da rodada; so os passos de baixo risco, e medir antes de decidir o resto. O ramo de `rescanInternal`
ficou pronto em `v0.9.112-dev-rescan-internal` (nota do plano naquele ramo).
