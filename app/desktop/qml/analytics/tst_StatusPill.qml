// Qt Quick Test of StatusPill (owner 2026-12-07, general rule): a quick load keeps the last
// message and shows no busy indicator; both appear only after about 1 s of loading.
import QtQuick
import QtQuick.Controls
import QtTest
import SsaConsultaRapida
import "../components" as Components

Item {
    id: scene
    width: 600
    height: 40

    QtObject {
        id: statusStub

        property string message: "Exibindo 1-100 de 500"
        property string error: ""
        property bool loading: false

        signal changed

        function set(newLoading, newMessage) {
            loading = newLoading;
            message = newMessage;
            changed();
        }
    }

    // The status of another search tab.
    QtObject {
        id: otherStatusStub

        property string message: "Exibindo 1-50 de 80"
        property string error: ""
        property bool loading: false

        signal changed
    }

    Components.StatusPill {
        id: pill
        width: scene.width
        status: statusStub
    }

    Component {
        id: pillComponent

        Components.StatusPill {
            width: scene.width
        }
    }

    QtObject {
        id: loadingStub

        property string message: "Consultando dados..."
        property string error: ""
        property bool loading: true

        signal changed
    }

    // An activity that can be canceled, as the main view model reports it.
    QtObject {
        id: activityStub

        property bool canCancelActivity: true
        property bool cancelingActivity: false

        function requestCancelAll() {
        }
    }

    TestCase {
        name: "StatusPill"
        when: windowShown

        function cleanup() {
            otherStatusStub.loading = false;
            otherStatusStub.message = "Exibindo 1-50 de 80";
            otherStatusStub.error = "";
            otherStatusStub.changed();
            statusStub.error = "";
            statusStub.set(false, "Exibindo 1-100 de 500");
            pill.status = statusStub;
        }

        function messageText() {
            return findChild(pill, "statusMessageText").text;
        }

        function test_quick_load_keeps_the_last_message_and_slow_load_shows_it() {
            compare(messageText(), "Exibindo 1-100 de 500");
            statusStub.set(true, "Consultando dados...");
            wait(300);
            compare(messageText(), "Exibindo 1-100 de 500");
            verify(!pill.slowLoading);
            statusStub.set(false, "Exibindo 101-200 de 500");
            compare(messageText(), "Exibindo 101-200 de 500");

            statusStub.set(true, "Consultando dados...");
            tryVerify(() => pill.slowLoading, 3000);
            compare(messageText(), "Consultando dados...");
            statusStub.set(false, "Exibindo 201-300 de 500");
            verify(!pill.slowLoading);
            compare(messageText(), "Exibindo 201-300 de 500");
        }

        // Owner rule 31: one line, and a cut message whole under the mouse. The bar showed the
        // end of a long message, with no tooltip (external review 2026-12-28).
        function test_a_cut_message_shows_its_start_and_is_whole_under_the_mouse() {
            const bar = createTemporaryObject(pillComponent, scene, {
                status: statusStub
            });
            verify(bar !== null);
            bar.height = bar.barHeight;
            const message = findChild(bar, "statusMessageText");
            tryVerify(() => message.width > message.contentWidth);
            mouseMove(message, 20, message.height / 2);
            wait(Theme.toolTipDelayMs + 200);
            verify(!message.ToolTip.visible, "a whole message needs no tooltip");

            const text = "Falha ao gravar o arquivo. ".repeat(20);
            statusStub.set(false, text);
            tryVerify(() => message.width < message.contentWidth);
            compare(message.positionAt(0, message.height / 2), 0);
            mouseMove(message, 24, message.height / 2);
            tryVerify(() => message.ToolTip.visible, 3000);
            compare(message.ToolTip.text, text);
        }

        // Another search tab in front, then a quick load there: the message of that tab stays.
        function test_quick_load_after_a_tab_switch_keeps_the_message_of_that_tab() {
            pill.status = otherStatusStub;
            otherStatusStub.loading = true;
            otherStatusStub.message = "Consultando dados...";
            otherStatusStub.changed();
            compare(messageText(), "Exibindo 1-50 de 80");
            otherStatusStub.loading = false;
            otherStatusStub.message = "Exibindo 1-50 de 80";
            otherStatusStub.changed();
            pill.status = statusStub;
            compare(messageText(), statusStub.message);
        }

        // Review 2026-12-07; fix not asked to the
        // owner: after a slow load, a switch to a tab that is already loading starts its 1 s
        // again: no busy indicator and no loading message before that.
        function test_switch_to_a_loading_tab_waits_its_own_second() {
            statusStub.set(true, "Consultando dados...");
            tryVerify(() => pill.slowLoading, 3000);
            otherStatusStub.loading = true;
            otherStatusStub.message = "Consultando outra aba...";
            pill.status = otherStatusStub;
            verify(!pill.slowLoading);
            compare(messageText(), "");
            tryVerify(() => pill.slowLoading, 3000);
            compare(messageText(), "Consultando outra aba...");

            otherStatusStub.loading = false;
            otherStatusStub.message = "Exibindo 1-50 de 80";
            otherStatusStub.changed();
            statusStub.set(false, "Exibindo 1-100 de 500");
            pill.status = statusStub;
            compare(messageText(), "Exibindo 1-100 de 500");
        }

        // Review 2026-12-07; fix not asked to the
        // owner: a bar created while a load runs shows no message and no busy indicator before
        // 1 s either.
        function test_created_during_a_load_waits_its_second() {
            const created = createTemporaryObject(pillComponent, scene, {
                status: loadingStub
            });
            verify(created !== null);
            const text = findChild(created, "statusMessageText");
            verify(!created.slowLoading);
            compare(text.text, "");
            tryVerify(() => created.slowLoading, 3000);
            compare(text.text, "Consultando dados...");
        }

        // After a slow load finishes, a quick load keeps the settled message without flashing.
        function test_quick_load_after_a_slow_load_keeps_the_settled_message() {
            statusStub.set(true, "Consultando dados...");
            tryVerify(() => pill.slowLoading, 3000);
            statusStub.set(false, "Exibindo 1-100 de 500");
            verify(!pill.slowLoading);
            compare(messageText(), "Exibindo 1-100 de 500");

            statusStub.set(true, "Consultando dados...");
            verify(!pill.slowLoading);
            compare(messageText(), "Exibindo 1-100 de 500");
            wait(250);
            verify(!pill.slowLoading);
            compare(messageText(), "Exibindo 1-100 de 500");
            statusStub.set(false, "Exibindo 101-200 de 500");
            compare(messageText(), "Exibindo 101-200 de 500");
        }

        // P200 (review of 2026-12-23, item 31): "Cancelar" took its text color from Windows (black
        // on a dark theme) and moved the message and the clock 4 px down while it showed.
        function test_cancel_button_takes_the_theme_colors_and_moves_nothing() {
            const bar = createTemporaryObject(pillComponent, scene, {
                status: statusStub
            });
            verify(bar !== null);
            bar.height = bar.barHeight;
            bar.palette.buttonText = "#000000";
            const message = findChild(bar, "statusMessageText");
            const button = findChild(bar, "statusCancelButton");
            const top = item => item.mapToItem(bar, 0, 0).y;
            tryVerify(() => top(message) > 0);
            const messageTop = top(message);
            verify(!button.visible);

            bar.activityController = activityStub;
            tryVerify(() => button.visible && button.height === bar.barHeight - 2 * Theme.spacingSm);
            compare(top(button), Theme.spacingSm);
            compare(top(message), messageTop);
            verify(Qt.colorEqual(button.contentItem.color, Theme.readableText(Theme.panelRaised, Theme.text)), String(button.contentItem.color));
        }
    }
}
