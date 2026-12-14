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

## Resultado do release 0.9.111 (2026-12-14 06h53)

- Ordem do dono: 06h26 (colou as recomendacoes A, tag e pacotes, e B) e 06h37 "release tag" (liberacao
  para publicar).
- Pacote `scripts\package-windows.ps1 -Release -Version 0.9.111` no HEAD da tag (`492fad11`),
  `tagged_release: True`, abas do SAM (Qt WebEngine) ON, SQLite 3.54.1 com FTS5 trigram, suite Release
  586/586 (0 falhas, 4 pulados habituais, 267,00 s; log em
  `Downloads\Temp\release_0.9.111_2026-12-14\package_release.txt`, fora do Git).
- Pacote aberto numa copia nova do banco real (`sqlite3 .backup` dos 4 bancos, `quick_check=ok`;
  `Downloads\Temp\analytics_verify_2026-12-10\verify.ps1 -Runs 1 -Tag v0.9.111`, exe `7883D88E4DD2`):
  cenarios A1 (sozinho) e B1 (leitor externo segurando `ssas.db`, confirmado por `database is locked`)
  com `Outcome=success`, `AnalyticsEnd=success`, `CheckRows 1->0->1` e 0 linhas de trava (barreira
  "Activity analytics unavailable" / "database is locked": passou).
- Zip extraido (1.734 arquivos): 0 ocorrencias de caminho pessoal, e-mail ou nome da maquina (as 5
  ocorrencias de "desktop-" sao textos do Qt, presentes nos mesmos arquivos da instalacao do Qt).
- Antes de publicar: `gitleaks` em `origin/master..master` (1 commit) sem vazamento; autor, committer e
  tagger humanos com e-mail noreply, sem trailer de IA.
- Publicado: `git push origin master` (`201136a9..492fad11`) e `git push origin v0.9.111` (tag
  `ae82cbf4` -> `492fad11`), conferidos iguais no GitLab (`origin`) e no GitHub (`github`).
- `gh release create v0.9.111` (`https://github.com/mauriciomenon/SsaConsultaRapidacpp/releases/tag/v0.9.111`,
  Latest): instalador (122.315.245 bytes, SHA-256 `3db52dad...192b`), zip (172.114.036 bytes, SHA-256
  `97ef9eaf...dbd6`) e `SHA256SUMS` (357.264 bytes); o digest de cada anexo no GitHub e igual ao hash
  local. Portatil local (122.377.864 bytes, SHA-256 `e84d02db...d221`) copiado para
  `Downloads\Temp\binarios_recentes`.
- Nao feito: pacote Debian local (o registro do release 0.9.110 em `ROUND_STATUS.md` tambem nao cita
  pacote Debian; Debian, macOS e arm64 retidos por decisao temporaria do dono).
