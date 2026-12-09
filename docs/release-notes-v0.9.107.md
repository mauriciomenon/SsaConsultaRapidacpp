# Release notes v0.9.107

Tag `v0.9.107`, 2026-12-03. Release corretivo da 0.9.106: os pedidos do dono de 2026-12-02 (gestos
da tabela, Preferencias, caixa de marcacao dos menus), as travadinhas de tela refeita sem ninguem
ver e as correcoes das auditorias externas de 2026-12-01 e 2026-12-02 que ja estavam na `dev`. A
lista completa esta no `CHANGELOG.md`, secao 0.9.107.
[correcao 2026-12-09: o pedido de gestos da tabela e do dono (2026-12-02); quais cliques fazem o
que foi escolha do agente (Claude), nao do dono, tomada sem perguntar; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:696 (D71)]

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de
publicar. Debian, macOS e arm64 ficam para depois, por decisao temporaria do dono (as plataformas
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

## Validacao

- Suite completa Windows (Qt 6.12.1 MSVC): em Debug (521/521) e em Release no empacotamento, no
  HEAD da tag.
- CI manual (`ci.yml`, run 47093238812, num commit anterior da `dev`): Windows passou; Linux e
  macOS falharam em 2 testes (um fake de teste que GCC e Clang leem diferente do MSVC, e a largura
  do campo numerico no macOS). Os dois foram ajustados depois, neste codigo; o ajuste do macOS nao
  foi conferido num Mac.
- Testes novos dos gestos da tabela, das Preferencias, do item marcavel do menu e dos cabecalhos
  da tabela. Os das Preferencias, do menu e dos cabecalhos foram conferidos tambem com a correcao
  retirada (falham sem ela); os dos gestos nao tiveram essa conferencia.
- Pacote Windows 11 amd64 feito com `scripts\package-windows.ps1 -Release` no HEAD da tag e aberto no
  banco copia antes de publicar; SHA-256 em `SHA256SUMS`.
