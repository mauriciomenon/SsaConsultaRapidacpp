# Release notes v0.9.108

Tag `v0.9.108`, 2026-12-05. Release da `master` depois do merge do PR 15 (branch
`interface-relatorios`): as ondas 2 e 3 da interface, as Preferencias em abas com padrao do usuario
e do programa, os indicadores por etapa e a gravacao de arquivos fora da thread da tela. A lista
completa esta no `CHANGELOG.md`, secao 0.9.108.

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de
publicar. Debian, macOS e arm64 ficam para depois, por decisao temporaria do dono (as plataformas
continuam mantidas no codigo, nos scripts e no CI).

## Novo

- Divisao da tela no menu Exibir: detalhes e filtros embaixo, faixa de baixo menor (padrao),
  detalhes na lateral direita, e detalhes e filtros na lateral direita. Menu Exibir tambem mostra
  ou esconde o painel de filtros.
- Indicadores por etapa (Emissao, Planejamento, Programacao, Execucao) sob os filtros, com a faixa
  colorida pela parcela atrasada ou em desvio e a tendencia das ultimas seis semanas importadas.
- Preferencias em sete abas, com "Salvar como padrao do usuario", "Aplicar padrao do usuario" e
  "Aplicar padrao do programa"; "Restaurar tudo..." e "Recuperar de arquivo..." com copia do
  arquivo de opcoes antes.
- Relatorios do SAM: na barra de uma aba do SAM, um botao de lista abre os relatorios por familia
  numa nova aba do SAM.
- Analise customizada: relatorios rapidos "Por periodo" (semanais, mensais e anuais).

## Alterado

- Barra de busca, filtros aplicados, filtros avancados e filtros por coluna redesenhados; botoes
  de um caractere viram botoes de icone com dica; abas de pesquisa e de detalhes como abas de
  navegador, com o x dentro da aba.
- Menu do botao direito da tabela: abrir primeiro, depois filtrar e copiar.
- Exportacoes (PNG, SVG, CSV, relatorio da importacao), abertura de nova instancia, procura do
  LibreOffice e preparacao das analises rodam em segundo plano: a tela nao para enquanto isso.

## Correcoes principais

- Atualizacao do SAM grava a data de cadastro na hora da usina (antes convertia para UTC).
- Botoes "Gerar grafico" e "Cancelar" nao saem mais da caixa com fonte grande.
- "Ocultar Filtros" esconde tambem os filtros da lateral; um clique sem arrastar na barra lateral
  nao grava mais uma largura nova.
- A tendencia dos indicadores some quando as importacoes estao paradas, em vez de mostrar semanas
  antigas como atuais.

## Validacao

- Suite completa Windows (Qt 6.12.1 MSVC) em Debug, 550/550, no ultimo commit de codigo do PR 15
  (`0ef9a9ec`); depois dele, so documentos. Suite Release no empacotamento, no HEAD da tag.
- Pacote Windows 11 amd64 feito com `scripts\package-windows.ps1 -Release` no HEAD da tag e aberto
  no banco copia antes de publicar; SHA-256 em `SHA256SUMS`.
