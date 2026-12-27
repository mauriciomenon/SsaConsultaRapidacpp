# Release notes v0.9.120

Tag `v0.9.120`, 2026-12-27. Consertos de tela da 0.9.119 e pacotes para todos os sistemas. A lista completa esta no
`CHANGELOG.md`, secao 0.9.120.

Pacotes: Windows 11 amd64 e arm64 (instalador e zip), Debian amd64 e arm64, macOS arm64 e Intel (dmg e zip), Arch amd64
(pacman) e FreeBSD 15 amd64 (pkg). Arch e FreeBSD usam o Qt do sistema. No FreeBSD as abas do SAM nao vao dentro do
programa: o SAM abre no navegador.

## Principais mudancas

- Preferencias > Outros, "Substituir relacoes...": a janela de confirmacao abre do tamanho do seu conteudo. Na 0.9.119
  ela abria pequena, com a lista e os botoes para fora da borda; da 0.9.113 a 0.9.118 ela podia travar o programa.
- Caixa de relacoes dos detalhes: os botoes ficam em duas linhas, com as setas e o numero da relacao na de baixo; sobra
  mais largura para as SSAs. Com a caixa recolhida, tudo volta para uma linha.
- Caixa de relacoes dos detalhes: a palavra "Origem" ou "Relac." deixa de encostar no numero da SSA quando a situacao
  nao e conhecida.
