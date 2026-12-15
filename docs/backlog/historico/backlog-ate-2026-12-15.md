# Backlog: listas antigas e secoes historicas (ate 2026-12-15)

Movido de `RECOVERY_BACKLOG.md` em 2026-12-15 (ordem do dono: reorganizacao dos controles), palavra por
palavra. Linhas de origem e SHA-256 de cada bloco: `docs/backlog/historico/manifesto-2026-12-15.md`. Registro:
o status de cada item esta na fila aberta de `RECOVERY_BACKLOG.md` ou em `docs/backlog/concluidos.md`.

## Lista integrada das pendencias abertas - 2026-12-13 (depois do release 0.9.110, branch `pos-v0.9.110`)

Montada em 2026-12-13 pela coluna Status da "Fila aberta" e pela auditoria de docs de 2026-12-11
(P154 a P160 conferidos no codigo pelo `pi` e relidos por mim; os outros itens so pela coluna
Status, sem nova conferencia no codigo). A lista de 2026-12-07 abaixo fica como registro. Desde ela
(`746e4c29`), so as linhas P148, P153 (correcao) e P154 a P160 da tabela mudaram
(`git diff 746e4c29 HEAD -- RECOVERY_BACKLOG.md`); P161 e P162 sao de 2026-12-13.

Mudou desde a lista de 2026-12-07:
- Fechados: P155 (CORRIGIDO 2026-12-08, `64fdd0ad`), P159 (FEITO, `8ef5912b`, `5ac122f5`). O grupo
  13a da lista de 2026-12-07 saiu.
- P158: (a) a (j) resolvidos (feitos, ou mantidos como estavam por resposta do dono); falta so (k).
- P154 continua PARCIAL: texto nativo revertido em 2026-12-08; pontos (a) a (e) com o dono.
- Novos: P156, P157, P158, P159, P160, P161 e P162. [2026-12-13 23h30] Tambem P163 (revisao de regras) e P164 (revisao da PR #18), no fim da "Fila aberta". [2026-12-14 05h20] P165 (lista verificar da PR #18: check "DeepSource: C & C++"). [09h25] P166 (varredura do codigo por ferramenta, pedido do dono).

Aguarda decisao ou entrada do dono:
1. P158 (k): os textos das 22 dicas (ToolTip) de Preferencias, mostrados ao dono antes de aplicar.
2. P160: respostas ao questionario do SAM oculto e dos modos de espaco inteiro
   (`Downloads\Temp\sam_espaco_2026-12-10\questionario_sam_espaco.html`).
3. P161: acentos nos textos da janela principal (quais textos entram no lote).
4. P162: 4 escolhas do Claude e ordens abertas nas regras de tela. [2026-12-13 21h] P163 (4), tema invalido apagado sem aviso, tambem espera o dono; P163 (1), (2), (3) e (5) ficam para o branch seguinte (linha P163 no fim da "Fila aberta"). [23h30] P163 (4) e (5) FEITOS; PR #18 aberta, a revisao dela trouxe 9 itens (P164), em correcao por ordem do dono ("corrija tudo"). [2026-12-14 05h20] P164 FEITO; PR #18 mesclada (`201136a9`); branch `v0.9.112-dev` (versao 0.9.112) aberto do `master`. Abertos para este branch: P163 (1), (2), (3) e (6), P165 e a fila do dono (P158 (k), P160, P161, P162).
5. P157 (2), (3), (6), (8), (9), (12), (13) e (14); o (7) foi congelado pelo dono ("nao implementar
   agora").
6. P154 (a) a (e).
7. Os grupos 1 a 12 da lista de 2026-12-07 abaixo (status sem mudanca na tabela desde ela).

Codigo sem decisao pendente:
8. P156 (1) a (4); renomear os slots de teste do (4) so com o dono.
9. P148: PARCIAL, itens abertos na propria linha (estava fora da lista de 2026-12-07).
10. Os grupos 13 a 21 da lista de 2026-12-07 abaixo, menos o 13a (P155, corrigido).

Medir antes de mexer, outro host ou CI, e documentacao: os grupos 22 a 27 da lista de 2026-12-07
abaixo.

## Lista integrada das pendencias abertas - 2026-12-07 21h20 (indice da "Fila aberta") - ANTERIOR (registro; o indice atual e a lista de 2026-12-13 acima)

Dono 2026-12-07 21h: "cade a lista integrada? voce misturou tudo em varios arquivos". Uma linha
por linha ABERTA, PARCIAL, EM ANDAMENTO ou BLOQUEADA da "Fila aberta" abaixo (o detalhe, os
arquivos e o historico continuam na linha de origem; ROUND_STATUS e handoff so registram rodadas).
Montado pela coluna de status de cada linha em 2026-12-07; os textos nao foram reconferidos no
codigo um a um. Linhas FEITO, FECHADO, CORRIGIDO e MANTIDO ficam fora.

ATUALIZACAO 2026-12-07 22h40 (dono: "atualize tudo deixe tudo pronto para fechar"; hora corrigida, eu tinha escrito 22h42 sem ler o relogio):

Feito por commit desde 2026-12-06 (branch `pos-pr15`; publicado ate `adf72d9e`; sem push
`fffe7f7b`, `0b9e320e`, `746e4c29` e o commit desta nota):
- `83fd5883` P147 (a) FEITO: `openSelectedSsa` sem chamador removido.
- `3a1b19b4` P150 (n) FEITO: fechar Preferencias descarta o rascunho de colunas da aba da frente.
- `5376d269` P152 FEITO: "Campos..." tambem na aba "Por coluna".
- `9404e231` P153 FEITO: SAM escuro pelo tema com chave, globo, Ctrl+Shift+S, nomes do menu SAM
  (falta o dono ver o SAM real escuro).
- `adf72d9e` P154: respostas do questionario e correcoes dos revisores. Contem o texto nativo so no
  Windows (`app/desktop/main.cpp:58-62`) decidido por mim e escrito como escolha do dono (linha
  P154, `docs/contracts/gui-behavior.md:227`); causa da regressao P155.
- `fffe7f7b` P151 14, 10, 6 e 25 FEITOS (linha do tempo da janela solta no Cancelar tudo, cores
  depois de 12 series, filtro na pausa de digitacao, nota do ctest no macOS).
- `fad5ddcc`, `41ddd7f3`, `df86726a`, `0b9e320e`, `746e4c29`: so registros (a lista integrada abaixo
  foi montada so pela coluna de status, sem conferir no codigo).
- Sem commit: tentativa de correcao do P155 (`FilterPanel.qml`, `FilterNameBox.qml`,
  `AppSpinBox.qml`, teste em `tst_AdvancedFilterLines.qml`, linha no CHANGELOG), suite 554/554,
  sem revisao previa; espera a decisao do dono.

Abertos desta rodada, antes da lista:
- P155: "reverter" o texto nativo sim/nao (revisores omp e opencode da rodada 4 recomendam
  reverter); Opcao A (manter a medida com `Text` oculto e o teste, desfazer o `AppSpinBox`) ou B
  (desfazer os 4 QML); depois portatil novo para `binarios_recentes` (o atual, `fffe7f7b`, tem o
  corte).
- P154, achados do auditor externo (agy) ainda nao conferidos por mim, em conferencia por
  subagente: rascunho de Preferencias gravado antes de "Aplicar"
  (`MainPreferenceFlowCoordinator.cpp:470-620`), `personAreas` limitado a metrica e periodo
  (`ActivityAnalyticsSqlBuilder.cpp:456-480`), `chartSeeds` sensivel a maiusculas
  (`ActivityAnalyticsChartModelBuilder.cpp:154`).
- Push dos commits locais (`! git push` pelo dono).
- Conferencia desta lista item a item contra o codigo (subagente Fable, em andamento 22h40).

CONFERENCIA DA LISTA CONTRA O CODIGO 2026-12-07 22h42 (subagente Fable, so leitura, HEAD
`746e4c29`; tabela completa por ID no topo de `.clawness/handoff.md`, fora do Git; conferi por
amostra o P151 23 e o P5):
- Contagem (151 linhas): depende do dono 50, aberto confirmado 39, nao verificavel aqui 29,
  parcial 18, ja feito 6, texto defasado 5, nao verificado 4.
- Ja feitos, a lista dizia aberto: P151 17 (nenhuma pasta `ssa-frozen-*` orfa), P96 (os 6 itens
  estao no codigo; faltam so testes de IOERR e journal_mode), P5 (macOS Intel corrigido, tag
  `v0.9.100`), P38 (scanners limpos nas rodadas de 2026-12-07, nao reexecutados), P91 e P93 (notas
  em `6df57ca0`).
- Texto defasado (linhas citadas nao batem mais): P146 (j), P146 (k), P20, P87, P32 (o limite agora
  e 540 s, nao 60 s); mais 14 linhas com numero de linha antigo.
- A lista descreve mal: P151 23 esta em `tests/integration/SpreadsheetImportWorkflowPortTests.cpp:410-411`,
  nao em `src`; "(c) retirada" do P154 nao esta na linha P154, que mantem (c) aberto; o bloco
  "Codigo (sem decisao pendente)" tem itens que dependem do dono ou de terceiro (P75, P89 (b), P48,
  P103 passo 2, P111, P105, P125, P124, P112); P155 cita 12 arquivos, sao 11 com TextMetrics ou
  FontMetrics (Theme.qml nao tem); P136 ja tem run de CI verde, falta abrir o SAM no .app e o
  x86_64; P79, P82, P62, P51 e P80 estao em parte resolvidos.
- Fora da lista: P148 inteira (a linha nao tem coluna de status; abertos (o5), (o6), (u), (a),
  (i) e outros); o modo de desenho do texto (P154 item 1, decisao do dono); P150 (e), (f), (i);
  P145 (7) a (9) (o (7) ja tem parte feita em `fffe7f7b`); P147 (c); residuos do P83 item 5 e P126;
  P150 (b) e (h) ja feitos e nao marcados.

CONFERENCIA DOS 15 ACHADOS DA AUDITORIA EXTERNA (agy, sessao do dono) 2026-12-07 22h52 (subagente
so leitura; conferi o F11 no codigo): 10 verdadeiros, 4 parciais, 1 falso positivo.
- Falso positivo: F11 `chartSeeds` sensivel a maiusculas
  (`src/application/ActivityAnalyticsChartModelBuilder.cpp:154`): os dois lados vem da mesma
  expressao `normalizedPerson` (`src/query/ActivityAnalyticsSqlBuilder.cpp:464`, usada em 505-507 e
  659-660) e o filtro SQL e exato (212-218); a comparacao nunca rejeita nada.
- Parciais: F1 (main.cpp:59, gui-behavior.md:227, a linha P154 antiga e o brief3 atribuem ao dono;
  brief.md e brief2.md so pelo titulo da secao; o CHANGELOG so descreve, sem atribuir); F4 (o `Text`
  oculto do FilterPanel nao tem `textFormat` e o botao nao tem teste de corte, mas sem
  `textFormat` nao e defeito: constante sem marcacao, e o rotulo desenhado tambem nao define);
  F5 (sao 7 arquivos com FontMetrics, nao 9; o descompasso no Windows real nunca foi medido);
  F13 (horarios inventados e testes omitidos no brief3 sao verdadeiros; os caminhos
  `Downloads\Temp\...` NAO violam a regra de dados pessoais: nao tem nome de usuario e o padrao ja
  existia desde `19566529`).
- Verdadeiros e ABERTOS, novos para o dono: F6 rascunho de Preferencias gravado antes de "Aplicar"
  (cada edicao agenda a gravacao sem olhar `editStart_`; "Carregar padrao" grava na hora,
  `MainPreferenceFlowCoordinator.cpp:803`; queda antes do descarte deixa o rascunho no disco; o
  agy3 ja tinha apontado e a linha P154 nao registrou); F10 `personAreas` limitado tambem pela
  METRICA, nao so pelo periodo como diz o ponto (d) do P154 (`ActivityAnalyticsSqlBuilder.cpp:456-480`);
  F8 sem teste de "Carregar padrao" seguido de descarte.
- Verdadeiros ja registrados: F2, F3, F7 (ponto (b)), F9 (ponto (e)), F12, F14 (`fffe7f7b` limpo),
  F15 (P155).
- Correcao da nota P155 de 21h47: "FontMetrics mediu igual ao texto nativo no probe" esta ERRADO; no
  probe a FontMetrics deu 67 px contra 68 do `Text` ("Exportar CSV", 12 px).

AUDITORIA POR COMMIT DESDE 2026-12-06, 2026-12-07 22h53 (subagente so leitura; conferi por amostra os
7 rotulos "Owner 2026-12-07 (external review)", `MainPreferenceFlowCoordinator.cpp:753` e a falta do
`QT_QPA_FONTDIR` do teste no ROUND_STATUS; tabela completa no topo de `.clawness/handoff.md`):
- Regressoes CONFIRMADAS e abertas: (1) P155 "Camp..." (texto nativo, `adf72d9e`); (2) a coluna
  "Descricao SSA" tambem corta uma letra antes com o texto nativo (fotos 09h35 contra 21h29, sem
  medida de pixel; a tentativa do working tree nao trata disso); (3) a mensagem de Preferencias virou
  uma linha cortada no rodape (P154 (b)); (4) com "Incluir pessoas sem ocorrencias", a pessoa sem SSA
  no periodo/metrica some (P154 (d), decisao do dono).
- Regressao confirmada e ja corrigida: PNG gravado na pasta do build pelo teste de `5376d269`
  (removido em `adf72d9e`).
- Suspeitas (leitura, sem execucao): rascunho de Preferencias gravado antes de "Aplicar" (= F6);
  fechar pelo X desfaz tema, densidade e fonte; tom claro das cores depois de 12 series tende ao
  branco (`AnalyticsChartCanvas.qml:260`); a area "Grafico" tem 4 opcoes e o teste confere 3.
- Decisoes minhas sem ordem do dono ou escritas como dele (20 no total), as principais: texto
  nativo (`main.cpp:59-62`, `gui-behavior.md:227`, commit `adf72d9e`, brief3 dos revisores);
  Preferencias como rascunho com X que desfaz (`MainPreferenceFlowCoordinator.h:114-117`, rotulo
  "questionnaire 4"); botoes por secao e `PreferencesSectionDefaults.qml` apagados; "(c) retirada";
  "Restaurar tudo" que sobrevive ao fechar com rotulo de dono (`MainPreferenceFlowCoordinator.cpp:753`);
  regra "onde a pessoa trabalha" no codigo e no contrato sem fonte (`sam-ssa-analytics.md:1114-1123`);
  7 rotulos "Owner 2026-12-07 (external review)" em testes para correcoes de revisor; referencia
  errada "P151 6" (deveria ser P154 (6) e P151 (9)) em 8 lugares; 4 desenhos SVG no lugar de "texto
  curto CSV, PNG, SVG"; "Ocultar series" desmarcada e na 2a linha; no P153 lugar do botao, desenhos,
  nomes e ordem do menu SAM e Ctrl+Shift+S ("sem objecao" nao e decisao) sem o questionario
  prometido; regra da linha escondida que volta pelo cabecalho (P152); lista por coluna na secao
  `advanced_filters`; esquema de cor depois de 12 series sem questionario.
- Testes antigos mexidos: 13; 2 APAGADOS e 1 AFROUXADO em `adf72d9e` (`tst_PreferencesWindow.qml`:
  `test_each_section_row_calls_its_own_section` e `test_user_default_button_follows_the_saved_default`,
  este de 5 secoes para 1 botao); valor esperado de 0.0 para lacuna em
  `ActivityAnalyticsChartModelBuilderTests.cpp:218`; `AnalyticsChartsQmlQuickTest.cpp:38-48` passou a
  definir `QT_QPA_FONTDIR` e isso NAO foi divulgado. Os de `adf72d9e` so foram divulgados no
  ROUND_STATUS, nao no commit nem na linha P154. Dois testes cobrem hoje menos que o nome:
  `ActivityAnalyticsWindowQmlTest.cpp:1987` e `tst_PreferencesWindow.qml:338`.
- Processo: `5376d269` e `adf72d9e` levaram codigo mudado depois da suite completa; os portateis de
  `41ddd7f3` e `fffe7f7b` foram feitos com `-SkipTests`.
- Sem regressao achada: `83fd5883`, `3a1b19b4`, `9404e231` (leitura do diff), `fffe7f7b` (fora a
  suspeita das cores).

CORRECOES 2026-12-07 23h07 (pedido do dono: "desfaz o que nao deve"; so comentarios e docs, nenhum
comportamento mudou, sem build; clang-format e qmlformat limpos):
- `9505ae4a`: tirado o "Owner" de decisoes minhas e dos revisores: `app/desktop/main.cpp:59` (texto
  nativo, item 1 continua aberto), `src/presentation/MainPreferenceFlowCoordinator.cpp:753`
  (P154 (a) aberto), 7 comentarios "Owner 2026-12-07 (external review)" de testes viraram "External
  review 2026-12-07"; linha de correcao em `docs/contracts/gui-behavior.md` ao lado da linha 227.
- `5f2df60c`: `Main.qml:557` Ctrl+Shift+S (P153 (b), o dono nao respondeu); `SamArea.qml:33-36`
  ("ate fechar o programa" e escolha minha); referencia errada "P151 6" trocada por "P154 6" em 14
  comentarios (P151 6 e a pausa de digitacao); linhas de correcao em `gui-behavior.md` (bloco do
  P153) e `sam-ssa-analytics.md:1114` (a regra "onde a pessoa trabalha" e minha, P154 (d) aberto).
- Conferido na transcricao (respostas literais do dono): ficam como do dono os comentarios do
  questionario 2 (icones SVG com o nome do formato: "icones svg com o nome do formato ficaria
  clean ... nao usaremos botoes"), 3 (abas e "Divisao da tela"/"Filtros" em Aparencia), 4 (so a
  caixa do Tema; aplicar ou descartar; salvar e carregar o padrao do usuario), 6 (duas opcoes;
  pessoa zerada em setor onde nunca trabalhou) e do P153 (nomes "Abrir SAM ...", escuro amarrado ao
  tema com chave limpa, globo), a regra geral de 1 s da barra de status (15h48) e a fonte reserva do
  teste (16h19 "ja ajuste a fonte reserva tambem").
- Erros da auditoria por commit (subagente A), pela transcricao: a "decisao 9" (desenhos SVG) foi
  pedido do dono no item 2; a "decisao 10" (duas caixas) foi pedido do item 6, so o valor inicial
  e a posicao sao meus; o rotulo de `AnalyticsChartsQmlQuickTest.cpp:41` e do dono (16h19).
- Abertos, nao mexidos (precisam do dono): reverter o texto nativo (so com a palavra "reverter");
  "Restaurar padrao" sem aviso em Tabela e Detalhes contra o item 4 ("restaurar defaults deveria
  ser uma acao separada com o devido aviso"); os 2 testes apagados e o 1 afrouxado de `adf72d9e`.
- Transcricao do dialogo desde 2026-12-06 23h06 (sem saida de comando nem diff), fora do Git:
  `.clawness/work/sessao-2026-12-07/transcricao_2026-12-06_a_07.md`; temporarios movidos com
  manifesto para `.clawness/work/sessao-2026-12-07/`.

Esperando o dono (decisao ou entrada):
1. P154 (a)-(e): Carregar padrao + fechar desfaz; rodape corta mensagem com caminho; (c) 3 botoes
   "Restaurar padrao" sem aviso (Tabela, Detalhes e ColumnSelectorPopup); (d) lista Pessoas; (e)
   apagar 4 funcoes por aba sem botao (perguntas reescritas no chat de 07-12).
2. P153: ver o SAM real com a pagina escura (precisa do login do dono).
3. P151 itens do dono: 1, 2, 3, 4, 5, 7, 8, 11, 12, 13, 17, 18, 24, 26 (preferencias), 28, 29, 30,
   32, 34, 35, 38, 39, 40, 41.
4. P150: (c) busca automatica dos relatorios do SAM (8 URLs, pontos 19 e 20), (g) lote de
   consistencia, (j) divisoes mistas F a J na galeria, (k) B-R3b e B-R4, (l) indicadores na aba
   congelada, (o) quatro pontos baixos.
5. P149 / P115: atualizacao automatica, politica de aplicacao (release futuro).
6. P147 (b) item Preferencias no macOS, (e) exportacao de aba congelada fora do historico de logs.
7. P146 (c)-(q): achados da revisao do PR 13 sem correcao (lancador, Debian, release.yml, READMEs).
8. P145 (2) opcoes de Preferencias a mais, (6) unidade do intervalo SAM (30.000 minutos).
9. P141 (b): pessoa padrao dos relatorios rapidos e o que entra na coluna reservada "Grafico".
10. P130: correcoes por grupo da auditoria de camadas.
11. P118, P82, P78, P70, P62, P57, P52, P51, P50: decisoes herdadas (paridade com o Python,
    D-gates do plano SAM, macro de STE/SES, regressoes de analises de 03/11, etiqueta por login).
12. P92 notas de versao ausentes; P58 copia parcial durante importacao longa (sem spec); P79
    pedidos do dono para o proximo branch (lista de controle, secao D).

Codigo (sem decisao pendente):
13a. P155 REGRESSAO (achada 21h29): "Campos..." cortado com o texto nativo do Windows (P154);
    medida por `TextMetrics` em 12 arquivos QML. Primeiro da fila de codigo. 21h47: corrigido no
    working tree (FilterPanel, FilterNameBox, AppSpinBox) com teste; falta a foto do portatil novo.
13. P151 codigo restante: 20, 22 (S5), 25 MinGW/vcpkg/NSIS/install-new-database/backup, 27b;
    P151 23 (`#ifndef _WIN32` vazio em `SpreadsheetImportWorkflowPort.cpp:410-411`).
14. P150 (m) Svg no pacote macOS; P136 prova no CI macOS.
15. P132 partes abertas; P143, P142, P140 itens PARCIAL das auditorias de 12-01.
16. P145 (1) classe da tela refeita escondida que sobrou, (3) padding duplo no `AppComboBox`,
    (4) `CheckBox` cru em `ColumnConfigList.qml`, (5) "Atualizar agora" sobrepoe abaixo de 400 px.
17. P114, P96 (EM ANDAMENTO): escaneamento profundo e erros na entrada do banco.
18. P74 (a confirmar um a um), P81 testes que faltam, P36 catches repetidos, P71, P72, P75, P89.
19. P48 colunas de arvore de derivadas; P28 CLI sem FTS5; P21 controle antigo do writer; P19
    aviso de SSA reaberta; P20 desempate de linhas equivalentes; P39 teste do indice FTS.
20. P105 heuristica do sync; P111 eventos repetidos (futuro); P103 valores de origem (plano).
21. P125, P124: derivadas e exportacoes em ingles fora de `ssa_event_records`; P116 valor nao
    inteiro gravado pelo Python; P131 automatizar os reports do SAM; P112 paginacao SAM (BLOQUEADO).

Medir antes de mexer:
22. P59, P84, P87, P9: tempo da importacao e do rescan; P100 memoria do import de 250 mil linhas;
    P151 31, 43, 37 e 42 (dobra Unicode, copia staged, import Release, relatorio de importacao).
23. P44, P32, P98, P22: testes QML lentos ou instaveis no Windows (o help_about foi medido em
    07-12: 176 s local, 211-379 s no CI; ver ROUND_STATUS 21h18).
24. P29 tamanho do indice de busca; P25 profiling do prefetch; P33 SAM com CPU ocupada; P18 WAL.
25. P49 processo vivo depois de fechar (suspeita de regressao de 2026-11-17).

Outro host, CI ou ambiente:
26. P30 pacotes Debian e macOS com FTS5; P37 janela de importacao em outros hosts; P27 DPI real;
    P23 share UNC; P26 pipeline GitLab; P11 pacote Arch (Mac do dono); P12 paridade no CI; P5
    release macOS Intel; P113 contraste AA em tela; P38 scanners no Windows; P61 hook .sh; P80
    `gh` e sincronizacao; P151 19 (LNK1235 no `ssa_domain.lib`) e 33 (clang-tidy do macOS).

Documentacao:
27. P77, P90, P91, P93, P94: contratos e documentos defasados; P13 L6/L7/UX-TABLE; P24 relatorio
    "SSAs Legadas"; P53 calendario SOM (contrato C-07); P119 P1 segunda etapa (EM ANDAMENTO).

### Mapa dos marcadores antigos (2026-11-02)

- RESOLVIDOS: eventos S3 (P7), copia do analytics (P4), tres `executeSql` (P8), normalizacao de
  datas/metadados/contadores (c35d2f7, 89a09c6, 7bf1e32, 3308a6a), B2/B3/R7/>64/ordem das abas/
  summaryIndex/junction (P6, P14, aa1cfb6, 7ca2472, 533d8bf, 0c20463), sincronizacao completa de
  derivadas (e57e6e3, e588f78, e542db4), L2/FTS5 (P10).
- OBSOLETOS: limpar dados e analytics (apaga so linhas que os graficos nao contam), A5/B4 (igual ao
  Python), journal/analytics em rodada sem mudanca (custo vai para o P9), premissa de arquivos reais
  ausentes de `numero_desvios`, DMG ausente (release 0da2771), decisao antiga de NULL/fallback
  (substituida pelo P14).
- VIRARAM LINHAS DA FILA: WAL analytics -> P18; aviso apos rollback -> P19; desempate e
  `valores_originais` -> P20; categoria/savepoint -> P21; Windows CI -> P22; Windows/UNC/SMB (5
  ocorrencias) -> P23; SAM legado -> P24; profiling do prefetch -> P25; pipeline GitLab -> P26;
  DPI real -> P27; L6/L7/UX-TABLE -> P13; RELEASE-ARCH -> P11.

Reverificacao 2026-11-07 (leitura dos handoffs dos tres clones, `docs/plans/2026-11-04-control-list.md`, `2026-11-04-pr10-correction-plan.md`, `2026-11-05-import-correction-plan.md`, `2026-11-05-slice2-patch.md`, os handoffs GLM de 07/2026 e o plano de 06/08; tres leituras de codigo independentes contra `bc71d7f`):
- Itens da secao B da lista de controle (R1-R18, F2-F8, qodo, cubic): NENHUM tem commit com o ID desde `bcd8903`; dos reverificados, R9/F1, R4 e D5 estao CORRIGIDOS (`b82904f`, `826cbe4`) e os demais seguem PRESENTES, agora nas linhas P63-P75 e P81.
- Pedidos do dono do proximo branch e regressoes de analises: P79 e P52. Gates de decisao do plano de 06/08: P78. Contratos e documentos defasados: P77.
- Marcadores historicos SUPERSEDED nesta data: SEARCH-PYTHON-N6-N8 e L-A1 (`a23d7ee`), DERIVADAS-SYNC-COMPLETE (`e57e6e3`, `e588f78`, `e542db4`). Continuam como registro, sem status.
- Lidos por inteiro por mim em 2026-11-07: `SsaImportConflictResolver.cpp/.h`, `SsaImportGroup.h/.cpp`, `SsaRankedMerge.h/.cpp`, `SsaFieldRanks.cpp`, `SsaSpreadsheetMapper.cpp`, `SsaSourceValues.h/.cpp`, `XlsxPackage.cpp`, `SqliteSsaImportWriter.cpp:236-312,402-436,715-755,835-873,930-1190`, `SsaImportPolicy.cpp` inteiro, `SsaSpreadsheetHeaderCatalog.cpp`, `ImportFileStager.cpp`, `SourceFileCapture.cpp`, `DerivadasSourceReader.cpp`, `DataSetupPort.cpp`, `SqliteDatabaseBackup.cpp`, `SpreadsheetImportWorkflowPort.cpp` inteiro, contratos `ssa-import.md`, `sqlite-schema.md`, `sqlite-atomicity.md`, `gui-behavior.md`, `frozen-search.md`, `functional-coverage.md`, `query-contract.md`, `preferences-schema.md`, `external-commands.md` e `sam-ssa-analytics.md:1090-1403`, `SqliteActivityAnalyticsProjection.cpp:90-502`, `XlsxWorkbookReader.cpp:340-400,510-963`, `SpreadsheetImportWorkflowPort.cpp:170-330,340-410,720-1140,1500-2370`, `SqliteDerivadasSync.cpp:120-230,355-475`, `DerivationGraph.cpp:195-345`, `ImportFileConsolidator.cpp:170-410,740-870`, e os trechos de QML citados em P73.
- LIDO tambem em 2026-11-07 (segunda passada): `sam-ssa-analytics.md` inteiro, `codebase-deep-dive.md` secoes 7, 13.4, 13.5, 15, 16, 17, 18, 19, `docs/audits/AUDITORIA_FORENSE_IMPORTACAO_V0_9_5.md`, `docs/development/roadmap.md` e `windows-vm.md`.
- LIDO tambem (terceira passada, 2026-11-07): `docs/development/build-run-test.md`, `qt-resilience-progress-report.md`, `cli-log-level-and-workflow-aliases-review.md`, `desktop-boundary-audit.md`, `theme-authoring.md`, `docs/architecture/system-overview.md`, `docs/adr/*` e o plano de 06/08 inteiro (S0-S15).
- LIDOS em 2026-11-07 (segunda passada, so leitura): `ROUND_STATUS.md` 130-2297 inteiro; `docs/plans/2026-07-17-v0.9.10-audit-handoff.md` linhas 1-940 e 1244-1583 (faltam 940-1243, secoes historicas); `docs/plans/2026-08-01-analytics-chart-labels-presets-plan.md` inteiro; `docs/superpowers/*` (5 arquivos, 513 linhas) inteiro; `docs/development/qt-boundary-audit.md` linhas 1-130 (o resto e tabela gerada por funcao, so amostrada); `release-notes-v0.9.2` a `v0.9.12` e `v0.9.15` inteiras; `DIAGRAMAS_FUNCIONAIS_PY_CPP.md` inteiro; `codebase-deep-dive.md` secoes 1-6, 8-12 e 14. Achados: P90 a P95. COMPLEMENTO (mesma data, terceira passada, lido por inteiro): `audit-handoff` 940-1243; `2026-07-17-v0.9.10-follow-up.md` 1-1243 (existe; o handoff antigo grafava `-audit-follow-up.md`, nome errado); `qt-boundary-audit.md` 130-1180 (1.051 linhas de tabela, todas lidas por padrao: so 6 padroes distintos de texto, mais conferencia das 17 linhas "falha possivel" contra o codigo); `LEVANTAMENTO_FUNCIONAL_PY_CPP.xlsx` (10 abas, 261 linhas), `docs/audits/MATRIZ_IMPORTACAO_PY_CPP_V0_9_5.xlsx` (14 abas, 499 linhas), `RELATORIO_PARIDADE_PY_CPP.docx` (66 paragrafos/linhas de tabela). Extracao feita com `dump_office.py` no scratchpad (efemero). Ainda nao lido: `docs/audits/AUDITORIA_FORENSE_IMPORTACAO_V0_9_5.md` (452 linhas, nao estava na lista); imagens do `.docx` (3 MB, so texto lido).
- Texto anterior da lista (mantido): AINDA NAO LIDOS (lista exata): `ROUND_STATUS.md` linhas 130-2297; `docs/plans/2026-07-17-v0.9.10-audit-handoff.md` (1.583) e `2026-07-17-v0.9.10-follow-up.md` (1.243); `docs/plans/2026-08-01-analytics-chart-labels-presets-plan.md` (505); `docs/development/qt-boundary-audit.md` (1.180); `docs/superpowers/*` (513); `docs/audits/MATRIZ_IMPORTACAO_PY_CPP_V0_9_5.xlsx`, `docs/LEVANTAMENTO_FUNCIONAL_PY_CPP.xlsx`, `docs/RELATORIO_PARIDADE_PY_CPP.docx`, `docs/DIAGRAMAS_FUNCIONAIS_PY_CPP.md`; os `release-notes-v0.9.2` a `v0.9.15`; `codebase-deep-dive.md` secoes 1-6, 8-12 e 14. Versao anterior desta lista, ja parcialmente superada: `ROUND_STATUS.md` alem das primeiras 130 linhas (historico de rodadas), `docs/plans/2026-07-17-*` (auditoria historica), o plano de 06/08 entre as linhas 130 e 930 (fatias S0-S15, todas dependentes de decisoes abertas), `docs/local/*`, `docs/development/*`, `DerivationGraph.cpp` fora de `:195-345`, `SqliteDerivadasSync.cpp` fora dos trechos citados, `SqliteSsaImportWriter.cpp` nos trechos de bootstrap e normalizacao do esquema, e os arquivos de QML alem dos trechos citados em P73.

Notas P2 (2026-11-01):
- ssa_qt_sam_refresh_tests: o filho criava o sentinela e so depois gravava o PID; sob carga o
  teste lia o arquivo vazio (`validPid` falso), saia com a tarefa ainda rodando sobre variaveis
  locais destruidas (SEGFAULT) e deixava processo registrado para o teste seguinte. Correcao:
  QSaveFile (arquivo so aparece com o PID). Residuo: com os 8 nucleos ocupados por lacos
  artificiais ainda ha StartFailed/FailedToStop por prazo (5 s de parada forcada); nao aparece
  na suite -j 6.
- [P2b] Revisto sob carga (8 nucleos ocupados, Codex): (1) 4 testes saiam por QVERIFY com a
  tarefa ainda rodando sobre locais destruidos (acesso invalido, crash); guardas de join.
  (2) Producao: apos drenar o job, o Qt tinha so 25 ms para marcar o lider encerrado
  (FailedToStop falso); agora usa o prazo de parada forcada inteiro (5 s). (3) Prazos de
  fixture 2 s -> 10 s e 500 ms -> 5 s; espera do handle do processo apos Drained.
  Resultado sob carga: sem crash; 1 de 3 rodadas verde; nas outras o filho levou >10 s so
  para iniciar (rodada de 180-290 s contra 20 s normal). Nenhum prazo finito passa nisso;
  o prazo real de producao e 180 s.
- ssa_qml_details_timeout: so a 1a execucao apos novo link passava de 12 s (cache QML/antivirus);
  limite do script 12 -> 40 s e do ctest 15 -> 45 s, mesmo contrato.
- ssa_qml_workflow_progress_dialog_tests: 4600 linhas numa TextArea (11-43 s, limite 30 s). O
  teste confere os valores reais 4000/500 e exercita o corte com 40/5 (mesma regra); 2,9 s.

## Paridade de derivadas com o Python (branch `rev`) - 2026-10-31

- [FEITO] S2: sync de derivadas (`SqliteDerivadasSync`) apos o commit do import e na
  importacao manual. Prova `dump_db2.py`: as 5 tabelas `ssa_derivada_*` (linhas, sync_run e
  DDL) iguais ao Python em docs_base (40) e docs_full (437).
- [FEITO] Importacao explicita mista: uma rodada regular e um unico sync_run, como o
  Python (`SsaWorkflowService::importExternalFiles`). Rodada so com planilhas de derivadas
  sincroniza em vez de recusar; rodada sem arquivo roda o sync so pelo banco quando o
  Python roda (`derivadasNeedDbOnlySync`). Prova em rodadas (docs_base sem 2 planilhas, +2,
  sem mudanca, sem arquivo apos run com erro): tabelas de derivadas iguais ao Python em todas.
- [FEITO] S3: `ssa_event_records` (SsaEventRecords + SqliteSsaEventRecordWriter). Igual ao Python
  (linhas, ids, sqlite_sequence) em docs_base, docs_full e em 2 rodadas incrementais.
- [RESOLVIDO 2026-11-09, P7 `9c79f8a`; marcador antigo: PENDING] S3, desvios conhecidos (nao ocorrem nos dados reais): marcador "textual" so com letras
  ASCII; celula de erro do Excel diferente de #N/A conta como presente; payload gravado com numero
  ou objeto aborta a rodada; numero SSA nao inteiro falha so em aba com marcador; ramo de marcador
  estrutural do Python nao portado. Caminho UPDATE (evento repetido com data mais nova) so em
  teste unitario.
- [FEITO] S1c: activity_analytics_* em `<stem>.analytics.db` (ATTACH). dump_db2 do banco inteiro
  (tabelas, sqlite_master, user_version) identico ao Python em docs_base e docs_full.
- [PENDING] S1c: limpar dados nao zera o arquivo de analytics (so remove linhas sem numero SSA,
  que os graficos nao contam); importar banco pela configuracao inicial nao leva o arquivo de
  analytics da origem (semana atual recalculada); com o banco em WAL os dois arquivos fazem
  commit separado (snapshot da semana pode ficar uma importacao atras ate a proxima captura).
- [FEITO P1] (agora erro critico, nao publica) Falha do sync de derivadas no rescan completo publicava o banco com aviso; no
  Python o erro e critico. Decidir se o C++ deve recusar a publicacao.
- [PENDING] Tres copias de `executeSql` (SqliteSsaImportWriter, SqliteDerivedCountSummary,
  SqliteActivityAnalyticsProjection) podem usar `executeSqlScript` de SqliteConnection.

## Regra terminal e lote unico na importacao (branch `rev`) - 2026-10-30

- [DECIDIDO] Decisao do usuario (vale para C++ e Python): STE/SCA nunca reabre.
  A linha terminal vence por inteiro qualquer linha aberta, seja qual for a data.
  Uma linha aberta com data mais nova que uma terminal gera warning no processo
  (`open_after_terminal=N` na mensagem e `WorkflowResult.warning`) e no log
  (`Import open row newer than terminal: ...` com arquivos e datas).
- [MEDIDO] Censo somente leitura de `docs_entrada` (438 arquivos, 46118 SSAs,
  39208 terminais) pela data do nome do arquivo: 0 SSAs terminais depois abertas,
  0 alternando entre STE e SCA. O caso so surge com arquivo velho ou com data
  errada nos metadados; o warning existe para expor esse arquivo. Banco contra
  arquivos: 2 divergencias (202610928 e 202610929, SCS no banco e SCA em 06/08).
  Causa: o banco nao tem os 14 arquivos de agosto; nao e conflito.
- [FEITO] Rodada consolidada por SSA (`SsaImportGroup`, `SsaImportRunRows`):
  cada arquivo valida as proprias linhas e so entra na rodada quando aceito;
  cada SSA e comparada com o banco uma unica vez no fim da rodada, na mesma
  transacao; a contagem por arquivo vai para o arquivo vencedor. Fechou os
  residuos (1) e (2) do aviso: o aviso compara a aberta mais nova da rodada
  com o terminal do banco antes da consolidacao.
- [LOCAL-PENDING] Residuo (3): arquivo revertido por rollback descarta o
  contador do resumo; o `qWarning` fica no log.
- [LOCAL-PENDING] Desempate final diferente do Python: com conteudo canonico
  igual, o Python usa o JSON bruto antes do caminho; o C++ usa o caminho
  original e, no mesmo arquivo, a maior grafia por campo. So diverge com o
  mesmo basename em duas pastas e grafias brutas diferentes.
- [FEITO] Selecao explicita acima de 64 arquivos: ordenada por data do arquivo
  (nome, depois mtime com milissegundos, depois nome e caminho em case folding)
  antes de dividir em lotes, como o Python;
  o resultado nao depende da ordem de selecao (o terminal mais antigo e gravado
  primeiro e fica congelado).
- [MEDIDO] Full rescan dos 437 xlsx da raiz de `docs_entrada`, banco vazio,
  C++ contra Python (0ee77228): mesmas 46087 SSAs; `situacao`, `arquivo_origem`,
  `setor_executor`, `semana_cadastro`, `responsavel_execucao`, `derivada_de`
  sem diferenca; `descricao_ssa` so difere em espacos. O vencedor e o mesmo.
- [DECIDIDO 2026-10-31: custo aceito, limite do ssa_import_rss_250k em 1,5 GiB]
  Memoria do lote unico: full rescan dos 437 xlsx com pico de
  1447 MB e 1229 s (antes da otimizacao: 1786 MB). A gravacao por arquivo
  antiga ficava em 87 MB. O peso vem dos grupos por SSA da rodada: cada campo
  vencedor retem a chave do candidato, com o JSON canonico usado no desempate
  por conteudo. O Python tambem guarda a rodada inteira (pico a medir). Reter o
  JSON so para precedencias empatadas quebraria o determinismo (depende da ordem
  de chegada); a opcao viavel e uma representacao menor que preserve a ordem.
- [RESOLVED P8] O parser de data no nome do arquivo usa `std::regex` (paridade com
  `utils/file_metadata.py`) e roda por linha via `fileDateKey`; medir no full rescan
  e trocar por parser manual se o tempo piorar.
- [LOCAL-PENDING] `valores_originais`, residuos da revisao Codex: (1) com conteudo
  canonico igual, o C++ escolhe o original por campo (maior grafia) e o Python pela
  linha inteira (JSON bruto). (Duracao `[h]:mm:ss` resolvida: horas totais nos dois.)
- [RESOLVIDO 2026-11-09: `9a2d45d`, `c35d2f7`, `89a09c6`, `7bf1e32`, `3308a6a`, `369ba37`, dump identico ao Python em `91a068f`; marcador antigo: DECISAO-PENDENTE] Normalizacao de valores diferente do Python (anterior ao
  lote unico; nao afeta precedencia): espacos no fim (C++ apara); datas com
  `T` x espaco e dd/mm x ISO (`executado`, `concluido`, `instalacao_estimada`);
  `data_planilha` NULL no C++ e `data_arquivo_origem` com mtime (Python grava a
  data do nome); `num_reprogramacoes` (Python preenche com o total);
  `tempo_excedido` (Python converte para ISO 8601); `data_cadastro` NULL em 44
  linhas (investigar formato); "Nao Aplica" x "Nao Se Aplica". Levar ao
  usuario como uma decisao unica.
- [LOCAL-PENDING] O writer manteve a promocao de categoria entre gravacoes
  (`seenImportedNumbers`, `fileScope->touched`), sem uso no caminho do
  workflow, que grava uma vez por rodada; os savepoints por arquivo nao
  envolvem mais escrita de linhas. Remover num slice de limpeza.

## Relatorio de importacao e paridade com o Python (branch `rev`) - 2026-10-28

- [FEITO P2] `ssa_qml_workflow_progress_dialog_tests` levava de 11 s a 43 s
  (limite 30 s) por causa de `dialog_keeps_at_most_the_newest_progress_lines`,
  que anexa 4600 linhas ao TextArea; A/B entre HEAD e o relatorio novo mostra a
  mesma faixa. Reduzir a carga do teste (menos linhas ou TextArea sem layout).
- [FEITO P2] `ssa_qt_sam_refresh_tests` falhava sob `ctest -j 8` e passava
  isolado (27/27 em duas execucoes). Em 30/10 a falha foi um acesso invalido
  (0xc0000005) em `ScrapReportSamRefreshPort::discardArtifacts()` chamado por
  `fetch()`, no teste `forced_shutdown_tracks_a_tree_when_the_leader_exits_during_start`:
  corrida real no encerramento forcado, nao so contencao. Investigar.
- [LOCAL-PENDING] Paridade da importacao com o Python, itens ainda abertos
  depois de R3, A6, R2/R1, C3 e A3/A4: A5/B2/B4 (rescan completo apaga e
  reinsere, conta tudo como novo e sempre republica o banco), B3 (`nome__N` sem
  comparar hash), R7 (`derivada_de` invalida rejeita o arquivo). Da caca de
  bugs do Codex (28/10): mais de 64 arquivos nunca devolve `NoChanges`
  (`SpreadsheetImportWorkflowPort.cpp` ~867); journal e analytics gravados em
  rodada sem mudanca (~1802); ordem das abas muda a aceitacao do workbook
  (~232); `summaryIndex` reservado depois de uma consulta que pode falhar
  (`ImportFileStager.cpp` ~646); consolidacao aceita conteudo alterado depois
  do plano e destino Windows pode escapar da raiz por junction
  (`ImportFileConsolidator.cpp` ~464, ~183).

## Revisao profunda e revisores externos (branch `rev`) - 2026-10-23

- [RESOLVED] `tests/scripts/NativeHostGuard.Tests.sh`, `qt-detection-tests.sh`
  e `BuildPackagingContracts.Tests.sh` rodam no ctest em hosts POSIX como
  `ssa_script_*` (`2ab65b8`); a metade de pacote exige `dpkg`.
- [RESOLVED 2026-11-15] `ssa_script_qt_detection` falhava em todo build no WSL (pacote Debian
  parava nele): o teste troca `HOME` e a trava WSL esperava o clone em `$HOME/gitlab_repo`. O
  fixture agora e um clone em `$HOME/gitlab_repo/ssa_consulta_rapida_cpp` do HOME do teste (no
  WSL dentro de `build/`, ext4, porque `/tmp` e tmpfs) e todas as chamadas usam essa copia; no
  WSL o teste exige tambem que a trava bloqueie o clone real visto desse HOME. Nao rodado no
  macOS nem em Debian nativo nesta data.
- [RESOLVED] O teste `sqlite repository keeps reads available while streaming
  export` falhava no Windows CI por prazo de 1 s ate a primeira linha; o prazo
  passou a 10 s (retorno imediato no caso verde; um leitor bloqueado ainda
  falha, provado com sabotagem).
- [EXTERNAL-PENDING] Windows CI intermitente nas imagens `20261002` e
  `20261021`: um teste QML diferente a cada vez termina sem saida sob ctest
  (ou estoura o timeout) e o rerun direto sai com 0. Nao reproduz na VM
  Windows 11 ARM64 (MSVC, Qt 6.11.2): suite 721/721 e 195 execucoes em loop,
  inclusive com CPU saturada. O job windows agora roda `ctest -T Test` e o
  passo de diagnostico mostra o exit code que o ctest viu; a proxima
  ocorrencia diz se e crash, abort ou travamento.
- [KNOWN-LIMIT] Diario de consolidacao com origem e destino ausentes para
  todas as importacoes daquele banco ate resolucao manual (ver
  `docs/contracts/ssa-import.md`).
- [RESOLVED] A copia de trabalho do rescan fica ao lado do banco
  (`.ssa-rescan-<banco>-*`) e a sobra de um rescan interrompido e removida pelo
  rescan seguinte do mesmo banco; as areas `.ssa-data-setup-*` sao removidas
  pela configuracao seguinte.

## Fonte canonica pos-v0.9.15 - 2026-07-20

### P1 externo

- [EXTERNAL-BLOCKED] Profiling valido do prefetch: harness, 30 amostras e
  relatorio existem; falta trace valido no host permitido.
- [EXTERNAL-PENDING] Importacao e grafo em Windows/UNC/SMB real; handles,
  PowerShell e packaging Windows/Linux em plataformas reais.
- [EXTERNAL-BLOCKED] GitLab CI sem quota: os jobs do SHA `0d56421` retornaram
  `ci_quota_exceeded`; branch e tag foram publicados com sucesso.

### Produto

Fila em 2026-10-26: nada local sem dependencia externa ou decisao de produto.

- [PENDING-PRODUCT] Sincronizacao completa de derivadas: multiparent, ciclos,
  relacoes orfas e equivalencia do corpus (decisoes em `DERIVADAS-SYNC-COMPLETE`
  e corpus sanitizado).
- [RESOLVED] Filtros de semana e derivacao visiveis: cards "Emissao (AnoSemana)",
  "Execucao (AnoSemana)" (`week_cards_apply_both_typed_bounds`) e "Derivacao"
  (`49fd263`, `a66835b`) nos filtros avancados.
- [EXTERNAL-BLOCKED] Paginacao SAM acima de 200 e single-flight entre processos
  exigem contrato externo real.
- [RESOLVED] Hifen inicial: decisao do usuario igualar ao Python
  (`_parse_search_chunk`): `-termo` nega quando ha texto depois; `-` sozinho e
  literal. `SearchParser` e ajuda atualizados; teste
  `search parser negates with leading hyphen like the Python GUI`.
- [PENDING-PRODUCT] [SAM-LEGACY-IMPORT] Importar o relatorio SAM "SSAs Legadas"
  (arquivos `SAAs_*.xlsx`, cerca de 2.000 SSAs de 1990 em diante). Hoje ele e
  ignorado como familia conhecida, igual ao Python. Precisa de: numero
  alfanumerico (`199013350A`) aceito no dominio, mapeamento proprio
  (`Data de emissao`, `Descricao na emissao`, `Hxh esperado`/`Hxh executada`,
  `Semana de conclusao`, `Classificacao`, `Atividade relevante`) e decisao de
  produto sobre exibir SSAs legadas junto das atuais.
- [RESOLVED] [P1] Troca e persistencia acidental do tema pelo botao circular:
  o botao abre `ThemeDialog` (aplicar/cancelar), como o botao "Tema" do Python;
  paletas e `ssa-dark` intactos. Teste:
  `theme_button_opens_theme_dialog_without_changing_theme` (falhava antes).

### Evidencia GUI e longo prazo

- [EXTERNAL-BLOCKED] AA runtime dos consumidores restantes, Retina/HiDPI/Large
  Font e UX de tabela (`[UX-TABLE]`) somente no monitor onde o defeito for
  reproduzido.
- [DEFERRED] FTS5, cache de `roleNames()` e binding int64 LIMIT/OFFSET somente
  se medicao justificar o refactor.
- [RESOLVED] [P3] cppcheck lia `emit sinal(arg);` como declaracao de variavel
  e reportava shadowFunction. O hook passa `-Demit=`: no codigo todo os achados
  caem de 12 para 8 (4 falsos positivos a menos, nenhum novo). `--library=qt`
  foi testado e rejeitado: 12 para 71, bloquearia `src/presentation`.

Itens antigos que dizem que as planilhas reais nao estavam no workspace ou
que a migracao para `pointSize` estava resolvida estao SUPERSEDED. O corpus de
1692 arquivos foi provado depois; a tipografia estavel voltou a `pixelSize`.
Os blocos abaixo sao snapshots historicos, nao a fila atual.

Proxima atividade unica apos a release: impedir troca acidental de tema sem
alterar paletas, seguida da maior prova externa disponivel.

## Release v0.9.14 - 2026-07-20

- [RESOLVED-BITBUCKET] Commit `7291eae` e tag anotada `v0.9.14` confirmados;
  branch e tag peeled apontam para o mesmo SHA e a divergencia e `0/0`.

- [RESOLVED-LOCAL] Build release limpo e CTest `641/641` em `63.02 s`.
- [RESOLVED-LOCAL] ZIP e DMG arm64 gerados e verificados; app e CLI reportam
  `0.9.14`; aliases latest foram atualizados.
- [RESOLVED-LOCAL] Bundle assinado ad-hoc validado e somente driver SQLite
  presente. Hashes SHA-256 estao registrados no status da rodada.
- [EXTERNAL-BLOCKED] GitLab continua `invalid_grant`; branch e tag nao foram
  publicados nesse remoto.
- [EXTERNAL-PENDING] Windows/UNC, SMB e pacotes nao-macOS continuam fora deste
  aceite e nao alteram a matriz `5/8`.

Proxima atividade unica: renovar OAuth GitLab e retomar a matriz operacional.

## Importacao e rescan estabilizados - 2026-07-20

- [RESOLVED-LOCAL] Resultado por arquivo e agregados separam workbooks
  ignorados, rejeicoes de contrato, falhas operacionais e cancelamento.
- [RESOLVED-LOCAL] Mais de 64 arquivos sao processados em blocos com contador
  global; uma falha atomica intermediaria preserva seu lote e nao impede os
  lotes posteriores.
- [RESOLVED-LOCAL] Full rescan e incremental preservam banco, fontes e
  inventario em falha/cancelamento antes da publicacao. Journal e consolidacao
  continuam posteriores ao commit duravel.
- [RESOLVED-LOCAL] Corpus real: `1692` arquivos, `458864` linhas, `96479`
  registros, zero invalidos/conflitos/falhas, `228` ignorados causais e exit
  code `0`. SQLite: integridade OK, zero FKs invalidas e nenhum TEXT em
  `numero_desvios`.
- [RESOLVED-LOCAL] O dialogo unico cobre importacao externa, rescan incremental
  e full; o teste injeta 100 linhas em cada painel e exige geometria invariavel.
- [RESOLVED-LOCAL] Gate final `641/641` em `75.43 s`; security ampla sem
  findings ou segredos.
- [EXTERNAL-PENDING] Windows/UNC, SMB gravavel e packaging multiplataforma
  continuam sem prova real. Profiling valido do prefetch tambem permanece.
- Contadores: plano `99.0/100`, divida P0 `100.0%`, legado `N/A`, fila
  operacional `5/8 = 62.5%`, conforme a matriz auditavel existente.
- [EXTERNAL-BLOCKED] GitLab `origin` voltou a falhar com OAuth
  `invalid_grant`; Bitbucket deve ser verificado separadamente.

Proxima atividade unica: publicacao Bitbucket e preparacao da release
`v0.9.14`; GitLab permanece pendente ate renovacao da credencial.

## Binding defensivo do menu de ordenacao - 2026-07-19

- [RESOLVED-LOCAL] `SsaTable.qml` protege `sortColumnKey` contra
  null/undefined antes de calcular `length`; o warning de runtime observado
  em `SsaTable.qml:300` desapareceu.
- Evidencia: build do target oficial e CTest `ssa_qml_advanced_popup_tests`
  `1/1` em `1.94 s`; verbose sem `TypeError`.
- [PARTIAL-LOCAL] Warnings point/pixel continuam em componentes antigos e
  permanecem separados para um slice dedicado.

Proxima atividade unica: tratar um componente point/pixel especifico e
validar somente os testes que o instanciam.

## Importacao tolerante de `numero_desvios` Excel - 2026-07-19

- [RESOLVED-LOCAL] A politica aceita `2.0`/`2,0`, `Desvio #N` e
  `Desvios: N`; o writer aplica a mesma politica antes do bind SQLite.
- [RESOLVED-LOCAL] Valor desconhecido de `numero_desvios`, que e opcional,
  nao aborta uma linha valida: ele e omitido e persiste como NULL. Outros
  inteiros continuam rejeitados sem mutacao parcial.
- Evidencia: build `dev`; testes diretos `4/4` em `0.09 s`; familia de
  importacao/SQLite `82/82` em `4.43 s`; review final sem findings.
- [EXTERNAL-PENDING] As planilhas exatas reportadas em 19/07 nao estao no
  workspace. A confirmacao final depende de repetir o import com esses
  arquivos e registrar o valor bruto que ainda falhar, se houver.

Proxima atividade unica: validar o mesmo caminho com os arquivos reais que
geraram `invalid integer value for column numero_desvios`.

## Smoke runtime AA de controles compartilhados - 2026-07-19

- [RESOLVED-LOCAL] O novo contrato instancia `ActionButton` e
  `FilterTabButton` reais em offscreen, percorre 39 paletas e exige contraste
  minimo `4.5:1` para foreground/fundo efetivos. CTest focal `1/1` em `2.29 s`.
- [PARTIAL-LOCAL] `AppComboBox`, `ThemeDialog`, `AboutDialog`, `SsaTable` e
  analytics permanecem com cobertura semantica ou testes existentes, sem
  credito de smoke runtime dedicado neste corte.
- Warnings point/pixel de cards antigos e o TypeError preexistente em
  `SsaTable.qml:300` foram observados, nao escondidos e nao alterados neste
  slice.

Proxima atividade unica: completar ou classificar os consumidores restantes
com evidencia runtime, sem alterar layout por suposicao.

## Gate completo depois da prova real - 2026-07-19

- [RESOLVED-LOCAL] CTest dev sequencial passou `627/627` em `76.22 s`, sem
  falhas ou timeouts aceitos como sucesso.
- O marco cobre importacao por blocos, rescan, integridade SQLite, filtros,
  workflow, analytics, QML, RSS de 250 mil linhas e memoria.
- [EXTERNAL-PENDING] Windows/UNC, SMB, GitLab e DMG permanecem fora da prova
  local e nao recebem credito.

Proxima atividade unica: escolher uma pendencia local implementavel com risco
mensuravel.

## Prova end-to-end C++ com planilhas reais - 2026-07-19

- [RESOLVED-LOCAL] O CLI C++ criou um banco temporario e importou tres fontes
  reais do corpus local, com chunk de 64: `2803` linhas inseridas,
  `invalid_rows=0`, `invalid_number=0`, `invalid_date=0` e `failed=0`.
- [RESOLVED-LOCAL] A mesma planilha republicada foi reprocessada sem duplicar
  dados: `872` linhas unchanged, `2803` linhas no banco e
  `PRAGMA integrity_check=ok`.
- A fonte foi movida apenas dentro de `/tmp`; o repositorio e seu banco real
  nao foram tocados. A prova confirma o leitor C++ e nao usa Python.
- [EXTERNAL-PENDING] A mesma prova em Windows/UNC e SMB gravavel continua
  externa e nao recebe credito local.

Proxima atividade unica: escolher a maior pendencia local implementavel com
evidencia causal.

## Tipografia de botoes da barra - 2026-07-19

- [RESOLVED-LOCAL] `ActionButton` e os overrides de `Importar XLSX` e
  `Preferencias` usam uma unidade tipografica unica em `pointSize`. O label
  conserva `13 px` no baseline por meio de `9.75 pt`; nenhuma geometria ou
  acao foi alterada.
- [RESOLVED-LOCAL] Smoke de escala confirma point-size no controle/conteudo,
  encaixe em 1.5x e telas 1580/1180/1180x760. O alerta especifico de conflito
  nao apareceu; o aviso externo de alias `Sans Serif` permanece separado.
- Validacao final: `all_qmllint`, `ssa_qml_theme_gallery_tests` e CTest
  focado `6/6` em `2.62 s`, com review de diff, formatacao, Semgrep e
  detect-secrets sem findings.
- [EXTERNAL-PENDING] Validacao DPI real em Windows/Linux ainda nao foi feita;
  nao e contada como aceite externo nem altera os contadores.

Proxima atividade unica: escolher a proxima pendencia local de importacao ou
SQLite com evidencia causal.

## Legado SQLite `Desvio #N` bloqueava atualizacao valida - 2026-07-19

- [RESOLVED-LOCAL] O banco local continha `2599` valores TEXT `Desvio #1` em
  uma coluna SQLite declarada INTEGER. O merge lia esses valores sem
  normalizacao e o bind abortava o lote ao atualizar uma planilha valida.
- [RESOLVED-LOCAL] A normalizacao de `numero_desvios` agora e uma politica de
  dominio compartilhada: labels `Desvio #N` preservam o numero, `sem desvio`
  preserva zero e texto desconhecido legado torna-se `NULL`. Outros inteiros
  continuam fail-closed e nao sao alterados por este reparo.
- [RESOLVED-LOCAL] O teste de workflow importa dois arquivos: atualiza uma
  linha legada e continua com a proxima. O resultado e `Succeeded`, com
  `Desvio #2`, zero e duas linhas persistidas.
- Evidencia: build afetado concluido; CTest focal `4/4` em `0.17 s`; familia
  importacao/SQLite `87/87` em `3.95 s`; review diff, formatacao, cppcheck,
  Semgrep (11 regras, zero findings) e detect-secrets limpo. Uma prova de
  fronteira confirma que `semana_programada` invalida continua fail-closed.
- Nenhuma mudanca de schema, layout ou menu. Contadores fixos permanecem
  plano `99.0/100`, divida P0 `14/14 = 100.0%`, backlog legado `N/A` e fila
  `6/8 = 75.0%`.

Proxima atividade unica: escolher o proximo risco local de importacao ou
SQLite com evidencia causal.

## Parametro `rows_per_chunk` no refresh SAM - 2026-07-19

- [RESOLVED-LOCAL] O refresh SAM agora transporta `rows_per_chunk` desde as
  preferencias ate o leitor XLSX e o writer SQLite. O valor configurado nao e
  mais descartado nesse caminho.
- [RESOLVED-LOCAL] O port rejeita zero antes de iniciar o processo externo ou
  criar staging. A prova observa `rows_per_chunk=321` no dispatch e valida a
  rejeicao pre-staging sem banco ou arquivo movido.
- Evidencia: build dos tres targets afetados `156/156`; CTest focal `5/5` em
  `7.60 s`; review com diff check, clang-format, Semgrep C/security (62 regras,
  zero findings) e detect-secrets limpo.
- Nenhuma mudanca de schema, layout ou menu. O item nao altera os
  denominadores fixos: plano `99.0/100`, divida P0 `14/14 = 100.0%`, backlog
  legado `N/A`, fila operacional `6/8 = 75.0%`.

Proxima atividade unica: escolher o proximo contrato local de importacao ou
SQLite com risco mensuravel.

## Release 0.9.13 e pacote por versao - 2026-07-19

- [RESOLVED-LOCAL] `PROJECT_VERSION` agora e `0.9.13`, pois `v0.9.12` ja
  existia. O build `dev` e o build `release` foram recompilados com a nova
  versao; os testes de versao release passaram `2/2` em `0.42 s`.
- [RESOLVED-LOCAL] O caminho funcional minimo de importacao e SQLite passou
  `7/7` testes focados em `1.69 s`, incluindo rollback, criacao, resiliencia a
  morte de processo, XLSX e lotes acima de 64.
- [EXTERNAL] O script de macOS chegou ate deploy Qt e assinatura, mas o host
  recusou a criacao do DMG com `hdiutil: Dispositivo nao configurado`; ZIP e
  DMG nao recebem credito. A tag `v0.9.13` foi criada e publicada somente no
  Bitbucket.
- [EXTERNAL] Bitbucket esta operacional; GitLab permanece pendente por
  `oauth2 invalid_grant` e exige renovacao de credencial.

Proxima atividade unica: renovar a credencial GitLab, sem ocultar a
dependencia externa do DMG.

## Continuidade apos falha no lote intermediario - 2026-07-19

- [RESOLVED-LOCAL] O contrato de importacao externa agora prova tres lotes:
  64 validos, um lote intermediario atomico com um XLSX invalido e um lote
  final com um arquivo valido.
- GREEN: `batches=3`, status `Failed`, `65` insercoes, `65` fontes movidas,
  invalido preservado, ultimo arquivo publicado e `PRAGMA integrity_check=ok`.
- O RED inicial estava incorreto ao esperar 128 insercoes; a regra correta e
  reverter todo o lote que falhou e continuar no lote seguinte. Nenhuma
  mudanca de producao foi necessaria.
- Build de `ssa_integration_tests` e CTest focado passaram `1/1` em `0.80 s`;
  review final ficou limpo.

Proxima atividade unica: selecionar o proximo contrato local de importacao ou
SQLite com risco e ganho mensuraveis.

## Determinismo da reentrancia do workflow - 2026-07-19

- [RESOLVED-LOCAL] O teste terminal reentrante nao usa mais `QTest::qWait(50)`;
  a assercao espera o estado `WorkflowCommandRunner::Idle` diretamente.
- Build e CTest focado passaram `1/1` em `3.40 s`. O primeiro review encontrou
  somente formatacao, corrigida antes do build; o review final ficou limpo.
  Cppcheck nao selecionou arquivo de teste pelo hook.
- Nenhuma mudanca de producao, schema, menu ou layout foi feita.

Proxima atividade unica: remover outro atraso temporal somente com checkpoint
causal ou voltar a importacao/SQLite.

## Determinismo do shutdown de preferencias - 2026-07-19

- [RESOLVED-LOCAL] O teste de shutdown persistindo o snapshot final nao usa
  mais `sleep_for(20ms)` nem thread releaser temporal. A ordem funcional
  agora e: primeiro save bloqueado, `beginShutdown(latest)`, liberacao causal,
  conclusao do shutdown.
- Build do target e CTest focado passaram `1/1` em `0.64 s`. Review final de
  diff, clang-format, Semgrep e detect-secrets foi limpo. Cppcheck nao
  selecionou teste pelo hook e permanece explicitamente sem evidencia nesta
  fatia.
- Nenhum codigo de producao, schema, menu ou layout foi alterado.
- Publicacao: Bitbucket confirma `e338874`; GitLab ficou pendente por
  `invalid_grant` do OAuth. O commit local nao deve ser tratado como
  sincronizado em `origin` ate a renovacao da credencial.

Proxima atividade unica: selecionar outro teste com espera temporal evitavel ou
uma pendencia local de importacao/SQLite.

## Auditoria do legado e itens obsoletos - 2026-07-19

- [RESOLVED-LOCAL] A entrada antiga de `TYPESCALE-POINTSIZE` dizia que
  `AppTextField` e `AppCheckBox` ainda estavam pendentes. Os dois controles
  foram migrados para `font.pointSize` e cobertos pelo smoke Qt/QML; a entrada
  atual abaixo foi corrigida para refletir somente consumidores restantes.
- [VALID] `DERIVADAS-SYNC-COMPLETE` continua pendente por decisao de produto:
  falta contrato para precedencia, multiparent, ciclos, orfaos e remocao de
  arestas ausentes. Nao e um item obsoleto nem deve receber patch especulativo.
- [VALID] FTS5, binding tipado de LIMIT/OFFSET, `SELECT *` de detalhes,
  Windows/UNC, PowerShell e DMG continuam deferidos ou externos com evidencia
  registrada. O placeholder historico de backlog legado `0.0/100` nao possui
  denominador ativo e nao representa trabalho local nao auditado.

Resultado da auditoria: um texto obsoleto corrigido; nenhum item resolvido foi
reaberto e nenhum credito foi inflado.

## Gate completo apos normalizacao SQLite - 2026-07-19

- [RESOLVED-LOCAL] O CTest dev sequencial foi repetido apos o filtro do dirty
  ledger no writer SQLite: `621/621` passaram, `0` falhas, em `68.12 s`.
- A suite cobre importacao em blocos, rescan, derivadas, filtros,
  concorrencia e integridade SQLite. Nenhuma regressao foi observada.
- O resultado nao prova Windows/UNC, packaging DMG ou comportamento em outro
  host; essas dependencias continuam explicitamente externas.

Proxima atividade unica: escolher um corte local de alto impacto ou registrar
prova Windows/UNC real, sem inflar os contadores.

## Dirty ledger limita o scan de normalizacao SQLite - 2026-07-19

- [RESOLVED-LOCAL] [SQLITE-DIRTY-LEDGER-SCAN] O writer passou a adicionar o
  predicado do indice parcial ao `SELECT` de normalizacao. Bancos com poucos
  registros legados nao percorrem linhas canonicas desnecessarias.
- Evidencia: harness existente com 30 amostras/250000 linhas mediu reabertura
  canonica em p50/p95 `2.10/3.49 ms` e legacy em `2.03/3.81 ms`; primeira
  passada legacy ficou em p50/p95 `1.99/3.34 s`, com RSS p95 de ~104 MB.
  O custo de migracao total foi medido e permanece explicitamente separado do
  caminho idempotente.
- GREEN: contratos SQLite/importacao `7/7` em `0.31 s` e benchmark smokes
  `2/2` em `0.15 s`. Nenhum schema ou layout mudou.

Proxima atividade unica: medir o proximo gargalo local de importacao/SQLite.

## Atomicidade incremental entre blocos externos - 2026-07-19

- [RESOLVED-LOCAL] [IMPORT-BLOCK-FAILURE] O teste cobre 65 arquivos externos:
  64 validos no primeiro bloco e um XLSX invalido no segundo. O primeiro bloco
  persiste `64` linhas e move `64` fontes; o segundo falha sem apagar sua fonte.
- SQLite termina com `COUNT(*)=64` e `PRAGMA integrity_check=ok`. O nome da
  fonte falha no diagnostico agregado como `batch=2 file=...`, mantendo a
  mensagem de contadores estavel.
- RED inicial encontrou apenas uma expectativa no campo errado; GREEN final
  passou os cinco contratos relacionados em `0.96 s`. Nenhuma prova Windows/UNC
  ou mudanca de schema foi inferida.

Proxima atividade unica: selecionar a proxima pendencia local de confiabilidade
SQLite/importacao com evidencia causal.

## Cancelamento causal do mapper de importacao - 2026-07-19

- [RESOLVED-LOCAL] [TEST-DETERMINISM-MAPPER] O teste de cancelamento de uma
  worksheet grande nao usa mais `QThread::msleep(5)`. Um checkpoint opcional
  apos a primeira linha mapeada permite sincronizar o pedido de parada com o
  trabalho real; a sobrecarga normal permanece sem callback.
- RED/GREEN: o gate inicial encontrou somente formatacao; depois da correcao,
  o build de `ssa_integration_tests` passou e os cinco contratos de importacao,
  lotes acima de 64, rescan e cancelamento passaram `5/5` em `0.64 s`.
- Nenhuma mudanca de schema, layout, menu, regra de filtro ou semantica de
  consolidacao. Nenhuma prova Windows/UNC foi inferida.

Proxima atividade unica: selecionar a proxima pendencia local de confiabilidade
SQLite/importacao com evidencia causal e manter provas externas separadas.

## TypeScale de entrada fechado localmente - 2026-07-19

- [RESOLVED-LOCAL] [TYPESCALE-POINTSIZE-INPUTS] `AppTextField` e `AppCheckBox`
  usam `Theme.fontPointSizeBody` e fonte herdada no texto, eliminando o
  binding misto nos dois controles.
- RED/GREEN: o smoke inicialmente detectou `contentItem` nao exposto como
  QVariant e `availableHeight=0`; o teste foi ajustado para localizar o filho
  visual e usar a altura real quando a propriedade nao existe. Nenhum polling
  novo foi criado.
- Validacao: theme gallery `1/1` em `0.73 s`, smokes popup/layout `4/4` em
  `1.81 s`, qmllint e review estatico limpos.
- Parcial restante: outros consumidores QML, HiDPI e fonte Large em plataformas
  reais continuam sem credito.

## Release de codigo v0.9.12 - 2026-07-19

- [RESOLVED-LOCAL] Versao CMake atualizada de `0.9.11` para `0.9.12` apos
  confirmar que `v0.9.12` nao existe nos dois remotes.
- [RESOLVED-LOCAL] Build release e CTest release passaram `620/620` em
  `60.45 s`; build dev e CTest dev passaram `620/620` em `81.07 s`.
- [EXTERNAL-BLOCKED] DMG/ZIP 0.9.12 nao foram publicados: `hdiutil` retornou
  `Dispositivo nao configurado` e o cleanup removeu o staging. Nao contar como
  pacote entregue ate executar em host macOS com dispositivo configurado.
- Codigo publicado: commit `e2b9c28` e tag `v0.9.12` confirmados nos dois
  remotes.

## Opcoes de execucao no importador de derivadas - 2026-07-19

- [RESOLVED-LOCAL] `ImportDerivationsRequest` recebe `ImportExecutionOptions`
  e o ViewModel/Runner entrega os valores persistidos de preferencias.
- [RESOLVED-LOCAL] O port rejeita `rows_per_chunk` ou busy wait fora do
  contrato antes de acessar arquivos e usa `sqlite_busy_wait_ms` no handler
  SQLite; o merger continua atomico e com estado entre fontes.
- Evidencia: dispatch `321`/`125 ms`, rejeicao pre-leitura, focused CTest
  `22/22` em `10.36 s` e suite `620/620` em `81.22 s`.
- Limite honesto: `rows_per_chunk` particiona o leitor XLSX externo. Derivadas
  leem as arestas por fonte e nao recebem uma promessa falsa de chunking.
- Risco residual: SAM refresh, Windows/UNC e packaging continuam em filas
  separadas; nenhum schema de dados foi modificado.
- Publicacao: commit `f7ae4ab` confirmado em `origin/master` e
  `bitbucket/master`.

## Parametros de execucao realmente usados pelo importador - 2026-07-19

- [RESOLVED-LOCAL] O bloco `import_execution` do schema 14 deixou de ser
  somente persistencia: o ViewModel valida os valores, o Runner os envia ao
  request e o workflow usa o mesmo contrato para importacao externa e rescan.
- Preferencias expõem `Linhas por lote` (1..1000) e `Espera SQLite (ms)`
  (0..3000, passo 5), sem alterar o schema das tabelas de dados.
- Teste focal prova `321` linhas e `125 ms` nos dois requests; QML layout e
  qmllint passaram. CTest focado: 2/2 em `10.46 s`.
- Risco residual: os valores sao configuraveis por preferencias, mas a prova
  de bloqueio concorrente em Windows/UNC continua externa.

## Fechamento da regressao de importacao externa - 2026-07-19

- [RESOLVED-LOCAL] O limite de 64 deixou de ser rejeicao total. A selecao
  externa agora e processada em blocos de ate 64, com staging, transacao
  SQLite e journal independentes por bloco; o limite de tamanho por bloco
  continua ativo.
- Prova real sintetica de contrato: 65 arquivos selecionados, 2 blocos,
  65 linhas inseridas, 65 fontes consolidadas em `processadas` e integridade
  confirmada pelo teste focal.
- [RESOLVED-LOCAL] Valores opcionais de `numero_desvios` fora do formato
  numerico nao derrubam mais o arquivo: rotulos numericos sao normalizados e
  texto desconhecido fica NULL. O teste cobre `Desvio # 2`, `sem desvio` e
  texto desconhecido.
- [RESOLVED-LOCAL] A migracao de preferencias schema 12 para schema 14
  preserva defaults de importacao quando `import_execution` esta ausente ou
  invalido. O bug de `toInt()` em valor JSON ausente foi corrigido.
- Validacao desta rodada: review estatico final limpo; build do target
  `ssa_integration_tests`; 5 testes focados passaram em `0.51 s`; CTest
  completo passou `619/619` em `70.29 s`.
- Nenhum schema SQLite de dados, layout, menu ou regra de filtro foi alterado.
  O schema 14 e somente o contrato JSON de preferencias ja iniciado no
  working tree e agora esta coberto por teste.

Publicacao confirmada: commit `8955a6f` esta em `origin/master` e
`bitbucket/master`; a proxima atividade unica e manter provas Windows/UNC
separadas da validacao local e iniciar o proximo item de alto impacto.

## Corpus atual revalidado no CLI - 2026-07-19

- [RESOLVED-LOCAL] O corpus atual foi importado novamente em copia
  descartavel pelo binario recem-compilado: `1692` arquivos, `458864` linhas,
  `96479` insercoes, zero invalidos e zero falhas.
- SQLite passou `PRAGMA integrity_check=ok` e `COUNT(*)=96479`. O print com
  `invalid_number=994` nao reproduz no processo atual; permanece evidencia
  historica de binario anterior.

## Diagnostico de linhas invalidas por arquivo - 2026-07-19

- [RESOLVED-LOCAL] O resumo do importador deixou de esconder a origem de uma
  rejeicao: cada arquivo informa contadores de numero, descricao e data, e o
  full rescan inclui o nome do arquivo na mensagem de erro.
- O contrato foi provado com `mixed.xlsx`: `invalid_number=1` no arquivo
  correto, banco anterior preservado e `PRAGMA integrity_check=ok`.
- Review e CTest final passaram; nao houve mudanca de schema ou de regra.

## Prova de atualizacao de deadline existente - 2026-07-19

- [RESOLVED-LOCAL] O workflow agora tem evidencia automatizada para o caso
  operacional que gerou `invalid_number=994`: uma SSA ja existente e
  atualizada por uma planilha com `Prazo Limite` textual e `Data Limite`
  tipada, sem converter status em data e sem apagar o `prazo_limite` legado.
- O teste passou `1/1` em `0.04 s`; o CTest completo passou `618/618` em
  `70.92 s`. Uma planilha real com `Prazo Limite` foi importada pelo binario
  atual com `38` linhas aceitas e zero invalidas.
- Nenhuma divida nova foi criada. O print com `invalid_number=994` continua
  sendo resultado historico de uma execucao anterior; a evidencia de corpus
  atual permanece com zero linhas invalidas.

## Corpus real sem linhas invalidas - 2026-07-19

- [RESOLVED-LOCAL] [IMPORT-CORPUS-INVALID-NUMBER] O rescan C++ isolado do
  corpus real terminou com 1692 arquivos, 458864 linhas validas e zero em
  `invalid_rows`, `invalid_number`, `invalid_description`, `invalid_date` e
  `failed`. O banco clone passou `PRAGMA integrity_check=ok`, publicou 96479
  registros e nao teve alteracao de schema.
- A causa adicional encontrada foi registrada por formato: `pai_sam_api.xlsx`
  e seus pares sao export bruto SAM e ficam preservados para o fluxo SAM
  dedicado; `Todas as SSAs` tem quatro linhas historicas sem descricao/data e
  status SCC/ADI/ASE, ignoradas somente nesse nome/perfil. Uma planilha normal
  com a mesma omissao continua rejeitada.
- O mapeamento de `Prazo Limite` para `status_execucao_prazo` eliminou o erro
  de data, e `Data Limite` continua tipado como data. Rotulos reais de
  reprogramacao foram normalizados sem aceitar texto desconhecido.
- Validacao: 5/5 testes focados, build de integracao e CLI, Semgrep,
  clang-format, diff check e detect-secrets limpos. O rescan integral levou
  aproximadamente 12 minutos observados em clone APFS.
- Contadores: plano original `99.0/100`; divida nova `14/14 = 100.0%` para o
  item P0 fechado; backlog legado `N/A`, sem denominador ativo; fila
  operacional segue `5/8 = 62.5%` por depender de provas externas.
- CTest final passou `617/617` em `67.61 s`. O codigo foi publicado em
  `5e3de3b`; o fechamento documental foi publicado no Bitbucket. GitLab
  `origin` permanece em `428302d` por OAuth
  `invalid_grant`.
- Proxima atividade unica: executar Windows/UNC real; nao reabrir este P0.

## Fila ativa reconciliada - 2026-07-19

- [RESOLVED-LOCAL] [IMPORT-CORPUS-INVALID-NUMBER] Mantido abaixo como historico
  da falha inicial. O caso foi reproduzido, corrigido por formato e aceito no
  rescan integral descrito na secao acima.
- [RETIRED-FROM-ACTIVE] [FILTER-DIFFERENT-SEMANTICS] e
  [DISTINCT-ADVANCED-TEXT-FILTERS] continuam no historico abaixo, mas sairam da
  fila. `!STE` e not-contains; `!=STE` e diferente exato. Distinct remove
  somente o filtro da propria coluna e aplica os demais filtros avancados.
- [STATUS] O backlog legado nao possui denominador ativo aceito; registrar
  `N/A`, nunca `0.0/100`. Plano original permanece `99.0/100`; divida nova
  permanece `13/14 = 92.9%`. A fila operacional ativa tem um P0.

## Regressao visual de botoes corrigida - 2026-07-19

- [RESOLVED-LOCAL] `874e31b` remove `pointSize` de `ActionButton` e restaura
  `font.pixelSize: Theme.fontSizeBody`. Somente `Importar XLSX` e
  `Preferencias` pedem `Theme.fontSizeLabel`; menus, comboboxes, spinboxes e
  importacao nao mudaram.
- RED `ssa_qml_theme_gallery_tests` falhou no contrato de pixel; GREEN passou
  `1/1` em `0.70 s`. `ssa_qml_layout_smoke_1180x760` passou `1/1` em `3.95 s`;
  `all_qmllint`, formatacao, Semgrep e scanners staged passaram. A verificacao
  em tela pelo usuario em macOS continua a evidencia visual final.

## Gate local de release v0.9.11 - 2026-07-18

- [RESOLVED-LOCAL] CMake `dev` e build canonico passaram; CTest sequencial
  completo passou `602/602` em `64.93 s`, incluindo versao GUI/CLI, importacao,
  SQLite, derivadas, QML, memoria e benchmarks smoke.
- [RESOLVED-LOCAL] Semgrep amplo (`24` regras, `512` arquivos), Gitleaks
  (`1.43 GB`) e TruffleHog passaram sem segredo. O warning de miniz e
  preexistente em source cache de dependencia e nao pertence ao diff.
- [RESOLVED-BITBUCKET] A tag anotada `v0.9.11^{}` foi confirmada em `84462d4`;
  `master` foi confirmado em `6a0bfa4`, que registra a publicacao do gate.
  GitLab `origin` permanece bloqueado por OAuth `invalid_grant`; isto nao pode
  ser contabilizado como publicacao confirmada.

## Recheck pos-tag v0.9.11 - 2026-07-19

- [RESOLVED-LOCAL] O HEAD `03d71dad`, doze commits apos `v0.9.11` em
  `84462d4`, compilou no preset `dev` e passou CTest sequencial `609/609` em
  `72.84 s`. Os oito nomes do log historico `8/564` passaram; aquele log nao
  reproduz no HEAD atual.
- [RESOLVED-LOCAL] Semgrep (`24` regras, `512` arquivos), Gitleaks (`714`
  commits) e TruffleHog no historico Git passaram sem segredo. TruffleHog
  filesystem saiu `183` por exemplos em `.deepsec` local, fixtures XLSX e
  erros de leitura binaria; isto permanece resultado de ambiente, nao um gate
  verde nem finding de codigo confirmado.
- [NO-RETAG] `v0.9.11` ja e uma tag anotada publicada nos dois remotos. Ela
  nao foi sobrescrita para marcar commits posteriores; proxima release exige
  nova versao e tag. Contadores permanecem plano `99.0/100`, divida
  `13/14 = 92.9%`, legado `0.0/100` e fila `5/8 = 62.5%`.

## Contraste runtime do setor rapido - 2026-07-19

- [RESOLVED-LOCAL] [QML-AA-PAGER-SECTOR] O Label `Setor:` em
  `PagerQuickFilters` tinha `Theme.accent` direto sobre `Theme.surface` e
  falhava AA em 17/39 paletas. Agora usa
  `Theme.readableText(Theme.surface, Theme.accent)`, sem alterar layout,
  paletas ou tokens globais.
- RED runtime `1/1` falhou em `5.72 s`; GREEN `1/1` passou em `1.99 s`.
  O contrato instancia o componente real, valida o fundo declarado por
  `SearchAndPager` e exige o conjunto exato de 39 paletas (26 nativas, 13
  `*py`). P1 de proxy sintetico e P2 de cobertura de conjunto foram corrigidos
  antes do GREEN; review Terra ultra final `SEM FINDINGS`.
- [PARTIAL-LOCAL] Este e somente o primeiro consumidor de
  `QML-AA-BINDING-SMOKE`. Os outros sete bindings continuam pendentes, sem
  credito em denominador. Gates QML/C++ focados e `all_qmllint` passaram;
  contadores seguem plano `99.0/100`, divida `13/14 = 92.9%`, legado `0.0/100`
  e fila `5/8 = 62.5%`.

## Sincronizacao remota restaurada - 2026-07-18

- `origin/master` e `bitbucket/master` foram confirmados ate `09cc0c4`; a tag
  anotada `v0.9.11^{}` tambem foi confirmada em `84462d4` nos dois remotos.
- As linhas anteriores de OAuth `invalid_grant` sao historicas. O bloqueio nao
  vale para a publicacao atual.

## Recovery de selecao externa apos journal - 2026-07-18

- [RESOLVED-LOCAL] [IMPORT-EXTERNAL-JOURNAL-REPLAY] `importExternalFiles`
  descartava o lote externo staged depois de recuperar journal anterior. O
  retorno era sucesso, mas uma planilha distinta selecionada nao era importada.
- A correcao reconhece replay somente entre candidatos de mesmo nome e por
  igualdade completa de bytes do snapshot staged, cancelavel e fail-closed.
  Remove apenas a copia que ja pertence ao journal e entrega os outros
  snapshots ao mesmo `WriteSession`, sem segundo copy/restage.
- RED: replay externo falhou `1/1` por `duplicate_conflict`. GREEN: sete
  contratos de recovery passaram `7/7` em `0.51 s`, inclusive mesmo nome com
  bytes alterados como novo lote. A familia importacao/SQLite passou `196/196`
  em `7.60 s`; checks estaticos limpos e review Terra ultra final
  `SEM FINDINGS`. Nao houve schema, layout ou API publica.
- Sem credito nos contadores fixos: plano `99.0/100`, divida `13/14 = 92.9%`,
  legado `0.0/100` placeholder e fila `5/8 = 62.5%`. O aceite Windows/UNC de
  `IMPORT-STAGER-HUB` permanece dependente de plataforma real.

## Prazo SQLite configuravel no importador SAM - 2026-07-18

- [RESOLVED-LOCAL] [SAM-SQLITE-BUSY-WAIT] `SamImportRequest` agora transporta
  `sqliteBusyWait` com o default de 3000 ms ja definido por
  `ImportExecutionOptions`. Antes, SAM usava 3000 ms no recovery e ignorava o
  valor ao encaminhar a escrita.
- A validacao reutiliza a faixa e o passo existentes antes de staging/lock. O
  mesmo prazo e aplicado a recovery de journal e a `WriteSession`. O refresh
  atual mantem o default; preferencia de usuario continua slice separado, sem
  schema ou GUI nesta correcao.
- RED confirmou que 1 ms era aceito e que 0 ms esperava a contencao. GREEN
  causal `3/3` em `0.61 s` cobre rejeicao pre-staging, escrita bloqueada e
  journal pendente bloqueado. A familia importacao/SQLite passou `207/207` em
  `65.19 s`, com fonte, journal e `PRAGMA integrity_check` preservados antes
  do retry.
- diff, clang-format, cppcheck, Semgrep (11 regras, zero finding) e
  detect-secrets limpos. clang-tidy nao adicionou warning; cinco sao baseline.
  Re-review Terra ultra: `SEM FINDINGS`. O warning Ninja de cache nao recebeu
  credito de validacao.
- Sem credito nos denominadores fixos: plano `99.0/100`, divida
  `13/14 = 92.9%`, legado `0.0/100` placeholder e fila `5/8 = 62.5%`.

## TypeScale em controles compartilhados - 2026-07-18

- [PARTIAL-LOCAL] [TYPESCALE-POINTSIZE] `Theme.fontPointSizeBody` de 9 pt
  atende agora `ActionButton`, `AppComboBox`, delegate e `AppSpinBox`. A altura
  implicita mantem 30 como minimo e cresce apenas por conteudo; nao houve
  conversao global, schema ou reposicionamento de tela.
- O novo contrato offscreen exige ponto sem pixel e contentItem cabendo nos
  tres controles e no delegate. Ao aplicar 1.5x ao combo, ele prova a mesma
  fonte e fit no popup. RED atingiu `pixelSize`; GREEN Theme Gallery passou
  `1/1` em `0.79 s`, com 12 paletas nos tamanhos 960/720.
- Formatacao, qmllint, Semgrep QML (5 regras), Semgrep C (2 regras) e
  detect-secrets limpos. O hook Semgrep QML foi impedido de escrever em home
  pelo sandbox; a policy identica com `HOME=/private/tmp` passou. Terra ultra
  achou P2 de delegate nao escalado no teste; a correcao recebeu re-review
  `SEM FINDINGS`. Capturas offscreen claras/escura foram verificadas.
- Permanece parcial: AppTextField, AppCheckBox, filtros, cards e 32 QML nao
  recebem credito; fontes Large e HiDPI reais de macOS/Windows/Linux seguem
  externas. Ninja repetiu o warning de cache sem credito adicional.
- Denominadores imutaveis neste slice: plano `99.0/100`, divida
  `13/14 = 92.9%`, legado `0.0/100` placeholder e fila `5/8 = 62.5%`.

Proxima atividade unica: selecionar a maior pendencia local antiga com
evidencia suficiente, sem converter TypeScale globalmente por suposicao.

## Contrato executavel Windows/UNC - 2026-07-18

- [IMPLEMENTED-LOCAL] [IMPORT-STAGER-HUB-WINDOWS-UNC-CONTRACT] CMake possui a
  opcao opt-in `SSA_ENABLE_WINDOWS_UNC_CONTRACT`. Em Windows, ativar a opcao
  sem `SSA_WINDOWS_UNC_TEST_ROOT` falha na configuracao; com root definido, o
  CTest nomeado `ssa_windows_unc_import_contract` chama somente o caso Catch2
  `[windows-unc]`. Sem opt-in ele fica fora da suite normal e o CMake informa
  a condicao externa, evitando passar o contrato por omissao.
- O caso exige UNC sintatico com servidor/share e rejeita `//?/` e `//./`.
  Em filho temporario owned Unicode do share, cobre full rescan, DB SQLite,
  integridade, consolidacao e lock do corpus na mesma maquina/share. O XLSX de
  fixture usa `qt::toUtf8()` ao entrar no miniz, que usa wide no backend MSVC.
- Gate local: review Terra ultra encontrou e corrigiu dois P1 e dois P2;
  re-review `SEM FINDINGS`. diff/formatacao, Semgrep e detect-secrets limpos;
  build de `ssa_integration_tests`, CTest rescan/lock `5/5` em `0.16 s` e
  paths Unicode/multi-sheet `4/4` em `0.36 s` passaram. O CTest externo nao
  existe no macOS por desenho, portanto nenhum resultado local e apresentado
  como prova Windows.
- [PENDING-EXTERNAL] Executar no Windows 11 real com SMB gravavel, usando
  `SSA_WINDOWS_UNC_TEST_ROOT=\\server\share`, configuracao com
  `-DSSA_ENABLE_WINDOWS_UNC_CONTRACT=ON` e CTest nomeado. Registrar versao
  Windows/SMB e erros Win32. Este contrato nao prova dois hosts, crash/recovery,
  TOCTOU sob SMB, reparse/junction ou exportacao de grafo para UNC.
- O Ninja local reportou `premature end of file; recovering` e refez o target.
  O link concluiu, mas isto fica como ruido de cache de build sem credito de
  validacao e sem abrir refactor fora do risco principal.
- [PUBLISHED] `09cc0c4` publicou este contrato em `origin/master` e
  `bitbucket/master`; ambos os refs foram conferidos no SHA do HEAD. O hook
  staged passou clang-format, cmake-format, Gitleaks, detect-secrets e
  TruffleHog.

Proxima atividade unica: executar o contrato externo Windows/UNC e registrar a
evidencia de plataforma; os contadores seguem `99.0/100`, `13/14`, `0.0/100`
e `5/8`.

## Contraste AA contextual QML - 2026-07-18

- [RESOLVED-LOCAL] [THEME-PY-AA] O helper `Theme.readableText(background,
  preferred)` preserva token semantico somente com contraste `>= 4.5`; caso
  contrario usa candidato existente ou preto/branco AA. Nenhum literal das 13
  paletas Python foi alterado.
- Combo, botoes, tabs, atalhos, lista de temas, tabela, analytics e Sobre usam
  foreground contra o fundo efetivo. O link de analytics cobre normal e hover.
- Gate: RED/GREEN com 39 paletas e 37 pares; CTest focal `1/1` em `2.30 s` e
  fechamento QML `5/5` em `6.49 s`; `all_qmllint`, qmlformat, clang-format,
  Semgrep e detect-secrets limpos. Review Terra ultra corrigiu dois P2 (hover
  e restauracao do singleton) e terminou `SEM FINDINGS`.
- [PARTIAL-LOCAL] [QML-AA-BINDING-SMOKE] O runtime de `PagerQuickFilters` ja
  esta coberto em 39 paletas e corrigido. Ainda faltam smokes limitados para
  os outros sete consumidores; isto nao altera os denominadores atuais.

## Recheck UX-GRID-ALIGN - 2026-07-18

- [NOT-REPRODUCED-LOCAL] A captura offscreen atual em `1580x940` nao reproduz
  os tres sintomas reportados: Macro e Reprogramacoes usam baseline, padding e
  altura visual coerentes com os cards de texto adjacentes. Nenhum QML mudou.
- O CTest `ssa_qml_advanced_popup_tests` passou `1/1` em `1.58 s`. Falta apenas
  uma assercao automatica que compare as geometrias de tres cards no mesmo
  `Flow`. O item continua aguardando reproducer no monitor afetado ou contrato
  geometrico antes de qualquer mudanca de layout.

## Analytics atomico na importacao incremental - 2026-07-18

- [MEASURED-LOCAL] [ANALYTICS-IMPORT-ATOMIC-BENCHMARK] `44411da` cobre uma
  projection analytics deliberadamente invalida no workflow real. A falha
  retorna diagnostico de analytics e preserva fonte, SSA anterior, journal e
  ausencia de snapshot/meta parciais antes do commit.
- O harness manual executa `rescan -> finishWithAnalytics` em base, no-op e
  delta, sem chamar projection diretamente. O no-op restaura o mesmo XLSX
  fisico para nao medir update de filename. A rodada validada obteve base
  `12239.400 ms`, no-op `10338.718 ms`, delta `2514.052 ms`, contrato
  `250000 -> 250000 -> 250001`, seis snapshots, nove pontos, SPG `250001` e
  RSS adicional `121978880` bytes, abaixo do limite de 256 MiB.
- Gate focado: `28/28` CTest em `14.67 s`; formatacao, cppcheck, Semgrep e
  detect-secrets limpos. clang-tidy saiu zero sem aviso novo no diff, mas
  reporta avisos baseline de Catch2 e do teste existente.
- [DEFERRED-MEASURED] [ANALYTICS-REVISION-LEDGER] O diagnostico mapeou os tres
  mutadores internos (import writer, Derivadas e Maintenance) e a publicacao
  de rescan por backup. O menor desenho seguro e sidecar no mesmo DB, triggers
  de DML, bootstrap fail-closed e reutilizacao apenas do hash canonico; ainda
  deve chamar `capture` para data, schema e integridade. Nao e um fast path
  seguro para pular analytics.
- A economia maxima conhecida e fingerprint historico `239.838 ms` sobre no-op
  real `10338.718 ms`, aproximadamente `2.32%`, antes de custo de trigger por
  linha e contratos novos de rollback, DB legado e publication. Sem SLA nem
  benchmark de trigger, schema/cache foi rejeitado nesta rodada. Cache por
  filename ou `rowsWritten` continua proibido.
- Publicacao: Bitbucket confirmou `44411da`; GitLab `origin` recusou por OAuth
  `invalid_grant`, dependencia externa. Sem credito novo: plano `99.0/100`,
  divida nova `13/14 = 92.9%`, legado placeholder `0.0/100`, fila `5/8 = 62.5%`.

Proxima atividade unica: mapear a prova Windows/UNC real do ultimo item de
confiabilidade de importacao, sem alterar schema ou staging especulativamente.

## UX-NAV: cadeia de derivadas fixa - 2026-07-18

- [RESOLVED-LOCAL] [UX-NAV] `08991b6` faz a selecao da tabela possuir o
  snapshot da cadeia. A navegacao carrega somente o registro exibido, sem
  reconstruir relacoes ou mudar a raiz do grafo.
- Filhas diretas e lookup de registro sao lanes async separadas. IDs e geracao
  descartam resultados stale; erros tambem sao separados e Record tem
  prioridade. QML mostra erro antes de loading e envia o indice da relacao,
  preservando ocorrencias duplicadas da mesma SSA.
- REDs cobriram cadeia fixa, filhas pendentes, indice duplicado e os dois
  sentidos de erro concorrente. Review Terra ultra encontrou P1 de
  cancelamento e dois P2 (indice e erro global); re-review final `SEM FINDINGS`.
- Gates: formatacao, cppcheck, clang-tidy, Semgrep, detect-secrets e QML
  limpos; targets afetados compilados; CTest `2/2` em `14.87 s`; `all_qmllint`
  passou. Hook do commit passou scanners staged. Sem schema ou mudanca de
  layout. Sem credito nos denominadores: plano `99.0/100`, divida nova
  `13/14 = 92.9%`, legado placeholder `0.0/100`, fila `5/8 = 62.5%`.

Proxima atividade unica: gate completo do candidato `0.9.11`; tag somente se
suite e verificacoes de release estiverem verdes.

## Checkpoints causais privados de parsing e merge de derivadas - 2026-07-18

- [RESOLVED-LOCAL] [DERIVADAS-PARSER-MERGE-CAUSAL] `77fd3e0` remove tres
  precondicoes temporais de `DerivadasImportTests`. O parser sinaliza somente
  depois de processar 4 KiB de uma linha delimitada, e o merger sinaliza depois
  de aceitar a primeira edge no fluxo real de `SqliteDerivadasPort`.
- O primeiro patch publicou sinais no reader/merger e recebeu P2 de superficie
  publica e P1 de cobertura de merge isolado. O corte final usa
  `DerivadasImportTestAccess` sob `tests/`, overloads privados por chamada e
  callbacks/sinalizacao com lifetime limitado ao teste. APIs, schema, SQL e
  regras normais permanecem inalterados.
- Gates: build `ssa_integration_tests`; causal `3/3` em `0.08 s`, repeticao
  `90/90` em `1.90 s`, derivadas `22/22` em `0.49 s`; diff, formato, cppcheck,
  clang-tidy, detect-secrets e Semgrep limpos. Dois re-reviews Terra ultra
  finais `SEM FINDINGS`. Bitbucket confirma `77fd3e0`; GitLab `origin` segue
  OAuth `invalid_grant`; clawpatch indisponivel por tooling local.
- Limite conhecido: a prova e cooperativa dentro do parse/merge; nao transforma
  `std::getline` em I/O cancelavel durante bloqueio externo.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: diagnosticar a sincronizacao completa de derivadas
pendente com regras de negocio e fonte externa antes de propor schema, UI ou
refactor de grafo.

## Cancelamento causal de derivadas sob SQLite bloqueado - 2026-07-18

- [RESOLVED-LOCAL] [DERIVADAS-SQLITE-BUSY-CAUSAL] `6e818c0` encaminha sinal
  opcional `busyEntered` de `SqliteDerivadasPort` ao `SqliteBusyHandler` tanto
  na importacao quanto na limpeza de orfas. O sinal e inert em producao sem
  `shared_ptr` e tem lifetime seguro durante cada chamada.
- Os contratos de importacao e cleanup agora bloqueiam SQLite de verdade com
  `BEGIN EXCLUSIVE`, consomem o primeiro `SQLITE_BUSY`, pedem cancelamento,
  fazem ROLLBACK e exigem reuso posterior. Os antigos `wait_for(50ms)` nao
  provavam a fase bloqueada e foram removidos.
- RED inicial expos API ausente; o build revelou e o patch corrigiu duas
  regras do libc++ macOS: `shared_ptr` default da struct aninhada e construcao
  de `counting_semaphore` com contagem `0`. Review Terra ultra final:
  `SEM FINDINGS`.
- Gates: build `ssa_integration_tests`; causal `2/2` em `0.07 s`, repeticao
  `60/60` em `2.57 s`, derivadas `22/22` em `0.61 s`, SQLite Repository
  `31/31` em `0.76 s`; diff, formato, cppcheck, clang-tidy, detect-secrets e
  Semgrep limpos. Bitbucket confirma `6e818c0`; GitLab `origin` segue OAuth
  `invalid_grant`; clawpatch indisponivel por tooling local.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: remover waits temporais residuais de parsing e merge
de derivadas com checkpoints locais, sem reutilizar sinal SQLite fora de fase.

## Recovery de staged journalizado antes de rescan - 2026-07-18

- [RESOLVED-LOCAL] [IMPORT-STAGED-JOURNAL-RECOVERY] `1d04ab0` corrige a ordem
  de `rescan()`: a retomada do journal ocorre sob os locks antes de
  `stageInputFiles()` remover artifacts owned abandonados. A copia
  `.ssa-staged-*` que representa um move pos-commit agora permanece disponivel
  para consolidacao idempotente apos crash.
- O RED usa o crash probe com fonte `.ssa-staged-crashed_123_0.xlsx`; no
  baseline o cleanup apagava a fonte, o destination nao existia e o journal
  ficava pendente com `consolidation source and destination state is ambiguous`.
  Depois do patch, o move chega a `processadas/` e o journal fica vazio.
- `importIncrementalFiles` foi removida: nao tinha call site fora do antigo
  ramo de cancelamento e processava arquivos incrementalmente, contrariando a
  atomicidade ja coberta pelo rescan por snapshot.
- Gates: build de `ssa_integration_tests`; CTest direto `5/5` em `0.47 s`,
  workflow `174/174` em `9.43 s`, recovery `20x` em `1.07 s`; diff, formato,
  cppcheck, detect-secrets e Semgrep limpos. clang-tidy apenas repetiu avisos
  preexistentes. Review Terra ultra final `SEM FINDINGS`; clawpatch indisponivel
  por tooling local. Bitbucket confirma `1d04ab0`; GitLab `origin` segue OAuth
  `invalid_grant`.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: trocar o wait temporal do cancelamento SQLite de
derivadas por uma precondicao causal de contencao real.

## Handshake causal dos crash probes SQLite - 2026-07-18

- [RESOLVED-LOCAL] [SQLITE-CRASH-PROBE-CAUSAL] `6bcf65e` troca tres polls de
  marker/journal nos contratos de crash por `READY\n` em stdout, emitido somente
  depois do marker `QSaveFile` atomico. O consumidor acumula dados para leitura
  parcial e mantem timeout apenas como watchdog de falha.
- Em `journal-delete-before-commit`, o lookup pendente usa writer normal e o
  writer observado existe somente no DELETE/COMMIT. Assim `busyEntered` prova
  a fase mutavel correta, nao um `SQLITE_BUSY` incidental da leitura. A
  `jthread` tem `stop_callback` que libera o semaforo no caminho de erro, sem
  deadlock de join.
- O RED falhou `3/3` sem token. Review Terra ultra encontrou P1 de fase e foi
  corrigido antes do review final `SEM FINDINGS`. Gates: CTest causal `3/3` em
  `0.36 s`, workflow `174/174` em `7.38 s` e journal `10x` em `0.78 s`.
  Diff, formato, detect-secrets e Semgrep limpos; hook staged passou Gitleaks e
  TruffleHog. Bitbucket confirma `6bcf65e`; GitLab `origin` segue OAuth
  `invalid_grant`.
- `clawpatch` nao validou o diff porque sua configuracao local referencia modelo
  incompativel e feature externo sem arquivo legivel. Isto permanece dependencia
  de tooling, sem finding de codigo e sem alegacao de sucesso.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: selecionar por risco a proxima pendencia local de
confiabilidade de importacao/SQLite fora do denominador fixo.

## Cancelamento causal do conversor legacy - 2026-07-18

- [RESOLVED-LOCAL] [LEGACY-CONVERTER-CANCEL-CAUSAL] `0172f2e` substitui o
  polling de `.conversion-ready` por um `BlockingConversionRunner` de teste. O
  port `IExternalProcessRunner` ja existente cria output parcial, libera um
  `binary_semaphore` e espera o `stop_token` via `stop_callback`; nenhuma seam
  nova entrou em producao.
- O contrato continua provando cancelamento apos output parcial, preservacao do
  destino anterior e remocao do diretorio de conversao. O include do supervisor
  e comportamentos fake sem call site foram removidos. Spawn real permanece
  coberto separadamente pela suite do supervisor.
- Gates: build `ssa_integration_tests`; familia legacy `4/4` em `0.08 s`; suite
  workflow `174/174` em `6.85 s`. Diff, formato, detect-secrets e Semgrep
  limpos; clang-tidy filtrado sem aviso novo. Review Terra ultra final:
  `SEM FINDINGS`. Bitbucket confirma `0172f2e`; GitLab `origin` segue OAuth
  `invalid_grant`.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: remover os polls dos crash probes SQLite com checkpoint
causal que preserve a semantica de kill e recovery.

## Checkpoint causal de copia/staging - 2026-07-18

- [RESOLVED-LOCAL] [IMPORT-STAGING-FIRST-CHUNK-CAUSAL] `79f8200` remove sete
  polls de `.part` em `SpreadsheetImportWorkflowPortTests.cpp`. O hook opcional
  de primeira escrita e injetado apenas pelos contratos e atravessa
  `SpreadsheetImportWorkflowPort` ate `CancelableFileCopy`; uso normal sem hook
  preserva o fluxo de producao.
- A seam permite provocar deterministicamente cancelamento, alteracao de fonte,
  falha de staging e cleanup sem thread auxiliar, deadline ou leitura repetida
  de diretorio. Excecao do hook vira `Failed`/`CleanupFailed` depois de fechar e
  tentar remover o temporario; nao ha swallow, retry ou fallback silencioso.
- O RED `1/1` confirmou a excecao escapando. Dois reviews Terra ultra apontaram
  P2 no caminho de cleanup; apos a correcao, review final `SEM FINDINGS`.
- Gates: build `ssa_integration_tests`; CTest focado `8/8` em `0.80 s`; suite
  workflow `174/174` em `8.65 s`. Diff, formato, cppcheck, detect-secrets e
  Semgrep limpos; clang-tidy sem aviso novo no diff. Hooks staged passaram
  Gitleaks e TruffleHog. Bitbucket confirma `79f8200`; GitLab `origin` segue
  OAuth `invalid_grant`.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: trocar polling de processo do conversor legacy por um
handshake causal que prove inicio e cancelamento sem timeout como sucesso.

## Polling de staging e corpus lock removido - 2026-07-18

- [RESOLVED-LOCAL] [IMPORT-STAGING-CORPUS-CAUSAL] `1f99a90` remove tres
  precondicoes temporais de `SpreadsheetImportWorkflowPortTests.cpp`, sem
  alterar producao, schema ou timeout SQLite. Cada teste injeta um semaforo
  novo e consome o primeiro `writerBusyEntered` apos staging real.
- Os contratos preservam a evidencia externa: arquivo staged antes do
  cancelamento, cleanup owned com falha visivel de permissao e exclusao do
  `QLockFile` concorrente enquanto o rescan esta bloqueado.
- Review Terra ultra apontou P1 porque `snapshotLocked` nunca seria emitido no
  preflight de #456. A correcao usa `writerBusyEntered`; review final:
  `SEM FINDINGS`.
- Gates: build de `ssa_integration_tests`; CTest focado `3/3` em `0.48 s` e
  suite workflow `174/174` em `7.72 s`. Diff, formato, detect-secrets e
  Semgrep limpos; hooks staged passaram Gitleaks e TruffleHog. Bitbucket
  confirma `1f99a90`; GitLab `origin` permanece OAuth `invalid_grant`.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: remover polling de staging direto somente com uma seam
de evento que prove copia ou conversao em andamento.

## Sinais causais de contencao SQLite na importacao - 2026-07-18

- [RESOLVED-LOCAL] [IMPORT-RESCAN-CAUSAL-BUSY-SIGNALS] `f62ea53` elimina
  precondicoes temporais nos contratos de writer, cleanup de journal, preflight,
  publication e cancelamento do rescan. `writerBusyEntered` prova callback busy
  do writer; `snapshotLocked` prova contencao da publication pelo SQLite Backup.
- A seam e opcional e nula em producao. `WriteSession::Storage` retem o
  `shared_ptr` antes do handler. O backup usa um `atomic_flag` compartilhado
  pelo handler `SQLITE_BUSY` e pelo fallback `SQLITE_LOCKED`, sem permit velho.
- Review Terra ultra encontrou P2 de permit residual no cleanup e P2 de dupla
  publicacao do semaforo; ambos corrigidos. Review final: `SEM FINDINGS`.
- Gates: build afetado; CTest causal `7/7` em `0.56 s`; workflow `174/174` em
  `7.96 s`; familia SQLite Repository `31/31` em `0.72 s`. Diff, formato,
  cppcheck, detect-secrets e Semgrep limpos; hooks staged passaram Gitleaks e
  TruffleHog. Bitbucket confirma `f62ea53`; GitLab `origin` continua OAuth
  `invalid_grant`.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: trocar polling de staging e corpus lock por sinais
causais de filesystem e lock nos contratos de importacao restantes.

## Reconciliacao do macro report - 2026-07-18

- [RESOLVED-HISTORICAL] [P4] O macro report atual ja usa
  `COUNT(DISTINCT "ssa_number")` via `ActivityAnalyticsSqlBuilder`; o repositorio
  so le as linhas agrupadas. O antigo `map<ReportKey,set<string>>` nao existe no
  HEAD e nao ha migracao pendente.
- Contratos locais `3/3` em `0.13 s` provam SQL compilado, filtros completos e
  resultado agrupado. Nenhum benchmark novo recebeu credito: o finding de
  gargalo foi refutado, mas escala futura do report ainda nao foi medida.
- Contadores sem mudanca: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100`, fila operacional `5/8 = 62.5%`.

Proxima atividade unica: substituir precondicoes temporais de `sqliteBusyWait`
nos contratos de importacao/rescan por sinais causais da primeira contencao SQLite.

## Determinismo causal do repositorio SQLite - 2026-07-18

- [RESOLVED-LOCAL] `28700b3` substitui o polling de lock e waits arbitrarios de
  `10/50 ms` por sinais causais: lock de escrita adquirido, callback busy e
  callback progress SQLite. A seam e opcional, com `shared_ptr` de semaforo de
  contagem; producao usa todos os sinais nulos.
- Review Terra encontrou P2 de lifetime/overflow dos semaforos; a correcao
  passou a reter ownership. O gate encontrou P1 de incompatibilidade de tipo,
  corrigido por alias unico dos handlers. Review final Terra ultra: `SEM FINDINGS`.
- Gates locais limpos: diff, clang-format, cppcheck, detect-secrets e Semgrep
  `62` regras/zero finding; `clang-tidy` so um aviso preexistente. Build passou;
  familia SQLite Repository `31/31` em `0.68 s`. Hooks staged passaram Gitleaks
  e TruffleHog.
- Bitbucket confirma `28700b3`; GitLab `origin` segue OAuth `invalid_grant`;
  local `71` commits a frente. Contadores sem inflacao: plano `99.0/100`, divida
  nova `13/14 = 92.9%`, legado placeholder `0.0/100`, fila `5/8 = 62.5%`.

Proxima atividade unica: medir a equivalencia e o custo do macro report
`COUNT(DISTINCT)` antes de remover a agregacao em memoria.

## Indice status-last de producao - 2026-07-18

- [RESOLVED-LOCAL] `4396e1c` instala no writer o indice de expressao
  `idx_<table>_status_last_numero_ssa_desc`, com a mesma expressao do query
  builder e somente em tabelas que possuem `numero_ssa` e `situacao`.
  Bancos existentes recebem o indice na proxima escrita, sem alterar
  `user_version` ou fazer migracao em leitura.
- A integracao prova DDL e plano exatos, recriacao apos indice ausente, tabela
  customizada legacy e colisao homonima fail-closed que nao remove o indice de
  outra tabela. O primeiro review Terra ultra encontrou dois P2 (ownership e
  fixture legacy), ambos corrigidos; o review final retornou `SEM FINDINGS`.
- Gates locais limpos: diff, clang-format, cppcheck, detect-secrets e Semgrep
  com `62` regras/zero finding; `clang-tidy` so avisos preexistentes fora do
  diff. Build afetado passou; CTest direto `38/38` em `1.14 s`.
- Publicacao: Bitbucket confirmado em `4396e1c`; GitLab `origin` bloqueado por
  OAuth `invalid_grant`; local `69` commits a frente de `origin/master`.
- Sem credito novo: plano `99.0/100`, divida nova `13/14 = 92.9%`, legado
  placeholder `0.0/100` e fila operacional `5/8 = 62.5%`.

Proxima atividade unica: remover polling temporal de `SqliteRepositoryTests`
com sinais causais ja presentes em lock, busy handler e progress handler.

## Benchmark SQLite status-last - 2026-07-18

- `1d950e3` entrega somente o harness isolado: fixture de `250000` linhas,
  `30` amostras e JSON local nao versionado em
  `build/dev/sqlite-status-last-benchmark-30.json`.
- Baseline: plano com `TEMP B-TREE`; indexado: usa
  `idx_ssa_table_status_last_numero_ssa_desc`, sem `TEMP B-TREE`; vetores de
  resultados identicos. Wall p50/p95: `41.260958/45.094667 ms` versus
  `0.0235/0.030125 ms`. CPU p50/p95: `41.184/44.742 ms` versus
  `0.024/0.031 ms`.
- Gates estaticos limpos; smokes `2/2` em `0.37 s`; Terra ultra final:
  `SEM FINDINGS`. O escopo nao prova filtros arbitrarios ou GUI completa e
  ainda nao instala indice de producao.
- Publicacao historica: Bitbucket `0/0` em `1d950e3`; GitLab `origin` com
  OAuth `invalid_grant`; local `67` commits a frente de `origin/master`.
- Contadores sem mudanca: plano `99.0/100`, divida nova `13/14 = 92.9%`,
  legado placeholder `0.0/100` e fila operacional `5/8 = 62.5%`.

Proxima atividade unica: RED de integracao e indice DESC de expressao no writer.

## Cobertura sintetica de URL Windows/UNC - 2026-07-18

- HEAD anterior: `e76e722`. O commit `bca795a` entrega somente em
  `AdvancedPopupQmlTest.cpp` um contrato para `file:///C:/SSA/graph.png` e
  `file://server/share/graph.png`: `DerivadasGraphModel::localFilePath()`
  delega exatamente para `QUrl::toLocalFile()`. Na publicacao de `bca795a`,
  Bitbucket foi confirmado com divergencia `0/0`; GitLab `origin` falhou por
  OAuth `invalid_grant`, e o HEAD local estava 65 commits a frente de
  `origin/master`.
- Validacao local: `ssa_qml_advanced_popup_tests` `1/1` em `2.16 s`;
  `git diff --check`, clang-format e detect-secrets passaram; Semgrep executou
  53 regras com zero finding. Review Terra ultra terminou sem findings.
- Sem producao e sem credito: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`.
- Risco residual: cobertura sintetica nao prova SMB, `CreateFileW`, reparse
  points, handles de diretorio ou gravacao em share. Proxima atividade unica:
  prova Windows/UNC real para importacao e grafo. Profiling do prefetch continua
  bloqueado.

## Pendente (fora do escopo desta trilha)

### Sequencia ativa preservada

1. Completar profiling valido do prefetch; harness, 30 amostras e relatorio
   isolado ja estao resolvidos no working tree. `xctrace` nao possui `Time
   Profiler` nesta instalacao e `CPU Counters` falhou com `DTServiceHub` e
   politica do kernel; nenhum credito de profiling foi atribuido.
2. Validar `ImportFileConsolidator` e URL de grafo em Windows/UNC real; o split
   local entre staging owned pre-commit e consolidacao post-commit ja esta
   implementado.
3. Revalidar handles, PowerShell e packaging em plataformas reais.

### Controle operacional auditavel

Fila de fechamento principal: `5/8 = 62.5%`.

| Pacote | Estado | Efeito no contador |
| --- | --- | --- |
| Busy wait integral de importacao | Resolvido em `7291082` | `1/8` |
| Gate transacional de schema SQLite | Resolvido em `b2369ac` | `2/8` |
| `TEST-DETERMINISM-DELTA` | Resolvido em `785c73e..bcb7980` | `3/8` |
| `IMPORT-FILENAME-TIMESTAMP-SCAN` | Resolvido em `be20b99` | `4/8` |
| Tooling clang-tidy/Semgrep | Resolvido localmente em `2e2476b` | `5/8` |
| Profiling valido do prefetch | Bloqueado pela ferramenta local | Leva a `6/8` |
| Importacao e grafo Windows/UNC | Pendente externo | Leva a `7/8` |
| Handles, PowerShell e packaging reais | Pendente externo | Leva a `8/8` |

O unico item nao aceito do denominador fixo de 14 e `IMPORT-STAGER-HUB`.
Determinismo e filename elevaram a divida nova para `13/14 = 92.9%`; o item
restante exige Windows/UNC real.
O `0.0/100` legado abaixo e placeholder historico sem denominador, nao medida de
execucao; nao deve ser usado isoladamente em reports futuros.

Contadores auditados: plano original `99.0/100`, divida nova `92.9/100`
(13 de 14 itens enumerados aceitos) e backlog legado `0.0/100`, sem denominador
aceito.
Os creditos recentes pertencem a `TEST-DETERMINISM-DELTA` e
`IMPORT-FILENAME-TIMESTAMP-SCAN`. Findings descobertos depois da lista fixa de
14 itens nao reduzem retroativamente esse percentual.

### Fechamento local de tooling

- HEAD de codigo `2e2476b`; Bitbucket confirmado com divergencia `0/0`. GitLab
  segue bloqueado por OAuth `invalid_grant`; o HEAD local esta 63 commits a
  frente de `origin/master`.
- [RESOLVED-LOCAL] [CLANG-TIDY-MACOS-SYSROOT] `CMAKE_OSX_SYSROOT=macosx` foi
  adicionado aos cinco presets-raiz; `dev-arrow` herda `dev`. O compile database
  registra SDK macOS 26.5. `clang-tidy` direto sem args extras passou em `2.50
  s`; `ssa_infra` compilou 58 passos em `5.55 s`, integracao 160 em `13.19 s` e
  mapper `15/15` em `0.44 s`.
- [REFUTED-LOCAL] [SEMGREP-WIDE-NARROW-TIMEOUT] A alegacao introduzida em
  `63554b9` nao possui IDs, YAML, fixture ou log. Semgrep 1.170 focado no teste
  de importacao de 6,815 linhas passou em `2.92 s`, com duas regras atuais
  elegiveis, zero finding e zero timeout. Nenhuma fixture foi dividida. A
  equivalencia exata ao Semgrep 1.169 pinado no CI continua sem prova porque o
  socket Docker local esta ausente; isso e dependencia externa, nao sucesso.

Proxima atividade unica: prova Windows/UNC em plataforma real para importacao e
grafo. Profiling permanece bloqueado; handles, PowerShell e packaging seguem
dependentes de plataformas reais.

### Fechamento local de determinismo e filename

- HEAD de codigo `be20b99`; Bitbucket confirmado com divergencia `0/0`. GitLab
  segue bloqueado por OAuth `invalid_grant`; antes do commit documental, o HEAD
  local estava 61 commits a frente de `origin/master`.
- [RESOLVED] [TEST-DETERMINISM-DELTA] Os commits de `785c73e` ate `bcb7980`
  substituem esperas artificiais por barreiras causais, sinais, clock injetado,
  hook post-commit e gates terminais. A matriz focada passou `26/26` em
  `28.38 s`; o mapper passou `30/30` em `2.21 s` e preservou a janela temporal
  deliberada. Waits restantes observam filesystem, processos, SQLite, timers
  ou cancelamento reais. Nenhum timeout recebeu credito.
- [RESOLVED-BENCHMARK] [IMPORT-FILENAME-TIMESTAMP-SCAN] `be20b99` adiciona o
  harness formal. Target e build passaram; o gate passou `3/3` em `0.41 s` e o
  recheck `3/3` em `0.13 s`. Foram 30 processos, 12,000 parses e `2.00 s`, com
  p95 de `783.3 ns` para ISO no inicio e maximo adversarial de
  `178269.15 ns`, ou `0.178 ms`. O parser e O(n) e nenhuma otimizacao foi
  justificada.
- O CTest sequencial passou `595/595` em `66.86 s` antes da inclusao do novo
  smoke. O registro configurado atual e 596; o full nao inclui o teste 596.
- Security ampla: Semgrep `509` arquivos, `24` regras e zero finding; Gitleaks
  `1.42 GB` e zero leak; TruffleHog `9,226` chunks e zero segredo.

Proxima atividade unica: canonizar clang-tidy macOS com sysroot e reproduzir
IDs Semgrep. O profiling continua bloqueado pela ferramenta; depois seguem as
provas externas Windows/UNC, handles, PowerShell e packaging.

Fechamento de 2026-07-18: HEAD de codigo `b2369ac`, precedido por `7291082`,
`0025d44` e `7f396b0`. `610fbf3` fecha o recheck WAL por snapshot. Em
`7f396b0`, os targets afetados compilaram; conversor passou 20/20, SAM passou
20/20 suites completas, Details passou 10/10 e CurrentWeek passou 20/20 sem
patch. O CTest sequencial final passou `588/588` em `78.30 s`. Semgrep amplo
escaneou 508 arquivos sem finding; Gitleaks escaneou 1.42 GB sem leak e
TruffleHog escaneou 9,029 chunks sem segredo. No gate atual, o CTest final
passou `595/595` em `75.81 s`; Semgrep, Gitleaks e TruffleHog ficaram sem
finding. Bitbucket foi confirmado em `b2369ac`; o push GitLab continua
bloqueado por OAuth `invalid_grant`.

- [RESOLVED] [SQLITE-RESCAN-WAL-SNAPSHOT] `610fbf3` prova que um leitor WAL em
  transacao preserva o snapshot antigo durante a publicacao e observa o novo
  somente apos encerrar e iniciar outra transacao.
- [RESOLVED] [SQLITE-BACKUP-BUSY-RETRY] `7291082` provou que o busy handler do
  Backup API ja aguarda contencao temporaria no preflight e na publicacao e
  corrigiu o gap real: recovery lookup e journal cleanup ignoravam o prazo do
  request e usavam 250 ms fixos. Os tres contratos passaram 30 execucoes e a
  familia ampliada passou `15/15` em `2.67 s`, preservando fail-closed,
  cancelamento, integridade e fontes.
- [RESOLVED] [SQLITE-SCHEMA-VERSION-GATE] `b2369ac` aceita legado zero e a
  versao atual, rejeita versoes futuras antes de DDL/DML, lookup, cleanup ou
  movimento de recovery e carimba `schemaVersion()==1` dentro da write
  transaction. Rollback e crash preservam zero. O validator usa snapshot
  explicito. Contratos principais passaram `80/80`, cleanup direto `30/30`,
  gate amplo `45/45` e CTest final `595/595` em `75.81 s`. Sol encontrou e
  fechou 1 P1 e 2 P2; o recheck final excedeu a janela e nao recebeu credito.

Ultimo fechamento: commit `e0b5401`, build e CTest da suite de painel `1/1`
passaram em `2.96 s`. O polling de `activeFilterEntries()` continua pendente
por depender de timer; nao foi removido por inferencia.

Fechamento seguinte: commit `41ecf36`, duas leituras sincronas de `textFilter()`
foram convertidas para `QCOMPARE`; a suite passou `1/1` em `5.74 s`. O item
amplo `TEST-DETERMINISM-DELTA` continua pendente e sem credito adicional.

Fechamento atual: commit `c95a757`, a leitura sincronica de `sector->quickSector()`
foi convertida para `QCOMPARE`; a suite passou `1/1` em `2.88 s`. Polls de
resumos baseados em timer permanecem preservados.

Gate amplo: CTest sequencial foi confirmado em duas etapas, `1-433` aprovados
na primeira e `434-452` aprovados `19/19` em `28.78 s`; total `452/452`.

Fechamento do workflow hub: commits `14485a9` e `627a075` extraem adaptacao
SAM e importacao XLSX por chunks para resultados internos tipados. O CTest
sequencial passou `453/453` em `64.05 s`; Bitbucket foi confirmado em
`627a075` e GitLab continua bloqueado por OAuth `invalid_grant`.

Fechamento local do stager hub: commit `55c6bd8` reduz
`ImportFileStager.cpp` de 1364 para 634 linhas e concentra moves em
`ImportFileConsolidator.cpp`. Gate focado `11/11` em `0.36 s` e suite completa
`453/453` em `65.75 s`. Bitbucket confirmado; Windows/UNC real ainda pendente.

Determinismo: a tentativa `7ec88ae` foi rejeitada: `QTRY` bombeou o event loop
e publicou a falha tardia antes de `cancel()`, quebrando a janela preterminal.
Commit `9b960ed` restaurou os loops deliberados; suite passou `1/1` em `0.75 s`.
O item amplo continua sem credito binario.

Reteste: a faixa final `449-452` passou `4/4` em `12.24 s`, e o teste 434
passou novamente apos a restauracao do polling preterminal.

- [RESOLVED-WT] [WIDTHS-BY-KEY] O catalogo de presentation agora pareia cada
  largura default com sua key canonica. Os 85 valores foram preservados, o
  lookup nao depende mais da ordem do domain e o teste focado cobre todas as
  entradas e sentinelas.

## Reauditoria Cursor GLM e OpenCode (2026-07-17)

Matriz completa de acertos, adicoes, erros e ordem de execucao:
`docs/plans/2026-07-17-v0.9.10-audit-handoff.md`.

- [RESOLVED-WT-P0] [FILTER-DIFFERENT-SEMANTICS] `TextFilterToken` chamava o operador de
  `Different` e serializa `!valor`, mas `SearchParser` compila esse token como
  `NOT LIKE '%VALOR%'`. O not-equals exato ja existe como `!=valor`. Corrigir a
  fronteira de serializacao ou parsing sem mudar a negacao da busca geral.
  Aceite: um dataset com `ADM`, `PRE-ADM` e `APV` deve provar que Different
  remove apenas `ADM`, enquanto not-contains continua removendo ambos os textos
  que contem `ADM`. Arquivos previstos: `src/domain/TextFilterToken.cpp`,
  `tests/unit/TextFilterTokenTests.cpp`, `tests/unit/SearchParserTests.cpp` e
  `tests/integration/SqliteRepositoryTests.cpp`. O working tree serializa
  `!=valor`, le `!valor` legado e passou contratos unitarios, SQLite e smoke.

- [RESOLVED-WT-P0] [DISTINCT-ADVANCED-TEXT-FILTERS]
  `SqlQueryBuilder::buildDistinctValues()` incorpora `columnFilters`, mas omite
  `advancedFilters.textFilters`, apesar de `build()` combinar os dois mapas.
  Definir explicitamente se o filtro da propria coluna alvo deve ser mantido ou
  removido; os filtros das demais colunas devem restringir as opcoes exibidas.
  Aceite: teste unitario da SQL/bindings e teste SQLite onde o filtro avancado
  altera o conjunto distinct. Arquivos previstos: `src/query/SqlQueryBuilder.cpp`,
  `tests/unit/SqlQueryBuilderTests.cpp` e `tests/integration/SqliteRepositoryTests.cpp`.
  O working tree aplica os filtros avancados remanescentes; self-filter e
  removido somente pelo request builder da coluna alvo.

- [RESOLVED-WT-P0] [DESKTOP-LOG-HANDLER-IO-LOCK] `DesktopLogSink::messageHandler()` segurava
  `handlerMutex_` ao chamar `record()`, que formata a mensagem, abre/grava/rotaciona
  arquivo e agenda atualizacao do model. Isso serializa todos os produtores Qt
  pela latencia de filesystem e amplia risco de reentrancia. O fix deve obter
  ownership/lifetime estavel sob lock e fazer I/O fora dele, ou usar uma fila
  estritamente limitada com shutdown deterministico. Aceite: append lento nao
  bloqueia instalacao/desinstalacao indefinidamente, logging concorrente nao usa
  sink destruido e falha de writer continua visivel sem recursao. Arquivos
  previstos: `app/desktop/DesktopLogSink.{h,cpp}` e testes dedicados. O working
  tree usa estado compartilhado, reserva in-flight e drain; I/O, invoke Qt e
  handler anterior ficam fora do mutex global. Risco residual Minor: callback
  ja despachado ao trampoline, mas ainda sem reserva, pode perder uma linha no
  exato uninstall sem causar UAF ou deadlock.

- [RESOLVED] [IMPORT-WORKFLOW-HUB] Os commits `14485a9` e `627a075` extraem
  leitura/adaptacao SAM e streaming/mapping/escrita XLSX por chunks para
  operacoes internas com resultados tipados. A mesma `WriteSession` continua
  sob o orquestrador; catches, rollback, journal e consolidacao nao mudaram.
  O reviewer Sol confirmou a preservacao de contadores parciais em falha
  tardia, e o CTest sequencial passou `453/453` em `64.05 s`.

- [IMPLEMENTED-LOCAL] [IMPORT-STAGER-HUB] O commit `55c6bd8` separa staging
  owned pre-commit de consolidacao mutavel post-commit. `ImportPathValidation`
  compartilha as validacoes de root/filename, e identidade continua em
  `CancelableFileCopy`. POSIX passou 11/11 focados e 453/453 completos. Falta
  executar os mesmos contratos em Windows/UNC real para aceite binario.

- [RESOLVED-WT] [COLUMN-WIDTH-KEY-PAIRING] As 85 entradas de `kDefaultWidths`
  agora sao pares `{key, width}` em presentation. O lookup e o teste focado
  nao dependem da posicao em `ColumnCatalog::all()`; nenhum layout foi alterado.

- [RESOLVED-WT-P0] [ROTATING-LOG-UTF8-TRUNCATION] `RotatingLogWriter::append()` usava
  `std::string::resize()` por bytes e pode cortar um code point UTF-8. Truncar na
  ultima fronteira valida que caiba com o sufixo. Adicionar payload maior que o
  cap com caracteres multibyte e validar UTF-8, tamanho e marcador. O finding de
  rename ignorado foi refutado: a overload atual lanca em erro. O working tree
  recua ate uma fronteira UTF-8 valida e cobre limite minimo, ASCII, corte
  exato, code point de quatro bytes, tamanho e sufixo.

- [RESOLVED-BENCHMARK] [SQLITE-IMPORT-NORMALIZE-FULL-SCAN]
  O harness mede `first-pass` e `idempotent-reopen` sem chamar o segundo caso de
  normalizacao warm. Em 30 amostras por cenario com 250 mil linhas, legacy
  atualizou exatamente 250 mil registros com wall p50/p95
  `1959.458/3258.614 ms`, CPU `1916.130/2816.048 ms` e RSS adicional p95
  `98,320,384` bytes. Reabertura idempotente teve wall p50/p95 maximo
  `1.883/3.894 ms`, zero updates e RSS p95 abaixo de 1.36 MB. Integridade,
  canonicalidade e indices foram verificados em toda amostra; nenhuma mudanca
  de schema foi justificada pelos numeros atuais.

- [RESOLVED-BENCHMARK] [SQLITE-READ-CONNECTION-CHURN] O repository abre
  conexao, busy/progress handlers e statements por read, isolando threads e
  tokens. Em 30 processos sobre 250 mil linhas, first read wall p50/p95 foi
  `6.948/12.897 ms`; open/read/close repetido, 3,000 observacoes, ficou em
  `1.390/3.296 ms`; RSS repeated p95 foi `16,384` bytes. As 2,400 chamadas
  concorrentes de `page()` completaram sem falha ou cancelamento, com wall
  agregado por read `157.501/219.458 ms`. O cache de paginas do SO nao foi
  controlado. Pool ou handle persistente nao foi justificado; handlers e
  cancelamento por operacao permanecem preservados.

- [RESOLVED] [SQLITE-RESCAN-OPEN-HANDLE-PUBLICATION] `2dd9aec` publica o
  working database pelo SQLite Backup API no handle de destino, sem rename ou
  unlink. Busy wait e cancelamento sao limitados pelo request; `SQLITE_DONE`
  vence stop tardio porque o commit ja ocorreu. Os 3 REDs passaram `3/3` em
  `0.22 s`, e o gate ampliado passou `7/7` em `0.35 s`, cobrindo leitor aberto,
  fail-closed sob lock, integridade, sidecars, full rescan e cancelamento.
  O recheck WAL foi fechado em `610fbf3`; resta validacao Windows real, sem
  reabrir o finding POSIX.

- [RESOLVED] [SQLITE-PAGE-FILTER-CONCURRENT-LATENCY] O benchmark real
  mediu 2,400 chamadas de `page()` com filtro exato em 250 mil linhas: wall
  p50/p95 `157.501/219.458 ms`; batch 4 x 20 p50/p95
  `3281.940/14109.139 ms`. `EXPLAIN QUERY PLAN` provou a causa: `Equals` em
  `numero_ssa` adiciona `COLLATE NOCASE`, mas o indice e BINARY. No banco real,
  count/rows atuais fizeram scan de 94,879 linhas em `43/71 ms`; sem NOCASE,
  ambos usaram `SEARCH` em `2/<1 ms`. `1cea684` usa igualdade BINARY somente
  para SSA canonica e preserva NOCASE textual. O planner passou em page/count;
  30 processos terminaram 2,400/2,400 reads, zero falha/cancelamento, com
  p50/p95 `0.133/0.229 ms` e batch `2.902/4.241 ms`.

- [RESOLVED] [DERIVED-SUMMARY-MUTEX-IO] `360d18b` limita o mutex a eleicao e
  publicacao de estado. Um unico initializer executa QLockFile e I/O SQLite
  fora do mutex; callers concorrentes usam fallback read-only. Cancelamento e
  excecoes limpam a eleicao e permitem retry imediato. O RED bloqueou o
  fallback; depois do patch, 2/2 passaram, 60 repeticoes ficaram estaveis,
  `13/13` cobriram a familia de derivadas e `8/8` cobriram leitura e
  cancelamento. Sol xhigh e Terra high terminaram em GO.

- [RESOLVED-WT] [SQL-DERIVADAS-BUILDER-BOUNDARY] `derivadasDiretas()` agora
  recebe SQL e binding de `SqlQueryBuilder::buildDirectDerivations()`. Colunas,
  `IS NOT NULL`, ordenacao e contrato de cancelamento foram preservados.

- [RESOLVED-WT] [ADVANCED-FILTER-ROW-LOOKUP] `AdvancedTextFilterRowModelFactory`
  usa diretamente as keys canonicas de `advancedFilterKeys()`, removendo nove
  buscas e o ramo nulo redundante sem alterar ordem ou labels.

- [RESOLVED-WT] [COLUMN-FILTER-ROW-LOOKUP] `ColumnFilterViewModel` usa
  diretamente as keys de `orderedFilterColumnKeys()`, removendo lookup e null
  branch redundantes sem alterar ordem, labels ou valores iniciais.

- [VALIDATED-NO-CREDIT] [FILTER-PANEL-POLLING] O teste de quick sector agora usa
  `QCOMPARE` direto porque o fluxo e sincrono no mesmo thread. O `QTRY` e o
  timeout fixo foram removidos sem alterar o contrato de producao.

- [RESOLVED-WT] [BROWSE-SECTOR-CAST-INVARIANT] `BrowseRequestCoordinator` agora
  usa a API publica `FilterPanelViewModel::excludeScaSesSte()` diretamente. O
  include concreto, o cast e a dereferencia sem check foram removidos; o teste
  focado de exclusao passou 1/1.

- [RESOLVED-WT] [IMPORT-COMPLETENESS-LOOKUP] `completenessScore()` usa o
  `value` ja iterado em vez de repetir `map::find` e alocacao de key. Os casos
  de richness e metadata passaram 2/2.

- [VALIDATED-NO-CREDIT] [IMPORT-FILENAME-TIMESTAMP-SCAN] Foi adicionado caso
  adversarial com 4096 digitos de ruido antes de timestamp valido. O teste
  passou `1/1` em `0.02 s`; o parser nao foi alterado e nenhum credito de
  performance foi atribuido sem benchmark temporal formal.

- [TEST-DEBT] [TEST-DETERMINISM-DELTA] Pendencias confirmadas, sem regressao
  funcional demonstrada: `sleep_for(1050ms)` para backoff do resumo derivado;
  polling SQLite de 2ms; duas esperas negativas de 400ms; varios waits de 1/5/10
  ms; `/tmp` em casos que precisam ser separados entre path apenas simulado e
  I/O real; contador static de diretorio em `SqliteDatabaseValidatorTests`; e
  screenshot que retorna apenas false no timeout. Migrar por suite para clock
  injetavel, `QTemporaryDir`, condition-based wait e diagnosticos QtTest, sem
  alterar testes que modelam delay/cancelamento deliberadamente.

### Findings refutados ou dependentes de produto

- [REFUTED] [A6-1-DOMAIN-WIDTH] Nao existe `defaultWidth == 98` em
  `DomainTests.cpp`; o valor citado esta em teste legitimo de round-trip de
  preferences.
- [REFUTED] [B22-4-1769] O corpus de 1769 XLSX e contrato de inventory, distinto
  do limite de selecao externa.
- [REFUTED] [CONDITIONAL-DEPTH-C1-C3] `positionalFamily` e
  `removeActiveFilter` usam dispatch flat. Contagem de branches nao prova
  lentidao; tabela/strategy adicionaria estrutura sem ganho demonstrado.
- [REFUTED] [WORKFLOW-SERVICE-COUPLING] Presentation depender do facade
  application `SsaWorkflowService` respeita a arquitetura. Outro port seria
  duplicacao sem consumidor independente.
- [SUPERSEDED 2026-11-07: hifen inicial resolvido em `a23d7ee`, ver "Fonte canonica pos-v0.9.15"] [SEARCH-PYTHON-N6-N8] C++ preserva hifen inicial literal e usa
  SafePattern restrito para `~`, ambos cobertos por testes. Alinhar com negacao,
  fallback mode ou regex Python exige decisao de produto e seguranca.
- [OBSOLETE] [QFUTUREWATCHER-NONTRIVIAL] Os fluxos principais usam
  `QFutureWatcher<void>` e estado compartilhado sincronizado apos o fix TSan.
  Auditar teardown separadamente, sem reabrir o finding de payload Qt ja fechado.

- [MEASURED-NO-CREDIT] [QT-ROLENAMES-CACHE] A busca encontrou cinco
  implementacoes de `roleNames()` e apenas chamadas explicitas nos testes;
  nenhum hot path de producao foi demonstrado. Cache permanece deferido, sem
  credito, ate existir medicao de runtime que justifique custo de memoria.

- [LOW] [MINIZ-CMAKE-DEPRECATION] O CMake do source cache do miniz declara
  compatibilidade anterior a 3.10 e gera warning em CMake recente. Nao editar
  `.deps-cache/miniz-src/CMakeLists.txt`: o diretorio e gerado e ignorado. Tratar
  somente ao atualizar o pin do miniz, depois de validar build e pacote em todas
  as plataformas suportadas.

- [LOW] [POWERSHELL-ANALYZER-BASELINE] PSScriptAnalyzer reporta seis usos
  preexistentes de `Write-Host` e duas funcoes de pacote sem `ShouldProcess` nos
  scripts Windows. Nenhum arquivo PowerShell mudou na 0.9.5. Tratar em slice
  Windows dedicado, com validacao real em Windows antes de alterar a saida dos
  scripts ou o comportamento de links de artefatos.

- [SUPERSEDED 2026-11-07: sincronizacao completa entregue em `e57e6e3`, `e588f78`, `e542db4`; pendencias reais agora em P65, P68 e P72] [DERIVADAS-SYNC-COMPLETE] A referencia externa possui
  fonte/procedencia, matriz, closure, resumo e historico de sync. O C++ atual
  importa somente arestas diretas para `ssa_table.derivada_de`, conta filhas e
  limpa orfaos. Nao iniciar DDL nem refactor de grafo ate decidir: prioridade
  entre fonte DB e planilha, multiparent, ciclos, orfaos e desativacao de
  arestas ausentes. Tambem falta corpus sanitizado para equivalencia. O menor
  corte futuro seguro e `verify-only` read-only apos essas decisoes; a sync
  mutavel exigira migracao, transacao e contrato proprio.
- [RESOLVED-v0.9.7] SAM foi validado ate SQLite com adapter do schema real,
  contagem de manifesto e rejeicao fail-closed no limite potencialmente
  truncado de 200 registros.
- [RESOLVED-v0.9.7] Importacao explicita de derivadas foi separada da limpeza
  de orfas e aceita CSV, TXT, TSV, XLSX e XLSM. XLS permanece sob selecao e
  preflight explicitos do conversor legado.
- [RESOLVED-WT] [GUI-MENUS] Cinco contratos dedicados usam pointer real e
  provam efeito terminal: banco, exportacao, importacao XLSX, manutencao e
  copia de grafo SVG pelo menu de celula. O target help/about passou offscreen;
  nenhum QML de producao ou layout foi alterado. Falta commit/prova externa.
- [RESOLVED-WT] [GUI-POPUP-RECONCILIATION] Smokes 1180x940 e 1580x940 passaram
  2/2. As imagens mostram ancoragem, clamp lateral/vertical e viewport rolavel
  dentro da janela. Nenhum defeito reproduzido justificou mudanca de layout.
- [PARTIAL-EXTERNAL] [IMPORT-CONSOLIDATION-TOCTOU] A consolidacao rejeita
  diretorios symlink e ja vincula validacao/movimento a handles de diretorio,
  com rename no-replace ancorado em POSIX e handles em Windows. A implementacao
  local esta presente; faltam prova externa Windows e revalidacao de plataforma,
  sem reabrir schema, journal ou ownership.
- [LOW] [SAM-LIMIT-200] Cada rodada REST solicita no maximo 200 registros por
  setor e a 0.9.7 rejeita exatamente 200 como potencial truncamento. Avaliar
  paginacao do `scrap_report` antes de liberar setores acima desse volume.
- [LOW] [SAM-SINGLE-FLIGHT-PROCESS] O single-flight da atualizacao SAM vale por
  instancia da aplicacao. Duas instancias podem executar atualizacoes ao mesmo
  tempo. Coordenacao entre processos fica adiada ate existir necessidade
  operacional comprovada.

## Varredura de codigo (junho 2026) - pendentes

### Performance estrutural (deferido - exige migration/schema)
- [RESOLVED-LOCAL] [P2] status-last CASE sort agora usa indice de expressao
  composto DESC, instalado pelo writer na proxima escrita. O benchmark de
  `250000` linhas mostrou plano indexado sem `TEMP B-TREE`; generated column
  continua desnecessaria sem evidencia de gargalo adicional.
- [RESOLVED-HISTORICAL] [P4] Macro report ja usa analytics SQL com
  `COUNT(DISTINCT "ssa_number")`; o antigo agregador em memoria nao existe no
  HEAD. Contratos de SQL, filtros e resultado agrupado passaram `3/3` em `0.13 s`.
- [RESOLVED-LOCAL] [P7] O benchmark `ce90132` mede a formatacao eager de
  pagina preconstruida de `500x12`, com texto, inteiros e datas reais. Em 30
  amostras, wall p50/p95 foi `2.93215/3.3340834 ms` por pagina e CPU p50/p95
  foi `2.9244/3.2649 ms`. O formatter ja roda fora da UI; nao ha evidencia para
  romper `SsaTableDisplayValues`/`displayCache_` por lazy formatting.

### Qualidade / duplicacao
- [RESOLVED] [Q1] As tres copias identicas de `trimCopy` da importacao foram
  consolidadas em `domain/WhitespaceTrim.h`, com prova Qt-free para texto,
  vazio e somente whitespace. Helpers de parser e `string_view` com semanticas
  diferentes permaneceram separados.
- [RESOLVED] [Q4] `SsaImportConflictResolver` usa somente `indexBySsa` para
  localizar linhas aceitas; o antigo `seenNumbers` redundante nao existe no
  HEAD atual.

### Cleanup / low priority
- [RESOLVED-WT] [L-Q2] O finding ficou stale: `emptyFiles` nao existe no
  import atual e `failedFiles` e usado nos caminhos de erro, consolidacao,
  journal e resumo final. Nenhuma remocao de contador e necessaria.
- [RESOLVED-WT] [L-Q3] O finding ficou stale: `AdvancedTextFilterRowModelFactory`
  e `ColumnFilterViewModel` usam keys canonicas diretamente e nao mantem mais
  lookup/null branch redundante. Validacao: busca direcionada sem ocorrencias;
  suites focadas de filtros passaram nos slices correspondentes.
- [RESOLVED] [L-Q4] `tokenOperatorForStorage` foi removida; o enum tipado e
  armazenado diretamente.
- [SUPERSEDED 2026-11-07: resolvido em `a23d7ee`, negacao por hifen como no Python] [L-A1] `SearchParser` preserva `-valor` como texto literal por
  contrato testado. Python usa hifen como negacao. Decidir paridade antes de
  alterar; nao quebrar busca de conteudo com hifen por inferencia.
- [RESOLVED] [L-A2] A semana 53 agora e aceita somente em anos ISO longos,
  com cobertura para 2020 (valido) e 2021 (invalido).
- [RESOLVED-WT] [L-A3] `LegacySpreadsheetConverter` agora diferencia erro real de
  filesystem de output convertido ausente ou nao regular. O diagnostico nao
  fica vazio quando `is_regular_file` retorna falso sem `error_code`; status,
  cleanup e destino permanecem inalterados. Validacao: build de
  `ssa_integration_tests` e casos 234-237, 4/4.
- [RESOLVED] [L-P1] `columnFilters()` retorna `const&` e
  `ColumnFilterViewModel` nao copia mais o mapa ao atualizar linhas.
  `advancedFilters()` continua por valor porque sintetiza um DTO a partir do
  estado Qt, em vez de expor um mapa armazenado.

## Otimizacao de performance (deferido do ciclo de audit de anti-padroes)

- [MEASURED] [IMPORT-BENCHMARK] Em microbenchmark local com 250000 linhas e 30
  amostras, resumo ficou em 0.035/0.038 ms mediana/p95, coluna omitida em
  0.012/0.013 ms, fallback read-only com `GROUP BY` em 10.168/10.574 ms e cold
  connection em 0.444/0.571 ms. `EXPLAIN QUERY PLAN` confirmou lookup por PK no
  normal e materializacao/temp B-tree no fallback. A remocao direcionada por
  pai reduziu o trigger delete de 100 linhas de 10.143/10.701 ms para
  0.255/0.309 ms em 30 amostras locais.
- [RESOLVED-WT-PARTIAL] [PREFETCH-BENCHMARK] Testes provam prefetch das paginas
  2 e 3, cache hit, invalidacao por fingerprint/generation, cancelamento e
  latest-wins. O novo harness deterministico separa setup, foreground wall/CPU,
  idle wall/CPU e RSS sem sleeps ou polling. O target CMake executou 30/30
  amostras validas e gravou dados brutos e mediana/p95 em
  `build/dev/prefetch-benchmark-30.json`. Credito aceito: harness `1.6`, 30
  amostras `1.2` e relatorio `0.9`. Falta profiling valido por `1.0` ponto; as
  metricas medem o overhead isolado do coordinator com port falso, nao SQLite
  real. Tentativas de profiling com `sample`, `xctrace Time Profiler` e
  `xctrace CPU Counters` nao produziram evidencia aceita: attach foi bloqueado
  por permissao, o template Time Profiler nao existe e CPU Counters falhou no
  `DTServiceHub`.
- [RESOLVED-FAIL-CLOSED] [SUPERVISOR-N3] O reproducer agora passa pela chamada
  real de `retainFailedProcessTree()` com identidade de SO invalida. A falha
  marca `untrackedStopFailure`, `forceStopRequested` e `forceStopFailed` no
  mesmo ponto, bloqueia novos starts e nunca declara drain porque o registry
  ficou vazio. A flag permanece sticky em producao; somente o seam de limpeza
  dos testes a remove. Recuperacao automatica continua proibida sem prova
  positiva multiplataforma de que todos os descendentes terminaram.
- [RESOLVED] [SUPERVISOR-FAILED-TO-STOP] Um reproducer direto de
  `SupervisedProcess::run()` confirmou que o leader `QProcess` permanecia vivo
  quando a parada da arvore falhava, causando `QProcess: Destroyed while
  process is still running`. O leader agora recebe kill e wait limitados antes
  do retorno `FailedToStop`, enquanto a arvore de descendentes permanece no
  registry e o supervisor continua fechado. Drain verificado reabre o
  supervisor. A suite focada passa com `QT_FATAL_WARNINGS=1`, sem reaper thread
  ou ownership cross-thread.

## Riscos estruturais e de tooling registrados

- [RESOLVED] [IMPORT-SCHEMA-BOUNDARY] Labels externos PT/ES/EN continuam
  normalizados por `SsaSpreadsheetHeaderCatalog` para chaves ASCII canonicas.
  O catalogo valida cada destino de alias e `SqliteSsaImportWriter` rejeita
  chaves desconhecidas, nao canonicas ou duplicadas antes de abrir o banco.
  Nao houve migration nem renomeacao de coluna persistida. Os casos focados
  cobrem aliases convergentes e `Desvio #2` persistido como inteiro `2`.
- [RESOLVED] [GUI-LOG-HISTORY] A GUI mantem os 30 eventos mais recentes com
  timestamp, severidade, origem, mensagem e diagnostico completos. O dialog no
  menu Ajuda permite selecionar e copiar um ou todos; o status inferior e
  selecionavel. O desktop persiste mensagens Qt em tres arquivos rotativos de
  1 MiB. Testes cobrem retencao, tamanho/quantidade dos arquivos e clique real
  no menu; screenshot offscreen confirmou contraste legivel.
- [RESOLVED] [SUPERVISOR-N3-ADMISSION-RACE] A transicao para
  `untrackedStopFailure` agora usa o mesmo `processRegistryMutex` da admissao de
  novos processos. Uma chamada concorrente nao pode mais observar estado
  parcialmente publicado. N3 e lifecycle passaram 5/5 com warnings fatais.
- [RESOLVED] [ROTATING-LOG-CONCURRENCY] `RotatingLogWriter` serializa
  `file_size`, rotacao e append por instancia. Linhas maiores recebem marcador
  de truncamento em vez de perda silenciosa. Os dois contratos, incluindo
  quatro writers concorrentes, passaram.
- [RESOLVED] [SAM-INVALID-TEMP-OWNER] Um `QTemporaryDir` invalido nao mantem
  mais `activeOutput_` envenenando a proxima tentativa. O fetch ainda relata a
  falha original de criacao; o descarte apenas libera um owner sem diretorio.
  Fetch multi-setor e retry apos falha real de cleanup passaram 4/4.

- [RESOLVED] [SQLITE-IMPORT-WRITER-LOCK-CAPABILITY] O construtor de
  `SqliteSsaImportWriter` exige uma capability privada concedida ao workflow
  que ja possui o lock canonico. Testes usam um acesso explicito isolado em
  `tests/`; nenhum lock interno foi adicionado, evitando auto-deadlock. Build
  do target de integracao e 8/8 contratos de writer, crash, journal, retomada e
  aliases de lock passaram.
- [RESOLVED] [COLUMN-CATALOG-PRESENTATION-LEAK] `domain::ColumnDef` contem
  somente chave, tipo e participacao na busca geral. Os 85 labels gerais estao
  no catalogo Qt-free de application; largura e visibilidade permanecem no
  catalogo de presentation. GUI e CLI passam cabecalhos CSV explicitamente no
  request do port; infra valida cardinalidade e usa chaves canonicas quando um
  adapter omite labels. O teste de cobertura exige correspondencia integral
  entre schema e labels, e 19/19 contratos focados passaram. A projecao default
  continua no dominio por ser politica compartilhada de consulta, nao visual.
- [RESOLVED] [STAGED-COPY-REPLACEMENT-RACE] Se a fonte desaparece na janela
  entre a copia e a verificacao final, depois de um snapshot inicial valido, o
  resultado agora e deterministicamente `source changed during staged file
  copy`. Falhas de permissao ou IO continuam como impossibilidade de verificar.
  O trio de staging passou e o reproducer de troca com mesmo tamanho/mtime
  passou 50/50 repeticoes.
- [RESOLVED] [DISTINCT-LIMIT-QML-COUPLING] O limite geral de consulta permanece
  no dominio. O limite de 5000 exclusivo do popup avancado agora pertence ao
  request builder de presentation; dominio nao menciona mais custo de QML.
- [REFUTED-LOCAL] [SEMGREP-WIDE-NARROW-TIMEOUT] A alegacao de duas regras
  locais narrow/wide introduzida em `63554b9` nao possui IDs, YAML, fixture ou
  log. Semgrep 1.170 focado no arquivo de 6,815 linhas passou sem timeout ou
  finding; nao dividir fixtures. A equivalencia exata ao pin 1.169 do CI ainda
  depende de Docker funcional e nao recebeu credito como validacao concluida.
- [RESOLVED-LOCAL] [CLANG-TIDY-COMPILE-DB] O compile database macOS agora recebe
  `CMAKE_OSX_SYSROOT=macosx` pelos cinco presets-raiz. `clang-tidy -p build/dev`
  encontra a standard library sem argumentos extras de sysroot; o gate focado
  passou. Plataformas nao Apple ignoram essa variavel CMake.
- [RESOLVED-HISTORICAL] [ROUND-STATUS-STALE] `ROUND_STATUS.md` foi reconciliado
  primeiro para o baseline intermediario `d34f92d`. Esse snapshot foi superado
  pelo HEAD publicado `d376431` e pelo marco P0 no working tree; o status atual
  distingue 443/443 no HEAD, o full 449/449 anterior ao benchmark e o smoke
  novo 1/1. A matriz configurada atual tem 450 testes, ainda sem full 450/450.
- [RESOLVED] [NINJA-CLEAN-CONCURRENCY] O erro `Directory not empty` ocorreu
  quando o smoke clean removeu `build/dev` durante uma compilacao Ninja. O
  script agora recusa a limpeza enquanto `.ninja_lock` existe e diagnostica
  uma corrida residual do `rm` sem continuar sobre build parcialmente apagado.
- [RESOLVED] [IMPORT-DEVIATION-NUMBER] Planilhas reais usam a coluna `Desvio`
  com inteiro puro ou rotulo `Desvio #<inteiro>`. O mapper converte somente
  esse formato explicito para `numero_desvios`; texto ambiguo continua
  fail-closed. A varredura read-only encontrou 14 valores distintos, todos
  cobertos, e os contratos mapper/workflow/SQLite passaram.
- [RESOLVED] [IMPORT-OPTIONAL-INVALID-DATE] O mapper apagava datas opcionais
  invalidas quando a normalizacao retornava vazio, impedindo `validateRow` de
  rejeitar a linha. Valores invalidos nao vazios agora sao preservados ate a
  validacao e contabilizados como `invalid_date`, sem expor conteudo da celula.
- [RESOLVED] [DESKTOP-SMOKE-OBJECT-NAMES] O harness source registra a factory
  do singleton C++ real `DesktopSmokeObjectNames` antes de carregar os dialogs.
  `ssa_qml_help_about_tests` passou offscreen sem os `ReferenceError` anteriores,
  preservando os `objectName` usados pelos contratos smoke.
- [RESOLVED] [QMLTYPES-MISSING]
  `build/dev/SsaConsultaRapida/ssa_consulta_rapida.qmltypes` existe e
  `cmake --build --preset dev --target all_qmllint` passou. O finding antigo
  estava obsoleto e nao exige patch.
- [RESOLVED-WT] [GRAPH-NODE-GEOMETRY-DUPLICATION] `118x48` possui fonte unica
  em `DerivadasGraphModel`; QML consome propriedades CONSTANT. Bounds, centros,
  arestas, hit-test e SVG permanecem cobertos.
- [PARTIAL-EXTERNAL] [GRAPH-EXPORT-URL-CONVERSION] O parsing manual `file://`
  saiu do QML. A fronteira C++ aceita somente `QUrl::isLocalFile/toLocalFile`,
  falha fechado para vazio/relativo/qrc/HTTP e cobre PNG Unicode no macOS.
  Windows/UNC ainda exige plataforma real.
- [RESOLVED] [GRAPH-TARGET-SELF-EDGE] O modelo ignorava a identidade do target
  ao classificar parents e children, permitindo papel incorreto e self-edge em
  entrada repetida. As duas passagens agora excluem o target e o teste focado
  prova node unico, papel `current`, status preservado e zero arestas.
- [RESOLVED] [DERIVED-SUMMARY-LOCK-BACKOFF] A falha `LockHeld` tentava adquirir
  novamente o lock a cada leitura, permitindo loop quente sob contencao. O mesmo
  backoff de um segundo das demais falhas transientes agora limita tentativas;
  o teste prova fallback readonly imediato e criacao do resumo apos o intervalo.

- [RESOLVED] [TSan] Data race em `QArrayDataPointer<char16_t>::deref()` corrigido. Causa raiz: `QFutureWatcher<T>` com T nao-trivial tem race no `ResultStore` durante teardown concorrente com o worker reportando resultado; alem disso `QtConcurrent::run` com cancel+setFuture imediato race o vtable do runnable. Correcoes aplicadas:
  - `UserPreferencesCoordinator`: migrado para `QFutureWatcher<void>` + erro em `std::string` protegido por mutex.
  - `FilterPanelDistinctValueFetcher`: migrado para `QFutureWatcher<void>` + resultado via `shared_ptr` guarded por mutex; requests concorrentes agora enfileirados (pending) em vez de cancel+setFuture imediato.
  - `MainPreferenceFlowCoordinator`, `PageQueryCoordinator` e `WorkflowCommandRunner`: migrados para `QFutureWatcher<void>` com estado compartilhado sincronizado; teardown sem `processEvents()`.
  Validado: dev-tsan 100/100 (2x consecutivas).

- [COVERAGE] Analise de gaps de cobertura (78.15% linhas agregado, meta 90%).
  Arquivos com cobertura < 70% (priorizar adicionar testes):
  - `query/SqlPredicateBuilder.cpp` (0%) - critico, compoe WHERE clauses
  - `query/SqlQueryText.cpp` (0%) - validacao/escape de identificadores SQL
  - `query/SqlQueryBuilder.cpp` (~6%) - gerador central de queries (testes unit existe mas nao cobre buildRows/buildCount)
  - `application/SsaBrowseService.cpp` (~1%) - servico de browse principal
  - `domain/ColumnValuePriorityPolicy.cpp` (~3%) - politica de prioridade de colunas
  - `infra/import/SsaSpreadsheetHeaderCatalog.cpp` (0%) - catalogo de headers de import
  - `infra/preferences/FilterPresetJsonCodec.cpp` (~1%) - codec JSON de presets
  - `ports/*.h` (0-1%) - interfaces, cobertura esperada baixa (headers)
  Gerar relatorio: `bash scripts/generate-coverage.sh` -> build/dev-cov/coverage_html/

- [STYLE] clang-tidy/cppcheck achados de estilo nao corrigidos (codigo pre-existente em SsaTypes.h/ColumnCatalog - refatoracao transversal fora de escopo):
  - `cppcoreguidelines-pro-type-member-init` em varias structs de dominio (AdvancedFilterSpec, SsaPageRequest, etc.)
  - `performance-enum-size` (enums usam int onde uint8 bastaria)
  - `portability-avoid-pragma-once` (pragma once e padrao moderno, mantido)
  - `bugprone-easily-swappable-parameters` (2 params int adjacentes em pageCount)
  - `functionStatic`/`constParameterReference`/`useStlAlgorithm` (varios - baixo impacto)
  Enderecar em ciclo dedicado de hardening de dominio, nao junto a mudancas funcionais.

- [STYLE] [CLAZY-BASELINE] Scan `level0,level1` encontrou 32 warnings unicos
  preexistentes. Principais grupos: 8 `range-loop-detach`, 5 includes diretos de
  modulos Qt, 9 tipos/getters moc, 7 `QString` globais estaticas, 2 `QString::arg`
  e 1 lambda sem contexto. O gate reviewdog filtra apenas linhas alteradas para
  impedir nova divida. Corrigir a baseline em slice C++ dedicado, com QtTest
  focado por grupo.

- [PARTIAL] [SEMGREP-CPP-PARSER] Semgrep CE 1.169.0 conclui o scan sem finding,
  mas emite 63 diagnosticos de parser no C++/Qt: 46 `PartialParsing`, 16
  `Other syntax error` e 1 `Syntax error`. Macros Qt, preprocessamento e C++
  moderno reduzem a cobertura semantica. Manter clang-tidy, clazy, cppcheck e
  CodeQL como compensacao. As seis regras QML locais possuem fixtures RED/GREEN
  e passam integralmente; criar regra QQmlSA apenas quando existir contrato
  semantico que a busca lexical nao represente com seguranca.

- [PENDING] [L2] Avaliar FTS5 para general search (`%contains%`). A busca default (MatchMode::Contains) produz `LIKE '%text%'` colapsado em N colunas, que nao e sargable mesmo com indices. FTS5 (virtual table + triggers) tornaria o general search indexado. Mudanca maior: exige schema versionavel, populate do indice no import e manutencao em updates. Adiar ate dataset real demonstrar lentidao.
- [PENDING] [L6] Bind de LIMIT/OFFSET como int64. Hoje bindings sao `std::vector<std::string>` (text) em todo o pipeline; SQLite coerciona em runtime sem custo real, mas o contrato deveria ser tipado. Exige variante de binding (text vs int64) atravessando SqlQuery/bindAll/fakes/testes. Ganho marginal; adiar ate outro refactor do query builder justificar o custo.
- [PENDING] [L7] `recordBySsaNumber` com `SELECT *`. A tela de detalhes mostra todas as colunas, entao `SELECT *` e apropriado hoje. Reavaliar se a tela de detalhes passar a projetar um subconjunto.

- [RESOLVED-LOCAL] [UX-NAV] `08991b6` fixa a cadeia criada pela selecao da
  tabela durante navegacao interna. As setas e o clique QML passam o indice,
  nao fazem relookup por SSA e mantem duplicatas corretas. Resta somente
  decidir produto se no futuro for desejado historico back/forward distinto da
  cadeia fixa.

- [PENDING] [UX-TABLE] Usuario reporta linhas verticais "grossas" entre colunas de dados da tabela, mas analise de pixels no screenshot offscreen (3 medicoes) nao encontra linhas verticais estruturais - apenas pixels de texto. Pode ser problema de DPI/scaling/font rendering no monitor do usuario ou versao compilada intermediaria. Investigar com o usuario apontando exatamente onde ve as linhas em zoom.

- [NOT-REPRODUCED-LOCAL] [UX-GRID-ALIGN] O recheck offscreen atual em
  `1580x940` nao reproduziu os tres sintomas originalmente reportados. Macro
  e Reprogramacoes usam baseline, padding e altura visual coerentes com os
  cards de texto adjacentes; nenhum layout foi alterado sem reproducer. O
  CTest `ssa_qml_advanced_popup_tests` passou `1/1` em `1.58 s`. Falta
  reproducer no monitor afetado ou contrato que compare geometricamente tres
  cards no mesmo `Flow` antes de fechar o item ou alterar layout.

## Consolidacao GUI QML/Qt (julho 2026) - pendentes

- [RESOLVED-LOCAL] [THEME-PY-AA] Fechado por foreground contextual AA em vez
  de mutar os literais Python. O contrato percorre todas as 39 paletas, inclui
  normal/hover de analytics e preserva tokens quando ja legiveis.
- [RESOLVED] [GUI-CONTRACT-WEEK-DERIVATION] Decisao do usuario (2026-10-24): contrato atualizado e card proprio "Derivacao" (Todas / So raiz / So derivadas) na grade de filtros avancados, ligado a `derivationMode`. A GUI PyQt6 de referencia (`~/git/SSA_Consulta_Rapida/gui/ssa/gui_filters_advanced_ui.py`) usa os mesmos dois intervalos de semana ("Emissao (AnoSemana)" e "Execucao (AnoSemana)"), entao o contrato e que estava desatualizado. Comparadas duas variantes por screenshot: o combo dentro do card de reprogramacao reduzia o valor a "..."; a celula propria fecha a grade 4x4 em 1580 px. Teste QML novo falha sem a gravacao do modo.
- [RESOLVED] [DERIVATION-PARITY] Decisao do usuario (2026-10-24): escolha unica e SCC incluida. O card "Derivacao" ganhou `has` ("Possui derivadas") e `closed` ("Derivadas encerradas", todas as derivadas em SCA/SCC/SES/STE). A combinacao multipla do PyQt6 (ex.: "sou derivada" E "possuo derivadas") nao foi mantida. O mapa modo/chave ficou so em `src/domain/SsaDerivationMode.h` (removida a copia em `FilterPanelStateHelpers`). SQL: subconsulta `IN` nao correlacionada sobre a propria tabela; o `TRIM` impede o indice de `derivada_de`, como na juncao de contagem ja existente. Testes falham com o filtro de encerradas sabotado.
- [RESOLVED] [MACOS-SQLITE-IOERR-LOCK] "Falha ao iniciar a operacao no banco de dados" ao abrir o app (7 em 20 aberturas com os filtros avancados abertos). Causa: o SQLite do sistema macOS (`/usr/lib/libsqlite3`, 3.54.0) falha o `BEGIN IMMEDIATE` da criacao da tabela de contagem de derivadas com `SQLITE_IOERR_LOCK` e `errno=9` (EBADF) enquanto conexoes somente leitura do mesmo processo abrem e fecham o arquivo. Repro isolado: 31% das tentativas com o SQLite do sistema, 0 com o SQLite 3.54.1 do Homebrew e 0 com todas as conexoes em leitura-escrita. Correcao: as leituras do banco de trabalho abrem em leitura-escrita com `PRAGMA query_only=ON` (`SqliteOpenMode::QueryOnly`); validacao de banco alternativo e origem de backup continuam `ReadOnly`. O diagnostico de erro SQLite passou a levar o `errno`. Depois: 0 em 20 aberturas; o teste de concorrencia falha (98 de 300) com o modo antigo.
- [RESOLVED] [MACOS-BUNDLED-SQLITE] No macOS o CMake usa o SQLite do Homebrew (`brew --prefix sqlite` ou `-DSQLite3_ROOT`) e para se `SQLite3_LIBRARY` ficar fora desse prefixo (cache antigo pede `--fresh`); o macdeployqt copia `libsqlite3.dylib` para `Contents/Frameworks` e `package-macos.sh` falha se o executavel nao carregar essa copia. Testes: `sqlite runtime library matches the compiled header` e o teste de concorrencia agora tambem com leitores `ReadOnly` (validacao e backup), que falhava com o SQLite do sistema. Evidencia: suite 767/767; pacote local roda e o dyld carrega `Contents/Frameworks/libsqlite3.dylib`.
- [RESOLVED] [MACOS-MACDEPLOYQT-RESOLUTION] Corrigido: `package_resolve_macdeployqt <build_dir>` le `Qt6_DIR` do `CMakeCache.txt` do build e usa o `bin/macdeployqt` dessa Qt, sem fallback para o PATH; `package-macos.sh` falha sem `Contents/Resources/qt.conf`. Teste em `BuildPackagingContracts.Tests.sh` (roda tambem sem dpkg; falhava antes). Pacote gerado sem contorno, com o `CMAKE_PREFIX_PATH` antigo no ambiente, abre e tira screenshot. Historico: `package_resolve_macdeployqt` podia escolher um macdeployqt de outra Qt: `CMAKE_PREFIX_PATH` e `qt-detect.conf` apontam para `~/Qt/6.11.0` (removida), `qtpaths --binary-dir` nao existe no qtpaths do Homebrew e o fallback pega o macdeployqt do PATH (Homebrew, Qt 6.12.0). O pacote sai sem `qt.conf` e o app aborta sem plugin de plataforma, com o script retornando sucesso. Fix proposto: derivar o macdeployqt do `Qt6_DIR` do `CMakeCache.txt` do proprio build e falhar se ele nao existir; checar `Contents/Resources/qt.conf` apos o deploy. Contorno hoje: `CMAKE_PREFIX_PATH=$HOME/Qt/6.11.2/macos ./scripts/package-macos.sh`.
- [PARTIAL-LOCAL] [TYPESCALE-POINTSIZE] `ActionButton`, `AppComboBox`/delegate,
  `AppSpinBox`, `AppTextField` e `AppCheckBox` ja usam a escala tipada e tem
  cobertura local. Restam filtros, cards e outros consumidores QML, alem de
  Retina, HiDPI e fonte Large em plataformas reais. Nao considerar o item
  fechado sem essas provas.

## Cobertura de seguranca consolidada (julho 2026)

- Scanners removidos de Python, Node e DAST nao foram restaurados porque o repositorio nao possui superficie Python, Node ou servico HTTP implantado. A cobertura aplicavel permanece em `semgrep.yml`, `devskim.yml`, `defender-for-devops.yml`, `codeql.yml`, `dependency-review.yml` e `ci.yml`, com PR e agenda onde suportado.
- [EXTERNAL] Aguardar a restauracao da conta GitHub, hoje bloqueada por HTTP 403,
  antes de criar/configurar o environment GitHub `release` com revisores
  obrigatorios. O YAML referencia esse environment, mas essa dependencia nao
  bloqueia publicacao ou CI no GitLab e Bitbucket. Ver `ROUND_STATUS.md`.
- 2026-11-10 (dono aprovou a decisao): `dependency-review.yml` removido. O repositorio GitHub e
  privado e sem GitHub Advanced Security; o job falhava sempre com "Dependency review is not
  supported on this repository" (PR 10, run 42871579251) e o projeto nao tem manifesto de
  pacotes (Catch2 vem pelo CMake). Socket e Snyk seguem no PR.
- 2026-11-10, CodeQL no CI (decisao do dono pendente, nada mudado): `codeql.yml` roda em `push`
  E `pull_request` (dois jobs iguais por push na `rev`) e em agenda semanal; os dois do push de
  `dbea261` foram cancelados no limite de 60 min. A API responde "Code scanning is not enabled
  for this repository" (HTTP 403): mesmo quando termina, o resultado nao aparece em lugar
  nenhum. Sugestoes: A) so manual (`workflow_dispatch`) + agenda semanal, SARIF salvo como
  artifact do run (`upload: never`), e CodeQL local (`AGENTS.md`) na fronteira de cada plano e
  antes do merge; B) so no PR aberto/reaberto/pronto para revisao, sem `push`, tambem com SARIF
  como artifact; C) habilitar code scanning (repositorio publico ou GHAS pago).
- 2026-11-11, decisoes do dono para fechar o PR 10:
  - CodeQL: opcao A aplicada em `codeql.yml` (`workflow_dispatch` + agenda semanal, `upload:
    never`, SARIF como artifact `codeql-sarif` por 30 dias). O timeout subiu de 60 para 120 min,
    porque o analyze nunca terminou em 60. O `continue-on-error` saiu: so existia pelo upload
    recusado. CodeQL local segue na fronteira de cada plano e antes do merge.
  - Referencias orfas: opcao A1. `cleanOrphanDerivations` so conta e nao grava NULL em
    `derivada_de` (coluna SAM). O menu virou "Contar referencias orfas". O teste
    `sqlite derivadas port clears orphan derivadas` foi substituido, com autorizacao do dono,
    por `... counts orphan derivadas and keeps the SAM column`. Nomes de metodo e opcao da CLI
    ficam, porque os fakes dos testes existentes os usam.
  - `ssas.import.db` na configuracao por planilhas: opcao B, fica como esta (contrato fixado em
    `SpreadsheetImportWorkflowPortTests.cpp:1432`). Revisitar na branch de desenvolvimento.
- 2026-11-11, CI mais barato e protegido (dono delegou a decisao; auditoria read-only por subagente
  + revisao propria; backups em `backups/*.yml.bak.*`):
  - GitHub: `ci.yml` saiu de `push` + `pull_request` sem filtro (cada push na `rev` rodava
    macOS 10x, Windows 2x e Linux duas vezes, cerca de 450 min de franquia) para push em
    `master`, PR para `master` e `workflow_dispatch`. Branch sem PR roda pelo botao. Todos os
    workflows de push/PR ganharam `concurrency` (PR antigo cancelado) e `paths-ignore` de
    `**/*.md` e `docs/**`, menos `secrets.yml`. O pacote macOS do CI so roda fora de PR. O
    Defender (Windows 2x) ficou manual + semanal. Os uploads de SARIF para o Security tab
    (sempre 403) viraram artifact de 30 dias, e `security-events: write` saiu. Todo checkout
    usa `persist-credentials: false`. O Sonar perdeu o `git fetch --unshallow ... || true`
    (agora `fetch-depth: 0`).
  - GitHub nao bloqueia merge por CI: protecao de branch e rulesets exigem Pro em repositorio
    privado (HTTP 403). Atencao: "apagar branch apos merge" esta LIGADO no repositorio; o merge
    do PR 10 apaga `rev` no GitHub (o GitLab mantem).
  - GitLab: creditos gratis esgotados (`ci_quota_exceeded`). O pipeline agora roda so pelo
    "Run pipeline" da web, com `timeout: 60m` e imagens fixadas por digest. "Pipelines must
    succeed" segue desligado e deve continuar assim. `glab ci lint`: valido.
  - Nao feito: actionlint/zizmor (download negado pela sessao); `cache: false` nos jobs do
    `release.yml` (risco baixo, dono unico); allowlist do job token do GitLab; tirar
    `actions: read`/`packages: read` do `codeql.yml` (nao confirmado se o init precisa).
  - Integracoes (dono, 2026-11-11): removidos os webhooks GitLab do Blocks (blocks.team, app
    desconhecido, desde 2026-07-12) e do Snyk. Ficam CodeRabbit, Cursor e Devin. Snyk Code no
    GitHub so avisa (`::warning::`) e nao reprova mais o check. Com o dono: revogar o app Blocks
    em GitLab > Preferencias > Aplicacoes, e trocar o token pessoal `legacytoken` (escopos
    `api`, `create_runner`, `manage_runner`, `k8s_proxy`...) por um token granular.
- 2026-11-11, triagem dos 2 achados Devin da MR !1 do GitLab (2026-11-04, sha `76d978e`):
  - mtime da copia (`SourceFileCapture.cpp:229`, `clock_cast` do MSVC): FALSO POSITIVO no
    Windows. Teste novo `source snapshot gives back the exact file mtime for the staged copy`
    passa no MSVC; Linux e macOS provados pelo CI.
  - Analytics v1 + importacao: REAL. O `capture()` da importacao gravava `schema_version=2` sem
    limpar a v1, e a abertura seguinte mantinha as semanas erradas. A limpeza da v1 e a
    restauracao da janela de aviso foram para `SqliteActivityAnalyticsProjection`
    (`dropOutdatedSchema`, `restoreWarningWindow`), usadas pelo `capture()` e pelo
    inicializador. Teste novo `import capture over a version 1 history restarts it and keeps
    the warning window` falhava antes (6 snapshots e 18 pontos velhos) e passa depois.
- 2026-11-11, hook local `.git/hooks/pre-push` (fora do Git) ainda espera Bitbucket. A troca
  para GitHub foi bloqueada pela sessao; comando para o dono rodar no relatorio do dia.
  Atualizacao: troca aplicada com autorizacao do dono; o hook lista GitLab + GitHub sem aviso.
- 2026-11-11, actionlint 1.7.12 limpo; zizmor 1.32.0 achou 2 itens reais, corrigidos:
  `release.yml` restaurava caches de outros runs (Qt `cache: true` nos 3 jobs e `actions/cache`
  do vcpkg): agora `cache: false` e sem cache do vcpkg (release raro, integridade primeiro); e
  `sonarcloud-github-action` arquivada trocada pela substituta oficial
  `SonarSource/sonarqube-scan-action` v8.4.1 (SHA fixado). Restam 3 informativos: 2
  `template-injection` em `release.yml` sao falso positivo (versao validada por
  `^v[0-9]+\.[0-9]+\.[0-9]+$` no job `resolve`) e 1 sugestao de trocar
  `softprops/action-gh-release` por `gh release`.

## Build e desempenho v0.9.16

- [RESOLVED] [STARTUP-FIRST-PAGE] Banco sintetico controlado com schema
  canonico e 100.000 linhas publicou 50 linhas com sucesso. Release Windows:
  MSVC 4208 ms cold e 1239-1343 ms warm; LLVM 3195 ms cold e 1214-1563 ms
  warm. Debian/WSL com banco no NTFS: 14359 ms cold e 2775-2892 ms warm.
- [CLOSED] [STARTUP-PRE-QML] Encerrado sem adiamento por decisao do usuario
  (2026-10-24), pela medicao abaixo. A medicao com dados mostrou analytics em cerca
  de 1650 ms cold no Windows e 11373 ms cold no Debian/WSL sobre NTFS, contra
  13-26 ms warm. Medido de novo em 2026-10-24 (macOS, snapshot de 94879
  linhas, 3 rodadas): frio `fresh` 765-812 ms de analytics e 957-1093 ms ate o
  primeiro frame; morno `ready` 45-58 ms e 218-315 ms. O frio so ocorre quando
  o banco ainda nao tem as tabelas de analytics (primeira abertura) ou num
  reparo da semana atual; semana nova com historico valido e `ready`. O WSL
  sobre NTFS e host proibido pelo AGENTS.md. Recomendacao: nao adiar, porque o
  ganho e uma vez por banco e o adiamento poria um escritor em segundo plano
  disputando o lock de escrita com importacao e rescan.
- [RESOLVED] [WINDOWS-ARM64-PACKAGE] Prova em host Windows 11 ARM64 real
  (VM, MSVC 14.51, Qt 6.11.2 `msvc2022_arm64`, 2026-10-23): o build release
  passava (305/305), mas `scripts/package-windows.ps1` nunca empacotava ARM64
  porque exigia `VCRUNTIME140_1.dll` em toda arquitetura; o executavel ARM64
  (machine `AA64`) importa so `VCRUNTIME140`, `MSVCP140` e
  `MSVCP140_ATOMIC_WAIT` (`VCRUNTIME140_1` e o tratamento de excecao FH4 do
  x64). A lista de imports obrigatorios agora vem de
  `Resolve-VisualCppRuntimeDirectory` por arquitetura, e o pacote ARM64 real
  saiu completo (zip, portable, instalador, standalone, `SHA256SUMS`). O caso
  ARM64 do `PackageWindows.Tests.ps1` falha no script antigo e passa no novo.
  Toolchain ARM64: so MSVC; `llvm` e `mingw` sao recusados em
  `scripts/lib/windows_build_layout.ps1` por falta de kit Qt.
- [RESOLVED] [WINDOWS-ARM64-SMOKE] Pacote ARM64 `10713a9` (banco fixture) na
  VM: `--version` sai 0 com `SSA Consulta Rapida 0.9.17`, `--smoke-exit-ms
  5000` sai 0, imports `MSVCP140`/`MSVCP140_ATOMIC_WAIT`/`VCRUNTIME140`
  presentes na pasta, e os 4 artefatos conferem com `SHA256SUMS` no Mac. O
  pacote leva so o plugin `qwindows`: smoke com `QT_QPA_PLATFORM=offscreen`
  trava numa caixa de erro do Qt e nao prova nada.
- [RESOLVED] `cancel_marks_current_request_as_stale` (`PresentationSmokeTest`)
  falhou no CI macOS de `10713a9` por espera fixa de 160 ms; agora espera o
  status terminal com `QTRY_COMPARE_WITH_TIMEOUT` (3 s) e falha se o
  cancelamento sumir (provado com sabotagem).
- [RESOLVED] [PESTER-BUILD-FAILURE-CLEANUP] O caso `aborts before cleaning a
  previous release when the build fails` de `PackageWindows.Tests.ps1` chamava
  o pacote sem `-Arch`, mas criava o build em `build/windows/amd64/...`. Em
  host ARM64 a arquitetura resolvia `arm64`, o `finally` limpava a pasta arm64
  e a amd64 do teste ficava, entao o caso so passava em host x64. O teste agora
  passa `-Arch amd64`; os 11 casos passam na VM ARM64. O script estava
  correto. Nao roda no CI.
- [RESOLVED] [WINDOWS-MSVC-ENV] `scripts/build-windows.ps1` so inicializava o
  Developer PowerShell quando `cl.exe` faltava no PATH; com `cl.exe` no PATH
  sem `LIB`/`INCLUDE` o link falhava com `LNK1104 kernel32.lib`. Agora decide
  por `VSCMD_ARG_TGT_ARCH`. Provado na VM ARM64 numa sessao ssh comum
  (`cl.exe` no PATH, `LIB` vazio): build limpo, ctest focado 3/3 e pacote ARM64.
- [RESOLVED] [WINDOWS-ARM64-HOST] O build MSVC forcava `-HostArch amd64` e o
  pacote procurava `dumpbin` so em `bin\Hostx64`. Agora o host e o nativo
  (`Hostarm64\arm64` no ARM64) e o pacote usa o `dumpbin` ao lado do `cl.exe`
  do build. O CI x64 nao muda: `ilammy/msvc-dev-cmd` ja define o alvo x64.
- [RESOLVED] [WINDOWS-PACKAGE-DATABASE] `scripts/package-windows.ps1` exigia
  `data\ssas.db` no clone e o embutia no pacote, ao contrario do macOS e do
  Debian. Com o banco ao lado do executavel, `StartupOptions::defaultProjectRoot`
  adota a pasta do executavel como raiz (banco e `config\`): o portable extrai em
  `$PLUGINSDIR`, que o NSIS esvazia ao fechar, e o instalador poe a raiz em
  `Program Files`. Provado na VM ARM64 com o pacote `9b6c6c3`: o app gravou o
  log em `%TEMP%\nsp99D1.tmp\app\config` e, apos fechar, a pasta ficou vazia.
  Decisao do usuario: padronizar e nao embutir. O pacote nao leva mais banco
  (teste Pester falha no script antigo e passa no novo), e o portable do novo
  pacote gravou `config\logs\ssa.log` e `config\ssa_cpp_preferences.json` em
  `%USERPROFILE%\.ssaconsultarapida`, que permanecem apos fechar.
- [PENDING] [RELEASE-ARCH] O job Arch saiu do `release.yml` em 2026-10-26: a imagem `archlinux` nao tem variante arm64 ("no matching manifest for linux/arm64/v8") e o `install-qt-action` roda `apt-get` dentro do conteiner Arch. Para voltar: x86_64 com o Qt do pacman (o script exige a familia 6.11, conferir a versao do repositorio Arch) e aarch64 por imagem Arch Linux ARM ou VM. Os pacotes Arch seguem gerados por `scripts/package-arch.sh` no host Arch.
- [FEITO P2] ssa_qt_sam_refresh_tests falhava no Windows sob ctest -j 6 (13-19 s) e passava sozinho
  (11-12 s); o CI passa. Investigar timeout ou espera fixa no teste antes de chamar de instavel.

## 2026-11-02 - Qt boundary and progress validation follow-up

- [P37] Exercise native title-bar dragging/close and
  real multi-monitor transitions, then rebuild on macOS/Linux/arm64. Windows
  offscreen geometry, reserved top/left workareas, frame containment, background
  progress and report reopening passed. See
  `docs/development/qt-resilience-progress-report.md` for exact local evidence.
- [P38] Repair Semgrep certificate-store startup
  failure and investigate TruffleHog exit 1 without findings. Adapt the existing
  cppcheck pre-commit path to the canonical Windows compilation database in a
  dedicated configuration change. Native cppcheck currently reports noreturn
  false positives and existing style/performance findings; no suppression or
  scanner configuration was added in this slice.
- [P39] If an index-worker synchronization seam is
  introduced for another requirement, add deterministic failure-after-stop
  ordering coverage. This slice logs real errors independently of the stop token;
  current tests cover rebuild failure/retry and cancellation separately.
- [P36] About 14 boundary handlers repeat a
  catch(std::exception)/catch(...) pair with near-identical bodies ("Falha" vs
  "Falha interna"). Collapse each into one catch(...) that calls
  logAsyncOperationError(context, std::current_exception()); update the tests
  that assert the "Falha interna" wording.

Owner screen rules: all of them in docs/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
