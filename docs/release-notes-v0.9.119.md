# Release notes v0.9.119

Tag `v0.9.119`, 2026-12-26. Lote de consertos pequenos, no mesmo dia da 0.9.118. A lista completa esta no
`CHANGELOG.md`, secao 0.9.119.

Pacotes: Windows 11 amd64 (instalador e zip) e Debian amd64, feitos e conferidos localmente antes de publicar.

## Principais mudancas

- Preferencias > Outros, "Substituir relacoes...": a janela de confirmacao deixa de travar o programa quando a
  lista de pares precisa encolher para caber (janela baixa, letra grande ou muitos tipos de relacao).
- Trocar de banco: quando a pasta do banco nao responde (rede fora do ar, sem permissao ou pasta removida), o aviso diz
  isso; antes dizia que o arquivo nao existia.
- Diagrama de derivadas e de transicoes: "Salvar PNG" completa o ".png" quando o nome digitado nao tem.
- Tabela principal: a dica com o nome da coluna sai da tela enquanto o menu do titulo esta aberto.
- Caixa de relacoes dos detalhes: nenhuma letra menor que 11 px, e as tres linhas das SSAs "Origem" e "Relac." cabem
  dentro da borda no tamanho de letra normal.
- Tres telas deixam de mostrar a barra de rolagem quando tudo cabe: calendario da analise customizada, Preferencias >
  Analises e a confirmacao de "Substituir relacoes".
- Importar derivadas: CSV, TXT ou TSV maior que 128 MB e recusado antes de ser lido, o mesmo limite das planilhas.
