# Testes removidos com ordem do dono

`scripts/checks/test_guard.py` (CI, job `test-guard`, e o hook `test-guard` do pre-commit) falha quando um teste ou um
assert de arquivo de teste some: um `TEST_CASE` do Catch2, um slot do QtTest, uma funcao `test_` de QML, ou a contagem
de asserts de um arquivo cai. O teste existente e contrato (`AGENTS.md`, "Regras para agentes delegados"); so o dono
decide remover, renomear ou afrouxar.

Quando o dono ordenar a remocao, acrescente uma linha aqui no mesmo commit, com a data, o nome exato do teste (ou o
caminho do arquivo, quando so caem asserts) e a frase do dono. A guarda aceita o que esta escrito aqui; nada mais.

Limite conhecido: a guarda nao ve um teste afrouxado sem perder assert (um valor esperado trocado); isso continua na
revisao do diff, que le primeiro as linhas removidas.

Nota 2026-12-14 14h (o texto acima fica como registro): a ferramenta agora se chama `trava_remocao_testes`
(`scripts/checks/trava_remocao_testes.py`, job `trava-remocao-testes`, hook `trava-remocao-testes` do pre-commit; ordem
do dono). Desde a mesma data so conta a linha de aprovacao que a propria mudanca acrescenta aqui: uma linha antiga nao
libera uma remocao nova, entao cada remocao tem a sua linha. Ela tambem roda como hook do Claude e bloqueia a edicao que
tira teste ou assert antes de acontecer. Desde 2026-12-15 um erro interno dela no hook tambem bloqueia a edicao de arquivo de teste (dono: "de acordo"); outro arquivo segue liberado.

## Remocoes aprovadas

(nenhuma desde 2026-12-14, quando a guarda entrou)
Nota 2026-12-15 (revisao da PR #19): a frase acima era de antes da primeira remocao aprovada; a primeira e a de
2026-12-14 15h, logo abaixo.

- 2026-12-14 15h: `test_names` e os 40 asserts de `scripts/checks/test_guard.py`. Nao e teste apagado: e a propria
  trava renomeada para `scripts/checks/trava_remocao_testes.py`; o nome antigo comeca com "test_" e por isso contava
  como arquivo de teste do Python. Ordem do dono: as 13h56 escolheu a opcao "trava_remocao_testes" na pergunta "Nome"
  (descricao: pasta, arquivo, job do CI, hook e AGENTS.md mudam de nome; a sessao do SSA renomeia no SSA), e as 14h58
  escreveu "faca o commit imediatamente" (cedilha tirada: doc em ASCII). Logo depois, por volta das 15h, confirmou: "aprovo renomear test_guard para trava_remocao_testes".
