// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

/** Shows a picture for the whole deck and lets the user choose another. */
FormCard.FormCard {
    id: root

    required property url picture
    /** What the deck shows without a picture. */
    required property string fallback
    required property string fallbackIcon
    /** Takes the address of a file and returns whether it is a picture. */
    required property var choose
    /** Shown above the picture, if there is no header for it. */
    property string title
    /** Starts the names of the objects inside, for tests. */
    required property string kind

    function apply(file: url): void {
        failure.visible = !root.choose(file);
    }

    FormCard.AbstractFormDelegate {
        background: null
        focusPolicy: Qt.NoFocus

        contentItem: ColumnLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Label {
                visible: root.title.length > 0
                text: root.title
            }
            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.min(Kirigami.Units.gridUnit * 18, parent.width)
                Layout.preferredHeight: width / App.options.screenRatio
                radius: Kirigami.Units.cornerRadius
                color: "black"

                Image {
                    objectName: root.kind + "Preview"
                    anchors.fill: parent
                    source: root.picture
                    sourceSize: Qt.size(Kirigami.Units.gridUnit * 36, 0)
                    fillMode: Image.PreserveAspectCrop
                    autoTransform: true
                    asynchronous: true
                }
                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit
                    visible: root.picture.toString().length === 0

                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignHCenter
                        source: root.fallbackIcon
                        color: "white"
                        isMask: true
                        implicitWidth: Kirigami.Units.iconSizes.medium
                        implicitHeight: implicitWidth
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: root.fallback
                        color: "white"
                        wrapMode: Text.Wrap
                    }
                }
            }

            Kirigami.InlineMessage {
                id: failure

                objectName: root.kind + "Failure"
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                text: i18n("This file is not a picture that Kachel can read.")
                showCloseButton: true
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter

                QQC2.Button {
                    text: i18nc("@action:button", "Choose Picture…")
                    icon.name: "tabler-photo"
                    onClicked: dialog.open()
                }
                QQC2.Button {
                    objectName: root.kind + "Remove"
                    text: i18nc("@action:button", "Remove")
                    icon.name: "tabler-trash"
                    enabled: root.picture.toString().length > 0
                    onClicked: root.apply("")
                }
            }
        }
    }

    Dialogs.FileDialog {
        id: dialog

        title: i18nc("@title:window", "Choose Picture")
        nameFilters: [i18n("Pictures (%1)", "*.png *.jpg *.jpeg *.webp *.svg *.gif *.bmp *.avif *.jxl"), i18n("All files (%1)", "*")]
        onAccepted: root.apply(selectedFile)
    }
}
