import QtQuick.Controls.Basic
import SsaConsultaRapida

// Progress bar of the workflow dialog in the Basic style, the one whose palette colors the
// bar with the theme accent; its own file keeps the Basic import out of the dialog (qmllint 6.12).
ProgressBar {
    from: 0
    to: 100
    palette.dark: Theme.accent
    palette.midlight: Theme.panel
}
