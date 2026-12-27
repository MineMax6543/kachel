# SPDX-License-Identifier: GPL-3.0-or-later
# How KDE's build tool Craft makes Kachel for Windows and macOS. .github/workflows/port.yml runs it.
import info
import utils
from CraftCore import CraftCore
from Package.CMakePackageBase import CMakePackageBase
from Utils import CodeSign


def seal(app):
    """Not by a known developer, but macOS calls downloads damaged that are not signed as a whole."""
    return utils.system(["codesign", "--force", "--deep", "--sign", "-", "--preserve-metadata=entitlements", str(app)])


CodeSign.signMacApp = seal


class subinfo(info.infoclass):
    def setTargets(self):
        self.svnTargets["main"] = "https://github.com/MineMax6543/kachel.git|main"
        self.defaultTarget = "main"
        self.displayName = "Kachel"
        self.description = "Deck controller"
        self.webpage = "https://github.com/MineMax6543/kachel"

    def setDependencies(self):
        self.buildDependencies["kde/frameworks/extra-cmake-modules"] = None
        self.runtimeDependencies["virtual/base"] = None
        for name in ["qtbase", "qtdeclarative", "qtmultimedia", "qtsvg", "qtwebengine", "qtwebsockets"]:
            self.runtimeDependencies[f"libs/qt/{name}"] = None
        for name in [
            "tier1/breeze-icons",
            "tier1/kconfig",
            "tier1/kcoreaddons",
            "tier1/kdbusaddons",
            "tier1/ki18n",
            "tier1/kirigami",
            "tier1/kwindowsystem",
            "tier2/kcolorscheme",
            "tier2/kcrash",
            "tier2/kstatusnotifieritem",
            "tier3/kconfigwidgets",
            "tier3/kiconthemes",
            "tier3/kdeclarative",
            "tier3/kio",
            "tier3/kservice",
            "tier3/qqc2-desktop-style",
        ]:
            self.runtimeDependencies[f"kde/frameworks/{name}"] = None
        self.runtimeDependencies["kde/unreleased/kirigami-addons"] = None
        self.runtimeDependencies["kde/plasma/breeze"] = None


class Package(CMakePackageBase):
    def __init__(self, **kwargs):
        super().__init__(**kwargs)

    def createPackage(self):
        self.defines["shortcuts"] = [{"name": "Kachel", "target": "bin/kachel.exe", "description": self.subinfo.description}]
        self.defines["icon"] = self.sourceDir() / "data/kachel.ico"
        self.addExecutableFilter(r"(bin|libexec)/(?!(kachel|QtWebEngineProcess)).*")
        if not CraftCore.compiler.platform.isLinux:
            self.ignoredPackages.append("libs/dbus")
        return super().createPackage()
