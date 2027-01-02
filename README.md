# SSA Consulta Rapida

Programa de mesa para consultar as SSAs (solicitacoes de servico de manutencao) exportadas do
SAM. Ele le as planilhas de SSA, guarda tudo num banco local e permite pesquisar, filtrar,
comparar e analisar as SSAs sem abrir o SAM.

Instalacao: veja [docs/instalacao.txt](docs/instalacao.txt) (tambem em Ajuda > Guia de
instalacao dentro do programa).

## Tela principal

- Barra de busca geral no topo, tabela de SSAs no centro, detalhes da SSA selecionada ao lado e
  filtros na parte de baixo.
- A lista abre pelo numero da SSA, da mais nova para a mais antiga, com as encerradas (SCA, SCC,
  SES e STE) no fim.
- Duplo clique numa SSA abre a janela de detalhes, com o diagrama das SSAs derivadas e a linha
  do tempo da SSA.
- A janela de detalhes tem as abas Detalhes, Linha do tempo e Transicoes (cada mudanca de
  situacao da SSA num diagrama, com Copiar e PNG). A entrada numa situacao usa a hora do
  relatorio ("Tempo Total / Desde") quando ela e coerente, senao a data da primeira planilha;
  cada hora diz de onde veio. Sem a hora do relatorio, a tela mostra o intervalo que as planilhas
  provam ("entre 16/11/2026 14:28 e 16/11/2026 17:11", ou "ate ..." na primeira situacao) e o
  tempo aproximado com "~"; cada situacao da linha do tempo diz quanto tempo a SSA ficou nela.
  As esperas (AAT, AMP, AIM...) usam tambem o inicio do desvio, parcial ou espera ainda aberto.
- Exportar (PNG, SVG, CSV, filtros) sugere em Documentos um nome com data e hora, para nao
  sobrescrever uma exportacao anterior.
- Clique simples no numero da SSA copia o numero; duplo clique no numero abre a SSA no SAM;
  clique em "derivada de" vai para a SSA de origem; clique na quantidade de derivadas abre a
  janela de detalhes.
- Parar o mouse sobre a situacao mostra a descricao do codigo.
- Botao direito numa celula da tabela: filtrar igual a ou diferente desse valor.
- Varias pesquisas podem ficar abertas em abas (Arquivo > abrir a pesquisa atual em nova aba).
- SAM dentro do programa (Windows, Linux e macOS; no FreeBSD o SAM abre no navegador): menu SAM >
  "Abrir SAM no programa" ou "Abrir SSA selecionada no programa" abre o SAM numa aba da janela
  principal, ao lado da aba "Consulta". Link que abriria nova janela vira aba nova. Dentro do
  programa so abre o endereco do SAM; o resto vai por "Abrir no navegador". Download, anexo e
  imprimir (PDF) vao para a pasta Downloads, e cada arquivo entra na lista `sam_saved_files.jsonl`
  da pasta de configuracao. O login fica guardado como cookie; o programa nao guarda senha.
  O menu SAM comeca por "Abrir SAM no programa" e chama os itens do navegador do
  sistema de "... no navegador externo"; o globo no fim da barra de abas abre mais uma aba. A pagina
  fica escura nos temas escuros (modo escuro do Qt WebEngine) e o botao de contraste da barra troca
  para o outro jeito, ate fechar o programa.

## Busca e filtros

- Busca geral: virgula combina termos com E. `!termo` ou `-termo` exclui, `^termo` exige
  inicio, `termo$` exige final e `=termo` exige igualdade. O resumo abaixo da busca mostra cada
  termo do jeito que a consulta le ("contem", "comeca com", "exclui"...); o "x" tira so aquele
  termo.
- Filtros por coluna: virgula combina valores com OU dentro da mesma coluna. Para uma virgula
  dentro do valor use `\,`.
- Filtros avancados: semanas de emissao e de execucao, derivacao, reprogramadas, textos por
  campo e macros ("Baixar", relatorios de SSAs executadas por setor e por divisao). O botao
  Campos escolhe quais filtros avancados aparecem. Na aba "Por coluna" o mesmo Campos escolhe
  quais linhas de filtro aparecem; uma linha escondida volta enquanto tiver filtro ativo ou
  quando o cabecalho da coluna pede o filtro dela.
- Macros de executadas: contam o mesmo recorte da grade, na faixa "Semana execucao" do painel ou,
  sem ela, no mes atual (da primeira semana ISO do mes ate a semana atual). "Grafico SSA
  Executadas" abre o grafico; nele, Semana, Mes e Ano refazem o relatorio sem mudar os filtros.
- Atalhos de situacao e setor rapido.
- Desfazer volta os filtros anteriores; filtros podem ser salvos, exportados e importados.

## Importar planilhas

1. Exporte do SAM os relatorios de SSA em Excel (.xlsx).
2. Coloque os arquivos na pasta de entrada (Arquivo > Abrir pasta de entrada).
3. Use Importacao > Importar planilhas novas. O programa le so os arquivos novos.
4. Confira o resultado em Importacao > Relatorio da importacao.

Planilhas importadas vao para `docs_entrada/processadas`; nenhum arquivo existente e
sobrescrito. Uma mesma SSA pode aparecer em varias planilhas: o programa junta as informacoes
numa linha so e guarda os valores de origem de cada planilha (em `data/ssas.import.db`).

## Atualizacao do SAM

Desligada por padrao; as opcoes ficam em Preferencias > SAM. Ligada, o programa limita quantas
vezes acessa o SAM: uma atualizacao por vez, 5 minutos entre uma e outra, ate 60 em 24 horas, e
espera de 15, 30 e 60 minutos quando o SAM falha ou demora. A barra de status diz o motivo e a
hora da proxima.

## Analises

Menu Analises: graficos e relatorios por divisao, setor, pessoa e semana.

## Onde ficam os dados

Por padrao na pasta `.ssaconsultarapida` dentro da pasta do usuario:

- `data/ssas.db`: banco com as SSAs (ao lado, o indice de busca e os dados das analises);
- `data/ssas.import.db`: valores de origem de cada planilha, como chegaram; acompanha o
  `ssas.db` numa copia ou backup (sem ele os valores de origem se perdem);
- `data/ssas.sam.db`: hora e resultado de cada atualizacao do SAM, para o programa limitar
  quantas vezes acessa o SAM; so existe depois da primeira atualizacao;
- `config/ssa_cpp_preferences.json`: preferencias (colunas, filtros, tema, tamanhos);
- `config/sam_saved_files.jsonl`: lista dos arquivos salvos pelas abas do SAM;
- `config/logs/ssa.log`: registro de mensagens e erros;
- `docs_entrada`: pasta de entrada das planilhas.

Arquivo > Configurar dados... escolhe outra pasta; Arquivo > Carregar outro banco abre outro
banco.

Preferencias (item proprio da barra de menus): abas Aparencia, Detalhes (campos, largura e ordem),
Tabela (colunas, larguras e linhas por pagina), Filtros avancados, SAM, Analises e Outros
(importacao, padroes globais e resolucao de problemas).

## Ajuda dentro do programa

- Ajuda > Ajuda: menus, busca e filtros, importacao, significado de cada situacao e divisoes
  com seus setores.
- Ajuda > Sobre: versao e dados do build.

Licencas de terceiros: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
