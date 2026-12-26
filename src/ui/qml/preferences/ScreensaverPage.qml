// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

PreferencePage {
    id: root

    readonly property var delays: [0, 1, 2, 5, 10, 15, 30, 60]

    function delayText(minutes: int): string {
        return minutes === 0 ? i18nc("@item:inlistbox", "Never") : i18np("After 1 minute", "After %1 minutes", minutes);
    }

    needsDeck: true

    FormCard.FormHeader {
        title: i18nc("@title:group", "Start")
    }
    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            objectName: "screensaverDelay"
            visible: App.options.hasScreen
            text: i18nc("@label:listbox", "When nobody uses the deck and the computer")
            model: root.delays.map(minutes => root.delayText(minutes))
            currentIndex: root.delays.indexOf(App.options.screensaverMinutes)
            displayText: root.delayText(App.options.screensaverMinutes) // may be any number after editing the file
            onActivated: index => App.options.screensaverMinutes = root.delays[index]
        }
        FormCard.FormDelegateSeparator {
            visible: App.options.hasScreen
        }
        FormCard.FormSwitchDelegate {
            objectName: "screensaverLocked"
            text: i18nc("@option:check", "While the screen is locked")
            description: i18n("Also turns off all keys until you unlock the computer.")
            checked: App.options.screensaverWhenLocked
            onToggled: App.options.screensaverWhenLocked = checked
        }
        FormCard.FormDelegateSeparator {
            visible: App.options.hasScreen
        }
        FormCard.FormButtonDelegate {
            objectName: "screensaverPreview"
            visible: App.options.hasScreen
            text: i18nc("@action:button", "Show for 10 Seconds")
            icon.name: "tabler-player-play"
            enabled: !App.options.asleep
            onClicked: App.options.previewScreensaver()
        }
    }

    FormCard.FormHeader {
        visible: App.options.hasScreen
        title: i18nc("@title:group", "Picture")
    }
    PictureCard {
        visible: App.options.hasScreen
        kind: "screensaverPicture"
        picture: App.options.screensaverPicture
        fallback: i18n("The deck goes dark")
        fallbackIcon: "tabler-moon"
        choose: file => App.options.chooseScreensaverPicture(file)
    }
    FormCard.FormSectionText {
        visible: App.options.hasScreen
        text: i18n("The first key you press only ends the screensaver. Animated pictures stand still.")
    }
}
