# Release notes v0.9.121

Tag `v0.9.121`, 2026-12-28. Um conserto na lista dos cartoes de etapa e textos de ajuda em dia com os menus. A lista
completa esta no `CHANGELOG.md`, secao 0.9.121.

Pacotes: Windows 11 amd64 e arm64 (instalador e zip), Debian amd64 e arm64, macOS arm64 e Intel (dmg e zip), Arch amd64
(pacman) e FreeBSD 15 amd64 (pkg). Arch e FreeBSD usam o Qt do sistema. No FreeBSD as abas do SAM nao vao dentro do
programa: o SAM abre no navegador.

## Principais mudancas

- Cartoes de etapa, lista de SSAs: uma descricao com quebra de linha aparece inteira numa linha so, com "..." no fim quando
  nao cabe. Antes ela ficava torta na linha e passava da borda direita.
- Ajuda, guia de instalacao e README: os menus e as abas das Preferencias tem os nomes de hoje, e o guia diz como instalar
  os pacotes do Arch e do FreeBSD.
