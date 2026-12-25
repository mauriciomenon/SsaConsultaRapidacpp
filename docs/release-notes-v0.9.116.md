# Release notes v0.9.116

Tag `v0.9.116`, 2026-12-25. Release da `master` depois do merge do branch `v0.9.116-dev` (PR #25). A lista completa
esta no `CHANGELOG.md`, secao 0.9.116.

Pacotes: Windows 11 amd64 (instalador e zip) e Debian amd64, feitos e conferidos localmente antes de publicar.

## Principais mudancas

- Importacao de arquivos, janela de resultado: uma planilha que nao e de SSA aparece como "Ignorado" e fica fora de
  "Erros e avisos"; uma planilha grande que nao e de SSA deixa de ser lida ate o fim. A importacao que gravou parte dos
  arquivos e falhou em outros termina como "Importacao parcial concluida", com o numero dos que falharam. O aviso de
  SSA aberta mais nova que STE/SCA diz a SSA, a situacao, os dois arquivos e a situacao que vale no fim, e conta cada
  SSA uma vez (P204).
- Importacao e manutencao do banco: cancelar no meio de uma gravacao aparece como cancelamento; "Compactar banco"
  cancelado, ou que falhou, aparece assim.
- Primeira configuracao de dados: para com um aviso quando a pasta ainda tem o `ssas.db-journal` ou o `ssas.db-wal` de
  um banco retirado a mao; um `ssas.db` sem permissao de leitura e recusado com um aviso.
- Preferencias: um arquivo de preferencias com mais de 1 MiB e guardado ao lado e o programa abre com as opcoes
  padrao; "Recuperar de arquivo" traz tambem os temas seus que estao no arquivo.
- Abas do SAM: a aba aberta por um link que abre janela nova carrega tambem com o computador ocupado (P202); o nome da
  aba "Consulta" usa a cor e o tamanho de letra do tema (P207).
- Abrir pasta ou arquivo: a tela nao trava mais enquanto uma pasta de rede demora a responder.
- Mensagens de tela em portugues, com o motivo tecnico so no log; o log guarda o motivo quando a janela principal nao
  abre e quando um arquivo exportado nao e gravado.
- Filtros avancados: a macro "Precisa de acao" refaz a busca na hora. Tabela principal: um clique na borda de um
  titulo, sem arrastar, nao muda a largura. Analises: o campo de semana vai ate a ultima semana do ano escolhido.
- Cores do tema nos botoes que seguiam as cores do Windows ("Cancelar" da barra de estado, "Fechar" de Sobre e de
  Ajuda, "Abrir" e "Abrir pasta" dos downloads do SAM, "..." dos filtros salvos e o "x" das abas do SAM).
- Revisao de codigo de 2026-12-23 e 2026-12-24 (P200): regra escrita mais de uma vez num lugar so, numero solto como
  constante com nome, codigo sem chamador removido.
- Testes: o limite de 60 s dos testes de tela do script segue a velocidade medida da maquina, e o nivel rapido mede
  (P194); quatro testes cortados da atualizacao do SAM voltaram (P198).

## Validacao

- O resultado do CI e o dos pacotes locais entram numa secao "Resultado do release 0.9.116" acrescentada a este
  arquivo; se ela nao existir, o release nao foi concluido.
