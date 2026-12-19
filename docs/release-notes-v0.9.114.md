# Release notes v0.9.114

Tag `v0.9.114`, 2026-12-18. Release urgente da `master` depois do merge do branch `v0.9.114-dev`. A lista completa
esta no `CHANGELOG.md`, secao 0.9.114.

Pacotes: Windows 11 amd64 (instalador e zip) e Debian amd64, feitos e conferidos localmente antes de publicar.

## Principais mudancas

- Lista de SSAs: arrastar a borda do titulo muda a largura da coluna certa; ordenar pelo titulo, "Ajustar largura" e
  trocar a ordem pelo titulo tambem agem na coluna clicada (antes agiam sempre na primeira coluna).
- Lista de SSAs: com a barra de rolagem no fim, a borda da ultima coluna fica ao alcance do mouse.
- Largura padrao das 69 colunas fora das 15 iniciais medida pelos dados reais e pelo titulo (80 a 360 px); a largura
  salva igual ao padrao antigo passa ao padrao novo.

## Validacao

- O resultado do CI e o dos pacotes locais entram numa secao "Resultado do release 0.9.114" acrescentada a este
  arquivo; se ela nao existir, o release nao foi concluido.

## Resultado do release 0.9.114 (2026-12-18 22h20)

- Ordem do dono (19h0x): "tem que sair um 114 urgente com a correcao de mais um erro nas colunas".
- Local antes da PR (dev, Windows): suite rapida 632/632 e os 7 testes lentos de tela 7/7; tst_SsaTableHeader 12/12.
- PR #23: o revisor cubic pediu "Ajustar largura" e troca de ordem por arraste numa coluna depois da primeira;
  testes novos em `00c699ff` (falham com o defeito antigo: ajuste em `c0` em vez de `c2`, troca saindo da coluna 0),
  respondido e resolvido na PR. CI do `00c699ff`: todos verdes menos "DeepSource: C & C++" (falhou tambem em
  `baf62048`; o motivo so aparece no painel do DeepSource, nao lido). amazon-q e codereviewbot sem defeito.
- Merge pelo GitHub (`15cea080`, mesma arvore do `00c699ff`); `master` e tag `v0.9.114` (`84d48b72` -> `15cea080`)
  iguais no GitHub e no GitLab. CI do `master` no commit da tag: lint, trava, linux, linux-sam-tabs, macos e
  macos-sam-tabs verdes; windows ainda rodando quando o release foi publicado (o da PR, mesma arvore, passou).
  Nota 2026-12-18 23h20: esse job windows falhou na primeira tentativa (run 50418950685): `ssa_qml_frozen_search_tests`
  esgotou o tempo aos 347 s (base 210 s x fator 1,65 medido no inicio) no slot novo de ordenar pelo titulo; os 3 slots
  novos do titulo abriam uma janela principal cada. Rodado de novo (`gh run rerun --failed`): verde, frozen_search
  236,89 s com fator 1,29. Nas PRs o mesmo teste levou 238 s e 248 s (fator 1,31 e 1,32). Correcao no `v0.9.115-dev`
  (dono "sim"): os 3 slots usam uma janela so.
- Pacote Windows `scripts\package-windows.ps1 -Release -Version 0.9.114` na tag, `tagged_release: True`, suite Release
  639/639 (1 pulado, o mesmo de sempre). A pasta Release deixada pelo agente da lentidao foi apagada antes. Zip
  extraido (1.742 arquivos): 0 ocorrencias de caminho com o usuario, e-mail ou nome da maquina. Aberto numa copia do
  banco (`analytics_verify_2026-12-10\verify.ps1 -Runs 1 -Tag v0.9.114`, exe `22E84C2549B3`): A1 e B1 com `success`,
  `CheckRows 1->0->1`, 0 linhas de trava.
- Pacote Debian `scripts/package-debian.sh --release --version 0.9.114 --skip-tests` na tag, no clone WSL: `.deb`
  (1.848 arquivos) sem caminho do usuario, e-mail nem nome da maquina.
- `gh release create v0.9.114` (Latest): instalador (122.549.429 bytes), zip (172.378.706 bytes), `.deb`
  (129.385.592 bytes) e `SHA256SUMS`; o digest de cada anexo no GitHub e igual ao hash local. Portatil local em
  `Downloads\Temp\binarios_recentes`.
