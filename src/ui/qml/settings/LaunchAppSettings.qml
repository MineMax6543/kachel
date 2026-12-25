// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    readonly property string app: settings.app ?? ""
    readonly property var info: app.length > 0 ? Desktop.appInfo(app) : null

    QQC2.Button {
        Kirigami.FormData.label: i18nc("@label:chooser", "App:")
        objectName: "appButton"
        Layout.minimumWidth: Kirigami.Units.gridUnit * 12
        text: root.info?.name ?? i18n("Choose an app")
        icon.name: root.info?.icon ?? "applications-all"
        onClicked: picker.open()
    }

    AppPicker {
        id: picker

        onPicked: appId => root.set("app", appId)
    }
}
