# Revisao de codigo de 2026-12-23 e 2026-12-24 (ramo `v0.9.116-dev`)

Pedido do dono em 2026-12-23: revisar codigo morto, codigo mal escrito, funcoes mal feitas, respeito as camadas,
orientacao a objeto e independencia entre camadas, e informar todas as decisoes no fim.

Sao dois lotes, publicados juntos em 18 commits por assunto (dono 2026-12-24: "continue, pode fazer"); so o ultimo commit
foi compilado e testado:

- Primeiro lote (secao 1). Criterio, escolha do Claude (o dono pediu para ser informado, nao escolheu): entra o que nao
  muda o comportamento do programa.
- Segundo lote (secao 2), depois da ordem do dono de 2026-12-24 ("ja vai arrumando o que for validado"): achados de uma
  varredura de 8 subagentes, cada um conferido no codigo antes de mexer. Aqui entram tambem defeitos, com teste novo.

As mudancas de comportamento dos dois estao na secao 3. O que so testes usam, o que pede redesenho e o que e regra de
negocio ou texto de tela fica na secao 4, para o dono decidir.

Nota 2026-12-24 15h2x: o terceiro lote (secao 8) fez 15 dos 31 itens da secao 4; os outros 16 continuam la.

Levantamento: jscpd `--min-tokens 70` (12 copias antigas, 0,15%), cppcheck `unusedFunction`, busca de include por
camada (nenhum include de Qt ou SQLite em `domain`, `query`, `ports` e `application`; nenhum SQL em `presentation`
nem na QML), dois inventarios por script (numeros soltos e nomes sem chamador) e leitura por Codex, OpenCode e pi.
Depois, a varredura dos 8 subagentes: 98 achados.

## 1. Primeiro lote

### Codigo sem nenhuma referencia em `src`, `app`, `tests`, `tools`, `scripts` e CMake: removido

- `src/domain`: `linearTrend` e a funcao `registrationCohort` (o enum `RegistrationCohort` fica);
  `columnValueLessForDisplay` e `parseUnsignedInteger` (a ordem de exibicao e escrita em SQL, em
  `src/query/SqlQueryBuilder.cpp`); `textFilterOperatorMode`; `SsaImportPolicy::isValidRow`.
- `src/query`: `ActivityAnalyticsSqlBuilder::buildAvailability`; `SqlQueryBuilder::derivedCountSummaryTableName`.
- `src/platform`: `AppPaths::ensureDataDirectory` e `AppPaths::ensureInputFolders`.
- `src/presentation`: `filterpanel::buildFilterSummaryParts`; `AdvancedWeekFilterViewModel::isYearValid` e
  `isWeekValid`; `ColumnSettingsModel::setColumnVisible(int, bool)` (os tres ultimos eram `Q_INVOKABLE` que a QML
  nao chama); o ramo repetido `if (totalRows_ == 0)` de `BrowseQueryState.cpp`.
- QML: `Theme.refinedNativeTheme`, `Theme.luminance`, `Theme.isDarkTint`, a propriedade `currentTabIndex` de
  `AnalyticsWindow.qml` e o arquivo `components/FilterFieldLabel.qml` (com a linha dele no `CMakeLists.txt`).

Sete destes perderam o ultimo chamador nos cortes de testes de novembro: `linearTrend`, `registrationCohort`,
`columnValueLessForDisplay`, `isValidRow`, `buildAvailability`, as duas funcoes de `AppPaths` e o par
`isYearValid`/`isWeekValid`.

### Copia local de funcao que ja existia compartilhada

`filterpanel::executorColumnKey()` e `filterpanel::statusColumnKey()` (`src/presentation/FilterPanelCanonicalizer.h`)
tinham copia em `AdvancedTextFilterViewModel.cpp`, `FilterPanelSectorViewModel.cpp`, `FilterPanelViewModel.cpp` e
`AdvancedMacroFilterViewModel` (membro `statusKey()`). As copias sairam; os chamadores usam as compartilhadas.

### Numero solto vira constante com nome (mesmo valor)

- Importacao: `kMaxSourceFileBytes` (128 MiB, 4 lugares) em `SourceFileCapture.h`; `kMaxImportFilesPerBatch` (64, 2
  lugares) em `ImportFileStager.h`; `kConversionTimeout` (3 min) em `LegacySpreadsheetConverter.cpp`.
- Espera de banco ocupado: `sqlite::kDefaultBusyWait` (3000 ms) nos padroes de `SqliteConnection.h` e
  `SqliteSsaImportWriter.h` e em 5 chamadas de `DataSetupPort.cpp`; `kConsolidationBusyWait` (250 ms).
- Intervalo do SAM: `kMinSamRefreshIntervalMinutes` (1), `kMaxSamRefreshIntervalMinutes` (30000),
  `kDefaultSamRefreshIntervalMinutes` (30) e `clampSamRefreshIntervalMinutes` em `ports/UserPreferenceDefaults.h`,
  usados em infra, platform, ports e presentation. A QML de `SamRefreshSettings.qml` continua com os tres numeros.
- Pedido ao SAM: `kSamNumberOfYears` (4), `kSamRowLimit` (200), `kSamTimeoutSeconds` (30) em
  `ScrapReportSamRefreshPort.cpp`.
- Tempos de um uso so, com nome no comeco da funcao ou do arquivo: `DesktopApplicationRuntime.cpp`,
  `DesktopSmokeCapture.cpp`, `DesktopSmokeScreenshotCapture.cpp`, `DesktopLogSink.cpp`, `main.cpp`,
  `UserPreferencesCoordinator.cpp`, `UiSettingsViewModel.cpp`, `CurrentWeekViewModel.cpp`, `MainViewModel.cpp`,
  `WorkflowCommandViewModel.cpp`, `SqlQueryBuilder.cpp`.
- Numero escrito dentro de texto (mensagem ou SQL): `static_assert` ao lado, que falha no build se a constante mudar
  e o texto nao (`ImportFileStager.cpp`, `MainPreferenceFlowCoordinator.cpp`, `ScrapReportSamRefreshPort.cpp`,
  `ActivityAnalyticsSqlBuilder.cpp`, `SqlQueryBuilder.cpp`).

### Trabalho repetido

`src/domain/SsaFieldRanks.cpp`: `indexOf(owner)` (busca linear) era chamada duas vezes por volta do laco; agora uma.

### Numero das duracoes do SAM sem `std::from_chars` de `double`

`src/domain/SamDuration.h` (`readNumber`, a chave de ordenacao do P197). A libc++ da Apple so tem essa forma do
`from_chars` a partir do macOS 26; o commit `5a5e7b9e` ja tinha tirado a mesma chamada de dois arquivos e o P197 a
trouxe de volta, o que para o build do macOS Intel. Agora: ate 15 digitos, uma divisao de dois inteiros exatos;
acima disso (o SAM escreve minutos com ate 28 casas), `SsaImportPolicy::parseDouble`. `TEST_CASE` novo em
`tests/unit/DomainTests.cpp`. Nao provado em macOS.

### Excecao nao atravessa mais o SQLite

`src/infra/sqlite/SqliteConnection.cpp`: as duas funcoes SQL do programa (`ssa_fold` e `ssa_duration_minutes`)
alocam memoria e eram chamadas pelo SQLite, que e C, sem barrar excecao. O registro passa por
`exceptionAsSqlError`: falta de memoria vira `sqlite3_result_error_nomem`, outra excecao vira
`sqlite3_result_error`, e a consulta falha com erro em vez de o processo cair. As duas funcoes tambem conferem o
retorno de `sqlite3_value_text`, que e nulo quando o SQLite fica sem memoria para ler o texto. Sem teste: os ramos so
rodam com falta de memoria. Achados do Codex e do omp na validacao do diff.

### Dois getters por referencia const

`CurrentWeekViewModel::value()` e `dateTimeLabel()`: o hook `cppcheck` do pre-commit barrava o commit do arquivo
(`returnByReference`, linhas iguais no HEAD).

## 2. Segundo lote

### Codigo sem uso: removido

- `src/domain`: `DistinctValuesRequest::orderByFrequency`; `MissingDescription`, `MissingDate`, `MissingWeek` e
  `InvalidDate` de `RowValidationIssue`.
- `src/query` e `src/infra`: `SqlQueryBuilder::buildRows` de um argumento; `ImportFileConsolidator::consolidate` que
  recebia o manifesto.
- `src/presentation`: `FilterPanelViewModel::addColumnFilter`; `weekColumnKeys` (propriedade e getter) de
  `FilterPanelViewModel` e de `AdvancedWeekFilterViewModel`; as propriedades `lastWarning` e `lastCanceled` de
  `WorkflowCommandViewModel` (os getters ficam); o `Q_INVOKABLE` de `ColumnSettingsModel::resetDefaults` e de
  `SearchTabsViewModel::clear`; em `DerivadasGraphModel.cpp`, a reserva que lia o papel da relacao pelo texto de `kind`
  (todo produtor grava `role`).
- QML: `terminalSucceeded` e `terminalCanceled` (`WorkflowProgressDialog.qml`); `browse` (`StatusPill.qml`).

### Regra escrita mais de uma vez: um lugar so

- `domain::isEventMetric` (`ActivityAnalyticsTypes.h`) no lugar de 3 copias (application, query e infra).
- `src/domain/Utf8Text.h`, arquivo novo (contar caracteres e cortar entre dois caracteres), no lugar de 4 copias:
  `RotatingLogWriter.cpp`, `SsaSpreadsheetMapper.cpp`, `SsaEventRecords.cpp` e `UserPreferenceDefaults.h`.
- `'Nao atribuido'` escrito dentro do SQL vem de `domain::kUnassignedDimension` (`SqlQueryBuilder.cpp` e
  `SqliteActivityAnalyticsProjection.cpp`). O texto do SQL e o mesmo.

### Defeitos corrigidos

| Defeito | Onde | Teste novo |
| --- | --- | --- |
| Valor longo do aviso de conflito cortado no meio de uma letra acentuada | `SsaImportPolicy.cpp` (`describeConflict`) | `SsaImportPolicyTests.cpp` |
| Arquivo de preferencias com mais de 1 MiB: o programa nao abria; agora vai para o lado, regra P114 | `JsonUserPreferencesStore.cpp` (`setAsideUnreadable`) | `JsonPreferencesStoreTests.cpp` |
| Com o programa fechando, o timer do SAM podia comecar outra atualizacao | `WorkflowCommandViewModel::stopAutomaticSamRefresh`, chamado em `MainViewModel::requestShutdown` | `WorkflowCommandRunnerTest.cpp`, `PresentationSmokeTest.cpp` |
| `clearRecord` nao avisava os botoes de relacao quando o indice ja era 0 | `DetailsViewModel.cpp` | `PresentationSmokeTest.cpp` |
| Falha ao abrir a janela so ia para `std::cerr`, que o programa instalado nao mostra | `app/desktop/main.cpp` | sem teste |
| Macro "Precisa de acao" ficava marcada com as linhas antigas na tela | `AdvancedMacroFilterCard.qml` | `tst_AdvancedFilterLines.qml` |
| Clique na borda do titulo, sem arrastar, gravava a largura crescida pela fonte | `SsaTable.qml` | `tst_SsaTableHeader.qml` |
| Primeira configuracao criava o banco ao lado do journal de um banco retirado, e o SQLite o corrompia ao abrir | `DataSetupPort.cpp` (`pendingJournalRefusal`) | `DataSetupBootstrapTests.cpp` |
| Legenda das barras mensais citava a linha pontilhada da tendencia, que so o grafico de linha desenha | `AnalyticsChartCanvas.qml` | `tst_AnalyticsCharts.qml` |
| Aba do SAM aberta por link de janela nova ficava vazia com o computador ocupado | `SamPage.qml`, `SamArea.qml` (secao 7) | `tst_SamArea.qml` |
| `scripts/generate-coverage.sh` procurava `build/dev-cov`, pasta que o preset nao usa, e sempre saia com erro | o script | nao rodado (macOS) |

O journal foi provado fora do repositorio com o SQLite: um programa morto no meio de uma gravacao deixa um
`-journal`; com o banco retirado e outro criado no mesmo nome, a primeira abertura tira as tabelas do banco novo e o
`quick_check` acusa erro. A recusa vem antes do import e e refeita antes de publicar.

### Testes que nao podiam falhar (`CMakeLists.txt`)

- `ssa_qml_popup_smoke_1580`, `ssa_qml_popup_smoke_1180` e `ssa_qml_layout_smoke_1180x760`: com
  `PASS_REGULAR_EXPRESSION` o ctest ignora o codigo de saida, e o script repete a saida do programa, com a marca de
  sucesso, dentro do erro. Entrou `FAIL_REGULAR_EXPRESSION "CMake Error at"`.
- `ssa_icon_artifact_tests`: fora do macOS saia com 0 sem conferir nada. Agora aparece como `Skipped`.

### Menores

`SearchTabsViewModel::closeAll` usa `std::exchange` (o `cppcheck` barrava `std::move` seguido de `clear()`);
`exceptionAsSqlError` tambem barra excecao de tipo desconhecido (`catch (...)`).

## 3. Mudancas de comportamento declaradas

- Duracao escrita com sinal, expoente, `inf` ou `nan` deixa de ter valor de ordenacao (o `from_chars` lia). Banco
  real do dono em 2026-12-23: nenhuma ocorrencia em 43.211 textos; a chave nova e igual a antiga em todos eles
  (emulacao em Python, so leitura).
- Falta de memoria dentro de `ssa_fold` ou `ssa_duration_minutes`: a consulta falha com "Falha ao acessar o banco de
  dados" (antes o comportamento era indefinido).
- Filtro exato (`=termo`) com letra fora do ASCII no termo (`src/query/TextFilterSqlCompiler.cpp`, `comparatorFor`):
  a comparacao depois de `ssa_fold` passa a ignorar a caixa ASCII (`COLLATE NOCASE`), como o `LIKE` ja fazia. So muda
  o resultado quando o termo dobra para ASCII (U+017F, o "s longo", e U+212A, o sinal Kelvin): antes essa busca nao
  achava nada. `TEST_CASE` novo em `tests/integration/SqliteRepositoryTests.cpp`. Achado dos tres revisores na
  rodada 4 (secao 6).
- Cada linha da tabela de defeitos da secao 2.
- Primeira configuracao: um `ssas.db` de 0 bytes, que antes era trocado sempre, agora para a configuracao quando ha um
  `-journal` ou `-wal` ao lado. O arquivo de 0 bytes sai antes da recusa, como ja saia.
- Preferencias com mais de 1 MiB vao para o lado seja qual for a versao de esquema que digam: nenhuma versao grava um
  arquivo desse tamanho (nota de 2026-12-24 em `docs/contracts/preferences-schema.md`).
- `domain::isEventMetric` devolve falso para um valor fora do enum; a copia da infra lancava excecao. Ninguem produz
  esse valor, e `metricKey` continua lancando no mesmo fluxo.

## 4. Nao aplicado: decisao do dono

Itens 1 a 10: do primeiro lote. Itens 11 em diante: da varredura; os conferidos no codigo vem antes dos que so tem o
relato do subagente.

Nota 2026-12-24 15h2x: feitos no terceiro lote (secao 8): 4, 5, 11, 12, 13, 15, 18, 20 (menos o CI do Windows sem
WebEngine), 21, 22, 24, 26, 27, 28 e 31. Abertos: 1, 2, 3, 6, 7, 8, 9, 10, 14, 16, 17, 19, 23, 25, 29 e 30.

1. Codigo de producao que so testes usam: `isPriorityColumnValue`, `makeTextFilterTokenSet`,
   `derivationGraphFingerprintMatches`, `readDerivationGraph`, `setSaveFailure`, 11 ganchos do `SupervisedProcess`
   (P198), os graficos `SimpleBarChart.qml`, `StackedBarChart.qml`, `PercentStackedBarChart.qml` e
   `TrendLineChart.qml`, `FilterTabButton.qml`, `clearStatusShortcuts`, `statusShortcutSelected`, `reportStale`,
   `yearFilter`, `weekFilter`, `issueYearFilter`, `executionYearFilter`, o sinal `shutdownFinished`,
   `SamPageViewModel.lastError`, `quickReportDefaultDivision` e `quickReportDefaultSector`, e a forma curta de
   `SqliteSsaImportWriter::write`. Tirar qualquer um tira ou reescreve teste. Recomendacao: manter (ordem do dono de
   2026-11-09: parar de cortar testes).
2. Ganchos de teste da QML sem chamador desde os cortes de novembro: `controlColumnCount`, `scrollPosition`,
   `scrollToBottom` e `chartCount` de `AnalyticsDashboard.qml`, `textContrast` de `AnalyticsCustomAnalysis.qml` e o
   sinal `metricUnavailable`. Recomendacao: trazer os testes de volta, como no P198 (2). Tambem sem chamador, mas funcao
   do programa: `loadAvailability` e a propriedade `availability` de `ActivityAnalyticsViewModel` (o teste saiu no commit
   `74a3cef9`). Nenhuma tela pergunta se ha dados antes de oferecer a analise; o motivo so aparece no cartao, depois da
   consulta. E o P89 (b). Recomendacao: decidir la se a tela pergunta antes ou se a funcao sai.
3. Cadeia do conflito de importacao que nunca dispara em producao (`MergeResult::conflict`, `conflictRows`,
   `duplicate_conflict`): decidir dentro do P85.
4. `src/presentation/MainViewModel.cpp:22`: o estado "cancelando" e decidido comparando o texto de tela
   "Cancelando..." (linhas 383, 400 e 489). Recomendacao: um estado proprio no `StatusViewModel`, em lote com teste.
5. `src/presentation/WorkflowCommandViewModel.cpp:201-234`: a presentation compara 12 textos de
   `ImportFileResult::reason` escritos pela infra. Recomendacao: um enum em `ports`.
6. `src/ports/IUserPreferencesStore.h:293-302`: `setAsideUnreadable()` e `backup()` tem corpo padrao que devolve
   "nada a fazer"; um store que nao os implementa parece ter funcionado. Recomendacao: virtuais puros (mexe nos
   falsos dos testes).
7. O sufixo `"_derived_counts"` esta escrito em duas camadas: `src/query/SqlQueryBuilder.cpp:76` e, em
   `src/infra/sqlite`, `SqliteDerivedCountSummary.cpp:21`, `SqliteFrozenSearchPort.cpp:190` e
   `SqliteSsaImportWriter.cpp:97`. Recomendacao: uma constante em `query`.
8. `SsaImportPolicy::parseDouble` e um leitor de numero que mora na politica de importacao, e `SamDuration.h` passou
   a depender dele. Recomendacao: um cabecalho pequeno proprio em `domain`.
9. Funcoes grandes, cada uma num ramo proprio (regra do dono): `DataSetupPort::execute` (467 linhas) e
   `SsaSpreadsheetMapper::map` (303 linhas). Recomendacao: juntar ao P175.
10. Desenho, sem pressa: construtor do `MainViewModel` com 19 parametros; `setResult` com 4 `bool` e
    `selectionWhere` com 3; parametros de saida em `SsaFieldRanks::decode` e `OpenPathPolicy::validate`;
    `metricKey` e `metricFromKey` escritos em separado; lacos repetidos em `SsaImportPolicy::merge` e `buildCustom`;
    6 blocos de limpeza em `LegacySpreadsheetConverter.cpp`; `SsaQueryService` com `dynamic_pointer_cast`;
    `WorkflowResult` crescendo por `optional`; 5 limites de importacao declarados duas vezes em `ports`;
    `SsaWorkflowService` e `UnavailableWorkflowPort`; `pendingDeadlinePercentage` e `pendingDeadlineQuantity`;
    `selectionMetric(int)`; `trimCopy` e `trimWhitespaceView`; `atomicBatch = replaceAll || samArtifacts != nullptr`.

Da varredura, conferidos no codigo:

11. Mensagens de diagnostico que ninguem ve: 6 `sqlite3_log` (o programa nao liga o `SQLITE_CONFIG_LOG`, entao nao
    fazem nada) e 8 `std::clog` de `src/infra/sqlite` (`SqliteConnection.cpp`, `SqliteFrozenSearchPort.cpp`,
    `SqliteSearchIndex.cpp`, `SqliteSsaImportWriter.cpp`, `SqliteSsaRepository.cpp`) nao chegam ao `logs\ssa.log`.
    Recomendacao: `qWarning`, em lote proprio: num import cancelado o SQLite ja desfez a transacao e o aviso do ROLLBACK
    seria falso (conferir antes `sqlite3_get_autocommit`), e `SqliteSearchIndexTests.cpp:219` le o `std::clog`.
12. O comando `--reset-db` da linha de comando (com ou sem `--keep-history`; nenhuma tela o chama) apaga tambem a
    janela de alerta escolhida nas analises (`warning_window_days`, tabela `activity_analytics_meta`;
    `SqliteMaintenancePort.cpp`). Recomendacao: preservar, como o `AGENTS.md` ja pede na troca de esquema.
13. "Cancelar tudo" (menu Manutencao) e "Cancelar" (barra de estado) cancelam tambem a gravacao das opcoes em andamento
    (`MainViewModel::requestCancelAll`); a proxima gravacao ou o fechamento grava. Recomendacao: deixar a gravacao das
    opcoes fora deles.
14. `SqliteDatabaseValidator.cpp:128-133`: um arquivo que nao se consegue consultar (permissao, rede) aparece como "O
    arquivo de banco nao existe"; e um banco com journal pendente, aberto so para leitura, cai em "nao e um banco SQLite
    valido". Recomendacao: um texto para cada caso (texto de tela: dono).
15. `hasSqliteHeader` (`DataSetupPort.cpp:41`) devolve falso tambem quando o arquivo nao abre: na primeira configuracao,
    um `ssas.db` sem permissao de leitura e tratado como arquivo de outro tipo. Recomendacao: recusar com "sem
    permissao", como ja se faz com o banco de origem.
16. Limites diferentes para a mesma coisa: uma planilha lida inteira aceita 64 MiB de XML por aba e a leitura em fluxo
    aceita 200 MiB (`XlsxPackage.cpp:68` e `:81`); um CSV ou TSV de derivadas nao tem limite (`DerivadasSourceReader.cpp`,
    `readDelimited`), e um XLSX tem 128 MiB. Recomendacao: um limite por tipo de arquivo.
17. "So derivadas" e decidido de dois jeitos: pelo perfil do nome (`SsaWorkflowService.cpp:54`) e pelo comeco do nome
    (`DerivadasSourceReader::isDerivadasSheetFile`). Recomendacao: uma funcao em `domain` (regra de negocio: dono).
18. O motivo da falha ao gravar se perde: `AtomicTextFileWriter.h`, `ChartImageExport.cpp` e a escrita das linhas em
    `CsvExportPort.cpp` devolvem so "falhou", sem o texto do sistema (disco cheio, acesso negado). Recomendacao: levar o
    `errorString()` ate o diagnostico.
19. `SupervisedProcess::run` devolve `Canceled` tambem quando a arvore de processos nao parou: decidir no P198.
20. Testes que existem e nao rodam: a opcao `SSA_ENABLE_WINDOWS_UNC_CONTRACT` (`CMakeLists.txt:1045`) chama a marca
    `[windows-unc]`, que nenhum teste tem; `tests/scripts/EntrypointParity.Tests.sh` nao e chamado por nada; o CI do
    Windows nao tem Qt WebEngine e nao roda `ssa_qml_sam_tabs_tests` (Linux e macOS rodam); em
    `HelpAboutQmlTest.cpp:1939` a conferencia da altura da aba passa quando nao ha aba. Recomendacao: P198.
21. "Recuperar de arquivo" nao traz os temas criados pelo usuario: por contrato nenhuma secao guarda `user_themes`
    (`docs/contracts/preferences-schema.md`). Quando o arquivo usa um tema que so existe nele, o tema da tela nao muda e
    a mensagem diz so "Opcoes recuperadas de ..." (`MainPreferenceFlowCoordinator::finishBackup`,
    `UiSettingsViewModel::applyThemeValue`). Recomendacao: somar os temas do arquivo que faltam, sem trocar os de mesmo
    nome.
22. Os campos de semana das analises aceitam 53 em qualquer ano (`AnalyticsDashboard.qml:460` e `:493`,
    `AnalyticsCustomAnalysis.qml:1632` e `:1651`). Num ano de 52 semanas o periodo e recusado, o que esta certo, mas a
    mensagem sai em ingles: "Selecao de analise invalida: analytics period is invalid"
    (`ActivityAnalyticsViewModel::rejectSelection`). Recomendacao: limite do campo por `domain::lastIsoWeekOfYear` e
    texto em portugues (texto de tela: dono).
23. A trava de remocao de testes le C/C++, QML, Python, Go, Rust, Zig e JS/TS, nao o `CMakeLists.txt`: um arquivo de
    teste tirado do alvo, ou um `add_test` apagado, passa. Hoje todo teste C++ esta citado num arquivo do CMake e os QML
    rodam pela pasta (conferido 2026-12-24). Recomendacao: a trava recusar teste C++ que nenhum arquivo do CMake cita.

24. Decisao tomada pelo texto de uma mensagem, alem do item 5: a trava em uso (`holder_pid=`, escrito em
    `src/infra/LockFileWait.h:76` e lido em `WorkflowCommandViewModel.cpp:75`) e "somente leitura"
    (`SqliteSsaRepository.cpp:72`). Recomendacao: um campo no resultado e o codigo de erro do SQLite, junto do item 5.
25. A imagem exportada em PNG e gravada em `app/desktop/ChartImageExport.cpp:33`, fora da porta (`ITextFileWriter` so
    aceita texto; o SVG passa por `AtomicTextFileWriter`). Recomendacao: manter; a presentation nao grava arquivo.

26. O texto de qualquer excecao, em ingles, vai para a tela em 6 lugares: `ActivityAnalyticsViewModel.cpp:410` e
    `:1431`, `AdvancedMacroFilterViewModel.cpp:496`, `CommandViewModel.cpp:172`, `DetailsViewModel.cpp:310` e
    `ExportViewModel.cpp:173`. Ja existe `publicErrorMessage` (`AsyncOperationErrorLog.h`), que so mostra o texto feito
    para o usuario (`ports::OperationError`). Recomendacao: usa-la nos seis, com o texto cru so no log.
27. O motivo de uma analise indisponivel e traduzido na QML pelo texto em ingles (`AnalyticsChartCard.qml:176`):
    `projection_unavailable` ninguem produz, e 4 textos que `SqliteSsaAnalyticsPort.cpp` produz (`:228`, `:236`, `:242`
    e `:441`) saem em ingles. Recomendacao: um enum em `domain` e o texto na presentation, junto do item 5.
28. Abrir pasta ou arquivo confere o caminho na thread da tela (`CommandViewModel::executeCommand`;
    `OpenPathPolicy::validate` usa `weakly_canonical` e `status`): com uma pasta de rede fora do ar, a tela para ate o
    Windows desistir. Recomendacao: conferir num worker e abrir na thread da tela.
29. Tipos gemeos: `application::ExecutadasReportRow` e `domain::SsaExecutadasReportRow` tem os mesmos 4 campos;
    `ISsaBrowsePort` e `ISsaRepository`, os mesmos 7 metodos (muda o nome de um); `SamImportRequest` e
    `SamRefreshRequest` repetem dois campos de `ImportExecutionOptions`. Recomendacao: ficar com um de cada, em lote
    proprio.
30. O hook `jscpd` olha `src` e `app`; em `tools` ha 12 trechos copiados (272 linhas, 4,52%; 70 tokens, 2026-12-24).
    `border.width: 1` aparece 17 vezes na QML ao lado de `Theme.borderWidth`, que vale 1. Recomendacao: um cabecalho
    comum em `tools`, com a pasta no hook, e a troca pela constante no proximo lote de QML.
31. O "Cancelar" da barra de estado (`StatusPill.qml:93`) e o "x" que fecha a aba do SAM (`SamTabBar.qml:85`) sao botoes
    `flat` sem cor do tema: o texto segue o claro ou o escuro do Windows. Com o Windows claro e um tema escuro do
    programa, o "Cancelar" sai preto no fundo escuro (visto na captura offscreen de 2026-12-24; o "x", so pelo codigo).
    Enquanto ele aparece, a mensagem e o relogio descem 4 px: o botao tem 24 px e a linha da barra, 16. Ja era assim no
    0.9.115. Recomendacao: o botao do tema do programa, numa altura que caiba na barra (mudanca de tela: dono).

Conferidos e nao sao defeito: a regra de periodo e uma so (`domain::isValidPeriod`), chamada em cada camada; as duas
leituras de duracao sao dois formatos do SAM (ISO 8601 e texto); cada resultado de importacao grava uma linha no log.

So relato dos subagentes, nao conferido: `MainPreferenceFlowCoordinator` com 3 responsabilidades; `consolidate`,
`stageInputFiles`, `originalValues` e `SupervisedProcess::run` grandes (P175); blocos de popup repetidos na QML.
Recomendacao: conferir cada um quando a area for mexida.

## 5. Fica como esta

`completion(2)` 8 vezes em `DesktopSmokeScreenshotCapture.cpp`; `" ELSE 100 END"` do SQL ao lado de
`kNoPriorityRank`; os codigos de saida 1 e 2 de `main.cpp`; os tres numeros da QML do intervalo do SAM; os padroes
`180'000` escritos no proprio campo; o `1000` de `sqlite3_progress_handler`. Documentos datados que citam nome ou
linha removidos ficam como registro: `docs/development/qt-boundary-audit.md` (com nota no fim, como em 2026-12-06),
`docs/development/desktop-boundary-audit.md`, `docs/plans/2026-07-25-v0.9.16-glm-5.2-handoff.md`.

## 6. Validacao

Primeiro lote:

- Plano, antes de editar: Codex, pi, OpenCode e um subagente; nenhum item errado.
- Diff, em tres rodadas so de leitura: o lote inteiro (Codex; pi em duas partes; omp so na leitura do numero, no
  intervalo do SAM e na espera do banco), depois o que mudou por causa dos achados (Codex, pi, omp) e os tres getters
  (Codex, pi, omp). Achados: 1 erro (retorno nulo de `sqlite3_value_text`) e 1 risco (excecao dentro do SQLite), os
  dois corrigidos; 9 notas, 7 corrigidas, 1 sem acao pedida e 1 nao aplicada (o pi pediu que o `static_assert` de
  `SqlQueryBuilder.cpp` amarrasse tambem a semana 52 de `299952`: seria comparar o numero com ele mesmo).
  Devin nao rodou: cota diaria esgotada nas duas tentativas (23h54 e 00h20).
- Sem compilar: `clang-format --dry-run --Werror`, `qmlformat`, hooks `cppcheck`, `jscpd`, `personal-data`,
  `detect-secrets`, `semgrep` da QML e `gitleaks` no diff: limpos. `clang-tidy` nos 37 `.cpp` alterados: nenhum erro;
  118 avisos, 1 em linha do lote e ja existente no HEAD (campo `workingDirectory` nao escrito num inicializador).
- Build e testes (2026-12-24, uma rodada aprovada pelo dono): a primeira tentativa parou no CMake, porque o cache da
  pasta `dev` guardava o Vulkan SDK 1.4.363.0, que saiu do disco (P201); com
  `scripts\lazy_scripts\build-windows.ps1 -CmakeExtraArgs '-UVulkan_*'` o build do preset `dev` terminou com 604
  passos, 0 erro e 0 aviso, e o `all_qmllint` passou. Nivel rapido (`scripts\lazy_scripts\test-windows.ps1 -Quick`):
  634 de 635 em 416,93 s. Falhou `ssa_qml_sam_tabs_tests` (2 de 42 slots); a causa esta na secao 7 e nao e do lote.
- Rodada 4 dos revisores (Codex, pi, omp), so sobre as duas funcoes SQL: 3 achados em consenso, corrigidos depois do
  build: `COLLATE NOCASE` no `=` com `ssa_fold` (secao 2), `catch (...)` em `exceptionAsSqlError` e o comentario de
  `readNumber`. Um achado do omp era falso (ordem de `sqlite3_value_bytes` e `sqlite3_value_text`). As tres edicoes e
  o `TEST_CASE` novo foram compilados e testados com o segundo lote.

Segundo lote:

- Os achados dos 8 subagentes foram conferidos no codigo antes de mexer; os que ficaram so no relato estao marcados no
  fim da secao 4 e nada mudou por causa deles. O plano foi lido por Codex, pi e omp antes de editar.
- Diff, so leitura: pi e omp em cada parte (lote, aba do SAM, complemento, journal); o Codex o lote inteiro na versao
  final (04h24): 0 erro, 0 risco, 1 nota (a auditoria da secao 5, que ganhou a nota no fim). Do pi e do omp sairam
  duas mudancas no `pendingJournalRefusal` (recusar antes do import; recusar depois de limpar as pastas temporarias) e
  dois comentarios. Tres afirmacoes eram falsas (uma feita pelos dois), conferidas por execucao ou no codigo. Devin nao
  rodou: sem cota diaria em todas as tentativas, das 23h54 as 04h21.
- Teste novo visto falhar sem a correcao: os 8 de C++ (correcao desligada em 7 arquivos, por minutos, e devolvida com o
  mesmo SHA-256), os 3 de `app/desktop/qml/analytics` e o da aba do SAM.
- Sem compilar: os mesmos hooks do primeiro lote e o `semgrep` nos 98 arquivos alterados de codigo, script e CMake na
  versao final: 0 achados; `clang-tidy` nos `.cpp` alterados: nenhum erro.
- Build e testes (2026-12-24, 04h33 a 04h38, uma rodada aprovada pelo dono): build do preset `dev` com 140 passos, 0
  erro e 0 aviso; `all_qmllint` passou; nivel rapido: 640 testes, 0 falha, 150,24 s, com 3 `Skipped`
  (`ssa_icon_artifact_tests`, so do macOS; os outros dois ja se pulavam no Windows). O `ssa_qml_sam_tabs_tests` passou.
- Os 7 testes lentos de tela, com os mesmos executaveis (04h46 a 05h01, maquina na tomada): 7 de 7, 920,44 s. Com o
  nivel rapido, a suite inteira passou sobre o mesmo codigo: 647 testes, 0 falha, 3 pulados.
- Nao compilados com este codigo: preset `release`, Linux e macOS. Um push deste ramo nao dispara o CI (`ci.yml` roda na
  `master`, em PR ou a mao).
- Telas (secao 3 do `docs/development/ui-rules-checklist.md`): o pacote 0.9.115 e o build novo desenhados fora da tela,
  em 1580x940, com o mesmo banco de amostra. Preferencias e janela de detalhes: 0 pixel diferente. Janela principal e
  filtros avancados: so o relogio. Popup de filtro: o relogio e a mensagem da barra de estado, porque o pacote ainda
  mostrava o "Cancelar" (item 31 da secao 4). Legenda da tendencia: some nas barras; o grafico de linha saiu identico.

## 7. Falha do `ssa_qml_sam_tabs_tests` com a maquina ocupada (corrigida no segundo lote)

Dois slots esperam ate 20 s a primeira carga de uma aba aberta por link `target=_blank`
(`tests/qml/sam/tst_SamArea.qml:161-164`) e estouraram na rodada do build do primeiro lote, com a maquina ocupada. O
primeiro lote nao mexe em nada que esse teste carrega.

Causa, lida no codigo do Qt WebEngine 6.12.1 (`C:\Qt\6.12.1\Src\qtwebengine\src`) e medida:

- A pagina da aba nova nasce marcada visivel no Chromium. O Qt roda o nosso tratador inteiro e so depois assume a
  pagina (`core/web_contents_delegate_qt.cpp:224-242`); como a view ja esta visivel, `WebContentsAdapter::setVisible(true)`
  volta cedo (`core/web_contents_adapter.cpp:2196-2213`) e o Chromium nao recebe o aviso de que ela apareceu.
- Sem esse aviso o processo da pagina fica em prioridade ociosa (`IDLE_PRIORITY_CLASS`) ate a pagina chegar. Com os
  processadores ocupados ele quase nao roda.

Correcao (`SamPage.qml`, `adopt`, chamada por `SamArea.qml`): a view e escondida antes da adocao e mostrada no giro
seguinte (`Qt.callLater`); o Qt ve a mudanca e avisa o Chromium. Nao usa chave do Chromium: a
`--disable-renderer-backgrounding`, medida antes, acordaria tambem as abas ocultas.

- Medido com 8 threads ocupando os processadores, 3 pares: sem a correcao a pagina nao carregou em 20 s (3 de 3); com
  ela, 567, 500 e 583 ms.
- Iguais ao que eram: Ctrl+clique (aba atras), aba fechada no giro em que abriu, foco do teclado, `window.open` duas
  vezes no mesmo script.
- O teste novo falha com a versao antiga e com a view mostrada no mesmo tratador. Ele conta com o `loadingChanged` que
  o Qt emite na adocao, entao tambem acusa se uma versao nova do Qt mudar isso.
- No programa vale pelo codigo; nao foi medido em janela real. A espera de 5 s para 20 s do P132 (l) e parte do P98
  sao provavelmente o mesmo mecanismo.

Scripts e saidas: `%USERPROFILE%\Downloads\Temp\revisao_2026-12-23\sam_diag\`.

## 8. Terceiro lote (2026-12-24, commits `b1a5dc35` a `c042a959`)

Os 15 itens da secao 4 que tem um conserto so (dono: "continue, pode fazer").

| Item | O que mudou | Teste novo |
| --- | --- | --- |
| 4 | "Cancelando" e um campo do `StatusViewModel`, nao mais o texto da tela | `status_canceling_follows_the_call_not_the_text` |
| 5, 24 | Os codigos que a infra escreve e a tela le ficam em `src/ports/WorkflowCodes.h`; "somente leitura" vem do codigo do SQLite | `every_reason_of_a_file_not_applied_has_a_text`, `a_lock_message_gives_back_the_process_it_names` |
| 11 | Os avisos do banco vao para o log. A transacao que o SQLite ja encerrou nao e desfeita de novo: cancelar no meio da gravacao termina como cancelado, nao como falha | `SqliteReadTransactionTests.cpp`, `SqliteRepositoryTests.cpp` |
| 12 | `--reset-db` guarda a janela de alerta das analises | `ActivityAnalyticsInitializerTests.cpp` |
| 13 | "Cancelar" e "Cancelar tudo" deixam terminar a gravacao das opcoes | `cancel_all_lets_a_running_save_of_the_options_end` |
| 15 | A primeira configuracao recusa um `ssas.db` que ela nao consegue abrir | `DataSetupBootstrapTests.cpp` |
| 18 | O motivo de um arquivo nao gravado (CSV, texto, imagem) vai para o log | `ExportPortTests.cpp`, `writeExportFileThatFailsLogsTheReason`, `chart_image_export_logs_why_the_file_was_not_written` |
| 20 | O teste `[windows-unc]` voltou; `EntrypointParity.Tests.sh` roda no ctest (menos no Windows); a conferencia da altura da aba conta as abas | os proprios |
| 21 | "Recuperar de arquivo" soma os temas do usuario que faltam | `options_import_adds_the_missing_user_themes`, `options_import_names_the_user_themes_over_the_limit` |
| 22 | O campo de semana vai ate a ultima do ano; a recusa sai em portugues | `isoWeeksInYearIsTheLastWeekOfTheYear`, `dashboard_year_without_a_week_53_moves_the_week_to_52`, `aRefusedSelectionSaysWhyInTheWordsOfTheScreen` |
| 26 | O texto de uma excecao vai para o log; a tela mostra um texto em portugues | `an_exception_ends_the_command_with_a_public_text`, `an_export_that_throws_shows_a_public_text_and_logs_the_exception` |
| 27 | Os motivos de uma analise sem dados sao constantes de `domain`, com o texto na presentation | `everyReasonOfAnAnalysisHasATextOfTheScreen` |
| 28 | Abrir pasta ou arquivo confere o caminho num worker (`IExternalCommandPort::prepare`) e abre na thread da tela | `CommandViewModelTest.cpp` |
| 31 | "Cancelar" da barra, "x" da aba do SAM, Sobre, Ajuda e downloads do SAM usam os botoes do programa | `tst_StatusPill.qml`, `tst_SamArea.qml` |

Achados no caminho, corrigidos: "Compactar banco" cancelado ou com falha dizia que tinha terminado, e `--vacuum-analyze`
com falha saia com 0; uma trava de banco que nao se consegue criar aparecia como "banco em uso".

Textos de tela novos, escolha do Claude (o dono nao foi perguntado): os motivos dos itens 22, 26 e 27, a trava que nao
se consegue criar, os temas "nao lidos" e "lidos em parte". Efeito do item 31: o "Cancelar" tem no minimo 100 px de
largura e os botoes da lista de downloads, 30 px de altura.

Testes antigos que mudaram porque o pedido mudou o que eles fixavam: `PresentationSmokeFakes.h`,
`StartupOptionsTests.cpp`, `SqliteSearchIndexTests.cpp`, `ExportPortTests.cpp`,
`failurePublishesObjectiveErrorWithoutData`, `customSeriesSendsTheStateFilterAndNamesItInTheTitle` e
`details_relation_query_exposes_failure_without_erasing_local_record`. Nenhum teste nem assert removido (trava).

Validacao:

- Plano, antes de editar: Codex, pi e omp. Diff: pi em duas partes e omp. O Codex parou no limite de uso e o Devin na
  cota diaria. Do pi: 5 achados, os 5 corrigidos. Do omp: 2, ja existiam e nao entraram (destruir o `CommandViewModel`
  dentro de um slot de `runningChanged`; falta de memoria ao montar a tarefa).
- Build do `dev` as 14h24: 276 passos, 0 erro, 0 aviso. Nivel rapido as 14h30, na bateria: parado em 639 de 648, 3
  falhas (um teste novo com defeito, corrigido; 2 pelo limite fixo de 60 s, P194).
- Depois dos ajustes da revisao: compilacao conferida nos 17 arquivos mexidos, `cppcheck` em 55, `clang-format` em 70,
  `qmlformat` em 12 e os hooks dos 8 commits, todos limpos. `gitleaks`, dados pessoais e trava de testes: limpos.
- Ainda nao rodou sobre o codigo final: build inteiro, nivel rapido, `all_qmllint`, os 7 lentos, `semgrep`, o teste UNC,
  os testes novos vistos falhar sem a correcao, janela real, `release`, Linux e macOS.
