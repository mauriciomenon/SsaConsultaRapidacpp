# Release notes v0.9.107

Tag `v0.9.107`, 2026-12-03. Release corretivo da 0.9.106: mudancas de tela (gestos
da tabela, Preferencias, caixa de marcacao dos menus), as travadinhas de tela refeita sem ninguem
ver e outras correcoes. A
lista completa esta no `CHANGELOG.md`, secao 0.9.107.

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de
publicar. Debian, macOS e arm64 ficam para depois (as plataformas
continuam mantidas no codigo, nos scripts e no CI). Linux e macOS nao tiveram build local deste
codigo.

## Novo

- Tabela de SSAs: clique no numero da SSA copia o numero; duplo clique no numero abre a SSA numa
  aba do SAM dentro do programa; o botao direito em qualquer celula da linha oferece "Abrir SSA no
  programa" e "Abrir SSA no navegador externo". Abrir no programa e o padrao, tambem no clique em
  "derivada de". O menu SAM nao mudou.
- Preferencias, aba Aparencia: a densidade aparece como "Compacta", "Normal" e "Confortavel".

## Correcoes principais

- Preferencias: cada aba com a largura do proprio titulo (os titulos longos saiam cortados, um por
  cima do outro); a janela fica onde foi posta em vez de voltar ao centro a cada
  redimensionamento; campos logo depois dos rotulos; aba Tabela em cartao com margem; Tema e
  Densidade com a largura da maior opcao; largura de coluna de 1000 a 2400 aparece inteira.
- Menus Exibir e SAM: "Mostrar detalhes" e "Atualizacao automatica" alinham o texto com os outros
  itens e mostram a caixa de marcacao a direita.
- Travadinhas: digitar no filtro por coluna nao refaz mais todos os cabecalhos da tabela a cada
  tecla; a lista "Erros e avisos" da importacao, o diagrama de relacoes recolhido e os menus de
  filtros salvos so sao montados quando aparecem; as tabelas dos graficos do painel de analises so
  montam as linhas com "Mostrar tabela".
- Abas do SAM: a lista de downloads so monta as linhas aberta; ocultar Detalhes com o SAM aberto
  esconde o painel vazio; a largura arrastada da coluna do SAM e preservada ao redimensionar.
- Analise customizada: o PNG/SVG exportado sai de fato com 3 vezes os pixels (a 0.9.106 gravava 2)
  e leva a legenda separada inteira na imagem.
- "Abrir" e "Abrir pasta" voltam a recusar caminho relativo antes de resolve-lo.
- Portatil (Windows): um arquivo a mais na copia extraida nao extrai tudo de novo a cada abertura,
  e uma copia em uso por outra abertura nunca e apagada.
