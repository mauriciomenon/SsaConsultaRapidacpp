# Historico das regras do AGENTS.md

Texto que saiu do `AGENTS.md` em 2026-12-15 (reorganizacao dos controles, ordem do dono; proposta do agy 7.1),
palavra por palavra. No `AGENTS.md` ficou o texto atual de cada regra. Origem: `AGENTS.md` do commit 3c39a3ef,
linhas 203-210 (testes lentos, antes da base por teste), 219-220 (trava com o nome antigo) e 238-242 (pasta de
build `build\windows`, superada em 2026-11-12).

- (Dono 2026-12-14) Os 7 testes lentos de tela (`help_about`, `advanced_popup`, `activity_analytics`,
  `analytics_charts`, `activity_analytics_window`, `workflow_progress_dialog`, `frozen_search`) nao tem `TIMEOUT`
  fixo: rodar a suite com `scripts\lazy_scripts\test-windows.ps1`, que mede energia (bateria), CPU e memoria e passa
  `ctest --timeout`; sem ele vale `SSA_SLOW_TEST_TIMEOUT` (400 s, `CMakeLists.txt`). Nunca subir timeout como
  correcao. Build, pacote e testes avisam quando a maquina esta na bateria (`scripts/lib/host_load.ps1`). O runner
  tambem mede a velocidade real rodando antes um teste curto de referencia (`workflow_progress_dialog`, 5 s) e
  multiplica o padrao pela razao; o CI do Windows usa o mesmo runner (no CI o `help_about` variou 255, 324 e mais de
  400 s entre rodadas, e o teste curto 5,1, 6,2 e 8,4 s).

- (Dono 2026-12-14) Teste ou assert removido falha no CI (job `test-guard`, `scripts/checks/test_guard.py`) e no hook
  `test-guard` do pre-commit, a menos que a ordem do dono esteja em `docs/development/approved-test-removals.md`.

- Windows (2026-11-11): o preset `dev` aponta para `build/Windows/native/dev`, mas os scripts compilam em
  `build\windows\<arch>\<toolchain>\<kit>\dev`. Validar com
  `ctest --test-dir build\windows\amd64\msvc\msvc2022_64\dev --output-on-failure --no-tests=error`.
  Os presets de teste falham quando nao acham testes (`noTestsAction: error`): antes passavam vazios.
  (Superado em 2026-11-12 pela entrada seguinte, pasta `build\w\...`; o texto fica como registro.)
