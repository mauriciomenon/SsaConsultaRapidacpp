pragma ComponentBehavior: Bound

import QtQuick

// Execution week filter: the executionWeekStartFilter/executionWeekEndFilter fields of the week
// model. The card itself is AdvancedWeekRangeCard.qml, shared with the emission week card.
AdvancedWeekRangeCard {
    weekPrefix: "executionWeek"
    key: "week_execution"
    label: "Execução (AnoSemana)"
    labelShort: "Execução"
}
