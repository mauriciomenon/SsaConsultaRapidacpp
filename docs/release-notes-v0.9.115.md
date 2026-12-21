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
