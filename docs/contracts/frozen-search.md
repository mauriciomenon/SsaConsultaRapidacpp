# Contrato: pesquisa congelada em aba (P34)

Status: implementado (branch `rev`, 2026-11-03); aceite conferido na tela real com copia do banco real.

## Origem (app Python, `gui/gui_ssa.py`)

| Comportamento | Python |
|---|---|
| Menu Arquivo abre "copia temporaria" da tela atual, ate `MAX_WINDOW_COPIES` | `:1455-1465` |
| Titulo "copia N (dados congelados) - origem: <busca>" | `:1220-1223`, `:1451-1453` |
| Buffer: copia funda de `df_exibido` (linhas e valores do momento) | `:1441-1450` |
| Filtros na copia so reduzem; limpar volta exatamente ao buffer e nunca alem | docstring `:1442-1445`, `:1512-1514` |
| Copia nao liga atualizacao SAM, nao aplica perfil inicial, nao recarrega do banco | `:1415-1438` |
| Copia nao grava preferencias | `:909-912` |
| Fechar a janela principal fecha todas as copias; copia nao faz staging | `:6083-6084`, `:6167-6172` |

## Contrato C++ (aba na janela principal, nao janela nova)

1. "Congelar pesquisa" captura o estado aplicado (filtros, texto de busca, ordenacao, colunas
   visiveis) e um buffer com todas as linhas do resultado atual e seus valores naquele instante
   (o resultado inteiro, nao so a pagina visivel).
2. Importacao, atualizacao SAM ou manutencao posteriores nao mudam a aba congelada.
3. Na aba congelada o usuario pode filtrar mais, ordenar e trocar colunas. Remover filtros volta
   no maximo ao ponto do congelamento; nenhuma acao recupera linhas fora do buffer.
4. Um reset explicito e inequivoco sai do congelamento (fecha a aba e volta a pesquisa ao vivo,
   sem congelamento).
5. Abas congeladas nunca importam, nunca chamam a SAM e nunca gravam preferencias. Sem limite fixo
   de abas ou de linhas no codigo: quando o buffer for grande, so um aviso nao invasivo na area de
   status (pode ficar lento). Fechar o app ou trocar de banco descarta todas.
   (2026-12-03, dono, A12) A aba nunca importa, nunca atualiza pela SAM e nunca grava os filtros e
   colunas dela como preferencia; abrir o SAM e a SSA, Preferencias, tema e exportar funcionam nela.
6. Pesquisas em abas diferentes rodam em paralelo e de forma independente.
7. Implementar o caminho mais simples primeiro e refinar depois; detalhes de uma SSA podem ler o
   banco ao vivo (como no Python) - nao criar fluxo adaptado so para isso.

## Testes de aceite

- Congelar, importar planilha que muda valores e inclui/remove SSAs: a aba congelada mostra as
  mesmas linhas e os mesmos valores do momento do congelamento (todas as paginas e totais).
- Filtrar a aba congelada e limpar os filtros: volta exatamente ao conjunto congelado, nunca alem.
- Reset: volta a pesquisa ao vivo da aba principal.
- Aba congelada nao dispara importacao, SAM nem gravacao de preferencias.
  (2026-12-03, A12) Atualizacao pela SAM continua fora; abrir o SAM e a SSA a partir da aba vale.
- (2026-12-03) A exportacao de uma aba sai do snapshot e nao do banco ao vivo, inclusive com um
  filtro removido; "Exportando dados..." e o resultado aparecem na barra de status da aba.

## Desenho escolhido

- Uma transacao de leitura captura todas as colunas armazenadas de `ssa_table`, preservando
  tipos e NULL, em um SQLite temporario por aba. Nao copia indice FTS nem inicializa o snapshot.
- O contexto das filhas dos pais capturados fica em `ssa_relation_context`; o resumo
  `ssa_table_derived_counts` preserva contagens, inclusive filhas externas ao resultado.
  Reaplicar os filtros capturados (inclusive HasDerived/ClosedDerived) reproduz o buffer inteiro.
- O repositorio abre o snapshot em ReadOnly; busca usa LIKE. Detalhes e navegacao de derivadas
  consultam o banco ao vivo pelo port existente. Nao ha fluxo especial de detalhes congelados.
- (2026-12-03) Cada captura entrega tambem um port de exportacao CSV sobre o mesmo repositorio do
  snapshot (`FrozenSearchSnapshot::exportPort`); uma exportacao em andamento segura o arquivo
  temporario ate terminar.
- `SearchTabsViewModel` possui browse, colunas e requests independentes por aba, sem callbacks
  de persistencia. A captura roda fora da GUI e so parte de um resultado publicado com sucesso;
  drafts nao entram. Resultado vazio gera buffer vazio. Congelar fica disponivel na aba ao vivo.
- A barra aparece apenas com abas congeladas. Menus/botoes de importacao, SAM, exportacao e
  preferencias ficam desabilitados na congelada. Colunas e filtros continuam editaveis localmente.
- Nomes na interface (pedido do dono, 2026-11-03: "congelar" soa estranho): menu Arquivo
  "Abrir pesquisa em nova aba"; abas "Pesquisa atual" (fixa) e "Pesquisa N"; botao
  "Fechar aba (voltar a pesquisa atual)". "Congelar" fica so como nome interno do conceito.
- "Fechar aba (voltar a pesquisa atual)" e X fecham a aba e selecionam a aba ao vivo.
  Fechar o app ou iniciar troca/configuracao de banco descarta as abas e cancela capturas.
- (2026-12-03, dono, A07/A12-A14) "Abrir pesquisa em nova aba" fica no menu Exibir. As abas sao
  como no navegador, com o x dentro de cada aba (dica "Fechar aba", igual as abas do SAM);
  "Pesquisa atual" nao tem x; o botao longo "Fechar aba (voltar a pesquisa atual)" saiu. Fechar a
  aba da frente seleciona a vizinha da esquerda (P74). Numa aba continuam desligados: Importacao,
  Manutencao, atualizar pela SAM, exportar e importar filtros, Salvar preferencias, Filtros
  salvos, Importar da barra e Cancelar consulta. Ligam: Preferencias, tema, Exibir, abrir pastas,
  Guia de instalacao, abrir o SAM e a SSA, "Exportar resultados" e "Exportar lista".
- (2026-12-03, dono: "ligar e ajustar exportar a aba aberta") "Exportar resultados" e "Exportar
  lista" exportam a aba da frente, com os filtros, a ordenacao e as colunas visiveis dela; na
  "Pesquisa atual" exportam a pesquisa ao vivo. As linhas saem do buffer da aba. "Exportando
  dados..." e o resultado aparecem na barra de status da aba onde a exportacao foi pedida (se ela
  for fechada antes do fim, na pesquisa atual).
- Os temporarios ficam fora do repositorio, em pasta por processo, com posse RAII compartilhada
  pelos leitores. Fechar cancela leitores; o ultimo leitor libera o arquivo, sem apagar sob I/O.
- Nao ha limite de linhas/abas. `kLargeFrozenSearchRowCount = 100000` e o unico limiar de aviso:
  a partir dele, a barra de status acrescenta "pesquisa grande em aba: pode ficar lenta" ao
  texto da pagina, sem bloquear. Medido: banco inteiro (101.439 linhas) busca em 0,5-0,6 s na
  congelada contra 0,24-0,28 s na ao vivo com FTS (Debug); abaixo disso a diferenca nao pesa.
- A aba ativa usa o mesmo destaque das abas do painel de filtros (`FilterTabButton`).
- A captura le o banco de trabalho em `QueryOnly` (regra do `SqliteConnection.h` para macOS);
  so o arquivo congelado abre em ReadOnly.

## Evidencia local (Windows amd64, Debug, 2026-11-03)

- `SqliteFrozenSearchTests.cpp`: snapshot completo, NULL/tipos, mutacoes posteriores, filtros
  relacionais/contagens, conjunto vazio e remocao do temporario.
- `SearchTabsViewModelTests.cpp`: estado publicado (nao rascunho), requests concorrentes,
  latest-wins, isolamento de preferencias/workflows, varias abas, cancelamento, detalhes vivos e
  aviso de buffer grande ao lado do texto da pagina.
- `FrozenSearchQmlTest.cpp`: troca, destaque da aba ativa, reset e X por clique, 1280x650 e 1580x940.
- Tela real (UI Automation, exe dev, copia do banco real sem 156 SSAs IEE3):
  congelar IEE3 = 1104 linhas em 1,8 s; filtrar 195 e limpar volta a 1104; importar a planilha
  que repoe as 156 leva a ao vivo a 1260 e a congelada fica em 1104; um valor alterado por outro
  escritor aparece na ao vivo e nao na congelada; congelar o banco inteiro (101.439) leva 5,7 s;
  "Fechar aba" e X voltam a pesquisa ao vivo e a barra some.

Owner screen rules: all of them in docs/local/development/ui-rules-checklist.md (owner 2026-12-09); the lines here stay as the record of each decision.
