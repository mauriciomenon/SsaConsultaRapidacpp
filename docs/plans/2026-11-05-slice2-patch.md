# Fatia 2 - patch previsto (2026-11-05, revisao 3, ANTES de editar)

Revisao 3: Codex deu REVISE na revisao 2 (3 pontos: contagem x rotulo adiada, contrato
`column_key` no escopo de 2A, citacao de D2), todos aplicados. A r3 do Codex tratou os 3 e
apontou 1 contradicao: o plano mestre ainda atribuia F2 inteira a fatia 2. Corrigido em
`2026-11-05-import-correction-plan.md` (fatia 2 reduzida; contagem x rotulo na fatia 4, com
aceite). Aguarda conferencia final antes de editar codigo.

Parte de `2026-11-05-import-correction-plan.md` (F2, F3, F4, F9). Depende da fatia 1
(`2026-11-05-slice1-patch.md`, no working tree, sem commit). Nenhum codigo foi editado para esta
fatia. Revisao 1: Codex deu REVISE (12 pontos, `.clawness/work/import-audit-2026-11-05/slice2-codex-review.md`);
os pontos 2, 3, 9 e 10 foram conferidos no codigo e confirmados, os demais seguem a mesma leitura.
Esta revisao vai ao Codex de novo antes de qualquer edicao.

## Prioridade (RESULTS.md e control-list, "GRAVIDADE")

A perda critica medida (66 mil semanas executadas, execucao parcial, prazo e tempos; 11.656
desvios; 734 atividade especial; 926 SES; 5.809 SSAs por ordem) vem de C1-C4, ou seja, de F1
(fatia 4) sobre a releitura (fatia 3). NENHUM item da fatia 2 reduz essa perda. A fatia 2 so
impede que a camada de origem grave significado errado (C5/C6). Unico item que a releitura
precisa antes: 2A.

## O que esta coberto pela fatia 1 e o que NAO esta (corrigido apos o Codex)

`ssa_source_values` guarda so as linhas COM numero valido das planilhas de SSA aceitas
(`SsaSpreadsheetMapper.cpp:801-808`). Ficam fora: a 2a linha de uma SSA com celulas mescladas
(sem numero; vai so para `ssa_event_records`), linhas rejeitadas, planilhas de derivadas
(`SpreadsheetImportWorkflowPort.cpp:1836`, lidas por `DerivadasSourceReader` e sincronizadas
depois do commit, em outra conexao, `:736-793`).
- H6: valor desconhecido de linha valida esta guardado (`column_key=''`); o AVISO pedido pelo
  plano nao existe. Cobertura PARCIAL.
- Q2: as duas posicoes (`Emitida Em` e data de cadastro) ficam guardadas; a que perde em
  `columnMapFromHeader` (`:264-285`) fica com `column_key=''`. Nao ha "colunas separadas" e nao ha
  teste dedicado no fluxo comum. Cobertura PARCIAL.
- H7/H8: so os escalares da linha pai estao em `ssa_source_values`. Existencia, filhos, ordem e
  payload do evento NAO. Cobertura NAO existe para a parte de evento.

## Itens implementaveis desta fatia (aditivos; nenhum teste existente alterado)

### 2A. F2: chave de significado na camada de origem (+ teste de Q2)
`ssa_source_values.column_key` hoje e '' para cabecalho repetido (Desde/Ate) e repete
`justificativa` para "Justificativa sem APR". Passa a ser:
- "Justificativa sem APR" -> `justificativa_sem_apr`; "Justificativa" segue `justificativa`.
- "Desde"/"Ate" repetidos, pelo contexto (cabecalho unico mais proximo antes, normalizado):
  `tempo disponivel`/`tempo disp.` -> `tempo_disponivel_desde|ate`; `tempo excedido` ->
  `tempo_excedido_desde|ate`; `tempo total` -> `tempo_total_desde|ate`. Outro contexto -> ''.
  Nomes: so os do plano F2; nenhum termo novo.
- Contagem x rotulo (`N de Reprogramacoes`/`Numero de Desvios` x `Reprogramacoes`/`Desvio`):
  parte de F2 ADIADA (PARCIAL). Nesta camada nada e fundido: `source_header` e o valor ja estao
  na PK, entao contagem e rotulo continuam linhas distintas. Mas o cabecalho sozinho nao decide o
  significado (um export antigo guarda a contagem sob "Desvio",
  `SpreadsheetImportWorkflowPortTests.cpp:10268`; aliases em `SsaSpreadsheetHeaderCatalog.cpp:142-145,155-157`).
  Classificar por formato do valor (numero x "Desvio #1") seria regra de negocio nova: nao
  inventar. Fica para a fatia 4 (projecao), com decisao do dono sobre o criterio. Nenhum teste
  desta fatia fixa "sem chave nova".
- Contrato: `column_key` passa a ser a chave semantica da origem, que pode ou nao ser coluna do
  app. Lista fechada de chaves novas: `justificativa_sem_apr`, `tempo_disponivel_desde`,
  `tempo_disponivel_ate`, `tempo_excedido_desde`, `tempo_excedido_ate`, `tempo_total_desde`,
  `tempo_total_ate`; nenhuma entra no `ColumnCatalog`. `docs/contracts/sqlite-schema.md:68`
  ("coluna do app") e atualizado no mesmo diff.
- Onde: `SsaSpreadsheetHeaderCatalog` ganha `sourceColumnKey(header, context, appKey)`;
  `captureSourceRow` (`SsaSpreadsheetMapper.cpp:429-454`) a usa. `ssa_table`, aliases e
  testes de projecao ficam como estao (Codex confirma: nenhum teste existente muda).
- Migracao: `column_key` esta na PK (`SqliteSsaSourceValueWriter.cpp:27-50`). Reler uma linha
  depois da mudanca INSERE outra identidade e nao remove a antiga. Como a fatia 1 nunca foi
  commitada nem rodou em banco operacional, a fatia 1 e a 2A vao no MESMO commit e a releitura
  (fatia 3) usa banco descartavel VAZIO. Isso e pre-condicao documentada, sem codigo de migracao
  (sem codigo defensivo). Se a fatia 1 for commitada antes, 2A passa a exigir limpeza
  transacional das chaves antigas: decisao do dono.
- Q2: teste novo no fluxo comum com `Emitida Em` e `Data Cadastro` nas duas ordens de coluna,
  conferindo vencedor (com chave) e perdedor (`column_key=''`, valor e cabecalho guardados).
  A separacao em colunas proprias NAO e feita aqui (nome nao definido nos documentos).

## Itens que precisam de medicao ou desenho antes (nao implementar nesta rodada)

### 2B. F9/Q7: cabecalho alem das 15 primeiras linhas (CONDICIONADO)
- O limite 100 da revisao 1 foi inventado: retirado. Primeiro medir, na releitura da fatia 3,
  a profundidade real do cabecalho nas 1.854 planilhas (Q7: "ocorrencia real nao provada").
- O caminho por blocos (`rowsPerChunk`) decide o cabecalho no primeiro bloco e ignora o resto da
  aba se nao achar (`SpreadsheetImportWorkflowPort.cpp:244-277`): subir o limite so em
  `headerRowIndex` nao funciona com bloco menor que 16 linhas. Qualquer correcao inclui esse
  arquivo e testa `rowsPerChunk` = 1, 15, 16, 1000.
- O empate (capa de mesmo score antes do cabecalho) continua com a capa: `mapped.size() >
  bestScore` (`:179`). Regra de desempate exige evidencia; sem ela Q7 fica PARCIAL.
- Se houver medicao que justifique: constante nomeada com `shortcut:` e testes de borda no limite.

### 2C. F9/H12/H14/Q8: linha rejeitada guardada com motivo (REDESENHAR)
A versao 1 era inviavel. Problemas confirmados:
- Dados de origem so gravam com `validRows > 0` (`SpreadsheetImportWorkflowPort.cpp:2040-2127`):
  a rejeicao de um arquivo totalmente invalido some se importado sozinho. Politica a decidir.
- Derivadas nao passam por mapper nem pela gravacao da fatia 1; rejeicoes teriam de ir por
  `DerivadasSourceResult -> DerivadasSyncInput` e gravar na transacao do grafo (rollback com a
  sincronizacao de derivadas, nao com o lote SSA); e `synchronizeDerivadas` retorna cedo com grafo
  inalterado (`SqliteDerivadasSync.cpp:421-424`), ignorando rejeicoes novas.
- PK precisa de `file_timestamp` (ou primeira/ultima ocorrencia como na fatia 1); `reason` precisa
  de codigos ASCII fechados; `cells_json` precisa guardar indice, estado (preenchida, vazia,
  ausente, invalida) e valor bruto para provar H14.
- Cobertura de Q8 e maior: contagem inteira invalida (aborta o arquivo,
  `SsaSpreadsheetMapper.cpp:663-667`), cabecalho nao reconhecido/ambiguo/sem obrigatorias
  (`:559-588`), derivadas sem esquema, proveniencia de CSV/TXT/TSV/XLS (qual hash).
- Testes existentes fixam contadores, avisos, motivos e a separacao transacional de derivadas.
Decisao do dono D7: o registro de rejeicoes pode ser gravado FORA da transacao de dados (muda o
contrato de rollback), ou fica limitado a arquivos com linha valida? Sem D7, 2C nao e escrita.

## Fora desta fatia (decisao do dono, sem edicao)

- D1. Eventos. Defeito MEDIDO: C7 (RESULTS.md item 6): 202207778 tem cada reprogramacao 3 vezes
  ("#1", "final", "Final reschedule") e o mesmo registro e regravado a cada planilha (payload com
  tempos que correm). A causa exata (quais `record_type`/`payload_json` diferem) NAO foi
  diagnosticada: falta a copia do banco real da auditoria (caminho com o dono). H7 (espera sem
  `#2`) nao ocorre nos dados (26 esperas existem) e NENHUM teste existente o fixa
  (`SsaEventRecordsTests.cpp:126` usa `justificativa`, nao `Espera`); mudar e questao de paridade
  com o Python (`SsaEventRecords.cpp:17,22,159`), nao de teste. H8 e fixado por
  `SsaEventRecordsTests.cpp:92-102`. A chave unica da tabela do Python (`numero_ssa, record_type,
  record_order, payload_json`) e fixada por `SpreadsheetImportWorkflowPortTests.cpp:12929`.
  Opcao A: manter extrator e tabela; reconstruir eventos a partir da releitura numa etapa propria
  de projecao de eventos (a fatia 4 do plano NAO inclui isso; precisaria entrar no plano), porque
  `ssa_source_values` nao tem as linhas filhas. Opcao B: o dono autoriza teste novo + ajuste.
- D2. Derivadas (F4): "nunca NULL em derivada_de" e "planilha nao desativa aresta de outra"
  contradizem `cleanOrphanDerivations` (`SqliteDerivadasPort.cpp:293-331`, grava
  `derivada_de = NULL`) e `writeSources` (`SqliteDerivadasSync.cpp:178-202`, desativa arestas),
  paridade com o Python e testados (`SqliteRepositoryTests.cpp:1530-1546`,
  `DerivadasImportTests.cpp:376-393`). As arestas VALIDAS ficam em `ssa_derivada_source` e tabelas
  derivadas, NAO em `ssa_source_values`; nao ha proveniencia por arquivo para elas. Opcao A:
  manter. Opcao B: o dono muda o contrato (e o Python); proveniencia de arestas validas vira
  requisito novo.
- D3. H6 "aviso" para cabecalho desconhecido: avisos sao fixados por teste; nao adicionar sem
  decisao.
- D4. Prazo PT/EN unificado na leitura: pedir exemplo real do valor em ingles antes de qualquer
  tabela de equivalencia (sem termo inventado).
- D5. Q5 (id numerico do registro): so documentar no contrato; sem codigo.
- D6. Q6 (grafia escolhida pela regra): fatia 4 (F1).

## Testes novos desta rodada (TEST_CASE novos; falham antes, passam depois)

1. 2A: "Justificativa sem APR" e "Justificativa" na mesma SSA -> duas linhas, chaves distintas.
2. 2A: os tres "Desde/Ate" de Desvio -> `tempo_disponivel_*`, `tempo_excedido_*`, `tempo_total_*`;
   Pendentes (Excedido, Total) -> as mesmas chaves; contexto desconhecido -> ''.
3. 2A: as sete chaves novas nao dependem de entrada no `ColumnCatalog` (gravam e releem sem
   ela). Contagem x rotulo: sem teste nesta fatia (adiado para a fatia 4).
4. 2A: mesmos valores em qualquer ordem de planilhas (harness da fatia 1).
5. Q2: `Emitida Em` + `Data Cadastro` nas duas ordens: vencedor com chave, perdedor sem chave,
   ambos guardados.
6. Regressao: suite inteira (913 + novos) sem alterar teste existente.

## Validacao prevista
Build `scripts/lazy_scripts/build-windows.ps1`; ctest em `build\windows\amd64\msvc\msvc2022_64\dev`;
prova de falha antes de cada teste; clang-format/tidy/cppcheck, semgrep, gitleaks, detect-secrets,
trufflehog nos arquivos alterados. Sem commit/push.
