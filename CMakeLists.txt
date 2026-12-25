# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)
project(kachel VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Network Qml Quick QuickControls2 Test WaylandClient WebEngineCore WebEngineQuick WebSockets Widgets)
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
find_package(KF6 6.33 REQUIRED COMPONENTS ColorScheme Config CoreAddons Crash DBusAddons I18n IconThemes KIO Service StatusNotifierItem WindowSystem)
find_package(KF6PulseAudioQt REQUIRED)
find_package(KF6KirigamiAddons 1.0 REQUIRED)
find_package(KSysGuard REQUIRED)
find_package(WaylandScanner REQUIRED)
find_package(WaylandProtocols 1.38 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(Librsvg REQUIRED IMPORTED_TARGET librsvg-2.0)
pkg_check_modules(Udev REQUIRED IMPORTED_TARGET libudev)
pkg_check_modules(LibArchive REQUIRED IMPORTED_TARGET libarchive)
pkg_check_modules(Xkbcommon REQUIRED IMPORTED_TARGET xkbcommon)
qt_standard_project_setup(REQUIRES 6.8)

# Designated initializers leave the remaining members at their defaults on purpose.
add_compile_options(-Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_KEYWORDS)

install(FILES data/org.kachel.kachel.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES data/org.kachel.kachel.xml DESTINATION ${KDE_INSTALL_MIMEDIR})
install(FILES data/kachel.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps)
install(FILES data/icons/LICENSE.tabler DESTINATION ${KDE_INSTALL_DATAROOTDIR}/licenses/kachel)
install(FILES data/70-kachel.rules DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/udev/rules.d)

option(KACHEL_SPIKES "Build the experiments in spikes/" ON)

add_subdirectory(src)
if(KACHEL_SPIKES)
    add_subdirectory(spikes)
endif()

enable_testing()
add_subdirectory(tests)
