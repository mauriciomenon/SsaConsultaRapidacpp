# Plano de correcao do PR #10 / MR !1 (rev -> master) - 2026-11-04

Fontes consolidadas (todas tratadas como hipotese ate a etapa "Confirmar"):
- **R** = review profundo do Codex: `.clawness/work/codex_deep_review.md` (local, 18 achados + C1/C2).
- **F** = analise de arquitetura: `docs/local/architecture/codebase-deep-dive.md` secao 16 e 18 (local).
- **PR** = comentarios dos revisores no GitHub PR #10 (`gh api repos/mauriciomenon/SsaConsultaRapidacpp/pulls/10/comments`).
- **CI** = `gh pr checks 10`.
- **P** = `RECOVERY_BACKLOG.md`, tabela "Plano ativo".

## Regras para quem executar (Codex ou outro modelo)

1. Ler `AGENTS.md` inteiro, em especial "Regras para agentes delegados". Elas prevalecem sobre este plano.
2. Um item por vez, um commit por item, mensagem com o ID (`[C1]`, `[R9]`...). Sem branch, PR, merge ou tag.
3. Ciclo de cada item, sem pular etapas:
   - **Confirmar**: ler o codigo citado e escrever em uma linha se o achado procede. Se nao procede,
     registrar "refutado: <motivo>" no relatorio e passar ao proximo. Nao corrigir por suposicao.
   - **Teste vermelho**: TEST_CASE/QtTest NOVO que falha no codigo atual. Nunca editar teste existente
     para fazer passar; se um teste existente falhar depois do fix, parar e reportar.
   - **Correcao minima** no ponto de origem; sem refatorar ao redor; sem helper novo generico.
   - **Validar**: `clang-format -i` nos C++ tocados; build oficial; suite da area
     (`ctest -L import`, `-L infra`, `-L presentation`, `-L qml` ou regex do teste); scanners do AGENTS.md.
4. Build Windows: PowerShell nativo, VS dev shell, `$env:VSLANG='1033'`, diretorio
   `build\windows\amd64\msvc\msvc2022_64\dev` (gerado por `scripts\build-windows.ps1`).
   Testes QML lentos nesta maquina (P44): rodar o exe direto se o ctest der timeout.
5. Falha de sandbox (`Access is denied`, certificado, cache) = "nao rodou", nunca resultado.
6. Nunca alterar dados originais do banco, contadores ou textos ja fixados por teste sem decisao do dono.
7. Itens marcados **DONO** nao sao implementados: so listar no relatorio.

## Fase 0 - CI vermelho (bloqueia o merge)

| ID | Item | Acao |
|---|---|---|
| CI1 | job `macos` falhou | `gh run view 41748573324 --log-failed`; separar falha de build/teste de falha do reviewdog/clazy; corrigir so a causa real |
| CI2 | `Analysis`/`CodeQL` falharam | ler o log; se for configuracao do workflow (nao codigo), registrar e nao mexer sem aprovacao |
| CI3 | Codacy, DeepSource, Devin Review, Flawfinder (PR) vermelhos | servicos externos: listar o motivo; nao alterar workflow sem aprovacao |

## Fase 1 - Regressoes desta entrega (alta, menor patch)

| ID | Origem | Onde | Problema | Teste vermelho | Correcao |
|---|---|---|---|---|---|
| C1 | R (C1) | `src/infra/import/DataSetupPort.cpp:287-301`, P46 `79925ad` | Configurar dados recusa XLSX com setor novo (IEE5) porque rejeita qualquer `warning` | setup com XLSX contendo IEE5 termina com banco criado; setup com perda real continua recusado | separar aviso informativo (setor novo) de resultado parcial; nao remover o veto geral |
| A1 | PR (Amazon Q) | `src/infra/import/SsaSpreadsheetMapper.cpp:578` | `raw.at("numero_ssa")` pode lancar se a coluna foi mapeada para slot de relacionada | planilha cujo primeiro numero de SSA cai em `numero_ssa_relacionada_1` nao derruba a importacao | `raw.find` com valor de ausencia; mesma correcao na linha do aviso de numero invalido |
| Q10 | PR (qodo 10) | `SsaSpreadsheetMapper.cpp:597` | log de linha descartada pode ficar enorme | celula de 1 MB gera log truncado | truncar o valor no log (o banco nao muda) |
| T1 | PR (Copilot, cubic) | `app/desktop/qml/components/SsaTable.qml:502` | significado da sigla so no hover da celula | QtTest/QML: celula situacao expoe `Accessible.description` com a descricao | `Accessible.description` na celula; sem mudar layout |
| T2 | PR (cubic) | `AnalyticsChartCanvas.qml:46` | `TextMetrics.width` (glyph) difere de `context.measureText` | teste de limite com o mesmo texto nos dois metodos | usar `advanceWidth` ou a medida do proprio canvas |

## Fase 2 - Perda de dados e estado preso (alta)

Detalhe, cenario e linhas de cada R em `.clawness/work/codex_deep_review.md`, secao do mesmo ID.

| ID | Origem | Onde | Resumo |
|---|---|---|---|
| R9 / F1 | R, F | `src/presentation/PageQueryCoordinator.cpp:48,125,298,362`; `MainViewModel.cpp:152` | cancelar + invalidar + reload perde a transicao terminal: `loading=true` para sempre, fechar nao termina (provavel P49) |
| R12 | R, PR (greptile) | `src/infra/import/ImportFileConsolidator.cpp:790,819` | identidade da fonte checada por caminho e removida por outro: pode apagar planilha nova nunca importada |
| R2 / Q1 | R, PR (qodo 1, greptile) | `SpreadsheetImportWorkflowPort.cpp:367-373`; `SqliteDatabaseBackup.cpp:52` | rescan publica o sidecar de analises antes do banco; cancelamento deixa os dois divergentes |
| R10 | R | `SpreadsheetImportWorkflowPort.cpp:1085,750,2206`; `SqliteDerivadasSync.cpp:184` | importacao acima de 64 arquivos pode desativar derivadas aceitas no lote anterior |
| R3 | R | `SqliteActivityAnalyticsProjection.cpp:216,226`; `SqliteActivityAnalyticsInitializer.cpp:309` (`431d2fa`) | migracao v2 depende de quem abre primeiro (CLI captura sem passar pelo inicializador) |
| R1 | R | `SqliteSsaImportWriter.cpp:727,853`; `SsaImportPolicy.cpp:1255` | referencia aceita torna o banco nao importavel |
| R13 / R14 | R | `src/domain/DerivationGraph.cpp:261,318`; `SqliteDerivadasSync.cpp:130,173,421` | closure do grafo explode (10 mil arestas -> 25 milhoes de linhas); verificacao no-op sem stop token |
| R18 | R | `src/infra/import/XlsxWorkbookReader.cpp:352,613,640` | shared strings expandidas sem limite de memoria (ate 16 GiB) |

## Fase 3 - Media

| ID | Origem | Onde | Resumo |
|---|---|---|---|
| R4 / R5 | R | `MainViewModel.cpp:309,325`; `SearchTabsViewModel.cpp:162,171`; `BrowseViewModel.cpp:204` | encerramento e tempo de vida das pesquisas em aba |
| R6 | R | `SpreadsheetImportWorkflowPort.cpp:264,308,1970` | paridade com o Python no veto de workbook |
| R11 | R | `SqliteConnection.cpp:43`; `TextFilterSqlCompiler.cpp:93,142` | igualdade Unicode (casefold) diverge entre caminhos |
| R15 | R | `SqliteActivityAnalyticsProjection.cpp:354` | `.db` e `.sqlite` de mesmo nome compartilham o sidecar de analises |
| R16 | R | `WorkflowCommandViewModel.cpp:748,799` | avisos associados ao arquivo pelo nome, nao pelo caminho |
| R17 | R | `SsaImportPolicy.cpp:503,1287` | fallback de data troca a prioridade entre fontes |
| F3 | F | `SqliteSsaRepository` + `derivedCountJoinSql` | tabela sem `derivada_de` gera SQL invalido |
| F2 | F | `ensureDerivedCountSummary` | fallback de `qtd_derivadas` 61-66 ms por consulta (**DONO**: estimar, TEMP ou aceitar) |
| F4 | F | `SqliteSsaImportWriter::finish` | commit unico vs busy_timeout 3 s (medir antes) |
| Q7 | PR (qodo 7) | `DataSetupPort.cpp:318` | pasta compartilhada pode redirecionar escrita do sidecar |
| Q9 | PR (qodo 9) | `SqliteActivityAnalyticsProjection.cpp:366` | abrir analises exige escrita na pasta do banco |
| D1 | PR (cubic) | `DetailsViewModel.cpp:456` | reselecionar a SSA deixa `currentRelationIndex_` incoerente |
| D2 | PR (cubic) | `SqliteDerivadasSync.h:38,43` | checagem so por contagem perde troca de aresta; progresso mostra 0 |
| D3 | PR (cubic) | `DerivationGraph.h:93` | prioridade por par e nao por campo em `mergeSources` |
| D4 | PR (cubic) | `WorkflowProgressDialog.qml:732` (= R7) | Copiar/Exportar desabilitados durante a execucao |
| D5 | PR (cubic) | `DesktopMainViewModelFactory.cpp:150` | porta de pesquisa em aba construida sem guarda de pasta temporaria |
| D6 | PR (Copilot) | `AppSpinBox.qml:19` | binding de `value` nao reinstalado quando o valor digitado e igual |

## Fase 4 - Baixa e higiene (pode agrupar por arquivo)

- R7, R8 (log da janela de importacao), F5 (`SqliteConnection` lanca erro em ingles), F6, F7, F8.
- PR cubic "dados sensiveis em log": caminhos completos de banco/arquivo e valores de celula em
  `DatabaseSwitchViewModel.cpp:149`, `DataSetupViewModel.cpp:267`, `ExportViewModel.cpp:134`,
  `MainPreferenceFlowCoordinator.cpp:37`, `WorkflowCommandRunner.cpp:214`, `SsaImportData.h:40`,
  `DerivadasSourceReader.h:33`, `DesktopSmokeScreenshotCapture.cpp:44`. **DONO**: politica de log
  (o app e local e o log ja guarda caminhos; nao mudar sem decisao).
- PR cubic de testes faltando (BrowseQueryState, BrowseRequestCoordinator, SqliteMaintenancePort,
  SqlPredicateBuilder, SqliteDatabaseBackup, SqliteDatabaseValidator, AnalyticsWindow, tooltips):
  adicionar os testes que provam contrato real; nao mudar codigo junto.
- `tools/mem_stress.cpp:219` (`--warmup-pages 1`), `app/cli/main.cpp:19` (`--check-fts5` ignora erro de escrita).
- Catalogo de situacao divergente (F risco 11): `SamSpreadsheetAdapter` usa AIP/ASI, `ColumnCatalog`
  usa ALE/ASL. **DONO** (contrato C-06).
- qodo 2-6 (qmllint de arquivos novos, build macOS, release.yml): conferir; mudancas de workflow e
  release so com aprovacao. qodo 8 / cubic `release.yml:318` (job Arch removido): **DONO**.

## Fase 5 - Pendencias de produto (DONO, nao implementar)

P50 etiqueta por login SOM (onde fica a tabela), P51 opcoes de series zeradas, P52 lista de
regressoes de analises, P53 calendario SOM, P5 tag/release e merge, P49 so depois do R9.

## Relatorio de cada rodada

PT-BR ASCII, abrindo com ENTREGUE/PARCIAL/NAO ACABOU; tabela `ID | confirmado/refutado | teste
novo | commit | comandos e resultado real`; o que ficou para o dono. Depois do push, responder no
PR #10 a cada comentario tratado com o commit.
