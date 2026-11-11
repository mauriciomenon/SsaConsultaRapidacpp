# P102 - Linha do tempo por SSA (aba nova em Detalhes)

Status: PLANO, aguardando aprovacao do dono. Nenhum codigo escrito.
Atualizado 2026-11-09: aprovado e IMPLEMENTADO. Regra final do dono: evento novo so com
transicao de estado; o agrupamento ignora os tempos que correm E o campo do rotulo (ex.
"Reprogramacao #1" x "Reschedule #1" com o mesmo estado sao uma linha so), por tipo e ordem do
evento. Codigo: `src/domain/SsaTimeline.*`, `src/ports/ISsaTimelinePort.h`,
`src/infra/sqlite/SqliteSsaTimelinePort.*`, `src/presentation/SsaTimelineViewModel.*`,
`app/desktop/qml/components/SsaTimelineView.qml`, aba em `DetailsPanel.qml`.

## Decisoes do dono (2026-11-09)

- Lugar: aba nova no painel de Detalhes.
- Eventos repetidos (parcial aberta e depois fechada): mostrar AS DUAS versoes, na ordem do tempo.
  Varias execucoes parciais sao normais e todas aparecem.

## O que os dados mostram (banco operacional, leitura, 2026-11-09)

| tipo | linhas gravadas | eventos (tipo + ordem + rotulo) | versoes com sentido (sem os tempos que correm) |
| --- | --- | --- | --- |
| desvios | 58.340 | 16.833 | 21.757 |
| reprogramacoes | 13.020 | 12.706 | 13.020 |
| parciais | 12.046 | 1.128 | 1.276 |
| esperas | 36 | 26 | 26 |

Por que ha tantas linhas: cada planilha diaria regrava o evento, e o relatorio traz
`tempo_total` e `tempo_disponivel` calculados no dia do relatorio. Exemplo, SSA 202505410,
Parcial #14: 12 linhas gravadas entre 10/07 e 04/11; 11 sao a parcial ABERTA (`ate` =
09/07/2029, desde + 3 anos) e so mudam nos tempos; 1 e a parcial FECHADA (`ate` = 28/08/2026).

## Proposta de exibicao

Uma lista vertical, mais antigo em cima, juntando:

1. Faixas de situacao (`ssa_situacao_observations`): "SPG de 28/07 a 03/08", com a data da
   primeira e da ultima planilha que viu cada estado. Volta a um estado anterior (A > B > A)
   aparece como faixa nova.
2. Eventos (`ssa_event_records`): parciais, desvios, reprogramacoes, esperas, cada um na data
   `desde` do proprio evento.
   - Versoes que so diferem nos tempos que correm (`tempo_total`, `tempo_disponivel`,
     `tempo_excedido`) viram UMA linha com "visto de 10/07 a 06/08". Nada e apagado do banco;
     o agrupamento e so na leitura.
   - Versoes com sentido diferente (aberta x fechada) aparecem as duas, cada uma com o periodo
     em que foi vista: "Parcial #14 aberta (visto 10/07 a 06/08)" e logo abaixo "Parcial #14
     fechada em 28/08 (visto 04/11)".
3. Aviso fixo no rodape: datas vem das planilhas diarias; um dia sem planilha nao tem
   observacao (ex. 202210363 sem planilha de 08/2022 a 07/2025).

## Camadas (sem SQL na GUI)

- `src/ports`: `ISsaTimelinePort::timeline(numeroSsa, stopToken)` devolve faixas + eventos.
- `src/domain`: agrupamento das versoes (remove os 3 campos de tempo, compara o resto) e a
  ordem temporal; testado em Catch2 com as 12 versoes reais da Parcial #14 como fixture.
- `src/infra/sqlite`: duas consultas por SSA (indices ja existem pela chave primaria).
- `src/presentation`: `DetailsTimelineModel` (lista para QML), carregado so quando a aba abre.
- `app/desktop/qml`: aba "Linha do tempo" no painel de Detalhes, mesmo estilo das outras abas.

## D1 (decisao antiga do P62), explicado

D1 perguntava o que fazer com eventos gravados repetidos (a mesma reprogramacao 3 vezes com
rotulos "#1", "final", "Final reschedule"; a mesma parcial regravada a cada planilha). Opcao A:
manter a gravacao como esta (igual ao Python) e tratar na leitura. Opcao B: mudar a gravacao.
Este plano segue a opcao A: o banco nao muda, a aba agrupa na leitura. Os rotulos diferentes da
mesma reprogramacao continuam aparecendo como linhas separadas.

## Testes previstos

- Domain: as 12 versoes da Parcial #14 viram 2 linhas (aberta e fechada) na ordem certa.
- Domain: tres parciais abertas e fechadas intercaladas mantem a ordem por `desde`.
- Infra: banco temporario com faixas A > B > A e eventos devolve tudo ordenado.
- QML: a aba abre, mostra as linhas e nao carrega nada enquanto esta fechada.
