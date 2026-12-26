// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui
import "preferences"

/** How a profile behaves while the deck shows it. Changes apply at once. */
Kirigami.Dialog {
    id: root

    property string profileId
    readonly property var profile: App.profiles.find(profile => profile.id === profileId) ?? null

    function openFor(id: string): void {
        profileId = id;
        // Using a control ends its binding, so each opening starts with what is set.
        carousel.checked = profile.carousel;
        resume.checked = profile.resume;
        pageKeys.checked = profile.pageKeys;
        lastPageKey.checked = profile.lastPageKey;
        isDefault.checked = profile.isDefault;
        ownBrightness.checked = profile.brightness >= 0;
        brightness.value = ownBrightness.checked ? profile.brightness : App.brightness;
        open();
    }

    function apply(): void {
        App.setProfileOptions(profileId, carousel.checked, resume.checked, pageKeys.checked, lastPageKey.checked, ownBrightness.checked ? Math.round(brightness.value) : -1);
    }

    title: i18nc("@title:window", "Options for “%1”", profile?.name ?? "")
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.Close
    padding: 0

    ColumnLayout {
        spacing: 0

        FormCard.FormSwitchDelegate {
            id: isDefault

            objectName: "defaultSwitch"
            text: i18nc("@option:check", "Default profile")
            description: checked ? i18n("The deck starts with this profile, and shows it for apps that have no profile of their own.")
                                 : i18n("The deck starts with the profile you used last.")
            onToggled: App.setDefaultProfile(checked ? root.profileId : "")
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            id: carousel

            objectName: "carouselSwitch"
            text: i18nc("@option:check", "Carousel")
            description: checked ? i18n("“Previous Page” on the first page goes to the last page, and “Next Page” on the last page goes to the first.")
                                 : i18n("“Previous Page” and “Next Page” stop at the first and the last page.")
            onToggled: root.apply()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            id: resume

            objectName: "resumeSwitch"
            text: i18nc("@option:check", "Return to the last used page")
            description: checked ? i18n("When the deck changes back to this profile, it shows the page you left.")
                                 : i18n("When the deck changes to this profile, it shows the first page.")
            onToggled: root.apply()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            id: pageKeys

            objectName: "pageKeysSwitch"
            text: i18nc("@option:check", "Page keys on new pages")
            description: i18n("Adding a page also adds keys to turn the page, in the lower corners.")
            onToggled: root.apply()
        }
        FormCard.FormDelegateSeparator {
            visible: lastPageKey.visible
        }
        FormCard.FormSwitchDelegate {
            id: lastPageKey

            objectName: "lastPageKeySwitch"
            visible: carousel.checked && pageKeys.checked
            text: i18nc("@option:check", "“Next Page” key on the last page")
            description: checked ? i18n("It leads back to the first page.")
                                 : i18n("The last page only gets a key for the previous page.")
            onToggled: root.apply()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            id: ownBrightness

            objectName: "ownBrightnessSwitch"
            text: i18nc("@option:check", "Own brightness")
            description: i18n("The deck changes its brightness while it shows this profile.")
            onToggled: root.apply()
        }
        FormCard.FormSliderDelegate {
            id: brightness

            objectName: "ownBrightnessSlider"
            visible: ownBrightness.checked
            label: i18nc("@label:slider", "Brightness")
            valueText: i18nc("brightness in percent", "%1%", Math.round(value))
            from: 5
            to: 100
            stepSize: 1
            onMoved: root.apply()
        }
        FormCard.FormDelegateSeparator {
            visible: background.visible
        }
        PictureCard {
            id: background

            visible: App.options.hasScreen
            title: i18nc("@title:group", "Picture behind the keys")
            kind: "background"
            picture: root.profile?.background ?? ""
            fallback: i18n("Black")
            fallbackIcon: "tabler-photo"
            choose: file => App.setProfileBackground(root.profileId, file)
        }
    }
}
