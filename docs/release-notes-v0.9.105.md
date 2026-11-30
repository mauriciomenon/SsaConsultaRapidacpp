# Release notes v0.9.105

Tag `v0.9.105`, 2026-11-30. Correcoes da auditoria externa (agy) da PR #12, conferida item a item
no codigo antes de corrigir, mais zoom e lista de downloads nas abas do SAM. A lista completa esta
no `CHANGELOG.md`, secao 0.9.105.

## Novo

- Abas do SAM: zoom ("-", "+", o percentual volta a 100%; Ctrl++, Ctrl+- e Ctrl+0).
- Abas do SAM: "Downloads (n)" lista os downloads e PDFs da sessao. Nada abre sozinho; "Abrir"
  abre so quando clicado e nunca um programa, instalador ou script (para eles so "Abrir pasta").

## Correcoes principais

- Linha do tempo: hora de entrada da segunda situacao do mesmo minuto, ordem com a situacao
  encerrada por ultimo, esperas sobrepostas ou repetidas como faixas proprias, "Desde" igual ao fim
  da espera anterior, horas fora da faixa recusadas.
- Configuracao inicial de dados que falha desfaz o que fez na pasta de dados.
- Compactar DB e `--reset-db` compactam tambem `ssas.import.db` e `ssas.analytics.db`.
- Importacao da planilha do SAM aceita situacao com acentos ou espacos diferentes e setor em
  minusculas.
- Numero da SSA com uma regra so (9 digitos).
- Preferencias com duas janelas: mudancas dentro dos grupos (larguras, filtros) mantidas, com
  trava de arquivo; arquivo ilegivel nao e sobrescrito.
- Abas do SAM: recusa na aba que pediu, erro por aba, caminho do PDF com a barra do sistema,
  fechar o programa espera o arquivo em gravacao, janela de aviso em falha.
- CLI: coluna desconhecida em `--columns`/`--sort` sai com codigo 2.
- Pacotes: o Windows confere os arquivos do WebEngine e abre o programa empacotado antes de
  publicar; o Arch leva as pastas do WebEngine.
- Revisao externa antes da tag (mesmo dia): uma pasta abre com qualquer nome; o `:` so e
  bloqueado no Windows; mais tipos do Windows que executam ou montam (dll, iso, vhd, cab e outros)
  e, no Linux, arquivo com permissao de execucao nunca abrem; a configuracao que falha devolve
  tambem o `ssas.db` que nao era SQLite e nao mostra caminhos na mensagem; na linha do tempo a
  situacao aberta sem "Desde" continua primeiro no instante (como ate a 0.9.104) e so a encerrada
  vai para o fim.

## Pacotes

- Como na 0.9.104: Windows amd64 (zip e instalador) e Debian amd64 (.deb) sao os pacotes locais,
  com as abas do SAM (Qt 6.12.0 + WebEngine no Windows, Qt 6.11.1 + WebEngine no Debian), no lugar
  dos do CI. Windows arm64, Debian arm64 e macOS sao do CI, sem as abas.
- O CI ganhou um job Linux com Qt WebEngine que compila as abas e roda os testes delas.

## Validacao local

- Suite dev Windows: 503 testes, 499 passaram e 4 pulados (os mesmos da 0.9.104). Suite Linux
  (WSL, abas ligadas): 512/512. Nenhum teste da 0.9.104 sumiu; 24 testes Catch2 novos, alem dos
  novos de QML e QtTest das abas.
- Prova de falha: os testes novos da ordem da linha do tempo, da protecao das preferencias e da
  regra de executaveis ficaram vermelhos com o codigo sabotado e verdes de volta.
- Pacotes locais abertos sobre copia do banco real e varridos por dados pessoais antes de
  publicar (resultado no `ROUND_STATUS.md` e no handoff).
