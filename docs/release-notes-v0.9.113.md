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

## Resultado do release 0.9.113 (2026-12-18 15h45)

- Ordem do dono: "corrija e faca logo um release se precisar ou entao publique" (13h3x).
- Merge da PR #22 pelo GitHub (`c37f6664`); `master` e tag `v0.9.113` (`8916c2e3` -> `c37f6664`) iguais no GitHub e
  no GitLab. CI do `master` no commit da tag (run 50344993155): lint, trava, linux, linux-sam-tabs, macos,
  macos-sam-tabs e windows verdes; na PR (run 50339161335, `b79aefd1`) os mesmos 7 verdes. O merge foi feito com o
  job windows da PR ainda rodando (ele passou depois).
- Pacote Windows `scripts\package-windows.ps1 -Release -Version 0.9.113` na tag, `tagged_release: True`, suite Release
  638/638 (a primeira tentativa, 14h21, falhou no `ssa_qml_help_about_tests` depois de 73 s, saida perdida; o mesmo
  teste em Release passou sozinho, 51/51, e a segunda tentativa passou inteira). Zip extraido (1.742 arquivos): 0
  ocorrencias de caminho com o usuario, e-mail ou nome da maquina. Aberto numa copia do banco
  (`analytics_verify_2026-12-10\verify.ps1 -Runs 1 -Tag v0.9.113`, exe `06C677B91A4C`): A1 e B1 com `success`,
  `CheckRows 1->0->1`, 0 linhas de trava.
- Pacote Debian `scripts/package-debian.sh --release --version 0.9.113 --skip-tests` na tag, no clone WSL: `.deb`
  (1.848 arquivos) sem caminho do usuario, e-mail nem nome da maquina; o `copyright` traz o nome do autor, como na
  0.9.112.
- `gh release create v0.9.113` (Latest): instalador (122.635.561 bytes), zip (172.374.046 bytes), `.deb`
  (129.366.816 bytes) e `SHA256SUMS`; o digest de cada anexo no GitHub e igual ao hash local. Portatil local em
  `Downloads\Temp\binarios_recentes`.
- Nomes dos pacotes com o commit abreviado do git (`c37f6664`), o mesmo de Ajuda > Sobre.
- Depois do release: ramo `v0.9.114-dev` criado em `c37f6664`; `v0.9.113-dev` apagado no GitHub, no GitLab e nos
  clones Windows e WSL. Tags do clone WSL realinhadas com o GitHub (33 tags antigas da reescrita do P176; lista de
  antes em `Downloads\Temp\ssa_2026-12-18_saidas\wsl_tags_before_realign_2026-12-18.txt`). Os ramos locais `dev` e
  `master` do WSL ainda tem o historico antigo (P176) e ficaram como estavam.
