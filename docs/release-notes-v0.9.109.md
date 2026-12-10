# Release notes v0.9.109

Tag `v0.9.109`, 2026-12-10. Release da `master` depois do merge do PR 17 (branch `pos-pr15`): a
Analise customizada refeita na ordem do dono, as Preferencias com larguras e caixas padronizadas,
acentos nos textos da tela, o SAM com login guardado e zoom de 90%, e o botao direito dos detalhes
abrindo a SSA. A lista completa esta no `CHANGELOG.md`, secao 0.9.109.

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de
publicar. Debian, macOS e arm64 ficam para depois, por decisao temporaria do dono (as plataformas
continuam mantidas no codigo, nos scripts e no CI).

## Novo

- Detalhes da SSA (painel e janela): o botao direito num campo ou numa SSA do grafo de derivadas
  abre a SSA no programa ou no navegador externo.
- Cores do tema com o codigo hex de cada cor, "Testar", "Desfazer" e "Salvar" como tema seu; um
  tema do programa nunca e sobrescrito.
- Filtros, aba "Por coluna": "Campos..." escolhe quais colunas tem linha de filtro.
- Abas do SAM: pagina escura nos temas escuros, com botao de contraste; globo para abrir o SAM numa
  aba nova; relatorios do SAM da lista do dono com a pagina de cada um.
- Preferencias: aba "SAM" com o navegador (pagina, zoom, largura da coluna) e a atualizacao; aba
  Detalhes com o numero de colunas dos detalhes compactos.

## Alterado

- Analise customizada: Periodo com "Data inicial"/"Data final" primeiro (Enter aplica), Ano, Mes e
  Semana de uma largura, caixa "Atalhos" e calendario SOM/ISO sempre a direita; "Metricas" e
  "Grafico" separados, com a ajuda num "?" ao lado do titulo; "Relatorios rapidos" antes das listas;
  Pessoas com pesquisa; nada passa da borda em janela estreita.
- Preferencias: abas de uma largura com o titulo inteiro em 800 px, rodape unico ("Salvar como
  padrao", "Carregar padrao", "Descartar", "Aplicar"), botoes de cada grupo com a mesma largura,
  cores em duas colunas, Aparencia e Analises so com caixas de selecao de uma largura.
- Textos da tela com acentos.
- SAM: zoom comeca em 90% e muda de 5 em 5%; o login fica guardado ao fechar e abrir o SAM ou o
  programa.
- Abas fixas (detalhes, filtros, Analises, Preferencias) de uma largura, titulo centralizado;
  botoes de um caractere e de texto viraram icones onde cabe um icone.

## Correcoes principais

- Analises: o menu nao fica mais desabilitado ao abrir o programa. A preparacao das analises
  reservava tambem o banco principal e desistia depois de 3 s atras de qualquer leitura dele
  ("database is locked"), mesmo sem nada para gravar; o mesmo valia para salvar a janela de alerta.
  Testes novos reproduzem a trava e falham sem a correcao.

- Preferencias nao gravam nada antes de "Aplicar".
- Analise de SSAs nao fica mais desabilitada ao abrir o programa numa semana nova.
- "Incluir pessoas sem ocorrencias" nao poe mais zero em setores onde a pessoa nunca trabalhou.
- Detalhes: a coluna dos rotulos mede de novo quando a densidade muda.
- Busca: um filtro aplicado logo depois de digitar nao reaplica a consulta 2 s depois.

## Validacao

- Ver a secao "Resultado do release 0.9.109" em `ROUND_STATUS.md` (suite, pacote, abertura no banco
  copia e SHA-256).
