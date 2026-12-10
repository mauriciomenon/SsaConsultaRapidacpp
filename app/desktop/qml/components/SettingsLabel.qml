// Name of an option in the Preferencias tabs, in the letter of the check box texts beside it.
// Owner 2026-12-09: no bold names ("qual a necessidade disso para tema densidade etc?") and no
// bigger letter than the rest of the tab. It replaced a bold copy of 13 px in five tabs.
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

Label {
    color: Theme.text
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody
    font.bold: false
}
