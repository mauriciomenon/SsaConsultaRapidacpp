# Handoff (atualizado 2026-12-03), branch `dev` (criada da master 54fd883 com autorizacao do dono)

Nota 2026-12-15: o titulo acima e de 2026-12-03 e fica como registro; o ramo atual e `v0.9.112-dev` e vale a secao
ESTADO do topo. Este arquivo guarda so o estado corrente; a fila esta em `RECOVERY_BACKLOG.md` e o detalhe da rodada em
`ROUND_STATUS.md`.

Nota 2026-12-17: o ramo atual e `v0.9.113-dev`; o mapa "Onde ler" abaixo diz o que cada arquivo guarda (regra do dono
de 2026-12-17).

Nota 2026-12-20: o ramo atual e `v0.9.115-dev` (PR #24); vale a secao ESTADO do topo.

Nota 2026-12-21 05h50: release 0.9.115 publicado (resultado em `docs/release-notes-v0.9.115.md`); o ramo atual e
`v0.9.116-dev`, aberto sem comecar; a proxima sessao comeca pela fila "INICIO DA 0.9.116" logo abaixo.

Nota 2026-12-22 22h2x: dono "arrumar" (a fila abaixo comecou). Antes dela, P199: o CodeQL agendado falhava desde
07/12 por falta de disco no runner; correcao no `.github/workflows/codeql.yml`, prova por execucao manual (backlog).
O CI do `master` no `36c5b848` passou inteiro (job windows inclusive, 21/12 06h05).

Nota 2026-12-22 23h3x: da fila abaixo, (1) P198 (2) FEITO, (2) P198 (4) FEITO no Linux (macOS sem acesso), (3) P84
medido (primeiro experimento), (4) P74 conferido por leitura e P118/P70 relidos no Python (resultados nas linhas do
backlog). Proximo: a verificacao por execucao da paridade com uma sessao Python, pelo plano
`docs/plans/2026-12-22-paridade-python-verificacao.md` (o dono reinicia o PC antes).

Nota 2026-12-24: revisao de codigo pedida pelo dono em 2026-12-23, em dois lotes; fonte
`docs/plans/2026-12-23-revisao-codigo.md` (P200 do backlog; tambem P201 e P202). O dono respondeu "continue, pode fazer"
ao relatorio (12h4x): commit e push dos dois lotes (18 commits depois do `83d52b6b`); P70, P74 e P118 fechados sem rodar
o Python e sem mudar o C++ (medidas e motivo na secao 10 de `docs/plans/2026-12-22-paridade-python-verificacao.md`).
Proximo, em ordem: (1) terceiro lote, os itens da secao 4 daquele documento que tem um conserto so; (2) P203: a janela
de detalhes mostrar as relacoes que so o relatorio do SAM traz, com questionario de tela antes; (3) P131: plano e
questionario de tela para gerar sozinho os relatorios do SAM. Os outros itens da secao 4 esperam o dono.

Nota 2026-12-25 00h1x: o ponto de entrega do ramo `v0.9.116-dev` e a release 0.9.116 (ordem do dono de 2026-12-24
~23h50); vale a secao ESTADO de 2026-12-25 logo abaixo, e a proxima sessao comeca pela lista "INICIO DA 0.9.117" dela.

## ESTADO 2026-12-25 00h1x (release 0.9.116; vale esta secao, a de 2026-12-24 17h4x abaixo fica como registro)
- Dono, 2026-12-24 ~23h4x, a pergunta "Posso mesclar o PR 25 na `master` e rodar `git push origin master` para igualar
  o GitLab, assim que o check `windows` passar?": "sim". ~23h50: "vamos caminhar a um ponto de entrega definido em
  release ok, ao final ter uma compilacao final release tag handoff docs mds atualziados etc. comece imediatamente
  atualziando handoff e mds por causa do tamanho do contexto, ja em 86%". Leitura do Claude: fechar este ramo com a
  release 0.9.116. Na mesma mensagem ele mostrou o `glab` do Windows com login feito (16h12).
- Feito: commit `release: 0.9.116` (secao 0.9.116 do `CHANGELOG.md` e `docs/release-notes-v0.9.116.md`); so muda
  documento, o codigo e o do `7e305b59`. Checks do PR 25 no `7e305b59`, lidos as 00h11: `linux`, `macos`, os dois
  `sam-tabs`, CodeQL e os rapidos passaram, `windows` ainda rodando, "DeepSource: C & C++" falhou sem ser lido. O
  pacote do `7e305b59` (sem testes) abriu numa copia do banco e nao tem dado pessoal (`ROUND_STATUS.md`, secao de
  2026-12-25).
- Proximo, em ordem (rito em `docs/development/build-run-test.md`, "Release (tag)"): (1) CI do PR 25 verde no commit
  de release; (2) merge do PR 25 com commit de merge (o repositorio nao aceita squash) e `master` igual no GitHub e no
  GitLab; (3) tag `v0.9.116` no commit de merge; (4) pacotes locais na tag: `scripts\package-windows.ps1 -Release
  -Version 0.9.116` e, no clone WSL, `scripts/package-debian.sh --release --version 0.9.116 --skip-tests` com
  `QT_DIR=$HOME/6.12.1/gcc_64`; (5) abrir o pacote numa copia do banco (nenhuma linha `database is locked` nem
  `Activity analytics unavailable` no log) e varrer os pacotes (caminho com usuario, e-mail, nome da maquina); (6)
  push da tag e `gh release create v0.9.116` com zip, instalador, `.deb` e `SHA256SUMS`; (7) secao "Resultado do
  release 0.9.116" nas notas da versao. macOS e arm64 (`release.yml`) continuam segurados.
- INICIO DA 0.9.117 (ramo `v0.9.117-dev`, que so abre com ordem do dono, depois do release): (1) P205, tempo por slot
  dos testes mais lentos (`ssa_qml_help_about_tests` leva de 414 s a 605 s, metade da suite); (2) P202 e P207 em
  janela real; (3) P203 e P131, plano e questionario de tela; (4) resto do P194: as esperas fixas dos testes e o
  limite fixo de 60 s do `ssa_qt_presentation_tests` (33 s com fator 1,3); (5) outras esperas `QTRY` por um valor que
  o objeto ja tem (armadilha (i) abaixo); (6) os itens da secao 4 de `docs/plans/2026-12-23-revisao-codigo.md` que
  esperam o dono; (7) "DeepSource: C & C++" do PR 25, nao lido (so no painel, com o login do dono).

## ESTADO 2026-12-24 17h4x (vale esta secao; a de 15h2x abaixo fica como registro)
- Quarto lote em 4 commits de codigo: `3e475f3d` (o teste do SAM registra `ActionButton`), `cdb592eb` (P194),
  `ec7749fd` e `772d4bb3` (P204). O que cada um muda e o que foi medido: linhas P204, P194 e P202 do backlog.
- Rodou sobre esse codigo: suite completa (660 testes, nenhum falhou, 3 pulados, 1558 s, tomada), `all_qmllint`,
  cppcheck, jscpd, semgrep e o teste UNC. Nao rodou: `release`, pacote, janela real, Linux, macOS, bateria.
- Textos de tela do P204 em reserva (nenhum pedido pelo dono): "Ignorado", "Importacao parcial concluida" e a frase da
  SSA aberta mais nova que STE/SCA. O dono responde no questionario de
  `Downloads\Temp\revisao_2026-12-23\lote4\questionario\questionario.html`; as tres escolhas estao no `772d4bb3`.
- Ficou de fora do P204, a decidir com o dono: os avisos repetidos na tabela, em "Erros e avisos" e no log; a barra de
  estado que ainda diz "com avisos" quando ha planilha ignorada.
- Proximo, em ordem: (1) push e clones locais; (2) portatil em `binarios_recentes`; (3) PR para a `master` e resposta
  a cada comentario; (4) Codex sobre o diff; (5) capturas do item 31; (6) P202 em janela real; (7) P203 e P131, plano e
  questionario de tela.
- Armadilhas novas: (a) o teste que mede a velocidade da maquina e o `ssa_qml_workflow_progress_dialog_tests`
  (`scripts/lib/host_load.ps1`): se ele falha o runner para antes da suite (rodar com `-SpeedPercent 100` para ver os
  outros), e um slot novo nele alonga a referencia; (b) captura de tela logo depois de trocar o tema pega os botoes no
  meio da troca de cor (`ActionButton.qml`, `Behavior on color`): esperar a cor final antes do `grabWindow`; (c) captura
  logo depois de a janela de resultado aparecer pega a barra de rolagem da tabela ainda a vista (o estilo Fusion leva
  450 ms + 200 ms para tira-la): esperar as barras assentarem, como o teste faz (P206).
- Nota 18h1x, dono (palavra por palavra nas linhas P205 e no handoff do agente): os textos de tela do P204 ficam como
  estao ("tudo bem, agradeco por avisar"); "mais trade temos que fazer a mesma otimizacao nos testes" virou o P205; ele
  fica fora por umas 3 h com tela, build e testes liberados. Merge, tag e release continuam so com ordem dele.
- Nota 19h4x: sobre o `c1121ce0` ha 4 commits de codigo: `cdbf1cbe`, `faa373f7`, `d4f13e42` (P204: a importacao de mais
  de 64 arquivos, gravada em lotes, conta a SSA uma vez e diz a situacao que vale no fim) e `b5906fb8` (P207: o nome da
  aba "Consulta" na cor e na fonte do tema; achado do Claude, nao pedido pelo dono). Suite completa sobre o `b5906fb8`:
  664 testes, nenhum falhou, 3 pulados, 1172 s. Detalhe e a terceira revisao externa (4 pontos, corrigidos no commit
  seguinte): `ROUND_STATUS.md`, nota 19h4x, e linhas P204 e P207 do backlog.
- Proximo, em ordem (troca a lista acima): (1) PR para a `master` e resposta a cada comentario; (2) portatil em
  `binarios_recentes`; (3) P202 e P207 em janela real; (4) P205: tempo por slot dos testes mais lentos
  (`ssa_qml_help_about_tests` leva de 448 s a 605 s, metade da suite); (5) P203 e P131, plano e questionario de tela.
- Armadilhas novas: (d) `importExternalFiles` com mais de 64 arquivos roda em lotes, cada um com resolve, gravacao e
  commit proprios, e soma os resumos: o que vale "por rodada" precisa ser tratado na soma, nao dentro do lote; (e)
  teste que escreve no banco logo depois de uma importacao precisa de `sqlite3_busy_timeout`: a reconstrucao do indice
  de busca le o banco em segundo plano; (f) o teste das abas do SAM carrega `SamTabBar.qml` das fontes e, sem
  `QT_QPA_FONTDIR=C:/Windows/Fonts`, a captura sem janela desenha caixas no lugar das letras.
- Nota 20h4x: mais 3 commits: `9fcc330a` (P204, terceira revisao externa: as SSAs repetidas saem na soma dos lotes, a
  lista de uma gravacao volta ao limite de 20, o log nao repete a linha do mesmo par), `0726490d` (P207: teste do
  tamanho de fonte da aba "Consulta") e `5da16712` (P204, quarta leitura: teste do limite de 20 numa gravacao so).
  Suite completa sobre o `0726490d`: 667 testes, nenhum falhou, 3 pulados, 1019 s; nivel rapido sobre o `5da16712`:
  661 testes, nenhum falhou. A quarta leitura nao achou defeito no codigo. Detalhe: `ROUND_STATUS.md`, nota 20h4x, e
  linhas P204 e P207 do backlog.
- Armadilhas novas: (g) reimportar os MESMOS arquivos numa porta criada com `consolidateSources = false` so retoma a
  consolidacao e nao le linha nenhuma (resumo vazio): teste que importa duas vezes usa a porta padrao; (h) teste que
  ja passa antes da correcao nao prova a correcao: tirar de proposito a linha corrigida, ver o teste falhar e repor.
- Nota 23h0x: PR 25 aberto as 20h40 (`v0.9.116-dev` para a `master`). No `6498a743` o job `windows` falhou em 1 teste
  e "DeepSource: C & C++" falhou sem ser lido; o resto passou. Os 8 comentarios dos robos foram conferidos no codigo:
  5 procedem (`6e01a540`, `ed78e8b8`, `b92d912d`), 3 nao. O teste do `windows` tinha uma espera que ja nascia
  verdadeira; corrigido no `5dd0f958` (uma espera a mais, nenhum assert mudou; escolha do Claude). Detalhe:
  `ROUND_STATUS.md`, nota 23h0x, e linhas P204 e P194 do backlog.
- Dono, 22h4x: "crie pontos de entrega, estabilizacoes que chegam ao main, releases quando valer. nao saia alterando
  tudo ad infinitum sem commit push pr e politicas de branch,". Leitura do Claude: fechar este ramo antes de abrir
  trabalho novo. Proximo, em ordem (troca as listas acima): (1) push e respostas aos 8 comentarios do PR 25; (2) merge
  na `master` com o `windows` verde e a ordem do dono para `git push origin master`; (3) portatil do commit final em
  `binarios_recentes`; (4) release 0.9.116 quando o dono mandar; (5) o resto (P202 e P207 em janela real, P205, P203,
  P131) num ramo novo `v0.9.117-dev`, depois do merge.
- Armadilhas novas: (i) uma espera `QTRY_COMPARE` por um valor que o objeto ja tem nao espera nada: antes de ler um
  arquivo salvo em segundo plano, esperar um valor que so o salvamento novo traz; (j) a suite completa com a maquina
  carregada por outra sessao segura a trava de build por mais de uma hora e para testes por tempo: ver a CPU e os
  processos antes de comecar (`Get-Process` ordenado por CPU) e avisar a sessao dona, sem parar processo dos outros.

## ESTADO 2026-12-24 15h2x (registro; vale a secao de 17h4x acima)
- Ordens do dono de hoje: 12h57, compilar, testar e usar a tela sem perguntar, com relatorio so quando ele pedir; 14h43,
  commit e push ja, PR do ramo para a `master` "quando achar adequado", sempre um portatil em
  `%USERPROFILE%\Downloads\Temp\binarios_recentes` alem do `dist`, GitHub, GitLab e os clones locais sempre iguais;
  15h19, "liberado fazer". Merge, tag e release continuam so com ordem dele.
- Terceiro lote da revisao (P200) em 8 commits, `b1a5dc35` a `c042a959`: 15 dos 31 itens da secao 4 de
  `docs/plans/2026-12-23-revisao-codigo.md`; o que mudou e a validacao, na secao 8 dele.
- Falta sobre o codigo final: build, nivel rapido, `all_qmllint`, os 7 lentos, `semgrep`, janela real, `release`,
  Linux e macOS. Antes dos ultimos ajustes o build passou (0 erro, 0 aviso) e o nivel rapido parou em 639 de 648, com 3
  falhas.
- NOVO, dono 15h2x: a importacao de 178 arquivos dele gravou tudo e mesmo assim aparece como "Falha ao importar
  arquivos", com 30 linhas de "Erro" ("esse monte de erro e isso aqui nao ta legal nao"). Causas lidas no codigo e
  recomendacao: P204 do backlog.
- Limite de tempo dos testes (P194; dono 15h20: "a gente ja tinha trabalhado nisso nao?"): sim, em 14, 17 e 21/12.
  Ficaram de fora o limite de 60 s de `cmake/RunHermeticGuiSmoke.cmake`, que derrubou 2 dos 3 testes, e o nivel rapido
  inteiro, que nao mede a velocidade. Entra nesta rodada, sem aumentar tempo fixo.
- Proximo, em ordem: (1) build e testes do codigo final; (2) P204; (3) os limites do P194; (4) portatil; (5) PR e
  resposta a cada comentario; (6) P202 em janela real; (7) P203 e P131, plano e questionario de tela.
- Armadilhas: na bateria com a CPU ocupada um teste de tela leva mais de 5 vezes o tempo normal: ler a linha `Maquina:`
  do log antes de concluir. O `ssa_qml_sam_tabs_tests` nao terminou em 120 s nessa rodada, causa nao provada (P202).

## INICIO DA 0.9.116 (dono 2026-12-21 03h3x: "deixar para a 116 anotado ... isso tb fica no inicio da 116")
Fila, nesta ordem, para o comeco do ramo `v0.9.116-dev` (criado depois do release 0.9.115, sem comecar):
1. P198 (2): sobras do corte de testes de 2026-11-09 (`de03518d`): dois ganchos de teste sem chamador
   (`setRegistrationFailure`, `recordTrackedStopFailure`), a variavel `SSA_TEST_IGNORE_SIGTERM` lida e nunca
   definida, dois blocos `#ifndef Q_OS_WIN` vazios em `tests/integration/SamRefreshWorkflowTests.cpp`.
   Recomendacao: trazer de volta os 2 testes cortados.
2. P198 (4): conferir no Linux e no macOS se o teste novo do P198 pega o codigo antigo (passo a passo no backlog).
3. P84: medir a importacao do `b82904f` contra o HEAD nas mesmas 60 planilhas. Exige compilar em Release o
   `b82904f`, exportado com `git archive` para `Downloads\Temp\p84_<data>\`, e tambem o HEAD.
4. Depois: P74 (destrutor do `MainViewModel`, `src/presentation/MainViewModel.cpp:170` `tabs_.clear()`) e P118/P70
   (releitura do Python).
Tambem no backlog, sem ordem do dono: P198 (3) (4 clones antigos no teste do SAM).

## ESTADO 2026-12-21 02h50 (vale por cima das secoes de baixo)
- P194 commitado em `27269e2f`: o fixture do advanced_popup desistia da carga do QML com erro vazio e nao mostrava a
  janela; as 38 esperas de carga do QML seguem `ssa::tests::qmlLoadWaitMs()`. Local: 8 testes da area e 20 de 20 do
  advanced_popup. Falta o job windows do CI.
- P198 (novo, linha no backlog): desligamento forcado matava com 500 ms de graca o processo do SAM que acabava de
  abrir; correcao em `src/platform/SupervisedProcess.cpp` (a graca para quando o desligamento forcado e pedido) com
  teste novo que segura o start admitido. Achado inerte junto (ganchos de
  teste sem chamador, sobra do corte `de03518d`): recomendacao no P198 (2).
- Nota 2026-12-21 03h2x (dono: "anotar para verificar no linux e mac"): conferir no Linux e no macOS se o teste novo
  do P198 pega o codigo antigo (passo a passo no P198 (4) do backlog). No Windows ele pega sempre.
- Armadilha: o PC reiniciou as 01h30 (instaladores do VS e do Qt abertos pelo dono); conferir Qt 6.12.1 e o
  compilador do `CMakeCache.txt` antes do build depois de um reinicio.

## ESTADO 2026-12-20 21h40 (vale por cima das secoes de baixo)
- Ramo `v0.9.115-dev`, publicado ate `ac08c546`; PR #24 aberta (merge so com ordem do dono). Feito desde a secao de
  baixo: P157 (9) e (13) (`afeb7687`: renomear e apagar tema do usuario, altura da faixa de baixo, ordenacao da tabela,
  fonte "Muito grande"), P151 (26) (`0a78201e`: gravacao final das preferencias que falha espera o usuario), P191
  (relacoes religadas no banco real, linha P191 do backlog). Detalhe em `ROUND_STATUS.md` secao 2026-12-20 21h40.
- CI do `ac08c546`: windows falhou no slot do P194 (terceira vez; nota de 2026-12-20 no P194).
- Proximo: P194, P84, P74, P118 e P70.
- Armadilhas medidas nesta rodada:
  - "Reimportar tudo" (`--force-rescan`) refaz `ssa_table` e muda o `id` interno de 650 linhas (copia do banco,
    2026-12-20). Para religar relacoes sem tocar nas SSAs: guardar o relatorio em `docs_entrada` e rodar
    `--incremental-rescan`.
  - `scripts/lazy_scripts/build-windows.ps1 -Preset release` falha numa pasta `rel` nova (configure sem o shell do VS:
    `gdi32.lib`); `scripts/build-windows.ps1` entra no shell do VS e compila.
  - O winget atualiza o Windows SDK sozinho (2026-12-20 04h22, `winsdksetup` filho de `winget.exe`) e derruba um
    build no meio; esperar o instalador terminar e compilar de novo.
  - jscpd 5.4.4 grava a baseline na versao 2; uma baseline velha (versao 1) acusa clones antigos como novos. Conferir
    com `--baseline-from-ref HEAD` antes de refazer `.git/jscpd-baseline.json`.

## ESTADO 2026-12-18 23h20
- Ramo `v0.9.115-dev` (versao 0.9.115). `v0.9.114-dev` apagado. Detalhe em `ROUND_STATUS.md` secao 23h20.

## ESTADO 2026-12-18 22h20
- 0.9.114 publicada (tag `v0.9.114` -> `15cea080`, GitHub Latest). Resultado em `docs/release-notes-v0.9.114.md`.

## ESTADO 2026-12-18 20h00
- Ramo `v0.9.114-dev`. 0.9.113 publicada (tag `v0.9.113` -> `c37f6664`).
- 0.9.114 urgente em andamento: redimensionar coluna pelo titulo e larguras padrao das colunas novas (P188 do
  `RECOVERY_BACKLOG.md`, nota 2026-12-18 19h5x). Lentidao dos testes de tela: causa medida no P44.

## ESTADO 2026-12-18 13h00
- Dono 12h5x: "assim que fechar esse release/tag vai criar um branch para o novo, remover o velho e anotar
  que a questao de 2.b de lentidao em um agente especifico em paralelo" (2.b = teste de Esc em Preferencias;
  2.c = testes lentos de tela presos com CPU 100%).
- Dono 12h4x (commit no Sobre x nome do arquivo): Sobre e nomes dos pacotes usam o commit abreviado do git
  (`git rev-parse --short`); antes 40 caracteres no Sobre e 12 no nome.
- Publicado ate `794fffea`. Pacote Debian v0.9.112 feito no WSL (`/tmp` no disco por `unshare -m`).

## ESTADO 2026-12-18 10h45
- Release 0.9.113 (dono 10h4x, "a. sim"): fecha com a tela do P191; P157 e P181 (5) na 0.9.114; merge e tag com
  ordem do dono.
- Proximo, em ordem: compilar e testar a correcao "Reimportar tudo" x "Substituir relacoes" (working tree);
  tela do P191 pelo agy (`.clawness/work/agy_p191_2026-12-18.md` + previa por tipo e trava do banco); suite;
  pacotes Windows e Debian; captura no tema do dono.
- Documentacao: o dono quer docs curtas; docs de desenvolvimento saem do repositorio online (plano das 10h25,
  ainda sem aplicar); nao reescrever o historico.

## ESTADO 2026-12-18 10h10 (acrescentado; vale por cima das secoes de baixo)
- Publicado ate `70b861d1`; local a publicar: `d8b4782e` e o commit de documentacao desta secao.
  - `0e08a2b7`: decisoes do dono das 06h (dica com largura unica de 520 px e quebra entre palavras, espera unica de
    400 ms, `implicitHeight` inerte fora do Main.qml, seta do FilterNameBox), cabecalhos e titulo da lista do card de
    etapa por teclado e leitor de tela (cubic), teste da trava de processo morto (P185).
  - `d281d234` + `9efa5357`: P181 (3), ordem das linhas "Por coluna" e dos quadros "Avancados" escolhida em
    Preferencias > Filtros avancados com a linha da Tabela (`OrderableListRow.qml`).
  - `70b861d1`: P191 parte C++ (`ImportDerivationsRequest::mode` Add/PreviewReplace/Replace; "Importar derivadas"
    guarda o arquivo em docs_entrada; `app/DerivadasPortFactory` compartilhado por desktop e CLI). A tela de
    "Resolucao de problemas" ainda falta (pedido ao agy pronto em `.clawness/work/agy_p191_2026-12-18.md`).
  - `d8b4782e`: P193 (filtro aplicado so com borda de 2 px; contraste >= 3:1 nos 39 temas, ayu-light ajustado), P181
    (2) ("Linhas por pagina" na linha da pesquisa da Tabela) e (4) ("Compacto (auto)").
- Testes: suite inteira 635/635 as 10h01 (2 pulados de sempre). PR #22 com 0 de 18 conversas do cubic abertas.
- Achado (copia do banco real, prova pelo CLI): o relatorio de relacoes de 16/12 tem 153 relacoes, todas ativas; 6.317
  arestas de relatorios antigos estao desligadas pela regra antiga (antes do P189 d) e 2.278 relacoes sairam do grafo.
  Decisao do dono na lista de perguntas de 2026-12-18 09h40 (item 1).
- Abertos de hoje: tela do P191; P181 (5); resto do P157; questionarios (lote 3, X3, 16 de 15/12); captura do P193 no
  tema do dono; medir no pacote a abertura de Preferencias > Filtros avancados (85 linhas levam 12,3 s no teste em
  Debug).

## ESTADO 2026-12-18 04h30 (acrescentado; vale junto com a secao de 02h40 logo abaixo)
- Publicados ate `ad07d307`: `0b7b45a2` (o teste das Preferencias pega as linhas da lista por `itemAtIndex`; o CI do
  Windows de `4f604364` falhou nele) e `ad07d307` (P190 (6) lote 2). Locais, a publicar: `5a92a0ab` (nome de tema seu
  limitado a 40 caracteres, nao 40 bytes; teste `user_theme_name_limit_counts_characters_not_bytes`) e `5e248274`
  (P190 (6) lote 3).
- P190 (6): os tres lotes deram nome a cerca de 190 numeros soltos do QML sem mudar valor (planos de Codex, pi, omp e
  subagente; aplicados pelo agy; validados de novo pelos externos; suite inteira 623/623 em cada lote; detalhes em
  0 px). Achados para o dono no `RECOVERY_BACKLOG.md` (P190).
- CI de `ad07d307` verde nos 3 sistemas (o Windows inclusive, com o teste das Preferencias corrigido).

## ESTADO 2026-12-18 02h40 (acrescentado; vale junto com as secoes de 00h05, 22h40, 21h55 e 21h00)
- Publicados: `0e113992` (o CI do macOS de `8e3b73e5` falhou so no reviewdog do clazy: a tabela de colunas era um
  `std::string` global e a linha dela mudou no P195; agora `columnDefs()` e `originalValuesColumn()` sao static local
  de funcao) e `4f604364` (P190 (3) a (6), feitos pelo agy e revisados: foco do filtro por coluna com
  `ensurePolished()`; colunas da lista do card de etapa no x do titulo; linha entre linhas no pe, sem `contentY`, em 3
  listas; numeros soltos citados pela revisao com nome e 7 tokens novos no `Theme`; a regra dos controles compactos
  das Analises estava em 2 arquivos e virou uma). Testes: suite inteira 622/623; a falha era o teste novo de
  `tst_PreferencesLook.qml` lendo uma linha que a lista ainda criava (agora espera com `tryVerify`) e passou sozinho.
- Regra do item 11 (detalhes do modo normal congelados): a cena de detalhes de 2026-12-09 renderizada com o QML de
  `8e3b73e5` e de `4f604364` (offscreen, tema catppuccin, claro e escuro, 6 tamanhos): 26 imagens, todas iguais
  (0 px), as 12 `detalhes_normal_*` inclusive. Pacote de `4f604364` gerado as 02h48 (`-SkipTests`, a suite ja tinha
  rodado) e o portatil copiado para `binarios_recentes` com hash igual.
- Aberto do P190: (1) legenda e exportacao sem limite; o resto dos 98 numeros soltos (inventario por ferramenta);
  `scrollToBottom` sem chamador; timer do filtro de colunas durante um arraste. P192 espera o dono.

## ESTADO 2026-12-18 00h05 (acrescentado; vale junto com as secoes de 22h40, 21h55 e 21h00)
- Dono 2026-12-17 22h4x: "1. b 2.sim 3,nao mexe". Publicados: `628cec41` (P196: "em desvio" so com
  `situacao_de_desvio`; linha "N com execucao parcial" no card Programacao) e `e07c3c31` (P195: coluna calculada
  `acao_pendente` "Acao pendente", card avancado e macro "Precisa de acao", contrato `sam-ssa-analytics.md` 10.8;
  P197: tempos em texto ordenados por minutos, `domain/SamDuration.h` + funcao SQL `ssa_duration_minutes`; listas do
  "Status prazo" num lugar so em `ActivityAnalyticsTypes.h`). Testes: rapida 616/616; 8 lentos de tela passaram
  (o `advanced_popup` depois de corrigir uma espera do teste: com 17 cards esconder um nao muda a altura).
- O CSV continua com o nome curto das colunas (dono "3,nao mexe").
- BUILD_LOCK dividida com o mdb2sql (release 1.5.5): houve corrida as 23:50:51; agora quem escreve relê o arquivo e
  desiste se o texto nao for o seu.
- Proximo: pacote de `e07c3c31` (rodando 00h01); agy com P190 (4) e (5) (`.clawness/work/agy_p190_2026-12-18.md`,
  fora do Git); P192 tem o levantamento das 7 dicas de texto longo para o dono decidir a largura.

## ESTADO 2026-12-17 22h40 (acrescentado; vale junto com as secoes de 21h55 e 21h00)
- Publicados depois de 21h55: `c91d4ed5` (P194 nos testes + registro do `AppMenu` nos dois testes de Analises que o
  `24bb0aeb` quebrou: `ssa_qml_activity_analytics_tests` e `_window_tests`), `1f1f5c35` (dica da descricao fora da
  lista do card de etapa), `f5e0ec24` (nome curto no titulo de mais 13 colunas; o antigo vira o nome inteiro),
  `000e34f6` (ordenacao: vazios no fim nos dois sentidos com `NULLS LAST`, desempate pelo numero da SSA, 8 colunas de
  numero guardado como texto ordenadas pelo valor). Testes: suite rapida e os 8 testes lentos de tela passaram.
- Abertos: P195 (macro "precisa de acao"), P196 ("em desvio" conta espera de parcial), P197 (colunas de tempo em
  texto), e a pergunta do CSV (nome curto ou inteiro no titulo do CSV exportado).

## ESTADO 2026-12-17 21h55 (acrescentado; vale junto com a secao de 21h00 logo abaixo)
- P194 (espera da janela nos testes de tela pela velocidade medida, `tests/smoke/MeasuredWait.h`) e a dica da descricao
  tirada da lista do card de etapa (ordem do dono 21h3x) vao no commit seguinte, depois dos testes lentos da area.
- Perguntas abertas ao dono, com as contagens do banco dele: P195 (macro "tudo que precisa de acao": filtro de
  situacao ou coluna "Acao pendente") e P196 ("em desvio" do card Programacao conta 2020 SSAs que esperam depois de
  execucao parcial, nao desvio de programacao).

## ESTADO 2026-12-17 21h00 (acrescentado; substitui a "Proxima acao" das secoes de 17h20 e 17h35)
- Lote 2 dos menus publicado em `24bb0aeb` (GitLab = GitHub): nomes de importacao novos com confirmacao no
  "Reimportar tudo", importacao so no menu Importacao, confirmacao no "Compactar banco", "Cancelar tudo", menu SAM
  sem a caixa de atualizacao automatica, sem "Salvar preferencias", `AppMenu.qml` em todos os menus. Testes: suite
  rapida 611/611 (duas vezes), `frozen_search`, `advanced_popup`, `analytics_charts` e `help_about` passaram.
  Submenu so abre pelo item dele no menu pai aberto (`popup()` no submenu sozinho nao abre): os testes usam isso.
  Pacote de `24bb0aeb` gerado; portatil em
  `Downloads\Temp\binarios_recentes\ssa_consulta_rapida_cpp-0.9.113-24bb0aeb657f-windows-amd64-msvc.exe`.
- Textos das confirmacoes trocados pelo Claude (o do agy repetia "le de novo"); ajuda `resources/help/03-importar.txt`
  com os nomes novos.
- CI do Windows de `dcac3fc1` falhou por espera fixa de 1 s para a janela aparecer: P194.
- Proximo: P193 e P191 (mock novo seguindo as decisoes de 17h35), P192, P190, P194.

## ESTADO 2026-12-17 17h35 (acrescentado; vale junto com a secao de 17h20 logo abaixo)
- O dono respondeu o questionario de 17h0x e reprovou os dois itens. Texto inteiro dele e as decisoes:
  `RECOVERY_BACKLOG.md` P193 (filtro aplicado) e a nota de 17h2x do P191 (parte "Resolucao de problemas"). Ordem dele
  as 17h3x: "nao e para resolver e para colocar no handoff". Nada foi mudado no codigo por causa dessas respostas.
- Filtro aplicado (P193): decisao do dono, so a borda de destaque. Antes de mostrar de novo: imagem no tema dele
  (`kanagawa-dragon`, nao o `ssa-dark` padrao), letra de cada opcao dentro do quadro, contraste medido em todos os
  temas, e o foco diferente do aplicado (no `kanagawa-dragon` `accent` = `accentStrong` = `#8ba4b0`).
- Parte de Preferencias > Outros (P191): o nome e "Resolucao de problemas"; "Contar referencias orfas" fica so no
  menu; botoes de acao do programa com rotulo curto; frase de ajuda so como dica de mouse; sem paragrafo embaixo do
  titulo; pasta pelo nome do disco (`docs_entrada`). O mock reprovado fica em
  `Downloads\Temp\mock_ultimo_recurso_2026-12-17\ultimo_recurso.png` so como exemplo do que nao fazer.
- Proxima acao continua a da secao de 17h20 (testes do lote 2 dos menus); depois, mock novo do P191 e do P193
  seguindo as decisoes acima, num questionario com imagem do programa de verdade no tema do dono.

## ESTADO 2026-12-17 17h20 (acrescentado; vale esta secao, as de 11h25 e 08h46 ficam como registro)
- Publicado ate `9a3b27c9` (GitLab = GitHub; PR #22 `v0.9.113-dev` -> `master` aberta, sem merge). Pacote de
  `abd7698f` gerado e copiado para `Downloads\Temp\binarios_recentes\ssa_consulta_rapida_cpp-0.9.113-abd7698ff6e0-
  windows-amd64-msvc.exe`. Suite completa no codigo do pacote: 618/618; `test-windows.ps1 -Quick`: 611/611 em 151 s.
- NO WORKING TREE, SEM BUILD E SEM COMMIT: o lote 2 das telas (menus do P189: `AppMenu.qml` com a largura do maior
  item ate metade da janela em todos os menus; Importacao "Importar planilhas novas" e "Reimportar tudo (recria o
  banco)" com confirmacao; Manutencao sem as copias de Importacao, "Compactar banco" com confirmacao, "Cancelar tudo";
  SAM sem a caixa de "Atualizacao automatica" e "Atualizar agora (desligado em Preferencias > SAM)"; Filtros e botao
  Filtros sem "Salvar preferencias"; `tst_AppMenu.qml` e um slot novo no `HelpAboutQmlTest.cpp`). O
  `FilterNameBox.qml` (filtro aplicado) ficou como no HEAD: espera a resposta do dono no questionario.
- Proxima acao: terminar os testes existentes que o lote 2 quebra (ordem do dono, escopo aprovado): em
  `tests/smoke/HelpAboutQmlTest.cpp` o slot `check_menu_entry_box_sits_inside_the_row_after_the_text` (usa
  `samAutoRefreshMenuItem`, que saiu: trocar para `mainLayoutTodayItem` e medir o texto relativo ao proprio item) e o
  menu SAM esperado (`samEntry` -> `findChild("samMenu")`, textos sem "Atualizacao automatica", "Atualizar agora" com o
  aviso quando desligado); em `tests/smoke/FrozenSearchQmlTest.cpp` linhas 176-180, 661 e 694-704
  (`savePreferencesMenuItem` e `samAutoRefreshMenuItem` sairam; as 3 entradas da Manutencao sairam). Ja feitos no
  HelpAbout: rescanFull e compactar via dialogo de confirmacao, `savePreferences == nullptr`. Depois: build,
  `test-windows.ps1 -Quick`, os testes lentos de tela da area, commit, pacote, push.
- Perguntas abertas ao dono (questionario aberto no navegador dele:
  `Downloads\Temp\mock_ultimo_recurso_2026-12-17\questionario.html`): (1) filtro aplicado (a) como hoje, (b) so borda,
  (c) tinta clara + borda + texto claro (recomendacao (c)); (2) o mock da parte "Ultimo recurso" em Preferencias >
  Outros (Verificar travas, Substituir relacoes, Reimportar tudo, Compactar, Contar orfas).
- Depois: P191 (relacoes: copia de "Importar derivadas" para `docs_entrada\relacoes`, acao "Substituir relacoes",
  a parte "Ultimo recurso" com "Verificar travas"), P192 (dica de texto longo ocupando a janela inteira), P190
  (achados da revisao externa).

## ESTADO 2026-12-17 11h25 (acrescentado; vale esta secao junto com a de 08h46)
- Copias do jscpd feitas e publicadas (`714ccd58` a `8e30717e`); a 40 fica (motivo no plano). Proxima acao, ordem do
  dono de 11h1x: P182 e P183 (com imagens das escolhas visuais: duas linhas da Descricao, icones do navegador), mais
  coisas baratas (P184 "5. b", P181 (1)), compilar, gerar o pacote, depois seguir o plano (P181, P157, P143 N8).
- Telas: QML pelo agy, o Claude confere (regra do dono de 2026-12-09).
- Nota 13h3x: P182 (2), (3) e a largura do (1), P157 "Sem dados", P183, P184 e P181 (1) e (6) commitados (lista em
  `ROUND_STATUS.md`, nota da mesma hora); pacote, push e PR para o `master` com a sessao principal. Perguntas abertas
  ao dono no questionario `Downloads\Temp\questionario_p182_p183_2026-12-17\questionario.html`.

## ESTADO 2026-12-17 08h46 (acrescentado)
- Release 0.9.112 publicado: tag `v0.9.112`, merge da PR #19 = `1353d3b3`; resultado em `docs/release-notes-v0.9.112.md`.
  Ramos: so `master` e `v0.9.113-dev` (versao 0.9.113), iguais no GitLab e no GitHub. Nenhuma worktree.
- Proxima acao: as copias do jscpd pelo plano `docs/plans/2026-12-15-p166d-copias.md` (ordem do dono de 2026-12-14:
  primeira tarefa da 0.9.113), um commit por linha do plano, build e testes da area em cada um. Depois P182 (lista que
  abre ao clicar num card de etapa) e P183 (abrir a SSA no SAM pelo grafo de derivadas), pedidos do dono de
  2026-12-17, e P181 (Preferencias e ordem dos filtros); P157 e P143 N8 seguem na fila.
- Perguntas ao dono no comeco da sessao (regra: perguntas juntas no comeco): o "pior caso" das etapas sem regra de
  atraso escrita (P182 (3)); as duas linhas da Descricao na lista dos cards (P182 (1)) e as duas variantes do icone de
  navegador do grafo (P183), as duas em questionario com imagem; o texto do popup quando a busca nao tem linhas (P157).
- Antes de cada tag, pacote, merge ou push: `git status --short`; arquivo fora do Git bloqueia ate ser resolvido.

## Onde ler (o que cada arquivo guarda)

No comeco da sessao:
- `docs/handoff/handoff-atual.md` (este arquivo, versionado; Codex, agy e outros): estado corrente, proxima acao,
  perguntas abertas e este mapa. O Claude tem o mesmo em `.clawness/handoff.md` (fora do Git).
- `ROUND_STATUS.md`: estado do ramo, do release e do CI; o que a ultima versao trouxe e por que (para nao regredir).
- `RECOVERY_BACKLOG.md`: fila aberta. Ler o indice do topo (ID, status, inicio do texto) e a linha inteira so do item
  da vez; depois de mudar a tabela, `uv run --script scripts/checks/backlog_check.py --write-index`.
- `AGENTS.md` e `docs/development/agent-review-rules.md`: regras do projeto; o segundo tem as regras de revisao e o
  bloco `Review Summary`, obrigatorias.

So quando a tarefa pede:
- `docs/plans/2026-12-15-p166d-copias.md`: plano das copias do jscpd (proxima tarefa; nota 2026-12-18, revisao do
  cubic na PR #22: feito, `714ccd58` a `8e30717e` e a copia 40 em `34fe0846`; fica como referencia).
- `docs/plans/2026-12-16-complexidade-import.md`: plano da complexidade de `rescanInternal` e `importDiscoveredFiles`
  (P175).
- `docs/plans/2026-12-22-paridade-python-verificacao.md`: plano da verificacao da paridade rodando os dois programas
  (P70, P74, P118).
- `docs/plans/2026-12-23-revisao-codigo.md`: a revisao de codigo de 2026-12-23 e 2026-12-24 (P200): o que saiu e por
  que, defeitos corrigidos, mudancas de comportamento e os itens que esperam o dono. Ler antes de repor codigo tirado.
- `docs/development/ui-rules-checklist.md`: regras de tela do dono, com data; ler antes de mudar QML e rodar a secao 3.
- `docs/contracts/sam-ssa-analytics.md`: regras de negocio do SAM (o que cada card de etapa conta, prazos, R01-R12,
  classes de prazo 9.7).
- `docs/contracts/sqlite-schema.md`: esquema e contrato do banco; `docs/contracts/functional-coverage.md`: paridade
  com a GUI Python.
- `docs/development/windows-vm.md`: rotina do host Windows (pre-requisitos, dados, artefatos, limpeza).
- `docs/development/approved-test-removals.md`: remocoes de teste aprovadas pelo dono (a trava do CI le este arquivo);
  `docs/development/rules-history.md`: texto antigo de regras trocadas.
- `CHANGELOG.md` (152 KB: ler so a secao da versao) e `docs/release-notes-v0.9.112.md`: o que cada versao entregou e o
  resultado do ultimo release. Nota 2026-12-25: ha um arquivo de notas por versao; o da versao corrente e
  `docs/release-notes-v0.9.116.md`, e o resultado do release fica na ultima secao dele.
- `%USERPROFILE%\FERRAMENTAS.md`: ferramentas instaladas, versao e caminho;
  `%USERPROFILE%\git\.clawness\tools\trava_remocao_testes\TESTES.md`: regras de teste e de teste visual.

Historico (ninguem le no comeco; procurar ali um ID ou uma decisao antiga):
- `docs/backlog/concluidos.md`: itens concluidos, cada um com a nota do que entregou.
- `docs/backlog/historico/`: o backlog ate 2026-12-15 palavra por palavra (`backlog-ate-2026-12-15.md`), as linhas
  inteiras dos itens encurtados (`linhas-completas-2026-12-15.md`) e o manifesto da reorganizacao.
- `docs/handoff/historico/`: secoes antigas deste arquivo e do `ROUND_STATUS.md`, palavra por palavra.
- `docs/plans/`: planos antigos; `2026-11-04-control-list.md` (secoes B e D) e
  `2026-08-06-sam-ssa-analytics-alignment.md` (decisoes D-01 a D-16) foram varridos para o backlog em 2026-12-04
  (P151).

Secoes de 2026-12-14 16h05 a 2026-12-16 11h10, palavra por palavra:
`docs/handoff/historico/handoff-atual-2026-12-14-a-2026-12-16.md`.

Secoes anteriores (ate 2026-12-14), palavra por palavra: `docs/handoff/historico/handoff-atual-ate-2026-12-14.md`.
