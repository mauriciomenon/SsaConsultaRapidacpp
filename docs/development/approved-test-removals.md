# Testes removidos com ordem do dono

`scripts/checks/test_guard.py` (CI, job `test-guard`, e o hook `test-guard` do pre-commit) falha quando um teste ou um
assert de arquivo de teste some: um `TEST_CASE` do Catch2, um slot do QtTest, uma funcao `test_` de QML, ou a contagem
de asserts de um arquivo cai. O teste existente e contrato (`AGENTS.md`, "Regras para agentes delegados"); so o dono
decide remover, renomear ou afrouxar.

Quando o dono ordenar a remocao, acrescente uma linha aqui no mesmo commit, com a data, o nome exato do teste (ou o
caminho do arquivo, quando so caem asserts) e a frase do dono. A guarda aceita o que esta escrito aqui; nada mais.

Limite conhecido: a guarda nao ve um teste afrouxado sem perder assert (um valor esperado trocado); isso continua na
revisao do diff, que le primeiro as linhas removidas.

## Remocoes aprovadas

(nenhuma desde 2026-12-14, quando a guarda entrou)
