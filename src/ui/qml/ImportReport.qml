// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Tells how the import of a profile went and what is left to do. */
Item {
    id: root

    /** Whether this window is the one to tell in. */
    property bool active: true

    readonly property var report: App.importReport

    function update(): void {
        if (active && report.title) {
            // Kept while the dialog fades out.
            prompt.details = report;
            prompt.open();
        } else if (prompt.visible) {
            prompt.close();
        }
    }

    onReportChanged: update()
    Component.onCompleted: update()

    Kirigami.PromptDialog {
        id: prompt

        property var details: ({})

        objectName: "importReport"
        title: details.title ?? ""
        preferredWidth: Kirigami.Units.gridUnit * 26
        standardButtons: Kirigami.Dialog.Close
        onClosed: App.dismissImportReport()

        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Label {
                Layout.fillWidth: true
                text: prompt.details.text ?? ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            Repeater {
                model: prompt.details.notes ?? []

                Kirigami.InlineMessage {
                    required property string modelData

                    Layout.fillWidth: true
                    visible: true
                    type: Kirigami.MessageType.Information
                    text: modelData
                }
            }
        }
    }
}
