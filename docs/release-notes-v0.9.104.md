# Release notes v0.9.104

Tag `v0.9.104`, 2026-11-30. Tudo o que entrou desde a 0.9.103 (PR #12, merge `690d318`); a lista
completa esta no `CHANGELOG.md`, secao 0.9.104.

## Principais mudancas

- SAM dentro do programa (Windows amd64 e Debian amd64): os itens "no programa" do menu SAM abrem o SAM em
  abas na janela principal. Link ou formulario que abre nova janela vira aba nova; "Consulta"
  volta para a pesquisa. Download, anexo e imprimir (PDF) vao para a pasta Downloads, e cada
  arquivo salvo entra na lista `sam_saved_files.jsonl` da pasta de configuracao. Dentro do app so
  abre o endereco do SAM (https, mesmo servidor e porta); o resto vai para "Abrir no navegador". O
  app nao guarda senha, so os cookies do SAM.
- Importacao de planilha exportada do SAM: as situacoes ALE, ASL e SCC deixam de ser recusadas
  (catalogo unico de 26 situacoes).
- Linha do tempo e transicoes: hora do relatorio na entrada da situacao (inclusive nas esperas),
  intervalo quando a hora exata nao existe, tempo em cada situacao e faixa propria para a espera
  que nenhuma planilha viu. Aba "Transicoes" no painel de baixo.
- Banco menor: os valores de cada planilha passam para `ssas.import.db` (no banco medido, `ssas.db`
  cai de cerca de 1,8 GB para cerca de 385 MB depois de "Compactar DB").
- Ordem padrao da lista: as encerradas SCA, SCC, SES e STE vao todas para o fim.
- Exportar PNG/SVG em 2x com fundo claro ou escuro; nomes de arquivo com data e hora.

## Pacotes

- Windows amd64 (zip e instalador): pacote local compilado com Qt 6.12.0 e Qt WebEngine, do mesmo
  commit da tag; e o unico com as abas do SAM. Ele substitui o do CI, que usa Qt 6.12.1 (sem
  WebEngine) e por isso sai sem as abas.
- Debian amd64 (.deb): pacote local compilado no WSL com Qt 6.11.1 e Qt WebEngine (o 6.12.1 do
  Linux tambem nao tem WebEngine), do mesmo commit da tag; tem as abas do SAM. Ele substitui o .deb
  amd64 do CI, que sai sem as abas.
- Windows arm64, Debian arm64 e macOS: pacotes do CI (Qt 6.12.1), sem as abas do SAM; neles o menu
  SAM continua abrindo o navegador.

## Validacao local

- Pacote Windows local: suite Release completa e executavel aberto sobre copia do banco real
  antes de publicar (resultado no `ROUND_STATUS.md` e no handoff).
- Pacote Debian local: suite completa no WSL, inclusive o teste das abas com o WebEngine. O
  `package-debian.sh` passou a abrir o app empacotado (offscreen) antes de gerar o .deb; isso achou
  o import QML `QtCore` faltando no pacote Linux (entrou depois da 0.9.103), corrigido nesta versao.
  O pacote abriu uma copia do banco atual (104.096 SSAs) e uma do banco de agosto (98.142 SSAs,
  compatibilidade com banco antigo), e o teste das abas rodou com o processo e as bibliotecas do
  WebEngine do proprio pacote.
- Os pacotes locais (Windows e Debian) foram varridos por dados pessoais antes de publicar: o
  Windows levava um arquivo de compilacao com o caminho da pasta de build, e o binario Linux levava
  o caminho do Qt dentro da pasta do usuario (o "Kit Qt" do Sobre, agora `~/...`); os dois
  saem nesta versao.
- CI da PR #12: windows, linux, macos e Analysis verdes.
- O teste das abas com o SAM real (login, sessao de cerca de 20 min, certificado interno) ainda
  depende do dono, na rede com VPN.
