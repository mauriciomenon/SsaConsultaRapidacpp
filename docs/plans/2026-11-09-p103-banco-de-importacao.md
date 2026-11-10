# P103 - Banco so de importacao (inclui P59/P84 velocidade e P100 memoria)

Status: PLANO para aprovacao do dono. Nenhum codigo escrito.
Atualizado 2026-11-09: APROVADO pelo dono ("faca"): D-A, D-B e D-C de acordo. Passo 1 em
andamento.

## Direcao do dono (2026-11-09)

- Um arquivo de trabalho de 1,5 GB esta fora de questao; 400 MB ja e salto grande para um banco
  que ficava abaixo de 200 MB.
- Um registro usado SO pela importacao: a leitura e a gravacao das planilhas acontecem nele;
  depois o processo atual de atualizacao (situacao, parciais etc.) alimenta o banco de consulta.
- No medio prazo as planilhas entram so como deltas.
- O app nao faz leituras cruzadas entre dois arquivos SQLite (desempenho ruim).

## O que os dados mostram (banco operacional, leitura, 2026-11-09)

| tabela | MB | observacao |
| --- | --- | --- |
| ssa_source_values | 1.353 | 4.066.345 linhas; NADA no app le esta tabela (so a importacao grava) |
| ssa_table | 144 | 102.017 SSAs, estado atual |
| ssa_situacao_observations | 84 | 2.034.108 linhas diarias = 137.561 faixas (15x menos) |
| ssa_event_records + indice unico | 85 | 83.442 linhas = 30.693 eventos (D1, P111) |

Em `ssa_source_values`, cada linha tem em media 254 bytes: 203 sao procedencia (nome de
arquivo, aba e data repetidos em toda linha), 32 a chave e so 19 o valor. As duas colunas com
mais linhas sao `tempo_total` (267.806) e `tempo_disponivel` (224.442): tempos que o relatorio
recalcula todo dia.

## Proposta

Dois arquivos com papeis separados, sem consulta cruzada no app:

1. `data/ssas.db` (consulta, o que o app abre): `ssa_table`, eventos, faixas de situacao,
   derivadas, analytics (o sidecar continua como hoje). Meta: perto de 200 MB.
2. `data/ssas.import.db` (so a importacao): registro de planilhas (arquivo, aba, data, hash),
   versoes de linha por SSA (impressao digital da linha inteira + celulas so quando a versao e
   nova), e os valores de origem com procedencia por numero (id do arquivo), nao por texto.

Fluxo da importacao (o unico momento em que os dois arquivos sao usados, um depois do outro):

1. Ler a planilha e calcular a impressao digital (hash) de cada linha, ANTES do mapeamento.
2. No banco de importacao: linha igual a ultima versao vista daquela SSA so registra "vista de
   novo em tal data"; versao nova grava as celulas como chegaram (sem tolerancia a ponto ou
   espaco).
3. So as SSAs com versao nova passam pelo mapeamento e pela atualizacao do banco de consulta
   (o processo atual: estado atual, eventos, faixas de situacao, analytics).

O que muda no banco de consulta:

- `ssa_source_values` sai dele (vai para o banco de importacao, compactada).
- `ssa_situacao_observations` vira faixas (situacao, primeira e ultima vez vista; volta a um
  estado anterior e faixa nova). A aba Linha do tempo (P102) ja agrupa assim, entao nao perde
  nada visivel.
- Eventos: continuam como estao ate o estudo do D1 (P111, branch proprio); o agrupamento na
  leitura (P102) ja resolve a exibicao.

Tamanho estimado do banco de consulta: 144 (ssa_table) + ~6 (faixas) + 85 (eventos) = ~235 MB
hoje; com o P111 (eventos sem copia diaria) cai para ~180 MB.

## Velocidade (P59/P84) e memoria (P100)

Hoje (2.076 planilhas, 917 s): mapeamento 384 s, leitura 248 s, valores de origem 146 s,
agrupamento 59 s. Com a impressao digital antes do mapeamento, uma linha que nao mudou desde a
planilha anterior nao e mapeada, nao gera valores de origem e nao entra no agrupamento. Como a
maior parte das linhas se repete de um dia para o outro, o ganho esperado e grande nas tres
fases; a leitura do Excel (248 s) continua. O mesmo vale para a memoria: o pico de 3,1 a 3,7 GB
da releitura completa vem de manter todas as linhas mapeadas do lote; so as versoes novas
passam a ocupar memoria. Os numeros so serao afirmados depois de medidos com
`.clawness/work/speed-ab` (subconjunto de 297 planilhas) e com a releitura completa. Em
qualquer erro de import ou de CI, lembrar dos limites do P100 (teto provisorio de 2 GiB no
probe, pico de 3,7 GB na releitura real) antes de concluir a causa.

## Recriar o banco?

Sim, uma vez, quando o P103 entrar: releitura completa do acervo com o codigo novo, comecando
vazio (cerca de 15 min hoje, deve cair). Motivos: o acervo esta completo; a releitura ja se
mostrou identica ao banco nas colunas principais; migrar 4 milhoes de linhas exigiria um
conversor usado uma vez so. Validacao: comparar SSA por SSA o banco antigo e o novo
(estado atual, eventos, faixas) antes de instalar com `scripts/install-new-database.ps1`.

## Decisoes do dono

- D-A: a importacao le o banco de importacao e grava o de consulta em sequencia (o app nunca
  le os dois). De acordo?
- D-B: o banco de importacao fica em `data/ssas.import.db`, fora dos backups de distribuicao
  (pode ser refeito do acervo). De acordo?
- D-C: faixas de situacao no lugar das linhas diarias no banco de consulta. De acordo?

## Medicao e correcao do plano (2026-11-09, antes de codigo)

- Taxa de repeticao medida (leitura do banco operacional): de 2.034.108 observacoes diarias de
  SSA, a linha inteira mudou em 525.867 (26%); sem os tempos que correm, em 307.176 (15%).
  Logo a impressao digital da linha INTEIRA, sem tolerancia nenhuma, ja repete em ~74% das
  linhas: nao e preciso excluir `tempo_total`/`tempo_disponivel` do hash.
- "Pular" a linha repetida (texto antigo deste plano) quebraria tres contratos testados: o
  "visto por ultimo" de `ssa_table` (`arquivo_origem`, `data_planilha`, `data_arquivo_origem`,
  `campos_rank`, escrita Verified), as observacoes diarias de situacao e os metadados de evento
  (teste P7 `SpreadsheetImportWorkflowPortTests.cpp:2608`), alem de tornar o resultado
  dependente da ordem de chegada dos arquivos. O certo e REAPROVEITAR o mapeamento: linha com
  as mesmas celulas sob o mesmo cabecalho tem o mesmo resultado mapeado; clona-se o resultado
  guardado e trocam-se so os campos de metadado (arquivo, datas). O significado de "visto por
  ultimo" nao muda.
- Ganho esperado: o mapeamento (384 s) e os valores de origem (146 s) caem na proporcao das
  linhas repetidas; o agrupamento (59 s) continua ate um passo posterior.
- Pontos de codigo (mapeamento do import): celulas brutas intactas antes de
  `SsaSpreadsheetMapper::map` em `readChunkedWorkbook` (`SpreadsheetImportWorkflowPort.cpp`);
  cabecalho e coluna `numero_ssa` via `headerRowIndex`/`columnMapFromHeader`; transacao da
  sessao de escrita em `SqliteSsaImportWriter` (o banco de importacao entra por ATTACH na mesma
  transacao, sem consulta cruzada); a releitura completa e a configuracao de dados precisam levar
  o banco de importacao junto, como ja fazem com o arquivo de analytics.
- Planilhas de evento (hierarquicas): sempre passam pela captura de eventos; o reaproveitamento
  vale primeiro so para o relatorio principal de SSA.
- Seguranca contra banco trocado: gravar uma "geracao" nos dois bancos; se nao baterem (ex. um
  `ssas.db` restaurado de backup), o banco de importacao e ignorado e refeito.

## Ordem de entrega (cada passo com teste e medicao)

1. Banco de importacao + impressao digital por linha + "vista de novo" (sem mudar o banco de
   consulta). Medir tempo e memoria no subconjunto.
   - 2026-11-10, implementado no working tree (falta a medicao): a impressao digital nasce em
     `captureSourceRow` do `SsaSpreadsheetMapper`, que ja recebe as celulas brutas de cada linha
     aceita; por isso a funcao publica de layout do cabecalho nao foi necessaria nesta etapa (o
     passo 2 a cria se o reaproveitamento precisar da impressao antes do mapeamento). Tabelas:
     `import_files`, `import_row_versions`, `import_row_sightings`, `import_meta` e
     `ssa_import_link` no banco de consulta (contrato em `docs/contracts/sqlite-schema.md`,
     "Banco de importacao"). A releitura leva o arquivo; configuracao de dados e
     `install-new-database.ps1` ainda nao (geracao diferente: registro recomeca).
2. Pular o mapeamento das linhas repetidas. Medir.
   - 2026-11-10, medido ANTES de codar (cronometro temporario por bloco do `SsaSpreadsheetMapper::map`,
     Release, 297 planilhas, total 168 s, removido depois): captura de eventos 36.781 ms (texto de cada
     celula, dobra Unicode e agrupamento; roda para TODA linha porque os grupos `#1`/`#2` dependem da
     linha de identidade), valores de origem 8.732 ms, conversao 5.074 ms, montagem das celulas 2.822 ms.
     O reaproveitamento deste passo so evita a conversao: no maximo ~5 s (3%). Decisao do dono pendente:
     trocar este passo pela otimizacao da captura de eventos (22% do total) ou seguir para o passo 3.
   - 2026-11-10, opcao A (recomendada) iniciada: grupo de uma linha so (cada linha do relatorio principal)
     nao tem filho #2, entao a captura deixou de dobrar o texto ASCII e de procurar marcador estrutural
     nesses grupos; o teste de letra roda so nas 3 colunas marcadoras (as unicas que o leem). Resultado
     identico por hash (eventos, ssa_table, valores de origem, observacoes, arquivos). Ganho de tempo NAO
     medido: notebook na bateria (a base sozinha levou 298 s contra 169 s na tomada). Medir na tomada.
3. Faixas de situacao no banco de consulta; tirar `ssa_source_values` dele.
4. Releitura completa, comparacao SSA por SSA, instalacao do banco novo.
