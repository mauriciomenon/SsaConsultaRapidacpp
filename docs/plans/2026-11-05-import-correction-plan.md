# Plano de correcao da importacao (2026-11-05)

Estado: proposta, sem codigo. Evidencia: `.clawness/work/import-audit-2026-11-05/RESULTS.md`
(medicoes com dado real), `codex-audit.md` (auditoria do codigo) e `codex-plan-review.md`
(revisao da 1a versao deste plano: REVISE, 4 criticos, incorporados abaixo).

## Regras do dono (contrato)

1. Mesmas planilhas => mesmo banco, em qualquer ordem e qualquer divisao em lotes.
2. Nenhum dado se perde. Celula vazia nunca apaga valor.
3. Valor original do SAM nunca e reescrito; tratamento vai em coluna/tabela extra ou na leitura.
4. SSA encerrada (STE/SCA) nunca volta a aberta, mas recebe informacao nova.
5. Execucoes parciais com tempos e textos diferentes ficam todas; colunas adicionais guardam a
   ultima execucao parcial.
6. Dado igual repetido em varias planilhas e um dado so.
7. Linha invalida derruba so a linha (`docs/release-notes-v0.9.98.md:14`).
8. Data que ordena as planilhas: data/hora do nome do arquivo; sem ela, modificacao e criacao
   (`SsaSpreadsheetMapper.cpp:404-415`).
9. Semana programada e estimativa de plano, nunca semana de execucao.

## Causas (com medicao)

| # | Causa | Onde | Medido |
|---|---|---|---|
| C1 | Precedencia por linha inteira: STE/SCA no banco nao aceita nenhum campo | `SsaImportPolicy.cpp:1313,1382` | 66 mil semanas executadas, 66 mil parciais, 59-66 mil tempos, 734 atividade especial |
| C2 | Planilha mais antiga descartada inteira, mesmo sem a coluna na mais nova | `SsaImportPolicy.cpp:1317` | 926 SES |
| C3 | O lote descarta linhas antes de gravar (aberta some quando ha encerrada; encerrada mais antiga some) | `SsaImportGroup.cpp:119-137` | parte dos 5.809 |
| C4 | Ordem e lotes mudam o resultado | C1+C2+C3; lotes >64 `SpreadsheetImportWorkflowPort.cpp:1049-1097` | 5.809 SSAs (2 planilhas reais, CLI) |
| C5 | Duas fontes na mesma coluna | `SsaSpreadsheetHeaderCatalog.cpp` | justificativa 3.160; numero_desvios 2.895; num_reprogramacoes 3.868 |
| C6 | Desde/Ate gravados pela posicao, significado muda por familia | `SsaSpreadsheetMapper.cpp:195-260` | Desde 808 / Desde#2 729 |
| C7 | Mesmo registro regravado por variante de rotulo ("#1", "final", "Final reschedule") | `SsaEventRecords.cpp:323-355` | 202207778: 3 copias por reprogramacao |
| C8 | derivada_de = NULL; arestas desativadas pela importacao seguinte; aresta duplicada depende da ordem | `SqliteDerivadasPort.cpp:329`, `SqliteDerivadasSync.cpp:178-214`, `DerivadasSourceReader.cpp:115-138` | nao medido |
| C9 | Normalizacao reescreve valores originais; chaves de valores_originais apagadas | `SqliteSsaImportWriter.cpp:609-748,1044-1052` | nao medido |
| C10 | Rescan completo apaga tabelas | `SqliteSsaImportWriter.cpp:88-103` | codigo |
| C11 | RETIRADO (falso): schema.sql e do Python; o importador acrescenta a coluna | `SqliteSsaImportWriter.cpp:73-86` | meu experimento usou so o schema.sql |
| C12 | Macro e graficos usam semana programada/cadastro quando falta a executada | `8e45a2f`, `SqlQueryBuilder.cpp:340-360` | semana 48 com semana atual 45 |

Verificado como correto com dado real: vazio nunca apaga; todos os registros de parcial/desvio/
espera/reprogramacao existem no banco (inclusive linhas seguintes das SSAs com celulas mescladas);
os 2.492 desvios com Desde/Ate vazios estao vazios na planilha; as 26 esperas existem (H7 nao
ocorre); "Prazo Limite" traz status ("Dentro do Prazo"), nao data.

## Decisao central

O banco atual nao guarda de qual planilha veio cada campo, so a linha. Nao e possivel corrigir
copiando o que esta la sem inventar datas e significados (revisao Codex, itens 2 e 3). Por isso:

- Toda observacao lida de uma planilha e guardada como chegou, numa tabela so de acrescimo:
  SSA, coluna com significado proprio, cabecalho e valor originais, familia, arquivo, data do
  arquivo (regra 8), linha da planilha, e o estado da celula: preenchida, vazia (coluna existe
  na planilha) ou ausente (coluna nao existe na planilha). Dono, 2026-11-05: dado repetido e um
  so e a quantidade de planilhas nao tem relacao com os dados; cada valor distinto e guardado
  uma vez com a primeira e a ultima ocorrencia (arquivo, aba, linha). Detalhe: fatia 1
  (`2026-11-05-slice1-patch.md`).
- `ssa_table` passa a ser calculada a partir dessas observacoes por uma unica regra por campo
  (abaixo), a mesma usada no lote e na gravacao. Como a regra so escolhe o maximo (data, depois
  conteudo), o resultado nao depende de ordem nem de divisao em lotes.
- O banco correto e reconstruido lendo de novo as 1.854 planilhas de processadas, num banco
  descartavel; o banco operacional so muda com decisao do dono.

## Correcao

F1. Regra por campo (C1-C4), aplicada no lote (`SsaImportGroup`) e na gravacao.
- Cada coluna: valor nao vazio da observacao com maior data (regra 8); empate de data, maior
  conteudo pela comparacao exata (regra fixa e documentada). Vazio nunca vence.
- Situacao: aberta nunca substitui encerrada; entre encerradas vence a maior data (dado real:
  202607918 e 202607980, STE 11/06 e SCA 01/07 -> SCA). Demais campos continuam recebendo valor.
- Valores perdedores continuam nas observacoes (nada some).

F2. Uma coluna por significado (C5, C6).
- `justificativa_sem_apr` separada de `justificativa` (desvio).
- Contagens (`N de Reprogramacoes`, `Numero de Desvios`) separadas dos rotulos. ADIADO para a
  fatia 4: o cabecalho sozinho nao decide (um export antigo guarda a contagem sob "Desvio",
  `SpreadsheetImportWorkflowPortTests.cpp:10268`); o criterio e decisao do dono.
- Desde/Ate nomeados pelo cabecalho de tempo que vem antes deles na planilha:
  `tempo_disponivel_desde/ate`, `tempo_excedido_desde/ate`, `tempo_total_desde/ate`.
- Valores antigos de `desde*`/`ate*` ficam onde estao, sem reclassificar; o significado correto
  vem da releitura das planilhas.

F3. Execucoes parciais e demais registros (C7, regras 5 e 6).
- Cada registro com conteudo diferente (tempos ou texto) e guardado; so registro identico e um.
- Variantes de rotulo ("Reprogramacao #1", "Reprogramacao final", "Final reschedule") ficam
  com o texto original e sao reconhecidas como o mesmo numero de ordem quando o resto e igual.
- Colunas adicionais com a ultima execucao parcial da SSA (maior data).
- Teste: "Espera #1" sem "#2" gera um registro (H7; nao ocorre nos dados atuais, mas o
  codigo permite perder).

F4. Derivadas (C8): nunca gravar NULL em derivada_de (orfa vira marcacao em tabela propria);
uma planilha nao desativa arestas de outra; aresta duplicada resolvida pela mesma regra de F1.

F5. Normalizacao (C9): valor tratado em coluna propria ou na leitura; original intacto; chaves
de valores_originais preservadas. Feito na fatia 1, antes de qualquer outra mudanca de gravacao.

F6. Rescan (C10): apagar `ssa_table` e paridade com o Python (`SqliteSsaImportWriter.cpp:88-105`).
As tabelas de valores de origem nao estao na lista de DROP e sobrevivem ao rescan desde a fatia 1.
Reconstruir `ssa_table` a partir delas so depois da releitura completa e de F1 (fatia 4).

F7. RETIRADO: C11 era falso. O importador roda o schema.sql do Python e depois acrescenta
`data_arquivo_origem` (`SqliteSsaImportWriter.cpp:73-86`); meu experimento rodou so o schema.sql.

F8. Macro e graficos (C12): sem fallback para semana programada ou cadastro. Depois da
reconstrucao, SSAs sem semana executada aparecem como tal, com contagem visivel.

F9. Restantes da auditoria Codex:
- H6: cabecalho desconhecido com valor vai para as observacoes e gera aviso.
- H8: campos da primeira linha da SSA entram no registro de evento; teste dedicado.
- H12/H14/Q8: linha invalida (inclusive de derivadas) fica guardada com o motivo.
- Q2: "Emitida Em" e data de emissao em colunas separadas.
- Q5: identificador numerico do registro nao e contrato; comparacoes usam SSA+tipo+ordem.
- Q6: grafia do valor escolhida pela regra de F1, nao pela primeira importacao.
- Q7: busca do cabecalho alem das 15 primeiras linhas, com teste.
- Prazo em portugues e ingles: unificado na leitura, original intacto.

## Fatias (cada uma com teste que falha hoje; Codex revisa antes de cada commit)

Estado em 2026-11-06 (commits locais, sem push; detalhe no control list): 1 e 2A FEITAS (`3bffb9a`); 3 releitura FEITA em
Release (26 min), refazer com as 3 pastas apos o limite de XML (P55); 4A, 4B, 4C FEITAS (`0735020`, `bad9064`, `3491b2e`,
`cd54f17`; D13 revisada) mais L1 (`f37de10`, `084efd1`); 4D (contagem x rotulo) espera D6; 5 FEITA (`daead4e`), falta a
contagem visivel; 6 (auditoria completa) pendente; 2B/2C adiadas. Banco operacional NAO substituido (P56).

1. Tabelas de valores de origem + H13 (detalhe e testes: `2026-11-05-slice1-patch.md`). F5
   (normalizacao em `ssa_table`) fica coberta porque o valor original passa a estar guardado
   nas tabelas de origem; `ssa_table` e a projecao.
2. Leitura sem perda, escopo reduzido apos a leitura do codigo e 3 revisoes do Codex
   (detalhe: `2026-11-05-slice2-patch.md`, revisao 3). Implementavel: so 2A (chaves de
   significado na camada de origem: `justificativa_sem_apr`, `tempo_*_desde|ate`; contrato;
   teste de Q2). Condicionado a medicao: 2B (Q7, cabecalho alem de 15 linhas). Adiado: 2C
   (linhas rejeitadas, H12/H14/Q8; decisao D7). Dependem de decisao do dono: F3 (eventos, D1),
   F4 (derivadas, D2), H6 aviso (D3), prazo PT/EN (D4). H6 e Q2 ficam PARCIAIS (valor guardado,
   sem aviso nem colunas separadas).
3. Releitura das 1.854 planilhas num banco descartavel VAZIO, preenchendo as observacoes. A
   fatia 1 e a 2A vao no mesmo commit (`column_key` esta na chave primaria).
4. F1 no lote e na gravacao, com a mesma comparacao em C++ e SQLite, e F6 (reconstrucao). Tambem
   entra aqui, condicionada a decisao do dono sobre o criterio, a parte de F2 adiada: contagem x
   rotulo (`N de Reprogramacoes`/`Numero de Desvios` x `Reprogramacoes`/`Desvio`) na projecao.
   Aceite: um export que guarda a contagem sob "Desvio" e outro com "Desvio #1" geram colunas
   distintas em `ssa_table` ou ficam registrados como pendencia explicita. Testes: as 2 planilhas reais de 01-07-2026 em todas as ordens, lote unico e lotes separados;
   3 planilhas nas 6 permutacoes; divisoes 64/65 arquivos; lote unico x chamadas separadas ->
   bancos identicos.
5. F8 (macro e graficos), so depois de a semana executada estar reconstruida.
6. Repetir a auditoria com dado real: perdas medidas devem zerar e a ordem nao pode mudar nada;
   depois o dono decide sobre o banco operacional.

Python (`database_upsert_logic.py:1412`) tem o mesmo congelamento: correcao la e decisao do dono.

## Requisitos do dono fora das fatias (2026-11-06) - fazer DEPOIS dos erros conceituais

Ordem do dono: primeiro resolver a lista de erros conceituais (fatias 3 a 6), depois desempenho.

R1. Uso com dados parciais durante uma importacao longa. O programa disponibiliza uma copia
parcial do banco 3 min depois do inicio, outra aos 6 min e depois a cada 10 min, sem prejuizo dos
filtros que o usuario tem aplicados; as copias provisorias sao removidas ao final (e as
abandonadas por uma importacao morta, como ja ocorre com `.ssa-rescan-*`). Nao desenhado: nao
ha spec, teste nem decisao sobre onde a copia aparece na interface.

R2 - ATENCAO (2026-11-06): todas as medicoes de tempo e de memoria desta sessao (181 s, 156 s,
"cerca de 100 min", 5,7 GB) foram feitas com o preset `dev`, que e um build DEBUG (a pilha do processo
mostra `ucrtbased`, `Qt6Cored` e a heap de depuracao). Elas NAO representam o programa entregue. Uma
releitura das 2.076 planilhas em Debug passou de 3 h e 20 min de CPU sem terminar; a mesma releitura
com o preset `release` foi iniciada as 16:16 para medir de verdade (resultado no handoff).
R2. Desempenho da importacao. O dono diz que o tempo ja foi "muito mais baixo". Medido em
2026-11-06 (60 planilhas reais, banco vazio, `--force-rescan`, Windows dev): 181 s e 660 MB
(executavel com a fatia 1 + 2A commitadas) e 156 s depois de calcular a chave de origem uma vez
por planilha e nao por celula (bancos identicos: 414.876 valores de origem, 0 diferencas). Em
escala linear as 2.076 planilhas levam cerca de 100 min. Falta medir o HEAD anterior (b82904f)
para saber quanto da lentidao veio da fatia 1; nao medido. Amostras de pilha (14 tentativas, 7
com quadros do programa) apontam a leitura do XLSX (`SheetRowsParser::parseAvailable`,
construcao e destruicao de `std::string`), nao o SQLite; evidencia fraca, nao e perfil.
