# Pendencias depois da 0.9.99 (2026-11-15) - HISTORICO (nota 2026-12-15: registro; a fila atual e `RECOVERY_BACKLOG.md`, os concluidos `docs/backlog/concluidos.md`)

Lista unica do que ficou fora do release 0.9.99. Fontes: `RECOVERY_BACKLOG.md` (tabela "Plano
ativo"), `docs/plans/2026-11-04-control-list.md` (secoes B e D) e o handoff. Nenhuma fonte foi
apagada; esta lista so junta o que esta aberto nelas.

Aviso: as listas estavam defasadas. Em 2026-11-15, de 8 itens marcados ABERTO, 5 ja estavam
corrigidos (rollback do pacote, R2/P64, R10/P65, R1/P67, R3/P66), e P54 e P76 tambem. Antes de
trabalhar num item, conferir no codigo e no `git log -S` se ele ainda existe.

Atualizacao 2026-11-16: release publico `v0.9.100` (a `v0.9.99` ficou sem release); repositorio
com um branch so, `master`; handoff e historico versionados em `docs/handoff/`.

Legenda: (V) conferido no codigo em 2026-11-15; (C) o `CHANGELOG.md` cita a correcao, conferir;
sem marca = como esta na fonte, nao reconferido.

## 1. Feito em 2026-11-15 (para referencia)

- P76 rollback do pacote (`ff3f985` + Pester novo `5eb18cd`); P63/R12 POSIX (`b6b9a0b`); P68
  R13/R14 (`9bd8895`); P69 R18 (`a28939a`); mes atual das macros (`ac42ac9`).
- Registros corrigidos: R1/P67, R2/P64, R3/P66, R10/P65, P54 (o `rev` ja esta na `master`).

## 2. Depende do dono (decisao, descricao ou tela)

- Conferencia em tela real do que entrou na `dev` desde 2026-11-11 (janela de detalhes com
  abas, Preferencias em abas, macros e grafico com Semana/Mes/Ano, botao direito "Filtrar igual a").
- Pedidos da lista D sem descricao: 2 e 13 (comparar SSAs e multijanelas no lugar dos
  filtros), 3 (painel de status), 16 (tamanho de fonte por conjunto).
- Pedido 9 = P50 (etiqueta de pessoa pelo login SOM), P51 (series zeradas na analise
  customizada), P52 (regressoes de analises; janela externa do grafico).
- Macros: P57 (contagem visivel de STE/SES sem semana executada); P75 (faixa do painel ainda
  aceita semana futura; o "Mes atual" ja nao aceita desde `ac42ac9`); periodo "Ano" vai ate a
  semana 52/53 mesmo com o ano em curso (sem efeito nos numeros: semana futura nao tem dado;
  mudar exige alterar a assercao `PresentationFilterSmokeTest.cpp:619`).
- Decisoes herdadas: P62 (D1, D2, D3, D4, D6, D7, H13), P82 (F2 e demais itens B), P70 (R6 veto
  de workbook e R17 prioridade de data, paridade com o Python), P24 (importar "SSAs Legadas").
- Produto maior: P78 (gates D-02 a D-16 do plano SAM), P53 (calendario SOM 2026/2027), P58
  (copia parcial do banco durante importacao longa, sem especificacao), P103 (valores de origem
  por versao de linha), P59/P84 (velocidade da importacao: 26 min para 2.076 planilhas).
- Release publico: tag e pacotes macOS e Arch (P5, P11, P30) no Mac do dono. Atualizacao
  2026-11-16: tag `v0.9.99` feita a pedido do dono; o CI gera macOS, Windows e Debian; falta Arch
  (P11) e conferir os pacotes nativos (P30). Depois: a `v0.9.99` ficou sem release (macOS Intel);
  o release saiu como `v0.9.100`.
- Politica de log (cubic "dados sensiveis em log"); catalogo AIP/ASI x ALE/ASL (C-06).

## 3. Codigo sem decisao pendente (risco medio ou baixo)

- Importacao e banco: P71 (R11 igualdade Unicode, R15 `.db` e `.sqlite` com o mesmo sidecar,
  R16 avisos pelo nome do arquivo, qodo 7 e 9); P72 (derivadas e SQLite); F3 (tabela sem
  `derivada_de` gera SQL invalido); F4 (commit unico x busy_timeout, medir); F5-F8; P18 (WAL do
  analytics); P20 (desempate de linhas equivalentes); P19 (aviso de SSA reaberta antes de
  rollback); P100 (memoria do import de 250 mil linhas); P21 (controle antigo do writer).
- Derivadas: cubic `SqliteDerivadasSync.h:38/43` (checagem so por contagem; o "0 derivacoes
  ativas" ja saiu (C)); cubic `DerivationGraph.h:93` (prioridade por par).
- App: P74 (defeitos da reverificacao, um a um); P89 (achados de analises §10.3); P13 (L6, L7,
  linhas grossas); P28 (CLI sempre por LIKE); P29 (tamanho do indice de busca); cubic
  `DetailsViewModel.cpp:456` (C: "recarregar a SSA ... devolve a navegacao de relacoes");
  Copilot `AppSpinBox.qml:19`; cubic `SsaTable.qml:409`; cubic `AppComboBox.qml:148` e
  `SearchAndPager.qml:186`; R7/R8/D4 (C: "Copiar e Exportar ... ja ficam ativos"); corte no
  topo dos rotulos dos filtros avancados (nao reproduzido).
- Log da importacao (V, 2026-11-16): `SpreadsheetImportWorkflowPort.cpp:2104-2146` grava todas as
  linhas de aviso sem limite, e "SSA(s) sem data_cadastro" conta so as linhas que tem a coluna
  (`SsaSpreadsheetMapper.cpp:827-832`), menos que `invalidDateRows`. Proposta antiga na tag
  `archive/branch/fix/remediation-3375e3aa-6201fc` (commit `8dbad87`): limitar as amostras e
  mostrar o total real ("... e mais N"). So texto de log; dados nao afetados.
- Limpeza: P36 (14 handlers com catch quase iguais); cubic `tools/mem_stress.cpp:219` e
  `app/cli/main.cpp:19`.
- Revisao do Codex (2026-11-16) sobre `9256869..HEAD`, so do diff (o sandbox dele nao leu o repositorio;
  a 1a tentativa nao revisou nada). Parecer REVISE com 3 achados; conferi cada um no codigo:
  (1) `ImportFileConsolidator.cpp` POSIX `removeAnchored`: ainda ha janela entre `fstatat` e `unlinkat`
  no nome provisorio `.<arquivo>.ssa-removing-<pid>`; o Codex deu CRITICAL. Minha avaliacao (nao
  testada): menor que antes, porque o nome e oculto e nenhum sincronizador ou exportador o conhece;
  o cenario do P63 (planilha nova salva no nome original) fica coberto. Corrigir de vez exige pasta
  de staging privada com descritor; limite residual a documentar, nao a esconder. Comentario do
  codigo diz "never unlinked" e e forte demais para este caso.
  (2) `XlsxWorkbookReader.cpp:614-621` CONFIRMADO lendo o codigo: celula com `r` acima da coluna 512
  (ex. `SS1`) retorna sem avancar `nextColumnIndex_`; a celula seguinte sem `r` entra na coluna A.
  O trecho "retorna sem avancar" ja existia antes do P69; o P69 nao cobriu esta combinacao. Excel
  sempre grava `r`; mistura com e sem `r` na mesma linha nao apareceu nas planilhas reais. Falta
  teste com `SS1` seguido de celula sem `r`.
  (3) `SsaImportPolicy.cpp` `parseDouble` nao aceita `nan(...)` e `SsaSpreadsheetMapper.cpp:106-111`
  ignora o retorno (valor fica 0). NAO ALCANCAVEL hoje: `XlsxWorkbookReader.cpp:429-432` rejeita
  numero nao finito antes (`invalid xlsx original number`), entao o mapper so recebe numeros finitos.
  Higiene: checar o retorno de `parseDouble` no mapper. Antes do P69 o retorno de `from_chars` ja era
  ignorado do mesmo jeito.
  Nao verificado pelo Codex: callers de `removeAnchored`, branch Windows, maquina de estados completa
  do leitor XLSX, `isoYearWeek`, build e testes.
  FEITO na 0.9.101 (`5bd1734`, pedido do dono "corrija tudo"): (1) nome provisorio aleatorio e limite
  escrito no codigo (pasta de staging privada continua como melhoria futura, so se for preciso);
  (2) corrigido com teste `P69 a cell without reference after a reference past column 512 is skipped
  too`; (3) retorno checado, sem teste por ser inalcancavel.
- P49 (programa vivo sem janela depois de fechado), SUSPEITA DE REGRESSAO (2026-11-17): o app 0.9.100
  rodou de `dist\windows\amd64\msvc\final\` (PID 8068) de 10:36 ate depois das 23:03 de 2026-11-16 e o
  dono diz que nao havia nada aberto. Nao provado (o processo ja tinha saido). Verificar: abrir o
  pacote 0.9.101, fechar pela janela e conferir se sobra processo.
- Grafico de analises (dono, 2026-11-16): ainda ha sobreposicao entre etiquetas/legendas e tags.
  ABERTO, falta captura do dono. Casos possiveis em `AnalyticsChartCanvas.qml`: tag abaixo da barra
  sobre os rotulos do eixo X (`:366-367` x `:523`); barras empilhadas com tag e valor cruzando
  segmentos; valores presos no topo (`:301`); legenda empurrada sobre os botoes quando o titulo
  quebra (`AnalyticsChart.qml:228`). `tst_AnalyticsCharts.qml:231` fixa a tag abaixo da barra
  curta: mudar exige ok do dono.
  [2026-12-09] 2026-12-08, item 20 (working tree, sem build): numero e etiqueta de barra sempre
  desenhados no tamanho legivel, nunca escondidos, sem um em cima do outro, e quando nao cabem sobem
  acima do topo da coluna (dono 2026-12-08, C-Q1, 23h20). Cores depois da 12a serie giram o tom e
  alternam claro e escuro em luminancia media (dono 2026-12-08 (item 20)); a faixa de luminancia
  0.09-0.55 e a leitura do Claude de "luminancia media", nao perguntada ao dono. Eixo com marcas
  redondas, grade nitida e grafico sem dados sem eixo nem grade (defeitos D34-D36 do levantamento
  F1) e eixo de categorias que so pula nome quando nao cabe, a partir da primeira barra (N01 do
  F3): escolha do Claude, nao perguntada ao dono. Em aberto: X3-Q1 a X3-Q5 (exec_X3 secao 5).
  [2026-12-09] 2026-12-09, item 20: selo sem lugar livre e desenhado no ultimo recurso logo acima
  do topo da coluna, mesmo cobrindo outro: escolha do Claude (exec_X3b), nao perguntada ao dono, e
  a frase do C-Q1 pede "nao deixar um em cima de outro"; vai ao questionario 2. Abertos: custo de
  pintura no grafico com cerca de 2400 selos (cerca de 200 ms, so `fillText` da uns 165 ms; opcoes
  em exec_X3b 6.1) e amontoado no painel de prazo percentual com 50 semanas (exec_X3b 6.2);
  decisoes 1 e 2 de .clawness/work/review_2026-12-08/transferencia_agy_2026-12-09.md.
- Janela de importacao vazia ao importar so a planilha de derivadas (dono, 2026-11-16): FEITO na
  0.9.101 (`9d31639`); resumo, linha por planilha e "Derivacoes ativas".
- Em andamento: P96 (erros na entrada do banco), P114 (escaneamento profundo de 2026-11-10).
- Sem teste proprio (2026-11-15): stop token da verificacao "sem mudanca" das derivadas (P68) e a
  corrida real do P63 no POSIX (so a volta do nome foi provada por sabotagem).

## 4. Testes

- P81 e cubic: testes que faltam (`BrowseQueryState`, `BrowseRequestCoordinator`,
  `SqliteMaintenancePort`, `SqlPredicateBuilder`, `SqliteDatabaseBackup`,
  `SqliteDatabaseValidator`, `AnalyticsWindow`, tooltips).
- Lentidao e instabilidade: P32 e P44 (QML lento), P22 (QML encerra sem saida no CI Windows),
  P98 (suite sob CPU saturada), P33 (SAM com 8 nucleos ocupados).
- P39 (erro do FTS depois do stop), P25 (profiling do prefetch), P12 (paridade Python x C++ no
  CI), P113 (contraste AA em tela).

## 5. Documentacao

- P77 (contratos atras das fatias 4-5), P90 (remotes em `ROUND_STATUS.md`), P91 (todos `pending`
  no plano de rotulos ja feitos), P92 (notas de versao ausentes 0.9.13 a 0.9.20), P93 (paridade
  de 2026-07-12 desatualizada), P94 (`docs/local/architecture/codebase-deep-dive.md`).

## 6. Externo (outro host ou servico)

- P23 (share UNC/SMB), P26 (pipeline GitLab aceito), P27 (DPI real e HiDPI), P37 (janela de
  importacao em multi-monitor e macOS/Linux/arm), P30 (FTS5 nos pacotes Debian e macOS nativos),
  P80 (token do `gh`), P112 (paginacao SAM acima de 200 SSAs: bloqueado), P38 (scanners no
  Windows), CI de terceiros vermelho (Codacy, DeepSource, Devin Review, Flawfinder), triagem das
  75 observacoes do CodeQL local.
- Nao lidos nesta lista: `~\gitlab\ssa_consulta_rapida_pyqt6\.clawness\pendencias.md` (Python)
  e o handoff do clone antigo `~\git\SSA_Consulta_Rapida_Cpp`.

## 7. Rodada 2026-11-20 a 2026-11-23 (0.9.102, 0.9.103 e branch `dev`)

Feito: nomes dos detalhes sem corte e ordem nova (0.9.102); botao direito nos detalhes e feedback
de copia (0.9.102); "database is locked" ao abrir e "Carregar outro banco" na pasta do banco
(0.9.103); exportacao PNG/SVG 2x com fundo claro ou escuro, montagem unica da janela nos testes
QML (`dev`).

Pendente:
- Hora exata de entrada na situacao nas transicoes (`tempo_total_desde` quando plausivel):
  `docs/audits/2026-11-23-hora-exata-de-entrada-na-situacao.md`; aguarda OK do dono.
- Banco de 1,9 GB: reduzir (meta do dono <= 400 MB); comecar medindo tabela e indice (`dbstat`)
  numa copia.
- Nomes completos de rotulos curtos nos detalhes ("Prior. Emissao", "Prior. Planej.", "Resp.
  Programacao", "Descricao Local", "Cadastro", "Servico"): o catalogo nao tem; nomes do dono.
- Sobreposicao de etiquetas no grafico da analise (espera captura do dono) e suspeita P49
  (processo vivo sem janela), herdadas da 0.9.101.
- GitLab perde a autenticacao: PAT proposto, decisao do dono.
- Revisao final do Codex sobre o diff de `dev`; pastas vazias `ns*.tmp` em %TEMP%.

Owner screen rules: all of them in docs/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
