# Release notes v0.9.98

Versao de `PROJECT_VERSION` em `CMakeLists.txt`. Sem tag e sem pacote publicado ainda:
a publicacao (tag, pacotes de todos os sistemas e merge de `rev` em `master`) e o item P5
do `RECOVERY_BACKLOG.md` e so acontece com pedido explicito. A lista completa de mudancas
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

## Validacao local (Windows 11 amd64, MSVC, Qt 6.11.2)

- Suite completa Debug (`ctest -j 6`): 862/862 em `16aff16`.
- Pacote de teste Windows (script oficial `scripts/package-windows.ps1`, preset `release`,
  no clone `C:\Users\<user>\gitlab\ssa_consulta_rapida_cpp`, commit `547c7c5`): 870/870 testes
  e `--check-fts5` = SQLite 3.53.3 com FTS5 trigram. O pacote foi gerado antes da troca de
  versao e por isso se identifica como 0.9.20; o proximo build ja sai como 0.9.98.
- Busca com e sem indice num banco real de 46.087 SSAs: exportacoes identicas (SHA-256);
  CLI 619 -> 290 ms, 589 -> 240 ms, 276 -> 158 ms.
- CI GitHub (`ci` e `codeql`) verde ate `0e56b15`; commits seguintes conferidos no fim da
  rodada em `ROUND_STATUS.md`.
- Pesquisas em abas e novo Resumo (2026-11-03): suite Debug 883/884 (o unico timeout e de
  ambiente, P44); tela real por UI Automation numa copia do banco real (importacao nao muda a
  aba "Pesquisa N"; Resumo mostrou 101.283 SSAs antes e 101.439 depois, 156 novas).
- Slices de 2026-11-03 tarde (`6ebb192`..`76d978e`): analises 111/111, importacao 424/424,
  graficos QML 23/23, popup QML 44/44, janela de analises 53/53 (rodados direto, P44). Copia do
  banco real: SMIN de 79-82 para 20 solicitantes. Sem pacote novo para esses commits.
- PR GitHub #10 e MR GitLab !1 (`rev` -> `master`) abertos em 2026-11-03.

## Pacote de teste gerado (nao publicado)

Pasta: `C:\Users\<user>\gitlab\ssa_consulta_rapida_cpp\dist\windows\amd64\msvc\final\`

- Pacote `0.9.98-8b0b2314a28c` (2026-11-03), 888/888 testes Release: pesquisas em abas, novo
  Resumo, analises por setor (solicitante no setor emissor, divisao pelo prefixo do setor) e
  faixa de filtros com espaco para a barra de rolagem:
  - Instalador: `ssa_consulta_rapida_cpp-0.9.98-8b0b2314a28c-windows-amd64-msvc-installer.exe`
    (SHA-256 `55743B35...D53D`)
  - Portatil: `ssa_consulta_rapida_cpp-0.9.98-8b0b2314a28c-windows-amd64-msvc.exe`
    (SHA-256 `FB4909FD...AC6E`)
  - ZIP: `ssa_consulta_rapida_cpp-0.9.98-8b0b2314a28c-windows-amd64-msvc.zip`
    (SHA-256 `ECF615F1...2AC3`)
  - Avulso: `ssa_consulta_rapida_cpp-0.9.98-8b0b2314a28c-windows-amd64-msvc-standalone\`
- O pacote anterior (10fe95b) ficou em `dist\windows\amd64\msvc\previous\`.
- `SHA256SUMS` e `release.json` na mesma pasta.
- Atualizacao 2026-11-07: o pacote atual e o `0.9.98-6d757e826bc6` (957/957 testes Release, 5 ignorados), gerado antes de `6a7e398` (teste) e `bc71d7f` (memoria da importacao). Ele inclui as entregas das fatias 1 a 5 da importacao descritas no `CHANGELOG.md`: valores de origem guardados como chegaram, regra por campo no lote e na gravacao, STE/SCA recebendo todos os campos menos a situacao, execucao contada so por `semana_executada` e limites de XML de 200 MB.

## Limites

- Pacotes Debian e macOS ainda nao gerados nos proprios hosts com o FTS5.
- A CLI encerra antes de montar o indice de busca; na CLI a busca usa sempre o caminho
  antigo (a GUI monta o indice).
- O indice de busca ocupa cerca de 127 MB para 46 mil SSAs.
- Uma aba "Pesquisa N" com o banco inteiro (101 mil SSAs) ocupa cerca de 95 MB temporarios
  e busca em 0,5-0,6 s (Debug), contra 0,25 s na pesquisa atual; a barra de status avisa.
- Build Windows incremental perde dependencias de header quando o compilador fala portugues
  (P45); o build limpo e o pacote nao sao afetados.
- Pendencias abertas: tabela "Plano ativo" em `RECOVERY_BACKLOG.md`.
