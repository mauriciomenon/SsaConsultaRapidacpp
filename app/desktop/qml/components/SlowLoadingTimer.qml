// Owner 2026-12-07 (general rule): a quick load does not flash its busy indicator. Bind `running`
// to the load: `elapsed` turns true when the load takes more than about 1 s.
import QtQuick
import SsaConsultaRapida

Timer {
    id: root

    property bool elapsed: false

    interval: Theme.slowLoadingDelayMs
    // Only on a start: a single-shot timer sets running to false right after triggered.
    onRunningChanged: {
        if (root.running)
            root.elapsed = false;
    }
    onTriggered: root.elapsed = true
}
