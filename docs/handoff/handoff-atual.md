# Handoff (atualizado 2026-12-03), branch `dev` (criada da master 54fd883 com autorizacao do dono)

## ESTADO 2026-12-15 16h45 (acrescentado; vale esta secao)
- Foco so no Windows nesta versao (dono 16h0x: "ignore build debian").
- Hooks dos lotes 1-3 resolvidos (shellcheck, cppcheck, jscpd), P132 (f) instavel corrigido (trava no Windows) e testes
  do SAM 42/42. Estado e motivos em `ROUND_STATUS.md`, secao de 2026-12-15 16h45, e no `RECOVERY_BACKLOG.md` (P71, P132,
  P140, notas de 16h45). Proximo: commits, push, reorganizacao dos controles (decidida pelo dono).

## ESTADO 2026-12-15 15h55 (acrescentado; vale esta secao)
- Historico publicado reescrito (P176): GitLab = GitHub = `892e3ce2`; clones de outros hosts precisam de fetch e
  realinhamento. 0.9.112 nao publicada; PR #19 aberta.
- Lotes 1-3 da fila sem commit (hooks shellcheck, cppcheck e jscpd falharam); estado e ordem em `ROUND_STATUS.md`,
  secao de 2026-12-15 15h55, e no `RECOVERY_BACKLOG.md` (notas de 2026-12-15).

## ESTADO 2026-12-15 11h20 (acrescentado; vale esta secao)
- Ramo `v0.9.112-dev` (0.9.112), PR #19 aberta para o `master`; publicado ate `18f8e92f` (GitLab = GitHub).
- Estado e proximas acoes: `ROUND_STATUS.md`, secao de 2026-12-15 11h20; fila aberta: `RECOVERY_BACKLOG.md` P173 a P177.

## ESTADO 2026-12-14 16h05 (acrescentado; vale esta secao)
- Ramo `v0.9.112-dev` (0.9.112), aberto do `master` depois do merge da PR #18 (`201136a9`). Release 0.9.111 publicada
  (tag `v0.9.111` em `492fad11`).
- Estado do git, o que falta e a ordem das proximas acoes: `ROUND_STATUS.md`, secao de 2026-12-14 16h05.
- Ferramentas novas: `scripts/checks/trava_remocao_testes.py` (teste ou assert removido sem aprovacao falha; aprovacoes em
  `docs/development/approved-test-removals.md`); limite dos testes lentos em `tests/slow_gui_timeouts/` com o runner
  `scripts/lazy_scripts/test-windows.ps1`; pre-commit instalado neste clone (cppcheck e jscpd em todo commit; nota 2026-12-15: so nos commits que alteram
  arquivos C/C++, QML ou JS, pelos filtros `files:` do `.pre-commit-config.yaml`). Regras em
  `AGENTS.md`, secao "Testes".

## ESTADO 2026-12-13 21h45 (acrescentado; este arquivo estava parado desde 2026-12-04 16h46)
- Desde 2026-12-04: releases publicadas `v0.9.108` (`a83884c1`, PR 15 `interface-relatorios`),
  `v0.9.109` (`724eefd4`, PR 17 `pos-pr15`) e `v0.9.110` (`ec97b59f`, `pos-pr17` em `180977fd`). O
  status de cada sessao esta no `ROUND_STATUS.md` (secoes por data, a do topo vale); a fila e o
  `RECOVERY_BACKLOG.md` ("Lista integrada" de 2026-12-13 e a tabela "Fila aberta").
- Branch atual `pos-v0.9.110` (versao `0.9.111`), sem PR. Commits: `3baca979` (versao), `7e56f0a9`
  (docs da 0.9.110), `61212354` (organizacao dos docs da auditoria de 2026-12-11), publicados no
  GitHub e no GitLab.
- CI: o `ci` do push da 0.9.110 no `master` (run 48768143460) ficou vermelho no Linux e no macOS em
  `ssa_qml_activity_analytics_window_tests` e `ssa_qml_help_about_tests` (texto que nao cabia com as
  letras DejaVu). Corrigido no working tree deste branch, reproduzido no Windows com as fontes
  DejaVu do WSL; as capturas do Windows nao mudaram (hash).
- Revisao de regras, modulos e estrutura de 2026-12-13 (pi, omp, Codex, OpenCode; achados
  conferidos no arquivo:linha): corrigidos no working tree e abertos registrados no P163 do
  `RECOVERY_BACKLOG.md`. A presentation nao grava mais arquivo: porta `ports/ITextFileWriter.h`,
  implementacao `src/infra/export/AtomicTextFileWriter.h` (nota em `AGENTS.md`, "Separacao
  Obrigatoria"). O diff foi revisado por Codex e omp; os achados procedentes foram corrigidos.
- Em andamento: o `ssa_qml_frozen_search_tests` passou do limite de 180 s pelo `ctest` em duas
  rodadas; rodado direto passa 16 de 16 em 83 a 97 s, e pelo `ctest` ja levava 139 a 158 s antes.
  Proximo: decidir se e lentidao ou travamento, suite completa, commits por tema, checagens de
  publicacao, push, `ci` do branch por `workflow_dispatch` (Linux e macOS). [22h05] Decidido: lentidao com a maquina carregada, nao trava (117,10 s pelo `ctest` sozinho; 16 de 16 direto); registrado no P98. [22h53] Commits `2dd7f2dc`, `cc79801e`, `595f2414`, `478d900d` publicados; `ci` do branch (run 49190642582) verde nos 5 jobs. Depois: tema do usuario que a versao nao le passou a ser avisado e mantido no arquivo (P163 (4), ordem do dono). Proximo: PR para o `master`, merge se nao houver comentario de revisao (comentario vai para a lista de verificar), depois branch novo do `master`.
- Espera o dono: P163 (4), tema do usuario invalido apagado do arquivo sem aviso (teste existente
  fixa o comportamento), e o resto da fila do `RECOVERY_BACKLOG.md`. [23h30] P163 (4) FEITO no `17522c94` (a linha acima ficou desatualizada). Commits publicados no GitLab e no GitHub; PR #18 (`pos-v0.9.110` -> `master`) aberta 23h08. Copilot e cubic acharam 9 itens (P164 do `RECOVERY_BACKLOG.md`): 3 regressoes deste branch (tema lido em parte e editado; "Recuperar de arquivo" recusa tema nao lido; UTF-8 da exportacao na thread da tela), ponteiros de docs, menus e calendario na borda, logs, `.deepsource.toml`. Ordem do dono 23h20: "corrija tudo". Depois: CI da PR, comentarios novos, merge, branch `v0.9.112-dev` do `master` (nome pela versao, ordem do dono). [23h45] P164 feito (detalhe na linha P164 do `RECOVERY_BACKLOG.md`); testes das areas 40 de 40, checagens limpas; commits e push em seguida; o caminho do banco no log ficou como esta (regra de caminho em log e do dono). [2026-12-14 05h20] PR #18 mesclada no `master` (merge `201136a9`, GitLab = GitHub) depois do "continue" do dono sobre as recomendacoes; o caminho do banco no log fica. Unico check vermelho da PR: "DeepSource: C & C++" (lista nao lida, painel com login), registrado no P165. Branch atual: `v0.9.112-dev` (versao 0.9.112), aberto do `master`. Fila deste branch: P163 (1), (2), (3) e (6); importacao real das derivadas provada pelo programa numa copia do banco; P165; P158 (k), P160, P161, P162. Tag `v0.9.111` e pacotes so com ordem do dono. [06h53] Release 0.9.111 publicado por ordem do dono ("release tag"): tag `v0.9.111` (`492fad11`), GitHub Release Latest com instalador, zip e `SHA256SUMS`; resultado em `docs/release-notes-v0.9.111.md`. [09h25] P163 (1) PARCIAL: 18 repeticoes juntadas, mais 3 copias extras; D3, D8, D19, D22, D23 e D24 esperam o dono; novo P166 (varredura por ferramenta). Detalhe no `RECOVERY_BACKLOG.md`. [10h05] P166 (a), (b) e (c) feitos (guarda de teste removido, timeout dos testes lentos pelo runner `scripts/lazy_scripts/test-windows.ps1`, aviso de bateria); (d) as 48 copias do `jscpd` sao a primeira tarefa do `v0.9.113-dev`. [12h20] Mais: build sem teste so avisa (`ff671976`), test_guard global (`f2339e63`), limite dos testes lentos pela velocidade medida e CI do Windows pelo runner (`27b46cb3`, numeros em revisao de omp, pi e hermes). Ultimo commit: `27b46cb3`.

## ESTADO 2026-12-04 16h46 (acrescentado; onda 3 lote 2 commitado, ver ROUND_STATUS 16h46)
- P148 o1/o2/o5/o7/o8/o9/o10, limiares dos indicadores, data do SAM sem UTC, motivos de manter na
  thread da tela anotados, documento `docs/architecture/program-structure.md` + `.drawio`.
- Validacao: suite 547 de 548, falha corrigida e area reexecutada 33 de 33.
- Proximo: lote 3 (thread da tela: 8 pontos + 2 exportacoes PNG do QML + espera do fechamento),
  depois suite completa, portatil Release e copia so do standalone para binarios_recentes.

## ESTADO 2026-12-04 16h10 (acrescentado; onda 3 lote 1 em `bf49f6a`)
- Barra do topo (alturas, icones SVG, Preferencias e Importar em icone), etiquetas dos filtros na
  largura do texto (regressao do `b70aa89`), nome do campo dentro da caixa nos filtros avancados,
  faixa dos indicadores pela cor do dado, divisores escuros com brilho. Validacao em
  ROUND_STATUS.md (16h10): suite 543 de 545, as 3 checagens corrigidas no commit.
- Proximo: lote 2 (correcoes P148, trabalho de arquivo fora da thread da tela, fuso).

## ESTADO 2026-12-04 14h10 (acrescentado; divisoes "b"/"b2" e causa do CI do Linux)
- Divisao "b" com indicadores sob os detalhes (grade 2x2 com 4 cartoes) e divisao nova "b2"
  (filtros sob os detalhes, indicadores sozinhos sob a tabela). Lugares de cada bloco por divisao
  em `splitPlaces` (Main.qml). Area "Grafico" das Analises: a coluna livre cede espaco (causa do
  CI do Linux e do estouro com fonte grande no Windows). Validacao em ROUND_STATUS.md (14h10).
- Proximo: ler o CI do commit destas mudancas (Linux da area "Grafico").

## ESTADO 2026-12-04 11h00 (acrescentado; onda 2 publicada em `915292c`)
- Onda 2 commitada e publicada (`915292c`, PR 15 atualizada); suite local 545 de 545. CI: Linux e
  macOS vermelhos por dois testes, corrigidos no commit seguinte (P148 (p)); conferir o CI dele.
- Dono 2026-12-04: ponto 21 decidido (semana do SAM = ISO). Pedido novo em analise: na divisao
  "b", indicadores sob os detalhes (grade de 3 por linha, ate 9) e uma variante com os filtros sob
  os detalhes e so os indicadores sob a tabela; cartoes mais bonitos e com margem do divisor.
- A secao de 08h31 abaixo fica como registro; "sem commit" deixou de valer.

## ESTADO 2026-12-04 08h31 (acrescentado; onda 2 da interface no working tree do branch `interface-relatorios`)
- O branch foi publicado e a PR 15 esta aberta (dono liberou commit, push de hora em hora e a PR
  em 2026-12-03 a noite). HEAD `6cd1002`, igual ao origin (GitLab). A onda 2 inteira esta no
  working tree, sem commit: lista no `ROUND_STATUS.md`, secao "Onda 2 da interface".
- Ordem do dono de 2026-12-04: compilar so quando valer a pena (juntar as correcoes e fazer um
  build so). Testes QML se conferem pelo runner das analises lendo do fonte, sem compilar.
- Proximo: resultado do build unico e da suite completa, capturas das tres divisoes, commit,
  checagens de publicacao, push, `git ls-remote` nos dois remotes e corpo da PR 15.

## ESTADO 2026-12-03 22h10 (acrescentado; release 0.9.107 PUBLICADO, branch `interface-relatorios` com 12 commits locais sem push)
- Release 0.9.107 publicado por ordem do dono (20h30: "sim"): tag anotada `v0.9.107` na `master`
  em `604d8ab`, no GitLab e no GitHub; release no GitHub com o zip, o instalador Windows 11 amd64
  e o `SHA256SUMS`, digests conferidos. Criterio cumprido nesse commit: CI do GitHub verde
  (`ci.yml` run 47184864409, os 5 jobs), Debug 522 de 522, Release 522 de 522 duas vezes, pacote
  aberto na copia do banco. Tudo no `ROUND_STATUS.md`, secao "Resultado do release 0.9.107". A
  frase "Release 0.9.107 continua sem tag" do estado das 16h26 deixou de valer.
- Faltou: abrir com janela real o pacote FINAL (foi aberto sem janela; o de conferencia, do mesmo
  commit, foi aberto com janela). Debian, macOS e arm64 continuam retidos.
- Branch `interface-relatorios`: 12 commits locais sobre `ccfdb59`, sem push (o `git push` do
  branch foi negado ao agente pelo classificador; o dono roda
  `git push -u origin interface-relatorios`). Depois dos commits `8ff6228` e `96fe8cf` so
  rodaram os programas de teste da area (analise 27 de 27, galeria 8 de 8): a suite Debug
  completa do branch esta devida e entra no fim do proximo lote.
- Decisoes do dono da noite (lista de 25 pontos; copia literal e tabela fora do Git): divisao da
  tela com as escolhas hoje, A e B, A como padrao; "Preferencias" vira item proprio a direita de
  Ajuda e a janela centra toda vez; "Alterar colunas visiveis" vira janela propria com o x
  nativo; exportar a aba de pesquisa aberta entra agora; arquivo de opcoes com tres blocos;
  rolagem horizontal fina nos filtros aplicados; opcao de tamanho de fonte (a familia inteira de
  tamanhos muda junta); "Restaurar tudo" so as opcoes; menor fonte 11 px; lembrar a altura da
  faixa de baixo e poder esconder os filtros. Abertas: separar anuais, mensais e semanais; a
  regra de "atrasada" dos indicadores; as cinco perguntas da busca de relatorios.

## ESTADO 2026-12-03 16h26 (acrescentado; PR 13 mesclado na `master`, branch `interface-relatorios` com o primeiro lote)
- PR 13 (`dev` -> `master`) mesclado as 16h25 por ordem do dono: `master` = `604d8ab` no GitLab e
  no GitHub, commit de merge sem squash (pais `8046f07` e `ccfdb59`, arvore igual a da `dev`).
  A `dev` continua em `ccfdb59` nos dois provedores.
- CI do ultimo commit do PR antes do merge: `windows`, `linux`, `linux-sam-tabs` e `Analysis`
  verdes; o teste P132 dos dois escritores passou no Windows do CI em 0,69 s. Os dois jobs de
  macOS nao rodaram (o GitHub cancelou por falta de maquina depois de 15 min); o dono foi
  avisado e mandou mesclar assim. A primeira prova de macOS das correcoes do P145 e o CI do
  push na `master` (run `47184864409`): ler o resultado e corrigir se falhar.
- Branch `interface-relatorios` (criado da `dev` em `ccfdb59`, com ordem dedicada do dono):
  um commit local, sem push, com o lote A-L0 (botao de icone unico, 12 desenhos SVG, pagina de
  galeria e testes novos). Detalhes e validacao no `ROUND_STATUS.md`, secao "Interface e
  relatorios, lote A-L0". Nenhuma tela do programa mudou: a troca nas telas espera o "sim" do
  dono ao mockup.
- Release 0.9.107 continua sem tag e sem publicacao.

## ESTADO 2026-12-03 15h40 (acrescentado; lote do PR 13 publicado, dois testes ajustados, merge condicionado ao CI)
- Push da `dev` as 15h30 por ordem do dono: GitLab e GitHub em `9a50e6d` (cinco commits de
  correcao da revisao e o ajuste do teste do lancador). As 75 conversas dos revisores foram
  respondidas; cinco minutos depois do push nao havia comentario novo.
- Dois testes antigos ajustados por ordem do dono, sem mudar assercao nem produto (detalhes e
  provas A/B no `ROUND_STATUS.md`, secao "Revisao do PR 13", atualizacoes de 15h30 e 15h40):
  `tests/scripts/PackageWindows.Tests.ps1` (o programa falso do lancador e de janela: a copia do
  `cmd.exe` abria uma aba de terminal na tela a cada partida) e
  `tests/integration/JsonPreferencesStoreTests.cpp` (P132 dos dois escritores: lote de 50 no lugar
  de 300, que nao cabia na espera de 3 s da trava num CI lento; falha reproduzida aqui).
- Ordem do dono para o que vem: publicar o que faltar, compilar com tudo pronto, merge do PR 13
  se ele estabilizar (CI do ultimo commit verde e nenhum comentario novo), e abrir um branch novo
  para os dois pedidos de 2026-12-03 (interface e busca automatizada de relatorios), incluindo a
  verificacao de qualidade grafica e de fontes. O plano desses dois pedidos esta fora do Git, em
  `.clawness/work/sessao-2026-12-03/plano-ui-relatorios-v2.md`.
- Regra nova para testes locais (dono, 2026-12-03): com o dono na maquina, nada de teste que
  inicie programa de console a partir de um processo de janela ou com console novo; conferir com
  um vigia de janelas antes.
- Release 0.9.107 continua sem tag e sem publicacao.

## ESTADO 2026-12-03 13h (acrescentado; PR 13 aberto, revisao respondida, release ainda NAO publicado)
- PR 13 (`dev` -> `master`, https://github.com/mauriciomenon/SsaConsultaRapidacpp/pull/13) aberto
  as 12h37 por ordem do dono. 75 comentarios de revisores automaticos triados um a um (lista com
  veredito e resposta em `.clawness/work/sessao-2026-12-03/pr13/triagem.json`, fora do Git):
  corrigidos neste lote os validos de baixo risco; os demais validos estao em
  `RECOVERY_BACKLOG.md`, P146. Merge so com ordem do dono.
- Correcao ao item abaixo ("criterio local cumprido"): a suite Release 521/521 e o pacote aberto
  na copia do banco foram refeitos em `f3bc0c3` (depois de `d2294ed` e `e82aa7c`), pacote
  `ssa_consulta_rapida_cpp-0.9.107-f3bc0c3c4bba-windows-amd64-msvc.exe`. Este lote do PR entra
  depois: qualquer tag exige o portao de novo no commit final.

## ESTADO 2026-12-03 09h45 (acrescentado; CI manual vermelho em linux e macos, release preparado e NAO publicado)
- CI manual (run 47093238812, `dev` em `652c7d7`): `windows` e os dois jobs das abas do SAM
  passaram; `linux` falhou em 1 teste e `macos` em 2. Causas e ajustes (`d2294ed`, `e82aa7c`) em
  `ROUND_STATUS.md`, secao "CI manual e release 0.9.107 preparado, NAO publicado".
- O criterio local do release foi cumprido (Debug e Release 521/521, pacote aberto na copia do
  banco), mas a tag `v0.9.107` nao foi criada: o dono respondeu "publicar se tudo verde" e o CI
  veio vermelho. Falta a decisao dele: publicar o pacote Windows como esta, ou outro run do CI
  antes.
- Para publicar depois do "sim" do dono: tag anotada `v0.9.107` no HEAD da `dev` (arvore limpa),
  `scripts\package-windows.ps1 -Release`, checagens de publicacao, push da tag e
  `gh release create v0.9.107` so com os arquivos Windows. Conferir a data da secao 0.9.107 do
  `CHANGELOG.md` e das notas se a tag sair em outro dia.

## ESTADO 2026-12-03 08h (acrescentado; lote corretivo da 0.9.107, P145)
- Pedido do dono de 2026-12-02 noite atendido no codigo da `dev`: gestos da tabela (clique no
  numero copia, duplo clique abre aba do SAM, botao direito oferece programa e navegador externo,
  padrao o programa), `CheckMenuItem` nos menus Exibir e SAM, Preferencias (abas, janela, campos,
  cartao da aba Tabela, Tema/Densidade, largura de coluna) e a classe do P144 em mais quatro
  lugares. Lista completa, prova A/B e itens abertos: `RECOVERY_BACKLOG.md` P145 e
  `ROUND_STATUS.md`, secao "Lote corretivo da 0.9.107".
  [correcao 2026-12-09: o pedido de gestos da tabela e do dono; quais cliques fazem o que foi
  escolha do agente (Claude), nao do dono, tomada sem perguntar (ROUND_STATUS.md, "Decisoes tomadas
  sem perguntar"); fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:915 (D105)]
- Validado so no Windows 11 amd64 (Qt 6.12.1 MSVC, Debug): suite completa 521/521. Linux e macOS
  sem build nem suite deste codigo.
- Um teste antigo mudou: `tests/smoke/HelpAboutQmlTest.cpp`, slot
  `preferences_hold_the_rows_per_page_and_the_sam_refresh_options`, ganhou um `qWaitForPolish`
  (o contrato e o mesmo).
- Perguntas para o dono (nada foi inventado): quais opcoes faltam em Preferencias (candidatas:
  janela de alerta em dias, alvo do duplo clique, atraso da busca); se o intervalo padrao da
  atualizacao SAM de 30000 minutos (`src/ports/IUserPreferencesStore.h:57`) e mesmo em minutos;
  merge `dev` -> `master`.
- Ao continuar: o release 0.9.107 (commit `release: 0.9.107`, tag e pacote) fica registrado na
  secao "Release 0.9.107" do `ROUND_STATUS.md`; se ela nao existir, o release nao saiu.

## ESTADO 2026-12-02 23h (acrescentado; revisao da rodada do P144, so docs)
- Revisao so leitura dos commits `feb9b7f..fe379de`: codigo, remotes, portatil e SHA-256 conferem
  (detalhe em `ROUND_STATUS.md`, secao "Revisao da rodada do P144").
- Corrigido nos docs: linhas P143 e P144 do `RECOVERY_BACKLOG.md` recuperaram o texto cortado
  (referencias `arquivo:linha` e contagens de teste); "0-10 filtros salvos" virou "limite real
  200, sem medicao".
- Atencao ao ler o estado de 21h39 abaixo:
  - o build `rel` NAO esta no disco, ao contrario do texto de passagem das 21h43 e de
    `.clawness/handoff.md:6`: `scripts/package-windows.ps1:706-708` apaga o build Release ao
    terminar; so existe `build\w\amd64\msvc\msvc22\dev`;
  - "suite `ctest` Debug 521/521" e a soma de 520/521 (com o A1 revertido) mais a reexecucao de
    `ssa_qml_help_about_tests`; nao houve uma corrida unica de 521 no HEAD;
  - a varredura de `Repeater` tem 37 mais 1 `Instantiator` (nao 31); os que seguem sem guarda
    estao listados na linha P144 do `RECOVERY_BACKLOG.md`.

## ESTADO 2026-12-02 21h39 (acrescentado; P144 fechado, Release 521/521 e portatil `22facd22f972` entregues)
- Publicado na `dev` (GitLab `origin` e GitHub `github` conferidos via `git ls-remote`):
  - Cadeia do dia: `3d226eb` (Bloco 1) -> `fd8e18f` (docs) -> `af6e846` (Etapa 2 testes) ->
    `74ef21a` (docs) -> `4fc3d33` (comentarios Qt 6.12.1 WebEngine) -> `5473741` (docs) ->
    `feb9b7f` (P144: `AnalyticsChartTable.qml`, `ActivityAnalyticsQmlTest.cpp`, `CMakeLists.txt`) ->
    `22facd2` (docs + limpeza `CHANGELOG.md`) -> `6d010d4` (docs Release/portatil) -> commit de
    fechamento do handoff. `master` segue em `8046f07` (`v0.9.105`); tag `v0.9.106` em `5496765`.
- Feito nesta rodada final:
  1. Limpeza de `.clawness/work/`: **1663.6 MB liberados** (restam 37.39 MB com `sessao-2026-12-01`
     e todos os `.md`), manifesto em `.clawness/work/limpeza-2026-12-02-manifesto.md`.
  2. Prova A/B real do A1 em Qt 6.12.1: reverter `Main.qml:602` para `Math.round(root.width / 2)`
     fez `HelpAboutQmlTest.cpp:2154` falhar (refutando a hipotese do Opus de que o binding seria
     morto); restaurar `3d226eb` voltou a passar 100% (151.78s).
  3. P144 entregue: `AnalyticsChartTable.qml` guarda os 3 `Repeater` e os 2 calculos de largura
     por `root.visible` + teste discriminante `hidden_chart_table_skips_row_delegates_until_shown`
     em `ActivityAnalyticsQmlTest.cpp`; `SavedFilterControls.qml` avaliado e mantido (0-10 itens,
     sem gargalo medido; correcao da revisao 22h: "0-10" era suposicao, o limite real e 200 em
     `src/ports/IUserPreferencesStore.h:19`, sem medicao); `CMakeLists.txt` (backup em `.clawness/backups/raiz-cmakelists/CMakeLists.txt.2026-12-02T17-15-00-0300.bkp`)
     baixou 4 `TIMEOUT 540` para `120` e `ssa_qml_frozen_search_tests` para `180`.
  4. Validacao completa em Qt 6.12.1 (WebEngine ON): build `dev` `684/684` (inteiro presente em
     `build\w\amd64\msvc\msvc22\dev`), `all_qmllint` 0 avisos, `clang-format` 0 erros,
     `qmlformat` 0 diffs, suite `ctest` Debug 521/521 e suite Windows Release 521/521 em 134.83s
     (4 pulados de ambiente), `gitleaks` 0 vazamentos.
  5. Pacote Windows Release e portatil do `22facd2` gerados por `scripts/package-windows.ps1`
     (sem `-SkipTests`), validados em copia isolada do banco real (`quick_check: ok`, 1a abertura
     20.0s, 2a abertura 5.0s com `--smoke-exit-ms 3000`, 0 processos sobrando, captura
     `.clawness/work/smoke-22facd2-real-db.png`, copia temporaria apagada) e copiados para
     `Downloads\Temp\binarios_recentes\ssa_consulta_rapida_cpp-0.9.106-22facd22f972-windows-amd64-msvc.exe`
     (116.43 MB, SHA-256 `58dc79a1...28456142949` conferido com `SHA256SUMS`).
  6. `CHANGELOG.md` limpo (linguagem de usuario, sem nomes internos e sem secao `Testes`).
- Proxima sessao (para Opus ou Gemini):
  1. Captura visual especifica com a coluna do SAM aberta e Detalhes oculto (A1; a captura
     `.clawness/work/smoke-22facd2-real-db.png` ja valida a janela principal no banco real).
  2. Atualizar clone Linux WSL ext4 (`b592089` -> HEAD) e rodar suite Linux + run manual do CI na
     `dev` (compilacao macOS A3).
  3. Decisoes do dono abertas: texto 3x da `v0.9.106` no GitHub vs release corretivo, `CRCCheck`
     (P1), layout 3a aba SAM vs coluna direita, P89(b), P141(b), `MenuBarItem.qml:33` perfil
     nativo, itens de alto custo da secao 8.4 (13x SQLite no dashboard, 14 Canvas, N+1 writer),
     merge `dev` -> `master` e proximo release.

## ESTADO 2026-12-02 15h50 (acrescentado; Etapa 2 em `af6e846`, fechamento limpo por cota Google)
- Publicado na `dev` (GitLab `origin` e GitHub `github` conferidos via `git ls-remote`):
  - `3d226eb`: fechamento Bloco 1 (N1, C3, A1, A4, codigo morto, 4 testes novos; Portao 2 `pro` 9.6/10).
  - `fd8e18f`: docs Etapa 1 (`CHANGELOG.md`, `RECOVERY_BACKLOG.md`, `ROUND_STATUS.md`, `docs/handoff/handoff-atual.md`).
  - `af6e846`: Etapa 2 (5 testes discriminantes novos em 3 arquivos, `+230 / -0`, zero mudanca em
    codigo de producao ou testes antigos; Portao 2 `pro` 9.5/10): E2.2 ACLs NTFS em
    `tests/scripts/PackageWindows.Tests.ps1` (16/16 WinPS 5.1), P137 + P3 + 4A
    (`moveTablesOutOfMain` sem `capture()`, mantendo `:258` intacto) em
    `tests/integration/ActivityAnalyticsInitializerTests.cpp` (16/16 filtrado em build Qt 6.12.1),
    e P89a janela literal de 12 meses ISO em `tests/smoke/ActivityAnalyticsViewModelTest.cpp`
    (17/17 slots). Candidato 3 (`isExposed` 1000 ms) mantido sem subir timeout por ordem do dono.
  - `4fc3d33`: integracao dos 3 comentarios de Qt 6.12.1 WebEngine (`CMakeLists.txt`,
    `scripts/build-windows.ps1`, `tools/configure-dev.ps1`, `+6 / -6`, sintaxe PowerShell validada
    e build Qt 6.12.1 com WebEngine ON ja comprovado).
  - `master` segue em `8046f07` (`v0.9.105`); tag `v0.9.106` segue em `5496765`.
- Estado do working tree Windows: 100% limpo (`CMakeLists.txt` livre para P144). Observacao de
  build local: o ultimo rebuild usou `-Target ssa_integration_tests` (limpou
  `build\w\amd64\msvc\msvc22\dev` e compilou apenas `ssa_integration_tests` em Qt 6.12.1); para
  rodar a suite completa na proxima sessao, rodar um build dev completo antes do `ctest`.
- Novo item P144 registrado em `RECOVERY_BACKLOG.md` (verificado hoje no codigo):
  1. `CMakeLists.txt:1150` ainda tem `TIMEOUT 540` em `ssa_qml_sam_tabs_tests` (roda em ~12.4s),
     mais 5 alvos QML em `:976, :1069, :1286, :1416, :1458`. Baixar apos `CMakeLists.txt` ficar livre.
  2. `Repeater` oculto sem guarda `visible ? ... : []`: `AnalyticsChartTable.qml:112,143,174`
     (14 tabelas ocultas no painel em `AnalyticsChart.qml:394-403`) e
     `SavedFilterControls.qml:92,105,155,267,280` (menus fechados). Os 4 popups principais
     (`AppComboBox`, `AdvancedTextValuePopup`, `ReprogrammingValuePopup`, `SamArea`) ja estao
     protegidos.
- Pendencias para a proxima sessao (nesta ordem sugerida):
  1. Quando `CMakeLists.txt` estiver livre: implementar P144 (`AnalyticsChartTable.qml` com
     guarda de visibilidade + teste QML; revisar `SavedFilterControls.qml`; reduzir `TIMEOUT 540`
     excessivos) e rodar suite dev completa no Windows (Qt 6.12.1).
  2. Atualizar clone Linux WSL ext4 (ainda em `b592089`, 19+ commits atras) e rodar suite Linux +
     run manual do CI na `dev` (compilacao macOS A3).
  3. Limpar ~1.7 GB em `.clawness/work/` deixando manifesto.
  4. Decisoes do dono: texto 3x da `v0.9.106` no GitHub, `CRCCheck` (P1), 3a aba SAM vs coluna
     direita, P89(b), P141(b), `MenuBarItem.qml:33` perfil nativo, merge `dev` -> `master` e
     proximo release.

## ESTADO 2026-12-02 tarde (acrescentado; Bloco 1 pos-v0.9.106 fechado e publicado na `dev`)
- Publicado: `dev` = `3d226eb` no GitLab (`origin`) e no GitHub (`github`), confirmado via
  `git ls-remote`; `master` permanece em `8046f07` (`v0.9.105`); tag `v0.9.106` em `5496765`
  (pacote local Windows 11 amd64 sem CI; nota no GitHub ainda diz 3x enquanto o binario da tag
  gravava 2x, corrigido depois em `186c0c6`).
- O que entrou desde `2026-11-30 noite`:
  - Lotes A-F da auditoria de 2026-12-01 (`c565cac..4e51f23`), grafico customizado P141(a)
    (`d18a1ef`, `5496765`), fix `build-windows.ps1:404` (`7a1ce60`), rodada P142 (`cfcd17f` T1 SAM
    143 -> 12 s; `186c0c6` export C++ 3x real + legenda) e fechamento do Bloco 1 P143
    (`93ed3ca..c2d14eb` + `3d226eb`).
  - Commit `3d226eb` (supervisionado em 2 portoes `pro`, APROVADO 9,6/10): N1 altura completa da
    legenda separada no PNG/SVG (`implicitHeight + Theme.gap` + espera de `paintedWidth/Height`),
    C3 protecao de semanas historicas no P137 via `Baseline.lastWeek`, A1 `mainBottomPane.visible`
    + `Abrir filtros avancados` voltando para Consulta com guarda `samArea !== null` + largura
    arrastada `samColumnWidth` preservada com clamp (`splitHandleWidth`), A4 `SamPage.load()`
    limpando `pageNotice` + `init()` isolado em `tst_SamArea.qml`, e remocao de `longField` e
    `ExtractedAgain` mortos.
- Validado localmente em Windows Debug: 518/518 `ctest` (4 pulados de ambiente) + suites afetadas
  pos-ajuste fino 100% verdes, `PackageWindows.Tests.ps1` 15/15, `all_qmllint` 0 avisos,
  `clang-format` 0 erros, `qmlformat` 6/6 OK, `gitleaks` 0 vazamentos, `semgrep` 0 achados.
- Pendente antes de merge em `master` / proximo release:
  - Suite Linux (WSL ext4 parado em `b592089`) e run manual do CI na `dev` (compilacao macOS A3).
  - Decisoes do dono: texto 3x da `v0.9.106` no GitHub, restaurar `CHECK_FALSE` em
    `ActivityAnalyticsInitializerTests.cpp:258`, `CRCCheck` no portatil (P1), layout 3a aba SAM vs
    coluna direita, P89(b) `loadAvailability`, P141(b) reorganizacao da analise customizada.
  - Limpeza de ~1,7 GB acumulados em `.clawness/work/` (deixando manifesto) e investigacao da
    falha intermitente `isExposed` (N8).

## ESTADO 2026-11-30 noite (acrescentado; auditoria externa, lotes 1 a 4 em commits locais)
- Publicado: tag `v0.9.105` = `master` = `8046f07`; `dev` = `b1d2d62` (P134) no GitHub e no GitLab.
- Commits locais sem push, um por lote da ordem do dono:
  - Lote 1, abertura: `27ddad1` (o analytics so varre os 161 mil pontos quando eles mudam; 1a consulta
    917 -> 474 ms em Release na copia do banco real) e `0811da7` (portatil extrai cada build uma vez em
    `%LOCALAPPDATA%\SSAConsultaRapida\portable`; 20,7 -> 2,0 s ate o primeiro quadro, mesma carga).
  - Lote 2, release: `cc219ef` (`-Release`/`--release` param antes de compilar fora da tag exata; versao
    por env no `release.yml`; arm64 com Qt 6.11.1 + WebEngine e checagem do `QtWebEngineProcess`;
    notas por `--notes-file`).
  - Lote 3, SAM e testes, `ea166f0`: lista de tipos que abrem em `platform` (sai `domain/RunnableFile.h`),
    `ISamSitePort::canOpenFile`, elide e limite de 100 na lista de downloads, aviso de PDF repetido,
    testes com a regra real e `init()` limpo, nome do teste da linha do tempo corrigido.
  - Lote 4, docs e limpeza: backlog (P126 e P133 feitos, P132 n fechado sem causa provada), regra de
    perfil limpo no `AGENTS.md`, pacotes antigos e intermediarios apagados com manifesto.
  - Resto da lista, `c89fc75`: `-Release`/`--release` tambem param sem as abas do SAM (Qt sem
    WebEngine); fechar com download ou PDF do SAM gravando diz que esta esperando por ele.
  - Validado: suite dev Windows 508/508; no Linux, contrato bash, testes do SAM, da politica de
    abertura e de presentation.
- Sem decisao ainda: 6 dialogos do `Main.qml` em `Loader` (ganho maximo medido ~45 ms; 4 sao achados
  por testes existentes na abertura e 3 escutam sinais) e abas do SAM no macOS. Acrescimo: estao
  no backlog como P135 e P136; tambem esperam o dono o P132 (o) (pacotes Debian locais 0.9.99 a
  0.9.103 no clone WSL) e o push dos commits locais.

## ESTADO 2026-11-26 06h30 (acrescentado; sessao fechada pelo dono)
- Publicado: `dev` = `8d7e27d` no GitHub e no GitLab. Desde 00h10: correcoes da noite commitadas e
  publicadas, features D8 (escolher entre os 26 codigos), D10 (aba Transicoes no painel), D15 (largura
  proporcional dos detalhes) e D12 (d) (painel do grafo cresce); preferencias avisam chave invalida e duas
  janelas nao se sobrescrevem; cabecalhos de 1-3 linhas em 418 arquivos de `src` e `app`.
- Suite 466/468 (dois testes QML falharam sob carga e passam sozinhos), qmllint 0.
- Pacote Windows de `a812bd3` (Qt 6.12.1) em `Downloads`, aberto numa copia do banco real sem erro.
- Decisoes abertas do dono e proximo passo: `.clawness/handoff.md`, secao "AO DAR continue".

## ESTADO 2026-11-26 00h10 (acrescentado; parada por cota)
- Publicado: `dev` = `b233115` no GitHub e no GitLab (linha do tempo com intervalo real e duracao,
  CLI "planilha N de M", Qt 6.12.1 com reserva 6.11, esperas pelos registros gravados, ano 2.026).
- Commits locais sem push: `121f363` (registro aberto = sem `ate_2`), `7c34d06` (fechar aba vai para a
  esquerda), `57c30a4` (CLI: uso errado sai com 2), `4d71182` (docs). Falta suite completa e checagem.
- Em andamento sem commit: dica do `~`, qmllint 38 -> 0 (componente `WorkflowProgressBar.qml`), log da
  importacao com 20 exemplos e total real; features D12, D15, D8, D10 (agente). Detalhe e proximos
  passos: `.clawness/handoff.md`, secao "PARADA 2026-11-26 00h10".
- Auditoria das transicoes: tudo o que a coluna Situacao das planilhas aceitas traz entra no banco;
  as faltas vem de dias sem planilha e de etapas curtas entre exportacoes.

## ESTADO 2026-11-25 manha (acrescentado; a secao de 2026-11-24 abaixo fica como registro)
- Push feito em 2026-11-24 23h: `dev` = `480e368` no GitHub e no GitLab (14 commits; autoria, gitleaks
  e dados pessoais conferidos antes). Este registro e um commit de docs depois dele.
- Pacote Windows de `d2a53c1` (0.9.103, sem tag): suite Release 459/459; aberto numa copia do banco real
  (103.897 SSAs, abertas no topo, 7,8 s com `ssas.analytics.db` presente).
- Primeiro passo da proxima sessao: o dono diz que a linha do tempo e as transicoes "estao na mesma".
  Conferir no exe novo a SSA 202616287 (SPG): no banco, primeira planilha 17/11 11:36 e hora do
  relatorio 16/11 17:31:04. A tela deve mostrar a entrada em SPG as 16/11 17:31 com a origem "hora do
  relatorio"; se mostrar a primeira planilha, e defeito de leitura ou exibicao.

## ESTADO 2026-11-24 noite (acrescentado; o detalhe do dia esta em `.clawness/handoff.md`, fora do Git)
- `dev` com commits locais sem push; o ultimo de codigo e `d2a53c1` (ordem padrao: SCA, SCC, SES e STE
  no fim, como no Python). Suite completa 459/459 com Qt 6.11.3.
- Banco real relido por inteiro em 2026-11-24 (2.247 planilhas, 0 falhas; 599.226 observacoes com a
  hora de entrada na situacao). Checagem de integridade "ok".
- Python com o mesmo texto do indice da ordem (`config/schema.sql:172` e
  `armazenamento/ssa_table_parity.py:17`): commit local `3c98a941` no repo Python, com teste novo de que a
  ordem do C++ usa o indice; push com o dono.
- Aprovado e ainda nao feito: Qt 6.12.1 (LTS) com reserva automatica no maior 6.11.x instalado;
  linha "planilha N de M" no CLI durante a releitura.
- A decidir pelo dono: modo da busca do Python ("Modo da busca" em Preferencias) no C++; a
  explicacao esta no handoff de `.clawness`.

## PROXIMA SESSAO (2026-11-17) - comecar aqui
- Git: `master` = tag `v0.9.101` = `f3d96f0` + commit de docs seguinte, GitHub e GitLab; `~\gitlab`, `~\git` e WSL
  sincronizados. So existe a branch `master`.
- 1o: conferir pacotes LOCAIS v0.9.101 (disparados na sessao anterior): Windows em
  `dist\windows\amd64\msvc\final\` (instalador, portatil, zip, avulso; `SHA256SUMS`) e Debian no WSL
  `~/gitlab_repo/ssa_consulta_rapida_cpp/dist/linux/amd64/gcc/final/` (log `~/package-debian-v0.9.101.log`). Se algum
  faltar, gerar de novo (Windows: `./scripts/package-windows.ps1`; WSL: `./scripts/package-debian.sh`) e informar
  caminhos e total de testes. Depois puxar o WSL (`git pull --ff-only github master`).
- 2o: conferir release CI run 44003750197 (`gh run view 44003750197 --repo mauriciomenon/SsaConsultaRapidacpp`).
- 3o: suspeita P49 (abrir pacote, fechar pela janela, ver se sobra processo) e sobreposicao no grafico (pedir
  captura ao dono; casos em `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`); corrigir numa 0.9.102.
- Regras novas: pacotes locais sempre (CI e extra); nunca heredoc; dizer "nao verifiquei" em vez de afirmar.

## ESTADO 2026-11-17 final (anterior) - tag v0.9.101 publicada pelo dono, sobreposicao pendente
- Dono mandou publicar sem a sobreposicao (fica anotada abaixo e em `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`).
- REGRA (dono, 2026-11-17): todo release gera os pacotes LOCAIS (Windows e Debian) por mim; CI e so extra.
  Pacotes locais v0.9.101 em `f3d96f0` disparados (Windows depois Debian); conferir resultado e caminhos.
- SUSPEITA P49 (programa vivo sem janela): app 0.9.100 PID 8068 rodou de `dist\windows\amd64\msvc\final\` de
  10:36 a depois das 23:03 de 2026-11-16 e o dono diz que nao havia nada aberto. O processo ja tinha saido
  quando conferi; nao provado. Investigar: abrir o pacote, fechar pela janela, checar processo restante.
- Proximo: conferir o run do release `v0.9.101` (gh run list --workflow release.yml); pacote local Windows
  so depois de fechar o app aberto de `dist\windows\amd64\msvc\final\`; pacote Debian no WSL; pedir ao dono
  a captura da sobreposicao e corrigir numa 0.9.102.

## ESTADO 2026-11-17 (anterior) - 0.9.101 AINDA NAO PUBLICADA, falta 1 item do dono
- Commits LOCAIS sem push na `master` (Windows clone): `5bd1734` (Codex), `9d31639` (janela de derivadas),
  `d34ead8` (versao 0.9.101 + docs), `9255f5d` (pacote: Directory.Move; perda parcial de final\ reproduzida e
  corrigida, teste Pester novo), `a098fc0` (analise: "Mes atual ate agora", mes futuro/atual atualiza semanas e
  combo, ano apos "Ano ate agora", legenda com iniciais). Testes: analytics 49/49; Pester 4/4 + PackageWindows
  11/11 no WinPS 5.1; suite release 442/442 em `d34ead8`.
- FALTA (dono pediu antes do release): sobreposicao entre legendas/etiquetas e tags no grafico. Sem captura nao
  sei qual caso. Candidatos lidos no codigo (`AnalyticsChartCanvas.qml`): (a) tag "below" (`:366-367`) cai nos
  rotulos do eixo X (`:523`, plotHeight+8); (b) barras empilhadas: tag below de um segmento sobre o valor
  inside do de baixo, e valor above sobre a tag do de cima; (c) valores presos em topMargin (`:301`);
  (d) legenda empurrada sobre os botoes quando titulo/subtitulo quebram (`AnalyticsChart.qml:228`, `:348`).
  ATENCAO: `tst_AnalyticsCharts.qml:231` fixa tag "below" para barra muito curta: mudar exige ok do dono.
- Depois: CHANGELOG/notas 0.9.101 com os itens de `a098fc0` e do item 3; suite completa; fechar o app 0.9.100
  aberto de `dist\windows\amd64\msvc\final\` (PID 8068 hoje) e gerar pacote Windows; push; tag `v0.9.101`; CI;
  pacote Debian. Clone WSL tem diff de `5bd1734`+`9d31639` SEM commit: `git restore` + `pull --ff-only github master`.
- `final\` (0.9.100) foi reparada a partir de `releases\0.9.100-...` (1573 hashes ok).

## ESTADO 2026-11-16 madrugada (anterior) - release 0.9.101
- Pedido do dono: corrigir os 3 achados do Codex, a janela de importacao vazia com so planilha de derivadas,
  atualizar docs e publicar 0.9.101. Commits: `5bd1734` (Codex), `9d31639` (janela de derivadas), commit de
  versao/docs logo depois. Planilha real usada: `%USERPROFILE%\Downloads\Telegram Desktop\Pendentes de
  Programar_16-11-2026_0228PM (2)\` (316 relacoes no arquivo de 08:51; o relatorio das 14:25 tinha 333,
  arquivo provavelmente outro, nao conferido). Teste opcional: `SSA_DERIVADAS_REAL_SHEET=<xlsx>`.
- Em curso: pacote Windows (suite release), depois push, tag `v0.9.101`, release CI, pacote Debian.
- Clone WSL tem o diff de `5bd1734`+`9d31639` aplicado SEM commit: depois do push, `git restore` dos 10
  arquivos e `git pull --ff-only github master`.

## ESTADO 2026-11-16 noite (anterior) - remotes de todos os projetos e revisao Codex
- Convencao aplicada em 37 clones (2026-11-16, ok do dono): `~\git\<p>` busca no GitHub e envia para GitHub +
  GitLab; `~\gitlab\<p>` busca no GitLab e envia para GitLab + GitHub. Bitbucket removido dos 14 que tinham.
  Pares conferidos pelo commit raiz (nomes diferem: `SSA_Consulta_Rapida` = `ssa_consulta_rapida_pyqt6`,
  `RawCountsBIASscale` = `rawcounts_bias_scale`, `SCRAP_SAM` = `scrap_sam`...). Excecao: `slopmeter-extended`
  (terceiros, sem origin). Configs antigas: `.clawness/backups/git-configs-20261116/`.
- Sincronizacao de heads: 6 pushes ao GitLab e 11 `pull --ff-only` feitos (sem forcar). Conferencia final:
  so `mdb2sql` difere: outra sessao empurrou commits ao GitHub hoje 14:37-14:55 (`10efc22`); GitLab em
  `08e7583` (ancestral, ff). Nao empurrei: e trabalho em andamento de outra sessao (`git-0f`).
- Tags `archive/branch/*` todas apagadas (local, GitHub, GitLab, WSL, clone antigo). Branch unico: `master`.
- Revisao Codex dos commits da sessao: parecer REVISE, 3 achados, detalhados e avaliados em
  `docs/plans/2026-11-15-pendencias-pos-0.9.99.md` (secao 3). Nada corrigido; v0.9.100 segue publicada.
- Proximo: dono decide se corrige os achados 1 e 2 numa 0.9.101; conferencia em tela; Arch no Mac.

## ESTADO 2026-11-16 final (anterior) - so a master
- Branch unico: `master` (local, WSL, GitHub e GitLab). A `dev` (igual a master) foi apagada a pedido do dono;
  no Mac: `git fetch --prune` e `git switch master` (ou `git checkout master`) e `git pull --ff-only`.
- Branches antigos viraram tags `archive/branch/<nome>` (nos dois remotes) antes de apagar: 6 de trabalho
  antigo, os 2 `archive/*` de 2026-08-31 e o backup local `backup/master-20261025-2343`. Recuperar:
  `git push origin archive/branch/<nome>^{commit}:refs/heads/<nome>`.
- Depois, com ok do dono: as 3 tags redundantes (2 `archive-*-20260831-master` e `backup-master-20261025-2343`)
  foram apagadas; ficam 6 tags `archive/branch/...`. Conferido lendo o codigo: o trabalho delas ja esta na
  master, exceto o limite de amostras no log da importacao (anotado nas pendencias).
- Release publico `v0.9.100` com 10 pacotes; pacotes locais em `dist\windows\amd64\msvc\final\` e no WSL.
- Copia versionada deste handoff e do historico: `docs/handoff/` (o original continua em `.clawness/`).
- Proximo: conferencia em tela do dono; pendencias em `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`.

## ESTADO 2026-11-16 (anterior) - release 0.9.100
- Dono pediu tag e release. `v0.9.99` (em `6ec504b`) publicada, mas o release.yml falhou so no macOS Intel:
  `std::from_chars` com double exige macOS 26 (`SsaEventRecords.cpp`, `SsaSpreadsheetMapper.cpp`). Fix `7344640`
  (`SsaImportPolicy::parseDouble`, locale classico, regras do from_chars, sem hex; teste Catch2). Dono escolheu
  `v0.9.100` (a v0.9.99 fica sem release, nao movida). master = dev = `90aaa97`; tag `v0.9.100` nos dois remotes.
- CI release run 43855098381: os 8 jobs verdes; release publicado
  https://github.com/mauriciomenon/SsaConsultaRapidacpp/releases/tag/v0.9.100 (10 pacotes + SHA256SUMS).
  Docs do resultado em `6a5d939` (master = dev nos dois remotes; o tag continua em `90aaa97`).
- Pacotes locais 0.9.100 em `90aaa97`: Windows 439/439 em `dist\windows\amd64\msvc\final\` (instalador, portatil,
  zip, standalone); Debian 448/448 em `dist/linux/amd64/gcc/final/` do clone WSL. Pacotes 0.9.99 de `6ec504b`
  ficaram em `releases\` / `previous\`.
- FALTA: conferencia em tela do dono; Arch no Mac (fora do CI); clone WSL ainda em `90aaa97` (pull ff quando precisar).
- Pendencias: `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`.

## ESTADO 2026-11-15 fim (anterior) - release 0.9.99
- master = dev = `dcf8102` nos dois remotes (merge autorizado pelo dono; sem tag, dono: so pacotes locais).
- Feito: bug "Mes atual" (`ac42ac9`), versao 0.9.99 + README/CHANGELOG/backlog (`ef7d389`), notas
  `docs/release-notes-v0.9.99.md`, pendencias em `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`.
- Suites: Windows 438/438 (help_about estourou tempo 1x sob carga, passou ao repetir), Debian 447/447.
- Limpeza: Windows 4,74 GB (build\windows, build\runtime, dist\linux, logs, junction .codegraph do OMO);
  %TEMP% 98 pastas ssa_test_runtime; WSL build/dev 1,5 GB; backups da raiz em .clawness\backups\raiz-cmakelists.
- FALTA: (1) pacotes Windows (`./scripts/package-windows.ps1`) e Debian (no WSL: `git pull --ff-only
  https://github.com/mauriciomenon/SsaConsultaRapidacpp.git dev` e `./scripts/package-debian.sh`) em
  `dcf8102`; acrescentar hashes nas notas 0.9.99. (2) Conferencia em tela do dono. (3) Mac: pull + pacotes.

## ESTADO 2026-11-15 noite (anterior)
- Dono pediu: push + resolver 2a (rollback pacote) e os riscos altos R12, R10, R1, R2, R3, R13/R14, R18.
- Achado: varios ja estavam FEITO e a lista de controle nao sabia: rollback `ff3f985`, R2/P64, R10/P65
  (2026-11-09), R1/P67 `eb195b1`, R3/P66 `1836ebe` (2026-11-11). Testes deles rodados de novo: passam.
- Feito nesta rodada (push liberado e feito; ls-remote origin e github = `a28939a`):
  `5eb18cd` Pester novo do rollback depois da troca; `b6b9a0b` P63 POSIX renomeia a parte e confere antes
  de apagar; `9bd8895` P68 teto 1.000.000 linhas no fecho + stop token na verificacao; `a28939a` P69 teto
  512 MiB de texto decodificado por planilha + teto de colunas sem `r`. Cada teste novo conferido por sabotagem.
- Suites: Windows completa 438/438 (3 skips de ambiente); Linux `build/debian/amd64/dev` 447/447 (1 skip).
- Clone WSL limpo em `a28939a`. Pacotes NAO regerados depois destes commits.
- Sem teste proprio: stop token da verificacao "sem mudanca" (P68) e corrida real do P63 (so a volta do
  nome foi provada por sabotagem).

## ESTADO 2026-11-15 (anterior, preservado)
- Build limpo Windows (656/656) e Debian WSL (667/667) em `5d79b9c`. Pacote Windows 0.9.98 `5d79b9c` em
  `dist\windows\amd64\msvc\final` (suite release 434/434). Pacote Debian NAO gerado ainda.
- Commit LOCAL sem push `9256869`: `qt-detection-tests.sh` (fixture vira clone em HOME/gitlab_repo; WSL fixture
  em build/ ext4; WSL exige trava bloqueando clone real). Push foi negado pela permissao automatica; pedir ok.
- Clone WSL: branch `dev` local criada com ok do dono a partir do GitHub (`git fetch <url github> dev`; o glab
  credential do WSL quebra com `parsing time "null"`). Esta em `5d79b9c` COM o patch do teste aplicado sem
  commit. Depois do push: `git restore tests/scripts/qt-detection-tests.sh` e `git pull --ff-only
  https://github.com/mauriciomenon/SsaConsultaRapidacpp.git dev`, entao `./scripts/package-debian.sh`.
- Limpeza `.clawness\work` aprovada pelo dono: 42,5 -> 1,66 GB; manifesto `.clawness\work\LIMPEZA-2026-11-15.md`.
- ATUALIZACAO: push de `9256869` liberado pelo dono e feito (ls-remote origin e github = `9256869`). Clone WSL
  limpo em `9256869` (restore + pull ff-only). `./scripts/package-debian.sh` OK: suite release 443/443
  (1 skip de ambiente, 332), `ssa_script_qt_detection` Passed, sem fixture sobrando em build/. Pacote
  0.9.98 `925686932e76` (zip, executavel, standalone, .deb) em `dist/linux/amd64/gcc/final` do clone WSL;
  log `$HOME/package-debian-9256869.log`. Falta: conferencia visual do dono (Windows/Debian) e `git pull` no Mac.

## ESTADO 2026-11-14 tarde (o bloco abaixo e o anterior, preservado)
- PC reiniciou; nada perdido. Push de `e2e354b` feito com ok do dono (ls-remote origin e github = `e2e354b`).
  `master` remoto andou 54fd883 -> 56c03c5 fora desta sessao (provavelmente Mac); `dev` nao afetada.
- D5 item (3) RESOLVIDO pela ideia do dono (1a, so o relatorio): janela do grafico com "Semana", "Mes",
  "Ano" (`showReportPeriod`), combo "Grafico SSA Executadas", card mostra so o periodo ou "Desatualizado".
  Assercoes de texto ajustadas com ok do dono (`PresentationFilterSmokeTest.cpp`); slot novo
  `macro_report_period_buttons_rerun_the_report_without_touching_the_panel`. Detalhes: control-list D5.
- Commits LOCAIS sem push: `688cf5d` (feature) e `5d79b9c` (teste QML do clique + reuso de
  `AdvancedWeekFilterViewModel::isoYearWeek`). Suite 434/434 (3 skips de ambiente). Nada visto em tela real.
- Push FEITO com ok do dono: `dev` = `5d79b9c` no GitHub e no GitLab (ls-remote conferido). Push na `dev`
  nao dispara CI em nenhum dos dois (ultimos runs GitHub: master 56c03c5; GitLab: `rev`).
- PROXIMA ACAO: dono olha em tela real: card Macro, combo "Grafico SSA Executadas", janela do grafico com
  Semana/Mes/Ano. Mac: `git pull` na `dev`.

## ESTADO ATUAL (ler primeiro; historico completo abaixo, copia em `handoffs/done/2026-11-14-000731.md`)
- Working tree limpo. HEAD local `e2e354b`. Remoto `dev` (GitHub e GitLab, ls-remote 2026-11-14) = `c1feba9`.
  1 commit LOCAL sem push: `e2e354b` (botao "Atualizar agora" na aba Atualizacao SAM das Preferencias).
- PROXIMA ACAO: quando o dono liberar: `git fetch --all`, `git push origin dev`, conferir
  `git ls-remote origin` e `git ls-remote github` (esperado `e2e354b` nos dois).
- Perguntas abertas ao dono (nenhuma bloqueia):
  (1) D5 item (3) botao "Atualizar" no card da macro: (a) nada, refazer ja e escolher a macro de novo no
  combo; (b) RECOMENDADA: texto de desatualizado diz como refazer (muda a assercao
  `PresentationFilterSmokeTest.cpp:610`, precisa ok); (c) botao (card guarda qual macro gerou).
  (2) Descricoes de 16, 2/13 e 3: dono disse em 2026-11-13 que nao tem condicoes agora; nada aberto.
  Cada uma vira branch propria, em sequencia, so com autorizacao dedicada.
  (3) Item 9 (P50-P52) adiado. (4) Nada visto em tela real (abas das Preferencias, botao novo, card).
  (5) Mac: `git pull` na `dev`. (6) Laptop ainda LIDACTION AC=0 e standby AC=0 (voltar: LIDACTION 1,
  standby-timeout-ac 30).
- D5 item (2) (stale na edicao do painel) DESCARTADO pelo dono. Detalhes: control-list secao D5.
- Testes: suite 434/434 (3 skips de ambiente 166, 237, 332) em `e2e354b`. Rodar com
  `C:\Qt\6.11.3\msvc2022_64\bin` na frente do PATH; QtTest direto so mostra saida com `-o arquivo,txt`;
  HelpAboutQmlTest e o ctest `ssa_qml_help_about_tests`.

## Historico (preservado inteiro)

Regras do dono e procedimentos: `.clawness/handoffs/done/2026-11-11-merge-pr10-rev.md` secao "Regras do dono"
(build so por PowerShell, sem `>`; temp em .clawness/work; docs so acrescentar; nunca editar teste existente sem ok).
Regra 2026-11-11: escolhas de UI reversiveis -> opcao recomendada + teste + alternativa como TODO.
[correcao 2026-12-09: sem fonte escrita do dono; a secao "Regras do dono" apontada nao tem esta
regra; regra do agente (Claude), nao do dono, nao usar ate o dono confirmar; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:152 (D15)]

Estado: remoto `dev` em `422721b`. Commits LOCAIS sem push (working tree limpo): itens 17, 12, 20, 14, 15, 8,
avaliacao 18/19, conferencia cruzada Python e teste de contrato de valores_originais; ultimo `6f3e362`.
Suite 425/425 (3 skips de ambiente).
Detalhes, testes e TODOs: `docs/plans/2026-11-04-control-list.md` secao D3; avaliacao 18/19 em
`docs/audits/2026-11-12-items-18-19-evaluation.md`.

Atualizacao 2026-11-12 manha: push feito com liberacao do dono; remoto `dev` em `e068381` no GitLab e no GitHub
(conferido com ls-remote). CI ainda nao lido.
Depois: teste de importacao com 4 planilhas novas de 11-11 numa copia do banco (ok, detalhes no control-list) e
correcao da nota do Prazo Limite (C++ nunca grava prazo_limite); commit local `57a0bb7` sem push. Achado lateral:
deadline_offset_days das analises de estoque sempre NULL (le prazo_limite vazio), decisao do dono.
Item 6 (ajuda em .txt) FEITO e commitado local `0aff84c` (suite 428: 425 ok + 3 skips; scanners limpos).
Sem push desde e068381. CI: push na dev nao dispara workflow (GitHub e GitLab so rev/master/MR).
M7 do item 19 conferido no banco real: 0 situacoes com espaco ou minuscula.
Proxima acao (antiga): dono ler o relatorio da manha e liberar push (`git fetch --all`, `git push origin dev`, conferir
`git ls-remote origin` e `git ls-remote github`, ler o CI depois sem esperar).
Laptop: powercfg LIDACTION AC=0 e standby AC=0 setados a pedido; voltar com LIDACTION 1 e standby-timeout-ac 30.
Sessao Python (ssa-consulta-rapida-pyqt6-e9): fatias 1 e 2 conferidas; fatia 3 (M1-M6, ssa_import_link opcao a) vem
para conferencia com banco das 1855 planilhas.

Perguntas abertas (decisoes do dono, nao bloqueiam): item 19 opcoes (a)-(e), M1 ALTA; item 18 opcao (b) recomendada;
item 20 TODO (f) relatorio SAM como lotacao; item 15 o painel dele passa a 650 px (pref salva); cabecalho do
FilterPanel sem folga em 1180x760; serial de data fora da faixa (paridade Python); itens 2/13, 3 (layout grande),
10 (arquivos de referencia), 16 (descricao do dono), 6, 9 ainda nao feitos. Nada validado em tela real.

Atualizacao 2026-11-12 fim da manha (decisoes do dono no control-list secao D4):
- Commits LOCAIS sem push depois de e068381: 57a0bb7, 0aff84c, c4d4aaa (item 19), 6882dd0 (18),
  01a30ee + af3bc5a (7), fb06d5d (6), 40cdb92 (10), mais o commit de docs desta atualizacao.
- Feito: 19 (M1, M4, M5, M9), 18 (etiqueta por termo), 7 (Campos no canto, icone), 6
  (docs/instalacao.txt, README do usuario; README antigo em docs/local/README-desenvolvimento.md,
  ignorado pelo Git), 10 (abas Linha do tempo e Transicoes na janela de detalhes, diagrama com
  SVG/PNG, linha do tempo mais nova em cima sem "visto em", rotulos, "#" e segundos).
- Assercao existente ajustada (contradizia o pedido): PresentationSmokeTest
  `timeline_tab_lists_situations_and_every_state_of_an_event`.
- Item 5: Python nao tem a conta; achado de classificacao de prazo (D4) espera decisao do dono.
- Pendentes do dono: push; 16 e 2/13 em sprint proprio; item 20 relatorio SAM (TODO baixa);
  M2/M3/M6/M8 do item 19; item 9; prazo das analises (D4).
- Nada validado em tela real.

Atualizacao 2026-11-12 meio-dia (dono: transicoes mais antiga em cima = manter; push liberado;
prazo opcao (a) aprovada):
- Push: GitHub `dev` = a4ac337 (conferido com ls-remote). GitLab RECUSOU: "HTTP Basic: Access
  denied" no fetch/push HTTPS de https://gitlab.com/mauricio.menon/ssa_consulta_rapida_cpp.git
  (credencial expirada). Depois que o dono autenticar: `git push origin dev` e conferir
  `git ls-remote origin` e `git ls-remote github`.
- PROXIMA ACAO (sessao nova): prazo opcao (a) = texto decide no prazo/vencida ("Dentro do Prazo"
  e "In Time" = no prazo; "Fora de Prazo" e "Exceed Time" = vencida; "Nao Aplica" com ou sem
  acento = nao se aplica) e `data_limite` so para "perto de vencer". Pontos a tocar:
  `domain::classifyDeadline` (ActivityAnalyticsTypes.cpp:471), `deadlineClassExpression`
  (ActivityAnalyticsSqlBuilder.cpp:261), deslocamento da projecao le `prazo_limite`
  (SqliteActivityAnalyticsProjection.cpp:256-261) -> `data_limite`, subir `kSchemaVersion` para
  reprojetar, contrato `docs/contracts/sam-ssa-analytics.md`. CONFLITO com teste existente:
  ActivityAnalyticsDomainTests.cpp:84 ("Dentro do Prazo", -1 => Overdue) e :91-92 ("Dentro do
  Prazo", sem deslocamento => NotApplicableOrUnknown); ActivityAnalyticsProjectionTests.cpp:57,
  108, 124 usam `prazo_limite` numa tabela sem `data_limite`. Mostrar ao dono quais assercoes
  mudam (e por que) antes de editar, como pede o AGENTS.md.

Atualizacao 2026-11-12 tarde: GitLab reautenticado; `dev` = aa6360b nos dois remotos. Depois,
prazo FEITO no commit LOCAL 167cc44 (regra do dono: com data a data vence; sem data o texto vira
`on_time_status` "No prazo (sem data)"; deslocamento por `data_limite`; impressao digital v3;
contrato sam-ssa-analytics.md secao 9.7). Assercao ajustada com ok do dono:
ActivityAnalyticsDomainTests.cpp "Dentro do Prazo" sem data. Fixtures das analises trocaram a
coluna `prazo_limite` por `data_limite`. Suite completa verde. Push do 167cc44 bloqueado pelo
classificador do modo auto: o dono roda `git push origin dev`.

Atualizacao 2026-11-12 tarde/noite (sessao 671ee72c): mais 4 commits na `dev` depois do 167cc44:
`7f17e5b` (C4702 de cabecalho Qt fora tambem no Release), `55de778` (pasta curta `build\w\...\msvc22\rel`,
qmlcache abaixo de 250 caracteres), `df9e6d5` (janela de detalhes: abas abaixo do grafo, sem dados so a
mensagem, situacao da execucao parcial depois da data e "1 de 3" sem a palavra estado, sem a linha "Datas vem
das planilhas diarias"; teste novo falha sem a correcao), `ed12185` (CHANGELOG). Push: GitHub em `ed12185` em
12/11 ~16:26; GitLab recusou a credencial de novo naquela hora (Mac sem as correcoes, puxa do GitLab).
Conferido 2026-11-13: `git ls-remote origin` e `git ls-remote github` = `ed12185`, igual ao local; o push do
GitLab saiu depois da sessao. Dono: banco do Mac e anterior (sem historico, esperado).

Atualizacao 2026-11-13: o computador travou e fechou as sessoes. Conferido: working tree limpo, sem stash,
reflog normal, nenhum -wal/-shm/-journal em `~/.ssaconsultarapida` nem em `data`. `rev` em `a97ab78` nos dois
remotos, contida na master `54fd883` (PR 10 mergeado 11/11 20:22) e na `dev` (criada 11/11 22:43 da master,
autorizada pelo dono). Proxima acao: no Mac `git pull` na `dev` (esperado `ed12185`) e conferir a linha do
tempo; depois seguir os pendentes do dono (16, 2/13, M2/M3/M6/M8 do item 19, item 9, nada visto em tela real).
Laptop ainda com LIDACTION AC=0 e standby AC=0.

Atualizacao 2026-11-13 tarde/noite (sessao bdce0139): push liberado e feito (`f6d6e22` nos dois remotos,
ls-remote conferido). Dono aprovou: Preferencias em abas com seletor de campos dos avancados (regra: toda
opcao interna tambem nas Preferencias, organizada), M8 e recomendacoes de M2/M3/M6; item 9 depois; 2/13 e 3
(e 16 se grande) em branches por feature, em sequencia, so com autorizacao dedicada quando ele mandar as
descricoes. Commits LOCAIS sem push: `1074708` (abas), `f9ae38a` + `582f85c` (M3), M2+M8 (commit depois da
suite). M6 NAO feito: pergunta ao dono (control-list D5, opcoes a/b/c; muda tambem FilterPanelSmokeTest:473).
Suite 434/434 depois das abas. Ambiente: PATH com Qt 6.12.0, build dev com 6.11.3: rodar testes com
`C:\Qt\6.11.3\msvc2022_64\bin` na frente do PATH; executavel de teste so mostra saida com `-o arquivo,txt`.
TODO do D5: SAM refresh e linhas por pagina nas Preferencias; nada visto em tela real.
M2+M8 commitado `d72373f` (suite 434/434, 3 skips de ambiente). `dev` 4 commits a frente do remoto, sem push.
Proxima acao: dono responde M6 (a/b/c), libera push, manda descricoes de 16, 2/13 e 3.
Depois (mesma noite): push de `d72373f` feito (dois remotos conferidos). Dono escolheu M6 (a) "sem deixar nada
dubio": feito em `f5ffa07` com comparacao por termos (forma antiga das preferencias reais segue marcando
Baixar). Linhas por pagina + aba Atualizacao SAM: `fa73639`. Suite 434/434; help_about 17/17. Commits
`f5ffa07` e `fa73639` LOCAIS sem push. Dono: "somente as descricoes, aguarde ainda" = nao abrir 16, 2/13, 3.

## Fechamento 2026-11-13 noite (creditos acabando; dono pediu handoff)
- Branch `dev`. Remoto (GitHub e GitLab) em `d72373f`. LOCAIS sem push: `f5ffa07` (M6), `fa73639`
  (linhas por pagina + aba Atualizacao SAM), `c1feba9` (revisao da M6 em docs). Push so com ok do dono:
  `git fetch --all`, `git push origin dev`, conferir `git ls-remote origin` e `git ls-remote github`.
- Feito nesta sessao (detalhes em `docs/plans/2026-11-04-control-list.md` secao D5): Preferencias em 6 abas
  (Aparencia, Detalhes, Tabela com linhas por pagina, Filtros avancados, Importar planilhas, Atualizacao SAM);
  item 19 M2, M3, M6, M8. Componentes compartilhados novos: `AdvancedCardChoiceList.qml`,
  `PageSizeSpinBox.qml`, `SamRefreshSettings.qml`.
- Testes novos: HelpAboutQmlTest `preferences_tabs_include_the_advanced_filter_cards` (conta 6 abas; era 5
  no proprio commit 1074708), `preferences_hold_the_rows_per_page_and_the_sam_refresh_options`;
  PresentationFilterSmokeTest `macro_report_covers_the_execution_range_typed_in_the_panel`,
  `macro_report_counts_the_grid_search_and_says_when_the_grid_changed`. Assercao existente ajustada com ok
  do dono: FilterPanelSmokeTest:443 (string do Baixar).
- Revisao M6: SQL muda de "nao contem" para "exato" (NOCASE); banco real 103.330 SSAs limpas, 0 diferencas;
  o painel ja regravava como exato ao clicar em atalho; Python exclui por codigo. Nao conferido se a
  importacao faz trim da situacao.
- Pendentes do dono: descricoes de 16, 2/13 e 3 (branch por feature, em sequencia, so com autorizacao
  dedicada; dono disse "aguarde ainda"); item 9 (P50-P52) depois; TODOs D5: "Atualizar agora" na aba SAM,
  stale ja na edicao do painel, botao Atualizar no card; nada visto em tela real; Mac: `git pull` na `dev`.
- Ambiente: PATH com Qt 6.12.0, build dev 6.11.3 (prepend `C:\Qt\6.11.3\msvc2022_64\bin`; executavel de teste
  so mostra saida com `-o arquivo,txt`). Laptop ainda LIDACTION AC=0 e standby AC=0.
- Retestes finais no HEAD `c1feba9` (2026-11-13 noite): build completo sem erro; suite 434/434 (3 skips de
  ambiente: 166, 237, 332), 180,8 s. Working tree limpo.
- PROXIMA ACAO: dono libera push dos 3 commits locais e manda as descricoes de 16, 2/13 e 3.
- Push feito com ok do dono: `dev` = `c1feba9` no GitHub e no GitLab (ls-remote conferido). Nada local
  pendente. Proxima acao: descricoes de 16, 2/13 e 3; TODOs D5 se o dono pedir.
- 2026-11-13 noite, dono "de acordo" com: fazer (1), descartar (2), decidir (3) depois da leitura.
  (1) FEITO, commit LOCAL `e2e354b` sem push: botao "Atualizar agora" na aba Atualizacao SAM; teste novo
  HelpAboutQmlTest `preferences_sam_tab_runs_the_refresh_only_when_enabled`; suite 434/434 (3 skips);
  clang-format, qmlformat, qmllint, detect-secrets e trufflehog limpos. (2) DESCARTADO. (3) espera o dono:
  refazer ja existe escolhendo a macro de novo no combo; opcoes no control-list D5. Dono nao tem as
  descricoes de 16, 2/13 e 3 agora. PROXIMA ACAO: dono decide (3) e libera o push de `e2e354b`.

**Autostart:** no

Owner screen rules: all of them in docs/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
