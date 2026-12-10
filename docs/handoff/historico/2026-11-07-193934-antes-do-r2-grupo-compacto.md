# Handoff consolidado (2026-11-06 ~19:50). Historico integral: `.clawness/handoffs/done/2026-11-06-194649-historico-completo-das-fatias-1-a-5.md`
**Autostart:** yes
REGRA DO DONO: nada daqui se encurta sem arquivar a copia integral em `handoffs/done/`; atualizar a cada etapa.

## Onde estamos
Repo `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp`, branch `rev`, HEAD `4a7be50` sobre `b82904f`. SEM PUSH (so com ordem do
dono; commits locais livres). Commits locais: 3bffb9a fatia 1+2A | 7d910ad testes QML 180 s | b04e266 chave por planilha |
0735020 4A lote | bad9064 4B gravacao por campo | 3491b2e revisao Codex | cd54f17 4C grafia de vazio | 03dc1ff hook cppcheck por
host (`scripts/dev-build-dir.sh`) | daead4e fatia 5 (execucao so por `semana_executada`) | f37de10+084efd1 L1 (corte de 64 nao
separa arquivos de mesma data) | 46a894d, a0b232a, 0fbb7de, 4a7be50 docs/gitignore (`/.clawness/` ignorado).
Suite completa: 954/954 (ultima rodada, antes dos commits so de docs).
**Commit 47c3ca0 (2026-11-06 ~20:15, local):** limites de XML em `XlsxPackage.cpp` (streamed 96->200 MB, total 96->200 MB,
entrada em memoria 32->64 MB) + teste "spreadsheet import reads a report with 40 MB of shared strings and a 100 MB sheet" +
linha no CHANGELOG. O outro limite que faltava era o de 32768 caracteres por CELULA (`XlsxWorkbookReader.cpp:153`, igual ao
Excel): meu teste usava 1 string de 40 MB; trocado por 40.960 strings de 1 KB (limite de celula mantido). Teste verde (9,7 s);
`ctest -L import`: 485/485 (3 skipped: 466, 467, 521, ja eram). clang-format ok. Working tree limpo.

## Rodada 2026-11-06 noite (feita)
- 47c3ca0 limites XML; 6c8e080 mapeador: planilha SEM coluna `numero_ssa*` vira HeaderNotRecognized (ignorada+preservada) em vez de
  RequiredColumnsMissing (`SsaSpreadsheetMapper.cpp:~598`). Causa do rel2: `Planilla de Puntos de la UTR` (cabecalho UTR/ITEM/RTUNO/
  DESCRICAO/Origem/STS/Destino: DESCRICAO conta como identidade + 3 apelidos). Atomicidade do `--force-rescan` MANTIDA (Codex
  read-only confirmou: sem ela o banco publicado perderia SSAs exclusivas do arquivo recusado). Suite completa 957/957 (5 skipped).
  Teste do fluxo: "full rescan imports valid workbooks next to a sheet with no SSA number column"; do mapeador: "a sheet with no SSA
  number column is not recognized...". Release NAO recompilado com a correcao (rel3 rodou sem a Planilla, movida p/ `.clawness/work/excluded/`).
- rel3 (Release, 2.119 arquivos, com dev build rodando em paralelo): exit 0, 1202 s, pico 4,4 GB, banco 1,71 GB, `quick_check ok`,
  102.017 SSAs inseridas, rejected=0 failed=0 ignored=21. Banco: `scratchpad\full\rel3.db` (sessao 088a6e55; copiar antes de a pasta sumir).
- Comparacao com `~\.ssaconsultarapida\data\ssas.db` (04/11): mesmos 102.017 SSAs; STE com semana executada 22.298 -> 88.644 de 90.166;
  SES 1.194 -> 2.120 de 2.128; SCA 0 -> 2 de 1.598. 32 SSAs mudam de situacao (SCA->APL 21, STE->SAS 6, SCA->SCS 2, SCA->SPG 1, SCS->APG 1,
  STE->SAD 1) e TODAS tem como ultima fonte antiga `Consulta SSA - 30-07-2026_0311PM` (31) ou `SSAs Pendentes Geral - 30-07-2026_1130AM`
  (1), arquivos que nao existem em pasta nenhuma: sem eles o banco novo mostra a observacao anterior. 59 SSAs antigas dependem desses
  2 arquivos. Arquivo de 12-06 agora entra (1 registro em ssa_source_files). DECISAO DO DONO: instalar o banco novo perde o estado mais
  novo dessas 32 SSAs a menos que os arquivos sejam achados.

## Rodada 2026-11-07 (madrugada)
- DONO: "pode fazer o que precisa sem [os 2 arquivos ausentes]; depois vejo de onde pegar". Lista das 59 SSAs por arquivo/area/periodo:
  `.clawness/work/ssas-dependentes-de-arquivos-ausentes.md` (ignorado pelo Git). Nao perguntar mais sobre isso ate ele voltar.
- Release recompilado com 6c8e080 (00:25). Prova com o exe: 3 planilhas boas + Planilla na mesma pasta, `--force-rescan`: exit 0, 1.340 linhas,
  ignored=1, Planilla preservada (antes: exit 1, banco vazio).
- ARMADILHA: o import MOVE os validos para `<pasta>/processadas`. `.clawness/work/sheets` agora tem 245 no topo e 1.874 em `processadas`;
  para nova releitura trazer tudo de volta ao topo (e manter a Planilla fora, em `.clawness/work/excluded/`).
- ERRO MEU: rodei `cmake --build <dir dev> --target all_qmllint` direto (sem ambiente MSVC): falha com `stddef.h`; arvore dev conferida
  depois pelo lazy script, ok. O hook `qmllint` do pre-commit (`build/dev`) continua quebrado no Windows: precisaria do ambiente MSVC.
- Proximo: `package-windows.ps1` completo (saida em `dist\windows\amd64\msvc\final\`), depois R2 (memoria: pico 4,4 GB, ver
  `SpreadsheetImportWorkflowPort.cpp` runRows/runEvents e `tools/ssa_import_memory_probe.cpp`) so como diagnostico + plano.

- PACOTE: `package-windows.ps1` (sem -SkipTests) faz build LIMPO do release e no `finally` APAGA a pasta `build\...\release` inteira
  (`package-windows.ps1:585`), junto com a saida de falha do ctest: por isso as duas tentativas ficaram sem causa. Tentativa de 00:3x falhou
  com "Windows tests failed with exit code 8" (ctest) e sem detalhe. Terceira em curso (~00:50), saida inteira em
  `scratchpad\package-full.txt` (`*>`). Release dir apagado, `ssa_cli_release_run.exe` tambem (recompilar se precisar).
- CAUSA DO TESTE QUE BLOQUEIA O PACOTE (provada em 00:5x, release): `ssa_qml_help_about_tests` (= antigo 904) falha em
  `HelpAboutQmlTest.cpp:1428` (`QTRY_COMPARE` do botao `statusCancelButton` = "Cancelando..." recebe "Cancelar"). `requestCancelAll`
  (`MainViewModel.cpp:297,309`) so grava "Cancelando..." se `hasActiveOperations()`, que IGNORA a bandeira `loading` (comentario P49,
  linha 349). O teste (linha 1417) so liga `status()->setLoading(true)`, sem trabalho real: passa so se sobrar atividade de fundo por
  acaso. Executavel direto: 22/22 em 5 s ou 21/22 em 8 s (3 de 4 falharam). NAO e regressao da importacao (falhava antes). Correcao
  proposta (NAO feita; teste existente e contrato): no teste, iniciar trabalho real antes do cancelar (ex. `HeldRescanPort` da linha 673) e
  depois liberar. Para ver a saida de testes GUI no Windows use `<exe> -o arquivo.txt,txt` (stdout nao e capturado).
- ARMADILHA PATH: `C:\Program Files\Cppcheck\Qt6Core.dll` vem ANTES do Qt do projeto no PATH desta maquina: `ctest` na sessao normal
  da `0xC0000139` em testes Qt; usar PATH minimo `C:\Qt\6.11.1\msvc2022_64\bin;C:\Qt\Tools\CMake_64\bin;C:\Windows\System32;C:\Windows`.
- PACOTE PRONTO (07/11 01:06) com `-SkipTests` a partir de `ad814e1` (arvore limpa, nome traz `ad814e104d4a`): `dist\windows\amd64\msvc\final\`
  zip 47,0 MB, instalador 30,7 MB, portatil 30,7 MB, pasta standalone; SHA256 dos 3 conferem com `SHA256SUMS`. 956/957 no release (so o teste
  acima falha). NAO e pacote "com testes verdes": refazer sem `-SkipTests` depois de corrigir o teste. macOS: rodar no clone do Mac.
- 07/11 tarde, ORDEM DO DONO: "desabilite o teste existente, marcar como deprecated e crie outro em seu lugar... corrija logo as pendencias".
  FEITO: 2640b29 teste `main_window_opens_closes_and_reopens_help_and_about` virou stub com QSKIP (deprecated) e o corpo, adaptado, e
  `main_window_menus_dialogs_and_cancel_with_running_work` (inicia rescan SEGURADO via `CapturingImportPort::holdRescans`, novo, padrao off,
  em `PresentationSmokeFakes.h`; guard `ReleaseHeldRescans` libera no teardown). Release: 9 de 10 execucoes diretas 22/22 (a falha foi em
  OUTRO teste, `column_selector_popup_tracks_trigger_and_clamps_to_overlay`, linha 881, `headerHandles.menu visible`, sob carga logo apos a
  maquina acordar: possivel 2o teste instavel, NAO investigado). Suite release: 953 + 4 "Timeout" de 5.234 s = SUSPENSAO DA MAQUINA (relogio
  pulou ~11 h), reexecutados passaram. 6d757e8 hook `qmllint` do pre-commit funciona no Windows (`lazy_scripts/build-windows.ps1 -Target`),
  rodar o hook pelo Git Bash (o `bash` do PowerShell e o do WSL). Orca removido de `~/.gemini/config/hooks.json` ({}) e
  `~/.qwen/settings.json` (so `hooks`; backups `*.bak-20261107-1515`). Pacote COM testes em curso (`scratchpad\package-full2.txt`).
- NAO FEITO (dependem do dono ou nao existem): R1 (copias parciais, sem spec), D6, contagem visivel STE/SES, checagem nome x metadado, D1-D4/D7/H13,
  R2 (so opcoes), `.sh` do hook block-heredoc p/ WSL/zsh, hook `y` real (interativo), Python `campos_rank` (fora do repo).
- R2 (hipotese NAO medida): memoria vem de `SsaImportRunRows` (`SsaImportConflictResolver.h:22`, `std::map<string, SsaImportGroup>` por SSA,
  linhas como `unordered_map<string,string>` ~60 colunas) + `resolve()` que materializa `ResolvedSsaImportRows` com 4 vetores de mapas
  (rows, newestOpen, oldestTerminal, fieldOwners) enquanto os grupos so sao liberados aos poucos. O probe comenta "owner accepted the cost"
  (250k linhas = +1,25 GB Linux). Opcoes para propor ao dono (sem editar antes de aprovar): (a) so medir com o probe e deixar; (b) gravar
  em lotes por faixa de SSA (muda ordem de escrita, risco alto); (c) chaves de coluna internadas/vetor posicional no lugar de unordered_map.

## Rodada 2026-11-07 (tarde/noite, HEAD 6a7e398, SEM PUSH)
- PACOTE COM TESTES VERDES: `package-windows.ps1` sem -SkipTests a partir de 6d757e8: ctest 957/957 (5 skipped: 355, 466, 467, 521, 824),
  zip 49,3 MB / instalador 32,2 MB / portatil 32,2 MB + pasta standalone em `dist\windows\amd64\msvc\final\` (nome traz `6d757e826bc6`);
  SHA256 dos 3 conferem. Nao inclui 6a7e398 (so teste). macOS: rodar no clone do Mac.
- 2o TESTE INSTAVEL RESOLVIDO (6a7e398): `column_selector_popup_tracks_trigger_and_clamps_to_overlay` falhava 18 de 24 sob carga (8
  processos em paralelo, `QT_QPA_PLATFORM=offscreen`, exe direto com PATH minimo). CAUSA MEDIDA: o `Row` do cabecalho (`SsaTable.qml`
  headerRow) so posiciona as celulas no proximo polish; antes disso todas ficam em x=0; o clique direito no centro de `numero_ssa`
  caia na celula empilhada por cima (`descricao_execucao` idx=14 x=0 w=360) e abria o menu dela. NAO era defeito do app para o usuario.
  Correcao: `QVERIFY(QQuickTest::qWaitForPolish(window))` antes de `openHeaderMenu` + `Qt6::QuickTest` no alvo (CMakeLists.txt; backup em
  `.clawness/backups/CMakeLists.20261107-*.txt`). Depois: 0 de 24, exe completo 22/22 (1 skipped, o deprecado), `ctest -R
  ssa_qml_help_about_tests` ok. Codex read-only revisou: 0 problemas, nenhum outro teste de `tests/smoke` tem a mesma corrida.
  HIPOTESE REFUTADA (nao repetir): trocar `model: root.tableColumns` por `.length` no Repeater nao mudou nada (18/24 igual).
  `cmake-format` NAO roda neste ambiente (ValueError do `re.Scanner` no Python 3.15 do uv); quebrei a linha do CMake a mao.
- R2 CORRIGIDO: a hipotese "grupos so liberados aos poucos" estava ERRADA. `SsaImportRunRows::resolve()` apaga cada grupo ao materializar
  (`SsaImportConflictResolver.cpp:81-101`, comentario do autor). Codex (leitura de codigo + tamanhos MSVC-STL): `groups_` domina,
  ~30-45 KiB por SSA (ESTIMATIVA) = 2,9-4,4 GiB para 102 mil SSAs; `ResolvedSsaImportRows` ~20-25 KiB/SSA e segundo maior; RSS pode
  ficar alto por retencao do alocador. Grupos nao podem ser liberados antes de ler todos os arquivos (SSA repetida em outra planilha).
  O probe usa so 4 colunas, nao representa 60. Opcoes (nada editado): (a) escrever em lotes na ordem do mapa (risco baixo/medio, ganho
  limitado); (b) compactar campos por indice de catalogo (risco medio/alto, maior ganho); (c) particoes em disco (alto risco). PROXIMO
  PASSO do R2: telemetria de alocacao por fase no corpus real antes de escolher.
- ARMADILHA: o hook block-heredoc barrou um `git commit` com heredoc da sessao anterior (15:25); nesta sessao nenhum heredoc foi usado.
  Os terminais fecharam as 15:26 por evento do Windows (Restart Manager: Explorer nao encerrou), nao por script do projeto.
- ARMADILHA: `Remove-Item` com aspas/PATH na mesma linha do PowerShell foi bloqueado pela ferramenta; usar pasta nova em vez de apagar.

## Proxima acao (imediata)
(Atualizado 2026-11-07 noite: pacote verde feito; teste instavel resolvido; falta decisao do dono sobre push, banco novo e os 2 arquivos
ausentes; proximo trabalho tecnico livre: R2 telemetria por fase. Texto anterior mantido abaixo.)
(Ver "Rodada 2026-11-06 noite": releitura feita. Falta: dono decidir instalar banco novo / achar os 2 arquivos; recompilar release
com 6c8e080 e repetir uma releitura se quiser provar sem remover a Planilla; refazer o pacote; pendencias abaixo. Texto antigo abaixo.)
(Limites+teste ja commitados; release compilado 20:31; `ssa_cli_release_run.exe` copiado; releitura `rel2` iniciada ~20:35 com
`scratchpad\measure-full.ps1` -Tag rel2, saida em `scratchpad\full\rel2.*`; rel2 FALHOU em 385 s, banco vazio: 1 arquivo nao-SSA
(`Planilla de Puntos de la UTR...xlsx`, de Downloads) faz o importador recusar o LOTE INTEIRO (`required_columns_missing`,
rejected=2115, nada gravado; provado com 3 planilhas boas +/- ela). Movido para `.clawness/work/excluded/`; relancado como
`rel3` ~20:50 (2.119 arquivos). Achado a levar ao dono: um arquivo invalido bloqueia todo o lote (decisao/defeito?); se a sessao acabou, refazer: o script esta copiado em
`.clawness\work\scripts\measure-full.ps1` com caminhos antigos.) Passos originais, ja feitos ate a releitura: copiar `release\ssa_consulta_rapida_cli.exe` para `release\ssa_cli_release_run.exe`; refazer a releitura:
banco vazio + `--force-rescan --docs-dir %USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\.clawness\work\sheets`
(modelo: `scratchpad\measure-full.ps1`; ~26+ min); comparar com o banco operacional (contagem STE/SES e SSAs que mudam de
situacao, consultas em `scratchpad\measure-l1.sql`); so entao `install-new-database.ps1 -Apply` (hoje so simulacao, exige ordem do dono).

## O que o dono decidiu (vigente)
[correcao 2026-12-09: D8 e D9 sao do dono; D14 e a revisao da D13 foram escolha do agente (Claude), nao
do dono; D10, D12 e D13 foram decididas pelo agente a pedido do dono; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:910 (D100)]
D8: trocar os testes que fixavam o congelamento da terminal e o fallback de semana (cada um tem comentario "Slice 4 (D8)" ou
"Slice 5"); D9: STE/SCA recebe todos os campos menos `situacao`; D10 procedencia da observacao que decide `situacao`; D12 empate
terminal pela regra de hoje; D13 REVISADA por mim (rank ausente/desatualizado = uma observacao; so rank danificado recusa);
D14 C++ unico escritor de `campos_rank`. Limite de XML: 200 MB ("o de 96 MB e subjetivo"). Ordem de data do arquivo fica nome >
modificacao > criacao (medido; ver control list). "Dane-se se arquivos nao estao ali": usar as 3 pastas de teste (copiadas em
`.clawness/work/sheets/`, 2.120 arquivos, manifesto `.clawness/work/sheets-manifest.tsv`); NUNCA citar essas pastas no projeto.
Defeitos graves primeiro, desempenho (R2) e copias parciais (R1) depois. Nomes novos em ingles; nao renomear o que existe.

## Medido (dado real)
- 2 planilhas de 01-07-2026, 3 ordens, 21.252 SSAs: zero diferencas em colunas de negocio, `campos_rank` e `valores_originais`
  (antes 5.809 SSAs). Scripts: `scratchpad\order-real.ps1`, `.clawness\work\import-audit-2026-11-05\order_compare.sh`.
- Releitura Release das 2.076 planilhas da pasta home: 26 min, pico 3,5 GB, banco 1,7 GB, `quick_check ok`; salvo em
  `~\.ssaconsultarapida\data\novo-banco-2026-11-06\`. STE com semana executada 25% -> 98%; SES 1.194 -> 2.120 de 2.128.
  Medicoes antigas (100 min+) eram Debug. L1: 914 SSAs (0,9%); `campos_rank` media 239 bytes. `docProps` do xlsx: data fixa
  inutil; mtime bate com o nome em 84%, criacao em 0%.
- Arquivos que o banco antigo cita e nao existem em nenhuma pasta: `Consulta SSA - 30-07-2026_0311PM` (57 SSAs), `Pending
  General SSAs - 28-07-2026_0917AM`, `SSAs Pendentes Geral - 30-07-2026_1130AM`. O de 12-06 (8 SSAs) existe mas e rejeitado.

## Pendencias (fora o proximo passo)
D6 contagem x rotulo (dono); contagem visivel de STE/SES sem semana executada (decisao de tela); R1 copias parciais 3/6/10 min;
R2 desempenho (memoria cresce); checagem de integridade nome x metadado (dono nao decidiu); `qmllint` do pre-commit ainda aponta
para `build/dev` (arvore velha do WSL, nao apagada); Orca ainda em `~/.gemini/config/hooks.json` e `~/.qwen/settings.json`
(prompt pronto em `~\.claude\hooks\remove-orca-other-tools-prompt.md`); `.sh` do hook block-heredoc para WSL/zsh nao escrito;
hook `y` real nao testado; Python conta `campos_rank` no desempate (fora do repo); L1 residual so em importacoes posteriores.

## Perguntas abertas ao dono
Instalar o banco novo? D6? Onde estao os 3 arquivos de 28/30-07 (ou ignorar)? Posso fazer push? Checagem nome x metadado?
Antigas: D1 eventos, D2 derivadas, D3 aviso H6, D4 prazo em ingles, H13, D7 rejeicoes fora da transacao.

## Regras e armadilhas
Nenhum dado se perde; vazio nunca apaga; mesmas planilhas = mesmo banco em qualquer ordem; original do SAM intacto; STE/SCA nunca
reabre; `semana_programada` nunca e execucao; teste existente e contrato (so troco com autorizacao e comentario); PT-BR sem
acentos; NUNCA heredoc (hook `block-heredoc` bloqueia; commit com `-m`); nunca `cmake --build` direto (usar o lazy script);
`Copy-Item` mantem a data antiga e o ninja nao recompila (tocar `LastWriteTime`); Catch2 escapa virgula `\,`; sem tentativa e erro:
simular antes de propor; Codex read-only (`codex exec -s read-only`) revisa spec/patch antes de commitar.
## Gravidade original (medida no banco real; e o motivo de tudo)
- Linha STE/SCA congelada inteira (`SsaImportPolicy.cpp:1313,1382`; Python `database_upsert_logic.py:1412`): ~66 mil SSAs sem
  semana executada, execucao parcial, prazo e tempos executados que EXISTEM nas planilhas; 11.656 sem desvio; 734 de 1.558
  datas exatas de execucao (atividade especial) perdidas. Planilha mais antiga descartada inteira (`:1317`): 926 SES.
  Colunas com dois significados (justificativa, numero_desvios, num_reprogramacoes, Desde/Ate por posicao). Derivadas gravam
  NULL em `derivada_de`. Numeros e arquivo:linha: `.clawness/work/import-audit-2026-11-05/RESULTS.md`, `codex-audit.md`.
  Corrigido pelas fatias 4A-4C e 5; continuam abertos: contagem x rotulo (D6), derivadas (D2), eventos (D1).

## Scripts salvos (a pasta temporaria da sessao some)
`.clawness/work/scripts/`: `order-real.ps1` (experimento das 2 planilhas em 3 ordens), `measure-full.ps1` (releitura completa com
tempo e memoria; parametros `-Exe -Tag`), `measure-l1.sql` (L1 e tamanho do rank), `date-sources.ps1` e `date-sources2.ps1`
(nome x mtime x criacao x docProps), `union-run.ps1` (uniao das 3 pastas), `add-extra.ps1`, `red-green-4a.ps1`,
`red-green-owner.ps1`, `build-test-collect.ps1`, `build-full-suite.ps1` (build dev + ctest; cria `ctest-full.txt`), `static-4b.ps1`
(cppcheck/semgrep/gitleaks), `4a-src.patch` e `remove-orca-other-tools-prompt.md`. O script do hook fica so em
`~/.claude/hooks/` (o proprio hook bloqueia comandos que o citam). Os scripts apontam para a pasta temporaria antiga: ajustar a
variavel `$s` (e os caminhos `scratchpad\`) para um caminho novo antes de rodar.

## Pacote de teste (estado antigo, NAO resolvido)
`package-windows.ps1` COMPLETO falhou so no teste 904 `ssa_qml_help_about_tests` (causa NAO provada: faltou a saida da falha;
os limites QML agora sao 180 s e o 901 passou a 34 s). `-SkipTests` gerou instalador/portatil/zip em
`dist\windows\amd64\msvc\final\` (~23:55 de 05/11) a partir da arvore SUJA: o hash `b82904f1c50a` no nome nao identifica o codigo.
Refazer o pacote depois das correcoes. macOS: `./scripts/package-macos.sh` na raiz do clone do Mac.

## Hooks e ferramentas (estado)
Hook `block-heredoc` (so Claude e Codex): `~/.claude/hooks/block-heredoc.ps1`, registrado em `~/.claude/settings.json` (PreToolUse
Bash|PowerShell, timeout 15) e `~/.codex/hooks.json`; pede `y`+Enter numa janela nova (8 s, padrao bloquear). Hooks do Orca
removidos de Claude e Codex (backups `*.bak-20261106-*`). Revisores CLI: so `codex` e `agy` funcionam sem interacao. A sessao
Python `ssa-consulta-rapida-pyqt6-66` tem a lista de defeitos. O Python tem o mesmo congelamento: corrigir la e decisao do dono.
Prompt de partida original: `.clawness/work/import-audit-2026-11-05/NEXT-SESSION-PROMPT.md`.

Arquivos uteis: `docs/plans/2026-11-06-slice4-patch.md` (spec+glossario), `docs/plans/2026-11-04-control-list.md`,
`docs/plans/2026-11-05-import-correction-plan.md`, `.clawness/work/import-audit-2026-11-05/` (RESULTS.md, revisoes do Codex).
