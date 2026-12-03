# Release notes v0.9.106

Tag `v0.9.106`, 2026-12-01. Correcoes da auditoria externa de 2026-12-01 (lotes A a F) e os
pedidos do dono do mesmo dia: o SAM abre numa coluna a direita, detalhes com relacoes recolhiveis e
campos compactos, faxina dos relatorios e o grafico da analise customizada maior e legivel. A lista
completa esta no `CHANGELOG.md`, secao 0.9.106.

Pacotes publicados: so Windows 11 amd64 (instalador e zip), feitos e abertos localmente antes de
publicar. Debian, macOS e arm64 ficam para depois, por decisao temporaria do dono (as plataformas
continuam mantidas no codigo, nos scripts e no CI). Nenhum build de CI/CD rodou para esta tag.

## Novo

- Abas do SAM: com uma pagina do SAM na frente, a busca, a tabela e os detalhes ficam a esquerda e
  o SAM abre numa coluna a direita, com divisor arrastavel.
- Detalhes: "Relacoes (n)" recolhe e mostra o diagrama; Preferencias > Detalhes escolhe se ele abre
  aberto e se fica acima ou abaixo dos campos. Opcao "Campos compactos (colunas pela largura)".
- Analise customizada: grafico com o dobro da altura, texto maior, PNG/SVG com 3 vezes os pixels
  (saiu com 2 vezes nesta versao: ver "Correcao posterior" abaixo; as 3 vezes vieram na 0.9.107),
  titulo "SSAs executadas de 202645 a 202648", arquivo exportado com esse nome e opcao "Legenda"
  (no grafico ou separada, em ordem alfabetica por setor, por divisao ou geral).

## Correcoes principais

- Analises: pendentes sem as SSAs SCC (6.252 em vez de 7.408 no banco real); a primeira abertura
  recalcula uma vez a semana atual gravada pela regra antiga.
- Analises, painel: "Historico" com 12 meses ISO ate o fim do periodo; graficos em grupos com
  titulo; botoes de periodo dizem o calendario.
- Abertura: o historico das analises so e conferido por inteiro quando muda; depois de uma
  importacao com dados novos nao confere de novo (1,8 s a menos antes da janela, banco real).
- Exportar lista (CSV): BOM UTF-8 e CRLF, o Excel abre os acentos certos.
- Abas do SAM: pedido de senha HTTP 401 recusado com aviso na aba; downloads de duas janelas nao
  se perdem; fechar espera o arquivo em gravacao e diz isso.
- Portatil (Windows): se faltar arquivo na copia extraida, extrai de novo; pasta parcial apagada.
- macOS: "Abrir" e "Abrir pasta" nunca abrem pastas que o macOS executa.
- Pacotes: sem o plugin de posicao NMEA, que nunca carregava.

## Correcao posterior (2026-12-01, 21h40)

- O PNG/SVG da analise customizada desta versao sai com 2 vezes os pixels, nao 3 como dito acima:
  o exportador do programa (`ChartImageExport.cpp`) usava escala fixa 2. Corrigido na `dev` depois
  da tag; entra no proximo release.

## Validacao

- Suite completa Windows (Debug) no codigo desta tag; testes novos do titulo, da ordem da legenda e
  da legenda separada.
- Pacote Windows 11 amd64 feito com `scripts\package-windows.ps1 -Release` no HEAD da tag e aberto no
  banco copia antes de publicar; SHA-256 em `SHA256SUMS`.
