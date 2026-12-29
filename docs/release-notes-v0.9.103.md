# Release notes v0.9.103

Tag `v0.9.103`, 2026-11-23. Correcao urgente sobre a 0.9.102 (`docs/release-notes-v0.9.102.md`).

## Correcoes

- Abrir o programa podia falhar ao carregar os dados com "Falha ao confirmar a operacao no banco
  de dados" / "database is locked". Cada abertura fazia
  `BEGIN IMMEDIATE` + `CREATE ... IF NOT EXISTS` (sem efeito) + `COMMIT` no resumo de derivadas;
  no modo de journal do banco esse `COMMIT` espera todas as leituras e, com uma leitura de mais de
  3 s, falhava. Agora `derivedCountSummaryReady` so le o esquema e pula a escrita quando o resumo ja
  existe, antes do lock e de novo depois dele (corrida entre processos).
  O defeito vinha de versoes anteriores. Teste novo `a ready derived count summary needs
  no write while another connection reads` (falha quando a checagem e
  desligada). Commit `5547b87` (o mesmo `3f5039a` da branch `dev`).
- "Carregar outro banco" abre na pasta do banco em uso, nao em Downloads.
