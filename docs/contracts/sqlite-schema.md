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
- `qtd_derivadas` e derivada e nao faz parte da escrita do snapshot importado.
- Uma recriacao deve ocorrer em caminho novo ou depois de renomear o banco
  anterior. O banco anterior permanece disponivel para validacao e rollback.

## Valores de origem

Desde 2026-11-05 (fatia 1 de `docs/plans/2026-11-05-import-correction-plan.md`) cada valor das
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
- Nunca apagadas pelo app; o rescan completo do Python/C++ recria `ssa_table` mas nao estas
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

Desde 2026-11-10 (P103 passo 1, `docs/plans/2026-11-09-p103-banco-de-importacao.md`) a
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

## API de referencia

```cpp
const auto table = ssa::domain::ColumnCatalog::schemaTableName();
const auto version = ssa::domain::ColumnCatalog::schemaVersion();
const auto columns = ssa::domain::ColumnCatalog::schemaColumns();
const auto required = ssa::domain::ColumnCatalog::requiredSchemaColumns();
```

Qualquer mudanca de schema deve atualizar `ColumnCatalog`, o validador, os
contratos desta pasta e os testes de GUI/CLI antes de alterar a versao.
