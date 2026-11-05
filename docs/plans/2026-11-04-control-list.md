# Lista de controle - PR #10 / MR !1 e proximo branch (2026-11-04)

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

| ID | Sev. | Resumo | Status |
|---|---|---|---|
| R9 / F1 | alta | cancelar + invalidar + reload deixa `loading=true`; pedido durante Canceling e descartado | ABERTO |
| R12 | alta | duplicata removida por caminho apos troca do arquivo pode apagar planilha nova | ABERTO |
| R2 / qodo 1 / greptile | alta | rescan publica sidecar de analises antes do banco; cancelamento diverge | ABERTO |
| R10 | alta | importacao > 64 arquivos pode desativar derivadas aceitas | ABERTO |
| R3 | alta | migracao v2 depende de CLI ou GUI abrir primeiro | ABERTO |
| R1 | alta | referencia aceita torna o banco nao importavel | ABERTO |
| R13 / R14 | alta | closure do grafo explode; verificacao no-op sem stop token | ABERTO |
| R18 | alta | shared strings XLSX sem limite de memoria expandida | ABERTO |
| R4 / R5 | media | encerramento e tempo de vida das pesquisas em aba | ABERTO |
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
| cubic DesktopMainViewModelFactory.cpp:150 | media | porta de pesquisa em aba sem guarda de pasta temporaria | ABERTO |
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
| Rollback do pacote apaga `final\` sem promover o novo (`scripts/lib/package_common.ps1:250`) | alta | autorizado; Pester | ABERTO |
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
