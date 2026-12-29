# Testes removidos

`scripts/checks/trava_remocao_testes.py` (CI e pre-commit) falha quando um teste ou um assert de arquivo de teste some.
Uma remocao aprovada ganha uma linha aqui no mesmo commit, com a data, o nome exato do teste (ou o caminho do arquivo,
quando so caem asserts) e o motivo. So conta a linha que a propria mudanca acrescenta.

## Remocoes aprovadas

- 2026-12-14 15h: `test_names` e os 40 asserts de `scripts/checks/test_guard.py`. Nao e teste apagado: e a propria
  trava renomeada para `scripts/checks/trava_remocao_testes.py`; o nome antigo comeca com "test_" e por isso contava
  como arquivo de teste do Python.
- 2026-12-17 16h0x: o TEST_CASE `derivadas import deactivates sheet edges absent from the next import`
  (`tests/integration/DerivadasImportTests.cpp`) e os seus 4 asserts. Ele fixava que uma carga de relacoes desliga as
  relacoes de planilha que nao vieram nela, o que e um defeito: um relatorio parcial nao traz todas as relacoes.
  Fica no lugar o TEST_CASE `derivadas import keeps sheet edges absent from a later import`.
