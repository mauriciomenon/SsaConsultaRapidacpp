# Release notes v0.9.99

Versao de `PROJECT_VERSION` em `CMakeLists.txt`, 2026-11-15. Sem tag e sem release publico; `dev` entrou na `master`. A lista completa
para o usuario esta no `CHANGELOG.md`, secao 0.9.99. A publicacao saiu como `v0.9.100`
(`docs/release-notes-v0.9.100.md`).

## Entregas desde 0.9.98

- Janela de detalhes com as abas Detalhes, Linha do tempo (faixas de situacao, a mais nova em
  cima) e Transicoes (diagrama de cada mudanca de situacao, Copiar e PNG).
- Preferencias em abas (Aparencia, Detalhes, Tabela, Filtros avancados, Importar planilhas,
  Atualizacao SAM), ordem dos campos da SSA, linhas por pagina e "Atualizar agora" do SAM.
- Macros de executadas: contam o mesmo recorte da grade; usam a faixa "Semana execucao" do
  painel ou o mes atual, que agora vai da primeira semana ISO do mes ate a semana atual (antes
  entrava a semana do mes anterior e semanas futuras); "Grafico SSA Executadas" com Semana, Mes e
  Ano; o card mostra so o periodo ou "Desatualizado".
- Filtros: botao direito "Filtrar igual a", botao "Campos..." nos avancados, busca geral que se
  aplica sozinha 2 s depois da ultima tecla, etiqueta por termo no resumo.
- Ajuda em texto para o usuario e guia de instalacao (`docs/instalacao.txt`).
- Importacao mais robusta: planilha danificada e posta de lado sem parar a releitura; mais de 64
  arquivos nao perde derivadas; duplicata ja arquivada so sai depois de conferida (Windows e,
  agora, Linux e macOS); acervo acima de 1 GiB aceito; menos memoria; teto de 512 MiB de texto
  por planilha; fecho de derivadas com teto e cancelavel.
- Analises: divisao pelo prefixo do setor, "Situacao atual" na analise customizada, pessoa so
  nas divisoes onde tem SSA.
- Build e pacote: troca de `final\` que nunca apaga a entrega anterior, `windeployqt` do Qt do
  build, LF fixo em todo clone, suite vazia falha.

## Limites

- Sem conferencia em tela real das entregas de 2026-11-11 a 2026-11-15.
- Pacotes macOS e Arch nao gerados; sem release publico.
- O periodo "Ano" das macros vai ate a semana 52/53 mesmo com o ano em curso (sem dado nas
  semanas futuras).
