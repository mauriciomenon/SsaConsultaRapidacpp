# Fatia 1 - patch previsto (2026-11-05, revisao 2)

Parte de `docs/plans/2026-11-05-import-correction-plan.md`. Objetivo: a partir desta fatia,
todo valor das linhas validas de uma planilha aceita fica guardado como chegou, com origem, e
nenhuma importacao ou rescan apaga esse registro (exclusoes declaradas em "Captura"). `ssa_table` so muda no ponto H13 (declarado abaixo);
a regra por campo (F1) e a releitura vem nas fatias seguintes.

Revisao 1 deste documento: Codex, devin e agy deram REVISE (`.clawness/work/import-audit-2026-11-05/r1-*.md`).
Todos os pontos foram conferidos no codigo e incorporados aqui.

## Correcoes ao plano apos ler o codigo

- C9/F7 (schema.sql) era falso: o importador roda o schema.sql do Python e depois
  `ALTER TABLE ssa_table ADD COLUMN data_arquivo_origem` (`SqliteSsaImportWriter.cpp:73-86`).
- Rescan apagar tabelas e paridade com o Python (`SqliteSsaImportWriter.cpp:88-105`). As tabelas
  novas nao estao na lista de DROP e sobrevivem ao rescan. O rescan nao muda nesta fatia.
- H13 confirmado em dois lugares: `SsaImportPolicy.cpp:1397-1402` (merge) e
  `SqliteSsaImportWriter.cpp:1046-1052` (filtro pelo catalogo C++ `configuredColumns`, `:810-818`).
- Caminho do SAM: o adaptador cria tabela nova de 9 colunas a partir das 11 da API
  (`SamSpreadsheetAdapter.cpp:22-25,148-188`): junta `issue_datetime`/`emission_datetime`,
  descarta `process_status`, `detail_present` e o texto da situacao, grava "SAM API" fixo e
  perde aba e linha. A captura le a planilha original. A API nao tem colunas de eventos.

## Tamanho e granularidade (medido nas 1.854 planilhas)

72.025.630 celulas; 3.926.472 valores distintos. Cada valor distinto e guardado uma vez, com a
primeira e a ultima ocorrencia. Dono, 2026-11-05: dado repetido e um so, e a quantidade de
planilhas nao tem relacao com os dados; ocorrencias intermediarias nao sao guardadas.

## Esquema novo (CREATE TABLE IF NOT EXISTS, fora da lista de DROP do rescan)

```sql
CREATE TABLE IF NOT EXISTS ssa_source_files (
    file_sha256 TEXT NOT NULL,          -- identidade = conteudo; nome muda ("__1", outra pasta), conteudo nao
    sheet TEXT NOT NULL,
    file_timestamp TEXT NOT NULL,       -- regra 8 (nome; sem ele modificacao/criacao); '' se nada.
                                        -- Na chave: o mesmo conteudo com dois nomes de datas
                                        -- diferentes vira duas linhas, sem disputa de ordem.
    file_name TEXT NOT NULL,            -- menor nome visto para esse conteudo e data (deterministico)
    headers_json TEXT NOT NULL,         -- cabecalhos da aba na ordem (iguais: mesmo conteudo)
    PRIMARY KEY (file_sha256, sheet, file_timestamp)
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS ssa_source_values (
    numero_ssa TEXT NOT NULL,           -- ja normalizado (SsaImportPolicy::normalizeNumber)
    column_key TEXT NOT NULL,           -- coluna do app; '' se cabecalho desconhecido ou sem rotulo
    source_header TEXT NOT NULL,        -- cabecalho exatamente como na planilha; '' sem rotulo
    header_context TEXT NOT NULL,       -- so p/ cabecalho repetido: o cabecalho unico mais proximo antes dele
                                        -- (ex. "Tempo Excedido" para o 2o "Desde"); senao ''
    header_occurrence INTEGER NOT NULL, -- n-esima vez desse texto na linha; sem rotulo = posicao da coluna
    value TEXT NOT NULL,                -- valor como chegou (RawCell.value, grafia original); '' = celula vazia
    first_timestamp TEXT NOT NULL, first_file TEXT NOT NULL, first_sheet TEXT NOT NULL, first_row INTEGER NOT NULL,
    last_timestamp TEXT NOT NULL,  last_file TEXT NOT NULL,  last_sheet TEXT NOT NULL,  last_row INTEGER NOT NULL,
    PRIMARY KEY (numero_ssa, column_key, source_header, header_context, header_occurrence, value)
) WITHOUT ROWID;
```

`first_file`/`last_file` guardam `file_sha256`. Ordem total da ocorrencia:
`(timestamp, file_sha256, sheet, row)`. UPSERT troca a tupla INTEIRA de primeira/ultima quando a
nova e menor/maior (nunca coluna por coluna) e usa `WHERE` para nao reescrever quando nada muda.
`ssa_source_files`: `file_name = MIN` dentro de (conteudo, aba, data); cabecalhos iguais por
construcao (mesmo conteudo).

Familia do relatorio fora da chave (decisao com justificativa): o significado de um cabecalho
repetido vem de `header_context` (o cabecalho unico mais proximo antes dele, ex. "Tempo
Excedido" antes do 2o "Desde"), que e o mesmo em todas as familias; cabecalhos de significado
diferente ja tem texto diferente ("Justificativa" x "Justificativa sem APR", "N de
Reprogramacoes" x "Reprogramacoes"). Colocar a familia na chave duplicaria cada valor por
familia (ex. "STE" em Consulta, Executadas, Desvio) sem dado novo. Teste 14 fixa isso.
Min/max com ordem total: mesmo resultado em qualquer ordem, lote, repeticao ou rescan.

## Captura (o que entra)

- Linhas que passam na validacao (`SsaSpreadsheetMapper.cpp:600-609`), todas as posicoes do
  cabecalho resolvido (`header`, `:439`, que vale tambem para pedacos via `headerRow`), juntando
  `columnMap` pela posicao (inclui cabecalho desconhecido, `:240-244`, e datas concorrentes,
  `:262-282`). Celula alem da largura do cabecalho: `source_header=''`, ocorrencia = posicao.
- Valor bruto copiado de `rawRows` ANTES do `std::move` (`:489`); sem `rawRows`, `table.rows`.
- Linha da planilha: `firstRowNumber + rowIndex` (`:566-568`); aba: `sheetName`.
- SAM: dentro de `readAndAdaptSamWorkbook`, da planilha original (`sheets.front()`), so quando a
  adaptacao e aceita; aba e linha da original.
- Por arquivo: um `SsaSourceValueSet` local (como `result.events`, `SpreadsheetImportWorkflowPort.cpp:232,304-306`),
  gravado logo que o arquivo e aceito (ponto de `:2032-2039`), dentro da transacao da importacao.
  Planilha rejeitada nao grava. Memoria limitada a uma planilha por vez (sem conjunto global de
  3,9 milhoes de valores); o UPSERT min/max torna a ordem de gravacao irrelevante, e a falha da
  transacao desfaz tudo (teste 7).
- Fora (declarado): linha sem numero valido (F9/Q8), segunda linha de SSA com celulas mescladas
  (ja vai para `ssa_event_records`), linhas acima do cabecalho, planilhas de derivadas (F4).

## Arquivos

| Arquivo | Mudanca |
|---|---|
| `src/domain/SsaSourceValues.h/.cpp` (novo) | `SsaSourceValue`, `SsaSourceOccurrence`, `SsaSourceValueSet` (add/merge com a mesma regra min/max da tupla inteira). Sem Qt. |
| `src/infra/import/SsaSpreadsheetMapper.h/.cpp` | `map(...)` ganha `domain::SsaSourceValueSet* sourceValues = nullptr` apos `events`; captura acima. |
| `src/infra/import/SpreadsheetImportWorkflowPort.cpp` | SHA-256 do arquivo lido; conjunto por arquivo; SAM captura antes de adaptar; `writeSourceValues(conjunto do arquivo)` no aceite do arquivo (ponto de `:2032-2039`), nao no fim junto de `writeEventRecords`. |
| `src/infra/sqlite/SqliteSsaSourceValueWriter.h/.cpp` (novo) | DDL + UPSERT preparado uma vez, na transacao da importacao (como `SqliteSsaEventRecordWriter.cpp:137-163`). |
| `src/infra/sqlite/SqliteSsaImportWriter.h/.cpp` | `writeSourceValues(...)`; H13 parte do gravador. |
| `src/domain/SsaImportPolicy.cpp` | H13 parte do merge: chaves de `valores_originais` da linha GRAVADA ficam, mesmo fora do catalogo; chave desconhecida que so chega na planilha nova continua recusada. |
| `CMakeLists.txt` | fontes e testes (backup com timestamp). |
| `docs/contracts/sqlite-schema.md` | contrato das duas tabelas e da grafia guardada. |

H13 RETIRADO na implementacao: o teste existente "SSA merge keeps originals per matching source
and removes stale keys" (`tests/unit/SsaImportPolicyTests.cpp:136-160`, de `ee3551e`) exige que
a chave fora do catalogo (`"dropped"`) seja removida. Teste existente e contrato: decisao do dono.
Com a fatia 1, o valor como chegou fica em `ssa_source_values` de qualquer forma. `ssa_table`
nao muda nesta fatia.

## Testes novos (TEST_CASE/slot novos; nenhum teste existente alterado)

1. Catch2 `SsaSourceValueSet`: todas as permutacoes e repeticoes -> mesmo conteudo; tupla inteira
   trocada; empate de timestamp; timestamp vazio; juntar conjuntos = adicionar tudo.
2. Integracao: planilhas A e B, A->B, B->A e juntas -> tabelas identicas; A duas vezes -> identico.
3. Mesmo conteudo com nome diferente ("x.xlsx" e "x__1.xlsx", pastas diferentes) -> uma identidade.
4. Cabecalho desconhecido com valor; celula vazia `''`; celula alem do cabecalho; os tres "Desde"
   de desvio com contexto "Tempo Disponivel", "Tempo Excedido", "Tempo Total".
5. Planilha em pedacos (rowsPerChunk pequeno) = planilha inteira, com linhas fisicas corretas.
6. Planilha aceita + planilha rejeitada no mesmo lote -> nada da rejeitada nas tabelas novas.
7. Falha/cancelamento depois do aceite de um arquivo e antes do commit da importacao ->
   tabelas novas sem nada desse lote (rollback da transacao).
8. SAM: cabecalhos e valores originais (11 colunas), aba e linha.
9. SSA ja STE + Executadas com semana -> `ssa_table` sem a semana (corrigido na fatia 4) e
   `ssa_source_values` com a semana.
10. Rescan completo nao apaga as tabelas novas.
11. H13: chave fora do catalogo gravada antes sobrevive a um update; chave desconhecida nova
    continua recusada.
12. Importacao comum: `ssa_table` igual ao comportamento anterior, exceto H13.
13. Mesmo conteudo com nomes de datas diferentes -> duas linhas em `ssa_source_files`, mesmo
    resultado em qualquer ordem; conteudos diferentes com o mesmo nome (importacao e depois
    rescan de `__1`) -> duas identidades, nenhuma mistura.
14. "Desde" depois de "Tempo Excedido" em planilha de Pendentes e de Desvio com o mesmo valor ->
    uma linha (mesmo significado); "Desde" depois de "Tempo Total" -> outra linha.

## Validacao prevista

Build dev; prova de cada teste novo falhando antes e passando depois; `ctest` completo;
clang-format/clang-tidy/cppcheck nos arquivos alterados; semgrep, gitleaks, detect-secrets,
trufflehog; reimportar as 2 planilhas reais do experimento em todas as ordens e comparar as
tabelas novas; releitura completa numa copia medindo tempo, memoria maxima, tamanho do banco e
linhas gravadas. Revisao do codigo: Codex e devin, opencode, qwen, agy, mimo, grok.
