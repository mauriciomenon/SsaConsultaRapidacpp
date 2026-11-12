# Avaliacao dos itens 18 e 19 (lista de controle D2) - 2026-11-12

Pedido do dono: avaliar, sem implementar. Analise somente leitura no branch `dev` (HEAD 352e6f8).
Legenda: [LIDO] = verificado lendo o codigo; [HIPOTESE] = deduzido, nao executado.

## 18. Virgula automatica depois de uma pausa

### Como funciona hoje [LIDO]
- Barra principal: `onTextEdited -> search.edit(text)`, Enter -> `apply()`
  (`app/desktop/qml/components/SearchAndPager.qml:109-110`). `edit()` arma um QTimer de 2000 ms que
  chama `apply()` (`src/presentation/SearchViewModel.cpp:6-8, 24-27`). `setText()` cancela o timer.
- Virgula na barra = E entre termos; espaco e literal dentro do termo. Termo vazio e descartado
  (`src/query/SearchParser.cpp:55-64`): virgula final nao muda a consulta.
- Escape `\,` e `\\`: `src/domain/TextFilterToken.cpp:16-19, 79-92`.
- Filtro por coluna: virgula = OU (`docs/contracts/query-contract.md:42`); aplica so com Enter ou
  "Aplicar", sem timer (`ColumnFilterRow.qml:40-43, 54-60`).
- Cards avancados de texto: sem digitacao livre de expressao; valor vem de combo/popup ja escapado.
- Desfazer compara o texto bruto da busca (`src/presentation/BrowseOrchestrator.cpp:225-229`).

### Onde poderia entrar
- So na barra principal. No filtro por coluna, nao: la virgula e OU e valores reais tem virgula
  ("CAIXA DE VEDACAO, FILTRO"). Nos cards avancados nao se aplica.

### Riscos (barra principal)
a) Duas acoes na mesma pausa: via `edit()` rearma o timer (~4 s); via `setText()` cancela o
   auto-aplicar. Precisa de caminho proprio. [LIDO]
b) Desfazer: "abc" e "abc, " sao textos diferentes e a mesma consulta; cada virgula automatica vira
   entrada inutil no historico de 10 niveis e grava preferencias de novo. [LIDO]
c) Quem digita devagar: pausa no meio de "CAIXA DE VEDACAO" vira "CAIXA, DE VEDACAO" (E de dois
   termos), sem pedido do usuario. Risco principal.
d) Valores com virgula: mais um separador invisivel na regra.
e) Colar: acrescenta ", " no fim; ruim para copiar de volta e para o historico.
f) Cursor no meio do texto: inserir no cursor quebra a palavra; no fim nao corresponde a edicao.
g) IME/acentos (tecla morta): mexer no texto cancela a composicao; `^` e `~` sao prefixos de modo
   (`SearchParser.cpp:26-36`). [HIPOTESE, nao testado em ABNT2]
h) Prefixos `!`, `=`, `^`, `$`: pausa logo depois gera termo vazio e o seguinte perde o prefixo.
i) Texto visivel muda sozinho; a etiqueta "Busca: '...'" do resumo mostra a virgula.

### Pros e contras
- Pros: uma tecla a menos para varios termos curtos; aproxima a barra de um campo de tags.
- Contras: muda o sentido da busca sem acao do usuario (c, f, g); dois automatismos na mesma pausa;
  polui desfazer e preferencias; ganho pequeno (o auto-aplicar de 2 s ja tirou o Enter).

### Alternativas
- A1. Etiqueta por termo no resumo (contem / comeca / igual / exclui), com o mesmo parser. Nao
  mexe no texto. Ponto de entrada: `FilterSummaryBar.qml:127-134` + SearchParser.
- A2. Tab (ou `;`) fecha o termo inserindo ", ". Custo: Tab hoje navega o foco.
- A3. Barra com chips/tokens. Componente novo; mexe em layout, foco, colar, desfazer e testes.
- A4. Virgula automatica como preferencia desligada por padrao, so com cursor no fim e fora de IME.

### Recomendacao
Nao implementar a virgula por tempo. Fazer A1. A2 so se o dono sentir falta depois.
Opcoes: (a) nada; (b) A1 (recomendada); (c) A1 + A2; (d) A3 em slice proprio; (e) A4.

## 19. Inconsistencias dos filtros nas macros

### O que sao [LIDO]
`src/presentation/AdvancedMacroFilterViewModel.cpp:128-135`:
- "Baixar" (`ssas_para_baixar`): grava situacao = "!SCA,!SCC,!SES,!STE"
  (`src/domain/ColumnCatalog.cpp:57`) e derivacao = "closed". Contrato DEC-02 em
  `tests/smoke/FilterPanelSmokeTest.cpp:363-445, 447-530`.
- "SSA Executadas Setor", "SSA Executadas Divisao", "Exibir o grafico": relatorio do mes vigente a
  partir do painel (`AdvancedMacroFilterViewModel.cpp:101-116`, `src/query/SqlQueryBuilder.cpp:340-382`).

### Inconsistencias (ordem de gravidade)
- M1 ALTA: o relatorio de executadas apaga a metade "situacao" do Baixar mas mantem a "derivacao"
  (`SqlQueryBuilder.cpp:351-356`; `AdvancedFilterSqlCompiler.cpp:198-224`). Baixar -> Executadas
  Setor conta so STE/SES que sejam maes com todas as filhas encerradas: quase vazio, com "Nenhuma
  SSA baixada no mes vigente para o recorte atual". Numero errado sem aviso. Correcao minima: no
  mesmo bloco, zerar tambem `derivationMode` (so quando ClosedDerived ou sempre: decidir) + teste
  novo. [SQL LIDO; numero HIPOTESE]
- M2 MEDIA: o relatorio ignora a busca geral (`reportRequestFromState` nao preenche `searchText`,
  `AdvancedMacroFilterViewModel.cpp:101-116`; a grade preenche em `BrowseQueryState.cpp:177`).
  Busca "TRAFO" + macro: grade so TRAFO, relatorio conta tudo, texto diz "recorte atual".
- M3 MEDIA: o relatorio troca a faixa de execucao do usuario pelo mes vigente
  (`AdvancedMacroFilterViewModel.cpp:110-113`, `SqlQueryBuilder.cpp:346-350`), mas a etiqueta
  "execucao:AAAASS-AAAASS" continua no resumo. Ligado ao P75.
- M4 MEDIA: o estado da macro fica fora de limpar, desfazer, preferencias, filtro salvo e aba
  congelada (`selectedMacro_` so no view model; `refreshFromState()` vazio). Baixar -> Limpar tudo:
  filtros somem e o combo segue em Baixar. Correcao: derivar "Baixar ativo" do estado em
  `refreshFromState()`, sem preferencia nova.
- M5 MEDIA: o "x" da macro nao limpa os filtros que o Baixar gravou (`AdvancedMacroFilterCard.qml:138-141`;
  `AdvancedMacroFilterViewModel.cpp:177-182`). Nos outros cards o "x" remove o filtro.
- M6 BAIXA: Baixar usa "!COD" (nao contem) e o resto do painel "!=COD" (diferente exato). Mesma
  consulta hoje (codigos de 3 letras), texto diferente e entrada extra no desfazer. Correcao muda a
  string fixada em `FilterPanelSmokeTest.cpp:443`: so com aprovacao do dono.
- M7 BAIXA: tres formas de comparar situacao: com TRIM no membro "executada"
  (`ActivityAnalyticsSqlBuilder.cpp:102-105`) e sem TRIM no Baixar e na caixa SCA/SES/STE
  (`AdvancedFilterSqlCompiler.cpp:184-187`, `TextFilterSqlCompiler.cpp:281-283`). Conferir no banco
  real se existe situacao com espaco.
- M8 BAIXA-MEDIA: o relatorio nao acompanha mudanca de filtro e nao marca desatualizado.
- M9 BAIXA: o combo mostra a chave interna "ssas_para_baixar" (`AdvancedMacroFilterCard.qml:118`).

### Consistente (conferido) [LIDO]
Maiusculas/minusculas e NULL no Baixar; Baixar soma em E com coluna e avancados; resumo
"Exc: SCA, SCC, SES, STE" + "derivadas encerradas"; macro roda no buffer da aba congelada (execucao
do SQL de analytics ali: HIPOTESE, sem teste).

### Recomendacao
Corrigir M1 primeiro; depois M4+M5 juntos (macro derivada do estado); decidir a regra de M2/M3 antes
de codar; M6 depende de liberar a assercao; M7 pede um SELECT de conferencia.
Opcoes: (a) so M1; (b) M1 + M4 + M5 + M9 sem mudar regra (recomendada); (c) (b) + decidir M2/M3;
(d) (c) + M6 e M7; (e) registrar no backlog e nao mexer agora.

Nao feito: nada compilado ou executado; M1, M7 e o IME do item 18 sao hipotese ate rodar; o app
Python e o writer de importacao (TRIM de situacao) nao foram lidos; combo nao visto na tela.
