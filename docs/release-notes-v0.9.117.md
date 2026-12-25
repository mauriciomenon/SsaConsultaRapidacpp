# Release notes v0.9.117

Tag `v0.9.117`, 2026-12-25. Versao pequena, no mesmo dia da 0.9.116. A lista completa esta no `CHANGELOG.md`, secao
0.9.117.

Pacotes: Windows 11 amd64 (instalador e zip) e Debian amd64, feitos e conferidos localmente antes de publicar.

## Principais mudancas

- Importacao de arquivos, janela de resultado: a barra de rolagem some na hora quando todas as linhas cabem; antes ela
  cobria por um instante os numeros da ultima coluna.
- FreeBSD 15.1 amd64: o programa compila a partir do codigo-fonte com o Qt e o SQLite do `pkg`. Nao ha pacote pronto, e
  as abas do SAM ficam de fora quando o Qt instalado nao tem o WebEngine (o SAM abre no navegador).
