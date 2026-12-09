// Title of a part of a Preferencias tab that holds more than one part ("Navegador do SAM" and
// "Atualizacao do SAM", "Importar planilhas" and "Padroes globais", the parts of "Analises").
// Owner 2026-12-09: bold, and the next line 50% farther than the lines of the part ("coloque a
// porra do negrito no titulo ... e deixe um espaco 50% maior para a proxima linha").
import QtQuick
import QtQuick.Layouts
import SsaConsultaRapida

SettingsLabel {
    // The gap between the lines of the part this title heads.
    property int lineGap: Theme.cardGap

    font.bold: true
    Layout.bottomMargin: Math.round(lineGap / 2)
}
