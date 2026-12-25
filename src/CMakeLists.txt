# SPDX-License-Identifier: GPL-3.0-or-later
add_library(kacheldevice STATIC
    device/deckdevice.h
    device/deckprotocol.cpp device/deckprotocol.h
    device/devicemonitor.cpp device/devicemonitor.h
    device/fakedevice.cpp device/fakedevice.h
    device/hidrawdevice.cpp device/hidrawdevice.h
)
target_include_directories(kacheldevice PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kacheldevice PUBLIC Qt6::Core Qt6::Gui PRIVATE PkgConfig::Udev)

add_library(kachelcore STATIC
    core/actionbackend.h
    core/actiondefinition.h
    core/actionregistry.cpp core/actionregistry.h
    core/coreactions.h
    core/deckcontroller.cpp core/deckcontroller.h
    core/deckmanager.cpp core/deckmanager.h
    core/imageloader.cpp core/imageloader.h
    core/keyrenderer.cpp core/keyrenderer.h
    core/profile.cpp core/profile.h
    core/profilestore.cpp core/profilestore.h
)
# glib's headers use "signals" as a name; QT_NO_KEYWORDS already keeps Qt out of the way.
target_link_libraries(kachelcore PUBLIC kacheldevice PRIVATE KF6::I18n KF6::IconThemes Qt6::DBus PkgConfig::Librsvg)

add_library(kachelactions STATIC
    actions/deckactions.cpp actions/deckactions.h
)
target_link_libraries(kachelactions PUBLIC kachelcore PRIVATE KF6::I18n)

add_library(kachelimport STATIC
    import/elgatoprofile.cpp import/elgatoprofile.h
    import/ziparchive.cpp import/ziparchive.h
)
target_link_libraries(kachelimport PUBLIC kachelcore PRIVATE PkgConfig::LibArchive)

add_library(kachelpluginhost STATIC
    pluginhost/pluginbackend.cpp pluginhost/pluginbackend.h
    pluginhost/pluginhost.cpp pluginhost/pluginhost.h
    pluginhost/plugininstaller.cpp pluginhost/plugininstaller.h
    pluginhost/pluginlog.cpp pluginhost/pluginlog.h
    pluginhost/pluginmanifest.cpp pluginhost/pluginmanifest.h
    pluginhost/pluginprocess.cpp pluginhost/pluginprocess.h
    pluginhost/pluginprotocol.cpp pluginhost/pluginprotocol.h
    pluginhost/pluginserver.cpp pluginhost/pluginserver.h
)
target_link_libraries(kachelpluginhost PUBLIC kachelcore kachelimport Qt6::Network Qt6::WebSockets PRIVATE KF6::I18n)

# HTML plugins run in this program, so that the app itself needs no browser in the background.
add_executable(kachel-webplugin webplugin/main.cpp)
target_link_libraries(kachel-webplugin PRIVATE Qt6::WebEngineCore)
install(TARGETS kachel-webplugin DESTINATION ${KDE_INSTALL_LIBEXECDIR})

add_library(kachelkde STATIC
    kde/activewindow.cpp kde/activewindow.h
    kde/desktopactions.cpp kde/desktopactions.h
    kde/installedapps.cpp kde/installedapps.h
    kde/audiomixer.h
    kde/autostart.cpp kde/autostart.h
    kde/keysender.cpp kde/keysender.h
    kde/mediaactions.cpp kde/mediaactions.h
    kde/mediaplayers.cpp kde/mediaplayers.h
    kde/plasma.cpp kde/plasma.h
    kde/pulsemixer.cpp kde/pulsemixer.h
    kde/systemactions.cpp kde/systemactions.h
)
target_link_libraries(kachelkde PUBLIC kachelcore Qt6::DBus PRIVATE KF6::ConfigCore KF6::CoreAddons KF6::I18n KF6::KIOGui KF6::PulseAudioQt KF6::Service KSysGuard::Formatter KSysGuard::Sensors PkgConfig::Xkbcommon Qt6::Network)

set(qml_files
    ui/qml/ActionList.qml
    ui/qml/AppPicker.qml
    ui/qml/DeckGrid.qml
    ui/qml/DeckHeader.qml
    ui/qml/DragItem.qml
    ui/qml/EditorView.qml
    ui/qml/IconButton.qml
    ui/qml/ImportReport.qml
    ui/qml/InstallPrompts.qml
    ui/qml/KeyInspector.qml
    ui/qml/Main.qml
    ui/qml/PageBar.qml
    ui/qml/PickerDialog.qml
    ui/qml/PluginPages.qml
    ui/qml/PluginsDialog.qml
    ui/qml/ProfileAppsDialog.qml
    ui/qml/settings/ActivitySettings.qml
    ui/qml/settings/BrightnessSettings.qml
    ui/qml/settings/ChoiceBox.qml
    ui/qml/settings/CommandSettings.qml
    ui/qml/settings/HotkeySettings.qml
    ui/qml/settings/KdeShortcutSettings.qml
    ui/qml/settings/LaunchAppSettings.qml
    ui/qml/settings/MediaSettings.qml
    ui/qml/settings/NowPlayingSettings.qml
    ui/qml/settings/OpenFileSettings.qml
    ui/qml/settings/PermissionHint.qml
    ui/qml/settings/SensorSettings.qml
    ui/qml/settings/SettingsForm.qml
    ui/qml/settings/SwitchProfileSettings.qml
    ui/qml/settings/TargetForm.qml
    ui/qml/settings/TextSettings.qml
    ui/qml/settings/VirtualDesktopSettings.qml
    ui/qml/settings/VolumeSettings.qml
    ui/qml/settings/WebsiteSettings.qml
)
foreach(file IN LISTS qml_files)
    string(REPLACE "ui/qml/" "" alias ${file})
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${alias})
endforeach()
qt_add_qml_module(kachelui
    STATIC
    URI org.kachel.ui
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/org/kachel/ui
    QML_FILES ${qml_files}
    SOURCES
        ui/actionlistmodel.cpp ui/actionlistmodel.h
        ui/app.cpp ui/app.h
        ui/appmodel.cpp ui/appmodel.h
        ui/desktop.cpp ui/desktop.h
        ui/keyeditor.cpp ui/keyeditor.h
        ui/keygridmodel.cpp ui/keygridmodel.h
        ui/keyimage.cpp ui/keyimage.h
        ui/pluginpanel.cpp ui/pluginpanel.h
        ui/sensormodel.cpp ui/sensormodel.h
)
target_include_directories(kachelui PUBLIC ui)
target_link_libraries(kachelui PUBLIC kachelcore kachelimport kachelkde kachelpluginhost Qt6::Quick PRIVATE KF6::I18n KSysGuard::Sensors)

configure_file(app/version.h.in version.h)
add_executable(kachel
    app/main.cpp
    app/mainwindow.cpp app/mainwindow.h
)
qt_add_resources(kachel app PREFIX / BASE ../data FILES ../data/kachel.svg)
target_include_directories(kachel PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(kachel PRIVATE
    kachelactions
    kachelui
    kacheluiplugin
    KF6::CoreAddons
    KF6::Crash
    KF6::DBusAddons
    KF6::I18n
    KF6::I18nQml
    KF6::IconThemes
    KF6::StatusNotifierItem
    KF6::WindowSystem
    Qt6::QuickControls2
    Qt6::WebEngineQuick
    Qt6::Widgets
)
install(TARGETS kachel ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
