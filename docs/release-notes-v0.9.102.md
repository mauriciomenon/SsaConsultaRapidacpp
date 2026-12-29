# Release notes v0.9.102

Tag `v0.9.102`, 2026-11-23. Correcoes menores sobre a 0.9.101 (`docs/release-notes-v0.9.101.md`).
Sem recurso novo.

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
