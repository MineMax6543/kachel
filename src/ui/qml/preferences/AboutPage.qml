// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

PreferencePage {
    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.gridUnit

        FormCard.AbstractFormDelegate {
            background: null
            focusPolicy: Qt.NoFocus

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing * 2

                Kirigami.Icon {
                    source: "qrc:/kachel.svg"
                    fallback: "kachel"
                    implicitWidth: Kirigami.Units.iconSizes.huge
                    implicitHeight: implicitWidth
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Kirigami.Heading {
                        text: i18nc("@title", "Kachel")
                    }
                    QQC2.Label {
                        text: i18n("Deck controller for KDE Plasma")
                    }
                    QQC2.Label {
                        text: i18n("Version %1", Qt.application.version)
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            text: i18nc("@label", "License")
            description: i18n("GNU General Public License, version 3 or later")
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            text: i18nc("@label", "Icons")
            description: i18n("Tabler Icons by Paweł Kuna, MIT license")
        }
    }
    FormCard.FormSectionText {
        text: i18n("Kachel is not made or supported by Elgato. Stream Deck is a trademark of Corsair Memory, Inc.")
    }
}
