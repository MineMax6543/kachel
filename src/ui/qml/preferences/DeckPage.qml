// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

PreferencePage {
    needsDeck: true

    FormCard.FormHeader {
        title: App.deckNames[App.deckIndex] ?? ""
    }
    FormCard.FormCard {
        FormCard.FormSliderDelegate {
            objectName: "brightnessSlider"
            visible: App.options.hasScreen
            label: i18nc("@label:slider", "Brightness")
            valueText: i18nc("brightness in percent", "%1%", App.brightness)
            from: 5
            to: 100
            stepSize: 1
            value: App.brightness
            onMoved: App.brightness = value
        }
        FormCard.FormDelegateSeparator {
            visible: App.options.hasScreen
        }
        FormCard.FormTextDelegate {
            text: i18nc("@label", "Serial number")
            description: App.options.serial
        }
        FormCard.FormDelegateSeparator {
            visible: firmware.visible
        }
        FormCard.FormTextDelegate {
            id: firmware

            text: i18nc("@label", "Firmware version")
            description: App.options.firmware
            visible: description.length > 0
        }
    }

    FormCard.FormSectionText {
        visible: App.options.hasScreen && (App.profiles.find(profile => profile.id === App.profileId)?.brightness ?? -1) >= 0
        text: i18n("“%1” has its own brightness. This slider changes it while the deck shows that profile.", App.profileName)
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Navigation")
    }
    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            objectName: "navigationSide"
            text: i18nc("@label:listbox", "Keys to go back and to scroll")
            model: [i18nc("@item:inlistbox side of the deck", "Left"), i18nc("@item:inlistbox side of the deck", "Right")]
            currentIndex: App.options.navigationRight ? 1 : 0
            onActivated: index => App.options.navigationRight = index === 1
        }
    }
    FormCard.FormSectionText {
        text: i18n("Deck apps keep the whole column free for them. In folders, only the key that leads back moves. It changes places with the key in the other corner.")
    }

    FormCard.FormHeader {
        visible: App.options.hasScreen
        title: i18nc("@title:group", "Picture While Kachel Is Not Running")
    }
    PictureCard {
        visible: App.options.hasScreen
        kind: "exitPicture"
        picture: App.options.exitPicture
        fallback: i18n("Logo of the deck")
        fallbackIcon: "tabler-photo"
        choose: file => App.options.chooseExitPicture(file)
    }
    FormCard.FormSectionText {
        visible: App.options.hasScreen
        text: i18n("Kachel leaves this picture on the deck when it quits. After the deck was without power, it shows its own logo until Kachel starts. That logo is part of the deck, and Kachel does not change it.")
    }
}
