# P195 - coluna "Acao pendente" e macro "Precisa de acao" (plano, 2026-12-17)

Decisao do dono 2026-12-17 22h4x: "1. b" (coluna calculada na leitura + macro que filtra por ela).
Fonte das regras: `docs/contracts/sam-ssa-analytics.md` 4.2 (situacoes), 7 (relatorios R01-R12), 9.7 (prazo) e a
decisao P196 (desvio so com `situacao_de_desvio`). Nenhuma regra nova: cada categoria e um relatorio do contrato.

## Categorias (a primeira que vale; texto da coluna)
| Ordem | Texto | Regra | Fonte |
| --- | --- | --- | --- |
| 1 | Aprovacao da emissao | situacao ASE ou ADI | R06 |
| 2 | Planejamento | APL | R05 |
| 3 | Programacao | APG | R01 |
| 4 | Desvio de programacao | um dos 11 codigos de espera com `situacao_de_desvio` preenchida | R02, P196 |
| 5 | Execucao parcial | um dos 11 codigos, sem a marca de desvio, com `situacao_da_parcial` | R07, P196 |
| 6 | Reprogramacao | SRP | R04 |
| 7 | Execucao atrasada | SPG que `classifyDeadline` chama de atrasada (9.7, hoje, janela 0) | R09 + 9.7 |
| 8 | Aprovacao da execucao | SAS ou SAD | 4.2, prazos 4.3 |
| 9 | Cancelamento | SCS ou SCD | R12 |
Sem categoria: vazio (SPG no prazo, SEE, as fechadas, os codigos de espera sem marca).

## Como
1. `domain/PendingAction.h`: as 9 categorias (texto e regra), a chave `acao_pendente`.
2. `ColumnCatalog`: coluna `acao_pendente` (Text), calculada como `qtd_derivadas`: fora do banco, da importacao e
   da lista de colunas de armazenamento (`storageColumns`, `SsaFieldRanks`, `SsaSpreadsheetMapper`).
3. `query`: uma funcao so devolve a expressao SQL de uma coluna (a coluna, ou o CASE da acao pendente); usada no
   SELECT, na ordenacao, nos valores distintos, no tamanho maximo e nos filtros de texto. O "hoje" do prazo e
   `date('now','localtime')` (hora local da usina, como o card).
4. Rotulo: titulo "Acao Pend.", nome inteiro "Acao pendente"; largura padrao; card avancado "Acao pendente".
5. Macro "Precisa de acao" (`AdvancedMacroFilterViewModel`): escreve no card "Acao pendente" as 9 categorias
   (`=Aprovacao da emissao,=Planejamento,...`), como o "Baixar" escreve a situacao; limpar a macro tira o filtro.
6. Testes: classificacao de cada categoria num banco pequeno, filtro e ordenacao pela coluna, a macro no view
   model, o nome no catalogo. Contrato e CHANGELOG.

## Riscos
- O CASE roda em cada linha da busca: medir a pagina no banco do dono (105k linhas) antes e depois.
- A coluna nao existe na tabela congelada (`SqliteFrozenSearch`) se ela copia so as colunas guardadas: conferir.
