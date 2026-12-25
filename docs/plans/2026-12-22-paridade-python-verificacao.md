# Paridade C++ x Python: verificacao por execucao (plano, 2026-12-22 23h)

Onde ler: este arquivo, `%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\docs\plans\2026-12-22-paridade-python-verificacao.md`
(as duas sessoes leem inteiro antes de rodar), e as linhas P70, P74 e P118 da tabela de
`%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp\RECOVERY_BACKLOG.md` (a leitura de 2026-12-22 que este plano confere).

`%USERPROFILE%` e a pasta do usuario do Windows (`$env:USERPROFILE` no PowerShell). O arquivo usa essa forma porque o
check `personal-data` do repositorio barra caminho com nome de usuario em arquivo versionado.

Estado: plano escrito, nada rodado. O plano so mede: nenhuma mudanca de codigo, commit, ramo, PR ou push.

Nota 2026-12-24: o lado C++ rodou em 2026-12-23 (09h48 a 09h51; `cpp\resultados-cpp.md` na pasta de trabalho) e todo
caso saiu como a leitura dizia. As medidas, o alcance nos dados reais e a recomendacao estao na secao 10. O lado
Python nao rodou. ENCERRADO no mesmo dia, sem rodar o Python e sem mudar o C++: o dono respondeu "continue, pode fazer"
ao relatorio que recomendava fechar P70, P74 e P118 (linhas em `docs/backlog/concluidos.md`).

## 1. Para o dono, antes de comecar

Abrir a sessao Python em `%USERPROFILE%\gitlab\ssa_consulta_rapida_pyqt6` (pasta gitlab). Conferido em 2026-12-22 23h:
esse clone esta no ramo `import-paridade-cpp` em `3c98a941`, com o working tree limpo. O clone
`%USERPROFILE%\git\SSA_Consulta_Rapida` esta no ramo `rev` em `5cf59575` (2026-11-05), nao tem o `3c98a941`, e todo
push dali vai para o repositorio publico.

Quatro pontos dependem do dono, todos no comeco:

1. Qual Python o dono abre no dia a dia. Evidencia: `%USERPROFILE%\.ssaconsultarapida\config\build_info.json` diz pacote
   PyInstaller de 2026-11-05, ramo `rev`, commit `5cf5957`, canal "teste". Existe um exe de 2026-11-24 em
   `%USERPROFILE%\gitlab\ssa_consulta_rapida_pyqt6\launchers\dist\windows_amd64` (o handoff do Python diz que e do
   `3c98a941`; nao conferi). Recomendacao: medir o codigo-fonte em `import-paridade-cpp` @ `3c98a941`, porque a leitura
   foi nele. Se o app do dono e outro commit, a sessao Python repete os casos nele so com ordem do dono, a partir de um
   `git archive` na pasta de trabalho (nao muda o clone). Conferido pelo Claude em 2026-12-22 23h2x no clone gitlab do
   Python: o `5cf5957` e ancestral do `3c98a941` (76 commits atras) e ja tem a regra R8 (`b128fb0c`, a aba nao
   reconhecida nao bloqueia o arquivo); os outros pontos podem mudar nesses 76 commits.
2. Liberar a pasta de trabalho (secao 4) para a sessao Python gravar. Sem isso ela para num pedido de permissao.
3. Um build Release do CLI C++ se o exe faltar ou for mais antigo que o codigo medido (secao 5). Hoje o exe existe
   (2026-12-22 23h03, feito pelo P84).
4. Os dois apps fechados durante a copia do banco real e durante as rodadas; carregador ligado e tampa aberta. Rodada
   que atravessa suspensao (eventos Kernel-Power 506/507) e nula e roda de novo.

## 2. Fatos conferidos em 2026-12-22 (so leitura)

- Python lido: ramo `import-paridade-cpp` @ `3c98a941` (2026-11-24). `git rev-list --left-right --count
  origin/main...HEAD` = `0 360`; contra `origin/import-paridade-cpp` = `0 1` (1 commit local sem push). O `git fetch` do
  GitLab falhou por autenticacao em 2026-12-22: ninguem conferiu se o remoto tem trabalho mais novo.
- No clone Python, `origin` busca no GitLab e publica no GitLab e no repositorio publico
  `github.com/mauriciomenon/SSA_Consulta_Rapida` (`git remote -v`).
- C++: ramo `v0.9.116-dev` @ `762fa95f`. O working tree tinha arquivos modificados de outras frentes
  (`git status --short`); ficam fora deste plano. O `--version` do CLI so mostra a versao (`app\cli\main.cpp:23`),
  nao o commit: o exe Release sai do working tree, e vale o HEAD e o `git status --short` de quando foi compilado.
- Os dois apps empacotados usam a mesma pasta de dados `%USERPROFILE%\.ssaconsultarapida` (Python
  `launchers/main_runtime.py:10`, `:29-32`). Os casos cruzados (um app sobre o banco do outro) descrevem o uso real.
- Colunas obrigatorias iguais nos dois: `numero_ssa`, `descricao_ssa`, `data_cadastro` (C++
  `src/domain/ColumnCatalog.cpp:334-338`; Python `shared/import_contract.py:3`).
- `data_planilha` vem da data no nome do arquivo e, sem ela, da data de modificacao (C++
  `src/domain/SsaImportPolicy.cpp:312-347`, `src/infra/import/SsaSpreadsheetMapper.cpp:570-596`; Python
  `core/import_single_file.py:211-223`). Toda planilha fabricada leva a data no nome.
- O nome do arquivo muda o tratamento no C++: "derivad", "relacion", "executad", "desvio" e "todas as ssas"
  (`SsaImportPolicy.cpp:1030-1044`, `SsaSpreadsheetMapper.cpp:594`). Nome fabricado nao usa essas palavras.
- O rescan do C++ move cada planilha lida para `docs_entrada\processadas`
  (`src/infra/import/ImportFileConsolidator.cpp:545`). Cada rodada parte de uma copia nova da entrada.
- O Python so aceita caminho fora do repositorio com `SSA_EXTRA_ALLOWED_PATHS` (`utils/path_safety.py:38-49`).
  `ensure_default_settings` roda antes da importacao (`launchers/cli_entry.py:242`) e `config/settings.json` e
  versionado: a rodada usa uma copia da pasta `config` (`core/config_manager.py:219-234`).
- `scripts/import_excel_file.py` nao e o caminho do app: bloqueia o arquivo com linha sem identidade (`:151-156`), e o
  app nao bloqueia mais (`core/import_single_file.py:328-329`). Nao usar.
- `sqlite3` 3.55.0 e `uv` estao instalados no Windows (`%USERPROFILE%\FERRAMENTAS.md`).

## 3. Regras das duas sessoes

- **Nunca gravar em `%USERPROFILE%\.ssaconsultarapida`** (`data\ssas.db` e `docs_entrada`, com 2.170 `.xlsx` em
  `processadas`). So leitura, para copiar o banco e as planilhas. Guarda: SHA-256 de `data\ssas.db` e
  `data\ssas.import.db` e a contagem de `.xlsx` de `docs_entrada`, antes da primeira rodada e depois da ultima.
  Diferenca sem o dono ter usado o app: parar e avisar.
- Nenhum exe empacotado do Python roda neste plano: o `main.py` empacotado grava sempre em
  `%USERPROFILE%\.ssaconsultarapida` (`launchers/main_runtime.py:248-284`). So codigo-fonte, com `uv run --no-sync`.
- Os dois apps nunca gravam o mesmo arquivo de banco. Caso cruzado usa copia da pasta `data` do outro, feita com o
  outro processo ja encerrado.
- **Sessao Python: nenhum push** sem ordem explicita do dono (o `origin` publica tambem no repositorio publico).
  Nenhuma das duas sessoes faz commit, ramo, worktree, PR ou push. A sessao Python nao edita arquivo do repositorio.
- Cada resultado leva o commit em que rodou (`git rev-parse HEAD`; no C++ tambem `git status --short`, a data do exe
  e a saida de `--version`).
- Falha de ambiente (permissao, caminho bloqueado, pacote faltando) e "nao rodou", nunca resultado.
- Temporarios so na pasta de trabalho. Scripts escritos com a ferramenta de escrita, sem heredoc.
- Nenhuma janela de app abre neste plano.

## 4. Pasta de trabalho e arquivos de passagem

```
$repoCpp = "$env:USERPROFILE\gitlab\ssa_consulta_rapida_cpp"
$repoPy = "$env:USERPROFILE\gitlab\ssa_consulta_rapida_pyqt6"
$real = "$env:USERPROFILE\.ssaconsultarapida"
$raiz = "$env:USERPROFILE\Downloads\Temp\paridade_2026-12-22"
$cli = "$repoCpp\build\w\amd64\msvc\msvc22\rel\ssa_consulta_rapida_cli.exe"
```

| Pasta em `$raiz` | Quem grava | Conteudo |
| --- | --- | --- |
| `entrada\<caso>\` | sessao C++, uma vez | planilhas do caso; `entrada\gerar_planilhas.py`; `entrada\SHA256SUMS.txt` |
| `real\` | sessao C++, uma vez | copia do banco real; depois so leitura (`sqlite3 -readonly`) |
| `cpp\<caso>\` | sessao C++ | `data\ssas.db`, `docs_entrada\`, `run.log`, `consultas\*.tsv` |
| `py\<caso>\` | sessao Python | o mesmo; `py\config\` e a copia de `config` do repositorio Python |

| Arquivo de passagem em `$raiz` | Quem escreve | O que libera |
| --- | --- | --- |
| `entrada\SHA256SUMS.txt` | C++ | entradas prontas: o Python pode comecar |
| `py\resultados-python.md` com a linha `LIBERADO <caso>` | Python | banco do caso fechado: o C++ pode copiar |
| `cpp\resultados-cpp.md` com a linha `LIBERADO <caso>` | C++ | o mesmo, para o Python |
| `comparacao.md` | C++ | comparacao final e a tabela da secao 10 preenchida |

As sessoes nao se falam: cada uma confere se o arquivo existe, e o dono avisa quando a outra terminou.

Cada arquivo de resultados tem, por caso: commit, comando, codigo de saida, SHA-256 da entrada conferido (sim/nao),
saida de cada consulta (ou o caminho do `.tsv`), linhas do log que citam o arquivo, e uma palavra: `confirmado` (bateu
com o esperado pela leitura), `nao confirmado` (diz o que saiu) ou `nao rodou` (diz por que).

## 5. Como cada app roda sem tela

Uma rodada, nas duas sessoes (cada uma escreve o seu `rodar.ps1` em `cpp\` ou `py\`):

1. Modo completo: pasta do caso nova, `data\` vazia. Modo incremental: mantem `data\` e troca so `docs_entrada\`.
2. Copiar as planilhas da rodada de `entrada\<caso>\` para `docs_entrada\` e conferir o SHA-256 contra
   `entrada\SHA256SUMS.txt`.
3. Rodar o comando abaixo, com a saida em `run.log`; guardar o codigo de saida.
4. Rodar as consultas do caso: `sqlite3 -readonly -header -tabs <banco> "<consulta>"`, saida em `consultas\<nome>.tsv`.
5. Acrescentar o caso ao arquivo de resultados.

C++ (opcoes em `app\cli\SsaCliController.cpp:45-94`; saida 0 = certo, 1 = falha, 2 = linha de comando errada):

```
$env:PATH = "C:\Qt\6.12.1\msvc2022_64\bin;$env:PATH"
& $cli --version
& $cli --db "$raiz\cpp\a\data\ssas.db" --docs-dir "$raiz\cpp\a\docs_entrada" --force-rescan *> "$raiz\cpp\a\run.log"
$LASTEXITCODE
```

Incremental no C++: `--incremental-rescan` no lugar de `--force-rescan`. Se o exe faltar, ou for mais antigo que o
HEAD ou que uma mudanca de `src\` ou `app\` no working tree, com o OK do dono:

```
& "$repoCpp\scripts\lazy_scripts\build-windows.ps1" -Preset release -Target ssa_consulta_rapida_cli -QtDir C:\Qt\6.12.1\msvc2022_64
```

Python, rescan completo, a partir da raiz do repositorio Python (ponto de entrada `launchers/cli_entry.py:303-365`: com
`--force-rescan` importa e sai; `SSA_RUNTIME_ROOT` define `docs_entrada` e `data\ssas.db`, `:238-248`):

```
$env:SSA_RUNTIME_ROOT = "$raiz\py\a"
$env:SSA_CONFIG_DIR = "$raiz\py\config"
$env:SSA_EXTRA_ALLOWED_PATHS = $raiz
Remove-Item Env:SSA_DB_PATH, Env:SSA_TABLE_NAME, Env:SSA_ALLOWED_COLUMNS -ErrorAction SilentlyContinue
uv run --no-sync python launchers/cli_entry.py --force-rescan *> "$raiz\py\a\run.log"
$LASTEXITCODE
```

Python, incremental: nao existe opcao de linha de comando. A sessao Python escreve `py\importar_incremental.py` (10
linhas, fora do repositorio): recebe a pasta do caso e chama `core.app_logic.import_files_to_database(docs_dir=<caso>\
docs_entrada, db_path=<caso>\data\ssas.db, force_import=False, raise_on_error=True, extra_allowed_roots=(<caso>,))`
(`core/app_logic.py:3208-3249`; e o mesmo `run_importer_logic` que a tela chama,
`gui/workers/rescan_worker.py:596-606`). Roda com as mesmas variaveis acima e mais:

```
$env:PYTHONPATH = $repoPy
uv run --no-sync python "$raiz\py\importar_incremental.py" "$raiz\py\r17"
```

Nos dois lados, guardar tambem o que o app gravar em `logs\` e `reports\` da pasta do caso. Antes de cada rodada
Python, registrar `Get-ChildItem Env:SSA_*`.

## 6. Entradas

### 6.1 Planilhas fabricadas (sessao C++)

A sessao C++ escreve `entrada\gerar_planilhas.py` (script PEP 723, `openpyxl>=3.1.5,<4`, a mesma faixa do
`pyproject.toml` do Python) e roda uma vez. O script grava as planilhas, copia a amostra (6.2) e grava por ultimo
`entrada\SHA256SUMS.txt`. Rodar de novo muda o SHA-256: so com as duas sessoes paradas.

```
uv run --script "$raiz\entrada\gerar_planilhas.py"
```

Cabecalho da linha 1, comum a todas: `Numero SSA`, `Situacao`, `Derivada de`, `Descricao da SSA`, `Emitida Em`. Os 5
estao nos dois catalogos: C++ `src/infra/import/SsaSpreadsheetHeaderCatalog.cpp:30`, `:38`, `:46`, `:76`, `:66`; Python
`config/column_mappings.json`, chaves `numero_ssa`, `situacao`, `derivada_de`, `descricao_ssa`, `data_cadastro`. Valores
comuns: `Situacao` = `APL` (aberta; STE e SCA sao situacao final no C++ e mudam a precedencia,
`SsaImportPolicy.cpp:1004-1008`), `Emitida Em` = celula de data 2026-02-10 08:00, numero em celula numerica salvo
indicacao. A data no nome do arquivo e dia-mes-ano (`SsaImportPolicy.cpp:316-331`): `01-03-2026` = 1 de marco.

| Caso (pasta) | Arquivo | Conteudo |
| --- | --- | --- |
| `a` | `Paridade_a_01-03-2026_0900AM.xlsx` | 202590021 sem pai; 202590022 derivada de 202590021; 202590023 derivada de 202590022 |
| `b` | `Paridade_b_01-03-2026_0900AM.xlsx` | 202590031 e 202590032; coluna `paridade_b_extra` com `valor b1` e `valor b2`; coluna `paridade_b_vazia` so com o cabecalho |
| `d` | `Paridade_d_01-03-2026_0900AM.xlsx` | numero em texto `2025-90041` (descricao `D HIFEN`); texto `2025 90042` (`D ESPACO`); numerico 202590043 (`D CONTROLE`) |
| `sem_numero` | `Paridade_sem_numero_01-03-2026_0900AM.xlsx` | numero vazio (`SEM NUMERO VAZIO`); numero `ABC` (`SEM NUMERO TEXTO`); 202590051 (`SEM NUMERO CONTROLE`) |
| `r6_1` | `Paridade_r6_1_01-03-2026_0900AM.xlsx` | aba `SSAs` com 202590061 e 202590062; aba `Notas` com texto em A1:B3, sem cabecalho conhecido |
| `r6_2` | `Paridade_r6_2_01-03-2026_0900AM.xlsx` | aba `SSAs` igual; aba `Notas` com a coluna A vazia e texto em B1:C3 |
| `r6_3` | `Paridade_r6_3_01-03-2026_0900AM.xlsx` | aba `SSAs` igual; aba `Dois` so com `Numero SSA` e `Descricao da SSA` e as linhas 202590063 e 202590064 |
| `r17` | `Paridade_r17_base_01-02-2026_0900AM.xlsx` | 202590071 derivada de 202590072, descricao `R17 BASE`; 202590072 e 202590073 sem pai |
| `r17` | `Paridade_r17_nova_01-03-2026_0900AM.xlsx` | 202590071 derivada de 202590073, descricao `R17 NOVA` |

Caso `c` (evento com coluna fora do catalogo): parte de uma planilha real, porque a estrutura de evento (linha-pai com
numero e linhas-filhas sem numero, rotulos `texto # 1`, `texto # 2`: `extracao/extractor.py:78-85`,
`src/domain/SsaEventRecords.h:16-17`) e facil de errar a mao. A sessao C++ escolhe a planilha com menos eventos de
mais de uma chave, na copia do banco real:

```
SELECT arquivo_origem, COUNT(*) AS eventos FROM ssa_event_records WHERE (SELECT COUNT(*) FROM json_each(payload_json)) > 1 GROUP BY arquivo_origem ORDER BY eventos LIMIT 5;
```

Copia esse arquivo de `%USERPROFILE%\.ssaconsultarapida\docs_entrada\processadas` (so leitura) e o script gera, mantendo
o nome original e a data do nome: `<nome>_paridade-c-controle.xlsx` (regravado sem mudanca) e
`<nome>_paridade-c-extra.xlsx` (coluna nova `paridade_c_extra` depois da ultima, com `valor c` em cada linha-filha).
De cada um, uma copia byte a byte com a data do nome 1 dia depois (para a rodada incremental). Se o banco real nao
tiver evento assim, escolher na amostra depois da rodada `amostra60`.

### 6.2 Amostra de planilhas reais

As 60 planilhas do P84: `%USERPROFILE%\Downloads\Temp\p84_2026-12-22\sample` (lista em
`%USERPROFILE%\Downloads\Temp\p84_2026-12-22\sample.txt`; cada 36a de `processadas`, por nome). O script copia para
`entrada\amostra60\`. Se a pasta do P84 nao existir mais, refazer
com a mesma regra a partir de `%USERPROFILE%\.ssaconsultarapida\docs_entrada\processadas`. Pasta inteira (2.170
planilhas): so com ordem do dono.

### 6.3 Copia do banco real (sessao C++, apps fechados)

Conferir que nao existem `$real\data\ssas.db-wal` nem `ssas.db-shm`. Depois:

```
sqlite3 -readonly "$real\data\ssas.db" ".backup '$raiz\real\ssas.db'"
```

```
sqlite3 -readonly "$raiz\real\ssas.db" "PRAGMA quick_check;"
```

Registrar o SHA-256 da copia. Ela serve as consultas de alcance da secao 8 e a escolha da planilha do caso `c`.

## 7. Ordem e divisao

Sessao C++ (`%USERPROFILE%\gitlab\ssa_consulta_rapida_cpp`, ramo `v0.9.116-dev`):

1. `git status --short`, ramo e HEAD; `& $cli --version`; `(Get-CimInstance Win32_Battery).BatteryStatus` = 2; P84
   terminado.
2. Criar a pasta de trabalho; guarda do banco real (secao 3); copia do banco real (6.3).
3. Escolher a planilha do caso `c`; escrever e rodar `gerar_planilhas.py`; `entrada\SHA256SUMS.txt` pronto.
4. Caso `a` primeiro: ele prova o comando. Depois `b`, `d`, `sem_numero`, `r6_1`, `r6_2`, `r6_3`, `r17`, `c`.
5. `amostra60`.
6. Casos cruzados de `b` e `c`, quando o Python liberar.
7. P74 (secao 9).
8. Comparar os `.tsv` das duas sessoes (`git diff --no-index --stat <cpp.tsv> <py.tsv>` e o diff inteiro num arquivo),
   escrever `comparacao.md`, preencher a secao 10 e relatar ao dono no formato do `AGENTS.md`.

Sessao Python (`%USERPROFILE%\gitlab\ssa_consulta_rapida_pyqt6`):

1. Ler `%USERPROFILE%\AGENTS.md`, o `AGENTS.md` do repositorio Python e este plano. O `.clawness\handoff.md` de la e de
   2026-11-24: conferir no git antes de usar um fato dele.
2. `git status --short`, `git branch --show-current`, `git rev-parse HEAD`; registrar. Fazer ao dono a pergunta 1 da
   secao 1. `git fetch origin` uma vez: se falhar por autenticacao, registrar "remoto nao conferido" e seguir.
3. `uv run --no-sync python --version`. Pacote faltando: parar e pedir ao dono (`uv sync` muda o `.venv`).
4. Esperar `entrada\SHA256SUMS.txt`. Copiar `config` do repositorio para `py\config`. Conferir os 5 cabecalhos de 6.1
   em `config/column_mappings.json` do commit medido.
5. Caso `a` primeiro: ele prova o comando da secao 5. Se falhar, parar e avisar; nao trocar por outro caminho.
6. Os outros casos na ordem do C++. Escrever `LIBERADO b` e `LIBERADO c` ao fechar esses bancos.
7. `amostra60` so depois que o C++ terminar a dele (uma rodada pesada por vez).
8. Caso cruzado de `c` sobre a copia do banco do C++.
9. Fechar `py\resultados-python.md`; `git status --short` tem de sair vazio.

Do dono: os 4 pontos da secao 1, avisar uma sessao quando a outra liberar, e as decisoes da secao 10.

## 8. Casos: entrada, execucao, consulta, esperado e criterio

Salvo indicacao, cada sessao roda rescan completo em banco vazio, no seu banco. "Esperado" e o que a leitura de
2026-12-22 diz; o caso e `confirmado` quando os dois lados dao o esperado. Consultas comuns (nome = nome do `.tsv`):

`linhas`:

```
SELECT COALESCE(numero_ssa, '(nulo)') AS numero_ssa, derivada_de, descricao_ssa, situacao, data_cadastro, data_planilha, data_arquivo_origem, arquivo_origem FROM ssa_table ORDER BY descricao_ssa, numero_ssa;
```

`colunas`:

```
SELECT name FROM pragma_table_info('ssa_table') ORDER BY name;
```

`eventos`:

```
SELECT numero_ssa, record_type, record_order, payload_json FROM ssa_event_records ORDER BY numero_ssa, record_type, record_order, payload_json;
```

`eventos_repetidos`:

```
SELECT numero_ssa, record_type, record_order, COUNT(*) AS linhas FROM ssa_event_records GROUP BY numero_ssa, record_type, record_order HAVING COUNT(*) > 1;
```

`derivadas`:

```
SELECT ssa, direct_children_count, descendants_count FROM ssa_derivada_summary ORDER BY ssa;
```

### P118 (a) qtd_derivadas

- Leitura: Python mostra `descendants_count` (`gui/workers/data_loader_query.py:141-158`;
  `armazenamento/derivadas_sync.py:1049-1054`); C++ mostra filhos diretos (`src/query/SqlQueryBuilder.cpp:64-89`).
- Entrada: caso `a`. Consultas: `derivadas` nos dois, e o numero que cada tela usa.

C++ (tabela que a consulta da tela junta; e a coluna impressa pelo CLI):

```
SELECT parent_ssa, qtd_derivadas FROM ssa_table_derived_counts ORDER BY parent_ssa;
```

```
& $cli --db "$raiz\cpp\a\data\ssas.db" --columns numero_ssa,qtd_derivadas
```

Python (a mesma consulta que a tela monta):

```
SELECT s.numero_ssa, COALESCE(d.descendants_count, 0) AS qtd_derivadas FROM ssa_table AS s LEFT JOIN ssa_derivada_summary AS d ON d.ssa = CAST(s.numero_ssa AS TEXT) ORDER BY s.numero_ssa;
```

- Esperado: 202590021 = 1 no C++ e 2 no Python; 202590022 = 1 nos dois; 202590023 = 0 nos dois.
- Alcance, em `real\ssas.db`:

```
SELECT COUNT(*) AS ssas_com_numero_diferente FROM ssa_derivada_summary WHERE descendants_count <> direct_children_count;
```

### P118 (b) cabecalho desconhecido

- Leitura: Python cria a coluna (`extracao/extractor.py:1017-1026`, `armazenamento/database_upsert_logic.py:511-527`;
  nao cria a coluna toda vazia, `:472-487`); C++ pula a coluna (`SsaSpreadsheetMapper.cpp:248-251`,
  `SsaSpreadsheetHeaderCatalog.cpp:261-273`) e o rescan completo recria a tabela
  (`src/infra/sqlite/SqliteSsaImportWriter.cpp:91-106`).
- Entrada: caso `b`. Consultas: `colunas`, `linhas`, e em `data\ssas.import.db` de cada lado:

```
SELECT h.column_key, h.source_header, COUNT(v.value) AS valores FROM source_headers AS h LEFT JOIN source_values AS v ON v.header_id = h.header_id WHERE h.source_header LIKE '%paridade%' GROUP BY h.column_key, h.source_header;
```

- Esperado: `colunas` do Python tem 1 coluna a mais que a do C++ (a de `paridade_b_extra`, com `valor b1` e `valor
  b2`); nenhuma para `paridade_b_vazia`. A consulta do `ssas.import.db` diz se o C++ guarda o valor em outro lugar.
- Cruzado (sessao C++, depois de `LIBERADO b`): copiar `py\b\data\` para `cpp\b_sobre_python\data\`, entrada nova,
  `--force-rescan`, `colunas` de novo. Esperado: a coluna some.
- Alcance: `colunas` em `real\ssas.db` contra `colunas` de `cpp\a`: toda coluna so do banco real some num rescan
  completo do C++.

### P118 (c) payload_json do evento

- Leitura: so o Python poe coluna fora do catalogo no payload (`extractor.py:551-559`; C++
  `src/domain/SsaEventRecords.cpp:203-254`, `SsaSpreadsheetMapper.cpp:702-731`); a chave do evento inclui o payload
  (`database_upsert_logic.py:100`, `:1318-1326`; `src/infra/sqlite/sql/schema.sql:127-140`).
- Rodada 1, pasta `c_controle`, arquivo `_paridade-c-controle`. Consulta `eventos`. Esperado: `.tsv` iguais nos dois.
- Rodada 2, pasta `c_extra`, arquivo `_paridade-c-extra`. Consulta `eventos`. Esperado: o payload do Python tem a
  chave `paridade_c_extra` nas linhas-filhas e o do C++ nao; o resto igual.
- Rodada 3, mesmo app duas vezes (controle): sobre o proprio banco de `c_extra`, incremental com a copia de data
  posterior. Consulta `eventos_repetidos`. Esperado: nenhuma linha.
- Rodada 4, cruzada: o C++ copia `py\c_extra\data\` para `cpp\c_extra_sobre_python\data\`, e o Python copia
  `cpp\c_extra\data\` para `py\c_extra_sobre_cpp\data\`; cada um roda incremental com a copia de data posterior.
  Consulta `eventos_repetidos`. Esperado: 2 linhas por evento que tem linha-filha.
- Se o segundo app pular o arquivo, registrar a mensagem: o caso fica `nao confirmado` por esse caminho.
- Alcance: `eventos_repetidos` em `real\ssas.db` (contagem de linhas).

### P118 (d) numero_ssa "2025-90041" e "2025 90042"

- Leitura: Python converte com `pd.to_numeric(..., errors="coerce")` e o numero vira nulo (`extractor.py:703-709`);
  C++ grava 9 digitos (`SsaImportPolicy.cpp:694-707`).
- Entrada: caso `d`. Consulta: `linhas`.
- Esperado: C++ tem 202590041, 202590042 e 202590043. Python tem 202590043; `D HIFEN` e `D ESPACO` ficam com numero
  `(nulo)` (ou ausentes: registrar qual).

### P118, achado novo: linha sem numero valido e com descricao

- Leitura: C++ rejeita a linha (`SsaImportPolicy.cpp:1046-1051`, `SsaSpreadsheetMapper.cpp:809-817`); Python mantem,
  sem numero (`extractor.py:1366-1368`, `database_upsert_logic.py:2333-2339`).
- Entrada: caso `sem_numero`. Consulta: `linhas`; no `run.log`, as linhas com "numero invalido".
- Esperado: C++ 1 linha (202590051). Python 3 linhas, 2 com numero `(nulo)`.
- Alcance, em `real\ssas.db`, e a diferenca de `linhas` na `amostra60`:

```
SELECT COUNT(*) AS linhas_sem_numero FROM ssa_table WHERE numero_ssa IS NULL OR TRIM(numero_ssa) = '';
```

### P70 R6 aba nao reconhecida com linhas preenchidas

- Leitura: C++ rejeita o arquivo inteiro (`src/infra/import/SpreadsheetImportWorkflowPort.cpp:314`, `:327`,
  `:374-375`; o comentario de `:276-277`, que diz que o Python bloqueia, esta velho);
  Python descarta so as linhas da aba, com aviso (`core/import_single_file.py:328-329`, `extractor.py:1390-1409`). O
  criterio de aba tambem difere: C++ quer, nas 15 primeiras linhas, uma com numero ou descricao e 3 cabecalhos
  conhecidos (`SsaSpreadsheetMapper.cpp:168-193`); Python usa a primeira celula da coluna A ou a linha com 2
  cabecalhos conhecidos nas 30 primeiras (`extractor.py:888-920`, `:1062-1067`).
- Entradas: `r6_1`, `r6_2`, `r6_3`, uma rodada cada. Consulta: `linhas`; codigo de saida; linhas do log sobre o arquivo.
- Esperado no C++: 0 linhas e arquivo rejeitado nos 3. Esperado no Python: 2 linhas em `r6_1` e `r6_2`, com aviso das
  linhas descartadas; `r6_3` a medir (a aba `Dois` nao tem `Emitida Em`, e o Python confere as colunas obrigatorias
  no conjunto das abas, `extractor.py:1266`: pela leitura, 4 linhas).
- Alcance: na `amostra60`, a lista de arquivos rejeitados por cada app (log).

### P70 R17 precedencia de datas na mescla por linha

- Leitura: por linha, o Python compara (data da planilha, data do arquivo, `data_cadastro` so sem as outras), e a
  linha datada vence a do banco que so tem `data_cadastro` (`database_upsert_logic.py:553-557`, `:821-835`); o C++
  compara uma chave so (`SsaImportPolicy.cpp:418-429`, `:1140-1177`).
- Passo 1: rescan completo com `Paridade_r17_base_...`. Consulta `linhas` (guardar como `linhas_antes`).
- Passo 2, com o app encerrado, no banco de cada sessao. Ler antes o `data_cadastro` gravado e manter o formato dele,
  trocando so a data para 2026-06-01 10:00:

```
UPDATE ssa_table SET data_planilha = NULL, data_arquivo_origem = NULL, arquivo_origem = NULL, data_cadastro = '2026-06-01 10:00:00' WHERE numero_ssa = '202590071';
```

- Passo 3: incremental so com `Paridade_r17_nova_...` (data do nome 2026-03-01, anterior ao `data_cadastro` do banco).
  Consulta `linhas`.
- Esperado para 202590071: C++ fica com `derivada_de` = 202590072 e `R17 BASE`; Python fica com `derivada_de` =
  202590073. `descricao_ssa` no Python: a medir (a leitura diz que por campo a chave e a mesma, entao `R17 BASE`).
- Se um app recusar o banco alterado, registrar a mensagem: `nao rodou`.
- Alcance, em `real\ssas.db` (0 = a diferenca nao acontece nos dados de hoje):

```
SELECT COUNT(*) AS linhas_so_com_data_cadastro FROM ssa_table WHERE COALESCE(TRIM(data_planilha), '') = '' AND COALESCE(TRIM(data_arquivo_origem), '') = '';
```

### Amostra de 60 planilhas reais (`amostra60`)

- Cada sessao: rescan completo em banco vazio com as 60. C++ primeiro, Python depois.
- Consultas: `linhas`, `colunas`, `eventos`, `derivadas`; no C++ tambem `ssa_table_derived_counts` (caso `a`).
- Comparacao: diff dos `.tsv`. Cada diferenca entra num dos achados acima ou vira achado novo, com numero da SSA e
  arquivo. Criterio: nenhuma diferenca fora dos achados conhecidos.

## 9. P74 (so C++): destrutor do MainViewModel

- Leitura: o destrutor chama `tabs_.clear()` (`src/presentation/MainViewModel.cpp:173-182`), que espera a captura na
  thread da tela (`src/presentation/SearchTabsViewModel.cpp:240-247`). Nos caminhos de saida ele nao espera: a saida
  normal so fica pronta com `tabs_.capturing()` falso (`MainViewModel.cpp:475-485`, `:499-514`); a saida forcada usa
  `std::_Exit` (`app/desktop/DesktopApplicationRuntime.cpp:60-83`); o resto cai no vigia de 20 s
  (`app/desktop/main.cpp:72-81`). Linhas conferidas em 2026-12-24, depois da revisao de codigo (P200).
- Prova barata por execucao, com o binario `dev` que ja existe: o slot que prende uma captura e mostra que
  `closeAll()` volta em menos de 100 ms e que `capturing()` fica verdadeiro ate o worker acabar
  (`tests/integration/SearchTabsViewModelTests.cpp:738-764`).

```
$env:QT_QPA_PLATFORM = "offscreen"
& "$repoCpp\build\w\amd64\msvc\msvc22\dev\ssa_qt_frozen_search_tests.exe" close_all_returns_while_a_capture_is_still_running -o "$raiz\cpp\p74\slot.txt,txt"
```

- O que a execucao nao cobre: nenhum teste prende uma captura e confere `shutdownReady()` falso no `MainViewModel`
  (`HeldCapture` so aparece em `SearchTabsViewModelTests.cpp:187` e `:740`; os 3 arquivos de `tests\smoke` com
  `requestShutdown` ou `shutdownReady`, `FrozenSearchQmlTest.cpp`, `PreferenceLifecycleTest.cpp` e
  `PresentationSmokeTest.cpp`, nao usam `HeldCapture`). Esse elo fica pela leitura de `MainViewModel.cpp:478` e
  `:506`. Prova-lo por execucao pede um slot novo de teste, que e mudanca de codigo e fica fora deste plano.

## 10. Decisoes do dono (preencher depois de medir)

| Achado | Decisao: qual lado segue | Medido no C++ | Medido no Python | Alcance nos dados reais |
| --- | --- | --- | --- | --- |
| P118 (a) qtd_derivadas | filhos diretos (C++) ou todos os descendentes (Python) | 1, 1 e 0, como a leitura dizia | nao rodou | as duas telas dariam numero diferente em 2.737 de 104.994 SSAs |
| P118 (b) cabecalho desconhecido | criar coluna (Python) ou ignorar (C++); e o que o rescan completo do C++ faz com a coluna ja criada | nenhuma coluna nova; os valores ficam no `ssas.import.db` | nao rodou | nenhuma coluna do banco real sumiria num rescan completo |
| P118 (c) payload do evento | payload so com colunas do catalogo (C++) ou com todas (Python) | igual ao controle, sem a coluna nova; nada repetido ao importar de novo | nao rodou | nao medido |
| P118 (d) numero com hifen ou espaco | gravar 9 digitos (C++) ou deixar sem numero (Python) | 202590041 e 202590042 gravados | nao rodou | nao medido |
| P118 linha sem numero e com descricao | rejeitar a linha (C++) ou manter sem numero (Python) | linha rejeitada, contada no log | nao rodou | 0 linhas sem numero |
| P70 R6 aba nao reconhecida | rejeitar o arquivo (C++) ou descartar so as linhas da aba (Python); e qual criterio de aba vale | arquivo rejeitado nos 3 casos | nao rodou | 0 de 60 na amostra; no log do programa do dono, de 2026-11-25 a 2026-12-24, 39 recusas por cabecalho, nenhuma de relatorio de SSA |
| P70 R17 data na mescla por linha | chave unica (C++) ou a linha datada vence (Python) | fica a linha do banco | nao rodou | 0 linhas so com `data_cadastro` |
| P74 destrutor | fechar com a leitura mais o slot, ou pedir o slot novo de teste | o slot passou | nao se aplica | nao se aplica |

Recomendacao do Claude (2026-12-24), aceita pelo dono no mesmo dia: fechar P70, P74 e P118 sem rodar o lado Python e sem
mudar o C++. Com os dados de hoje so o (a) muda um numero na tela, e o do C++ e a quantidade de SSAs que tem aquela em
"Derivada de" (`src/infra/sqlite/sql/schema.sql:175`), a mesma que o filtro dessa coluna devolve (conferido na copia do
banco: 0 diferencas). O do Python soma os descendentes de todos os niveis e tambem as relacoes de outro tipo (Complementa
a, Consequencia a). Nos outros pontos o C++ guarda mais (b, d) ou nao houve caso (linha sem numero, R6, R17).

Achado ao medir o (a), fora destes pontos: as relacoes de outro tipo estao no banco e nenhuma tela do C++ as mostra; o
Python mostra. E o P203 do `RECOVERY_BACKLOG.md`.

O banco real tem 11.892 chaves de evento com mais de uma linha. Nao e repeticao: o esquema guarda cada versao do evento
de proposito (`schema.sql:125-126`) e a linha do tempo junta as que so mudam o tempo corrido (P102). Conferido na copia
do banco: mudam o tempo do dia do relatorio, a data de fim do desvio ou da parcial, ou o rotulo da reprogramacao.

O resultado entrou como nota datada nas linhas P70, P74 e P118, agora em `docs/backlog/concluidos.md`.

## 11. Nao confirmado ao escrever este plano (nada foi rodado)

- Os comandos Python da secao 5: lidos em `launchers/cli_entry.py:230-263` e `:303-365`,
  `launchers/runtime_entry_helpers.py:53-119`, `core/config_manager.py:219-234`, `utils/path_safety.py:38-49` e
  `core/app_logic.py:3208-3249`. O caso `a` e a prova.
- Se `ensure_default_settings` grava em `config/settings.json`: nao li a funcao; a copia de `config` evita o risco.
- `--columns numero_ssa,qtd_derivadas` no CLI C++ e se o CLI imprime os avisos de "numero invalido".
- O nome da coluna que o Python cria no caso `b` (a consulta `colunas` mostra).
- Se cada app aceita a linha alterada por SQL no `r17` e se le de novo o arquivo de data posterior no caso `c`.
- Se `real\ssas.db` tem as tabelas `ssa_derivada_summary` e `ssa_event_records` (tabela ausente: registrar).
- A sintaxe do `.backup` do `sqlite3` da secao 6.3 (a primeira execucao e a prova; o `quick_check` confere a copia).
- Se o Python le a data do nome como dia-mes-ano, igual ao C++: a consulta `linhas` mostra `data_planilha` nos dois.
- De qual commit e o exe Python de 2026-11-24 e qual Python o dono usa (pergunta 1 da secao 1).
- O remoto do Python (fetch falhou por autenticacao).

## 12. Limpeza

So depois das decisoes da secao 10. Apagar primeiro `real\` (dados reais) e as pastas `data\` e `docs_entrada\` dos
casos. Ficam `comparacao.md`, os dois arquivos de resultados, `entrada\SHA256SUMS.txt` e os `.tsv`. Gravar
`manifesto_apagados.txt` na pasta de trabalho com o que saiu. Conferir a guarda do banco real (secao 3) antes de
apagar.
