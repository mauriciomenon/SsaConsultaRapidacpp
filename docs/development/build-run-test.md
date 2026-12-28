# Build, Run, Test

## macOS

O fluxo completo usado pelo operador e o wrapper versionado na raiz:

```bash
./run-macos-smoke-clean
```

Esse comando resolve o symlink para `scripts/run-macos-smoke-clean.sh`, remove
somente `build/dev`, reconfigura o preset `dev` com Qt 6.11, compila, executa
`ctest --preset dev --output-on-failure`, copia `data/ssas.db` para o runtime
isolado e gera um screenshot offscreen novo. Captura antiga e removida antes
dos gates; template ausente, build, CTest, launch, watchdog ou arquivo vazio
retornam falha.

Para abrir a GUI somente depois do mesmo preflight validado:

```bash
./run-macos-smoke-clean --open
```

A janela interativa permanece aberta ate o operador encerra-la. Ela nao faz
parte do contrato deterministico sem argumentos.

Para o mesmo clean, build e teste em automacao, sem janela persistente, use o
smoke offscreen. Ele gera `build/runtime/macos/main.png`:

```bash
./scripts/smoke-macos.sh
```

Para iteracao incremental, sem remover `build/dev`:

```bash
export SSA_CPP_PRESET=dev
./scripts/build-macos.sh
ctest --preset dev --output-on-failure
```

Correcao 2026-12-07 (P151, item 25; por leitura, sem Mac): os scripts do macOS configuram com
`-B build/<preset>` (`tools/configure-dev.sh:27` e `:543`), entao `build/dev` acima esta certo, e
testam com `ctest --test-dir build/dev --output-on-failure` (`scripts/smoke-macos-core.sh:110`,
`scripts/package-macos.sh:166`). O `ctest --preset dev` do bloco acima e da linha 13 procura na
pasta do preset (`build/Darwin/native/dev`, `CMakePresets.json:8`) e nao acha os testes; use:

```bash
ctest --test-dir build/dev --output-on-failure
```

Para reconstruir release, testar e gerar ZIP/DMG:

```bash
./scripts/package-macos.sh
```

Para verificar a versao compilada depois do build:

```bash
./build/dev/ssa_consulta_rapida_cli --version
```

Nao crie diretorios de build alternativos para contornar falhas. Os unicos
presets oficiais sao `dev` e `release`; scripts de clean, smoke e package usam
esses mesmos diretorios e preservam `data/`, `dist/` e configuracoes locais.

## Entregas finais locais

Os scripts de pacote mantem a ultima entrega bem-sucedida em:

```text
dist/windows/<arch>/final/ssa_consulta_rapida_cpp.exe
dist/windows/<arch>/final/ssa_consulta_rapida_cpp-installer.exe
dist/windows/<arch>/final/ssa_consulta_rapida_cpp.zip
dist/windows/<arch>/final/ssa_consulta_rapida_cpp-standalone/ssa_consulta_rapida_cpp.exe
dist/linux/<arch>/final/ssa_consulta_rapida_cpp
dist/linux/<arch>/final/ssa_consulta_rapida_cpp.deb
dist/linux/<arch>/final/ssa_consulta_rapida_cpp.zip
dist/linux/<arch>/final/ssa_consulta_rapida_cpp-standalone/ssa_consulta_rapida_cpp
dist/macos/<arch>/final/ssa_consulta_rapida_cpp{.app,.dmg,.zip}
```

Os arquivos Windows e Debian sem `-standalone` sao wrappers autoextraiveis para
compatibilidade. O executavel de teste e entrega direta fica em
`*-standalone/ssa_consulta_rapida_cpp[.exe]`, com o runtime Qt, plugins, QML e
SQLite na mesma pasta. Ele pode ser chamado diretamente, sem `cmd`, shell
wrapper, PATH de Qt ou extracao temporaria.

Desde 2026-11-30 o portatil Windows extrai cada build uma so vez em
`%LOCALAPPDATA%\SSAConsultaRapida\portable\<versao>-<id do conteudo>` (cerca de 400 MB) e as
aberturas seguintes, e as reaberturas pelo proprio app, rodam dessa pasta. Medido no 0.9.105,
mesma carga de maquina: 20,7 s ate o primeiro quadro em toda abertura antes, 2,0 s depois da
primeira. A copia de outro build sai quando o programa dela esta fechado; uma pasta `partial-*`
de uma abertura interrompida no meio da extracao fica e pode ser apagada a mao.
Auditoria externa 2026-11-30: se a extracao falhar sem interromper o processo (disco cheio,
antivirus travando um arquivo), a pasta `partial-*` e apagada, o portatil avisa e sai com codigo
2, sem publicar a copia incompleta; antes ela virava a copia da versao (teste Pester "never
publishes a copy it could not extract", que roda o portatil num desktop oculto).
Auditoria externa 2026-12-01 (E2): a cada abertura o portatil conta os arquivos da copia; se
faltar algum (antivirus, limpeza), extrai de novo uma vez naquela abertura (antes rodava a copia
quebrada para sempre). A pasta parcial agora se chama `partial-<versao>-<pid>`; as da propria
versao sao apagadas assim que a copia dela esta publicada (as de outra versao ficam, como antes).
Uma pasta de outra versao sem o programa e apagada sem criar um programa vazio. A caixa de erro
continua sem `/SD`: o portatil e sempre silencioso, e um padrao esconderia o erro de todo usuario.
Revisao do PR 13 (2026-12-03): a conferencia deixou de ser por contagem e passou a ser arquivo por
arquivo (um `IfFileExists` por arquivo do pacote, gerado em `Get-PortableNsisScript`). A contagem
aceitava a copia quebrada quando um arquivo gravado pelo programa ao lado (o `debug.log` do
WebEngine) compensava um arquivo do pacote que faltava. E a pasta da propria versao que ficou sem o
programa e apagada antes da extracao: antes ela impedia a troca de nome da copia nova e toda
abertura saia com codigo 2. Testes Pester novos: "extracts again when the cache folder of the build
lost its program" e "extracts again a copy missing a packaged file even with an extra file beside
it"; os dois falham com o lancador anterior.

Na primeira abertura normal, a aplicacao cria
`~/.ssaconsultarapida` (Windows: `%USERPROFILE%\.ssaconsultarapida`). A falta
de `data/ssas.db` abre o assistente "Configurar dados" (criar banco vazio, importar banco, importar XLSX ou banco mais XLSX). Texto anterior, mantido: "A falta de `data/ssas.db` e valida: a GUI abre para permitir a primeira carga."
Preferencias e logs ficam em `config/` abaixo da mesma raiz. Os smoke tests e
os scripts de pacote passam `--project-root` e `--config-dir` para usar um
runtime controlado.

Quando o working tree esta limpo e `HEAD` aponta exatamente para
`v<version>`, uma copia com `-<version>` no final do nome e criada sem
sobrescrever releases anteriores. Builds intermediarios atualizam somente os
nomes sem versao. `./scripts/make_clean` nunca remove essas entregas.

O warning `cmake_minimum_required` sob `.deps-cache/miniz-src` vem do source
cache da dependencia. Nao edite o cache gerado. A correcao pertence a uma
atualizacao validada do pin em `cmake/Dependencies.cmake`.

Os scripts aceitam apenas a familia Qt 6.11.x. `QT_DIR`, `Qt6_DIR` e
`CMAKE_PREFIX_PATH` sao escolhas explicitas e vencem a autodeteccao. Sem essas
variaveis, o configurador procura os patches 6.11.x instalados e usa o mais
alto valido; se ele estiver incompleto, continua em ordem decrescente. Para
limitar a busca a uma raiz nao padrao, use `QT_INSTALL_ROOT=/caminho/Qt`.

Consulte a escolha sem configurar nem compilar:

```bash
env -u QT_DIR -u Qt6_DIR -u CMAKE_PREFIX_PATH \
  ./tools/configure-dev.sh --print-qt-prefix
```

Em macOS e Linux, o compilador pode ser fixado com `CC` e `CXX`. Quando mais
de um compilador e encontrado, o configurador mostra a sintaxe de selecao. O
banco default dos smokes e `data/ssas.db`; sua ausencia encerra o script com
erro objetivo.

Execucao manual do binario, quando necessaria:

```bash
./build/dev/ssa_consulta_rapida.app/Contents/MacOS/ssa_consulta_rapida \
  --db /caminho/para/ssas.db
```

## Release (tag)

Desde o P134 (2026-11-30) a tag nao compila nada no CI: o release e criado com os
pacotes locais, que levam o Qt com WebEngine (abas do SAM). Ordem:

1. CI do `master` verde no commit da tag (`ci.yml` e os workflows de seguranca).
2. Pacotes locais desse commit: Windows amd64 (`scripts/package-windows.ps1`) e Debian
   amd64 (`scripts/package-debian.sh` no clone WSL), abertos no banco e varridos pela
   checagem antes de publicar. Com a tag local ja criada, rodar com `-Release -Version X.Y.Z`
   (Windows) e `--release --version X.Y.Z` (Debian): o script para antes de compilar se a
   arvore nao estiver limpa ou o HEAD nao for a tag `vX.Y.Z`, e assim o pacote sempre ganha a
   pasta `releases\` (na 0.9.105 ela faltou: `tagged_release: False` passou despercebido). A
   chave tambem para o pacote cujo build saiu sem as abas do SAM (Qt sem WebEngine), antes dos
   testes no Windows e antes de compilar no Debian.
3. Push da tag; depois, no Git Bash, numa pasta so com o zip e o instalador Windows amd64
   e o `.deb` amd64 (`clone` = pasta do clone Windows, onde ficam as notas da versao):

```bash
repo=mauriciomenon/SsaConsultaRapidacpp
sha256sum -- *.zip *.exe *.deb > SHA256SUMS
gh release create vX.Y.Z -R "$repo" --verify-tag --title "SSA Consulta Rapida X.Y.Z" \
  --notes-file "$clone/docs/release-notes-vX.Y.Z.md" *.zip *.exe *.deb SHA256SUMS
# Sem saida = o que o GitHub guardou e igual ao SHA256SUMS local.
gh release view vX.Y.Z -R "$repo" --json assets --jq '.assets[] | select(.name != "SHA256SUMS")
  | "\(.digest | ltrimstr("sha256:"))  \(.name)"' | LC_ALL=C sort \
  | diff - <(LC_ALL=C sort SHA256SUMS)
```

4. Opcional, macOS e arm64 (nao ha build local): `gh workflow run release.yml -R "$repo"
   -f version=X.Y.Z`. O run compila macOS arm64/x86_64, Windows arm64 e Debian arm64, envia
   os 7 arquivos ao release que ja existe e refaz o `SHA256SUMS` pelos digests do GitHub.
   Sem o release criado no passo 3, o run falha.
   Desde 2026-11-30 Windows arm64 e Debian arm64 usam Qt 6.11.1 com WebEngine (abas do SAM) e o
   run falha se o pacote sair sem `QtWebEngineProcess`; no 6.12.1 o WebEngine e uma extensao que
   o aqtinstall fixado ainda nao instala. macOS continua sem as abas (o CMake so as liga no
   Windows MSVC e no Linux). [Frase substituida em 2026-11-30 pelo P136, logo abaixo; mantida
   como registro.]
   Nota 2026-12-27: desde a 0.9.120 os jobs do `release.yml` e os dois `sam-tabs` do `ci.yml` usam Qt 6.11.3 (onde o
   texto abaixo e o de cima dizem 6.11.1); com o 6.11.1 `test_sam_browser_tab_writes_the_three_options` falhava.
   P136 (2026-11-30, substitui a frase acima): o CMake liga as abas tambem no macOS, e o job
   macOS do `release.yml` usa Qt 6.11.1 com WebEngine (o aqtinstall 3.3 lista `qtwebengine` para
   mac 6.11.1 e nao para 6.12.1). O run falha se o zip do macOS sair sem
   `QtWebEngineCore.framework/.../QtWebEngineProcess.app`. O job `macos-sam-tabs` do `ci.yml`
   compila e roda os testes das abas no macOS antes do release (`gh workflow run ci.yml --ref <branch>`).
   A conferencia do Debian le a listagem inteira do `.deb`: com `grep -q` o `tar` morria de
   SIGPIPE e o `pipefail` reprovava um pacote bom (3 de 3 no `.deb` 0.9.105).

Texto anterior, mantido: o passo 3 usava `--generate-notes`; desde 2026-11-30 as notas vem do
`docs/release-notes-vX.Y.Z.md` da versao.

Tag num commit anterior ao P134 ainda dispara o `release.yml` antigo (o workflow de tag
e o do commit marcado).

## Linux

Use o guia canonico de [Linux](../../packaging/linux/README.md) para os comandos
`apt-get` de Debian/Ubuntu, `pacman` de Arch/Artix e a instalacao separada do Qt
6.11.x. Debian Trixie fornece Qt 6.8.x, que nao atende a familia configurada.
O configurador procura Qt em `QT_DIR`, `Qt6_DIR`, `CMAKE_PREFIX_PATH`,
`QT_INSTALL_ROOT`, `~/Qt/*/gcc_64` e caminhos de sistema.
O CI e a referencia de deteccao em `tools/qt-detect.conf` usam Qt 6.11.0; o
host local desta rodada usou Qt 6.11.1. O configurador aceita patches da
familia 6.11.x.

## Windows

Use o guia canonico de [Windows](../../packaging/windows/README.md) para links
oficiais, vcpkg/SQLite e requisitos de package. A busca padrao usa `C:\Qt`,
seleciona o patch 6.11.x mais alto valido e usa MSVC em amd64 e arm64.
Use `-Toolchain` para selecionar clang-cl/LLVM ou MinGW explicitamente.

```powershell
# Preflight somente leitura.
.\tools\configure-dev.ps1 -Check
.\tools\configure-dev.ps1 -CheckPackage

# Default amd64: MSVC.
.\scripts\build-windows.ps1

# Build ARM64 em namespace e kit proprios.
.\scripts\build-windows.ps1 -Arch arm64

# Selecao explicita por compilador.
.\build-windows.ps1 -Toolchain mingw
.\build-windows.ps1 -Toolchain llvm-mingw
.\build-windows.ps1 -Toolchain msvc
.\build-windows.ps1 -Toolchain llvm

# Raiz de instalacao alternativa.
.\scripts\build-windows.ps1 -Toolchain msvc -QtRoot "D:\Qt"

# Somente inspecao, sem configurar ou compilar.
.\tools\configure-dev.ps1 -QtRoot "C:\Qt" -PrintQtSelection

# Run, smoke e pacote aceitam o mesmo seletor.
.\run-windows.ps1 -Toolchain mingw
.\run-windows-smoke-clean.ps1 -Toolchain mingw
.\package-windows.ps1 -Toolchain mingw

# CTest Windows usa o diretorio namespaced.
ctest --test-dir .\build\windows\amd64\mingw\mingw_64\dev --output-on-failure
```

Os builds Windows ficam somente em
`build/windows/<arch>/<toolchain>/<qt-kit>/<preset>`. Assim, compiladores
distintos nao dividem cache entre si nem com `build/dev` ou `build/release`
de Linux e macOS.

Atualizacao 2026-11-12 (dono): os nomes ficaram curtos,
`build/w/<arch>/<toolchain>/<kit curto>/<preset curto>` (`msvc2022_64` e `msvc2022_arm64` -> `msvc22`,
`mingw_64` -> `mingw`, `release` -> `rel`), porque o objeto qmlcache mais longo passava de
CMAKE_OBJECT_PATH_MAX (250). Exemplos: `build\w\amd64\msvc\msvc22\dev`,
`build\w\amd64\llvm\msvc22\rel`, `build\w\amd64\mingw\mingw\dev`.
[correcao 2026-12-09: "(dono)" acima nao tem fonte escrita (o commit 55de778c nao cita o dono e a
lista de decisoes do dono de 2026-11-12 nao traz a pasta de build); o encurtamento foi correcao
tecnica do agente (Claude), nao decisao registrada do dono; fonte:
.clawness/work/review_2026-12-08/fable_G2_auditoria_decisoes_docs_2026-12-08.md:710 (D80)]

Os kits `wasm_singlethread` e `wasm_multithread` geram WebAssembly para
navegadores. Eles sao listados no diagnostico, mas nunca sao fallback para o
aplicativo desktop; um alvo WASM exigiria preset e empacotamento proprios.

O `windeployqt` e o `macdeployqt` continuam sendo resolvidos a partir do cache
do build. Assim, a ferramenta de deploy usa exatamente o mesmo patch Qt do
binario e nao mistura patches diferentes da familia 6.11.x.

## Matriz de compiladores

Nota de 2026-11-07: as contagens de testes da tabela sao de julho de 2026. A suite
atual no Windows MSVC tem 957 testes (5 ignorados), medida no pacote `6d757e8`.

| Plataforma | Compilador | Estado atual |
| --- | --- | --- |
| Windows amd64 | MinGW GCC 13.1 | Build real, 610 testes e smoke sem DB validados |
| Windows amd64 | MSVC 19.51 | Build release, 610 testes, pacote, startup sem DB e primeira pagina com 100.000 linhas validados |
| Windows amd64 | LLVM-MinGW 17.0.6 | Falha: biblioteca C++ nao fornece `std::stop_token` |
| Windows amd64 | clang-cl 22.1.3 + lld-link | Build release, 610 testes, pacote, startup sem DB e primeira pagina com 100.000 linhas validados |
| Debian/WSL amd64 | GCC 14.2 | Build, 641 testes e primeira pagina com 100.000 linhas validados |
| Debian/WSL amd64 | Clang 19.1.7 | Suportado pelo fonte, sem gate completo nesta rodada |
| macOS arm64 | Apple Clang | Historicamente validado; nao executado nesta rodada |

`msvc2022_64`, `llvm-mingw_64` e `mingw_64` sao produtos Qt com ABIs
diferentes. Mistura entre eles e `UNSUPPORTED`. Clang-cl/lld-link com o kit
`msvc2022_64` passou gate completo proprio, mas continua em build e release
separados do MSVC. Kits `wasm_*` nao sao alvos deste aplicativo desktop.

### Medicao Windows Debug

Medicao de 2026-07-24, build limpo apenas do alvo GUI e segunda abertura
offscreen sem banco:

| Toolchain | Build GUI | EXE Debug | Primeiro frame | Analytics |
| --- | ---: | ---: | ---: | ---: |
| MinGW GCC 13.1 | 198,029 s | 195.277.539 bytes | 165,211 ms | 10,682 ms |
| MSVC 19.51 | 141,620 s | 13.201.920 bytes | 2.237,971 ms | 13,510 ms |
| LLVM-MinGW 17.0.6 | falhou em 56,757 s | - | - | - |

MSVC venceu o tempo de compilacao, mas MinGW venceu claramente o startup Debug
nesta maquina. O initializer de analytics nao explica a lentidao: o intervalo
dominante do MSVC ocorreu depois dele e antes da primeira consulta/QML. Nao
extrapolar esses numeros para pacote Release sem medir o binario Release.

### Medicao Release com primeira pagina

Medicao de 2026-07-24 com banco sintetico controlado, schema canonico,
100.000 linhas, pagina de 50 linhas e tres aberturas por binario:

| Plataforma/toolchain | Frame cold | First page cold | Analytics cold | Frame warm | First page warm | Query warm |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Windows MSVC | 3941 ms | 4208 ms | 1645 ms | 1098-1192 ms | 1239-1343 ms | 273-274 ms |
| Windows LLVM | 2888 ms | 3195 ms | 1661 ms | 1105-1220 ms | 1214-1563 ms | 230-465 ms |
| Debian/WSL GCC, banco no NTFS | 12024 ms | 14359 ms | 11373 ms | 505-547 ms | 2775-2892 ms | 2290-2367 ms |

Todas as amostras terminaram com `outcome=success`, `rows=50` e
`total=100000`. O initializer de analytics e relevante na primeira abertura
com dados e deve sair do caminho sincrono pre-QML. No Debian/WSL, a query warm
e o maior custo porque o banco estava no filesystem Windows do workspace;
nao usar esse numero como medida de Debian com banco em filesystem Linux
nativo. MSVC permanece default Windows pelo build mais rapido e pela menor
variacao warm.

Testes isolados da deteccao:

```bash
bash tests/scripts/qt-detection-tests.sh
pwsh -NoLogo -NoProfile -Command \
  "Invoke-Pester -Path 'tests/scripts/QtDetection.Tests.ps1' -CI"
```

`tests/scripts/PackageWindows.Tests.ps1` compila ferramentas falsas com
`Add-Type -OutputType ConsoleApplication`, que so existe no Windows PowerShell
5.1. Rode esse arquivo com `powershell.exe` e Pester 5, nao com `pwsh`.

## Quality Toolchain

The project ships a layered toolchain. Tools are grouped by status so it is clear
what was already present, what was fixed, and what is newly available.

### Prerequisites (install once, macOS)

```bash
brew install qt cmake ninja sqlite llvm clang-format cppcheck \
  include-what-you-use lcov pre-commit gitleaks trufflehog
uv tool install cmakelang          # provides cmake-format and cmake-lint
uv tool install detect-secrets
```

Note: `include-what-you-use` exposes the binary `include-what-you-use` (the
community alias `iwyu` is not on PATH; use `iwyu_tool.py` for the wrapper).

### Already present and working (baseline)

These tools were already installed and functional before this cycle. They form
the core of the quality gate.

| Tool | Purpose | Command |
| --- | --- | --- |
| clang-format (LLVM) | C++ formatting | `clang-format --dry-run --Werror <files>` |
| clang-tidy (LLVM) | C++ static analysis | `run-clang-tidy -p build/dev ...` |
| cppcheck | C++ static analysis (fast) | `pre-commit run cppcheck --hook-stage manual --files <changed production files>` |
| qmllint (Qt) | QML linting | `cmake --build --preset dev --target all_qmllint` |
| qmlformat (Qt) | QML formatting | `bash -o pipefail -c 'qmlformat "$1" \| diff -u "$1" -' -- <file>` |
| gitleaks | Secret scanning | `gitleaks dir . --redact --exit-code 1` |
| trufflehog | Secret scanning | `trufflehog git file://. ...`; use `trufflehog filesystem <changed-file> ...` for changed files |
| detect-secrets | Secret scanning | `detect-secrets-hook --baseline .secrets.baseline <changed-files>` |
| semgrep | SAST + security audit | `semgrep --config=p/c --config=p/security-audit` |

### Pre-commit conditions

The repository already provides `.pre-commit-config.yaml`. Install the hook once
with `pre-commit install`; all hooks use local system binaries and therefore
require the corresponding tools on `PATH`.

Default commit hooks follow these conditions:

- clang-format, cmake-format, and qmlformat rewrite staged file types. Pre-commit
  detects the diff and blocks until the formatted files are reviewed and staged.
- shellcheck blocks on findings in changed shell scripts.
- qmllint runs only when QML is staged, blocks on findings, and requires an
  existing build tree of the host (`scripts/dev-build-dir.sh`; on Windows run the
  hook from Git Bash, which builds through `scripts/lazy_scripts/build-windows.ps1 -Target`). Previous text, kept: "requires an existing `build/dev/build.ninja` configuration."
- Note 2026-12-14 (P170): in Windows PowerShell the first `bash` on `PATH` is the WSL `bash.exe`, which drops the
  arguments and the exit code of a `bash -c` script, so the cppcheck, qmllint and TruffleHog hooks passed without
  checking anything. The cppcheck and qmllint hooks now run script files (`scripts/checks/cppcheck-changed.sh`,
  `scripts/checks/qmllint-dev-build.sh`), TruffleHog runs without bash, and `scripts/dev-build-dir.sh` fails with a
  message when it sees the Windows clone from WSL or finds no dev build. Before `pre-commit run` in PowerShell, run
  `$env:PATH = "C:\Program Files\Git\bin;$env:PATH"`; `git commit` already puts Git's bash first.
- the local Semgrep QML policy runs only when QML is staged, blocks on findings,
  and requires Semgrep 1.169.0 or newer.
- gitleaks, detect-secrets, and the changed-file TruffleHog hook block on secret
  findings. TruffleHog may call verifier APIs and treats scan errors as failures.
- Note 2026-12-15 (P171): the `personal-data` hook (`scripts/checks/personal_data.py --identity`) blocks a staged
  file with a path that names a user (`C:\Users\<name>`, `/home/<name>`, `/Users/<name>`), an e-mail that is not a
  GitHub noreply or example address, or a default Windows machine name, and a commit whose author or committer is not
  a GitHub noreply address. A line with fictional test data carries the text `personal-data: example`. CI runs the
  same script and a full-history Gitleaks scan in `.github/workflows/secrets.yml`.
- Note 2026-12-15 (PR #19 review): the `personal-data` hook reads the identity Git is configured with (`git var`),
  not an author given with `git commit --author`; the CI job checks the authors of the commits themselves. The
  `personal-data: example` marker counts only in test files (under `tests/`, or named `tst_*`).
- Note 2026-12-15 (PR #19 review): cppcheck (`scripts/checks/cppcheck-changed.sh`) and jscpd also run as commit hooks
  since 2026-12-14, when the commit changes C/C++ files (cppcheck: production files outside `tests/`) or C/C++, QML
  and JS files (jscpd: new copied code against HEAD in `src` and `app`). The manual cppcheck command above still
  works.

Run each manual hook with its intended scope:

```bash
production_files=()
while IFS= read -r -d '' file; do
  production_files+=("$file")
done < <(git diff --name-only -z --diff-filter=ACMRT HEAD -- src app tools)
if ((${#production_files[@]})); then
  pre-commit run cppcheck --hook-stage manual --files "${production_files[@]}"
fi
pre-commit run cmake-lint --hook-stage manual --all-files
pre-commit run gitleaks-full --hook-stage manual
pre-commit run trufflehog-history --hook-stage manual
```

Cppcheck receives changed production files only; tests and generated build
trees are excluded. Cmake-lint validates repository configuration files, while
gitleaks and TruffleHog scan Git history independently.

`detect-secrets scan --baseline .secrets.baseline` is a maintenance command: it
updates baseline metadata and must not be used as a read-only verification gate.

### Newly installed this cycle

| Tool | Purpose | Install | Status |
| --- | --- | --- | --- |
| include-what-you-use 0.26 | Detect unused/missing C++ includes | `brew install include-what-you-use` | OK |
| lcov 2.4 + genhtml | Test coverage HTML reports | `brew install lcov` | OK |
| cmake-format 0.6.13 | CMake files formatting | `uv tool install cmakelang` | OK |
| cmake-lint 0.6.13 | CMake files linting | `uv tool install cmakelang` | OK |

### Compiler-provided (no install needed; Apple clang 21)

These are compiler flags on the Apple clang 21 toolchain (`/usr/bin/clang`), not
packages. They are activated via dedicated CMake presets in `CMakePresets.json`.

Note: Homebrew LLVM 22 is also installed but does NOT compile against the Apple
SDK (known LLVM-upstream vs Apple-SDK mismatch). All sanitizer/coverage presets
use Apple clang 21, which fully supports them, plus C++23 (verified: `__cpp_lib_byteswap`,
`__cpp_lib_mdspan`, `__cpp_lib_format`, `__cpp_lib_ranges` all present).

| Preset | Flags | Purpose | Status |
| --- | --- | --- | --- |
| `dev-asan` | `-fsanitize=address,undefined` | ASan + UBSan runtime checks | validated: 100/100 tests pass |
| `dev-tsan` | `-fsanitize=thread` | TSan data-race detection | validated: builds; found 1 real race (see docs/local/RECOVERY_BACKLOG.md) |
| `dev-cov` | `-fprofile-instr-generate -fcoverage-mapping` | Coverage instrumentation | validated: 85.35% lines, report at `build/dev-cov/coverage_html/` |

Rules of thumb (from LLVM docs): ASan + UBSan compose cleanly; TSan is mutually
exclusive with ASan, hence the separate build directory. Never ship
sanitizer/coverage binaries.

### Coverage report

```bash
./scripts/generate-coverage.sh      # builds report under build/dev-cov/coverage_html/
open build/dev-cov/coverage_html/index.html
```

The script runs `ctest --preset dev-cov`, merges profraw via `llvm-profdata`,
exports to lcov via `llvm-cov`, and renders HTML via `genhtml`. Requires the
`dev-cov` preset (configure + build once first).

### Known toolchain limitation

IWYU requires the Homebrew clang toolchain to match the build. Since the build
uses Apple clang, IWYU shows `<array> not found`. Running IWYU would require a
separate build using Homebrew clang, which is blocked on the Apple-SDK issue.

## Linux build container legado (Debian Trixie)

O `scripts/container/Containerfile.debian-build` instala Qt 6.8.x do Debian
Trixie. Esse container nao satisfaz atualmente o preflight Qt 6.11.x e nao deve
ser apresentado como build canonico ate receber o mesmo kit Qt do CI/host.

### Contents

- **Compilers**: g++ 14, clang 14, mingw-w64 (cross to Windows)
- **Build**: cmake 3.31, ninja, make, automake, autoconf, libtool, pkg-config
- **Linters**: clang-tidy, clang-format, cppcheck 2.10
- **Qt 6.8** (inventario legado; `UNSUPPORTED` pelo preflight Qt 6.11.x atual)
- **Tools**: gdb, bison, flex, gawk, lsd, git, sqlite3, curl, network utilities

### Build and run with Apple Container

```bash
container system start                       # one time, start the service
container system kernel set --recommended    # one time, install kata kernel
container build -f scripts/container/Containerfile.debian-build -t ssa-debian-build scripts/container
container run --rm -it -v "$PWD:/work" -w /work ssa-debian-build
```

The Containerfile is also Docker/Podman compatible (`docker build ...`).

### Known limitation: emulation performance on Apple Container

Apple Container 1.0.0 runs Linux containers via a lightweight VM. On Apple
silicon, running an `aarch64` Debian image is **native**, but a full Qt project
build is still slow (observed: ~37 objects compiled in 10+ minutes for the full
build). The environment is correct (configure succeeds, individual files
compile, all tools work), but a from-scratch full build is impractical for
interactive use due to VM overhead.

Practical uses that work well:
- Verifying Linux portability of individual files (`g++ -std=c++20 -c ...`)
- Running linters (cppcheck, clang-tidy) in the Linux environment
- CI on real Linux runners (where the Containerfile is most valuable)

For fast local Linux builds, prefer a native Linux machine or CI rather than
the emulated Apple Container. The OrbStack runtime (already installed) is an
alternative if faster emulation is needed.

## Local Gates

```bash
cmake --preset dev -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qt
cmake --build --preset dev
ctest --preset dev --output-on-failure
cmake --build --preset dev --target all_qmllint
status=0
while IFS= read -r file; do
  bash -o pipefail -c 'qmlformat "$1" | diff -u "$1" -' -- "$file" || status=1
done < <(git ls-files '*.qml')
test "$status" -eq 0
find src app tests -type f \( -name '*.cpp' -o -name '*.h' \) -print0 | \
  xargs -0 /opt/homebrew/opt/llvm/bin/clang-format --dry-run --Werror
SDKROOT="$(xcrun --show-sdk-path)"
PATH="/opt/homebrew/opt/llvm/bin:$PATH" run-clang-tidy -p build/dev -quiet \
  -header-filter="$PWD/(src|app)/.*" \
  -extra-arg=-isysroot -extra-arg="$SDKROOT" \
  "$PWD/(src|app)/.*\\.(cpp|h)$"
gitleaks dir . --redact --exit-code 1 --no-banner
changed_files=()
while IFS= read -r -d '' file; do
  changed_files+=("$file")
done < <(git diff --name-only -z --diff-filter=ACMRT HEAD)
if ((${#changed_files[@]})); then
  detect-secrets-hook --baseline .secrets.baseline "${changed_files[@]}"
  for file in "${changed_files[@]}"; do
    trufflehog filesystem "$file" --results=verified,unknown --fail \
      --fail-on-scan-errors --no-update
  done
fi
trufflehog git file://. --results=verified,unknown --fail \
  --fail-on-scan-errors --no-update
```

## macOS Package Smoke

```bash
mkdir -p dist
ditto -c -k --sequesterRsrc --keepParent \
  build/dev/ssa_consulta_rapida.app \
  dist/ssa_consulta_rapida-macos.zip
QT_QPA_PLATFORM=offscreen \
  build/dev/ssa_consulta_rapida.app/Contents/MacOS/ssa_consulta_rapida \
  --db "$HOME/path/to/ssa-consulta-rapida/data/ssas.db" \
  --screenshot /tmp/ssa-cpp-smoke.png \
  --smoke-exit-ms 1500
```

## CTest layers and areas

Every test has a layer label: `domain`, `query`, `infra`, `application`,
`presentation`, `qml`, `cli`, `platform`, or `benchmark`. Tests may have more
than one label. Obvious area labels are `import`, `search`, `analytics`,
`derivadas`, `sam`, and `prefs`.

Catch2 cases use a `<layer>.` name prefix; existing `ssa_qt_*`, `ssa_qml_*`
and other manually registered names stay unchanged. Benchmark smoke names
still match `-E bench`; use `-LE benchmark` to exclude all benchmark tests.
New Catch2 test files in the mixed executables must be added to the CMakeLists.txt layer list (configure fails otherwise).
Run these commands from the configured build directory (or add `--test-dir`):

```sh
ctest -L infra --output-on-failure
ctest -L presentation --output-on-failure
ctest -LE benchmark --output-on-failure
ctest -R "^infra\." --output-on-failure
```
