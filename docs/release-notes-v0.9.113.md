# Release notes v0.9.113

Tag `v0.9.113`, 2026-12-18. Release da `master` depois do merge do branch `v0.9.113-dev` (PR #22). A lista
completa esta no `CHANGELOG.md`, secao 0.9.113.

Pacotes: Windows 11 amd64 (instalador e zip) e Debian amd64, feitos e conferidos localmente antes de publicar.

## Principais mudancas

- Preferencias > Outros, parte "Resolucao de problemas": "Substituir relacoes..." (so o relatorio de relacoes do
  SAM; antes mostra o que sai, entra e fica, as que saem por tipo de relacao e as primeiras delas), "Reimportar
  tudo...", "Compactar banco..." e "Verificar trava do banco".
- Relacoes de SSA: um relatorio parcial nao desliga mais as relacoes que ele nao traz; o arquivo importado fica em
  docs_entrada; depois de "Substituir relacoes" os relatorios antigos vao para docs_entrada\derivadas\substituidos,
  entao "Reimportar tudo" nao traz de volta o que saiu.
- Coluna nova "Acao pendente" e macro "Precisa de acao"; "em desvio" do card Programacao so com o desvio de
  programacao do SAM.
- Lista de SSAs: titulos sobre as suas colunas com muitas colunas, "Ajustar largura" no titulo da coluna, barras
  de rolagem mais faceis de pegar, vazios no fim ao ordenar e colunas de tempo ordenadas pelo valor.
- Filtros: ordem das linhas "Por coluna" e dos quadros avancados em Preferencias > Filtros avancados; filtro
  aplicado marcado so pela borda de 2 px.
- Travas de gravacao: espera curta pela trava do programa, Cancelar a qualquer momento e o processo que segura a
  trava na mensagem.
- Ajuda > Sobre e o nome dos pacotes com o mesmo commit abreviado do git.

## Validacao

- O resultado do CI da PR #22 e o dos pacotes locais entram numa secao "Resultado do release 0.9.113" acrescentada
  a este arquivo; se ela nao existir, o release nao foi concluido.
