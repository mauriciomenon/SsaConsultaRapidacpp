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
