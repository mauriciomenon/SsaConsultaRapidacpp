# Release notes v0.9.101

Tag `v0.9.101`, 2026-11-16. Correcoes sobre a 0.9.100 (`docs/release-notes-v0.9.100.md`), sem
recurso novo. Pendencias: `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`.

## Correcoes

- Importacao so de planilhas de derivadas (dono, 2026-11-16, com captura da tela): a janela ficava
  vazia porque `SqliteDerivadasPort::importDerivations` nao devolvia resumo. Agora devolve uma linha
  por planilha (ligacoes aceitas e descartadas), arquivos examinados e aplicados e "Derivacoes
  ativas" (contadas tambem quando o grafo nao muda). Item novo na ajuda da janela.
- Revisao do Codex sobre a 0.9.100 (3 achados, conferidos no codigo):
  - `XlsxWorkbookReader.cpp`: referencia valida alem da coluna 512 (ex. `SS1`) faz as celulas
    seguintes sem referencia tambem serem ignoradas; antes caiam na coluna A.
  - `ImportFileConsolidator.cpp` (Linux e macOS): nome provisorio aleatorio em vez do PID. O limite
    que sobra (um processo que liste a pasta e troque esse nome no intervalo entre conferir e
    apagar) esta escrito no codigo; nenhum sincronizador ou exportador grava esse nome.
  - `SsaSpreadsheetMapper.cpp`: o retorno de `parseDouble` passa a ser checado. Nao alcancavel
    hoje (o leitor recusa numero nao finito antes); sem teste proprio por isso.

- Pacote Windows (`scripts/lib/package_common.ps1`), achado ao gerar esta versao: com o app 0.9.100
  aberto a partir de `final\`, a troca falhou e o PowerShell 7 `Move-Item` moveu antes os itens que
  vinham antes do executavel em uso; a limpeza apagou a pasta temporaria com o instalador,
  `release.json` e `SHA256SUMS`. Nada se perdeu de vez: a copia imutavel em `releases\` foi usada
  para devolver os 3 arquivos (1.573 hashes conferidos). Correcao: as pastas mudam com
  `[System.IO.Directory]::Move`, que falha inteiro. Teste Pester novo `keeps every file of final
  when the busy file sorts after the others` (com o `Move-Item` antigo, so ele falha). O teste
  antigo passava por acaso: o arquivo travado era o primeiro da lista.

- Analise customizada (dono, 2026-11-16), commit `a098fc0`: "Mes atual ate agora"; mes atual ou
  futuro no combo atualiza as semanas e o combo; ano apos "Ano ate agora" sem erro; legenda com as
  iniciais das barras. Testes `custom_current_month_to_date_and_month_pick_update_the_weeks` e
  `test_legend_entries_carry_the_bar_tags`; analytics 49/49.
- Fora desta versao: sobreposicao entre etiquetas e valores no grafico (espera captura do dono;
  4 casos no handoff; `tst_AnalyticsCharts.qml:231` fixa a etiqueta abaixo da barra curta).
- Pacote local Windows NAO gerado nesta versao: a troca falhou com o app 0.9.100 aberto de
  `final\` (que motivou a correcao do script); os pacotes saem do release do CI.

## Validacao local

- Testes novos: `derivadas import reports one row per sheet and the active derivations`,
  `view_model_shows_active_derivations_of_a_derivadas_import`, `P69 a cell without reference
  after a reference past column 512 is skipped too`.
- Planilha real `SSAs Derivadas e Relacionadas_16-11-2026_0851AM.xlsx` (teste que so roda com
  `SSA_DERIVADAS_REAL_SHEET`): 316 ligacoes aceitas, 0 descartadas, 316 derivacoes ativas; a
  segunda importacao sai "sem alteracao" com o mesmo total. O relatorio do dono das 14:25 mostrava
  333 relacoes: provavelmente outro arquivo (o relatorio nao traz o nome); nao conferido.
- Debian (WSL): label `import` 162/162 e os 7 testes tocados.
- Suites completas e pacotes: ver a secao seguinte, preenchida no fim.
