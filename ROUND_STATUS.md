# Status Da Rodada

## Branch `v0.9.113-dev` - 2026-12-16 18h05 (vale esta secao)

- Release 0.9.112 publicado: tag `v0.9.112` (-> `b0e15d5d`), merge da PR #19 `1353d3b3` no `master` (GitLab = GitHub),
  `gh release` Latest so Windows 11; resultado inteiro em `docs/release-notes-v0.9.112.md`, secao "Resultado do release
  0.9.112". CI do `master` no conteudo do release: 7 jobs verdes (run 49893383211).
- Ramos: so `master` e `v0.9.113-dev` (criado do `master` com ordem do dono); os mortos foram apagados nos dois
  remotos e no clone.
- Primeiros commits do `v0.9.113-dev`: versao 0.9.113, `*.bkp` no `.gitignore`, resultado do release.
- Fila da 0.9.113: P181 (pedidos do dono de 16/12 16h: unidade no rotulo, "Linhas por pagina", ordem dos filtros,
  textos curtos, compacto automatico e o piso de 136 px no primeiro build de teste, espaco entre as metades de
  Detalhes), as copias do jscpd (`docs/plans/2026-12-15-p166d-copias.md`), P157 (texto do popup "sem dado"), P143 N8.

## Branch `v0.9.112-dev` - 2026-12-16 16h10

- Publicado `df899bf6` (GitLab = GitHub). Depois do `40e6c23e`: `4bc344f1` (log do QtTest visivel no CI Windows),
  `e95b6bfa` (Detalhes: rotulos curtos numa linha, escolha (b) do dono), `ed0503c6` (contagem/lista substituida
  esperada no encerramento), `5503d5de` (cartao de semana escondido nao estreita a grade), `df899bf6` (docs, regra 99).
- Testes: etapas 17/17 (3 vezes), analytics_charts passou (213 s), slots de Preferencias do help_about passaram;
  advanced_popup falhou 2 vezes com a CPU em 99% no isExposed (N8 do P143) e passou 2 de 2 sozinho.
- Proximo: revisoes Codex/pi/OpenCode, CI, merge da PR #19 e release 0.9.112 (so Windows 11); depois `v0.9.113-dev`
  com as copias do jscpd.

## Branch `v0.9.112-dev` - 2026-12-16 14h55

- Commits sobre `9d4e66df`: `c1bd2795` telas do agy (menus, "Compactar banco", Serie a esquerda, larguras padrao das
  Preferencias, nome inteiro nas listas, botao compacto/normal, popup dos cards de etapa) com 4 testes corrigidos pelo
  Claude; `d457f826` leitura da janela principal espera a gravacao da importacao (P180 (b), `MainWindowRead`);
  `1972d83b` barra anda 80 -> 88 na gravacao (P180 (d), subagente); `4e02068c` achados de Codex/pi/OpenCode (lista
  do card no refresh, tela da janela de progresso, teste da ligacao no Main) e `upload.svg` sem uso removido; e docs.
- Testes: C++ 517/517 (infra, domain, application, cli, etapas, apresentacao); QML: advanced_popup, analytics_charts,
  help_about passaram depois das correcoes; teste novo da ligacao do Main visto falhando sem a linha. Suite completa:
  rodando depois do push.
- Revisores da rodada `73487e6a..9d4e66df`: Codex (4 achados), pi (7), OpenCode (5), omp estourou 30 min sem saida.
- Aberto para o dono: Preferencias > Detalhes com 2 rotulos em duas linhas (o agy mediu: uma linha + metades iguais +
  caixa "Campos" de 163-186 px nao cabem na janela de 800 px); achados baixos em P157 do backlog.
- WAL: nao e opcao (contrato `docs/contracts/sqlite-schema.md:247-248`), corrigido no P180.

## Branch `v0.9.112-dev` - 2026-12-16 13h35

- Commits locais sobre `73487e6a` (push nesta rodada): `ad4ae5aa` cartoes de semana (piso da grade, os dois cartoes
  num arquivo so `AdvancedWeekRangeCard.qml`, teste novo visto falhando); `f4f02b59` constantes `kProgress*` da
  importacao (revisao Sonnet das PRs #20/#21); `589518cd` papeis de nome inteiro (P179 (7), C++); `68730904` janela
  de progresso sem dona (P180 (1)); `e3089e56` seta de importar para baixo (ordem do dono); `8d048fce` lista dos
  cards de etapa, porta/SQLite/view model (P157 (2), subagente, compilado e testado pelo Claude); e o commit de docs.
- Testes: build e qmllint ok; area (116 testes pelo runner, 13h1x) 115/116, a falha era real: a primeira versao da
  juncao dos cartoes lia o filtro em cache na troca de aba (`week_cards_reload_drafts_when_the_tab_week_changes`),
  corrigida, 33/33 sozinho; `ssa_qml_analytics_charts_tests` 331/331. As 3 falhas da suite das 12h18
  (advanced_popup, activity_analytics, help_about) nao se repetiram fora da carga (vitest de outra sessao, 22% de
  memoria livre). Suite completa: depois das telas do agy.
- Codex (revisao dos cartoes): correto e completo; 2 copias apontadas, corrigidas no `ad4ae5aa`.
- P180 aberto para o dono: leitura da janela principal bloqueada durante a gravacao da importacao (opcoes (a)-(d)).

## Branch `v0.9.112-dev` - 2026-12-16 12h20

- CI vermelho desde `7fb23f42` (runs 49800327818 e 49816220338; linux, macos e windows): o teste
  `test_grid_columns_have_no_label_column_and_cards_never_overlap` (`tst_AdvancedFilterLines.qml`) falha a 500 px. Causa
  medida: a coluna reservada do "..." deixou os cartoes de semana com intervalo aplicado 1 a 13 px mais largos que o piso
  da grade (92 larguras de 240 a 1400 px com problema, local). Correcao no working tree (sem commit as 12h20): piso por
  cartao (`minimumCardWidth`, `cardFloor`), `Theme.weekFieldWidth` (estava sem uso) no lugar do 70 solto, teste novo que
  falha sem a correcao. 0 larguras com problema depois. Build, qmllint e suite rodando
  (`Downloads\Temp\ssa_2026-12-16\build_e_suite_1.txt`).
- O portatil do almoco (`73487e6a`) tem esse defeito: com filtro de semana aplicado, em algumas larguras o "x" do cartao
  de semana passa da borda.
- Dono 12h10: push de meia em meia hora; abrir e mesclar PR depois de revisao externa, comentarios aplicados e todos
  respondidos; sempre registrar nos docs.
- Plan gate do Clawness: o modo automatico recusou gravar o desligamento global; script para o dono em
  `Downloads\Temp\clawness_guard_2026-12-16\desligar_plan_gate.ps1` (testado em copia, exit 0). Nota 12h31: o dono
  rodou; `~/.claude/clawness/config.json` com `plan_gate.enabled: false`, `gate_enabled()` = False conferido; backups
  `skills-backups\2026-12-16T12-30-49-0300-before/after-clawness-plan-gate-off`.

## Branch `v0.9.112-dev` - 2026-12-16 11h10 (vale esta secao)

- Publicado: GitLab = GitHub = `e1d0871f`. CI do `e1d0871f` na fila as 11h05 (o do `69d6b2ed` foi substituido); PR #19:
  codereviewbot sem revisao (limite do plano gratuito), sem outro comentario novo.
- Pedidos do dono das 11h no P179 do `RECOVERY_BACKLOG.md`; P168 resolvido (dono) e movido para os concluidos.
- Pacote do `e1d0871f` em construcao desde 11h05 para o teste do dono no almoco; ramos de trabalho: so `v0.9.112-dev`
  (os 5 ramos antigos ja mesclados no master seguem, apagar so com ordem do dono); nenhuma worktree.

## Branch `v0.9.112-dev` - 2026-12-16 10h50 (vale esta secao)

- Fusao autorizada pelo dono ("voce coordena e toma cuidado para nao ter sobreposicao e perdas"): `78dd79e5` (PR #20,
  `rescanInternal`) e `510e4256` (PR #21, `importDiscoveredFiles`), `--no-ff` local como as fusoes anteriores. Antes:
  `git merge-tree` sem conflito; depois: `git diff` mostra os dois lados inteiros. Suite completa 599/599 (10h30-10h42,
  sem standby). Publicado: GitLab = GitHub = `510e4256`; PRs #20 e #21 MERGED. Ramos apagados nos dois remotos e no
  clone (ordem do dono); `git worktree list` so o clone.
- Revisores automaticos das PRs #20 e #21: cubic, codereviewbot e Amazon Q sem achado real (o `assert` sugerido pelo
  Amazon Q nao entra: AGENTS.md, codigo defensivo); CodeRabbit so resumo (plano gratuito); Sourcery nao revisa
  repositorio privado; DeepSource C++ da PR #20 estourou o tempo do servico (sem medida oficial do R1000).
- Medida local (clang-tidy): `rescanInternal` 257 -> 169 linhas, 27 -> 19 desvios, cognitiva 67 -> 44;
  `importDiscoveredFiles` 823 -> 729, 65 -> 58, 225 -> 200. Passos de risco medio: proxima versao (dono).
- Clawness (repositorio `claude-plugins-custom`, commit local `fba99e8`, sem push): `access_guard.py` libera escrita so
  nas pastas de `additionalDirectories` do settings do usuario; a segunda regra do `guard.py` (settings do projeto),
  de outra sessao, voltou ao HEAD pelo script que o dono rodou.

## Branch `v0.9.112-dev` - 2026-12-16 09h50 (vale esta secao)

- Ramos de complexidade (P175), no clone principal, sem worktree: `v0.9.112-dev-rescan-internal` (`2651d343`, suite
  598/598, validacao externa sem diferenca de comportamento) com PR #20 para `v0.9.112-dev`, aberta para os revisores
  automaticos (pedido do dono 09h3x); `v0.9.112-dev-import-discovered-files` (`43711955`, sai do primeiro): so os
  passos de baixo risco aprovados (sinal de aviso calculado uma vez, avisos da planilha, guardas do staging, marcacao
  da consolidacao) e 1 teste novo dos contadores; `importDiscoveredFiles` 823 -> 729 linhas, 65 -> 58 desvios,
  cognitiva 225 -> 200 (clang-tidy); testes `import` 188/188. O resto (corpo do laco, escrita) espera o dono.
- Filtros avancados (`7fb23f42`, agy): caixa sem "=" e "..." termina onde termina a caixa com "..."; regra 98 do
  `docs/development/ui-rules-checklist.md` (geral para toda caixa assim, ordem do dono). Largura dos detalhes: o dono
  achou bom o 532 px que ele mesmo ajustou as 08h33; nada a mudar.
- Clawness: o dono aplicou a mudanca do `access_guard.py` (escrita nas pastas de `additionalDirectories` nao pede mais
  confirmacao); copia do script em `Downloads\Temp\clawness_guard_2026-12-16\`.

## Branch `v0.9.112-dev` - 2026-12-16 07h15 (vale esta secao)

- CI do `f960f73b` verde nos 3 sistemas (inclui o `a4b60d47`); vermelho so o DeepSource C++ (P175). Standby 02h08-06h08.
- Dono 06h2x: "ok 1-4, de acordo, mas os worktrees tem que ficar sob controle". Feito (`ec2a202f`, `8d0f6873`): secao
  "Rules" do AGENTS.md em `docs/development/agent-review-rules.md` (34,9 -> 27,8 KB); copias 25 e 35-36 do P166 (d)
  ficam; trava com caminho a partir da raiz do repositorio (global e SSA com o mesmo SHA-256); plano dos ramos de
  complexidade em `docs/plans/2026-12-16-complexidade-import.md`. Worktrees: nenhuma alem do clone; os ramos ficam no
  clone principal.
- Validacao externa das correcoes de ontem (agy, MiniMax M4, DeepSeek V4.1 Flash, Codex): 8 achados novos (2 P2, 6 P3),
  corrigidos em `db250146` e `8e80fd74` (copia velha do banco, variavel que vazava, cerca de codigo e separador no
  `backlog_check.py`, `tools/` no hook do cppcheck, "Cancelando..." repetido). Os 2 testes de dados reais passam a
  rodar tambem nos testes do pacote.
- Testes: `presentation|help|qml|prefs` 102/104; os 2 que estouraram (`ssa_qml_analytics_charts_tests` 173 s,
  `ssa_qml_activity_analytics_window_tests` 205 s, fator 1,57) rodaram com 4 revisores externos abertos depois da
  medicao; sozinhos passaram (68 s e 96 s, fator 1,23).
- Publicado: GitLab = GitHub = `8e80fd74` (07h09). Pacote do `8e80fd74` (rc 0, 07h09-08h12): testes do pacote
  596/596, e pela primeira vez os 2 testes de dados reais rodaram nele (so 218 e 311 ficaram de fora, como no CI). O
  build cruzou standby por "Idle Timeout" (07h13-07h15, 07h52-08h00); a fase de testes levou 267 s (273 s no pacote
  anterior) com fator 1,00, sem sinal de lentidao. Portatil em `Downloads\Temp\binarios_recentes` (SHA-256 4D8F1B4A...).
  Janela na copia do banco: NAO aberta; o dono abriu o portatil de `2894a5cb` pelo Explorer as 08h11 (regra: sem janela
  de teste com o dono presente).

## Branch `v0.9.112-dev` - 2026-12-15 23h (vale esta secao)

- Portatil de `d17921f7` aberto na copia do banco as 22h24 (dono fora, liberou a tela): 104764 SSAs, tabela e cartoes
  carregados, log sem `Activity analytics unavailable` nem `database is locked`; captura em
  `Downloads\Temp\pacote_2026-12-15\tela.png`.
- CI do `a2c745a0`: job `lint` falhou em `tools/ssa_import_memory_probe.cpp:92`. Causa: 30 arquivos deste clone estavam
  em CRLF (checkout de antes do `.gitattributes` `eol=lf`) e o clang-format local formatava a versao CRLF. Arquivos
  convertidos para LF (iguais ao indice, conferido por hash) e probe formatado (`d3a58d52`).
- P167 (2) feito (`08dace14`): o runner aponta os 2 testes de dados reais para copias; os 2 passaram aqui.
- Revisao externa do dia (pedido do dono): agy, omp, MiniMax M4, DeepSeek V4.1 Flash, Codex e 1 subagente. Corrigido:
  backlog-check em workflow proprio (`ci.yml` ignora `*.md`), `backlog_check.py` (5 brechas), hook do cppcheck
  (cabecalho, build velho), sidecar de analises (banco .sqlite nao pega o historico de outro), constantes em
  `MainViewModel.cpp`, `*.hpp` no lint (`7afc7067` e o commit seguinte). Plano das 48 copias do P166 (d):
  `docs/plans/2026-12-15-p166d-copias.md`.
- Testes (sem standby; o ultimo foi 21h26-22h22): suite dev completa 595/595 pelo runner as 23h11 (2012 s, fator 3,0,
  os 2 testes de dados reais rodaram); depois das correcoes, `infra|analytics` 385/385 e `infra|presentation|analytics|cli`
  437 com o MainViewModel novo. O teste novo do sidecar falhou com o codigo antigo e passou com o novo.
- Nota 2026-12-16 00h10: portatil de `2894a5cb` (SHA-256 F282AB08...) em `Downloads\Temp\binarios_recentes`, testes do
  pacote 596/596 sem standby, aberto na copia do banco sem erro no log. CI do `2894a5cb`: Linux falhou no teste P132 de
  dois escritores (1 de 100, espera de 3 s) e o macOS no clazy (3 QString estaticos meus); os dois corrigidos em
  `a4b60d47` (trava tentada a cada 10 ms; `QLatin1StringView`), prefs 55/55 e o P132 20 vezes seguidas aqui.

## Branch `v0.9.112-dev` - 2026-12-15 19h45 (vale esta secao)

- Publicado: GitLab = GitHub = `376aec60`. Portatil de `d17921f7` em
  `Downloads\Temp\binarios_recentes\ssa_consulta_rapida_cpp-0.9.112-d17921f7999e-windows-amd64-msvc.exe` (SHA-256
  FF3F6644...); nao aberto na copia do banco (o dono estava com o app aberto). Testes do pacote 594/594, mas a rodada
  cruzou um standby (17h43-19h26): a prova valida e a suite dev 594/594 das 16h4x.
- Controles enxutos (proposta do agy 7.1/7.2 e regra global do dono de 2026-12-15): backlog 410 KB -> 46 KB, ROUND_STATUS
  282 KB -> 4 KB, handoff-atual 60 KB -> 2 KB; historico palavra por palavra em `docs/backlog/historico/` e
  `docs/handoff/historico/`; `scripts/checks/backlog_check.py` no pre-commit e no CI.
- P178 na camada platform (`ec6bc36a`); job `lint` no CI (clang-format 22.1.3 e shellcheck, `376aec60`); trava com
  self-test que passa no Linux (`d17921f7`); hook do cppcheck pula arquivo que este host nao compila.
- Proximo: abrir o portatil na copia do banco quando o dono liberar; P167 (2) testes sempre pulados; os 6 clones antigos
  do P166 que o jscpd acusa contra o master.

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

Secoes anteriores (ate 2026-12-14), palavra por palavra: `docs/handoff/historico/round-status-ate-2026-12-14.md`.
