# Release notes v0.9.102

Tag `v0.9.102`, 2026-11-23. Correcoes menores sobre a 0.9.101 (`docs/release-notes-v0.9.101.md`),
pedidas pelo dono com captura de tela. Sem recurso novo. Pendencias:
`docs/plans/2026-11-15-pendencias-pos-0.9.99.md` e o plano do proximo branch (handoff).

## Correcoes

- Detalhes da SSA (painel e janela), commit `a6e2407`: os nomes dos campos eram cortados
  ("Resp. Programacao", "Descricao Execucao") porque a coluna tinha largura fixa com reticencias
  desde 2026-07-02 e os nomes curtos vinham de 2026-07-17. Agora a coluna mede o maior nome
  mostrado (`Theme.detailsLabelColumnWidth`, ate 40% da largura) e usa o nome completo do catalogo
  quando existe.
- Ordem padrao dos detalhes (`a6e2407`): "Descricao Execucao" logo apos "Resp. Execucao"; "Data
  Planilha" penultima e "Arquivo" ultimo, mesmo com campos fora da ordem preenchidos. Preferencias
  que guardam a ordem padrao antiga (gravada a cada mudanca de preferencia) passam para a nova; uma
  ordem escolhida pelo usuario e mantida. Sem mudanca de versao do esquema de preferencias.
- Menu do botao direito nos detalhes (`d75216a`): Copiar selecao, Copiar valor, Copiar campo e
  valor, Copiar todos os campos e Selecionar tudo. A versao C++ nunca teve esse menu (a versao
  Python herdava o menu nativo do QTextBrowser). Toda copia, inclusive Ctrl+C, mostra "Copiado"
  junto ao campo; no painel tambem "Texto copiado" na barra de status. O menu da tabela nao mudou.

## Fora desta versao (proximo branch)

- Exportacao PNG/SVG dos graficos e diagramas em alta resolucao, com fundo do tema, transparente,
  claro ou escuro (hoje `grabToImage` sem `targetSize` sai no tamanho da tela).
- Linha do tempo e transicoes a partir dos relatorios antigos: POC de varredura antes de mudar a
  importacao e o banco.
- Sobreposicao de etiquetas no grafico da analise (espera captura).

## Validacao local

- Testes novos: `details_labels_are_never_cut_in_the_panel_or_the_window`,
  `details_fields_right_click_copies_with_feedback_in_the_panel_and_the_window` (QtTest),
  `details_fields_end_with_sheet_date_and_file_and_use_full_labels` (QtTest), `json preferences
  move the old default details order to the current default` (Catch2). O teste dos nomes falha com
  a largura fixa antiga (sabotagem conferida em densidade compacta).
- ctest dev completo: 443 testes, 0 falhas; 4 pulados por projeto (168; 240 so no Windows; 334 e
  340 so com dados reais por variavel de ambiente).
- clang-format, qmlformat, all_qmllint, cppcheck, semgrep, detect-secrets, trufflehog e gitleaks
  limpos nos arquivos e commits novos.
- Pacotes locais: ver `dist\windows\amd64\msvc\final\SHA256SUMS` (Windows) e o pacote Debian do
  WSL.
