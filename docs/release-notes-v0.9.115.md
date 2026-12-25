# Release notes v0.9.115

Tag `v0.9.115`, 2026-12-21. Release da `master` depois do merge do branch `v0.9.115-dev` (PR #24). A lista completa
esta no `CHANGELOG.md`, secao 0.9.115.

Pacotes: Windows 11 amd64 (instalador e zip) e Debian amd64, feitos e conferidos localmente antes de publicar.

## Principais mudancas

- Tabela de SSAs: segue a opcao "Tamanho da fonte" das Preferencias; a fonte ganhou o passo "Muito grande".
- Preferencias > Aparencia: renomear e apagar um tema seu; altura da faixa de baixo ("Segue a janela" ou fixa em px).
- Preferencias > Tabela: "Ordenar por" e "Ordem", a mesma ordenacao do clique no titulo da coluna.
- Ao fechar o programa: a falha da gravacao final das preferencias pergunta "Tentar de novo" ou "Fechar sem gravar";
  um processo de busca do SAM que acabou de abrir e encerrado na hora (P198).
- Testes: as esperas de carga do QML nos testes de tela seguem a velocidade medida (P194); um teste de tela que
  desiste da carga mostra o erro em vez de falhar adiante sem causa.

## Validacao

- O resultado do CI e o dos pacotes locais entram numa secao "Resultado do release 0.9.115" acrescentada a este
  arquivo; se ela nao existir, o release nao foi concluido.

## Resultado do release 0.9.115 (2026-12-21 05h50)

- Ordem do dono (03h3x): "quero fechar esse release e criar o branch 116 dev mas sem comecar"; 04h3x: "quando puder
  finalize branch".
- Local antes da PR (dev, Windows): suite completa 641/641 com a primeira versao do P198; versao final:
  `ssa_qt_sam_refresh_tests` 10/10 e nivel rapido 634/634; `ssa_qml_advanced_popup_tests` 20/20 sem fator e 10/10
  com todos os processadores ocupados (P194). O Codex (so leitura) revisou o P198 tres vezes; o que ele achou foi
  aplicado (notas no P198 do backlog).
- PR #24, CI do `8206a614`: todos verdes (windows 1h02m) menos "DeepSource: C & C++" (apontamentos antigos, P175).
  codereviewbot LGTM duas vezes; os comentarios do cubic de 2026-12-19 ja tinham resposta.
- Merge pelo GitHub com commit de merge (o repositorio nao aceita squash): `36c5b848`, mesma arvore do `8206a614`.
  `master` e tag `v0.9.115` (`53bafac0` -> `36c5b848`) iguais no GitHub e no GitLab. CI do `master` no commit da tag:
  lint, trava, linux, linux-sam-tabs, macos e macos-sam-tabs verdes; windows ainda rodando quando o release foi
  publicado (o da PR, mesma arvore, passou).
- Pacote Windows `scripts\package-windows.ps1 -Release -Version 0.9.115` na tag, `tagged_release: True`, suite
  Release 641/641 (2 pulados de sempre no Windows: `/dev/full` e a captura com o arquivo travado). Zip extraido
  (1.742 arquivos), instalador e portatil: 0 ocorrencias de caminho com o usuario, e-mail ou nome da maquina. Aberto
  numa copia do banco (`analytics_verify_2026-12-10\verify.ps1 -Runs 1 -Tag v0.9.115`, exe `E4A5D77B3EC0`): A1 e B1
  com `success`, `CheckRows 1->0->1`, 0 linhas de trava.
- Pacote Debian `scripts/package-debian.sh --release --version 0.9.115 --skip-tests` na tag, no clone WSL, com
  `QT_DIR=$HOME/6.12.1/gcc_64`: a primeira tentativa parou em "Qt 6.12.1 ... was not detected" porque o script so
  procura `~/Qt/*/gcc_64`. `.deb` (1.848 arquivos) sem caminho do usuario, e-mail nem nome da maquina; hash igual no
  WSL e no Windows.
- `gh release create v0.9.115` (Latest): instalador (122.556.882 bytes), zip (172.401.172 bytes), `.deb`
  (129.373.904 bytes) e `SHA256SUMS`; o digest de cada anexo no GitHub e igual ao hash local. Portatil local em
  `Downloads\Temp\binarios_recentes` (SHA-256 `752477BB94DA61E8...`).
- Observacao: no clone WSL a referencia `origin/master` estava parada desde 2026-11-14 em `56c03c5e`, fora da
  historia da `master` atual (1.204 commits que ela nao tem). A `master` do GitLab foi trocada antes desta sessao;
  antes do push do release ela estava em `15cea080`, igual a do GitHub.
