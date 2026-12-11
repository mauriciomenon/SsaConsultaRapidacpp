# Release notes v0.9.110

Tag `v0.9.110`, 2026-12-11. Release da `master` depois do merge do branch `pos-pr17`: correcoes da
trava de SQLite nas Analises (P159), ajustes das Preferencias e da linha de Periodo (P158 c, e, f,
f2, g, h, i), recontagem dos cartoes de etapa na virada do dia e em "Carregar dados", janela de tema
no tamanho do conteudo e "Preferencias" a esquerda de "Ajuda". A lista completa esta no
`CHANGELOG.md`, secao 0.9.110.

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de
publicar. Debian, macOS e arm64 ficam para depois, por decisao temporaria do dono (as plataformas
continuam mantidas no codigo, nos scripts e no CI).

## Alterado

- Preferencias, janela: 800 px de largura nas letras Pequena e Normal, 920 na Grande e 1040 na
  Maior, nunca maior que a area util da tela; as abas dividem a barra por igual e a sobra do
  arredondamento vai para "Filtros avancados".
- Preferencias, aba Detalhes: "Mostrar detalhes" e os dois "Diagrama de relacoes" viram caixas
  Sim/Nao; "Campos" escolhe entre Padrao e Compactos (automatico, 2 ou 3 colunas); "Largura dos
  detalhes" escolhe entre Fixa em px e Proporcao da janela.
- Preferencias, aba SAM: "Habilitar atualizacao SAM" e "Executar automaticamente" viram caixas
  Nao/Sim; intervalo padrao 30 minutos ("Padrao: 30", sem sobrescrever valor ja gravado); "Largura
  da coluna (%)" de 30% a 70% de 5 em 5 (padrao 50), mantendo a proporcao ao redimensionar; exemplo
  e dica sem `scrap_report`.
- Analises, analise personalizada: a linha do Periodo mostra so as semanas ISO e as quintas-feiras
  da primeira e da ultima semana; a explicacao completa fica no "?" ao lado de "Periodo", e os "?"
  do formulario abrem na altura inteira do texto.

## Correcoes principais

- Analises (P159): um banco em uso por outro programa na abertura, na reorganizacao das tabelas ou
  na troca de esquema antigo nao fecha mais as Analises pela sessao inteira; abrir o menu Analises
  tenta novamente, e fechar o programa ou "Cancelar tudo" interrompe a espera. Se so a ficha de
  conferencia falhar, as Analises abrem assim mesmo; um erro interno nao e mais tomado por "banco
  em uso". A primeira pagina sem resumo de contagem usa a contagem direta enquanto outro programa le
  o banco, e a limpeza da Manutencao conclui mesmo com leitor externo no arquivo de analises.
- Cartoes de etapa da janela principal: recontam na virada do dia com o programa aberto, em todo
  pedido de atualizacao de dados (tambem quando nada mudou) e em "Arquivo > Carregar dados",
  registrando o tempo no log ("Stage indicators counted in N ms").
- Barra de menus: "Preferencias" volta para a esquerda de "Ajuda".
- Janela "Personalizar tema": abre no tamanho que o conteudo pede (limitada a area util em telas
  pequenas).

## Validacao

- Ver a secao "Resultado do release 0.9.110" em `ROUND_STATUS.md` (suite Release, pacote, abertura
  na copia do banco nos cenarios A e B e SHA-256).
