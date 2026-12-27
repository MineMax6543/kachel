# SPDX-License-Identifier: GPL-3.0-or-later
# Packages for Debian, Ubuntu, Fedora and openSUSE. packaging/build.sh uses it.
file(STRINGS /etc/os-release os REGEX "^(ID|VERSION_ID)=")
foreach(line ${os})
    string(REGEX MATCH "^([A-Z_]+)=\"?([^\"]*)\"?$" _ "${line}")
    set(OS_${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
endforeach()

set(CPACK_PACKAGE_NAME kachel)
set(CPACK_PACKAGE_VENDOR Kachel)
set(CPACK_PACKAGE_CONTACT "MineMax6543 <MineMax6543@users.noreply.github.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL https://github.com/MineMax6543/kachel)
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "App for the Stream Deck that runs Stream Deck plugins")
set(CPACK_PACKAGE_DESCRIPTION "Kachel sets up the keys of a Stream Deck: starts apps, sends hotkeys, controls sound and media, shows how busy the computer is, and runs plugins made for the Stream Deck.")
string(REPLACE "-" "~" CPACK_PACKAGE_VERSION "${KACHEL_VERSION}") # sorts before the finished one
set(CPACK_PACKAGE_RELEASE 1)
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_VERBATIM_VARIABLES ON)

# Libraries are found by the tools themselves. What the interface loads while it runs is not.
if(OS_ID MATCHES "^(debian|ubuntu)$")
    set(CPACK_GENERATOR DEB)
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_RELEASE "${CPACK_PACKAGE_RELEASE}~${OS_ID}${OS_VERSION_ID}")
    set(CPACK_DEBIAN_PACKAGE_SECTION utils)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    string(JOIN ", " CPACK_DEBIAN_PACKAGE_DEPENDS
        qml6-module-org-kde-desktop qml6-module-org-kde-iconthemes qml6-module-org-kde-kirigami
        qml6-module-org-kde-kirigamiaddons-formcard qml6-module-org-kde-kquickcontrols
        qml6-module-qtcore qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs
        qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtwebengine
        breeze-icon-theme kde-style-breeze ksystemstats qt6-svg-plugins qt6-wayland)
    string(JOIN ", " CPACK_DEBIAN_PACKAGE_RECOMMENDS nodejs qt6-image-formats-plugins xdg-desktop-portal)
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA ${CMAKE_CURRENT_LIST_DIR}/postinst)
    if(OS_ID STREQUAL ubuntu)
        set(KACHEL_PROGRAMS "/{usr/bin/kachel,usr/${KDE_INSTALL_LIBEXECDIR}/kachel-webplugin}")
        configure_file(${CMAKE_CURRENT_LIST_DIR}/apparmor.in ${CMAKE_BINARY_DIR}/apparmor @ONLY)
        install(FILES ${CMAKE_BINARY_DIR}/apparmor DESTINATION /etc/apparmor.d RENAME kachel)
        list(APPEND CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA ${CMAKE_CURRENT_LIST_DIR}/conffiles)
    endif()
    set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)
elseif(OS_ID MATCHES "^(fedora|opensuse.*)$")
    set(CPACK_GENERATOR RPM)
    set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
    set(CPACK_RPM_PACKAGE_LICENSE GPL-3.0-or-later)
    if(OS_ID STREQUAL fedora)
        set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
        string(JOIN ", " CPACK_RPM_PACKAGE_REQUIRES
            kf6-breeze-icons kf6-kdeclarative kf6-kiconthemes kf6-kirigami kf6-kirigami-addons
            kf6-qqc2-desktop-style ksystemstats plasma-breeze-common plasma-breeze-qt6 qt6-qtdeclarative
            qt6-qtsvg qt6-qtwebengine)
        string(JOIN ", " CPACK_RPM_PACKAGE_RECOMMENDS nodejs qt6-qtimageformats xdg-desktop-portal)
    else()
        set(CPACK_RPM_PACKAGE_RELEASE "${CPACK_PACKAGE_RELEASE}.suse")
        string(JOIN ", " CPACK_RPM_PACKAGE_REQUIRES
            breeze6-style kf6-breeze-icons kf6-kdeclarative-imports kf6-kiconthemes-imports
            kf6-kirigami-imports kf6-qqc2-desktop-style kirigami-addons6 ksystemstats6
            qt6-declarative-imports qt6-webengine-imports libQt6Svg6)
        string(JOIN ", " CPACK_RPM_PACKAGE_RECOMMENDS nodejs-default qt6-imageformats xdg-desktop-portal)
    endif()
    set(CPACK_RPM_POST_INSTALL_SCRIPT_FILE ${CMAKE_CURRENT_LIST_DIR}/postinst)
    # Folders that belong to other packages.
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /usr/lib/udev /usr/lib/udev/rules.d /usr/libexec /usr/share/gnome-shell /usr/share/gnome-shell/extensions
        /usr/share/icons /usr/share/icons/hicolor /usr/share/icons/hicolor/scalable /usr/share/icons/hicolor/scalable/apps
        /usr/share/licenses /usr/share/mime /usr/share/mime/packages)
endif()
include(CPack)
