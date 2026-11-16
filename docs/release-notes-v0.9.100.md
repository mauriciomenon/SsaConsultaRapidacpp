# Release notes v0.9.100

Tag `v0.9.100`, 2026-11-16. Mesmas entregas da 0.9.99 (`docs/release-notes-v0.9.99.md`) com uma
correcao de build: o release da tag `v0.9.99` parou no macOS Intel (`'from_chars' is
unavailable: introduced in macOS 26.0`, run 43843349677) e nao foi publicado; os outros 6
pacotes do CI tinham passado.

## Correcao

- `SsaImportPolicy::parseDouble` substitui `std::from_chars` com `double` em
  `SsaEventRecords.cpp` (numero da SSA do relatorio hierarquico) e `SsaSpreadsheetMapper.cpp`
  (numero inteiro gravado como decimal numa celula). Le o texto inteiro com o locale classico (o
  Qt aplica o locale do usuario no Unix), com as regras de entrada do `from_chars`: sem `+` nem
  espaco no inicio, `inf` e `nan`, sem hexadecimal (o MSVC aceitaria `0x10`).
- Teste novo `parseDouble reads a whole decimal number like from_chars, on every macOS`.

## Validacao local

- Windows (MSVC): o teste novo e os de eventos hierarquicos e celulas passam.
- Debian (WSL): labels `import` e `domain` 197/197.
- O build macOS Intel so roda no `release.yml`; o resultado fica no run da tag `v0.9.100`.
  Resultado (run 43855098381): os 8 jobs verdes (macOS arm64 e x86_64, Windows amd64 e arm64,
  Debian amd64 e arm64, publish); release publicado em
  https://github.com/mauriciomenon/SsaConsultaRapidacpp/releases/tag/v0.9.100 com 10 pacotes e
  `SHA256SUMS`.
- Pacotes locais 0.9.100 em `90aaa97`: Windows 439/439 testes Release; Debian (WSL) 448/448.
- Pacotes locais 0.9.99 em `6ec504b` (Windows 438/438, Debian 447/447) tem o mesmo codigo
  da 0.9.100 nesses sistemas, exceto o leitor de numero decimal.
