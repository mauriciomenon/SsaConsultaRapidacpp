# Release notes v0.9.111

Tag `v0.9.111`, 2026-12-14. Release da `master` depois do merge do branch `pos-v0.9.110` (PR #18,
merge `201136a9`): temas do usuario que esta versao nao le ficam no arquivo e sao avisados, "Recuperar
de arquivo" aceita esses temas, menus e calendario presos a janela, letras do Linux e do macOS na
analise personalizada e nas Preferencias, e mais registro no log da busca e da trava do banco. A
lista completa esta no `CHANGELOG.md`, secao 0.9.111.

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de
publicar. Debian, macOS e arm64 ficam para depois, por decisao temporaria do dono (as plataformas
continuam mantidas no codigo, nos scripts e no CI).

## Correcoes principais

- Linux e macOS: na analise personalizada a linha das semanas ISO fica numa linha so, e o topo da
  aba Detalhes das Preferencias cabe na janela de 800 px com as letras do Linux. No Windows a tela
  nao muda.
- Os menus "Filtros", "Mais filtros salvos" e o do cabecalho da tabela abrem presos a janela, e o
  calendario das Analises nunca fica mais alto que a janela; ele se reposiciona quando a janela muda
  de tamanho com ele aberto.
- Temas do usuario: um tema que esta versao nao consegue ler nao some mais do arquivo de preferencias
  no proximo salvamento, e o aviso de inicio diz qual tema ficou de fora. Editar um tema lido so em
  parte nao apaga as cores que esta versao nao le. "Recuperar de arquivo" com um tema nao lido aplica
  o resto do arquivo e diz qual tema ficou de fora.
- Registro: quando a busca geral volta do indice para a busca simples, cada motivo novo vai para o
  log (antes so o primeiro da sessao); a trava de escrita do banco registra quando nao consegue
  resolver o caminho do arquivo.

## Validacao

- CI da PR #18 no conteudo deste release (`d6a59177`, run 49200605304): linux, macos, windows,
  linux-sam-tabs e macos-sam-tabs verdes.
- O resultado do pacote local (suite Release, abertura na copia do banco nos cenarios A e B, varredura
  do zip e SHA-256) entra numa secao "Resultado do release 0.9.111" acrescentada a este arquivo no
  branch `v0.9.112-dev`; se ela nao existir, o release nao foi concluido.
