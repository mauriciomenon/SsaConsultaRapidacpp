# Handoff (2026-11-08 ~15:00). Anteriores arquivados inteiros em `.clawness/handoffs/done/` (ultimo: `*-antes-do-commit-timeouts.md`)
**Autostart:** no
REGRAS DO DONO: em docs/contratos ACRESCENTAR, nunca TROCAR texto ("texto anterior, mantido"; conferir `git diff -U0 | grep '^-'`). LER os arquivos de verdade e dizer o que foi lido x nao lido. Nada daqui se encurta sem arquivar a copia em `handoffs/done/`. Nunca heredoc; so Edit/Write. Commit/push so com ordem explicita; "continue" generico nao autoriza editar nem commitar. Arquivos de config (CMakeLists.txt etc.): backup com data em `backups/` (ignorado) antes de editar. Sem branch/PR/worktree sem pedido dedicado.

## Onde estamos
Repo `C:\Users\<user>\gitlab\ssa_consulta_rapida_cpp`, branch `rev`, HEAD `a2ef4e2`, arvore LIMPA, publicado em GitLab e GitHub (hash identico nos dois com `git ls-remote`). Esta sessao: `555d572` docs (P63-P95), `dbea51a` setup aceita SSA repetida (P96 item 1), `5091b8b` ssas.db de 0 byte (item 3 parcial), `2ba61d7` itens 2/4/6 (banco em uso, cabecalho SQLite), `87c5db0` mtime unico em `writeWorkbook` (P97), `78f37c9` limpeza do setup com retry (item 6 CORRIGIDO), `a2ef4e2` timeouts maiores (P98: ctest infra 30->90 s, ssa_qml_* 180->540 s, RunHermeticGuiSmoke 12->60 s, RunDetailsTimeoutSmoke 40->120 s).
PACOTE DE TESTE gerado em 2026-11-08 ~15:48 do commit `a2ef4e2` (arvore limpa) em `dist\windows\amd64\msvc\final\` (instalador, `.exe` portatil, `.zip`, pasta standalone, `SHA256SUMS`; o de `6d757e8` foi para `previous\`): suite Release 965/965 (5 pulados por plataforma), hashes do instalador, do `.exe` e do `.zip` conferem com o `SHA256SUMS`, `--version` mostra 0.9.98 e o commit, e o standalone abre e sai com codigo 0 em ~6 s. NAO testado: instalar/desinstalar, extrair o zip, arm64, uso com banco real. Nao publicado.
Validado: suite 965/965 em 6 de 6 rodadas com a maquina livre. Sob CPU saturada (8 nucleos a 100%) 4 rodadas falharam 1, 1, 8 e 10 testes (volume do P55 e GUI/QML) ANTES dos timeouts novos; os timeouts novos NAO foram revalidados sob carga.

## Proxima acao
1. Revalidar os timeouts sob carga: rodar `ctest --test-dir build/windows/amd64/msvc/msvc2022_64/dev -j 6 --output-on-failure` com os 8 nucleos ocupados (ver o metodo no `RECOVERY_BACKLOG.md` P98) e gravar o NOME de cada falha. Se so sobrar o teste de volume do P55, decidir com o dono se ele merece timeout proprio.
2. Identificar os testes que falharam sem nome (rodadas 2 e 3 de 3, e 3, 7 e 8 de 8, enquanto havia builds ao lado) e `ssa_qt_database_switch_tests` (1 falha em ~14 rodadas; 0/96 isolado; falhou em 0,65 s, ou seja asserção).
3. P96 restante: item 3 para banco corrompido COM conteudo (`hasDatabase` so olha `is_regular_file`), item 5 (janela do sidecar de analytics, `DataSetupPort.cpp` ~315-325).

## Pendente do dono (nao agir sem resposta)
- Autorizar editar codigo do P86 (rescan recusa corpus > 1 GiB somado, `ImportFileStager.cpp:630`; corpus em 82-88%; plano: teto total so em `stageExternalFiles`).
- P88 (A: contagem invalida rejeita o arquivo / B: vira NULL com original) e P65.
- `gh auth refresh -h github.com` (token invalido: estado do PR #10 / MR !1 e do CI NAO foi lido). O `AGENTS.md` descreve os remotes diferente deste clone (origin busca no GitLab; remote `github`; sem `gitlab`).

## Armadilhas
- Build/teste: `./scripts/lazy_scripts/build-windows.ps1` (incremental) e `ctest --test-dir build/windows/amd64/msvc/msvc2022_64/dev`; testes Catch2 rodam direto em `ssa_integration_tests.exe "<nome>"`.
- Rodar builds ou loops de teste ao lado da suite contamina a medicao: medir sozinho.
- Nao rodados nesta sessao: semgrep, gitleaks, cppcheck, clang-tidy (so clang-format e os hooks do commit).
