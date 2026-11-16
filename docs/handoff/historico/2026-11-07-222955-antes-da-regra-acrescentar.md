# Handoff (2026-11-07 ~22:15). Historico integral desta sessao: `.clawness/handoffs/done/2026-11-07-221449-varredura-completa-e-leitura-de-docs.md`
**Autostart:** yes
REGRA DO DONO: nada daqui se encurta sem arquivar a copia integral em `handoffs/done/`; atualizar a cada etapa. LER os arquivos de verdade antes de avaliar; nada de relatorio de agente sem conferir.

## Onde estamos
Repo `C:\Users\<user>\gitlab\ssa_consulta_rapida_cpp`, branch `rev`, HEAD `bc71d7f` (R2 parte 1), 22 commits LOCAIS sem push sobre `b82904f`
(PR #10 / MR !1 ainda em `b82904f`). Arvore: so DOCS editados e NAO commitados: `RECOVERY_BACKLOG.md` (P49 P52 P54 P55 P59 P60 P61 corrigidos;
P63-P89 novos; marcadores L-A1/SEARCH-PYTHON-N6-N8/DERIVADAS-SYNC-COMPLETE como SUPERSEDED), `ROUND_STATUS.md` (bloco 2026-11-07),
`docs/plans/2026-11-04-control-list.md` (R9, R4, D5 feitos), `docs/development/roadmap.md`, `docs/slice6_stability_closure.md`,
`docs/backlog/README.md`, `docs/release-notes-v0.9.98.md`. Nenhum codigo mudou nesta sessao desde `bc71d7f`.
TAMBEM atualizados a pedido do dono (15 arquivos de docs no total, tudo nao commitado): contratos `docs/contracts/ssa-import.md`, `sqlite-schema.md`,
`sam-ssa-analytics.md` e os docs `docs/development/build-run-test.md`, `qt-resilience-progress-report.md`, `theme-authoring.md`,
`docs/architecture/system-overview.md`, `docs/adr/0005-github-actions-first.md`. Regra: nada inventado; onde o dono ainda nao decidiu, os docs
registram as DUAS opcoes (P86: teto so no import externo ou elevar o teto; P88: contagem invalida rejeita o arquivo ou vira NULL com original;
P65: manter paridade com o Python ou sincronizar derivadas uma vez; ADR 0005: GitHub de julho indisponivel x de novembro com `ci`/`codeql`
verdes, estado atual NAO verificado por causa do token do `gh`). Pendentes de decisao do dono, ainda como "open item" nos contratos: P86, P88.

## Proxima acao (imediata, sem editar codigo)
1. Terminar a LEITURA (somente leitura) do que falta, lista exata em `RECOVERY_BACKLOG.md` ("AINDA NAO LIDOS"): `ROUND_STATUS.md` 130-2297;
   `docs/plans/2026-07-17-v0.9.10-audit-handoff.md` e `-follow-up.md`; `docs/plans/2026-08-01-analytics-chart-labels-presets-plan.md`;
   `docs/development/qt-boundary-audit.md`; `docs/superpowers/*`; xlsx/docx de paridade; release notes 0.9.2-0.9.15; deep-dive secoes 1-6, 8-12, 14.
   Registrar cada achado no backlog com arquivo:linha e dizer se foi lido ou estimado.
2. Depois apresentar o PLANO do P86 e PEDIR autorizacao antes de editar codigo.

## Defeito mais urgente: P86 (autorizacao do dono necessaria para editar)
O rescan completo recusa o acervo quando a soma dos arquivos passa de 1 GiB: `ImportFileStager.cpp:630` chama `preflightFiles` com todos os
candidatos (teto `:26`, soma `:185-187`). Acervo de teste 897 MiB (87,6%), pasta real 842 MiB (82%), ~80 MiB/mes, teto em ~1,5 mes. O contrato
(`ssa-import.md:9-11`) diz "sem limite de corpus"; so `importExternalFiles` tem teste (`SpreadsheetImportWorkflowPortTests.cpp:9660`).
Plano: teste vermelho (rescan de pasta com arquivos esparsos somando > 1 GiB), aplicar o teto total so em `stageExternalFiles`, manter o teto por
arquivo (128 MiB), `ctest -L import`. Nao tocar no limite de 64 arquivos do import externo.

## Outros defeitos (detalhe, arquivo:linha e gravidade no backlog)
P63 R12 (media), P64 R2 sidecar (media), P65 R10 (>64 arquivos, paridade com Python F07), P66 R3 e P67 R1 e P68 R13 (LATENTES: 0 casos nos dados
reais), P73 GUI (Copiar/Exportar travados ate o fim, `AppSpinBox`, tooltip do cabecalho sem `hoverEnabled`), P74 (`SearchTabsViewModel::close`
volta sempre a aba 0), P75 macro aceita semana futura, P76 rollback do pacote sem teste, P77 docs/contratos defasados, P83 script de instalacao do
banco, P84 R2 e de TEMPO (cronometrar `b82904f` x HEAD antes de mexer em memoria), P85 codigo morto `conflict`, P88 inteiro invalido (3 docs
dizem 3 coisas), P89 analises (periodo de relatorio usado como historico; `loadAvailability()` so chamado por teste).

## R2 parte 2 (memoria): ADIADO pelo dono; plano revisado nos furos
Candidato mais forte aos +1,7 GB do arquivo de 12-06: `SsaSourceValueSet` (no de `std::map` por celula, 400-750 B, SHA-256 copiado em first/last,
`SsaSourceValues.h:13-41`). NAO medido. Saidas que mantem "arquivo invalido nao adiciona nada": guardar o prefixo da ocorrencia uma vez por
planilha, ou gravar em pedacos no savepoint (rollback nos caminhos `HeaderNotRecognized` e `NoValidRows`). Passos "liberar sharedStrings" e
"shrink_to_fit" do plano antigo sao INUTEIS. Detalhe completo no handoff arquivado, secao "FUROS DO PLANO R2 PARTE 2".

## Uncommitted / meio feito / armadilhas
- Scratchpad (ephemero, some com a sessao): `C:\Users\<user>\AppData\Local\Temp\claude\5de29ddbc3e467c5\30fc8365-2b84-4488-9866-1a95d9ad262a\scratchpad\`.
  O banco MAIS NOVO (2.119 planilhas) esta so em `r2new2\new.db` + `new.analytics.db`; `corpus2\` (copia do acervo), `bin\cli-base.exe`/`cli-new.exe`,
  `dbcompare.py`, `measure-r2.ps1`. COPIAR para pasta persistente se ainda forem precisar.
- `gh` com token invalido: PR #10 e comentarios NAO foram lidos (`gh auth refresh -h github.com`, so o dono).
- Pacote em `dist\windows\amd64\msvc\final\` e de `6d757e8` (957/957): nao tem `6a7e398` nem `bc71d7f`. Refazer so com ordem do dono.
- Import MOVE planilhas para `processadas`; CLI tem trava de instancia unica (`QLockFile`); PATH minimo para ctest quebra o `build-windows.ps1`.
- Nunca heredoc; so Edit/Write. Nao criar branch/worktree/PR sem autorizacao dedicada. Push so com ordem do dono.

## Perguntas abertas ao dono
Autorizar editar codigo do P86 (recomendo a opcao A dos contratos)? Posso commitar os 15 arquivos de docs localmente, em um commit ou por area? Escolher P88 (A ou B)? Instalar o banco novo (P56/P83)? D6 e demais decisoes (P62, P78, P82)?
Executar `gh auth refresh`? Decidir P65 (paridade com Python) e P88 (inteiro invalido).
