# Handoff (2026-11-08 ~02:00). Anterior arquivado inteiro: `.clawness/handoffs/done/2026-11-08-014451-antes-do-handoff-p96.md`
**Autostart:** no
REGRAS DO DONO: em docs/contratos ACRESCENTAR, nunca TROCAR texto ("texto anterior, mantido"; conferir `git diff -U0 | grep '^-'`). LER os arquivos de verdade e dizer o que foi lido x nao lido. Nada daqui se encurta sem arquivar a copia em `handoffs/done/`. Nunca heredoc; so Edit/Write. Commit/push so com ordem explicita ("commit"); "continue" generico nao autoriza editar nem commitar. Sem branch/PR/worktree sem pedido dedicado.

## Onde estamos
Repo `C:\Users\<user>\gitlab\ssa_consulta_rapida_cpp`, branch `rev`, HEAD `87c5db0` ja publicado em GitLab e GitHub (refs conferidos com `git ls-remote`). Commits desta sessao: `555d572` docs (P63-P95), `dbea51a` setup aceita SSA repetida (P96 item 1), `5091b8b` ssas.db de 0 byte (item 3 parcial), `2ba61d7` itens 2/4/6, `87c5db0` testes do P97 (mtime unico em `writeWorkbook`).
**NAO commitado (aguarda "commit")**: `src/infra/import/DataSetupPort.cpp` (`removeAllWithRetry`: ate 10 x 100 ms na limpeza), `tests/integration/SpreadsheetImportWorkflowPortTests.cpp` (teste novo "cleans its private folders although a scanner holds a file", vermelho com "being used by another process" antes da correcao), `CHANGELOG.md`, `RECOVERY_BACKLOG.md` (P96 item 6 CORRIGIDO), `docs/contracts/ssa-import.md`. Validado: 3 testes de limpeza 0/30, suite 965/965 na 1a de 3 rodadas; a rodada 2 falhou em 1 teste NAO identificado (o filtro so imprimia o total) e a 3 ainda rodava (tarefa de fundo `b8cxxu4o8`, saida em `%TEMP%\claude\...\tasks\b8cxxu4o8.output`). Portanto a suite NAO esta provada 100% estavel; nao afirmar "verde" antes de identificar essa falha.

## Proxima acao
1. Identificar a falha da rodada 2: `ctest --test-dir build/windows/amd64/msvc/msvc2022_64/dev -j 6 --output-on-failure` em loop ate falhar e guardar o texto (nao so o total). Se for flaky ja conhecido, registrar no backlog; se for novo, investigar antes de commitar. Com "commit" do dono: commitar os 5 arquivos acima, `git push`, `git ls-remote` nos dois remotes.
2. Investigar `ssa_qt_database_switch_tests`: falhou 1 vez em ~14 rodadas da suite com `-j 6` (0/96 isolado e com 8 em paralelo; a falha durou 0,65 s, entao e asserção, nao timeout). Pegar o texto com `ctest -j 6 --output-on-failure` em loop. Tambem ha 2 falhas NAO identificadas (rodadas 7 e 8 do loop anterior a correcao).
3. P96 restante: item 3 para banco corrompido COM conteudo (`hasDatabase` so olha `is_regular_file`), item 5 (janela do sidecar de analytics, `DataSetupPort.cpp` ~315-325).

## Pendente do dono (nao agir sem resposta)
- Autorizar editar codigo do P86 (rescan recusa corpus > 1 GiB somado, `ImportFileStager.cpp:630`; corpus em 82-88%; plano: teto total so em `stageExternalFiles`).
- P88 (A: contagem invalida rejeita o arquivo / B: vira NULL com original) e P65.
- `gh auth refresh -h github.com` (token invalido: estado do PR #10 e do CI NAO foi lido). O `AGENTS.md` descreve os remotes diferente deste clone (origin busca no GitLab; remote `github`; sem `gitlab`).

## Armadilhas
- Build/teste: `./scripts/lazy_scripts/build-windows.ps1` (incremental) e `ctest --test-dir build/windows/amd64/msvc/msvc2022_64/dev`; testes Catch2 rodam direto em `ssa_integration_tests.exe "<nome>"`.
- Nao rodados nesta sessao: semgrep, gitleaks, cppcheck, clang-tidy (so clang-format). Scratchpad da sessao some; nada importante fica nele.
