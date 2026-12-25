// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Asks before a plugin is installed and explains why one cannot be. */
Item {
    id: root

    /** Whether this window is the one to ask in. */
    property bool active: true

    readonly property var candidate: App.plugins.candidate
    readonly property var failure: App.plugins.failure

    function update(): void {
        // What the dialogs show is kept while they fade out.
        if (active && candidate.name) {
            installPrompt.plugin = candidate;
            installPrompt.open();
        } else if (installPrompt.visible) {
            installPrompt.close();
        }
        if (active && failure.title) {
            failurePrompt.details = failure;
            failurePrompt.open();
        } else if (failurePrompt.visible) {
            failurePrompt.close();
        }
    }

    onCandidateChanged: update()
    onFailureChanged: update()
    Component.onCompleted: update()

    Kirigami.PromptDialog {
        id: installPrompt

        property var plugin: ({})

        title: plugin.update ? i18nc("@title:window", "Update %1", plugin.name ?? "") : i18nc("@title:window", "Install %1", plugin.name ?? "")
        preferredWidth: Kirigami.Units.gridUnit * 26
        standardButtons: Kirigami.Dialog.Cancel
        onClosed: App.plugins.dismiss()
        customFooterActions: Kirigami.Action {
            objectName: "installAction"
            text: installPrompt.plugin.update ? i18nc("@action:button", "Update") : i18nc("@action:button", "Install")
            icon.name: "tabler-check"
            onTriggered: App.plugins.installCandidate()
        }

        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Label {
                Layout.fillWidth: true
                text: installPrompt.plugin.author ? i18nc("version and author of a plugin", "Version %1 by %2", installPrompt.plugin.version, installPrompt.plugin.author) : i18nc("version of a plugin", "Version %1", installPrompt.plugin.version ?? "")
                textFormat: Text.PlainText
                color: Kirigami.Theme.disabledTextColor
                wrapMode: Text.Wrap
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: installPrompt.plugin.description ?? ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            Repeater {
                model: installPrompt.plugin.notes ?? []

                Kirigami.InlineMessage {
                    required property string modelData

                    Layout.fillWidth: true
                    visible: true
                    type: Kirigami.MessageType.Information
                    text: modelData
                }
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: true
                type: Kirigami.MessageType.Warning
                text: i18n("Plugins are programs that can do everything you can, including reading your files. Only install plugins from sources you trust.")
            }
        }
    }

    Kirigami.PromptDialog {
        id: failurePrompt

        property var details: ({})

        title: details.title ?? ""
        subtitle: details.text ?? ""
        standardButtons: Kirigami.Dialog.Close
        onClosed: App.plugins.dismiss()
    }
}
