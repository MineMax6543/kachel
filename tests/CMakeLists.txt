# SPDX-License-Identifier: GPL-3.0-or-later
# The tests neither read nor write the settings of whoever runs them, and always look the same.
set(test_config ${CMAKE_CURRENT_BINARY_DIR}/config)
set(test_colors "")
if(EXISTS /usr/share/color-schemes/BreezeDark.colors)
    file(READ /usr/share/color-schemes/BreezeDark.colors test_colors)
endif()
file(WRITE ${test_config}/kdeglobals "${test_colors}\n[Icons]\nTheme=breeze-dark\n")
set(test_environment
    "XDG_CONFIG_HOME=set:${test_config}"
    "XDG_DATA_HOME=set:${CMAKE_CURRENT_BINARY_DIR}/data"
    "XDG_CACHE_HOME=set:${CMAKE_CURRENT_BINARY_DIR}/cache"
    "XDG_STATE_HOME=set:${CMAKE_CURRENT_BINARY_DIR}/state"
    "QT_QPA_PLATFORM=set:offscreen"
    "XDG_CURRENT_DESKTOP=set:KDE"
)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND test_environment "DBUS_SESSION_BUS_ADDRESS=set:disabled:") # as in the app
endif()
if(WIN32)
    list(APPEND test_environment "QT_QPA_FONTDIR=set:C:/Windows/Fonts") # or nothing could write
endif()

# A bus of their own keeps tests away from the running desktop, such as its media players.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(private_bus dbus-run-session --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus.conf --)
endif()

function(kachel_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
    add_test(NAME ${name} COMMAND ${private_bus} $<TARGET_FILE:${name}>)
    set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION "${test_environment}" TIMEOUT 90)
endfunction()

add_test(NAME core
    COMMAND ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${CMAKE_BINARY_DIR}/cargo ${CARGO} test --quiet --release --locked $<$<NOT:$<BOOL:${KACHEL_LINUX_DESKTOP}>>:--features=svg>
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/rust
    COMMAND_EXPAND_LISTS
)
set_tests_properties(core PROPERTIES TIMEOUT 600) # builds them first

kachel_test(tst_pluginmanifest kachelpluginhost)
kachel_test(tst_pluginserver kachelbridge Qt6::WebSockets)
target_sources(tst_pluginserver PRIVATE support/pluginhost/pluginserver.h)
target_include_directories(tst_pluginserver PRIVATE support)
kachel_test(tst_imageloader kachelcore)
kachel_test(tst_deckcontroller kachelactions)
kachel_test(tst_deckmanager kachelactions)
add_compile_definitions(DOCS="${PROJECT_SOURCE_DIR}/docs" EXAMPLES="${PROJECT_SOURCE_DIR}/examples" TEST_PLUGINS="${CMAKE_CURRENT_SOURCE_DIR}/plugins" TEST_PACKS="${PROJECT_SOURCE_DIR}/data/iconpacks")
kachel_test(tst_pluginprotocol kachelpluginhost)
if(KACHEL_LINUX_DESKTOP)
    kachel_test(tst_plugininstaller kachelpluginhost PkgConfig::LibArchive)
    kachel_test(tst_installedapps kachelkde)
    kachel_test(tst_elgatoprofile kachelimport kachelactions kachelkde PkgConfig::LibArchive)
endif()

# Talks to stand-ins for desktop services.
function(kachel_bus_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test Qt6::DBus ${ARGN})
    add_test(NAME ${name} COMMAND ${private_bus} $<TARGET_FILE:${name}>)
    set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION "${test_environment}" TIMEOUT 90)
endfunction()
kachel_bus_test(tst_timeractions kachelkde)
if(WIN32 OR APPLE)
    kachel_test(tst_native kachelkde Qt6::Widgets)
    set_property(TEST tst_native APPEND PROPERTY ENVIRONMENT_MODIFICATION "QT_QPA_PLATFORM=unset:")
    set_property(TEST tst_native PROPERTY RUN_SERIAL TRUE) # needs the keyboard
endif()

if(KACHEL_LINUX_DESKTOP)
    kachel_bus_test(tst_activewindow kachelkde)
    kachel_bus_test(tst_idlewatch kachelkde)
    kachel_bus_test(tst_windowsapp kachelkde)
    kachel_bus_test(tst_desktopactions kachelkde PkgConfig::Xkbcommon)
    kachel_bus_test(tst_mediaactions kachelkde Qt6::Network)

    kachel_bus_test(tst_gnome kachelkde)
    set_property(TEST tst_gnome APPEND PROPERTY ENVIRONMENT_MODIFICATION "XDG_CURRENT_DESKTOP=set:ubuntu:GNOME")

    # On an X server of its own
    add_executable(tst_x11 tst_x11.cpp)
    target_link_libraries(tst_x11 PRIVATE Qt6::Test Qt6::Widgets kachelkde)
    add_test(NAME tst_x11 COMMAND ${private_bus} ${CMAKE_CURRENT_SOURCE_DIR}/xserver.sh $<TARGET_FILE:tst_x11>)
    set_tests_properties(tst_x11 PROPERTIES ENVIRONMENT_MODIFICATION "${test_environment};XDG_CURRENT_DESKTOP=set:Openbox" SKIP_RETURN_CODE 77 TIMEOUT 90)

    # Nothing of this can be heard.
    foreach(name tst_pulsemixer tst_soundactions)
        add_executable(${name} ${name}.cpp)
        target_link_libraries(${name} PRIVATE Qt6::Test kachelkde)
        add_test(NAME ${name} COMMAND ${private_bus}
            ${CMAKE_CURRENT_SOURCE_DIR}/soundserver.sh $<TARGET_FILE:${name}>)
        set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION "${test_environment}" SKIP_RETURN_CODE 77 TIMEOUT 40)
    endforeach()
endif()

# These wait a lot, so every case is a test of its own and they run at the same time.
function(kachel_split_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
    target_compile_definitions(${name} PRIVATE
        WEB_HOST="$<TARGET_FILE:kachel-webplugin>"
    )
    add_dependencies(${name} kachel-webplugin)
    file(READ ${name}.cpp source)
    string(REGEX REPLACE "^.*private Q_SLOTS:" "" source "${source}")
    string(REGEX MATCHALL "\n    void [a-zA-Z]+\\(\\)" cases "${source}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${name}.cpp)
    foreach(line ${cases})
        string(REGEX REPLACE "^.*void ([a-zA-Z]+).*" "\\1" case "${line}")
        if(NOT case MATCHES "^(init|cleanup|initTestCase|cleanupTestCase)$")
            add_test(NAME ${name}.${case} COMMAND ${private_bus} $<TARGET_FILE:${name}> ${case})
            set_tests_properties(${name}.${case} PROPERTIES
                ENVIRONMENT_MODIFICATION "${test_environment}"
                TIMEOUT 60
            )
        endif()
    endforeach()
endfunction()
kachel_split_test(tst_pluginhost kachelpluginhost kachelactions Qt6::WebSockets)
if(KACHEL_LINUX_DESKTOP)
    kachel_split_test(tst_systemactions kachelkde Qt6::Qml KF6::I18n KSysGuard::Sensors)
    set_tests_properties(tst_systemactions.programDisk PROPERTIES RUN_SERIAL TRUE) # measures a speed
    target_sources(tst_systemactions PRIVATE ${PROJECT_SOURCE_DIR}/src/ui/sensormodel.cpp)
    kachel_split_test(tst_ui kachelactions kachelui kacheluiplugin KF6::I18n KF6::I18nQml Qt6::QuickControls2 Qt6::WebEngineQuick Qt6::Widgets)
endif()
