# Contrato: pesquisa congelada em aba (P34)

Status: contrato e direcao aprovados pelo dono em 2026-11-02; implementacao apos a janela de importacao.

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
6. Pesquisas em abas diferentes rodam em paralelo e de forma independente.
7. Implementar o caminho mais simples primeiro e refinar depois; detalhes de uma SSA podem ler o
   banco ao vivo (como no Python) - nao criar fluxo adaptado so para isso.

## Testes de aceite

- Congelar, importar planilha que muda valores e inclui/remove SSAs: a aba congelada mostra as
  mesmas linhas e os mesmos valores do momento do congelamento (todas as paginas e totais).
- Filtrar a aba congelada e limpar os filtros: volta exatamente ao conjunto congelado, nunca alem.
- Reset: volta a pesquisa ao vivo da aba principal.
- Aba congelada nao dispara importacao, SAM nem gravacao de preferencias.
