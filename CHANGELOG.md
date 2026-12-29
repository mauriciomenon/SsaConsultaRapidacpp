# Changelog

Mudancas relevantes deste projeto sao registradas neste arquivo.

## Nao publicado

## 0.9.121 - 2026-12-28 (tag `v0.9.121`; notas em `docs/release-notes-v0.9.121.md`)

### Corrigido

- Cartoes de etapa, lista de SSAs: a descricao com quebra de linha fica numa linha so, com "..." quando nao cabe. Antes
  ela ficava torta na linha e passava da borda direita.
- Janelas Ajuda, Sobre, Historico de logs, tema e atualizacao do SAM: Esc fecha sem escolher nada, como nas outras.
- Grafo de derivadas: as linhas de texto de cada SSA ficam no meio da caixa; "Origem" e "Relac." deixam de encostar na
  borda de cima. No SVG copiado, o numero de uma SSA sem situacao tambem fica no meio.
- Graficos das analises: a imagem exportada (PNG e SVG) tem margem; antes a legenda comecava colada na borda esquerda.
  Num cartao baixo a imagem cresce para a legenda sair inteira; antes ela era cortada embaixo.
- Importacao: um arquivo pendente que nenhuma rodada consegue arquivar (trocado ou apagado na pasta de processados, ou
  presente nas duas pastas) sai da lista de pendentes com aviso no log. Antes ele fazia toda importacao seguinte falhar.
  Nenhum arquivo e movido nem apagado.
- Relatorios de derivadas guardados na pasta de entrada: a copia entra inteira ou nao entra; uma queda no meio da copia
  deixava um arquivo cortado, que a leitura seguinte pegava.
- Barra de filtros ativos: o filtro por um texto com quebra de linha fica numa linha so e com o "x" de remover dentro da
  etiqueta.
- Salvar filtro: com um so setor filtrado, o nome sugerido e o do setor (era "Filtro combinado N").
- Filtros por coluna: "1 filtro por coluna" no singular.
- Saida do programa: um grafico pedido enquanto o programa fecha nao comeca mais; ele segurava a saida.
- Tamanho da letra: os menus, a Ajuda, o historico de logs, a linha de periodo das analises e as listas de colunas, de
  campos e de temas das Preferencias acompanham a opcao; antes ficavam no tamanho do sistema.
- Letra maior: a caixa de linhas por pagina e os detalhes cabem inteiros, e as colunas e o botao "Ano ate agora" das
  analises crescem com a letra.
- Barra de status: uma mensagem maior que a barra mostra o comeco (era o fim), e inteira com o mouse em cima.
- Janela "Alterar colunas visiveis": fecha quando uma aba de pesquisa abre ou fecha; antes ela passava a mexer nas
  colunas da outra aba. Um clique na aba que ja esta na frente nao fecha mais a janela.
- Preferencias abertas sobre uma aba de pesquisa: as colunas e as linhas por pagina dessa aba nao vao mais para a
  pesquisa atual ao salvar, ao fechar o programa ou em "Descartar". Uma aba que fica pronta com as Preferencias abertas
  tambem volta a sua tabela em "Descartar".
- "Restaurar tudo" e "Recuperar de arquivo": nao gravam mais as mudancas que ainda esperam "Aplicar", param quando as
  opcoes atuais nao puderam ser salvas, e a pergunta fecha junto com a janela.
- Preferencias > Outros, "Substituir relacoes...": a pergunta aparece tambem quando se muda de aba enquanto os arquivos
  sao lidos; antes a escolha se perdia sem aviso.
- Preferencias > Tabela: num perfil novo as colunas ficam na ordem e na largura da tabela; a busca acha o nome inteiro.
- Filtros: "Todas com Reprog." troca os valores ja aplicados; um codigo de situacao em minusculas marca o botao dele;
  uma semana 53 salva num ano de 52 semanas e descartada (a lista nao carregava).
- Filtros: textos cortados, e a caixa "Setor" com "...", mostram tudo com o mouse em cima. As listas de valores seguem a
  janela quando ela muda de tamanho, e os tempos ficam em ordem de duracao.
- Grafo de derivadas: o menu de uma SSA abre onde foi o clique.
- Janela da importacao: o log e a ajuda aparecem tambem quando nao ha nada a relatar.
- Importar derivadas: um CSV pode ter quebra de linha dentro de aspas; cancelar enquanto as relacoes sao lidas aparece
  como cancelamento; escolher outro arquivo desiste do XLS que esperava o conversor.
- Reescaneamento sem arquivos novos: cancelar aparece como cancelamento, e nao como importacao recusada.
- "Configurar dados": o mesmo erro duas vezes seguidas aparece de novo.
- Abas do SAM: fechar a aba da frente mostra a vizinha da esquerda.
- Janela de analises: o indicador de espera so aparece depois de cerca de 1 s; um grafico sem dados mostra o titulo em
  cima e o motivo uma vez so, dentro do cartao (o texto passava por cima da borda); a janela de alerta digitada na
  analise customizada nao e mais trocada pela do Painel.
- Texto selecionado nas caixas: legivel em todos os temas (era claro sobre claro na maioria deles).
- "Salvar filtro": a pergunta usa as cores do tema, com "Cancelar" e "Salvar"; o nome do campo ficava invisivel.
- Filtros numa faixa muito baixa: a lista de filtros por coluna nao e mais desenhada por cima da janela inteira.
- Lista de valores de um filtro: o nome do campo aparece inteiro no alto da lista.
- Cartoes de etapa e lista de colunas: um texto cortado aparece inteiro com o mouse em cima.
- Historico de logs: um evento longo termina em "..." na lista; antes ele passava da borda.
- Abertura do programa: uma pasta de downloads na rede que nao responde nao segura mais a janela, nem o abrir das outras
  pastas e do guia de instalacao.
- Largura das colunas: uma coluna que nasce estreita, como "Sit." (60 px), aumenta aos poucos e volta a largura dela;
  antes ela pulava para 80 px, na janela de colunas e ao arrastar o titulo.
- Exportar CSV: um nome terminado em ".CSV" e aceito.
- Ajuda, guia de instalacao e README: o menu de importar e "Importar planilhas novas" (o texto ainda dizia "Atualizar
  dados"); os menus Filtros, Exibir e Manutencao e as abas das Preferencias tem os itens de hoje; o guia diz como
  instalar os pacotes do Arch e do FreeBSD.

### Alterado

- Painel de detalhes: mostra o registro inteiro da SSA, como a janela de detalhes. Antes so apareciam os campos das
  colunas visiveis na tabela. Quem nao quer um campo o esconde em Preferencias > Detalhes.
- Detalhes: "Qtd Derivadas" aparece tambem na janela de detalhes, numa SSA relacionada e no `--details` da linha de
  comando.
- Tabela: a coluna ordenada mostra o desenho de uma seta, como o resto do programa; era a letra "^" ou "v". Um titulo
  cortado nao esconde mais a seta.
- Campos compactos com 2 ou 3 colunas escolhidas: num painel estreito o numero de colunas cai quando o numero da SSA
  nao cabe numa linha, e volta quando o painel alarga.

## 0.9.120 - 2026-12-27 (tag `v0.9.120`; notas em `docs/release-notes-v0.9.120.md`)

### Corrigido

- Preferencias > Outros, "Substituir relacoes...": a janela de confirmacao abre do tamanho do seu conteudo. Na 0.9.119
  ela abria com 200 x 200 px e a lista e os botoes ficavam para fora da borda; era tambem a causa do travamento das
  versoes 0.9.113 a 0.9.118.
- Caixa de relacoes dos detalhes: "Origem" e "Relac." deixam de encostar no numero da SSA quando a situacao nao e
  conhecida (duas linhas em vez de tres).

### Alterado

- Caixa de relacoes dos detalhes: grafo, detalhes compactos e mostrar/ocultar ficam na linha de cima; as setas e o numero
  da relacao, na de baixo. Com a caixa recolhida continua uma linha so.
- Pacotes do `release.yml` (macOS, Windows arm64 e Debian arm64): Qt 6.11.3 no lugar do 6.11.1, e a biblioteca minizip que
  faltava no Debian arm64. A 0.9.119 nao saiu para macOS Intel, Windows arm64 e Debian arm64 por causa disso.

## 0.9.119 - 2026-12-26 (tag `v0.9.119`; notas em `docs/release-notes-v0.9.119.md`)

### Corrigido

- Preferencias > Outros, "Substituir relacoes...": a janela de confirmacao deixa de travar o programa quando
  a lista de pares precisa encolher para caber (janela baixa, letra grande ou muitos tipos de relacao). O defeito vinha
  desde a 0.9.113.
- Trocar de banco: quando a pasta do banco nao responde (rede fora do ar, sem permissao ou pasta removida), o aviso diz
  isso (antes dizia "O arquivo de banco nao existe").
- Diagrama de derivadas e de transicoes, "Salvar PNG": um nome digitado sem ".png" recebe a extensao (antes a exportacao
  falhava), como ja era nos graficos das analises.
- Tabela principal: a dica com o nome da coluna sai da tela enquanto o menu do titulo esta aberto.
- Caixa de relacoes dos detalhes: a situacao da SSA usa letra de 11 px ou mais (antes 9 ou 10 px nas densidades compacta
  e normal), e as tres linhas das SSAs "Origem" e "Relac." cabem dentro da borda no tamanho de letra normal.
- Calendario da analise customizada, Preferencias > Analises e confirmacao de "Substituir relacoes": a barra de rolagem
  some na hora quando tudo cabe, como na janela de importacao desde a 0.9.117.
- Importar derivadas: um arquivo CSV, TXT ou TSV maior que 128 MB e recusado antes de ser lido, o mesmo limite das
  planilhas.

### Alterado

- Compilacao no Windows (`scripts/lazy_scripts/build-windows.ps1`): depois de uma atualizacao do Vulkan SDK o script
  tira do cache a pasta que saiu do disco (antes a compilacao parava com erro).
- Pacote Debian (`scripts/package-debian.sh`): o script mede a memoria livre, limita quantos compiladores rodam juntos e
  avisa; `CMAKE_BUILD_PARALLEL_LEVEL` continua valendo por cima.

## 0.9.118 - 2026-12-26 (tag `v0.9.118`; notas em `docs/release-notes-v0.9.118.md`)

### Corrigido

- Tabela principal, menu do titulo de uma coluna: o menu continua aberto e o clique vale quando os dados chegam com ele
  aberto (antes a tabela refazia o titulo, o menu sumia e o clique se perdia; acontecia logo depois de o programa abrir
  ou de uma busca terminar).

## 0.9.117 - 2026-12-25 (tag `v0.9.117`; notas em `docs/release-notes-v0.9.117.md`)

### Adicionado

- FreeBSD 15.1 amd64: o programa compila a partir do codigo-fonte com o Qt e o SQLite do `pkg`. Nao ha pacote pronto,
  e as abas do SAM ficam de fora quando o Qt instalado nao tem o WebEngine (o SAM abre no navegador).

### Corrigido

- Importacao de arquivos, janela de resultado: a barra de rolagem some na hora quando todas as linhas cabem (antes ela
  ficava a vista por cerca de 0,65 s, por cima dos numeros da ultima coluna).

## 0.9.116 - 2026-12-25 (tag `v0.9.116`; notas em `docs/release-notes-v0.9.116.md`)

### Corrigido

- Importacao de arquivos, janela de resultado: uma planilha que nao e de SSA aparece como "Ignorado" na coluna
  "Status" e fica fora de "Erros e avisos" (antes aparecia como "Erro"). Uma importacao que gravou parte dos arquivos
  e falhou em outros termina como "Importacao parcial concluida", com o numero dos que falharam (antes o titulo era
  "Falha ao importar arquivos", mesmo com os outros gravados); na linha de comando ela continua saindo com erro. O
  aviso de SSA aberta mais nova que STE/SCA diz, em "Erros e avisos", a SSA, a situacao, os dois arquivos e a situacao
  que vale no fim (antes so dizia quantas, e mandava ao log), e conta cada SSA uma vez (antes a mesma SSA contava duas
  vezes quando as planilhas da rodada e a linha ja guardada no banco davam o mesmo aviso).
- Importacao de arquivos: uma planilha grande que nao e de SSA deixa de ser lida ate o fim e conta como ignorada
  (antes ela passava do limite de leitura e aparecia como falha, com o motivo em ingles).
- Filtros avancados, quadro "Macro": "Precisa de acao" refaz a busca na hora, como "Baixar" e os outros quadros
  (antes a macro ficava marcada com as linhas antigas na tela).
- Tabela principal: um clique na borda de um titulo, sem arrastar, nao muda a largura. Com a fonte acima da normal,
  esse clique gravava a largura crescida como se voce a tivesse ajustado, e a coluna parava de acompanhar a fonte.
- Primeira configuracao de dados: para com um aviso quando a pasta ainda tem o `ssas.db-journal` ou o `ssas.db-wal` de
  um banco retirado a mao (antes o banco novo era criado ao lado dele, e na primeira abertura o SQLite aplicava nele o
  que sobrou do banco antigo, o que o corrompia).
- Analise customizada: a legenda de um grafico de barras por mes nao cita mais a "linha pontilhada: tendencia", que so
  o grafico de linha desenha.
- Preferencias: um arquivo de preferencias com mais de 1 MiB e guardado ao lado (`.invalido-<data>` no nome) e o
  programa abre com as opcoes padrao e avisa, como ja fazia com um arquivo ilegivel (antes ele nao abria).
- Abas do SAM: a aba aberta por um link que abre janela nova carrega a pagina tambem com o computador ocupado (antes
  ela podia ficar vazia por mais de 20 segundos).
- Abas do SAM: o nome da aba "Consulta" usa a cor e o tamanho de letra do tema, como as outras abas (antes ficava
  preto sobre a aba escura nos temas escuros e nao seguia o tamanho de fonte escolhido).
- Ao fechar o programa com a atualizacao automatica do SAM ligada: nenhuma atualizacao nova comeca enquanto a janela
  espera um download ou a gravacao das opcoes.
- Log (`logs\ssa.log`): se a janela principal nao abrir, o motivo fica nele (antes so ia para o console, que o
  programa instalado nao mostra); um valor longo num aviso de conflito da importacao nao e mais cortado no meio de
  uma letra acentuada; o aviso de SSA aberta mais nova que STE/SCA nao sai mais duas vezes quando o mesmo arquivo e
  importado de novo.
- Primeira configuracao de dados: um `ssas.db` sem permissao de leitura e recusado com um aviso (antes ele era
  guardado com outro nome e um banco vazio entrava no lugar).
- Importacao e manutencao do banco: cancelar no meio de uma gravacao aparece como cancelamento (antes podia aparecer
  como falha). "Compactar banco" cancelado, ou que falhou, aparece assim (antes o programa dizia que tinha
  terminado); na linha de comando, `--vacuum-analyze` que falha sai com erro. Uma trava do banco que nao pode ser
  criada (permissao ou disco) aparece assim (antes a mensagem era "O banco esta em uso por outra gravacao").
- "Cancelar" na barra de estado e "Cancelar tudo" no menu Manutencao nao descartam mais a gravacao das opcoes que
  estiver em andamento.
- Linha de comando: `--reset-db`, com ou sem `--keep-history`, guarda a janela de alerta escolhida nas analises.
- Preferencias > Outros > "Recuperar de arquivo": traz tambem os temas seus que estao no arquivo e faltam aqui. Um tema
  com o mesmo nome fica como esta; os que passarem do limite de 50, ou vierem sem alguma cor, sao citados na mensagem.
- Abrir pasta ou arquivo (entrada, processadas, redundantes, guia de instalacao e downloads do SAM): a tela nao trava
  mais enquanto uma pasta de rede demora a responder.
- Analises: o campo de semana vai ate a ultima semana do ano escolhido (52 ou 53); trocar para um ano sem a semana 53
  volta para a 52.
- Mensagens de tela em portugues, com o motivo tecnico so no log: exportacao, abrir pasta, arquivo ou pagina, relacoes
  dos detalhes, relatorio da macro, analises recusadas e arquivo de importacao em uso ou alterado durante a leitura
  (antes apareciam em ingles ou como codigo).
- Exportar CSV, relatorio ou imagem de grafico: quando o arquivo nao e gravado, o motivo (disco cheio, acesso negado)
  fica no log.
- Cores do tema nos botoes "Cancelar" da barra de estado, "Fechar" de Sobre e de Ajuda, "Abrir" e "Abrir pasta" dos
  downloads do SAM, "..." dos filtros salvos e no "x" das abas do SAM (antes seguiam as cores do Windows, e com um
  tema escuro ficavam claros).

## 0.9.115 - 2026-12-21 (tag `v0.9.115`; notas em `docs/release-notes-v0.9.115.md`)

### Corrigido

- Tabela de SSAs: segue a opcao "Tamanho da fonte" das Preferencias (antes so a densidade mudava a letra, a altura
  das linhas e dos titulos). Com a fonte "Grande" ou "Maior", a letra, as linhas e as colunas que voce nunca
  alargou crescem juntas; uma largura que voce ajustou fica como esta. A marca "f" de coluna filtrada nunca fica
  abaixo de 11 px.
- Ao fechar o programa: se a gravacao final das preferencias falhar, a janela nao fecha mais em silencio. Ela
  pergunta "Tentar de novo" ou "Fechar sem gravar" (antes a falha so ia para o log e as mudancas da sessao se
  perdiam).
- Ao fechar o programa com uma atualizacao do SAM comecando: o processo de busca que acabou de abrir e encerrado na
  hora, como os que ja estavam rodando (antes ele ainda corria ate meio segundo e podia abrir outros processos).

### Adicionado

- Preferencias > Aparencia: "Tamanho da fonte" ganhou "Muito grande" (1,45 vez a fonte normal), um passo acima de
  "Maior".
- Preferencias > Aparencia: "Renomear" e "Apagar" ao lado de "Salvar", nas cores do tema, para um tema seu que
  esta na tela. Renomear usa o nome digitado na caixa ao lado; apagar pergunta antes e volta a tela para o tema do
  programa de onde o seu foi feito. O "meu padrao" que usava o tema acompanha o nome novo (ou o tema de origem).
- Preferencias > Aparencia: "Faixa de baixo" ("Segue a janela" ou "Fixa em px") e "Altura da faixa (px)", a mesma
  altura que arrastar a divisoria acima da faixa grava. So valem com os detalhes embaixo; como as outras opcoes,
  esperam "Aplicar" e "Descartar" as desfaz.
- Preferencias > Tabela: "Ordenar por" (qualquer coluna, pelo nome inteiro) e "Ordem" (Crescente ou Decrescente),
  a mesma ordenacao do clique no titulo da coluna. Sem ordenacao escolhida as caixas mostram "Numero da SSA",
  decrescente, que e como a tabela ordena.

## 0.9.114 - 2026-12-18 (tag `v0.9.114`; notas em `docs/release-notes-v0.9.114.md`)

### Corrigido

- Tabela principal: arrastar a borda de um titulo muda a largura daquela coluna; antes o arraste, o clique para
  ordenar, "Ajustar largura" e a troca de ordem pelo titulo agiam sempre sobre a primeira coluna visivel.
- Tabela principal: com a barra de rolagem levada ao fim, a borda direita da ultima coluna fica ao alcance do mouse
  (antes a ultima coluna podia passar do fim da area rolavel e nao dava para alarga-la).

### Alterado

- Largura padrao das colunas que nao aparecem de saida (as 69 fora das 15 iniciais): agora vem do maior valor real
  de cada coluna e do titulo, entre 80 e 360 px (antes eram valores fixos sem relacao com os dados). As 15 colunas
  iniciais nao mudam. Uma largura salva igual ao padrao antigo passa a usar o padrao novo; uma largura que voce
  ajustou fica como esta (se ela for exatamente o padrao antigo, volta ao padrao novo).

## 0.9.113 - 2026-12-18 (tag `v0.9.113`; notas em `docs/release-notes-v0.9.113.md`)

### Alterado

- Ajuda > Sobre e o nome dos pacotes Windows e Debian mostram o mesmo commit, abreviado como o git o
  escreve (`git rev-parse --short`, hoje 8 caracteres); antes o Sobre mostrava os 40 caracteres e o nome
  do arquivo 12.
- Preferencias > Outros, parte "Resolucao de problemas": "Substituir relacoes..." (so o relatorio de relacoes do
  SAM; antes mostra quantas relacoes saem, entram e ficam, as que saem por tipo de relacao e as primeiras delas; os
  relatorios de relacoes antigos vao para docs_entrada\derivadas\substituidos, entao "Reimportar tudo" nao traz de
  volta o que saiu), "Reimportar tudo...", "Compactar banco..." e "Verificar trava do banco" (diz na barra de status
  se o banco esta livre ou qual processo grava nele; uma trava deixada por um programa que fechou e liberada).
- Filtros avancados: um filtro aplicado fica marcado so pela borda de destaque, com 2 px (o foco tem 1 px); fundo e
  texto do quadro ficam iguais aos dos quadros livres, tambem nos campos de semana. No tema ayu-light a cor dessa
  borda ficou um pouco mais escura para ter contraste de 3:1 com o quadro, como nos outros temas.
- Preferencias > Tabela: "Linhas por pagina" fica a direita da caixa de pesquisa das colunas, na mesma linha, com a
  caixa so da largura que os valores pedem (antes ficava numa linha propria, bem larga). Preferencias > Detalhes,
  "Campos": "Compacto (auto)", "Compacto (2 colunas)" e "Compacto (3 colunas)" (antes "Compactos (automatico)"...).
- Preferencias > Filtros avancados: as duas listas ("Por coluna" e "Avancados") mudam a ordem das linhas e dos
  quadros do painel de filtros, com a mesma linha da aba Tabela (caixa, alca para arrastar, setas), sem as linhas
  separadoras, em duas colunas, e "Restaurar padrao" (pergunta antes) volta a ordem original e mostra todos. A ordem
  fica salva nas preferencias. "Por coluna" passou de 3 para 2 colunas para caber a alca e as setas.
- Importacao > Importar derivadas: o arquivo escolhido fica guardado em docs_entrada (o relatorio
  "SSAs Derivadas e Relacionadas" na propria pasta, que as proximas releituras leem de novo; outro
  nome em docs_entrada\derivadas); o mesmo arquivo nao e copiado duas vezes. Antes so o banco
  guardava as relacoes, sem o arquivo de origem.
- Lista que abre ao clicar num card de etapa: um pequeno quadrado vermelho a esquerda marca as SSAs
  atrasadas da Execucao (a mesma regra do numero "atrasadas" do card); a lista abre pelo pior caso
  (Execucao: as atrasadas primeiro, cada parte pela data limite mais antiga; as outras etapas pela
  data de cadastro mais antiga; sem data no fim); clicar em "SSA" ou "Localizacao" ordena de A a Z e de novo de Z a A, com uma seta
  pequena no titulo da coluna; clicar no nome da etapa volta ao pior caso. A coluna Localizacao
  fica da largura do codigo de localizacao (8 caracteres) mais uma margem, mais estreita que antes;
  quando o titulo "Localizacao" com a seta de ordenacao e mais largo, a coluna fica da largura dele.
- Cards de etapa e a lista de um card numa busca sem linhas: "Sem dados" (o card dizia "sem dado" e
  a lista "Nenhuma SSA nesta etapa.").
- Grafo de derivadas da janela de detalhes: o menu do botao direito de um no mostra o texto inteiro
  com o numero da SSA (antes cortava); dois botoes novos ao lado de "Copiar SVG" e "Salvar PNG"
  abrem a SSA da janela no SAM do programa e no navegador externo (sem o navegador interno, so o
  segundo).
- Importacao: SSA sem data de cadastro em SCC, ASE ou ADI continua contada no Resumo, mas nao entra
  mais em "Erros e avisos" nem no detalhe do arquivo; as outras sem data seguem como aviso.
- Preferencias, aba Detalhes: "Largura detalhes (px)" e "Proporcao detalhes (%)", com a unidade no
  nome e sem o texto depois da caixa; o espaco entre as duas metades da aba nao encolhe mais.
- Nomes das colunas: as 25 colunas de nome abreviado ("Sem. Cad.", "Resp. Execucao", "Total
  Reprog."...) ganharam o nome inteiro ("Semana de Cadastro", "Responsavel Execucao", "Total de
  Reprogramacoes"...), que aparece na coluna de descricao de "Alterar colunas visiveis" e das
  Preferencias, nos detalhes, nos filtros por coluna e na dica do titulo; o titulo da lista e o CSV
  seguem com o nome curto. A lista de campos das Preferencias > Detalhes fica da largura do maior
  nome, ate metade da lista.
- Menu do botao direito no titulo de uma coluna da lista: "Ajustar largura" (a coluna fica da
  largura do maior texto da pagina e do titulo), "Ajustar colunas visiveis" e "Realinhar colunas";
  a largura ajustada fica entre 80 px e metade da largura da tabela. "Aplicar" na janela de colunas
  tambem realinha, mesmo sem mudar a lista.
- Barras de rolagem da lista: area de pegar maior e barra mais grossa com o mouse em cima ou ao
  arrastar; em repouso ficam como antes.
- "Contar referencias orfas" mostra o numero na barra de status; "Compactar banco" mostra o tamanho
  dos arquivos do banco antes e depois.
- Coluna nova "Acao pendente" (titulo "Acao Pend."): o que cada SSA precisa, pelos relatorios do
  SAM: aprovacao da emissao, planejamento, programacao, desvio de programacao, execucao parcial,
  reprogramacao, execucao atrasada, aprovacao da execucao ou cancelamento; vazia quando nada
  falta. Calculada na leitura (o banco nao muda); filtra, ordena e lista valores como as outras.
  Card "Acao pendente" nos filtros avancados e macro "Precisa de acao", que marca todas as
  categorias de uma vez.
- Card Programacao: "em desvio" conta so as SSAs que o SAM marca em desvio de programacao (campo
  "Situacao Desvio"); as que esperam depois de uma execucao parcial (campo "Situacao Parcial")
  ganharam uma linha propria, "N com execucao parcial". Antes as duas entravam em "em desvio" (no
  banco de 2026-12-17: 1917 em desvio e 2020 com execucao parcial, de 3977).
- Nomes curtos no titulo de mais 13 colunas ("Sit. Espera", "Horas Prog.", "Data Lim.", "Data
  Prog.", "Inicio Reprog.", "Tot. Reprog."...); o nome inteiro continua na descricao de "Alterar
  colunas visiveis", nos detalhes e na dica do titulo. O CSV exportado usa o nome curto, como as outras
  colunas.
- Lista de SSAs: ao ordenar por uma coluna, os valores vazios ficam no fim nos dois sentidos (antes,
  em ordem crescente, "Reprogramacoes" mostrava 7026 linhas vazias primeiro); valores iguais seguem
  o numero da SSA, e uma pagina nao repete nem pula linhas; horas e totais guardados como texto
  ("Horas Programadas", "TPE/TEX/TPO", "Exec. Parcial") ordenam pelo valor (160 depois de 99.5), na
  lista e nos valores do filtro. "Tempo Disponivel", "Tempo Total" e "Tempo Excedido" ordenam pela
  duracao ("2a, 10m, 24d 7h : 28mi" e "P7M8DT10H58M"); "Fora de Prazo" vai com os vazios.
- Lista que abre ao clicar num card de etapa: a descricao nao mostra mais o texto inteiro ao passar o
  mouse (a dica ocupava a largura da tela e cobria as linhas de baixo).
- Menus: "Atualizar dados" virou "Importar planilhas novas" e "Reescaneamento completo" virou
  "Reimportar tudo (recria o banco)", que pede confirmacao antes de comecar; as entradas de
  importacao ficam so no menu Importacao (sairam da Manutencao); "Compactar banco" pede
  confirmacao; "Cancelar consulta" virou "Cancelar tudo". Menu SAM: sem a caixa "Atualizacao
  automatica" (fica em Preferencias > SAM e no dialogo da atualizacao); com a atualizacao
  desligada, a entrada diz "Atualizar agora (desligado em Preferencias > SAM)". Menu e botao
  Filtros: sem "Salvar preferencias" (as preferencias ja se salvam sozinhas). Todo menu fica da
  largura do maior item, ate metade da janela, sem cortar o texto.

### Corrigido

- Relacoes de SSA: uma carga de relatorio de relacoes (planilha "SSAs Derivadas e Relacionadas" ou
  "Importar derivadas") nao desliga mais as relacoes que ela nao trouxe; um relatorio pode ser
  parcial. Antes, o "Atualizar dados" seguinte apagava as relacoes importadas por "Importar
  derivadas" de um arquivo fora de docs_entrada.
- Lista de SSAs: os titulos das colunas ficam sobre as suas colunas tambem com muitas colunas, depois
  de rolar ate o fim e depois de incluir colunas (antes se separavam centenas de pixels ate reabrir
  o programa); a barra de rolagem horizontal tem o tamanho e a posicao exatos.
- Separadores das areas: com o mouse em cima ou ao arrastar, ficam no tom discreto da barra de
  rolagem em vez das cores de destaque; o tamanho nao muda.
- Travas de gravacao: importacao, importacao do SAM, reescaneamento, Atualizar derivadas e a
  manutencao do banco esperam ate 5 s por outra gravacao do proprio programa (o preparo das Analises
  ao abrir) em vez de falhar na hora; Cancelar encerra a espera. Quando a trava de uma importacao ou
  de um reescaneamento continua presa, o relatorio diz o que fazer ("Outra importacao ou
  reescaneamento ja esta em andamento" ou "O banco esta em uso por outra gravacao"), e o log diz
  qual programa e qual processo seguram a trava. A mensagem na tela tambem diz o processo que segura
  a trava e, se for outro programa, que pode ser fechado no Gerenciador de Tarefas quando nao
  responde; se for o proprio programa, diz que e outra tarefa dele.
- "Filtrar por esta coluna" no titulo de uma coluna escondida dos filtros por coluna: a linha que
  aparece fica inteira na area visivel, com o cursor nela (a posicao passou a ser calculada depois
  de o painel se reorganizar, nao num momento seguinte).
- Lista que abre ao clicar num card de etapa: as colunas das linhas comecam no mesmo ponto que os
  titulos (antes ficavam 1 px a direita).
- Temas seus (Preferencias > Aparencia): um nome com acentos ate 40 letras, o que o campo deixa
  digitar, e salvo; antes "Salvar" respondia "Nome longo demais." quando os acentos passavam o nome
  de 40 bytes.
- Tamanho da fonte "Maior" (Preferencias > Aparencia): "Cancelamento solicitado" (janela de
  progresso) e "Atualizar painel" (Analises) aparecem inteiros; antes terminavam em "...". Botoes
  de largura fixa passam a ficar no minimo do tamanho do proprio texto; nos outros tamanhos de
  fonte nada muda.
- Dicas (texto ao passar o mouse): no maximo 520 px de largura, com o texto quebrando entre palavras
  (antes uma dica longa atravessava a janela inteira); todas esperam o mesmo tempo para aparecer,
  400 ms (antes 0, 300, 400 ou 500 ms conforme o lugar).
- Filtros avancados: o nome do campo no card nao encosta mais na seta da caixa.
- Lista que abre ao clicar num card de etapa: os titulos "SSA" e "Localizacao" e o nome da etapa
  tambem ordenam pelo teclado (Tab ate o titulo, Enter ou Espaco), e leitores de tela os anunciam
  como botoes.

## 0.9.112 - 2026-12-16 (tag `v0.9.112`; notas em `docs/release-notes-v0.9.112.md`)

### Alterado

- Painel de filtros, aba "Por coluna": cada linha mostra o nome completo da coluna, o mesmo do
  painel de detalhes ("Situacao", "Localizacao", "Emissao" em vez de "Sit.", "Loc.", "Emis."). O
  nome fica encostado na sua caixa, e as duas colunas de linhas ficam mais afastadas. Uma coluna
  escondida em "Campos" nao alarga mais a coluna dos nomes.
- Painel de filtros, aba "Avancados": menos espaco entre as caixas dos filtros, o mesmo da aba
  "Por coluna".
- Painel de filtros, aba "Avancados": as caixas de Derivacao, Macro e das semanas (Emissao,
  Execucao) terminam na mesma linha das caixas que tem o botao "...", em vez de passar por baixo
  dele; o inicio de cada caixa nao muda.
- Painel de filtros, aba "Avancados": com uma semana aplicada, o cartao de Emissao ou de Execucao
  nao passa mais da borda nem encosta no cartao ao lado em janelas estreitas; a grade usa uma
  coluna a menos quando os dois campos de semana nao cabem.
- Painel de filtros, aba "Avancados": cartoes de semana escondidos (sem semana aplicada) nao
  diminuem mais o numero de colunas da grade.
- Preferencias, aba Detalhes: "Diagrama de relacoes aberto ao iniciar" e "... abaixo dos campos"
  viram "Diagrama aberto ao iniciar" e "Diagrama abaixo dos campos", numa linha so, com as caixas
  da aba na mesma largura.
- Lista do botao "Campos" do painel de filtros: 3 colunas na aba "Por coluna" e 2 na "Avancados",
  com no maximo metade da altura da janela (rola quando nao cabe); antes era uma coluna so que subia
  ate o topo da janela. Os nomes da lista "Por coluna" tambem passam a ser os completos.
- Os nomes das colunas ganham acento e cedilha na tela (tabela, detalhes, filtros e listas de
  campos), por exemplo Situacao, Descricao SSA, Tempo Disponivel e Ate. A coluna
  `num_reprobaciones` passa a se chamar Reprovacoes, com acento, em vez de "Reprobaciones"; o banco
  e a planilha do SAM nao mudam. O cabecalho do CSV exportado leva os mesmos nomes. A janela
  "Sobre" mostra Versao, Padrao C++ e nao com acento.
- Lista de colunas: a busca acha o nome digitado com ou sem acento ("descricao ssa" acha a coluna).
- CLI no Windows: escreve em UTF-8 no console (acentos dos dados e das mensagens saem certos) e
  devolve a pagina de codigo anterior do console ao terminar.
- Mensagens de tela com acento: configuracao de dados, validacao e troca de banco, progresso da
  importacao, derivadas, analises, cartoes de etapa (Emissao, Programacao, Execucao), termos da busca
  (contem, comeca com, nao padrao) e a janela de progresso da importacao. As descricoes das
  situacoes (AAD a STE) e as familias dos relatorios do SAM continuam sem acento: sao comparadas com
  o texto do SAM.
- Lista de campos dos detalhes: 8 px entre a borda e os nomes, no painel e na janela de detalhes
  (antes 5 e 10 px).
- Linha do paginador e dos atalhos de situacao: no tamanho minimo da janela (1180 px) a linha
  inteira fica um passo menor e mostra todos os atalhos; nas larguras maiores nada muda.
- Filtros avancados: barra de rolagem vertical visivel quando ha linhas abaixo da borda.
- Historico de log: "Ultimo evento" quando ha um so evento, em vez de "Ultimos 1 eventos".
- Dialogo "Encerramento forcado" e assistente de configuracao de dados: os botoes do rodape nao
  encostam mais na borda.
- Janela de detalhes da SSA: a aba da lista de campos se chama "Campos", como no painel de
  detalhes (antes "Detalhes").
- Preferencias, aba Aparencia: as caixas de selecao tem a mesma altura em todos os tamanhos de
  fonte.
- Botao "Importar XLSX": a seta volta a apontar para baixo.
- Menus: "Exibir/Ocultar detalhes das SSAs" e "Exibir/Ocultar filtros" so com a primeira letra
  maiuscula, como os outros; "Compactar DB" passa a "Compactar banco".
- Analises, tabela de valores zerados: a coluna "Serie" (texto) fica alinhada a esquerda.
- Preferencias: as caixas de selecao e de numero de todas as abas usam duas larguras padrao; em
  Detalhes, "Campos" tem a largura das caixas Sim/Nao de cima.
- Preferencias, abas Tabela e Detalhes: a coluna do meio das listas de campos mostra o nome inteiro
  do campo, nao mais o nome da coluna do banco.
- Painel de detalhes: botao ao lado do "exibir grafo" alterna entre detalhes compactos e normais.
- Cards de etapa (Emissao, Planejamento, Programacao, Execucao): um clique abre, acima do card, a
  lista das SSAs que ele conta (numero, localizacao e descricao, ate 500); um clique no numero abre a
  janela de detalhes da SSA.
- Durante a gravacao de uma importacao, a tabela e os detalhes esperam a gravacao terminar, em vez de
  mostrar "Falha ao acessar o banco de dados" depois de 3 s.

### Corrigido

- Durante uma importacao, a janela de progresso nao fica mais sempre por cima da janela principal:
  um clique na principal traz ela para a frente, e a de progresso continua aberta atras dela.

- Duas janelas do programa gravando ao mesmo tempo as preferencias ou a lista de arquivos salvos
  do SAM: no Windows a gravacao falhava as vezes, na hora, com erro de trava ("Nao foi possivel
  criar a trava"); agora espera a outra janela terminar.
- Dois bancos na mesma pasta que diferem so na extensao (ssas.db e ssas.sqlite) nao dividem mais o
  mesmo historico de analises; o historico que um banco .sqlite ja tinha continua com ele. Um banco
  .sqlite que ja tem historico proprio nao passa a usar o do ssas.db quando o ssas.db sai da pasta.
- Janela "Atualizacao SAM" com menos de 400 px de altura: as opcoes rolam e os botoes "Atualizar
  agora" e "Fechar" nao ficam mais por cima delas.

## 0.9.111 - 2026-12-14 (tag `v0.9.111`; notas em `docs/release-notes-v0.9.111.md`)

### Corrigido

- Linux e macOS: na analise personalizada a linha das semanas ISO fica numa linha so, e o topo da
  aba Detalhes das Preferencias cabe na janela de 800 px com as letras do Linux (dois testes
  falhavam no CI do Linux e do macOS desde a 0.9.110). No Windows a tela nao muda.
- Os menus "Filtros", "Mais filtros salvos" e o do cabecalho da tabela abrem presos a janela, e o
  calendario das Analises nunca fica mais alto que a janela.
- Registro: quando a busca geral volta do indice para a busca simples, cada motivo novo vai para o
  log (antes so o primeiro da sessao); a trava de escrita do banco registra quando nao consegue
  resolver o caminho do arquivo.
- Temas do usuario: um tema que esta versao nao consegue ler (por exemplo, um tema novo do programa
  com o mesmo nome, ou mais de 50 temas depois de duas janelas salvarem) nao some mais do arquivo
  de preferencias no proximo salvamento, e o aviso de inicio diz qual tema ficou de fora.
- Temas do usuario: editar um tema lido so em parte nao apaga mais do arquivo as cores que esta
  versao nao le; "Recuperar de arquivo" com um tema nao lido aplica o resto do arquivo e diz qual
  tema ficou de fora.
- O calendario das Analises se reposiciona quando a janela muda de tamanho com ele aberto.

## 0.9.110 - 2026-12-11 (tag `v0.9.110`; notas em `docs/release-notes-v0.9.110.md`)

### Alterado

- Preferencias, janela: 800 px de largura nas letras Pequena e Normal, 920 na Grande e 1040 na
  Maior, nunca maior que a tela; numa tela pequena sobra espaco para a moldura e o rodape nao fica
  por baixo da barra de tarefas. As abas dividem a barra por igual e a sobra
  do arredondamento vai para "Filtros avancados".
- Preferencias, aba Detalhes: "Mostrar detalhes" e os dois "Diagrama de relacoes" viram caixas
  Sim/Nao; "Campos" escolhe entre Padrao e Compactos (automatico, 2 ou 3 colunas); "Largura dos
  detalhes" escolhe entre Fixa em px e Proporcao da janela.
- Preferencias, aba SAM: "Habilitar atualizacao SAM" e "Executar automaticamente" viram caixas
  Nao/Sim. Intervalo com padrao 30 minutos ("Padrao: 30"); um valor ja gravado nao muda. "Largura
  da coluna (%)" do SAM vai de 30% a 70% de 5 em 5 (padrao 50, metade da janela) e mantem a
  proporcao quando a janela muda de tamanho. Exemplo e dica sem `scrap_report`.
- Analises, analise personalizada: a linha do Periodo mostra so as semanas ISO e as quintas-feiras
  da primeira e da ultima semana; a explicacao completa fica no "?" ao lado de "Periodo". A quinta
  saia um dia antes, e todo "?" do formulario abria com uma linha so de altura.

### Corrigido

- Analises: um banco em uso por outro programa na abertura nao fecha mais as Analises pela sessao
  inteira. Se so a ficha de conferencia nao gravar, as Analises abrem assim mesmo; se a gravacao
  completa encontrar o banco em uso, abrir o menu Analises tenta de novo. A primeira pagina de um
  banco sem o resumo de contagem usa a contagem direta enquanto outro programa le o banco, e a
  limpeza de dados da Manutencao conclui mesmo com outro programa lendo o arquivo de analises (a
  compactacao desse arquivo pode entao terminar com aviso).

- Analises, banco em uso (auditoria 2026-12-10): tambem na reorganizacao das tabelas e na troca
  do esquema antigo, um banco em uso deixa as Analises para nova tentativa pelo menu, em vez de
  fecha-las pela sessao; fechar o programa ou "Cancelar tudo" interrompe a espera dessa tentativa.
  Um erro interno do proprio programa nao e mais tomado por "banco em uso".

- "Arquivo > Carregar dados" reconta os cartoes de etapa, uma vez, com os filtros da pagina
  carregada.

- Barra de menus: "Preferencias" volta para a esquerda de "Ajuda"; "Ajuda" e de novo a ultima.

- Cartoes de etapa da janela principal: recontam quando o dia vira com o programa aberto (as
  atrasadas sao contadas contra o dia da contagem) e depois de todo pedido de atualizacao de
  dados (Atualizar dados, reescaneamento, importacao, atualizacao do SAM), tambem quando nada
  mudou. Cada contagem grava o tempo no log ("Stage indicators counted in N ms").

- Janela "Personalizar tema" (botao quadrado da cor): abre no tamanho que o conteudo pede
  (810x541 numa tela 1920x1080; antes 560x460, com as cores da direita cortadas e a ultima linha
  por baixo dos botoes). O arranjo de dentro nao mudou; numa tela pequena a janela continua
  limitada a area da tela.

## 0.9.109 - 2026-12-10 (tag `v0.9.109`; notas em `docs/release-notes-v0.9.109.md`)

### Adicionado

- Filtros, aba "Por coluna": o botao "Campos..." dos filtros avancados agora tambem aparece
  nela, com a mesma lista de caixas de marcar, para escolher quais colunas tem linha de filtro.
  A escolha vale para todas as abas de pesquisa e e salva nas opcoes; uma coluna desmarcada
  continua aparecendo enquanto tiver filtro ativo ("(filtro ativo)" na lista) ou quando o
  cabecalho da tabela pede para filtrar por ela.
- Abas do SAM: a pagina do SAM fica escura nos temas escuros e clara nos claros, pelo modo escuro
  do proprio Qt WebEngine. Um botao de contraste na barra de cada aba troca para o outro jeito em
  todas as abas ate fechar o programa.
- Abas do SAM: um globo no fim da barra de abas abre o SAM numa aba nova, e Ctrl+Shift+S abre o
  SAM no programa mesmo sem nenhuma aba aberta.
  [2026-12-09: o atalho Ctrl+Shift+S saiu a pedido do dono; o globo continua. Ver "Removido".]
- Analise personalizada: tres caixas independentes, Divisao, Setor e Pessoa, no lugar da lista de
  quebras; qualquer combinacao vale, e as series mostram so as partes marcadas.
- Preferencias: aba nova "Navegador do SAM" com a pagina inicial, o zoom e a largura da coluna,
  gravados; mudar o zoom ou a largura na propria aba do SAM tambem grava.
- Detalhes compactos: escolha do numero de colunas (Automatico, 2 ou 3) na aba Detalhes das
  Preferencias; o modo normal nao muda.
- Analise personalizada: "Ocultar series sem ocorrencias" ao lado de "Ocultar categorias sem
  ocorrencias"; antes uma so caixa fazia as duas coisas.
- Preferencias, aba Aparencia: "Divisao da tela" e "Filtros: Exibir", as mesmas escolhas do menu
  Exibir.
- Relatorios do SAM: todos os relatorios da lista do dono abrem a sua pagina no SAM (antes 7 de 16;
  so a Consulta SSA continua sem endereco). Ao passar o mouse no nome aparece como rodar os mais
  pesados (dividir "SSAs com Desvio na Programacao" em dois periodos, datas e visualizacao
  expandida das Derivadas e Relacionadas, datas das Executadas); no titulo do painel, o aviso de
  rodar um relatorio por vez.
- Cores do tema (Preferencias, Aparencia, e janela "Personalizar tema"): cada cor tem ao lado uma
  caixa com o codigo hex, onde se digita um novo; o mouse sobre a cor mostra o hex e o botao
  direito copia. No topo da caixa de cores, "Testar" aplica as cores digitadas no programa todo
  sem gravar, "Desfazer" volta as cores do tema e "Salvar" grava as cores como um tema seu, com o
  nome digitado ao lado. Um tema do programa nunca e sobrescrito; o tema salvo aparece na lista
  "Tema" e fica gravado na hora. Fechar a janela com um teste nao salvo desfaz o teste.
- Detalhes da SSA (painel e janela): o botao direito num campo comeca por "Abrir SSA no programa"
  e "Abrir SSA no navegador externo" (sem as abas do SAM, um item so, que abre no navegador). No
  grafo de derivadas da janela de detalhes, o botao direito numa SSA abre o mesmo menu para ela.

### Alterado

- SAM: o zoom das abas comeca em 90% e muda em passos de 5% (teclas, botoes da barra e campo das
  Preferencias); Ctrl+0 e o clique no percentual voltam a 90%.
- SAM: o login fica guardado; fechar as abas do SAM ou o programa e voltar nao pede o login de
  novo enquanto a sessao do SAM valer.
- Preferencias > SAM: "Projeto scrap_report" passa a se chamar "Pasta do coletor SAM".
- Analises, Analise customizada, caixa "Grafico": as caixas de marcar ficam todas em cima
  (Divisao, Setor, Pessoa e as quatro opcoes) e as caixas de selecao (Legenda, Ordenacao,
  Granularidade no tempo) embaixo; as colunas do calendario SOM/ISO ocupam a caixa inteira.
- Preferencias: Esc fecha a janela como "Descartar" (com uma pergunta ou lista aberta, Esc fecha
  so ela); na aba Detalhes as linhas das duas colunas ficam na mesma altura; na aba SAM o
  "Escopo" aparece como texto, nao mais como campo que parecia editavel.
- SAM: o log registra quanto tempo cada pagina das abas do SAM levou para abrir.
- Preferencias > Filtros avancados > "Por coluna": a lista de colunas fica em tres colunas (antes
  duas); "Avancados" e as outras listas continuam como estavam.
- Analises, Analise customizada: o Periodo comeca por "Data inicial" e "Data final" (calendario do
  mes ao clicar; o botao Enter aplica os dias escolhidos), depois Ano, Mes (abreviado) e Semana,
  todos com a mesma largura; os quatro atalhos ficam na caixa "Atalhos" dentro do Periodo; o
  calendario SOM/ISO fica sempre a direita, com rolagem. "Metricas" (Metrica, Papel da pessoa,
  Situacao atual, Janela de alerta so com "Prazo das pendentes") e "Grafico" ("Granularidade do
  grafico", Legenda, Ordenacao, "Granularidade no tempo" e as quatro caixas de marcar, alinhadas)
  tem a ajuda num "?" ao lado do titulo. "Relatorios rapidos" vem depois de "Grafico". Pessoas
  ganhou pesquisa; "Selecionar todas" e "Limpar" viraram icones. Um relatorio rapido sem nada
  escolhido nao escolhe mais divisao e setor sozinho (antes SMIN / IEE3).
- Preferencias > Analises: saiu a linha "Calendario" (o calendario aparece sempre).
- Preferencias: botoes de cada grupo com a mesma largura (rodape, cores, Tabela, Outros); cores
  do tema sempre em duas colunas; a aba Analises so com caixas de selecao de uma largura (o que
  era sim/nao virou "Não"/"Sim"); as duas colunas de "Por coluna" e "Avancados" bem separadas; as
  abas internas com a altura das abas de cima; o titulo "Filtros avancados" inteiro em 800 px.
- Analises, Analise customizada: em janela estreita (760 px) nada passa da borda; rotulos com a
  fonte e o tamanho do tema; listas com o espacamento do tema; "Situacao atual" com a largura dos
  outros campos e o "..." dentro dele; pesquisa e icones de cada lista na mesma linha.
- Abas fixas (detalhes, painel de filtros, Analises, Preferencias): todas as abas de uma barra
  com a mesma largura, a do titulo maior, e o titulo centralizado.
- Painel de filtros: na aba "Por coluna", "Limpar todos" virou o icone de limpar dos filtros
  aplicados; na janela "Campos" das duas abas, a caixa "Todos" no lugar do botao "Mostrar todos";
  no cartao Macro, "Grafico" virou icone.
- Botao de importar planilhas: a seta aponta para cima.
- Preferencias, aba Aparencia: as escolhas ficam em duas colunas (Tema, Densidade e Tamanho da
  fonte; Divisao da tela e Filtros), todas as caixas com a mesma largura, e "Filtros" virou caixa
  de selecao (Exibir / Ocultar) como as outras. As cores ficam em linhas juntas, com os nomes em
  portugues.
- Graficos: exportar CSV, PNG e SVG e mostrar a tabela viraram icones com o nome do formato, no
  lugar dos botoes de texto.
- Preferencias: as abas ocupam a barra inteira sem alargar a janela. A lista de temas saiu da aba
  Aparencia (o tema e escolhido na caixa "Tema"). Os tres botoes de padrao de cada aba deram lugar
  a um rodape unico: "Salvar como padrao" e "Carregar padrao" valem para todas as abas, "Aplicar"
  mantem as mudancas e "Descartar" (ou fechar a janela) volta todas as opcoes como estavam ao abrir.
  O padrao do programa continua na aba "Padroes globais", com confirmacao.
- Barra de status: o indicador e a mensagem de carregamento so aparecem quando a consulta passa de
  cerca de 1 s; numa troca rapida de pagina fica a ultima mensagem, sem piscar.
- Menu SAM, nas versoes com as abas do SAM: o primeiro item e "Abrir SAM no programa", e os itens
  que vao ao navegador do sistema passam a se chamar "Abrir SAM no navegador externo" e "Abrir SSA
  selecionada no navegador externo". Sem as abas do SAM os itens continuam como antes.
- Analises: as barras "Painel do relatorio / Analise customizada" e "Juntos / Por periodo" usam as
  mesmas abas da pesquisa e dos detalhes. A janela de Analises nao trava mais a janela principal.
- Analise personalizada: campo obrigatorio que falta ganha contorno duplo na cor de destaque, e a
  dica do que falta aparece ao passar o mouse nele; sairam os avisos em texto vermelho. O botao
  "Gerar grafico" continua.
- Analise personalizada: depois de Cancelar ou de uma falha, a caixa da lista mostra "Tentar de
  novo"; o botao "Atualizar opcoes" saiu. A selecao feita continua depois de recarregar as listas.
- Analise personalizada: as listas de divisao, setor e pessoa seguem as mesmas situacoes do
  grafico.
- Analise personalizada, Periodo: os atalhos ficam numa coluna propria; o mes aparece inteiro.
- Painel do relatorio: os pares ano/semana ficam juntos na mesma linha; as setas do mes viraram
  desenhos.
  [2026-12-09: os pares juntos foram desfeitos em 2026-12-09 00:36, antes do commit `4c23ecb7`,
  porque mudavam o layout sem pedido; o painel segue com a grade de antes ate a decisao do dono
  (questionario, P4). As setas desenhadas ficaram.]
- Preferencias: seis abas. "SAM" junta "Navegador do SAM" (em cima) e "Atualizacao do SAM";
  "Outros" junta "Importar planilhas" e "Padroes globais". Todas as abas tem sempre a mesma
  largura, e a janela tem a largura da barra de abas. Os nomes das opcoes ficam na mesma letra das
  caixas de marcar, sem negrito; as frases de ajuda viraram dicas ao passar o mouse; na aba
  Detalhes as linhas de largura e proporcao alinham com "Campos compactos".
- Caixas de lista: o texto nao conta mais a margem duas vezes; nomes como "Dezembro" cabem inteiros
  sem a caixa mudar de tamanho. Nos filtros avancados o nome do campo aparece inteiro com menos
  largura.
- Setas de subir/descer e dos campos numericos: desenhos do tema no lugar de letras. A seta do
  diagrama de relacoes continua "->" como antes: o desenho mudava os detalhes no modo normal.
- Detalhes compactos: linhas verticais e horizontais na borda suave do tema; todos os rotulos com
  a largura do maior, sem quebrar; texto longo (emissao, execucao) fica no lugar da ordem escolhida
  e ocupa a linha inteira. O modo normal nao muda.
- Preferencias: aba "Filtros avancados" com duas sub-abas, "Avancados" e "Por coluna", com uma
  caixa de marcar por linha; lista de campos dos detalhes com caixa por campo e "Todos".
- Preferencias: "Restaurar padrao" das listas pergunta antes ("Restaurar o padrao desta lista?").
- Preferencias: abas e sub-abas com a mesma face das abas da pesquisa; listas com borda simples e
  sem a ultima linha cortada; "Padrao: 1.000" no mesmo formato da caixa.
- Graficos: depois da 12a serie cada volta gira um pouco o tom, sempre em luminancia media; o
  numero de cada coluna aparece sempre, acima dela quando nao cabe dentro, sem ficar sobre outro.

### Removido

- Abas do SAM: o atalho Ctrl+Shift+S; o globo da barra de abas continua abrindo o SAM.

### Corrigido

- Analise de SSAs: o menu podia ficar desabilitado ao abrir o programa numa semana nova. A
  contagem dos indicadores de etapa segurava o banco das analises por segundos, e a captura da
  semana desistia depois de 3 s de espera; agora a contagem le esse banco so depois, numa leitura
  propria.
  [2026-12-10: essa correcao nao bastou (o dono viu a falha de novo em 2026-12-09 23h49) e a causa
  estava descrita errado; ver o item seguinte.]
- Analise de SSAs: o menu nao fica mais desabilitado ao abrir o programa enquanto a lista ou a
  contagem leem o banco principal. A preparacao das analises reservava tambem o banco principal e,
  mesmo sem nada para gravar, desistia depois de 3 s atras de qualquer leitura dele ("database is
  locked"); agora ela so trava o banco das analises, e so quando grava nele.
- Analises: salvar a janela de alerta nao falha mais com "database is locked" quando uma lista ou
  contagem esta lendo o banco principal (mesma causa do item anterior).
- Janela principal: o aviso "MenuBar: cannot insert menu: menu is null" (Main.qml) nao aparece
  mais no log; o item "Preferencias" da barra de menus continua no mesmo lugar.
- Filtros: o botao "Campos..." e os nomes das caixas de filtros avancados passaram a medir a
  largura real do texto na tela, evitando cortes no final do rotulo; o desenho de texto no Windows
  voltou ao padrao igual ao do Linux e do macOS.
- Preferencias: mudancas feitas enquanto a janela esta aberta nao sao mais gravadas em disco antes
  de clicar em "Aplicar" (nem salvas por engano no encerramento do programa).
- Filtros por coluna: desmarcar em "Campos..." uma coluna revelada pelo cabecalho volta a
  esconder a linha.
- Linha do tempo: o encerramento do programa agora espera tambem pelas janelas de detalhes soltas
  que ainda estiverem carregando a linha do tempo.
- "Cancelar tudo" agora para tambem a linha do tempo que esta carregando numa janela de detalhes
  solta; antes so a do painel da janela principal parava.
- Graficos com mais de 12 series: a partir da 13a cada serie usa um tom mais escuro ou mais claro
  da paleta, sem repetir a cor de outra serie.
- Busca: aplicar um filtro (por exemplo "Filtrar igual" numa celula) logo depois de digitar na
  busca nao reaplica a mesma consulta 2 s depois; antes a tabela era publicada de novo e a linha
  selecionada nesse meio tempo se perdia.
- Preferencias, aba Tabela: com uma aba de pesquisa congelada na frente, fechar a janela pelo X
  sem aplicar descarta as colunas marcadas nela; antes elas ficavam pendentes para a proxima vez.
- Analise personalizada com "Incluir pessoas sem ocorrencias": cada pessoa escolhida aparecia com
  zero em todos os setores (ou divisoes) escolhidos, ate onde nunca trabalhou. Agora o zero so
  aparece nas areas onde a pessoa tem SSAs no periodo; nos outros setores fica vazio.
- Analise personalizada, grafico de setor e pessoa no periodo inteiro: "Ocultar categorias sem
  ocorrencias" tambem esconde o setor em que as pessoas escolhidas so tem zero ou nao trabalham.
- Analise personalizada: os atalhos de periodo ("Ano ate agora", "Ultimos 12 meses", "Ultimo
  mes", "Mes atual ate agora") nao trocam mais a divisao e o setor escolhidos pelos padroes
  quando as listas do novo periodo nao tem a divisao; ela continua marcada, sem dados.
- Detalhes: a coluna dos rotulos mede com a letra que o rotulo usa e mede de novo quando a
  densidade muda; antes ficava com a largura antiga e o rotulo mais longo podia passar da coluna.
- Preferencias e janela de colunas: fechar a janela pelo X com a pergunta "Restaurar o padrao
  desta lista?" aberta vale como "Cancelar"; antes a pergunta reaparecia ao abrir de novo.
- Preferencias, Navegador do SAM: uma largura pequena digitada sobre uma maior vira a coluna mais
  estreita (480), nao a metade da janela.

## 0.9.108 - 2026-12-05 (tag `v0.9.108`; notas em `docs/release-notes-v0.9.108.md`)

### Alterado

- Exportacoes (pedido do dono de 2026-12-04: nada de arquivo na thread da tela): PNG e SVG dos
  graficos de analise, PNG do grafo de derivadas e do diagrama de transicoes, CSV do grafico e o
  relatorio da importacao sao gravados em segundo plano; a tela nao para enquanto o arquivo e
  escrito e o resultado (salvo ou falha) aparece quando a gravacao termina.
- Thread da tela (mesmo pedido): a procura do LibreOffice para planilhas .xls, a abertura da nova
  instancia ("Carregar outro banco" e configuracao de dados) e a linha da lista de arquivos salvos
  do SAM rodam em segundo plano; fechar uma janela de detalhes nao espera mais a linha do tempo e
  trocar de banco nao espera a captura de uma aba congelada (o fechamento do programa espera).
  Uma falha em segundo plano aparece como mensagem e vai para o log, sem fechar o programa.
- Partida (mesmo pedido): a preparacao das analises (captura da semana) roda depois que a janela
  abre; o menu "Analises de SSA" fica desligado ate ela terminar e os indicadores de etapa
  recontam no fim. A pasta das abas de pesquisa e feita na primeira captura; com a pasta do
  projeto sem escrita, a captura mostra "Falha ao preparar pesquisa em aba". O arquivo de uma aba
  fechada e apagado em segundo plano, e o programa so termina de fechar depois das gravacoes em
  andamento (exportacoes, copia das opcoes, abas).
- Revisao do mesmo pedido: enquanto a nova instancia abre ("Carregar outro banco" e configuracao
  de dados) o Cancelar fica desligado, porque o programa ja iniciado nao volta atras; a preparacao
  das analises espera alguns segundos se outro trabalho do proprio programa estiver gravando no
  banco, em vez de deixar as analises fechadas ate reiniciar; e ela nao prende mais a mensagem
  "Cancelando...".
- Barra de busca (pedido do dono de 2026-12-04): a busca fica da mesma altura da barra de filtros
  aplicados e e a unica caixa preenchida (onde se digita, com o texto "Buscar"); a barra de filtros
  aplicados nao tem fundo e so ganha moldura quando ha filtro. Desfazer, limpar e aplicar da busca,
  o "x" de limpar todos os filtros, "Importar XLSX" e "Preferencias" viram botoes de icone com dica.
  Cada filtro aplicado fica com a largura do proprio texto e o "x" logo depois dele. A semana
  atual fica na mesma fonte da contagem de SSAs, com a dica "Semana atual", e semana, contagem e
  Importar ganham espaco igual entre si.
- Janela principal (pedido do dono de 2026-12-04): as barras divisorias ficam num tom um pouco mais
  escuro que o fundo, com brilho no meio; com os detalhes na lateral direita a tabela ganha uma
  folga da barra e a borda dela aparece; na divisao "Detalhes na lateral direita" a faixa de
  filtros ganha a altura de uma linha da tabela; "Campos..." dos filtros avancados fica do tamanho
  dos botoes de situacao.
- Filtros avancados (pedido do dono de 2026-12-04): sai a coluna de rotulos; o nome do campo fica
  dentro da primeira caixa de cada filtro, no lugar de "Valor" (nomes longos abreviados, como
  "Resp. Exec.", com o nome inteiro na dica). A caixa nao mostra mais o valor aplicado: filtro
  aplicado muda o fundo e a borda da caixa, como os botoes de situacao, e o valor vai para a dica.
  As semanas de emissao e de execucao mantem o nome curto antes dos campos "De" e "Ate".
- Indicadores por etapa (pedido do dono de 2026-12-04): a faixa colorida de cada cartao passa a
  mostrar o estado do dado: verde sem nenhuma SSA atrasada ou em desvio, vermelha com alguma, azul
  quando o cartao nao tem esse numero. As barras de tendencia ficam azuis, e a linha de atraso so
  fica vermelha quando ha atraso.
- Painel de filtros (pedido do dono de 2026-12-04): sai a caixa "Excluir SCA, SES, STE" ao lado de
  "Campos...". A exclusao continua valendo quando vem de um filtro salvo, das preferencias ou da
  linha de comando, e aparece como a etiqueta "Exc: SCA, SES, STE", que se remove com o "x". Os
  botoes de situacao nao mudam.
- Preferencias (pedido do dono de 2026-12-04): os botoes de cada aba passam a "Salvar como padrao
  do usuario", "Aplicar padrao do usuario" e "Aplicar padrao do programa". Na aba Tabela eles agem
  sobre a aba de pesquisa que esta na tela: salvar guarda a lista de colunas como aparece ali,
  aplicada ou nao, e aplicar numa aba de pesquisa muda so aquela aba.
- Indicadores por etapa (pedido do dono de 2026-12-04): a faixa do cartao segue a parcela atrasada
  ou em desvio: verde sem nenhuma, amarela ate 5%, laranja ate 15%, vermelha acima disso (no
  limite exato vale a cor mais branda).
  [correcao 2026-12-09: sem fonte escrita do dono para os limites 5% e 15% (so registros do
  agente); ate o dono confirmar, os numeros sao escolha do agente (Claude), nao do dono; fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:150 (D13)]

- Tabela de SSAs, menu do botao direito na celula (pedido do dono de 2026-12-03): os itens de abrir
  vem primeiro ("Abrir no SAM", "Abrir no SAM (navegador)", "Abrir tela de detalhes"), depois
  "Filtrar igual" e "Filtrar diferente", depois as copias e "Alterar colunas visiveis". Os filtros
  nao mostram mais o valor no texto (saiam cortados com valores longos) e continuam usando o valor
  inteiro da celula. "Abrir SSA no programa" vira "Abrir no SAM" e "Abrir SSA no navegador externo"
  vira "Abrir no SAM (navegador)". Sem as abas do SAM o item unico continua "Abrir SAM".
- Detalhes (pedido do dono de 2026-12-03, A01 a A04): sai o botao "Relacoes (n)"; o grafo, as setas
  de relacao e um botao discreto de mostrar/ocultar ficam dentro da caixa de relacoes, no canto
  direito, e saem da linha do numero da SSA. Recolhida, a caixa fica com a altura dos botoes.
  Campos compactos viram uma grade: cada campo ocupa uma celula de mesma largura (descricoes ocupam
  a linha), os rotulos tem uma largura so e os valores de uma coluna comecam no mesmo ponto.
- Barra de busca (pedido do dono de 2026-12-03, A08 a A11): "+ Aba" passa para a direita do botao
  de tema (antes era um "+" ao lado de "SSAs"); "xx/xx SSAs" fica com a mesma distancia dos dois
  lados; os filtros aplicados voltam a fonte do tema com um ou varios filtros; a barra de rolagem
  dos filtros aplicados so aparece quando eles nao cabem, e sem ela a faixa nao guarda espaco vazio
  embaixo (a tabela ganha esses pixels); "Filtros" fica centralizado na caixa. "Preferencias",
  o botao de tema e "+ Aba" seguem o desenho aprovado (botoes discretos; tema como caixa de icone
  com a amostra da cor).
- "Alterar colunas visiveis" (pedido do dono de 2026-12-03, A21) vira uma janela propria, com o x
  da janela no lugar do botao "Fechar" grande; abre centrada sobre a janela principal, pode ser
  redimensionada, e fechar sem "Aplicar" descarta as mudancas como antes. "Restaurar padrao" e
  "Reverter" viram botoes de icone com dica.
- Botoes de icone (pedido do dono de 2026-12-03, A15 a A17): os botoes de um caractere dos filtros
  avancados ("...", "x"), do paginador ("<", ">"), da recarga de setores ("!") e do filtro salvo
  ("x"), e os botoes "Copiar" e "PNG" do diagrama de transicoes, viram botoes de icone do mesmo
  tamanho, com dica curta ao passar o mouse. O mesmo vale para "Copiar" e "PNG" do grafo da janela
  de detalhes.
- Menus (pedido do dono de 2026-12-03, A05 a A07): "Preferencias" vira item proprio da barra de
  menus, a direita de Ajuda (um clique abre a janela). No Exibir saem as caixas de marcar: os
  itens dizem o que o clique faz ("Exibir/Ocultar Detalhes das SSAs", "Exibir/Ocultar Filtros");
  entram "Abrir SAM no programa" (vindo do menu SAM) e "Abrir pesquisa em nova aba" (vindo do
  Arquivo).
- Abas de pesquisa (pedido do dono de 2026-12-03, A12 a A14): abas como no navegador, com o x
  dentro de cada aba; sai o botao "Fechar aba (voltar a pesquisa atual)". Numa aba de pesquisa
  passam a funcionar Preferencias, tema, abrir pastas, guia de instalacao, abrir no SAM, "Exportar
  resultados" e "Exportar lista"; importar, atualizar pela SAM, filtros salvos, exportar e
  importar filtros e salvar preferencias continuam desligados.
- Exportar numa aba de pesquisa (pedido do dono de 2026-12-03): exporta as linhas da propria aba,
  com os filtros, a ordem e as colunas dela, nunca o banco ao vivo; "Exportando dados..." e o
  resultado aparecem na barra de status da aba.
- Abas do SAM, barra de cima (desenho aprovado na galeria): voltar, avancar, recarregar, diminuir e
  aumentar zoom, downloads e abrir no navegador viram botoes de icone com dica; o percentual do
  zoom vira texto (um clique continua voltando a 100%) e o numero de downloads aparece discreto ao
  lado do botao, so quando ha algum. As dicas de zoom nao mostram mais o atalho (Ctrl+-, Ctrl++ e
  Ctrl+0 continuam iguais).
- Tamanho da fonte (pedido do dono de 2026-12-03, A25): a escala inteira de tamanhos acompanha a
  opcao, e o menor tamanho de letra passa de 10 para 11 px.
- Preferencias (pedido do dono de 2026-12-03, A22 a A34): a janela abre no centro da tela da
  janela principal toda vez, com margens maiores e titulos e rotulos na fonte de rotulo. Sete
  abas: Aparencia, Detalhes, Tabela, Filtros avancados, Importar planilhas, Atualizacao SAM e
  Padroes globais (nova). Aparencia junta tema, densidade, tamanho da fonte (Pequena, Normal,
  Grande, Maior) e a lista de temas com as cores; sai "Personalizar tema..." (o botao de tema da
  janela principal continua abrindo a janela de tema com OK/Cancelar). Detalhes passa a ter a
  ordem dos campos dentro da aba, com a escolha "Campos padrao" / "Campos compactos"; sai a
  janela "Ordem dos campos...". Filtros avancados: sai a frase de explicacao e uma caixa "Todos"
  marca ou desmarca todos os cartoes. Importar planilhas mostra o padrao ao lado de cada caixa e
  a explicacao ao passar o mouse.
- Detalhes, abas "Campos", "Linha do tempo" e "Transicoes" do painel e "Detalhes", "Linha do
  tempo" e "Transicoes" da janela (pedido do dono de 2026-12-03): viram abas de navegador, iguais
  as de pesquisa e do SAM, cada uma na largura do proprio titulo.
- Filtros por coluna (pedido do dono de 2026-12-03): cada coluna vira uma linha com o nome e uma
  caixa com o texto, o icone "Limpar" e o icone "Aplicar"; saem os botoes de texto. As linhas
  ficam em duas colunas quando cabem e em uma no painel estreito; os nomes tem a largura do maior
  e a caixa ganha a borda de destaque quando tem valor. Depois de aplicar ou limpar, o foco fica
  no campo.
- Filtros avancados (pedido do dono de 2026-12-03, desenho das areas, secao 9): cada filtro ocupa
  uma linha so, com o nome a esquerda (todos com a largura do maior) e os controles a direita; o
  valor aplicado aparece dentro da caixa de valor (antes numa linha propria) e inteiro na dica; o
  x de limpar so aparece quando o filtro tem valor e os icones ficam pequenos. As semanas mostram
  o intervalo aplicado no fim da linha; no macro, "Grafico" passa para o cabecalho das linhas do
  relatorio. Na largura atual do painel a grade tem tres colunas (antes quatro ou cinco) e uma no
  painel estreito.
- Analise customizada, relatorios rapidos (dono 2026-12-03, ponto 14): a area ganha a escolha
  "Juntos" / "Por periodo". "Juntos" e o padrao e mostra os cinco botoes de antes, sem mudanca.
  "Por periodo" mostra "Prazo das pendentes por area" e tres linhas, "Semanais", "Mensais" e
  "Anuais", cada uma com "Por setor" e "Setor/pessoa": as executadas da semana ISO atual, do mes
  ISO atual ou do ano ate agora. Como os outros, os botoes so preenchem a selecao. A escolha nao
  fica salva.
- Analise customizada, fonte maior: os campos e os atalhos do Periodo e as opcoes da area
  "Grafico" passam a ter a largura dos seus textos e nao saem cortados quando a fonte cresce. Os
  atalhos ficam ao lado da linha sempre que ela inteira cabe (antes, so com a janela a partir de
  900 px); "Gerar grafico" e "Cancelar" passam para baixo das opcoes quando nao cabem ao lado.

- Analise customizada (pedido do dono de 2026-12-01, P141 b): o formulario passa a ter tres areas
  com titulo, nesta ordem: Periodo, Metricas e Relatorios rapidos. No Periodo, "Ano inicial" e
  "Ano final" ficam na primeira linha, com "Ano ate agora" e "Ultimos 12 meses"; na segunda vem o
  periodo mensal; na terceira, "Semana inicial" e "Semana final". Um ano ou uma semana digitados
  a mao deixam de conviver com um mes que nao vale mais: o campo do mes mostra "-" ate um mes ser
  escolhido de novo, e o ano ao lado dele acompanha o "Ano final". A janela de alerta e
  "Atualizar opcoes" ficam na area Metricas. Nenhuma opcao saiu da tela.
- Analise customizada, relatorios rapidos (pedido do dono de 2026-12-01, P141 b): os cinco botoes
  passam a manter as divisoes e os setores ja marcados (antes limpavam tudo e marcavam todos os
  setores). Com uma divisao marcada e nenhum setor, entram todos os setores dela. Sem nada
  marcado, o relatorio comeca na divisao SMIN (SMIN.DT) e no setor IEE3, quando os dois existem
  nos dados do periodo; se nao existem, continua valendo "todos os setores". As pessoas seguem o
  setor: nos relatorios por pessoa entram todas as do setor escolhido. O relatorio continua sem
  rodar sozinho: o botao so preenche a selecao. "Ano ate agora" nao mudou (ainda limpa a
  selecao). (Mudou depois, no mesmo ciclo: ver o item de "Ano ate agora" abaixo.)
- Analise customizada, Periodo (pedido do dono de 2026-12-03: "a parte de datas nao esta
  organizada de verdade"): os campos do periodo ficam em colunas. O rotulo, o primeiro campo, o
  segundo rotulo e o ultimo campo de cada linha ficam alinhados com os das outras linhas; os
  cinco campos de ano e de semana tem a mesma largura; o periodo mensal ocupa da primeira a
  ultima coluna de campos; os atalhos de cada linha ("Ano ate agora", "Ultimos 12 meses",
  "Ultimo mes", "Mes atual ate agora", "Mostrar calendario") viram botoes de uma largura so, ao
  lado da linha a que pertencem (embaixo dela na janela estreita). Nenhum texto mudou.
- Analise customizada, area "Grafico" (mesmo pedido): "Gerar grafico", "Cancelar" e as tres
  opcoes de marcar ("Ocultar categorias sem ocorrencias", "Incluir pessoas sem ocorrencias",
  "Listar valores zero") ganham uma area propria com titulo, como as outras, depois dos
  relatorios rapidos. As tres opcoes ficam uma embaixo da outra, com lugar reservado para mais
  uma coluna, e os dois botoes ficam no canto inferior direito da area.
- Analise customizada, "Ano ate agora" (dono 2026-12-03: sim): o atalho deixa de limpar as
  divisoes, os setores e as pessoas marcados; so troca o periodo. Sem nada marcado continua como
  antes: entram os setores e as pessoas que a quebra escolhida pede.
- Janela principal, faixa de baixo (dono 2026-12-03: sim): a altura que voce deixa ao arrastar a
  divisoria entre a tabela e a faixa de detalhes e filtros passa a ser lembrada na proxima
  abertura (antes voltava para 34% da janela). Sem arrasto nada muda: a faixa continua seguindo a
  janela. Numa janela pequena a altura guardada e limitada para a tabela nao sumir, e volta quando
  a janela cresce.

### Adicionado

- Menu Exibir, "Mostrar filtros" (dono 2026-12-03: sim): marca ou desmarca para mostrar ou
  esconder o painel de filtros, logo abaixo de "Mostrar detalhes". Com os filtros escondidos os
  detalhes ocupam a linha inteira; com os dois escondidos a tabela ocupa a altura toda. "Abrir
  filtros avancados" e "Filtrar coluna" (menu do cabecalho da tabela) mostram os filtros de novo.
  A escolha fica guardada.
- Preferencias, meu padrao e padrao do programa (pedido do dono de 2026-12-03, A27 e A32 a A34):
  cada aba de opcoes termina com "Salvar meu padrao", "Usar meu padrao" e "Usar padrao do
  programa". Na aba Padroes globais, "Restaurar tudo..." pergunta antes, copia o arquivo de opcoes
  ao lado dele (`<nome>.backup-<data-hora>.json`) e volta as cinco secoes ao padrao do programa
  (filtros salvos, larguras de coluna, Atualizacao SAM e filtros aplicados nao mudam);
  "Recuperar de arquivo..." le um arquivo de opcoes e recusa um arquivo com valor de tipo errado
  ou de versao mais nova, sem mudar nada; o arquivo aceito tambem so entra depois da copia das
  opcoes em uso, como em "Restaurar tudo". O arquivo de opcoes passa a ter tres blocos: os valores
  escolhidos, `user_defaults` (meu padrao) e `factory_defaults` (so referencia).
- Ordem propria dos campos compactos (A26): a grade compacta do painel de detalhes tem a sua
  ordem, separada da ordem dos campos padrao; a janela de detalhes continua com a ordem padrao.
- Menu Exibir, "Divisao da tela" (dono 2026-12-03): escolha entre tres divisoes da janela
  principal. "Detalhes e filtros embaixo" e a de antes; "Faixa de baixo menor (padrao)" mantem os
  mesmos paineis numa faixa mais baixa; "Detalhes na lateral direita" poe os detalhes numa coluna
  na altura toda, com os filtros numa faixa sob a tabela (a altura dessa faixa segue a janela e
  nao e guardada; com uma pagina do SAM na frente a coluna de detalhes da lugar ao SAM). A
  largura dos detalhes e a mesma opcao nas tres. A escolha fica guardada.
- Indicadores por etapa (dono 2026-12-03): nas divisoes "Faixa de baixo menor" e "Detalhes na
  lateral direita", sob os filtros da pesquisa atual, quatro cartoes contam as SSAs da busca em
  cada etapa: Emissao (ASE e ADI, pendentes de aprovacao), Planejamento (APL), Programacao (APG,
  com as "em desvio" em situacao de espera) e Execucao (SPG, com as atrasadas pelo Status prazo).
  Busca sem SSAs mostra "sem dado", nunca zero. As barras mostram as ultimas seis semanas
  importadas, da mais antiga para a mais nova, so quando a busca nao tem filtro e nao falta
  semana. Numa aba de pesquisa os cartoes nao aparecem (a aba e uma copia que o banco ao vivo
  nao tem). Os cartoes so contam enquanto estao na tela, e os numeros da busca anterior ficam
  esmaecidos ate a contagem nova terminar.
- Divisao da tela (dono 2026-12-04): em "Detalhes na lateral direita" os indicadores passam para
  baixo dos detalhes, em grade de ate tres por linha (quatro cartoes ficam em duas linhas de dois),
  e os filtros ficam sozinhos sob a tabela. Nova divisao "Detalhes e filtros na lateral direita":
  filtros sob os detalhes e so os indicadores, numa linha, sob a tabela, que ganha altura. Sem
  detalhes na tela os filtros e indicadores voltam para baixo da tabela. Cada cartao tem uma faixa
  da cor da sua etapa, e os blocos ao lado da coluna da direita ficam afastados da barra divisoria.
- Relatorios do SAM (atividade B): na barra de uma aba do SAM, um botao de lista abre os
  relatorios do SAM por familia, os cinco principais em negrito; "Abrir" abre a pagina do
  relatorio numa nova aba do SAM, e o horario do ultimo download de cada relatorio nesta sessao
  aparece ao lado. Nada e importado por aqui.

### Corrigido

- Analises, area "Grafico": com a fonte "grande" das Preferencias (e no Linux, de fonte mais
  larga) os botoes "Gerar grafico" e "Cancelar" saiam para fora da caixa numa janela estreita.
  A coluna livre ao lado das opcoes agora cede espaco.
- Divisao "Detalhes e filtros na lateral direita": "Ocultar Filtros" nao escondia os filtros da
  lateral. Um clique sem arrastar na barra ao lado dos detalhes podia gravar uma "Largura
  detalhes" nova (por exemplo a minima que os filtros exigem); agora so arrastar grava.
- Preferencias (pedido do dono de 2026-12-04): a copia do arquivo de opcoes e a leitura de outro
  arquivo nao travam mais a janela, e a copia inclui a ultima mudanca feita antes de "Restaurar
  tudo". Sem arquivo de opcoes, "Restaurar tudo" aplica o padrao do programa e avisa, em vez de
  recusar.
- Analises: o titulo e o subtitulo dos graficos ficam centralizados sobre a area dos dados (o do
  grafico customizado ficava encostado na esquerda).
- Atualizacao do SAM: a data de cadastro e gravada na hora da usina, como o SAM a escreve; antes
  era convertida para UTC e uma SSA emitida das 21h as 23h59 podia cair no dia seguinte. O banco
  em uso nao tinha nenhuma linha vinda dessa atualizacao.
- Indicadores por etapa: a tendencia so aparece quando a semana importada mais nova e a atual ou a
  anterior; com importacoes paradas ela some, em vez de mostrar semanas antigas como atuais.

## 0.9.107 - 2026-12-03 (tag `v0.9.107`; notas em `docs/release-notes-v0.9.107.md`)

Nota 2026-12-03 (revisao do PR 13): versao preparada; a tag `v0.9.107` e o release ainda nao
existem (a publicacao aguarda a decisao do dono).

Nota 2026-12-03 22h09 (acrescentada; a nota acima fica como registro): publicada por ordem do
dono. A tag `v0.9.107` esta na `master`, no commit `604d8ab`, e o release no GitHub leva o zip e o
instalador para Windows 11 amd64. Resultado completo no `ROUND_STATUS.md`, secao "Resultado do
release 0.9.107".

### Alterado

- Tabela de SSAs (pedido do dono, 2026-12-02): clique no numero da SSA copia o numero (antes
  abria a SSA no navegador); duplo clique no numero abre a SSA numa aba do SAM dentro do
  programa; o botao direito em qualquer celula da linha oferece "Abrir SSA no programa" e "Abrir
  SSA no navegador externo". Abrir no programa passa a ser o padrao, tambem no clique em
  "derivada de". Nas versoes sem as abas do SAM (macOS, MinGW) tudo continua indo para o
  navegador, com o item unico "Abrir SAM". O menu SAM nao mudou.
  [correcao 2026-12-09: o pedido de gestos da tabela e do dono (2026-12-02); quais cliques fazem o
  que (duplo clique so no numero, clique em "derivada de" na aba do programa, menu SAM) foi escolha
  do agente (Claude), nao do dono, tomada sem perguntar; fonte:
  .clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:696 (D71)]
- Preferencias, aba Aparencia: a lista de densidade mostra "Compacta", "Normal" e "Confortavel"
  (antes os valores internos compact/normal/comfortable). O valor gravado nao mudou.
- Preferencias: o botao de minimizar da janela fica desativado (minimizada, ela deixava a janela
  principal bloqueada e sem alcance).

### Corrigido

- "Filtrar coluna" (menu do cabecalho) com uma aba do SAM na frente fecha a coluna do SAM e mostra
  os filtros; o item de mostrar/ocultar filtros do Exibir fica desligado enquanto o SAM esta na
  frente.
- Janela de analises: abrir a analise customizada nao enche mais o log com cinco avisos
  ("analytics metric is invalid" e "sortedLegendEntries: invalid order -2"). Eles vinham do
  formulario ainda sendo montado, com as caixas de escolha vazias, e de um periodo trocado campo
  a campo; o titulo do grafico usa o titulo geral nesses momentos e a legenda separada so e pedida
  com uma ordem valida. Um pedido de grafico com escolha invalida continua mostrando o erro na tela.
- Botoes de icone: um botao com desenho e texto ao mesmo tempo mostra so o desenho, dentro da
  caixa (antes o texto saia ao lado, fora dela).
- Revisao do PR 13 (2026-12-03, depois do commit de versao):
  - Tabela de SSAs: duplo clique com o botao direito no numero da SSA nao abre mais a SSA (o
    segundo clique direito pertence ao menu da celula).
  - "Abrir" e "Abrir pasta": o programa abre exatamente o caminho que conferiu. Antes o caminho
    era resolvido uma segunda vez depois da conferencia.
  - Filtros avancados, relatorio: o rotulo "Periodo:" usa o mesmo tamanho de letra dos botoes de
    periodo ao lado (no Linux e no macOS podia sair maior).
  - Portatil Windows: se a pasta da copia extraida ficar sem o programa (antivirus, limpeza
    interrompida), a abertura seguinte extrai de novo. Antes toda abertura terminava com "Nao
    foi possivel preparar o programa" ate a pasta ser apagada a mao.
  - Portatil Windows: a copia extraida e conferida arquivo por arquivo. Antes era por contagem,
    e um arquivo que o programa grava ao lado (debug.log) escondia a falta de um arquivo do
    pacote: a copia quebrada rodava assim mesmo.
- Preferencias (pedido do dono, 2026-12-02):
  - Abas: cada aba tem a largura do proprio titulo. Antes a barra dividia a largura por igual e
    "Filtros avancados", "Importar planilhas" e "Atualizacao SAM" saiam cortados, um por cima do
    outro e alem do fim da barra.
  - A janela fica onde foi posta: antes, a cada redimensionamento, ela voltava sozinha para o
    centro da tela.
  - Os campos ficam logo depois dos rotulos, na mesma posicao em todas as abas (antes a coluna de
    campos flutuava no meio da janela, num ponto diferente em cada aba).
  - Aba Tabela dentro do mesmo cartao das outras, com margem (antes o conteudo encostava na borda).
  - Tema e Densidade com a largura da maior opcao (o nome do tema saia cortado).
  - Largura de coluna com 4 digitos (1000 a 2400) aparece inteira; antes o primeiro digito sumia.
- Menus Exibir e SAM: "Mostrar detalhes" e "Atualizacao automatica" alinham o texto com os outros
  itens e mostram a caixa de marcacao a direita, visivel nos temas claro e escuro. Antes a caixa
  quase invisivel empurrava so esses dois textos para a direita.
- Travadinhas ao digitar e ao importar (mesma causa das linhas de download da 0.9.106: tela
  refeita sem necessidade):
  - Digitar no filtro por coluna refazia todos os cabecalhos da tabela (e o menu de cada um) a cada
    tecla; agora so quando um filtro de coluna realmente muda.
  - Durante a importacao, cada linha de erro/aviso refazia a lista "Erros e avisos" que esta
    escondida atras do log; agora ela so e montada quando aparece.
  - O diagrama de relacoes recolhido (ou com os detalhes escondidos) nao e mais refeito a cada SSA
    selecionada.
  - Menus de filtros salvos: os itens so sao montados com o menu aberto.

- Analises, analise customizada: o PNG/SVG exportado pelo programa sai de fato com 3 vezes os
  pixels. Na 0.9.106 o exportador ainda gravava 2 vezes (a nota da 0.9.106 dizia 3; achado na
  revisao do agy, conferido em `ChartImageExport.cpp`).
- Analise customizada, legenda separada: pessoa sem SSAs no periodo (sem setor) vai para o fim,
  nao para o topo; numa legenda estreita o nome e cortado antes de empurrar a linha para fora; o
  limite do nome cresce com o texto de 14 px.
- Abas do SAM, lista de downloads: as linhas so sao montadas com a lista aberta. Antes cada
  download novo refazia todas as linhas (e a checagem de cada arquivo) mesmo com a lista fechada;
  no teste de 121 downloads, 124 s viraram menos de 1 s (teste do SAM inteiro: 143 s -> 22 s).
- Auditoria externa da noite de 2026-12-01 (bloco 1):
  - "Abrir" e "Abrir pasta" voltam a recusar caminho relativo antes de resolve-lo (na 0.9.106 um
    caminho relativo passava se a pasta atual estivesse dentro de uma pasta permitida).
  - App portatil: um arquivo a mais na copia extraida (o debug.log do WebEngine) nao extrai tudo de
    novo a cada abertura, e uma copia em uso por outra abertura do mesmo programa nunca e apagada.
  - Exportar PNG/SVG com a legenda separada leva a legenda na imagem (antes saia sem legenda).
  - Legenda separada: o setor de cada pessoa e o de mais SSAs dela (nao muda com a ordem do eixo);
    em "Prazo das pendentes" a legenda fica na ordem do grafico; colunas alinhadas nunca se
    sobrepoem; o limite do nome segue a medida do Theme (11 px).
  - Grafico da analise customizada: a tabela e o tooltip tambem em 14 px; nome sugerido do arquivo
    exportado com no maximo 80 caracteres.
  - Analise customizada: a janela de alerta so fica ativa em "Prazo das pendentes" e mudar o valor
    apaga o grafico feito com o valor antigo.
  - Abas do SAM: se cada arquivo da lista abre aqui e conferido uma vez, quando ele termina, nao a
    cada vez que a lista e montada.
  - Detalhes, Campos compactos: colunas com largura inteira (a linha cheia nao quebra mais em
    duas) e um campo pode ocupar 3 colunas; o diagrama de relacoes recolhido continua recolhido
    depois de esconder e mostrar os detalhes.
  - Tabela: o nome completo da coluna aparece tambem sobre os 14 px da esquerda do cabecalho.
- Auditoria externa de 2026-12-02:
  - Exportar PNG/SVG com legenda separada: a imagem cresce pela altura completa da legenda e
    aguarda o desenho final antes de capturar, evitando corte ou esmagamento do grafico.
  - Analises (P137): a recaptura unica na abertura verifica a semana mais recente gravada,
    impedindo sobrescrita de semanas historicas sem consulta extra ao banco.
  - Abas do SAM na coluna direita: ocultar Detalhes com o SAM aberto esconde o painel inferior
    vazio, o menu Filtros > Abrir filtros avancados volta para a aba Consulta, e a largura
    arrastada da coluna do SAM e preservada ao redimensionar a janela.
  - Abas do SAM: recarregar a mesma pagina limpa avisos antigos da barra da aba.
  - Painel de analises (P144): as tabelas textuais dos graficos so montam suas linhas quando o
    usuario clica em Mostrar tabela, evitando trabalho oculto na abertura do painel.

## 0.9.106 - 2026-12-01 (tag `v0.9.106`; notas em `docs/release-notes-v0.9.106.md`)

### Alterado

- Releases: o Windows amd64 e o Debian amd64 publicados sao os pacotes locais, com as abas do
  SAM. macOS e arm64 entram depois, por um run manual do CI; a tag nao recompila mais tudo.
- Abertura mais rapida: o historico das analises (161 mil pontos no banco real, crescendo toda
  semana) so e conferido por inteiro quando muda; na copia do banco real, a primeira consulta
  ficou pronta em 474 ms em vez de 917 ms.
- Abertura depois de uma importacao com dados novos (inclusive a atualizacao automatica do SAM):
  nao confere de novo todo o historico das analises (na copia do banco real, essa conferencia
  levava 1,8 s antes da janela aparecer); a importacao mantem a conferencia valida.
- App portatil (Windows): se faltar um arquivo na copia ja extraida (antivirus, limpeza), extrai
  de novo na abertura, em vez de abrir um programa quebrado; pastas parciais de uma extracao
  interrompida da mesma versao sao apagadas.
- macOS: "Abrir pasta" e "Abrir" nunca abrem uma pasta que o macOS executa (`.app`, `.workflow`,
  `.prefPane` e parecidas); o programa abre o caminho ja conferido, nao o texto recebido.
- App portatil (Windows): extrai cada versao uma so vez em
  `%LOCALAPPDATA%\SSAConsultaRapida\portable` e as aberturas seguintes reaproveitam a pasta; na
  mesma maquina e carga, o primeiro quadro saiu em 2,0 s em vez de 20,7 s. A primeira abertura de
  cada versao continua extraindo. A copia de uma versao antiga sai quando ela esta fechada.
  Se a extracao falhar (disco cheio, antivirus travando um arquivo), o portatil apaga a copia
  incompleta, avisa e sai com codigo 2; a abertura seguinte extrai de novo (antes a copia
  incompleta ficava como definitiva e o programa nao abria mais).
- Abas do SAM: duas janelas do programa baixando ao mesmo tempo nao perdem mais registros da
  lista `sam_saved_files.jsonl` (no Windows, um download gravava por cima do outro; medido: cerca
  de 85 de 600 registros perdidos com dois gravadores ao mesmo tempo).
- macOS: o pacote passa a ter as abas do SAM (Qt 6.11.1 com Qt WebEngine), a partir do proximo
  run do release para macOS; o pacote falha se sair sem o WebEngine dentro do `.app`.
- Abas do SAM, lista de downloads: "Abrir" so para os tipos pdf, xls, xlsx, docx, pptx, csv, txt,
  imagens (png, jpg, jpeg, gif, bmp, tif, tiff), htm, html, mhtml, xml, json e zip; o resto abre so
  a pasta (antes valia uma lista dos tipos que rodam). No Linux, o botao agora tambem fica
  desligado para arquivo com permissao de execucao, como o comando ja recusava. Nome longo
  cortado no meio, sem empurrar os botoes para fora; a lista guarda os ultimos 100.
- Abas do SAM: pedir outro PDF enquanto um esta sendo gerado avisa na barra da aba, em vez de nao
  fazer nada.
- Analises: o estoque de pendentes deixa de contar as SSAs SCC (Cancelada no Cadastramento),
  como a lista e o Python ja faziam (banco real: 6.252 pendentes em vez de 7.408). As semanas ja
  guardadas no historico ficam com o numero antigo; o numero novo so entra na proxima importacao
  com dados novos ou feita em outro dia (abrir o programa nao recalcula um historico valido, nem no
  dia ou na semana seguinte).
  Atualizado no lote D (dono 2026-12-01): a primeira abertura desta versao recalcula uma vez a
  semana atual gravada pela regra antiga; as semanas anteriores continuam com o numero antigo.
- Analises, painel: os 4 graficos "Historico" mostram os 12 meses ISO de referencia ate o fim do
  periodo do relatorio (antes mostravam so o proprio periodo do relatorio).
- Tabela: o nome completo da coluna aparece ao passar o mouse no cabecalho (antes so com o botao
  pressionado).
- Analises, painel: os 14 graficos vem em grupos com titulo (Executadas, Cadastradas, Pendentes,
  Emitidas), na mesma ordem; os dois de prazo viraram "Prazo das pendentes (percentual)" e
  "(quantidade)"; os botoes de periodo dizem o calendario ("Mes civil", "Ultimo mes civil
  completo", "Ultimo mes ISO completo"). Analise customizada: a janela de alerta explica que vale
  so para aquela analise. Relatorio de executadas: "Periodo:" antes de Semana/Mes/Ano e "Fechar"
  no canto.
- Abas do SAM: com uma pagina do SAM na frente, a busca, a tabela e os detalhes continuam a
  esquerda e o SAM abre numa coluna a direita, na altura toda abaixo da busca, com divisor
  arrastavel (antes o SAM tomava a janela inteira e parecia outro programa). "Consulta" volta ao
  layout de sempre, com as abas do SAM em cima para voltar.
- Detalhes (painel de baixo): o diagrama de relacoes tem um cabecalho "Relacoes (n)" que o recolhe
  e mostra de novo; recolhido vale so ate fechar o programa. Preferencias > Detalhes: "Diagrama de
  relacoes aberto ao iniciar" (padrao ligado) e "abaixo dos campos" (padrao acima).
- Detalhes, Campos: nomes, local, anomalia e outros campos medios nao sao mais cortados na primeira
  linha. Opcao nova "Campos compactos (colunas pela largura)" (padrao desligado): 1 a 4 colunas
  pela largura do painel, campos longos em linha inteira (so no painel; a janela de detalhes nao
  muda).
- Exportar lista (CSV da tabela): o arquivo sai com BOM UTF-8 e fim de linha CRLF, como o Python e
  o CSV do grafico; o Excel do Windows abre os acentos certos (antes sem BOM e com LF).
- Abas do SAM: se o site pedir senha pelo navegador (HTTP 401), o pedido e recusado e a barra da
  aba mostra "Pedido de senha do site recusado: ... - use Abrir no navegador" (antes abria a janela
  de senha do WebEngine). O login do SAM e pelo formulario dele e nao muda; senha de proxy segue
  como antes.
- Pacotes Windows e macOS: sai o plugin de posicao NMEA (`qtposition_nmea`), que pedia o Qt Serial
  Port (fora do pacote) e nunca carregava; o programa nao usa posicao.
- Fechar o programa com um download ou PDF do SAM ainda gravando mostra "Fechando quando o download
  ou o PDF do SAM terminar" (antes so "Cancelando..."); ele continua esperando, para o arquivo nao
  ficar cortado.
- Analises, analise customizada: o grafico tem o dobro da altura (760 px em vez de 380), texto
  maior (eixos, nomes e numeros de 10 para 14 px, titulo de 14 para 18 px) e o PNG/SVG sai com 3
  vezes os pixels (antes 2). O titulo fica so metrica e periodo ("SSAs executadas de 202645 a
  202648"; antes "... em Setor e pessoa (Execucao)"), e o arquivo exportado sugere esse nome
  ("ssas-executadas-de-202645-a-202648-<data>.png", antes "analise-<data>"). Os nomes da legenda
  ficam em colunas de largura igual. Opcao nova "Legenda": no grafico (padrao) ou separada dele,
  em ordem alfabetica por setor, por divisao ou geral. Os botoes do cartao (Exportar CSV, PNG,
  SVG, Mostrar tabela) tambem passam a 14 px; os graficos do painel nao mudam.

## 0.9.105 - 2026-11-30 (tag `v0.9.105`; notas em `docs/release-notes-v0.9.105.md`)

### Adicionado

- Abas do SAM: zoom com "-", "+" e o percentual (clique volta a 100%) na barra da aba, e Ctrl++,
  Ctrl+- e Ctrl+0 na aba da frente; um zoom so para todas as abas, de 25% a 500%.
- Abas do SAM: botao "Downloads (n)" com a lista dos downloads e PDFs da sessao (nome e
  andamento). Nada abre sozinho: "Abrir" abre o arquivo so quando clicado e "Abrir pasta" abre a
  pasta. Programa, instalador, script, biblioteca ou imagem de disco (.exe, .msi, .bat, .cmd,
  .ps1, .vbs, .js, .sh, .deb, .dmg, .dll, .iso e outros; no Linux tambem arquivo com permissao de
  execucao) nunca e aberto pelo programa: so "Abrir pasta". Uma pasta abre com qualquer nome.

### Alterado

- O numero da SSA segue uma regra so no programa todo: exatamente 9 digitos. "Abrir SSA
  selecionada" (navegador ou aba) recusa outro numero.
- Abas do SAM: fechar o programa espera um download ou PDF que ainda esta sendo gravado (ate o
  fechamento forcado), para o arquivo nao ficar cortado.
- Compactar DB e `--reset-db` compactam tambem `ssas.import.db` e `ssas.analytics.db`, nao so
  `ssas.db` (no banco real, o `ssas.import.db` tem cerca de 360 MB).
- Preferencias com duas janelas abertas: as mudancas de cada uma dentro de larguras de coluna,
  filtros por coluna, filtros salvos, atualizacao do SAM e importacao tambem sao mantidas (antes
  valia o objeto inteiro da ultima a salvar); a gravacao usa uma trava de arquivo, e um arquivo
  que ficou ilegivel nao e mais sobrescrito: o erro aparece.

### Corrigido

- Linha do tempo: a segunda situacao vista no mesmo minuto mantem a hora do relatorio, e o tempo
  da anterior fica certo; uma situacao encerrada (STE, SCA) fica por ultimo no seu instante (antes
  podia aparecer antes da aberta; a aberta sem hora do relatorio continua primeiro); duas esperas da
  mesma situacao e esperas sobrepostas viram faixas proprias, sem faixa de 0 s; um "Desde" igual
  ao fim da espera anterior conta; horas, minutos ou segundos fora da faixa ou com outro
  separador nao valem como hora.
- Configuracao inicial de dados que falha ou e cancelada desfaz o que fez na pasta de dados:
  apaga os bancos auxiliares novos e devolve o nome dos arquivos guardados como `.anterior-` e do
  `ssas.db` que nao era banco SQLite (`.corrompido-`); a mensagem de erro nao mostra caminhos (vao
  para o log).
- Importacao de planilha exportada do SAM: situacao com acentos ou com espacos diferentes antes
  do " - " e setor executor em minusculas passam a ser aceitos.
- Abas do SAM: uma janela de fora do SAM aberta por uma aba e recusada nessa aba, mesmo com outra
  aba ou "Consulta" na frente; uma falha ao gravar a lista de arquivos salvos aparece como aviso
  da aba, em vez de travar todas as abas em erro; o caminho do PDF salvo usa a barra do sistema;
  a falha ao abrir no navegador diz "o sistema" (antes "o Windows", tambem no Linux); falha ao
  abrir as abas ou SSA invalida mostram uma janela de aviso.
- Preferencias: valor de tipo errado dentro de um grupo (ex. `sam_refresh.interval_minutes`) e
  numero com casas decimais onde se espera inteiro tambem sao avisados.
- CLI: `--columns` ou `--sort` com coluna desconhecida saem com codigo 2 (comando a corrigir),
  como os outros erros de digitacao.
- Exportar SVG: se o grafico deixar de existir enquanto a imagem e gerada (janela fechada), a
  exportacao falha com aviso no log em vez de ler o grafico ja fechado.
- Pacotes: o pacote Arch leva as pastas do WebEngine; o pacote Windows confere todos os arquivos do
  WebEngine e abre o programa empacotado antes de publicar; `configure-dev.sh` aceita Qt 6.12.0
  escolhido explicitamente, como o Windows.

## 0.9.104 - 2026-11-30 (tag `v0.9.104`; notas em `docs/release-notes-v0.9.104.md`)

### Adicionado

- Menu SAM (so Windows MSVC) (e Linux: linha abaixo): o SAM abre em abas dentro da janela
  principal, no lugar da janela
  separada da linha abaixo. Cada item "no programa" abre uma aba; link ou formulario que abre nova
  janela vira aba nova, e "Consulta" volta para a pesquisa. Download, anexo e imprimir (PDF) vao
  para a pasta Downloads, e cada arquivo salvo entra na lista `sam_saved_files.jsonl` da pasta de
  configuracao. Dentro do app so abre o endereco do SAM (https, mesmo servidor e porta); o resto vai
  para "Abrir no navegador". O app nao guarda senha: so os cookies do SAM. Usa o Qt WebEngine, que
  ainda so existe para o Qt 6.12.0: o build Windows usa 6.12.0 escolhido com `-QtDir`.
- Abas do SAM tambem no Linux (pacote Debian amd64): o mesmo comportamento da linha acima. O Qt
  6.12.1 do Linux tambem nao tem WebEngine, entao o pacote Debian com as abas usa o Qt 6.11.1 com
  os modulos WebEngine, Positioning e WebChannel. O pacote leva o processo do WebEngine e os
  recursos dele.
- (Substituido pela linha acima, nunca publicado: a janela separada com Qt WebView saiu.) Menu SAM
  (so Windows MSVC, primeira versao para teste): "Abrir SAM no programa" e "Abrir SSA
  selecionada no programa" abrem o SAM numa janela do proprio app, com Voltar, Recarregar e Abrir no
  navegador (para imprimir ou baixar). A janela fica so no servidor do SAM, nao segue a tabela e
  fechar minimiza, para o login do SAM durar enquanto o app estiver aberto. Os itens antigos
  continuam abrindo o navegador.
- Linha do tempo e Transicoes: uma espera encerrada que nenhuma planilha viu (registro de desvio,
  parcial ou espera com "Tempo Total / Ate" preenchido e nenhuma planilha da SSA no periodo) vira
  uma faixa propria, marcada "pelo registro", do inicio ao fim do registro e com o tempo exato
  (salvo quando a planilha logo antes ou logo depois ja mostra a mesma espera).
- Linha do tempo: duas situacoes vistas no mesmo minuto seguem o "Desde" do relatorio, quando ele e
  a hora de entrada da situacao; sem ele continua a ordem alfabetica.
- Painel de baixo: aba "Transicoes" ao lado de "Linha do tempo", com o mesmo diagrama da janela de
  detalhes, Copiar e PNG.
- Preferencias > Detalhes: "Acompanhar a janela" faz a largura do painel de detalhes ser uma
  proporcao da janela (1 a 50%); desligado, vale a largura fixa de antes. "Largura detalhes" ganhou
  dica com os limites reais.
- Analise customizada, "Situacao atual": botao "..." para escolher entre os 26 codigos do catalogo;
  um codigo desconhecido aparece em vermelho e bloqueia "Gerar grafico".
- Janela de detalhes: o painel do grafo de derivadas cresce ate mostrar o diagrama inteiro (antes
  ficava fixo em 290 px e rolava a partir de 4 filhas).
- Diagrama de transicoes, grafo de derivadas e graficos da analise: os botoes PNG (e SVG da
  analise) oferecem fundo claro ou escuro e gravam no dobro da resolucao da tela, com texto
  legivel em qualquer tema; a tela nao muda de cor durante a exportacao. O SVG da analise continua
  sendo uma imagem embutida, agora com o dobro de pixels, nitida ao ampliar.
- CLI: `--rescan`, `--force-rescan` e `--incremental-rescan` mostram no stderr a planilha em
  andamento (`HH:MM:SS planilha N de M: arquivo`), os avisos e as demais etapas, como a barra de
  progresso do app; antes a releitura completa (cerca de 1h40 no banco real) ficava muda ate o fim.

### Alterado

- Build Windows (2026-11-29, dono): o build reaproveita o Qt da pasta de build ate um novo `-QtDir`
  ou `-QtRoot`; antes, `-Toolchain msvc` sem `-QtDir` voltava ao Qt 6.12.1 e o app saia sem as abas
  do SAM.
- Qt (2026-11-29, dono; so no Windows, `tools/configure-dev.ps1`): Qt 6.12.0 escolhido
  explicitamente (`-QtDir`) passa a ser aceito, com
  aviso, porque o Qt WebEngine das abas do SAM ainda nao saiu para o 6.12.1. A busca automatica
  continua pulando o 6.12.0.
- (Substituido em parte pela linha acima: o Qt 6.12.0 escolhido explicitamente passa a ser aceito,
  com aviso.) Qt: a compilacao prefere Qt 6.12.x a partir de 6.12.1 (LTS) e, sem ele, usa o maior Qt
  6.11.x instalado; Qt 6.12.0 nao e aceito. O CI e o release passam a instalar Qt 6.12.1. Um
  Qt mais novo escolhido explicitamente continua aceito com aviso.
- Ordem padrao da lista (por numero da SSA): as encerradas SCA, SCC, SES e STE vao todas para o
  fim, como no app Python; antes so a STE ia. No banco real, as 6.213 SSAs abertas passam a ocupar
  sozinhas o topo da lista (antes 1.387 encerradas apareciam no meio delas). O indice da ordem e
  refeito uma vez na primeira importacao depois da atualizacao (cerca de 0,3 s); ate la a lista
  fica mais lenta ao trocar de pagina (cerca de 0,2 a 0,3 s).
- (Substituido em parte pelas linhas abaixo: as esperas tambem usam a hora do relatorio e o rotulo
  "primeira planilha" saiu.) Linha do tempo e transicoes da SSA: quando o relatorio diario traz
  "Tempo Total / Desde" e esse
  horario e coerente (depois da ultima vez em que a SSA foi vista no estado anterior e nao depois
  da primeira planilha do novo estado), a entrada na situacao usa esse horario em vez da data da
  primeira planilha. Por enquanto so para SEE, SPG, SAS e APL. Cada horario diz de onde
  veio ("hora do relatorio" ou "primeira planilha"), tambem no PNG e no SVG, e o tempo entre as
  situacoes usa os horarios mostrados. Dados antigos passam a ter o horario depois de reprocessar
  todas as planilhas.
- Linha do tempo e transicoes: o rotulo "primeira planilha" sai. Sem a hora do relatorio, a tela
  mostra o intervalo em que a mudanca aconteceu ("entre 16/11/2026 14:28 e 16/11/2026 17:11":
  ultima planilha na situacao anterior e primeira nesta; "ate ..." na primeira situacao da SSA), e
  o tempo entre situacoes ganha "~" quando e aproximado. A hora do relatorio tambem e aceita quando
  vem numa planilha posterior da mesma situacao (no banco real de 2026-11-24, de 5.004 para 7.768
  situacoes com a hora exata). Cada situacao da linha do tempo mostra quanto tempo a SSA ficou
  nela; a atual conta ate a ultima planilha.
- Linha do tempo e transicoes: as esperas (AAT, AMP, AIM, APV, ADM, AAD, ASL, ACS, ASO, ALE,
  ACC) tambem usam a hora do relatorio: o "Desde" da Execucao Parcial ou o inicio do desvio,
  parcial ou espera ainda aberto da mesma situacao, ja gravados no banco (sem reprocessar
  planilhas). No banco real de 2026-11-24, 2.565 de 3.071 entradas em espera ganham a hora
  exata.
- Banco de dados menor: os valores de cada planilha como chegaram (antes `ssa_source_values` e
  `ssa_source_files` dentro de `ssas.db`) passam para `ssas.import.db`, com os mesmos dados e a
  procedencia guardada por numero. A primeira importacao depois da atualizacao faz a mudanca uma
  vez; o arquivo `ssas.db` so encolhe depois de "Compactar DB". No banco real medido, `ssas.db`
  passa de cerca de 1,8 GB para cerca de 385 MB e `ssas.import.db` ganha cerca de 223 MB.
- Configurar dados: o banco criado a partir de planilhas leva o seu `ssas.import.db`. Um
  `ssas.import.db` que ja estava na pasta de dados e guardado como
  `ssas.import.db.anterior-<data>`, como ja acontecia com o arquivo de analytics, e a
  configuracao para sem mexer em nada se houver um journal pendente ao lado de um deles.

### Corrigido

- Preferencias: um valor de tipo errado no `preferences.json` usa o padrao e o app avisa qual
  chave; antes trocava em silencio. Com duas janelas do app abertas, cada uma grava so o que
  mudou, sem apagar a mudanca da outra (antes valia a ultima a salvar).
- Linha do tempo, esperas: um desvio ja encerrado nao conta mais como aberto. O campo "Ate" do
  registro de desvio e o prazo (inicio + 1 a 3 anos); o fim real e o segundo "Ate", que agora
  decide se o registro estava aberto na primeira planilha da espera.
- Filtros por coluna: a dica dizia "~ contem", mas o `~` compara o valor inteiro, com "." valendo
  qualquer letra; a dica agora diz isso. O comportamento nao mudou.
- Log da importacao: cada aviso mostra o total real e no maximo 20 exemplos ("e mais N"); antes uma
  planilha com milhares de linhas ruins gravava todas numa linha, e "SSA(s) sem data_cadastro"
  contava menos quando a celula da data nao existia.
- Abas de pesquisa: fechar a aba ativa vai para a aba da esquerda, e fechar outra aba mantem a que
  esta aberta; antes sempre voltava para a primeira aba.
- CLI: comando mal digitado (opcao invalida, combinacao proibida, `--page 0`, banco inexistente)
  sai com codigo 2; falha durante a execucao continua com 1. `--page` menor que 1 e recusado com
  mensagem (antes mostrava a pagina 1 sem aviso).
- Analises (Painel e Analise customizada): o ano do "Periodo mensal" aparecia como "2.026" no
  Windows em portugues; agora "2026", como os outros campos de ano.
- Executavel portatil do Windows: ao fechar o programa nao sobra mais uma pasta vazia
  `nsXXXX.tmp\app` na pasta temporaria do usuario a cada abertura.
- Graficos da analise: a etiqueta de uma barra baixa, desenhada abaixo dela, nao fica mais por
  cima do nome da categoria; com etiquetas, os nomes das categorias descem uma linha.
- Exportar (analise em CSV/PNG/SVG, lista de SSAs, filtros, grafo e transicoes): o dialogo de
  salvar sugere em Documentos um nome com data e hora, como `analise-2026-11-24_11-52-30.png`,
  para uma exportacao nova nao sobrescrever a anterior.
- CLI `--reset-db`: volta a apagar os valores de origem das planilhas, que desde esta versao
  ficam em `ssas.import.db`; `--reset-db --keep-history` continua mantendo.
- Exportar PNG/SVG: o menu de fundo claro/escuro abre abaixo do botao, alinhado pela direita,
  em vez de comecar na borda direita dele. Os botoes de exportar ficam desligados enquanto uma
  exportacao grava, para um segundo pedido nao trocar o arquivo do primeiro.
- Importacao de planilha exportada do SAM (desligada por padrao): linhas com situacao ALE, ASL ou
  SCC eram recusadas, porque essa importacao tinha uma lista propria de situacoes com AIP e ASI no
  lugar de ALE e ASL e sem SCC; uma linha so com a descricao ficava com o codigo errado. Agora ela
  usa o catalogo de 26 situacoes do app (no banco real, 1.462 SSAs tem essas situacoes).
- Pacote Windows (zip, instalador e portatil): deixa de levar o arquivo de compilacao
  `SsaConsultaRapida/ssa_consulta_rapida_qml_module_dir_map.qrc`, que trazia o caminho da pasta
  onde o pacote foi compilado (num pacote local, com o nome do usuario). O app nao usa esse arquivo.
- Ajuda > Sobre e `--version`: o "Kit Qt" que fica dentro da pasta do usuario aparece como `~/...`
  (por exemplo `~/6.11.1/gcc_64`); antes o programa levava o caminho com o nome do usuario, como
  nos pacotes Debian compilados localmente.

## 0.9.103 - 2026-11-23 (tag `v0.9.103`; notas em `docs/release-notes-v0.9.103.md`)

### Corrigido

- Abrir o programa podia falhar ao carregar os dados com "Falha ao confirmar a operacao no banco de
  dados" (banco travado). Cada abertura gravava no banco uma confirmacao vazia que, com outra
  leitura em andamento por mais de 3 s, era recusada. Agora a abertura so le o banco quando o
  resumo de derivadas ja existe. O defeito vinha de versoes anteriores, nao da 0.9.102.
- "Carregar outro banco" abre na pasta do banco em uso, nao em Downloads.

## 0.9.102 - 2026-11-23 (tag `v0.9.102`; notas em `docs/release-notes-v0.9.102.md`)

### Corrigido

- Detalhes da SSA (painel e janela): os nomes dos campos nao sao mais cortados ("Resp.
  Programacao", "Descricao Execucao"). A coluna dos nomes acompanha o maior nome mostrado (ate 40%
  da largura) e usa o nome completo quando o catalogo tem um (Situacao, Localizacao, Emissao,
  Executor, Qtd Derivadas, Derivada da SSA, Descricao Local, Equipamento).
- Ordem padrao dos detalhes: "Descricao Execucao" logo apos "Resp. Execucao"; "Data Planilha"
  penultima e "Arquivo" sempre por ultimo, mesmo com campos fora da ordem preenchidos. Quem nunca
  mudou a ordem passa a ter a nova; uma ordem escolhida pelo usuario e mantida.
- Detalhes da SSA (painel e janela): botao direito num campo abre o menu Copiar selecao, Copiar
  valor, Copiar campo e valor, Copiar todos os campos e Selecionar tudo (a versao C++ nao tinha o
  menu que a versao Python herdava do QTextBrowser). Toda copia, inclusive Ctrl+C, mostra "Copiado"
  junto ao campo; no painel tambem "Texto copiado" na barra de status.

## 0.9.101 - 2026-11-16 (tag `v0.9.101`; notas em `docs/release-notes-v0.9.101.md`)

### Corrigido

- Importar planilhas so com a planilha "SSAs Derivadas e Relacionadas": a janela da importacao
  mostra o resumo (arquivos examinados e aplicados, derivacoes ativas), a linha da planilha com
  as ligacoes aceitas e descartadas e os avisos. Antes ficava vazia, so com o log de 3 linhas, e o
  relatorio exportado saia com as secoes sem conteudo.
- Planilha XLSX com uma celula alem da coluna 512 seguida de celulas sem referencia de coluna:
  essas celulas eram gravadas na coluna A; agora sao ignoradas como a primeira.
- Importacao no Linux e no macOS: o nome provisorio usado para apagar uma planilha ja arquivada
  passa a ser aleatorio (antes era o numero do processo).
- Analise customizada: botao "Mes atual ate agora" (da primeira semana ISO do mes ate a semana
  atual). Escolher o mes atual ou um mes futuro no combo atualiza as semanas e o combo mostra o mes
  aplicado (antes ficavam as semanas do ultimo mes completo); depois de "Ano ate agora", mudar o
  ano ou usar "<" nao da mais erro. A legenda do grafico mostra as iniciais (ou o setor) das barras.
  Ainda aberto: sobreposicao entre etiquetas e valores no grafico (ver pendencias).
- Pacote Windows: com o programa aberto a partir de `final\`, gerar um pacote novo apagava parte
  da entrega anterior (instalador, `release.json`, `SHA256SUMS`). Agora a troca falha inteira e
  `final\` fica intacta; feche o programa e gere de novo.

## 0.9.100 - 2026-11-16 (tag `v0.9.100`; notas em `docs/release-notes-v0.9.100.md`)

### Corrigido

- macOS Intel: o pacote volta a ser gerado. A 0.9.99 usava uma leitura de numero decimal que a
  Apple so oferece a partir do macOS 26, e o build Intel parava; a tag `v0.9.99` ficou sem
  release. Mesmo conteudo da 0.9.99 em todos os sistemas.

## 0.9.99 - 2026-11-15 (tag `v0.9.99` em 2026-11-16, release publico gerado pelo CI; antes da tag: sem tag, pacotes locais Windows e Debian; notas em `docs/release-notes-v0.9.99.md`)

### Adicionado

- Preferencias em abas: Aparencia (tema, densidade, personalizar), Detalhes (mostrar, largura,
  ordem dos campos), Tabela (colunas e larguras), Filtros avancados (quais campos a aba Avancados
  mostra, o mesmo do botao "Campos...") e Importar planilhas (linhas por lote, espera SQLite).
  Nenhuma opcao mudou de nome ou de efeito.
- Preferencias: "Linhas por pagina" na aba Tabela (o mesmo valor do paginador da aba de busca
  aberta) e aba "Atualizacao SAM" com as mesmas opcoes do dialogo do menu SAM. "Atualizar agora"
  continua no dialogo do menu SAM.
- Preferencias, aba "Atualizacao SAM": botao "Atualizar agora", o mesmo do dialogo do menu SAM
  (que continua la), habilitado so com a atualizacao SAM ligada e sem outra tarefa rodando.
- Macro, janela do grafico de executadas: botoes "Semana" (semana ISO atual), "Mes" (semanas do
  mes atual) e "Ano" (semanas do ano ISO atual) refazem o relatorio com esse periodo, sem mudar
  os filtros da grade. Escolher a macro de novo no combo volta ao periodo do card "Semana
  execucao" (ou ao mes atual sem ele). A opcao "Exibir o grafico e somente o grafico" passou a se
  chamar "Grafico SSA Executadas". O card Macro mostra so o periodo ("Mes atual", "Semana
  202646", "Ano 2026", "Execucao 202640-202645") em vez de "N linhas agrupadas ...", e so
  "Desatualizado" quando a grade mudou depois do relatorio.
- Janela de detalhes (duplo clique): abas Detalhes, Linha do tempo e Transicoes. Transicoes
  mostra cada mudanca de situacao da SSA como um diagrama (de uma situacao para a seguinte, com o
  tempo entre as planilhas que mostraram cada uma), com Copiar (SVG) e PNG como o grafo de
  derivadas. As datas sao as da primeira planilha diaria que mostrou a situacao, nao o horario
  exato do SAM.
- Linha do tempo: a mais nova em cima; sem a linha "visto em", sem os rotulos "situacao:" e
  "responsavel:" (fica so o valor), sem "#" no nome do evento e sem segundos nas datas.
- Resumo dos filtros: a busca geral aparece com uma etiqueta por termo, do jeito que a consulta
  le cada um ("Busca: contem TRAFO", "Busca: comeca com IEE", "Busca: exclui SCA", "igual a",
  "diferente de", "termina com"); o "x" de uma etiqueta tira so aquele termo. A virgula
  automatica depois de uma pausa nao foi feita (decisao do dono, item 18).
- Ajuda > Ajuda: texto novo para o usuario, em arquivos .txt dentro do programa: visao geral dos
  menus, pastas e arquivos (onde salva), como importar, busca e filtros, significado de cada
  situacao e divisoes com seus setores.
- Filtros: um valor com virgula escolhido na lista (ex. "LEIVA CASCO, SEVERIANO", "79 - RISCO
  IMINENTE, ...") vira um valor so; antes a virgula partia o filtro em dois. Para digitar uma
  virgula dentro do valor use `\,`; `\\` e uma barra invertida (escrito tambem na Ajuda).
- Colunas: arrastar pela alca "..." em Configurar colunas e pela borda esquerda do cabecalho da
  tabela agora muda a ordem; antes o arrasto voltava sem mover nada.
- CLI `--reset-db` agora apaga tudo o que veio das planilhas: SSAs, historico (eventos, valores
  de origem, situacoes), derivadas, contagens e o registro da importacao, alem das analises.
  `--reset-db --keep-history` mantem o reset anterior (so a tabela de SSAs e as analises).
  Substitui a decisao P105 (2026-11-09), que mantinha as derivadas no reset.
- Importacao: uma consolidacao pendente cuja planilha foi apagada, salva de novo ou ficou fora
  da pasta de entrada deixa de travar todas as importacoes seguintes; a linha sai do diario
  com aviso no log (`discarded=N`).
- Importacao: falha no sync de uma planilha de derivadas agora termina a importacao como falha
  (antes saia como sucesso com aviso) e nao deixa a copia oculta `.ssa-staged...` na entrada.
- App portatil (Windows): trocar de banco ou terminar a configuracao de dados reabre o app
  pelo proprio portatil (`SSA_PORTABLE_LAUNCHER`); cada instancia tem sua pasta temporaria e a
  antiga apaga so a sua ao sair. Antes, a instancia nova rodava da pasta que a antiga apagava.
- Linha do tempo: "Cancelar tudo" para a consulta da aba Linha do tempo, e fechar o app espera
  ela terminar em vez de travar a saida depois de anunciar que estava pronto.
- Busca geral: o texto digitado se aplica sozinho 2 s depois da ultima tecla; Enter e o botao
  continuam aplicando na hora. Antes, mudar de pagina ou ordenar com texto digitado e nao
  aplicado buscava algo que a tabela nao mostrava.
- Build Windows: o build limpo confere o CMake (3.25+) e o Qt que vai usar antes de apagar a pasta
  anterior; se faltar algo, a pasta fica intacta. O pacote grava CMake e Ninja que geraram a pasta
  de build (antes vinham do PATH; esta maquina tem tres CMakes e dois Ninjas) e falha se qualquer
  versao do `release.json` sair vazia. Os testes do pacote (`PackageWindows.Tests.ps1`) voltaram a
  passar e rodam no CI em Windows PowerShell 5.1.
- Build Windows: `-QtDir` aceita um Qt 6 mais novo que a familia preferida (ex. 6.12) como escolha
  explicita, com aviso; a descoberta automatica continua so na familia de `tools/qt-detect.conf`
  (6.11) e um Qt mais antigo continua recusado. Decisao do dono 2026-11-11.
- Pacote Windows: se `final\` nao pode ser trocado (app aberto a partir dele, antivirus), a entrega
  anterior fica inteira (P76: o rollback apagava `final\` e `current.json`); uma copia anterior que
  nao pode ser restaurada fica guardada para recuperacao manual, e um stage travado depois da
  publicacao vira aviso. O pacote segura a trava da pasta Release do build ate a limpeza, e o
  `make_clean.ps1` recusa limpar enquanto um build segura uma trava.
- Testes Windows: o ctest roda cada teste com o Qt e o SQLite com que a pasta foi configurada, na
  frente do PATH; antes os testes compilados com Qt 6.11.3 carregavam o 6.11.1 do PATH da maquina.
  O pacote nao muda: ele ja leva o proprio Qt ao lado do executavel.
- Build: miniz e Catch2 compilam dentro de cada pasta de build (antes Debug e Release, amd64 e
  arm64 gravavam os mesmos .obj e .lib em `.deps-cache`); fontes fixados por commit, nao por tag.
- Pacote Windows: o `windeployqt` vem do Qt que compilou o build (antes vinha do primeiro do PATH,
  que nesta maquina e o 6.11.1) e o pacote falha se o `Qt6Core.dll` copiado for de outra versao.
  `release.json` passa a gravar `qtVersion`, `cmakeVersion`, `ninjaVersion` e o `compilerVersion`,
  que antes saia vazio. Build Windows reconfigura quando o Qt guardado no cache foi desinstalado, e o
  `BUILD_INFO.txt` mostra o Qt e o CMake usados.
- Build: uma suite de testes vazia agora falha (presets com `noTestsAction: error`, pacote e smoke
  Windows com `--no-tests=error`); antes `ctest --preset dev` no Windows olhava uma pasta antiga sem
  testes e saia como sucesso. CMake minimo 3.25 (schema 6 dos presets). `-Preset .`/`..` recusado
  antes de apagar qualquer pasta.
- Build Windows: `scripts/build-windows.ps1` (e o incremental em `lazy_scripts`) recusa um
  segundo build na mesma pasta enquanto o primeiro roda ("Another build is running in ...");
  dois builds juntos na mesma pasta causaram o LNK1120 de 2026-11-11.
- Repositorio: `.gitattributes` fixa LF em todo clone; o clone Windows deixa de misturar CRLF e
  LF e os avisos "LF will be replaced by CRLF" somem.

- Importacao cria `ssas.import.db` ao lado do banco: registra cada linha das planilhas por
  impressao digital (versao nova ou "vista de novo"), base para a importacao mais rapida e o
  banco de consulta menor (P103). O app nao le este arquivo; ele se refaz das planilhas e fica
  fora dos backups de distribuicao.
- Configuracao de dados (copiando um banco) e `scripts/install-new-database.ps1` levam o
  `ssas.import.db` junto com o banco, para o registro da importacao nao recomecar (P103).
- Detalhes: aba "Linha do tempo" com as faixas de situacao da SSA (visto de/ate, nas
  planilhas diarias) e cada estado de cada evento (parciais, desvios, reprogramacoes,
  esperas), na ordem do tempo; copias que so mudam nos tempos do relatorio viram uma linha.

- Importacao guarda cada dia em que uma planilha mostrou a SSA em uma situacao
  (`ssa_situacao_observations`): a volta a um estado anterior (ex. AMP > SEE > AMP em execucoes
  parciais) deixa de se perder. Para preencher o historico das planilhas ja importadas, rode
  uma releitura completa.
- Importacao registra no log toda linha descartada sem numero e sem descricao, tambem em abas
  de eventos, como o Python; o banco nao muda.
- Siglas de situacao: o significado aparece tambem com foco do teclado e e lido pelo leitor
  de tela.
- Importacao avisa, sem erro, quando aparece um setor fora do cadastro SAM (ex. IEE5): um aviso
  por setor no relatorio da importacao; a SSA e importada com o setor como veio.
- Significado das siglas de situacao no mouse over: os botoes rapidos de situacao e a coluna
  Situacao da tabela mostram "STE - Servico Terminado" (as 26 siglas do Manual G05, como no
  Python).
- Pesquisas em abas: Arquivo > Abrir pesquisa em nova aba guarda todas as linhas e valores
  do resultado aplicado numa aba "Pesquisa N", que nao muda com importacoes ou atualizacoes
  posteriores. Cada aba permite filtrar, ordenar e mudar colunas sem alterar o banco ou as
  preferencias; "Fechar aba" e o X voltam a "Pesquisa atual".

### Alterado

- Ajuda > Guia de instalacao abre o novo `docs/instalacao.txt` (como instalar no Windows, macOS
  e Linux, primeira abertura, atualizar), que os pacotes levam em `doc/`. O README do
  repositorio virou uma descricao do programa para quem usa (tela, busca e filtros, importacao,
  analises, pastas); as notas de desenvolvimento sairam dele.

- Menu: "Historico de logs e erros" saiu de Ajuda e foi para Manutencao, em grupo proprio. Ele
  fica acessivel mesmo com uma aba congelada ativa; os outros itens de Manutencao seguem
  desabilitados nesse caso.
- Barra de busca: os botoes de desfazer, limpar e aplicar (Enter) mostram o simbolo maior e
  sem corte.
- Preferencias: "Ordem dos campos..." escolhe a ordem dos campos da SSA no painel inferior
  esquerdo e na janela de detalhes (uma ordem para os dois). Aplica e salva na hora;
  "Restaurar padrao" volta a ordem de antes. Campos sem posicao entram na ordem pelo "+".
- Tabela: botao direito numa celula oferece "Filtrar igual a <valor>" (troca o filtro daquela
  coluna) e "Filtrar diferente de <valor>" (acrescenta a exclusao). Vale tambem em aba
  congelada; desabilitado em celula vazia e na contagem de derivadas.
- Janela de detalhes: o diagrama de derivadas fica na horizontal sempre que cabe no painel
  (ex. 1 origem e ate 3 filhas no tamanho padrao); antes ficava sempre na vertical abaixo de
  900 px de largura.
- Analise customizada com pessoas: cada pessoa so aparece nas divisoes e setores onde tem SSA
  (e entra sozinha no setor novo quando muda). A caixa "Incluir pessoas sem ocorrencias" volta
  a mostrar todas as combinacoes. "Ocultar categorias sem ocorrencias" tambem esconde series
  so com zero (barras, tabela e legenda); barras agrupadas so reservam espaco para quem tem
  valor; legendas com muitas linhas aumentam o card em vez de vazar, nomes longos sao
  encurtados e ha 12 cores distintas (antes 6, repetindo).
- Filtros avancados: botao "Campos..." (so na aba Avancados) escolhe quais cards aparecem;
  "Mostrar todos" volta ao padrao. A escolha fica salva. Um card com filtro ativo continua
  na tela mesmo desmarcado, marcado "(filtro ativo)" na lista.
- Analise customizada: campo "Situacao atual" (ex. `ADM` ou `ADM, AAD`) conta as SSAs por
  divisao/setor/pessoa so nesses estados, nas metricas Cadastradas, Executadas e Emitidas. O
  banco guarda so o estado atual: "Cadastradas + ADM" sao as cadastradas no periodo que estao
  em ADM hoje. Nas metricas de estoque o campo fica desabilitado.
- CLI: um comando de manutencao ou reescaneamento junto com opcao de busca (`--search`,
  `--page`, `--sort`, `--columns` e afins) ou com um argumento solto (ex. um caminho sem opcao)
  agora e recusado; antes a opcao era ignorada em silencio (`--clean-data --search STE` limpava
  tudo).
- Menu "Limpar referencias orfas" virou "Contar referencias orfas" (GUI e
  `--clean-orphan-derivations` da CLI): informa quantas SSAs apontam em "Derivada de" para uma
  SSA fora do banco e nao altera mais o banco (a coluna vem do SAM). O link da tabela continua
  abrindo a SSA mae no SAM.
- Importacao registra no log (nivel info) o tempo de cada fase da importacao (leitura,
  mapeamento, valores de origem, agrupamento, gravacao) e fica 3 a 5% mais rapida: o texto
  sem acento dos eventos deixa de passar pela conversao Unicode; o banco gerado e o mesmo.
- Importacao: uma contagem com numero que nao e inteiro (ex. "2.5") em Reprogramacoes, Total de
  Reprogramacoes ou Numero de Desvios nao recusa mais a planilha nem trava a releitura completa:
  fica vazia, o texto da planilha e guardado nos valores originais e a importacao mostra um aviso
  com aba, linha e valor. Antes a planilha inteira era recusada, como no Python.
- Importacao completa usa menos memoria: na releitura das 2.119 planilhas o pico caiu de
  4,4 para 3,7 GB e o patamar de 3,3 para 2,6 GB; o banco resultante tem as mesmas linhas.
- Janela de importacao: agora e uma janela propria, nao modal, que pode ser movida, maximizada
  e fechada pelo X a qualquer momento sem cancelar a operacao. Abre maior (ate 1120x700,
  limitada a tela) e pode ser reaberta em Importacao > Relatorio da importacao. O relatorio
  por arquivo usa tabela visual com contadores alinhados, resumo legivel e motivos por planilha.
  Exportar salva o relatorio completo com tamanho, data de modificacao e log; listas virtualizadas
  mantem o redimensionamento rapido mesmo em importacoes grandes.
- Resumo da importacao: os numeros principais ficam no fim do painel, abaixo de uma linha:
  Total de SSAs, SSAs atualizadas, SSAs novas, SSAs no banco antes e depois, e Tempo total.
  O botao Ajuda, ao lado de Exportar, explica cada campo do relatorio.
- Analises e relatorio de executadas: a divisao vem do prefixo do setor, com qualquer
  numero, pelas areas do Relatorio de Membros de Setores do SAM (IEEx = SMIN, MELx = SMME,
  IEQx = SMIE, ILAx = SMIL, MEGx = SMMG, IMAx = SMIT, IMEx = SMIM, ISIx = SMIS, MAMx = SMMA,
  MCIx = SMMC, METx = SMMT, MMUx = SMMU, OPSx = OPSP, OSAx = OPS, OSEx = OPSE, OSHx = OPSH,
  OSOx = OPSO, OUEx = OPUE, OUOx = OPUO, SOAx = OP). Setores de departamento e
  superintendencia (IDE0, MAS0, MDE0, SMA0) continuam pelo proprio prefixo.
- Faixa de filtros aplicados: reserva espaco abaixo das etiquetas para a barra de rolagem,
  que nao cobre mais o texto no mouse over.

### Corrigido

- Macros de executadas, "Mes atual" (sem faixa no painel e botao "Mes" do grafico): vai da
  primeira semana ISO do mes ate a semana atual. Antes entrava a semana do dia 1 mesmo quando
  ela e do mes anterior (em novembro de 2026, a 202644 com execucoes de outubro) e semanas que
  ainda nao aconteceram. A semana pertence ao mes da sua quinta-feira, como no grao mensal das
  analises.
- Importacao no Linux e no macOS: uma planilha ja arquivada com o mesmo conteudo so e apagada de
  `docs_entrada` depois de conferida pelo proprio arquivo; uma planilha nova salva no mesmo nome
  nesse instante fica intacta (antes podia ser apagada sem nunca ter sido importada).
- Derivadas: cancelar a importacao agora interrompe tambem a conferencia "nada mudou" do grafo; um
  grafo cujo fecho passaria de 1 milhao de linhas falha com mensagem clara, sem alterar arestas,
  em vez de consumir memoria ate travar.
- Importacao XLSX: uma planilha cujo texto, com as shared strings expandidas, passaria de 512 MiB
  e recusada como danificada (no rescan fica onde esta e as demais seguem), em vez de esgotar a
  memoria; uma celula sem
  referencia depois da coluna 512 e ignorada, como ja era a celula com referencia.
- Macros "SSA Executadas" e grafico: com uma faixa de semana de execucao no painel, o relatorio
  usa essa faixa (antes trocava pelo mes vigente e o resumo continuava mostrando a faixa); sem
  faixa segue o mes vigente. O texto e o subtitulo do grafico dizem o periodo usado.
- Macros "SSA Executadas" e grafico: o relatorio conta o mesmo recorte que a grade mostra,
  agora incluindo a busca geral (antes a ignorava e contava tudo). Quando a grade passa a mostrar
  outro recorte, o texto do relatorio comeca com "Desatualizado (a grade mudou depois do
  relatorio)"; escolher a macro de novo atualiza.
- Macro "Baixar": grava a situacao como "diferente de" (`!=SCA,!=SCC,!=SES,!=STE`), igual ao resto
  do painel. A forma nova compara o codigo exato (sem diferenca de maiusculas), como o Python; a
  antiga era "nao contem". No banco atual o resultado e o mesmo (todas as situacoes sao codigos
  de 3 letras). Preferencias e filtros salvos com a forma antiga (`!SCA,...`) continuam marcando
  "Baixar" no combo.
- Janela de detalhes: as abas Detalhes, Linha do tempo e Transicoes ficam abaixo do grafo de
  derivadas, na area de informacoes. Sem dados, a linha do tempo e as transicoes mostram so a
  mensagem no topo (antes os botoes e textos ficavam espalhados pela tela). Execucao parcial: a
  situacao dela aparece logo depois da data, em destaque, e a versao fica "1 de 3"; saiu a linha
  "Datas vem das planilhas diarias".
- Analises, pendentes por prazo: o numero de dias ate o prazo vem de "Data Limite" (antes lia uma
  coluna que nunca e preenchida e ficava sempre vazio, entao "No prazo" e "Alerta" nunca
  apareciam). Sem data, "Dentro do Prazo"/"In Time" entra numa serie propria "No prazo (sem
  data)"; "Exceed Time" conta como fora do prazo e "Nao Aplica" (com ou sem acento) como nao se
  aplica. Com data, a data vale mais que o texto. A semana atual e recalculada na proxima
  captura; semanas passadas mantem o que foi gravado.
- Filtros avancados: o botao "Campos..." foi para o canto direito do cabecalho, com a mesma
  altura das abas "Por coluna" e "Avancados"; quando o texto nao cabe com folga (ex. janela de
  1180 px) ele vira um icone com a mesma dica. As abas encolhem ate o tamanho natural antes de o
  cabecalho passar da borda do painel (em 1180 px o botao ficava fora da area visivel), e a lista
  de campos fica sempre encostada no botao, mesmo quando a barra de rolagem dela some.
- Macros: "Baixar" seguido de "SSA Executadas Setor/Divisao" deixa de sair quase vazio (o
  relatorio ignora tambem o "derivadas encerradas" do Baixar, como ja ignorava a situacao).
  "Limpar tudo", desfazer, filtro salvo e preferencias agora movem o combo da macro junto; o
  "x" da macro tira os filtros que o Baixar gravou; o combo mostra "Baixar" e nao a chave
  interna "ssas_para_baixar".
- Preferencias: "Largura detalhes" voltou a valer (desde julho o valor era gravado e ignorado;
  o painel ficava sempre em 560 px). Arrastar a divisoria entre detalhes e filtros tambem
  grava essa largura e ela nao volta mais ao padrao ao redimensionar a janela. Quem tinha
  outro valor salvo vera o painel nessa largura no proximo inicio (limitada a metade da janela).
- Filtros avancados: as semanas de emissao e execucao digitadas e ainda nao aplicadas numa aba
  nao passam mais para outra aba (antes, Enter na outra aba aplicava a faixa errada).
- Linha do tempo: uma situacao que o SAM manda ora em minusculas, ora em maiusculas ("ste" e
  "STE") fica numa faixa so, sem uma falsa troca de estado.
- Abrir no SAM: uma `--sam-url` com a pagina em minusculas (`ssapublicview.aspx`) nao ganha mais
  um segundo `SSAPublicView.aspx` no fim.
- Importacao: uma "SSA relacionada" invalida guardada como texto (como no Python) fazia todas as
  importacoes seguintes falharem com "Falha ao validar identificadores SSA existentes"; agora o
  valor fica como esta e a importacao segue.
- Analises: uma importacao pela CLI sobre um historico da versao 1 (solicitantes no setor
  errado) mantinha as semanas antigas para sempre; agora o historico recomeca na semana atual,
  como na abertura do app, e a janela de aviso do usuario e preservada.
- Filtro aplicado logo depois de "Cancelar" uma consulta agora chega a grade; antes a tela
  mostrava o filtro novo com as linhas antigas (P114).
- Linha do tempo limpa ao tirar a SSA da selecao nao volta a mostrar a SSA anterior quando a
  consulta antiga termina depois (P114).
- Filtro de situacao `=ste` (minusculo) desliga a exclusao SCA/SES/STE como `=STE`; antes a
  consulta voltava vazia (P114).
- Abrir no SAM com `--sam-url` que ja traz `SerialNumber`/`language` nao duplica os
  parametros (P114).
- `scripts/install-new-database.ps1` apaga uma copia interrompida antes de devolver os
  arquivos anteriores (P114).
- Seletor rapido de setor nao mostra o mesmo setor duas vezes quando o banco o traz em
  minusculas (P114).
- Largura de coluna impossivel nas preferencias (zero, negativa ou acima de 2400) e ignorada e
  a coluna volta a largura padrao (P114).
- Lista aberta de um combo acompanha a janela redimensionada (P114).
- Banco que o app nao consegue inspecionar na busca da pasta do projeto agora aparece no log
  (P114).
- Preferencias ilegiveis (arquivo corrompido ou com valor invalido) nao impedem mais o app de
  abrir: o arquivo e guardado como `<nome>.invalido-<data>`, o app abre com as configuracoes
  padrao e uma janela diz o motivo, o arquivo e onde ficou a copia. Preferencias de uma versao
  mais nova continuam recusadas, sem tocar no arquivo (P114, decisao do dono 2026-11-10).
- Exportacao CSV em uma unica consulta: 5x mais rapida no banco de teste (92 mil SSAs, 2,5 s
  para 0,5 s, arquivo identico) e sem risco de repetir ou pular linhas empatadas na ordenacao
  (P114).
- Evento com `payload_json` corrompido aparece como falha na linha do tempo, nao como evento
  vazio (P114).
- Busca geral: indice desatualizado nao fica mais preso aberto pela consulta, o que no Windows
  fazia a reconstrucao falhar e recomecar (P114).
- Exportacao que falha ao mover o arquivo final informa o erro real; `--help` da CLI retorna erro
  quando a saida nao pode ser escrita (P114).
- Janela de detalhes destacada de uma aba congelada continua carregando quando a aba fecha, e
  segue no "cancelar tudo" e na espera do encerramento.
- Configuracao de dados: avisos do import das planilhas (contagem invalida, SSA repetida,
  setor novo) aparecem na caixa "Dados configurados com avisos" antes de o app abrir.
- Configuracao de dados: um `ssas.analytics.db` que ja estava na pasta e guardado como
  `ssas.analytics.db.anterior-<data-hora>`, e nao apagado; o aviso diz onde ele ficou.
- Configuracao de dados nao apaga mais um `ssas.db` vazio que um import da CLI esta criando:
  responde "O banco esta em uso por outro programa".
- Trocar ou importar um banco danificado por dentro mostra "O banco esta danificado (a
  verificacao de integridade falhou)", e nao mais "nao e um banco SQLite valido".
- Analises numa pasta sem o arquivo de analytics: a leitura mostra "indisponivel" e nao cria
  mais o arquivo `ssas.analytics.db`.
- Validacao do banco: erro de disco ou permissao na leitura mostra "Falha de leitura do arquivo
  do banco (disco ou permissao)", e nao mais "nao e um banco SQLite valido".
- Pasta do projeto sem permissao de escrita (`--project-root`) nao impede mais abrir o app:
  so as abas congeladas ficam indisponiveis.
- Copiar e Exportar do dialogo de progresso ja ficam ativos durante a execucao, assim que sai a
  primeira linha do log.
- Colunas salvas sem o numero da SSA mostram o numero da SSA primeiro, como a tabela.
- Detalhes: recarregar a SSA que ja esta na tela devolve a navegacao de relacoes para ela.
- Preferencias: falha ao montar um snapshot nao perde mais o snapshot anterior que estava na fila.
- Derivadas sem alteracao nao mostram mais "0 derivacoes ativas".
- Configuracao de dados: banco escolhido sem permissao de leitura mostra "Sem permissao para ler
  o banco selecionado", e nao mais "nao e um banco SQLite valido".
- CLI: `--details` mantem um campo por linha mesmo com quebra de linha no valor; `--version` e
  `--check-fts5` devolvem erro quando a saida nao pode ser escrita.
- Build: um commit novo reconfigura o CMake, e o commit e a data no "Sobre" ficam atuais.

- Releitura que nao consegue publicar o banco (outro programa com o banco aberto para
  escrita, cancelamento) devolve tambem o arquivo de analytics anterior: os graficos nao ficam
  com numeros de uma releitura que nao entrou no banco.
- Importacao nao apaga uma planilha nova colocada no lugar de uma duplicata ja arquivada no
  instante da limpeza (Windows: conferido no proprio arquivo que seria apagado).
- Importacao de mais de 64 arquivos com varias planilhas "SSAs Derivadas e Relacionadas" nao
  desativa mais as ligacoes trazidas pelas planilhas de um lote anterior: todas sao lidas
  juntas, depois de gravadas todas as SSAs da importacao.
- Importacao completa e reimportacao incremental nao falham mais por causa de uma planilha
  danificada (nao abre, cortada, XML quebrado): ela e ignorada e mantida onde esta, o relatorio
  mostra "planilha danificada (nao abre); ignorada e preservada" e as demais sao importadas.
  Antes uma unica planilha assim em `processadas` travava toda reimportacao completa.
- Um `ssas.db` com conteudo que nao e banco SQLite (arquivo danificado ou trocado) nao abre mais
  a janela que falha em toda consulta: o app abre Configurar dados, que cria o banco novo e
  guarda o arquivo antigo como `ssas.db.corrompido-<data-hora>`, sem apagar nada.
- Importacao completa e importacao da pasta de entrada nao recusam mais o acervo quando a soma
  dos arquivos passa de 1 GiB (`batch_too_large`); o limite de 1 GiB vale so para arquivos
  escolhidos de fora, e cada planilha segue limitada a 128 MiB.
- Em Configurar dados, uma falha no meio nao deixa mais pastas temporarias para tras quando um
  antivirus ou indexador esta com um arquivo aberto: a limpeza tenta de novo por ate 1 s; se ainda
  assim nao der, o aviso fica no diagnostico e a proxima execucao apaga as pastas.
- Em Configurar dados, escolher como banco um arquivo que nao e SQLite (ex. uma planilha) agora
  diz "O arquivo selecionado nao e um banco SQLite valido" em vez de "Falha ao copiar o banco
  de dados", e nada e criado no disco.
- Ao escolher outro banco que esta aberto por outro programa (ex. o Python importando), a
  mensagem agora diz "O banco esta em uso por outro programa" em vez de "O arquivo nao e um
  banco SQLite valido".
- Um `ssas.db` de 0 bytes (o que sobra quando a primeira escrita falha) nao deixa mais o app
  abrir sem assistente nem o assistente recusar com "O banco de destino ja existe": e tratado
  como sem banco e substituido. Arquivo com conteudo nunca e apagado.
- Configurar dados com planilhas XLSX nao falha mais so porque a mesma SSA aparece em duas
  planilhas (exportacoes semanais): vale a mais nova. O assistente continua recusando quando uma
  repeticao teria conteudo descartado.
- Uma planilha que nao e de SSA (sem nenhuma coluna de numero de SSA, ex. lista de pontos de UTR) na
  pasta de entrada nao derruba mais a releitura completa: ela e ignorada e preservada, e as
  planilhas de SSA sao importadas. Antes o lote inteiro era recusado e nada era gravado. Uma
  planilha que tem a coluna de numero mas falta outra obrigatoria continua recusando o lote.
- Relatorios grandes (ex. 40 MB de textos compartilhados e planilha de 80 MB descompactados)
  deixam de ser recusados como "xlsx entry too large". O limite de XML passou de 96 MB para
  200 MB por arquivo e no total, e de 32 MB para 64 MB para as partes lidas inteiras.
- O programa nao fica mais rodando sem janela depois de fechado. Acontecia quando a janela do
  relatorio da importacao ja tinha sido aberta: ela recusava o fechamento e cancelava a saida.
  Vale tambem para a troca de banco e a configuracao de dados. Fechar durante uma consulta
  cancelada ou uma copia de pesquisa em andamento tambem nao trava mais a janela.
- "Abrir pesquisa em nova aba" deixava de funcionar quando a pasta temporaria do sistema era
  limpa com o programa aberto. As copias das abas agora ficam em `tmp\` na pasta de dados do
  programa, a pasta e recriada se for apagada, e copias deixadas por um programa fechado a
  forca sao removidas na proxima abertura (as de outra instancia aberta sao mantidas).
- Analise customizada: os botoes de analise rapida (Atrasadas por area, Executadas por pessoa,
  setor/semana, setor/mes, setor/pessoa) voltam a so preencher a selecao; o grafico e gerado
  quando o usuario clica em gerar, como antes, pois a consulta pode demorar.
- Graficos de analises: a etiqueta de valor e a etiqueta de pessoa de cada barra so sao
  desenhadas quando cabem na largura da barra; com muitas categorias ou series as etiquetas
  nao se sobrepoem mais (o valor continua na tabela e no mouse over).
- Analises por setor com papel Solicitante: cada solicitante aparece no setor que emitiu a
  SSA, e nao mais em todo setor executor para onde pediu servico. As semanas de estoque
  gravadas pela versao anterior nao podiam ser corrigidas e continuavam mostrando todos os
  solicitantes em todos os setores: na primeira abertura, o historico de estoque das analises
  e descartado e recomeca na semana atual, ja com a regra nova.

- Erros inesperados em consultas, relatorios, exportacao, preferencias e troca de banco nao
  fecham mais o programa: o erro vai para o log e a tela mostra uma mensagem de falha.

- Importacao: as planilhas "SSAs Derivadas e Relacionadas" deixam de aparecer como
  "[IGNORADO] cabecalho SSA nao reconhecido". Elas ja eram gravadas; agora o relatorio mostra
  "derivadas sincronizadas" com as ligacoes aceitas e descartadas, e elas nao contam como
  ignoradas. Continuam em `docs_entrada`, como no app Python.
- Detalhes da SSA: o duplo clique numa SSA fechava o programa quando a SSA tinha valores
  originais guardados (quase todas apos a importacao nova). A coluna interna
  `valores_originais` e colunas antigas desconhecidas nao aparecem mais nos detalhes.

## 0.9.98 - 2026-11-02 (sem tag; build de teste Windows gerado, publicacao com o P5)

### Adicionado

- Busca geral mais rapida: um indice de texto (`<banco>.search.db`, ao lado do banco) e
  montado em segundo plano depois de cada importacao. Os resultados sao os mesmos de antes;
  enquanto o indice nao esta pronto, a busca usa o caminho antigo. O arquivo pode ser
  apagado a qualquer momento e ocupa cerca de 130 MB para 46 mil SSAs.
- Banco: coluna interna `valores_originais` (JSON) guarda o valor original das celulas
  cujo valor gravado foi transformado (espacos, datas, numeros, marcadores de vazio),
  no mesmo formato do Python. Nao aparece na tela; mudanca so no original nao grava.
- Janela de progresso da importacao: botao "..." no canto do titulo com "Copiar
  relatorio", "Salvar relatorio (.txt)" e "Abrir arquivo de log".
- Banco: tabela `ssa_event_records` com os eventos das planilhas hierarquicas (desvios,
  reprogramacoes, parciais), com as mesmas linhas e ids do Python.

### Alterado

- Derivadas: as planilhas "SSAs Derivadas e Relacionadas" deixam de gravar `derivada_de`
  na tabela de SSAs (`derivada_de` vem so das planilhas de SSAs, como no Python). Depois de
  cada importacao, e na importacao manual de derivadas, o grafo e gravado nas tabelas
  `ssa_derivada_*` com as mesmas linhas do Python: todas as relacoes (nao so "Derivada da")
  com o rotulo, varios pais por SSA, linhas invalidas ignoradas sem recusar a planilha.
  Planilha sem colunas pai/filho reconhecidas ainda e recusada sem alterar nada.
- Importacao: selecao com planilhas de SSAs e de derivadas e importada numa rodada so; uma
  rodada so com planilhas de derivadas, ou sem arquivo novo apos uma falha, atualiza o grafo
  de derivadas como no Python.
- Banco: o schema passa a ser o mesmo do app Python (config/schema.sql executado igual):
  mesma ordem de colunas, ids com AUTOINCREMENT, views `ssas`/`ssa_chamados`, indices do
  Python e `user_version` 0. A reimportacao completa recria as tabelas e os ids voltam a 1.
- Importacao: cada planilha e lida uma unica vez para a memoria e conferida antes e depois
  (tamanho, data e identidade). Arquivo alterado durante a leitura, ou aberto com bloqueio
  exclusivo (`source_in_use`), fica na pasta e e importado na proxima rodada; arquivo
  aberto no Excel e lido e aceito so se duas leituras forem identicas.
- Banco: os dados dos graficos de atividade saem de `ssas.db` e vao para `ssas.analytics.db`, ao
  lado do banco; `ssas.db` passa a ter so as tabelas do Python. Um banco antigo e migrado sozinho
  (o historico semanal e mantido). Ao copiar o banco, leve os dois arquivos para manter o
  historico; sem o segundo, a semana atual e recalculada na abertura.
- Reimportacao completa: se a atualizacao das derivadas falhar, o banco novo nao e publicado e o
  banco atual fica como estava (erro critico, como no Python).
- Importacao: uma aba sem cabecalho de SSA com dados abaixo do titulo recusa a planilha, antes ou
  depois da aba de SSAs; uma aba so com titulo e ignorada (antes a ordem das abas mudava o
  resultado). Mais de 64 arquivos sem nada novo terminam como "sem alteracoes".
- Importacao: `derivada_de` invalido (inclusive ano fora de 1980-2050) fica vazio e so essa
  derivacao e descartada; numero de SSA relacionada invalido fica como texto. O arquivo nao e
  mais recusado por isso, como no Python.
- Importacao: celula de duracao do Excel (formato `[h]:mm:ss`) e gravada como o Excel
  mostra, em horas totais ("25:02:03"), como no Python.
- Importacao: as 16 colunas de data do Python (`data_cadastro`, `prazo_limite`, `desde`,
  `ate`, `executado`, `concluido`, `data_programacao` e as demais) sao gravadas como
  "AAAA-MM-DD HH:MM:SS"; data invalida fica vazia em vez de rejeitar a linha.
- Importacao: `num_reprogramacoes`, `total_de_reprogramacoes` e `numero_desvios` seguem a
  conversao do Python: numero inteiro ("3.0" vira 3), texto nao numerico fica vazio e numero
  fracionario rejeita o arquivo; `num_reprogramacoes` vazio recebe o total quando a planilha
  tem as duas colunas.
- Importacao: `tempo_excedido` reconhecido inteiro vira duracao ISO 8601
  ("25d 1h : 9mi" -> "P25DT1H9M"), como no Python; texto nao reconhecido fica como veio.
- Importacao: `data_planilha` e `data_arquivo_origem` passam a ser a data do arquivo (a
  data do nome, senao a hora de modificacao, senao a de criacao), sempre sobrescrevendo o
  que vier na planilha; `data_planilha` usa o formato com T, como no Python. Nome com data
  sem hora nao conta como data do arquivo.
- Importacao: todo texto gravado tem os espacos das pontas removidos, e os marcadores
  de vazio do Python ("", "NULL", "None", "nan", "N/A", "-", "<NA>") viram campo vazio
  no banco, como no importador Python.
- Importacao: a rodada inteira e consolidada por SSA antes de gravar. A ordem dos
  arquivos nao muda o banco nem as contagens; cada SSA e gravada uma vez e conta
  para o arquivo que venceu. Um arquivo com linha invalida e rejeitado sozinho, sem
  afetar os outros. Versoes A, B e de novo A na mesma rodada gravam so a troca de
  arquivo de origem.
- Importacao de mais de 64 arquivos selecionados: os lotes seguem a data dos
  arquivos (do mais antigo ao mais novo), nao a ordem da selecao.
- Importacao: uma SSA STE/SCA nunca reabre; a linha terminal vence qualquer linha
  aberta, mesmo mais nova ou sem data. Uma linha aberta com data posterior a uma
  terminal indica arquivo velho ou data errada: a importacao termina "com avisos",
  o resumo mostra "SSAs abertas mais novas que STE/SCA" e o log registra SSA,
  arquivos e datas.
- Importacao e reescaneamento: o relatorio lista cada arquivo com status (`[OK]`,
  `[SEM ALTERACAO]`, `[IGNORADO]`, `[REJEITADO]`, `[FALHOU]`, `[CANCELADO]`,
  `[SEM LINHAS VALIDAS]`), data de modificacao, tamanho, duracao, linhas invalidas e
  conflitos, e termina com um resumo de todos os contadores e a duracao total.
- O log `logs/ssa.log` (pasta de configuracao) passa a ser um diario: inicio, cada
  arquivo, resumo e fim de cada operacao ficam registrados em nivel Info. A lista de
  log da Ajuda continua so com avisos e erros.
- Repeticoes de SSA descartadas (primeira linha mantida) e o diagnostico de uma
  operacao concluida sem avisos deixam de aparecer como aviso; ficam no diario.

### Corrigido

- Historico de eventos (reprogramacoes, desvios): marcadores com letras acentuadas e marcadores
  estruturais (`Etapa #1`, `Etapa #2`) passam a ser capturados como no app Python, e um evento
  gravado por versao antiga com payload numerico nao interrompe mais a importacao.
- Derivadas: um rotulo de relacao digitado como `nan`, `None`, `NULL` ou `N/A` fica gravado como
  texto; so o rotulo vazio fica vazio.
- Importacao: so a celula vazia vira vazio no banco. Textos digitados como `-`, `N/A`,
  `NULL`, `None` ou `nan` ficam gravados como estao; numa coluna de data ou numero continuam
  invalidos (vazio no campo, texto em `valores_originais`).
- Importacao: uma linha invalida nao recusa mais a planilha inteira. So a linha sem numero de
  SSA valido e descartada; um campo invalido (data, semana, numero) fica vazio, com o texto
  original guardado em `valores_originais`. A planilha so e recusada quando nao tem nenhuma
  linha valida. O log diz, por planilha, a aba e a linha de cada descarte e campo invalido.
- Importacao: a data de cadastro vazia ou invalida fica vazia; nao e mais copiada das colunas
  Desde, Inicio Programado ou Data de Programacao (44 SSAs reais tinham uma data emprestada).
- Resumo da importacao: "linhas descartadas sem numero valido", "SSAs sem descricao" e "SSAs
  sem data de cadastro" aparecem separados.
- Importacao: uma planilha identica (mesmo tamanho e SHA-256) a que ja esta arquivada com o
  mesmo nome em `processadas` sai de `docs_entrada` em vez de virar uma copia `nome__1`;
  planilhas diferentes continuam recebendo `nome__N`.
- Reescaneamento completo: o resumo conta como novas so as SSAs que nao existiam no banco
  anterior; as que nao mudaram aparecem como iguais, e as que so mudaram de planilha de
  origem, como verificadas (antes todas apareciam como novas).
- Configuracao inicial: "Importar banco" leva junto o historico de analytics do banco
  de origem (arquivo `.analytics.db`), em vez de comecar o historico do zero.
- Atualizacao SAM: o encerramento de um processo nao e mais dado como falho quando o
  sistema esta lento e o processo termina logo depois da arvore de filhos.
- Importacao: uma planilha regravada no lugar (mesmo arquivo e tamanho, conteudo novo)
  depois de lida nao e mais movida para `processadas`; fica pendente para a proxima rodada.
- Importacao (Windows): o arquivo processado nao pode mais sair da pasta de entrada se
  `processadas` for trocada por um atalho de pasta (junction) durante a consolidacao.
- Importacao: a precedencia entre snapshots usa a data de modificacao do arquivo antes
  da data de criacao, como no Python. A copia de staging tem data de criacao nova e
  fazia um relatorio antigo vencer um mais recente.
- Importacao, paridade com o Python na mesclagem de linhas: a data da planilha decide
  antes da data do nome do arquivo (o nome so desempata); uma linha sem data nao vence
  uma linha datada e nao e mais rejeitada como conflito; uma SSA terminal (STE/SCA) nunca
  e sobrescrita por um relatorio mais novo; diferenca so de maiusculas em campos
  codificados (situacao, setores, localizacao, prioridades, execucao simples) nao conta
  como alteracao nem como conflito.
- Importacao: as contagens de SSAs novas, atualizadas, verificadas e sem alteracao sao
  por SSA distinta na rodada, contra o banco anterior a ela. Uma SSA nova que reaparece
  em outro bloco ou arquivo continua contando uma vez como nova; uma repeticao so sobe
  a categoria (sem alteracao para atualizada), nunca soma de novo. As linhas gravadas
  continuam sendo o numero bruto de escritas.
- Importacao: a mesma data em formatos diferentes (`dd/mm/aaaa`, `aaaa-mm-dd`,
  `aaaa-mm-dd 00:00:00`) e o mesmo numero escrito de outro jeito (`1.0` e `1`, comparados
  de forma exata) nao contam mais como alteracao nem regravam a linha; o valor ja gravado
  e mantido, como no Python.
- Importacao: duas linhas da mesma SSA com a mesma precedencia (mesmo arquivo, abas ou
  arquivos do mesmo instante) nao rejeitam mais o arquivo como conflito. Vence a linha com
  mais campos preenchidos e, empatando, a de maior serializacao canonica, igual ao Python;
  o resultado nao depende da ordem de leitura e a escolha fica registrada no diario.
  O desempate por mtime em segundos foi removido para igualar a chave do Python.
- Importacao: a copia da planilha para `docs_entrada` preserva a data de modificacao
  original, como no Python. Antes o reescaneamento via a data da copia, no relatorio e
  como data de reserva do snapshot.
- Lote revertido: os arquivos que nao causaram o erro aparecem como "lote revertido por
  erro em outro arquivo", e nao mais como falha operacional.

## 0.9.20 - 2026-10-26

### Corrigido

- Pacote Windows arm64: o build de release compila de novo os testes de importacao
  (MSVC arm64 pedia `/bigobj`).
- As tags 0.9.18 e 0.9.19 ficaram sem pacotes publicados; use 0.9.20, que tem as mesmas
  mudancas para quem usa o app.

## 0.9.19 - 2026-10-26

### Corrigido

- Pacotes: o release no GitHub volta a gerar macOS (arm64 e Intel), Windows (amd64 e
  arm64) e Debian (amd64 e arm64), com SHA256SUMS. O pacote Debian deixou de usar uma
  opcao do `dpkg-shlibdeps` que o dpkg do Ubuntu 24.04 nao tem.
- A tag 0.9.18 ficou sem pacotes publicados; use 0.9.19, que tem as mesmas mudancas.

## 0.9.18 - 2026-10-26

### Adicionado

- Filtros avancados: card "Derivacao" para ver todas as SSAs, so as raiz ou so
  as derivadas. O filtro ja existia na consulta, mas nao tinha controle na tela.
- Card "Derivacao": opcoes "Possui derivadas" (SSAs que tem ao menos uma derivada)
  e "Derivadas encerradas" (SSAs cujas derivadas estao todas em SCA, SCC, SES ou
  STE), como na GUI Python.

### Corrigido

- Pacote macOS: o script usa o macdeployqt da mesma Qt do build. Antes podia
  pegar o do Homebrew, de outra versao, e o app empacotado nao abria; agora o
  script falha se o pacote sair sem `qt.conf`.
- Busca: `-termo` exclui, como `!termo` e como na GUI Python. Um `-` sozinho
  continua buscando o proprio hifen.
- macOS: o app passa a levar o proprio SQLite (o do Homebrew, dentro do `.app`) em
  vez de usar o do sistema, que falhava ao comecar uma escrita enquanto outra parte
  do app lia o banco, inclusive na validacao de um banco escolhido e no backup.
- O botao redondo de tema, ao lado de "Preferencias", abre a janela "Personalizar
  tema", como o botao "Tema" da GUI Python. Antes um clique trocava o tema e o
  salvava na hora, sem confirmacao.
- macOS: a tabela podia abrir vazia com "Falha ao iniciar a operacao no banco de
  dados" logo apos iniciar o app, quando os filtros avancados carregavam ao mesmo
  tempo. O SQLite do sistema falhava ao comecar uma escrita enquanto outras
  leituras abriam o banco; as leituras agora abrem o banco sem permitir escrita
  por SQL, de um jeito que o SQLite do sistema aceita.
- Pacote Windows: deixou de levar `data\ssas.db`. Com o banco ao lado do
  executavel, o portable gravava importacoes, rescans e preferencias numa pasta
  temporaria apagada ao fechar, e o instalador gravava em `Program Files`. Agora
  o app usa `%USERPROFILE%\.ssaconsultarapida`, como no macOS e no Debian.
- Build Windows: `scripts/build-windows.ps1` abre o ambiente do Visual Studio
  mesmo quando ja ha um `cl.exe` no PATH (antes o link falhava com
  `LNK1104 kernel32.lib`) e, em Windows ARM64, usa o compilador ARM64 nativo em
  vez do x64 emulado.
- Pacote Windows ARM64: `scripts/package-windows.ps1 -Arch arm64` gera o
  pacote; antes ele sempre parava exigindo `VCRUNTIME140_1.dll`, uma DLL que
  so o executavel x64 usa.
- Rescan: a copia completa do banco usada durante o rescan fica ao lado do
  banco e, se um rescan for interrompido, o seguinte a remove; antes ela ficava
  para sempre na pasta temporaria do sistema.
- Configuracao inicial: pastas temporarias deixadas por uma configuracao
  interrompida sao removidas na proxima tentativa. Importar ate 64 planilhas
  com o banco interrompendo a gravacao mostra o resumo e a causa, como em lotes
  maiores. Uma pasta comum com nome de copia temporaria em `docs_entrada` nao
  bloqueia mais os rescans.
- Listas suspensas perto do rodape da janela (por exemplo nos cards de
  filtros avancados da ultima linha) abrem para cima, ancoradas no campo; antes
  abriam uma faixa de uma linha abaixo dele.
- Configuracao inicial de dados com planilhas: refazer a configuracao com as
  planilhas ja em `docs_entrada/processadas` (banco apagado) funciona; a copia
  nova recebe o proximo nome livre (`nome__1.xlsx`), como na importacao. Uma
  `docs_entrada` em outro disco ou unidade de rede tambem funciona.
- Busca e filtros de texto ignoram maiusculas e minusculas tambem em letras
  acentuadas, como a GUI Python: `MANUTENCAO`, `manutencao` e `Manutencao`
  escritos com cedilha e til encontram as mesmas SSAs (no banco de teste, 529
  nas tres; antes 67 ou 462 conforme a caixa digitada).
- Rescan: uma planilha de `docs_entrada` substituida durante o rescan (por
  exemplo pelo OneDrive ou por uma exportacao com nome fixo) faz o rescan
  falhar sem publicar nada e continua em `docs_entrada`; antes a versao nova
  ia para `processadas` sem ter sido importada.
- Configuracao inicial: uma pasta `docs_entrada/processadas` que seja atalho
  (symlink) e recusada com mensagem clara; antes as planilhas eram copiadas
  para fora do projeto.
- Grade: cancelar ou falhar a troca do tamanho de pagina volta tambem o
  tamanho exibido; antes o paginador mostrava, por exemplo, "pagina 10 de 1".
- Barra de status: uma importacao que terminou sem mudancas nao e mais
  substituida pela falha de uma importacao anterior cujo recarregamento ainda
  estava em curso.
- Seletor de colunas e Preferencias: o filtro digitado num deles e fechado em
  seguida nao filtra mais a lista do outro.
- Rescan e importacao depois de uma queda no meio de uma gravacao: o banco com
  journal pendente e recuperado na primeira operacao (volta ao ultimo estado
  gravado); antes `--rescan` falhava sempre com `import_consolidation_resume_failed`
  ate a GUI abrir o banco.
- Importar arquivos (mais de 64 planilhas): quando o banco interrompe um lote
  (por exemplo disco cheio), o resultado mostra as SSAs dos lotes ja gravados,
  a grade recarrega e o diagnostico traz a causa; antes vinha uma falha
  generica sem resumo e com "no such savepoint" no lugar da causa.
- Rescan: a copia temporaria `.part` deixada por uma importacao interrompida
  (queda ou encerramento forcado) e removida no rescan seguinte e nao conta mais
  como arquivo pendente; a de outro banco que use a mesma pasta fica intacta.
- Importar arquivos: uma planilha ignorada (cabecalho nao reconhecido) nao
  deixa mais a copia temporaria `.ssa-staged-...` em `docs_entrada`.
- Filtros: clicar num atalho de situacao, remover um filtro ou trocar o setor
  rapido descarta as listas de valores ja carregadas uma vez so (antes 3 a 4
  vezes, cada uma com nova consulta de setores); digitar no editor de coluna,
  focar uma coluna ou trocar o operador de um card nao descarta mais nada.
- Janela de detalhes destacada: clicar no grafo numa SSA e voltar para a SSA ja
  exibida antes de a outra carregar mantem a SSA exibida; antes a carga
  pendente terminava e a substituia.
- Atalhos de situacao: com um filtro digitado na coluna Situacao (por exemplo
  `AP`, que busca "contem", ou `^A`), clicar num atalho ou em "Limpar atalhos"
  nao troca mais esse termo por igualdade exata; o atalho so acrescenta ou
  remove o proprio codigo. Antes `AP` virava `=AP` e as SSAs sumiam do
  resultado.
- Importacao: o resumo conta como ignoradas (`skipped`) as linhas de
  continuacao dos relatorios por evento (`Reprogramacao #2`, `Desvio #2` e
  seguintes, sem numero de SSA); antes elas sumiam da contagem.
- Configuracao inicial de dados com planilhas: se alguma planilha for
  rejeitada, a configuracao falha e informa qual, sem criar banco nem copiar
  arquivos para `docs_entrada`. Antes ela terminava como "concluida" com parte
  das SSAs e a planilha rejeitada sumia do resultado.
- Atualizacao pelo SAM: quando um processo cancelado ou expirado nao termina,
  nenhum novo processo e iniciado ate a aplicacao ser reiniciada, e a recusa
  informa o motivo. Antes um novo processo podia comecar ao lado do que ficou
  preso.
- Ajuda > Guia de instalacao abre o guia tambem na aplicacao instalada: os
  pacotes macOS, Windows, Debian, Arch e Linux passam a levar o `README.md`, e
  a aplicacao o procura na pasta do projeto e depois na do pacote. Antes so
  funcionava num clone de desenvolvimento.
- Importacao: planilha com aba valida seguida de aba nao reconhecida e
  rejeitada inteira; antes suas linhas entravam no banco quando outro arquivo
  valido estava no mesmo lote. Conflito de duplicata no rescan completo agora
  informa o nome do arquivo.
- Busca: negacao (`!MOTOR` e exclusao por coluna) nao some mais com SSAs que
  tem campo vazio; filtro de semana sem ano volta a encontrar resultados.
- Analytics: SSAs cadastradas dentro do periodo deixam de aparecer como
  cadastradas antes do periodo nas series de eventos.
- CLI: comandos de manutencao (`--reset-db`, `--rescan` e outros) combinados
  com `--export` ou `--details` sao recusados antes de qualquer efeito; antes o
  reset rodava e a exportacao era ignorada. `--export` com `--details`,
  `--asc`/`--desc` sem `--sort` e `--page-size` menor que 1 tambem sao
  recusados. A exportacao CSV segue a mesma ordem da listagem, e valores com
  tabulacao ou quebra de linha nao quebram mais a saida tabular.
- Filtros avancados: reabrir valores com exclusao (`!=APV`) e aplicar nao
  corrompe mais o filtro; confirmar "Ate" nas semanas de emissao e execucao
  nao apaga mais o "De"; a semana atual usada como "Ate" automatico segue a
  semana ISO correta (a formula antiga errava a partir de 2027-01-04);
  reprogramacao "0" passa a filtrar; o botao "..." continua disponivel com
  inclusao e exclusao juntas; o atalho "SSAs para baixar" pode ser reaplicado
  depois de limpar os filtros.
- Analytics: os relatorios rapidos voltam a iniciar a analise depois de
  carregar as dimensoes.
- Importacao: conversao de `.xls` com ponto no nome (ex.: `relatorio.v1.xls`)
  passa a encontrar o arquivo convertido; planilha com referencia de texto
  compartilhado invalida e rejeitada em vez de importar a celula vazia.
- Encerramento de processos externos aguarda 5 s apos o kill forcado; antes
  aguardava 5 ms e podia acusar falha de parada sem motivo.
- Preferencias: colunas `equipamento`, `descricao_localizacao` e
  `grau_prioridade_*` escolhidas pelo usuario nao somem mais ao reiniciar; a
  atualizacao de preferencias salvas nas versoes 12 e 13 nao reaplica mais
  migracoes antigas sobre colunas e larguras personalizadas.
- Importacao: exportacoes do SAM no mesmo minuto passam a ser ordenadas pelo
  horario do arquivo (segundos), em vez de rejeitadas como conflito; no acervo
  real as planilhas rejeitadas cairam de 133 para 30. Cada conflito restante e
  registrado no log com SSA, campo, os dois valores e os dois arquivos.
  Textos que diferem apenas por acento (ex.: `AQUISICAO` com e sem cedilha e til) deixam
  de ser conflito e a grafia acentuada e mantida (30 -> 26 no acervo real).
- Importacao: SSA repetida dentro da mesma planilha (o SAM exporta uma linha
  por execucao) mantem a primeira linha e registra a descartada no log; antes
  a planilha inteira era rejeitada, e "SSAs com Reprogramacoes" nunca
  atualizava o banco. Conflito entre planilhas diferentes do mesmo instante
  continua rejeitado.
- Importacao: o relatorio SAM "SSAs Legadas" (`SAAs_*.xlsx`) passa a ser
  ignorado como familia conhecida, como no Python; antes aparecia como
  planilha rejeitada por falta de colunas. A importacao dessas SSAs fica para
  uma versao futura.
- Importacao: o rotulo "Reprogramacao #N" do relatorio "SSAs com
  Reprogramacoes" (uma linha por reprogramacao) nao e mais gravado como numero
  de reprogramacoes; antes a contagem real vinda de outras planilhas era
  trocada por 1 (641 SSAs no acervo real). A contagem continua em "No de
  Reprogramacoes" e o total em "Total de Reprogramacoes", como no Python.
- Importacao: um rescan incremental que falha (por exemplo, com uma planilha
  corrompida no lote) nao lista mais as outras planilhas como aplicadas; nada
  e gravado nesse caso, e o resumo agora mostra todas como nao aplicadas.
- Importacao: as colunas "Desde" e "Ate" (`desde`, `desde_1`, `desde_2`, `ate`,
  `ate_1`, `ate_2`) passam a ser gravadas como data e hora ISO
  (`2026-02-06 14:55:07`), como no Python, e sao exibidas com a hora. Antes o
  texto `dd/mm/aaaa` era gravado como veio, misturando formatos na mesma coluna
  (ordenacao e filtro errados) e gerando conflito falso entre planilhas do
  mesmo instante. Valores antigos sao normalizados quando a SSA e reimportada.
- Importacao: nomes de arquivo com data ISO e hora (ex.: `SSA_2026-07-15T10.00`)
  passam a considerar a hora; antes duas exportacoes do mesmo dia valiam como
  o mesmo instante e podiam gerar conflito falso.
- Importacao: celula de data com numero serial alem de 31/12/9999 rejeita a
  planilha com "xlsx date serial out of supported range"; antes um valor muito
  grande tinha conversao indefinida.
- Tabela: navegar com as setas mantem a linha selecionada visivel; antes a
  selecao descia para fora da area visivel.
- Analytics: falha ao exportar grafico ou CSV (PNG, SVG, CSV, zeros em CSV)
  aparece no aviso de erro da janela; antes nada era mostrado.
- Historico de logs: mensagens longas no painel de detalhe passam a rolar; antes
  o final era cortado.
- Atualizacao SAM: cancelar ou encerrar um processo cujos filhos ainda estao
  ativos nao ocupa mais um nucleo inteiro da CPU durante a espera (ate 5 s).
- Detalhes: navegar para outra SSA relacionada e voltar antes de ela carregar
  nao troca mais a SSA exibida pela que estava carregando.
- Importacao: o rotulo "Desvio #N" do relatorio "SSAs com Desvio na
  Programacao" (uma linha por desvio) nao e mais gravado como numero de
  desvios; antes a contagem real ("Numero de Desvios") era trocada por 1 (180
  SSAs no acervo real). Texto legado "Desvio #N" no banco vira vazio quando a
  SSA e reimportada.
- CLI: falha ao escrever a listagem ou os detalhes na saida (disco cheio, erro
  de escrita) sai com codigo 1 e "error: cannot write output"; antes saia com 0.
- Analytics: trocar pessoas ou a ordenacao com uma analise customizada em
  andamento descarta o resultado antigo; antes o grafico da selecao anterior
  aparecia como se fosse o novo e o botao Analisar ficava bloqueado ate ele chegar.
- Importacao: selecionar de novo uma planilha depois de um fechamento inesperado
  no meio da consolidacao nao falha mais com "cannot inspect pending recovery
  source"; a recuperacao conclui a movimentacao pendente e a planilha e importada.
- Analytics: cancelar logo depois de salvar a janela de alerta (dias) nao mostra
  mais "cancelado" com o valor antigo; o valor ja gravado aparece como salvo.
- Importacao: quando a mesma selecao traz planilhas comuns e de derivadas e a de
  derivadas falha, o resumo passa a mostrar "Importacao parcial" com a falha;
  antes dizia "concluida com avisos ... nenhuma falha".
- "Arquivo > Carregar dados" le o banco de novo (pagina, total e opcoes de
  filtro) e volta para a primeira pagina; antes repetia a pagina guardada em
  memoria e nao mostrava alteracoes feitas no banco por outro programa.
- Filtros avancados: gerar um relatorio de SSAs executadas nao esvazia mais a
  lista de valores ja carregada nos filtros nem refaz a consulta de setores;
  antes cada relatorio descartava essas listas como se o filtro tivesse mudado.
- Filtros avancados: uma lista de valores aberta durante "Carregar dados" ou ao
  fim de uma importacao busca os valores de novo; antes ficava vazia ate ser
  fechada e reaberta.
- Log: falha ao pre-carregar as proximas paginas da tabela e falha do relatorio
  de SSAs executadas passam a ser registradas no log com o detalhe tecnico;
  antes a primeira sumia em silencio e a segunda so aparecia na tela.
- CLI: um rescan que falha e nao grava nada termina a linha de contadores com
  `committed=0`; antes os contadores da tentativa (`inserted=306`) pareciam
  linhas gravadas.
- Janela de progresso: as areas de saida e de avisos guardam as 4000 linhas mais
  recentes, como a versao Python, e mostram o texto sem interpretar marcacao;
  antes cresciam sem limite em importacoes grandes.
- Busca geral: deixa de procurar em 10 colunas tecnicas (parciais, situacao da
  parcial, execucao parcial, desvios, equipamentos retirado/instalado,
  desativacao, instalacao estimada, executado, concluido) e passa a procurar no
  nome da planilha de origem, como a versao Python; antes "APV" trazia SSAs cuja
  parcial estava APV.
- Campos numericos (intervalo do SAM, linhas por bloco, espera do SQLite,
  tamanho da pagina, largura de coluna) aceitam digitar o valor; antes so
  mudavam pelas setas, um passo por clique.
- Exportar resultados: o CSV segue exatamente a consulta mostrada na tabela; antes
  usava o texto digitado na busca geral mesmo sem aplicar, e o arquivo divergia
  da tela.
- Colunas: fechar Preferencias ou o seletor de colunas sem "Aplicar" descarta as
  mudancas de colunas pendentes; antes elas apareciam no outro editor e eram
  aplicadas no proximo "Aplicar".
- Importacao: quando uma consolidacao interrompida antes nao consegue terminar
  (arquivo pendente sumiu) ou e cancelada, o rescan e a importacao informam
  falha ou cancelamento; antes diziam "concluido com avisos" (CLI saia com 0)
  sem ter importado as planilhas novas. No SAM, uma falha parcial nessa etapa
  nao aparece mais como "cancelada".
- Importacao: numa selecao com planilhas SSA e de derivadas, se a parte SSA
  falha ou e cancelada, a planilha de derivadas aparece no resumo como nao
  importada; antes sumia da lista sem explicacao.
- Tabela: uma importacao, rescan ou atualizacao SAM que termina sem gravar nada
  nao recarrega mais a tabela; antes voltava para a pagina 1, perdia a selecao e
  limpava as listas de valores dos filtros sem nenhum dado ter mudado.
- Filtros avancados: o relatorio "SSA Executadas" deixa de sair vazio depois do
  atalho "SSAs para baixar" ou com "Excluir SCA, SES, STE"; os filtros de
  situacao e o ano de execucao salvo nao restringem mais o relatorio, que define
  sozinho as SSAs executadas (STE/SES), como na versao Python.
- Importacao: uma importacao que leva mais que o tempo de espera do SQLite
  (padrao 3 s) volta a esperar a tabela ser liberada ao gravar; antes falhava na
  hora e desfazia o lote inteiro se a grade estivesse lendo o banco naquele
  instante. Vale tambem para rescan, manutencao e derivadas.
- macOS: a busca com letras acentuadas (ex.: "inspecoes" com c cedilha e o til)
  volta a encontrar resultados, e a importacao nao grava mais texto UTF-8
  invalido quando uma celula termina com espaco nao separavel. Esse espaco e os
  demais espacos Unicode que a versao Python remove das bordas da celula (ex.:
  separador de linha U+2028, espaco ideografico U+3000) agora sao removidos
  inteiros.
- Analytics: os relatorios rapidos "Prazo das pendentes por area",
  "Executadas por setor (semana)" e "Executadas por setor (mes ISO)" voltam a
  gerar a analise; antes so configuravam os filtros e nao rodavam.
- Windows: nomes de planilha de derivadas com acento ou caracteres fora da
  pagina de codigo do sistema aparecem corretos no resumo e no progresso; antes
  saiam trocados ou faziam a importacao falhar.
- Analytics: abrir a aba "Analise customizada" enquanto o painel carrega nao
  deixa mais o painel vazio, e mudar o periodo do painel nao descarta mais as
  listas de divisao, setor e pessoa em carga; cada tipo de consulta so substitui
  a anterior do mesmo tipo. "Cancelar" interrompe todas as consultas em curso.
- Analytics: depois de uma importacao, a janela de analises recarrega o painel
  e as listas da analise customizada (na hora, se estiver aberta, ou ao reabrir)
  e mantem as divisoes, setores e pessoas selecionados que ainda existem; antes
  ficava vazia e perdia as selecoes. Fechar a janela durante uma carga e
  reabrir pede os dados de novo. Se um setor ou divisao selecionado deixou de
  existir, as listas dependentes sao pedidas de novo antes de remover pessoas, e
  um relatorio rapido iniciado enquanto o painel carrega roda quando ele termina.
- Filtro de coluna em datas (Data de cadastro, Prazo limite e as demais exibidas
  como dd/mm/aaaa) aceita o formato mostrado na grade: `21/12/2021`, `12/2021`
  e `!21/12/2021` voltam a encontrar ou excluir as SSAs, como na versao Python.
- Grade: cancelar (ou ver falhar) uma troca de pagina ou de ordenacao devolve o
  paginador e o indicador de ordenacao ao que a tabela mostra; antes eles ja
  mostravam o pedido novo, e a pagina seguinte pulava uma.
- Arquivo: "Carregar outro banco" e "Configurar dados..." ficam desabilitados
  durante importacao, rescan, manutencao ou exportacao; antes a troca relancava
  o app e cancelava a operacao em curso sem aviso.
- Exportacao: enquanto uma exportacao roda, "Exportar resultados" e "Exportar
  lista" ficam desabilitados, e um segundo pedido e recusado com aviso; antes era
  ignorado em silencio e o segundo arquivo nunca era gravado.
- macOS: o botao Aplicar da busca nao corta mais o simbolo de retorno, e o
  espaco entre a contagem de SSAs e "Importar XLSX" volta a ser exato.
- Filtros avancados: um filtro de texto importado sem prefixo (ex.: `APV,ADM` no
  JSON de filtros) aparece marcado no popup de valores, como a consulta o le
  (`=APV,=ADM`); antes nada vinha marcado e "Aplicar" apagava o filtro.
- Filtros avancados: o cartao Macro cresce ja durante "Carregando relatorio" e
  quando o relatorio falha, sem desenhar essas linhas por cima da fileira de
  baixo; no macro so de grafico, a mensagem de erro cortada mostra o texto
  inteiro ao passar o mouse.
- Colunas: o filtro por nome digitado no seletor de colunas nao passa mais para
  a lista de colunas das Preferencias (e vice-versa); antes as Preferencias
  abriam mostrando so parte das colunas com o campo de filtro vazio.
- Analytics: cancelar a primeira carga da janela de alerta nao deixa mais o
  painel parado; "Salvar alerta" volta a atualizar os graficos, e reabrir a
  janela recarrega o painel.
- Importacao: dois bancos usando a mesma pasta `docs_entrada` ("Trocar banco")
  nao apagam mais a copia temporaria de planilha externa que o outro banco ainda
  precisa consolidar; antes, voltar ao primeiro banco travava toda importacao
  com "consolidation source and destination state is ambiguous". As copias novas
  levam a marca do banco no nome; copias antigas, sem marca, seguem a regra
  anterior.
- Campos numericos: um valor digitado fora do limite ou que o programa arredonda
  (ex.: espera do SQLite em multiplos de 5) volta a mostrar o valor realmente
  usado; antes o campo continuava exibindo o numero digitado.
- Importacao: quando uma importacao falha ou e cancelada depois de gravar parte
  das linhas, a grade recarrega e a barra de status continua mostrando a falha;
  antes o recarregamento apagava o erro e mostrava "Consulta concluida".
- Filtros avancados: quando a lista de valores de reprogramacoes nao carrega
  (banco travado, erro), o popup mostra a falha e "Tentar novamente", como os
  filtros de texto; antes mostrava "Sem valores".
- Analytics: com a janela de analises aberta de um mes para o outro, o mes que
  acabou de fechar passa a ser alcancavel pelo ">" ao reabrir ou voltar a janela;
  antes so "Ultimo mes completo" chegava nele.
- Menu Exibir: o item "Ocultar detalhes" passa a se chamar "Mostrar detalhes",
  como a opcao das Preferencias; a marca indicava o contrario do rotulo.
- Rescan e assistente de dados: a copia do banco espera o tempo configurado
  (`--sqlite-busy-wait-ms`, padrao 3 s) quando outro programa esta gravando no
  banco de origem; antes falhava na hora com "Falha ao copiar banco".
- Detalhes: o painel da SSA selecionada na grade mostra as relacoes "Origem" e
  "Relacionada" mesmo com essas colunas ocultas (padrao); antes so a janela de
  detalhes destacada as mostrava.
- Inicializacao: uma falha ao abrir o app (ex.: arquivo de preferencias
  invalido) e o aviso de analises indisponiveis passam a ficar gravados em
  `config/logs/ssa.log` e na lista de log recente; antes o app fechava sem
  deixar registro quando nao havia console.

### Alterado

- Resumo da importacao: SSAs que a planilha nova trouxe com os mesmos dados
  (so o arquivo de origem muda) aparecem como "verificadas", separadas das
  "atualizadas", que agora contam apenas mudanca real de valor. Ex. real:
  "SSAs com Reprogramacoes" do dia seguinte passa de 3.035 atualizadas para 16
  atualizadas e 3.019 verificadas. A linha de resumo da CLI ganha `verified=N`.
- Importacao que falha ou e cancelada depois de gravar linhas agora atualiza a
  tabela e o analytics, mantendo a mensagem de falha; se a recarga apos uma
  importacao bem-sucedida falhar, o erro da recarga continua visivel em vez de
  ser coberto pela mensagem de sucesso.
- Configuracao inicial com "Importar banco" usa a API de backup do SQLite: um
  banco aberto por outro aplicativo em modo WAL (como o SSA Python) e copiado
  com as transacoes ainda no arquivo `-wal`; antes a copia era recusada como
  banco invalido.
- Exportacao de grafico (PNG e SVG) so substitui o arquivo quando a gravacao
  termina por completo.
- Log rotativo: mensagens com quebra de linha ficam em uma unica linha (quebras
  escapadas como `\n`), e falha de gravacao no disco passa a ser detectada.
- Colunas: `numero_ssa` nao pode mais ser ocultada (ocultar quebrava detalhes,
  SAM e copia); preferencias antigas sem ela a recebem de volta na primeira
  posicao. Alteracoes de colunas nao aplicadas no seletor nao sao mais salvas
  ao trocar o tema ou fechar o aplicativo.

## 0.9.17 - 2026-08-04

### Corrigido

- O report de executadas volta a publicar a semana em formato compacto
  `YYYYWW` apos a mudanca de `bucket_key` analitico (ex.: `202503`), sem
  truncar para o ano.
- Import incremental isola workbook rejeitado sem descartar irmaos ja
  aceitos no mesmo lote; falhas operacionais e avisos de derivadas ficam
  classificados no resumo do operador.
- Analytics: chaves ISO compactas, controles de periodo alcancaveis,
  exportacao de grafico com titulo/legenda e rotulos sem sobreposicao.
- Harness nativo Windows/WSL/Debian isolado por host; package Windows amd64
  MSVC gera zip, portable, installer e standalone.

### Validacao

- Windows release amd64/msvc: `645/645` testes, package em
  `dist/windows/amd64/msvc/final/`.
- Tag anotada `v0.9.17` publicada em GitLab (`origin`) e Bitbucket.

## 0.9.16 - 2026-07-25

### Operacao

- Tag anotada `v0.9.16` como marco antes do wizard unificado
  "Configurar Dados" e do hardening de first-run/import.

## 0.9.15 - 2026-07-20

### Corrigido

- O dialogo de importacao e rescan agora termina com titulo humano, resumo
  unico e inventario causal por arquivo, sem repetir o payload tecnico.
- O grafo de derivadas usa bounds reais, centra o conjunto no viewport e
  roteia ligacoes da segunda fileira sem atravessar os nos da primeira.
- O smoke macOS padrao nao depende mais de janela interativa, remove evidencia
  antiga antes dos gates, exige banco e preferencias novos e falha se a
  captura nao terminar ou nao produzir arquivo.
- Todas as fronteiras relevantes do smoke propagam falha explicitamente, sem
  depender da semantica fragil de `set -e` dentro de funcoes condicionais.

### Validacao

- `./run-macos-smoke-clean`: exit zero, `642/642` testes em `81.94 s`.
- PNG novo `1580x940`, 236228 bytes; banco runtime igual ao banco fonte.
- Semgrep, Gitleaks, TruffleHog, detect-secrets, formatadores, ShellCheck e
  clang-tidy sem finding novo bloqueante.

### Operacao

- `./run-macos-smoke-clean` e deterministico/offscreen por default.
- `./run-macos-smoke-clean --open` adiciona a janela interativa depois do
  preflight; seu tempo de vida depende do operador.

## 0.9.9 - 2026-07-15

### Corrigido

- Fontes substituidas durante o staging agora sao rejeitadas mesmo quando
  preservam tamanho e mtime; a identidade do arquivo tambem e comparada.
- Estados excepcionais com descricao (`ASE - ...`, `ADI - ...`, `SCC - ...`)
  continuam elegiveis por semana de cadastro sem exigir uma data inexistente.
- Estados terminais preservam e enriquecem indicadores de execucao, incluindo
  semana, responsaveis, execucao simples e descricao da execucao.
- Quando uma planilha traz `emission_datetime` e `issue_datetime`, emissao e a
  fonte primaria e issue e fallback somente quando emissao esta vazia.

### Validacao

- Build canonico `SSA_CPP_PRESET=dev ./scripts/build-macos.sh` concluido.
- Suite canonica local: 396 de 396 testes.
- Icone presente no bundle macOS e no ZIP/DMG gerados localmente.
- Backup local de `CMakeLists.txt` criado antes da alteracao de versao.

## 0.9.8 - 2026-07-15

### Adicionado

- Politica de snapshot SSA com nome da planilha como evidencia primaria,
  suporte auxiliar a data de criacao do arquivo e semana de cadastro para
  estados excepcionais.
- Perfis de fonte para executadas, derivadas/relacionadas, desvios e planilhas
  gerais, sem alterar o schema SQLite.
- Politica autocontida para reservar colunas futuras de historico de execucao;
  no schema atual, `descricao_execucao` continua sobrescrevendo o valor.
- Inspector opcional somente leitura usando Apache Arrow, desativado no build
  padrao e sem qualquer escrita no banco.

### Alterado

- Merge incremental preserva campos ricos quando a planilha nova e esparsa e
  permite enriquecer indicadores de execucao, atraso e parciais em snapshots
  elegiveis.
- `STE` e `SCA` permanecem terminais; `SCS` e transitorio. Um estado terminal
  nao e substituido por outro estado.
- Valores numericos invalidos sao rejeitados antes da mutacao SQLite, com
  rollback transacional.

### Validacao

- Build canonico `SSA_CPP_PRESET=dev ./scripts/build-macos.sh` concluido.
- Suite canonica local: 379 de 379 testes.
- Preset opt-in `dev-arrow` configurado com Apache Arrow 25.0.0 e smoke
  somente leitura concluido.

## 0.9.7 - 2026-07-15

### Adicionado

- Importacao explicita de derivadas em CSV, TXT, TSV, XLSX e XLSM, com XLS
  legado somente por selecao e preflight visivel do LibreOffice.
- Manifestos SAM validados antes do staging; workbook, schema e contagem fisica
  conferidos dentro de uma unica transacao SQLite atomica.

### Alterado

- Resultado SAM no limite de 200 linhas e rejeitado como potencialmente
  truncado; falha de qualquer setor impede o commit do lote completo.
- A ordem prioritaria de valores de setor e responsavel possui uma unica
  constante de dominio compartilhada entre display e SQL.
- O seletor de colunas recebe o acionador real, usa `Overlay.overlay` e resolve
  posicao e tamanho juntos com clamp nas bordas durante resize.

### Corrigido

- Importacao de derivadas rejeita self-loop, multiparent e filho inexistente,
  deduplica arestas e preserva pais ausentes em lote parcial.
- Fechar o menu de contexto nao fecha o seletor de colunas recem-aberto; o
  popup continua ancorado ao acionador durante redimensionamento da janela.

### Validacao

- Suite canonica local: 366 de 366 testes.
- Smoke QML prova clique real do menu, fechamento, ancoragem e resize visivel
  em 1180x760 e 1500x900.
- Scanners de codigo e segredos passaram; revisao independente final limpa.

## 0.9.6 - 2026-07-15

### Adicionado

- Contrato publico de importacao com `NoChanges`, resultado por arquivo e
  metricas reconciliadas de descoberta, validacao, escrita e consolidacao.
- Catalogo SSA com 77 campos canonicos, 184 labels de origem e 168 aliases
  normalizados, leitura de todas as worksheets, datas Excel 1900/1904 e
  rejeicao de formulas sem valor em cache.
- Journal SQLite transacional para retomada idempotente da consolidacao
  pos-commit.

### Alterado

- Rescans processam o acervo sequencialmente sem limite global de 64 arquivos;
  o guard de 64 permanece apenas para selecao externa explicita.
- O import SSA principal aceita somente XLSX. O conversor LibreOffice continua
  isolado e nao participa de discovery, rescan ou importacao SSA.
- Incremental usa merge seletivo e full rescan e all-or-nothing, sem transformar
  campo ausente em `NULL` nem publicar subconjunto valido.

### Corrigido

- Snapshot antigo nao substitui registro novo; empate temporal preserva estado
  e permite apenas enriquecimento autorizado.
- Full misto, header desconhecido, SSA invalida e conflito preservam o banco e
  as fontes anteriores.
- Shutdown forcado publica `Drained` somente sem start pendente nem arvore
  ativa; falha de termination bloqueia novos processos ate drain comprovado.
- Lider de processo que sai durante startup nao deixa descendente fora do
  registry ou da barreira.

### Validacao

- Suite canonica local: 340 de 340 testes.
- Fixture de 250 mil linhas respeita o limite adicional de RSS de 256 MiB.
- Testes de processo e cleanup foram repetidos 20 vezes sem corrida.

## 0.9.5 - 2026-07-14

### Corrigido

- Full rescan invalido preserva o banco anterior e nao consolida fontes sem
  commit SQLite valido.
- Cancelamento e falha removem somente artefatos de staging pertencentes a
  operacao; falha real de cleanup possui estado explicito e nao e inferida pelo
  instante do stop token.
- Falhas de preflight e leitura de diretorios sao `Failed` com razao publica
  segura e diagnostico tecnico separado; rejeicoes de politica continuam
  `Rejected`.
- Contagens de falha de consolidacao usam fontes nos retornos de preflight e o
  total de falhas inclui conversoes XLS malsucedidas.
- Override do conversor XLS exige arquivo executavel e os testes nao dependem
  da presenca de LibreOffice no `PATH`.

### Validacao

- Reutilizacao do supervisor apos barreira de shutdown bem-sucedida possui
  teste de regressao repetido, sem liberar a protecao fail-closed apos timeout.
- Markdownlint aceita headings iguais em releases diferentes e continua
  rejeitando duplicatas sob o mesmo pai.
- Build, testes e pacote macOS usam exclusivamente os presets e scripts
  canonicos documentados no repositorio.

## 0.9.4 - 2026-07-14

### Corrigido

- Conversao XLS indisponivel agora retorna mensagem publica segura e mantem o
  detalhe tecnico separado no diagnostico.
- Teste de retry da limpeza SAM reconhece que falha por permissao nao pode ser
  simulada quando o runner Linux executa como root.

### Validacao

- O fluxo macOS explicita o wrapper interativo `./run-macos-smoke-clean`, o
  smoke offscreen nao interativo e o empacotamento release.

## 0.9.3 - 2026-07-13

### Adicionado

- Estados publicos `Idle`, `Running` e `Canceling`, com terminal `Canceled`
  emitido somente depois que o trabalho realmente termina.
- Cancelamento contextual no status e encerramento responsivo com confirmacao
  forcada apos 10 segundos.
- Supervisor unico de arvores de processos com process group em Unix/macOS e
  Job Object em Windows.

### Alterado

- Consultas, valores distintos, exportacao, preferencias, presets, validacao
  de banco e workflows observam stop sem bloquear a thread da GUI.
- Mensagens publicas sao seguras; detalhes tecnicos ficam somente no log.
- Versao do projeto, GUI, CLI e pacotes atualizada para 0.9.3.

### Corrigido

- Cancelamento nao publica terminal antecipado, duplicado ou stale.
- Latest-wins cancela consultas distinct obsoletas e mantem apenas a ultima
  intencao pendente, sem deixar popup em loading permanente.
- Escritas SQLite abrem transacao antes de DDL e mutacoes persistentes;
  rollback e verificado e manutencao opcional pos-commit nao altera o terminal.
- Copia, conversao XLS e extracao XLSX removem temporarios parciais em falha
  ou cancelamento.
- Encerramento forcado impede novos starts, mata arvores registradas e nao
  mascara falha de cleanup como sucesso.

### Seguranca

- Cancelamento antes do commit preserva o estado anterior; morte de processo
  durante escrita deixa o banco integral, nunca parcialmente publicado.
- Arquivos JSON sao publicados por `QSaveFile` e artefatos por rename atomico.

## 0.9.2 - 2026-07-13

### Adicionado

- Historico de ate 10 estados de filtros na GUI, retorno de varios niveis e
  copia textual para a area de transferencia.
- Dialogos Ajuda e Sobre com contrato C++ real e versao de `PROJECT_VERSION`.
- Troca assincrona para outro banco SQLite validado em modo somente leitura.
- Consolidacao pos-commit dos arquivos efetivamente importados.
- Atualizacao SAM REST opcional por meio do projeto `scrap_report` local.

### Alterado

- Gates locais da 0.9.2 agora usam cppcheck com `compile_commands.json` e
  filtros de producao, `all_qmllint`, comparacao nao mutante do qmlformat e
  scans de segredo com escopo explicito.
- Preferencias passam ao schema 13 com migracao automatica de documentos no
  schema 12 para defaults SAM desabilitados.
- Versao do projeto, GUI, CLI e pacotes atualizada para 0.9.2.

### Corrigido

- Limpar a busca geral nao dispara mais duas consultas consecutivas.
- Undo de filtros preserva o contrato latest-wins e restaura somente
  condicoes, sem manter resultados antigos.

### Seguranca

- Banco alternativo e validado em modo somente leitura antes do processo de
  substituicao.
- Atualizacao SAM exige HTTPS, CA explicita e manifesto estrito, executa `uv`
  sem shell e nao aceita nem persiste senha, token ou segredo.
