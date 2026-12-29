# Release notes v0.9.15

## Entregas

- Dialogo de importacao/rescan termina corretamente, resume em linguagem
  humana e lista arquivo e motivo sem duplicar o log tecnico.
- Grafo de derivadas centra o conjunto e evita arestas atravessando nos.
- Smoke macOS padrao e offscreen, fail-closed e protegido por watchdog.
- Versao GUI/CLI atualizada para 0.9.15.

## Limites

- Windows/UNC/SMB, PowerShell e packaging nao-macOS continuam externos.
- Profiling valido do prefetch continua bloqueado.
- A troca acidental de tema pelo seletor circular nao foi alterada nesta
  release; `ssa-dark` continua disponivel em Preferencias.
- Tag `v0.9.15` e `master` foram confirmados no SHA `0d56421` em GitLab e
  Bitbucket. GitLab CI nao iniciou por `ci_quota_exceeded`.
