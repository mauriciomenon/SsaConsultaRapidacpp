# Status Da Rodada

## Branch `v0.9.112-dev` - 2026-12-15 16h45 (sessao seguinte; vale esta secao)

- Dono 16h0x: "ignore build debian, foco somente windows nessa versao". Nenhum build ou teste Debian nesta rodada.
- Hooks do commit dos lotes 1-3 resolvidos: shellcheck (SC2337 em `scripts/package-debian.sh:379`, grep -q num pipe com
  pipefail; codigo antigo, arquivo tocado pelo P146 d), cppcheck (22 achados antigos dos arquivos tocados: nomes que
  escondem funcoes, getters que copiam membro, parametro por valor, uso depois de move; corrigidos em
  BrowseViewModel, MainViewModel, MainPreferenceFlowCoordinator, UiSettingsViewModel, UserPreferencesCoordinator e
  FilterPanelSectorViewModel) e jscpd (o "[NEW]" era o clone antigo de `tst_PreferencesLook.qml:227` com
  `tst_PreferencesWindow.qml:226`, que encolheu de 96 para 91 tokens com o Component novo; conferido rodando o jscpd nas
  versoes do HEAD; baseline atualizada com `--update-baseline`, copia em `.clawness/work/`).
- P132 (f) instavel: causa achada e corrigida (`QLockFile` no Windows, PermissionError com o `.lock` pendente de
  exclusao); 0 falhas em 40 rodadas sob carga contra 6 em 57 antes. Testes do SAM (P140 c): 42/42, o `test_9l` nao
  rodava (nome terminado em `_data`) e foi corrigido. P71 R15: regra mantida, motivo no backlog.

## Branch `v0.9.112-dev` - 2026-12-15 15h55 (fim de sessao; vale esta secao)

- Historico publicado reescrito por ordem do dono (P176): GitLab = GitHub = `892e3ce2`; WSL e Mac precisam realinhar.
- Sem commit: lotes 1-3 da fila (P116, P147 e, P148 o9/i, P71 R15, P146 d/i/n, P145, P157 12, P163 2, P156, testes
  P96/P151/P81, item 1 "Campos"). O commit parou nos hooks shellcheck, cppcheck e jscpd: corrigir e commitar primeiro.
- Depois: reorganizacao dos controles (decidida pelo dono), trava falhar fechado (aprovada), lista dos blocos do
  AGENTS.md ao dono antes de mover. Detalhe em `RECOVERY_BACKLOG.md` (notas de 2026-12-15).

## Branch `v0.9.112-dev` - 2026-12-15 11h20 (sessao compactada a pedido do dono; vale esta secao)

- Publicado (GitLab = GitHub, `git ls-remote` as 11h15): `18f8e92f`. PR #19 aberta (`v0.9.112-dev` -> `master`); o CI
  do `18f8e92f` estava rodando; DeepSource C++ falha so no painel (triagem no P175).
- Feito depois da secao de 2026-12-14 16h05: P169 (aba gigante), P170 (hooks com o bash do WSL), P171 (dados pessoais
  e gitleaks no CI), P172 (trava), revisao da PR #19 (40 comentarios respondidos; `2d5f4b2c`, `3ce0a593`, `c0ca2be4`),
  fotos das telas de menu (`e9720b23`), DeepSource (`9b29b306`, `81b5c725`, `18f8e92f`).
- Aberto: P173 (itens 2, 4 e 5 do questionario de telas, em QML), P174 (acentos nos textos de tela, rotulo
  "Reprovacoes"), P175 (relatorio do DeepSource; ramos de complexidade), P176 (decisao do dono: reescrever o historico),
  P177 (achados das fotos de menu). Detalhes em `RECOVERY_BACKLOG.md`.

## Branch `v0.9.112-dev` - 2026-12-14 16h05 (fim de sessao; vale esta secao)

- Versao 0.9.112. Publicado (GitLab = GitHub) ate `03cb72fe` as 15h08; as 16h1x sobem `ca0d4b1d`, `b9a91331`,
  `702d5ffd`, `6a18df7e`, a correcao do `app/desktop/DesktopSmokeCapture.cpp` (o tamanho pedido por
  `--smoke-window-width/-height` volta a valer na janela real do Windows; 9 de 9 e 6 de 6 capturas certas, 7/7 testes de
  smoke) e este doc. Conferir com `git ls-remote origin` e `git ls-remote github`.
- Primeira tarefa da proxima sessao: P169, a regressao da "aba gigante" nos filtros do lado direito inferior.
- CI: o GitHub nao criou run para os pushes de 13h37 e 15h08 (0 runs). Provavel cota das Actions esgotada; nao
  confirmado. Ultimo run (27b46cb3): Windows, Linux e a trava passaram; macOS sem maquina.
- Feito hoje: release 0.9.111; 18 repeticoes juntadas (P163); limite por teste dos 7 testes lentos com teste que prova o
  limite (`ssa_slow_gui_timeouts_applied`); trava `trava_remocao_testes` (CI, pre-commit e hook do agente); pre-commit
  instalado neste clone com cppcheck e jscpd; aviso de bateria. Detalhes: `RECOVERY_BACKLOG.md` P166, P167, P168.
- Proximo: commit da correcao do tamanho e portatil de teste; seguranca do CI balanceada (segredos e dados pessoais
  bloqueiam); questionario de tela (P168); capturas das telas de menu; push no intervalo de uma hora.

## Branch `pos-v0.9.110` - 2026-12-13 00h17 (organizacao dos docs: Slices D1 e D2 da auditoria de 2026-12-11)

- Pedido do dono: "continue" depois do reinicio do computador. O handoff mandava aplicar os Slices
  D1 e D2 do relatorio `Downloads\Temp\auditoria_docs_2026-12-11\RELATORIO_CONSOLIDADO.md` (fora
  do Git). So documentos, tudo por acrescimo: nenhum texto antigo apagado (conferido com
  `git diff -U0 -- <arquivo> | rg '^-'`).
- `RECOVERY_BACKLOG.md`: P156, P158, P159 e P160 com as 6 colunas da tabela (faltavam Tipo, Status
  ou Evidencia). P154 ja tinha 6: o `\|` escapado dentro dela enganou a contagem da auditoria.
  Novos: P161 (acentos da janela principal; os rotulos da tabela vem de
  `src/application/SsaColumnLabelCatalog.cpp`) e P162 (4 escolhas do Claude e ordens abertas nas
  regras de tela). Lista integrada de 2026-12-13 no topo; a de 2026-12-07 ficou como ANTERIOR. Nota
  de 2026-12-13 abaixo do cabecalho do plano ativo.
- `ROUND_STATUS.md`: as secoes de 2026-12-10 23h55 e 12h15 ficaram como ANTERIOR.
- `AGENTS.md`: notas datadas sobre os remotes de antes da P109, a skill `qml_runtime_measurement`
  (nao existe), a pasta `build\windows\...` (superada) e o `compile_commands.json` do Windows.
- `docs/contracts/gui-behavior.md` e `docs/contracts/preferences-schema.md`: notas de 2026-12-13 da
  setima secao e aba (Analises, `analytics_options`) e dos rotulos do rodape; F2-Q1 a F2-Q4
  ligados ao P162.
- `docs/development/ui-rules-checklist.md`: as regras 60, 72 e 83 foram ligadas ao P162. Os ponteiros
  de linha para `gui-behavior.md`, `ROUND_STATUS.md`, `preferences-schema.md` e
  `RECOVERY_BACKLOG.md` foram atualizados. Cada ponteiro foi achado pelo texto que ele citava no
  commit que o escreveu (`git blame`), e o numero antigo ficou ao lado como "was :N".
- A fila do dono continua a mesma: P158 (k), P160 e P161 (antes "acentos da janela principal"). [2026-12-13 21h, em uma linha para nao deslocar os ponteiros de linha que os docs fazem para este arquivo] CI: o `ci` do push da 0.9.110 no `master` (run 48768143460) falhou no Linux e no macOS em `ssa_qml_activity_analytics_window_tests` e `ssa_qml_help_about_tests` (texto que nao cabia com as letras DejaVu); corrigido neste branch e reproduzido no Windows com as fontes DejaVu do WSL; as capturas do Windows ficaram identicas (hash). Revisao de regras com pi, omp, Codex e OpenCode: corrigidos e abertos no P163 do `RECOVERY_BACKLOG.md`; o `ci` do branch roda por `workflow_dispatch`. [22h53] O run 49190642582 (`478d900d`) fechou verde nos 5 jobs (linux, macos, windows, linux-sam-tabs, macos-sam-tabs). Correcao seguinte por ordem do dono: tema do usuario que a versao nao le e avisado e fica no arquivo (P163 (4)). Proximo: PR `pos-v0.9.110` -> `master` (nao existia); sem comentario de revisao, merge; com comentario, cada um vai para a lista de verificar; depois do merge, branch novo do `master`. [23h30] Commit `17522c94` (P163 (4)) publicado; suite dev 584 de 584. PR #18 aberta 23h08 (MERGEABLE): as 23h26, 18 checks verdes (macos, macos-sam-tabs, linux-sam-tabs, Analysis entre eles), linux e windows ainda rodando, `DeepSource: Error` falha por `.deepsource.toml` antigo (a PR #17 tambem). Copilot e cubic deixaram 9 itens, registrados no P164 do `RECOVERY_BACKLOG.md`; 3 sao regressoes deste branch. Ordem do dono 23h20: "corrija tudo" (nao houve merge). Branch seguinte, depois do merge: `v0.9.112-dev` (nome pela versao, ordem do dono). [23h45] P164 corrigido (V1 a V9; o caminho do banco no log ficou, regra do dono): testes das areas 40 de 40 (preferencias, presentation, analytics view model, workflow runner, runner QML de analytics); os testes novos do V1 e do V8 foram vistos falhando sem a correcao; clang-format, qmlformat, qmllint, semgrep, cppcheck, detect-secrets e trufflehog limpos nos arquivos mudados. Suite completa local nao rodada nesta correcao (o CI da PR roda Linux, macOS e Windows). [2026-12-14 00h20] CI da PR #18 em `d6a59177` (run 49200605304) verde em linux, macos, windows, linux-sam-tabs, macos-sam-tabs e Analysis; unica falha: "DeepSource: C & C++" (primeira analise depois do `.deepsource.toml` novo; lista so no painel com login, NAO lida; P165 do `RECOVERY_BACKLOG.md`). [05h20] Dono: "continue" sobre as recomendacoes (merge sim; caminho do banco no log fica). PR #18 mesclada: merge `201136a9` (`--no-ff`, autor humano com e-mail noreply), GitLab = GitHub; gitleaks nos 13 commits sem vazamento. Branch `v0.9.112-dev` aberto do `master` (`201136a9`) com a versao 0.9.112 no `CMakeLists.txt` (backup fora do Git). Tag `v0.9.111` e pacotes: so com ordem do dono. Para que serve o `v0.9.112-dev`: P163 (1) repeticoes de codigo, (2) codigo sem uso, (3) CSV e macro na QML, (6) arquivos grandes; provar pelo programa (nao pelo teste) a importacao da planilha real de derivadas numa copia do banco; P165 (DeepSource); fila do dono P158 (k), P160, P161, P162. [06h53] Release 0.9.111 publicado (so Windows 11 amd64, Latest): commit `release: 0.9.111` (`492fad11`) e tag `v0.9.111` no GitLab e no GitHub; suite Release 586 de 586; pacote aberto na copia do banco, cenarios A1 e B1 com `success` e 0 linhas de trava; resultado completo em `docs/release-notes-v0.9.111.md`, secao "Resultado do release 0.9.111". O `master` foi mesclado no `v0.9.112-dev`. [09h25] P163 (1): 18 das 26 repeticoes de codigo juntadas numa funcao cada, mais 3 copias que o mapa nao listava (detalhe na linha P163 do `RECOVERY_BACKLOG.md`); suite dev 585 de 586 (`ssa_qml_help_about_tests` estourou 540 s duas vezes com o notebook na bateria; as funcoes onde parou passam sozinhas); `sam`, `import` e `platform` 205 de 205; revisao de omp, pi e hermes sem defeito. Novo P166: varredura do codigo por ferramenta (pedido do dono). [10h05] P166 (a) guarda de teste removido no CI e no pre-commit, (b) timeout dos 7 testes lentos de tela pelo runner `scripts/lazy_scripts/test-windows.ps1` (padrao 400 s), (c) aviso de bateria nos scripts; (d) as 48 copias achadas pelo `jscpd` ficam para o comeco do `v0.9.113-dev` (ordem do dono). CI do branch em `d92d6002` (run 49286130817): linux, macos, linux-sam-tabs e macos-sam-tabs verdes. [12h20] Depois disso o run 49286130817 fechou verde nos 5 jobs; o CI do `754728a4` falhou no Windows (Pester do pacote no PS 5.1, corrigido no `4efe1aaf`) e o do `4efe1aaf` falhou no Windows (help_about passou do padrao de 400 s, corrigido no `27b46cb3` com o limite pela velocidade medida; numeros em revisao externa). `ff671976`: build sem teste configurado so avisa. `f2339e63`: test_guard global. Ultimo commit publicado: `27b46cb3`; CI run 49312221416 na fila.

## Branch `pos-v0.9.110` - 2026-12-11 07h56 (PARA CONTINUAR) - ANTERIOR (a fila continua a mesma; vale a secao do topo)

- Estado: branch `pos-v0.9.110` aberto a partir da `master` (`ec97b59f`, tag `v0.9.110` publicada no
  GitLab, no GitHub e no GitHub Releases); versao do branch: `0.9.111` (backup de `CMakeLists.txt`
  em `CMakeLists.txt.bak-2026-12-11T07-55-00-0300`, fora do Git). Tree limpo, stash vazio, todos os
  documentos preservados sem apagar nada.
- Ler antes de mexer: `AGENTS.md`, esta secao, `RECOVERY_BACKLOG.md` linhas P158-P160,
  `docs/development/ui-rules-checklist.md` (antes de qualquer tela), `docs/contracts/gui-behavior.md`
  e `CHANGELOG.md`.
- Pendencias em fila para decisao ou entrada do dono:
  1. P158 (k): redigir os textos das 22 dicas (ToolTip) de Preferencias e apresentar para aprovacao
     do dono antes de aplicar.
  2. P160: respostas do dono ao questionario `Downloads\Temp\sam_espaco_2026-12-10\questionario_sam_espaco.html`
     (SAM oculto / modos de espaco inteiro) e achados laterais (texto preto/colado na aba "Consulta"
     em `SamTabBar.qml:45-56`; perfil web do SAM nao muda com `--config-dir`).
  3. Acentos da janela principal ("Descricao SSA", "Situacao", "Localizacao").

## Release 0.9.110 - 2026-12-11 (so Windows 11 amd64)

- Ordem do dono (2026-12-10 11h59 e 2026-12-11 06h23): fechar a 0.9.110 no ponto estavel, validar o
  pacote `-Release` na copia do banco e pedir liberacao antes de publicar.
- Conteudo: a `master` em `180977fd` (merge local `--no-ff` do branch `pos-pr17`, HEAD `73a8a88a`,
  codigo em `5ac122f5`) mais este commit de versao.
- Antes do merge: build limpo portatil do `c84b2c60` com suite Release completa 582/582 (4 pulados
  habituais, 268,04 s); prova real na copia do banco (`verify.ps1 -Runs 1 -Tag c84b2c60`) com
  `success` nos cenarios A1 e B1 e 0 linhas de trava; zip extraido (1.734 arquivos) sem caminho
  pessoal nem e-mail; checagem antes de publicar em `origin/master..pos-pr17` (autoria humana
  noreply sem trailer de IA, gitleaks 0 vazamentos, 8 caminhos com nome de usuario removidos de
  `ROUND_STATUS.md` em `73a8a88a`).
- Ordem: commit `release: 0.9.110` na `master`; tag local `v0.9.110`; `scripts\package-windows.ps1
  -Release -Version 0.9.110` no HEAD da tag (suite Release completa); pacote aberto na copia do banco
  (`verify.ps1 -Runs 1`, cenarios A e B com `success` e 0 linhas de trava); varredura do zip
  extraido; push da `master` e da tag e `gh release create` somente apos liberacao explicita do dono.
- Pacote: Windows 11 amd64; Debian, macOS e arm64 retidos (temporario).
- O resultado entra numa secao "Resultado do release 0.9.110" acrescentada depois; se ela nao existir,
  o release nao foi concluido.

### Resultado do release 0.9.110 (2026-12-11 07h56)

- Pacote `scripts\package-windows.ps1 -Release -Version 0.9.110` no HEAD da tag (`ec97b59f`),
  `tagged_release: True`, SAM tabs (Qt WebEngine 6.12.1) ON, FTS5 verificado, suite Release 582/582
  (0 falhas, 4 pulados habituais, 228,10 s; log em `Downloads\Temp\release_0.9.110_2026-12-11\package_release.txt`).
- Pacote aberto na copia do banco (`Downloads\Temp\analytics_verify_2026-12-10\verify.ps1 -Runs 1
  -Tag v0.9.110`, exe `5EBBDB18597F`): cenarios A1 (sozinho) e B1 (leitor externo segurando
  `ssas.db`, confirmado por `database is locked`) ambos com `Outcome=success`, `AnalyticsEnd=success`,
  `CheckRows 1->0->1` e 0 linhas de trava (barreira "Activity analytics unavailable" / "database is
  locked": passou).
- Zip extraido (1.734 arquivos): 0 ocorrencias de caminho pessoal ou e-mail; `gitleaks` em
  `origin/master..master` (21 commits): 0 vazamentos; autoria 100% humana noreply sem trailers de IA.
- Publicado com liberacao explicita do dono: `git push origin master` (`724eefd4..ec97b59f`) e
  `git push origin v0.9.110` (`dd7ea0e8`), conferidos identicos no GitLab (`origin`) e no GitHub
  (`github`).
- `gh release create v0.9.110` (`https://github.com/mauriciomenon/SsaConsultaRapidacpp/releases/tag/v0.9.110`,
  Latest): instalador (122.325.363 bytes, SHA-256 `b95cc242...7924`), zip (172.103.624 bytes,
  SHA-256 `6bd79c01...4ec6`) e `SHA256SUMS` (357.264 bytes); portatil local (122.369.897 bytes,
  SHA-256 `1e639bee...376a`).
- Branch seguinte: `pos-v0.9.110` a partir da `master`, versao `0.9.111`.

## Branch `pos-pr17` - 2026-12-10 23h55 (PARA CONTINUAR: Claude, agy ou outro agente) - ANTERIOR (registro; feito no release 0.9.110, vale a secao do topo)

- Estado: codigo em `5ac122f5`, mais os commits so de documento `08b8da89`, `f909345d` e o desta
  linha; tudo publicado (GitHub e GitLab iguais), tree limpo, sem stash. Suite completa
  Windows Debug 582/582 (4 pulados de sempre). Versao do branch: 0.9.110 (ainda sem tag).
- Feito desde a v0.9.109: janela de tema no tamanho do conteudo; cartoes de etapa recontam na virada do
  dia, em todo pedido de atualizacao e em "Arquivo > Carregar dados"; "Preferencias" a esquerda de
  "Ajuda"; trava das Analises (banco em uso nunca fecha as Analises pela sessao; nova tentativa ao abrir
  o menu; cancelavel ao sair); P158 c, e, f, f2, g, h, i (janela de Preferencias 800/920/1040 px pela
  letra, cabe em tela pequena); testes afrouxados voltaram a valer. Detalhe no CHANGELOG "Nao publicado".
- Ler antes de mexer: `AGENTS.md` (regras, inclusive "Regras para agentes delegados"), esta secao,
  `RECOVERY_BACKLOG.md` linhas P158-P160, `docs/development/ui-rules-checklist.md` (antes de qualquer
  tela), `docs/contracts/gui-behavior.md`, `CHANGELOG.md` "Nao publicado".
- Proximos passos, nesta ordem, sem nada fora deles:
  1. Exe portatil de build limpo: `pwsh -File Downloads\Temp\p158_2026-12-10\pacote_portatil.ps1`
     (chama `scripts\package-windows.ps1`, compila do zero e roda a suite; log `pacote_portatil.txt`);
     copiar o `.exe` de `dist\windows\amd64\msvc\final\` para `Downloads\Temp\binarios_recentes\`;
     abrir o pacote numa copia do banco: extrair o `.zip` do pacote, copiar `qoffscreen.dll` de
     `C:\Qt\6.12.1\msvc2022_64\plugins\platforms\` para a pasta `platforms` dele e rodar
     `Downloads\Temp\analytics_verify_2026-12-10\verify.ps1 -Runs 1 -Exe <ssa_consulta_rapida.exe> -Tag <commit>`;
     o resultado tem que ser `success` nos cenarios A e B e 0 linhas de trava.
  2. Release 0.9.110 como a 0.9.109 (secao abaixo): checagem antes de publicar (autoria noreply sem
     trailer de IA, gitleaks, sem caminho pessoal), merge local na `master`, tag, `package-windows.ps1
     -Release -Version 0.9.110`, pacote na copia do banco. O push da `master` e da tag so com a
     liberacao exata do dono.
  3. Branch seguinte (0.9.111) com os mesmos documentos, sem apagar nada.
- Pendente do dono / depois do release: P158 (k) textos das 22 dicas para aprovar; P160 respostas do
  questionario `Downloads\Temp\sam_espaco_2026-12-10\questionario_sam_espaco.html`;
  acentos da janela principal ("Descricao SSA", "Situacao", "Localizacao"); achados laterais do P160.
- Regras do dono desta rodada: nada de scope creep (so o pedido; achado novo vira sugestao); subagente
  nunca roda teste de desempenho, estresse, comparacao A/B nem `git stash`/`checkout`/`restore`/`reset`/
  `clean`; diff nunca no chat; texto de tela com acento, codigo e commit em ASCII; arquivos temporarios em
  `Downloads\Temp\<tema>_<data>\`; testes existentes sao contrato.
- Evidencias: auditorias e revisoes externas em `Downloads\Temp\auditoria_2026-12-10\`;
  limites da janela em `Downloads\Temp\p158_2026-12-10\limites\`; trava no exe real em
  `Downloads\Temp\analytics_verify_2026-12-10\`.

## Branch `pos-pr17` - 2026-12-10 12h15 (em andamento, para o release 0.9.110) - ANTERIOR (registro; o release 0.9.110 saiu em 2026-12-11)

- Ordem do dono (11h59): "no que atingir um ponto estavel, commit, push release e ja partimos para o
  proximo minor release sem parar nada, com os mesmos documentos ... sem acoes grandes de apagar".
- Publicado ate `5339d94d` (GitHub e GitLab): janela de tema no tamanho do conteudo (`205e875a`);
  cartoes de etapa recontam na virada do dia e em todo pedido de atualizacao, com o tempo no log
  (`1978616e`); "Preferencias" a esquerda de "Ajuda" (`5e274a32`); regras 94 e 95 do checklist de tela.
- Trava das Analises, verificacao no exe real do release 0.9.109 (copias do banco do dono, exe antigo
  `390cde5ed740` como controle; `Downloads\Temp\analytics_verify_2026-12-10\`): release passa sozinho,
  com leitor no `ssas.db`, com duas copias do programa, com arquivo de analises novo e com leitor no
  indice; falha 5/5 so com um leitor externo segurando `ssas.analytics.db` por mais de 3 s (cenario C).
  O exe antigo falha tambem com leitor no `ssas.db` (o caso do dono as 08:10).
- Em andamento (subagentes Opus, conferidos por mim antes de cada commit): correcoes de trava (Analises
  nunca fechadas a sessao por trava; publicacao do rescan; resumo de contagem; manutencao; importacao so
  com teste que reproduz); P158 (c, e, f, g, h; largura da coluna do SAM 30-70%; proposta (i) de 800 px);
  diagnostico do SAM oculto e questionario dos modos de espaco inteiro (decisao do dono depois).
- Release: pacote `-Release` compilado do zero (dono: "proxima compilacao deve ser a partir de um make
  clean"); push da `master` e da tag so com a concessao do dono.

## Release 0.9.109 - 2026-12-10 (so Windows 11 amd64)

- Ordem do dono (2026-12-09 23h): "ver se tem algo de relevante no pr e se necessario corrigir, senao
  merge e imediatamente ja vamos para mais um branch simplesmente com a continuidade disso aqui.
  criar tag/release e continuar trabalhando aqui".
- Conteudo: a `master` em `8219237b` (merge local --no-ff do PR 17, branch `pos-pr15`, HEAD `6c3946bb`)
  mais este commit de versao.
- Antes do merge: CI do `6c3946bb` com linux, macos, linux-sam-tabs e macos-sam-tabs verdes (testes,
  formato, qmllint, clazy); windows do CI ainda rodando no merge; suite completa local Windows Debug
  572/572 no `6c3946bb`; checagem antes de publicar no intervalo `origin/master..pos-pr15` (63 commits):
  autoria humana noreply sem trailer de IA, gitleaks sem vazamento, sem caminho pessoal nem e-mail.
- Ordem: commit `release: 0.9.109` na `master`; tag local `v0.9.109`; `scripts\package-windows.ps1
  -Release -Version 0.9.109` no HEAD da tag (suite Release completa); pacote aberto na copia do banco
  (`ssas_copia.db` + `ssas_analytics_copia.db`, backup so leitura); checagem antes de publicar; push da
  `master` e da tag; `gh release create` com o zip, o instalador e o `SHA256SUMS`.
- Barreira nova (dono 2026-12-09, "nao pode repetir o mesmo erro 3x"): depois de abrir o pacote na copia
  do banco, procurar no log novo "Activity analytics unavailable" e "database is locked"; qualquer linha
  para o release.
- Pacote: Windows 11 amd64; Debian, macOS e arm64 retidos (temporario).
- O resultado entra numa secao "Resultado do release 0.9.109" acrescentada depois; se ela nao existir,
  o release nao foi concluido.

### Resultado do release 0.9.109 (2026-12-10 06h01)

- Pacote `scripts\package-windows.ps1 -Release -Version 0.9.109` no HEAD da tag (`724eefd4`), 17 min,
  suite Release 572/572.
- Pacote aberto na copia do banco (backup so leitura de `ssas.db` e `ssas.analytics.db`, perfil
  temporario com `--project-root`, `--db` e `--config-dir`): saida 0 em 25 s, 1284/104599 SSAs na
  semana 202650, caixas de etapa carregadas; nenhuma linha no log (barreira "Activity analytics
  unavailable" / "database is locked": passou).
- Zip extraido (1734 arquivos) sem caminho pessoal nem e-mail; unico achado o endereco do SAM
  (`src/platform/StartupOptions.cpp:137`), o mesmo da 0.9.108.
- Publicado com a concessao do dono ("sim"): `git push origin master` (a83884c1..724eefd4) e
  `git push origin v0.9.109`, conferidos no GitHub e no GitLab; PR 17 marcado MERGED pelo GitHub.
- `gh release create v0.9.109`: instalador (122.338.924 bytes), zip (172.095.706 bytes) e `SHA256SUMS`;
  Latest. SHA-256: instalador `aaffc949...e57a`, zip `23705531...57ad`.
- Branch seguinte: `pos-pr17` a partir da `master`, versao 0.9.110 (`097ae353`).

## Branch `pos-pr15` - 2026-12-08 18h10 (Lote 1 + Lote 2: reversao do texto nativo, Opcao A P155, rascunho de Preferencias e linha do tempo)

- Dono confirmou explicitamente `reverter` o texto nativo exclusivo do Windows em
  `app/desktop/main.cpp` e executar Lote 1 + Lote 2 com Opcao A no P155.
- Lote 1:
  - Revertido `QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering)` e o
    `#include <QQuickWindow>` em `app/desktop/main.cpp` (Windows, Linux e macOS iguais no default
    do Qt).
  - Opcao A P155: mantida a medida por `Text` oculto em `FilterNameBox.qml` e `FilterPanel.qml`
    (com `textFormat: Text.PlainText`), revertido o binding inerte de `AppSpinBox.qml`, reforcado
    `tst_AdvancedFilterLines.qml` (exige nome inteiro sem corte na largura do `Text` desenhado) e
    adicionada checagem de `!truncated` em `"Campos..."` no `HelpAboutQmlTest.cpp`.
  - Reescritos os 13 rotulos `"Owner 2026-12-07"` parciais/errados em codigo e testes (separando o
    pedido do dono da escolha de implementacao) e atualizados `gui-behavior.md`, `CHANGELOG.md` e
    `RECOVERY_BACKLOG.md` (P154/P155).
    [correcao 2026-12-09: "escolha de implementacao" acima = escolha do agente (Claude), nao do
    dono, sem resposta dele; fonte:
    .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:203 (R04)]
- Lote 2:
  - Preferencias: suprimida a gravacao em disco enquanto `editStart_` estiver aberto
    (`requestSaveFromSignal`, `applySections`); `applyOptionsEdit()` persiste quando ha mudanca;
    `buildFinalPreferencesSnapshot()` protege o encerramento (`MainViewModel::requestShutdown`) e
    `saveAllAsUserDefault()` contra gravar rascunho nao aplicado. Dois slots antigos de
    `HelpAboutQmlTest.cpp` (`L917`, `L1538-1539`, de 2026-12-03, que esperavam gravacao imediata
    antes de "Aplicar") atualizados para clicar em `preferencesApply` antes de conferir o snapshot
    gravado (sem afrouxar assercoes); novo slot
    `options_edit_draft_waits_for_apply_and_shutdown_keeps_opening_state`.
  - `SsaTimelineViewModel::running()` agora inclui `windows_` e `createForWindow()` repassa
    `runningChanged` (inclusive na destruicao da janela solta); novo slot
    `shutdown_waits_for_the_timeline_of_a_details_window_and_discards_its_late_result`.
  - `ColumnFilterPanel.qml` zera `revealedKey` quando a coluna volta a `hiddenColumns` (teste novo
    em `tst_ColumnFilterLines.qml`).
  - `StatusPill.qml` zera `slowTimer.elapsed` ao encerrar a carga (teste lenta -> rapida e
    `cleanup()` em `tst_StatusPill.qml`).
  - `ActivityAnalyticsWindowQmlTest.cpp:1987` passou a verificar tambem a 4a caixa
    (`analyticsHideZeroSeries`).
  - Docs atualizados: `README.md`, `docs/contracts/preferences-schema.md`,
    `docs/contracts/gui-behavior.md:49` (SAM no macOS conforme `CMakeLists.txt` e P136),
    `RECOVERY_BACKLOG.md` (item 1, colunas da tabela P148, P154 "sem salto de tamanho" corrigido
    para PARCIAL) e comentario obsoleto em `FrozenSearchQmlTest.cpp:679`. Os 8 PNGs antigos de
    testes foram mantidos intactos.
- Validacao dev: build incremental 131/131, `all_qmllint` exit 0, `clang-format` exit 0,
  `qmlformat` 0 diffs, `semgrep` 0 achados, `detect-secrets` exit 0, `gitleaks` 0 vazamentos,
  `trufflehog` 0 segredos; suite completa dev 554/554 (553/554 na 1a passada + `ssa_qml_help_about_tests`
  1/1 em 166,01 s apos atualizar os 2 slots antigos de Preferencias; os 4 testes pulados habituais).
- Proximo: pacote portatil Release (com testes) aberto na copia do banco para conferir "Campos..."
  e "Descricao SSA", copia para `binarios_recentes` e espera de autorizacao de push.

## Branch `pos-pr15` - 2026-12-07 23h07 (correcoes de rotulo e fechamento)

- Publicado pelo dono as 22h55: `672b1f50` no GitLab e no GitHub (conferido com `git ls-remote`).
- Depois do push, so comentarios e docs: `9505ae4a` e `5f2df60c` tiram o "Owner" de decisoes
  minhas e dos revisores e trocam a referencia errada "P151 6" por "P154 6" (detalhe no topo do
  `RECOVERY_BACKLOG.md`, bloco "CORRECOES 2026-12-07 23h07"). clang-format e qmlformat limpos,
  gitleaks limpo nos arquivos; sem build (comentarios).
- Temporarios da sessao movidos para `.clawness/work/sessao-2026-12-07/` com manifesto; transcricao
  do dialogo (pedido do dono) no mesmo lugar, fora do Git.
- Working tree: so a tentativa do P155 (4 QML e uma linha do CHANGELOG), esperando o dono.

## Branch `pos-pr15` - 2026-12-07 22h40 (fechamento da sessao; hora corrigida de 22h42, escrita sem ler o relogio)

- Texto nativo: a resposta do dono ao item 1 do questionario foi "(sem resposta) | obs:
  qtrendering e native rendering tem resultados similares e ambos sao opcoes validas. verifique
  como ficaria a situacao no linux e mac antes de tomar a decisao". O texto nativo so no Windows
  do `adf72d9e` foi decisao minha, escrita como do dono (linha P154, `gui-behavior.md:227`,
  comentario de `main.cpp:59`); causou o P155. Correcao registrada na linha P154 do backlog.
- P155: tentativa de correcao no working tree (Text oculto no lugar da TextMetrics em
  `FilterPanel.qml` e `FilterNameBox.qml`, `renderType` no `AppSpinBox.qml`, teste novo visto
  falhando com a medida antiga). Suite completa 554/554 (21h47 a 21h54, 438,6 s). Sem commit:
  espera o dono ("reverter" o nativo; Opcao A ou B).
- Revisao externa rodada 4 (so leitura, `.clawness/work/review_2026-12-07/*4_texto.*`): omp e
  opencode recomendam reverter o nativo; agy sem analise. Auditoria externa do dono (agy, sessao
  separada) com achados no P154, em conferencia por subagente.
- Pendencias e commits desde 2026-12-06: topo do `RECOVERY_BACKLOG.md` e do `.clawness/handoff.md`.
- Push: 4 commits locais sem push (o modo automatico negou o `git push` as 21h19).

## Branch `pos-pr15` - 2026-12-07 21h18 (lote de codigo do P151, tempo do help_about, CI da PR 17)

- Dono: "porque espera meu sim?" (lote P151 14, 10, 6 e 25), "f. sim" (A/B do tempo do
  `ssa_qml_help_about_tests`) e "veja logo a mesa do ci da pr".
- P151: cada teste novo visto falhando antes da correcao (detalhe na linha P151 do backlog):
  `cancel_all_also_stops_the_timeline_of_a_details_window` (antes `stopRequested` falso),
  `test_series_past_the_palette_get_a_color_of_their_own` (antes a serie 12 repetia a cor da 0),
  `filter_applied_during_the_typing_pause_is_not_applied_again` (antes `currentRow` -1). O item 6
  da triagem dizia "a mesma consulta roda duas vezes": errado, o cache de paginas responde; o
  defeito real era a tabela republicada e a selecao perdida. Item 25: nota de correcao em
  `docs/development/build-run-test.md` (por leitura, sem Mac). Nenhum teste antigo alterado.
- Tempo do help_about: o binario do `adf72d9e` rodou sozinho em 176,6 s as 20h5x; as 18h o mesmo
  binario levou 256 s, entao a diferenca era a carga da maquina naquela hora (as 20h51 o
  `FileSearch.Gui`, programa do dono aberto as 16h19, gastava um nucleo inteiro; as 21h12 estava
  parado). A/B no mesmo clone (`git checkout df86726a`, so o alvo do teste, depois volta ao
  `pos-pr15`): antes do P154 180,4 s, com o P154 176,3 s, nenhum slot mais de 0,23 s mais lento.
  No CI Windows o teste foi de 151 s (`6cd10022`, 28 slots) para 235 s (`915292c4`, 36 slots,
  2026-12-04) e depois oscila de 211 a 379 s com o codigo quase igual; Linux e macOS 23-34 s.
  O "historico 151-178 s" do registro das 18h50 era so local; o CI ja estava acima disso desde
  2026-12-04.
- CI da PR 17 (run 47927159954, `adf72d9e`): 21 verdes; `windows` falhou so no
  `ssa_qml_advanced_popup_tests` (sem saida, codigo 1, rerun direto 33/33), o mesmo sintoma do
  P22 (acrescentado la). O run anterior (`df86726a`) teve o `macos-sam-tabs` cancelado; o
  relatorio das 18h50 nao leu nenhum dos dois.
- Backups do `CMakeLists.txt` conferidos pelo hash do Git contra a versao de antes de cada mudanca:
  P154 (`20261207_154710`), P153 (`CMakeLists.txt.20261207-004117.bak`), `bf49f6a6`, `915292c4`,
  `4a2aa6f1`, `e461895e`, `feb9b7f8` batem; sem backup: as duas trocas de versao (`a83884c1`,
  `710ea5bc`).
- Validacao: compilacao completa saida 0; suite completa 554/554 em 415 s (21h10 a 21h17).
  clang-format, qmlformat, clang-tidy (2 avisos em linhas antigas: `SearchViewModel.cpp:14` de
  `6882dd05`, `SsaTimelineViewModel.cpp:27` de `5768382e`), cppcheck, Semgrep, detect-secrets,
  trufflehog e gitleaks limpos.
- Falha admitida: horarios inventados de novo nas notas do chat (escrevi ate [22:11] com o
  relogio em 21:10) e "22h" no backlog, corrigido para 21h10.
- 21h26: commit local `fffe7f7b` (autor e committer noreply, gitleaks no intervalo limpo). O push
  foi negado pelo classificador do modo automatico as 21h19: nada publicado ainda. Os 3 testes
  novos sao slots e funcoes dentro de executaveis que ja existiam, por isso a suite continua com
  554 entradas. Lista integrada das pendencias abertas no topo do `RECOVERY_BACKLOG.md` (pedido do
  dono, 21h). Pacote portatil em compilacao.
- 21h32: pacote `fffe7f7b` com saida 0 (576 s). Portatil aberto na copia do banco (janela real,
  saida 0 em 23 s): tabela com 1283/104411 SSAs; log so com o aviso antigo do MenuBar (P150 (i));
  JSON de opcoes gravado abre e tem `schema_version` 14. Copiado para `binarios_recentes`,
  SHA-256 5B5C180F...5E83EE. A foto mostrou REGRESSAO do P154 (texto nativo): "Campos..." cortado
  em "Camp..."; registrada como P155, sem correcao ainda.

## Branch `pos-pr15` - 2026-12-07 18h50 (questionario do dono, P154, com revisoes externas)

- Pedido: as 6 respostas do questionario de aparencia (linha P154 do backlog) e as regras gerais
  (sem salto de tamanho; carga so depois de ~1 s). Dono: "cuidado com retrocessos chame modelos
  externos para revisar" e revisao de tudo desde ontem por agy, omp e pi.
- Revisoes so leitura, por brief de relato e plano (saidas em `.clawness/work/review_2026-12-07/`,
  fora do Git): rodada 2 agy, omp e opencode (codex sem cota ate 10/12); rodada 3 de conformidade
  agy, omp e pi. Triagem na linha P154: corrigidos, rejeitados com o motivo e pontos (a)-(e).
- Testes antigos alterados, todos forcados pelo pedido e comentados: construtor de graficos
  (`custom whole-period sector-person breakdown groups people as series`: Bia 0.0 vira lacuna;
  `custom charts preserve explicitly selected zero-value combinations` e `selected unassigned
  sector keeps the full sentinel division`: so ganham a lista de areas, resultado igual); slot
  `customSeriesOmitsEmptyPersonCombinationsUnlessAsked` (areas no falso); slot da janela que usa
  `hideZeroSeries` no lugar de `hideZeroCategories`; `tst_PreferencesWindow.qml`
  (`test_each_section_row_calls_its_own_section` e `test_user_default_button_follows_the_saved_default`
  viraram os testes do rodape); registro do IconButton em `ActivityAnalyticsQmlTest.cpp`; falsos
  de porta com `personAreas`; linha que gravava `column_filter_selector.png` no build
  (`HelpAboutQmlTest.cpp`, do `5376d269`) removida.
- Validacao (Windows, `build\w\amd64\msvc\msvc22\dev`): compilacao saida 0; suite completa
  554/554 em 619 s (4 pulados de ambiente, os mesmos 4 da suite de 16h43); depois dela so mudou a forma de montar
  a chave da pessoa no grafico e de ler as areas (aviso do clang-tidy), com recompilacao e os 64
  testes de analises verdes. clang-format, qmlformat (15 QML), qmllint 0 aviso, clang-tidy sem
  aviso novo (11 antigos), cppcheck, Semgrep, gitleaks, detect-secrets e trufflehog limpos.
- Tempo: `ssa_qml_help_about_tests` 284 s na suite e 256 s sozinho (limite 540 s; historico
  151-178 s). Entre as suites de 16h43 e 18h31 todos os QML ficaram 25-35% mais lentos
  (frozen_search 71 -> 96 s), entao a causa nao foi isolada; o A/B contra o HEAD pede outra
  compilacao. Abertura do programa real offscreen na copia do banco: 15 s (P153: 13 s).
- Capturas offscreen com `QT_QPA_FONTDIR` (as de antes sairam com caixinhas):
  `Downloads\Temp\pos_pr15_2026-12-06\capturas_2026-12-07\preferencias_fontes_*.png` (3 temas) e
  `grafico_icones_*.png`. Pixels medidos no rodape: "Carregar padrao" desligado sem padrao salvo;
  "Aplicar" ligado (no `ssa-dark` texto #A8C5DF sobre #3D4857).
- Falhas admitidas: horarios estimados nas notas (2x), backup de 0 byte do `CMakeLists.txt`
  deixado fora do Git, correcoes de revisor aplicadas sem aprovacao dedicada, e `filters_visible`
  posto na secao Aparencia e desfeito por contrariar `docs/contracts/preferences-schema.md`.

## Branch `pos-pr15` - 2026-12-07 09h55 (portatil 0.9.109, P150 e triagem do P151)

- Dono (o caminho da pasta de binarios recentes seguido de "?????"): o portatil faltava. Pacote
  `scripts\package-windows.ps1 -SkipTests` no `41ddd7f3` (a suite completa de 01h15 testou o mesmo
  codigo; depois so mudou este arquivo): saida 0 em 965 s. Portatil
  `ssa_consulta_rapida_cpp-0.9.109-41ddd7f3f0b4-windows-amd64-msvc.exe`, 122235776 bytes, SHA-256
  `75621563E9BEDEF69E7620E2BFD8B006A7DD7FC7AD80C2B39C931CAF247955B9`. Aberto com janela numa copia
  do banco (quick_check ok, 104411 linhas) e perfil limpo: saida 0 em 58 s (primeira extracao),
  tabela carregada, log so com o aviso do MenuBar (P150 (i)). Copiado para a pasta de binarios
  recentes do dono; perfil apagado com manifesto `manifesto_limpeza_perfil_pacote.txt`.
- P150 e P151: resultado nas linhas do backlog (ATUALIZACAO 2026-12-07 09h55). Questionario de
  aparencia com 6 escolhas (letras, botoes do grafico, aba Aparencia, tema em dois lugares,
  janela de detalhes, texto de uma opcao) aberto no navegador do dono, fora do Git.

## Branch `pos-pr15` - 2026-12-07 09h10 (P153: compilacao completa e verificacao visual)

- Dono: "compile e verifique visualmente". `9404e231` ja publicado pelo dono (GitLab e GitHub).
- Compilacao completa `build-windows.ps1 -Toolchain msvc`: saida 0 em 54 s, sem erro nem aviso;
  `ssa_consulta_rapida.exe` das 09h07.
- Programa real offscreen (sem janela; o dono estava na maquina) numa copia do banco e num perfil
  temporario: abriu em 13 s, saida 0, 104411 SSAs, tema `ssa-dark`. Unico aviso no log: "QML
  MenuBar: cannot insert menu: menu is null", o mesmo de antes do P153 (P150 (i)). O modo de captura
  do programa nao abre aba do SAM: a aba foi vista pelos componentes reais no teste avulso.
- Captura avulsa (componentes reais `SamTabBar` e `SamArea`, Qt WebEngine, pagina local), pixel da
  pagina medido: `ssa-dark` escura (0,07) e, depois do botao, clara (1,00); `classico` clara (1,00)
  e, depois do botao, escura (0,07); dica do botao "Pagina clara"/"Pagina escura" conforme o caso.
  Globo 6 px depois da ultima aba, centrado na linha; contraste 10 px depois do zoom.
- Pagina local com tabela, celulas coloridas e SVG: no escuro a tabela fica legivel, as cores de
  situacao continuam distintas (verde, amarelo, vermelho escurecidos) e o Chromium clareia as
  cores do SVG (verde e azul mais claros). Imagens do SAM podem mudar de tom no escuro; o botao de
  contraste volta a pagina para clara.
- Imagens: `Downloads\Temp\pos_pr15_2026-12-06\sam_p153_A..F_*.png`, `zoom_*.png` e
  `app_p153_padrao.png`; perfil de teste apagado com manifesto `manifesto_limpeza_app_p153.txt`.
- Nao verificado: o SAM real escuro (rede interna e login do dono).

## Branch `pos-pr15` - 2026-12-07 01h15 (P153, navegador do SAM)

- Dono: "sim" para os nomes do menu SAM e "compile quando tiver certa hestabilidade obtida". Uma
  compilacao depois da edicao inteira (00h45, saida 0) e qmllint (saida 0); depois de corrigir o
  globo, so o alvo do teste de ajuda e o qmllint de novo (saida 0).
- Primeira rodada focada (5 programas com `-j 5`, 00h48): sam_tabs falhou no `test_9i` (o globo
  num `Item` ficou fora do TabBar, que so dispoe `TabButton`; a captura mostrou a barra sem o
  globo), help_about falhou na lista esperada do menu SAM (erro meu no teste: as trocas por
  posicao apagavam o separador) e frozen_search estourou o TIMEOUT de 180 s com a maquina
  carregada (sozinho: 69 s). Corrigidos os dois erros; sozinhos: sam_tabs 37/37, help_about
  42/42 (215 s), frozen_search 15/15.
- Suite completa `ctest -j 4 --output-on-failure --no-tests=error`: 551 de 551 em 362 s (01h09 a
  01h15). clang-format, qmlformat, qmllint, semgrep (2 testes C++), detect-secrets e gitleaks
  (15 arquivos) sem achado.
- Captura offscreen (teste avulso fora do repositorio, imagens em
  `Downloads\Temp\pos_pr15_2026-12-06\sam_p153_*.png`): pagina escura com o tema `ssa-dark`,
  clara depois do botao de contraste; globo logo depois da ultima aba, no meio da linha das abas.
- Nao verificado: o SAM real escurecido (precisa do login do dono).

## Branch `pos-pr15` - 2026-12-07 00h30 (andamento, nada publicado)

- A branch so existe no clone Windows: nem `origin/pos-pr15` (GitLab) nem `github/pos-pr15`.
  Commits locais sobre `a83884c1` (tag `v0.9.108`): `710ea5bc` (inicio da 0.9.109), `83fd5883`
  (P147 a), `3a1b19b4` (P150 n) e `5376d269` (P152, "Campos..." na aba "Por coluna"), mais o
  commit destes registros. Push pedido pelo dono 2026-12-07 00h30 ("faz ja asap commit push").
- Validacao do P152 (Windows MSVC dev, `build\w\amd64\msvc\msvc22\dev`): suite completa
  `ctest -j 6 --output-on-failure --no-tests=error` 551 de 551 em 640 s (23h58 a 00h09); antes,
  area 47/47 e preferencias 34/34. clang-format, qmlformat, qmllint, cppcheck, semgrep, clang-tidy
  (`ColumnCatalog.cpp`, `UiSettingsViewModel.cpp`, `UserPreferencesJsonCodec.cpp`),
  detect-secrets, gitleaks e trufflehog sem achado.
- Depois da suite entrou uma linha de captura no slot `column_filter_selector_hides_a_line_and_saves_it`
  (grava `column_filter_selector.png` na pasta do build, fora do Git): rebuild do alvo e os dois
  slots dos seletores rodados de novo, 4 de 4 (com `initTestCase` e `cleanupTestCase`). Captura
  offscreen conferida: "Campos..." no canto da faixa com margem, lista logo acima do botao, dentro
  da janela, "Mostrar todos" no fim.
- Teste existente alterado (forcado pelo pedido do dono): `tests/smoke/HelpAboutQmlTest.cpp`, fim do
  slot `advanced_card_selector_opens_under_its_button_and_hides_a_card`, exigia o botao escondido na
  aba "Por coluna"; agora exige o botao visivel.
- Erros na tela do dono 2026-12-06 23h25: 4 caixas "System Error" das DLLs do Qt, do meu teste rodado
  fora do ctest sem o Qt no PATH; fecharam ao parar o processo (PID meu); nenhuma ficou.
- Navegador do SAM (P153): decisao do dono registrada no backlog; nada no codigo nesta janela.

## Branch `pos-pr15` - 2026-12-05 00h56 (versao 0.9.109)

- Aprovacao dedicada do dono (00h, pergunta so sobre a branch): "sim, pode, mas antes crie o
  release e tag imediatamente. dai ao criar o branch ja trate como uma versao ... x.x.+1".
- Criada da `master` em `a83884c1` (tag `v0.9.108`), no clone principal, sem worktree. O primeiro
  commit sobe o `CMakeLists.txt` para 0.9.109; o `CHANGELOG.md` segue com "Nao publicado" vazio.
- Escopo, na ordem: P147 (a) apagar `openSelectedSsa`; P150 (n) `PreferencesDialog.qml:61`
  (`root.columnFlow`) mais teste; resto do P150; triagem do P151 com o dono.

## Resultado do release 0.9.108 - 2026-12-05 00h55 (tag na `master`, so Windows 11 amd64, PUBLICADO)

- Commit `a83884c1` (`release: 0.9.108`) publicado na `master` do GitLab e do GitHub as 00h16,
  com a permissao do dono para o push. Tag anotada `v0.9.108` (objeto `9c5e3d09`), tagger humano
  com e-mail noreply, mensagem sem atribuicao de ferramenta.
- Pacote `scripts\package-windows.ps1 -Release -Version 0.9.108` no HEAD da tag (00h08 a 00h20):
  saida 0, build limpo, suite Release 550 de 550 em 232.75 s (4 pulados por falta de dado real,
  como antes), `tagged_release: True`, pasta
  `dist\windows\amd64\msvc\releases\0.9.108-a83884c16343-windows-amd64-msvc`.
- Portatil aberto com janela real numa copia do banco real (backup do SQLite, `quick_check` ok),
  perfil isolado (`--project-root`, `--db`, `--config-dir`), sem app do dono aberto: saida 0 em
  25 s, 1283 de 104411 SSAs, semana 202649, tabela, detalhes, filtros e indicadores carregados.
  Unico aviso no log: "QML MenuBar: cannot insert menu: menu is null", ja registrado no P150 (i).
- CI do GitHub no commit da tag: os 8 workflows com sucesso; `ci.yml` run 47471068476 com os 5
  jobs verdes. O merge `4e28df95` tambem ficou com os 8 verdes.
- Checagem de publicacao: os 31 commits de `v0.9.107..v0.9.108` tem autor e committer humanos com
  e-mail noreply, 0 trailers; gitleaks no intervalo: 0 achados; zip, instalador e portatil
  extraidos com 7-Zip (5168 arquivos, 1,27 GB) e lidos em ASCII e UTF-16LE atras de caminho com
  nome de usuario, nome da maquina e e-mail: 0 ocorrencias (a mesma varredura acha um caso
  plantado).
- `gh release create v0.9.108 --verify-tag`, titulo "SSA Consulta Rapida 0.9.108": zip (171854547
  bytes), instalador (122193647 bytes) e `SHA256SUMS`; digests do GitHub iguais ao `SHA256SUMS`
  local. SHA-256 do zip: `1c1350d5d077220ad13dccbe5c9740062b46672acb8c9e995febad378ccd8f75`; do
  instalador: `a7ac6522020b4fc823dbdf209e0de6194c2485966e17aa032d9007ada20ca80f`; do portatil
  (nao vai ao GitHub): `e180cd20ddcd8797a976d921bed1cda7d974804ada1ea7e95661a4869b45e347`.
- Texto do release: `docs/release-notes-v0.9.108.md` da tag mais um paragrafo "Atualizacao na
  publicacao (2026-12-05)" com a suite Release, o CI e a abertura do portatil.
- Portatil copiado para a pasta de binarios recentes do dono (fora do Git).

## Release 0.9.108 - 2026-12-05 (so Windows 11 amd64)

- Ordem do dono (2026-12-05 00h, na pergunta da branch nova do pos-PR): "antes crie o release e
  tag imediatamente"; a branch nova comeca ja como a versao seguinte (0.9.109).
- Conteudo: a `master` em `4e28df95` (merge do PR 15) mais este commit de versao.
- Ordem: commit `release: 0.9.108` na `master`; tag local `v0.9.108`; `scripts\package-windows.ps1
  -Release -Version 0.9.108` no HEAD da tag (suite Release completa); portatil aberto na copia do
  banco; checagem antes de publicar; push da `master` e da tag; `gh release create` com o zip, o
  instalador e o `SHA256SUMS`.
- Pacote: Windows 11 amd64; Debian, macOS e arm64 retidos (temporario).
- O resultado entra numa secao "Resultado do release 0.9.108" acrescentada depois; se ela nao
  existir, o release nao foi concluido.

## PR 15: revisao final, varredura das listas antigas e merge - 2026-12-04 23h55

- Revisao final do PR inteiro (Fable, so leitura, 22h22-22h35, HEAD `e4309b5e`, 26 commits, foco
  nos commits com menos revisao): veredito "pode mesclar", 0 alta e 0 media confirmadas. Registrado
  em `RECOVERY_BACKLOG.md` P150: (m) macOS nao confirmado, o pacote pode sair sem o plugin de SVG
  (o app nao liga `Qt6::Svg`) e os icones ficariam vazios no .app; (n) fechar Preferencias descarta o
  rascunho de colunas da pesquisa ao vivo e nao o da aba da frente (`PreferencesDialog.qml:61`
  contra `:145`); (o) quatro baixos. Conferi (m) e (n) no codigo.
- Varredura das listas antigas (Fable, so leitura, 22h31-22h45: lista de controle de 11-04, plano
  do PR 10, alinhamento SAM, handoffs antigos, repo Python, clone antigo): 159 itens abertos, 91 ja
  registrados, 9 feitos sem registro, 59 abertos sem registro, agora no P151 (44 linhas, fonte e
  quem decide). Conferi cinco no codigo: (2), (9), (10), (14) e (21).
- Dono, antes das 23h52: "anota isso nos docs agora em tudo deixa tudo ok faz merge e prepara para fechar".
  Merge `interface-relatorios` -> `master` sem squash, autor e committer humanos, como o do PR 13.
  Antes do merge: CI do ultimo commit de codigo (`0ef9a9ec`) 8 de 8 verde; depois dele so commits
  de documentos; suite completa 550 de 550 no `0ef9a9ec`; pacote portatil aberto num banco real.
- Depois do merge, na ordem: P147 (a), P150 (n) (uma linha mais um teste), o resto do P150, a
  triagem do P151 com o dono. P149 fica para um release futuro.

## PR 15: inventario do pedido e o que fica para depois - 2026-12-04 22h15

- Inventario so leitura (subagente Opus) de A01-A35, B01-B08 e dos 25 pontos do dono, com cinco
  afirmacoes conferidas por mim no codigo. Atividade A: 31 feitos, 3 feitos com ressalva (A01 e A25
  sem os mockups 2 e 3; A31 sem a medicao da dica), 1 parcial (A17), A35 intocado. Atividade B: so a
  parte semi-automatica (catalogo, botao "Relatorios do SAM", os 5 principais em negrito).
- Dono 2026-12-04 22h: P149 sai para um release futuro; P147 (a), a atividade B e as cinco lacunas
  do inventario ficam para depois do PR 15 (`RECOVERY_BACKLOG.md` P150, que tambem corrige por
  acrescimo a linha P141 do ponto 14). Nada de codigo nesta entrada.

## Onda 3, lote 3: entrega - 2026-12-04 20h30 (branch `interface-relatorios`)

- Publicado nos dois remotes: `dfe3e15` (lote 3) e `0ef9a9ec` (correcoes da revisao, abaixo). PR 15
  com o texto atualizado.
- Suite completa do `0ef9a9ec`: 550 de 550 (20:07-20:15, Debug, Windows 11, Qt 6.12.1 MSVC).
- Pacote portatil Release do `0ef9a9ec` (`package-windows.ps1 -SkipTests`; a suite Debug acima
  testa o mesmo codigo): exit 0 (20:15-20:26). Aberto com janela numa copia `.backup` do banco real
  (quick_check ok, 104411 linhas), perfil limpo (`--project-root`, `--db`, `--config-dir` em pasta
  temporaria): exit 0 em 31 s, tabela carregada (1283/104411 SSAs no filtro salvo, pagina 1 de 26),
  indicadores de etapa na tela; o log so tem o aviso conhecido do MenuBar (P148 i). Exe copiado
  para `Downloads\Temp\binarios_recentes` (SHA-256 `F60538E235CA...`, 122218420 bytes); copia do
  banco e perfil apagados, manifesto em `Downloads\Temp\interface_relatorios_2026-12-03\pacote_0ef9a9ec`.
- Falta: decisao do dono (sim/nao) para fechar e mesclar o PR 15. Depois do PR: P147 (a) e (e).

## Onda 3, lote 3: correcoes da revisao do Fable - 2026-12-04 20h05 (branch `interface-relatorios`)

- Lote 3 commitado e publicado em `dfe3e15` (GitHub e GitLab iguais, PR 15 atualizado). Revisao so
  leitura do lote por subagente Fable (relatorio em
  `Downloads\Temp\interface_relatorios_2026-12-03\onda3\revisao\saida-fable-lote3.md`): 0 alto,
  1 medio, 6 baixos; cada um conferido no codigo antes de mexer.
- Corrigido no working tree:
  1. (medio) Pasta das abas que nao pode ser feita: `workFolder` passa o erro do
     `create_directories` para `OperationError("Falha ao preparar pesquisa em aba")` e
     `finishCapture` mostra o texto de um `OperationError` (`publicErrorMessage`, agora em
     `AsyncOperationErrorLog.h`, que tambem serve o `FilterPanelDistinctValueFetcher`, sem a copia
     local). Antes a tela dizia "Falha ao copiar pesquisa para nova aba".
  2. Preparo das analises: `SqliteActivityAnalyticsInitializer::prepare` (so no worker) espera ate
     5 s a trava de escrita presa por outro trabalho do proprio programa (resumo de derivadas da
     primeira pagina), como esse resumo ja faz com 1 s; erro de permissao falha na hora.
     `initialize` nao mudou (o teste "requires the database write lock" segue igual).
  3. O preparo saiu de `ActivityAnalyticsViewModel::hasActiveOperations` (volta ao texto de antes
     do lote): nao prende mais o "Cancelando..."; a saida espera por ele pelo
     `backgroundTasksRunning()`. Membro `preparing_` removido.
  4. `runInBackground`: o contador desce num `qScopeGuard`, em toda saida do worker.
  5. Troca de banco e configuracao de dados: `launching_` desliga o Cancelar enquanto a nova
     instancia abre (processo iniciado nao volta atras).
  6. Aba que falha ao montar: a copia local do `files` faz o arquivo ser apagado no worker tambem
     nesse caminho de erro.
- Testes novos: `SqliteFrozenSearchTests` "work root that cannot be made fails the capture and the
  next one retries"; `SearchTabsViewModelTests::a_failed_capture_shows_the_port_text`;
  `ActivityAnalyticsInitializerTests` "preparation waits for a write lock held for a moment";
  `DatabaseSwitchViewModelTest::launchOffersNoCancelAndLogsItsExceptionOnTheWorker`;
  `DataSetupViewModelTest::launchOffersNoCancelAndAnExceptionKeepsTheCurrentInstance` (este cobre
  tambem o lancador que lanca excecao, que faltava).
- Teste alterado (do proprio lote 3, contrato invertido pelo item 3):
  `ActivityAnalyticsViewModelTest::preparationRunsOffTheGuiThreadAndGatesReady` linha "durante o
  preparo" passou de `hasActiveOperations()` verdadeiro para falso, e ganhou
  `backgroundTasksRunning() > 0`. Dubles: `CapturingSnapshot.folderFails`; `FakeLauncher.hold`,
  `entered` (e `throwOnLaunch` no da configuracao de dados).
- Validacao (Windows 11, Qt 6.12.1 MSVC, Debug): build exit 0 (20:04-20:05, o primeiro build
  falhou so no teste novo por `REQUIRE_THROWS_WITH`, que este Catch2 nao traz sem os matchers;
  trocado por checagem do texto); testes da area (abas congeladas, analises, troca de banco,
  configuracao de dados, filtros, presentation) 82 de 82 (20:05-20:07); clang-format, semgrep
  (0), detect-secrets, gitleaks e cppcheck limpos nos 21 arquivos. Suite completa rodando no
  commit; resultado no proximo registro. P147 (d) marcado FECHADO (ja conferido, nada a corrigir).
- Fica para depois (RECOVERY_BACKLOG P148): reforco do teste da ordem da lista do SAM (duble com
  thread e atraso), checagem de thread no `closeAll`, teste do menu das analises e da recontagem
  dos indicadores no `readyChanged`, teste do `fileTaskRunning` segurando a saida; parar o preparo
  na saida (stop token) se o preparo real for longo; import iniciado durante o preparo ainda pode
  receber "banco em uso" (risco ja anotado).

## Onda 3, lote 3 (thread da tela e excecoes) - 2026-12-04 18h53 (branch `interface-relatorios`)

- Pedido do dono (P148 o7, 2026-12-04: nada de arquivo, banco ou processo na thread da tela; e
  "isso e importante, verificar e pegar": excecao de worker nunca volta para a thread da tela).
- Feito no working tree:
  - Helper unico `runInBackground` (`src/presentation/BackgroundTask.h`): trabalho no worker, so
    copias; excecao de qualquer tipo pega e registrada no worker; resposta na thread do dono, nunca
    depois de ele morrer; watcher void e resultado com mutex; pool opcional (um thread = ordem).
  - Exportacoes: PNG/SVG dos graficos de analise, PNG do grafo de derivadas e do diagrama de
    transicoes, CSV do grafico e relatorio da importacao gravados no worker (resposta por sinal ou
    callback). Erro de script devolvido pelo `QJSValue::call` vai para o log (F4).
  - Item 4: procura do LibreOffice no worker (`checkLegacyDerivadasConverter` +
    `legacyDerivadasConverterChecked`); o dialogo abre na resposta.
  - Item 5: nova instancia (troca de banco e configuracao de dados) aberta no worker; `running`
    fica ligado ate a resposta, entao o fechamento espera. QProcess e reentrante (doc Qt 6.11);
    `applicationFilePath` ja fica em cache na partida (`StartupOptions.cpp:57`).
  - Item 3: linha da lista de arquivos salvos do SAM gravada num pool de um thread (ordem dos
    salvamentos), contada em `activeTransfers` ate gravar; a falha chega por `savedFileRecorded` e
    entra no aviso da barra se ele ainda mostra aquele arquivo.
  - Item 6.1: a troca de banco chama `closeAll` (sem espera); o dreno do fechamento ja espera a
    captura. Item 6.3: fechar a janela de detalhes nao espera a linha do tempo.
  - Varredura de excecoes (subagente Fable, `Downloads\Temp\interface_relatorios_2026-12-03\onda3\
    varredura\saida-excecoes-fable.md`): nenhum caso alcancavel hoje (todo throw do src deriva de
    std::exception). Corrigidos os latentes: F1 linha do tempo e F2 indicadores (`catch (...)`; o
    resultado nao relanca na thread da tela), F3 texto vazio de excecao nunca vira sucesso nas
    preferencias (`failureText`), F5 carga cancelada da linha do tempo sem aviso no log, F6 junto
    do item 3, `main.cpp` construcao do runtime com `catch (...)` como o bloco seguinte.
  - DerivadasGraph: uma captura por exportacao (um redimensionamento durante a gravacao pintava de
    novo e gravava duas vezes).
- Mensagens e logs mudados (nenhum teste fixava): "Falha interna ao abrir a nova instancia" e
  "Falha interna ao abrir os dados configurados" sairam (qualquer excecao mostra o texto sem
  "interna"); o log do lancamento perdeu o caminho do banco; a falha do conversor XLS mostra
  "Falha ao verificar conversor XLS: detalhe no log" (o texto da excecao fica no log).
- Testes existentes alterados (so a chamada ou o duble; as conferencias continuam):
  - `ActivityAnalyticsViewModelTest::writeExportFilePersistsContent`: espera `exportFileWritten`.
  - `WorkflowProgressDialogQmlTest`: duble `saveReport` void que emite `reportSaved`; o teste
    espera o sinal.
  - `ActivityAnalyticsWindowQmlTest`: duble `writeExportFile` void que emite `exportFileWritten`.
  - `tst_AnalyticsCharts.qml`: `fileWriter` recebe `done`; `itemGrabber` virou `imageWriter`.
  - `AdvancedPopupQmlTest` (5 testes de grafico): `itemGrabber`/`svgGrabber` viraram
    `imageWriter`/`svgWriter` chamando `ChartImageExport.writePng/writeSvg`.
  - `PresentationSmokeTest::derivadas_import_dispatches_local_files_and_updates_status`: a
    checagem do LibreOffice espera o sinal.
  - `DatabaseSwitchViewModelTest::validatesOffThreadAndSignalsOnlyAfterLaunchStarts` e
    `DataSetupViewModelTest::defaultDestinationRunsOffThreadAndLaunchesConfiguredTargets`: a thread
    do lancamento agora e um worker (antes conferia a thread da tela; contrato mudado pelo o7).
  - `DataSetupViewModelTest::setupWithWarningsOpensTheAppOnlyAfterTheUserReadsThem`: espera o
    lancamento com QTRY.
  - `SamPageViewModelTest::saved_file_goes_to_the_history_and_a_failure_shows`: espera
    `savedFileRecorded` antes de cada conferencia.
  - `tst_SamArea.qml`: o duble responde por `Qt.callLater` e emite `savedFileRecorded`.
- Testes novos: exportador responde depois, falha de gravacao responde false e contexto destruido
  nao recebe resposta (arquivo gravado); grafo e diagrama gravados pelo escritor C++; lancador que
  lanca excecao mantem a instancia com mensagem; linhas do SAM na ordem e contadas ate gravar.
- Local (Windows, Debug): build 18:32-18:35 + 5 suites das exportacoes 5/5; build 18:43 + 11
  suites (exportacoes, LibreOffice, nova instancia, abas congeladas, help/about) 11/11; build
  18:52 + suite completa em andamento.
- Ainda abertos do lote 3: item 1 (analises preparadas na partida), item 2 (abas congeladas:
  limpeza na partida e liberacao no fechamento de aba), item 7 (dreno: copia/leitura de opcoes,
  janelas de detalhe), lista de downloads do SAM (`canOpenFile` por linha na thread da tela).
  `runInBackground` usa o pool global: uma gravacao pode esperar atras de uma importacao longa
  (anotado; nao medido).
- 19h10, itens que estavam abertos (working tree):
  - Item 1: o preparo das analises (trava de escrita + captura da semana) saiu da fabrica, antes
    da janela, e roda no worker pelo `ActivityAnalyticsViewModel` (porta nova
    `IActivityAnalyticsPreparationPort`, adaptador `SqliteActivityAnalyticsInitializer`). O menu
    "Analises de SSA" liga quando `ready`; falha = analises fechadas na sessao, como antes, com
    "Activity analytics unavailable:" no log. Sem banco nao ha servico de analises (como os
    indicadores). Os indicadores de etapa recontam quando o preparo termina. O fechamento espera
    o preparo. Risco: uma importacao iniciada nos primeiros segundos, durante o preparo, falha
    com a mensagem da trava de escrita (antes era impossivel: o preparo rodava antes da janela).
  - Item 2: a pasta das abas congeladas e a limpeza das pastas velhas passaram para a primeira
    captura (worker). Um `--project-root` sem escrita agora falha a captura com "Falha ao preparar
    pesquisa em aba", em vez de esconder o congelamento na partida. O arquivo de uma aba fechada
    e apagado num worker (`FrozenSearchSnapshot::files`, `SearchTabsViewModel::releasing`).
  - Item 7: a saida espera, alem do dreno de antes, a liberacao das abas, a copia/leitura do
    arquivo de opcoes e toda gravacao de `runInBackground` (contador `backgroundTasksRunning`).
    Fica fora de `hasActiveOperations` para nao prender a mensagem "Cancelando...".
  - Lista de downloads do SAM (`canOpenFile`): MANTER, dentro da decisao do dono de manter as
    checagens de abrir arquivo (so o nome no Windows; um status no Linux/macOS por arquivo).
  - Linhas do tempo de janelas de detalhes: so leitura, nao entram no dreno (anotado).
- Testes existentes alterados nestes itens: `SqliteFrozenSearchTests` "drops folders of crashed
  instances" e "never follows a directory link": a limpeza agora acontece na primeira captura,
  entao o teste chama `capture` antes de conferir (as conferencias ficaram iguais; o primeiro
  ganhou a conferencia de que a pasta velha ainda existe antes da captura). Duble
  `CapturingSnapshot` ganhou `files`. `SqliteFrozenSearchTests` "preserves all pages columns
  types and NULL": o handle novo `files` tambem segura o arquivo, entao o teste solta `files`
  depois das duas portas (confere que o arquivo ainda existe antes e sumiu depois). Pego pela
  suite completa das 19:22 (547 de 548).
- Testes novos: preparo das analises fora da thread da tela e `ready` (sucesso e falha); aba
  fechada solta o arquivo num worker; saida espera uma gravacao em segundo plano.

## Onda 3, lote 2 da interface - 2026-12-04 16h46 (branch `interface-relatorios`)

- Pedido do dono (P148 o1, o2, o5, o7, o8, o9, o10 e limiares, 2026-12-04): copia e leitura do
  arquivo de opcoes num worker, copia depois da gravacao pendente, "Restaurar tudo" sem arquivo
  aplica o padrao do programa; textos "Salvar como padrao do usuario", "Aplicar padrao do usuario",
  "Aplicar padrao do programa", agindo so na aba da tela (Tabela salva o rascunho da lista);
  titulo do grafico customizado centralizado sobre os dados; tendencia so com a semana mais nova
  atual ou anterior; faixa dos indicadores verde/amarela (ate 5%)/laranja (ate 15%)/vermelha.
  Data de cadastro do SAM gravada sem conversao para UTC. Motivo de manter na thread da tela
  anotado no codigo (opcoes na partida, checagem do banco, abrir arquivo, log). Documento novo
  `docs/architecture/program-structure.md` + `.drawio` (camadas, threads, os 22 trabalhos em
  segundo plano, metodo da varredura).
- Local (Windows, Debug): build 16:28-16:32 sem erro; suite completa 547 de 548 (646 s). A falha
  era o teste novo `table_section_defaults_act_on_the_search_tab_on_screen`: o padrao da Tabela
  saia na ordem da lista de colunas, perdendo a ordem arrastada na tabela (regressao do proprio
  lote, pega pelo teste). Corrigido em `MainPreferenceFlowCoordinator::shownValues` (colunas
  marcadas na ordem da tabela, as novas no fim); build 16:44 e `ctest -R
  "ssa_qml_frozen_search_tests|ssa_presentation_smoke|preferences"` 33 de 33. Suite completa nao
  reexecutada depois da correcao; `all_qmllint` e capturas nao rodados.
- Testes existentes alterados (contrato mudado pelo pedido do dono):
  - `JsonPreferencesStoreTests` A33: sem arquivo a copia devolve vazio (antes lancava excecao);
    titulo "...and gives nothing without one".
  - `PresentationSmokeTest`: mensagens novas ("Padrao do usuario salvo/aplicado", "Nenhum padrao
    do usuario salvo nesta secao"); a copia agora espera com QTRY (worker); `savesAtBackup()==0`
    virou "a copia tem o valor da mudanca pendente" e `saveCount()==0` virou "o tema salvo nao
    mudou"; o fake de `backup()` devolve `optional`.
  - `tst_StageIndicatorStrip.qml`: os dados ganharam o campo `state`.
  - `FrozenSearchQmlTest`: o harness guarda o `FakePreferences` num membro (antes temporario).
- Testes novos: restaurar sem arquivo, copia com mudanca pendente, secao Tabela na aba da tela,
  titulo centralizado, tendencia com semana velha, limiares do dominio e do view model, data do SAM
  em tres formatos.
- Achados ainda abertos (proximo lote, lista em `docs/architecture/program-structure.md`): os 8
  pontos da varredura de 13 mais 2 exportacoes PNG gravadas pelo QML (grafo de derivadas e
  diagrama de transicoes); o fechamento nao espera a copia/leitura de opcoes (job 15) nem os
  trabalhos das abas congeladas. Varredura refeita por dois metodos em andamento (subagentes);
  Codex sem cota ate 20:01, OpenCode erro 500, agy sem cota (dependencias externas).

## Onda 3, lote 1 da interface - 2026-12-04 16h10 (branch `interface-relatorios`)

- Pedido do dono (2026-12-04): barra do topo (alturas iguais, campo editavel x so exibicao, icones
  SVG com dica, Preferencias e Importar em icone, desfazer e "x" do mesmo tamanho, semana na
  fonte da contagem, espacos do tema), etiquetas dos filtros aplicados de volta na largura do
  texto (regressao do `b70aa89`), divisores mais escuros com brilho, borda da tabela junto aos
  detalhes, faixa de filtros com uma linha da tabela a mais, "Campos..." do tamanho dos botoes de
  estado, nome do campo dentro da caixa nos filtros avancados (formas curtas e dica), faixa dos
  indicadores pela cor do dado (verde sem atraso, vermelho com atraso, azul sem numero), caixa
  "Excluir SCA/SES/STE" retirada do painel. Contratos em `docs/contracts/gui-behavior.md`.
- Local (Windows, Debug): build 15:53-15:56 sem erro; suite completa 543 de 545 (550 s). As 2
  falhas eram testes desta rodada: `AdvancedPopupQmlTest` `summary_tags_keep_...` lia as
  posicoes antes do polish (as etiquetas novas nascem em x 0) e `HelpAboutQmlTest`
  `main_split_b_...` esperava a linha da tabela de 30 px, mas a densidade padrao e a compacta
  (25 px); `main_split_b2_hides_...` comparava antes do polish. Corrigidas nos testes (espera com
  QTRY e 188 + 25); a rodada seguinte reexecuta. Capturas offscreen de "a", "b" e "b2" com
  detalhes em `Downloads\Temp\interface_relatorios_2026-12-03\capturas` (16:07).
- Testes existentes alterados (contrato mudado pelo pedido do dono):
  - `tst_SearchBar.qml`: Preferencias e Importar sao icones com dica (antes `secondary`, botao de
    texto); altura da barra 132/148/164 (antes 126/142/158) e grupo da busca 30/34/38.
  - `tst_StageIndicatorStrip.qml`: a faixa diz o estado do dado
    (`test_the_stripe_tells_the_state_and_the_trend_is_not_one` no lugar de
    `test_each_stage_has_a_stripe_of_its_own_color_and_none_is_red`); a linha de atraso sem numero
    fica apagada.
  - `tst_AdvancedFilterLines.qml`: sem coluna de rotulo; o nome do campo fica na caixa
    ("Situacao" em vez de "Valor"/"=APV", dica "Situacao\n=APV").
  - `AdvancedPopupQmlTest` `macro_combo_shows_...`: o texto da caixa e "Macro" e o valor aplicado
    vai em `appliedText` ("Baixar").
  - `HelpAboutQmlTest`: seletor de cartoes com 24 px centralizado; `iconOnly` falso em 1180x760;
    faixa da divisao "b" 188 + 25.
- Testes novos: `summary_tags_keep_the_width_of_their_text_in_a_wide_bar`,
  `main_split_b2_hides_its_side_filters_and_a_click_saves_no_width`,
  `display_rows_give_the_late_number_only_where_the_late_line_has_one` e cinco em
  `tst_AdvancedFilterLines.qml`.

## Divisoes "b" e "b2" + causa do CI do Linux - 2026-12-04 14h10 (branch `interface-relatorios`)

- Pedido do dono (2026-12-04): indicadores sob os detalhes na divisao "b" (grade de ate 3 por
  linha) e divisao nova "b2" (filtros sob os detalhes, indicadores sozinhos sob a tabela); codigo
  flexivel para outras divisoes (`splitPlaces` no Main.qml); cartoes com faixa de cor por etapa e
  afastados da barra divisoria. Contrato em `docs/contracts/gui-behavior.md`.
- CI do `df9a158`: macOS verde, Linux ainda vermelho na area "Grafico"; causa real achada e
  corrigida (P148 (r) no `RECOVERY_BACKLOG.md`).
- Local (Windows, Debug): build 13:46 + suite completa 545 de 545 (575 s, sem a correcao da area
  "Grafico", editada depois); build incremental com ela + `ctest -R "analytics|activity"` 52 de
  52; teste novo visto falhando sem a correcao; runner QML dos indicadores 11 de 11;
  `all_qmllint` 0; capturas offscreen de "a", "b" e "b2" em
  `Downloads\Temp\interface_relatorios_2026-12-03\capturas`.
- Testes existentes alterados (contrato mudado pelo pedido do dono): `HelpAboutQmlTest`
  `main_split_b_...` (a coluna da direita, nao mais os detalhes, ocupa a altura toda; os
  indicadores ficam sob os detalhes) e `view_menu_split_entries_...` (4 entradas em vez de 3);
  `ActivityAnalyticsWindowQmlTest` `chart_area_...` (a espera nao derruba o teste; as checagens
  sao as mesmas).

## Onda 2 da interface - resultado 2026-12-04 11h00 (commit `915292c`, publicado)

- Commit `915292c` (onda 2 + correcoes da revisao so leitura) publicado no GitLab e no GitHub,
  conferido com `git ls-remote` nos dois; PR 15 com head `915292c`. Antes do push: autor e
  committer humanos com e-mail noreply, sem trailers, gitleaks em `6cd1002..915292c` sem achados.
- Local (Windows, Debug): build sem avisos, suite completa 545 de 545 (512 s), `all_qmllint` 0.
- CI do push (run 47329310380): 7 de 8 workflows verdes; `ci` verde no Windows e nos dois
  `sam-tabs`, vermelho no Linux e no macOS por dois testes (detalhe no `RECOVERY_BACKLOG.md`,
  P148 (p)); correcao no commit seguinte, prova so no proximo CI.
- A secao abaixo (08h31) fica como registro; a frase "ainda sem commit" deixou de valer.

## Onda 2 da interface - 2026-12-04 08h31 (branch `interface-relatorios`, ainda sem commit)

- Conteudo: Preferencias em 7 abas com meu padrao/restaurar/arquivo e "Restaurar tudo" com
  backup; divisao Hoje/A/B (A padrao); indicadores por etapa sob os filtros da pesquisa ao vivo;
  abas de detalhes estilo navegador; filtros por coluna em grade; filtros avancados numa linha;
  relatorios rapidos "Juntos"/"Por periodo"; botao "Relatorios do SAM". Detalhe no
  `RECOVERY_BACKLOG.md`, linhas P147 e P148.
- Suite completa de 2026-12-04 00h14-00h24: 539 de 545. As 6 falhas eram testes novos da onda e
  runners sem registro de tipos. Corrigidas no working tree; tres eram defeitos do produto
  (P148 k): caixa de filtros presa alta depois de remover chips, abas sem face (`TabFace.qml`) e
  faixa de indicadores tomando a divisao "a".
- Validado antes do build final: os 6 programas QML focados passaram (build de 08h15) e o runner
  das analises, lido do fonte, deu 166 de 166. Em andamento: build unico, suite completa e
  `all_qmllint`. Depois: capturas das tres divisoes, medicao da partida, commit, checagens de
  publicacao, push e PR 15.

## Resultado do release 0.9.107 - 2026-12-03 22h09 (tag na `master`, so Windows 11 amd64, PUBLICADO)

- Ordem do dono (2026-12-03 20h30, sobre "Push do branch interface-relatorios e release 0.9.107:
  aguardam sua ordem"): "todos acima sim". A tag ficou na `master` em `604d8ab` (commit de merge
  do PR 13), e nao na `dev` como dizia o plano da secao "Release 0.9.107" mais abaixo. O trabalho
  do branch `interface-relatorios` nao entra nesta versao.
- Criterio, tudo medido no commit `604d8ab`:
  - CI do GitHub no push da `master`: os 8 workflows com sucesso (`ci`, Codacy Security Scan,
    DevSkim, flawfinder, secrets, semgrep, Snyk Code, SonarCloud analysis). `ci.yml`, run
    47184864409: os 5 jobs (`windows`, `linux`, `macos`, `linux-sam-tabs`, `macos-sam-tabs`) com
    sucesso, na segunda tentativa do run. E a primeira prova em macOS e Linux dos ajustes
    `d2294ed` e `e82aa7c`.
  - Suite Debug completa (Windows, Qt 6.12.1 MSVC): 522 de 522, 0 falhas, 343.45 s.
  - Pacote de conferencia sem `-Release`: build Release 684/684, suite Release 522 de 522 em
    152.01 s.
  - Portatil de conferencia aberto numa copia do banco real (backup do SQLite, `quick_check` ok,
    104411 SSAs), em perfil isolado (`--project-root`, `--db`, `--config-dir`): sem janela
    (saida 0) e com janela real (saida 0 em 11 s, com o teclado parado ha 198 s). Nos dois, 1283
    de 104411 SSAs, semana 202649, tabela, detalhes e filtros carregados.
- Tag anotada `v0.9.107` (objeto `9826dd9`) em `604d8ab`, criada as 21h42: tagger humano com
  e-mail noreply do GitHub, mensagem sem atribuicao de ferramenta.
- Pacote final com `scripts\package-windows.ps1 -Release` na tag (21h43 a 22h00): saida 0, suite
  Release 522 de 522 em 136.64 s, `tagged_release: True`, pasta
  `dist\windows\amd64\msvc\releases\0.9.107-604d8ab4428e-windows-amd64-msvc`. O portatil final foi
  aberto na copia do banco sem janela: saida 0 em 35 s, mesma tela.
- Checagem de publicacao, antes do push da tag:
  - Autoria: os 38 commits de `v0.9.106..v0.9.107` tem autor e committer humanos com e-mail
    noreply; 0 trailers `Co-authored-by`, `Signed-off-by` ou `Generated-by`. Um assunto antigo
    (`fe379de`) cita "Claude transition"; ja estava publicado na `master`.
  - Segredos: gitleaks no intervalo da tag, 0 achados.
  - Dados pessoais: zip, instalador e portatil extraidos com 7-Zip (5063 arquivos, 1,27 GB) e
    lidos em ASCII e UTF-16LE atras de caminho com nome de usuario, nome da maquina e e-mail: 0
    ocorrencias; `release.json` e `SHA256SUMS`: 0.
- Publicacao (22h08 a 22h09):
  - `git push origin v0.9.107`: GitLab e GitHub; `git ls-remote origin` e `git ls-remote github`
    mostram o mesmo objeto de tag e o commit `604d8ab`.
  - `gh release create v0.9.107 --verify-tag`, titulo "SSA Consulta Rapida 0.9.107", tres
    arquivos: o zip (171621177 bytes), o instalador (121972504 bytes) e o `SHA256SUMS` (278
    bytes). Os digests que o GitHub guardou sao iguais aos do `SHA256SUMS` local (diff vazio).
  - SHA-256 do zip: `55f72dbbcaa92b4faaa56ae81e4741e9e3bfa8c7dd33b52d98e718eb2577623e`; do
    instalador: `c1ca90d69d4a81c8d956581273651050883df40ed59316de19674d7a60f94f87`; do portatil
    (nao vai ao GitHub): `1ca033d9d1368000eac12c0191e29a486f3f5c13fb93bba87668a9462c4c91f6`.
  - Nenhum workflow comecou com o push da tag.
- Texto do release no GitHub: `docs/release-notes-v0.9.107.md` como esta na tag, mais um paragrafo
  "Atualizacao na publicacao (2026-12-03)" com os numeros do commit da tag (522 de 522 em Debug e
  em Release, CI verde no run 47184864409). O arquivo da tag ainda diz "521/521" e descreve o run
  vermelho anterior; ele nao foi alterado, porque a tag nao se move.
- Portatil final copiado para a pasta de binarios recentes do dono (fora do Git); o das 10h01, do
  commit `f3bc0c3`, saiu de la.
- Nota de roteiro (acrescenta a nota da secao "CI manual e release 0.9.107 preparado", que dizia
  que o pacote nao abre com `offscreen`): o pacote abre sem janela quando o ambiente tem
  `QT_QPA_PLATFORM=offscreen`, `QT_QPA_PLATFORM_PLUGIN_PATH` apontando para `plugins\platforms` do
  Qt instalado e `QT_QPA_FONTDIR` para a pasta de fontes do Windows (sem ela a captura sai com
  quadrados no lugar das letras). Essa abertura nao usa o `platforms\qwindows.dll` do pacote; a de
  janela real usa.
- NAO feito:
  - Abertura com janela real do pacote FINAL. A de janela real foi do pacote de conferencia, do
    mesmo commit; na hora do final o dono estava voltando a maquina e uma janela de teste tomaria
    o teclado dele.
  - Debian, macOS e arm64: retidos (decisao temporaria do dono).
  - O `CHANGELOG.md` e as notas de dentro da tag continuam dizendo que a tag e o release "ainda
    nao existem"; a correcao esta neste branch e entra na `master` no proximo merge.
- Limpeza: copia do banco, perfis de teste, arquivos extraidos, copias enviadas e a copia
  extraida do portatil apagados, com manifesto fora do Git. Nenhum processo do programa ficou
  aberto.

## Interface e relatorios, lote A-L0 - 2026-12-03 16h (branch `interface-relatorios`, commit local, sem push)

- Ordem do dono (15h40): abrir um branch novo para os dois pedidos de 2026-12-03 (interface e
  busca automatizada de relatorios) e incluir a verificacao de qualidade grafica e de fontes.
  Branch `interface-relatorios` criado da `dev` em `ccfdb59`. O plano fica fora do Git
  (`.clawness/work/sessao-2026-12-03/plano-ui-relatorios-v2.md`, secoes 0 a 9).
- Atualizacao 20h55, respostas do dono das 20h30 (MOCKUP 1 e mockup das areas APROVADOS, "so o
  conteudo da aba escolhida esta pequeno"; divisao A como padrao e pedido de mais opcoes "que
  misturasse B e C com o navegador de SSA e juntando os demais dados, filtros e indicadores";
  "Ano ate agora" para de limpar: sim; padrao dos rapidos fixo em SMIN / IEE3; lembrar a altura
  da faixa de baixo e esconder os filtros em "Exibir": sim; push do branch e release 0.9.107:
  sim). Feito neste lote, no working tree e depois em commit local, sem push:
  (1) analise customizada (`app/desktop/qml/analytics/AnalyticsCustomAnalysis.qml`): o Periodo
  virou uma grade so (rotulo, primeiro campo, segundo rotulo e ultimo campo alinhados entre as
  tres linhas, cinco campos de uma largura, atalhos em botoes de uma largura ao lado da linha,
  ou embaixo dela abaixo de 900 px); area nova "Grafico" com as tres opcoes de marcar na
  vertical, uma coluna reservada e "Gerar grafico" / "Cancelar" no canto inferior direito;
  "Ano ate agora" nao limpa mais divisoes, setores e pessoas. Tres slots novos em
  `tests/smoke/ActivityAnalyticsWindowQmlTest.cpp`:
  `period_fields_and_shortcuts_stand_in_columns_of_one_width`,
  `chart_area_holds_three_options_in_a_column_and_the_two_commands` e
  `year_to_date_keeps_the_chosen_scope_and_fills_an_empty_one`. Nenhuma linha de slot antigo
  desse arquivo foi removida.
  (2) mockups: a caixa "conteudo da aba escolhida" (`tests/smoke/ControlsLab.qml`) e "campos da
  SSA escolhida" (`tests/smoke/AreasLab.qml`) passou de 34 / 30 px com letra de 10 px para 56 px
  com a letra da tabela. Leitura minha do pedido: "conteudo da aba" e a caixa sob as abas.
  (3) pagina nova `tests/smoke/LayoutMixLab.qml` (desenhada pela `LayoutLab.qml`, que ganhou
  `heading`, `schemes` gravavel, o painel "Navegador do SAM", rotulo proprio por painel e o nome
  da tabela a esquerda da gaveta): hoje com o SAM aberto (12 linhas, tabela de 775 px) e cinco
  mistas: F = B + C (detalhes na lateral, filtros em gaveta, indicadores em faixa; 20 linhas,
  1136 px), G = F com o SAM aberto (20 linhas, 774 px), H = F com o SAM em aba da lateral
  (20 linhas, 1036 px), I = lateral unica com abas Detalhes, SAM, Filtros e Indicadores
  (23 linhas, 1036 px), J = SAM a direita e faixa de baixo com abas (14 linhas, 774 px). Leitura
  minha do pedido: "navegador de SSA" e a pagina do SAM dentro do programa. Slot novo
  `layout_gallery_draws_the_mixed_splits_with_the_sam_browser`
  (`tests/smoke/ThemeGallerySmokeTest.cpp`). Mudanca em slot antigo a declarar: o corpo de
  `layout_gallery_draws_today_and_five_options_with_their_table_rows` (criado hoje em `e4ebbfc`)
  foi para a funcao `drawLayoutStudy`, que os dois slots chamam, com as mesmas verificacoes e as
  mesmas seis contagens de linhas.
  Validacao deste lote: um build (dois alvos de teste, 62 s e 6 s, na trava compartilhada);
  `ssa_qml_activity_analytics_window_tests` 27 de 27 e `ssa_qml_theme_gallery_tests` 8 de 8, sem
  tela. Prova de ida e volta, uma quebra por slot novo, cada uma derruba o seu: limpar a selecao
  em `applyYearToDate` ("Actual size 0, Expected SMME"), campo "Semana inicial" 10 px mais largo
  (`same(box(name).width(), firstYear.width())`), `rows: 2` nas opcoes do grafico (terceira opcao
  em x 254 em vez de 26), detalhes de G por cima do SAM (`!rect.intersects(other)`). A suite
  completa NAO foi rodada depois deste lote: fica para o fim do lote seguinte, num build so.
  Push: o `git push -u origin interface-relatorios` foi negado pelo classificador do modo
  automatico do Claude Code; fica para o dono rodar. Release 0.9.107: nao comecado (pede arvore
  limpa na `master`, um build Release e janela real para conferir o pacote).
- Atualizacao 19h58, estudo da divisao da tela principal (pedido novo do dono as 19h32: "estudar
  melhores divisoes da tela principal que o esquema atual com detalhes embaixo do lado esquerdo
  filtros do lado direito ... oferecer algumas opcoes"): pagina nova `tests/smoke/LayoutLab.qml`,
  desenhada pelo slot novo `layout_gallery_draws_today_and_five_options_with_their_table_rows`
  de `tests/smoke/ThemeGallerySmokeTest.cpp`, com a janela de hoje e cinco opcoes em escala
  (1580 por 940, densidade normal). Nenhuma tela do programa muda. Medidas de hoje
  (`app/desktop/qml/Main.qml:520-674` e a captura do smoke): area de trabalho 1564 por 722,
  tabela 1564 por 392 (12 linhas de 30 px sob o cabecalho de 30), faixa de baixo 320 px (34% da
  altura, `Theme.bottomPaneHeightRatio`, limites 280 a 380) com detalhes 558 e filtros 999 de
  largura. Linhas de tabela calculadas pela pagina a partir dos paineis de cada opcao: hoje 12;
  A (mesma divisao, faixa menor com filtros de uma linha e indicadores) 14; B (detalhes na
  lateral direita, filtros em faixa sob a tabela) 16; C (filtros em gaveta, detalhes embaixo na
  largura toda) 15; D (tres colunas) 23, com a tabela em 828 px; E (faixa de baixo com abas) 14.
  O slot confere esses numeros, que todo painel fica dentro da area de trabalho e que nenhum
  cobre outro (a gaveta e a excecao, porque abre por cima). Prova de ida e volta: com o painel
  de detalhes da opcao A por cima da tabela o slot falha em `!rect.intersects(other)`. Dois
  achados de leitura do codigo para a conversa com o dono: a altura da faixa de baixo nao e
  lembrada (`Main.qml:589` liga a altura a janela e o puxador de `Main.qml:547-553` nao grava
  nada, ao contrario da largura dos detalhes em `Main.qml:600-603`) e o menu "Exibir" so
  esconde os detalhes (`Main.qml:344-350`), nunca os filtros.
- Atualizacao 19h35, validacao e commits locais dos lotes das 17h10: a primeira suite completa
  atravessou a espera do laptop (tampa fechada, maquina congelada das 17:14:02 as 18:58) e foi
  descartada; a segunda rodou das 19:00:37 as 19:10:11 com 522 de 522 (572,99 s), `all_qmllint`
  exit 0 e nenhuma entrada em espera no intervalo. Commits locais, sem push: `499e56b`
  (correcoes do MOCKUP 1), `d3b6a05` (analise customizada em tres areas), `25b298c` (docs). O CI
  da `master` (`604d8ab`) ficou todo verde depois da nova rodada do job `macos` (20,7 min).
- Atualizacao 19h35, mockup das outras areas (o dono perguntou se o mesmo tratamento do MOCKUP 1
  tinha sido avaliado para detalhes, navegador do SAM e filtros: nao tinha): pagina nova
  `tests/smoke/AreasLab.qml`, desenhada pelo slot novo
  `areas_gallery_draws_every_proposed_icon_button_in_the_theme_box` de
  `tests/smoke/ThemeGallerySmokeTest.cpp` nos temas paper e ssa-dark, com "Hoje" e "Proposta"
  de: abas de detalhes (Campos, Linha do tempo, Transicoes), barra do navegador do SAM, filtros
  por coluna e filtros avancados com uma faixa de indicadores por familia de relatorio. Os
  numeros dos indicadores sao EXEMPLO: o que conta como atrasada em cada etapa e definicao do
  dono. As linhas "Hoje" foram redesenhadas com os componentes e as medidas lidas no codigo
  (`FilterTabButton`, `SamPage.qml:107-188`, `ColumnFilterRow.qml:20-72`,
  `AdvancedTextFilterCard.qml:58-164`), nao sao captura da tela real. Seis desenhos novos em
  `app/desktop/qml/icons/` (`arrow-left`, `arrow-right`, `reload`, `minus`, `download`,
  `external`), ainda fora do `CMakeLists.txt` porque nenhuma tela do programa os usa. Mudanca em
  teste existente, sem afrouxar nada: o slot `controls_gallery_draws_every_icon_button_in_the_theme_box`
  passou a chamar o auxiliar privado `drawGalleryPage` (carregar a pagina, desenhar nos dois
  temas, conferir que cabe, salvar a imagem: as mesmas verificacoes, agora usadas pelas duas
  paginas) e o registro de `IconButton`, `FilterTabButton`, `FrozenSearchTabBar` e `SummaryTag`
  foi para `initTestCase`. `tests/smoke/ControlsLab.qml` usa `tests/smoke/LabTabFace.qml` no
  lugar da copia interna. Prova de ida e volta: com um desenho inexistente na pagina o slot novo
  falha pelo aviso do Qt.
- Atualizacao 19h35, relatorios rapidos da analise customizada (resto do P141 b): mantem a
  divisao e o setor escolhidos e, sem nada escolhido, comecam em SMIN / IEE3 quando os dois
  estao nas listas; sem eles, todos os setores, como antes (o teste antigo
  `executed_by_person_preset_fills_current_dimension_values_without_running` continua igual e
  verde). O padrao mora no dominio (`src/domain/ActivityAnalyticsTypes.h`) e chega a tela pelo
  view model; a tela so compara com as listas. Efeito colateral medido no teste: com o padrao
  o relatorio faz um pedido de listas a mais (o das pessoas do setor padrao). Testes novos
  `quick_report_starts_on_the_default_scope_and_keeps_a_chosen_one` (janela) e
  `quickReportDefaultScopeIsTheOwnerDivisionAndSector` (view model real); o
  `FakeAnalyticsViewModel` ganhou as duas propriedades. Provas de ida e volta: padrao desligado
  falha com "selectedDivisions size 0, esperado SMIN"; relatorio limpando a divisao falha com
  "size 0, esperado SMME". Suite completa dos dois lotes: 19:23:47 a 19:31:14, 522 de 522
  (446,44 s), `all_qmllint` exit 0, nenhuma entrada em espera.
- Atualizacao 17h10, resposta do dono ao MOCKUP 1 ("bem feito, especialmente no tema claro") e
  tres correcoes pedidas, aplicadas: `icons/backspace.svg` mais longo (13 por 8 no lugar de 11,5
  por 9); o botao pequeno era pouco legivel, entao o desenho passa a ter um tamanho so (16 px) e
  o pequeno so tem a caixa menor (20 px): saiu a medida `iconSizeSmall` do `Theme.qml` (ficam
  cinco medidas novas, nao seis) e a propriedade `drawing` do `IconButton.qml`;
  `tst_IconButton.qml` confere o desenho do pequeno contra `iconSize`; na galeria, a bola do tema
  vira um quadrado de 14 px dentro da caixa do botao de icone, e a secao 4 ganhou a linha "Hoje".
  O dono aprovou as abas de pesquisa, a barra e os chips como estavam no mockup.
- Atualizacao 17h10, analise customizada (P141 b; o dono cobrou e mandou incluir nesta etapa):
  `app/desktop/qml/analytics/AnalyticsCustomAnalysis.qml` reorganizado em tres areas com titulo
  (componente interno `AreaBox`, mesmo desenho das caixas de Divisoes, Setores e Pessoas):
  Periodo (linha 1 "Ano inicial", "Ano final", "Ano ate agora", "Ultimos 12 meses"; linha 2 o
  periodo mensal; linha 3 "Semana inicial" e "Semana final"; os tres rotulos da esquerda com a
  mesma largura, para os campos comecarem no mesmo x), Metricas (grade de sempre mais a janela de
  alerta e "Atualizar opcoes") e Relatorios rapidos (os cinco botoes). Contradicao removida: ano
  ou semana digitados a mao chamam `onRangeTyped()`, que zera o mes (`periodMonth` 0, `periodScope`
  0) e faz o ano do periodo mensal seguir o "Ano final"; o campo do mes mostra "-". Antes o campo
  continuava mostrando o mes antigo e a nota "Mes ISO de referencia" continuava na tela.
  Nenhum `objectName` antigo mudou; `analyticsCustomActionControls` continua ancestral dos botoes
  rapidos (o teste antigo mede o botao dentro dele). Teste novo em slot novo:
  `custom_form_areas_follow_the_owner_order_and_a_typed_range_shows_no_month`
  (`tests/smoke/ActivityAnalyticsWindowQmlTest.cpp`), em 1180 e 760 px de largura; nenhum slot
  antigo mudou. Antes de compilar, os 22 slots antigos passaram contra a tela nova (o teste le o
  QML da pasta de fontes); depois de compilar so esse programa de teste, 23 de 23. Falta de
  P141 (b): relatorios rapidos com a divisao e o setor escolhidos e padrao SMIN.DT / IEE3, e a
  decisao de separar ou nao anuais, mensais e semanais (ver a linha do P141 no backlog).
- Atualizacao 17h05, CI do push na `master` (`604d8ab`, run `47184864409`): `windows`, `linux`,
  `linux-sam-tabs` e `macos-sam-tabs` verdes (primeira vez que um job de macOS roda desde o
  P145); o job `macos` foi cancelado de novo pelo GitHub por falta de maquina, sem rodar nenhum
  passo. Pedido de nova rodada so desse job feito as 17h06 (`gh run rerun --failed`).
- Atualizacao 16h26: PR 13 mesclado na `master` por ordem do dono ("Merge agora", depois de
  avisado de que os dois jobs de macOS do CI nao rodaram: o GitHub cancelou por falta de
  maquina, "The job was not acquired by Runner of type hosted even after multiple attempts").
  `master` = `604d8ab` no GitLab e no GitHub (`git ls-remote` nos dois), commit de merge sem
  squash com autor e committer humanos; o GitHub marcou o PR como MERGED. Antes do merge, no CI
  de `ccfdb59`: `windows` (40 min), `linux`, `linux-sam-tabs` e `Analysis` verdes; P132 dos dois
  escritores 0,69 s no Windows do CI. Pendente de leitura: CI do push na `master`
  (run `47184864409`), primeira prova de macOS das correcoes do P145.
- Antes do lote, em `ccfdb59`: build completo dev e suite completa 522 de 522 (415 s); o teste
  P132 dos dois escritores passou em 0,54 s. Fecha o item "a suite completa nao foi rodada de
  novo" da atualizacao de 15h40 abaixo.
- Lote A-L0 (base da linguagem visual; nenhuma tela do programa muda ainda):
  - `app/desktop/qml/components/IconButton.qml` (novo): o botao de icone unico. Caixa quadrada
    do tema (26 px; 22 e 30 nas densidades; 20 px na versao pequena de aba, chip e linha densa),
    sem moldura em repouso, fundo so com o mouse em cima ou pressionado, cor de perigo so nesses
    dois estados, e uma dica curta que e tambem o nome acessivel.
  - `app/desktop/qml/icons/` (novo): 12 desenhos SVG proprios (desfazer, limpar, aplicar, mais,
    fechar, quatro setas, tres pontos, grafo, copiar). Motivo: os caracteres de texto usados hoje
    vem de fonte de reserva, que muda por sistema (`components/SearchAndPager.qml:86`). O pacote
    do Windows ja leva o suporte a SVG (`Qt6Svg.dll`, `imageformats/qsvg.dll`): nenhuma DLL nova.
  - `app/desktop/qml/Theme.qml`: seis medidas novas (`iconBox`, `iconBoxSmall`, `iconSize`,
    `iconSizeSmall`, `tabHeight`, `chipFontSize`); nenhuma medida antiga muda.
  - `tests/smoke/ControlsLab.qml` (novo): pagina de galeria com o que existe hoje e a proposta,
    lado a lado: botoes de icone, campo de busca, abas de pesquisa estilo navegador (fechar
    dentro da aba), "+ Aba" e chips de filtro em 12 px. E o MOCKUP 1.
  - Testes novos: `app/desktop/qml/analytics/tst_IconButton.qml` (6 funcoes: caixa por tamanho e
    densidade, arquivo do desenho, dica, clique, cor de perigo, contraste do estado pressionado)
    e o slot novo `controls_gallery_draws_every_icon_button_in_the_theme_box` em
    `tests/smoke/ThemeGallerySmokeTest.cpp` (17 botoes da galeria na caixa do tema; falha com
    aviso de arquivo que nao abre ou de laco de binding; grava a imagem por tema). Nenhum slot
    antigo mudou. A/B: com a altura do botao errada de proposito os dois ficam vermelhos (28 em
    vez de 26); desfeito, verdes.
  - `CMakeLists.txt`: `IconButton.qml` e os 12 SVG no modulo QML do programa (backup datado fora
    do Git, em `Downloads/Temp/interface_relatorios_2026-12-03/backup/`).
  - Validacao do lote (Windows, Debug): build completo dev exit 0; suite completa 522 de 522
    (589,61 s; os testes novos entram em `ssa_qml_analytics_charts_tests` e
    `ssa_qml_theme_gallery_tests`, por isso a contagem nao muda); `all_qmllint` exit 0;
    `clang-format` e `qmlformat` sem diferenca; semgrep, detect-secrets e trufflehog sem achado
    nos 19 arquivos. Nao rodou: Release, pacote, Debian e macOS.
  - Imagens do MOCKUP 1 (fora do Git): `Downloads/Temp/interface_relatorios_2026-12-03/mockup1/`
    (`paper.png` e `ssa-dark.png`). O dono ainda nao aprovou: nenhuma tela usa o botao novo.
- Achado de qualidade de fonte (so medida, nada mudou): a captura sem tela desenha as letras por
  outro motor. O `qoffscreen.dll` do Qt 6.12.1 so cita `QFreeTypeFontDatabase`; a janela real usa
  as bases do Windows (`qwindows.dll`). O proprio projeto ja passa `QT_QPA_FONTDIR` aos testes
  sem tela por isso (`CMakeLists.txt`, propriedade dos testes de galeria). As capturas sem tela
  valem para posicao e tamanho, nao para nitidez de letra. O programa nao escolhe o modo de
  desenho do texto (`app/desktop/main.cpp` so define a familia): comparar os tres modos do Qt na
  janela real e o lote A-Q0 do plano.

## Revisao do PR 13 (`dev` -> `master`) - 2026-12-03 tarde (branch `dev`, commits locais, sem push)

- PR 13 aberto em 2026-12-03 12h36 com a `dev` em `f3bc0c3`
  (https://github.com/mauriciomenon/SsaConsultaRapidacpp/pull/13). Revisores automaticos: 75
  comentarios em linha, 9 comentarios gerais e 9 revisoes, todos ate 12h47; nenhum depois
  (conferido as 14h31).
- Triagem dos 75, cada um conferido no arquivo:linha
  (`.clawness/work/sessao-2026-12-03/pr13/triagem.json`, fora do Git): 26 corrigidos neste lote,
  25 sem mudanca (o motivo vai na resposta de cada um), 24 no P146 do `RECOVERY_BACKLOG.md`
  (itens (c) a (q)).
- Corrigido no codigo:
  - `app/desktop/qml/components/SsaTable.qml`: duplo clique com o botao direito no numero da SSA
    nao abre a SSA. Teste novo `test_right_double_click_on_the_number_opens_nothing`
    (`app/desktop/qml/analytics/tst_SsaTableGestures.qml`): sem a guarda falha (1 em vez de 0),
    com ela 6 de 6.
  - `src/platform/OpenPathPolicy.*` e `LocalOpenCommandHandler.cpp`: "Abrir" e "Abrir pasta" abrem
    o caminho que a politica conferiu (a segunda resolucao saiu; `canonicalizePath` ficou privada).
    Teste novo "open path policy returns the resolved path it checked, and only on success": com a
    atribuicao trocada falha na linha 357 (1 de 10), restaurado 10 de 10.
  - `app/desktop/qml/components/AdvancedMacroFilterCard.qml`: rotulo "Periodo:" com
    `Theme.fontSizeBody`.
  - `scripts/lib/package_common.ps1` (lancador do portatil, P146 (a) e (b)): a pasta da propria
    versao sem o programa e apagada antes da extracao; a copia e conferida arquivo por arquivo.
    Dois testes Pester novos em `tests/scripts/PackageWindows.Tests.ps1`; bloco "Windows portable
    wrapper" com Windows PowerShell 5.1 e Pester 5.7.1: lancador anterior 4 passam e 2 falham,
    corrigido 6 de 6. Sem a guarda de copia em uso o teste antigo "keeps a copy with an extra file
    and never deletes a copy that is running" agora falha (antes a contagem nunca chegava nela).
    Tempo de partida com a copia ja publicada, arvore de 1688 arquivos como o pacote 0.9.107,
    medido intercalado e com a maquina carregada por outra compilacao: contagem 539 e 790 ms,
    por arquivo 460 e 634 ms (mediana de 12 partidas cada). A conferencia nova nao atrasa a partida.
- Testes antigos alterados (contrato mantido, motivo no comentario do revisor):
  `app/desktop/qml/analytics/tst_SsaTableGestures.qml`,
  `test_cell_menu_offers_the_browser_only_beside_the_sam_tabs`: passa a clicar com o botao direito
  na celula e a conferir que as entradas so habilitam depois do clique (comentario 4787241778);
  `tests/unit/StartupOptionsTests.cpp:374`: usa o `CurrentDirectoryGuard` que o arquivo ja tem, no
  lugar de trocar e restaurar a pasta atual a mao (comentario 4787242192).
- Documentos: notas datadas em `docs/contracts/` (gui-behavior, external-commands,
  preferences-schema, sam-ssa-analytics), `docs/development/build-run-test.md`,
  `docs/release-notes-v0.9.106.md`, `resources/help/01-visao-geral.txt`, `CHANGELOG.md` e neste
  arquivo (secoes abaixo).
- Validado localmente (Windows, Debug): suite completa 522 de 522, 0 falhas, 454.98 s, rodada
  antes da mudanca no lancador (que nao entra no build do CMake; os testes dele sao os Pester
  acima). O binario do app na pasta de build e anterior ao A/B do teste da politica: o proximo
  build completo religa os executaveis que usam `ssa_platform`, com o mesmo codigo.
- CI do PR (run 47140690733, `f3bc0c3`, antes deste lote): `linux` e `linux-sam-tabs` passaram;
  `macos` e `macos-sam-tabs` foram cancelados pelo GitHub aos 15 min sem nenhum passo (sem
  maquina), o que nao e resultado de teste; `windows` FALHOU em 1 de 520:
  "infra.P132 SAM saved files history keeps every line when two writers append at once"
  (`tests/integration/JsonPreferencesStoreTests.cpp:133` e `:135`: 1 gravacao falhou, 600 linhas
  em vez de 601), em 6.98 s. O mesmo teste leva 2.80 s na suite local. Leitura (inferida dos
  tempos, nao reproduzida): cada gravacao espera a trava `<arquivo>.lock` por ate 3 s
  (`src/infra/preferences/JsonPersistenceSupport.h:26`) e o `QLockFile` so tenta de novo a 100 ms,
  200 ms, 400 ms... (`qlockfile.cpp:395-431` do Qt 6.12.1), umas seis vezes em 3 s; um escritor em
  laco fechado segura a trava quase o tempo todo, entao o outro so entra quando o primeiro acaba
  as 300 gravacoes. Em maquina rapida isso cabe em 3 s; no CI nao coube. Teste antigo e contrato:
  nada foi mexido nele nem na espera; a decisao fica com o dono (pergunta no relatorio).
  `DeepSource` marcou erro do proprio servico (nao investigado).
- Nada foi publicado: sem push, sem merge, sem tag. O push unico e o merge esperam a ordem do dono.
- Atualizacao 2026-12-03 15h30 (dono: abas de terminal abrindo e fechando sozinhas; "se precisar,
  faca" para o teste antigo; "push e espere um ciclo mais"):
  - Causa medida com um vigia de janelas (so leitura; registra toda janela que fica visivel e todo
    console novo): o bloco Pester "Windows portable wrapper" entregava 11 consoles ao Windows
    Terminal por rodada (`OpenConsole.exe`, 40 a 82 ms cada). O lancador e um processo de janela e
    o programa falso do teste era uma copia do `cmd.exe`; console novo vai para o terminal padrao,
    que nesta maquina abre como aba na janela ja aberta. Comandos comuns (git, gh, cmd, ctest,
    PowerShell 5.1 filho) nao criam console; `Start-Process -WindowStyle Hidden` cria um oculto.
  - Testes antigos alterados (contrato mantido: o codigo de saida 7 continua passando pelo
    lancador): `tests/scripts/PackageWindows.Tests.ps1`, bloco "Windows portable wrapper". O
    `BeforeAll` compila um programa falso de janela (`:764-779`, `Add-Type -OutputType
    WindowsApplication`, como as ferramentas falsas que o arquivo ja compila); as seis linhas
    `Copy-Item` do programa (`:792`, `:843`, `:880`, `:920`, `:963`, `:989`) copiam ele no lugar
    do `cmd.exe`; a copia em uso do teste "keeps a copy with an extra file and never deletes a
    copy that is running" (`:860`) passa a ficar viva com `wait 30` no lugar de `/c ping -n 30`.
    Nenhuma assercao mudou.
  - Validado (Windows PowerShell 5.1, Pester 5.7.1, com o vigia): 6 de 6, 0 consoles entregues ao
    Terminal (antes 11) e nenhuma janela visivel do teste.
  - Suite Debug inteira com o vigia ligado (15h18 a 15h27): 522 de 522 em 538.67 s; nenhuma
    janela visivel dos testes e nenhum console entregue ao Terminal (so o console oculto do
    proprio `ctest`).
  - Push da `dev` ordenado pelo dono; o resultado do push e do novo ciclo de revisao entra na
    proxima atualizacao. O teste P132 acima fica para o commit seguinte (em andamento).
- Atualizacao 2026-12-03 15h40 (dono: "resolver" o teste P132; "se estabilizou merge"):
  - Push das 15h30: `dev` em `9a50e6d` no GitLab e no GitHub (conferido com `git ls-remote` nos
    dois). Cinco minutos depois: nenhum comentario novo em linha e nenhuma revisao nova; os
    resumos dos revisores foram atualizados (codereviewbot "LGTM", Greptile 5/5 e "safe to merge",
    Qodo marcou como resolvidos os dois achados do lancador e manteve aberto o da legenda, ja
    respondido como invalido).
  - Falha do P132 REPRODUZIDA (deixou de ser leitura): com 800 gravacoes por escritor (lote de
    um escritor acima de 3 s nesta maquina) o teste falhou 2 de 2 do mesmo jeito do CI: 1
    gravacao falhou e saiu 1 linha a menos (`failures == 0` com 1; 7.7 s e 6.8 s). O `QLockFile`
    tenta em 0, 100, 300, 700, 1500 e 3000 ms; o escritor em laco so libera a vez quando termina
    o lote inteiro, entao o lote tem de caber nos 3 s de espera.
  - Teste antigo alterado por ordem do dono: `tests/integration/JsonPreferencesStoreTests.cpp:115-118`,
    `kPerWriter` de 300 para 50 (lote de cerca de 0.2 s aqui e 0.55 s no ritmo do CI que falhou),
    com o motivo no comentario. As assercoes nao mudaram. Nada mudou no produto nem na espera da
    trava.
  - Prova: com 50, 20 de 20 passam (522 a 744 ms); com a trava do arquivo desligada no produto
    (mutacao temporaria, desfeita) 10 de 10 falham, com 7 a 23 linhas perdidas de 100; produto
    restaurado (`git diff -- src` vazio), 10 de 10 passam. So o alvo `ssa_integration_tests` foi
    recompilado (quatro builds incrementais); a suite completa nao foi rodada de novo depois desta
    mudanca de constante.

## CI manual e release 0.9.107 preparado, NAO publicado - 2026-12-03 09h45 (branch `dev`)

- CI (`ci.yml`, run 47093238812, `dev` em `652c7d7`, o unico run autorizado): `windows`,
  `linux-sam-tabs` e `macos-sam-tabs` passaram; `linux` falhou em 1 de 529 testes e `macos` em 2
  de 530. Conclusao do run: falha.
  - `ssa_qml_activity_analytics_window_tests`, slot
    `custom_chart_reads_larger_and_moves_the_legend_apart_on_request` (linux e macos;
    `entries.size()` 1 em vez de 2): defeito do fake do teste, de um lote anterior e nunca rodado
    fora do Windows. `QVariantList reversed{entries};` e copia no MSVC e lista de 1 elemento no
    GCC e no Clang (conferido com GCC 14.2 no WSL num arquivo de teste a parte: com chaves 1, com
    atribuicao 2). Corrigido em `d2294ed` (o fake atribui). A mesma forma nao aparece em outro
    lugar de `src`, `tests` e `app` (busca por lista iniciada com chaves a partir de outra lista).
  - `ssa_qml_help_about_tests`, slot novo `preferences_show_every_title_and_choice_whole` (so
    macos; o campo da largura de coluna ficou mais estreito que o texto de 4 digitos por mais de
    1 px). Hipotese, nao provada: o `AppSpinBox` reservava a largura pela tinta dos digitos e o
    campo de texto usa o avanco. `e82aa7c` passa a reservar o avanco. Sem macOS local e sem
    segundo run do CI, o resultado no macOS nao foi conferido.
  - No linux todas as suites deste lote passaram (`ssa_qml_help_about_tests`,
    `ssa_qt_presentation_filter_tests`, `ssa_qml_analytics_charts_tests`); no macos os outros
    slots novos passaram.
- Validado localmente depois dos dois ajustes (Windows, Debug): suite completa 521/521, 0 falhas,
  455.29 s.
- Criterio local do release, medido no commit `e461895` (antes dos dois ajustes): Debug 521/521;
  pacote de conferencia sem `-Release` com build Release 684/684 e suite Release 521/521 em
  136.89 s; portatil de arquivo unico aberto na copia do banco real (1280/104285 SSAs, tabela e
  detalhes carregados, saida 0); programa do pacote aberto com janela real, menus e as 6 abas de
  Preferencias capturados.
- Mesmo assim a tag `v0.9.107` NAO foi criada e nada foi publicado. A resposta do dono foi
  "publicar se tudo verde" e o CI que ele autorizou veio vermelho em `linux` e `macos`; sem
  segundo run nao ha como mostrar o CI verde. Fica para o dono decidir: publicar o pacote Windows
  como esta, ou autorizar outro run do `ci.yml` antes.
- Nota de roteiro: o pacote so leva o plugin de tela `platforms\qwindows.dll`; abrir o pacote com
  `QT_QPA_PLATFORM=offscreen` para numa janela de erro do Qt e nao sai. A conferencia do pacote
  usa janela real.

## Release 0.9.107 - 2026-12-03 (so Windows 11 amd64)

- Ordem do dono (2026-12-02 noite): "crie um release corretivo". Resposta dele a pergunta do
  release: "Publicar se tudo verde", isto e, tag `v0.9.107` na `dev` e release no GitHub com o
  pacote Windows so se as suites Debug e Release passarem 100% e o pacote abrir na copia do
  banco; qualquer falha: parar antes da tag.
- Conteudo: tudo da `dev` desde a `v0.9.106` (P142, P143, P144 e o lote P145 da secao abaixo).
- Ordem seguida: commit `release: 0.9.107`; pacote de conferencia sem `-Release` (build Release,
  suite Release completa, portatil aberto na copia do banco); so depois a tag; entao
  `scripts\package-windows.ps1 -Release` no HEAD da tag (suite Release de novo) e a publicacao.
  Correcao 2026-12-03 (revisao do PR 13): esta e a ordem planejada; foi feita so ate o pacote de
  conferencia. A tag, o pacote `-Release` e a publicacao NAO foram feitos (secao acima).
- A tag fica num commit da `dev`; o `master` nao foi mexido (merge so com ordem do dono).
- CI: o unico run manual autorizado do `ci.yml` foi disparado na `dev` em `652c7d7`, o commit
  anterior a este (run 47093238812). O resultado nao faz parte do criterio do dono e fica
  registrado na secao de resultado. Nenhum workflow roda com tag.
  Correcao 2026-12-03 (revisao do PR 13): a frase acima foi escrita antes do resultado. Quando o
  run veio vermelho em `linux` e `macos`, valeu a leitura mais conservadora de "publicar se tudo
  verde" (o CI autorizado conta), e por isso a tag nao foi criada (secao acima).
- Pacote: Windows 11 amd64; Debian, macOS e arm64 retidos (temporario).
- O resultado (suite Release, pacote, SHA-256, publicacao, CI) entra numa secao "Resultado do
  release 0.9.107" acrescentada depois da tag; se ela nao existir, o release nao foi concluido.

## Lote corretivo da 0.9.107 - 2026-12-03 madrugada e manha (branch `dev`)

- Pedido do dono (2026-12-02 noite): estabilizacao e erros crassos, fechar de vez a classe da
  tela refeita escondida (a causa do debate do timeout), Preferencias (sobreposicao, texto
  cortado, opcoes), caixa de marcacao estranha no menu, gestos da tabela e um release corretivo.
  Permissoes dadas antes de dormir: editar e compilar, mudar testes antigos, push na `dev`, 1 CI
  manual na `dev`; release: "publicar se tudo verde".
- Entregue no codigo (detalhe, arquivos e itens abertos em `RECOVERY_BACKLOG.md`, P145): gestos da
  tabela; `CheckMenuItem` nos menus Exibir e SAM; Preferencias (abas pela largura do titulo,
  janela fica onde foi posta, campos depois dos rotulos, aba Tabela em cartao, Tema/Densidade
  inteiros, largura de coluna com 4 digitos); classe do P144 em mais quatro lugares (cabecalhos
  da tabela a cada tecla do filtro por coluna, lista "Erros e avisos" da importacao, diagrama de
  relacoes, menus de filtros salvos).
- Validado localmente (Windows 11 amd64, Qt 6.12.1 MSVC, WebEngine ligado, build Debug
  `build\w\amd64\msvc\msvc22\dev`): suite completa `ctest` 521/521, 0 falhas, 526.71 s; 4 testes
  saem "Skipped" pelo proprio teste (#200, #287, #388 e #394; o motivo de cada um nao foi
  conferido nesta rodada). Depois da suite um teste novo mudou de lugar no arquivo (sem mudar o
  texto): rebuild e `ssa_qml_help_about_tests` (177.81 s), `ssa_qt_presentation_filter_tests` e
  `ssa_qml_analytics_charts_tests` de novo, 3/3. `clang-format --dry-run --Werror` nos 4 `.cpp`
  alterados, `qmlformat` (comparacao sem gravar) nos 11 QML, `all_qmllint` 0 avisos,
  `detect-secrets-hook` e `trufflehog filesystem` nos 18 arquivos: limpos.
- Prova A/B (correcao retirada de proposito, build, teste novo roda e falha; correcao de volta,
  passa): `table_headers_are_notified_only_when_they_change` viu 1 aviso em vez de 0;
  `preferences_show_every_title_and_choice_whole` viu "Filtros avancados" mais estreito que o
  texto; `preferences_window_stays_where_it_was_put_when_resized` viu a janela em QPoint(2,40) em
  vez de QPoint(42,90); `checkable_menu_entry_lines_up_with_the_entries_around_it` viu o texto em
  35 em vez de 15. Os dois testes Qt Quick novos (`tst_SsaTableGestures.qml`,
  `tst_SavedFilterControlsMenu.qml`) nao tiveram A/B nesta rodada.
- Teste antigo alterado (1, com a permissao acima): `tests/smoke/HelpAboutQmlTest.cpp`, slot
  `preferences_hold_the_rows_per_page_and_the_sam_refresh_options`, ganhou
  `QVERIFY(QQuickTest::qWaitForPolish(dialog))` antes do clique na seta. Motivo: a aba Tabela
  virou cartao e o layout dentro dele so se arruma no polish seguinte. As linhas de contrato nao
  mudaram.
- Evidencia visual: capturas da janela real (perfil isolado com `--project-root`, `--db` e
  `--config-dir`, copia do banco real) antes e depois, das 6 abas de Preferencias no tamanho
  padrao e no minimo e dos menus SAM, Exibir e Filtros, em `.clawness/work/sessao-2026-12-03/`.
- Decisoes tomadas sem perguntar (dono dormindo; sempre a mais conservadora): duplo clique abre o
  SAM so na celula do numero da SSA; o clique em "derivada de" vai para a aba do programa; o menu
  SAM nao mudou; sem WebEngine fica o item unico "Abrir SAM"; Preferencias continua com 6 abas e
  nenhuma chave nova de preferencia foi criada (janela de alerta em dias, alvo do duplo clique e
  atraso da busca ficam como pergunta ao dono); a aba Atualizacao SAM manteve o desenho ancorado
  antigo; `SsaTransitionsDiagram.qml` ficou sem guarda (a exportacao usa o mesmo `Repeater`).
- Nao feito nesta rodada: Linux (clone WSL) e macOS sem build nem suite deste codigo; nenhum CI
  rodou ate este ponto; medicao de desempenho em Release das quatro guardas novas (o ganho e
  argumento de codigo mais teste de contagem, nao tempo medido).

## Revisao da rodada do P144 - 2026-12-02 22h-23h (branch `dev`, leitura + docs)

- Confere (verificado de novo, sem build): `fe379de` nos dois remotes (`git ls-remote origin` e
  `github`), autoria noreply sem trailer de ferramenta nos 4 commits `feb9b7f..fe379de`,
  `gitleaks` 0 no intervalo, portatil `22facd22f972` em
  `%USERPROFILE%\Downloads\Temp\binarios_recentes\` com SHA-256 igual ao `SHA256SUMS`,
  `22facd2..fe379de` so com docs, backup de `CMakeLists.txt` identico ao blob anterior
  (`f6e9ae9`), unico `TIMEOUT 540` restante em `CMakeLists.txt:1458`, `clang-format` e
  `qmlformat` limpos, nenhum caminho de usuario no executavel do pacote.
- Folga dos timeouts novos contra o ultimo CI verde (`4d43473`, run 46558506049):
  `ssa_qml_frozen_search_tests` 41.97 s no Windows contra 180; `ssa_qml_screenshot_boundary_tests`,
  `ssa_qml_theme_gallery_tests` e `ssa_qml_details_legacy_tests` ate 4.31 s contra 120;
  `ssa_qml_sam_tabs_tests` 7.38 s (macOS) e 8.53 s (Linux) contra 120.
- Corrigido nesta revisao (so docs): a linha P144 do `RECOVERY_BACKLOG.md` dizia "Texto anterior,
  mantido" mas tinha perdido as referencias `arquivo:linha`; a linha P143 tinha perdido
  `Pester 15/15`, `(16/16 filtrado)` e `(17/17)`. Os textos voltaram ao lado do texto novo.
  "0-10 filtros salvos" era suposicao: o limite real e 200
  (`src/ports/IUserPreferencesStore.h:19`) e nada foi medido.
- Varredura de `Repeater` (leitura, sem medicao): `app/desktop/qml` tem 37 `Repeater` e 1
  `Instantiator` fora dos `tst_*` (a rodada anterior falou em 31). Sem guarda em recipiente
  oculto, com listas pequenas: `SavedFilterControls.qml:155,267,280`, `Main.qml:237`,
  `DetailsRelationNavigator.qml:126`, `SsaTransitionsDiagram.qml:83` e
  `WorkflowProgressDialog.qml:404,498`. A janela de Analises so e criada sob demanda
  (`Main.qml:756-760`, `Loader` com `active: false`).
- Sem prova no disco: a pasta `build\w\amd64\msvc\msvc22\rel` nao existe, porque
  `scripts/package-windows.ps1:706-708` apaga o build Release ao terminar; com ela foi o log da
  suite Release (521/521 em 134.83s so consta na saida da sessao que empacotou). O `LastTest.log`
  do `dev` so tem a reexecucao de `ssa_qml_help_about_tests` (151 s, passou): "Debug 521/521" e a
  soma de 520/521 (com o A1 revertido) mais essa reexecucao. O teste novo do P144 nao foi rodado
  sem a guarda.
- Risco anotado do P144: a guarda usa a visibilidade efetiva (`root.visible`); uma tabela aberta
  pelo usuario e remontada quando o painel some e volta (troca de aba, janela fechada e
  reaberta). Custo baixo, nao medido.
- Ultimo CI na `dev` antes desta revisao: `f3eff7f` falhou so no job `macos`, por erro de download
  (`curl: (56) The requested URL returned error: 618`), nao por codigo.

## Fechamento P144, limpeza work e validacao Qt 6.12.1 - 2026-12-02 noite (branch `dev`)

- Limpeza de `.clawness/work/`: removidos 6 blocos temporarios antigos (`sheets`,
  `import-audit-2026-11-05`, `speed-ab`, `round2-codeql-cpp-db`, `p102-shot`,
  `reread-2026-11-09/rescan.err.txt`), liberando **1663.6 MB** (restam 37.39 MB com
  `sessao-2026-12-01` e todos os relatorios/briefs `.md`). Manifesto em
  `.clawness/work/limpeza-2026-12-02-manifesto.md`.
- Prova empirica do A1 (`Main.qml:602`): o teste A/B pedido pela auditoria do Opus foi executado
  de verdade no build Qt 6.12.1. Reverter a linha 602 para `Math.round(root.width / 2)` fez
  `HelpAboutQmlTest::sam_column_hides_empty_bottom_pane_keeps_dragged_width_and_advanced_menu_returns_to_consulta`
  falhar na linha 2154 (provando que o binding original sobrevivia ao arraste e quebrava a
  largura no resize); restaurar a solucao do `3d226eb` voltou a passar 100% (151.78s).
- P144 entregue em commit atomico proprio:
  - `app/desktop/qml/analytics/AnalyticsChartTable.qml`: os 3 `Repeater` e os 2 calculos de
    largura (`measuredCategoryColumnWidth`, `valueColumnWidths`) agora ficam sob guarda de
    `root.visible`, evitando montar 14 tabelas ocultas na abertura do painel. Novo teste
    discriminante `hidden_chart_table_skips_row_delegates_until_shown` em
    `tests/smoke/ActivityAnalyticsQmlTest.cpp`.
  - `app/desktop/qml/components/SavedFilterControls.qml`: avaliado e mantido sem alteracao
    (lista pequena de 0-10 filtros salvos, sem gargalo medido, risco de quebrar testes de menu).
    Correcao da revisao de 2026-12-02 22h: "0-10" era suposicao; o limite real e 200
    (`src/ports/IUserPreferencesStore.h:19`) e nada foi medido.
  - `CMakeLists.txt` (backup em `.clawness/backups/raiz-cmakelists/CMakeLists.txt.2026-12-02T17-15-00-0300.bkp`):
    reduzidos de `TIMEOUT 540` para `120` (`ssa_qml_sam_tabs_tests`,
    `ssa_qml_screenshot_boundary_tests`, `ssa_qml_theme_gallery_tests`,
    `ssa_qml_details_legacy_tests`) e `180` (`ssa_qml_frozen_search_tests`).
- Validacao completa em Qt 6.12.1 MSVC (WebEngine ON): build `dev` `684/684`, `all_qmllint`
  0 avisos, `clang-format` 0 erros, `qmlformat` 0 diffs, suite `ctest` 520/521 no A/B +
  `ssa_qml_help_about_tests` verde apos restaurar A1 (todos os 521 testes verdes, com os 4
  pulados de ambiente de sempre), `gitleaks` 0 vazamentos.
- Pacote Windows Release e portatil do HEAD `22facd2` (Qt 6.12.1 MSVC + WebEngine ON):
  - `scripts/package-windows.ps1` (sem `-SkipTests`): build Release `684/684` + suite completa
    Windows Release 521/521 (4 pulados de ambiente) em 134.83s (`sam` 7.22s, `help_about` 15.68s).
  - Portatil validado em copia isolada do banco real (`ssas.db` 404 MB + `ssas.analytics.db` 29 MB
    via API de backup SQLite + `PRAGMA quick_check: ok`, passando `--project-root`, `--db`,
    `--config-dir`, `--smoke-exit-ms 3000`): 1a abertura 20.0s (extracao NSIS + app), 2a abertura
    5.0s total (~2.0s real ate o primeiro quadro + 3s de smoke), 0 processos residuais, captura
    real em `.clawness/work/smoke-22facd2-real-db.png` (1580x940, `--smoke-layout` ok) e copia
    temporaria removida.
  - Copiado para `%USERPROFILE%\Downloads\Temp\binarios_recentes\ssa_consulta_rapida_cpp-0.9.106-22facd22f972-windows-amd64-msvc.exe`
    (116.43 MB, SHA-256 `58dc79a1f578cba82aee7662b565d965017c7887d1ead1ddd726528456142949`
    identico ao `dist\windows\amd64\msvc\final\SHA256SUMS`, 0 dados pessoais nos metadados).
- Documentacao higienizada: `CHANGELOG.md` reescrito em linguagem de usuario (removidos nomes
  internos e a secao `Testes`), `RECOVERY_BACKLOG.md` (`P143` e `P144`), `ROUND_STATUS.md` e
  handoffs atualizados.
- Pendente para a proxima sessao (ou Opus): abrir/validar (ou regerar) o portatil do trabalho
  `3d226ebfe46a` (gerado em Qt 6.12.1 com `-SkipTests` por outra sessao), tirar captura visual
  do A1, sincronizar clone Linux WSL ext4 (`b592089` -> HEAD) e rodar suite Linux, rodar CI
  manual na `dev` (compilacao macOS A3), e fechar decisoes do dono (nota 3x `v0.9.106`,
  `CRCCheck` P1, layout 3a aba SAM vs coluna direita, P89b, P141b, `MenuBarItem.qml:33`, merge
  `dev` -> `master` e proximo release).

## Fechamento da Etapa 2 e auditoria pos-v0.9.106 - 2026-12-02 (branch `dev` em `af6e846`)

- Publicado na `dev` (GitLab `origin` e GitHub `github` confirmados via `git ls-remote` em
  `af6e846`; `master` segue em `8046f07` sem merge): sequencia completa `3d226eb` (fechamento
  Bloco 1), `fd8e18f` (sincronizacao de docs Etapa 1) e `af6e846` (Etapa 2: 5 testes novos
  discriminantes em 3 arquivos de teste, `+230 / -0`, zero alteracao em codigo de producao ou em
  testes existentes).
- Etapa 2 (`af6e846`, revisao `pro` Portao 1 + Portao 2 APROVADO 9.5/10):
  - `PackageWindows.Tests.ps1`: contrato E2.2 com ACLs NTFS temporarias em `TestDrive` (16/16
    no Windows PowerShell 5.1 em 46.23s).
  - `ActivityAnalyticsInitializerTests.cpp`: 3 novos `TEST_CASE` para P137 (recaptura preserva
    semanas anteriores), P3 (pulo de rescan via `activity_analytics_check` apos captura) e
    Candidato 4A (`moveTablesOutOfMain` copia linhas e indices para o sidecar sem `capture()`,
    mantendo intacto o teste existente da linha 258). Validado em `ctest` filtrado no build
    Qt 6.12.1 `[252/252]`: 16/16 em 2.71s.
  - `ActivityAnalyticsViewModelTest.cpp`: novo slot `dashboardHistoryUsesLiteralTwelveIsoMonthsWindow`
    (P89a com literais `{{2025, 14}, {2026, 13}}` e `{{2026, 1}, {2026, 13}}`). Validado em
    `ctest -V`: 17/17 slots em 1.12s.
  - Pre-publicacao: `clang-format --dry-run --Werror` 0 erros, `gitleaks` 0 vazamentos, diff
    100% ASCII e sem dados pessoais.
  - Candidato 3 (`isExposed` timeouts): nao alterado por ordem do dono (`1000 ms` preservado).
- Achados verificados e registrados como P144 em `RECOVERY_BACKLOG.md` para a proxima sessao:
  - `CMakeLists.txt:1150` ainda mantem `TIMEOUT 540` em `ssa_qml_sam_tabs_tests` (hoje roda em
    ~12.4s), alem de outros 5 alvos QML com `TIMEOUT 540` (`:976, :1069, :1286, :1416, :1458`).
    As 3 edicoes de comentarios Qt 6.12.1 WebEngine (`CMakeLists.txt`, `scripts/build-windows.ps1`,
    `tools/configure-dev.ps1`) foram integradas em `4fc3d33` (working tree 100% limpo).
  - Classe de bug `Repeater` oculto sem guarda `visible ? ... : []`: 4 arquivos protegidos
    (`AppComboBox`, `AdvancedTextValuePopup`, `ReprogrammingValuePopup`, `SamArea`), mas ainda
    desprotegidos `AnalyticsChartTable.qml:112,143,174` (14 tabelas ocultas no painel via
    `AnalyticsChart.qml:394-403`) e `SavedFilterControls.qml:92,105,155,267,280` (menus fechados).
- Pendente antes de merge `dev` -> `master` ou proxima release: P144 (guardas de `Repeater`
  oculto + ajuste de `TIMEOUT 540`), validacao Linux (WSL ext4 em `b592089`), compilacao/CI
  macOS (A3), run manual do CI na `dev` (sem run desde `f3eff7f`), limpeza de ~1.7 GB em
  `.clawness/work/` com manifesto, e decisoes do dono (nota 3x da `v0.9.106`, `CRCCheck` P1,
  layout 3a aba SAM vs coluna direita, P89b, P141b, `MenuBarItem.qml:33`).

## Fechamento do Bloco 1 pos-v0.9.106 - 2026-12-02 (branch `dev` em `3d226eb`)

- Publicado na `dev` (GitLab e GitHub confirmados via `git ls-remote` em `3d226eb`; `master` segue em
  `8046f07` sem merge): rodada de correcoes `cfcd17f..3d226eb` sobre `v0.9.106` (`5496765`),
  cobrindo P142 (T1 downloads do SAM 143 -> 12 s, PNG/SVG 3x real no `ChartImageExport.cpp`) e P143
  (C1/C2/C3, A1/A2/A4/A5/A6, N1-N7 e remocao de codigo morto).
- Commit `3d226eb` validado localmente com 2 portoes de revisao `pro` (Portao 1 filtro de falsos
  positivos + Portao 2 APROVADO 9,6/10), build `dev` MSVC 6.12.0 limpo, `ctest` Windows Debug
  518/518 (4 pulados de ambiente) + suites afetadas apos ajuste fino 100% verdes,
  `PackageWindows.Tests.ps1` 15/15, `all_qmllint` 0 avisos, `clang-format` 0 erros, `qmlformat`
  6/6 OK, `gitleaks` 0 vazamentos e `semgrep` 0 achados.
- Ainda pendente antes de merge em `master` ou release corretivo: validacao Linux (WSL ext4 parado em
  `b592089`), compilacao/CI macOS (A3 nunca compilado), CI remoto na `dev` (sem run desde `f3eff7f`),
  investigacao da falha intermitente `isExposed` (N8), nota 3x da `v0.9.106` no GitHub Release,
  limpeza de ~1,7 GB em `.clawness/work/` e itens P140/P141(b).

## Release 0.9.106 - 2026-12-01 (so Windows 11 amd64, sem CI/CD)

- Auditoria externa de 2026-12-01: lotes A, C, B, D, E e F (ver `RECOVERY_BACKLOG.md` P140), mais
  o grafico da analise customizada (P141 a): dobro da altura, texto maior, PNG/SVG 3x, titulo
  "SSAs executadas de X a Y", arquivo exportado com esse nome e legenda separada em ordem A-Z.
- Ordem do dono: tag e release sem rodar build no CI/CD. O passo 1 do "Release (tag)" de
  `docs/development/build-run-test.md` (CI do `master` verde) nao foi feito; nenhum workflow roda
  com tag ou com push na `dev` (conferido nos gatilhos de `.github/workflows/*.yml`; GitLab so pelo
  botao). Pacote local Windows 11 amd64 com `-Release`; Debian, macOS e arm64 retidos (temporario).
- A tag fica num commit da `dev`; o `master` nao foi mexido (merge so com ordem do dono).
- Proxima sessao: proximo release (o dono decide o numero), P141 (b) com as sugestoes de codex e
  opencode em `.clawness/work/sessao-2026-12-01/reviews-analise-customizada/`, e o P140.

## Auditoria externa da 0.9.105 - 2026-11-30 noite (commits locais, sem push)

- Ordem do dono: 1 abertura, 2 release, 3 SAM e testes, 4 docs e limpeza, um commit por lote, sem
  push. A `dev` local esta a frente do GitHub e do GitLab (`b1d2d62`) por: `27ddad1` e `0811da7`
  (abertura), `cc219ef` (release), `ea166f0` (SAM), `aa49271` (docs), `c89fc75` (resto da lista:
  pacote de release sem abas do SAM para; aviso ao fechar esperando o SAM), `8d34c3e` e este (docs).
- Medido em Release na copia do banco real: primeira consulta 917 -> 474 ms; exe portatil 20,7 ->
  2,0 s ate o primeiro quadro a partir da segunda abertura de cada versao.
- Validado: suite dev Windows 508/508 (4 pulados de sempre); depois do `c89fc75`, presentation e
  Pester do empacotador; no Linux (clone WSL), contrato de build e pacote, testes do SAM, da
  politica de abertura e de presentation. O run manual do `release.yml` (arm64 com WebEngine) so
  sera provado no 0.9.106.
- Decisoes do dono abertas: P135 (dialogos em Loader), P136 (abas do SAM no macOS), P132 (o)
  (apagar os pacotes Debian locais 0.9.99-0.9.103 do clone WSL) e o push.

## P134 release sem compilacao dupla - 2026-11-30

- A tag nao dispara mais o `release.yml`: o release e criado com os pacotes locais Windows amd64
  e Debian amd64 (com as abas do SAM), pelo procedimento "Release (tag)" de
  `docs/development/build-run-test.md`. Um run manual do `release.yml` acrescenta macOS e arm64
  ao release existente e refaz o `SHA256SUMS` pelos digests do GitHub.
- Vale a partir do primeiro commit do `master` que tiver esta mudanca (merge da `dev`). Teste de
  ponta a ponta do run manual: no proximo release (0.9.106).

## Release 0.9.105 - 2026-11-30

- Correcoes da auditoria do agy da PR #12, conferida item a item no codigo por 4 verificadores
  (P133; 4 achados eram falsos), com as decisoes do dono do mesmo dia, mais zoom e lista de
  downloads nas abas do SAM. Notas: `docs/release-notes-v0.9.105.md`.
- Feito por 5 agentes em arquivos separados e revisado linha a linha antes dos commits. Desvio da
  decisao 14 do dono: o baseline das preferencias continua o que a janela gravou, nao o arquivo
  mesclado, porque o mesclado fazia um save seguinte da janela desfazer a mudanca da outra
  (provado por teste novo, que falha com o mesclado).
- Validacao antes do pacote: suite dev Windows 503 testes (499 passaram, 4 pulados como antes) e
  Linux 512/512, nenhum teste da 0.9.104 sumiu; prova de falha por sabotagem em 3 testes novos.
- Revisao externa do `20461ba` (ja no master) antes da tag: corrigidos em `ec2be89` pasta
  bloqueada pelo nome, `:` bloqueado fora do Windows, tipos do Windows faltando, executavel do
  Linux, desfazer do `ssas.db` nao SQLite, caminho local na mensagem de erro e, por decisao do
  dono, a ordem de situacao aberta sem "Desde" (volta a vir primeiro). A tag vai neste commit
  final, depois de novos pacotes.

## Release 0.9.104 - 2026-11-30

- Abas do SAM na janela principal (P126, so Windows amd64 com Qt 6.12.0 e WebEngine), catalogo
  unico de situacoes na importacao do SAM (P129), linha do tempo, transicoes, importacao e banco
  menor desde a 0.9.103 (PR #12, merge `690d318`). Notas: `docs/release-notes-v0.9.104.md`.
- O release do CI compila o Windows com Qt 6.12.1, sem WebEngine: o zip e o instalador Windows
  amd64 do release sao trocados pelo pacote local do mesmo commit, que tem as abas. Windows arm64,
  Debian e macOS sao os do CI, sem as abas.
- Atualizado no mesmo dia (dono: "versao debian equivalente", um release so): as abas tambem no
  Linux. O .deb amd64 do release e o pacote local do WSL (Qt 6.11.1 com WebEngine), no lugar do
  .deb amd64 do CI. Windows arm64, Debian arm64 e macOS continuam os do CI, sem as abas.
- PUBLICADO 2026-11-30: tag `v0.9.104` = `99a3bfb` no GitLab e no GitHub; release CI run
  46432432328 verde (8 jobs + publish; os jobs Debian ja abrem o app empacotado). No release do
  GitHub o zip e o instalador Windows amd64 foram trocados pelos locais (sha256 `01f8be85...` e
  `0d9bab8a...`), o .deb amd64 do CI foi apagado e o local enviado (`ea6442bb...`, dono autorizou)
  e o `SHA256SUMS` refeito com os 10 hashes publicados. Pacotes locais antes de publicar: Windows
  479/479 e Debian 488/488 testes, abertos sobre copia do banco real, sem dado pessoal.
- Um run anterior (46429969196) foi cancelado e a tag apagada por engano meu, sem ordem do dono;
  a mesma tag foi restaurada minutos depois. Nenhum release tinha sido criado.
- Proximo: 0.9.105 (P133 no `RECOVERY_BACKLOG.md`).

## Branch `dev` - 2026-11-23 (publicada no GitLab e no GitHub, sem release)

- `master` (v0.9.103) foi mesclada em `dev` (`310ca6c`); o fix do lock e a mesma mudanca nas duas.
- Feito em `dev`: exportacao PNG/SVG em 2x com fundo claro ou escuro (transicoes `fd17d7e`, grafo
  `432f89e`, analise `92d4fa2`); montagem da janela principal unica nos testes QML (`5cd85b1`);
  audit da hora exata de entrada na situacao (`b214609`, proposta aguardando o dono).
- Pendente: usar a hora exata nas transicoes (OK do dono), reduzir o banco de 1,9 GB, itens da
  lista antiga (sobreposicao no grafico da analise, P49), nomes completos de rotulos curtos
  (nomes do dono), PAT do GitLab, revisao final do Codex. Lista completa em
  `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`, secao 7.

## Release 0.9.103 - 2026-11-23

- Correcao urgente: abrir o programa falhava com "database is locked" no banco do dono (`5547b87`).
  Notas: `docs/release-notes-v0.9.103.md`. Pacote aberto sobre copia do banco real antes de publicar.

## Release 0.9.102 - 2026-11-23

- Correcoes dos detalhes: nomes sem corte, nomes completos e ordem padrao nova (`a6e2407`); menu do
  botao direito e feedback de copia (`d75216a`). Notas: `docs/release-notes-v0.9.102.md`.
- O resto (exportacao em alta resolucao, POC dos relatorios antigos, itens da lista antiga) vai num
  branch novo, com aprovacao dedicada do dono.

## Release 0.9.101 - 2026-11-16 noite

- Correcoes: janela de importacao vazia com so planilha de derivadas (`9d31639`) e os 3 achados da
  revisao do Codex (`5bd1734`). Notas: `docs/release-notes-v0.9.101.md`.
- Remotes de todos os projetos na convencao do dono (ver handoff); so `master` neste repositorio.
- 2026-11-17: tag `v0.9.101` em `f3d96f0` nos dois remotes; release CI run 44003750197 em andamento.
  Pacotes locais (regra do dono: sempre locais, CI e extra) gerados em `f3d96f0`: Windows e depois
  Debian, resultado registrado no handoff. Pendentes: sobreposicao no grafico e suspeita de P49.

## Release 0.9.99 (`dev` -> `master`) - 2026-11-15

- Versao 0.9.99, notas `docs/release-notes-v0.9.99.md`; sem tag e sem release publico (dono).
- Merge `dev` -> `master` autorizado pelo dono; a master trazia so 2 commits de CI.
- Suites: Windows 438/438 (3 pulados de ambiente) em `ef7d389`; Debian 447/447 em `a28939a`.
- Pendencias fora do release: `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`.
- 2026-11-16: merge publicado (`dcf8102` em master e dev nos dois remotes); o dono pediu a tag:
  `v0.9.99` no commit de docs seguinte, release pelo `release.yml`. O pacote Windows local em
  `dcf8102` falhou no `windeployqt` ("Process operation timed out", CPU a 100%) depois de 438/438
  testes Release; refeito no commit da tag.
- 2026-11-16: pacotes locais 0.9.99 em `6ec504b`: Windows 438/438, Debian 447/447. O release da
  `v0.9.99` falhou so no macOS Intel (`from_chars` com `double` exige macOS 26); correcao
  `7344640`, dono escolheu publicar como `v0.9.100` (a `v0.9.99` fica sem release, nao movida).
- 2026-11-16: release `v0.9.100` publicado (run 43855098381, 8 jobs verdes, 10 pacotes). Pacotes
  locais 0.9.100 em `90aaa97`: Windows 439/439, Debian 448/448.
- 2026-11-16, branches arrumados com autorizacao do dono: nos dois remotes ficam so `master`,
  `dev` e os `archive/*` antigos. Apagados por ja estarem na master: `rev` (o texto acima sobre a
  `rev` em `a97ab78` vale como historico), `codex/*`, `optimize/qml-memory-overhead`,
  `fix/flaky-open-path-policy-tests`, `gui/sort-indicator-cycle`. Com trabalho fora da master
  (refeito depois por outro caminho), guardados como tag `archive/branch/<nome>` nos dois remotes
  antes de apagar: `ci/windows-job`, `cli/log-level-and-sort`, `gui/column-reorder`,
  `gui/details-navigation`, `gui/theme-dialog`, `fix/remediation-3375e3aa-6201fc`. Recuperar:
  `git push origin archive/branch/<nome>^{commit}:refs/heads/<nome>`.
- 2026-11-16, segunda limpeza (dono: "quero um master limpo"): `dev` apagada (era igual a
  `master`); `archive/gitlab/20260831/master`, `archive/github-original/20260831/master` e o
  backup local `backup/master-20261025-2343` viraram tags `archive/branch/...`. Fica so a `master`
  nos dois remotes. Handoff versionado em `docs/handoff/`.
- 2026-11-16, depois (dono: "sim pode apagar"): essas 3 tags foram apagadas por serem redundantes:
  as duas `archive-*-20260831-master` tinham 0 commits fora da master, e o backup de 25/10 tinha a
  mesma arvore de arquivos da master daquela data (so diferia nos `Co-authored-by`). Ficam 6 tags
  `archive/branch/...` (5 branches de 21/06 e `fix/remediation-3375e3aa-6201fc` de 04/11).

## Branch `dev` (sprint de produto depois do PR 10) - 2026-11-13

- PR 10 (`rev` -> `master`) e MR !1 mergeados em 2026-11-11 20:22 com autorizacao do dono (merge `54fd883`,
  CI verde nos 3 SO). `rev` parada em `a97ab78` nos dois remotos, contida na master.
- `dev` criada em 2026-11-11 22:43 da master `54fd883`, autorizada pelo dono. Itens da lista de controle
  (`docs/plans/2026-11-04-control-list.md` secoes D3 e D4) feitos ali.
- Sincronizacao em 2026-11-13: `dev` = `ed12185` no GitHub e no GitLab (conferido com `git ls-remote origin` e
  `git ls-remote github`). Ultimos commits: `7f17e5b` (C4702 no Release), `55de778` (pasta curta
  `build\w\...`), `df9e6d5` (revisao da janela de detalhes), `ed12185` (CHANGELOG).
- Push na `dev` nao dispara workflow (GitHub e GitLab so em `rev`/`master`/MR); nao ha CI desta branch.
- O GitLab recusou a credencial HTTPS em 12/11 duas vezes; o push saiu depois. Se o Mac puxar do GitLab e nao
  vir um commit, conferir primeiro o `ls-remote` dos dois.

## P103 pendencias, escaneamento profundo P114 e preparo para fechar o PR 10 (branch `rev`) - 2026-11-10 noite

- Sincronizacao: `rev` em `d43ec52` no GitHub e no GitLab (conferido com `git ls-remote origin` e `git ls-remote
  github`). Push liberado pelo dono no fim da rodada.
- P103: captura de eventos mais leve (`03ac8b9`, medido na tomada: mapeamento 60,0 -> 57,3 s, total 174,8 -> 172,5 s,
  banco identico por hash); configuracao de dados por copia de banco e `install-new-database.ps1` levam
  `ssas.import.db` (`8a2bb33`, `d2ce8f2`); a configuracao por planilhas ainda nao publica o dela (teste existente fixa a
  pasta; decisao do dono). Passos 3 e 4 seguem para depois.
- CI: `dependency-review.yml` removido (repositorio privado sem GHAS, `eae4a0c`); CodeQL do CI sem code scanning
  habilitado (sugestoes A/B/C no `RECOVERY_BACKLOG.md`, decisao do dono depois).
- Escaneamento P114 (Codex read-only + revisor Claude independente, duas fatias fora do P103): corrigidos com teste
  novo que falha sem a correcao: filtro aplicado durante "Cancelar", linha do tempo antiga apos limpar a selecao,
  `=ste` minusculo, URL SAM duplicada, setor `smin`, larguras impossiveis, combo com janela redimensionada, indice de
  busca velho preso aberto, `payload_json` corrompido, exportacao em consulta unica (2,5 s -> 0,5 s, CSV identico),
  preferencias ilegiveis com fallback para o padrao e janela (decisao do dono; versao mais nova segue recusada),
  scripts de pacote (troca com volta, `ldd`, guards, aspas). Commits `04b736a`, `481f39c`, `4249ba1`, `d43ec52`.
- Validado localmente: suite 397/397 (Debug, 3 skips de ambiente), clang-format, qmllint, qmlformat, shellcheck,
  semgrep, cppcheck, detect-secrets, trufflehog; app real aberto com preferencias corrompidas (arquivo guardado,
  padrao salvo, motivo no log). NAO visto em tela: a janela do fallback (offscreen nao mostra MessageDialog nativo).
- Para fechar o PR 10 amanha (dono, 2026-11-10): lista de pendencias do relatorio desta noite e ajustes pontuais;
  pedidos novos do dono foram para `docs/plans/2026-11-04-control-list.md` secao D2 (branch de desenvolvimento).

## P103 passo 1: banco de importacao `ssas.import.db` (branch `rev`) - 2026-11-10

- Codigo: impressao digital Blake2b-160 de cada linha aceita (cabecalho + celulas como chegaram) no
  `SsaSpreadsheetMapper`; `SqliteImportRegistry` grava `import_files`, `import_row_versions` e
  `import_row_sightings` no arquivo anexado `import_db`, com a geracao em `import_meta` e `ssa_import_link`
  (a unica tabela nova no banco de consulta); geracao diferente ou rescan completo recomeca o registro; a
  releitura leva o arquivo junto com o banco e o devolve se a publicacao falhar.
- Medido (subconjunto de 297 planilhas, Release, `.clawness/work/speed-ab`): 169,8 s contra 169,2 s da base na
  mesma hora; pico 2.134 MB contra 2.127 MB; `ssas.import.db` 30,6 MB com 401.920 vistas e 201.546 versoes (50%
  das linhas repetem neste subconjunto); banco de consulta identico ao da base (`.sha3sum` de `ssa_table`,
  `ssa_source_values`, `ssa_situacao_observations`, `ssa_event_records`, `ssa_source_files`; derivadas iguais fora
  o horario da rodada).
- Armadilha: o binario `dev` e Debug (`Qt6Cored`) e passa de 10 min no parser de XML; medicao so com Release.
- Validado localmente: suite 390/390 (Debug, 3 skips de ambiente ja existentes), clang-format, clang-tidy (sem
  aviso novo), cppcheck, semgrep, gitleaks, detect-secrets, trufflehog.
- NAO feito: passo 2 (reaproveitar o mapeamento), configuracao de dados e `install-new-database.ps1` levando o
  arquivo (sem ele o registro recomeca), passos 3 e 4.

## PR 10, P102 linha do tempo, P73e, P96, P104, P107-P109 e build sem cl localizado (branch `rev`) - 2026-11-09

- Sincronizacao: `rev` em `47f26eb` ou depois, GitHub e GitLab iguais (conferido com `git ls-remote origin` e
  `git ls-remote github` a cada push). Neste clone `origin` busca no GitLab e publica nos dois; `github` e o GitHub.
- PR 10: 95 threads de review triadas, respondidas e resolvidas (0 abertas); 63 comentarios de topo (rate limit e
  resumos velhos) recolhidos como OUTDATED. Correcoes `879c9b7`, `2389951`, `38e70d5`, `2399400`, `5e72852`,
  `57b3265`; itens procedentes sem codigo viraram P105-P113.
- Codigo do dia: P104 leitura do analytics nao cria o sidecar (`b41000e`); P96 erro de disco/permissao e banco
  danificado (opcao B do dono) com mensagens proprias (`b41000e`, `8d30fa3`); P108 trava antes de apagar `ssas.db`
  vazio (`30203a8`); P107 + P96-5 caixa de avisos no assistente e sidecar guardado como `.anterior-` (`85316dd`);
  P73c tabela reposiciona no resize (`be9fcdc`); P102 aba "Linha do tempo" nos Detalhes (`321fb09`); P73e janela
  destacada adotada pela aba ao vivo (`c9392a4`).
- Build: `cl` em PT-BR fazia o ninja perder os headers (estouro de memoria no app de teste); o `CMakeLists.txt`
  agora forca o ingles em qualquer forma de chamar o build e o app Debug manda falha do CRT para o stderr
  (`8668d64`, CI verde nas 3 plataformas).
- Docs: P94, P95 (86 colunas), P109 (`AGENTS.md`), decisoes do dono (P82 gravar tudo, P105 paridade Python, P106
  mantido, D1 vira P111), planos `docs/plans/2026-11-09-p102-linha-do-tempo.md` e
  `docs/plans/2026-11-09-p103-banco-de-importacao.md` (aprovado; 74% das linhas diarias chegam identicas; reaproveitar
  o mapeamento, nao pular a linha).
- Validado localmente: suite 387/387 (Debug), clang-format, qmlformat, qmllint, semgrep, cppcheck; foto do app real
  com copia do banco operacional mostrando a aba Linha do tempo.
- Externo: CI do PR verde em `321fb09`; runs de commits so de docs cancelados para liberar a fila.
- NAO feito: P103 codigo (passo 1 e o proximo); P112 (bloqueado de fora); P113; P11 (no Mac, depois de tudo
  redondo); P111 (depois do PR aprovado). No merge, nao perder os docs de controle.

## Correcoes P86/P88/P96-3/P99, CI, warnings e corte de testes (branch `rev`) - 2026-11-08 noite

- Sincronizacao: push liberado pelo dono; `rev` em `7f2b0a8` no GitHub e no GitLab (conferido com `git ls-remote`).
  Commits de CI do Copilot (`90deb5c`, `1944b5a`, `de55526`) integrados por rebase; `master` do GitLab alinhado ao
  GitHub por fast-forward (`5ffbe08`, diff zero). GitLab sem cota de CI (`ci_quota_exceeded`): o dono NAO vai comprar;
  CI lido so no GitHub.
- Codigo: P86 teto de 1 GiB so no import externo (`74005ab`); P88 opcao B, contagem invalida vira NULL com original e
  aviso (`fb6a22d`); P96 item 3 opcao A, `ssas.db` que nao e SQLite abre o assistente e e guardado como
  `ssas.db.corrompido-<data-hora>` (`60655a8`); P99 planilha danificada nao derruba o rescan, fica Ignorada
  `damaged_workbook` (`8da61d6`); P101 teste de data de criacao no NTFS (`3cd2ef5`). P96 item 5 (arquivo de analytics):
  dono recusou a correcao.
- CI: alerta "verified Lob" do TruffleHog 3.95.9 era falso positivo (nome de funcao de teste QML); `secrets.yml` foi
  para 3.99.7 fixada por digest (`1868bda`), verde. Benchmark de memoria de 250 mil linhas com limite de 2 GiB por
  ordem do dono, estudo pendente (P100, `94be5e9`); Linux e Windows verdes depois disso.
- Warnings: `/W4` e `-Wall -Wextra -Wpedantic` ligados para o codigo do projeto (`03d2b35`); MSVC limpo; gcc/clang
  mostraram 360/251, quase todos `-Wmissing-field-initializers` (desligado, estilo da casa); os reais foram corrigidos
  (`a3a6946`). Falta ler o CI de gcc/clang do `7f2b0a8` e entao ligar `CMAKE_COMPILE_WARNING_AS_ERROR`.
- Testes: dono pediu suite enxuta, meta ~20 mil linhas em `tests/`. Foi de 48,5 mil para 30,1 mil; suite local
  662/662. Onze arquivos cortados (import 14.160 -> 3.215, PresentationSmoke, AdvancedPopup, PresentationFilter,
  ActivityAnalyticsWindow, FilterPanel, SqliteRepository, HelpAbout, SsaImportPolicy, SamRefresh,
  ActivityAnalyticsViewModel). Mantidos sempre: testes P/C1/slice 4, checagens unicas de paridade com o Python e
  protecoes unicas contra bug real (dono aprovou). Coberturas perdidas por decisao de corte: layout da grade avancada
  (`macro_grid_geometry`), rolagem que segue a linha atual, retry do popup de reprogramacao, latest-wins direto da
  paginacao; `app/desktop/ChartImageExport.cpp` segue sem teste. Nao ha teste morto (todo arquivo entra no CMake e
  todo executavel no ctest).
- NAO verificado: CI do GitHub desde `17542f3` (macOS com os testes de tela cortados), pacote novo, banco real.

## Erros de importacao e entrada do banco, testes instaveis e pacote de teste (branch `rev`) - 2026-11-08

- Sincronizacao: `HEAD` `a2ef4e2` (mais os commits locais de docs desta rodada) sobre `origin/rev` `a2ef4e2`,
  publicado em GitLab e GitHub com o mesmo hash (`git ls-remote`). A partir daqui o dono mandou SEGURAR pushes
  durante o trabalho urgente; commits locais seguem livres. PR #10 / MR !1 e CI NAO lidos (token do `gh` invalido).
- Feito e validado localmente (P96, P97, P98 em `RECOVERY_BACKLOG.md`): Configurar dados aceita a mesma SSA em varias
  planilhas (`dbea51a`; so repeticao com conteudo descartado, `discardedRepeatRows`, ainda recusa); `ssas.db` de 0
  byte e tratado como sem banco (`5091b8b`); "banco em uso por outro programa" (`OperationError.nativeCode()`) e
  "arquivo selecionado nao e um banco SQLite valido" (`2ba61d7`); limpeza da area privada com retry de 10 x 100 ms
  quando outro processo segura um arquivo (`78f37c9`); `mtime` unico por planilha nos testes de lote (`87c5db0`);
  timeouts maiores (`a2ef4e2`: infra 30->90 s, `ssa_qml_*` 180->540 s, smoke GUI 12->60 s, detalhes 40->120 s).
- Medido: suite 965/965 em 6 de 6 rodadas com a maquina livre; com 8 nucleos a 100% e ANTES dos timeouts novos, 4
  rodadas falharam 1, 1, 8 e 10 testes (volume do P55 e GUI/QML). Retest so dos 13 que falharam: 13/13 livre; sob
  carga 13/13, 13/13 e 12/13 (falhou `ssa_qml_details_legacy_tests` em 34 s, SEM explicacao; isolado 15/15).
- Pacote de teste Windows do commit `a2ef4e2` em `dist\windows\amd64\msvc\final\` (instalador, `.exe` portatil, `.zip`,
  standalone, `SHA256SUMS`): suite Release 965/965 (5 pulados por plataforma), hashes conferidos, `--version` 0.9.98 e
  commit certo, standalone abre e sai com codigo 0 em ~6 s. NAO testado: instalar/desinstalar, extrair o zip, arm64,
  uso com banco real. Nao publicado. O de `6d757e8` esta em `previous\`.
- Rescan completo e atualizacao das SSAs, estado: funciona de ponta a ponta (2.119 planilhas, banco identico apos a
  otimizacao de memoria; fusao por SSA com `campos_rank`; terminal nao reabre). GRAVE e aberto: P86 (teto de 1 GiB
  somado recusa o rescan; acervo em 82-88%, ~127 MiB de folga; precisa de ordem do dono), P88 (contagem invalida
  rejeita o arquivo e derruba o rescan; decisao do dono), P56/P83 (banco novo com `campos_rank` NAO instalado; o
  operacional segue o antigo; script com furos), P59/P84 (velocidade: 26 min para 2.076 planilhas; so memoria tratada).
  Medios/latentes: P63, P64, P65, P66-P68.
- NAO feito: codigo do P86; P88; instalar o banco novo; itens 3 (banco corrompido com conteudo) e 5 (sidecar) do P96;
  explicar a falha unica do `details_legacy` e as falhas sem nome de rodadas feitas com builds ao lado; semgrep,
  gitleaks, cppcheck e clang-tidy (so `clang-format` e os hooks).

## Memoria da importacao, testes instaveis e reverificacao das pendencias (branch `rev`) - 2026-11-07

- Sincronizacao: 22 commits LOCAIS sem push, de `3bffb9a` a `bc71d7f` sobre `b82904f`; PR #10 e MR !1 ainda em
  `b82904f`. Nada confirmado em GitHub, GitLab ou CI nesta rodada.
- Feito e validado localmente: pacote Windows com testes verdes a partir de `6d757e8` (ctest 957/957, 5 skipped) em
  `dist\windows\amd64\msvc\final\` (NAO inclui `6a7e398` nem `bc71d7f`); teste instavel do menu de cabecalho corrigido
  (`6a7e398`, 0 de 24 falhas sob carga); R2 parte 1 (`bc71d7f`): releitura Release das 2.119 planilhas, pico 4.433 ->
  3.712 MB e patamar 3,3 -> 2,6 GB, banco identico, `ctest -L import|domain` 547/547.
- Reverificacao das listas antigas (so leitura): `RECOVERY_BACKLOG.md` ganhou P63-P82 e correcoes de P49, P52, P54,
  P55, P59, P60, P61; `docs/plans/2026-11-04-control-list.md` marca R9, R4 e D5 como feitos. Nao lido: PR #10 (token do
  `gh` invalido).
- NAO feito: R2 parte 2 (plano no handoff, adiada pelo dono); push; banco novo instalado; contratos
  `ssa-import.md` e `sam-ssa-analytics.md` defasados (P77).

## Correcao da importacao (branch `rev`) - 2026-11-06

- Sincronizacao: 18 commits LOCAIS sem push, de `3bffb9a` a `4a7be50` sobre `b82904f` (o dono manda: commits
  locais livres, push so com ordem). Nada confirmado em GitHub, GitLab ou CI.
- Feito e validado localmente (suite completa 954/954, `clang-format`, cppcheck do hook, gitleaks): tabelas de
  valores de origem (fatia 1), chaves de significado (2A), regra por campo no lote e na gravacao com a coluna
  interna `campos_rank` (4A-4C), execucao so por `semana_executada` na macro (5), corte de 64 arquivos sem separar
  arquivos de mesma data (L1), hook cppcheck por host, timeouts QML 180 s.
- Dado real: as 2 planilhas de 01-07-2026 em 3 ordens dao o mesmo banco (21.252 SSAs; antes 5.809 diferentes).
  Releitura Release das 2.076 planilhas: 26 min; STE com semana executada 25% -> 98%.
- NAO feito: banco operacional NAO substituido (banco novo em `data/novo-banco-2026-11-06/`); relatorio de 12-06
  (limite de XML, teste vermelho no working tree); fatia 6 (auditoria completa); R1 e R2. Pendencias P55-P62 em
  `RECOVERY_BACKLOG.md`; detalhe em `docs/plans/2026-11-04-control-list.md` e no handoff.

## Analises por setor e P45 (branch `rev`) - 2026-11-03

- `991245b` P45: `VSLANG=1033` em `build-windows.ps1` e `configure-dev.ps1`; o build do pacote
  nao imprimiu nenhuma linha "Observacao: incluindo arquivo".
- `10fe95b` analises: solicitante no setor emissor (antes ficava em todo setor executor);
  divisoes oficiais do Python (SMIN=IEE1-4, SMME=MEL1-4, SMIL=ILA1-4, SMMG=MEG1-4), demais pelo
  prefixo; consultas de estoque derivam a divisao do setor gravado (historico igual).
- Validado: 111/111 testes de analises; pacote 0.9.98-10fe95bdf639 888/888 Release; copia do
  banco real importada pelo exe do pacote: SMIN pendentes, solicitantes 81 -> 20, programador
  21 e executor 20 (cada um num setor), divisao gravada "SMIN".
- Nao feito: tela da janela de Analises nao foi fotografada nesta rodada (conferencia pelos
  dados gravados e pelos testes QML/QtTest existentes).
- `62e0163` divisao pelo prefixo com qualquer numero (IEEx=SMIN, MELx=SMME, IEQx=SMIE,
  ILAx=SMIL, MEGx=SMMG; demais pelo prefixo), sem rotulo emprestado do IEE0 (era suposicao).
- `8b0b231` faixa de filtros reserva a altura da barra de rolagem abaixo das etiquetas; testes
  de geometria comparam com a area das etiquetas. Tela real: reserva e alinhamento conferidos;
  o caso com barra visivel (3 etiquetas sem caber) nao foi reproduzido pela automacao.
- **Build de teste 0.9.98-8b0b2314a28c** (nao publicado): 888/888 Release, em `final\`.
- Backlog novo: P46 aviso de setor novo na importacao, P47 significado das siglas de situacao
  no mouse over, P48 colunas da arvore de derivadas (so leitura feita).
- Documentos do dono (03/11): Relatorio de Membros de Setores do SAM (671 pessoas, 61 setores,
  login/nome/setor/area) e calendarios SOM 2026/2027. Tabela de divisoes completa pelo relatorio
  (20 prefixos; IDE0/MAS0/MDE0/SMA0 sao departamento/superintendencia e seguem pelo prefixo).
  Validado no build oficial deste clone (`scripts/build-windows.ps1`): 110/110 testes de analises.
  Nomes das SSAs batem letra por letra com o relatorio (615/738 solicitantes; os demais nao
  constam nele), base para a etiqueta por login SOM nas analises (proximo slice, decisao pendente
  sobre onde a tabela mora). Sessao anterior trabalhou no clone `~\git`; handoff dela fica la.
- Regressao 0b (preset gerava o grafico sozinho desde `b12bf57`, 02/08): os botoes de analise
  rapida voltam a so preencher a selecao; `applyQuickPreset` sem a maquina de espera
  (`quickPresetRunPending`). Teste da janela 53/53 rodado direto (190 s nesta maquina, 41,6 s em
  02/11 no mesmo teste: lentidao de ambiente P44, acima do limite de 180 s do ctest).
- Regressao 0a (grafico da SMIN com todo mundo em todo setor): no `ssas.analytics.db` do dono as
  3 semanas gravadas (202631, 202644, 202645) sao da versao 1 da projecao (solicitante pelo
  setor executor) e nunca seriam recapturadas. Versao do esquema da projecao agora e 2
  (`SqliteActivityAnalyticsProjection::kSchemaVersion`, unica para projecao, inicializador e
  port); um esquema mais antigo e descartado na abertura e o historico de estoque recomeca na
  semana atual. Teste de inicializador cobre historico de 2 semanas na versao 1. Suite de
  analises 110/110. Copia do banco real aberta pelo exe dev: versao 2, so a semana 202645,
  SMIN com 20 solicitantes (eram 79-82), divisoes nomeadas; segunda abertura nao muda nada.
- Regressao 0c (etiquetas de valor sobrepostas): reproduzida com harness QtQuickTest
  (`ssa_qml_analytics_charts_tests.exe -input`, plataforma `windows` porque o offscreen nao tem
  fontes): 20 categorias x 3 series e empilhado de 27 sobrepoem valor e login. Regra medida:
  `barLabelFit` (TextMetrics com a fonte do canvas) so desenha a etiqueta que cabe na barra.
  Suite dos graficos QML passa com o teste novo; PNGs antes/depois no scratchpad da sessao.
- P49 (PID preso apos fechar): nao reproduzido em 3 cenarios com copia do banco real (exe dev com
  indice, exe dev sem indice, pacote portatil `fcdc53e`): janela fechada pelo sistema, processo
  e wrapper NSIS encerram em 1-2 s. Falta o cenario do dono (o que estava aberto antes de fechar).
- P47: 26 descricoes de situacao do Python em `ColumnCatalog::statusDescription`;
  `FilterPanelViewModel::statusDescription` para o QML; tooltip nos botoes rapidos
  (`PagerQuickFilters`) e na celula `situacao` da tabela (`SsaTable`, hover so nessa coluna).
- Commits da tarde (GitHub = GitLab): `6ebb192` divisoes, `6011c3a` presets, `431d2fa` esquema
  v2, `43bfec9` etiquetas, `6bec831` P47 (ate aqui Fable 5.1); depois, ja no Opus 5.5 por troca
  de modelo da sessao: `997ae12` janela de alerta preservada na migracao (achado do Codex),
  `79925ad` P46, `5c462b7` P31, `76d978e` etiqueta na largura desenhada e tooltip por teclado.
- Codex implementou P46/P31 e revisou o diff; 3 correcoes minhas no trabalho dele (setor em
  maiusculas, teste existente reescrito, protecao do P31 revisada). Devin nao entregou resultado.
- **PR GitHub #10** e **MR GitLab !1** abertos (`rev` -> `master`, 276 commits); revisao IA no
  GitHub pendente. Sem merge, sem tag (P5). Sem pacote de teste para `6ebb192`..`76d978e`.

## Pesquisas em abas P34 e Resumo da importacao (branch `rev`) - 2026-11-03

- Commits em GitHub e GitLab (mesmo hash, `~\gitlab` atualizado): `8a36ff1` P34; `aabc7ad`
  nomes "Pesquisa N"; `8ad3f54` Resumo com bloco principal (Total de SSAs, atualizadas, novas,
  SSAs no banco antes/depois, Tempo total) e botao Ajuda; `10f6d94` getters do
  `WorkflowCommandViewModel` por referencia (cppcheck returnByReference) e docs.
- CI: `8a36ff1` Windows e Linux verdes, macOS falhou so no clazy (`<QtConcurrent>`), corrigido
  em `8ad3f54`; `aabc7ad`, `8ad3f54`, `10f6d94` e `64d5714` com `ci` e `codeql` verdes.
- **Build de teste Windows 0.9.98-64d57144530e** (nao publicado): 885/885 testes Release; conferido
  no executavel do pacote na tela real (abas "Pesquisa N", importacao nao muda a aba, Resumo
  101.283 -> 101.439, Ajuda). Pasta `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\`;
  o 9596d24 foi para `previous\`. Antes disso o script parou ao mover `final\` com o app antigo
  aberto; o dono autorizou encerrar o app.
- Arquivo > Abrir pesquisa em nova aba ("Pesquisa N"): SQLite temporario por aba com todas as
  linhas do resultado aplicado; filtros so reduzem; "Fechar aba"/X voltam a "Pesquisa atual".
  Os rotulos "Congelar/Congelada/Descongelar" do 8a36ff1 foram trocados a pedido. Contrato e desenho em
  `docs/contracts/frozen-search.md`.
- Validado: suite completa Debug 883/883; testes P34 (Catch2 infra, QtTest, smoke QML) e tela real por UI Automation numa
  copia do banco real (importacao e escritor externo nao mudam a congelada; banco inteiro
  congela em 5,7 s).
- P44: testes QML ~3x mais lentos nesta maquina tambem no HEAD sem P34 (A/B por stash);
  help_about e advanced_popup passam do timeout. Nao e regressao do P34.
- `scripts/build-windows.ps1` (P41) deixou de aparecer modificado apos o stash/pop do A/B: o
  diff era so fim de linha e o conteudo e igual ao HEAD.
- Resumo: suite Debug 883/884 (timeout de ambiente P44); testes novos cobrem contagem
  antes/depois (importacao, reescaneamento completo e incremental), banco travado sem espera,
  omissao da contagem desconhecida e Ajuda cobrindo todo rotulo do Resumo e da tabela.
- P45: com o MSVC em portugues o ninja nao registra dependencias de header (objetos velhos,
  SegFault falso). Build local passou a usar `VSLANG=1033`; scripts oficiais aguardam o dono.

## Fronteira Qt, janela de importacao e derivadas (branch `rev`) - 2026-11-02

- Entregas em GitHub e GitLab (mesmo hash, `~\gitlab` atualizado): `4bee66c` detalhes com
  `valores_originais` nao fecham o app; `38ba8a3` derivadas sem `[IGNORADO]`; `b27e355` erros na
  fronteira Qt nao fecham o app e janela de importacao nao modal com relatorio em tabela.
- Validado: banco real copiado, derivadas `ignored=0` (antes 3); suite Release do pacote 875/875.
- **Build de teste Windows** 0.9.98-b27e35560052 REPROVADO pelo dono (janela de importacao em texto com pipes). Janela refeita e conferida na tela real (UI Automation, 2 importacoes); pacote novo a seguir. Pacote reprovado em
  `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\`:
  `...-installer.exe`, `...-msvc.exe`, `...-msvc.zip`, `...-standalone\`.
- P35 ctest por camada entregue em `117ca8e` (`ctest -L infra`). P34 (pesquisa congelada em aba) aberto,
  contrato em `docs/contracts/frozen-search.md`.
- Janela de importacao: cores do tema, log no painel da direita, Copiar e selecao (`a7e8a8e`, `7152714`);
  contadores por arquivo = Resumo, lote revertido como Rejeitado, derivadas visiveis [P40][P42][P43] (`5893b59`).
  Os pacotes 5e540a2 e anteriores ficam substituidos.
- **Build de teste Windows 0.9.98-9596d2411ecd** (nao publicado): 877/877 testes Release; conferido no executavel
  do pacote na tela real (UI Automation): rescan julho+agosto com somas por arquivo = Resumo, rodada com
  .xlsx ilegivel (Rejeitados 2, Falharam 1). Pasta:
  `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\`.
- Nao rodaram nesta rodada: semgrep e cppcheck (P38).

## Fidelidade do banco, FTS5 e versao 0.9.98 (branch `rev`) - 2026-11-01/02

- **Versao 0.9.98** (`PROJECT_VERSION`); sem tag, sem release publicado (P5 so com pedido
  explicito). Notas: `docs/release-notes-v0.9.98.md`.
- Entregas, todas em GitHub e GitLab, mesmo hash nos dois clones locais:
  P8 `8048999`, P6 `bb773e3`, U1 `9075d36`, R8/U3 `369ba37`, P13 `0e56b15`, P16 `80c4bdb`,
  P7 `9c79f8a`, P10 (FTS5) `16aff16`, teste `547c7c5`.
- Banco identico ao Python (cmp feito nas duas sessoes) em docs_bordas, docs_bordas_deriv,
  40 e 437 planilhas. Suite Debug 862/862.
- **Build de teste Windows** (nao publicado), gerado por `scripts/package-windows.ps1` no clone
  `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp` em `547c7c5`, 870/870 testes Release,
  SQLite 3.53.3 com FTS5. Identifica-se como 0.9.20 (gerado antes da troca de versao):
  - `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\ssa_consulta_rapida_cpp-0.9.20-547c7c5025fe-windows-amd64-msvc-installer.exe`
  - `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\ssa_consulta_rapida_cpp-0.9.20-547c7c5025fe-windows-amd64-msvc.exe`
  - `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\ssa_consulta_rapida_cpp-0.9.20-547c7c5025fe-windows-amd64-msvc.zip`
  - `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\ssa_consulta_rapida_cpp-0.9.20-547c7c5025fe-windows-amd64-msvc-standalone\`
- Dependencia: Windows passa a usar `vcpkg install sqlite3[fts5]:<triplet>` (local, CI e
  release); Debian e macOS conferem `--check-fts5` no empacotamento.
- Pendencias: tabela "Plano ativo" do `RECOVERY_BACKLOG.md` (consolidada nesta rodada).

## Release v0.9.20 e sincronizacao de derivadas S1-S2 (branch `rev`) - 2026-10-26

- **Release publicado**: https://github.com/mauriciomenon/SsaConsultaRapidacpp/releases/tag/v0.9.20
  com 10 pacotes e `SHA256SUMS`: macOS arm64 e x86_64 (.dmg/.zip), Windows amd64 e
  arm64 (instalador e .zip), Debian amd64 e arm64 (.deb). Run `40326311126`, todos os
  jobs verdes. Primeiro release publicado pelo GitHub desde v0.9.9.
- Conferido: SHA-256 do zip Windows arm64 e do zip macOS arm64; o pacote Windows arm64
  na VM w11 responde `--version` = "SSA Consulta Rapida 0.9.20" (exit 0) e
  `--smoke-exit-ms 3000` (exit 0).
- As tags `v0.9.18` e `v0.9.19` ficaram sem pacotes (o `release.yml` estava defasado);
  0.9.20 tem as mesmas mudancas para o usuario. Arch fora do release: `[RELEASE-ARCH]`.
- Sincronizacao de derivadas (plano S1-S6 aprovado): S1 motor de grafo (`e57e6e3`) e S2
  leitura e impressao digital (`e1e059e`) entregues e ainda nao ligados ao app. Contra
  uma copia do banco real o C++ reproduz o fechamento (22.038 linhas), o resumo
  (31.459) e a impressao digital gravados pelo Python. Proxima etapa: S3 (gravacao).
- Arquivos `docs/plans/2026-10-26-*.md` nao versionados sao de outra sessao.

## Fechamento antes da viagem (branch `rev`) - 2026-10-24/25

- **ENTREGUE** no branch `rev` (macOS, Qt 6.11.2, `build/dev`), suite local
  768/768. Commits: `a66835b`/`85067c1` (Derivacao: possui derivadas e derivadas
  encerradas; build MSVC), `a5e6904` (leituras `QueryOnly`, erro de banco no
  macOS), `5a4fc21` (botao de tema abre `ThemeDialog`), `43eb86b` (macOS linka e
  embute o SQLite do Homebrew), `68d99bd` (cppcheck `-Demit=`), `a23d7ee`
  (`-termo` exclui, como no Python), `9d19274` (backlog), `f717e5b`
  (macdeployqt da Qt do build), `07cff95` (esperas de 1 s para 30 s nos testes
  de importacao; o Windows CI de `f717e5b` falhou por isso).
- CI GitHub: `5a4fc21` verde nos tres jobs (Windows apos 1 rerun por lock de
  link no runner); `9d19274` verde nos tres jobs (run 40257762210, macOS com o
  SQLite do Homebrew); `07cff95` verde nos tres jobs (run 40269562116).
- Windows 11 ARM64 nativo (VM w11, MSVC, Qt `msvc2022_arm64`, preset `dev`) em
  `61bafab`: build incremental e ctest 729/729, com 2 testes pulados por
  plataforma (flush do log rotativo e copia com mesmo tamanho e mtime).
- Proxima acao no laptop Windows: `git pull` no clone de
  `$env:USERPROFILE\gitlab\ssa_consulta_rapida_cpp`, depois
  `./scripts/build-windows.ps1` e `ctest --preset dev --output-on-failure`.
- Pacote macOS: o script passou a usar o macdeployqt da propria Qt do build
  (antes pegava o do Homebrew, Qt 6.12, e o app nao abria). Os itens restantes
  da fila dependem de decisao de produto ou de entrada externa
  (`RECOVERY_BACKLOG.md`, "Produto").
- VM w11 do Mac: antes do proximo pull nela, `git checkout --
  src/domain/SsaDerivationMode.h` (copia por scp).

## Correcoes da revisao profunda e dos revisores externos (branch `rev`) - 2026-10-22/23

- **ENTREGUE** no branch `rev` (macOS, Qt 6.11.2, `build/dev`): suite local
  756/756 (as 4 falhas de layout macOS foram resolvidas em `4cac136`); testes
  QML rodam no estilo Fusion de producao. Itens por area no `CHANGELOG.md`;
  contratos em `docs/contracts/`.
- Decisoes aplicadas com a opcao recomendada: P9, P3/Q3, D4/Q4, D21, QRY-3,
  QRY-6; D17a, D22, D25 e RUL-4A registradas nos contratos.
- Revisores externos sobre `f0638f1..HEAD`: Codex (9 achados, todos
  corrigidos), Cursor (6: 5 corrigidos, 1 rejeitado por medicao) e Devin (4:
  3 corrigidos, 1 registrado como limite no contrato de importacao).
- Testes de script (`tests/scripts`): passam em macOS (bash 5 e 3.2), Arch e
  Devuan; rodam no ctest/CI POSIX como `ssa_script_*` desde `2ab65b8`.
- CI GitHub verde nos tres jobs em `f57e034`, `297bde0` e `a50e4e1`. O
  Windows teve falhas intermitentes nas imagens `20261002` e `20261021` (teste
  QML morre sem saida sob ctest, rerun direto passa); nao reproduz na VM
  Windows 11 ARM64 e o job agora registra o exit code visto pelo ctest.
- Publicado em GitHub `mauriciomenon` e GitLab; `schottge-menon` suspenso e
  com a `pushurl` comentada no `origin`, de modo que `git push` nao falha mais
  por ele. Bitbucket fora do fluxo (`master` em `5b4ce2b`).

## Estabilizacao da importacao e GUI (branch `rev`) - 2026-10-20/21

- **ENTREGUE** no branch `rev` (macOS, Qt 6.11.2, `build/dev`): correcoes de
  importacao com dado real (D2, D3, D5, D6, D10-D13, D16, D17b, D18, D19, D20,
  SAM-L), CLI (K1-K6), filtros (F1-F9), GUI (G1-G7, G10-G14, G16, G17),
  plataforma (P1, P2, P4) e testes (S1, S2). Detalhe por item no `CHANGELOG.md`
  e no contrato `docs/contracts/ssa-import.md`.
- Validacao por commit: teste vermelho antes do fix; suite inteira em
  `build/dev` com apenas as 4 falhas de layout macOS conhecidas
  (`ssa_qml_advanced_popup_tests`, `ssa_qml_popup_smoke_1580`,
  `ssa_qml_popup_smoke_1180`, `ssa_qml_layout_smoke_1180x760`); clang-format,
  clang-tidy (so avisos antigos), cppcheck, semgrep, gitleaks, trufflehog.
- Dado real: replay do acervo (1.588 planilhas) e de 183 exportacoes SAM em
  copias descartaveis: 0 SSAs perdidas; rejeicoes por conflito 133 -> 2.
- Supera: "`Desvio #N` vira N" (2026-07-19) e "`Reschedule #N` vira N"
  (`24fbbe3`): os dois rotulos agora nao geram valor (D18, D19).
- Externo: GitHub `schottge-menon` recusa push ("account is suspended");
  publicado em GitHub `mauriciomenon` e GitLab. Pipelines nao verificados.
- Pendentes de decisao: D25, D4/Q4, P3/Q3, D17a, D22, D21. Plano e repasse ao
  Python ficam fora do repo (`~/ssa_review/plano/05_EXECUCAO.md`,
  `06_PARA_PYTHON.md`).

## GitHub e publicacao tripla - 2026-08-15

- **ENTREGUE**: repositorio privado
  `schottge-menon/ssa_consulta_rapida_cpp` criado no GitHub com `master`,
  historico completo e 23 tags.
- `git pull` sem parametros usa `gh/master` no GitHub.
- `git push` sem parametros usa os tres `pushurl` de `origin` e publica no
  GitLab, GitHub e Bitbucket.
- Configuracao reproduzivel para Windows 11 e Debian/WSL documentada no
  `README.md`.

## Release v0.9.17 - 2026-08-04

- **ENTREGUE**: bump `PROJECT_VERSION` para `0.9.17`, CHANGELOG/README
  atualizados e tag anotada `v0.9.17` para GitLab e Bitbucket.
- Fix incluso: `buildExecutadasReport` usa `bucket_key` compacto como
  semana (`YYYYWW`), alinhado a `FIX_ANALYTICS` de chaves ISO compactas.
- Validacao Windows nesta host: package release amd64/msvc com
  `645/645` testes; artefatos em `dist/windows/amd64/msvc/final/`.
- Sync pre-release: `origin/master` alinhado; `bitbucket/master` estava
  2 commits atras e foi atualizado no push da release.
- Remotes: `origin` = GitLab, `bitbucket` = Bitbucket (remote separado
  presente neste clone Windows).

Proxima atividade: validar pipelines GitLab/Bitbucket da tag `v0.9.17`
e, se necessario, re-package Windows com a versao ja embutida no binario.

## Wizard unificado Configurar dados - 2026-07-26

- **ENTREGUE NO WORKING TREE, GATE LOCAL VERDE**: o wizard oferece criar
  banco vazio, importar banco SQLite, criar banco e importar XLSX, ou importar
  banco e XLSX. O destino pode ser a pasta automatica do usuario ou uma raiz
  escolhida. A arvore canonica cria `data/`, `config/` e
  `docs_entrada/processadas/nosurvivor/`.
- First-run sem `data/ssas.db` abre o wizard modal e nao dispara o browse.
  `Arquivo > Configurar dados...` reabre o mesmo fluxo depois. A operacao usa
  staging privado no mesmo filesystem, validacao, cancelamento e publicacao
  exclusiva sem sobrescrever destino concorrente; ao concluir, relanca a
  aplicacao com banco, root e config novos.
- A publicacao exclusiva usa `MoveFileW` no Windows, `renamex_np` com
  `RENAME_EXCL` no macOS e `renameat2` com `RENAME_NOREPLACE` no Linux. O
  contrato foi invertido por `ports`; `infra` nao inclui nem liga `platform`.
- Evidencia focada: 14/14 testes DataSetup/DatabaseSwitch passaram. Inclui
  arvore, schema vazio, copia e validacao de DB, destino preexistente,
  cancelamento/falha, cleanup, retry de relancamento e publisher exclusivo.
- Build e package Linux release Qt 6.11.1 passaram, com 655/655 testes em
  92.86 s. A corrida em
  `PreferenceLifecycleTest::destruction_waits_for_active_save_without_callback`
  foi eliminada: apos cancelamento, `UserPreferencesCoordinator` aguarda o
  save ativo encerrar antes de destruir o watcher. O alvo passou 50/50
  repeticoes em release. `all_qmllint`, clang-format e qmlformat passaram.
  clang-tidy e cppcheck mostram apenas duas advertencias preexistentes:
  parametro `std::stop_token` por valor em `SsaWorkflowService.cpp` e sombra
  de `error` em `SqliteDatabaseWriteLock.h`. Semgrep amplo, gitleaks,
  detect-secrets e TruffleHog nao encontraram segredos ou findings.
- Evidencia visual final:
  `/tmp/ssa-first-run-qt611.YFNKnw/first-run-qt611.png`, 1180x760, Qt 6.11.1
  offscreen. O wizard aparece centralizado, com quatro acoes, sem erro visivel.
  O runtime ainda registra tres `SQLITE_CANTOPEN` de analytics/preferencias
  antes da escolha; nao bloqueiam o wizard, mas eliminar esses acessos exige
  ampliar o escopo de startup.
- Dependencias externas: CodeRabbit local esta signed out. `gitleaks` 8.30.1,
  qmlformat 6.11.1, Checkov 3.3.8 e cmake-lint 0.6.13 foram instalados no
  ambiente. Checkov passou nas pipelines GitLab e Bitbucket; cmake-lint aponta
  12 convencoes preexistentes em `CMakeLists.txt`. Nao houve validacao runtime
  em Windows ou macOS nesta rodada.
- Estado Git antes do commit: branch `master`, HEAD e `origin/master` em
  `a72709c`; 26 arquivos tracked modificados e 9 arquivos novos pertencem ao
  wizard, importador e testes desta rodada.

Proxima atividade unica: revisao final, commit atomico e push para GitLab e
Bitbucket, conforme autorizacao do usuario.

## Marco v0.9.16 + diagnostico wizard "Configurar Dados" - 2026-07-25

- **ENTREGUE (documental)**: tag anotada `v0.9.16` criada em `65fda46` e
  publicada em GitLab e Bitbucket. Nenhum commit de codigo nesta sessao; a tag
  consolida a release `v0.9.16` preexistente como ponto de retorno.
- Descoberta operacional: `remote.origin.pushurl` tem DOIS alvos (GitLab e
  Bitbucket). Um unico `git push origin <ref>` publica nos dois. O nome
  `bitbucket` NAO existe como remote separado; tentar `git push bitbucket`
  falha com `fatal: 'bitbucket' does not appear to be a git repository`.
  `AGENTS.md` ainda descreve `bitbucket` como separado - divergencia conhecida
  a reconciliar em outra sessao.
- Tag `v0.9.16` verificada nos dois refs: objeto anotado
  `c2f604bef5550de9c4d3d00173ae7889e6232ea1` apontando para
  `65fda4616f4bcec251f254e29c6b7bb44766dea1`.
- Diagnostico de causa-raiz confirmado por tres agentes Explore + leitura
  direta de codigo. Sintomas do usuario: `falha operacional` em TODOS os xlsx
  importados, `cannot open sqlite database: unable to open database file` e
  usuario preso no first-run sem opcao de criar banco.
- Causa-raiz UNICA: commit `0802982 "fix(startup): allow empty first-run data
  root"` (2026-07-24) criou `~/.ssaconsultarapida/` em
  `app/desktop/main.cpp:73-80` mas NAO criou o subdir `data/`. Como
  `StartupOptions.cpp:139-141` resolve o banco default para
  `<root>/data/ssas.db` e SQLite `OPEN_CREATE` nao cria diretorios pai, toda
  abertura retorna `SQLITE_CANTOPEN (14)`. O rollback atomico do lote de 64
  em `SpreadsheetImportWorkflowPort.cpp:1450-1475` propaga a falha para TODOS
  os arquivos do lote, mapeado para `operation_failed` -> "falha operacional"
  em `WorkflowCommandViewModel.cpp:124-126`.
- Plano de correcao aprovado pelo proprietario: Wizard Unificado "Configurar
  Dados" com 4 opcoes (criar vazio / importar DB / importar XLSX / importar
  DB+XLSX), modal no first-run e acessivel via menu
  `Arquivo > Configurar dados...`. Saida por relancamento via
  `IApplicationLauncher::launchWithDatabase` (reusa o padrao de
  `DatabaseSwitchViewModel`). Nenhuma linha de codigo foi alterada nesta
  sessao; o plano completo esta em
  `docs/plans/2026-07-25-v0.9.16-glm-5.2-handoff.md`.
- Por que o bug nao foi pego pelos testes: os testes sempre fazem
  `create_directories(dbPath.parent_path())` antes de abrir (ex.:
  `tests/integration/SpreadsheetImportWorkflowPortTests.cpp:5525`). O gap esta
  apenas no caminho de producao.
- Estado Git: branch `master`, HEAD `65fda46`, working tree limpo. `gh`
  permanece suspenso (HTTP 403). Bitbucket alertou quota proxima de 1 GB
  (item externo permanente).

Proxima atividade unica: implementar o Wizard Unificado "Configurar Dados"
conforme o handoff em
`docs/plans/2026-07-25-v0.9.16-glm-5.2-handoff.md`, comecando pelo Slice 1
(fix blocker do dir `data/` em `app/desktop/main.cpp`) que resolve 3 dos 4
sintomas isoladamente.

## Build multiplataforma v0.9.16 - 2026-07-24

- **ENTREGUE** no branch `master`; push confirmado em GitLab e Bitbucket. O
  working tree esta limpo.
- Windows amd64 possui entregas independentes em
  `dist/windows/amd64/{msvc,llvm}`. MSVC usa `cl.exe + link.exe`; LLVM usa
  `clang-cl 22.1.3 + lld-link` com Qt `msvc2022_64`. MinGW permanece apenas
  explicito e LLVM-MinGW 17 falha cedo por nao oferecer `std::jthread`.
- MSVC passou 610/610 antes do ajuste exclusivo de deploy; o repackage final
  recompilou 296/296. LLVM passou 610/610. Ambos incluem o Visual C++ runtime
  14.51 correspondente, hashes integrais, PE x64 e zero staging/build parcial.
- Debian amd64/GCC 14.2 passou 641/641. O package final possui 1698/1698
  hashes, ELF x86-64, zero dependencia ausente e RUNPATH somente por
  `$ORIGIN`; nenhum caminho do Qt de desenvolvimento permaneceu no pacote.
- `dist/` contem somente os namespaces finais `windows/amd64/{msvc,llvm}` e
  `linux/amd64/gcc`, cada um com `current`, `final` e releases imutaveis
  validas. Arvores e formatos legados foram removidos.
- A primeira execucao sem banco continua valida: nenhum `ssas.db` e exigido
  ou criado. A medicao adicional usou banco sintetico controlado, schema
  canonico, 100.000 linhas e publicou 50/50 linhas na primeira pagina.
- Release Windows cold: MSVC publicou a primeira pagina em 4208 ms e LLVM em
  3195 ms. Warm: MSVC 1239-1343 ms e LLVM 1214-1563 ms. MSVC permanece
  default pela menor variacao warm e pelo build mais rapido.
- Debian/WSL com banco no filesystem Windows publicou a primeira pagina em
  14359 ms cold e 2775-2892 ms warm. O custo warm de query foi 2290-2367 ms,
  evidenciando o custo da fronteira WSL/NTFS; nao extrapolar para Debian com
  banco em filesystem Linux nativo.
- O initializer de analytics custou cerca de 1650 ms cold no Windows e
  11373 ms cold no Debian/WSL sobre NTFS, mas somente 13-26 ms warm. A
  evidencia agora justifica tirar a inicializacao cold do caminho sincrono
  pre-QML, sem remover analytics.
- O repositorio Git local tem cerca de 26 MiB e maior blob historico de
  572 KiB. Nenhum binario grande entrou nestes commits. O alerta proximo de
  1 GiB vem da quota do workspace Bitbucket e permanece externo.

Proxima atividade unica: deferir a inicializacao cold de analytics para depois
do primeiro frame e medir novamente; manter MSVC como default Windows.

## Candidato v0.9.15 - 2026-07-20

- Branch `master`; codigo funcional em `9415847`; smoke fail-closed e versao
  `0.9.15` em `736edcc`. O dirty restante e preexistente e esta fora do stage.
- Importacao/rescan: terminal humano, resumo sem duplicacao, nomes e motivos
  por arquivo e historico tecnico permanente preservado.
- Grafo: bounds reais, centragem do conjunto, orientacao preservada no primeiro
  layout e rota horizontal entre fileiras, compartilhada por QML e SVG.
- `./run-macos-smoke-clean` agora e offscreen por default. A primeira prova
  encontrou `642/642` verdes, mas falhou ao forcar janela visual no sandbox.
  Depois da correcao, a repeticao exata terminou com exit `0`, `642/642` em
  `81.94 s`, PNG novo `1580x940` e banco runtime identico ao fonte.
- Security ampla do codigo funcional: Semgrep 514 arquivos, Gitleaks 1.51 GB e
  TruffleHog 10298 chunks, zero segredos/findings. O fechamento documental e o
  pacote release ainda serao revisados antes da tag.
- `ssa-dark` nao foi removido. A perda do aspecto glossy ocorreu porque a
  preferencia runtime foi persistida como `classico` pelo seletor circular.
- Contadores autoritativos, sem recontar snapshots antigos: plano original
  `99.0/100`; divida nova P0 `14/14 = 100.0%`; backlog legado `N/A`; matriz
  operacional `5/8 = 62.5%`.
- **PUBLICADO**: tag `v0.9.15` aponta para `0d56421` e foi confirmada, junto
  com `master`, em GitLab e Bitbucket; ambos possuem divergencia `0/0` nesse
  ponto. GitHub permanece suspenso/403.
- GitLab CI do SHA `0d56421`: jobs `secret-scan` e `linux-verify` falharam sem
  iniciar por `ci_quota_exceeded`. E bloqueio externo, nao falha de teste.
- Pacote release no host: `642/642` em `67.10 s`; ZIP 54 MiB e DMG 63 MiB.
  ZIP passou integridade, DMG e UDZO/CRC32, assinatura deep/strict passou e o
  bundle contem somente `libqsqlite.dylib`.
- SHA-256 ZIP: `dae29615c7139d78e45a79498afcbd918599384cc02d1a9578320b2be83e6465`.
  SHA-256 DMG: `3131270ced9ed2e305c6849eaa89fd5d3161087f3b33a1384ea5b2464f75a580`.

Proxima atividade unica: quando houver nova sessao, atacar o primeiro item
canonico do backlog sem reabrir esta release; este agente deve parar agora.

Os blocos abaixo sao historicos append-only. Em conflito, este bloco superior
e o handoff v0.9.15 sao a fonte atual.

## Release macOS v0.9.14 - 2026-07-20

- **ENTREGUE NO BITBUCKET**: commit `7291eae` e tag anotada `v0.9.14`
  publicados. Branch e tag peeled apontam para
  `7291eae2bf62857299a3621a2b27c95eb17f46a3`; divergencia `0/0`.
- **NAO ENTREGUE NO GITLAB**: `git push origin master v0.9.14` falhou por
  OAuth `invalid_grant`. Nenhum sucesso GitLab e alegado.

- **ENTREGUE localmente**: `PROJECT_VERSION` passou de `0.9.13` para
  `0.9.14`, com backup local timestampado fora do commit.
- O pacote canonico release foi reconstruido do zero e passou `641/641` testes
  em `63.02 s`. Uma primeira tentativa sandbox tambem passou `641/641` em
  `70.60 s`, mas nao publicou artefatos porque `hdiutil` nao tinha acesso ao
  subsistema de dispositivos; a repeticao no host terminou com sucesso.
- Artefatos arm64 gerados: app versionado, ZIP de 54 MiB e DMG de 61 MiB.
  ZIP passou teste de integridade; DMG e UDZO checksummed; `codesign --deep
  --strict` passou; Info.plist e CLI release reportam `0.9.14`.
- SHA-256 ZIP: `47ff5666f9735a3ed097b7c2b7e5153756043e35b1fefaec7ad62a20db4e7f59`.
  SHA-256 DMG: `5eb92038ba4e2046d5a3edb672646bec95d2c2eb88af571f5d96184126d30986`.
- O bundle final contem somente o driver SQL `libqsqlite.dylib`; warnings do
  `macdeployqt` sobre Mimer/Postgres foram emitidos antes da poda e nao
  representam dependencias do pacote final.
- A tag foi publicada somente no Bitbucket. GitLab segue bloqueado por OAuth
  `invalid_grant`.

Proxima atividade unica: renovar a credencial GitLab; depois retomar o maior
item da matriz operacional sem reabrir a release validada.

## Fechamento de estabilizacao de importacao - 2026-07-20

- **ENTREGUE localmente**: importacao externa e rescan agora preservam um
  inventario tipado por arquivo (`Applied`, `NoChanges`, `Ignored`, `Rejected`,
  `Failed` e `Canceled`) e apresentam uma unica classificacao agregada no
  resultado. Falhas operacionais, rejeicoes de contrato e workbooks ignorados
  nao sao mais misturados.
- **ENTREGUE localmente**: lotes acima de 64 mantem numeracao global; uma falha
  atomica em um lote nao impede o processamento dos lotes seguintes. Falha ou
  cancelamento antes da publicacao preserva banco, fontes e inventario.
- Prova real pelo CLI C++ em clone descartavel: `1692` arquivos, `458864`
  linhas validas, `96479` registros publicados, `ignored=228`, `rejected=0`,
  `failed_files=0`, exit code `0` em `252 s`. SQLite passou
  `integrity_check=ok`, zero violacoes de FK e `numero_desvios` somente como
  `integer` (`13339`) ou `null` (`83140`).
- O mesmo dialogo atende importacao externa, rescan incremental e full rescan.
  A geometria dos paineis permanece fixa durante crescimento da saida e o
  cancelamento continua aberto ate resultado terminal. A aparencia atual foi
  aceita visualmente pelo proprietario; nenhuma nova mudanca de layout ocorreu
  neste slice.
- Gate oficial: build `dev`; CTest focado `20/20` em `2.55 s`; suite completa
  `641/641` em `75.43 s`. A primeira passagem encontrou uma expectativa antiga
  no teste de lock; o backend ja falhava corretamente com `rc=5`. A expectativa
  foi alinhada ao novo sufixo causal e o teste passou antes da suite final.
- Review: diff-check, clang-format, cppcheck, qmllint, Semgrep amplo (514
  arquivos, zero findings), detect-secrets, Gitleaks (765 commits, zero leaks)
  e TruffleHog (zero segredos) passaram. Clang-tidy manteve quatro P3 antigos
  fora das linhas alteradas.
- As alegacoes anteriores de `pointSize` e arquivos reais indisponiveis estao
  superadas pelo fonte e pela evidencia atual. GitLab voltou a responder
  `invalid_grant` nesta rodada e permanece **NAO ENTREGUE EXTERNAMENTE**.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional `5/8 = 62.5%`.

Proxima atividade unica: publicar no Bitbucket, tentar GitLab sem alegar
sucesso se o OAuth falhar e preparar `v0.9.14` somente com gates verdes.

Fonte operacional para humanos e agentes de codigo. Verifique este arquivo
antes de interpretar sincronizacao Git, validacao local ou estado externo.

## Guarda de binding no menu da tabela - 2026-07-19

- **ENTREGUE localmente**: `SsaTable.qml` nao acessa mais
  `sortColumnKey.length` quando o viewModel ainda nao expos a propriedade.
  A binding agora trata null/undefined sem alterar layout, menu ou acao.
- O smoke QML afetado passou `1/1` em `1.94 s`; a execucao verbose nao
  registrou o `TypeError` de `SsaTable.qml:300`.
- Permanecem warnings point/pixel de controles antigos em outros cenarios;
  eles nao foram mascarados nem tratados neste slice.
- Review final: diff-check, qmlformat, qmllint, Semgrep e detect-secrets sem
  findings bloqueantes. Contadores seguem plano original `99.0/100`, divida
  nova P0 `14/14 = 100.0%`, backlog legado `N/A` e fila operacional
  `6/8 = 75.0%`.

Proxima atividade unica: eliminar o proximo warning point/pixel com um
componente e teste especificos, sem conversao global de fontes.

## Importacao tolerante de `numero_desvios` Excel - 2026-07-19

- **ENTREGUE localmente**: o dominio agora canoniza inteiros Excel como `2.0`
  e `2,0`, labels `Desvio #N`/`Desvios: N` e estados sem desvio. O writer
  tambem normaliza a linha de entrada antes do bind, cobrindo caminhos que
  chegam sem o mapper; label desconhecido desse campo opcional vira NULL.
- Os demais inteiros continuam fail-closed. Nenhum schema, layout, menu,
  rescan, regra de filtro ou politica de consolidacao mudou.
- Review final apos a ultima edicao: diff-check, clang-format, Semgrep
  C/security e detect-secrets sem findings. Build `dev` concluido.
- Testes reais: casos diretos `4/4` em `0.09 s`; familia importacao/SQLite
  `82/82` em `4.43 s`, incluindo blocos de 64, rescan, rollback, legado e
  integridade SQLite. A suite completa nao foi repetida nesta rodada; o ultimo
  marco completo validado foi `627/627` em `76.22 s` no commit anterior.
- A causa foi reproduzida com valores equivalentes ao formato Excel, mas as
  planilhas exatas do usuario nao estao no workspace. Isso nao e apresentado
  como validacao externa.
- Contadores permanecem plano original `99.0/100`, divida nova P0
  `14/14 = 100.0%`, backlog legado `N/A` e fila operacional `6/8 = 75.0%`.

Proxima atividade unica: repetir uma importacao real com as planilhas que
falharam e, se ainda houver erro, capturar o valor bruto da celula no
diagnostico antes de tocar outra area.

## Smoke runtime de contraste para controles QML - 2026-07-19

- **ENTREGUE localmente, parcial no item**: o smoke agora instancia
  `ActionButton` e `FilterTabButton` reais e percorre as `39` paletas,
  comparando foreground e fundo efetivos contra WCAG AA `4.5:1`.
- Build do target e CTest focal passaram `1/1` em `2.29 s`. Nenhuma cor,
  paleta, geometria ou handler de producao mudou.
- `AppComboBox`, `ThemeDialog`, `AboutDialog`, `SsaTable` e analytics seguem
  com cobertura semantica ou testes existentes, mas ainda nao recebem credito
  de smoke runtime dedicado neste item.
- O target ainda emite warnings point/pixel em cards antigos e um TypeError
  preexistente de `SsaTable.qml:300` em teste ja verde; esses riscos ficam
  separados e nao foram mascarados.
- Contadores permanecem plano `99.0/100`, divida nova P0 `14/14 = 100.0%`,
  backlog legado `N/A` e fila operacional `6/8 = 75.0%`.

Proxima atividade unica: completar os consumidores QML restantes somente com
smokes observaveis ou registrar cada limite como externo/deferido.

## Gate completo apos prova real e TypeScale - 2026-07-19

- **ENTREGUE localmente**: CTest dev sequencial foi executado depois da prova
  end-to-end C++ e do ajuste de tipografia compartilhada.
- Resultado real: `627/627` testes passaram, `0` falhas, em `76.22 s`.
  O gate inclui importacao em blocos, rescan, SQLite, filtros, workflow,
  analytics, QML, RSS de 250 mil linhas e estresse de memoria.
- Nenhum timeout foi usado como sucesso. O resultado nao prova Windows/UNC,
  SMB, GitLab ou DMG, que continuam estados externos separados.
- Contadores honestos permanecem: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional `6/8 = 75.0%`.

Proxima atividade unica: atacar a maior pendencia local implementavel com
evidencia causal, sem reabrir os contratos verdes.

## Prova end-to-end C++ com corpus real - 2026-07-19

- **ENTREGUE localmente**: o executavel C++ `ssa_consulta_rapida_cli` criou e
  atualizou um banco temporario a partir de tres planilhas reais ja
  processadas: `SSAs Executadas`, `Em Execucao` e `Pendentes de Execucao`.
  Nao houve leitor Python nesta prova.
- Primeira rodada incremental: `files=3`, `rows=2803`, `inserted=2803`,
  `invalid_rows=0`, `invalid_number=0`, `invalid_date=0`, `failed=0`.
  As tres fontes foram consolidadas na copia temporaria de `docs_entrada`.
- Segunda rodada com uma planilha republicada: `files=1`, `rows=0`,
  `unchanged=872`, `failed=0`. O banco permaneceu com `2803` linhas e
  `PRAGMA integrity_check=ok`.
- A prova usou `--import-chunk-rows 64` e `--sqlite-busy-wait-ms 500`.
  Nenhum arquivo, banco ou fonte do repositorio foi alterado.
- Contadores honestos permanecem: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional `6/8 = 75.0%`.
  Esta e evidencia funcional local, nao prova Windows/UNC ou GitLab.

Proxima atividade unica: selecionar a proxima pendencia local real com impacto
mensuravel, evitando refactor especulativo.

## Tipografia dos controles compartilhados - 2026-07-19

- **ENTREGUE localmente**: `ActionButton` e os botoes `Importar XLSX` e
  `Preferencias` agora usam somente `font.pointSize`. O label permanece em
  `9.75 pt`, equivalente a `13 px` em 96 DPI; padding, largura, posicao e
  menus nao mudaram.
- O teste de escala agora verifica point-size no controle e no conteudo,
  encaixe inicial e escala de 1.5x do botao. O alerta de conflito point/pixel
  nao apareceu no CTest focado; o warning independente de alias `Sans Serif`
  continua fora deste slice.
- Review final: diff check, clang-format, qmlformat, qmllint, Semgrep
  C/security e detect-secrets passaram sem findings.
- Validacao: build `all_qmllint` e `ssa_qml_theme_gallery_tests` passaram;
  CTest QML/GUI passou `6/6` em `2.62 s`, incluindo 1580, 1180 e layout
  1180x760. Nenhuma mudanca de schema, importacao, rescan ou regra de filtro.
- Contadores honestos: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`. Este ajuste visual nao recebe credito adicional sem aceite visual
  externo em plataformas reais.

Proxima atividade unica: retomar a proxima pendencia local de maior impacto,
sem reabrir importacao ou alterar menus neste ciclo.

## Correcao de legado `Desvio #N` durante importacao - 2026-07-19

- **ENTREGUE localmente**: o banco local tinha `2599` valores TEXT
  `Desvio #1` em `ssa_table.numero_desvios`. Ao atualizar uma SSA, o merge
  preservava o texto e o bind INTEGER abortava a sessao inteira. A politica
  canonica agora e compartilhada pelo mapper e pelo writer: `Desvio #N` vira
  `N`, `sem desvio` vira `0` e texto desconhecido vira `NULL` somente para o
  campo legado opcional `numero_desvios`. Os demais inteiros continuam
  fail-closed.
- O teste de workflow prova o caminho que falhava: uma planilha atualiza a
  linha legada para `Desvio #2` e o arquivo seguinte tambem e importado, com
  status `Succeeded` e duas linhas no banco. A prova nao depende de banco de
  producao e nao move fontes reais.
- Arquivos de producao: `SsaImportPolicy`, `SsaSpreadsheetMapper` e
  `SqliteSsaImportWriter`; testes unitarios e de workflow adicionados. Nenhum
  schema, layout, menu, filtro ou regra de consolidacao mudou.
- Review final: diff check, clang-format, cppcheck, Semgrep C/security (11
  regras, zero findings) e detect-secrets passaram. Build dos targets afetados
  passou; CTest focado da familia importacao/SQLite passou `87/87` em `3.95 s`
  e os quatro testes diretamente relacionados passaram `4/4` em `0.17 s`.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`. Esta era uma divida adicional descoberta e foi fechada fora do
  denominador fixo.

Proxima atividade unica: retomar a proxima pendencia local de maior impacto,
sem reabrir o contrato de importacao agora validado.

## Parametro de lote propagado no refresh SAM - 2026-07-19

- **ENTREGUE localmente**: `rows_per_chunk` agora percorre o contrato completo
  do refresh SAM: ViewModel, `SamRefreshRequest`, service, fetch e writer.
  O caminho SAM deixa de usar silenciosamente o default quando a preferencia
  define outro valor.
- O valor `321` foi observado no request do workflow e no port de importacao.
  Valor zero e rejeitado antes de iniciar o processo externo ou criar staging,
  com diagnostico `invalid_import_execution_options rows_per_chunk`.
- Arquivos alterados: contratos em `src/ports`, propagacao em
  `src/application`, `src/presentation`, `src/platform` e
  `src/infra/import`; provas em `tests/smoke` e `tests/integration`. Nenhum
  schema, layout, menu ou regra de filtros mudou.
- Review final: `git diff --check`, clang-format, Semgrep C/security com 62
  regras e zero findings, e detect-secrets passaram. O build dos tres targets
  afetados passou `156/156` etapas.
- CTest focal passou `5/5` em `7.60 s`: workflow runner, SAM refresh, importacao
  de workbook real e rejeicoes pre-staging de busy wait e rows per chunk.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`. A lacuna SAM foi fechada fora do denominador fixo.

Proxima atividade unica: seguir para a proxima pendencia local de alto impacto
em importacao/SQLite, mantendo Windows/UNC, GitLab e DMG como provas externas.

## Versao 0.9.13 e validacao funcional minima - 2026-07-19

- **ENTREGUE localmente**: `PROJECT_VERSION` foi atualizado de `0.9.12` para
  `0.9.13` porque `v0.9.12` ja existia. O backup de configuracao foi criado
  como `CMakeLists.txt.bak.20260719173321`.
- Build dev: `cmake --build --preset dev` concluiu `554/554` etapas apos a
  reconfiguracao. Build release: `cmake --build --preset release` concluiu
  `278/278` etapas. CTest de versao release `2/2` passou em `0.42 s`.
- Importacao/SQLite: CTest focado `7/7` passou em `1.69 s`, cobrindo criacao
  bloqueada, rollback, sobrevivencia a morte de processo, publicacao canonica,
  XLSX, mais de 64 arquivos e falha intermediaria com continuidade posterior.
- O pacote canonico executou build, `macdeployqt` e assinatura, mas `hdiutil`
  falhou com `Dispositivo nao configurado`; nenhum ZIP/DMG e tratado como
  entregue. O build release e a prova local de versao ficam preservados.
- Estado externo: Bitbucket confirma o commit `db1324a` e a tag `v0.9.13`.
  GitLab continua bloqueado por `oauth2 invalid_grant`; o push nao foi tratado
  como sucesso.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`.

Proxima atividade unica: renovar a credencial GitLab e depois retomar a
proxima pendencia local de maior impacto.

## Atomicidade e continuidade entre tres lotes externos - 2026-07-19

- **ENTREGUE localmente**: novo contrato cobre 129 arquivos: 64 validos no
  lote 1, arquivo invalido mais 63 validos no lote 2 e 1 valido no lote 3.
- Evidencia GREEN: status final `Failed`, `batches=3`, `65` insercoes,
  `65` fontes em `processadas`, arquivo invalido preservado, ultimo arquivo do
  lote 3 publicado, `COUNT(*)=65` e `PRAGMA integrity_check=ok`.
- O RED inicial revelou e confirmou a regra correta: o lote que contem erro e
  atomico e reverte seus 63 validos; lotes posteriores continuam. Nenhuma
  mudanca de producao ou de schema foi necessaria.
- Review final: diff check, clang-format, Semgrep C/security (0 findings) e
  detect-secrets limpos. Build de `ssa_integration_tests` e CTest focado
  passaram `1/1` em `0.80 s`.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`.

Proxima atividade unica: continuar com um contrato local de importacao/SQLite
ou fechar outra pendencia de determinismo com evidencia causal.

## Checkpoint causal de reentrancia do workflow - 2026-07-19

- **ENTREGUE localmente**: `WorkflowCommandRunnerTest` deixou de usar
  `QTest::qWait(50)` no caso de reentrancia terminal. O teste agora espera
  explicitamente o estado `Idle`, que e a condicao funcional relevante.
- Review final apos correcao de formatacao: diff check, clang-format, Semgrep
  C/security (0 findings) e detect-secrets limpos. Cppcheck nao selecionou
  arquivo de teste pelo hook configurado.
- Build e CTest focados: target `ssa_qt_workflow_runner_tests` compilado;
  `1/1` passou em `3.40 s`. Nenhuma regra de producao, schema ou layout mudou.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`.

Proxima atividade unica: selecionar outro atraso temporal comprovadamente
evitavel ou retornar ao proximo corte local de importacao/SQLite.

## Checkpoint causal no ciclo de preferencias - 2026-07-19

- **ENTREGUE localmente**: `PreferenceLifecycleTest` deixou de usar
  `sleep_for(20ms)` para liberar o primeiro save. O teste agora chama
  `beginShutdown(latest)` e libera o save bloqueado imediatamente, usando o
  estado funcional do coordinator como sincronizacao causal.
- Review final: diff check, clang-format, Semgrep C/security (0 findings) e
  detect-secrets limpos. Cppcheck nao selecionou arquivo de teste pelo hook
  configurado; isto nao foi tratado como gate verde de cppcheck.
- Build e CTest focados: target `ssa_qt_preference_lifecycle_tests` compilado;
  `1/1` passou em `0.64 s`. Nenhuma regra de producao, schema ou layout mudou.
- Publicacao separada: Bitbucket confirma `e338874` e `v0.9.12`; GitLab
  recusou o push por OAuth `invalid_grant` e continua pendente de renovacao de
  credencial. Nenhum sucesso externo e inferido para `origin`.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`.

Proxima atividade unica: fechar outro item local de determinismo ou
importacao/SQLite com evidencia causal, mantendo provas externas separadas.

## Auditoria do backlog legado - 2026-07-19

- Um item obsoleto foi identificado e corrigido: o texto antigo de
  `TYPESCALE-POINTSIZE` ainda listava `AppTextField` e `AppCheckBox` como
  pendentes, embora ambos ja estejam migrados e testados localmente.
- `DERIVADAS-SYNC-COMPLETE` continua uma decisao de produto sem contrato para
  precedencia, multiparent, ciclos, orfaos e remocao de arestas; nao foi
  alterado por inferencia.
- FTS5, LIMIT/OFFSET tipado, `SELECT *`, Windows/UNC, PowerShell e DMG seguem
  deferidos ou externos com evidencia. O legado `0.0/100` e placeholder sem
  denominador ativo, nao credito executavel.
- Resultado: um texto stale removido, zero regressao funcional e contadores
  preservados: plano original `99.0/100`, divida nova P0 `14/14 = 100.0%`,
  backlog legado `N/A`.

Proxima atividade unica: atacar uma pendencia local de alto impacto ou
executar Windows/UNC real quando o host estiver disponivel.

## Fechamento do gate SQLite apos filtro do dirty ledger - 2026-07-19

- **ENTREGUE localmente**: a suite CTest dev sequencial foi executada apos o
  patch de producao em `SqliteSsaImportWriter`.
- Resultado real: `621/621` testes passaram, `0` falhas, em `68.12 s`.
  Importacao por blocos, rescan, derivadas, filtros e integridade SQLite
  permaneceram verdes.
- Estado separado: o gate rodou com HEAD `56b125e`; depois o report foi
  commitado em `a06219c`. Working tree continua dirty somente por artefatos
  locais preexistentes.
- Contadores sem inflacao: plano original `99.0/100`; divida nova P0
  `14/14 = 100.0%`; backlog legado `N/A`; fila operacional local `6/8 =
  75.0%`. Windows/UNC e DMG continuam provas externas.

Proxima atividade unica: selecionar um corte local de alto impacto em
importacao/SQLite ou executar a prova externa Windows/UNC quando a plataforma
estiver disponivel.

## Normalizacao SQLite filtrada pelo dirty ledger - 2026-07-19

- **ENTREGUE localmente**: `normalizeExistingSsaNumbers` agora le somente as
  linhas que satisfazem o mesmo predicado do indice parcial
  `idx_ssa_table_import_dirty_canonical`. Linhas canonicas nao entram no scan
  de migracao quando o banco possui poucos registros legados.
- Medicao anterior do harness existente, 30 amostras e 250000 linhas:
  reabertura canonica p50/p95 `2.10/3.49 ms`; legacy p50/p95
  `2.03/3.81 ms` na fase idempotente. Na primeira passada, canonical
  p50/p95 `1.05/1.52 s` e legacy `1.99/3.34 s`, com RSS adicional legacy
  p95 de aproximadamente `104 MB`. O custo e de migracao unica; nenhum
  refactor especulativo foi aplicado alem do filtro seguro.
- Review automatico: diff check, clang-format, cppcheck, Semgrep C/security
  (11 regras, zero findings) e detect-secrets limpos.
- Validacao: writer SQLite/importacao `7/7` em `0.31 s`; benchmark smokes
  `2/2` em `0.15 s`; nenhuma mudanca de schema ou contrato de consolidacao.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `14/14 = 100.0%` no P0; backlog legado `N/A`; fila operacional local
  permanece `6/8 = 75.0%`.

Proxima atividade unica: medir o proximo gargalo local de importacao/SQLite
antes de qualquer nova mudanca estrutural.

## Falha no segundo bloco de importacao externa - 2026-07-19

- **ENTREGUE localmente**: o contrato de importacao externa agora cobre a
  falha de uma planilha invalida no segundo bloco de 64. O primeiro bloco
  permanece commitado no SQLite e em `processadas`; a fonte invalida continua
  no diretorio externo para retry.
- Evidencia: `64` insercoes, `64` fontes consolidadas, `65` arquivos
  descobertos, diagnostico `batch=2 file=invalid_second_block.xlsx` e
  `PRAGMA integrity_check=ok`.
- O comportamento existente nao foi alterado neste slice; foi adicionada uma
  prova Catch2 do contrato incremental. Review estatico final limpo.
- RED inicial foi uma assercao no campo errado (`message` em vez de
  `diagnostic`); corrigida e revalidada. CTest focal passou `5/5` em `0.96 s`.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `14/14 = 100.0%` no P0; backlog legado `N/A`; fila operacional local
  permanece `6/8 = 75.0%`.

Proxima atividade unica: selecionar a proxima pendencia local de confiabilidade
SQLite/importacao, preservando o contrato de blocos e as provas externas separadas.

## Checkpoint causal do mapper de importacao - 2026-07-19

- **ENTREGUE localmente**: `SsaSpreadsheetMapper` aceita um checkpoint opcional
  apos a primeira linha mapeada. O fluxo normal continua chamando a sobrecarga
  sem callback; nenhuma regra de importacao, schema ou layout mudou.
- O teste de cancelamento deixou de depender de `QThread::msleep(5)`. Ele agora
  bloqueia no checkpoint real, pede `stop_token` e libera o worker por
  `stop_callback`, provando cancelamento durante o mapeamento e reuso do banco.
- Review automatico final: diff check, clang-format, cppcheck, Semgrep C/security
  (11 regras, zero findings) e detect-secrets limpos. O review inicial encontrou
  somente formatacao, corrigida antes do build.
- Build: target `ssa_integration_tests` passou. CTest focal de importacao,
  lote, rescan e cancelamento passou `5/5` em `0.64 s`.
- O comando inicial com regex `ssa_integration_tests` nao encontrou um CTest
  desse nome; a matriz registra casos Catch2 individuais. A execucao correta foi
  feita pelos nomes reais e o comando incorreto nao foi contado como teste.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `14/14 = 100.0%` no P0; backlog legado `N/A`; fila operacional local
  permanece `6/8 = 75.0%`, com Windows/UNC e DMG externos separados.

Proxima atividade unica: executar a proxima pendencia local de confiabilidade
SQLite/importacao, sem reabrir o limite de 64 ja fechado.

## TypeScale dos controles de entrada - 2026-07-19

- **ENTREGUE localmente**: `AppTextField` e `AppCheckBox` agora definem uma
  fonte unica por familia e `Theme.fontPointSizeBody`, sem combinar
  `pointSize` e `pixelSize` no mesmo controle.
- O checkbox reutiliza a fonte do controle no `contentItem`; o smoke cobre
  fonte, content item e fit na altura real. O helper do teste usa
  `availableHeight` quando valido e `height` como fallback para controles que
  nao expoem essa propriedade.
- Review final: qmlformat, qmllint, clang-format, Semgrep C/security e
  detect-secrets sem findings. REDs do smoke foram corrigidos com diagnostico
  causal; nenhum sleep foi adicionado.
- Validacao: `ssa_qml_theme_gallery_tests` `1/1` em `0.73 s`; smokes de popup
  e layout `4/4` em `1.81 s`; `all_qmllint` passou.
- `ActionButton`, `AppComboBox` e `AppSpinBox` permanecem cobertos. Ainda
  faltam outros consumidores TypeScale e provas HiDPI reais; nenhum credito
  externo e inferido.

Proxima atividade unica: selecionar o proximo consumidor QML parcial ou
retomar a fila local de confiabilidade, mantendo Windows/UNC e DMG externos.

## Release de codigo v0.9.12 - 2026-07-19

- **ENTREGUE**: `CMakeLists.txt` agora declara `PROJECT_VERSION 0.9.12`.
  `v0.9.12` nao existia em `origin` nem `bitbucket`; `0.9.13` nao foi usado.
- **ENTREGUE**: refresh SAM preserva `sqlite_busy_wait_ms` ate o writer SQLite
  e rejeita valores invalidos antes do processo externo.
- **ENTREGUE**: teste de workflow espera o terminal antes do rescan seguinte;
  `ssa_qt_workflow_runner_tests` e `ssa_qt_sam_refresh_tests` passaram `2/2`
  em `7.57 s`.
- Build `dev` e `all_qmllint` passaram. CTest dev passou `620/620` em
  `81.07 s`. O script canonico tambem concluiu build release e CTest release
  `620/620` em `60.45 s`.
- Packaging: `macdeployqt` concluiu, mas `hdiutil` falhou com
  `Dispositivo nao configurado`; o cleanup removeu o staging. `build/release`
  existe e foi validado; nenhum ZIP/DMG 0.9.12 e declarado.
- Review final: diff check, clang-format, cppcheck, Semgrep C/security,
  detect-secrets e hooks staged sem findings.
- Commit `e2b9c28` e tag anotada `v0.9.12` publicados e confirmados em
  `origin/master`, `origin/v0.9.12`, `bitbucket/master` e
  `bitbucket/v0.9.12`.

Working tree segue dirty somente por artefatos locais preexistentes fora da
fatia. Proxima atividade unica: resolver o bloqueio de DMG em host macOS
configurado ou seguir para a proxima divida local; nao contar DMG como entregue.

## Parametros de execucao no fluxo de derivadas - 2026-07-19

- **ENTREGUE localmente**: `ImportDerivationsRequest` agora carrega o mesmo
  contrato tipado de execucao usado pelo importador externo.
- **ENTREGUE localmente**: ViewModel e Runner propagam `rows_per_chunk` e
  `sqlite_busy_wait_ms` ao fluxo de derivadas; o port valida os limites antes
  de ler qualquer fonte e usa o busy wait configurado na escrita SQLite.
- `rows_per_chunk` continua sendo o tamanho de lote do leitor XLSX externo;
  o merger de derivadas preserva seu estado entre fontes e nao finge uma
  particionacao de arestas que ainda nao existe nesse fluxo.
- Provas: teste de dispatch confirma `321` e `125 ms`; teste rejeita opcoes
  invalidas antes da leitura; CTest focado `22/22` em `10.36 s`; suite
  completa `620/620` em `81.22 s`.
- Review final do codigo: diff check, clang-format, cppcheck, Semgrep
  C/security e detect-secrets sem findings. Nenhum schema de dados, menu ou
  layout foi alterado.
- Estado desta fatia: commit `f7ae4ab` publicado em `origin/master` e
  `bitbucket/master`; os dois refs conferem. Contadores permanecem plano original
  `99.0/100`, divida nova P0 `14/14 = 100.0%`, backlog legado `N/A`.

Working tree segue dirty somente por artefatos locais preexistentes fora da
fatia. Proxima atividade unica: selecionar a proxima pendencia local de alto
impacto; SAM refresh e Windows/UNC continuam separados.

## Parametros de execucao de importacao ligados ao workflow - 2026-07-19

- **ENTREGUE localmente**: `WorkflowCommandViewModel` aplica e persiste os
  parametros `rows_per_chunk` e `sqlite_busy_wait_ms` do schema 14, com
  limites e granularidade validados antes de criar o request.
- **ENTREGUE localmente**: `WorkflowCommandRunner` propaga os parametros para
  importacao externa e reescaneamento. O SQLite continua usando as opcoes
  tipadas existentes; nao houve mudanca de schema de dados.
- **ENTREGUE localmente**: Preferencias agora exibem os dois parametros com
  controles limitados a 1..1000 linhas e 0..3000 ms em passos de 5 ms.
- Review final do diff: diff check, clang-format, cppcheck, Semgrep
  C/security, detect-secrets e qmlformat sem findings.
- Validacao local: build de `ssa_qt_presentation_tests` e `all_qmllint`; CTest
  focado `ssa_qt_presentation_tests` + `ssa_qml_layout_smoke_1180x760`, 2/2 em
  `10.46 s`, e suite completa `619/619` em `72.05 s`. O teste novo prova os
  valores em importacao e rescan.
- Contadores: plano original `99.0/100`; divida nova P0 `14/14 = 100.0%`;
  backlog legado `N/A`; fila operacional `6/8 = 75.0%` antes da prova
  Windows/UNC.

Estado apos publicacao: commits `0c28720` e `f1f1232`; `HEAD`,
`origin/master` e `bitbucket/master` estao no hash `f1f12324d8d1f0f5c04a08fb737d0c7723687cbc`.
Working tree segue dirty somente por arquivos locais preexistentes. A prova
Windows/UNC continua dependencia externa.

## Importacao externa em blocos e normalizacao de desvios - 2026-07-19

- **ENTREGUE e commitado**: selecoes externas com mais de 64 arquivos nao
  sao mais rejeitadas. O C++ divide o trabalho em blocos sequenciais de ate
  64, valida cada bloco, cria staging atomico e executa a transacao SQLite e o
  journal do bloco antes de seguir para o proximo.
- Prova ponta a ponta: 65 XLSX externos em 2 blocos, 65 insercoes no SQLite,
  65 arquivos em `processadas`, sem falha, teste focal `1/1` em `0.40 s`.
  O stager isolado tambem passou `1/1` em `0.34 s`.
- **ENTREGUE e commitado**: `numero_desvios` aceita inteiro puro,
  `Desvio #N` com espacos, `sem desvio`/`sem desvios` e descarta texto nao
  numerico opcional sem abortar a planilha. O teste inclui os tres casos e
  passou junto com o fluxo externo.
- **ENTREGUE e commitado**: o slice de preferencias schema 14 foi fechado.
  Valores `import_execution` ausentes ou de tipo invalido mantem os defaults;
  migracao schema 12 e persistencia schema 14 passaram.
- Review final do diff: `git diff --check`, clang-format, cppcheck,
  Semgrep C/security (2 regras, 0 findings) e detect-secrets passaram.
  Achados corrigidos durante o ciclo: formatacao, parametro por valor,
  assinatura/constante do lote e default de busy wait ausente.
- Suite completa sequencial: `619/619` em `70.29 s`. Nao houve timeout
  contabilizado como sucesso.
- Estado apos publicacao: branch `master`, HEAD `8955a6f`; `origin/master` e
  `bitbucket/master` confirmados no mesmo hash. Working tree continua dirty
  somente por arquivos locais preexistentes fora do slice; nenhuma prova
  externa foi presumida.
- Contadores: plano original `99.0/100`; divida nova P0 permanece
  `14/14 = 100.0%`, com esta regressao operacional fechada fora do denominador
  historico; backlog legado `N/A`; fila operacional local `6/8 = 75.0%`, com
  Windows/UNC real ainda sem credito.

Proxima atividade unica: iniciar a proxima pendencia local de alto impacto,
mantendo Windows/UNC como prova externa separada.

## Corpus atual no binario recem-compilado - 2026-07-19

- **ENTREGUE**: a copia descartavel do corpus atual foi processada pelo CLI
  recem-compilado, sem tocar `docs_entrada` do repositorio.
- Resultado real: `files=1692`, `rows=458864`, `inserted=96479`,
  `updated=362385`, `unchanged=1241540`, `skipped=256115`,
  `duplicates=1603953`, `conflicts=0`, `invalid_rows=0`,
  `invalid_number=0`, `invalid_description=0`, `invalid_date=0`,
  `failed=0`, `legacy_xls=135`, `unsupported=2`.
- SQLite descartavel passou `PRAGMA integrity_check=ok` e terminou com
  `COUNT(*)=96479`. Esta e a prova direta do fluxo completo apos os dois
  slices de importacao; nao depende do clone anterior.
- Estado Git: branch `master`, HEAD `4052c2a`; `origin/master` e
  `bitbucket/master` confirmados no mesmo commit. Working tree continua dirty
  somente por arquivos locais preexistentes nao relacionados ao slice.
- Contadores: plano original `99.0/100`; divida nova `14/14 = 100.0%` no P0;
  backlog legado `N/A`; fila operacional `5/8 = 62.5%` por provas externas.

Proxima atividade unica: selecionar outra pendencia local de alto impacto ou
executar a prova Windows/UNC real.

## Diagnostico por arquivo no importador - 2026-07-19

- **ENTREGUE**: `ImportFileResult` agora preserva por arquivo os contadores de
  `invalid_number`, `invalid_description` e `invalid_date`. A rejeicao de full
  rescan tambem informa `file=<nome>` e os tres contadores na mensagem publica.
- RED/GREEN: o caso de linha invalida passou a provar a origem
  `file=mixed.xlsx invalid_number=1`; os tres casos focados passaram `3/3` em
  `0.09 s`. Nao ha conteudo de celula sensivel na mensagem.
- Review inicial encontrou somente quebra de clang-format; a correcao foi
  reaplicada e o review final de diff, clang-format, cppcheck, Semgrep C e
  detect-secrets terminou sem findings.
- CTest sequencial final passou `618/618` em `72.23 s`, incluindo importacao,
  SQLite, journal, filtros avancados, QML e benchmarks smoke.
- Nenhum schema, layout, menu ou regra de aceite foi alterado. Contadores:
  plano original `99.0/100`; divida nova `14/14 = 100.0%` no P0; legado
  `N/A`; fila operacional `5/8 = 62.5%` por provas externas.

Proxima atividade unica: selecionar outra pendencia local de alto impacto ou
executar a prova Windows/UNC real.

## Regressao de `Prazo Limite` fechada - 2026-07-19

- **ENTREGUE**: foi acrescentado um teste de workflow que semeia uma SSA ja
  existente, importa uma linha com `Prazo Limite= Dentro do Prazo` e
  `Data Limite=2026-07-31`, e verifica a atualizacao no mesmo SQLite.
- O teste prova que `Prazo Limite` vai para `status_execucao_prazo` textual,
  `Data Limite` vai para `data_limite`, o valor legado `prazo_limite` nao e
  sobrescrito e a importacao termina com `invalid_rows=0` e
  `invalid_number=0`. Uma planilha real com esse cabecalho tambem foi
  executada no binario atual: `38/38` linhas aceitas.
- RED inicial foi somente uma expectativa errada do teste (`data_limite` e
  armazenada como `YYYY-MM-DD`); o ajuste foi revisado e o GREEN passou `1/1`
  em `0.04 s`.
- CTest sequencial final passou `618/618` em `70.92 s`. Isto inclui a familia
  completa de importacao/SQLite e os testes de filtros avancados.
- Contadores permanecem: plano original `99.0/100`; divida nova `14/14 =
  100.0%` para o P0 de importacao; backlog legado `N/A`; fila operacional
  `5/8 = 62.5%` por provas externas ainda sem credito.
- O erro `invalid_number=994` do print nao foi reproduzido no binario atual;
  a evidencia anterior de corpus integral permanece `invalid_number=0`. Nao
  ha alteracao de schema nem de regra de importacao nesta rodada, somente a
  prova de regressao.

Proxima atividade unica: continuar uma pendencia local de alto impacto ou
executar a prova Windows/UNC real; nao reabrir o mapeamento ja validado.

## Importacao integral do corpus corrigida - 2026-07-19

- **ENTREGUE**: o importador C++ concluiu o rescan isolado de 1692 XLSX. O
  resultado foi `rows=458864`, `invalid_rows=0`, `invalid_number=0`,
  `invalid_description=0`, `invalid_date=0`, `failed=0`.
- Foram corrigidos quatro formatos reais sem abrir o contrato geral: `Prazo
  Limite` e status textual, rotulos `Reschedule #N`/`Reprogramacao #N`,
  relatorios auxiliares de derivadas/relacoes e export bruto SAM. Linhas
  historicas incompletas de `Todas as SSAs` sao ignoradas apenas nesse perfil;
  relatorios normais continuam fail-closed.
- Evidencia SQLite no clone `/private/tmp/ssa_import_validation_19/ssas.db`:
  `PRAGMA integrity_check` retornou `ok`, `COUNT(*)=96479`, sem schema novo.
  O mesmo clone registrou `inserted=96479`, `updated=362385`,
  `unchanged=1241540`, `duplicates=1603953`, `conflicts=0`.
- Testes desta rodada: 5/5 casos focados de mapeamento, build dos targets
  `ssa_integration_tests` e `ssa_consulta_rapida_cli`, e rescan integral com
  aproximadamente 12 minutos observados. Review imediato: diff check,
  clang-format, Semgrep C/security e detect-secrets, todos sem findings.
- Contadores atuais: plano original `99.0/100`; divida nova `14/14 = 100.0%`
  para o P0 de importacao reproduzido; backlog legado `N/A` sem denominador;
  fila operacional `5/8 = 62.5%`, pois Windows/UNC real e outras provas
  externas continuam sem credito local.
- Risco residual: o corpus foi validado em clone macOS; nao e prova de
  Windows/UNC, SAM dedicado real ou todos os arquivos futuros. Nenhuma fonte
  de producao foi movida nesta validacao.
- Fechamento: CTest final passou `617/617` em `67.61 s` apos o ajuste de
  expectativa do teste incremental. O codigo esta em `5e3de3b`; o fechamento
  documental esta publicado no Bitbucket; `bitbucket/master` contem este
  fechamento. `origin/master` permanece em `428302d` por OAuth GitLab
  `invalid_grant`, sem alegacao de sincronizacao.

Proxima atividade unica: iniciar a prova Windows/UNC real ou selecionar outro
item externo, sem reabrir este P0 ja aceito.

## Reconciliacao ativa - 2026-07-19

- HEAD publicado: `874e31b` em `master`, `origin/master` e
  `bitbucket/master`. O slice corrige apenas a regressao visual dos botoes:
  `ActionButton` usa pixel size novamente e os botoes `Importar XLSX` e
  `Preferencias` usam `Theme.fontSizeLabel`.
- Validacao desta rodada: RED de fonte falhou como esperado; GREEN
  `ssa_qml_theme_gallery_tests` `1/1` em `0.70 s`; smoke da janela principal
  `ssa_qml_layout_smoke_1180x760` `1/1` em `3.95 s`; `all_qmllint` e hook
  staged passaram. Nenhum menu ou fluxo de banco foi alterado.
- Fila ativa: [IMPORT-WINDOWS-UNC-EXTERNAL] e provas de plataforma. O antigo
  [IMPORT-CORPUS-INVALID-NUMBER] foi resolvido e mantem a evidencia acima.
- Itens de filtros e distinct foram retirados da fila ativa: `!STE` significa
  not-contains e `!=STE` significa diferente exato; distinct remove somente o
  self-filter e aplica os demais filtros avancados. O legado fica `N/A`, sem
  denominador ativo inventado. Plano original `99.0/100`; divida nova
  `13/14 = 92.9%`.

Ultima verificacao local: 2026-07-18

## Gate de estabilizacao para v0.9.11 - 2026-07-18

- CMake `dev` reconfigurou e build canonico passou. O unico warning foi a
  deprecacao preexistente no source cache de miniz, fora do diff e sem mudanca
  de comportamento.
- CTest sequencial completo passou `602/602` em `64.93 s`, incluindo os
  checks de versao GUI/CLI `0.9.11`, importacao, SQLite, derivadas, QML,
  memoria e benchmarks smoke. Nenhum timeout foi aceito como sucesso.
- Release security: Semgrep completo passou `24` regras em `512` arquivos;
  Gitleaks escaneou `1.43 GB` sem segredo; TruffleHog terminou sem segredo
  verificado ou desconhecido. Os scanners staged dos dois commits tambem
  passaram.
- A tag anotada `v0.9.11` marca o gate de release `84462d4`. Bitbucket
  confirmou `v0.9.11^{}` em `84462d4` e `master` em `6a0bfa4`, que registra a
  publicacao do gate. GitLab `origin` recusou push por OAuth `invalid_grant`;
  isto permanece dependencia externa, nao sucesso alegado.
- Contadores nao mudam: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder; fila operacional
  `5/8 = 62.5%`. Estabilidade de release nao elimina pendencias de produto ou
  validacao em plataforma real.

## Recheck pos-tag v0.9.11 - 2026-07-19

- `master` esta em `03d71dad`, doze commits apos a tag anotada `v0.9.11` em
  `84462d4`. A tag ja existe nos dois remotos e nao foi movida ou recriada;
  uma proxima publicacao precisa de versao e tag distintas.
- O build canonico `dev` passou. O Ninja repetiu `premature end of file;
  recovering`, ruido do cache local que nao recebe credito como validacao.
- CTest sequencial atual passou `609/609` em `72.84 s`, inclusive os oito
  nomes do log historico com falha: analytics, derivadas, full rescan e Qt
  presentation. O log de `8/564` nao reproduz neste HEAD e nao e bloqueador
  ativo.
- Semgrep passou `24` regras em `512` arquivos; Gitleaks passou `714` commits;
  TruffleHog no historico Git terminou com zero segredo verificado ou
  desconhecido. Um scan filesystem separado terminou `183`, com exemplos em
  `.deepsec` local, XLSX historicos e erros de leitura de binarios; ele nao e
  registrado como gate verde nem como segredo de produto.
- Contadores permanecem: plano `99.0/100`, divida `13/14 = 92.9%`, legado
  `0.0/100` placeholder e fila operacional `5/8 = 62.5%`.

## Contraste runtime do setor rapido - 2026-07-19

- [RESOLVED-LOCAL] O Label `Setor:` de `PagerQuickFilters` usava
  `Theme.accent` direto sobre o `Theme.surface` declarado por `SearchAndPager`.
  O RED runtime encontrou contraste abaixo de AA em 17 das 39 paletas, de
  `2.23:1` a `4.21:1` nos casos que falharam.
- O patch de producao e uma unica cor contextual:
  `Theme.readableText(Theme.surface, Theme.accent)`. Ele preserva accent onde
  ja atende AA e seleciona texto legivel nos demais temas, sem mudar geometria,
  handlers, paletas ou tokens globais.
- O contrato instancia `PagerQuickFilters` real sob `Theme.surface`, le a cor
  resolvida do Label e percorre exatamente as 39 chaves de `Theme.palettes`.
  O primeiro review encontrou P1 de proxy sintetico e P2 de conjunto incompleto;
  ambos foram corrigidos antes do GREEN. Review Terra ultra final: `SEM FINDINGS`.
- Validacao local: diff, qmlformat, qmllint, clang-format, Semgrep QML (5
  regras), Semgrep C/security (2 regras) e detect-secrets passaram.
  `ssa_qml_advanced_popup_tests` GREEN `1/1` em `1.99 s`; `all_qmllint`
  passou. O warning Ninja de cache nao conta como validacao adicional.
- [PARTIAL-LOCAL] `QML-AA-BINDING-SMOKE` agora cobre este consumidor runtime;
  os outros sete consumidores permanecem pendentes de smokes dedicados.
  Contadores sem inflacao: plano `99.0/100`, divida `13/14 = 92.9%`, legado
  `0.0/100` e fila `5/8 = 62.5%`.

## Sincronizacao remota restaurada - 2026-07-18

- `origin/master` e `bitbucket/master` foram confirmados ate `09cc0c4`, que
  publica o contrato executavel Windows/UNC. A tag anotada
  `v0.9.11^{}` tambem foi confirmada em `84462d4` nos dois remotos.
- Os registros anteriores de OAuth `invalid_grant` permanecem historicos para
  auditoria, mas nao bloqueiam a publicacao atual.

## Recovery de selecao externa apos journal - 2026-07-18

- [IMPLEMENTED-LOCAL] [IMPORT-EXTERNAL-JOURNAL-REPLAY] Uma selecao externa
  distinta podia ser staged e descartada quando a chamada encontrava um
  journal de consolidacao anterior e o retomava com sucesso. O retorno era
  sucesso de recovery, mas o lote selecionado nao chegava ao SQLite nem a
  `processadas`.
- O workflow agora compara apenas candidatos com o mesmo nome de origem ao
  snapshot staged pendente. A igualdade usa tamanho e bytes completos,
  observa cancelamento e falha fechada em erro de I/O. A copia que representa
  o replay e removida; os demais snapshots ja staged seguem para importacao
  sem segundo copy ou restage.
- Os contratos distinguem tres casos: arquivo externo distinto continua apos
  recovery; o mesmo snapshot externo nao repete nem gera `duplicate_conflict`;
  e arquivo com o mesmo nome, mas bytes alterados, continua como lote novo.
  Todos exigem journal vazio e `PRAGMA integrity_check = ok`.
- Validacao local: RED do replay falhou `1/1` com `duplicate_conflict`; GREEN
  focal passou `7/7` em `0.51 s`; familia importacao/SQLite passou `196/196`
  em `7.60 s`. `git diff --check`, clang-format, cppcheck, Semgrep (`11`
  regras, zero finding) e detect-secrets passaram. clang-tidy nao mostrou
  warning novo; os cinco avisos restantes sao baseline do lock/construtor.
  Review Terra ultra final: `SEM FINDINGS`.
- O target `ssa_integration_tests` ligou com sucesso. O Ninja repetiu
  `premature end of file; recovering`; isto continua ruido do cache de build,
  sem credito adicional de validacao e sem refactor fora deste slice.
- Sem schema, layout ou API publica nova. Contadores sem inflacao: plano
  original `99.0/100`; divida nova `13/14 = 92.9%`; backlog legado `0.0/100`
  placeholder; fila operacional `5/8 = 62.5%`.

## Prazo SQLite configuravel no importador SAM - 2026-07-18

- [IMPLEMENTED-LOCAL] [SAM-SQLITE-BUSY-WAIT] `SamImportRequest` agora recebe
  `sqliteBusyWait`, com o default ja usado por `ImportExecutionOptions` de
  3000 ms. Antes, SAM fixava o prazo durante o recovery e descartava a
  configuracao ao iniciar a escrita.
- A faixa e o passo existentes sao validados antes de staging ou locks. A mesma
  opcao segue para a retomada do journal e para a escrita do lote. O refresh
  atual continua no default; expor configuracao de usuario e outro slice, sem
  misturar GUI, schema ou confiabilidade de importacao.
- RED: 1 ms era aceito e 0 ms ainda aguardava lock. GREEN: tres contratos
  causais passaram `3/3` em `0.61 s`: rejeicao antes de staging, escrita
  bloqueada e recovery de journal bloqueado. A familia importacao/SQLite
  passou `207/207` em `65.19 s`, com fonte, journal e integridade preservados
  antes do retry bem-sucedido.
- `git diff --check`, clang-format, cppcheck, Semgrep (11 regras, zero
  finding) e detect-secrets passaram. clang-tidy nao trouxe warning novo; os
  cinco avisos sao baseline. Review Terra ultra final: `SEM FINDINGS`.
- O target de integracao ligou, mas Ninja repetiu `premature end of file;
  recovering`; isto e ruido de cache e nao recebe credito de validacao.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder; fila operacional
  `5/8 = 62.5%`.

## TypeScale em controles compartilhados - 2026-07-18

- [PARTIAL-LOCAL] [TYPESCALE-POINTSIZE] O primeiro corte troca somente
  `ActionButton`, `AppComboBox`, seu delegate e `AppSpinBox` para o novo
  `Theme.fontPointSizeBody` de 9 pt. `Theme.controlHeight` continua minimo;
  a altura implicita cresce apenas quando o conteudo exige.
- O contrato QML instancia os tres controles com `Agypq`, abre o popup e exige
  `QFont.pointSizeF() > 0`, ausencia de `pixelSize` e area disponivel para o
  contentItem. Em 1.5x, ele tambem prova que o delegate herda o novo tamanho e
  continua sem clipping.
- RED final falhou na fonte em pixels. GREEN: `ssa_qml_theme_gallery_tests`
  passou `1/1` em `0.79 s`, incluindo 12 paletas em 960 e 720 px. Capturas
  offscreen de `ayu-light` e `flexoki-dark` foram inspecionadas sem clipping
  ou desalinhamento observavel.
- Formato, qmllint, Semgrep QML (5 regras, zero finding), Semgrep C (2 regras,
  zero finding) e detect-secrets passaram. O hook QML original nao podia
  escrever em `~/.semgrep` no sandbox; a mesma policy passou com `HOME` em
  `/private/tmp`. Review Terra ultra encontrou P2 no delegate 1.5x, corrigido;
  re-review final `SEM FINDINGS`.
- Nao e migracao global: AppTextField, AppCheckBox, filtros, cards e os demais
  QML continuam em pixel ou precisam de contrato proprio. Falta validar fonte
  grande em macOS, Windows e Linux reais. O warning Ninja de cache nao recebe
  credito de validacao.
- Contadores sem inflacao: plano `99.0/100`, divida `13/14 = 92.9%`, legado
  `0.0/100` placeholder e fila `5/8 = 62.5%`.

Proxima atividade unica: selecionar a maior pendencia local antiga com
evidencia suficiente, sem alegar que o TypeScale parcial conclui os 36 QML.

## Contrato externo Windows/UNC preparado - 2026-07-18

- [IMPLEMENTED-LOCAL] O CTest `ssa_windows_unc_import_contract` esta pronto
  para Windows real e share SMB gravavel. Ele fica fora da descoberta normal
  (`TEST_SPEC "~[windows-unc]"`) e so e registrado quando
  `SSA_ENABLE_WINDOWS_UNC_CONTRACT=ON` e
  `SSA_WINDOWS_UNC_TEST_ROOT` foi definido durante a configuracao. Ativar sem
  root falha no CMake de modo explicito; com a opcao desligada, o CMake apenas
  informa que o contrato externo esta desabilitado.
- O caso `[windows-unc]` rejeita namespaces locais `//?/` e `//./`, exige
  servidor e share, cria somente um filho temporario owned com segmento
  Unicode, executa dois full rescans no corpus e DB do share, valida
  `PRAGMA integrity_check`, linha publicada e move para `processadas`. Entre
  os rescans ele segura o `.ssa_import.lock` do corpus e exige
  `import_already_running` com a fonte preservada. Isto prova contencao na
  mesma maquina/share, nao entre hosts SMB.
- As fixtures XLSX agora passam caminhos por `qt::toUtf8()` ao miniz, inclusive
  padding e workbook multi-sheet. O backend miniz MSVC converte UTF-8 para
  wide; o teste deixa de depender de `std::filesystem::path::string()` e pode
  realmente atingir o filho Unicode.
- Validacao local: diagnostico e implementacao Terra ultra; review inicial
  encontrou dois P1 e dois P2 (registro ausente, namespace local, Unicode e
  RAII), todos corrigidos; re-review final `SEM FINDINGS`. `git diff --check`,
  clang-format, Semgrep (2 regras, 0 finding) e detect-secrets passaram. CMake
  `dev` e `ssa_integration_tests` compilaram; CTest focal de rescan/lock
  passou `5/5` em `0.16 s`, e o gate de paths Unicode/multi-sheet passou
  `4/4` em `0.36 s`. `ctest -N -R '^ssa_windows_unc_import_contract$'`
  retornou zero no macOS, como esperado: este resultado nao e prova Windows.
- O Ninja emitiu `premature end of file; recovering` e refez o target durante
  os builds. O link terminou com sucesso, mas o aviso de cache de build nao e
  tratado como validacao adicional nem como defeito de importacao provado.
- [PUBLISHED] O commit `09cc0c4` foi publicado em `origin/master` e
  `bitbucket/master`; os dois refs e o HEAD local foram conferidos no mesmo
  SHA, sem divergencia. O hook staged passou clang-format, cmake-format,
  Gitleaks, detect-secrets e TruffleHog.
- Execucao externa ainda pendente, sem credito: Windows 11 real, por exemplo
  PowerShell `$env:SSA_WINDOWS_UNC_TEST_ROOT='\\server\share'; cmake --preset dev
  -DSSA_ENABLE_WINDOWS_UNC_CONTRACT=ON; cmake --build --preset dev --target
  ssa_integration_tests; ctest --preset dev -R
  '^ssa_windows_unc_import_contract$' --output-on-failure`. O comando deve
  registrar versao Windows/SMB, share, resultado e erros Win32. Corrida entre
  hosts, reparse/junction, crash/recovery, troca TOCTOU e exportacao real de
  grafo seguem fora deste contrato.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100`; fila operacional `5/8 = 62.5%`.
  O aceite de `IMPORT-STAGER-HUB` continua externo.

Proxima atividade unica: executar `ssa_windows_unc_import_contract` em Windows
11 com share UNC gravavel e registrar a evidencia de plataforma antes de
considerar o ultimo item de importacao aceito.

## Contraste AA contextual QML - 2026-07-18

- [RESOLVED-LOCAL] [THEME-PY-AA] `Theme.readableText(background, preferred)`
  preserva a cor semantica preferida somente quando ela ja atende WCAG AA
  `4.5:1`; senao tenta os candidatos existentes e escolhe preto ou branco
  quando necessario. As paletas `*py` continuam importadas ipsis litteris.
- Os foregrounds de combo, botoes, tabs, atalhos, seletor de tema, tabela,
  analytics e Sobre agora usam o contexto efetivo. O link do grafico tambem
  recalcula contra `surface` no hover, em vez de assumir `panel`.
- O RED/GREEN percorre 39 paletas (26 nativas e 13 `*py`) e 37 pares de estado
  contextualizados. O CTest focal passou `1/1` em `2.30 s`; o fechamento QML
  passou `5/5` em `6.49 s` (popup, analytics, janela analytics, galeria e
  Sobre). `all_qmllint`, qmlformat, clang-format, Semgrep e detect-secrets
  passaram. cppcheck nao seleciona arquivo de teste e nao houve C++ de
  producao neste slice.
- Review Terra ultra encontrou dois P2 reais: contraste do hover do link e
  restauracao incorreta do singleton de tema em falha. Ambos foram corrigidos;
  re-review final: `SEM FINDINGS`. P3 residual: o contrato testa a funcao e
  os pares declarados, mas nao instancia os oito bindings de consumidores.
- A migracao `TYPESCALE-POINTSIZE` permanece pendente: ha 100 usos de pixel
  em 36 QML, varios com altura fixa. Troca mecanica alteraria densidade e pode
  causar clipping; exige slice proprio e validacao macOS/Windows/Linux real.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder; fila operacional
  `5/8 = 62.5%`. Este fechamento e hardening adicional fora dos denominadores.

## Recheck UX-GRID-ALIGN - 2026-07-18

- A reproducao offscreen atual em `1580x940` nao reproduziu o desalinhamento
  reportado: Macro e Reprogramacoes mostram baseline, padding e altura visual
  coerentes com os cards de texto adjacentes. Nenhum QML foi alterado.
- O CTest `ssa_qml_advanced_popup_tests` passou `1/1` em `1.58 s`. A lacuna
  restante e apenas cobertura automatica que compare as tres geometrias no
  mesmo `Flow`. O item exige reproducer no monitor afetado ou contrato
  geometrico antes de qualquer mudanca de layout.

## Analytics atomico na importacao incremental - 2026-07-18

- `44411da` adiciona um contrato de workflow que injeta schema invalido em
  `activity_analytics_point`. A falha e identificada como analytics, retorna
  `Failed` e mantem fonte, SSA anterior, journal e tabelas analytics sem
  publicacao parcial. Isto prova rollback do mesmo commit SQLite, nao apenas
  uma falha generica anterior.
- O target manual real `run_activity_analytics_benchmark_250k` agora percorre
  `rescan -> finishWithAnalytics`: base de 250000 linhas, no-op com o mesmo
  XLSX fisico restaurado e delta de uma linha. A rodada validada mediu base
  `12239.400 ms`, no-op `10338.718 ms`, delta `2514.052 ms`; contrato
  `250000 -> 250000 -> 250001`, seis snapshots, nove pontos e agregado SPG
  `250001`. O pico adicional de RSS foi `121978880` bytes, abaixo de 256 MiB.
- O gate focado passou `28/28` em `14.67 s`; o benchmark manual passou sem
  limite temporal artificial. Formatacao, cppcheck, Semgrep e detect-secrets
  passaram; clang-tidy saiu zero sem finding novo, mas ainda imprime avisos
  preexistentes de Catch2 e do arquivo de teste.
- Estado separado: implementado e validado localmente no commit `44411da`;
  Bitbucket confirmou `master` em `44411da`; GitLab `origin` recusou push por
  OAuth `invalid_grant`, dependencia externa sem publicacao alegada.
- Diagnostico Terra ultra mapeou import writer, Derivadas, Maintenance e a
  publicacao do rescan por backup. Um ledger seguro seria sidecar no mesmo DB,
  com triggers para DML externo, bootstrap fail-closed e copia junto com o DB
  temporario; `capture` ainda teria de executar para data e integridade.
- Nenhum schema foi aprovado: o fingerprint isolado historico de 250 mil
  linhas mede `239.838 ms`, cerca de `2.32%` do no-op real de `10338.718 ms`.
  Triggers por linha, bootstrap legado e contratos de rollback/publicacao
  ainda nao foram medidos. O ganho marginal nao justifica este risco agora.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder; fila operacional
  `5/8 = 62.5%`.

Proxima atividade unica: mapear a prova Windows/UNC real do ultimo item de
confiabilidade de importacao, sem alterar schema ou staging especulativamente.

## UX-NAV: cadeia de derivadas fixa durante navegacao - 2026-07-18

- Branch `master`; codigo no HEAD `08991b6`. A confirmacao externa ainda e
  pendente neste ponto do registro. GitLab `origin` segue bloqueado por OAuth
  `invalid_grant`, dependencia externa separada da validacao local.
- A selecao da tabela e a unica dona do snapshot da cadeia. `setRecord()` cria
  a geracao e carrega filhas diretas; navegar por relacao atualiza somente o
  registro exibido. Nova selecao, lookup externo e limpar detalhes invalidam
  o snapshot e resultados async antigos por ID/geracao.
- O carregamento de filhas e o de registro possuem lanes independentes. Cada
  lane conserva seu erro; `relationError` prioriza Record. Assim a conclusao
  de filhas nao apaga `SSA nao encontrada`, e a navegacao bem-sucedida nao
  apaga uma falha de filhas. Navigator e janela de grafo exibem erro antes de
  loading. O QML encaminha indice, nao SSA, preservando a linha correta quando
  uma cadeia contem a mesma SSA duas vezes.
- REDs adicionados: cadeia era reconstruida, filhas pendentes eram canceladas,
  indice duplicado era perdido, e os dois sentidos de erro concorrente. O
  primeiro review Terra ultra encontrou P1 de cancelamento de filhas e P2 de
  indice; o segundo encontrou P2 de erro global. Todos foram corrigidos;
  re-review final Terra ultra `SEM FINDINGS`.
- Gate local: `git diff --check`, clang-format, cppcheck, clang-tidy,
  qmlformat, qmllint, detect-secrets e Semgrep (`11` regras, zero finding)
  limpos. Build dos dois targets afetados; CTest
  `ssa_qt_presentation_tests` e `ssa_qml_advanced_popup_tests` passou `2/2`
  em `14.87 s`; `all_qmllint` passou. O hook do commit passou clang-format,
  qmlformat, qmllint, Semgrep QML, Gitleaks, detect-secrets e TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder e fila operacional
  `5/8 = 62.5%`. UX-NAV e hardening adicional fora desses denominadores.
- Diagnostico da sync completa de derivadas: C++ persiste apenas
  `ssa_table.derivada_de` e filhas diretas. A referencia externa usa
  procedencia, matriz, closure, resumo e sync runs. Antes de DDL ou fluxo novo
  faltam cinco politicas de produto: prioridade de fonte, multiparent, ciclos,
  orfaos e desativacao de arestas ausentes. Nenhuma mudanca de schema foi feita.

Proxima atividade unica: executar o gate completo de estabilizacao do candidato
`0.9.11`; criar a tag somente se a suite e as verificacoes de release passarem.

## Checkpoints causais privados de parsing e merge de derivadas - 2026-07-18

- Branch `master`; codigo em `77fd3e0`, confirmado no Bitbucket. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`; isto e dependencia
  externa, nao falha de codigo nem publicacao confirmada no GitLab.
- Tres contratos deixaram de usar `wait_for(1/10ms)` como precondicao. O parser
  para no primeiro intervalo real de 4 KiB e o fluxo completo para logo apos a
  primeira edge mergeada; em ambos, o stop ocorre antes do watchdog e o banco
  precisa permanecer vazio e reutilizavel.
- `DerivadasImportTestAccess` existe somente em `tests/` e chama overloads
  privados por chamada. As APIs publicas de reader, merger e port voltaram as
  assinaturas anteriores; sem hooks o caminho normal nao cria semaforo, callback
  ou estado adicional. Nao houve mudanca de schema, SQL ou regra de derivadas.
- RED inicial confirmou API ausente. O primeiro review Terra ultra encontrou
  P2 de sinais expostos na API publica e P1 de merge fora do port; ambos foram
  corrigidos por um segundo RED com acesso privado. Dois re-reviews Terra ultra
  finais deram `SEM FINDINGS` para contrato e concorrencia.
- Gate local: diff, clang-format, cppcheck, clang-tidy, detect-secrets e
  Semgrep (`11` regras, zero finding) limpos; build de `ssa_integration_tests`;
  causal `3/3` em `0.08 s`, repeticao `90/90` em `1.90 s` e familia derivadas
  `22/22` em `0.49 s`. O hook do commit passou clang-format, Gitleaks,
  detect-secrets e TruffleHog. `clawpatch` continua indisponivel por CLI/modelo
  local antigo e seleciona arquivo externo ao slice; nao conta como review.
- Risco residual: o cancelamento continua cooperativo; `std::getline` nao pode
  interromper um read de SO ja bloqueado. Os checkpoints provam parse e merge,
  nao I/O externo bloqueado.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder e fila operacional
  `5/8 = 62.5%`. Nenhum credito funcional foi atribuido.

Proxima atividade unica: diagnosticar a pendencia legada de sincronizacao
completa de derivadas com regras de negocio e fonte externa, primeiro mapeando
contrato e dados reais sem alterar fluxo ou schema.

## Cancelamento causal de derivadas sob SQLite bloqueado - 2026-07-18

- Branch `master`; codigo em `6e818c0`, publicado no Bitbucket. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`; isto e dependencia
  externa, nao falha de codigo nem publicacao confirmada no GitLab.
- `SqliteDerivadasPort` agora aceita sinal opcional `busyEntered`, retido por
  `shared_ptr` e encaminhado apenas ao `SqliteBusyHandler` de escopo local. O
  caminho normal recebe sinal vazio; importacao de derivadas e limpeza de orfas
  preservam API, schema, SQL e regras existentes.
- Dois contratos deixam de usar `wait_for(50ms)`: cada um toma `BEGIN
  EXCLUSIVE`, aguarda o primeiro `SQLITE_BUSY` real, pede stop e faz ROLLBACK
  antes das assercoes. O watchdog de `500 ms` continua falha, nunca sucesso.
  Assim ambos provam cancelamento sob contencao e reuso posterior do banco.
- RED: o teste primeiro falhou por API ausente. O gate encontrou duas lacunas
  de portabilidade e elas foram corrigidas: clang macOS rejeitava inicializador
  redundante da struct aninhada com default `{}`, e `counting_semaphore` exige
  contagem inicial `0`. Review Terra ultra final: `SEM FINDINGS`.
- Gate local: diff, clang-format, cppcheck, clang-tidy, detect-secrets e
  Semgrep (`11` regras, zero finding) limpos. Build de `ssa_integration_tests`;
  contratos causais `2/2` em `0.07 s`, repetidos `60/60` em `2.57 s`; familia
  derivadas `22/22` em `0.61 s`; SQLite Repository `31/31` em `0.76 s`.
  `clawpatch` ficou indisponivel por CLI/modelo local antigo e selecionou
  arquivo externo ao slice; nao conta como review concluido. Hooks staged
  passaram clang-format, Gitleaks, detect-secrets e TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder e fila operacional
  `5/8 = 62.5%`. Nenhum credito funcional foi atribuido.

Proxima atividade unica: tornar causal o cancelamento durante parsing e merge
de derivadas, em corte separado do SQLite para nao criar falso acoplamento.

## Recovery de staged journalizado antes de rescan - 2026-07-18

- Branch `master`; codigo em `1d04ab0`, publicado no Bitbucket. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`; isto e dependencia
  externa, nao falha de codigo nem publicacao confirmada no GitLab.
- O `rescan()` agora retoma a consolidacao journalizada logo apos adquirir os
  locks e antes de `stageInputFiles()` limpar artifacts `.ssa-staged-*`. Assim,
  um crash entre o commit SQLite e o move de uma importacao externa preserva a
  copia owned ate o `ImportFileConsolidator` concluir o move idempotente.
- RED real: o contrato de processo passou a journalizar
  `.ssa-staged-crashed_123_0.xlsx`; no baseline, `rescan` apagava a fonte e
  falhava com `consolidation source and destination state is ambiguous` em
  `0.06 s`. O patch tambem remove `importIncrementalFiles`, private sem call
  site que so era alcancado pelo ramo de cancelamento antigo e quebrava a
  atomicidade do lote.
- Gate local: diff, clang-format, cppcheck, detect-secrets e Semgrep (`11`
  regras, zero finding) limpos; clang-tidy repetiu quatro avisos preexistentes
  de assinatura/copia fora do diff. Build de `ssa_integration_tests`; contratos
  diretos `5/5` em `0.47 s`; workflow `174/174` em `9.43 s`; recovery de crash
  repetido `20x` em `1.07 s`. Review Terra ultra final: `SEM FINDINGS`.
  `clawpatch` ficou indisponivel por CLI/modelo local antigo e selecionou
  arquivo externo ao slice; nao conta como review concluido. Hooks staged
  passaram clang-format, Gitleaks, detect-secrets e TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder e fila operacional
  `5/8 = 62.5%`. Nenhum credito funcional foi atribuido.

Proxima atividade unica: substituir a espera temporal de cancelamento sob lock
em `SqliteDerivadasPort` por sinal causal de `SQLITE_BUSY`, sem mudar regra de
derivadas ou schema.

## Handshake causal dos crash probes SQLite - 2026-07-18

- Branch `master`; codigo em `6bcf65e`, confirmado no Bitbucket. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`; isto e dependencia
  externa e nao equivale a falha de codigo ou a publicacao confirmada no GitLab.
- Os tres contratos de crash deixam de observar arquivos por polling e aguardam
  `READY\n` no stdout do probe. O probe grava o marker atomico com `QSaveFile`
  antes do token; o parser acumula bytes para tolerar leitura parcial, e o
  watchdog de 5 s continua apenas como falha, nunca como sucesso.
- Para `journal-delete-before-commit`, `pendingConsolidation()` usa writer sem
  instrumentacao; um segundo writer observado recebe `busyEntered` somente em
  `completeConsolidation`. A `jthread` publica `READY` apos a primeira
  contencao do DELETE/COMMIT e seu `stop_callback` libera o semaforo se o probe
  sair por erro, evitando deadlock no destrutor. O teste ainda exige `-journal`
  antes do kill.
- RED esperado: os tres contratos falharam sem protocolo `READY`. O primeiro
  review Terra ultra encontrou P1 de sinal possivel na leitura previa; foi
  corrigido pelo writer observado separado. Review final Terra ultra: `SEM
  FINDINGS`. `clawpatch` local ficou indisponivel por configuracao/modelo
  externo incompativel e nao conta como review concluido.
- Gate local: diff, clang-format, detect-secrets e Semgrep (`2` regras, zero
  finding) limpos; build de `ssa_integration_tests`; CTest causal `3/3` em
  `0.36 s`; workflow `174/174` em `7.38 s`; journal-before-commit repetido
  `10x` em `0.78 s`. Hooks staged passaram clang-format, Gitleaks,
  detect-secrets e TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` placeholder e fila operacional
  `5/8 = 62.5%`. Nenhum credito funcional foi atribuido.

Proxima atividade unica: priorizar por risco a proxima pendencia local de
confiabilidade de importacao/SQLite fora do denominador fixo, sem tentar simular
Windows/UNC ou inflar os contadores.

## Cancelamento causal do conversor legacy - 2026-07-18

- Branch `master`; codigo em `0172f2e`, confirmado no Bitbucket. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`, uma dependencia externa
  que nao invalida a evidencia local ou a publicacao no Bitbucket.
- O contrato de cancelamento do conversor deixa de observar o sidecar
  `.conversion-ready` em loop de `5 ms` por ate `10 s`. Um runner falso ja
  permitido pelo port cria a saida parcial, libera um `binary_semaphore` e
  aguarda o `stop_token` por `stop_callback`; o teste pede cancelamento apenas
  depois do checkpoint causal.
- O corte remove tambem o include e comportamentos de fake soffice sem uso. Ele
  prova boundary do conversor e cleanup de diretorio, nao spawn de filho OS;
  essa prova continua na suite de `SupervisedProcess`.
- Gate local: diff, clang-format, detect-secrets e Semgrep (`2` regras, zero
  finding) limpos. `clang-tidy` filtrado nao encontrou aviso nas linhas novas;
  o hook cppcheck nao seleciona testes. Build afetado passou; CTest legacy
  `4/4` em `0.08 s`; workflow completo `174/174` em `6.85 s`. Review Terra
  ultra final: `SEM FINDINGS`. Hooks staged passaram clang-format, Gitleaks,
  detect-secrets e TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`. Nenhum credito funcional foi atribuido.

Proxima atividade unica: trocar os tres loops de checkpoint dos crash probes
SQLite por sinal causal de processo ou filesystem, sem alterar recovery SQLite.

## Checkpoint causal de copia/staging - 2026-07-18

- Branch `master`; codigo em `79f8200`, confirmado no Bitbucket. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`; isto e dependencia
  externa, nao falha do codigo nem publicacao confirmada no GitLab.
- Sete contratos de staging deixaram de procurar `.part` em loop de `1 ms`.
  `CancelableFileCopy` agora expoe um hook opcional apos a primeira escrita
  aceita; `ImportFileStager` e o workflow o propagam sem comportamento extra
  quando o hook esta vazio. Os contratos exercitam cancelamento, troca/remocao
  de fonte, inventario parcial, importacao externa e cleanup com permissao.
- O RED de callback que lanca confirmou que a excecao escapava. Dois reviews
  Terra ultra classificaram o caminho como P2. A fronteira agora fecha e tenta
  remover o temporario, retornando `Failed` ou `CleanupFailed` com diagnostico;
  review final: `SEM FINDINGS`.
- Gate local: diff, clang-format, cppcheck, detect-secrets e Semgrep (`11`
  regras, zero finding) limpos. `clang-tidy` nao encontrou aviso novo no diff;
  ele repetiu avisos preexistentes de parametros no workflow. Build de
  `ssa_integration_tests` passou; RED `1/1` falhou como esperado; CTest focado
  `8/8` em `0.80 s`; workflow completo `174/174` em `8.65 s`. Hooks do commit
  passaram clang-format, Gitleaks, detect-secrets e TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`. Nenhum credito funcional foi atribuido.

Proxima atividade unica: substituir o polling de processo restante do conversor
legacy por handshake causal, sem mudar regras de importacao ou schema.

## Polling de staging e corpus lock removido - 2026-07-18

- Branch `master`; codigo em `1f99a90`, confirmado no Bitbucket. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`; isso nao reduz a
  validacao local nem equivale a publicacao no GitLab.
- O patch altera somente `SpreadsheetImportWorkflowPortTests.cpp`. Tres
  contratos agora aguardam `writerBusyEntered`, que ocorre apos staging e na
  primeira contencao SQLite real: cancelamento apos staging, cleanup owned com
  permissao negada e retencao do corpus lock durante rescan.
- Foram removidos os loops de `QElapsedTimer`/`msleep(5)` e o wait fixo de
  `50 ms`. As assercoes observaveis permanecem: workbook staged, cleanup,
  rollback SQLite e o `QLockFile` concorrente nao pode adquirir o corpus lock.
- O primeiro review Terra ultra encontrou P1: `snapshotLocked` so ocorre na
  publication, enquanto o rescan deste teste bloqueia no preflight. O patch
  foi corrigido para `writerBusyEntered`; reinspecao final: `SEM FINDINGS`.
- Gate local: diff, clang-format, detect-secrets e Semgrep limpos; cppcheck nao
  tinha arquivo de producao neste slice. Build de `ssa_integration_tests`
  passou. CTest focado `3/3` em `0.48 s`; workflow completo `174/174` em
  `7.72 s`. Hooks do commit passaram clang-format, Gitleaks, detect-secrets e
  TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`. Nenhum credito funcional foi atribuido.

Proxima atividade unica: substituir o proximo grupo de polling de staging
direto por sinal causal sem alterar o comportamento de producao.

## Sinais causais de contencao SQLite na importacao - 2026-07-18

- Branch `master`; HEAD de codigo `f62ea53`. Bitbucket confirma o mesmo hash.
  GitLab `origin` continua bloqueado por OAuth `invalid_grant`; o local esta
  `77` commits a frente de `origin/master`.
- `SqliteSsaImportWriter` agora retira precondicoes temporais com um sinal
  opcional de primeira callback busy, ownership por `shared_ptr` e retencao na
  `WriteSession::Storage`. O workflow separa `writerBusyEntered` de
  `snapshotLocked`, que so e publicado na fase de publication do SQLite Backup.
- Os contratos trocam esperas de `50/250/500 ms` por `try_acquire_for(1 s)`
  somente antes de cancelar ou liberar o lock. Watchdogs de termino continuam
  como limites de falha, nunca como sucesso.
- Review Terra ultra encontrou dois P2: permit antigo no cleanup e permit duplo
  entre `SQLITE_BUSY` e `SQLITE_LOCKED`. Ambos foram corrigidos; o handler e o
  fallback agora compartilham um unico `atomic_flag`. Review final: `SEM FINDINGS`.
- Gate local: diff, clang-format, cppcheck, detect-secrets e Semgrep limpos;
  clang-tidy sem erro novo. Build afetado passou. CTest causal `7/7` em `0.56 s`,
  workflow completo `174/174` em `7.96 s` e familia SQLite Repository `31/31`
  em `0.72 s`. Hooks do commit passaram clang-format, Gitleaks,
  detect-secrets e TruffleHog.
- Contadores sem inflacao: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`.

Proxima atividade unica: substituir o polling de staging e corpus lock restante
nos contratos de importacao por sinais causais equivalentes.

## Benchmark da formatacao de pagina - 2026-07-18

- `ce90132` adiciona `ssa_table_page_format_benchmark`: fixture preconstruida
  de `500` linhas por `12` colunas com texto, inteiros e datas, isolando o
  formatter do I/O e da GUI. O JSON local nao versionado fica em
  `build/dev/table-page-format-benchmark-30.json`.
- Em `30` amostras de `10` iteracoes, por pagina, wall p50/p95 foi
  `2.93215/3.3340834 ms` e CPU p50/p95 foi `2.9244/3.2649 ms`. Como o formatter
  ja roda no worker, a medicao nao justifica refactor lazy ou mudanca de layout.
- Gate local: diff, clang-format, cmake-format, cppcheck, clang-tidy,
  detect-secrets e Semgrep limpos; build do target e smoke CTest `1/1` em
  `0.04 s`. Review Terra ultra: `SEM FINDINGS`. O `clawpatch` local falhou por
  configuracao/versionamento do proprio Codex e nao conta como validacao.
- Branch `master`; HEAD `ce90132`; Bitbucket confirma o mesmo hash. GitLab
  `origin` continua bloqueado por OAuth `invalid_grant`; o local esta `74`
  commits a frente de `origin/master`.
- Contadores sem mudanca: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`.

Proxima atividade unica: propagar sinal causal de `sqliteBusyWait` pelos
contratos de importacao e rescan que ainda dependem de espera temporal.

## Reconciliacao do macro report - 2026-07-18

- O finding P4 de agregacao `map<ReportKey,set<string>>` esta obsoleto no HEAD:
  `SqlQueryBuilder::buildExecutadasReport()` delega ao analytics SQL, que usa
  `COUNT(DISTINCT "ssa_number")`; `SqliteSsaRepository` apenas materializa o
  resultado. Nao existe agregacao equivalente em memoria para migrar.
- Evidencia local: os CTests de SQL compilado, propagacao completa de filtros e
  resultado agrupado passaram `3/3` em `0.13 s`. Nenhum benchmark novo foi
  criado, pois o gargalo descrito ja nao existe; escala futura segue sem medicao
  especifica de macro report.
- Contadores sem mudanca: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`.

Proxima atividade unica: medir o custo real de formatacao eager da tabela antes
de considerar cache lazy ou qualquer mudanca de GUI.

## Determinismo causal do repositorio SQLite - 2026-07-18

- Branch `master`; HEAD de codigo `28700b3`. Bitbucket confirma o mesmo hash;
  GitLab `origin` segue bloqueado por OAuth `invalid_grant`. O local esta `71`
  commits a frente de `origin/master`.
- `28700b3` remove o polling do arquivo de lock e as esperas de `10/50 ms` dos
  contratos de derived summary e query lenta. Os testes agora aguardam eventos
  reais: `QLockFile` adquirido, primeira callback busy e primeira callback de
  progress SQLite.
- A seam opcional mantem ownership por `shared_ptr<counting_semaphore>`; a
  construcao normal usa sinais nulos e preserva comportamento. Review Terra
  encontrou P2 de lifetime/overflow e o gate encontrou P1 de tipo entre handlers
  e repositorio; ambos foram corrigidos. Review final Terra ultra: `SEM FINDINGS`.
- Gate: diff, clang-format, cppcheck, detect-secrets e Semgrep (`62` regras)
  limpos. `clang-tidy` so reportou aviso preexistente de `stop_token` por valor.
  Build afetado passou; familia SQLite Repository completa passou `31/31` em
  `0.68 s`. Hooks do commit passaram formatacao, Gitleaks, detect-secrets e
  TruffleHog.
- Contadores sem mudanca: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`. Este e hardening adicional, sem credito retroativo.
- Restam waits de `50 ms` em maintenance e derivadas, fora deste corte e sem
  regressao demonstrada. Nenhum timeout foi tratado como sucesso.

Proxima atividade unica: medir e provar equivalencia do macro report com
`COUNT(DISTINCT)` em SQL antes de migrar o calculo em memoria.

## Indice status-last de producao - 2026-07-18

- Branch `master`; HEAD de codigo `4396e1c`. Bitbucket foi confirmado no mesmo
  hash; GitLab `origin` continua bloqueado por OAuth `invalid_grant`. O local
  esta `69` commits a frente de `origin/master`.
- `SqlQueryBuilder` e `SqliteSsaImportWriter` compartilham a mesma expressao
  `CASE` e o writer instala o indice DESC somente quando a tabela possui
  `numero_ssa` e `situacao`. Bancos existentes recebem o indice na proxima
  escrita; nao houve bump de schema nem migracao durante leitura.
- O contrato cobre DDL exato, plano sem `TEMP B-TREE`, recriacao apos remocao,
  tabela legacy customizada e colisao de nome fail-closed que preserva o indice
  de outra tabela. O primeiro review Terra ultra encontrou dois P2 de ownership
  e cobertura legacy; ambos foram corrigidos. Review final Terra ultra:
  `SEM FINDINGS`.
- Gate: `git diff --check`, clang-format, cppcheck e detect-secrets passaram;
  Semgrep executou `62` regras com zero finding. `clang-tidy` so reportou tres
  avisos preexistentes fora do diff. Build dos targets afetados passou; CTest
  direto passou `38/38` em `1.14 s`, incluindo importacao, query e smoke do
  benchmark.
- Contadores sem mudanca: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`. O ganho nao recebe credito novo fora dos denominadores fixos.
- Risco residual: o indice so aparece apos a proxima escrita e nao substitui
  prova de filtros arbitrarios, GUI completa ou profiling valido do prefetch.

Proxima atividade unica: substituir polling temporal de `SqliteRepositoryTests`
por sinais causais de lock, busy e progress do SQLite.

## Benchmark SQLite status-last - 2026-07-18

- O commit `1d950e3` entrega o harness isolado de `status-last`: fixture de
  `250000` linhas e `30` amostras. O JSON local nao versionado esta em
  `build/dev/sqlite-status-last-benchmark-30.json`.
- O plano baseline registra `TEMP B-TREE`; o plano indexado usa
  `idx_ssa_table_status_last_numero_ssa_desc` e nao registra `TEMP B-TREE`.
  Os vetores de resultados foram identicos nas duas variantes.
- Wall p50/p95 baseline: `41.260958/45.094667 ms`; indexado:
  `0.0235/0.030125 ms`. CPU p50/p95 baseline: `41.184/44.742 ms`; indexado:
  `0.024/0.031 ms`.
- Escopo: fixture SQL isolada. Ainda nao existe indice de producao, nem prova
  para filtros arbitrarios ou GUI completa. Gates estaticos limpos; smokes
  `2/2` em `0.37 s`; review final Terra ultra: `SEM FINDINGS`.
- Publicacao historica: Bitbucket `0/0` em `1d950e3`; GitLab `origin` segue
  bloqueado por OAuth `invalid_grant`; o local estava `67` commits a frente de
  `origin/master`.
- Contadores sem mudanca: plano original `99.0/100`; divida nova
  `13/14 = 92.9%`; backlog legado `0.0/100` como placeholder; fila operacional
  `5/8 = 62.5%`.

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

## Fechamento local de tooling

- Branch `master`; HEAD de codigo `2e2476b`. Bitbucket foi confirmado com
  divergencia `0/0`. O GitLab `origin` continua bloqueado por OAuth
  `invalid_grant`; o HEAD local esta 63 commits a frente de `origin/master`.
- Plano original: `99.0/100`; profiling valido do prefetch permanece o unico
  ponto sem aceite e esta bloqueado pela ferramenta local.
- Divida nova: `13/14 = 92.9%`; backlog legado: `0.0/100` como placeholder sem
  denominador; fila operacional: `5/8 = 62.5%`.
- `CMAKE_OSX_SYSROOT=macosx` agora esta nos cinco presets-raiz (`dev`,
  `release`, `dev-asan`, `dev-tsan` e `dev-cov`); `dev-arrow` herda `dev`.
  O compile database passou a registrar SDK macOS 26.5, sem alterar Linux ou
  Windows.
- `clang-tidy` direto, sem argumentos extras de sysroot, passou em `2.50 s`.
  O build de `ssa_infra` passou 58 passos em `5.55 s`; o target de integracao
  passou 160 passos em `13.19 s`; o mapper passou `15/15` em `0.44 s`.
- Semgrep 1.170 focado em `SpreadsheetImportWorkflowPortTests.cpp` (6,815
  linhas) passou em `2.92 s`: duas regras atuais elegiveis, zero finding e zero
  timeout. `SEMGREP-WIDE-NARROW-TIMEOUT` foi refutado localmente: a alegacao de
  `63554b9` nao tem IDs, YAML, fixture ou log. Nenhuma fixture foi dividida.
  A equivalencia exata com Semgrep 1.169 do CI nao foi validada porque o socket
  Docker local esta ausente; isso permanece dependencia externa, nao sucesso.

Proxima atividade unica: executar a prova Windows/UNC em plataforma real para
importacao e grafo. Profiling valido do prefetch continua bloqueado; handles,
PowerShell e packaging tambem exigem plataforma real.

## Fechamento de determinismo e filename timestamp

- Branch `master`; HEAD de codigo `be20b99`. Bitbucket foi confirmado no mesmo
  hash com divergencia `0/0`. O GitLab `origin` continua bloqueado por OAuth
  `invalid_grant`; antes do commit documental, o HEAD local estava 61 commits a
  frente de `origin/master`.
- Plano original: `99.0/100`. O unico ponto sem aceite continua sendo 1.0 de
  profiling valido do prefetch, bloqueado pela ferramenta local.
- Divida nova: `13/14 = 92.9%`. `TEST-DETERMINISM-DELTA` e
  `IMPORT-FILENAME-TIMESTAMP-SCAN` receberam aceite binario; resta somente
  `IMPORT-STAGER-HUB`, dependente de Windows/UNC real.
- Backlog legado: `0.0/100`, mantido apenas como placeholder historico sem
  denominador aceito.
- Fila prioritaria operacional: `4/8 = 50.0%`. Busy wait, gate de schema,
  determinismo e benchmark de filename estao resolvidos. Restam profiling,
  tooling local e dois pacotes de prova multiplataforma.
- Os commits de `785c73e` ate `bcb7980` substituem sleeps, polling e esperas
  artificiais por barreiras causais, sinais, clocks injetados, hooks
  post-commit e gates terminais. A matriz focada passou `26/26` em `28.38 s`.
  O mapper passou `30/30` em `2.21 s`; seu wait curto foi preservado como janela
  temporal deliberada. Waits residuais observam filesystem, processos, SQLite,
  timers ou cancelamento reais. Nenhum timeout foi aceito como sucesso.
- O CTest sequencial passou `595/595` em `66.86 s`. Depois, o novo smoke do
  benchmark elevou o registro configurado para 596; portanto, o full nao inclui
  esse smoke. O gate focado do benchmark passou `3/3` em `0.41 s` e o recheck
  passou `3/3` em `0.13 s`.
- `be20b99` mede timestamp de filename em 30 processos, 12,000 parses e
  `2.00 s`. O p95 foi `783.3 ns` para ISO no inicio e no maximo
  `178269.15 ns`, ou `0.178 ms`, no corpus adversarial. O parser atual e O(n);
  a medicao nao justifica otimizacao.
- Security ampla atual: Semgrep `509` arquivos, `24` regras e zero finding;
  Gitleaks `1.42 GB` e zero leak; TruffleHog `9,226` chunks e zero segredo
  verificado ou desconhecido.

Proxima atividade unica: canonizar clang-tidy no macOS com sysroot e reproduzir
os IDs das regras Semgrep. O profiling permanece bloqueado pela ferramenta;
depois do tooling, executar as provas externas Windows/UNC, handles,
PowerShell e packaging.

## Historico anterior: Marco Activity, importacao parametrizada e SQLite

- Branch: `master`.
- HEAD de codigo validado: `b2369ac`, precedido por `7291082`, `0025d44` e
  `7f396b0`. Bitbucket foi confirmado em `b2369ac`. O push GitLab `origin`
  falhou antes de transferir dados porque o OAuth continua com
  `invalid_grant`.
- O working tree tracked restante contem somente esta reconciliacao documental
  e mudancas locais preexistentes fora de escopo, listadas pelo `git status`.
- Plano original: `89.0/100 -> 99.0/100`. O P0 pertence a divida nova; 3.9
  pontos vieram dos menus, 0.8 dos popups, 1.6 do grafo e 3.7 do benchmark
  isolado de prefetch. Profiling valido permanece pendente por 1.0 ponto.
- Divida nova: `0.0/100 -> 78.6/100`, usando aceite binario dos 14 itens
  enumerados no handoff; 11 itens estao aceitos localmente. O novo credito e o
  benchmark concluido de `SQLITE-READ-CONNECTION-CHURN`; findings descobertos
  depois da enumeracao permanecem registrados fora desse denominador fixo.
- Backlog legado: `0.0/100 -> 0.0/100`; nenhum item legado recebeu credito.
  Esse valor e somente o placeholder historico exigido pelo controle anterior;
  nao representa 0% de execucao porque nunca houve denominador aceito.
- Fila prioritaria operacional: `2/8 = 25.0%`. Resolvidos: propagacao integral
  de busy wait e gate transacional de schema. Pendentes: determinismo, benchmark
  de timestamp em filename, profiling do prefetch, tooling clang-tidy/Semgrep,
  Windows/UNC de importacao/grafo e handles/PowerShell/packaging reais.
- Os tres itens exatos que seguram a divida nova em `11/14` sao
  `IMPORT-STAGER-HUB`, `IMPORT-FILENAME-TIMESTAMP-SCAN` e
  `TEST-DETERMINISM-DELTA`. Fechar os dois itens locais move esse contador para
  `13/14 = 92.9%` e a fila operacional para `4/8 = 50.0%`.
- Estado separado: `610fbf3` prova o snapshot WAL do rescan. Em `7f396b0`, os
  targets afetados compilaram, CTest sequencial passou `588/588` em `78.30 s`,
  o conversor passou 20 repeticoes, SAM passou 20 suites completas e Details
  passou 10 repeticoes. Semgrep amplo, Gitleaks e TruffleHog ficaram limpos.
  O commit esta publicado e comprovado no Bitbucket. GitLab e plataformas nao
  locais permanecem prova externa pendente.

### Fechamento local de 2026-07-18

- `91c60a1` endurece Activity Analytics: metadata, storage classes, data/semana,
  revisao ativa, pontos e disponibilidade falham fechado; reparo da semana
  corrente e deterministico e preserva configuracao valida.
- `eede38e` adiciona `ImportExecutionOptions`: chunks de 1 a 1,000 linhas e
  SQLite busy wait de 0 a 3,000 ms em passos de 5 ms, validados antes de staging
  e lock e propagados por full, incremental, external e recovery.
- `7291082` fecha a propagacao que ainda estava incompleta: `sqliteBusyWait`
  agora governa lookup e cleanup do journal, resume, external, rescan, SAM e
  publicacao. Callers diretos preservam default de 250 ms e cancelamento ja
  solicitado limita o lookup a no maximo 250 ms.
- `b2369ac` fecha `SQLITE-SCHEMA-VERSION-GATE`. Writer, recovery lookup,
  cleanup de journal e validator rejeitam versoes futuras antes de DDL/DML ou
  movimento de arquivo. Legado zero e aceito, recebe `schemaVersion()==1`
  dentro da mesma write transaction e rollback/crash preservam zero. O
  validator usa uma read transaction unica para versao, estrutura e registros.
- O RED de recovery moveu o arquivo e retornou sucesso sob `user_version=2`.
  Depois do patch, os contratos principais passaram `80/80`, cleanup direto
  passou `30/30` e a familia SQLite/importacao passou `45/45` em `2.87 s`.
  A primeira matriz integral terminou `590/594`; os quatro casos falhos
  passaram isolados e `40/40` repeticoes. A repeticao integral final passou
  `595/595` em `75.81 s`.
- O RED de recovery terminou cedo aos 250 ms apesar do request de 3,000 ms.
  Depois do patch, preflight, publicacao e cleanup passaram 30 execucoes; a
  familia ampliada de journal, cancelamento, WAL, SAM e rescan passou `15/15`
  em `2.67 s`. Os oito nomes do registro antigo passaram `8/8` em `9.77 s` na
  matriz atual de 588 casos.
- `d54a693` separa primeira passagem de reabertura idempotente no benchmark,
  separa o gate RSS do benchmark Activity e mantem o probe POSIX fora de
  Windows.
- `4e74790` mede o repository SQLite real em 30 processos: first read,
  open/read/close repetido e 4 x 20 chamadas concorrentes de `page()`.
- `2dd9aec` substitui a troca de arquivo aberto do rescan por SQLite Backup API
  no handle de destino. Busy wait e stop token sao propagados; falha ou
  cancelamento antes de `SQLITE_DONE` preserva banco e fontes, enquanto commit
  concluido vence stop tardio e segue para consolidacao.
- `1cea684` especializa igualdade BINARY somente para `numero_ssa` canonico de
  9 digitos. Campos textuais, valores nao canonicos, busca geral, quick sector
  e status preservam `COLLATE NOCASE`; nenhum schema ou indice mudou.
- `360d18b` limita `derivedCountSummaryMutex_` a eleicao e publicacao de
  estado. Lock de arquivo, open, handlers, transacao, DDL/DML e log ficam fora
  do mutex; callers concorrentes usam fallback read-only e cancelamento ou
  excecao libera a eleicao para retry imediato.
- As oito falhas informadas do gate de 564 casos passaram novamente `8/8` em
  `10.09 s` no registro atual. A matriz configurada agora possui 588 casos.
  Activity/SQLite passou `79/79` em `3.23 s`.
- Em `4e74790`, build `dev` completo passou 476 passos e CTest sequencial
  passou `581/581` em `82.06 s`, incluindo RSS de importacao de 250 mil linhas
  em `13.67 s`.
- Primeira passagem, 30 amostras por cenario: canonical wall p50/p95
  `1009.864/1484.281 ms`; legacy com 250 mil updates
  `1959.458/3258.614 ms`. RSS adicional p95: `55,525,376/98,320,384` bytes.
- Reabertura idempotente, 30 amostras por cenario: canonical wall p50/p95
  `1.883/3.894 ms`; origem legacy ja canonizada `1.817/3.589 ms`; zero updates.
- Activity em 250 mil linhas: fingerprint `239.838 ms`, captura inicial
  `1871.504 ms`, repeticao idempotente `0.265 ms`; 6 snapshots e 6 pontos.
- Churn SQLite em 250 mil linhas: first read wall p50/p95
  `6.948/12.897 ms`; open/read/close repetido `1.390/3.296 ms`; RSS repeated
  p95 `16,384` bytes. As 2,400 chamadas concorrentes de `page()` tiveram
  latencia agregada p50/p95 `157.501/219.458 ms`, com cache de paginas do SO
  nao controlado. Pool ou handle persistente nao foi justificado.
- O `EXPLAIN QUERY PLAN` isolou a latencia de `page()`: `Equals` em
  `numero_ssa` compila com `COLLATE NOCASE`, incompatibilidade que transforma o
  indice BINARY em scan. No banco real, count/rows atuais visitaram 94,879
  linhas em `43/71 ms`; a comparacao BINARY produziu `SEARCH` em `2/<1 ms`.
  `1cea684` restringiu essa otimizacao ao numero SSA canonico de 9 digitos.
- Publicacao de rescan: os 3 casos antes RED passaram `3/3` em `0.22 s`; o gate
  ampliado de atomicidade, lock, cancelamento e consolidacao passou `7/7` em
  `0.35 s`. Review Sol encontrou 1 P1 de stop tardio apos `SQLITE_DONE`; o
  finding foi corrigido e o re-review terminou sem P0-P2.
- Igualdade SSA: os 2 contratos canonicos falharam RED enquanto o fallback
  NOCASE passou; depois do patch, os 3 casos passaram `3/3` em `0.12 s` e o
  gate correlato passou `45/45` em `2.02 s`. O planner usa `SEARCH` em page e
  count. Sol xhigh terminou sem P0-P3.
- Benchmark pos-fix, 30 processos e 250 mil linhas: 2,400/2,400 reads, zero
  falha/cancelamento. `page()` p50/p95 caiu de `157.501/219.458 ms` para
  `0.133/0.229 ms`; batch 4 x 20 caiu de `3281.940/14109.139 ms` para
  `2.902/4.241 ms`. Repeated open p95 ficou em `0.145 ms`.
- Mutex do resumo: o RED falhou em `fallbackReady` em `1.06 s`. Depois do
  patch, os 2 contratos passaram em `0.13 s`, 60 repeticoes passaram em
  `3.34 s`, a familia de derivadas passou `13/13` em `1.43 s` e o gate de
  transacoes/readAll/cancelamento/benchmark smoke passou `8/8` em `0.22 s`.
  Sol xhigh e Terra high encontraram a mesma lacuna P2 de cancelamento do
  initializer; o teste foi adicionado e os dois re-reviews terminaram em GO.
- Snapshot WAL: `610fbf3` mantem o snapshot antigo para um leitor em transacao
  durante a publicacao pelo Backup API e torna o novo snapshot visivel somente
  na transacao seguinte. O contrato focado passou e fecha o recheck local.
- Harness temporal: gates amplos anteriores terminaram `587/588`, `586/588` e
  `587/588`; nenhum timeout foi aceito. `7f396b0` remove o polling de copia de
  128 MiB do conversor, separa instancias SAM no teste concorrente, ordena o
  teardown e usa watchdogs medidos. Conversor passou 20/20, SAM 20/20 suites,
  Details 10/10 e o CTest final passou `588/588` em `78.30 s`.
- Security ampla do gate de versao: Semgrep 508 arquivos, 24 regras e zero
  finding; Gitleaks 1.42 GB e zero leak; TruffleHog Git 9,090 chunks e os cinco
  arquivos alterados sem segredo. O scan Git emitiu warning de cleanup porque
  `ps` e bloqueado pelo sandbox, sem falha do scan de conteudo.
- Sol xhigh encontrou 1 P1 de recovery, 1 P2 de snapshot e 1 P2 de cobertura
  do cleanup. Os tres foram reproduzidos ou confirmados e corrigidos. O Sol
  confirmou os dois fixes de codigo; o recheck final apos o teste de cleanup
  excedeu a janela e nao recebeu credito. Clawpatch continuou invalido porque
  seu Codex CLI interno e antigo para `gpt-5.6-sol`.

Proxima atividade unica: fechar `TEST-DETERMINISM-DELTA` por suite, removendo
somente sleeps e polling com condicao observavel equivalente. Depois, executar
o benchmark formal de timestamp em filename. Esses dois slices locais sao os
que movem a divida nova de `78.6%` para `92.9%`.

## Marco P0 historico
- Ultimo slice: commit `e0b5401`, dois polls sincronos de `quickSector()`
  substituidos por `QCOMPARE`; o poll de `activeFilterEntries()` permaneceu
  por depender de timer.
- Slice seguinte: commit `41ecf36`, dois polls sincronicos de `textFilter()`
  removidos; os resumos de filtros continuam com polling por timer.
- Slice estrutural SAM: commit `14485a9`, leitura, metadados e adaptacao do
  workbook extraidos para uma operacao interna tipada.
- Slice estrutural XLSX: commit `627a075`, streaming, mapping, conflitos e
  escrita por chunk extraidos para `ChunkedWorkbookImportResult`; transacao,
  catches, rollback, journal e consolidacao permaneceram no orquestrador.
- Slice estrutural stager: commit `55c6bd8`, discovery/staging/cleanup ficaram
  em `ImportFileStager`, enquanto plan e moves ficaram em
  `ImportFileConsolidator`. O arquivo do stager caiu de 1364 para 634 linhas.

### Entregas locais do marco

- `Different` serializa canonicamente `!=valor`; leitura tipada de `!valor`
  legado permanece aceita. Busca geral `!valor` continua not-contains,
  `-valor` continua literal e `~` continua SafePattern.
- Distinct aplica filtros textuais avancados remanescentes. O request builder
  remove somente o self-filter da coluna alvo.
- `DesktopLogSink` reserva estado compartilhado sob o mutex global, executa
  formatacao, I/O, invoke Qt e handler anterior fora dele e drena handlers em
  voo antes de concluir o teardown.
- `RotatingLogWriter` trunca em fronteira UTF-8 valida, preservando cap, newline
  e sufixo.
- `.qmltypes` existe em `build/dev/SsaConsultaRapida/` e `all_qmllint` ja
  passou; o finding antigo esta obsoleto.
- A consolidacao ja usa handles de diretorio e rename no-replace ancorado.
  Falta prova externa Windows/UNC, nao implementacao local de handle.
- Importacao explicita de derivadas ja esta presente. Filtros genericos de
  semana e derivacao continuam ocultos para um ciclo GUI futuro.
- O benchmark de prefetch separa setup do processo, foreground wall/CPU, idle
  wall/CPU e RSS. O target de 30 amostras validou requests `[0,1,2]`, um count,
  um terminal inicial e cache das paginas 1 e 2. Nesta execucao, foreground
  wall ficou em `0.024146/0.050042 ms`, foreground CPU em
  `0.0275/0.049 ms`, idle wall em `0.028854/0.103333 ms`, idle CPU em
  `0.047/0.117 ms` e RSS em `16531456/16547840` bytes, mediana/p95.
- Validacao do ultimo slice: build `ssa_qt_filter_panel_tests` e CTest `1/1`
  passaram em `2.96 s`; clang-format, Semgrep, detect-secrets e hooks de
  segredo passaram. Nenhum credito adicional foi atribuido ao denominador
  binario de 14 itens.
- Validacao de `41ecf36`: build e CTest da mesma suite passaram `1/1` em
  `5.74 s`; nenhuma mudanca de producao.
- Validacao de `c95a757`: build e CTest passaram `1/1` em `2.88 s`; gates
  direcionados e hooks de segredo passaram.
- Performance: `roleNames()` foi medido por busca estrutural; cinco modelos,
  sem consumidor repetitivo de producao identificado. Cache nao foi adicionado.
- Corretude de importacao: caso adversarial com filename de 4096 digitos e
  timestamp valido passou `1/1` em `0.02 s`; sem credito de performance.
- Gate amplo anterior: CTest sequencial completo confirmado em duas etapas,
  total operacional `452/452`.
- Determinismo adicional: a tentativa `7ec88ae` de remover dois loops de
  polling foi rejeitada pelo gate amplo, pois `QTRY` bombeia eventos e quebra
  a janela preterminal. Commit corretivo `9b960ed` preserva os loops e o
  contrato; suite passou `1/1` em `0.75 s`, sem credito.
- Reteste pos-correcao: testes `431-448` passaram na etapa final, e `449-452`
  passaram `4/4` em `12.24 s`; o teste 434 passou novamente no estado corrigido.
- Gate do hub de importacao: CTest sequencial completo `453/453` passou em
  `64.05 s`. O novo teste de falha tardia preservou `conflicts=1` no resumo e
  confirmou rollback integral sem tabela publicada.
- Gate do stager hub: 11 contratos focados passaram `11/11` em `0.36 s`; o
  CTest sequencial completo passou `453/453` em `65.75 s`. O Sol xhigh e o
  Terra high aceitaram o split sem finding funcional. Windows/UNC real segue
  como prova externa pendente, portanto sem credito binario adicional.
- Security ampla do marco: Semgrep analisou 474 arquivos com zero finding;
  Gitleaks analisou 1.42 GB sem leak; TruffleHog analisou 8668 chunks sem
  segredo verificado ou desconhecido.

## Snapshot da v0.9.10 e reauditoria externa

- Branch: `master`.
- HEAD publicado antes desta reauditoria: `d376431` (`RELEASE: prepare v0.9.10
  handoff`).
- Tag anotada `v0.9.10` publicada em `origin` e `bitbucket`, dereferenciada para
  `d376431` nos dois remotes.
- `origin/master` e `bitbucket/master` foram confirmados em `d376431`.
- Working tree tracked estava limpo antes desta atualizacao documental.
- Sete entradas locais untracked permanecem fora de staging e da release.
- Nenhuma branch, worktree, PR, merge ou publicacao em GitHub foi criada.

## Estado implementado

### Importacao, atomicidade e banco

- O rescan publica banco e journal duravel antes de mover fontes.
- Crash, cancelamento e consolidacao parcial permanecem retomaveis.
- A retomada do journal ocorre antes da importacao do lote corrente.
- Falha antes da publicacao preserva banco e fontes originais.
- Staging compara identidade, tamanho e mtime e classifica desaparecimento
  depois do snapshot inicial como fonte alterada.
- `SqliteSsaImportWriter` exige capability do workflow que possui o lock.
- Locks usam identidade canonica do banco e cobrem aliases por symlink.
- Schema SQLite nao mudou e continua usando chaves ASCII canonicas.
- Headers PT/ES/EN sao normalizados por `SsaSpreadsheetHeaderCatalog`.
- `numero_desvios` aceita inteiro ou `Desvio #<inteiro>`; ambiguidades falham.

### Camadas C++ e exportacao

- `domain::ColumnDef` contem apenas chave, tipo e regra de busca geral.
- Os 85 labels gerais ficam em `application::SsaColumnLabelCatalog`.
- Largura e visibilidade ficam em presentation.
- GUI e CLI enviam cabecalhos CSV explicitamente pelo request do port.
- Infra valida cardinalidade e usa chaves canonicas quando labels sao omitidos.
- Presentation rejeita chave desconhecida em vez de criar fallback visual.

### Supervisor, GUI e grafo

- N3 permanece sticky e fail-closed quando o SO nao prova encerramento.
- `FailedToStop` nao destroi um `QProcess` leader ainda vivo.
- O supervisor reabre somente depois de drain comprovado.
- A GUI exibe 30 logs/erros recentes, selecionaveis e copiaveis.
- Logs Qt persistem em tres arquivos rotativos de 1 MiB.
- Cinco familias de menu possuem entrada por pointer real e efeito terminal no
  working tree; nenhum QML de producao precisou mudar.
- Popups foram reconciliados visualmente em 1180x940 e 1580x940, sem defeito
  reproduzido e sem mudanca de layout/QML.
- O grafo real cobre determinismo, bounds, overlap, centro, teclado e
  exportacao. O working tree usa geometria unica no model e URL local tipada;
  Windows/UNC permanece prova externa pendente.

### Performance medida

- Importacao de 250000 linhas passou com RSS adicional de 96387072 bytes no
  probe registrado.
- `qtd_derivadas`, 30 amostras: resumo 0.035/0.038 ms mediana/p95; fallback
  read-only com `GROUP BY` 10.168/10.574 ms.
- Cleanup de trigger por pai caiu de 10.143/10.701 ms para 0.255/0.309 ms.
- Prefetch, 30 execucoes: 73.572/74.577 ms e RSS maximo de 17661952 bytes,
  ainda incluindo startup/teardown QtTest.

## Validacao local autoritativa

- `cmake --preset dev`: passou.
- `cmake --build --preset dev`: passou.
- `cmake --build --preset dev --target all_qmllint`: passou.
- Reauditoria em `d376431`: `cmake --build --preset dev -j 6` passou sem
  trabalho pendente.
- Reauditoria em `d376431`: `ctest --preset dev --output-on-failure` passou
  443/443 em 72.09 segundos.
- Marco P0 no working tree: primeiro CTest integral encontrou 6 expectativas
  smoke obsoletas em 2 suites e terminou 447/449 em 75.49 segundos.
- Apos reconciliar somente 6 expectativas canonicas, o CTest integral
  sequencial passou 449/449 em 63.68 segundos.
- O smoke focado do benchmark passou 1/1 em 0.08 segundo. Com esse novo caso,
  a matriz configurada atual tem 450 testes; a suite integral 450/450 ainda
  nao foi executada.
- Build dev completo passou em 11.48 segundos. Build do app afetado passou em
  13.36 segundos.
- Semgrep amplo: 468 targets, zero finding. Gitleaks: 1.41 GB, zero leak.
  TruffleHog: 8413 chunks, zero segredo verificado ou desconhecido.
- `ssa_qml_help_about_tests`: 1/1 em 1.58 segundos no gate final dos cinco
  fluxos pointer real.
- Smokes de popup 1180/1580: 2/2 em 1.10 segundos; imagens inspecionadas em
  `build/dev/popup-smoke-{1180,1580}/`.
- Grafo: suites presentation/popup 2/2 em 10.95 segundos; `all_qmllint` passou
  em 0.68 segundo. PNG com espaco/Unicode e URLs invalidas foram cobertos.
- O caso de substituicao de fonte com mesmo tamanho/mtime passou 50/50.
- Suite presentation/filter e contratos CSV/CLI/staging passaram focados.
- Semgrep e detect-secrets: zero finding bloqueante.
- Gitleaks e TruffleHog: zero segredo encontrado.
- CodeRabbit do fechamento funcional: 1 major e 1 minor, ambos corrigidos;
  gates repetidos.
- cppcheck manteve um falso positivo conhecido para referencia inicializada por
  `state_(state)` em `ColumnFilterViewModel`.

Os testes `ssa_gui_version` e `ssa_cli_version` passaram com `0.9.10`. A suite
443/443 desta reauditoria prova o codigo commitado em `d376431`. A suite
integral 449/449 prova o marco P0 anterior ao benchmark; o novo smoke passou
1/1 separadamente e elevou a matriz configurada para 450 testes. Nao existe
ainda prova integral 450/450, de commit, remote ou outra plataforma.

## Reauditoria Cursor GLM e OpenCode

Os dois relatorios recebidos usaram `d34f92d`. Cada finding foi reconferido no
HEAD `d376431`; nenhuma sugestao foi aceita apenas pela severidade alegada.

### Confirmados com impacto funcional ou de concorrencia

| ID consolidado | Evidencia no HEAD | Decisao |
| --- | --- | --- |
| `FILTER-DIFFERENT-SEMANTICS` | O HEAD possui a divergencia; o working tree serializa `!=valor` e preserva leitura legada e busca geral. | Resolvido e validado localmente no P0; falta commit/prova externa. |
| `DISTINCT-ADVANCED-TEXT-FILTERS` | O HEAD omite filtros avancados; o working tree aplica os filtros remanescentes e preserva a remocao do self-filter na fronteira presentation. | Resolvido e validado localmente no P0; falta commit/prova externa. |
| `DESKTOP-LOG-HANDLER-IO-LOCK` | O HEAD faz I/O sob mutex; o working tree usa estado compartilhado, reserva in-flight e drain fora do mutex global. | Resolvido e validado localmente no P0; resta uma janela Minor de perda de log no exato uninstall. |

### Confirmados como risco estrutural ou divida controlada

- `IMPORT-WORKFLOW-HUB` foi fechado nos commits `14485a9` e `627a075`: leitura
  e adaptacao SAM, mais streaming/mapping/escrita XLSX por chunks, agora usam
  resultados internos tipados. Sessao SQLite, catches, rollback, journal e
  consolidacao continuam no orquestrador para preservar atomicidade.
- `IMPORT-STAGER-HUB` foi separado localmente em `55c6bd8`: staging pode mutar
  somente copias owned pre-commit; apenas o consolidator move o corpus fonte
  post-commit. As validacoes de path ficam compartilhadas sem duplicacao.
- `ImportFileStager.cpp` possui 1364 linhas. Antes de qualquer split, separar a
  matriz de discovery/staging da consolidacao por um desenho com invariantes de
  path, identidade e cancelamento.
- `SsaColumnDisplayCatalog` associa as 85 larguras por key canonica, com valores
  preservados e teste de cardinalidade/sentinelas. O finding posicional esta
  resolvido no working tree.
- `SqliteSsaRepository` abre conexao por operacao. Isto preserva isolamento por
  thread e cancelamento; tratar como candidato de benchmark, nao como bug.
- `derivadasDiretas()` usa `SqlQueryBuilder::buildDirectDerivations()` com
  binding tipado; o SQL e a ordenacao foram preservados.
- `BrowseRequestCoordinator` usa diretamente `filters_.excludeScaSesSte()`;
  o cast concreto e a dereferencia sem check foram removidos no working tree.
- `completenessScore()` usa diretamente o `value` ja iterado, removendo lookup
  e alocacao redundantes sem alterar o score.
- O parser de timestamp de filename tenta parse a partir de cada digito. O
  custo quadratico e limitado pelo tamanho de filename; medir antes de ampliar
  o parser.
- `normalizeExistingSsaNumbers()` percorre toda a tabela na abertura da sessao
  de import incremental. E risco real de escala, mas requer benchmark e desenho
  de migracao/normalizacao, nao uma troca local especulativa.

### Refutados, intencionais ou obsoletos

- A6-1: nao existe `defaultWidth == 98` em `DomainTests.cpp`; o teste citado
  pertence ao round-trip de preferences e nao e pixel magic de dominio.
- B22-4: 1769 arquivos e corpus explicitamente aceito pelo stager; nao e o
  limite de selecao externa.
- C1 e C3: os trechos sao cadeias flat de dispatch, nao condicionais aninhados
  de profundidade 7/13. Podem ser melhorados por legibilidade, mas nao ha custo
  algoritmico relevante que justifique tabela ou wrapper agora.
- D6: presentation depender do facade `application::SsaWorkflowService` respeita
  a direcao de camadas atual; trocar por outra interface sem necessidade seria
  duplicacao de port.
- N6: o C++ preserva `-valor` como literal por contrato testado. Paridade com a
  negacao Python exige decisao de produto, nao correcao automatica.
- N8: `~` usa SafePattern restrito por contrato de seguranca; nao sera convertido
  em regex Python sem decisao explicita.
- A afirmacao de watchers com resultado Qt nao-trivial esta obsoleta: os fluxos
  principais migraram para `QFutureWatcher<void>` e estado sincronizado. Ainda
  existem oportunidades separadas de teardown/espera, sem reabrir o finding
  TSan ja resolvido.
- `RotatingLogWriter::rename` usa overload que lanca em falha; nao ignora erro.
  O truncamento UTF-8 e sua cobertura foram corrigidos no working tree. O custo
  de abrir o arquivo por linha permanece candidato de medicao, fora do P0.

## Pendencias ativas priorizadas

1. Produzir profiling valido do prefetch; `xctrace` nao oferece `Time Profiler`
   nesta instalacao e `CPU Counters` falhou com `DTServiceHub`/politica do
   kernel.
2. Canonizar `clang-tidy` macOS com sysroot e reproduzir IDs Semgrep antes de
   dividir fixtures.
3. Revalidar handles, PowerShell, packaging e URL UNC em plataformas reais.

Detalhes, criterios e itens de prioridade menor ficam em
`RECOVERY_BACKLOG.md`. O plano executavel fica em
`docs/plans/2026-07-17-v0.9.10-audit-handoff.md`. O plano anterior
`docs/plans/2026-07-17-v0.9.10-follow-up.md` permanece como historico da
preparacao da release.

## Remotes e publicacao

| Remote | Provedor | Funcao | Estado confirmado |
| --- | --- | --- | --- |
| `origin` | GitLab | Repositorio e CI primarios | push de `b2369ac` bloqueado por OAuth `invalid_grant`; local 46 commits a frente |
| `bitbucket` | Bitbucket | Mirror obrigatorio | `b2369ac` confirmado em `master`; divergencia `0/0`; tag `v0.9.10` preservada |
| `gh` | GitHub | Mirror inativo | HTTP 403; conta suspensa |

Todo fetch ou pull operacional vem de `origin`:

```bash
git fetch origin master
git pull --ff-only origin master
```

Nunca usar Bitbucket ou GitHub como fonte de pull. Um pedido de commit inclui
push para `origin` e `bitbucket`, seguido de `git ls-remote` nos dois. Tags
novas tambem devem ser publicadas e verificadas nos dois remotes.

## Estado externo

- GitLab CI pode falhar instantaneamente por `ci_quota_exceeded`; isso nao e
  diagnostico de codigo.
- Bitbucket Pipelines permanece sujeito a cota mensal compartilhada.
- GitHub Actions e environment `release` continuam indisponiveis enquanto a
  conta responder HTTP 403.
- Windows, Linux e pacotes de distribuicao nao foram revalidados nesta
  preparacao documental.

Este snapshot distingue implementacao local, commit, validacao local e prova
externa. Execute novamente os comandos ao vivo antes de afirmar estado remoto.

Owner screen rules: all of them in docs/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
