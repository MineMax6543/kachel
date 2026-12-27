# SPDX-License-Identifier: GPL-3.0-or-later
add_subdirectory(bridge)

add_library(kacheldevice STATIC
    device/deckdevice.h
    $<IF:$<BOOL:${KACHEL_LINUX_DESKTOP}>,device/devicemonitor.cpp,portable/devicemonitor.cpp> device/devicemonitor.h
    device/fakedevice.cpp device/fakedevice.h
    device/hidrawdevice.cpp device/hidrawdevice.h
)
target_include_directories(kacheldevice PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kacheldevice PUBLIC kachelbridge Qt6::Core Qt6::Gui PRIVATE $<$<BOOL:${KACHEL_LINUX_DESKTOP}>:PkgConfig::Udev>)

add_library(kachelcore STATIC
    core/actionbackend.h
    core/actiondefinition.h
    core/actionregistry.cpp core/actionregistry.h
    core/convert.cpp core/convert.h
    core/coreactions.h
    core/deckcontroller.cpp core/deckcontroller.h
    core/deckmanager.cpp core/deckmanager.h
    core/dialstrip.cpp core/dialstrip.h
    core/iconlibrary.cpp core/iconlibrary.h
    core/imageloader.cpp core/imageloader.h
    core/keyrenderer.cpp core/keyrenderer.h
    core/profile.cpp core/profile.h
    core/profilestore.cpp core/profilestore.h
)
# glib's headers use "signals" as a name; QT_NO_KEYWORDS already keeps Qt out of the way.
# The icon loader of KDE looks here, too, so the names work like those of theme icons.
file(GLOB icon_files CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/data/icons/*.svg)
qt_add_resources(kachelcore icons PREFIX /icons/hicolor/scalable/actions BASE ${PROJECT_SOURCE_DIR}/data/icons FILES ${icon_files})
target_link_libraries(kachelcore PUBLIC kacheldevice PRIVATE KF6::I18n KF6::IconThemes Qt6::DBus $<$<BOOL:${KACHEL_LINUX_DESKTOP}>:PkgConfig::Librsvg>)

add_library(kachelactions STATIC
    actions/deckactions.cpp actions/deckactions.h
    actions/multiactions.cpp actions/multiactions.h
)
target_link_libraries(kachelactions PUBLIC kachelcore PRIVATE KF6::I18n)

add_library(kachelimport STATIC
    import/elgatoprofile.cpp import/elgatoprofile.h
)
target_link_libraries(kachelimport PUBLIC kachelcore)

add_library(kachelpluginhost STATIC
    pluginhost/pluginbackend.cpp pluginhost/pluginbackend.h
    pluginhost/pluginhost.cpp pluginhost/pluginhost.h
    pluginhost/plugininstaller.cpp pluginhost/plugininstaller.h
    pluginhost/pluginmanifest.cpp pluginhost/pluginmanifest.h
    pluginhost/pluginprotocol.cpp pluginhost/pluginprotocol.h
)
target_link_libraries(kachelpluginhost PUBLIC kachelcore PRIVATE kachelimport KF6::I18n)

# HTML plugins run in this program, so that the app itself needs no browser in the background.
add_executable(kachel-webplugin webplugin/main.cpp)
target_link_libraries(kachel-webplugin PRIVATE Qt6::WebEngineCore)
if(APPLE)
    set_target_properties(kachel-webplugin PROPERTIES MACOSX_BUNDLE FALSE)
    install(TARGETS kachel-webplugin DESTINATION ${KDE_INSTALL_BUNDLEDIR}/kachel.app/Contents/MacOS)
elseif(WIN32)
    install(TARGETS kachel-webplugin DESTINATION ${KDE_INSTALL_BINDIR})
else()
    install(TARGETS kachel-webplugin DESTINATION ${KDE_INSTALL_LIBEXECDIR})
endif()

add_library(kachelkde STATIC
    kde/deckapp.cpp kde/deckapp.h
    kde/desktopactions.cpp kde/desktopactions.h
    kde/desktoplink.cpp kde/desktoplink.h
    kde/gnomelink.cpp kde/gnomelink.h
    kde/installedapps.cpp kde/installedapps.h
    kde/keyart.cpp kde/keyart.h
    kde/kwinscript.cpp kde/kwinscript.h
    kde/mediaactions.cpp kde/mediaactions.h
    kde/mixerapp.cpp kde/mixerapp.h
    kde/plasma.cpp kde/plasma.h
    kde/soundactions.cpp kde/soundactions.h
    kde/timeractions.cpp kde/timeractions.h
    kde/windowlist.cpp kde/windowlist.h
    kde/windowsapp.cpp kde/windowsapp.h
    kde/audiomixer.h kde/autostart.h kde/keysender.h kde/mediaplayers.h
)
target_link_libraries(kachelkde PUBLIC kachelcore KF6::Service Qt6::DBus PRIVATE KF6::ConfigCore KF6::CoreAddons KF6::I18n KF6::KIOGui Qt6::Multimedia Qt6::Network Qt6::Qml)
if(KACHEL_LINUX_DESKTOP)
    target_sources(kachelkde PRIVATE
        kde/autostart.cpp kde/keysender.cpp
        kde/activewindow.cpp kde/activewindow.h
        kde/idlewatch.cpp kde/idlewatch.h
        kde/mediaplayers.cpp
        kde/programs.cpp kde/programs.h
        kde/pulsemixer.cpp kde/pulsemixer.h
        kde/systemactions.cpp kde/systemactions.h
        kde/taskmanager.cpp kde/taskmanager.h
        kde/x11keyboard.cpp kde/x11keyboard.h
        kde/x11link.cpp kde/x11link.h
    )
    target_link_libraries(kachelkde PRIVATE KF6::PulseAudioQt KSysGuard::Formatter KSysGuard::ProcessCore KSysGuard::Sensors PkgConfig::Xcb PkgConfig::Xkbcommon Qt6::WaylandClient)
    # Written in C and not by us
    qt_generate_wayland_protocol_client_sources(kachelkde PRIVATE_CODE FILES ${WaylandProtocols_DATADIR}/staging/ext-idle-notify/ext-idle-notify-v1.xml)
else()
    target_sources(kachelkde PRIVATE
        portable/autostart.cpp
        portable/mediaplayers.cpp
        portable/presence.cpp portable/presence.h
        portable/systemapps.h
        portable/systemmixer.cpp portable/systemmixer.h
    )
    if(WIN32)
        target_sources(kachelkde PRIVATE portable/keysender_win.cpp portable/presence_win.cpp portable/systemapps_win.cpp portable/systemmixer_win.cpp)
        target_link_libraries(kachelkde PRIVATE wtsapi32)
    elseif(APPLE)
        target_sources(kachelkde PRIVATE
            portable/keysender_mac.cpp
            portable/mediaplayers_mac.mm
            portable/presence_mac.mm
            portable/systemapps_mac.cpp
            portable/systemmixer_mac.cpp
        )
        set_source_files_properties(portable/mediaplayers_mac.mm portable/presence_mac.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
        target_link_libraries(kachelkde PRIVATE Qt6::Widgets "-framework AppKit" "-framework ApplicationServices" "-framework AudioToolbox" "-framework Carbon" "-framework CoreAudio")
    else()
        target_sources(kachelkde PRIVATE portable/keysender.cpp portable/systemapps.cpp)
    endif()
endif()

set(qml_files
    ui/qml/ActionList.qml
    ui/qml/AppPicker.qml
    ui/qml/DeckAppTag.qml
    ui/qml/DeckCell.qml
    ui/qml/DeckGrid.qml
    ui/qml/DeckHeader.qml
    ui/qml/DragItem.qml
    ui/qml/DropFiles.qml
    ui/qml/EditorView.qml
    ui/qml/HeaderButton.qml
    ui/qml/IconButton.qml
    ui/qml/IconLibraryDialog.qml
    ui/qml/ImportReport.qml
    ui/qml/InstallPrompts.qml
    ui/qml/KeyInspector.qml
    ui/qml/Main.qml
    ui/qml/PageBar.qml
    ui/qml/PickerDialog.qml
    ui/qml/PillButton.qml
    ui/qml/PluginPages.qml
    ui/qml/ProfileAppsDialog.qml
    ui/qml/ProfileDialogs.qml
    ui/qml/ProfileOptionsDialog.qml
    ui/qml/ScreenDeck.qml
    ui/qml/ScreenKey.qml
    ui/qml/SettingsWindow.qml
    ui/qml/SliderRow.qml
    ui/qml/StepsView.qml
    ui/qml/TitleStylePopup.qml
    ui/qml/preferences/AboutPage.qml
    ui/qml/preferences/DeckPage.qml
    ui/qml/preferences/GeneralPage.qml
    ui/qml/preferences/PictureCard.qml
    ui/qml/preferences/PluginsPage.qml
    ui/qml/preferences/PreferencePage.qml
    ui/qml/preferences/ProfilesPage.qml
    ui/qml/preferences/ScreensaverPage.qml
    ui/qml/settings/ActivitySettings.qml
    ui/qml/settings/BrightnessSettings.qml
    ui/qml/settings/ChoiceBox.qml
    ui/qml/settings/CommandSettings.qml
    ui/qml/settings/DelaySettings.qml
    ui/qml/settings/GoToPageSettings.qml
    ui/qml/settings/HotkeySettings.qml
    ui/qml/settings/HotkeySwitchSettings.qml
    ui/qml/settings/KdeShortcutSettings.qml
    ui/qml/settings/KeyRecorder.qml
    ui/qml/settings/LaunchAppSettings.qml
    ui/qml/settings/MediaSettings.qml
    ui/qml/settings/NowPlayingSettings.qml
    ui/qml/settings/OpenFileSettings.qml
    ui/qml/settings/PermissionHint.qml
    ui/qml/settings/SettingsForm.qml
    ui/qml/settings/SoundSettings.qml
    ui/qml/settings/StepsSettings.qml
    ui/qml/settings/SwitchProfileSettings.qml
    ui/qml/settings/TargetForm.qml
    ui/qml/settings/TextSettings.qml
    ui/qml/settings/TimerSettings.qml
    ui/qml/settings/VirtualDesktopSettings.qml
    ui/qml/settings/VolumeSettings.qml
    ui/qml/settings/WebsiteSettings.qml
)
if(KACHEL_LINUX_DESKTOP)
    list(APPEND qml_files ui/qml/settings/SensorSettings.qml)
    set(sensor_model ui/sensormodel.cpp ui/sensormodel.h)
endif()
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
        ui/iconmodel.cpp ui/iconmodel.h
        ui/appmodel.cpp ui/appmodel.h
        ui/deckoptions.cpp ui/deckoptions.h
        ui/desktop.cpp ui/desktop.h
        ui/keyeditor.cpp ui/keyeditor.h
        ui/keygridmodel.cpp ui/keygridmodel.h
        ui/keyimage.cpp ui/keyimage.h
        ui/pluginpanel.cpp ui/pluginpanel.h
        ${sensor_model}
)
target_include_directories(kachelui PUBLIC ui)
target_link_libraries(kachelui PUBLIC kachelcore kachelimport kachelkde kachelpluginhost Qt6::Quick PRIVATE KF6::ConfigCore KF6::I18n $<$<BOOL:${KACHEL_LINUX_DESKTOP}>:KSysGuard::Sensors>)

configure_file(app/version.h.in version.h)
file(CREATE_LINK ${PROJECT_SOURCE_DIR}/data/iconpacks ${CMAKE_CURRENT_BINARY_DIR}/iconpacks COPY_ON_ERROR SYMBOLIC)
add_executable(kachel
    app/main.cpp
    app/mainwindow.cpp app/mainwindow.h
    app/screendeck.cpp app/screendeck.h
)
if(KACHEL_LINUX_DESKTOP)
    target_sources(kachel PRIVATE app/desktopcolors.cpp app/desktopcolors.h)
    target_link_libraries(kachel PRIVATE LayerShellQt::Interface PkgConfig::Wayland)
else()
    target_sources(kachel PRIVATE portable/singleinstance.cpp portable/singleinstance.h)
endif()
if(WIN32)
    target_sources(kachel PRIVATE ${PROJECT_SOURCE_DIR}/data/kachel.rc)
elseif(APPLE)
    target_sources(kachel PRIVATE ${PROJECT_SOURCE_DIR}/data/kachel.icns)
    set_source_files_properties(${PROJECT_SOURCE_DIR}/data/kachel.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
qt_add_resources(kachel app PREFIX / BASE ../data FILES ../data/kachel.svg)
target_include_directories(kachel PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(kachel PRIVATE
    kachelactions
    kachelui
    kacheluiplugin
    KF6::ColorScheme
    KF6::ConfigCore
    KF6::ConfigWidgets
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
    Qt6::Network
)
set_target_properties(kachel PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME Kachel
    MACOSX_BUNDLE_ICON_FILE kachel.icns
    MACOSX_BUNDLE_GUI_IDENTIFIER org.kachel.kachel
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
)
install(TARGETS kachel ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
