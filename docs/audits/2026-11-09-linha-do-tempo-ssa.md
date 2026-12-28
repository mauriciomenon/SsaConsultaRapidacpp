# Linha do tempo de SSAs: o que o banco guarda e o que da para recuperar (2026-11-09)

Pedido do dono: separar 10 a 20 SSAs com o processo inteiro (varias etapas, de preferencia varias
execucoes parciais) e verificar, em ambiente controlado, como as informacoes sao gravadas e se da
para recuperar um fluxo temporal das transicoes de estado, como o "Historico de Alteracoes" do SAM
(evento, data/hora, responsavel, grupo de acesso).

## Ambiente

- Copia das 2.076 planilhas da pasta de entrada do dono e copia do banco operacional pela API de
  backup do SQLite, numa pasta de trabalho fora do Git. Nada do dono foi alterado ate a
  instalacao autorizada no fim.
- Varredor independente (C#, nao usa o leitor do app): toda aba de toda planilha, linhas com
  "Numero da SSA" e "Situacao"; data da planilha pelo nome (`_DD-MM-AAAA_HHMMAM`). Exclui o
  relatorio "SSAs Derivadas e Relacionadas": uma linha por relacao, a coluna de situacao lida
  ali nao e a da SSA (o app tambem nao captura essa planilha em valores de origem).
- Releitura completa em Release, codigo do `HEAD`, duas vezes: antes e depois da correcao abaixo.

## Resultado geral

| Medida | Valor |
|---|---|
| Observacoes de situacao nas planilhas | 2.849.549 (102.019 SSAs, 2.067 arquivos) |
| SSAs que mudam de situacao ao longo das planilhas | 24.159 |
| SSAs que voltam a um estado anterior (A > B > A) | 281 (ex. 202505410: AMP > SEE cinco vezes) |
| Banco antes da correcao (`ssa_source_values`) | um intervalo por valor: a volta some e a ordem se perde nas 281 |
| Banco depois da correcao (`ssa_situacao_observations`) | caminho igual ao do varredor em 102.017 de 102.017 SSAs |
| Releitura sem / com a correcao | 987 s / 942 s (pico 3,1 GB); banco 1.632 -> 1.716 MB |
| Releitura do `HEAD` x banco operacional de 2026-11-08 | identicos em `situacao`, `semana_executada`, reprogramacoes, desvios, `valores_originais`, `campos_rank`, eventos e valores de origem |

Correcao (commit `44ef2bd`): `ssa_situacao_observations(numero_ssa, observed_at, situacao)`,
gravada junto com os valores de origem, `INSERT OR IGNORE`, nunca apagada; contrato em
`docs/contracts/sqlite-schema.md`. Teste "Stored situacao observations keep a return to an earlier
state in any file order" (falhou com a gravacao desligada).

## As 16 SSAs

Escolha: as 3 das telas do SAM enviadas pelo dono, as 8 com mais transicoes e 5 com parciais,
reprogramacoes, desvios ou derivacao.

| SSA | Caminho nas planilhas | Eventos distintos | Banco antes | Banco depois |
|---|---|---|---|---|
| 202210363 | AAT > STE | 1 | ok | ok |
| 202610534 | APG > SPG > SEE | 0 | ok | ok |
| 202611605 | SPG | 0 | ok | ok |
| 202505410 | AAT > AMP > SEE > AMP > SEE > AMP > SEE > AMP > SEE > AMP | 20 | perde a ordem | ok |
| 202606333 | ASO > ADM > APV > APG > APV > APG > SPG > SEE > STE | 4 | perde a ordem | ok |
| 202606335 | ASO > ADM > APV > APG > APV > SPG > SEE > SAS > STE | 4 | perde a ordem | ok |
| 202602521 | APG > SPG > SEE > AAT > SEE > SAS > SAD > STE | 0 | perde a ordem | ok |
| 202606429 | APL > APG > SPG > SEE > SAD > SAS > SAD > STE | 0 | perde a ordem | ok |
| 202606611 | APL > APG > SPG > SEE > AAT > AIM > SAS > STE | 2 | ok | ok |
| 202609283 | ASE > APG > AMP > APG > SPG > SAS > SAD > STE | 1 | perde a ordem | ok |
| 202216308 | AIM > AAT > ADM > SEE > SAS > SAD > STE | 3 | ok | ok |
| 202219956 | AIM > APV | 12 | ok | ok |
| 202221154 | ACS | 7 | ok | ok |
| 202509549 | SEE > AMP > SEE > STE | 5 | perde a ordem | ok |
| 202411197 | APV > STE | 5 | ok | ok |
| 202316688 | AIM > ADM | 5 | ok | ok |

O relatorio por SSA (campos, faixas, eventos com responsavel) fica fora do Git, na pasta de
trabalho da sessao (`.clawness/work/reread-2026-11-09/timeline-banco-novo.md`), porque traz nomes.

## Cada passo do Historico de Alteracoes do SAM x o que o banco tem

Conferido nas 3 SSAs das telas (202210363, 202610534, 202611605):

| Passo no SAM | O que o banco tem | Precisao |
|---|---|---|
| Cadastramento (Register) | nada | a data do registro nao vem nas planilhas |
| Aprovacao de cadastro - Setor | nada | idem |
| Aprovacao de cadastro - Divisao | `data_cadastro` | hora exata: nas 3 SSAs `data_cadastro` e a hora desta aprovacao, nao a do registro (ex. 202210363: 01/06/2021 07:45) |
| Programacao (PlanSSA, ScheduleSSA) | `semana_programada`, `responsavel_programacao`; primeiro dia em SPG | semana; dia da primeira planilha em SPG (limite superior) |
| Execucao iniciada | primeiro dia em SEE | dia da primeira planilha em SEE (limite superior) |
| SSA executada parcialmente | eventos `parciais`: `desde`, `ate`, `situacao_da_parcial`, responsavel, descricao | hora exata de cada parcial, quando a SSA aparece no relatorio de execucao parcial |
| Desvio / concluir desvio | eventos `numero_desvios`: `desde`, `ate` | hora exata do inicio (202210363: 02/06/2021 16:26 bate com o SAM) |
| Reprogramacoes | eventos `num_reprogramacoes` | hora exata quando o relatorio de reprogramacoes traz a SSA |
| Espera / concluir aguardo | eventos `registros_espera`, faixas AAT/AMP | hora do evento quando ha relatorio; senao a faixa |
| SSA executada | `semana_executada`; primeiro dia em STE | semana; dia da primeira planilha em STE |
| Aprovacao da execucao - Divisao | nada | nao vem nas planilhas |
| Responsavel e grupo de acesso de cada passo | so o responsavel atual de programacao e de execucao (e seus valores anteriores em `ssa_source_values`) | o grupo de acesso nao vem nas planilhas |

Achados:

1. Entre duas planilhas a transicao fica entre o ultimo dia do estado anterior e o primeiro do
   novo. Ex. 202610534: SPG visto pela primeira vez 28/07 09:28, o SAM diz ScheduleSSA 28/07
   09:03; SEE em 03/08, o SAM diz Start Execution 29/07 (sem planilha entre 28/07 e 03/08).
2. Buracos do acervo nao se recuperam: 202210363 teve parcial em 11/08/2023 no SAM, mas nenhuma
   planilha entre 08/2022 e 07/2025 traz a SSA; `execucao_parcial=1` sem evento de parcial.
3. Parcial aberta chega com `ate` = `desde` + 3 anos (ex. Parcial #15 da 202505410: 02/09/2026
   ate 02/09/2029); quando fecha, chega o `ate` real. As duas versoes ficam como eventos
   separados (mesma regra de duplicacao ja registrada: payload com tempos que correm; decisao
   D1 do dono, P62). Para a linha do tempo, vale a versao da planilha mais nova.
4. O relatorio de execucao parcial mais novo traz o historico inteiro das parciais (202505410:
   Parcial #1 a #15 na planilha de 04/11/2026), entao a ordem das parciais nao depende do acervo
   ter todos os dias.

## Proximos passos possiveis (nao feitos)

- Tela ou relatorio da linha do tempo por SSA juntando faixas de situacao e eventos, no padrao do
  Historico de Alteracoes do SAM (decisao de layout do dono).
- Escolher a versao mais nova de um evento repetido (parcial aberta x fechada) na leitura, sem
  apagar o original (D1/P62).
- Para registro, aprovacoes e grupo de acesso: so a API do SAM ou um relatorio que traga o
  historico; as planilhas atuais nao trazem.

## Reproduzir

Scripts na pasta de trabalho (fora do Git): `situacao-runs.ps1 -Folder <pasta> -Out obs.tsv`
(varredor), `timeline-report.ps1 -Db <ssas.db> -Timeline timeline.db -Out <md> -Ssas <lista>`.

Owner screen rules: all of them in docs/local/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
