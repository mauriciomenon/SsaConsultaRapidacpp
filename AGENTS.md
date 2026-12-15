# SSA Consulta Rapida Cpp - Agent Rules

Aplicar sempre. Comunicacao em PT-BR ASCII. Codigo/comentarios em Ingles ASCII.
Sem acentos/cedilha/emojis/emdash em codigo, chat e mensagens tecnicas.

## Estado operacional e remotes

- Ler `ROUND_STATUS.md` antes de interpretar sincronizacao, CI ou falha de push.
- `origin` busca no GitHub `mauriciomenon/SsaConsultaRapidacpp` e publica no
  GitHub e no GitLab por duas `pushurl`; `gitlab` busca no GitLab.
- `schottge` (GitHub `schottge-menon`, conta suspensa) continua configurado,
  mas a `pushurl` dele no `origin` fica comentada em `.git/config`: nao
  reativar sem pedido explicito. Uma URL suspensa ativa interrompe o push antes
  do GitLab.
- Bitbucket esta fora do fluxo atual (`master` parado em `5b4ce2b`).
- O branch principal e `master`.
- `git pull` sem parametros usa GitHub; `git push` sem parametros publica o
  branch no GitHub e no GitLab.
- Quando uma comparacao especifica for necessaria, usar o remote do provedor:
  `origin/<branch>` (GitHub) ou `gitlab/<branch>`.
- Um pedido de `commit` inclui `git push` e verificacao dos dois provedores
  (`git ls-remote origin` e `git ls-remote gitlab`).
- Correcao 2026-11-09 (P109): os remotes ficam no `.git/config` de cada clone e
  variam; conferir com `git remote -v` antes de comparar ou verificar push. No clone
  Windows (`$env:USERPROFILE\gitlab\ssa_consulta_rapida_cpp`, conferido nesta data):
  `origin` busca no GitLab e publica no GitLab e no GitHub (duas `pushurl`);
  `github` busca e publica no GitHub; nao existe remote `gitlab`. Ali, comparar com
  `github/<branch>` (GitHub) e `origin/<branch>` (GitLab) e verificar o push com
  `git ls-remote origin` e `git ls-remote github`.
- Nota 2026-12-13 (auditoria de docs de 2026-12-11): os bullets acima que dizem `origin` = GitHub,
  remote `gitlab` e `git pull` pelo GitHub sao de antes da P109 e valem so num clone configurado
  assim. No clone Windows vale a correcao P109 (conferido com `git remote -v` em 2026-12-13).

## Regras para agentes delegados (Codex, Devin e outros) - erros ja cometidos

- Nunca reescrever, renomear ou afrouxar um teste existente para fazer o patch passar. Teste
  existente e contrato: se ele falha, o patch esta errado ou a decisao e do dono. Teste novo
  vai em TEST_CASE novo. (P109: vale para o framework da area: `TEST_CASE` novo no Catch2,
  slot novo no QtTest, funcao `test_` nova no teste QML.)
- Nunca mudar contadores, avisos (`result.warning`) ou mensagens que testes ja fixam sem dizer
  no relatorio, com o teste e a linha.
- Nunca alterar dados originais do banco (colunas vindas do SAM). Tratamento de exibicao vai em
  coluna/tabela extra ou na leitura.
- Nunca inventar regra de negocio: iniciais de nome, ordem de sobrenome, mapeamento de setor,
  descricoes. Usar so a fonte citada no pedido (Python, Relatorio de Membros de Setores do SAM,
  Manual G05) ou perguntar.
- Renomear ou remapear nunca muda ordem, destaque ou texto que ja existe (ex. SMIN continua
  primeira e com a mesma descricao).
- Comparacoes de codigo (setor, situacao) sem distincao de maiusculas quando a origem pode variar.
- Migracao de esquema que descarta tabelas deve preservar configuracao do usuario guardada nelas
  (ex. `warning_window_days`) e ter teste disso.
- Falha em sandbox (`Access is denied`, certificado, cache bloqueado) nao e resultado de teste:
  reportar "nao rodou" e nunca concluir causa a partir dela.
- Sem commit, push, branch, PR ou merge; deixar no working tree. Quem delegou valida build,
  suite da area (`ctest -L import`, analises, QML) e scanners antes de commitar.
- Relatorio final com: arquivos, testes novos, comandos rodados com resultado real, e o que
  nao foi feito. Nunca alegar teste verde sem ter rodado.
- (Dono 2026-12-10, "scope creep do cao") Nada fora da lista do pedido: sem teste de desempenho
  ou de estresse, sem comparacao A/B de tempo, sem stash, sem rodada extra da suite. Um teste que
  estoura o tempo e rodado sozinho e reportado com as duas saidas, sem investigar. Achado novo
  fora da lista vai para o relatorio como sugestao, nao para o codigo.

## Analise estatica sob demanda (CodeQL e Semgrep)

- Disponiveis no Windows do dono; rodar so quando pedido ou ao revisar area de risco, nunca a
  cada ciclo. Terminal aberto antes de 2026-11-04 precisa ser reaberto (PATH).
- CodeQL CLI 2.27.4 em `%USERPROFILE%\.local\bin\codeql\`; packs em
  `%USERPROFILE%\.codeql\packages\codeql\` (`cpp` cobre C/C++/Qt; nao ha pack para QML ou SQL).
  Uso autorizado pelo dono nos repositorios dele (`mauriciomenon`, inclusive privados, licenca
  open source). Codigo de terceiros ou do empregador: so Semgrep.
- Saida em `.clawness/work/` (SARIF/TSV), nunca no Git. Resultado e candidato, nao verdade:
  triar cada um como REAL (arquivo:linha, cenario, teste) ou falso positivo (motivo), sem
  supressao nova e sem mexer em workflow.
- Semgrep: `semgrep scan --config p/c --config p/security-audit --metrics=off`.

## Objetivo

- Criar e manter uma versao C++/Qt/QML modular da GUI SSA Consulta Rapida.
- Preservar contratos funcionais da GUI Python sem portar sua arquitetura interna.
- Manter core sem Qt, GUI sem SQL, infraestrutura sem decisao visual.
- Codigo organizado em funcoes, desacoplado, curto e elegante.
- Estabilizar codigo. Evitar refatoracoes amplas.
- Correcoes devem otimizar o codigo (mais rapido, menor) quando possivel.
- Sempre ler este AGENTS.md de tempos em tempos e garantir que cumpre as regras.

## Isolamento Obrigatorio De Host

- No WSL, este repositorio so pode ser operado em `$HOME/gitlab_repo/ssa_consulta_rapida_cpp`, em filesystem Linux ext4.
- `$HOME/gitlab` e symlink para o Windows e e proibido para Git, CMake, build, teste, package ou scanner POSIX.
- Qualquer caminho em `/mnt/*`, ferramenta `*.exe`, binario PE/MZ ou symlink resolvido para o Windows deve bloquear o harness antes do primeiro efeito colateral.
- O preflight de host e ferramentas deve ocorrer antes de `git status`, limpeza, configuracao, build, teste, smoke ou empacotamento.
- Operacoes Linux sao publicadas pelo clone Linux. Depois do push, o clone Windows e atualizado com `git.exe pull --ff-only origin master` executado no Windows nativo.
- Build e validacao Windows so podem ocorrer em `$env:USERPROFILE\gitlab\ssa_consulta_rapida_cpp`, por ferramentas Windows nativas e fora de sessao WSL.
- Rotina do host Windows de validacao (pre-requisitos, dados, artefatos, limpeza): fonte unica em `docs/development/windows-vm.md`.
- O mesmo isolamento se aplica ao repositorio Python canonico `$HOME/gitlab_repo/ssa_consulta_rapida_pyqt6`.

## Dados Operacionais Fora Do Git

- O banco operacional Linux canonico fica em `$HOME/.ssaconsultarapida/data/ssas.db`; nunca versionar bancos ou copiar `.ssaconsultarapida` para dentro do Git.
- Os clones Linux mantem apenas a estrutura local necessaria de `data`, `docs_entrada` e `docs_saida`; arquivos grandes permanecem fora do controle de versao.
- Executar o C++ Linux com `--db $HOME/.ssaconsultarapida/data/ssas.db` quando o banco operacional for necessario.
- Antes de transportar o banco, fechar Python e C++, confirmar ausencia de WAL/SHM, gerar snapshot pela API de backup do SQLite, validar `quick_check` e comparar SHA-256.
- Nao executar Python e C++ como escritores simultaneos no mesmo banco sem teste explicito de concorrencia.

## Regras Prioritarias

- Nao fazer design excessivo (overengineer), keep it simple.
- Nao escrever codigo defensivo excessivo.
- Em projeto novo, nao preservar compatibilidade antiga sem motivo explicito.
- Estas tres regras prevalecem sobre qualquer pressao por slices pequenos quando a decisao for estrutural.
- Falhas graves ou falhas de arquitetura devem ser corrigidas.
- Atuar de forma cautelosa, sem regressoes, excesso de confianca, falta de contexto. Sempre validar.

## Separacao Obrigatoria

- `src/domain`: tipos e regras de dominio, sem Qt, sem SQLite, sem filesystem.
- `src/query`: parser e compilacao de consulta, sem Qt e sem acesso direto ao banco.
- `src/ports`: interfaces de comunicacao entre camadas, sem Qt.
- `src/infra`: SQLite, preferencias e persistencia.
- `src/platform`: comandos dependentes de SO.
- `src/presentation`: modelos/viewmodels Qt para QML.
- `app/desktop/qml`: visual e interacao, sem SQL e sem regra de negocio.
- Nota 2026-12-13 (revisao de regras; descreve o codigo de hoje, nao e regra nova do dono): tres
  pastas existem e nao estavam na lista acima. `src/application`: servicos de caso de uso sobre
  `ports` (liga so em `ssa_domain` e `ssa_ports`, `CMakeLists.txt:234`; sem Qt, sem SQL, sem
  include de infra/platform); a presentation os usa. `src/qt`: conversao `QString` <->
  `std::filesystem::path` (`src/qt/FilesystemPath.h`), usada por infra, platform e presentation.
  `src/diagnostics`: o trace de inicio (`StartupTrace.h`). `src/qml` so tem `.gitkeep`. Arquivo
  escolhido pelo usuario (relatorio, exportacao) e gravado pela porta `ports/ITextFileWriter.h`,
  implementada em `src/infra/export/AtomicTextFileWriter.h` e ligada na montagem
  (`app/desktop/DesktopMainViewModelFactory.cpp`); a presentation nao grava arquivo.
- Nota 2026-12-15 (P156 (1)): `src/qt/StringList.h` (`ssa::qt::toQStringList`) e a conversao unica de
  `std::vector<std::string>` para `QStringList`; as 7 copias da presentation (em 6 arquivos) passaram a usa-la.

## Proibido

- God class, mixin, helper generico, wrapper sem responsabilidade clara.
- Microfuncoes criadas so para remendar excecao local.
- Alias, sinonimo ou normalizacao semantica de negocio sem contrato documentado.
- Fallback silencioso, catch vazio, suppress, auto-recovery escondido.
- Carregar toda a tabela por padrao para filtrar em memoria.
- Dependencia de Qt dentro de `domain`, `query` ou `ports`.
- Artefatos de build, screenshots, logs e bancos reais versionados.
- Nada de try/catch vazio, nada de suppress que esconda erro real.
- Separar completamente no codigo interfaces CLI, GUI, calculos, funcoes de controle, de banco de dados, filtragem e interfaces, desacopladas sem god class monolitica.
- Nunca repetir codigo similar em diferentes funcoes e corrigir quando detectado.
- Proibido tornar o codigo complexo com helpers evitaveis e micro-funcoes para corrigir erros.
- Proibido macros de preprocessador abusivas.
- Nao adicionar wrappers/mixins/helpers extras desnecessarios.
- Nao usar `git reset --hard` ou comandos destrutivos.

## Codigo

- C++20, RAII, value semantics, const por default.
- Interfaces pequenas, nomes concretos, ownership explicito.
- Erro tratado por fronteira funcional, nao a cada poucas linhas.
- Const/imutavel por default.
- (Dono 2026-12-14) Valor fixo (numero, limite, tempo, tamanho, lista de codigos) vai numa constante com nome no
  comeco da funcao ou do arquivo, nunca solto no meio do codigo. Codigo repetido e conferido por ferramenta
  (`jscpd`), nao so por leitura; ver P166 do `RECOVERY_BACKLOG.md`. Ferramentas instaladas no Windows do dono, com
  versao, caminho de cada copia e como chamar outra versao: `%USERPROFILE%\FERRAMENTAS.md` (citado no AGENTS.md
  global, regra "Qualidade de codigo" de 2026-12-14).

## Regras de tela do dono (2026-12-09)

- Antes de mudar qualquer janela, aba, popup ou controle QML, ler
  `docs/development/ui-rules-checklist.md` (as regras de tela do dono, com data) e rodar a
  checagem da secao 3 dele antes de dizer que terminou. A regra vale para o programa todo, nao
  so para a tela do pedido.

## Padrao de popup (QML/Qt)

Aplicar a TODO popup/dropdown do projeto:

1. Ancorar ao canto do gatilho (direito ou esquerdo conforme o lado do
   card) com clamp nas bordas da janela - nunca abre fora nem longe do
   clique. Usar `Theme.clampedPopupX/Y` que ja fazem isso.
2. Reparent para `Overlay.overlay` sempre que o popup precisar escapar de
   parent com clip. X/Y em unica convencao (absoluta do overlay).
3. Resolver X, Y e altura JUNTOS numa funcao so (`resolvePopupGeometry`),
   nunca em tres bindings separados - evita bug de convencao de coordenada
   mista (absoluto vs relativo).
4. Largura data-driven, nunca magic number: medir o maior valor real do
   campo em runtime (`sqlite SELECT MAX(LENGTH(col))`) e derivar a largura
   por categoria de tipo de dado (`Theme.valuePopupCategory`:
   code/name/anomalia). Nao inventar 240/520.
5. Altura content-driven para combos: o popup tem a altura exata do numero
   de itens (sem piso minimo fixo). Passar `minHeight: 0` para
   `clampedPopupHeight`/`clampedPopupHeightBelow`.
6. Validar posicionamento/altura com `console.info` + offscreen
   (`QT_QPA_PLATFORM=offscreen`) antes de confiar na tela - a fonte da
   verdade e o runtime, nao a visao. Ver skill `qml_runtime_measurement`.
   (Nota 2026-12-13: essa skill nao existe no repo, em `~/.claude/skills` nem em
   `~/.agents/skills`; o metodo e o desta regra: `console.info` + `QT_QPA_PLATFORM=offscreen`.)

## Testes

- Catch2 para core/query/infra.
- QtTest para presentation.
- Smoke QML para startup e fluxo basico.
- Testes devem validar contrato real, nao apenas "nao trava".
- Incluir novos testes em casos de omissao.
- (Dono 2026-12-14) Os 7 testes lentos de tela (`help_about`, `advanced_popup`, `activity_analytics`,
  `analytics_charts`, `activity_analytics_window`, `workflow_progress_dialog`, `frozen_search`) nao tem `TIMEOUT`
  fixo: rodar a suite com `scripts\lazy_scripts\test-windows.ps1`, que mede energia (bateria), CPU e memoria e passa
  `ctest --timeout`; sem ele vale `SSA_SLOW_TEST_TIMEOUT` (400 s, `CMakeLists.txt`). Nunca subir timeout como
  correcao. Build, pacote e testes avisam quando a maquina esta na bateria (`scripts/lib/host_load.ps1`). O runner
  tambem mede a velocidade real rodando antes um teste curto de referencia (`workflow_progress_dialog`, 5 s) e
  multiplica o padrao pela razao; o CI do Windows usa o mesmo runner (no CI o `help_about` variou 255, 324 e mais de
  400 s entre rodadas, e o teste curto 5,1, 6,2 e 8,4 s).
  Nota 2026-12-14 (tarde; o texto acima fica como registro): o `--timeout` unico e o `SSA_SLOW_TEST_TIMEOUT` sairam.
  Cada um dos 7 tem uma base em segundos por sistema (`SSA_SLOW_TESTS` e `SSA_SLOW_TEST_BASE_SECONDS` em
  `CMakeLists.txt`, com a regra da conta no comentario), e o ctest multiplica a base pela velocidade que o runner mediu
  (`SSA_TEST_SPEED_PERCENT`, aplicada por `cmake/SsaSlowTestTimeouts.cmake.in`, incluido por
  `tests/slow_gui_timeouts/CMakeLists.txt`). O runner roda o teste curto 2 vezes e usa a menor: fator = tempo / 5 s,
  entre 1 e 3; na bateria, no minimo 2,5. Sem o runner (CI de Linux e macOS, ctest direto) vale a base. O teste
  `ssa_slow_gui_timeouts_applied` falha se algum dos 7 ficar sem `TIMEOUT` (nome trocado ou include fora de ordem).
  Conferir o limite aplicado: `ctest --test-dir <build> --show-only=json-v1`, campo `TIMEOUT`.
- (Dono 2026-12-14) Teste ou assert removido falha no CI (job `test-guard`, `scripts/checks/test_guard.py`) e no hook
  `test-guard` do pre-commit, a menos que a ordem do dono esteja em `docs/development/approved-test-removals.md`.
  Nota 2026-12-14 14h (texto acima fica como registro): o dono renomeou a ferramenta para `trava_remocao_testes`
  (arquivo `scripts/checks/trava_remocao_testes.py`, job `trava-remocao-testes`, hook `trava-remocao-testes` do
  pre-commit). Desde 2026-12-14 o pre-commit esta instalado neste clone (`.git/hooks/pre-commit`, chamado pelo hook
  global de `core.hooksPath`); antes nenhum hook do `.pre-commit-config.yaml` rodava sozinho aqui. Nota 15h15: o
  cppcheck roda em todo commit (era manual) e o hook `jscpd` barra copia nova de codigo contra o HEAD
  (`--changed`, baseline em `.git/jscpd-baseline.json`); o cmake-format continua manual.
- (Dono 2026-11-30, auditoria externa) Teste de perfil limpo, do app ou do pacote, passa
  `--project-root`, `--db` e `--config-dir` numa pasta temporaria. Trocar so o HOME nao isola:
  no Windows `QDir::home()` segue o perfil (USERPROFILE), e `StartupOptions` sobe as pastas do
  cwd e do programa procurando `data/ssas.db` e le o `config/` de la.
- Sempre se perguntar ao final de um ciclo: "Are you 100% confident in the current implementation? If not, identify all possible vulnerabilities, propose appropriate fixes, and then keep repeating this loop until you're factually 100% confident in the new implementation".

## Validacao Esperada

- `cmake --preset dev`
- `cmake --build --preset dev`
- `ctest --preset dev --output-on-failure`
- Windows (2026-11-11): o preset `dev` aponta para `build/Windows/native/dev`, mas os scripts compilam em
  `build\windows\<arch>\<toolchain>\<kit>\dev`. Validar com
  `ctest --test-dir build\windows\amd64\msvc\msvc2022_64\dev --output-on-failure --no-tests=error`.
  Os presets de teste falham quando nao acham testes (`noTestsAction: error`): antes passavam vazios.
  (Superado em 2026-11-12 pela entrada seguinte, pasta `build\w\...`; o texto fica como registro.)
- Windows (2026-11-12, dono): pasta de build encurtada para `build\w\<arch>\<toolchain>\<kit curto>\<preset
  curto>` (`msvc2022_64`/`msvc2022_arm64` -> `msvc22`, `mingw_64` -> `mingw`, `release` -> `rel`), porque o
  objeto qmlcache mais longo passava de CMAKE_OBJECT_PATH_MAX (250). Validar com
  `ctest --test-dir build\w\amd64\msvc\msvc22\dev --output-on-failure --no-tests=error`. As pastas
  `build\windows\...` antigas ficam orfas e podem ser apagadas.
- `clang-format --dry-run --Werror`
- `clang-tidy` nos targets principais
- `cmake --build --preset dev --target all_qmllint`
- `bash -o pipefail -c 'qmlformat "$1" | diff -u "$1" -' -- <arquivo>` para validacao nao mutante
- `pre-commit run cppcheck --hook-stage manual --files <arquivos de producao alterados>`
- Nota 2026-12-14 (P170): no PowerShell do Windows o `bash` do PATH e o do WSL (`WindowsApps\bash.exe`), que perde
  os argumentos e o codigo de saida de `bash -c`. Antes de `pre-commit run` ou de um comando `bash` desta lista,
  rodar `$env:PATH = "C:\Program Files\Git\bin;$env:PATH"` na mesma sessao. Sem isso os hooks cppcheck e qmllint
  falham com o aviso de `scripts/dev-build-dir.sh` (antes passavam sem checar nada); dentro do `git commit` o Git ja
  poe o bash dele na frente.
- `semgrep --config=p/c --config=p/security-audit`
- `gitleaks dir . --redact --exit-code 1`
- `detect-secrets-hook --baseline .secrets.baseline <arquivos alterados>`
- `trufflehog git file://. --results=verified,unknown --fail --fail-on-scan-errors --no-update`
- `trufflehog filesystem <arquivo alterado> --results=verified,unknown --fail --fail-on-scan-errors --no-update`
- Nota 2026-12-15 (P171, ordem do dono 2026-12-14): dados pessoais bloqueiam como segredo.
  `uv run --script scripts/checks/personal_data.py --tree` (arvore), `--commits <base>..<head>` (autor e committer
  noreply) e `--identity <arquivos>` (hook `personal-data` do pre-commit). No CI, `secrets.yml` roda os jobs
  `personal-data` e `gitleaks` (historico completo). Dado ficticio de teste leva `personal-data: example` na linha.
- Verificar casos de regressao, concorrencia, perda de desempenho e locks.

## Procedimento de build, limpeza e distribuicao (canonico)

Procedimento oficial do projeto. Seguir os scripts do host atual; NAO inventar
diretorios de build ad hoc nem executar ferramenta de outro host.

1. WSL/Debian: somente no clone ext4. Usar `./scripts/build-debian.sh` para
   build limpo, `./scripts/lazy_scripts/build-debian.sh` para incremental e
   `./scripts/package-debian.sh` para distribuicao.
2. Windows: somente em PowerShell nativo no clone de `$env:USERPROFILE`.
   Usar `./scripts/build-windows.ps1` e `./scripts/package-windows.ps1`.
   Nao chamar `.ps1`, `.exe` ou o clone Windows a partir do WSL.
3. macOS: somente no clone macOS. Usar `./scripts/build-macos.sh` e
   `./scripts/package-macos.sh` com o Qt macOS configurado para o host.
4. Presets CMake oficiais ficam em `build/${hostSystemName}/native/<preset>`.
   O preset `dev` e o fluxo padrao; `release` e exclusivo para pacote.
5. Dados operacionais, `dist/`, logs e artefatos nunca entram no Git. Cada
   host gera seus artefatos somente nas pastas do proprio host.

Notas:
- Para screenshots offscreen, `QT_QPA_PLATFORM=offscreen` no ambiente.
- Nunca limpar, configurar ou empacotar uma pasta de outro host.

## Regras de conduta (criticas)

- Autoria e responsabilidade pertencem exclusivamente ao usuario. Software,
  assistentes, modelos e agentes nunca podem receber autoria, coautoria ou
  credito em commits, tags, mensagens, trailers, assinaturas ou notas Git.
- Nunca adicionar `Co-authored-by`, `Signed-off-by`, `Generated-by` ou notas
  de atribuicao de ferramentas. Preservar a identidade humana configurada no
  Git e a autoria humana existente; nao inventar identidades ou creditos.
- Sempre apresentar plano, sem excecoes.
- Sempre apresentar resumo tecnico apos uma rodada e sempre mostrar proxima atividade.
- NUNCA criar branch novo nem PR sem autorizacao explicita E EXCLUSIVA para essa acao (nao inferir por palavras genericas e nem por aprovacao de plano/pedido maior). A pergunta e a aprovacao devem ser dedicadas so a criacao da branch/worktree. Trabalhar direto no branch atual por default.
- Nao criar worktree/pasta sem aprovacao dedicada (mesma regra acima: exclusiva e explicita).
- NUNCA abrir PR sem pedido explicito.
- NUNCA fechar PR sem pedido explicito. Cuidado com operacoes de git que produzem o mesmo efeito indiretamente (proibidos).
- NUNCA desfazer alteracoes por simples pedidos de esclarecimento. Seguir protocolo.
- NUNCA aplicar merge sem pedido explicito.
- NUNCA editar sem aprovacao de plano.
- Nao alterar arquivo preexistente sem listar impacto.
- Nao fazer mudancas fora do escopo; se algo parecer necessario, parar e pedir confirmacao.
- Avisar no report sobre erros estruturais e sugerir plano de fix ou de continuar com mitigacao.
- Sugerir mudancas e otimizacoes no layout em interfaces ruins e gargalos claros, implementar somente com aprovacao.
- Nao alterar fora do escopo do sprint a menos que explicitamente solicitado.
- Nao alterar layout/posicao de elementos sem pedido explicito.
- Corrigir erros de acoes no github tomando os devidos cuidados.
- Nao quebrar usabilidade entre ciclos, cada ciclo e auto-suficiente em testes e somente e fechado com a estabilidade e usabilidade garantidas.
- Nunca considerar timeout de ferramenta como sucesso.
- Considerar desenvolvimento multi-plataforma: MacOS arm64, Windows 11 amd64/arm64, Debian amd64/arm64, Artix/Arch amd64/arm64.

## Processo (ciclo curto, estilo XP)

0. Commits atomicos e rollback por feature.
1. Diagnosticar e isolar o problema (com evidencia: arquivo/linha/log/repro).
2. Propor plano + diff previsto antes de editar (o menor patch possivel + solucao moderada).
3. Implementar em slice pequeno.
4. Validar localmente: `cmake --build --preset dev` + `ctest --preset dev` focado (insistir no caso de timeout).
5. Commit atomico (um por slice), push para `origin` (GitHub e GitLab), verificar
   os dois refs remotos e checar os respectivos pipelines dentro das cotas.
6. Se houver itens nao bloqueantes: registrar em `RECOVERY_BACKLOG.md` (sem "arrumar tudo agora").
7. Priorizar correcoes de risco real; evitar refatoracao transversal fora de escopo.
8. Quando alterar arquivos de config (`CMakeLists.txt`, `CMakePresets.json`, `.clang-format`, `.clang-tidy`), fazer backup com timestamp.
9. Nunca inserir regressoes tecnicas nas edicoes.

### Ritmo de sprint: testes, push e CI (dono, 2026-11-10)

Vale por cima do passo 5 acima e de "Um pedido de `commit` inclui `git push`" enquanto o
dono nao liberar o push. Motivo: cada push na `rev` (PR aberta) dispara ~12 workflows;
esperar por eles no meio do sprint trava o trabalho e enche o contexto, deixando atividades
pela metade.

- A. Durante o slice: build incremental + so os testes da area (`ctest -L import`,
  `ctest -R <tag>`), segundos.
- B. Fim do slice: suite completa UMA vez, formatacao e scanners so nos arquivos alterados
  (gitleaks na pasta inteira varre build/dist: ~4 min), commit local SEM push.
- C. Push so no fim de um bloco (ex. varios passos de um plano) ou da sessao, quando o dono
  liberar; o CI e lido no push seguinte, nunca esperado.
- D. Medicao de desempenho com binario Release (`-Preset release -Target
  ssa_consulta_rapida_cli`) so na fronteira de cada passo do plano; o `dev` e Debug.
- O handoff registra o slice em andamento, os testes ja rodados e os commits ainda nao
  publicados.

## Error-handling e performance

- Tratamento de erro deve sempre existir por bloco funcional relevante.
- Evitar excesso de condicionais e try/catch fragmentado que reduz legibilidade e custo de manutencao.
- Proibido try/catch vazio, proibido esconder falha real.
- Cada tratamento deve ter saida clara: log objetivo e retorno/acao coerente com o fluxo.
- Em qualquer fix, validar que a solucao nao cria custo alto desnecessario (reprocessamento amplo, loops redundantes, fallback caro).
- Quando houver ganho real com tradeoff, parar e pedir permissao com opcoes objetivas antes de alterar.
- Na busca ampla (`rg`, `find`, `grep`) sempre com timeout 180s como padrao. Caso precise ser adaptado, perguntar. Fazer outra atividade em paralelo apos 60s.
- Verificar carregamentos e filtros, validar desempenho de cpu e carregamento de memoria.
- Verificar status e condicoes de loops.

## Protocolo de confirmacao explicita

1. Nao inferir permissao para mudanca com respostas genericas como `continue`, `segue`, `ok`.
2. Nunca executar rollback de qualquer funcao sem comando explicito com `reverter` e escopo definido.
3. Se houver ambiguidade, parar e pedir confirmacao binaria (`sim`/`nao`) com checklist objetivo antes de editar.
4. Default em ambiguidade: rodar apenas diagnostico/testes, sem editar.
5. Sempre utilizar ferramentas de controle de atividades (todo) detalhado e quando resolver sidequests voltar ao fluxo principal.

## Higiene de workspace (importante)

- Rodar `git status --short` no inicio.
- Certificar pasta e branch de trabalho.
- Arquivos frequentemente locais/fora de escopo; nao comitar sem confirmacao: `.envrc`, `CMakeUserPresets.json`, ajustes locais de shell, etc.
- Se aparecerem mudancas em `.gitignore*` fora do que foi pedido: parar e perguntar.
- Estabilizar import/startup e pontos de concorrencia (race/deadlock/cancel/locks/IO) com mudancas minimas e verificaveis.
- Otimizar as funcoes de carregamento e desempenho da GUI com mudancas minimas e sem excesso defensivo.
- Nunca subir `.env` e pastas de configuracao local de ferramentas como `.idea/`, `.vscode/`, `.codex/`, `.claude/`, `.opencode/`, `.zed/`, `.clawpatch/`, `cmake-build-debug/`.
- Sugerir mudancas de layout para melhorar usabilidade e desempenho.
- Interface deve ser padronizada, manter alinhamentos horizontal e vertical, utilizar toda a area disponivel, prever redimensionamento de janela.

## Report De Slice GUI/Performance

Deve entregar report final por pedido:

- Solicitacao original.
- Abrir com um status inequivoco: `ENTREGUE`, `PARCIAL` ou `NAO ACABOU`.
- Apresentar matriz requisito por requisito com status e evidencia verificavel.
- Evidencia de validacao local e visual (tela).
- Pendencias e riscos residuais.
- Separar sempre quatro estados: implementado no working tree, commitado no HEAD,
  validado localmente nesta rodada e comprovado por servico externo.
- Nunca chamar working tree dirty de entrega commitada. Informar branch, HEAD e
  arquivos ainda nao versionados quando isso alterar o risco operacional.
- Nomear a suite real executada e seu resultado. Nao descrever um conjunto de
  testes embutidos em outra suite como uma suite dedicada.
- Distinguir mecanismo implementado de contrato testado. Exemplo: latest-wins
  exige provar inicio imediato e tambem que apenas a ultima operacao publica o
  resultado terminal.
- Distinguir CI estatico, AI review e protecao externa. Nao chamar workflows de
  lint/security de CodeRabbit e nao inferir revisores de environment pelo YAML.
- Marcar ferramenta ausente, quota, autenticacao e configuracao remota como
  dependencia externa, nunca como validacao concluida.
- Encerrar com resumo tecnico, proximas atividades e o bloco `Review Summary`
  exigido pelas regras abaixo.

# Rules

<mandatory rules>

## 1. Automatic Code Review

### MANDATORY EXECUTION

- WHEN TO RUN: Execute after ANY file creation, modification, or code change.
- New code generation, existing code updates, file modifications or changes, file creation, applied fixes.
- Applies to ALL file types, not just code files.
- ALWAYS execute regardless of size, complexity, or perceived risk level.
- ZERO EXCEPTIONS POLICY: NO change is too small or "low-risk" to skip verification.
- After any code review analysis, ALWAYS tell the user what issues were found and what you're about to fix BEFORE making any changes. Never fix silently - announce first, then fix.

### PURPOSE CLARIFICATION

- Run stack-appropriate linters/analyzers to test, syntax check, or verify code quality.
- Run other classic testing tools per stack (ctest, QtTest, Catch2).
- Do NOT run builds, compile code, or execute applications before calling code review.
- Always perform security, quality, and compliance verification on code changes.
- Call it immediately after file modification - NO prerequisites required.

### TOOL SELECTION (C++/Qt/QML)

- **Static analysis**: `clang-format --dry-run --Werror`, `clang-tidy -p build/dev` (no Windows o `compile_commands.json` fica em `build\w\amd64\msvc\msvc22\dev`, conferido em 2026-12-13), `pre-commit run cppcheck --hook-stage manual --files <arquivos de producao alterados>`, `cmake --build --preset dev --target all_qmllint`, comparacao nao mutante com `bash -o pipefail -c 'qmlformat "$1" | diff -u "$1" -' -- <arquivo>`, `include-what-you-use` quando disponivel.
- **Security**: `semgrep --config=p/c --config=p/security-audit`, `gitleaks dir . --redact`, `detect-secrets-hook --baseline .secrets.baseline <arquivos alterados>`, `trufflehog git file://. --results=verified,unknown --fail --fail-on-scan-errors --no-update` e `trufflehog filesystem <arquivo alterado> --results=verified,unknown --fail --fail-on-scan-errors --no-update`.
- **PR review**: Code Rabbit (automatic via GitHub App).
- **Local patch review**: `clawpatch` when configured (`.clawpatch/` present in repo).
- **Dependency audit**: `snyk test --insecure` quando manifest existir.

### STRICT COMPLIANCE

Follow Automatic Code Review descriptions exactly.

## 2. Manual Code Review

### WHEN TO RUN

Only when explicitly requested by user.

### TRIGGER PHRASES

- code review
- verify this file
- verify project
- check for bugs
- check security
- Similar manual verification requests

## 3. Dependency Validation

### WHEN TO RUN

Before package management operations:

- Adding new packages or libraries.
- Running package managers (vcpkg, Conan, system apt/brew).
- Generating or updating dependency manifests (`vcpkg.json`, `conanfile.txt`).

## 4. Agent Todo List Management

### EXECUTION

- Always execute and strictly follow "agent_todo_list" from any tool response.

### COMPLETION

- Do not stop until all items in "agent_todo_list" are completed.

### WORKFLOW

- Complete all fixes from "agent_todo_list" before running the next automatic code review cycle (semgrep + stack linters + Code Rabbit on PR).

## 5. End of chat session

- WHEN TO EXECUTE: MANDATORY at the end of ANY conversation where tools were used, right before the final user-facing response - EXCEPT when Clarification Handling is active. If any response in the current turn contains "CLARIFICATION:" actions, do NOT generate this summary - show the clarification prompt instead.
- TRIGGER: If any code review auto, code review manual, or dependency check tools were called during the conversation AND no "CLARIFICATION:" actions are present in any response, ALWAYS generate this summary.
- SCOPE: The summary MUST include ALL tool calls made after the most recent user request, not just the last tool call. This includes the initial verification and ALL subsequent re-verifications after fixes.

### SUMMARY STRUCTURE

Generate short report capturing the COMPLETE verification journey from ALL tool calls after the last user request:

- feedback: MUST summarize ALL issues found across ALL tool calls (code review auto, code review manual, or dependency check) after the last user request.
- CRITICAL: Analyze ALL tool call results from the verification cycle, NOT just the final verification result.
- Include:
  - Total number of issues found across ALL verification runs since the last user request, grouped by severity in a structured format.
  - Reflect the complete verification journey (e.g., "Initially found 3 issues, after fixes found 1 more issue, final verification clean").
  - For case when returned "includedExternalKnowledge" data - include short summary at the END of the summary section, formatted as: "External knowledge used: [short summary]".
- Issues found and fixed: Document summary of ALL changes applied to resolve issues found across the ENTIRE verification cycle since the last user request.
  - Do not include this section if NO issues were found in any verification run since the last user request.
  - Include what fixes were implemented following tool recommendations - super short 1-2 lines summary covering ALL fixes since the last user request.
  - What would have happened without these fixes, how it could affect the application - separate paragraph starting with " Impact Assessment: ".

### Formatting requirements

- Use markdown bold text with line breaks for title: "** Review Summary**" followed by a blank line.
- Don't use emoji.
- Always reflect the FULL journey of verification, not just the end state.
- Show progression when multiple verification cycles occurred (e.g., "3 issues -> 1 issue -> clean").

### ENFORCEMENT

- If you complete a conversation without providing this summary when tools were used AND no clarifications were requested, you have violated this rule.
- Always check before final response: "Did I use any tools? If yes, did any response contain CLARIFICATION: actions? If clarification is present, I MUST show ONLY the clarification prompt and MUST NOT generate the summary - these two are mutually exclusive. If no clarification, have I provided the verification summary covering ALL tool calls since the last user request?"

</code review mandatory rules>

## 6. New Feature Branch Protocol (Global)

When a new conversation starts for a different feature branch, treat prior cycle data as baseline input and improve from there.

### Required kickoff output

- State one clear main goal for the branch.
- State explicit secondary goals.
- Provide a detailed execution plan before implementation.

### Planning and delivery constraints

1. Prefer minimal-risk changes over broad refactors outside scope.
2. Keep atomic commits and easy rollback by feature slice.
3. Run technical validation before push (`cmake --build --preset dev`, focused `ctest`).
4. Review PR bots/checks after each push and fix blockers first.
5. Keep deferred non-blocking items in a backlog file when the project defines one (`RECOVERY_BACKLOG.md`).

### Scope integrity

1. Keep stabilized behavior from previous hardening cycles unless the new feature requires explicit change.
2. Do not change GUI layout or element positioning unless explicitly requested.
3. Keep implementation focused on the current feature acceptance criteria.

## Final check

Sempre se perguntar ao final de um ciclo: "Are you 100% confident in the current implementation? If not, identify all possible vulnerabilities, propose appropriate fixes, and then keep repeating this loop until you're factually 100% confident in the new implementation".
