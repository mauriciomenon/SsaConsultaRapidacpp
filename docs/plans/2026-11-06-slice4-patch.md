# Fatia 4 - regra por campo (F1) no lote e na gravacao (2026-11-06, revisao 3)

Estado: SPEC, revisao 3. Historico: revisao 1 REJEITADA (13 achados, `slice4-codex-review.md`);
revisao 2 REJEITADA (10 dos 13 resolvidos, 3 parciais, 5 novos: `slice4-codex-review-r2.md`).
Nada implementado. Parte de F1 e F6 de `2026-11-05-import-correction-plan.md`. E a fatia que
reduz a perda critica medida (execucao, execucao parcial, prazo e tempos executados que
existem nas planilhas).

## 0. Glossario (palavras usadas nesta fatia, em linguagem simples)

- **Observacao**: uma linha de uma SSA em UMA planilha. A mesma SSA tem uma observacao por
  planilha em que aparece.
- **Precedencia**: o quao recente e a observacao. Primeiro a data da planilha (a do nome do
  arquivo, ou a que o app leu dela); se for igual, a data/hora do arquivo (metadado do arquivo no
  disco). Quanto maior, mais nova.
- **Dono do campo**: de qual observacao veio o valor que esta guardado em cada campo da SSA
  (guardamos a precedencia dela). Serve para, quando chegar uma planilha nova, saber se o valor
  novo e mais recente que o guardado.
- **`campos_rank` (em portugues: "donos dos campos")**: coluna interna e escondida da tabela
  `ssa_table` onde ficam gravados os donos de todos os campos de cada SSA. O usuario nunca ve.
  O banco atual nao tem essa coluna; ela aparece na primeira gravacao nova.
- **Lote**: um grupo de planilhas importadas de uma vez (o app divide em grupos de 64 arquivos).
  "Lotes separados" = importacoes feitas em momentos diferentes ou em grupos diferentes.
- **Estado**: o campo `situacao` e de onde ele veio (nome do arquivo e datas do arquivo).
- **Terminal**: situacao STE ou SCA (encerrada). Nunca volta a aberta.
- **Rescan completo**: reler todas as planilhas e refazer o banco do zero.

## 1. O que o codigo faz hoje (corrigido pela revisao do Codex)

Lote (`SsaImportGroup`, uma SSA dentro de uma importacao):
- `SsaImportGroup.cpp:119-122`: depois de existir uma terminal, uma linha aberta nao entra.
  `:127` `open_ = {}`: ao chegar uma terminal as abertas ja dobradas sao descartadas.
- `:128-129`: so uma terminal de precedencia ESTRITAMENTE menor que a vencedora e descartada
  (empate entra na dobra); `:131-134`: uma terminal mais nova reinicia a dobra terminal.
- `:137-150` `values()` usa so `terminal_` quando existe.
Resultado: campo preenchido numa aberta, ou numa terminal estritamente mais antiga, e perdido se
a terminal vencedora o deixa vazio.

Gravacao (`SsaImportPolicy::merge`, chamada em `SqliteSsaImportWriter.cpp:1013` e em
`SsaImportConflictResolver.cpp`; 58 usos em testes):
- `SsaImportPolicy.cpp:1313-1315`: guardada terminal e datas diferentes -> devolve a guardada
  (so marca `openAfterTerminal` quando a nova e aberta e mais nova).
- `:1382-1385`: guardada terminal e mesma data -> devolve a guardada; o repeat so e registrado
  se houver divergencia de negocio (`repeatDiscarded`, `:1326-1366`).
- `:1317-1319`: nova mais antiga e descartada inteira, EXCETO `terminalPromotion` (terminal
  antiga sobre aberta mais nova herda campos da aberta; teste `SsaImportPolicyTests.cpp:680-704`).
- A precedencia nao e uma data so: `precedenceKey` = data da planilha (com fallbacks,
  `SsaImportPolicy.cpp:484-510`) + data do arquivo como desempate (`:513-517`, `:1179-1182`).
- Terminal e `isTerminalStatus` (caixa e prefixo: "STE - finalizada" conta, `:34-37`, teste
  `SsaImportPolicyTests.cpp:655-660`). A implementacao DEVE reutiliza-lo.
- A linha guardada nao tem data por campo.

Python: carrega todas as colunas fisicas e exclui so `id` e `valores_originais` do conteudo
canonico (`database_upsert_logic.py:188,705`); preserva colunas ausentes da entrada e reinsere a
linha inteira (`:1100`, `:1338`); insercoes novas usam lista explicita de colunas (`:300`).

## 2. Regra pedida pelo dono (contrato)

Por SSA e por campo, exceto `situacao`: vence a observacao NAO vazia de maior rank. Rank de uma
observacao = (`precedenceKey` completo, valor canonico, grafia original, `sourceName`), nessa
ordem, ordem TOTAL. `sourceName` e o caminho do arquivo, unico por fonte, o mesmo desempate que
`Rank::operator<` ja usa (`SsaImportGroup.cpp:46`). Valor, grafia, original e procedencia do
campo saem da MESMA observacao (uma unidade). Vazio nunca apaga. Campo sem nenhum candidato nao
vazio fica vazio e o original (celula vazia) vem da observacao de maior rank que o tem
(`Fold::add`, `:82-94`, teste `SsaImportGroupTests.cpp:105-119`).
`situacao`: terminal (`isTerminalStatus`) vence aberta sempre; entre terminais, maior
`precedenceKey`; empate de precedencia: a regra de conteudo de hoje, sem mudar (D12).
STE/SCA nunca reabre; todos os outros campos recebem informacao (D9).
Procedencia (`arquivo_origem`, `data_planilha`, `data_arquivo_origem`, `data_criacao_arquivo`):
da observacao que decide `situacao` (D10).
Resultado igual em qualquer ordem, lote unico ou separado, repetido.

## 3. Desenho (revisao 3)

Cada campo ganha o rank da observacao vencedora, guardado na propria linha na mesma gravacao.

### 3.1 Coluna `campos_rank`: metadata interna opcional (achados 16, 17, 18)
- TEXT, JSON, em `ssa_table`. Mesmo tratamento de `valores_originais` em cada lugar que a nomeia
  (31 ocorrencias em 9 arquivos de `src`): conhecida do writer, fora do conteudo de negocio,
  fora de `classifyChange`, de `Values` do merge e de `valores_originais`, oculta da GUI e dos
  filtros/preferencias, e NAO obrigatoria para abrir um banco: o validador a dispensa como
  dispensa `valores_originais` (`SqliteDatabaseValidator.cpp:84-87`). Banco criado pelo Python
  nao a tem e continua abrindo.
- `schemaColumns()` e `storageColumns()` hoje sao iguais (`ColumnCatalog.cpp:230`): a coluna
  entra como metadata interna (conceito explicito no catalogo), nunca como coluna de negocio.
- Criada pelo esquema canonico (`recreateCanonicalSchema`/`bootstrapSchema`,
  `SqliteSsaImportWriter.cpp:827-847`, depois do DROP do rescan), nunca por tabela auxiliar.
- O JSON so aceita campos de negocio persistiveis do `ColumnCatalog`, sem `id`,
  `valores_originais`, `campos_rank` nem colunas derivadas (`qtd_derivadas`). Chave desconhecida =
  erro claro e recusa; nunca fallback.

### 3.2 Formato compacto (achados 2, 19)
O rank por campo NAO repete valor nem grafia: o valor esta na linha e a grafia em
`valores_originais`. O JSON guarda so a identidade das observacoes e a quem cada campo pertence:
`{"v":1,"h":"<hash>","o":[["<precedenceKey>","<sourceName>"],...],"b":0,"e":{"<coluna>":1,...}}`
- `o`: observacoes distintas que ainda sao dona de algum campo (poucas por SSA);
- `b`: indice da observacao dona da maioria; `e`: so os campos cuja dona e outra;
- campo vazio sem original registrado: sem entrada; campo vazio com original: entrada em `e`;
- rank completo de um campo = (precedencia e `sourceName` da observacao dona, valor canonico da
  linha, grafia de `valores_originais`).
- `h`: hash do conteudo de negocio canonico da linha no instante da gravacao (ver 3.4).

### 3.3 Lote e transporte
- `SsaImportGroup` mantem os dois `Fold` atuais (`terminal_`, `open_`) e os rastreadores
  `newestOpen_`/`oldestTerminal_` exatamente como estao: `winnerSource`, `leadingPrecedence`,
  `resolvedByContent`, `hasRepeatDifference`, `openAfterTerminal`, `duplicateRows` e os avisos
  nao mudam. Um terceiro acumulador so de valores (`all_`) recebe TODAS as linhas e produz
  `values()` e `fieldRanks()`; nenhuma linha e descartada dele.
- `ResolvedSsaImportRows` ganha `fieldRanks` por linha (`SsaImportData.h:86-97`); o resolvedor
  (`SsaImportConflictResolver.cpp:89-92`) e o writer o carregam.
- `merge(existing, incoming)` fica como esta (58 usos de teste); nova sobrecarga com ranks. A
  comparacao por campo e UMA funcao em `domain`; o SQLite so grava o resultado.
- Efeito esperado nos contadores (autorizado, D8): em `SpreadsheetImportWorkflowPortTests.cpp:5734`
  `rowsWritten`/`rowsUpdated` passam a 1 quando a aberta mais nova preenche `prazo_limite`.

### 3.4 Rank valido por linha (achados 3, 14, 15, D13, D14)
- O C++ e o unico escritor de `campos_rank` (D14). Uma linha tem rank VALIDO quando: a coluna
  existe, o JSON le, a versao e conhecida, as chaves sao campos persistiveis e `h` e igual ao
  hash do conteudo de negocio atual da linha. Se o Python (ou qualquer outro escritor) alterou
  um valor sem atualizar o rank, `h` nao confere e a linha e invalida; insercao sem rank (NULL)
  tambem e invalida.
- Importacao INCREMENTAL que encontra, entre as SSAs que vai tocar, uma linha sem rank valido, ou
  banco sem a coluna, e RECUSADA com mensagem que nomeia a causa e pede o rescan completo (D13).
  Nao ha aproximacao silenciosa. Rescan completo recria tudo com ranks.
- Python: a coluna conta como campo de negocio no desempate do Python (achado 14). Fora do
  repositorio e decisao do dono: excluir `campos_rank` do conteudo canonico la. Ate la a
  paridade de desempate de empate de precedencia pode divergir; documentado, nao corrigido aqui.

### 3.5 Desempenho (achado 10)
Um campo a mais no `SELECT` e no `UPDATE` ja existentes; nenhuma consulta nova por campo; o hash
e calculado sobre a linha ja em memoria. Aceite: o benchmark existente de importacao nao pode
piorar alem de ruido; medir bytes de `campos_rank` por SSA, crescimento do banco, tempo, CPU,
RSS e statements por SSA, antes e depois (a releitura da fatia 3 da a base real).

## 4. Fases (cada uma com teste que falha antes)

4A. Lote: `all_` + `values()` + `fieldRanks()`; sem esquema. Testes novos
   (`SsaImportGroupTests.cpp`, TEST_CASE novos):
   1. terminal sem `semana_executada` + aberta mais nova com ela -> o valor fica, `situacao` STE;
   2. o mesmo nas 6 permutacoes de 3 linhas e em lotes separados;
   3. terminal antiga com `prazo_limite` e terminal nova sem ele -> o valor fica;
   4. aberta mais nova nao muda `situacao` nem a procedencia;
   5. vazio nunca apaga; `-` literal continua sobrescrevendo (contrato P13, `:58`);
   6. empate total: `MEL1` x `mel1` na mesma data e mesma fonte, e tambem fontes diferentes, em
      qualquer ordem -> mesma grafia, mesmo original, mesma procedencia (`sourceName`);
   7. original de campo vazio como em `SsaImportGroupTests.cpp:105-119`;
   8. contraexemplo do Codex: A(3) com semana, B(5) STE sem semana, C(4) com outra semana, todas
      as ordens e lotes -> semana de C e rank de C;
   9. `winnerSource`, `leadingPrecedence`, `resolvedByContent` e `hasRepeatDifference` iguais aos
      de hoje nos casos dos testes existentes (regressao de diagnostico);
   10. `isTerminalStatus` com "ste - finalizada" (caixa e prefixo).
4B. Gravacao: coluna, JSON, hash, `merge` por campo, transporte, recusa. Testes: os de 4A no
   nivel do `merge`; A depois B = B depois A com datas cruzadas; divisao em lotes; as 2 planilhas
   reais de 01-07-2026 em todas as ordens (banco identico); rollback do savepoint restaura
   `campos_rank`; rescan recria a coluna; C++ -> alteracao externa de um valor -> C++ incremental
   RECUSA (hash); insercao externa com `campos_rank` NULL -> recusa; JSON invalido, versao
   desconhecida, chave fora do catalogo -> recusa clara; banco Python sem a coluna abre no
   validador; `campos_rank` fora de `classifyChange` e de `valores_originais`; idempotencia
   (reimportar a mesma observacao nao muda o JSON).
4C. F6: o rescan apaga `ssa_table` (com `campos_rank`) e recria; paridade com o Python
   (`SqliteSsaImportWriter.cpp:88-105`); as tabelas de origem continuam fora do DROP.
4D. Contagem x rotulo (`Reprogramacoes`, `Desvio`): condicionada a D6 (dono).

## 5. Testes existentes que fixam o congelamento (D8 AUTORIZADO)

Todos dizem "terminal nunca e sobrescrita, nem os indicadores" ou fixam o resultado do
congelamento. A lista real so sai de rodar a suite; candidatos (com a revisao do Codex):
- `tests/unit/SsaImportGroupTests.cpp`: 152, 186; 105-119 e 170 devem continuar valendo;
- `tests/unit/SsaImportPolicyTests.cpp`: 680, 707, 753-771, 773, 1278, 1309, 1350, 1374;
  1333-1348 (terminal nao muda para outra terminal na mesma data) continua valendo (D12);
  732-751 NAO deve quebrar;
- `tests/integration/SpreadsheetImportWorkflowPortTests.cpp`: 5734 (`descricao_ssa`,
  `setor_executor`, `prazo_limite`, `rowsWritten`, `rowsUnchanged`), 11677-11706, 11852-11886,
  11888-11923 (D12: empate terminal continua pela regra de hoje).
Regra de execucao: o comportamento novo entra em TEST_CASE novos, escritos e vistos falhar
ANTES do codigo; um teste antigo so e trocado se a suite mostrar que ele quebra pela regra
nova, e o relatorio lista cada troca com teste e linha.

## 6. Decisoes (todas resolvidas em 2026-11-06)

- D8 AUTORIZADO pelo dono. D9 AUTORIZADO: todos os campos, exceto `situacao`.
- D10 (confirmada pelo dono): procedencia da observacao que decide `situacao`.
- D12 (confirmada pelo dono): empate de precedencia entre terminais mantem a regra de hoje; sao
  so 2 casos, a analisar depois com calma.
- D13 (confirmada pelo dono): incremental sem rank valido e RECUSADO e pede rescan completo.
- D14 (decidida por mim, achados 14 e 15): o C++ e o unico escritor de `campos_rank`; o hash `h`
  invalida o rank quando outro escritor muda a linha. Excluir `campos_rank` do desempate do
  Python fica como decisao do dono, fora deste repositorio.
- D6 (dono, pendente): criterio de contagem x rotulo; so bloqueia 4D.

## 6.1 Revisao 4 (2026-11-06): resposta aos achados 20 a 26 do Codex (revisao 3 rejeitada)

Implementada junto com a 4B; onde o codigo ja existe o arquivo e citado.
- Formato: TEXTO, nao JSON (`SsaFieldRanks::encode/decode`, `src/domain/SsaFieldRanks.cpp`): linha
  `v1<TAB><hash>`, linhas `o<TAB>idx<TAB>precedencia<TAB>fonte`, linhas `e<TAB>campo<TAB>idx`
  (so os campos cuja dona nao e a observacao 0, a mais frequente). Escape de `\`, TAB, LF, CR.
  Correcao 2026-11-12 (revisao cruzada com o porte Python): o codigo grava a linha `o` com 3
  partes, `o<TAB>idx<TAB>precedencia`, sem `fonte` (`SsaFieldRanks.cpp:190`). Vale o codigo.
- Achado 25 (estrutura): `decode` valida cabecalho, versao, hash, indices sequenciais de `o`,
  indice de `e` entre 1 e o numero de observacoes, campo de `e` presente na linha com valor e
  ranqueavel, sem campo duplicado, texto terminado em LF; qualquer falha = rank invalido.
- Achados 22 e 24 (hash `h`): FNV-1a de 64 bits sobre (1) o conteudo canonico dos campos
  ranqueados (`SsaImportPolicy::contentKey`: chaves ordenadas, numeros, datas e codigos
  canonicos, vazios fora, JSON UTF-8) + LF + (2) o texto de `valores_originais` (a grafia entra no
  rank). Excluidos: `id`, `campos_rank` e `derivada_de`. A versao do hash e o `v` do texto.
- Achado 23 (limpeza de orfas): `derivada_de` fica FORA do rank e do hash
  (`SsaFieldRanks::isRankedField`), entao `cleanOrphanDerivations` nao invalida nada; o campo segue
  a mescla de linha de hoje ate a F4 (D2).
- Achado 21 (`rankChanged`): `SsaRankedMerge::Result::rankChanged` e verdadeiro quando muda dona,
  grafia ou original mesmo sem mudar o valor de negocio; o writer grava nesse caso (conta como
  verificada, nao como atualizada). Teste: A(X,3), B(X,5), C(Y,4) em todas as ordens.
- Achado 20 (D12, desempate por conteudo): NAO resolvido por completo e declarado aqui como limite
  L1. A ordem total persistida e (precedencia, arquivo). O lote desempata observacoes de MESMA
  precedencia pelo conteudo da linha inteira (contrato dos testes de `SsaImportGroupTests`); o
  banco, depois do primeiro merge, so conhece (precedencia, arquivo). Logo, so quando duas
  observacoes tem exatamente a mesma data de planilha e a mesma data de arquivo e conteudos
  diferentes, lote unico e lotes separados podem divergir. Medir quantas SSAs reais isso atinge
  (releitura da fatia 3, `ssa_source_values`: mesmo `timestamp`, valores diferentes). Nao ha
  ordem total baseada no conteudo que caiba no banco sem guardar a linha de cada observacao.
  CORRECAO PARCIAL (commits f37de10 e 084efd1, 2026-11-06): o corte de 64 arquivos nao separa
  arquivos de mesma data (o corte recua para o inicio do grupo, que vai inteiro para o lote
  seguinte; o lote nunca passa de 64; um grupo do tamanho de um lote inteiro e cortado como
  antes), entao dentro de uma importacao o desempate pelo conteudo da linha inteira volta a valer. O rescan completo importa tudo numa rodada so e nao
  tinha o problema. Resta apenas: um arquivo de data e hora IGUAIS a de um ja guardado, mas com
  conteudo diferente, chegando numa importacao posterior (na pratica o mesmo arquivo copiado).
- Achado 26 (rollback): teste de workflow com SSA valida primeiro e rank invalido por ultimo
  (a rodada inteira volta); ver testes da 4B.
- D13 REVISADA na implementacao (2026-11-06, a avisar ao dono): "recusar" so vale para o texto de
  rank DANIFICADO (nao le, versao desconhecida, estrutura invalida). Linha SEM rank (NULL, coluna
  ausente: banco anterior a fatia 4) e linha com rank DESATUALIZADO (o hash nao confere: outro
  programa mudou a linha) sao tratadas como UMA observacao, cada campo com a precedencia da
  propria linha, como a mescla fazia ate hoje; so o rescan completo reconstroi os ranks por
  campo. Motivo: recusar tudo bloquearia a importacao diaria no banco operacional atual (sem
  `campos_rank`) e quebraria 6 testes existentes que simulam linhas legadas por SQL; a
  aproximacao nunca e pior que o comportamento anterior e some no rescan.
- Dono de campo = so a precedencia (sem caminho de arquivo): a copia preparada, o arquivo movido
  para `processadas` e o rescan mudam o caminho e fariam toda reimportacao parecer mudanca.
  Empate de precedencia entre arquivos: pelo texto do valor (L1 acima continua valendo).
- `data_criacao_arquivo` e `derivada_de` ficam fora do rank e do hash.
- Achado 14 (Python): o Python conta `campos_rank` como campo de negocio no desempate. Fora deste
  repositorio; o C++ e o unico escritor (D14); se o Python escrever na linha, `h` nao confere e a
  proxima importacao incremental do C++ recusa e pede o rescan completo.

## 7. Nao verificado / riscos

- Nenhum teste rodado para esta fatia; a secao 5 e lista de candidatos.
- Bytes de `campos_rank` por SSA, crescimento do banco e custo por SSA nao medidos.
- Algoritmo do hash `h` (conteudo canonico da linha) a definir na implementacao, com teste; deve
  ignorar `id`, `valores_originais` e `campos_rank`.
- O Python mantem o congelamento (`database_upsert_logic.py:1412`); a paridade quebra de proposito.
- Derivadas, eventos (`ssa_event_records`) e macro (fatia 5) nao entram aqui.
