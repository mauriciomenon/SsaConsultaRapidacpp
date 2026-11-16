# Handoff (detalhado a pedido do dono; manter COMPLETO e atualizado durante o trabalho)

Repo: C:\Users\<user>\gitlab\ssa_consulta_rapida_cpp, branch `rev`.
COMMITADO em 2026-11-06 por ordem do dono ("pode comitar... pode fazer 2 commits"), SEM PUSH
(AGENTS.md diz que commit inclui push; o dono tinha proibido push ate ordem explicita; push NAO feito,
perguntar):
  - 3bffb9a feat(import): fatia 1 + 2A juntas (24 arquivos, CMakeLists so com os arquivos novos)
  - 7d910ad test(qml): os 14 testes `qml` com TIMEOUT 180 (o dono mandou: "deixar em 180s")
  Sobre HEAD b82904f. `.clawness/` segue nao versionado de proposito. Backup do CMake:
  `CMakeLists.txt.bak-20261106-092732` (ignorado pelo git).
  Timeouts: eu NAO mudei nenhum; 901 era 30 s e 904/905 eram 180 s ja no HEAD. 12 testes subiram
  (15/30/45/50/60 -> 180), inclusive `ssa_qml_popup_rss` (benchmark;qml). Validado: build dev OK e
  `ctest -L qml` 14/14 (901 passou em 34,4 s, que antes estourava os 30 s).
  cppcheck: causa PROVADA: `build/dev` e uma arvore WSL velha (CMakeCache de 3/ago, `/usr/bin/c++`,
  `/mnt/c/...`); o hook fixa `build/dev/compile_commands.json`, que existe, entao o cppcheck do Windows
  junta `\mnt\c\...` ao caminho e dai "File is missing". A arvore Windows certa e
  `build/windows/amd64/msvc/msvc2022_64/dev`. Rodei o cppcheck nativo com as flags do hook nessa base:
  2 avisos, ambos ja no HEAD e fora do meu diff (`SamOrganizationalUnits.h:20` e
  `SqliteSsaImportWriter.cpp:1000` shadowVariable, linhas 976/999 do HEAD, arquivo que eu toquei).
  Nao corrigi (fora de escopo); o dono decide. Nao mexi no hook nem apaguei `build/dev`.

## ESTADO 2026-11-06 ~17:35 (o MAIS NOVO; dono OFFLINE; contexto da sessao acima de 90%: abrir sessao nova partindo daqui)
**Autostart:** yes
O QUE O DONO DECIDIU/DISSE NESTA ULTIMA RODADA:
- "dane-se se arquivos nao estao ali": os 3 arquivos de 28/30-07 que o banco antigo cita e nao existem em
  nenhuma pasta NAO sao problema do teste. Usar todas as planilhas das 3 pastas: `~\.ssaconsultarapida\docs_entrada`,
  `~\Downloads\docs_entrada` e `C:\Users\<user>\gitlab\ssa_consulta_rapida_pyqt6\docs_entrada` (+ `\processadas`).
  Essas pastas sao SO PARA TESTE: eu devo COPIAR tudo para uma pasta MINHA dentro do projeto e deixar no
  gitignore, para nunca ficar caminho fixo no projeto. FEITO: `.clawness\work\sheets\` (2.120 arquivos, 897 MB,
  manifesto `.clawness\work\sheets-manifest.tsv`) e `.gitignore` ganhou `/.clawness/` (ainda nao commitado). Nenhum
  arquivo versionado cita as pastas do dono (conferido com git grep).
- "limite de 96 MB e subjetivo, deixe em 200 MB" (`XlsxPackage.cpp`): EDITADO no working tree: streamed 96->200 MB,
  total 96->200 MB e, por necessidade (o `sharedStrings.xml` real de 12-06 tem 40,6 MB), entrada em memoria 32->64
  MB. Teste novo "spreadsheet import reads a report with 40 MB of shared strings and a 100 MB sheet"
  (`SpreadsheetImportWorkflowPortTests.cpp`, antes do teste "rejects files larger than 128 MiB"): vermelho com
  os limites antigos provado; COM os novos limites AINDA FALHA (`failed=1 operation_failed file=Consulta SSA -
  12-06-2026_1049AM.xlsx`, detalhe nao impresso: o INFO do teste agora imprime `result.diagnostic`; rodar
  `ctest -R "reads a report with 40 MB" --output-on-failure` e ler). Possivel causa a conferir: outro limite
  (linhas/celulas, memoria do `sharedStrings` ou o limite de arquivo de 128 MiB nao e esse). NAO COMMITADO: o
  teste esta vermelho.
- "Tempo de 26 min e inaceitavel perto da velocidade que tinhamos, mas primeiro resolver os defeitos GRAVISSIMOS":
  desempenho (R2) fica DEPOIS dos defeitos conceituais; registrado no plano.
- Releitura com a UNIAO falhou (`scratchpad\union-result.txt`: exit=1 em 190 s, banco 0 byte) porque o arquivo
  de 12-06 foi rejeitado pelo limite antigo e uma rodada `--force-rescan` com arquivo rejeitado nao publica
  nada (projetado). O executavel usado e a COPIA `release\ssa_cli_release_run.exe` com os limites ANTIGOS:
  recompilar o preset release (`scripts\lazy_scripts\build-windows.ps1 -Preset release`, ~9 min) depois que
  o teste ficar verde, copiar o exe e refazer a releitura sobre `.clawness\work\sheets\` (usar
  `scratchpad\measure-full.ps1`-like: banco vazio + `--force-rescan`).
PROXIMOS PASSOS (nesta ordem): (1) fazer o teste dos limites ficar verde e commitar (limites + teste +
.gitignore); (2) recompilar release e refazer a releitura sobre `.clawness\work\sheets\`; (3) comparar com o banco
operacional (contagem STE/SES e SSAs que mudam de situacao) e so entao rodar
`install-new-database.ps1` (hoje so simulacao; precisa da ordem do dono); (4) depois: desempenho R2.

## ESTADO 2026-11-06 ~17:00 (anterior; contexto em 86%)
**Autostart:** yes
- Banco NOVO (releitura de `~/.ssaconsultarapida/docs_entrada`, 2.076 arquivos, build RELEASE, 26 min,
  pico 3,5 GB, 1,7 GB, `quick_check ok`) salvo em `C:\Users\<user>\.ssaconsultarapida\data\novo-banco-2026-11-06\`
  (`ssas.db` + `ssas.analytics.db`). NAO FOI INSTALADO no lugar do operacional (`data\ssas.db` segue o antigo).
- Contagem pedida pelo dono (STE/SES com e sem `semana_executada`), antigo -> novo: STE 22.298/90.173 (25%)
  -> 88.644/90.166 (98%); SES 1.194/2.128 -> 2.120/2.128; SCA 0/1.622 -> 2/1.598. Mesmas 102.017 SSAs.
- POR QUE NAO INSTALEI: 32 SSAs mudam de situacao (29 STE/SCA viram abertas) porque o banco antigo cita
  arquivos que NAO estao na pasta relida: `Consulta SSA - 30-07-2026_0311PM.xlsx` (57 SSAs), `Pending General
  SSAs - 28-07-2026_0917AM.xlsx` (1), `SSAs Pendentes Geral - 30-07-2026_1130AM.xlsx` (1) e `Consulta SSA -
  12-06-2026_1049AM.xlsx` (8; existe em `Downloads\docs_entrada` mas o importador REJEITA: "xlsx entry too
  large: xl/sharedStrings.xml", limite de 32 MB por entrada XML em `XlsxPackage.cpp:63`, 96 MB total). Os
  outros 6 nomes citados sao copias "__1" de arquivos presentes (mesmo conteudo): nao faltam. ESPERA
  decisao do dono: (a) onde estao os 3 arquivos de 30-07/28-07; (b) subir o limite de 32 MB?; (c) so entao
  instalar (renomear, nao apagar, `ssas.db`, `ssas.analytics.db`, `ssas.search.db` para `*.bak-<data>`).
- Outra pasta de entrada: `C:\Users\<user>\Downloads\docs_entrada` (2.093 arquivos; 16 so la, 3 relevantes:
  o de 12-06 e 2 `SSAsDerivatedAndRelated_28-07`).
- L1 medido no banco novo: 914 SSAs / 1.320 celulas com 2 valores diferentes do mesmo arquivo-data em arquivos
  diferentes (0,9%); so importa se importados em lotes separados; a releitura completa roda tudo numa rodada.
  `campos_rank`: media 239 bytes, maximo 967 (~24 MB no total).
- Tempo REAL: as medicoes antigas eram Debug. Release: 26 min para tudo.
- Commits locais (sem push) ate 46a894d. Suite 954/954 antes da ultima mudanca de codigo (f37de10/084efd1).
  O hook cppcheck do pre-commit funciona; `qmllint` do pre-commit ainda aponta para build/dev.

## ESTADO 2026-11-06 ~15:20 (anterior)
- Commits locais novos: f37de10 + 084efd1 (L1: o corte de 64 arquivos recua para o inicio do grupo de
  arquivos de MESMA data; lote nunca passa de 64; um grupo do tamanho de um lote e cortado como antes;
  a 1a versao crescia o lote e quebrou o teste "external import continues after a failed middle block",
  corrigida). Suite completa: 954/954.
- FONTES DE DATA, medido nos 2.076 arquivos reais (`scratchpad\date-sources.ps1`): nome do arquivo tem
  data+hora (minuto, sem segundos) em 2.076/2.076; `docProps/core.xml` de dentro do .xlsx tem sempre
  criacao 05/02/2020 e modificacao 27/03/2023 (data fixa do modelo do SAM): INUTIL como data; mtime do
  arquivo bate com o nome em ate 2 min so em 1.748/2.076 (84%), o resto desvia de horas a 98 dias.
  Ordem do codigo hoje (`SsaSpreadsheetMapper::fileMetadata`): nome > modificacao > criacao: correta.
  O dono AINDA NAO DECIDIU se quer uma checagem de integridade nome x metadado (aviso quando difere
  mais que ~2 min); nao implementar sem ele decidir. Nomes novos em ingles; nao renomear o que ja existe.
- O dono mandou (15:10): "refazer a contagem de STE/SES e recriar banco com o novo campo". Plano: quando a
  releitura (`ssa_cli_4b.exe`, PID 43724, inicio 13:09) terminar: (1) conferir `PRAGMA quick_check`, contagens e
  `scratchpad\measure-l1.sql` no banco novo; (2) com o app FECHADO, renomear (nao apagar) `ssas.db`,
  `ssas.analytics.db`, `ssas.search.db` em `C:\Users\<user>\.ssaconsultarapida\data` para `*.bak-<data hora>` e
  colocar o banco novo e o sidecar de analytics no lugar; (3) refazer a contagem de STE/SES com e sem
  `semana_executada`. NAO apagar os backups.

## ESTADO 2026-11-06 ~14:45 (anterior; o dono mandou: continuar commits locais livremente, SEM push)
- Novos commits locais: 03dc1ff (hook cppcheck le a arvore de build DO PROPRIO host:
  `scripts/dev-build-dir.sh`; antes usava `build/dev`, resto de um configure feito no WSL com caminhos
  /mnt/c; `pre-commit run cppcheck` agora RODA e passa; o `qmllint` do pre-commit continua apontando
  para build/dev: nao mexi) e daead4e (FATIA 5: macro/relatorio Executadas contam execucao SO por
  `semana_executada`, sem COALESCE com semana_programada/cadastro; 4 testes que fixavam o fallback foram
  trocados, cada um com comentario "Slice 5": ActivityAnalyticsSqlBuilderTests x2, SqlQueryBuilderTests,
  SqliteSsaAnalyticsPortTests "counts STE without semana_executada via week fallback"). NAO feito: a
  contagem visivel de STE/SES sem semana executada (precisa decisao de tela).
- L1 CORRIGIDO NO CODIGO (f37de10): o corte de 64 nao separa arquivos de mesma data
  (`SpreadsheetImportWorkflowPort.cpp`, `importFileDate` + laco de lotes); teste vermelho antes
  ("Zeta|Zeca" vs "Zeta|Ana"). FALTA SO MEDIR na releitura quantas SSAs reais tem 2 valores com mesmo
  `timestamp` e arquivos diferentes (para dizer ao dono o tamanho do que sobra).
- (anterior) Resposta pendente do dono sobre L1: ele quer RESOLVER e MEDIR. Plano: (1) medir na releitura
  (`scratchpad\full\full4b.db` quando terminar) quantas SSAs tem 2 valores distintos com a MESMA data de
  planilha e o MESMO horario de arquivo em arquivos diferentes (tabela `ssa_source_values`: mesmo
  `timestamp`, `file` diferente, `value` diferente); (2) a ideia do dono e ordenar a lista inteira antes
  de importar: ja se importa do mais antigo para o mais novo (`oldestFileFirst`,
  `SpreadsheetImportWorkflowPort.cpp:1083`, lotes de 64 em `:1094`). Falta garantir que arquivos de MESMA
  precedencia nunca sejam separados entre dois lotes. Verificar tambem o caminho do rescan.
- Glossario em linguagem simples no topo de `docs/plans/2026-11-06-slice4-patch.md` (observacao,
  precedencia, dono do campo, campos_rank, lote, estado, terminal, rescan). O dono reclamou de nomes que
  eu inventei: usar portugues simples e explicar.
- Releitura completa (build 4B) segue: 14:26 = 4.327 s de CPU e 5,7 GB de memoria (cresce: anotar como R2).
- Suite: so 1 falha esporadica sob carga (`infra.initial data setup publishes nothing when one selected
  workbook is rejected`; passa isolado 3 de 3); rodar a suite de novo com a maquina livre.
- O hook block-heredoc bloqueou um `<<'EOF'` que eu deixei por engano num comando: funciona.

## ESTADO 2026-11-06 ~13:40 (anterior; ordem do dono: NAO PARAR, versao funcional HOJE em horario comercial)
- Commits locais, SEM push, sobre b82904f: 3bffb9a (1+2A), 7d910ad (timeouts QML 180), b04e266 (chave por
  planilha), 0735020 (4A), bad9064 (4B), 3491b2e (4B: correcoes da revisao do Codex), cd54f17 (4C: grafia
  original de celula vazia segue o dono mais novo).
- PROVA COM DADO REAL (as 2 planilhas de 01-07-2026, 21.252 SSAs, 3 ordens: Consulta>Executadas,
  Executadas>Consulta, lote unico; scripts `scratchpad\order-real.ps1`, `order_compare.sh`): ZERO diferencas
  em todas as colunas de negocio, em `campos_rank` e em `valores_originais`. Antes: 5.809 SSAs diferentes.
- Testes: domain+import+infra 761/761 apos a 4C; suite completa 945/945 apos a 4B (antes das correcoes);
  a suite completa pos-4C foi disparada em ~13:40 (`scratchpad\ctest-full.txt`). Conferir.
- Revisao do Codex da implementacao 4B: `slice4b-impl-review.md`. ALTO 1 (estado pelo dono guardado) e 3
  (original de vazio) CORRIGIDOS; ALTO 2 = limite L1 (empate total de precedencia entre arquivos distintos
  com conteudo diferente, lotes diferentes): declarado na spec 6.1, NAO resolvido (so o dono decide se vale
  guardar o conteudo de cada observacao; medir quantos casos reais na releitura).
- Releitura completa (fatia 3) com o build da 4B rodando desde 13:09 (`scratchpad\full\full4b.db`, resultado
  em `scratchpad\measure-full4b.txt`, ~100 min). A antiga (codigo velho) foi parada por mim.
- NAO feito de proposito: fatia 5 (macro/graficos). Motivo: o teste existente
  `ActivityAnalyticsSqlBuilderTests.cpp:426` exige o fallback para semana_programada/cadastro; mudar isso
  quebra um contrato e o plano manda esperar a reconstrucao do banco (releitura) e a ordem do dono.
  Fatia 6 (auditoria nova): so apos a releitura com o build 4B terminar; o experimento das 2 planilhas ja e
  a prova parcial. D6 (contagem x rotulo) segue do dono.
- ARMADILHA: restaurar um arquivo com `Copy-Item` mantem a data ANTIGA e o ninja nao recompila (me enganou
  na prova vermelho/verde). Depois de restaurar, `(Get-Item arq).LastWriteTime = Get-Date`.
- Contexto da sessao passou de 70%: abrir sessao nova e partir deste handoff.

## ESTADO 2026-11-06 ~13:10 (anterior; ordem do dono: NAO PARAR, versao funcional HOJE em horario comercial)
- COMMITS LOCAIS (nenhum push; todos sobre b82904f): 3bffb9a (fatia 1+2A), 7d910ad (timeouts QML 180),
  b04e266 (chave de origem por planilha), 0735020 (4A: lote), bad9064 (4B: gravacao por campo).
- Suite COMPLETA depois da 4B: 945/945 (ctest -j4, inclui QML). cppcheck nativo (flags do hook, base
  Windows): so o shadowVariable antigo de SqliteSsaImportWriter.cpp. gitleaks limpo. semgrep sem achado.
- 4B implementada: coluna `campos_rank` (texto v1, `SsaFieldRanks`), `SsaRankedMerge` (merge por campo),
  `SsaImportGroup::fieldOwners`, `ResolvedSsaImportRows::fieldOwners`, writer le/valida/grava o rank.
  Dono de campo = SO a precedencia (sem caminho de arquivo, que muda em copia/rescan). Linha sem rank ou
  com rank desatualizado = uma observacao (D13 REVISADA: nao recusa; AVISAR O DONO); rank danificado =
  recusa e a rodada volta. `derivada_de`/`data_criacao_arquivo` fora do rank. Limite L1 (empate total de
  precedencia com conteudo diferente em lotes diferentes) documentado na spec secao 6.1.
- Testes antigos trocados com a autorizacao D8 (cada um tem comentario "Slice 4 (D8)"): SsaImportGroupTests
  152 e 186; SpreadsheetImportWorkflowPortTests: "sqlite incremental import never overwrites a terminal
  row" (5734), "import run warns about an open row newer than a stored terminal row" (~11870), "selection
  above 64 files is imported oldest file first" (~12045).
- Revisao do Codex da implementacao 4B: `.clawness/work/import-audit-2026-11-05/slice4b-impl-review.md`
  (pedida em ~13:05; LER e tratar os achados antes de qualquer outra coisa).
- Releitura (fatia 3) segue em `scratchpad\full\full.db` (prevista ~14:00). Depois: medir campos com rank
  diferente da base e quantos casos L1; so entao o dono decide o banco operacional.
- FALTA (ordem do plano): fatia 5 (macro/graficos sem semana_programada), fatia 6 (auditoria nova),
  D6 (contagem x rotulo, depende do dono), R1 (copias parciais) e R2 (desempenho) so DEPOIS dos erros
  conceituais. Push so com ordem do dono.

## ESTADO 2026-11-06 ~12:30 (dono AFK 1 h, ordem: NAO PARAR; prazo: versao funcional HOJE, horario comercial)
- Commits locais (sem push): 3bffb9a (fatia 1+2A), 7d910ad (timeouts QML 180), b04e266 (chave de origem
  por planilha: 181 s -> 156 s em 60 planilhas, bancos identicos). Mensagem de commit sem heredoc (-m).
- Fatia 4 spec REVISAO 3 (`docs/plans/2026-11-06-slice4-patch.md`): r1 e r2 rejeitadas pelo Codex; r3
  enviada (`slice4-codex-review-r3.md`). Decisoes: D8, D9 do dono; D10, D12, D13 confirmadas; D14 minha
  (C++ unico escritor de `campos_rank`, hash `h` invalida rank se outro escritor muda a linha).
- 4A (lote) EM ANDAMENTO no working tree: `SsaImportGroup` ganhou `values_` (dobra de todas as linhas;
  situacao e procedencia continuam da dobra que decide). 5 testes novos "slice 4 ..." em
  `tests/unit/SsaImportGroupTests.cpp`. Script `scratchpad\red-green-4a.ps1` prova vermelho (sem o codigo)
  e verde (com o codigo; patch em `scratchpad\4a-src.patch`). Se o working tree estiver sem a mudanca em
  `src/domain/SsaImportGroup.*`, reaplicar: `git apply scratchpad\4a-src.patch`.
- Testes antigos que a 4A quebra (D8 autoriza trocar, citando teste e linha): SsaImportGroupTests.cpp 152
  ("keeps only the newest terminal rows, whole") e 186 ("undated terminal ... dated open rows").
- 4B (campos_rank no banco): `valores_originais` e o molde (ColumnCatalog.cpp:20 storage-only,
  ALTER na primeira escrita `SqliteSsaImportWriter.cpp:1054-1060`, validador dispensa
  `SqliteDatabaseValidator.cpp:85`, codecs de preferencias excluem). Ainda nao iniciada.
- Releitura (fatia 3) rodando desde 11:50 (`scratchpad\full\full.db`, ~100 min previstos).

## ESTADO 2026-11-06 (tarde, anterior) - atualizar a cada etapa
Ordem do dono: PRIMEIRO resolver a lista de erros conceituais (fatias 3 a 6), DEPOIS desempenho.
- Hook `block-heredoc` INSTALADO a pedido do dono (heredoc/here-string: pede y e Enter numa janela
  nova, 8 s, padrao = bloquear; so Claude e Codex). Script `~/.claude/hooks/block-heredoc.ps1`;
  registrado em `~/.claude/settings.json` (PreToolUse Bash|PowerShell, timeout 15) e em
  `~/.codex/hooks.json`. Backups com data ao lado (`*.bak-20261106-*`). Removi TODOS os hooks do
  Orca de `~/.claude/settings.json` (15) e `~/.codex/hooks.json` (9), por ordem do dono.
  FALTA: Orca ainda registrado em `~/.gemini/config/hooks.json` e `~/.qwen/settings.json`
  (instrucao pronta para o dono colar no Codex: `C:\Users\<user>\.claude\hooks\remove-orca-other-tools-prompt.md`)
  e WSL (instalar o `.sh` la; o `.sh` ainda NAO foi escrito).
  NAO testado: o `y` real (so o bloqueio por timeout), o Codex lendo o hook (hash de confianca em
  `~/.codex/.hook-trust` e do dono) e se exit 2 bloqueia no Codex. NUNCA usar heredoc (memoria
  `no-heredoc-edits`); usei em 2 mensagens de commit (3bffb9a, 7d910ad), sem push: refazer so se o
  dono mandar ("refaz").
- Fatia 3 (releitura): rodando em segundo plano desde ~11:55 com `ssa_cli_slice3.exe` (copia do
  exe, na pasta de build) sobre copia das 2.076 planilhas (`scratchpad\slice3\docs`), banco
  `scratchpad\full\full.db`, resultado em `scratchpad\measure-full.txt`. A primeira tentativa (2 h)
  foi morta por mim: nao era loop, era lenta (181 s por 60 planilhas, 660 MB).
- Correcao de desempenho NO WORKING TREE, SEM COMMIT: `SsaSpreadsheetMapper.cpp` calcula a chave de
  origem uma vez por planilha (`sourceKeys`), nao por celula; 181 s -> 156 s em 60 planilhas, bancos
  identicos (414.876 valores, 0 diferencas, 18.858 SSAs). FALTA rodar `ctest -L import` e o clang-format
  nesta edicao antes de commitar (ordem do dono necessaria).
- Fatia 4: spec `docs/plans/2026-11-06-slice4-patch.md` REVISAO 2 (a 1 foi REJEITADA pelo Codex:
  `slice4-codex-review.md`, 13 achados; a tabela `ssa_field_dates` foi trocada por coluna
  `campos_rank` em `ssa_table`). Revisao 2 enviada ao Codex (`slice4-codex-review-r2.md`).
  DECISOES: D8 autorizado (trocar testes que a regra nova quebrar, citando teste e linha), D9
  todos os campos menos `situacao`; D10 (procedencia da observacao que decide situacao), D12
  (empate terminal: regra de hoje) e D13 (incremental sem campos_rank: recusar) decididas por mim a
  pedido do dono. Falta so D6 (contagem x rotulo, vale para 4D). PROXIMO: ler o r2, corrigir a
  spec, e so entao implementar 4A com testes que falham antes. Metodo: simular ordens/lotes antes
  de propor (o dono criticou "tentativa e erro" na revisao 1).
- Requisitos do dono registrados em `2026-11-05-import-correction-plan.md`: R1 copias parciais
  (3 min, 6 min, depois a cada 10 min, sem perder filtros, remover provisorias), R2 desempenho.
- macOS: `./scripts/package-macos.sh` na raiz do clone do Mac (equivalente do package-windows.ps1). Handoffs anteriores: `.clawness/handoffs/done/`
(o de 2026-11-05-235417.md e o original completo da fatia 1). Prompt de partida:
`.clawness/work/import-audit-2026-11-05/NEXT-SESSION-PROMPT.md`.
REGRA DO DONO: este arquivo nao se encurta; atualizar a cada etapa, antes de a compactacao correr.

## Gravidade (CRITICA, medida no banco real, C++ e Python)
- Linha STE/SCA congelada inteira (`SsaImportPolicy.cpp:1313,1382`; Python
  `database_upsert_logic.py:1412`): ~66 mil SSAs sem semana executada, execucao parcial, prazo e
  tempos executados que EXISTEM nas planilhas; 11.656 sem desvio; 734 de 1.558 datas exatas de
  execucao (atividade especial) perdidas.
- Planilha mais antiga descartada inteira (`:1317`): 926 SES. O banco depende da ordem: mesmas 2
  planilhas reais -> 5.809 SSAs diferentes (Python mediu o mesmo).
- Colunas com dois significados: justificativa, numero_desvios, num_reprogramacoes, Desde/Ate por
  posicao. Macro/graficos usam semana_programada como execucao (`8e45a2f`). Derivadas gravam NULL.
- Numeros e arquivo:linha: `.clawness/work/import-audit-2026-11-05/RESULTS.md`, `codex-audit.md`.
- Isso so cai com as fatias 3 (releitura) e 4 (F1). Nenhum item da fatia 2 reduz essa perda.

## Estado da fatia 1 (PRONTA no working tree, sem commit)
Tabelas `ssa_source_values`/`ssa_source_files` (cada valor como chegou, identico em qualquer
ordem). Spec `docs/plans/2026-11-05-slice1-patch.md`, contrato `docs/contracts/sqlite-schema.md`
"Valores de origem". Suite 913/913 (14 novos), mutacoes provadas, dado real identico nas 3 ordens,
clang-format/tidy, semgrep e scanners limpos. O que foi corrigido na fatia:
`docs/plans/2026-11-04-control-list.md`, secao "FATIA 1".
Arquivos novos: `src/domain/SsaSourceValues.*`, `src/infra/sqlite/SqliteSsaSourceValueWriter.*`,
`tests/unit/SsaSourceValuesTests.cpp`, `tests/integration/SqliteSsaSourceValueWriterTests.cpp`,
`docs/plans/2026-11-05-{slice1-patch,slice2-patch,import-correction-plan}.md`.
Alterados: `CMakeLists.txt` (backup `.clawness/backups/CMakeLists.txt.20261105-212725`),
`SsaSpreadsheetMapper.*`, `SpreadsheetImportWorkflowPort.cpp`, `SqliteSsaImportWriter.*`,
`XlsxPackage.*`, `XlsxWorkbookReader.cpp`, `SpreadsheetTable.h`,
`tests/integration/SpreadsheetImportWorkflowPortTests.cpp`, `docs/contracts/sqlite-schema.md`,
`docs/plans/2026-11-04-control-list.md`.

## Fatia 2: onde parou (2026-11-05, ~00:10)
- Spec `docs/plans/2026-11-05-slice2-patch.md` REVISAO 3. Codex read-only: r1 REVISE 12 pontos,
  r2 REVISE 3, r3 REVISE 1 (plano mestre dava F2 inteira a fatia 2), r4 REVISE baixa (control list
  sem o criterio de contagem x rotulo). Tudo corrigido; spec LIBERADA para a 2A. Pareceres:
  `.clawness/work/import-audit-2026-11-05/slice2-codex-review{,-r2,-r3,-r4}.md`.
- Escopo real: so 2A implementavel = chaves de significado em `ssa_source_values.column_key`:
  `justificativa_sem_apr` (cabecalho "Justificativa sem APR"); `tempo_disponivel_desde|ate`,
  `tempo_excedido_desde|ate`, `tempo_total_desde|ate` (Desde/Ate repetidos, pelo cabecalho unico
  mais proximo antes = `header_context`, via `canonicalColumnForHeader` do contexto: aliases
  "tempo disp."/"tempo disponivel" etc.); contexto desconhecido -> ''. Nenhuma das 7 chaves entra
  no `ColumnCatalog`. Contrato `docs/contracts/sqlite-schema.md:68` (hoje diz "coluna do app")
  PRECISA ser atualizado no mesmo diff: `column_key` = chave semantica da origem.
- Fatia 1 + 2A vao no MESMO commit (`column_key` esta na PK; reler apos a mudanca criaria
  identidade nova sem apagar a antiga). A releitura (fatia 3) usa banco descartavel VAZIO.
- Fora/condicionado: 2B (Q7, cabecalho alem de 15 linhas): medir antes; precisa mexer em
  `SpreadsheetImportWorkflowPort.cpp:244-277` (bloco < 16 linhas); empate com capa continua
  (Q7 parcial). 2C (linhas rejeitadas): adiada, D7. Contagem x rotulo: fatia 4 (plano mestre).
  Eventos/derivadas: D1/D2. H6 e Q2 so PARCIAIS (valor guardado; sem aviso nem coluna separada).
- TESTES DA 2A ESCRITOS (ainda NAO compilados nem rodados), em
  `tests/integration/SpreadsheetImportWorkflowPortTests.cpp`, antes de "full rescan keeps the
  source value tables": "Justificativa and Justificativa sem APR keep distinct source keys",
  "a repeated Desde and Ate take their source key from the time header before them",
  "source keys are the same in any import order", "Emitida Em and Data Cadastro are both kept, in
  either column order". Os dois primeiros DEVEM falhar hoje; o de ordem e o de Q2 caracterizam
  comportamento que ja existe (passam antes). Provar a falha antes de implementar.
- FASE VERMELHA PROVADA (06/11 ~08:15, build dev pelo lazy script): "Justificativa..." falhou
  2/36 verificacoes; "a repeated Desde and Ate..." falhou 5/51; "source keys ... any import
  order" e "Emitida Em and Data Cadastro..." passaram antes (caracterizacao). Rodar um teste
  por vez: `ssa_integration_tests.exe "<nome>"` (Catch2 trata virgula como separador: escapar
  `\,`).
- 2A IMPLEMENTADA (06/11 ~08:15): `SsaSpreadsheetHeaderCatalog::sourceColumnKey` (.h/.cpp) +
  chamada em `captureSourceRow` (`SsaSpreadsheetMapper.cpp`). Build dev OK (lazy script); os 4
  testes novos VERDES (36/51/37/39 verificacoes; os 2 primeiros eram vermelhos antes).
  Contrato `docs/contracts/sqlite-schema.md` (linha `column_key`) atualizado.
  Limpos: clang-format (apos 3 ajustes de indentacao nos testes, so espaco), gitleaks (8 GB),
  detect-secrets, semgrep p/c + p/security-audit nos 3 arquivos de producao.
  SUITE COMPLETA (ctest dev, 917 testes = 913 + 4): 916 passaram, 5 skipped (327, 438, 439, 493,
  784), 1 FALHOU: 901 `ssa_qml_advanced_popup_tests` por TIMEOUT de 30,03 s. NAO e a 2A:
  rodando o .exe direto (QT_QPA_PLATFORM=offscreen, Fusion) ele SAI COM CODIGO 0 em ~30 s, ou seja,
  dura o mesmo que o `TIMEOUT 30` de `CMakeLists.txt:1018`; `CTestCostData.txt` mostra 9 execucoes
  com custo 0 (cronico na arvore dev) e `LastTestsFailed.log` de 05/11 21:50 ja listava so este;
  o teste liga so `ssa_presentation` e `ssa_query`. No pacote completo do dono foi o 904 que falhou
  (e o 901 passou): os dois QML sao instaveis por tempo. Proposta (NAO feita, e mudanca de
  config com backup e pedido do dono): subir o TIMEOUT dos testes QML lentos (901: 30 s; 904: 180 s,
  leva 97 s sozinho). Baseline sem a fatia 1 NAO medida.
  2A VALIDADA (06/11 ~08:30): rebuild apos a formatacao OK; `ctest -L import` 447/447 passaram
  (3 skipped: 438, 439, 493, como antes); clang-tidy limpo (HeaderCatalog.cpp e Mapper.cpp);
  trufflehog 0 segredos em 5 arquivos; cppcheck NATIVO (2.22.0, `--std=c++20 --enable=warning,
  performance,portability`) sem achado nos meus arquivos (unico aviso: `SamOrganizationalUnits.h:20`
  `uninitMemberVarNoCtor`, arquivo NAO tocado). O hook `pre-commit run cppcheck` NAO RODOU:
  monta caminho `/mnt/c/.../build/dev/mnt/c/...` (WSL misturado), erro da ferramenta.
  Mutacao: a fase vermelha ja rodou sem a funcao (= devolver so a chave do app) e falhou 2/36 e
  5/51; nao refeita.
  (FEITO 06/11: commit 3bffb9a e timeouts 7d910ad.) FALTA: push (aguarda ordem); fatia 3. Plano original (feito): `SsaSpreadsheetHeaderCatalog::sourceColumnKey(header, context,
  appKey)` em `src/infra/import/SsaSpreadsheetHeaderCatalog.{h,cpp}`, chamado por
  `captureSourceRow` (`SsaSpreadsheetMapper.cpp:429`). Hoje `.columnKey = ... column.repeated ?
  '' : columnKeys[index]`.
- Diagnosticos de IDE no arquivo de teste (include nao achado etc.) sao ruido sem compile
  database; a verdade e o build do projeto (nao rodado ainda).

## Pacote de teste
- `package-windows.ps1` COMPLETO (com suite) falhou so no teste 904 `ssa_qml_help_about_tests`
  (1 de 913; 4 skipped: 327, 438, 439, 493, 780). Passa isolado na arvore dev (97,65 s, TIMEOUT
  180). Causa NAO provada: a saida da falha nao veio. A arvore `release` do pacote e
  `build\windows\amd64\msvc\msvc2022_64\release` (o log do `-SkipTests` linha 111 mostra o CMake
  escrevendo ali), mas depois do script ela NAO existe mais ("is not a directory"); o motivo
  (limpeza do script?) NAO foi verificado. Para diagnosticar o 904 e preciso reconstruir essa
  arvore (ex. `cmake --preset`/`build-windows.ps1 -Preset release`) ou rodar o teste na dev com
  `QT_QPA_PLATFORM=offscreen` sob carga, e capturar a saida completa.
- `package-windows.ps1 -SkipTests` GEROU os artefatos (23:52-23:55) em
  `dist\windows\amd64\msvc\final\`: instalador 30,7 MB, portatil 30,7 MB, zip 47 MB, standalone.
  Log: `...\scratchpad\package-skiptests.log` (terminou com `exit=1` apos "artifacts generated";
  provavelmente sobra de `$LASTEXITCODE`, NAO provado). O nome diz `b82904f1c50a` mas foi
  compilado da arvore SUJA (fatia 1 sem commit): o hash nao identifica o codigo. Suite NAO rodada
  para este pacote.

## Regras do dono (nao perder; texto completo em NEXT-SESSION-PROMPT.md)
Nenhum dado se perde; vazio nunca apaga; mesmas planilhas = mesmo banco em qualquer ordem/lote;
original do SAM nunca reescrito; STE/SCA nunca reabre mas recebe informacao nova; parciais todas +
colunas com a ultima; repetido e um so; linha invalida derruba so a linha; data = nome do arquivo;
`semana_programada` nunca e execucao; teste existente e contrato (parar e perguntar); patch
planejado e revisado pelo Codex ANTES de editar; sem tentativa e erro; sem termos inventados;
PT-BR sem acentos; so ferramenta Edit (sem heredoc/python no shell); sem commit/push sem ordem;
nao tratar timeout como sucesso; build/teste no clone Windows com
`scripts/lazy_scripts/build-windows.ps1` e ctest em `build\windows\amd64\msvc\msvc2022_64\dev`
(o preset dev aponta para pasta velha).

## Como compilar (armadilha que ja mordeu)
NUNCA `cmake --build` direto neste clone: sem o ambiente do MSVC falha com `stddef.h`/`chrono`
nao encontrados (parece erro de codigo e nao e). Usar o script oficial incremental (NAO aceita alvo: constroi o preset dev inteiro; o
`scripts\build-windows.ps1 -ReuseBuild` direto lanca "ReuseBuild is internal"):
`.\scripts\lazy_scripts\build-windows.ps1 -Preset dev` (PowerShell), depois `ctest --test-dir build\windows\amd64\msvc\msvc2022_64\dev -R <nome>`. Saida em arquivo no
scratchpad, em segundo plano (build longo).

## Proximo passo (em ordem)
1. Build dev (comando acima) + rodar so os 4 testes novos: confirmar que os 2 primeiros FALHAM.
2. Implementar `sourceColumnKey` + chamada em `captureSourceRow` + contrato; testes verdes;
   suite completa (913 + 4) e clang-format/tidy/cppcheck/semgrep/gitleaks/detect-secrets/trufflehog.
3. Achar a arvore `release` real e rodar o teste 904 com `--output-on-failure` para a causa.
4. Fatia 3 (releitura das 1.854 planilhas numa copia vazia: tempo, memoria, tamanho, profundidade
   dos cabecalhos), fatia 4 (F1 por campo no lote e na gravacao, F6, contagem x rotulo), fatia 5
   (macro sem `semana_programada`), fatia 6 (nova auditoria).

## Perguntas abertas (ao dono)
- D7: rejeicoes gravadas fora da transacao de dados, ou so arquivos com linha valida?
- Caminho da copia do banco real da auditoria (para diagnosticar C7: eventos duplicados por
  variante de rotulo, ex. SSA 202207778).
- D1 (eventos A/B), D2 (derivadas A/B), D3 (aviso H6), D4 (exemplo de prazo em ingles).
- Criterio de contagem x rotulo (parte adiada de F2, fatia 4).
- H13: manter chaves de `valores_originais` fora do catalogo C++? (teste existente exige apagar).

## Outros
Revisores CLI: so `codex` e `agy` funcionam sem interacao (devin recusa ferramentas, grok sem
login, opencode/mimo/qwen travam; PIDs das 21:00 nao encerrados por falta de permissao). A sessao
Python `ssa-consulta-rapida-pyqt6-66` tem a lista de defeitos e espera o commit da fatia 1.
O Python tem o mesmo congelamento (`database_upsert_logic.py:1412`): corrigir la e decisao do dono.
**Autostart:** yes
