# Release notes v0.9.98

Versao de `PROJECT_VERSION` em `CMakeLists.txt`, sem pacote publicado. A lista completa de mudancas
para o usuario esta no `CHANGELOG.md`, secao 0.9.98.

## Entregas desde 0.9.20

- Banco identico ao do app Python: o mesmo schema, as mesmas linhas e os mesmos valores em
  todas as tabelas (inclusive `ssa_event_records` e as tabelas de derivadas). Comparado
  byte a byte com `dump_db2` nas 40 e nas 437 planilhas reais e nas planilhas de borda.
- Fidelidade do banco (decisoes do usuario, iguais nos dois apps):
  - uma linha invalida nao recusa mais a planilha; so cai a linha sem numero de SSA valido;
  - campo invalido (data, semana, numero) fica vazio, com o texto original em
    `valores_originais`;
  - a data de cadastro nao e mais copiada de outras colunas;
  - so a celula vazia vira vazio; `-`, `N/A`, `NULL`, `nan` digitados ficam como texto,
    inclusive nos rotulos de derivadas;
  - celula de erro do Excel (`#N/A`, `#REF!`) fica gravada como o texto do erro;
  - planilha identica a uma ja arquivada com o mesmo nome sai de `docs_entrada` sem virar
    `nome__1`.
- Logs por planilha, no mesmo formato do Python, com a aba e a linha de cada linha
  descartada e de cada campo invalido.
- Reescaneamento completo: o resumo conta como novas so as SSAs que nao existiam antes.
- Busca geral mais rapida com indice FTS5 (`<banco>.search.db`, descartavel). Resultados
  identicos aos de antes; o SQLite com FTS5 vai em todos os pacotes (Windows, Debian,
  macOS) e o empacotamento falha sem ele.
- Graficos de atividade num arquivo proprio (`<banco>.analytics.db`); a configuracao
  inicial "Importar banco" leva junto esse historico.
- Importacao mais segura: planilha alterada depois de lida nao e arquivada; uma pasta
  `processadas` trocada por atalho (junction) nao leva arquivos para fora da pasta de
  entrada; cada planilha e lida uma unica vez.
- Atualizacao SAM: sem falso "falha ao encerrar" em maquina lenta.
- Janela de importacao propria e nao modal, com relatorio por arquivo em tabela. O Resumo
  termina com os numeros principais: Total de SSAs, SSAs atualizadas, SSAs novas, SSAs no
  banco antes e depois, e Tempo total. O botao Ajuda explica cada campo.
- Pesquisas em abas: Arquivo > Abrir pesquisa em nova aba guarda o resultado aplicado numa
  aba "Pesquisa N" que nao muda com importacoes; dentro dela os filtros so reduzem.
- Erros inesperados em consultas, relatorios, exportacao e preferencias nao fecham o programa.
- Analises por setor: o solicitante fica no setor emissor (na SMIN, 20 solicitantes em vez de
  81) e a divisao vem do prefixo do setor com qualquer numero (IEEx = SMIN, MELx = SMME,
  IEQx = SMIE, ILAx = SMIL, MEGx = SMMG e as demais areas do Relatorio de Membros de Setores
  do SAM). Na primeira abertura o historico de estoque antigo (solicitante pelo setor executor)
  e descartado e recomeca na semana atual; a janela de alerta configurada e mantida.
- Analise customizada: os presets voltam a so preencher a selecao; o grafico e gerado no botao.
- Graficos: etiqueta de valor e de pessoa so aparecem quando cabem na barra (sem sobreposicao).
- Significado das siglas de situacao (STE - Servico Terminado) no mouse over, no foco do teclado
  e no leitor de tela, nos botoes rapidos e na coluna Situacao.
  Correcao (2026-11-09): na coluna Situacao as celulas nao recebem foco do teclado; ali o
  significado sai no mouse over e no leitor de tela. O foco do teclado vale para os botoes rapidos.
- Importacao: aviso, sem erro, de setor fora do cadastro SAM (ex. IEE5); log de linha descartada
  sem numero e sem descricao tambem em abas de eventos, como o Python.

## Limites

- Pacotes Debian e macOS ainda nao gerados nos proprios hosts com o FTS5.
- A CLI encerra antes de montar o indice de busca; na CLI a busca usa sempre o caminho
  antigo (a GUI monta o indice).
- O indice de busca ocupa cerca de 127 MB para 46 mil SSAs.
- Uma aba "Pesquisa N" com o banco inteiro (101 mil SSAs) ocupa cerca de 95 MB temporarios
  e busca em 0,5-0,6 s (Debug), contra 0,25 s na pesquisa atual; a barra de status avisa.
- Build Windows incremental perde dependencias de header quando o compilador fala portugues
  (P45); o build limpo e o pacote nao sao afetados.
