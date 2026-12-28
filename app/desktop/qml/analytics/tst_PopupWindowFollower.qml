// Qt Quick Test of PopupWindowFollower: an open list takes its place again when the window changes
// its size (external review 2026-12-28: the lists of values stayed where the trigger had been).
import QtQuick
import QtQuick.Controls
import QtTest
import "../components" as Components

Item {
    id: scene
    width: 400
    height: 300

    Item {
        id: host
        width: 300
        height: 200
    }

    Popup {
        id: list
        property int placed: 0

        parent: host

        function updatePopupPosition() {
            list.placed += 1;
        }

        Components.PopupWindowFollower {
            popup: list
        }
    }

    TestCase {
        name: "PopupWindowFollower"
        when: windowShown

        function init() {
            failOnWarning(/TypeError/);
            list.placed = 0;
        }

        function test_an_open_list_follows_the_window() {
            host.width += 20;
            wait(20);
            compare(list.placed, 0, "a closed list has no place to take");

            list.open();
            tryVerify(() => list.opened);
            list.placed = 0;
            host.width += 20;
            tryCompare(list, "placed", 1);
            host.height += 20;
            tryCompare(list, "placed", 2);
            list.close();
        }
    }
}
