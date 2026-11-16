import QtQuick
import SsaConsultaRapida

// Rows per page of a search tab, within domain::kMinPageSize and kMaxPageSize. Shared by the
// pager and the Tabela tab of Preferencias.
AppSpinBox {
    id: root

    required property var browse

    from: 10
    to: 500
    stepSize: 5
    modelValue: root.browse.pageSize
    onValueModified: root.browse.pageSize = root.value
}
