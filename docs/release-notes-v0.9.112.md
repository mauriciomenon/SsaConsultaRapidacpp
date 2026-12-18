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

## Resultado do release 0.9.112 (2026-12-16 17h15)

- Ordem do dono: "a 112 ja deveria estar entregue!" (16h0x), "prossiga para merge e apagar branches mortos, todos"
  (16h3x) e "faca logo" (17h1x, antes do fim do job windows do CI da PR).
- Pacote `scripts\package-windows.ps1 -Release -Version 0.9.112` no HEAD da tag (`b0e15d5d`), `tagged_release: True`,
  suite Release 604/604 (0 falhas, 2 pulados habituais, 304,38 s; log em
  `Downloads\Temp\ssa_2026-12-16\package_release_0.9.112.txt`, fora do Git).
- Pacote aberto numa copia nova do banco real (`Downloads\Temp\analytics_verify_2026-12-10\verify.ps1 -Runs 1 -Tag
  v0.9.112`, exe `D0BD9EA8804A`): cenarios A1 (sozinho) e B1 (leitor externo segurando `ssas.db`, confirmado por
  `database is locked`) com `Outcome=success`, `AnalyticsEnd=success`, `CheckRows 1->0->1` e 0 linhas de trava.
- Zip extraido (1.734 arquivos): 0 ocorrencias de caminho com o usuario, e-mail ou nome da maquina.
- Merge da PR #19 pelo GitHub (`1353d3b3`, committer `GitHub <noreply@github.com>` do proprio merge da PR; autor o
  dono com e-mail noreply); `master` igual no GitLab e no GitHub. Tag `v0.9.112` (`82b156c0` -> `b0e15d5d`) igual nos
  dois. CI do `master` no conteudo do release (run 49893383211): lint, trava, linux, linux-sam-tabs, macos,
  macos-sam-tabs e windows verdes. Na PR (run 49885611771) o job macos foi cancelado na fila e os outros passaram.
- `gh release create v0.9.112` (Latest): instalador (122.405.795 bytes, SHA-256 `5ed52c11...5704`), zip
  (172.173.201 bytes, SHA-256 `8cfca301...4516`) e `SHA256SUMS` (357.284 bytes); o digest de cada anexo no GitHub e
  igual ao hash local. Portatil local (122.393.806 bytes, SHA-256 `24e0e7e4...fba3`) em
  `Downloads\Temp\binarios_recentes`.
- Ramos apagados no GitHub, no GitLab e no clone: `dev`, `interface-relatorios`, `pos-pr15`, `pos-pr17`,
  `pos-v0.9.110`, `v0.9.112-dev`; so no GitHub: `fix/remediation-9f188fb1-f82cca` e `fix/remediation-b3444167-70fb2b`
  (do robo qodo, nunca mesclados; patches em `Downloads\Temp\ramos_apagados_2026-12-16`). Ficam `master` e
  `v0.9.113-dev`.
- Nao feito: pacote Debian local (Debian, macOS e arm64 retidos por decisao temporaria do dono).
