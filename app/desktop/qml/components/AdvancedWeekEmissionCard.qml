pragma ComponentBehavior: Bound

import QtQuick

// Emission week filter: the issueWeekStartFilter/issueWeekEndFilter fields of the week model. The
// card itself is AdvancedWeekRangeCard.qml, shared with the execution week card.
AdvancedWeekRangeCard {
    weekPrefix: "issueWeek"
    key: "week_emission"
    label: "Emissão (AnoSemana)"
    labelShort: "Emissão"
}
