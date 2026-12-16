# Release notes v0.9.112

Tag `v0.9.112`, 2026-12-16. Release da `master` depois do merge do branch `v0.9.112-dev` (PR #19): nomes inteiros
e com acento na tela, cards de etapa com a lista das SSAs que contam, tabela que espera a gravacao de uma importacao
em vez de falhar, janela de progresso da importacao que nao fica mais por cima da principal, e ajustes das
Preferencias, dos filtros avancados e dos menus. A lista completa esta no `CHANGELOG.md`, secao 0.9.112.

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de publicar. Debian,
macOS e arm64 ficam para depois, por decisao temporaria do dono (as plataformas continuam mantidas no codigo, nos
scripts e no CI).

## Principais mudancas

- Cards de etapa (Emissao, Planejamento, Programacao, Execucao): um clique abre, acima do card, a lista das SSAs que
  ele conta (numero, localizacao e descricao, ate 500); um clique no numero abre a janela de detalhes da SSA.
- Importacao: durante a gravacao no banco, a tabela e os detalhes esperam a gravacao terminar (mostrando
  "Carregando") em vez de "Falha ao acessar o banco de dados" depois de 3 s, e a barra de progresso anda durante a
  gravacao. A janela de progresso nao fica mais sempre por cima da janela principal.
- Nomes das colunas inteiros e com acento na tela (tabela, detalhes, filtros, listas de campos e CSV exportado); o
  banco e a planilha do SAM nao mudam.
- Preferencias: duas larguras padrao de caixa em todas as abas; na aba Detalhes os rotulos "Diagrama aberto ao
  iniciar" e "Diagrama abaixo dos campos" numa linha so; listas de campos com o nome inteiro na coluna do meio.
- Painel de detalhes: botao que alterna entre detalhes compactos e normais.
- Filtros avancados: cartoes de semana com uma semana aplicada nao passam mais da borda em janelas estreitas.
- Menus com so a primeira letra maiuscula; "Compactar DB" passa a "Compactar banco"; o botao de importar volta a ter
  a seta para baixo.

## Validacao

- O resultado do CI da PR #19 no conteudo deste release e o do pacote local (suite Release, abertura na copia do
  banco, varredura do zip e SHA-256) entram numa secao "Resultado do release 0.9.112" acrescentada a este arquivo;
  se ela nao existir, o release nao foi concluido.
