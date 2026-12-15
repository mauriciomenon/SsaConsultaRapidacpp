# Lista de controle - PR #10 / MR !1 e proximo branch (2026-11-04) - HISTORICO (nota 2026-12-15: registro; a fila atual e `RECOVERY_BACKLOG.md`, os concluidos `docs/backlog/concluidos.md`)

Fonte unica do que foi verificado, do que ficou de fora e do que o dono pediu. Status:
FEITO (commit + evidencia) | PARCIAL | ABERTO | DONO (decisao) | PROXIMO-BRANCH.
Plano de execucao detalhado da correcao do PR: `docs/plans/2026-11-04-pr10-correction-plan.md`.

## A. Entregue no branch `rev` (verificado)

| Item | Commit | Evidencia |
|---|---|---|
| Divisoes pelo Relatorio de Membros de Setores (20 prefixos) | 6ebb192 | analises 110/110 |
| Presets da analise customizada so preenchem | 6011c3a | janela de analises 53/53 direto |
| Projecao de analises v2 (solicitante no setor emissor) | 431d2fa, 997ae12 | copia do banco real 79-82 -> 20; janela de alerta preservada |
| Etiquetas de grafico so quando cabem | 43bfec9, 76d978e | PNGs antes/depois; teste de limite |
| P47 significado das siglas de situacao | 6bec831, 76d978e, fbf6a8e | QtTest; teclado e leitor de tela nos botoes e na celula |
| P46 aviso de setor fora do cadastro SAM | 79925ad | import 424/424 |
| P31 log de linha descartada em toda aba | 5c462b7 | import 424/424 |
| C1 Configurar dados aceita aviso informativo (IEE5) | fbf6a8e | Catch2 setup IEE5 e setup com perda real |
| Q10 valor de log truncado | fbf6a8e | Catch2 1 MiB |
| CI1 comparacao signed/unsigned em SourceFileCapture | fbf6a8e | clang exit 1 -> 0 |
| SearchTabs: starvation do pool global | fbf6a8e | 50 execucoes 15/15 |
| Macro "SSAs para baixar" = Python DEC-02 (mae aberta, SAD incluida, todas as filhas encerradas, filhas avaliadas na tabela inteira) | fbf6a8e | 8 cenarios novos; 3 assercoes antigas atualizadas com aprovacao do dono |
| Layout do card de macro (altura da linha, combo dentro do card) | fbf6a8e | QML 1180/1330/1580 px |
| T1/T2 celula acessivel; largura da etiqueta medida pelo canvas | fbf6a8e | QML 31/31 |
| P49 processo ficava sem janela apos fechar | fbf6a8e | dump real: thread principal em `exec` sem janela; `Qt.quit` no close aceito |
| Timeout do teste help/about 60 -> 180 s (objetivo: pegar travamento) | este commit | teste leva ~70 s nesta maquina |
| AGENTS.md: regras para agentes delegados; CodeQL/Semgrep sob demanda | bcd8903, 580388e | - |
| Suite completa no commit fbf6a8e | - | 895/896 (help/about por tempo, agora 180 s) |

## B. Verificado e NAO corrigido ainda (corrigir neste PR ou registrar motivo)

Origem: R = `.clawness/work/codex_deep_review.md`; F = `docs/local/architecture/codebase-deep-dive.md`;
PR = comentarios do GitHub PR #10. Linhas exatas no plano de correcao.

REVERIFICACAO 2026-11-07 (HEAD `bc71d7f`, tres leituras de codigo independentes; nada executado): todos os itens
abaixo marcados ABERTO continuam PRESENTES, exceto os tres marcados FEITO. Os itens agora tem linha propria na
fila de `RECOVERY_BACKLOG.md`: R12 = P63; R2/qodo 1 = P64; R10 = P65; R3 = P66; R1 = P67; R13/R14 = P68; R18 = P69;
R6/R17 = P70; R11/R15/R16/qodo 7/qodo 9 = P71; F3/F4/F5-F8/cubic SqliteDerivadasSync/DerivationGraph = P72; R7/R8/D4,
AppSpinBox, SsaTable, Limpar filtros, R5, cubic DetailsViewModel = P73; rollback do pacote = P76; testes faltando = P81;
itens DONO = P82. Refutados: qodo 2-6 qmllint (todo QML de producao esta em `QML_FILES`); cubic AppComboBox.qml:148
(corrigido em `d646dcd`, antes da revisao). `qmlformat --check`: nenhuma chamada no repositorio (vem de ferramenta
externa). Nao lido: estado do PR #10 e dos comentarios (token do `gh` invalido).

| ID | Sev. | Resumo | Status |
|---|---|---|---|
| R9 / F1 | alta | cancelar + invalidar + reload deixa `loading=true`; pedido durante Canceling e descartado | FEITO `b82904f` (terminal publicado; teste `page_query_cancel_then_invalidate_still_publishes_one_terminal`). O pedido durante Canceling continua descartado por contrato (P73 g); estado anterior, mantido: ABERTO |
| R12 | alta | duplicata removida por caminho apos troca do arquivo pode apagar planilha nova | FEITO (P63: Windows 2026-11-09; POSIX 2026-11-15, renomeia a parte e confere antes de apagar); estado anterior, mantido: ABERTO |
| R2 / qodo 1 / greptile | alta | rescan publica sidecar de analises antes do banco; cancelamento diverge | FEITO 2026-11-09 (P64, ver RECOVERY_BACKLOG); estado anterior, mantido: ABERTO |
| R10 | alta | importacao > 64 arquivos pode desativar derivadas aceitas | FEITO 2026-11-09 (P65, ver RECOVERY_BACKLOG); estado anterior, mantido: ABERTO |
| R3 | alta | migracao v2 depende de CLI ou GUI abrir primeiro | FEITO `1836ebe` (P66, ver RECOVERY_BACKLOG); estado anterior, mantido: ABERTO |
| R1 | alta | referencia aceita torna o banco nao importavel | FEITO `eb195b1` (P67, ver RECOVERY_BACKLOG); estado anterior, mantido: ABERTO |
| R13 / R14 | alta | closure do grafo explode; verificacao no-op sem stop token | FEITO 2026-11-15 (P68: teto de 1.000.000 linhas e stop token na verificacao); estado anterior, mantido: ABERTO |
| R18 | alta | shared strings XLSX sem limite de memoria expandida | FEITO 2026-11-15 (P69: teto de 512 MiB de texto decodificado por planilha e teto de colunas para celula sem `r`); estado anterior, mantido: ABERTO |
| R4 / R5 | media | encerramento e tempo de vida das pesquisas em aba | R4 FEITO `b82904f` (`closeAll` nao espera; teste `close_all_returns_while_a_capture_is_still_running`); R5 ABERTO (P73 e); estado anterior de R4/R5, mantido: ABERTO |
| R6 | media | veto de workbook diverge do Python | ABERTO |
| R11 | media | igualdade Unicode (casefold) difere entre caminhos | ABERTO |
| R15 | media | `.db` e `.sqlite` de mesmo nome compartilham sidecar | ABERTO |
| R16 | media | avisos ligados ao arquivo pelo nome e nao pelo caminho | ABERTO |
| R17 | media | fallback de data troca prioridade entre fontes | ABERTO |
| R7 / R8 / D4 | baixa | Copiar/Exportar desabilitados durante a importacao; log | ABERTO |
| F2 | media | fallback de `qtd_derivadas` 61-66 ms por consulta | DONO |
| F3 | media | tabela sem `derivada_de` gera SQL invalido | ABERTO |
| F4 | media | commit unico da importacao vs busy_timeout 3 s | ABERTO (medir) |
| F5-F8 | baixa | erro em ingles no SqliteConnection; NULL vs vazio; diagnostico de bind; coluna duplicada | ABERTO |
| qodo 7 | media | pasta compartilhada pode redirecionar escrita do sidecar | ABERTO |
| qodo 9 | media | abrir analises exige escrita na pasta do banco | ABERTO |
| qodo 2-6 | media | qmllint de QML novos; build macOS; release.yml caminho Windows; token de status em relatorio | ABERTO (conferir) |
| qodo 8 / cubic release.yml:318 | media | job Arch removido do release | DONO |
| cubic DetailsViewModel.cpp:456 | media | reselecionar SSA deixa `currentRelationIndex_` incoerente | ABERTO |
| cubic SqliteDerivadasSync.h:38/43 | media | checagem so por contagem perde troca de aresta; progresso 0 | ABERTO |
| cubic DerivationGraph.h:93 | media | prioridade por par e nao por campo | ABERTO |
| cubic DesktopMainViewModelFactory.cpp:150 | media | porta de pesquisa em aba sem guarda de pasta temporaria | FEITO `826cbe4` (pasta em `<raiz>/tmp`, recriada antes de cada captura, trava por instancia); estado anterior, mantido: ABERTO |
| Copilot AppSpinBox.qml:19 | media | binding de value nao reinstalado | ABERTO |
| cubic SsaTable.qml:409 | baixa | resize esconde a linha atual sem rolar | ABERTO |
| cubic AppComboBox.qml:148 / SearchAndPager.qml:186 | baixa | popup abaixo em espaco minimo; "Limpar filtros" bloqueado com preferencias | ABERTO |
| cubic tools/mem_stress.cpp:219, app/cli/main.cpp:19 | baixa | warmup 1 ignorado; --check-fts5 ignora erro de escrita | ABERTO |
| cubic "dados sensiveis em log" (8 arquivos) | - | caminhos completos e valores de celula no log | DONO (politica de log) |
| cubic testes faltando (BrowseQueryState, BrowseRequestCoordinator, SqliteMaintenancePort, SqlPredicateBuilder, SqliteDatabaseBackup, SqliteDatabaseValidator, AnalyticsWindow, tooltips) | - | so testes | ABERTO |
| Catalogo AIP/ASI (SamSpreadsheetAdapter) vs ALE/ASL (ColumnCatalog) | - | contrato C-06 | DONO |
| CodeQL local: 75 observacoes de qualidade, 0 high/critical real; extrator falhou em 57/462 | - | `.clawness/work/codex_round2_report.md` secao 7 | ABERTO (triagem por arquivo) |
| CI: Analysis, CodeQL remoto, Codacy, DeepSource, Devin Review, Flawfinder vermelhos | - | servicos externos / configuracao | ABERTO (conferir) |
| Corte no topo dos rotulos da 1a linha dos filtros avancados (captura 2026-11-04 112358) | - | nao reproduzido | ABERTO |
| Rollback do pacote apaga `final\` sem promover o novo (`scripts/lib/package_common.ps1:250`) | alta | autorizado; Pester | FEITO `ff3f985` (2026-11-11, P76; teste `keeps the previous delivery whole when final cannot be moved aside`). 2026-11-15: teste novo `puts the previous delivery back when previous cannot be replaced after the swap` (falha depois da troca; sabotagem do rollback derruba so ele); estado anterior, mantido: ABERTO |
| Acelerar `ssa_qml_help_about_tests` (~70 s) e advanced_popup (P44) | - | - | ABERTO |

## P49 - prioridade 1 para 2026-11-05 (cedo)

- 839a832: app sai quando a janela principal deixa de ser visivel + watchdog de 20 s apos
  aboutToQuit. Validado so o fechamento normal (1 s, exit 0).
- Falta: reproduzir o caminho do dono (que janelas estavam abertas); teste automatico que abre
  janela secundaria (importacao, analises, detalhes), fecha a principal e exige saida do processo;
  repetir com importacao/consulta em andamento; teste do watchdog; conferir CloseMainWindow do
  pacote instalado (wrapper NSIS). Dumps: `%TEMP%\ssa_p49.dmp`.
- Revisao de qualidade: por que dois fixes foram necessarios e nenhum teste pegou (lacuna de
  teste de ciclo de vida do processo).
- 2026-11-05 CAUSA RAIZ (reproduzida no app dev com copia do banco real: importar, fechar ->
  processo vivo sem janela por 40 s): `QEvent::Quit` do Qt 6.11.2 chama close() em toda
  janela com handle e aborta se uma recusar; o relatorio da importacao
  (`WorkflowProgressDialog.qml:203`, desde b27e355 em 2026-11-02) sempre recusa. O `Qt.quit()`
  do Main.qml era cancelado. Corrigido: `Qt.exit(0)` apos o shutdown, `QQmlEngine::exit` ligado
  no main.cpp, remendo visibleChanged de 839a832 removido, watchdog armado antes de tudo,
  substituicao de banco passa pelo shutdown (antes `quit`). Achados Codex 1-3 corrigidos
  (cancel+invalidate emite terminal; hasActiveOperations sem `loading`; `closeAll()` sem
  espera no shutdown, `clear()` mantem a espera na troca de banco). Testes novos provados
  vermelhos sem o fix; app real sai com codigo 0 no mesmo roteiro. Falta: dono confirmar no
  pacote.
- Revisao Codex em e9cfa7e (leitura, sem reproducao ainda):
  1. ALTA `PageQueryCoordinator.cpp:318/382`: cancel + `invalidateTotalRowsAll` + reload durante
     Canceling -> worker antigo termina com geracao obsoleta -> so volta a Idle, sem sinal
     terminal -> `loading=true` para sempre -> `hasActiveOperations` impede o fechamento.
     Caller real: fim da importacao (`MainViewModel.cpp:151`). Manter o contrato do teste
     `page_query_cancel_is_terminal_and_blocks_new_work` (recusar trabalho durante Canceling).
  2. ALTA `main.cpp:148`: o watchdog e conectado depois de `loadMainWindow`; o
     `aboutToQuit -> thread->wait()` de `PageQueryCoordinator.cpp:253` (DirectConnection,
     registrado antes) pode bloquear a thread principal e o watchdog nunca nasce. Armar o
     watchdog antes de carregar o QML e cobrir a emissao de aboutToQuit.
  3. MEDIA `MainViewModel.cpp:309` + `SearchTabsViewModel.cpp:169`: `tabs_.clear()` espera a
     captura (`waitForFinished`) na thread da GUI antes de ligar os timers de fechamento/forcar
     saida; captura lenta congela a janela. Cancelar e acompanhar de forma assincrona.
  - Lacuna: teste de geometria do "+" so verifica a soma 44 px; provar 8 / 32 / 4 separados.

## Novos itens 2026-11-04 noite

- REGRESSAO (pacote e9cfa7e): "Abrir pesquisa atual em nova aba" nao faz nada (relato do dono),
  nem pelo botao "+" nem pelo menu Arquivo (confirmado pelo dono: os dois falham, logo a causa e comum aos dois e nao o botao). O QtTest do botao passou com dados de teste: reproduzir
  no exe do pacote com o banco real, ver o log, comparar com 8a36ff1 (funcionava) e com os
  commits fbf6a8e (SearchTabs pool) e e372a3a (botao "+"); teste que falha antes do fix.
  - 2026-11-05 evidencia real no log (`%USERPROFILE%\.ssaconsultarapida\config\logs\ssa.log`
    linhas 2136-2140, 23:31-23:32): `Frozen search capture failed: cannot open sqlite database:
    unable to open database file` (5 tentativas). O erro vem de `SqliteFrozenSearchPort::capture`;
    nao e o botao, nem o menu, nem fbf6a8e/e372a3a (SearchTabsViewModel e o port nao mudaram
    desde aabc7ad). O banco de origem e o mesmo das consultas que funcionavam; suspeito: a pasta
    `%TEMP%\ssa-frozen-<pid>-*`, criada uma vez na partida, sumiu durante a sessao longa.
    A instancia atual (pacote 7343ba1, 09:14) capturou com sucesso as 09:18 (arquivo de 100 MB).
    A mensagem de erro nao traz o caminho nem o errno: impossivel saber qual arquivo falhou.
  - Causa confirmada (dono limpou `%TEMP%` com o app aberto) e reproduzida por teste novo com a
    mesma mensagem. Corrigido: pasta de trabalho em `<raiz do projeto>/tmp` (gitignored),
    recriada antes de cada captura, trava QLockFile por instancia (so dono morto libera; nunca
    por idade), orfas de crash removidas na partida sem seguir symlink; erro de abertura do
    SQLite traz o caminho. Testes 398-400 (400 provado por mutacao). Codex aprovou na rodada 3.
    Falta: o dono confirmar no pacote. Orfas antigas em `%TEMP%\ssa-frozen-*` apagar a mao.

- AUDITORIA DA IMPORTACAO 2026-11-05 (sem go para codigo). Extrator independente (C#, nao o
  leitor do app) sobre 1.854 planilhas processadas x copia do banco real:
  - Perda 1 (congelamento terminal, `SsaImportPolicy.cpp:1313/1382`, Python
    `database_upsert_logic.py:1412` "decisao 2026-10-30"): STE/SCA no banco nao recebe nem
    campo vazio. Perdidos (SSAs com valor em planilha e vazio no banco): semana_executada 66.348,
    execucao_parcial 66.255, prazo 66.157, tempos executados ~59-66 mil, desvio 11.656,
    atividade especial (executado/concluido) 734 de 1.558, tempos/prazos planejados 1-5 mil.
  - Perda 2 (planilha mais antiga descartada inteira, `SsaImportPolicy.cpp:1317`): 926 SES
    sem semana executada; resultado depende da ordem de importacao.
  - Vazio nunca apaga (`SsaImportPolicy.cpp:1340/1373`); eventos nunca sao apagados
    (`SqliteSsaEventRecordWriter.cpp:122-181`).
  - Colisoes de conceito no mapeamento: justificativa (APR x desvio), num_reprogramacoes
    (Executadas x Reprogramacoes), numero_desvios (contagem x registro), Desde/Ate por ordem
    (significado muda por familia), "Prazo Limite" -> status_execucao_prazo.
  - `SqliteDerivadasPort.cpp:329` grava derivada_de = NULL (altera dado original).
  - Nao verificado: valor que a planilha mais nova esvazia de proposito (fica velho no banco);
    500 diferencas de semana_programada (planilha vencedora fora de processadas).
  - Rodada 2 (mesmo dia): ordem PROVADA pela CLI real (5.809 SSAs diferentes com 2 planilhas;
    3 resultados distintos), valores velhos medidos, eventos completos por rotulo, colisoes
    medidas, Codex 5 criticos/14 altos. Detalhe e numeros: `.clawness/work/import-audit-2026-11-05/RESULTS.md`
    e `codex-audit.md` (fora do Git, no clone Windows).
- GRAVIDADE (2026-11-05, CRITICA, C++ e Python): a importacao PERDE dado real e o banco DEPENDE
  DA ORDEM de importacao. Medido no banco real: ~66 mil SSAs sem semana executada, execucao
  parcial, prazo e tempos executados que existem nas planilhas; 11.656 sem desvio; 734 de 1.558
  datas exatas de execucao (atividade especial) perdidas; 926 SES perdidas por planilha antiga
  descartada. As mesmas 2 planilhas reais em ordens diferentes dao 5.809 SSAs diferentes (C++ e
  Python medidos, numeros iguais). Colunas com dois significados (justificativa, numero_desvios,
  num_reprogramacoes, Desde/Ate). Os relatorios/graficos que usam esses campos estao errados.
  Plano: `docs/plans/2026-11-05-import-correction-plan.md` (fatias 1-6). Evidencia:
  `.clawness/work/import-audit-2026-11-05/RESULTS.md` (clone Windows, fora do Git).
- FATIA 1 (2026-11-05): implementada no working tree, SEM COMMIT (dono). Tabelas
  `ssa_source_values`/`ssa_source_files` guardam cada valor de cada planilha aceita como chegou,
  com origem (SHA-256 do conteudo, aba, linha), primeira e ultima ocorrencia; resultado identico em
  qualquer ordem/lote/repeticao/rescan (provado com as 2 planilhas reais: 534.920 linhas iguais
  byte a byte nas 3 ordens). `ssa_table` ainda NAO muda (fatia 4). Suite 913/913, 14 testes novos.
  Corrigido durante a fatia (revisao Codex e suite):
  - o SHA-256 era lido do disco depois do parse (podia nao ser o arquivo analisado e quebrava o
    adiamento de arquivo travado): agora vem dos bytes que o leitor analisou (XlsxPackage);
  - celula fora do cabecalho com so espacos era descartada: agora so a vazia e ignorada;
  - `std::max` sem parenteses (macro do Windows);
  - copia desnecessaria de texto por celula (72 milhoes de celulas na releitura);
  - montador de SQL com concatenacoes trocado por SQL literal (clang-tidy);
  - testes fortalecidos: ocorrencia cruzada (MIN/MAX por campo seria pego), mesmo nome com
    conteudo diferente, rollback que exige o conteudo anterior intacto, planilha em pedacos, o
    mesmo "Desde" em familias diferentes (cabecalho repetido fica sem coluna do app: o app o
    mapeia pela posicao, com significado errado).
  - H13 (manter chaves de valores_originais fora do catalogo C++) DESFEITO: o teste existente
    "SSA merge keeps originals ... removes stale keys" exige apagar. DECISAO DO DONO.
- RECRIACAO DO BANCO (2026-11-06, ainda NAO instalada): releitura das 2.076 planilhas de
  `~/.ssaconsultarapida/docs_entrada` com o build Release: 26 min, pico 3,5 GB, banco de 1,7 GB,
  `quick_check ok`, mesmas 102.017 SSAs; guardada em `~/.ssaconsultarapida/data/novo-banco-2026-11-06/`. STE com
  semana executada: 22.298/90.173 (25%) -> 88.644/90.166 (98%); SES 1.194/2.128 -> 2.120/2.128. Medicoes
  anteriores de tempo (100 min ou mais) eram do build Debug do preset `dev` (R2). O dono disse que 26 min e
  inaceitavel perto da velocidade antiga, mas que os defeitos graves vem primeiro. 32 SSAs mudam de situacao
  por dependerem de arquivos que nao existem nas pastas; o dono mandou ignorar isso (so teste) e reler com
  todas as planilhas das 3 pastas (copiadas para `.clawness/work/sheets/`, no gitignore). Limite de XML do
  leitor: 96 MB -> 200 MB (decisao do dono) em andamento. L1 medido: 914 SSAs (0,9%) com empate de
  arquivos; corrigido para importacao em lotes (f37de10, 084efd1).
- FATIA 5 (2026-11-06, COMMITADA daead4e): a macro/relatorio Executadas contam execucao so por
  `semana_executada` (sem COALESCE com programada/cadastro); 4 testes que fixavam o fallback foram trocados.
  Falta a contagem visivel de STE/SES sem semana executada (decisao de tela).
- DATA DO ARQUIVO (2026-11-06, medido nos 2.076 xlsx reais; decisao: manter a ordem do codigo, nome >
  data de modificacao > data de criacao): o nome tem data e hora em 2.076/2.076. Contra o nome, a
  modificacao bate em ate 2 min em 84% (os outros 14-16% sao sempre POSTERIORES: abertura e gravacao
  acidental) e a criacao em 0% (todos os arquivos sao copias; criacao posterior a modificacao em
  2.076/2.076; mediana 154 dias). `docProps/core.xml` interno traz sempre 05/02/2020 e 27/03/2023
  (data fixa do modelo do SAM): inutil. Ideia nao adotada: usar a mais antiga entre criacao e
  modificacao quando o nome nao tiver data; so mexe em arquivos sem data no nome (nenhum hoje) e
  exigiria trocar testes que fixam a ordem; reavaliar se aparecerem arquivos sem data no nome.
- FATIA 4 (2026-11-06, COMMITADA LOCALMENTE, sem push: 0735020 4A, bad9064 4B, 3491b2e correcoes da
  revisao do Codex, cd54f17 4C). Regra por campo no lote (`SsaImportGroup`) e na gravacao
  (`SsaRankedMerge`, coluna `campos_rank` de metadata interna): STE/SCA nunca reabre (situacao) mas todos
  os outros campos seguem a observacao mais nova que os tem; vazio nunca apaga; grafia original de celula
  vazia segue o dono mais novo. Spec: `2026-11-06-slice4-patch.md` (rev. 3 + 6.1; 3 revisoes do Codex
  rejeitaram a spec, a implementacao foi revisada e corrigida). Decisoes do dono: D8 (trocar testes que
  fixavam o congelamento), D9, D10, D12, D13 (REVISADA: rank ausente ou desatualizado = uma observacao;
  so rank danificado recusa), D14. Prova com dado real: as 2 planilhas de 01-07-2026 em tres ordens, 21.252
  SSAs, ZERO diferencas em colunas de negocio, `campos_rank` e `valores_originais` (antes: 5.809).
  Testes trocados com autorizacao (D8): SsaImportGroupTests 152 e 186; SpreadsheetImportWorkflowPortTests
  "never overwrites a terminal row", "warns about an open row newer than a stored terminal row",
  "selection above 64 files is imported oldest file first". LIMITES: L1 (empate total de precedencia entre
  arquivos distintos com conteudo diferente em lotes diferentes); o Python conta `campos_rank` no desempate
  (D14); fatia 5 (macro) e 6 (auditoria completa) nao feitas; banco operacional so muda com rescan completo.
  [correcao 2026-12-09: em "Decisoes do dono" acima, D8 e D9 sao do dono; D14 e a revisao da D13 foram
  escolha do agente (Claude), nao do dono; D10, D12 e D13 foram decididas pelo agente a pedido do dono;
  fonte: .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:910 (D100)]
- FATIA 2A (2026-11-06, COMMITADA 3bffb9a junto com a fatia 1):
  `ssa_source_values.column_key` ganha `justificativa_sem_apr` e `tempo_{disponivel,excedido,total}
  _{desde,ate}` (`SsaSpreadsheetHeaderCatalog::sourceColumnKey`, chamada em `captureSourceRow`);
  contrato `sqlite-schema.md` atualizado. 4 testes novos (2 vermelhos antes: 2/36 e 5/51
  verificacoes; 2 de caracterizacao). Validado: `ctest -L import` 447/447; suite completa 916/917 +
  5 skipped, a falha e 901 `ssa_qml_advanced_popup_tests` por TIMEOUT 30 s (o exe direto sai com
  codigo 0 em ~30 s; cronico na arvore dev; nao liga `ssa_infra`); clang-format, clang-tidy,
  cppcheck nativo, semgrep, gitleaks, detect-secrets, trufflehog limpos. O hook cppcheck do
  pre-commit NAO rodou (caminho WSL misturado). Proposta nao feita: subir TIMEOUT dos QML 901/904.
- FATIA 2 (2026-11-05, so ESPECIFICADA, nenhum codigo): `docs/plans/2026-11-05-slice2-patch.md`
  revisao 3; Codex read-only: r1 REVISE (12), r2 REVISE (3), r3 REVISE (1: plano mestre
  atualizado em seguida, aguarda nova conferencia). Achados: H6/Q2 so parciais; H7/H8 e linhas
  filhas NAO estao em `ssa_source_values`; planilhas de derivadas nao passam pela fatia 1;
  `SsaEventRecordsTests.cpp:126` nao fixa H7 (92-102 fixa H8); 2B nao funciona com bloco menor
  que 16 linhas sem mexer em `SpreadsheetImportWorkflowPort.cpp:244-277`. Implementavel: 2A.
  Pendente do dono: D7, D1, D2, D3, D4, H13, o banco da auditoria (para C7, eventos duplicados)
  e o criterio de contagem x rotulo (parte adiada de F2, fatia 4: `N de Reprogramacoes`/`Numero
  de Desvios` x `Reprogramacoes`/`Desvio`; aceite no plano mestre, fatia 4). Codex r4: so esta
  omissao, agora corrigida; spec liberada para a 2A.
- Pacote de teste da fatia 1: `package-windows.ps1` completo falhou so no teste 904
  `ssa_qml_help_about_tests` (1 de 913; 4 skipped); isolado na arvore dev passa (97 s, TIMEOUT 180).
  Causa NAO provada. Gerado com `-SkipTests` (resultado em `dist\windows\amd64\msvc\final\`,
  conferir). Nao tratar como suite verde.
- Macro de executadas da area mostra SSA finalizada na semana 48 com a semana atual 45
  (encerrada "no futuro"?). Verificar a origem do valor (`semana_executada` vinda do SAM ou
  calculada), comparar com o Python e com a planilha; nao corrigir dado de origem.
- Popup "qmlformat: Unknown option 'check'": vem de uma ferramenta externa (linter/hook ou
  extensao do editor) chamando `qmlformat --check`, opcao que o qmlformat 6.11 nao tem. Nao e do
  app. Localizar quem chama (hooks do Codex, pre-commit, VS Code) e trocar pela comparacao
  `qmlformat <arquivo> | diff` usada no AGENTS.md.
- Pacote de teste gerado: 0.9.98-e9cfa7eddb28, 896/896 testes Release, em
  `dist\windows\amd64\msvc\final\` (instalador, portatil, zip, standalone).

## C. Rapido, entra antes do merge (pedido do dono 2026-11-04) - FEITO em e372a3a (896/896)

1. Botao "+" entre o contador de SSAs e "Importar XLSX": mesma acao de Arquivo > Abrir
   pesquisa em nova aba; tooltip explicando que abre uma nova aba com a pesquisa atual.
2. Informacao de build visivel (Ajuda > Sobre e `--version`): versao, commit, data/hora do
   build, compilador e versao (MSVC 19.51...), padrao C++ (C++20), Qt (6.11.2, kit), SQLite
   (versao e FTS5 sim/nao), arquitetura, tipo de build. Teste QtTest que confere os campos.

## D. Proximo branch (so depois do PR aceito) - pedidos do dono

1. Icones dos botoes de aplicar filtro maiores e mais claros (o Enter esta curto).
2. Area de SSAs para comparar no lugar dos filtros (por coluna/avancados): separador no mesmo
   tema; numero da SSA como botao de acao; area da esquerda dividida meio a meio entre filtro e
   lista de SSAs, sem alterar a SSA da esquerda e seus comportamentos; ate 3 SSAs lado a lado;
   chave para alternar entre lista e filtro.
3. Painel de status no mesmo espaco: atrasadas, baixaveis, quantidade por estado, proximas de
   atrasar, em listas ordenaveis, com os prazos e o calendario SOM (P53).
4. Settings: ordem dos campos da SSA na janela de duplo clique e no painel inferior esquerdo.
5. Temas: tirar o sufixo "py" dos nomes consolidados; avisar se algum nome ficar repetido.
6. Ajuda: arquivos em .txt (nao .md), escrita para o usuario: funcoes, onde salva, pasta criada,
   como importar, significado de cada situacao, areas e setores por divisao. O README do repo e
   documento do dono (comandos git) e nao pode ser a ajuda do app; nao apagar o README.
7. "Abrir logs" vai para o menu Manutencao, nao Ajuda.
8. Analises: numero de SSAs por divisao num estado, escolhendo uma ou mais areas.
9. Pendencias de produto: P50 etiqueta por login SOM, P51 series zeradas, P52 regressoes de
   analises (janela externa, rotulos, exportar todas as imagens, pedidos da analise customizada).

### D2. Acrescimo do dono 2026-11-10 (para o branch de desenvolvimento aberto depois do PR #10)

O item 4 acima segue NAO implementado (verificado pelo dono em 2026-11-10). Novos pedidos, na
ordem em que o dono escreveu:

10. Diagrama de mudancas de estado (aba Linha do tempo / diagrama): nao ficou como os arquivos de
    referencia que o dono mandou; nao quebra nem impede o uso, mas deve ser refeito conforme
    esses arquivos (pedir os arquivos de novo se nao estiverem no repo).
11. Settings: ordem das informacoes da caixa de SSA do canto inferior esquerdo e da janela que
    abre (repete o item 4, ainda pendente).
12. Janela de detalhes da SSA: limiar de autosize do diagrama de SSAs (derivadas) que aparece
    nessa janela.
13. Opcao de abrir as SSAs na mesma area de multijanelas (ver item 2 desta lista), ainda nao
    feita.
14. Filtros avancados: opcao de escolher quais campos sao exibidos.
15. Opcao da proporcao entre a area de exibicao da SSA e a dos filtros na parte inferior.
16. Tamanho de fonte por conjunto (hoje so ha uma chave geral); alguns campos especificos ficam
    pequenos. O dono vai dar uma descricao melhor antes da implementacao, para evitar erro:
    perguntar antes de codar.
17. Botao direito numa celula: aplicar filtro "igual a" ou "diferente de" esse valor no filtro
    geral, como no Access.
18. Avaliar (sem decidir ainda) a virgula automatica depois de um tempo ao digitar um filtro:
    pode ser bom ou ruim; trazer pros e contras.
19. Avaliar inconsistencias dos filtros nas macros.
20. Relatorio customizado com divisao, setor e pessoas: a selecao de pessoas e tratada como se
    todas pertencessem a todas as divisoes/setores, enchendo de zeros. Regra pedida: cada pessoa
    entra so na area onde ela aparece; so quando a pessoa muda de divisao ou setor ela entra
    automaticamente na nova area. Respeitar a ordem de esconder valores zerados e aplicar de fato
    as legendas (ainda nao aparecem em varios casos). Relacionado a P51 e P52.

Tudo isto, mais as secoes B e D e o RECOVERY_BACKLOG.md, deve sobreviver ao merge do `rev`
(docs de controle, regra do handoff).

### D3. Andamento no branch `dev` (aberto 2026-11-11 a partir da master `54fd883`)

- Item 1 FEITO: undo/limpar/aplicar da barra de busca com glifo `Theme.fontSizeHeader` (16;
  14 no compacto), padding `Theme.spacingSm`, largura cresce se o glifo pedir. Teste novo
  `FrozenSearchQmlTest::search_bar_glyph_buttons_are_larger_than_body_text_and_fit`.
  Proposta aberta (dono): trocar o glifo U+23CE por U+21B5 ou SVG; mesmo tratamento nos "x"/"..."
  dos cards avancados (11 px). Botoes de texto "Aplicar" nao mudaram.
- Item 5 FECHADO SEM MUDANCA (decisao do dono 2026-11-11, opcao D): os 13 temas "py" colidem
  todos com o nativo de mesmo nome base, e o nome e a chave salva nas preferencias.
- Item 7 FEITO: no app o item e "Historico de logs e erros"; foi para Manutencao (grupo
  proprio antes de "Cancelar consulta"). Decisoes do dono: ajustar o trecho existente de
  `HelpAboutQmlTest.cpp` (menu Ajuda -> Manutencao) e logs sempre acessiveis: o `enabled` saiu
  do menu e "Cancelar consulta" ganhou `root.liveActive` (os outros itens ja tinham). Teste
  novo `HelpAboutQmlTest::log_history_action_lives_in_the_maintenance_menu_not_in_help`.
- Itens 4/11 FEITOS: preferencia `details_field_order` (uma para painel e janela: mesmo modelo
  `DetailsFieldsModel`), default = as 29 posicoes de antes (lista movida para
  `ColumnCatalog::defaultDetailsFieldKeys`), schema de preferencias segue 14 (chave opcional).
  Dialogo `DetailsFieldOrderDialog` (Preferencias > "Ordem dos campos..."): subir/descer, "+"
  para campos sem posicao, "Restaurar padrao". Testes novos: DomainTests `details field order
  keeps the default and reconciles a saved list`; JsonPreferencesStoreTests `json preferences
  without a details field order load unchanged with the default` e `json preferences store
  round-trips and reconciles the details field order`; PresentationSmokeTest
  `details_fields_follow_the_field_order_given` e `details_field_order_setting_is_saved_and_restored`;
  HelpAboutQmlTest `saved_details_field_order_reaches_the_panel_the_window_and_the_settings`.
  TODO (refinar depois, decisao do dono "implementar e refinar"): (a) listar as ~83 colunas
  no default em vez de so 29; (b) tirar um campo da ordem individualmente (hoje so "Restaurar
  padrao"); (c) Aplicar/Reverter em vez de salvar na hora; (d) clicar nos botoes por mouse
  no teste QML (hoje chama os invocaveis).
- Item 17 decidido (dono 2026-11-11): filtro da coluna clicada (nao a barra geral, que casa
  `=valor` nas 39 colunas gerais); "igual a" substitui o filtro da coluna e "diferente de"
  acrescenta; celula vazia e `qtd_derivadas` desabilitados; rotulo encurta valor longo;
  habilitado em aba congelada (com teste). TODO: (a) gravar no filtro avancado nas 11 colunas
  avancadas em vez de apagar o avancado da coluna (`FilterPanelState.cpp:104`); (b) rever o
  modo de combinar (substituir/acrescentar).
- Item 17 FEITO: `ColumnFilterViewModel::filterByCellValue/canFilterByCell` (termo por
  `domain::makeTextFilterToken`), menu da celula em `SsaTable.qml`, frase na ajuda. Corrigido junto:
  `hasFilterValue` cortava na virgula crua e duplicava valores com `\,`. Provado no SQLite real:
  inteiro (`semana_cadastro`), data dd/MM/yyyy (`data_cadastro`) e texto com virgula/barra/aspas.
  Testes novos: SearchParserTests `search parser reads a cell value token back as one exact
  term`; SqliteRepositoryTests `sqlite repository matches a cell value token on text integer
  and date columns`; PresentationFilterSmokeTest `cell_filter_equals_replaces_the_column_filter_and_applies_once`,
  `cell_filter_different_appends_to_the_column_filter`, `cell_filter_rejects_empty_value_and_derived_count_column`;
  FrozenSearchQmlTest `cell_context_menu_filters_by_cell_value`, `cell_filter_applies_inside_a_frozen_tab`.
  Nao provado: rotulo longo cabendo na largura do menu na tela real; texto digitado e nao
  aplicado na barra entra junto na consulta.
- Decisoes adiantadas pelo dono 2026-11-12 para a noite: item 20 usa as duas fontes de forma
  complementar (relatorio de membros SAM para a area atual, base de SSAs para historico e
  mudanca de setor); itens 12 e 14 podem criar chaves opcionais novas nas preferencias; teste
  existente so pode ter ajustada a assercao que contradiz o pedido (registrar arquivo:linha);
  sem push durante a noite.
- Item 12 FEITO (opcao A, sem preferencia nova): `DerivadasGraphModel::relayout` usa o layout
  horizontal quando ele cabe no viewport; senao vale a regra antiga (900 / altura > 1,2 x
  largura). Reavalia tambem ao trocar as relacoes. Testes novos (PresentationSmokeTest):
  `derivadas_graph_uses_the_horizontal_layout_when_it_fits_the_viewport` e
  `derivadas_graph_reevaluates_the_layout_when_the_relations_change` (os dois falharam com a
  regra antiga), `derivadas_graph_keeps_the_vertical_layout_when_the_horizontal_one_overflows`.
  Nao medido na tela: viewport real da janela (~850 x 226 pela leitura). TODO: (b) limiar
  configuravel; (c) escala automatica; (d) painel mais alto. Com 4+ filhas segue o scroll.
  ATUALIZADO 2026-11-26: (d) FEITO (painel do grafo cresce ate o diagrama inteiro, minimo 290,
  info da SSA nunca abaixo de 180; teste `details_window_graph_pane_grows_to_show_the_whole_diagram`).
  (b) NAO FEITO: precisa de uma linha no `Main.qml` para levar a preferencia a janela (pergunta ao
  dono). (c) NAO FEITO: ambiguo (escala minima legivel, PNG, clique nos nos).
  DECIDIDO 2026-11-29 (dono seguiu as recomendacoes): (b) adiado, a regra "horizontal quando cabe"
  ja cobre o caso medido; (c) sem escala, continua a barra de rolagem. Item 12 fechado sem codigo.
- Item 20 FEITO (cobre parte de P51/P52): causa no `ActivityAnalyticsChartModelBuilder`
  (produto cartesiano pessoas x setores/divisoes e 0.0 para par ausente), o SQL ja estava
  certo. `build(..., keepEmptySelections = true)` preserva os testes antigos; o VM manda
  `includeEmptySelections` (ausente = false) e a GUI tem "Incluir pessoas sem ocorrencias".
  Area da pessoa vem so dos dados (setor das SSAs dela); o relatorio de membros do SAM NAO foi
  usado para lotacao (pessoas mudam de setor ao longo dos anos; ele segue so para nomes de
  divisao e logins). Ocultar zeros tambem tira series zeradas; barras sem slot para valor
  ausente; legenda: card cresce pelo excedente (1 linha = 380 como antes), elide com
  `Theme.chartLegendTextMaxWidth`, paleta `Theme.chartSeriesColors` (12 cores). Medido
  offscreen: 14 series vazavam 130 px do card, agora cabem; cores distintas 5/14 -> 12/14.
  Testes novos (todos vistos falhando antes): ActivityAnalyticsChartModelBuilderTests
  `custom sector-person chart leaves a person out of the sectors where they have no SSA`,
  `custom person charts omit selected people and combinations without occurrences`,
  `custom temporal person chart adds the new sector series when a person changes sector`;
  ActivityAnalyticsViewModelTest `customSeriesOmitsEmptyPersonCombinationsUnlessAsked`;
  ActivityAnalyticsWindowQmlTest `custom_chart_hides_zero_series_from_bars_and_legend`,
  `custom_chart_legend_with_many_people_fits_inside_the_card`; tst_AnalyticsCharts
  `test_grouped_bars_give_missing_values_no_slot`, `test_multi_row_legend_grows_the_card`.
  Nenhuma assercao existente ajustada. TODO: (a) serie unica "Total" no periodo inteiro (L3);
  (b) par real sem linhas num periodo temporal segue 0 (alternativa nulo); (c) rotulo
  "Ocultar categorias..." agora tambem oculta series; (d) >12 series repetem cor; (e) a paleta
  nova muda as cores padrao de graficos customizados com 2+ series; (f) dono conferir se
  quer o relatorio SAM tambem como lotacao (decisao de 2026-11-12 "ambos, complementar").
- Item 14 FEITO: chave opcional `advanced_filter_hidden_cards` (schema 14), normalizada em
  `ColumnCatalog::advancedFilterCardKeys/normalizedHiddenAdvancedFilterCards`; sao 16 cards
  (11 de texto + macro, reprogramming, week_emission, week_execution, derivation). Botao
  "Campos..." no cabecalho do FilterPanel (aba Avancados) abre `AdvancedCardSelectorPopup`
  (abaixo se couber, senao o lado com mais espaco; medido offscreen 1180x760 e 1580x940).
  Card com filtro ativo fica visivel. Grid conta altura so entre cards visiveis. Testes
  novos: JsonPreferencesStoreTests `json preferences without hidden advanced filter cards show
  every card`, `json preferences store round-trips the hidden advanced filter cards and drops
  unknown keys`; PresentationSmokeTest `hidden_advanced_filter_cards_are_saved_and_restored`;
  AdvancedPopupQmlTest `hidden_advanced_card_leaves_the_grid_and_the_macro_row_keeps_its_height`
  (falhou com o indice fixo antigo), `advanced_card_with_an_active_filter_stays_visible_when_hidden`;
  HelpAboutQmlTest `advanced_card_selector_opens_under_its_button_and_hides_a_card`.
  RISCO: cabecalho do FilterPanel cabe exato em 1180x760 (sem folga); com painel de detalhes
  largo ja nao cabia antes. TODO: (a) seletor tambem em Preferencias; (b) menu no card;
  (c) se apertar, texto mais curto ou icone. Ambiente: LNK1235 (ssa_domain.lib corrompido)
  resolvido apagando o .lib e o .obj; causa nao investigada.
- Item 15 FEITO como correcao (sem chave nova): o painel inferior ja era SplitView arrastavel e
  "Largura detalhes" (`details_panel_width`, 320..1200) existia, mas estava MORTA desde
  `cd18481` (2026-07-12, removeu `detailsEffectiveWidth`). Religada em
  `computeDetailsPanelGeometry` (clamp a [320, min(1200, metade da janela)], valor salvo
  intacto) e o arrasto da divisoria grava a largura ao soltar. ATENCAO dono: o seu arquivo de
  preferencias tem `details_panel_width=650`; no proximo inicio o painel passa de 560 para 650
  (590 em janela 1180). Testes novos: JsonPreferencesStoreTests `json preferences store bounds
  the details panel width and defaults it when absent` (caracterizacao); PresentationSmokeTest
  `details_panel_width_setting_sets_the_details_width_and_is_saved_and_restored` e
  HelpAboutQmlTest `details_pane_width_follows_the_saved_width_and_the_split_handle` (os dois
  falharam antes). Medido offscreen: default 560 igual antes/depois em 1180 e 1580. TODO:
  (a) proporcao percentual que escala com a janela (chave nova); (b) teto 50% e minimo 520
  dos filtros sao constantes antigas; (c) tooltip em "Largura detalhes".
  ATUALIZADO 2026-11-26: (a) FEITO, chave opcional `details_panel_width_percent` (0 = largura
  fixa de antes; 1-50 = proporcao), "Acompanhar a janela" em Preferencias; (b) teto de 50% virou
  `ports::kMaxDetailsPanelWidthPercent`, minimo 520 dos filtros igual; (c) FEITO. Pergunta ao dono:
  no modo proporcional o teto de 1200 px continua valendo em telas largas?
  DECIDIDO 2026-11-29 (dono seguiu a recomendacao A): o teto de 1200 px continua valendo tambem no
  modo proporcional (como ja esta no codigo). Item 15 fechado sem codigo.
- Revisao cruzada do porte Python (`092fd69`, branch import-paridade-cpp do repo Python):
  formato/hash do `campos_rank` iguais byte a byte; 5 divergencias de comportamento (M1 media:
  total/desvio invalido derruba o Python) enviadas a sessao Python. Doc
  `2026-11-06-slice4-patch.md` corrigido por acrescimo (linha `o` tem 3 partes).
  Execucao (copias locais, CLI dev): banco gravado pelo Python com 60 planilhas (18.858 SSAs);
  `--incremental-rescan` do C++ = 18.858 inalteradas, 0 rank danificado; banco zerado com
  `--reset-db` + `--rescan` do C++ = 0 diferencas em todas as 85 colunas contra o banco do
  Python (incluindo `campos_rank` e `valores_originais`). Essas planilhas nao exercitam M1-M5.
- Item 8 FEITO (lacuna real): divisao e multi-selecao de areas ja existiam; estado so os fixos
  de estoque (SPG, APG, APL, Pendentes). Novo `AnalyticsRequest.states` (filtro por
  `situacao` ATUAL, sem caixa, com bindings) so em metricas de evento; estoque + estado e
  RECUSADO na validacao. Campo "Situacao atual" (`analyticsStateFilter`) na grade de opcoes da
  analise customizada; contrato em `sam-ssa-analytics.md` secao 9.6. Testes novos (todos
  vistos falhando): ActivityAnalyticsDomainTests `activity analytics accepts a state filter
  only for event metrics`; SqliteSsaAnalyticsPortTests `analytics sqlite port counts SSAs per
  division in the chosen current states`; ActivityAnalyticsViewModelTest
  `customSeriesSendsTheStateFilterAndNamesItInTheTitle`; ActivityAnalyticsWindowQmlTest
  `custom_state_filter_is_typed_and_sent_only_for_event_metrics`. TODO: (a) lista com os 26
  codigos em vez de texto; (b) metrica "estoque de hoje por estado" que ignora o periodo;
  (c) historico por estado (exige situacao nos snapshots: mudanca de esquema do sidecar);
  (d) listas de areas filtradas pelo estado; (e) validar codigo digitado; (f) texto de ajuda.
  ATUALIZADO 2026-11-26: (a) FEITO como botao "..." com os 26 codigos (o campo continua
  digitavel); (e) FEITO (codigo desconhecido em vermelho bloqueia o grafico nas metricas de
  evento); (f) FEITO (dica + 3 linhas na ajuda). (b), (c), (d) seguem abertos.
  Ambiente: um subagente da sessao Python rodou o CLI do NOSSO build dev (`run_cmp.sh`),
  travando o link (LNK1168) por um tempo; nao foi encerrado. Combinar com a sessao Python
  copiar o CLI para a pasta dela antes de usar.
- Itens 18 e 19 AVALIADOS (sem implementar, como pedido): `docs/audits/2026-11-12-items-18-19-evaluation.md`.
  18: recomendacao nao fazer virgula por tempo; fazer etiqueta por termo no resumo (A1).
  19: 9 inconsistencias nas macros; M1 ALTA (Baixar -> Executadas Setor conta quase nada por
  herdar a derivacao "encerradas"), M2-M5 medias. Decisao do dono: opcoes (a)-(e) no documento.
- Lacuna de teste (achado da sessao Python, conferido 2026-11-12): o contrato
  `docs/contracts/sqlite-schema.md:101-103` cita o teste "SSA merge keeps originals per matching
  source and removes stale keys", apagado no corte `2a8e157`. A regra ainda vale ponta a ponta:
  `SqliteSsaImportWriter.cpp:1121-1127` apaga do `valores_originais` toda chave fora do
  catalogo antes de gravar (o `SsaRankedMerge` sozinho nao apaga, `SsaRankedMerge.cpp:83,138-143`),
  e o `campos_rank` e codificado depois (:1156). Nenhum teste atual prova esse filtro. Proposta:
  TEST_CASE novo de integracao (linha com original de coluna fora do catalogo + update => chave
  removida, rank aceito). Paridade: o Python remove so o original obsoleto; o C++ remove todos
  fora do catalogo (decisao do dono qual vale).
  Depois: Python alinhou ao C++ (remove todos, commit Python ed77e5ce).
- Conferencia cruzada COMPLETA 2026-11-12 (copias locais, apagadas depois): banco do Python
  (43913705, 1854 planilhas de processadas) x C++ Release `--reset-db` + `--rescan` (1576 s;
  Python 2557 s). Iguais: `ssa_source_files` 1484, `ssa_situacao_observations` 2.034.108,
  `ssa_source_values` 4.066.345 (EXCEPT nos dois sentidos = 0), `ssa_table` 102.017 linhas e
  84 de 86 colunas, incluindo `valores_originais`. Diferente: 526 SSAs em
  `status_execucao_prazo` (+ `campos_rank` pelo hash), todas de planilhas do SAM em ingles: o C++
  grava o valor mais novo como chegou ("In Time"/"Exceed Time"); o Python ignora esses valores na
  projecao (ex. SSA 202219668: C++ "In Time" de 2026-07-28, Python "Dentro do Prazo" de
  2026-07-24). Enviado a sessao Python. Decisao do dono se quiser traducao: so na exibicao.
  Python corrigiu (commit Python 975c1e13: todo texto nao-data de "Prazo Limite" vai ao status
  como chegou; nao reconferido ainda). Diferenca conhecida restante: DATA na coluna "Prazo
  Limite" - o C++ grava em `prazo_limite` (data) e tambem como texto em `status_execucao_prazo`
  (`SsaSpreadsheetHeaderCatalog.cpp:120`, `SsaSpreadsheetMapper.cpp:684-686, 847-850`); o
  Python grava so em `prazo_limite`. Nao ocorre nas 1854 planilhas. Decisao do dono qual vale.
  CORRECAO 2026-11-12 manha (frase acima errada; apontado pela sessao Python e conferido): o C++
  NAO grava em `prazo_limite`. `SsaSpreadsheetMapper.cpp:684-686` so poe a celula no mapa `raw`
  (originais e avisos); a coluna vai para `status_execucao_prazo` como texto e o original fica em
  `valores_originais.prazo_limite`. Nenhum cabecalho mapeia para `prazo_limite`: no banco
  (copia, 102.397 SSAs) `prazo_limite` nao nulo = 0. O Python passou a fazer o mesmo (commit Python
  678d5807, dono decidiu "igual ao C++"). Achado lateral, sem correcao: o deslocamento de prazo das
  analises de estoque (`SqliteActivityAnalyticsProjection.cpp:256-261`) le `prazo_limite`, que nunca
  vem preenchido, entao `deadline_offset_days` fica sempre NULL. Decisao do dono.
- Teste de importacao com planilhas novas 2026-11-12 manha (copia do banco por `.backup`, apagada
  depois): 4 planilhas de 11-11 (Executadas, Pendentes Geral, Reprogramacoes, Pendentes de
  Aprovacao na Execucao), CLI dev Debug `--incremental-rescan`: 392 s, files=4 rows=21350
  inserted=380 updated=1650 verified=19320 invalid_date=30 failed=0. Depois: `quick_check` ok,
  `ssa_table` 102.017 -> 102.397 (380 novas, 0 sumiram), 482 mudaram de situacao (maior: SPG -> SEE
  106), `ssa_source_files` 1484 -> 1488.
- Item 6 FEITO (2026-11-12 manha, dono pediu trabalho em paralelo): ajuda em
  `resources/help/01..06-*.txt` (visao geral dos menus, pastas e arquivos, como importar, busca e
  filtros com o texto antigo do HelpDialog sem mudanca, situacoes, divisoes e setores), compilada
  no binario (`qt_add_resources` em `ssa_build_info`) e lida em ordem de nome por
  `app/HelpText.cpp`; o runtime passa `helpText` ao Main.qml como `buildInformation`. Nada
  inventado: situacoes de `ColumnCatalog::statusShortcutCodes`, setores de
  `kSamOrganizationalUnits`, divisoes de `kDivisionPrefixes`, pastas de `AppPaths`/`StartupOptions`,
  menus de `Main.qml`. Testes novos: `HelpTextTests.cpp` (ordem das secoes; cada situacao, divisao
  e setor do codigo aparece com o mesmo texto, entao a ajuda nao fica desatualizada em silencio) e
  slot `help_dialog_shows_the_help_text_given_to_the_main_window`. README continua intacto.
  TODOs/perguntas: (a) "Guia de instalacao" ainda abre o README.md (`AppPaths.cpp:40-49`, scripts
  de pacote copiam o README); o dono disse que o README nao e ajuda do app: trocar por um
  `instalacao.txt` mexe nos 5 scripts de pacote e em `PackageWindows.Tests.ps1`; (b) os .txt nao
  saem soltos no pacote, so dentro do programa; (c) titulo do dialogo mudou de "Como usar busca e
  filtros" para "Ajuda do SSA Consulta Rapida"; (d) nao validado em tela real.

### D4. Decisoes do dono 2026-11-12 (fim da manha) e o que foi feito (commits locais, sem push)

Respostas do dono: 19 (b); 18 (b) "ver se a etiqueta se comporta, tamanho"; 15 aplicar 650; 20 (a),
relatorio SAM fica para uma classe futura de atualizacao de areas de pessoas que usa as duas fontes
(TODO prioridade bem baixa); 5 (a) conferir no Python antes; 6 (a) e o README atual vira documento
interno fora do Git, README passa a descrever o programa para o usuario, sem dados pessoais nem
build; 7 Campos com a mesma altura das abas, no canto direito, icone quando apertado (terceiro
botao de filtro previsto a esquerda); 16 e 2/13 num sprint proprio neste branch depois de
estabilizar; 10 com as capturas do SAM (Historico de Alteracoes e Transicoes) e pedidos abaixo.

- Item 19 FEITO (`c4d4aaa`): M1 o relatorio de executadas tira tambem o "derivadas encerradas"
  (`SqlQueryBuilder.cpp`, so o modo ClosedDerived; os outros modos de derivacao continuam valendo);
  M4 `AdvancedMacroFilterViewModel::refreshFromState` deriva "Baixar" do estado (limpar tudo,
  desfazer, preferencias e filtro salvo movem o combo); M5 o "x" tira o filtro de situacao e a
  derivacao gravados pelo Baixar e mantem os outros; M9 o combo mostra o rotulo. Testes novos:
  SqliteRepositoryTests `sqlite repository executadas report ignores the closed derived half of
  Baixar`; FilterPanelSmokeTest `baixar_macro_follows_the_filters_and_its_clear_button_removes_the_preset`;
  AdvancedPopupQmlTest `macro_combo_shows_the_option_label_not_the_internal_key`. M2/M3/M6/M8
  seguem abertos (regra do dono).
- Item 18 FEITO (`6882dd0`): etiqueta por termo no resumo ("Busca: contem X", "comeca com",
  "termina com", "igual a", "diferente de", "exclui", "padrao"); o "x" tira so aquele termo
  (`SearchViewModel::removeTerm`, que reaplica; o ultimo termo equivale a limpar). A leitura de um
  termo foi para `domain::parseSearchTerm` (TextFilterToken) porque presentation nao pode incluir
  `query/` (teste de camadas); `SearchParser` usa a mesma funcao, sem mudanca de comportamento.
  Tamanho: etiqueta nunca encolhe abaixo do texto; o excedente vai para a rolagem horizontal ja
  existente. Testes novos: PresentationFilterSmokeTest
  `search_term_labels_name_each_term_and_one_term_can_be_removed`; AdvancedPopupQmlTest
  `search_summary_shows_one_whole_tag_per_term_and_scrolls_when_full`. Virgula por tempo NAO feita.
- Item 15: nada a fazer; a causa de nao aplicar era o `cd18481` (2026-07-12) que removeu
  `detailsEffectiveWidth`, ja corrigido antes (ver D3).
- Item 7 FEITO (`01a30ee` + correcao `af3bc5a`): "Campos..." no canto direito, altura das abas,
  icone U+2630 quando o texto deixaria menos de `Theme.controlHeight` livre no painel. Medido
  offscreen: 1180x760 sem texto (faltariam 98 px), 1580x940 com texto (sobram 254 px). O primeiro
  commit deixava o cabecalho passar da borda do painel em 1180 (botao fora da area visivel); o
  teste novo comparava com a largura do proprio cabecalho e nao pegou; o teste antigo do popup
  pegou. Correcao: abas `fillWidth` com maximo 330 e minimo natural; decisao texto/icone pela
  largura do painel; popup reposiciona quando a largura dele ou do botao muda (defeito antigo,
  barra de rolagem que some). Teste novo HelpAboutQmlTest
  `advanced_card_selector_sits_right_as_tall_as_the_tabs_and_shrinks_to_an_icon` (agora tambem
  confere que o cabecalho cabe no painel). Nenhum teste existente alterado.
- Item 6 FEITO (`fb06d5d`): `docs/instalacao.txt` novo (Windows, macOS, Linux, primeira abertura,
  atualizar), aberto por Ajuda > Guia de instalacao (`AppPaths::installationGuidePath`) e copiado
  para `doc/` pelos 5 scripts de pacote. README reescrito para o usuario; o README antigo (comandos
  git, remotes, build) foi copiado para `docs/local/README-desenvolvimento.md` (pasta ja ignorada
  pelo `.gitignore`, so neste clone; tambem no historico do Git). `PackageWindows.Tests.ps1` linhas
  180 e 386: README.md -> docs/instalacao.txt (liberado pelo dono na opcao 6a). Teste novo
  StartupOptionsTests `installation guide is docs/instalacao.txt of a clone and the packaged copy
  otherwise`. Pester 11/11 no Windows PowerShell 5.1 (no PowerShell 7 2 casos nao rodam:
  `Add-Type -OutputType ConsoleApplication` nao existe la, ambiente).
- Item 10 FEITO (`40cdb92`): janela de detalhes com abas Detalhes | Linha do tempo | Transicoes;
  timeline propria por janela (`SsaTimelineViewModel::createForWindow`, mesma porta), uma carga
  serve as duas abas. Linha do tempo: mais nova em cima, sem "visto em", sem rotulos
  "situacao:"/"responsavel:", sem "#" e sem segundos. Numeracao "estado N de M" e calculada no
  codigo pela data das planilhas (nao vem do banco): o maior N ja era o mais novo. Transicoes:
  `domain::situationTransitions` (faixas de situacao consecutivas, tempo entre as primeiras
  planilhas de cada uma), diagrama em pares como as capturas do SAM (mais antiga em cima), Copiar
  (SVG gerado em C++) e PNG (grabToImage). Grupo de acesso ignorado; responsavel nao aparece nas
  transicoes porque as observacoes de situacao nao guardam pessoa (nao inventado). Assercoes
  AJUSTADAS por contradizerem o pedido: PresentationSmokeTest
  `timeline_tab_lists_situations_and_every_state_of_an_event` (ordem, "Parcial 14", sem segundos,
  sem "situacao:", sem "seen"). Testes novos: SsaTimelineTests `situation transitions pair
  consecutive bands with the time between first sightings`; PresentationSmokeTest
  `timeline_transitions_pair_situation_changes_with_the_time_between`; HelpAboutQmlTest
  `details_window_opens_with_timeline_and_transition_tabs`. ATUALIZADO 2026-11-26: (a) FEITO
  (aba "Transicoes" no painel inferior, mesma carga da linha do tempo; teste
  `details_panel_shows_the_transitions_of_the_selected_ssa_in_a_tab`). TODO: (a) aba Transicoes tambem no
  painel inferior; (b) ordem mais nova em cima tambem nas transicoes; (c) "Cancelar tudo" nao
  para a timeline de uma janela de detalhes (fechar a janela para e espera); (d) nao visto em
  tela real; (e) duvida do dono "23/01/2025 07:47 ... de 23/01/2025 07:47:09 ate ...": e o mesmo
  instante (cabecalho = inicio do evento sem segundos; linha de baixo = periodo desde/ate).
- Item 5 conferido (somente leitura): o Python NAO tem essa conta (nenhuma analise de prazo por
  dias). Banco real: `prazo_limite` 0 de 102.017, `data_limite` 12.936; `status_execucao_prazo`
  "Dentro do Prazo" 82.785, "Fora de Prazo" 12.497, vazio 6.153, "In Time" 459, "Exceed Time" 67,
  "Nao Aplica" (com acento) 56. Efeito em `ActivityAnalyticsSqlBuilder.cpp:262-272` (metrica
  PendingDeadline): sem deslocamento, "Dentro do Prazo" cai em 'not_applicable_or_unknown' (nunca
  'on_time' nem 'warning'); "In Time"/"Exceed Time" e "Nao Aplica" com acento nao sao
  reconhecidos. Decisao do dono (sem codigo).
- LNK1235 (`ssa_domain.lib` corrompido) apareceu de novo; resolvido apagando o .lib.
- 2026-11-12 meio-dia: dono aprovou o prazo opcao (a) e manter as transicoes com a mais antiga em
  cima; push liberado (GitHub `dev` = a4ac337; GitLab recusou a credencial HTTPS). A opcao (a)
  NAO foi aplicada ainda: contradiz `ActivityAnalyticsDomainTests.cpp:84` ("Dentro do Prazo", -1
  => vencida) e `:91-92` ("Dentro do Prazo" sem deslocamento => desconhecido), e a projecao le
  `prazo_limite` (`ActivityAnalyticsProjectionTests.cpp:57, 108, 124`). Fica para sessao propria,
  com as assercoes que mudam mostradas ao dono antes (detalhes no handoff).
- 2026-11-12 tarde: prazo opcao (a) feito em `167cc44`. Depois, na `dev`: `7f17e5b` (C4702 de
  cabecalho Qt fora tambem no Release), `55de778` (pasta curta `build\w\<arch>\<toolchain>\msvc22\<preset>`),
  `df9e6d5` (revisao do dono da janela de detalhes: abas abaixo do grafo, sem dados so a mensagem,
  situacao da execucao parcial depois da data, "1 de 3" sem "estado", sem a linha "Datas vem das
  planilhas diarias") e `ed12185` (CHANGELOG).
- 2026-11-13: `dev` = `ed12185` no GitHub e no GitLab (conferido com `git ls-remote origin` e
  `git ls-remote github`). O Mac nao tinha as correcoes porque o push do GitLab falhou em 12/11
  (credencial); falta o dono puxar a `dev` no Mac e rever a linha do tempo la.

### D5. Decisoes do dono 2026-11-13 e o que foi feito na `dev`

Aprovado pelo dono: Preferencias em abas com o seletor de campos dos filtros avancados (TODO (a)
do item 14; regra do dono: toda opcao interna tambem aparece nas Preferencias, organizada, com
abas se preciso); item 19 M8 e as recomendacoes de M2 (relatorio respeita a busca), M3 (faixa de
execucao do usuario vale e o texto diz o periodo) e M6; item 9 (P50-P52) fica para depois.
Opiniao pedida pelo dono: um branch por feature para 2/13 e 3 (em sequencia, mesmo espaco da
tela) e para 16 se for grande; cada branch so com autorizacao dedicada, quando as descricoes
chegarem.

- Preferencias em abas FEITO: Aparencia, Detalhes, Tabela, Filtros avancados, Importar
  planilhas. A lista de campos dos filtros avancados virou `AdvancedCardChoiceList.qml`, usada
  pelo popup "Campos..." e pela aba (mesmos objectName). Aba "Importar planilhas" e nao
  "Importacao": o helper `menuBarItemFor` de `HelpAboutQmlTest` acha qualquer item visivel com o
  texto do menu e o teste `main_window_menus_dialogs_and_cancel_with_running_work` falhou com o
  nome igual (A/B com stash: passa sem a mudanca, falha com ela; teste existente intacto).
  Teste novo: HelpAboutQmlTest `preferences_tabs_include_the_advanced_filter_cards`.
  Inventario das opcoes fora das Preferencias: atualizacao SAM (dialogo proprio em SAM) e
  "linhas por pagina" (paginador). TODO: (a) levar as duas para abas das Preferencias;
  (b) nao visto em tela real. Ambiente: o PATH da maquina agora tem Qt 6.12.0 e o build `dev`
  usa 6.11.3; rodar o executavel de teste direto mistura as DLLs (rodar com
  `C:\Qt\6.11.3\msvc2022_64\bin` na frente do PATH).
- Item 19 M3 FEITO: `reportRequestFromState` so poe o mes vigente quando o painel nao tem faixa de
  execucao; ponta aberta continua aberta (o `SqlQueryBuilder::buildExecutadasReport` limita).
  Texto "N linhas agrupadas na faixa de execucao 202640-202645." / "desde" / "ate" e subtitulo
  "Execucao ..." (sem faixa: "no mes vigente" e "Mes atual", como antes). Teste novo:
  PresentationFilterSmokeTest `macro_report_covers_the_execution_range_typed_in_the_panel`
  (falharia no codigo antigo, que sobrescrevia a faixa: conferido pela leitura, nao executado).
- Item 19 M6 NAO FEITO (espera o dono): trocar o Baixar para "!=COD" muda tambem
  `FilterPanelSmokeTest.cpp:473` (fixture de preferencias com a string antiga, teste do item 19
  de 2026-11-12), alem da linha 443 aprovada; preferencias e filtros salvos com "!SCA,..." deixam
  de marcar o Baixar no combo (o filtro continua igual). Opcoes: (a) trocar e ajustar a 473;
  (b) trocar e aceitar as duas formas no `baixarPresetActive`; (c) nao trocar.
- Item 19 M2 e M8 FEITOS: o relatorio parte da requisicao que a grade mostra
  (`BrowseOrchestrator::displayedRequest`, a mesma da exportacao): busca aplicada (nao o rascunho
  digitado), colunas, setor, exclusao e avancados; pagina, ordem e colunas da grade nao entram.
  Painel sozinho (sem grade, testes) continua lendo o estado do painel, sem busca. M8: o
  relatorio guarda a requisicao que contou; a cada `pageChanged` da grade compara de novo e, se
  mudou, `reportStale` vira true e o texto ganha "Desatualizado (a grade mudou depois do
  relatorio): ". Sem mudanca de QML nem de altura do card. Ligacao em `BrowseViewModel` via
  `FilterPanelViewModel::macroReport()`. Teste novo: PresentationFilterSmokeTest
  `macro_report_counts_the_grid_search_and_says_when_the_grid_changed`. TODO: (a) marcar
  desatualizado ja na edicao do painel, antes de aplicar; (b) botao "Atualizar" no card;
  (c) nao visto em tela real.
- Item 19 M6 FEITO (dono 2026-11-13: opcao (a), "sem deixar nada dubio nem quebrar"):
  `kDownloadableStatusFilterExpression` = "!=SCA,!=SCC,!=SES,!=STE"; `baixarPresetActive` compara
  os termos lidos por `domain::parseTextFilterTokens` (o parser ja le "!SCA" e "!=SCA" como o
  mesmo termo "diferente de"), entao a forma antiga continua reconhecida sem alias novo. Motivo:
  as preferencias reais do dono (2026-11-13) tem o Baixar ativo na forma antiga. Assercao
  ajustada com ok do dono: `FilterPanelSmokeTest.cpp:443` (string gravada). A linha 473 ficou
  intacta e agora prova que a forma antiga marca o Baixar. Suite 434/434.
- TODO (a) do D5 FEITO (dono aprovou todas as proximas atividades em 2026-11-13; descricoes de
  16, 2/13 e 3 ainda nao chegaram, nada aberto delas): aba Tabela ganha "Linhas por pagina"
  (`PageSizeSpinBox.qml`, usado tambem pelo paginador; liga na aba de busca na tela,
  `root.activeBrowse`) e aba nova "Atualizacao SAM" (`SamRefreshSettings.qml`, usado tambem pelo
  `SamRefreshDialog`; mesmo modelo `actions.workflows`). Nome "Atualizacao SAM" e nao "SAM" pelo
  mesmo motivo do "Importar planilhas". Assercao ajustada: HelpAboutQmlTest
  `preferences_tabs_include_the_advanced_filter_cards` conta 6 abas em vez de 5 (teste criado
  nesta mesma sessao, `1074708`). Teste novo: HelpAboutQmlTest
  `preferences_hold_the_rows_per_page_and_the_sam_refresh_options` (seta de cima soma 5 na
  aba de busca; valor mudado no modelo aparece nas duas abas). TODO: "Atualizar agora" tambem
  na aba (hoje so no dialogo do menu SAM); nao visto em tela real.
- TODOs restantes do D5 (dono 2026-11-13, "de acordo" com a recomendacao):
  (1) "Atualizar agora" na aba Atualizacao SAM FEITO: `ActionButton`
  `preferencesSamRefreshNowButton` no canto de baixo da aba, mesma condicao e mesma chamada do
  `SamRefreshDialog` (`refreshSamNow`); dialogo e menu intactos. Teste novo: HelpAboutQmlTest
  `preferences_sam_tab_runs_the_refresh_only_when_enabled` (botao existe, nao cobre as opcoes,
  segue `samRefreshEnabled`; o clique nao e exercitado). Suite 434/434 (3 skips de ambiente).
  (2) Marcar desatualizado na edicao do painel DESCARTADO: antes de aplicar a grade nao mudou e
  o relatorio ainda bate com ela; o aviso seria falso.
  (3) Botao "Atualizar" no card NAO FEITO, espera o dono: refazer ja existe, escolher de novo
  "Executadas por setor/divisao" no combo do card (`setSelectedMacro` limpa o combo depois de
  gerar, `AdvancedMacroFilterViewModel.cpp:202-206`). O botao seria so um atalho e teria de
  guardar qual macro gerou o relatorio. Alternativa menor: o texto de desatualizado dizer como
  refazer (muda texto fixado em teste, precisa ok).
  Ainda nao visto em tela real.
  (3) RESOLVIDO 2026-11-14 pela ideia do dono (opcao 1a, so o relatorio): a janela do grafico
  ganha "Semana" (semana ISO atual), "Mes" (semanas ISO que tocam o mes atual) e "Ano" (YYYY01
  ate a ultima semana ISO do ano, 52 ou 53), que refazem a ultima macro com esse periodo
  (`showReportPeriod`); o painel e a grade nao mudam. Escolher a macro de novo no combo volta ao
  periodo do card "Semana execucao" (mes atual sem ele). Combo: "Exibir o grafico e somente o
  grafico" vira "Grafico SSA Executadas". Card: sai "N linhas agrupadas ...", fica so o rotulo
  do periodo; desatualizado vira so "Desatualizado". Assercoes de texto ajustadas com ok do dono
  em `PresentationFilterSmokeTest.cpp` (antes 540, 550, 559, 602, 610). Teste novo:
  `macro_report_period_buttons_rerun_the_report_without_touching_the_panel`. O clique nos botoes
  QML nao e exercitado por teste; nao visto em tela real.
  Depois (mesmo dia): semana ISO passa a vir de `AdvancedWeekFilterViewModel::isoYearWeek` (o
  helper local repetia o calculo). Teste QML novo: AdvancedPopupQmlTest
  `macro_chart_window_period_buttons_call_the_view_model` (os tres botoes chamam
  `showReportPeriod` com "semana", "mes", "ano"; desabilitados durante o carregamento). Ainda nao
  visto em tela real: a captura do app so pega a janela principal.
- Revisao da M6 pedida pelo dono (2026-11-13), so leitura:
  (1) SQL muda de fato: "!SCA" compila como `NOT (situacao LIKE '%SCA%')` (nao contem) e
  "!=SCA" como `NOT (situacao = 'SCA' COLLATE NOCASE)` (`TextFilterSqlCompiler.cpp:85-99`,
  `:238-262`). NULL igual nas duas (`NOT COALESCE(..., 0)` mantem a linha).
  (2) Banco real (leitura, sqlite3 -readonly): 103.330 SSAs, 0 situacao nula, vazia, com
  tamanho diferente de 3 ou fora de maiuscula/trim; 0 linhas em que "nao contem" e "igual"
  divergem para SCA/SCC/SES/STE. Resultado identico hoje; com valor sujo (espaco em volta) a
  forma nova manteria a linha.
  (3) O painel ja lia o filtro avancado de situacao como exato: `statusFilterTerms`
  (`FilterPanelViewModel.cpp:321-331`) usa `parseTextFilterTokens` e `applyStatusFilterTerms`
  regrava com `joinTextFilterTokens` ("!=X"); antes da M6 um clique num atalho de situacao
  trocava o Baixar de "nao contem" para "exato" sem aviso. A M6 elimina essa diferenca.
  (4) Python (leitura): `MACRO_BAIXAR_STATUS_EXCLUSIONS = tuple(sorted(SSA_ENCERRADAS))`
  (`gui/ssa/filter_domain_rules.py:22`), exclusao por codigo; a forma exata fica mais perto.
  (5) Testes: forma nova gravada (`FilterPanelSmokeTest.cpp:443`), resultados DEC-02 iguais com a
  forma nova (`baixar_macro_dec02`, `baixar_macro_matches_python_parent_rule_on_sqlite_fixture`),
  forma antiga reconhecida e limpa pelo "x" (`:471-485`), forma antiga no SQLite
  (`SqliteRepositoryTests.cpp:526`). Frase do CHANGELOG corrigida ("o resultado nao muda" virou
  "no banco atual o resultado e o mesmo", com o motivo).

Owner screen rules: all of them in docs/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
