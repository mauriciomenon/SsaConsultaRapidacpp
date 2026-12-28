# Dicionario do schema SQLite

Este documento descreve o contrato compartilhado por GUI, CLI, validador e
importador. A fonte de verdade executavel e `domain::ColumnCatalog`; a GUI e a
CLI nao mantem listas paralelas de colunas.

## Identidade

| Campo | Valor |
| --- | --- |
| Tabela | `ssa_table` |
| Versao do catalogo | `1` |
| Colunas obrigatorias no workbook | `numero_ssa`, `descricao_ssa`, `data_cadastro` |
| Chave logica | `numero_ssa` |
| Coluna derivada | `qtd_derivadas` |

`ColumnCatalog::schemaVersion()` identifica a versao do contrato em codigo; ela
nao e uma tabela de metadados gravada no SQLite atual. A validacao usa a versao
do catalogo e compara as colunas persistidas diretamente.

`ColumnCatalog::schemaColumns()` retorna as colunas persistidas. A lista inclui
tipagem (`Text`, `Integer` ou `DateText`), rotulo e largura padrao. O validador
SQLite compara a tabela contra essa lista completa. O mapper de planilhas usa
`requiredSchemaColumns()` para validar o cabecalho antes de aceitar linhas.

## Uso por camada

| Consumidor | Contrato |
| --- | --- |
| GUI | `schemaColumns()` para labels, tipos, visibilidade e largura |
| CLI | `schemaColumns()` para validacao e diagnostico de colunas |
| Validador SQLite | `schemaTableName()` e `schemaColumns()` |
| Mapper XLSX | `requiredSchemaColumns()` e o catalogo de aliases |
| SQL writer | as mesmas chaves, com `numero_ssa` como identidade |

## Regras de compatibilidade

- Coluna obrigatoria ausente rejeita o workbook antes da escrita SQLite.
- Coluna opcional ausente nao apaga valor existente durante merge incremental.
- Campo inteiro invalido em coluna comum vira `NULL` e o texto original vai para
  `valores_originais` (`ssa-import.md`); contagem fracionaria ou acima de int64 em
  `num_reprogramacoes`, `total_de_reprogramacoes` e `numero_desvios` rejeita o
  arquivo. Nao existe conversao silenciosa para zero.
  Texto anterior, mantido: "Campo inteiro invalido rejeita a linha; nao existe
  conversao silenciosa para zero ou `NULL`."
  Atualizado em 2026-11-08 (P88, opcao B decidida pelo dono; o texto acima fica
  como registro): na planilha, contagem fracionaria ou acima de int64 nessas tres
  colunas vira `NULL`, o texto original vai para `valores_originais`, nao recebe o
  total, e a importacao mostra um aviso por arquivo na tela e no log. O arquivo
  nao e mais rejeitado. Um valor desses ja gravado num banco antigo continua
  rejeitando quando a SSA e atualizada.
- Colunas de `ssa_table` (conferido 2026-11-09, P95c): `src/infra/sqlite/sql/schema.sql` cria 83.
  O import acrescenta 3 por `ALTER TABLE`, na ordem: `data_arquivo_origem`
  (`SqliteSsaImportWriter.cpp:87`, mesma instrucao do Python), depois `valores_originais` e
  `campos_rank` na primeira escrita real. Um banco ja importado tem 86 colunas (o banco
  operacional confere). As 3 sao metadado interno: nao entram no catalogo visual nem no
  schema que o validador exige.
- Atualizado 2026-11-26 (P117): a ordem acima nao e garantida. `valores_originais` so nasce quando
  uma linha traz valor original (`SqliteSsaImportWriter.cpp:1130-1136`); `campos_rank` nasce na
  primeira escrita real e pode vir antes dela.
- `qtd_derivadas` e derivada e nao faz parte da escrita do snapshot importado.
- Uma recriacao deve ocorrer em caminho novo ou depois de renomear o banco
  anterior. O banco anterior permanece disponivel para validacao e rollback.
- Indice da ordem padrao (dono, 2026-11-24): `idx_ssa_table_status_last_numero_ssa_desc`
  (`schema.sql:172`) usa o mesmo texto da consulta da lista (`query::statusLastSortExpression`):
  encerradas `SCA`, `SCC`, `SES` e `STE` no fim; antes so `STE`. Quando o texto guardado difere,
  a importacao refaz o indice (`ensureExactIndex`; 0,27 s no banco real). Sem ele, cada pagina da
  lista leva 160 a 300 ms em vez de menos de 1 ms. O texto e DDL comum com o Python
  (`config/schema.sql` e `armazenamento/ssa_table_parity.py`); o teste `DataSetupBootstrap: the
  shared schema text builds the index the list order uses` confere o lado C++.

## Valores de origem

Atualizado 2026-11-23: `ssa_source_files` e `ssa_source_values` saem do banco de consulta para
`ssas.import.db`, com os mesmos dados; ver "Valores de origem no banco de importacao" abaixo. O
texto desta secao continua valendo para o significado de cada coluna.

Desde 2026-11-05 (fatia 1 de `docs/local/plans/2026-11-05-import-correction-plan.md`) cada valor das
linhas validas de uma planilha aceita fica guardado como chegou, fora de `ssa_table`. Escrita:
`src/infra/sqlite/SqliteSsaSourceValueWriter.cpp`; captura: `SsaSpreadsheetMapper::map` e,
para o relatorio da API do SAM, `SsaSpreadsheetMapper::captureSourceRows` antes da adaptacao.

`ssa_source_files` - uma linha por (conteudo do arquivo, aba, data do arquivo):

| Coluna | Significado |
|---|---|
| `file_sha256` | SHA-256 do conteudo; o mesmo conteudo com outro nome ("__1", outra pasta) tem a mesma identidade |
| `sheet` | nome da aba |
| `file_timestamp` | data do arquivo: data/hora do nome; sem ela, modificacao e criacao; `''` se nenhuma |
| `file_name` | menor nome visto para esse conteudo e data |
| `headers_json` | cabecalhos da aba na ordem; coluna ausente nao aparece |

`ssa_source_values` - uma linha por valor distinto, com a primeira e a ultima ocorrencia:

| Coluna | Significado |
|---|---|
| `numero_ssa` | numero ja normalizado |
| `column_key` | chave semantica da origem: em geral a coluna do app, mas pode nao ser coluna do app (nao precisa existir no `ColumnCatalog`). Chaves fechadas fora do app: `justificativa_sem_apr` (cabecalho `Justificativa sem APR`, que o app mapeia para `justificativa`) e, para `Desde`/`Ate` repetidos, `tempo_disponivel_desde\|ate`, `tempo_excedido_desde\|ate`, `tempo_total_desde\|ate` conforme o cabecalho de tempo que vem antes (`header_context`). `''` para cabecalho desconhecido, sem rotulo, `Desde`/`Ate` repetido sob outro cabecalho, a data de cadastro/emissao que perdeu a disputa por `data_cadastro`, ou relatorio da API do SAM. Contagem x rotulo (`Reprogramacoes`, `Desvio`) nao tem chave propria nesta fatia: o significado esta em `source_header` e no `value` |
| `source_header` | cabecalho exatamente como na planilha; `''` para celula sem rotulo |
| `header_context` | so para cabecalho repetido: o cabecalho unico mais proximo antes dele (ex. `Tempo Excedido` antes do 2o `Desde`); senao `''` |
| `header_occurrence` | ocorrencia do cabecalho dentro do contexto; sem rotulo = posicao da coluna (1 = A) |
| `value` | valor como chegou (grafia original do leitor); `''` = celula vazia numa coluna que existe |
| `first_*`, `last_*` | primeira e ultima ocorrencia: `timestamp`, `file` (`file_sha256`), `sheet`, `row` (linha do Excel) |

Regras:

- Ordem das ocorrencias: `(timestamp, file, sheet, row)`, comparacao por bytes. A ocorrencia e
  trocada inteira, nunca coluna por coluna. So minimo e maximo: o resultado e o mesmo em
  qualquer ordem de importacao, divisao em lotes, repeticao ou rescan.
- (Nota 2026-11-24: exceto pelo reset total `--reset-db`, ver "Valores de origem no banco de
  importacao".) Nunca apagadas pelo app; o rescan completo do Python/C++ recria `ssa_table` mas nao estas
  tabelas. Gravadas dentro do savepoint do arquivo, antes de as linhas entrarem na importacao:
  planilha rejeitada ou importacao desfeita nao deixam nada.
- Fora: linha sem numero de SSA valido, segunda linha de uma SSA com celulas mescladas (vai
  para `ssa_event_records`), linhas acima do cabecalho, planilhas de derivadas.
- `valores_originais` em `ssa_table` nao muda nesta fatia: chave fora do catalogo C++ continua
  removida no update (contrato do teste "SSA merge keeps originals per matching source and
  removes stale keys"); o valor como chegou fica em `ssa_source_values`.
  Nota 2026-11-12: o teste acima foi apagado no corte `2a8e157`; o contrato hoje e provado pelo
  TEST_CASE "ssa import update drops originals of columns outside the catalog and keeps the rank
  valid" (`tests/integration/SpreadsheetImportWorkflowPortTests.cpp`), sobre o filtro de
  `SqliteSsaImportWriter.cpp:1121-1127`.

`ssa_situacao_observations` (2026-11-09) - uma linha por (SSA, data da planilha, situacao), na
mesma gravacao e com as mesmas regras de `ssa_source_values` (savepoint do arquivo, nunca
apagada, mesmo resultado em qualquer ordem: `INSERT OR IGNORE`):

| Coluna | Significado |
|---|---|
| `numero_ssa` | numero ja normalizado |
| `observed_at` | `file_timestamp` da planilha que mostrou a SSA nesse estado |
| `situacao` | situacao como chegou (celula vazia nao entra) |

Motivo: `ssa_source_values` guarda um intervalo por valor, entao uma volta a um estado anterior
(AMP > SEE > AMP) vira um so AMP do primeiro ao ultimo dia e a ordem se perde. Na releitura das
2.076 planilhas de 2026-11-09, 281 SSAs voltam a um estado anterior (ex. 202505410, 15 parciais).
As faixas de cada estado saem por consulta: ordenar por `observed_at` e juntar dias seguidos com
a mesma situacao. Cada transicao fica entre o ultimo dia do estado anterior e o primeiro do
novo; a hora exata, o responsavel e o grupo de acesso de cada passo (Historico de Alteracoes do
SAM) nao vem nas planilhas.

## Banco de importacao

Desde 2026-11-10 (P103 passo 1, `docs/local/plans/2026-11-09-p103-banco-de-importacao.md`) a
importacao registra cada linha aceita por impressao digital num arquivo proprio,
`<pasta>/<nome>.import.db` (ex. `data/ssas.import.db`), anexado como `import_db` so na sessao de
escrita (`src/infra/sqlite/SqliteImportRegistry.cpp`). O app nunca le este arquivo; o banco de
consulta nao muda nesta etapa (`ssa_source_values` e `ssa_situacao_observations` continuam).

- Impressao digital: Blake2b-160 em hex do cabecalho da aba e das mesmas celulas que entram em
  `ssa_source_values` (com a posicao), cada texto com o tamanho na frente. Mesma linha sob o
  mesmo cabecalho tem a mesma impressao em qualquer arquivo ou data; sem tolerancia a ponto ou
  espaco. Captura: `SsaSpreadsheetMapper` (relatorio principal e relatorio da API do SAM).
- `import_files` - uma linha por (conteudo, aba, data do arquivo), `file_id` numerico, menor
  nome visto (mesma regra de `ssa_source_files`).
- `import_row_versions` - uma linha por (SSA, impressao digital): conteudo novo vira versao
  nova; conteudo ja visto (inclusive volta a um anterior) reaproveita a versao.
- `import_row_sightings` - uma linha por (`file_id`, linha do Excel) com a versao vista nela:
  linha igual a anterior so acrescenta esta "vista de novo".
- Geracao: a cada gravacao um identificador novo vai para `import_meta` (no arquivo de
  importacao) e para `ssa_import_link` (unica tabela nova no banco de consulta, uma linha). Na
  abertura da sessao de escrita, geracoes diferentes (banco trocado, restaurado de backup ou
  configurado de outra pasta) ou rescan completo esvaziam o arquivo de importacao: ele se
  refaz das planilhas.
- Gravado no mesmo savepoint do arquivo que `ssa_source_values`: planilha rejeitada ou
  importacao desfeita nao deixam nada. Com rollback journal (o padrao) os dois arquivos
  confirmam juntos.
- Rescan: o arquivo viaja com o banco como o de analytics (copia de trabalho e publicacao, com
  o anterior posto de volta se a publicacao do banco falhar). Configuracao de dados e
  `scripts/install-new-database.ps1` nao o levam ainda: sem ele a geracao nao bate e a proxima
  importacao comeca um registro novo.
- Atualizado 2026-11-10: a configuracao de dados por copia de banco leva o `.import.db` da
  origem (se houver) e substitui um que tenha sobrado na pasta de destino (ele se refaz das
  planilhas). A configuracao por planilhas ainda NAO publica o seu: o teste "initial data setup
  publishes the database with its processed workbooks" fixa a pasta com `ssas.analytics.db` e
  `ssas.db`; decisao do dono pendente. `scripts/install-new-database.ps1` leva o
  `ssas.import.db` quando a pasta nova tem um: confere `quick_check` e se a geracao bate com
  `ssa_import_link` do `ssas.db` novo, e guarda o atual como `.bak-<data>` como os outros.

## Valores de origem no banco de importacao (P103 passo 3, 2026-11-23)

Aprovado pelo dono em 2026-11-23 (opcao a). `ssa_source_values` (1.418 MiB de 1.803 no banco
operacional, 4.244.444 linhas, nenhuma leitura no app) e `ssa_source_files` saem do banco de
consulta e vao para `ssas.import.db`, com a procedencia por numero. Os dados sao os mesmos: a
releitura por juncao da forma nova deu 0 diferencas nos dois sentidos contra a tabela antiga
(copia do banco operacional, 2026-11-23). Tamanho medido: 222 MiB no banco de importacao; o
banco de consulta fica perto de 385 MiB depois de "Compactar DB" (VACUUM existente).
`ssa_situacao_observations` continua no banco de consulta (a linha do tempo le dela).

Valem para os dois apps (C++ e Python) as mesmas tabelas e o mesmo SQL:

```sql
CREATE TABLE IF NOT EXISTS import_db.source_files (
    file_id INTEGER PRIMARY KEY,
    file_sha256 TEXT NOT NULL,
    sheet TEXT NOT NULL,
    file_timestamp TEXT NOT NULL,
    file_name TEXT NOT NULL,
    headers_json TEXT NOT NULL,
    UNIQUE (file_sha256, sheet, file_timestamp)
);
CREATE TABLE IF NOT EXISTS import_db.source_headers (
    header_id INTEGER PRIMARY KEY,
    column_key TEXT NOT NULL,
    source_header TEXT NOT NULL,
    header_context TEXT NOT NULL,
    header_occurrence INTEGER NOT NULL,
    UNIQUE (column_key, source_header, header_context, header_occurrence)
);
CREATE TABLE IF NOT EXISTS import_db.source_values (
    numero_ssa TEXT NOT NULL,
    header_id INTEGER NOT NULL,
    value TEXT NOT NULL,
    first_file_id INTEGER NOT NULL,
    first_row INTEGER NOT NULL,
    last_file_id INTEGER NOT NULL,
    last_row INTEGER NOT NULL,
    PRIMARY KEY (numero_ssa, header_id, value)
) WITHOUT ROWID;
```

- `source_files`: as colunas de `ssa_source_files`, mais `file_id`. Mesma regra: uma linha por
  (conteudo, aba, data); `file_name` fica com o menor nome visto; `headers_json` o primeiro.
- `source_headers`: as quatro colunas de identidade do cabecalho de `ssa_source_values`, uma vez.
- `source_values`: um valor distinto por (SSA, cabecalho, valor). `first_*`/`last_*` apontam para
  a linha de `source_files` (antes: `first_file` era o `file_sha256`, com `first_sheet` e
  `first_timestamp` ao lado) e a linha do Excel.
- Ordem das ocorrencias sem mudanca: `(file_timestamp, file_sha256, sheet, row)` da linha de
  `source_files` apontada, comparacao por bytes; minimo e maximo, mesmo resultado em qualquer
  ordem.
- Nunca apagadas: a troca de geracao e o rescan completo esvaziam so o registro de impressoes
  (`import_files`, `import_row_versions`, `import_row_sightings`, `import_meta`). Nenhum app
  apaga ou recria o arquivo `ssas.import.db` inteiro.
  Excecao (2026-11-24): o reset total pedido pelo usuario (`--reset-db`, sem `--keep-history`)
  esvazia `source_values`, `source_headers` e `source_files`, como fazia quando os valores
  estavam no banco principal (CHANGELOG 0.9.99); ver `external-commands.md`.
- Acrescentado 2026-11-24: publicar por cima uma copia de trabalho que partiu do
  `ssas.import.db` atual e aceito, porque o resultado e superconjunto (rescan do C++,
  `SpreadsheetImportWorkflowPort.cpp:379-404`, com o anterior guardado como
  `.before-publication` e posto de volta se a publicacao do banco falhar). O Python junta os
  valores no arquivo existente; o resultado e o mesmo. Recriar vazio nunca. Gravacao do outro app
  durante um rescan se perde: vale a regra de nunca gravar com os dois apps ao mesmo tempo.
- Acrescentado 2026-11-24: a configuracao de dados e a copia de banco pela GUI (Python) guardam o
  `ssas.import.db` que sobrou no destino como `ssas.import.db.anterior-<aaaammdd-hhmmss>`, como o
  arquivo de analytics, e param sem mexer em nada se houver `-journal` ou `-wal` ao lado dele (o
  journal seria aplicado ao arquivo novo de mesmo nome).
- So rollback journal: a migracao numa transacao e atomica entre os dois arquivos; com o banco
  principal em WAL um travamento entre os commits perderia dado. Nenhum dos apps liga WAL.

Gravacao de um arquivo (no savepoint do arquivo, como antes):

```sql
INSERT INTO import_db.source_files (file_sha256, sheet, file_timestamp, file_name, headers_json)
VALUES (?, ?, ?, ?, ?)
ON CONFLICT (file_sha256, sheet, file_timestamp) DO UPDATE SET file_name = excluded.file_name
WHERE excluded.file_name < file_name;
SELECT file_id FROM import_db.source_files WHERE file_sha256 = ? AND sheet = ? AND file_timestamp = ?;

INSERT OR IGNORE INTO import_db.source_headers (column_key, source_header, header_context, header_occurrence)
VALUES (?, ?, ?, ?);
SELECT header_id FROM import_db.source_headers
WHERE column_key = ? AND source_header = ? AND header_context = ? AND header_occurrence = ?;

INSERT INTO import_db.source_values VALUES (?, ?, ?, ?, ?, ?, ?)
ON CONFLICT (numero_ssa, header_id, value) DO UPDATE SET
    first_file_id = iif(NEW_FIRST < OLD_FIRST, excluded.first_file_id, first_file_id),
    first_row = iif(NEW_FIRST < OLD_FIRST, excluded.first_row, first_row),
    last_file_id = iif(NEW_LAST > OLD_LAST, excluded.last_file_id, last_file_id),
    last_row = iif(NEW_LAST > OLD_LAST, excluded.last_row, last_row)
WHERE NEW_FIRST < OLD_FIRST OR NEW_LAST > OLD_LAST;
```

com (escrito por extenso no SQL; sao subconsultas de uma linha):

```sql
NEW_FIRST = (SELECT file_timestamp, file_sha256, sheet, excluded.first_row
             FROM import_db.source_files WHERE file_id = excluded.first_file_id)
OLD_FIRST = (SELECT file_timestamp, file_sha256, sheet, source_values.first_row
             FROM import_db.source_files WHERE file_id = source_values.first_file_id)
NEW_LAST  = (SELECT file_timestamp, file_sha256, sheet, excluded.last_row
             FROM import_db.source_files WHERE file_id = excluded.last_file_id)
OLD_LAST  = (SELECT file_timestamp, file_sha256, sheet, source_values.last_row
             FROM import_db.source_files WHERE file_id = source_values.last_file_id)
```

Migracao (uma vez, na primeira sessao de escrita de qualquer app que ache
`main.ssa_source_values`; dentro da transacao de escrita, com `import_db` anexado):

1. Conferir que toda ocorrencia de `main.ssa_source_values` tem a sua linha em
   `main.ssa_source_files` (`first_file`/`last_file` = `file_sha256`, mais aba e data). Se
   faltar alguma: erro, nada muda (nao apagar dado que nao foi copiado).
2. `INSERT INTO import_db.source_files (...) SELECT ... FROM main.ssa_source_files WHERE true`
   com o mesmo `ON CONFLICT` da gravacao.
3. `INSERT OR IGNORE INTO import_db.source_headers (...) SELECT DISTINCT ... FROM
   main.ssa_source_values`.
4. `INSERT INTO import_db.source_values SELECT v.numero_ssa, h.header_id, v.value, f.file_id,
   v.first_row, l.file_id, v.last_row FROM main.ssa_source_values AS v JOIN
   import_db.source_headers AS h USING (column_key, source_header, header_context,
   header_occurrence) JOIN import_db.source_files AS f ON (f.file_sha256, f.sheet,
   f.file_timestamp) = (v.first_file, v.first_sheet, v.first_timestamp) JOIN
   import_db.source_files AS l ON (l.file_sha256, l.sheet, l.file_timestamp) = (v.last_file,
   v.last_sheet, v.last_timestamp) WHERE true` com o mesmo `ON CONFLICT` da gravacao (junta
   com o que o outro app ja tenha gravado na forma nova).
5. `DROP TABLE main.ssa_source_values; DROP TABLE main.ssa_source_files;`
6. O arquivo so encolhe com "Compactar DB" (VACUUM); a migracao nao compacta sozinha.

Medido na copia do banco operacional (2026-11-23), com este SQL: passos 1-4 em ~13 s; 0
ocorrencias sem arquivo; 4.244.444 valores, 1.615 arquivos, 79 cabecalhos; `ssas.import.db` de
prova com 223 MiB; ida e volta contra as tabelas antigas com 0 diferencas nos dois sentidos.

## Hora de entrada na situacao (P1, 2026-11-24)

Aprovado pelo dono em 2026-11-24 (plano revisado por Codex e DeepSeek V4.1 Flash, os dois "GO WITH
CHANGES"). `main.ssa_situacao_observations` ganha `entered_at TEXT` (nullable): o "Tempo Total /
Desde" da MESMA linha do relatorio que deu a observacao, convertido de `dd/MM/yyyy HH:mm:ss` para
`yyyy-MM-dd HH:mm:ss` (com segundos; a tela mostra so hh:mm, decisao D3). Celula sem esse formato
grava NULL. O valor original continua intocado em `import_db.source_values`.

- Gravacao (os dois apps): uma observacao por linha aceita com situacao, a partir da propria
  linha (situacao e "Desde" juntos, nunca das faixas de valores agrupados).
  `INSERT INTO main.ssa_situacao_observations (numero_ssa, observed_at, situacao, entered_at)
  VALUES (?, ?, ?, ?) ON CONFLICT (numero_ssa, observed_at, situacao) DO UPDATE SET entered_at =
  excluded.entered_at WHERE excluded.entered_at IS NOT NULL AND (entered_at IS NULL OR
  excluded.entered_at < entered_at)`: linha vista de novo preenche o que faltava; duas linhas do
  mesmo dia ficam com o menor, em qualquer ordem.
- Banco antigo: na primeira gravacao, `ALTER TABLE ... ADD COLUMN entered_at TEXT` se faltar. A
  leitura funciona sem a coluna. Dados antigos: releitura completa das planilhas (decisao D1),
  sem SQL de preenchimento.
- Leitura (so o C++ tem linha do tempo): a faixa de uma situacao comeca no `entered_at` da sua
  primeira observacao quando (a) a situacao e SEE, SPG, APG, SAD, SAS ou APL (D2a, provisorio:
  levantamento em andamento), (b) nao e a primeira faixa da SSA (D4a), e (c) o horario cai
  depois da ultima observacao da situacao anterior e nao depois da primeira observacao desta;
  senao, a hora da primeira planilha, como antes. Transicoes, tempo decorrido, PNG e SVG usam a
  mesma hora, com a origem: "hora do relatorio" ou "primeira planilha". Duas situacoes no mesmo
  instante ficam em ordem fixa (`observed_at`, depois `situacao`).
  (Substituido 2026-11-30, 0.9.105, na trava (c): "depois da ultima observacao da situacao
  anterior" passa a ser "depois do maior entre o inicio da faixa anterior e a ultima observacao
  antes do instante desta", e "no proprio `ate_2` ou depois" quando a faixa anterior e pelo
  registro (P122); ver o item de 2026-11-30 abaixo.)
- Atualizado 2026-11-24 (levantamento D2, aprovado pelo dono): APG e SAD saem da lista; ficam
  SEE, SPG, SAS e APL. Em "Pendentes de Programar" o "Desde" repete "Emitida Em" em todas as
  linhas (39.438 de 39.438); em SAD o relogio e o da fase de aprovacao, que comeca em SAS (278
  de 278 SSAs vistas nos dois com o mesmo "Desde"). STE e SCA vem de "SSAs com Desvio na
  Programacao", onde Desde/Ate sao o periodo de um desvio antigo. Segunda etapa (nao feita):
  filtrar tambem pela familia do relatorio e tratar as esperas (AAT, AMP...).
- Gravacao, alinhada com o Python em 2026-11-24: `entered_at` so com digito em todas as posicoes
  de data e hora; senao NULL.
- Atualizado 2026-11-25 (dono): (1) o `entered_at` pode vir de qualquer observacao da faixa, nao
  so da primeira (a primeira planilha numa situacao costuma ser relatorio geral, sem a coluna); vale
  o primeiro, em ordem de `observed_at`, que passa na trava (c), que nao muda. (2) Hora sem
  `entered_at` aceito: a tela mostra o que se sabe, "entre <ultima observacao da situacao anterior>
  e <primeira observacao desta>", ou "ate <primeira observacao>" na primeira faixa; o rotulo
  "primeira planilha" sai. O tempo decorrido ganha "~" quando um dos lados e hora de planilha.
  (3) Cada situacao da linha do tempo mostra quanto tempo a SSA ficou nela: ate a entrada na
  seguinte, ou ate a ultima observacao para a situacao atual (nao ate a hora do computador).
- Atualizado 2026-11-25 (dono, esperas so com o que ja esta gravado): as esperas AAD, AAT, ACC,
  ACS, ADM, AIM, ALE, AMP, APV, ASL e ASO entram na lista da regra (a) (o `entered_at` delas vem
  da "Execucao Parcial"). Uma faixa de espera sem `entered_at` aceito usa o `desde` mais antigo dos
  registros de `ssa_event_records` (desvio, parcial ou espera) cuja situacao (`situacao_*`, sem
  parenteses) e a da faixa, ainda abertos na primeira observacao dela (`ate` vazio ou depois) e
  que passam na mesma trava (c). Nada muda na importacao nem no Python. No banco de 2026-11-24:
  2.564 de 3.071 faixas de espera ganham a hora; com as duas fontes, o mesmo minuto em 95%.
- Corrigido 2026-11-25 23h (auditoria de dados): no registro, `ate` e o PRAZO (inicio + 1 a 3
  anos) e `ate_2` o fim real, nulo enquanto aberto; "aberto na primeira observacao" passa a ler
  `ate_2` (o texto acima dizia `ate`). Recontado: 2.565 de 3.071 faixas; mesmo minuto em 94%.
- Atualizado 2026-11-29 (dono, P123): duas situacoes no mesmo instante passam a seguir o
  `entered_at`, so quando a situacao esta na lista da regra (a) (ali ele e a entrada); a ordem fica
  `observed_at`, depois `entered_at` (vazio primeiro), depois `situacao`. No banco de 2026-11-26:
  56 pares; os 54 de 2022 nao tem `entered_at` e os 2 de 2026 ja saiam na ordem certa, entao nada
  muda hoje.
  (Substituido 2026-11-30, 0.9.105: "vazio primeiro" passa a "vazio conta como o proprio
  `observed_at`", e situacao terminal (STE, SCA) vem depois de todas as abertas do instante; ver
  o item de 2026-11-30 abaixo.)
  (Corrigido 2026-11-30, dono depois da revisao externa, antes do release: a situacao ABERTA sem
  `entered_at` continua primeiro, como ate a 0.9.104 (a que tem "Desde" antes da observacao ainda
  e a atual no instante); so a situacao terminal (STE, SCA) vai para depois de todas as abertas.
  A ordem fica `observed_at`, terminal, `entered_at` (vazio primeiro), `situacao`.)
- Atualizado 2026-11-29 (dono, P122): um registro de espera (desvio, parcial ou espera; situacao na
  lista de esperas acima) com `desde` e `ate_2` legiveis e nenhuma observacao da SSA dentro de
  [`desde`, `ate_2`] vira uma faixa propria marcada "pelo registro": comeca no `desde`, termina no
  `ate_2` e o tempo nela e exato (sem "~"). Se ela cai entre duas observacoes da mesma situacao,
  a faixa dessa situacao se divide em duas. A faixa seguinte tem como limite inferior o `ate_2`.
  Excecao: se a observacao logo antes ou logo depois do periodo ja e da mesma espera, nao ha
  faixa nova (essa faixa ja mostra a espera; o registro e uma espera passada dela, como no teste
  de 2026-11-25 "ended before the band's first snapshot"). So leitura, so C++. No banco de
  2026-11-26: 8.600 periodos (SSA, situacao, inicio, fim) em 8.121 SSAs, nenhum sobreposto a
  outro; 851 caem na excecao; ficam 7.749 faixas novas em 7.395 SSAs. 7.502 dos 8.600 terminam
  antes da primeira planilha da SSA (a primeira faixa observada dessas SSAs passa a ter um limite
  inferior e pode aceitar o `entered_at`, como as outras faixas).
  (Substituido 2026-11-30, 0.9.105: o limite inferior `ate_2` da faixa seguinte e inclusivo, um
  horario igual ao `ate_2` vale; e cada registro e uma faixa propria, ver o item abaixo.)
- Atualizado 2026-11-30 (dono, 0.9.105, auditoria agy do PR #12, itens 2, 3, 11 e 22): (1) Ordem no
  mesmo instante: `observed_at`, depois situacao terminal (STE, SCA, a mesma regra da importacao)
  sempre por ultimo, depois `entered_at` com o vazio contando como o proprio `observed_at` (fica
  depois das que entraram antes), depois `situacao`. Ex.: SPG 19/10, SEE 20/10 11:24 com
  `entered_at` 10:00 e STE 20/10 11:24 sem ele: SPG, SEE, STE, e SEE fica com 10:00. (2) Limite
  inferior da trava (c): o maior entre o inicio da faixa anterior e a ultima observacao (ou fim de
  registro P122) antes do instante da faixa; numa segunda situacao do mesmo instante isso e o
  inicio da primeira, nao a observacao em comum. Ex.: SEE 20/10 11:24 com 10:00 e AAT 20/10 11:24
  com 11:00: AAT entra as 11:00 e SEE fica 1 h. (3) Depois de uma faixa pelo registro o limite e
  inclusivo: um horario igual ao `ate_2` vale. (4) Cada registro de espera fechado vira a sua
  faixa direto do par (`desde`, `ate_2`), com identidade propria: dois registros da mesma espera
  sao duas faixas (antes viravam uma so, do primeiro `desde` ao ultimo `ate_2`), registros
  sobrepostos ficam cada um com o seu tempo exato (antes sobrava uma faixa de 0 s em cada ponta)
  e o mesmo periodo (situacao, `desde`, `ate_2`) visto em varias planilhas continua uma faixa so.
  O tempo de uma faixa pelo registro, e o da transicao que sai dela, vai do `desde` ao `ate_2`.
  (5) Horario legivel: hora 00 a 23, minuto e segundo 00 a 59, sem sinal; registro com `desde` ou
  `ate_2` ilegivel (nao so vazio) nao gera faixa. So leitura, so C++.

## API de referencia

```cpp
const auto table = ssa::domain::ColumnCatalog::schemaTableName();
const auto version = ssa::domain::ColumnCatalog::schemaVersion();
const auto columns = ssa::domain::ColumnCatalog::schemaColumns();
const auto required = ssa::domain::ColumnCatalog::requiredSchemaColumns();
```

Qualquer mudanca de schema deve atualizar `ColumnCatalog`, o validador, os
contratos desta pasta e os testes de GUI/CLI antes de alterar a versao.
