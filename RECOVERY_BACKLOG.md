# Recovery Backlog

Fila das pendencias abertas. Reorganizado em 2026-12-15 (ordem do dono): os itens concluidos estao em
`docs/backlog/concluidos.md`; as listas antigas e as secoes historicas, palavra por palavra, em
`docs/backlog/historico/backlog-ate-2026-12-15.md`. Um ID que nao esta no indice abaixo esta num desses
arquivos. Nao existe P15: a numeracao pula de P14 para P16 desde a tabela Entregue (causa nao registrada; os IDs
nao foram renumerados). O indice e a tabela sao conferidos por `scripts/checks/backlog_check.py` (hook
backlog-check do pre-commit e job de mesmo nome no CI); depois de mudar a tabela, rode
`uv run --script scripts/checks/backlog_check.py --write-index`.

## Indice da fila aberta (gerado da tabela; nao editar a mao)

<!-- indice:inicio -->
| ID | Status | Tipo | Item (inicio) |
|---|---|---|---|
| P28 | ABERTO | produto | Busca pela CLI: o processo encerra antes de montar o indice FTS5, ... |
| P32 | PARCIAL | teste | ssa_qml_help_about_tests levou 50 s de 60 s com a CPU saturada |
| P50 | BLOQUEADO | produto | Etiqueta de pessoa nas analises pelo login SOM do Relatorio de ... |
| P57 | BLOQUEADO | produto | Macro: contagem visivel de STE/SES sem semana executada (a execucao ... |
| P58 | ABERTO | produto | R1: copia parcial do banco aos 3 min, aos 6 min e a cada 10 min ... |
| P59 | PARCIAL | produto | R2: desempenho da importacao (Release: 26 min para 2.076 planilhas, ... |
| P61 | PARCIAL | infra | .sh do hook block-heredoc (WSL/zsh) nao escrito; o y real nao ... |
| P62 | BLOQUEADO | produto | Decisoes do dono: D6 contagem x rotulo, D1 eventos, D2 derivadas, D3 ... |
| P51 | ABERTO | produto | Analise customizada: opcoes "incluir series zeradas" e "etiqueta de ... |
| P52 | PARCIAL | produto | Regressoes de analises do handoff de 03/11: janela externa do grafico ... |
| P53 | ABERTO | produto | Calendario SOM 2026/2027 (feriados, meio dia, dia ponte) como fonte ... |
| P49 | PARCIAL | produto | App fica com PID ativo depois de fechar a janela (relato do dono ... |
| P48 | ABERTO | produto | Colunas de arvore de derivadas: hoje so qtd_derivadas (filhas ... |
| P44 | PARCIAL | teste | Testes QML ~3x mais lentos no Windows em 2026-11-02/03 com a maquina ... |
| P36 | ABERTO | infra | ~14 handlers da fronteira Qt repetem catch(std::exception)/catch(...) ... |
| P37 | ABERTO | externo | Janela de importacao: validar arrastar/fechar pela barra nativa, ... |
| P30 | ABERTO | externo | Validar nos hosts nativos os pacotes Debian e macOS com FTS5 ... |
| P9 | ABERTO | produto | Desempenho do rescan de 437 planilhas (~3 min); medir antes de ... |
| P29 | ABERTO | infra | Tamanho do indice de busca (~127 MB para 46 mil SSAs): avaliar menos ... |
| P18 | ABERTO | infra | Indicadores e banco em WAL confirmam em arquivos separados; ... |
| P20 | ABERTO | produto | Desempate de linhas equivalentes e escolha de valores_originais: C++ ... |
| P22 | ABERTO | teste | Windows CI: teste QML diferente encerra sem saida de vez em quando ... |
| P33 | ABERTO | teste | Atualizacao SAM com 8 nucleos ocupados artificialmente: o filho leva ... |
| P19 | ABERTO | teste | Aviso de SSA reaberta emitido antes de um rollback continua no log; ... |
| P23 | ABERTO | externo | Prova em share real Windows/UNC/SMB (importacao, consolidacao, grafo) |
| P26 | ABERTO | externo | Evidencia atual de pipeline GitLab executado e aceito (historico de ... |
| P11 | BLOQUEADO | infra | Pacote Arch de volta ao release (RELEASE-ARCH). DONO 2026-11-09: sera ... |
| P12 | ABERTO | teste | Teste automatico de paridade Python x C++ no CI (dump_db2 dos dois ... |
| P13 | PARCIAL | produto | L6 (LIMIT/OFFSET tipados), L7 (SELECT * nos detalhes), UX-TABLE ... |
| P24 | BLOQUEADO | decisao | Relatorio SAM "SSAs Legadas" continua ignorado; decidir se importa |
| P27 | ABERTO | externo | Tipografia e controles em DPI real Windows/Linux, HiDPI e fontes ... |
| P25 | ABERTO | teste | Profiling valido do prefetch com carga SQLite real |
| P21 | ABERTO | infra | Remover o controle antigo de categoria/savepoint do writer sem mudar ... |
| P39 | ABERTO | teste | Teste deterministico de erro do indice FTS depois do stop, se surgir ... |
| P70 | ABERTO | import | R6 e R17: (R6) planilha nao reconhecida com mais de 1 linha ... |
| P71 | PARCIAL | infra | R11, R15, R16, Q7, Q9: igualdade Unicode difere entre ... |
| P72 | PARCIAL | infra | Derivadas e SQLite: D2 (checagem por contagem de arestas, relatorio ... |
| P73 | PARCIAL | produto | GUI, reverificado em 2026-11-07: (a) Copiar/Exportar do relatorio de ... |
| P74 | PARCIAL | produto | Defeitos novos achados na reverificacao: ... |
| P75 | PARCIAL | produto | A macro de executadas aceita semana futura: o SQL limita a ... |
| P77 | PARCIAL | docs | Contratos desatualizados em relacao as fatias 4-5 e ao CHANGELOG de ... |
| P78 | BLOQUEADO | produto | Plano docs/plans/2026-08-06-sam-ssa-analytics-alignment.md: gates ... |
| P79 | PARCIAL | produto | Pedidos do dono para o proximo branch (lista de controle, secao D; ... |
| P80 | PARCIAL | infra | Infra e sincronizacao: (a) gh com token invalido, PR #10 nao lido (gh ... |
| P81 | PARCIAL | teste | Testes que a revisao pediu e nao existem: BrowseQueryState, ... |
| P83 | PARCIAL | infra | Script install-new-database.ps1 (instalar o banco novo) tem furos: ... |
| P84 | ABERTO | produto | R2 e sobre TEMPO ("o dono quer a velocidade antiga", P59), e as duas ... |
| P87 | ABERTO | produto | Custos pequenos do rescan, lidos em rescanInternal e stageInputFiles: ... |
| P89 | PARCIAL | produto | Achados de ANALISES do contrato sam-ssa-analytics.md §10.3 (09/08) ... |
| P82 | PARCIAL | decisao | Decisoes do dono herdadas da lista de controle, B: F2 (fallback de ... |
| P90 | ABERTO | doc | Doc defasada de remotes: ... |
| P92 | BLOQUEADO | doc | Notas de versao ausentes em docs/: nao ha release-notes-v0.9.13, ... |
| P94 | ABERTO | doc | docs/local/architecture/codebase-deep-dive.md (fora do Git) descreve ... |
| P96 | PARCIAL | produto | Erros na entrada do banco e no import (avaliacao por leitura do ... |
| P126 | PARCIAL | produto | Aba/janela do SAM dentro do app (dono 2026-11-25: navegar entre o app ... |
| P134 | PARCIAL | build | Release "fast track" (dono 2026-11-30: "um dia inteiro", "porque essa ... |
| P140 | PARCIAL | produto | Pendencias da auditoria externa 2026-12-01 depois dos lotes A-F (tudo ... |
| P142 | PARCIAL | produto | Rodada de baratos 2026-12-01 21h (dono: "selecione problemas baratos, ... |
| P143 | PARCIAL | produto | Auditoria externa da noite de 2026-12-01 (colada pelo dono; HEAD ... |
| P144 | PARCIAL | perf/teste | FEITO 2026-12-02 [P144]: (a) CMakeLists.txt (backup ... |
| P145 | PARCIAL | estabilizacao/GUI | Lote corretivo da 0.9.107 (pedido do dono 2026-12-02 noite: ... |
| P146 | PARCIAL | produto | Revisao do PR 13 (2026-12-03, 75 comentarios de revisores ... |
| P148 | PARCIAL | presentation/infra | Onda de interface de 2026-12-03, segunda leva (Preferencias em abas, ... |
| P147 | PARCIAL | presentation | Onda de interface de 2026-12-03 (branch interface-relatorios, itens ... |
| P149 | BLOQUEADO | infra/pacote | Atualizacao automatica e por partes (dono 2026-12-04, ao pe da letra: ... |
| P150 | PARCIAL | presentation/infra | Pos-PR 15 (dono 2026-12-04 22h: "incluir pos pr"; inventario so ... |
| P151 | PARCIAL | varios | Varredura das listas antigas contra este backlog (2026-12-04 22h45, ... |
| P153 | PARCIAL | GUI/SAM | Navegador do SAM: tema escuro e acesso. Pedido do dono 2026-12-06 ... |
| P154 | PARCIAL | GUI/preferencias/analises | ATUALIZACAO 2026-12-08 (dono: "reverter" texto nativo + Lote 1 + Lote ... |
| P156 | PARCIAL | codigo (presentation/QML/testes) | Lote 3 (questionario do dono 2026-12-08, 26 itens; revisao R1-R4 de ... |
| P157 | PARCIAL | produto | Ordens do dono 2026-12-09 tarde (14h-15h), em fila; cada uma com a ... |
| P158 | PARCIAL | GUI/preferencias | Decisoes do dono que as revisoes graficas de 2026-12-09 22h-23h ... |
| P160 | BLOQUEADO | qml | SAM: "ocultar e ocultar e nao fechar. hoje apesar de manter a ... |
| P162 | BLOQUEADO | GUI/regras de tela | Escolhas do Claude e ordens marcadas como abertas nas regras de tela, ... |
| P136 | PARCIAL | build | Abas do SAM no macOS: o Qt WebEngine 6.12.1 existe para mac (extensao ... |
| P133 | PARCIAL | produto | Versao 0.9.105 (dono 2026-11-30: "release da vergonha x.x.1"), depois ... |
| P132 | PARCIAL | arquitetura | Achados da revisao Gemini do P126 (2026-11-30) NAO corrigidos ainda: ... |
| P130 | PARCIAL | arquitetura | Auditoria de camadas do programa todo (2026-11-29, agy + subagente ... |
| P131 | BLOQUEADO | produto | Automatizar a geracao de todos os reports do SAM (dono 2026-11-29: ... |
| P125 | ABERTO | produto | Auditoria 2026-11-25: as planilhas de derivadas ("SSAs Derivadas e ... |
| P124 | ABERTO | produto | Auditoria 2026-11-25: as 2 exportacoes em ingles de 2026-07-28 de ... |
| P119 | PARCIAL | produto | P1 segunda etapa (levantamentos D2/D4 de 2026-11-24, ... |
| P118 | BLOQUEADO | produto | Divergencias C++ x Python achadas pela sessao Python (2026-11-24), ... |
| P115 | ABERTO | produto | Atualizacao automatica do programa a partir das releases do GitHub e ... |
| P114 | PARCIAL | produto | Escaneamento profundo 2026-11-10 (opcao B: Codex read-only + revisor ... |
| P113 | ABERTO | teste | Contraste AA em tela: smoke offscreen (39 paletas) de AppComboBox, ... |
| P112 | BLOQUEADO | externo | SAM: paginacao acima de 200 SSAs por setor (hoje recusa setor com 200 ... |
| P111 | BLOQUEADO | import | D1 (eventos repetidos), estudo futuro: o banco grava cada evento de ... |
| P105 | PARCIAL | infra | resetDatabase esvazia ssa_table mas mantem as tabelas de derivadas; a ... |
| P103 | PARCIAL | produto | Valores de origem por versao de linha (ideia do dono 2026-11-09, ... |
| P100 | PARCIAL | perf | Memoria do import de 250 mil linhas (ssa_import_rss_250k, ... |
| P98 | PARCIAL | teste | Fragilidade da suite sob CPU saturada (medida 2026-11-08 com 8 ... |
| P163 | PARCIAL | codigo/regras | Revisao de regras, modulos e estrutura de 2026-12-13 (pi/Opus partes ... |
| P165 | BLOQUEADO | CI/analise | Lista "verificar" da PR #18 (ordem do dono 2026-12-13 22h50: ... |
| P166 | PARCIAL | codigo/processo | Varredura do codigo por ferramenta, nao so por leitura (dono ... |
| P167 | PARCIAL | testes/CI/processo | Mecanismos que parecem ligados mas nao fazem nada (dono 2026-12-14 ... |
| P175 | PARCIAL | qualidade | DeepSource C++ na PR #19 ("38 resolvidas, 63 introduzidas", dono ... |
| P176 | PARCIAL | git | Nome de usuario do Windows do dono em ~76 linhas adicionadas por 24 ... |
| P177 | PARCIAL | tela | Achados nas fotos das telas de menu (slot ... |
| P179 | ABERTO | tela/processo | Pedidos do dono 2026-12-16 11h, para a proxima conversa: (1) PR #19: ... |
<!-- indice:fim -->

## Plano ativo (fonte unica de status) - atualizado 2026-11-07 (reverificacao das listas antigas), versao 0.9.98

Ultima atualizacao: 2026-11-09 (P56/P83/P63/P64/P65/P85 FEITO; P102/P103/P104 novos; triagem do PR 10).

Atualizacao 2026-11-15 (release 0.9.99): P54, P63 (POSIX), P66, P67, P68, P69 e P76 FEITO; P5 e
P75 parciais. O que ficou fora do release, agrupado por quem destrava (dono, codigo, testes, docs,
externo): `docs/plans/2026-11-15-pendencias-pos-0.9.99.md`. As linhas abaixo continuam a fonte de
status de cada item.

Atualizacao 2026-12-03 (0.9.107 preparada, sem tag; PR 13 `dev` -> `master` aberto): a tabela vai
ate o P146 (itens validos da revisao do PR 13 que ficaram fora do lote de correcao). O titulo
acima guarda a data e a versao da reverificacao de novembro; a data de cada item esta na linha.
Na tarde do mesmo dia os itens (a) e (b) do P146 (lancador do portatil) entraram no lote; a linha
do P146 diz o que foi feito e o que continua aberto.

Atualizacao 2026-12-13 (branch `pos-v0.9.110`, versao 0.9.111, depois do release 0.9.110): a tabela
vai ate o P162; o indice atual das pendencias abertas e a lista de 2026-12-13 no topo deste arquivo.
O titulo e a "Ultima atualizacao" acima ficam como registro.

Regra: cada item muda de status no mesmo commit que o entrega; a mensagem do commit leva a marca
`[Pn]` (`git log --grep='\[P10\]'` acha a entrega), e a evidencia fica na tabela.
Status: ABERTO | EM ANDAMENTO | FEITO | BLOQUEADO (motivo).
Reconciliacao 2026-11-02 (Codex, somente leitura, conferida contra codigo e git log): os 26
marcadores antigos (`[PENDING]`, `[LOCAL-PENDING]`, `[EXTERNAL-PENDING]`, `[PENDING-PRODUCT]`,
`[PENDING-EXTERNAL]`, `[DECISAO-PENDENTE]`) das secoes historicas abaixo foram resolvidos,
declarados obsoletos ou viraram as linhas desta tabela (mapa no fim desta secao). As secoes
historicas ficam como registro; status so nesta tabela.

Atualizacao 2026-12-15 (reorganizacao dos controles, ordem do dono): o status de uma linha aberta comeca com
ABERTO, PARCIAL, BLOQUEADO ou EM ANDAMENTO (o texto anterior do status segue depois dele); a linha concluida
sai para `docs/backlog/concluidos.md`. Os paragrafos acima ficam como registro.

### Fila aberta (ordem: prazo, depois impacto)

| ID | Prazo | Item | Tipo | Status | Evidencia/onde |
|---|---|---|---|---|---|
| P28 | curto | Busca pela CLI: o processo encerra antes de montar o indice FTS5, entao a CLI usa sempre o LIKE (resultado correto, mais lento) | produto | ABERTO: nota so corrige o texto: "so cai no LIKE quando o indice falta ou esta velho"; a CLI ainda nao monta o indice | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P28 |
| P32 | curto | `ssa_qml_help_about_tests` levou 50 s de 60 s com a CPU saturada | teste | PARCIAL. ABERTO. Nota 2026-12-15: PARCIAL: falta a causa da lentidao no Windows; o limite de 60 s saiu, cada teste lento tem uma base por sistema multiplicada pela velocidade medida, `help_about` 530 s no Windows (`CMakeLists.txt:797-806`, `SSA_SLOW_TEST_BASE_SECONDS`) | suite 2026-11-02 |
| P50 | curto | Etiqueta de pessoa nas analises pelo login SOM do Relatorio de Membros de Setores (igualdade exata do nome; sem login = sem etiqueta), substituindo as iniciais de `personInitialsTag`; so nas analises | produto | BLOQUEADO. ABERTO (decisao) | dono escolhe: tabela no Git ou CSV na pasta de dados; 615/738 solicitantes batem letra por letra |
| P57 | curto | Macro: contagem visivel de STE/SES sem semana executada (a execucao agora e so `semana_executada`) | produto | BLOQUEADO. ABERTO (decisao de tela) | fatia 5 `daead4e` |
| P58 | medio | R1: copia parcial do banco aos 3 min, aos 6 min e a cada 10 min durante importacao longa, sem perder filtros; remover as provisorias | produto | ABERTO (sem spec) | `docs/plans/2026-11-05-import-correction-plan.md` |
| P59 | medio | R2: desempenho da importacao (Release: 26 min para 2.076 planilhas, pico 3,5 GB; o dono quer a velocidade antiga). Depois dos defeitos graves | produto | PARCIAL: parte 1 feita em bc71d7f; "parte 2 (pico transitorio de +1,7 GB ...) ... esta ADIADA por ordem do dono" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P59 |
| P61 | curto | `.sh` do hook block-heredoc (WSL/zsh) nao escrito; o `y` real nao testado. Orca ja removido de `~/.gemini/config/hooks.json` e ... | infra | PARCIAL: Orca removido; seguem ".sh do hook block-heredoc (WSL/zsh) nao escrito; o y real nao testado" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P61 |
| P62 | curto | Decisoes do dono: D6 contagem x rotulo, D1 eventos, D2 derivadas, D3 aviso H6, D4 prazo em ingles, D7, H13; checagem de integridade nome x metadado | produto | BLOQUEADO. ABERTO (dono) | `docs/plans/2026-11-06-slice4-patch.md`, control list |
| P51 | curto | Analise customizada: opcoes "incluir series zeradas" e "etiqueta de nome nas zeradas" (ja existe "Ocultar categorias sem ocorrencias") | produto | ABERTO (confirmar spec) | `AnalyticsCustomAnalysis.qml` |
| P52 | curto | Regressoes de analises do handoff de 03/11: janela externa do grafico (nunca existiu no C++; dono indicar onde era), graficos sem rotulo e "exportar ... | produto | PARCIAL: 0a, 0b, 0c corrigidos; "Restam: 0d (janela externa), item 1 ..., item 2 ..., 0e"; status "entrada do dono" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P52 |
| P53 | medio | Calendario SOM 2026/2027 (feriados, meio dia, dia ponte) como fonte de dias uteis (contrato C-07) | produto | ABERTO | `Calendario SOM.mhtml` e `Calendario SOM2027.mhtml` em Downloads |
| P49 | curto | App fica com PID ativo depois de fechar a janela (relato do dono 2026-11-03). Nao reproduzido: exe dev e pacote portatil com copia do banco real, ... | produto | PARCIAL: causa raiz corrigida em b82904f; "SUSPEITA DE REGRESSAO 2026-11-17 ... nao provado" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P49 |
| P48 | curto | Colunas de arvore de derivadas: hoje so `qtd_derivadas` (filhas diretas); `ssa_derivada_summary` ja tem component_size/descendants_count; relacionadas (relation_type 2: Complementa a, Consequencia a...) a confirmar se entram no summary | produto | ABERTO (so leitura feita) | pergunta do dono 2026-11-03 |
| P44 | curto | Testes QML ~3x mais lentos no Windows em 2026-11-02/03 com a maquina ociosa, tambem no HEAD sem P34 (A/B por stash): help_about 77 s (limite 60), ... | teste | PARCIAL: falta a causa da lentidao no Windows; os limites de 60 s e 30 s sairam | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P44 |
| P36 | medio | ~14 handlers da fronteira Qt repetem catch(std::exception)/catch(...) quase iguais; unir em um catch(...) com `logAsyncOperationError` | infra | ABERTO | ex-`[QT-BOUNDARY-CATCH-DEDUP]`; b27e355 |
| P37 | medio | Janela de importacao: validar arrastar/fechar pela barra nativa, troca real de monitor e build macOS/Linux/arm64 | externo | ABERTO | ex-`[QT-BOUNDARY-NATIVE-QA]`; `docs/development/qt-resilience-progress-report.md` |
| P30 | medio | Validar nos hosts nativos os pacotes Debian e macOS com FTS5 (`--check-fts5`) | externo | ABERTO | scripts `package-debian.sh` e `package-macos.sh` ja exigem |
| P9 | medio | Desempenho do rescan de 437 planilhas (~3 min); medir antes de otimizar | produto | ABERTO | runs de paridade 2026-11-02: 2m52s a 3m03s |
| P29 | medio | Tamanho do indice de busca (~127 MB para 46 mil SSAs): avaliar menos colunas ou `detail` menor sem perder resultado | infra | ABERTO | medicao 2026-11-02 |
| P18 | medio | Indicadores e banco em WAL confirmam em arquivos separados; interrupcao pode deixar o analytics uma importacao atras | infra | ABERTO | `SqliteActivityAnalyticsProjection.h:29` |
| P20 | medio | Desempate de linhas equivalentes e escolha de `valores_originais`: C++ escolhe por campo, Python pela linha inteira (nao aparece nos dados reais) | produto | ABERTO | `SsaImportGroup.cpp:46`, `:52`, `:68` |
| P22 | medio | Windows CI: teste QML diferente encerra sem saida de vez em quando (diagnostico existe, causa nao). Ocorrencia 2026-12-07 (run 47927159954, ... | teste | ABERTO: teste QML do Windows CI encerra sem saida: "diagnostico existe, causa nao" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P22 |
| P33 | medio | Atualizacao SAM com 8 nucleos ocupados artificialmente: o filho leva >10 s so para iniciar (producao usa 180 s) | teste | ABERTO | notas P2 abaixo |
| P19 | medio | Aviso de SSA reaberta emitido antes de um rollback continua no log; definir e testar o comportamento | teste | ABERTO | `SqliteSsaImportWriter.cpp:946`, `:1025` |
| P23 | medio | Prova em share real Windows/UNC/SMB (importacao, consolidacao, grafo) | externo | ABERTO | teste opt-in `SpreadsheetImportWorkflowPortTests.cpp` (UNC) |
| P26 | medio | Evidencia atual de pipeline GitLab executado e aceito (historico de quota) | externo | ABERTO | secao "Gate completo depois da prova real" |
| P11 | longo | Pacote Arch de volta ao release (RELEASE-ARCH). DONO 2026-11-09: sera feito no Mac do dono | infra | BLOQUEADO. ABERTO | secao "Build e desempenho v0.9.16" |
| P12 | longo | Teste automatico de paridade Python x C++ no CI (dump_db2 dos dois apps) | teste | ABERTO | harness local `run_s3.sh` / `round.sh` |
| P13 | longo | L6 (LIMIT/OFFSET tipados), L7 (`SELECT *` nos detalhes), UX-TABLE (linhas grossas) | produto | PARCIAL: nota "FECHADO sem mudanca" so trata L7 (SELECT *); L6 (LIMIT/OFFSET tipados) e UX-TABLE sem registro; "sem commit ainda" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P13 |
| P24 | longo | Relatorio SAM "SSAs Legadas" continua ignorado; decidir se importa | decisao | BLOQUEADO. ABERTO | teste "ignored legacy SAM report" |
| P27 | longo | Tipografia e controles em DPI real Windows/Linux, HiDPI e fontes grandes | externo | ABERTO | prova offscreen nao substitui monitor real |
| P25 | longo | Profiling valido do prefetch com carga SQLite real | teste | ABERTO | secao "Riscos estruturais" |
| P21 | longo | Remover o controle antigo de categoria/savepoint do writer sem mudar contagens | infra | ABERTO | `SqliteSsaImportWriter.cpp:938`, `:989`, `:1219` |
| P39 | longo | Teste deterministico de erro do indice FTS depois do stop, se surgir um ponto de sincronizacao no worker | teste | ABERTO | ex-`[QT-INDEX-LATE-ERROR-TEST]` |
| P70 | medio | R6 e R17: (R6) planilha nao reconhecida com mais de 1 linha preenchida rejeita o arquivo inteiro; (R17) o fallback de data compara `data_cadastro` do ... | import | ABERTO: ABERTO (media; decisao do dono sobre paridade); "Paridade com o Python NAO relida" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P70 |
| P71 | medio | R11, R15, R16, Q7, Q9: igualdade Unicode difere entre `SqliteConnection` e `TextFilterSqlCompiler` (R11 e caso de borda: o contrato ... | infra | PARCIAL: R15 FEITO, Q7 refutado; abertos R16, ".search.db e .import.db seguem abertos", R11 e Q9 sem fechamento | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P71 |
| P72 | medio | Derivadas e SQLite: D2 (checagem por contagem de arestas, relatorio com 0 arestas ativas quando nada mudou), D3 (prioridade por par e nao por campo), ... | infra | PARCIAL: F3 FECHADO 2026-11-29; D2, D3, F4 (medir) e F5-F8 sem registro de fechamento | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P72 |
| P73 | curto | GUI, reverificado em 2026-11-07: (a) Copiar/Exportar do relatorio de importacao ficam desabilitados ate o fim porque `fullOutput.push` nao notifica o ... | produto | PARCIAL: (a)-(h) feitos ou fechados; (i) Qt.callLater por linha de log sem deduplicar sem registro (segue em WorkflowProgressDialog.qml:224) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P73 |
| P74 | curto | Defeitos novos achados na reverificacao: `SearchTabsViewModel::close(index)` sempre volta para a aba 0, mesmo fechando uma aba que nao e a ativa; o ... | produto | PARCIAL: 3 FEITOS; "ABERTOS o destrutor que espera tabs_.clear() ... e um aboutToQuit por consulta" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P74 |
| P75 | curto | A macro de executadas aceita semana futura: o SQL limita a `semana_executada` ao mes inteiro (ex. 202644..202649), sem teto na semana atual; SSA ... | produto | PARCIAL: Falta decidir: a faixa digitada no painel e o Ano ainda aceitam semana futura | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P75 |
| P77 | curto | Contratos desatualizados em relacao as fatias 4-5 e ao CHANGELOG de 29/10: `docs/contracts/ssa-import.md:100` ainda diz que registro terminal nunca e ... | docs | PARCIAL: contratos atualizados 2026-11-07; seguem plano 06/08 "precisa ser marcado SUPERSEDED", ROUND_STATUS.md:5 e revisao de junho em docs/ | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P77 |
| P78 | longo | Plano `docs/plans/2026-08-06-sam-ssa-analytics-alignment.md`: gates abertos D-02 (calendario de horas uteis, ver P53), D-05, D-06, D-07, D-08 ... | produto | BLOQUEADO: ABERTO (dono): gates D-02, D-05 a D-13, D-15, D-16; R01-R12 e S7-S13 nao implementados | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P78 |
| P79 | curto | Pedidos do dono para o proximo branch (lista de controle, secao D; 2026-11-10: mais 11 pedidos na secao D2, itens 10-20, entre eles diagrama de ... | produto | PARCIAL: seguem abertos so os itens 2 (ate 3 SSAs lado a lado), 3 (painel de status), 13 (SSAs em multijanelas) e 16 (fonte por conjunto) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P79 |
| P80 | curto | Infra e sincronizacao: (a) `gh` com token invalido, PR #10 nao lido (`gh auth refresh -h github.com`, dono); (b) neste clone `origin` busca no GitLab ... | infra | PARCIAL: (a) e (b) FEITOS; "(c) NAO FEITO" (cache do vcpkg com caminho fixo) e (d) CI vermelho de servicos | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P80 |
| P81 | curto | Testes que a revisao pediu e nao existem: `BrowseQueryState`, `BrowseRequestCoordinator` (sem teste algum), tooltips (um caso so, ... | teste | PARCIAL: nota FEITO cobre so BrowseQueryState e BrowseRequestCoordinator; tooltips (um caso so) e lacunas de cobertura sem registro | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P81 |
| P83 | curto | Script `install-new-database.ps1` (instalar o banco novo) tem furos: (1) aponta para `novo-banco-2026-11-06` (2.076 planilhas, sem o arquivo de 12-06 ... | infra | PARCIAL: FEITO 2026-11-09 (itens 1-4; item 5 Python segue nao testado) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P83 |
| P84 | curto | R2 e sobre TEMPO ("o dono quer a velocidade antiga", P59), e as duas rodadas feitas mexeram em MEMORIA. Nao existe perfil de CPU por fase (leitura ... | produto | ABERTO: PRIMEIRO EXPERIMENTO que nunca foi feito; nenhum candidato de custo medido | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P84 |
| P87 | medio | Custos pequenos do rescan, lidos em `rescanInternal` e `stageInputFiles`: o rescan COMPLETO copia o banco inteiro (250 MB mais o sidecar) para a ... | produto | ABERTO: ABERTO (so medir): "nada medido isoladamente" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P87 |
| P89 | curto | Achados de ANALISES do contrato `sam-ssa-analytics.md` §10.3 (09/08) que seguem abertos no codigo atual, verificados em 2026-11-07: (a) HIGH ... | produto | PARCIAL: (a) FEITO no lote D; "(b) vai no lote F"; (c)-(g) sem registro | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P89 |
| P82 | curto | Decisoes do dono herdadas da lista de controle, B: F2 (fallback de `qtd_derivadas` 61-66 ms por consulta: estimar, tabela temporaria ou aceitar); ... | decisao | PARCIAL: politica de log decidida 2026-11-09; F2 e C-06 seguem "ABERTO (dono)"; job Arch no P11 | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P82 |
| P90 | curto | Doc defasada de remotes: `docs/handoff/historico/round-status-ate-2026-12-14.md:2236-2253 (was ROUND_STATUS.md:2267-2284)` (tabela "Remotes e publicacao" e "Todo fetch ou pull vem de origin") diz origin = GitLab, ... | doc | ABERTO: doc defasada de remotes em docs/handoff/historico/round-status-ate-2026-12-14.md:2236-2253 (was ROUND_STATUS.md:2267-2284) e nas notas v0.9.2 a v0.9.12 | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P90 |
| P92 | curto | Notas de versao ausentes em `docs/`: nao ha `release-notes-v0.9.13`, `v0.9.14` nem `v0.9.16` a `v0.9.20`, embora `docs/handoff/historico/round-status-ate-2026-12-14.md:412-438 (was ROUND_STATUS.md:443-469),683-705,160-176` cite as tags v0.9.13, v0.9.14 e o release v0.9.20 (existencia das tags NAO conferida com `git tag`). Decidir se escreve ou se o `CHANGELOG.md` basta | doc | BLOQUEADO. ABERTO (dono) | `ls docs/release-notes-*` |
| P94 | curto | `docs/local/architecture/codebase-deep-dive.md` (fora do Git) descreve HEAD `bcd8903` de 03/11: contagens (`SpreadsheetImportWorkflowPort.cpp` 2.387 ... | doc | ABERTO: so conferencias; seguem secao 9 com schema 13 (codigo 14) e 302 de 931 referencias arquivo:linha que nao batem | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P94 |
| P96 | curto | Erros na entrada do banco e no import (avaliacao por leitura do codigo, 2026-11-07). (1) FEITO no working tree: Configurar dados com XLSX falhava com ... | produto | PARCIAL: (1)-(6) feitos e teste do IOERR FEITO; "(b) guarda do journal_mode NAO FEITO: ... testar exige mudar producao" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P96 |
| P126 | medio | Aba/janela do SAM dentro do app (dono 2026-11-25: navegar entre o app e o Edge e ruim). Nota de desenho ... | produto | PARCIAL: resto movido ao P132, mas "o SAM real com VPN segue no teste do dono" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P126 |
| P134 | curto | Release "fast track" (dono 2026-11-30: "um dia inteiro", "porque essa novela sempre de dupla compilacao"): o `release.yml` recompila Windows, Debian ... | build | PARCIAL: teste de ponta a ponta do run manual no proximo release, 0.9.106 sem registro de que foi feito | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P134 |
| P140 | medio | Pendencias da auditoria externa 2026-12-01 depois dos lotes A-F (tudo em 4e51f23): (a) faxina dos relatorios parte 2: mover "Gerar grafico" para o ... | produto | PARCIAL: (b) feito, (d) medido; abertos (a), (e), (f), (g), (h) e de (c) "Erro de certificado e senha de proxy seguem abertos" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P140 |
| P142 | curto | Rodada de baratos 2026-12-01 21h (dono: "selecione problemas baratos, converse com agy e codex"; codex sem cota, agy respondeu em ... | produto | PARCIAL: ABERTO: ssa_qml_advanced_popup_tests e ssa_qml_activity_analytics_tests falharam 1 vez; E3e; P89b; MenuBarItem pede perfil nativo | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P142 |
| P143 | alto | Auditoria externa da noite de 2026-12-01 (colada pelo dono; HEAD 641caca), bloco 1. FEITO (2026-12-01 noite, `93ed3ca..c2d14eb`): C1 portatil ... | produto | PARCIAL: NAO FEITO (restante real): A1 decisao de layout ...; A3 macOS; falha intermitente isExposed (N8); texto 3x do release 0.9.106 | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P143 |
| P144 | curto | FEITO 2026-12-02 [P144]: (a) `CMakeLists.txt` (backup `.clawness/backups/raiz-cmakelists/CMakeLists.txt.2026-12-02T17-15-00-0300.bkp`): ... | perf/teste | PARCIAL: (a) e (b) feitos; "seguem sem guarda SavedFilterControls.qml:155, :267 e :280" e outros Repeater (parte foi tratada no P145) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P144 |
| P145 | curto | Lote corretivo da 0.9.107 (pedido do dono 2026-12-02 noite: estabilizacao e erros crassos, fechar a classe da tela refeita escondida que gerou o ... | estabilizacao/GUI | PARCIAL: (1), (3)-(6), (8), (9) feitos; seguem (2) opcoes que "o dono decide quais entram" e (7) achados das revisoes | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P145 |
| P146 | medio | Revisao do PR 13 (2026-12-03, 75 comentarios de revisores automaticos; cada um conferido no arquivo:linha). Validos que ficaram FORA do lote de ... | produto | PARCIAL: (a), (b), (d), (i), (n) FEITOS; abertos (c), (e)-(h), (j)-(m), (o)-(q) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P146 |
| P148 | curto | Onda de interface de 2026-12-03, segunda leva (Preferencias em abas, meu padrao, divisao Hoje/A/B, indicadores, filtros por coluna, relatorios ... | presentation/infra | PARCIAL: (o8), (o9) FEITOS, "(i) JA ESTAVA FEITO"; "os outros itens seguem como estao" (a)-(u) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P148 |
| P147 | curto | Onda de interface de 2026-12-03 (branch `interface-relatorios`, itens A01-A35 do dono), o que ficou de fora ou a conferir: (a) ... | presentation | PARCIAL: (a), (d), (e) feitos; (b) "conferir no proximo pacote macOS" e (c) CI principal sem WebEngine nao cobre tst_SamBar | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P147 |
| P149 | medio | Atualizacao automatica e por partes (dono 2026-12-04, ao pe da letra: "vamos ter que fazer isso nao tem jeito, usuarios nao baixam atualizacao e ... | infra/pacote | BLOQUEADO: ABERTO (decidido fazer; falta a politica); RELEASE FUTURO (dono 2026-12-04 22h) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P149 |
| P150 | curto | Pos-PR 15 (dono 2026-12-04 22h: "incluir pos pr"; inventario so leitura de A01-A35, B01-B08 e dos 25 pontos, ... | presentation/infra | PARCIAL: (b), (n) FEITOS, (e), (f) explicados; "os outros itens abertos seguem como estao": (a) escolha do dono, (c) travado, (g)-(m), (o) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P150 |
| P151 | longo | Varredura das listas antigas contra este backlog (2026-12-04 22h45, Fable so leitura; dono: "mais alguma pendencia sem ser registrada?"; relatorio ... | varios | PARCIAL: lote 14, 10, 6, 25 FEITO; "(23) PARCIAL"; "(32) segue"; abertos 2, 4, 19, 20, 22, 26, 30, 31, 33, 37, 42, 43 e itens do dono | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P151 |
| P153 | medio | Navegador do SAM: tema escuro e acesso. Pedido do dono 2026-12-06 23h50: "verificou a questao do navegador ter tema claro e escuro e formas de paper ... | GUI/SAM | PARCIAL: FEITO 2026-12-07 (falta o dono ver o SAM real escuro) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P153 |
| P154 | medio | ATUALIZACAO 2026-12-08 (dono: "reverter" texto nativo + Lote 1 + Lote 2): texto nativo exclusivo do Windows revertido em `app/desktop/main.cpp` ... | GUI/preferencias/analises | PARCIAL: (c) e (e) FEITOS; "seguem com o dono (a), (b), (d) e o estudo de largura das paginas" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P154 |
| P156 | medio | Lote 3 (questionario do dono 2026-12-08, 26 itens; revisao R1-R4 de 2026-12-09 em `.clawness/work/review_2026-12-08/rev_R*_2026-12-09.md`), o que nao ... | codigo (presentation/QML/testes) | PARCIAL: (1), (2), (3) FEITOS; seguem (4) nomes de slot ("so com o dono") e (5) aba Analises e varredura do item 19 | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P156 |
| P157 | curto | Ordens do dono 2026-12-09 tarde (14h-15h), em fila; cada uma com a frase do dono no handoff `.clawness/handoff.md` (secao 14:58). (1) Analise ... | produto | PARCIAL: (12) FEITO na nota 2026-12-15; restam "(2), (3), (6), (7), (8), (9)", (13) e (14) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P157 |
| P158 | curto | Decisoes do dono que as revisoes graficas de 2026-12-09 22h-23h deixaram (agy.md, omp.md e relatorio do Fable rodada 3, em ... | GUI/preferencias | PARCIAL: FALTA so k (escrever os textos das 22 dicas e mostrar ao dono antes de aplicar) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P158 |
| P160 | curto | SAM: "ocultar e ocultar e nao fechar. hoje apesar de manter a estrutura se perde as janelas abertas que disparam atualizacoes" e modos de espaco ... | qml | BLOQUEADO: ABERTO (questionario pronto 12h24, aguarda o dono) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P160 |
| P162 | curto | Escolhas do Claude e ordens marcadas como abertas nas regras de tela, sem linha no backlog ate 2026-12-13 (auditoria de docs 2026-12-11, ... | GUI/regras de tela | BLOQUEADO: ABERTO (dono): regras 60, 72, 83 e F2-Q1 a F2-Q4 esperam o dono | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P162 |
| P136 | medio | Abas do SAM no macOS: o Qt WebEngine 6.12.1 existe para mac (extensao `mac_x64/extensions/qtwebengine/6121`), mas o CMake so liga as abas em ... | build | PARCIAL: seguem o macOS x86_64, que so roda no release, e abrir uma aba do SAM no .app, nunca testado | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P136 |
| P133 | medio | Versao 0.9.105 (dono 2026-11-30: "release da vergonha x.x.1"), depois da 0.9.104 publicada. (1) Auditoria do agy da PR #12 conferida no codigo de ... | produto | PARCIAL: v0.9.105 publicada; "DECIDIR (dono): 2B ..., 3A ..., 11a ..., 14 ..., 18 ..." sem registro de decisao nesta linha | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P133 |
| P132 | medio | Achados da revisao Gemini do P126 (2026-11-30) NAO corrigidos ainda: (a) duas regras de numero de SSA no dominio (`isValidSsaNumber` todos digitos x ... | arquitetura | PARCIAL: (a),(c),(d),(f),(g),(h),(k)-(o) fechados, (b) decidido; abertos (e) e o resto de (i)/(j): certificado, profile === null | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P132 |
| P130 | medio | Auditoria de camadas do programa todo (2026-11-29, agy + subagente Opus, so leitura; relatorio do agy em ... | arquitetura | PARCIAL: itens 2, 3, 4 e 6 FEITOS; "1 e 5 adiados pelo dono" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P130 |
| P131 | medio | Automatizar a geracao de todos os reports do SAM (dono 2026-11-29: "depois vamos automatizar gerar todos os reports, voce que vai fazer"). Fonte: a lista `sam_saved_files.jsonl` (hora, tipo, endereco do SAM, arquivo) que as abas do SAM gravam a cada download, anexo ou PDF. Comecar quando a lista tiver uso real | produto | BLOQUEADO. ABERTO | dono |
| P125 | medio | Auditoria 2026-11-25: as planilhas de derivadas ("SSAs Derivadas e Relacionadas", 265 arquivos) tem coluna Situacao que nao vira observacao; em 2 medidas, 2 de 178 e 1 de 165 traziam situacao nova. Muda importacao (paridade Python) | produto | ABERTO | `.clawness/work/transicoes-audit-codigo-2026-11-25.md` |
| P124 | medio | Auditoria 2026-11-25: as 2 exportacoes em ingles de 2026-07-28 de Parcial e Desvio nao viraram `ssa_event_records` (27.458 e 4.418 valores so em ... | produto | ABERTO: exportacoes em ingles de Parcial e Desvio nao viraram ssa_event_records | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P124 |
| P119 | medio | P1 segunda etapa (levantamentos D2/D4 de 2026-11-24, `.clawness/work/p1-d2-desde-familias.md` e `p1-d4-primeira-faixa.md`, fora do Git): filtrar a ... | produto | PARCIAL: esperas FEITAS; "Seguem abertos: filtro por familia, APG pelo Tempo Total, primeira faixa pela regra C" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P119 |
| P118 | medio | Divergencias C++ x Python achadas pela sessao Python (2026-11-24), decisao do dono: (a) `qtd_derivadas` conta filhos diretos no C++ ... | produto | BLOQUEADO: ABERTO (decisao): divergencias C++ x Python (a)-(d), "decisao do dono" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P118 |
| P115 | medio | Atualizacao automatica do programa a partir das releases do GitHub e do GitLab (pedido do dono 2026-11-24): ver se ha versao nova, baixar o pacote do proprio host, conferir `SHA256SUMS`, trocar com volta ao anterior se falhar | produto | ABERTO | pedido do dono 2026-11-24; o GitLab esta sem acesso nesta rede (ver P5 do handoff) |
| P114 | curto | Escaneamento profundo 2026-11-10 (opcao B: Codex read-only + revisor Claude independente; fora do P103: `src/query`, `src/presentation`, ... | produto | PARCIAL: (a)-(d), (g) e scripts corrigidos; "ABERTOS (baixo/medio, nao corrigidos)", PLAUSIVEIS a medir, modo root do package-arch.sh no P11 | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P114 |
| P113 | curto | Contraste AA em tela: smoke offscreen (39 paletas) de AppComboBox, ThemeDialog, AboutDialog, SsaTable e analytics; conferir os consumidores novos de `readableText` (DetailsRelationNavigator, SavedFilterControls, SummaryTag, AnalyticsCustomAnalysis); o teste semantico ja cobre os bindings (`AdvancedPopupQmlTest.cpp:848`) | teste | ABERTO (baixo) | P110 item 4, 2026-11-09 |
| P112 | longo | SAM: paginacao acima de 200 SSAs por setor (hoje recusa setor com 200 ou mais, `ScrapReportSamRefreshPort.cpp:281`) e single-flight entre processos (hoje por instancia) | externo | BLOQUEADO (contrato de paginacao do scrap_report) | P110 item 3, 2026-11-09 |
| P111 | medio | D1 (eventos repetidos), estudo futuro: o banco grava cada evento de novo a cada planilha (2026-11-09: desvios 58.340 linhas para 16.833 eventos, ... | import | BLOQUEADO: ABERTO (futuro; branch exige autorizacao) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P111 |
| P105 | curto | `resetDatabase` esvazia `ssa_table` mas mantem as tabelas de derivadas; a heuristica de contagem do sync segue o Python. DECISAO DO DONO 2026-11-09: ... | infra | PARCIAL: recado ao Python pendente: o dono abre a sessao la; "heuristica do sync segue ABERTA com a paridade" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P105 |
| P103 | medio | Valores de origem por versao de linha (ideia do dono 2026-11-09, depois da confiabilidade): impressao digital (hash) da linha inteira de cada SSA em ... | produto | PARCIAL: o passo 1 esta feito e publicado na 0.9.104; "os passos seguintes seguem abertos" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P103 |
| P100 | medio | Memoria do import de 250 mil linhas (`ssa_import_rss_250k`, `tools/ssa_import_memory_probe.cpp`) passou do limite e o `ci` do GitHub falha em Linux e ... | perf | PARCIAL: limite subido a 2 GiB (provisorio, ordem do dono); "Estudar: em que commit ... a memoria subiu" segue aberto | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P100 |
| P98 | curto | Fragilidade da suite sob CPU saturada (medida 2026-11-08 com 8 nucleos a 100%, 4 rodadas de 965 testes; sem carga 6 de 6 rodadas passaram 965/965): ... | teste | PARCIAL: timeouts subidos; "a falha unica fica SEM EXPLICACAO"; frozen_search perto do limite de 180 s (nota 2026-12-13) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P98 |
| P163 | medio | Revisao de regras, modulos e estrutura de 2026-12-13 (pi/Opus partes 1-4, omp 9 partes, Codex 481/481 arquivos, OpenCode; cada achado conferido no ... | codigo/regras | PARCIAL: (4), (5) FEITOS; (1) 18 de 26 (D3, D8, D19, D22-D24 esperam o dono); (2) so em parte; (3) e (6) abertos | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P163 |
| P165 | curto | Lista "verificar" da PR #18 (ordem do dono 2026-12-13 22h50: comentario da PR vai para a lista de verificar). Check "DeepSource: C & C++" vermelho no ... | CI/analise | BLOQUEADO: achados NAO lidos. Espera o dono abrir o painel e mandar a lista | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P165 |
| P166 | curto | Varredura do codigo por ferramenta, nao so por leitura (dono 2026-12-14 08h58: "ja pedi varias varias vezes para verificar isso": codigo duplicado, ... | codigo/processo | PARCIAL: (a)-(c) FEITOS; "(d) as 48 copias: PRIMEIRA tarefa do v0.9.113-dev"; help_about lento e 17 copias em scripts ficam "para o 113". Nota 2026-12-15 22h50: plano da (d) pronto, revisado por 5 agentes externos e 1 subagente: 33 copias reais e 15 que ficam, ordem e testes em `docs/plans/2026-12-15-p166d-copias.md`. Nota 2026-12-16: dono "ok 1-4, de acordo": as copias 25 e 35-36 ficam como estao (recomendacao do Claude). Nota 10h55, dono: "no proximo release vamos fazer muito mais isso" (limpeza de codigo: copias removidas e textos fixos virando constantes), com os passos de risco medio do P175 | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P166 |
| P167 | curto | Mecanismos que parecem ligados mas nao fazem nada (dono 2026-12-14 13h50: "encontrar mais"; 13h52: "isso e otimo sempre executar sempre"), cada um ... | testes/CI/processo | PARCIAL: (1), (5) feitos, (3) decidido; "seguem (2), (4) no CI ... e (6)"; clang-format/clang-tidy/gitleaks so no job macos. Nota 2026-12-15 19h40: (4) em parte FEITO, job `lint` do `ci.yml` (clang-format 22.1.3 e shellcheck em todos os arquivos; achados antigos corrigidos: `tools/ssa_import_memory_probe.cpp` formatado, SC2337 em `scripts/lib/package_common.sh`). jscpd fica so no hook: contra o master ele acusa 6 clones antigos que mudaram de tamanho (P166). cppcheck, qmllint e qmlformat precisam do build: seguem no hook. Nota 22h50: (2) FEITO, `scripts/lazy_scripts/test-windows.ps1` aponta as 2 variaveis para copias em `<build>\real_data` (os 2 testes passaram aqui; no CI se pulam com aviso). Achado: 30 arquivos do clone Windows estavam em CRLF apesar do `.gitattributes` `eol=lf` (checkout antigo) e o clang-format local discordava do CI; convertidos para LF, iguais ao indice. Nota 2026-12-16 06h30: os 2 testes de dados reais tambem se pulavam nos testes do pacote (`scripts/package-windows.ps1`, lista "did not run" do pacote de `2894a5cb`); a copia passou para `scripts/lib/real_data_tests.ps1` (`Set-RealDataTestCopies`), usada pelo runner e pelo pacote | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P167 |
| P175 | curto | DeepSource C++ na PR #19 ("38 resolvidas, 63 introduzidas", dono 2026-12-15: "isso e muito serio"; 27 dos 31 arquivos citados nao mudaram na PR). ... | qualidade | PARCIAL: relatorio ao dono pendente; ramos de complexidade esperam aprovacao. Nota 2026-12-16: dono "ok 1-4, de acordo, mas os worktrees tem que ficar sob controle": ramos aprovados, no clone principal e sem worktree; plano de 5 revisores em `docs/plans/2026-12-16-complexidade-import.md`; a struct de estado da rodada do `importDiscoveredFiles` vai ao dono antes. Nota 08h45: ramo `v0.9.112-dev-rescan-internal` feito e publicado (2 testes novos, 4 extracoes; `rescanInternal` 257 -> 169 linhas, cognitiva 67 -> 44); merge so com ordem do dono. Nota 10h50: PRs #20 e #21 mescladas no `v0.9.112-dev` (`510e4256`, suite 599/599), ramos apagados; `importDiscoveredFiles` 823 -> 729 linhas, cognitiva 225 -> 200 com os passos de baixo risco; os de risco medio (status de mapeamento, derivadas) ficam para a proxima versao (dono). Achado para decidir: depois de um rescan uma planilha sem linhas fica "consolidada" e "sem sobrevivente"; depois de uma importacao, so "sem sobrevivente" (teste novo fixa as duas formas) | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P175 |
| P176 | curto | Nome de usuario do Windows do dono em ~76 linhas adicionadas por 24 commits antigos publicados no GitHub (71 linhas, 21 commits no GitLab), docs de ... | git | PARCIAL: reescrita FEITA; "Clones do WSL e do Mac precisam de fetch e realinhamento" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P176 |
| P177 | curto | Achados nas fotos das telas de menu (slot `menu_windows_tabs_and_menus_open_and_are_saved`, `e9720b23`; fotos em ... | tela | PARCIAL: (1) e (2) FEITOS, (6) vistas; "(3), (4), (5) e (7) seguem abertos" | texto inteiro: `docs/backlog/historico/linhas-completas-2026-12-15.md`, secao P177 |
| P179 | curto | Pedidos do dono 2026-12-16 11h, para a proxima conversa: (1) PR #19: aplicar o que for de fato correto das revisoes automaticas; portatil de teste para o dono testar no almoco, depois das 11h30 (pacote do `e1d0871f` iniciado 11h05); (2) Preferencias > Detalhes: a caixa "Campos" com a mesma largura da caixa Sim/Nao de cima; "Largura dos detalhes", "Largura detalhes" e "Proporcao detalhes" com a mesma largura padrao; nas outras abas (SAM, Analises etc.) poucos tamanhos de caixa padronizados (2 a 4), nunca aleatorios; (3) DUVIDA, nao mudar: "Fixa em px" e "Proporcao da janela" dao o mesmo resultado? (o dono acha que a causa e o minimo/maximo conforme a janela e que talvez seja so UI; resposta do Claude em 2026-12-16: mesmos limites, 320 px a min(1200 px, metade da janela), `src/presentation/UiDetailsPanelGeometry.h`; iguais so quando a porcentagem da janela da a largura fixa ou quando os dois batem no teto); (4) P177 (3) maiusculas dos menus ("Ocultar Detalhes das SSAs" x "Ocultar Filtros"), rapido; (5) P177 (4) so explicar: "Compactar DB" no menu Manutencao (`app/desktop/qml/Main.qml:526`) x "banco" no resto da tela; (6) P177 (5) coluna "Serie" (texto) alinhada a esquerda na tabela de valores zerados, de acordo; (7) Preferencias > Tabela e Detalhes (campos padrao e compactos): primeira coluna = nome exibido na tela, coluna do meio = nome longo; sem o nome da coluna do banco ("porque cargas d agua o usuario precisa saber o nome da coluna no db"); (8) botao SVG discreto a direita do "exibir grafo" (junto das setas e do botao para cima/baixo) para alternar detalhes compacto/normal, com dica no mouse over | tela/processo | ABERTO | dono 2026-12-16 11h; telas: regra 93 do `docs/development/ui-rules-checklist.md` (agy edita, Claude confere) e questionario visual quando houver escolha |
