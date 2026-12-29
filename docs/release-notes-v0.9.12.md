# Release v0.9.12

## Foco

Esta versao fecha a propagacao dos parametros de execucao de importacao ate
os fluxos de derivadas e SAM, com busy wait SQLite validado na fronteira de
cada operacao. Nenhuma tabela SQLite ou regra de negocio foi alterada.

## Entregas

- O refresh SAM preserva `sqlite_busy_wait_ms` desde as preferencias ate o
  `SamImportRequest` que abre a escrita SQLite.
- O preflight SAM rejeita parametros fora do contrato antes de iniciar o
  processo externo.
- O teste de preferencias de importacao espera o estado terminal antes de
  iniciar o rescan seguinte; a corrida de single-flight deixou de produzir
  falso negativo.
- O fluxo externo continua processando selecoes em blocos de ate 64 arquivos,
  sem rejeitar a selecao completa.

## Limites conhecidos

- `rows_per_chunk` particiona o leitor XLSX externo; o merger de derivadas
  preserva estado por fonte e nao declara chunking de arestas.
- Validacao real em Windows/UNC, handles, PowerShell e packaging externo
  continua pendente.
