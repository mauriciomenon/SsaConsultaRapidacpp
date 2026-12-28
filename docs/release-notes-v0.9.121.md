# Release notes v0.9.121

Tag `v0.9.121`, 2026-12-28. Consertos de tela e textos de ajuda em dia com os menus. A lista
completa esta no `CHANGELOG.md`, secao 0.9.121.

Pacotes: Windows 11 amd64 e arm64 (instalador e zip), Debian amd64 e arm64, macOS arm64 e Intel (dmg e zip), Arch amd64
(pacman) e FreeBSD 15 amd64 (pkg). Arch e FreeBSD usam o Qt do sistema. No FreeBSD as abas do SAM nao vao dentro do
programa: o SAM abre no navegador.

## Principais mudancas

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
- Ajuda, guia de instalacao e README: os menus e as abas das Preferencias tem os nomes de hoje, e o guia diz como
  instalar os pacotes do Arch e do FreeBSD.
