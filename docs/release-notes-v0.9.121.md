# Release notes v0.9.121

Tag `v0.9.121`, 2026-12-29. Versao de estabilizacao: revisao de todas as telas e do codigo, com consertos de tela,
filtros, Preferencias e importacao. A lista completa esta no `CHANGELOG.md`, secao 0.9.121.

Pacotes: Windows 11 amd64 e arm64 (instalador e zip), Debian amd64 e arm64, macOS arm64 e Intel (dmg e zip), Arch amd64
(pacman) e FreeBSD 15 amd64 (pkg). Arch e FreeBSD usam o Qt do sistema. No FreeBSD as abas do SAM nao vao dentro do
programa: o SAM abre no navegador.

## Principais mudancas

- Painel de detalhes: mostra o registro inteiro da SSA, como a janela de detalhes, e nao so os campos das colunas
  visiveis na tabela. Um campo que nao interessa se esconde em Preferencias > Detalhes.
- Tabela: a coluna ordenada mostra o desenho de uma seta no lugar de "^" ou "v".
- Campos compactos: as colunas escolhidas diminuem num painel estreito, para o numero da SSA caber numa linha.
- Cartoes de etapa, lista de SSAs: uma descricao com quebra de linha aparece inteira numa linha so, com "..." no fim
  quando nao cabe. Antes ela ficava torta na linha e passava da borda direita.
- Esc fecha as janelas Ajuda, Sobre, Historico de logs, tema e atualizacao do SAM, sem escolher nada.
- Grafo de derivadas: "Origem" e "Relac." deixam de encostar na borda da caixa.
- Graficos das analises: a imagem exportada tem margem em volta e leva a legenda inteira tambem num cartao baixo.
- Importacao: um arquivo pendente que foi trocado ou apagado na pasta de processados nao trava mais as importacoes
  seguintes; ele sai da lista de pendentes com aviso no log, e nenhum arquivo e movido nem apagado.
- Relatorios de derivadas: a copia guardada na pasta de entrada entra inteira ou nao entra.
- Barra de filtros ativos: o filtro por um texto com quebra de linha fica numa linha so, com o "x" de remover no lugar.
- Salvar filtro: com um so setor filtrado, o nome sugerido e o do setor.
- Tamanho da letra: menus, Ajuda, listas das Preferencias e a linha de periodo das analises acompanham a opcao, e as
  caixas crescem junto.
- Barra de status: uma mensagem longa mostra o comeco, e inteira com o mouse em cima.
- Abas de pesquisa: a janela de colunas e as Preferencias nao misturam mais as colunas de uma aba com as da outra.
- "Restaurar tudo" e "Recuperar de arquivo" nao gravam mais mudancas que ainda esperam "Aplicar".
- Filtros: "Todas com Reprog." troca os valores ja aplicados; os textos cortados aparecem inteiros com o mouse em cima.
- Texto selecionado nas caixas legivel em todos os temas, e "Salvar filtro" com as cores do tema.
- Graficos sem dados: o motivo aparece dentro do cartao.
- Importar derivadas: um CSV pode ter quebra de linha dentro de aspas.
- Ajuda, guia de instalacao e README: os menus e as abas das Preferencias tem os nomes de hoje, e o guia diz como
  instalar os pacotes do Arch e do FreeBSD.
