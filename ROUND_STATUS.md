# Status Da Rodada

## Branch `v0.9.116-dev` - 2026-12-25 00h1x (release 0.9.116; vale junto com a de 2026-12-24 17h4x, logo abaixo)

- Ordem do dono, 2026-12-24. ~22h45: "crie pontos de entrega, estabilizacoes que chegam ao main, releases quando
  valer. nao saia alterando tudo ad infinitum sem commit push pr e politicas de branch,". ~23h4x, a pergunta "Posso
  mesclar o PR 25 na `master` e rodar `git push origin master` para igualar o GitLab, assim que o check `windows`
  passar?": "sim". ~23h50: "vamos caminhar a um ponto de entrega definido em release ok, ao final ter uma compilacao
  final release tag handoff docs mds atualziados etc. comece imediatamente atualziando handoff e mds por causa do
  tamanho do contexto, ja em 86%". Leitura do Claude: o ponto de entrega deste ramo e a release 0.9.116.
- Checks do PR 25 no `7e305b59` (o codigo que vai para a release), lidos as 00h11: passaram `linux` (28m05s), `macos`
  (16m54s), os dois `sam-tabs`, Analysis (CodeQL), lint, a trava de remocao de testes, backlog-check, gitleaks,
  trufflehog, personal-data e os robos de revisao (Greptile: nenhum problema acionavel); `windows` ainda rodando
  (comecou 23h24; o resultado entra na secao "Resultado do release 0.9.116" das notas da versao); "DeepSource:
  C & C++" falhou e NAO foi lido (os apontamentos so aparecem no painel dele, com o login do dono).
- Pacote do `7e305b59` (00h05, sem testes, saida 0): o portatil abriu sem janela numa copia do banco (saida 0 em 28 s,
  tabela 1290/104994, nenhuma linha `database is locked` nem `Activity analytics unavailable` no log); zip, instalador
  e portatil extraidos (1741, 1742 e 1742 arquivos) sem caminho com usuario, nome da maquina nem e-mail.
- Commit `release: 0.9.116`: secao 0.9.116 do `CHANGELOG.md` (o que estava em "Nao publicado") e
  `docs/release-notes-v0.9.116.md`. So muda documento; o codigo e o do `7e305b59`.
- Depois, na ordem do rito (`docs/development/build-run-test.md`, "Release (tag)"): CI do PR 25 verde no commit de
  release, merge com commit de merge (o repositorio nao aceita squash), `master` igual no GitHub e no GitLab, tag
  `v0.9.116` no commit de merge, pacotes locais Windows amd64 e Debian amd64 feitos na tag, abertos numa copia do
  banco e varridos (caminho com usuario, e-mail, nome da maquina), release no GitHub com zip, instalador, `.deb` e
  `SHA256SUMS`. macOS e arm64 (`release.yml`) continuam segurados. O resultado entra na secao "Resultado do release
  0.9.116" de `docs/release-notes-v0.9.116.md`.
- NAO rodou ate este commit: testes do preset `release` (rodam no pacote da tag), janela real (P202, P207), rodada na
  bateria. "DeepSource: C & C++" do PR 25 nao foi lido.
- Fica para o ramo seguinte (`v0.9.117-dev`, que so abre com ordem do dono): a lista "INICIO DA 0.9.117" de
  `docs/handoff/handoff-atual.md`.

## Branch `v0.9.116-dev` - 2026-12-24 17h4x (vale esta secao, junto com as de baixo)

- Quarto lote, 4 commits de codigo: `3e475f3d` (o teste do SAM registra `ActionButton`; ele falhava no `42e2f740`),
  `cdb592eb` (P194: o limite de 60 s dos testes de tela do script segue a velocidade medida, e o nivel rapido mede),
  `ec7749fd` e `772d4bb3` (P204: a planilha que nao e de SSA deixa de ser lida ate o fim e aparece como "Ignorado"; a
  rodada que gravou parte e falhou em parte e "Importacao parcial concluida"; a SSA aberta mais nova que STE/SCA vem
  com numero, situacao e arquivos). Detalhe nas linhas P204, P194 e P202 do backlog.
- Rodou sobre o codigo desses commits (tomada, fator medido 1,82, sem suspensao no meio): suite completa, 660 testes,
  nenhum falhou, 3 pulados (`infra.rotating log writer reports a failed flush`, `infra.import defers a source changed
  during capture and retries it next run`, `ssa_icon_artifact_tests`), 1558 s; `all_qmllint` limpo; cppcheck e jscpd
  nos arquivos mudados, sem achado; semgrep `p/c` e `p/security-audit` em `src` e `app` inteiros, 0 achado (so 11 das
  225 regras dos pacotes se aplicam a este codigo); teste UNC, 59 assercoes.
- Revisao externa do diff: pi e omp (resultado na linha P204). Codex so depois das 17h52; Devin sem cota.
- Textos de tela do P204: nenhum foi pedido pelo dono; ficam em reserva ate ele responder ao questionario de
  `Downloads\Temp\revisao_2026-12-23\lote4\questionario\questionario.html` (7 itens).
- NAO rodou: preset `release`, pacote, janela real, Linux, macOS, rodada na bateria, capturas do item 31 da revisao.
- Proximo: push, clones locais, portatil em `binarios_recentes`, PR para a `master`, Codex, P202 em janela real, P203
  e P131.
- Nota 18h1x: a parte de captura do teste da janela de resultado espera as barras de rolagem assentarem (a captura
  das 17h50 saiu com a barra da tabela por cima dos numeros; P206); depois disso, 18h00, build do `dev` e os 26 testes
  da area passaram. Dono, ~17h58 e ~18h01: aceita os textos como estao, pede "a mesma otimizacao nos testes" mais tarde
  (P205) e fica fora por umas 3 h com tela, build e testes liberados; merge, tag e release continuam so com ordem dele.
- Nota 18h4x: publicado `c1121ce0` no GitLab e no GitHub as 18h11 (6 commits depois do `42e2f740`), sem PR ainda. O
  Codex revisou os commits e achou 4 pontos, conferidos no codigo e corrigidos (linhas P204 e P194 do backlog): a linha
  da SSA aberta mais nova que STE/SCA termina com a situacao que vale no fim (a linha terminal mais nova decide, nao a
  que a linha cita), e cada SSA conta uma vez (contava duas quando as planilhas da rodada e a linha do banco davam o
  mesmo aviso). Rodou sobre a correcao: os 2 testes novos falharam com ela desligada; 127 testes da area; nivel rapido,
  655 testes, nenhum falhou, 3 pulados, 161 s; capturas nos dois temas olhadas. Suite completa: roda antes do push.
- Permissoes (ordem do dono das 18h01): a sessao nao consegue gravar `~/.claude/settings.json` (o guard do Clawness
  pede confirmacao e o dono esta fora; `blockWritesOutsideWorkingDirectories` e o hook block-heredoc recusam). Ficou
  um script testado para o dono rodar: `Downloads\Temp\claude_config_2026-12-24\aplicar_config_claude.ps1`.
- Nota 19h4x: commits sobre o `c1121ce0`: `cdbf1cbe` e `faa373f7` (respostas a primeira revisao externa, nota 18h4x),
  `d4f13e42` (P204: a importacao de mais de 64 arquivos e gravada em lotes; agora a rodada conta a SSA uma vez e diz a
  situacao que vale no fim. O registro anterior dizia "uma vez por rodada" sem o Claude ter lido o laco de lotes) e
  `b5906fb8` (P207: o nome da aba "Consulta" na cor e na fonte do tema; achado do Claude, nao pedido pelo dono).
  Rodou sobre o `b5906fb8` (tomada, fator medido 1,13): suite completa, 664 testes, nenhum falhou, os mesmos 3
  pulados, 1172 s, dos quais 605 s so do `ssa_qml_help_about_tests` (P205). Cada teste novo foi visto falhar sem a
  correcao. Janela principal antes e depois, comparada pixel a pixel nas 3 larguras do SAM: mudam so as letras de
  "Consulta", o relogio e o cursor do campo de busca; a aba mede 54 x 21 px antes e depois (fonte do programa).
- Terceira revisao externa (19h25, sobre `faa373f7..b5906fb8`: Codex, pi e omp; Devin sem cota), conferida no codigo,
  4 pontos reais, corrigidos no commit seguinte a esta nota: (1) o conjunto de SSAs da rodada era alterado dentro do
  lote; um lote que grava e depois perde o resumo por uma excecao deixava a SSA no conjunto e nenhum lote seguinte a
  contava; (2) a lista de uma gravacao ficou sem limite (6 textos por SSA avisada) em toda importacao; (3) o log
  repete a linha quando a linha guardada e a propria linha terminal da rodada (o mesmo arquivo importado de novo; ja
  era assim); (4) faltam dois testes: o nome da aba seguir a opcao de tamanho de fonte, e o log ter uma linha so numa
  importacao que da certo.
- NAO rodou ate aqui: preset `release`, pacote, janela real, Linux, macOS, rodada na bateria, CI (ainda sem PR).
- Nota 20h4x: a terceira revisao externa esta respondida no `9fcc330a` (P204: as SSAs repetidas saem no ponto em que o
  resumo do lote entra na soma; a lista de uma gravacao volta ao limite de 20; o log nao repete a linha do mesmo par)
  e no `0726490d` (P207: teste de que o nome da aba "Consulta" segue a opcao de tamanho de fonte). Rodou sobre o
  `0726490d` (tomada, fator medido 1,44): suite completa, 667 testes, nenhum falhou, os mesmos 3 pulados, 1019 s, dos
  quais 414 s do `ssa_qml_help_about_tests` (P205).
- Quarta leitura externa (20h09, sobre `9d3e4781..0726490d`): Codex e omp sem achado; Devin sem cota; pi com 3 pontos,
  conferidos no codigo: (1) real, so de teste, respondido no `5da16712`: nenhum teste segurava o limite de 20 da lista
  de UMA gravacao (o teste em lotes nao ve, a soma dos lotes tambem corta); teste novo com 21 SSAs numa gravacao,
  visto falhar com o limite tirado de proposito (21 == 20); (2) nao procede: o teste em lotes falhou (20 == 21) com
  o defeito que o pi descreveu, posto de proposito; (3) nao se aplica aos dados de hoje, sem mudanca: a linha de log
  so repetiria se a data guardada tivesse outro formato, e as 104.994 linhas da copia do banco tem o mesmo. Detalhe:
  linha P204 do backlog.
- Rodou sobre o `5da16712` (muda so teste e contrato; tomada): os 13 testes da area, os 4 testes novos repetidos 15
  vezes e o das abas do SAM, sem falha; nivel rapido, 661 testes, nenhum falhou, os mesmos 3 pulados, 153 s. A suite
  completa NAO rodou de novo sobre ele: os 7 testes lentos de tela nao usam o arquivo mudado.
- NAO rodou ate aqui (20h4x): preset `release`, pacote, janela real, Linux, macOS, rodada na bateria, CI (ainda sem
  PR); um lote que grava e depois lanca excecao, de ponta a ponta (a porta nao tem ponto de teste para isso).
- Nota 23h0x, PR 25 (`v0.9.116-dev` para a `master`, aberto as 20h40, sem merge). Checks do `6498a743`: passaram
  `linux`, `macos`, os dois `sam-tabs`, lint, CodeQL, gitleaks, trufflehog, personal-data, a trava de remocao de
  testes, backlog-check e os robos de revisao; `windows` falhou em 1 de 667 testes
  (`options_user_default_keeps_filters_widths_and_sam_refresh`: 1 filtro salvo onde esperava 2); "DeepSource: C & C++"
  falhou e NAO foi lido (os apontamentos so aparecem no painel dele, com o login do dono, como no P165 e no P175).
- Os 8 comentarios dos robos do PR 25, conferidos no codigo. Procedem 5: (cubic 2) o leitor de XLSX perguntava ao
  consumidor depois de ler a linha seguinte ao pedaco, entao um defeito nessa linha ainda terminava o arquivo como
  falha: `6e01a540`, com o caso que sobra escrito no contrato (um salto de numeracao que enche o pedaco); (cubic 6) o
  log da exportacao de imagem dizia "Unknown error" para sufixo sem formato de imagem: `ed78e8b8`; (cubic 4, 5 e 7) os
  dados de um teste e duas frases de contrato: `b92d912d`. Nao procedem 3: (Amazon Q) o `QDebug` ja poe o espaco entre
  os itens; (cubic 1) a lista da rodada tem sempre min(20, SSAs contadas); (cubic 3) `skippedRows` conta so as linhas
  lidas, de proposito, como o contrato diz.
- Leitura externa dessas respostas (21h12 a 21h27: Codex, pi e omp; Devin nao tentado, sem cota o dia todo): pi sem
  achado. Codex: 1 defeito real na primeira forma do conserto da exportacao (o `QImageWriter` ficava vivo durante o
  `commit` do `QSaveFile`, e a doc do Qt da o dispositivo ao writer pela vida toda dele); corrigido antes do commit, o
  writer acaba antes do `commit`. Codex e omp: a frase errada do contrato `external-commands.md` ficava sem aviso;
  agora ela mesma aponta a correcao. omp: num erro de dispositivo o log usaria o texto do writer; o log so usa o motivo
  do writer para formato sem suporte, o resto e do arquivo.
- O teste que falhou no `windows` existe na `master` desde 09/12 e este ramo nao mexeu nele. O defeito e do teste: a
  espera dele por `main_layout == "a"` ja nasce verdadeira, e ele lia o arquivo salvo antes de os salvamentos chegarem
  (um salvamento pedido com outro em curso espera o laco de eventos). Reproduzido aqui com a fila de trabalho presa ate
  a leitura (o mesmo 1 contra 2) e corrigido no `5dd0f958` com UMA espera acrescentada, pelo `"b"` antes do "Carregar
  padrao"; nenhum assert mudou e o programa nao mudou. Escolha do Claude, nao pedida pelo dono. Com a espera, o slot
  passou 20 vezes seguidas e o executavel inteiro passou (93 slots, 32,6 s).
- Suite completa das 21h19 sobre as respostas (antes dos dois ultimos ajustes): NAO saiu limpa. 665 de 669 sem falha,
  nenhum assert falhou, 4 testes parados por tempo (`ssa_qt_presentation_tests`, `ssa_qml_sam_tabs_tests`,
  `ssa_qml_analytics_charts_tests`, `ssa_qml_help_about_tests`), 4579 s com a trava de build (21h19 a 22h36). Causa
  medida as 22h41: 6 processos `powershell.exe` de outra sessao (experimentos de `scada_revisao_2026-12-24`), sem
  processo pai, usavam 3,7 dos 8 nucleos desde 20h29 e 21h05; a sessao dona foi avisada e o Claude nao tocou neles. As
  22h50 a CPU estava em 18%.
- Dono, 22h4x, palavra por palavra: "crie pontos de entrega, estabilizacoes que chegam ao main, releases quando valer.
  nao saia alterando tudo ad infinitum sem commit push pr e politicas de branch,". Leitura do Claude: fechar este ramo
  (commit, push, respostas no PR, merge na `master` com o `windows` verde) antes de abrir trabalho novo; o proximo
  trabalho vai num ramo novo depois do merge.
- Rodou sobre o `5dd0f958` (tomada, fator medido 1,30, 22h54 a 23h14): suite completa, 669 testes, nenhum falhou, os
  mesmos 3 pulados, 1191 s, dos quais 555 s do `ssa_qml_help_about_tests`; os 4 que tinham parado por tempo passaram
  (`ssa_qt_presentation_tests` 32,8 s, `ssa_qml_sam_tabs_tests` 18,5 s, `ssa_qml_analytics_charts_tests` 70,0 s). Antes
  dos commits: os 2 testes novos falharam sem as correcoes (21h10: "xlsx row index out of supported range" e o log com
  "Unknown error"); rotulo `import`, 211 de 211, e a area, 29 de 29 (21h16). Pacote do `6498a743` (20h56) aberto sem
  janela numa copia do banco, sem erro no log; portatil em `binarios_recentes`.
- NAO rodou (23h2x): testes do preset `release` (o CI do PR roda), janela real (dono no computador), Linux e macOS
  locais (o CI do PR passou nos dois no `6498a743`), rodada na bateria, tempo por slot do P205, Devin (sem cota);
  "DeepSource: C & C++" nao lido.

## Branch `v0.9.116-dev` - 2026-12-24 15h2x (vale junto com a de cima e a de baixo)

- Terceiro lote da revisao (P200): 8 commits, `b1a5dc35` a `c042a959`, 92 arquivos. Push e PR para a `master`
  autorizados pelo dono (14h43 e 15h19); merge, tag e release, nao. Item por item: secao 8 de
  `docs/plans/2026-12-23-revisao-codigo.md`.
- Novo do dono (15h2x): o resultado de uma importacao boa parece uma falha (P204). Causas lidas, nada mexido ainda.
- Antes dos ajustes pedidos pelos revisores: build do `dev` as 14h24, 276 passos, 0 erro e 0 aviso; nivel rapido as
  14h30 (bateria, CPU 88%) parado em 639 de 648, 3 falhas: um teste novo com defeito (corrigido e passou) e 2 dos 3
  testes de tela do `cmake/RunHermeticGuiSmoke.cmake`, mortos pelo limite fixo de 60 s (P194).
- Depois dos ajustes: compilacao conferida arquivo por arquivo, `cppcheck`, formato e os hooks dos 8 commits, limpos.
  NAO rodou ainda sobre o codigo final: build inteiro, nivel rapido, `all_qmllint`, os 7 lentos, `semgrep`, `release`,
  Linux, macOS e janela real.
- Achado: no nivel rapido a velocidade nunca e medida (`scripts/lazy_scripts/test-windows.ps1`, "sem medicao de
  velocidade"), entao as esperas do P194 valem a base nele. Correcao nesta rodada, com o limite dos 3 testes acima.

## Branch `v0.9.116-dev` - 2026-12-24 (a fila das de baixo continua)

- Revisao de codigo pedida pelo dono em 2026-12-23, em dois lotes: 18 commits por assunto depois do `83d52b6b`, com commit
  e push autorizados em 2026-12-24 ("continue, pode fazer"). So o ultimo foi compilado; os do meio, nao. O que mudou, as
  mudancas de comportamento, os 31 itens que sobraram e a validacao: `docs/plans/2026-12-23-revisao-codigo.md` (P200 do
  backlog). Proximo: o terceiro lote, com os itens que tem um conserto so.
- Build e testes (2026-12-24, 04h33 a 05h01, sobre o codigo do ultimo desses commits): build do preset `dev` sem erro nem
  aviso, `all_qmllint` limpo, suite inteira em duas partes: nivel rapido com 640 testes e os 7 lentos de tela, 0 falha,
  3 pulados. Nao compilados: preset `release`, Linux e macOS.
- Novos no backlog: P201 (o build incremental para depois que o Vulkan SDK e atualizado) e P202 (aba do SAM vazia com o
  computador ocupado).
- SAM: a pagina aceita gerar e exportar relatorio por automacao (3 de 3 exportados num Edge separado); o programa ainda
  nao gera relatorio sozinho. Nota no P131.
- Paridade com o Python: lado C++ medido em 2026-12-23; P70, P74 e P118 fechados sem rodar o Python e sem mudar o C++
  (`docs/plans/2026-12-22-paridade-python-verificacao.md`, secao 10). Achado ao medir: P203 (1.372 relacoes do
  relatorio do SAM que nenhuma tela mostra).

## Branch `v0.9.116-dev` - 2026-12-22 22h2x (vale junto com a de 05h50 abaixo)

- Dono 2026-12-22: "arrumar"; a fila do inicio da 0.9.116 comecou.
- CI do `master` no `36c5b848` (push 21/12 08h14 UTC): tudo verde, o job windows inclusive.
- P199: o CodeQL agendado falhava desde 07/12 ("No space left on device" no runner); o workflow ganhou dois passos
  que liberam disco e medem a folga. Prova pela execucao manual no `v0.9.116-dev` (resultado no backlog).
- Clone WSL: so a referencia `github/master` estava velha; `git fetch github` la. Clone irmao `~\git` estava na
  historia antiga de antes da reescrita do P176; realinhado para a `master` nova (`36c5b848`), detalhe no P176.
- 23h3x: P198 (2) e (4) Linux FEITOS (4 testes de volta, 1 slot novo e o gancho `setHoldAfterStart` pela revisao do
  Codex; Windows 10/10 e nivel rapido 634/634; Linux 10/10 com 24 slots, mutacoes e P198 (4) 20/20; macOS sem acesso).
  P84 medido (HEAD 43,6 s x `b82904f` 33,8 s, +29%; pico +51%). P118/P70 relidos no Python e P74 conferido por leitura
  (notas no backlog). Plano da verificacao por execucao: `docs/plans/2026-12-22-paridade-python-verificacao.md`.

## Branch `v0.9.116-dev` - 2026-12-21 05h50 (vale esta secao)

- Release 0.9.115 publicado: merge da PR #24 (`36c5b848`), tag `v0.9.115`, pacotes Windows e Debian conferidos,
  release no GitHub (Latest). Detalhe em `docs/release-notes-v0.9.115.md`, secao "Resultado do release 0.9.115".
- Ramo `v0.9.116-dev` aberto da `master` (`36c5b848`) com a ordem do dono ("criar o branch 116 dev mas sem comecar"):
  so `d286b8a8` (versao 0.9.116, como o `180fdc59`) e este commit de docs. Nenhum item da fila comecou; a fila do
  inicio esta no topo de `docs/handoff/handoff-atual.md`.
- CI do `master` no `36c5b848`: o job windows ainda rodava as 05h47; ler no proximo push.

## Branch `v0.9.115-dev` - 2026-12-21 03h45 (release 0.9.115; vale junto com as de 03h15 e 02h45)

- Dono 03h3x: "quero fechar esse release e criar o branch 116 dev mas sem comecar"; a fila do inicio da 0.9.116 (P198
  (2) e (4), P84, P74, P118/P70) esta no topo de `docs/handoff/handoff-atual.md`.
- Commit `release: 0.9.115` (CHANGELOG e `docs/release-notes-v0.9.115.md`). Depois: CI da PR #24 verde, merge, tag
  `v0.9.115`, pacotes Windows e Debian locais conferidos, release no GitHub, ramo `v0.9.116-dev`.
- Copias de teste do P191 (`copia`, `copia2`, 3.486.781.092 bytes) apagadas com a ordem do dono ("sim");
  manifesto em `Downloads\Temp\p191_2026-12-20\manifesto_apagados_2026-12-21.txt`; a copia de seguranca do banco real
  fica.

## Branch `v0.9.115-dev` - 2026-12-21 03h15

- P194 commitado em `27269e2f`; `ssa_qml_advanced_popup_tests` tambem 10 de 10 com todos os processadores ocupados.
- P198 (linha no backlog): o laco de graca do `terminateTree` para quando o desligamento forcado e pedido; teste novo
  `forced_shutdown_kills_an_admitted_start_without_a_grace_period`. Tres versoes, duas revisoes do Codex (so leitura)
  no meio. Medido: suite completa 641/641 (911 s) com a primeira versao; com a versao final, sam_refresh 10 de 10
  (19 slots cada) e nivel rapido 634/634 (118 s).
- Push dos dois commits depois da revisao do Codex da versao final.
- Nota 03h2x: publicados `27269e2f` e `d15801a6` (GitLab = GitHub). Dono: "anotar para verificar no linux e mac" a
  deteccao do codigo antigo pelo teste novo do P198 no POSIX: P198 (4) do backlog.

## Branch `v0.9.115-dev` - 2026-12-21 02h45

- O PC reiniciou as 01h30; dono 02h1x "continue, computador reiniciou" = OK do build, dos testes das areas, do
  commit, da suite completa e do push pedidos as 01h00.
- P194 validado local: build `dev` 02h22; os 8 testes que incluem `tests/smoke/MeasuredWait.h` passaram
  (`test-windows.ps1 -Regex`, fator medido 2,28 com CPU em 85%); `ssa_qml_advanced_popup_tests` 20 de 20 sem fator
  (11,6 a 12,4 s cada). Commit do P194 nesta hora.
- CI da PR #24 no `69728158` (run 50722212890): windows falhou em 3. Dois sao o P194 (o mesmo slot do
  advanced_popup e o `activity_analytics` com "QML component load timed out"). O terceiro e novo: P198
  (`ssa_qt_sam_refresh_tests`, slot `forced_shutdown_prevents_a_concurrent_process_start`, sentinela existe).
  Linux, macOS, lint, trava e seguranca verdes; codereviewbot LGTM 03h35.

## Branch `v0.9.115-dev` - 2026-12-21 01h00

- Publicado ate `69728158` (docs de 2026-12-20 21h40); CI da PR #24 nesse commit em andamento as 00h40.
- P194, causa achada: o `AdvancedGridFixture` desistia da carga do QML depois de 1000 ms fixos com erro vazio e
  nao mostrava a janela; o slot seguia e falhava no `isExposed()`. Reproduzido aqui com carga (5 de 8 execucoes).
  Correcao no working tree (staged, sem build): erro nao vazio em toda saida do fixture e
  `ssa::tests::qmlLoadWaitMs()` nas 38 esperas de carga do QML de 5 arquivos de teste. Detalhe na nota do P194.
- Falta: build `dev` e os testes das 5 areas (pede OK do dono), depois commit e push.

## Branch `v0.9.115-dev` - 2026-12-20 21h40

- Publicado ate `ac08c546` (`git ls-remote origin` e `github` iguais as 21h35): `0a78201e` (P151 (26)) e `ac08c546`
  (docs do P191). Working tree limpo; nada rodando; sem BUILD_LOCK; nenhum processo SSA aberto.
- CI da PR #24 no `ac08c546`: linux, macOS, analises e seguranca verdes; windows FALHOU em
  `ssa_qml_advanced_popup_tests` (639/640), slot `hidden_advanced_card_leaves_the_grid_and_the_macro_row_keeps_its_height`,
  janela nao exposta mesmo com a espera medida de 6,4 s (run 50598947883). Terceira falha do mesmo slot: nota no P194.
  DeepSource C & C++ vermelho (apontamentos antigos). codereviewbot LGTM duas vezes (03h51 e 04h56); nada a responder.
- Proximo: causa do P194, medicao do P84 (`b82904f` x HEAD, 60 planilhas, Release), P74 (destrutor,
  `MainViewModel.cpp:170` `tabs_.clear()`), releitura do Python para P118 e P70.
- Copias de teste do P191 (`Downloads\Temp\p191_2026-12-20\copia`, 1,8 GB, e `copia2`, 1,4 GB) esperam o OK do dono
  para apagar; a copia de seguranca do banco real fica.

## Branch `v0.9.115-dev` - 2026-12-20 04h55

- Publicado `afeb7687` (P157 (9) e (13)); pacote portatil no `binarios_recentes`. Local sem push: `0a78201e` (P151
  (26), gravacao final das preferencias que falha espera o usuario; rapida 634/634, help_about ok), esperando o job
  windows do CI de `afeb7687`.
- P191, dono 04h2x "sim": relacoes religadas no banco real (detalhe na linha P191 do backlog): 6.317 arestas e 2.278
  pares de volta, SSAs, eventos e observacoes iguais; copia de seguranca em
  `Downloads\Temp\p191_2026-12-20\backup_banco_real_2026-12-20T04-53-16`.
- Atualizacao do Windows SDK 10.0.28000 pelo winget as 04h22 (nao foi o Claude) derrubou um build Release; o build
  seguinte, depois do instalador, funcionou.

## Branch `v0.9.115-dev` - 2026-12-20 03h20

- CI da PR #24 no `5d1762be` verde (menos DeepSource C & C++, apontamentos antigos): windows 46m25s. codereviewbot
  LGTM; nada a responder.
- Dono 02h4x, "e logico que sim" as duas recomendacoes e ao tema do usuario: P157 (9) (Aparencia "Faixa de baixo" e
  "Altura da faixa (px)"; Tabela "Ordenar por" e "Ordem"; "Renomear" e "Apagar" do tema do usuario) e P157 (13)
  ("Muito grande", 1,45). agy sem cota ate 2026-12-21: QML feita pelo Claude. 1a rodada: 3 falhas de tela reais
  (barra das cores 44 px fora da caixa na fonte normal; linha de ordenacao alargando a aba Tabela em "Maior" numa tela
  de 800 px; AppSpinBox preso no limite antigo), corrigidas. 2a rodada: os 4 arquivos QML (38/37/4/14) e a suite
  inteira 641/641 (2 pulados de sempre; help_about 607 s), log
  `Downloads\Temp\ssa_2026-12-20_saidas\verify_p157_9_13_v2_log.txt`.
- Dono pediu a lista do que importa: subagente leu backlog, handoff e ROUND_STATUS; citacoes conferidas. Topo: P191
  (6.317 arestas e 2.278 relacoes fora do grafo, decisao do dono), P118 (C++ x Python), P124/P125 (eventos e
  observacoes nao criados), P114/P151 (preferencias perdidas em silencio), P185, P49/P74, P84 (velocidade).

## Branch `v0.9.115-dev` - 2026-12-19 20h10

- CI da PR #24 no `c73ec04b` verde (menos DeepSource C & C++): windows 51 min, fator 1,39; help_about 569,82 s de
  1363 s, frozen_search 236,14 s de 598 s, analytics_charts 91,63 s de 195 s. Robos: CodeRabbit resumo,
  codereviewbot LGTM, DeepSource nota C; nada a responder.
- Dono 19h4x "continue": fila da 0.9.115. P157 (13), parte que a regra 40 ja decide: a tabela segue o "Tamanho da
  fonte" (letra, altura de linha e de titulo, largura padrao das colunas; largura ajustada fica) e a marca "f" fica
  com 11 px no minimo. agy sem cota ate 2026-12-21 (~15h): a QML foi feita pelo Claude. Working tree, build e testes
  rodando (`Downloads\Temp\ssa_2026-12-19_saidas\verify_table_font_log.txt`).
- P157 (9) levantado (agente so leitura, conferido no codigo): so mudam fora das Preferencias e nao estao nelas a altura
  da faixa de baixo (`bottom_pane_height`, so arrastando) e a ordenacao (`sort_column_key`/`sort_ascending`, so pelo
  titulo, mas entra no "Salvar como padrao" da Tabela); tema do usuario nao tem apagar nem renomear.

## Branch `v0.9.115-dev` - 2026-12-19 19h10

- CI da PR #24 no `4370fc1b` verde (menos DeepSource C & C++, apontamentos antigos), mas perto do limite: windows
  help_about 803,46 s de 874 s (92%), frozen_search 300,82 s de 346 s (87%), job windows 64,8 de 75 min no `490ccdda`.
- Dono 18h5x "arrume de forma adequada nao da para ficar repetindo teste longo por causa de pouca coisa": as bases dos
  testes lentos foram refeitas pela regra escrita no `CMakeLists.txt` com os logs do CI de 15 a 19/12 (Windows
  980 430 170 140 40 30 30; macOS 130 40 30 80 60 30 30; Linux 190 70 30 70 30 30 30) e o job windows do `ci.yml`
  passou de 75 para 130 min (2 vezes o mais lento). Conferido sem rodar teste lento: `ctest --show-only=json-v1` da os
  limites novos (fator 1 e 1,65) e `ssa_slow_gui_timeouts_applied` passa.

## Branch `v0.9.115-dev` - 2026-12-19 00h05

- FEITOS e publicados (PR #24 aberta): os 3 slots do titulo numa janela so (`85f00087`; 16,2 e 16,6 s contra 23,1 s
  em Debug) e os dois `const` (`78167c03`); a secao de 23h20 abaixo dizia "em andamento" (revisao cubic da PR #24).
- Dono 23h5x "continuar" sobre a recomendacao do power throttling (P44): `tests/smoke/PowerThrottlingOff.cpp` ligado
  pelo `CMakeLists.txt` aos 7 testes de `SSA_SLOW_TESTS`, so no Windows; build e os 7 rodando para comparar o tempo.
- Nota 00h15: RETIRADO antes do commit. Com ele o teste de referencia caiu para 5,1 s (fator 1,03; 6,4 s as 19h41 e
  8,2 s as 23h35), mas os testes longos nao ficaram mais rapidos (help_about 399,56 s contra 391,16 s; analytics_charts
  62,04 contra 61,99 s), e o frozen_search esgotou o limite de 216 s (base 210 x 1,03) aos 217,08 s. O limite ficou
  mais curto sem o teste ficar mais rapido. Arquivo guardado em `Downloads\Temp\ssa_2026-12-18_saidas\
  PowerThrottlingOff.cpp.retirado`; `CMakeLists.txt` igual ao backup de antes; build refeito sem ele.

## Branch `v0.9.115-dev` - 2026-12-18 23h20

- Ramo `v0.9.115-dev` criado da `master` (`15cea080`) com o commit de docs do resultado da 0.9.114 (`163ccd4d`) e a
  versao 0.9.115 (`180fdc59`); `v0.9.114-dev` apagado no GitHub, no GitLab e nos clones Windows e WSL (dono "sim").
- CI do `master` na tag `v0.9.114`: verde depois de rodar de novo o job windows (detalhe nas notas da 0.9.114).
- Em andamento (dono 23h0x): os 3 slots novos do titulo no `FrozenSearchQmlTest.cpp` numa janela so; os dois `const`
  que impediam mover no retorno (`SsaImportPolicy.cpp:857`, `SourceFileCapture.cpp:281`, triagem DeepSource no P175).
- Pergunta aberta ao dono: tirar os 7 testes lentos do power throttling (P44).

## Branch `v0.9.114-dev` - 2026-12-18 22h20

- RELEASE 0.9.114 PUBLICADO (GitHub Latest; tag `v0.9.114` -> `15cea080`, merge da PR #23; Windows e Debian amd64).
  Resultado em `docs/release-notes-v0.9.114.md`, secao "Resultado do release 0.9.114".
- Aberto: CI do `master` no commit da tag com o job windows rodando na hora do release; DeepSource C & C++ vermelho
  sem motivo lido; ramo da proxima versao depende de ordem do dono.

## Branch `v0.9.114-dev` - 2026-12-18 20h00

- 0.9.114 urgente (dono 19h0x: redimensionar coluna com o mouse "absolutamente quebrado"; larguras padrao das
  colunas novas "absurdas"). Correcoes no working tree, detalhe no P188 do `RECOVERY_BACKLOG.md`: cabecalho da
  tabela usa a secao certa (`index`, nao `column`), ultima coluna ao alcance depois de levar a barra ao fim,
  larguras padrao medidas das 69 colunas fora das 15 iniciais e largura salva igual ao padrao antigo lida como
  nao ajustada. Slots novos do FrozenSearch: 5/5 verdes as 19h34 (build so desse alvo).
- Varredura de baratos (pedido do dono): P177 (3)-(5) e o teste do P185 ja estavam feitos (backlog estava
  defasado); nenhum barato novo entrou. Agente da lentidao terminou: causa medida em P44 (power throttling).
- Rodando: build completo + suite (rapida + 7 lentos) sob a trava; verde = commit, PR, merge, tag `v0.9.114`.

## Branch `v0.9.114-dev` - 2026-12-18 15h45

- Release 0.9.113 publicado (GitHub Latest; tag `v0.9.113` -> `c37f6664`; Windows e Debian amd64). Resultado em
  `docs/release-notes-v0.9.113.md`, secao "Resultado do release 0.9.113".
- Ramo `v0.9.114-dev` em `c37f6664`; `v0.9.113-dev` apagado em todos os lugares.
- Proximo: agente separado para a lentidao dos testes de tela (`.clawness/work/agente_lentidao_testes_tela_2026-12-18.md`);
  P157 (3), (6), (8), (9), (13) e P181 (5); decisoes do dono abertas (relacoes desligadas pela regra antiga, docs
  de desenvolvimento fora do repositorio online).

## Branch `v0.9.113-dev` - 2026-12-18 13h00 (vale esta secao)

- Publicado ate `794fffea` (GitHub = GitLab). Working tree: tela "Resolucao de problemas" (agy), commit
  abreviado do git no Sobre e nos nomes dos pacotes, teste de Esc em Preferencias esperando a pilha de paginas.
- Depois do release/tag (dono 12h5x): ramo novo para a 0.9.114, apagar o velho; o 2.b/2.c (testes de tela
  lentos ou presos) vai para um agente separado em paralelo.
- Debian v0.9.112 pronto no WSL: `~/gitlab_repo/ssa_consulta_rapida_cpp/dist/linux/amd64/gcc/final/`.
- Correcao 13h0x: o `help_about` nao travou; ele leva de 350 a 620 s (suites das 07h16, 09h05, 09h50, 10h12)
  e foi parado pelo Claude antes disso. O `frozen_search` estourou o limite (538 s; normal 214 a 331 s) com a
  maquina carregada.

## Branch `v0.9.113-dev` - 2026-12-18 10h45

- Decisao do dono 10h4x: fechar a 0.9.113 com a tela do P191; P157 e P181 (5) ficam para a 0.9.114; merge da
  PR #22 e tag so com ordem dele.
- Publicado: `70b861d1`. Local a publicar: `d8b4782e`, `6915f037`. Working tree: correcao "Reimportar tudo"
  x "Substituir relacoes" (so relatorio do SAM substitui; os outros vao para `docs_entrada\derivadas\substituidos`).
- Falta para o release: tela do P191 (com prévia por tipo e trava do banco), suite, pacotes Windows e Debian
  (v0.9.112 e v0.9.113), captura no tema do dono.
- WSL sincronizado em `v0.9.113-dev` (`70b861d1`); ramos locais antigos `dev` e `master` preservados.

## Branch `v0.9.113-dev` - 2026-12-18 10h10 (vale esta secao; as de baixo ficam como registro)

- Publicado ate `70b861d1` (GitLab = GitHub); local a publicar: `d8b4782e` (P193, P181 (2) e (4)) e o commit de docs.
  Estado detalhado em `docs/handoff/handoff-atual.md`, secao 10h10.
- Testes: suite inteira 635/635 as 10h01. CI de `0e08a2b7` verde (9/9); o de `70b861d1` com 8 de 9 verdes as 10h05
  (o ci ainda rodava).
- Docs desta rodada: `docs/contracts/gui-behavior.md` (P193, ordem dos filtros, linha da Tabela, textos de "Campos"),
  `docs/contracts/preferences-schema.md` (chaves da ordem), `docs/contracts/ssa-import.md` (P191), ajuda
  `resources/help/03-importar.txt` e `04-busca-e-filtros.txt`, `CHANGELOG.md`, `RECOVERY_BACKLOG.md`.

## Branch `v0.9.113-dev` - 2026-12-18 08h30 (vale esta secao; as de baixo ficam como registro)

- Publicado ate `0e08a2b7` (GitLab = GitHub): decisoes do dono das 06h (dicas com largura unica de 520 px e espera de
  400 ms, `implicitHeight` inerte fora do Main.qml, seta do FilterNameBox), cabecalhos e titulo da lista do card de
  etapa por teclado (cubic) e teste P185. PR #22 aberta, 0 de 18 conversas do cubic abertas. CI de `50701d09` verde
  (9 de 9); o de `0e08a2b7` nao foi lido nesta nota.
- Local, sem push: `d281d234` (P181 (3) parte C++: ordem dos filtros guardada e restaurada). Working tree: telas do
  P181 (3) (agy), P191 parte C++ (substituir relacoes com previa; Importar derivadas guarda o arquivo em
  docs_entrada). Suite inteira rodando sobre isso.
- Pacote portatil de `d281d234` em `Downloads\Temp\binarios_recentes`. Limpeza de 9,27 GB de copias do banco e pastas
  de teste em `Downloads\Temp`, com manifesto em `Downloads\Temp\limpeza_2026-12-18\`.

## Branch `v0.9.113-dev` - 2026-12-18 06h10 (vale esta secao; as de baixo ficam como registro)

- Publicado ate `00cd1ab7` (GitLab = GitHub), PR #22 aberta para o `master` (sem merge). Depois de 17h20: lote 2 dos
  menus (`24bb0aeb`), espera medida da janela nos testes (P194, `c91d4ed5`), nomes curtos (`f5e0ec24`), ordenacao com
  vazios no fim (`000e34f6`), "em desvio" (P196, `628cec41`), "Acao pendente" e tempos do SAM (P195/P197,
  `e07c3c31`), clazy (`0e113992`), P190 (`4f604364`, `0b7b45a2`, `ad07d307`, `5e248274`), nome de tema
  (`5a92a0ab`), regra 38 nos botoes (`6100a07e`, `00cd1ab7`); estado detalhado em `docs/handoff/handoff-atual.md`.
- Testes: suite completa 623/623 em `00cd1ab7`; pacote portatil de `00cd1ab7` no `binarios_recentes`. CI verde nos 3
  sistemas ate `61bbea21`; o de `00cd1ab7` nao foi lido nesta nota.
- Revisao do cubic na PR #22 (18 comentarios de 2026-12-17): triagem feita; correcoes e respostas em andamento.

## Branch `v0.9.113-dev` - 2026-12-17 17h20 (vale esta secao; as de baixo ficam como registro)

- Publicado (GitLab = GitHub = `9a3b27c9`), PR #22 aberta para o `master` (sem merge). Commits da tarde: `34fe0846`
  copia 40; `10027873` travas (espera de 5 s cancelavel, texto do que fazer); `c63ba8de` docs; `c6c13fb5` cabecalho
  da lista `HorizontalHeaderView` ligado a tabela (P188); `601bc51e` separadores no tom da barra (P187); `51ebb571`
  atrasadas primeiro (P182); `155b3deb` clazy; `e6b86053` docs; `1aca6779` best fit, realinhar, `AppScrollBar`;
  `8a7c4240` nomes inteiros das colunas (P186); `74726b76` processo da trava, orfas e tamanhos na barra; `66407591`
  relacoes de planilha so somam (P189 d, risco confirmado por teste antes); `abd7698f` docs; `9a3b27c9` `-Quick`.
- Testes: suite completa 618/618 no codigo do pacote `abd7698f`; `-Quick` 611/611 em 151 s. CI do PR: linux e macos
  verdes em `e6b86053` (clazy corrigido); o CI de `9a3b27c9` nao foi lido. DeepSource C++ marca falha (nao lido).
- Sem commit no working tree: lote 2 dos menus (estado e proxima acao em `docs/handoff/handoff-atual.md`, 17h20).

## Branch `v0.9.113-dev` - 2026-12-17 11h25 (vale esta secao; a de 2026-12-16 abaixo fica como registro)

- Copias do jscpd (P166 (d)) feitas e publicadas: 16 commits `714ccd58` a `8e30717e`, GitLab = GitHub = `8e30717e`.
  Detalhe por item no fim de `docs/plans/2026-12-15-p166d-copias.md`. Build Windows ok; suite inteira 605/605 (2
  pulados por plataforma). CI do push ainda nao lido (le no proximo push). Sem PR aberta.
- Decisoes do dono hoje: P184 novo, "5. b" (aviso de SSA sem data de cadastro sai da lista de erros quando SCC, ASE ou
  ADI); P182 "de acordo" com a ordem do pior caso; ordem de trabalho: P182 e P183 com coisas baratas, compilar, pacote,
  depois o plano.
- Nota 2026-12-17 13h3x (rodada P182/P183): commits locais, sem push: `de5633fc` (P182 (2), (3), largura do (1), e
  P157 "Sem dados"), `41f90279` (P183), `483b301f` (P184), `6d93dc8f` (P181 (1) e (6)) e o de docs. Build Windows ok,
  qmllint limpo, suite inteira 611/611 (2 pulados por plataforma: 219 e 316). Pacote, push e PR com a sessao principal.
  Abertos para o dono: as duas linhas da Descricao e "atrasadas primeiro" (P182), as variantes de icone (P183), no
  questionario `Downloads\Temp\questionario_p182_p183_2026-12-17\questionario.html`.

## Branch `v0.9.113-dev` - 2026-12-16 18h05

- Release 0.9.112 publicado: tag `v0.9.112` (-> `b0e15d5d`), merge da PR #19 `1353d3b3` no `master` (GitLab = GitHub),
  `gh release` Latest so Windows 11; resultado inteiro em `docs/release-notes-v0.9.112.md`, secao "Resultado do release
  0.9.112". CI do `master` no conteudo do release: 7 jobs verdes (run 49893383211).
- Ramos: so `master` e `v0.9.113-dev` (criado do `master` com ordem do dono); os mortos foram apagados nos dois
  remotos e no clone.
- Primeiros commits do `v0.9.113-dev`: versao 0.9.113, `*.bkp` no `.gitignore`, resultado do release.
- Fila da 0.9.113: P181 (pedidos do dono de 16/12 16h: unidade no rotulo, "Linhas por pagina", ordem dos filtros,
  textos curtos, compacto automatico e o piso de 136 px no primeiro build de teste, espaco entre as metades de
  Detalhes), as copias do jscpd (`docs/plans/2026-12-15-p166d-copias.md`), P157 (texto do popup "sem dado"), P143 N8.

## O que a 0.9.112 trouxe e por que (para nao regredir)

- Nomes inteiros e com acento na tela; cards de etapa com a lista das SSAs (P157 (2)); a tabela espera a gravacao de
  uma importacao em vez de falhar em 3 s e a barra anda na gravacao (P180 (b), (d); WAL fora por contrato,
  `docs/contracts/sqlite-schema.md:247-248`); janela de progresso sem dona (P180 (1)); Preferencias com duas larguras
  padrao e rotulos de Detalhes numa linha (P179 (2), regra 99 do `docs/development/ui-rules-checklist.md`); log do
  QtTest visivel no CI do Windows (`QT_FORCE_STDERR_LOGGING`). Lista inteira: `CHANGELOG.md`, secao 0.9.112.

Secoes de 2026-12-14 16h05 a 2026-12-16 16h10, palavra por palavra:
`docs/handoff/historico/round-status-2026-12-14-a-2026-12-16.md`. Anteriores (ate 2026-12-14):
`docs/handoff/historico/round-status-ate-2026-12-14.md`.
