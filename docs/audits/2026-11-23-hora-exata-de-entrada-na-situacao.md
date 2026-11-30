# Hora exata de entrada na situacao: o que os relatorios ja trazem (2026-11-23)

Pedido do dono (2026-11-23): a linha do tempo e as transicoes nao aproveitam informacoes que os
relatorios antigos trazem; antes de mudar importacao ou banco, provar com uma varredura (POC).

## O que ja estava resolvido

- As observacoes de situacao de todos os relatorios ja estao no banco desde `44ef2bd`
  (`docs/audits/2026-11-09-linha-do-tempo-ssa.md`). Copia do banco do dono de 2026-11-23:
  2.292.263 observacoes, 103.808 SSAs, de 2022-06-02 a 2026-11-23, 25.638 SSAs com mudanca.
- Por isso a varredura das planilhas (1.985 arquivos, 901 MB, 33 familias) nao precisou ser
  refeita: a POC le o banco (copia pela API de backup, `mode=ro`).

## O que os relatorios trazem e a tela nao usa

Cabecalhos lidos do relatorio mais antigo e do mais novo de cada familia (script so de leitura,
fora do Git). Alem das 22 colunas comuns, 18 familias de estado ("Pendentes de Execucao",
"Em Execucao", "Pendentes de Programar" etc.) trazem "Tempo Total / Desde": a hora em que a SSA
entrou no estado do relatorio. A importacao ja guarda esse valor em `ssa_source_values`
(`column_key = 'tempo_total_desde'`), mas as transicoes usam a hora da primeira planilha que
mostrou a nova situacao (`ssa_situacao_observations.observed_at`).

Exemplo, SSA 202610534 (a mesma do audit de 2026-11-09): o relatorio "Em Execucao" traz
`Desde = 29/07/2026 08:03:45` (o SAM diz "Start Execution 29/07"); a transicao mostra 03/08, a
primeira planilha com SEE.

## Medida (consulta so de leitura, 23 s)

Uma transicao e uma troca de situacao entre duas observacoes seguidas da mesma SSA. A hora exata
e plausivel quando cai entre a observacao anterior e a nova.

| Medida | Valor |
|---|---|
| Transicoes | 39.032 |
| Com "Tempo Total / Desde" no mesmo relatorio | 11.035 (28%) |
| Plausiveis | 6.371 |
| Correcao media das plausiveis | 35 dias antes da planilha |

| Nova situacao | Com Desde | Plausiveis | Antes da observacao anterior | Correcao media (dias) |
|---|---|---|---|---|
| SEE | 2.631 | 2.152 | 477 | 13,7 |
| SPG | 2.381 | 1.769 | 612 | 3,8 |
| STE | 2.279 | 107 | 2.172 | (nao usar) |
| APG | 1.221 | 181 | 1.040 | 4,5 |
| SAD | 978 | 504 | 474 | 1,7 |
| SAS | 882 | 665 | 217 | 1,1 |
| APL | 313 | 309 | 3 | 0,7 |
| AAT | 240 | 147 | 93 | 147,8 |
| SCA | 103 | 1 | 102 | (nao usar) |

Leitura: em "SSAs Executadas" (STE) e nos cancelamentos (SCA) o "Desde" nao e a entrada no
estado; nas familias de execucao e programacao e. A regra de plausibilidade (entre a observacao
anterior e a nova) separa os dois casos sem regra de negocio por situacao.

## Proposta (nao feita; depende do dono)

- Transicoes e linha do tempo: usar `tempo_total_desde` do mesmo relatorio como hora de entrada
  quando plausivel; senao, a hora da planilha, como hoje. So leitura: sem mudar importacao,
  esquema nem dados originais.
- Mostrar qual das duas horas foi usada (exata do relatorio ou primeira planilha).

## Reproduzir

Consulta em `.clawness/work/2026-11-23-exact-entry/exact_entry_poc.sql` (fora do Git): CTE com
`LAG` sobre `ssa_situacao_observations` e juncao com `ssa_source_values` pelo intervalo
`first_timestamp..last_timestamp`; data `dd/mm/aaaa hh:mm:ss` convertida para ISO.
