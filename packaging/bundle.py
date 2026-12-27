#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes a package for Ubuntu 24.04 and what is built on it, such as Linux Mint 22.

Their Qt is too old for Kachel, so the package brings its own in /opt/kachel. Must run on Debian 13,
whose libraries are the newest that still work with the C library of Ubuntu 24.04:
    packaging/bundle.py [folder for the build]
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

SOURCE = Path(__file__).resolve().parent.parent
BUILD = Path(sys.argv[1] if len(sys.argv) > 1 else SOURCE / "build-bundle").resolve()
ROOT = BUILD / "root"
OPT = ROOT / "opt/kachel"
LIB = Path("/usr/lib/x86_64-linux-gnu")
QT = LIB / "qt6"
NEWEST_GLIBC = (2, 39)
# Ubuntu 24.04 has Node.js 18, plugins expect at least 20.
NODE = "v24.24.0"
NODE_SHA256 = "e18f625c59096773a08eabc889e41a9b44a265478ca3ad36441b66f8216dde17"

PLUGINS = """egldeviceintegrations generic iconengines imageformats kf6/kirigami kf6/kio kf6/kwindowsystem ksysguard ksystemstats multimedia networkinformation
platforminputcontexts platforms platformthemes styles tls wayland-decoration-client wayland-graphics-integration-client
wayland-shell-integration xcbglintegrations""".split()

# Tied to the drivers, services or settings of the system. The packages they come from are in HOST_PACKAGES.
HOST = re.compile(
    r"ld-linux|lib(c|m|dl|rt|pthread|resolv|util|anl|stdc\+\+|gcc_s|GL|GLX|GLdispatch|EGL|OpenGL|GLESv2|gbm|drm|vulkan"
    r"|X11|X11-xcb|xcb|pulse|pulse-simple|pulse-mainloop-glib|pulsecommon-[0-9.]+|asound|dbus-1|udev|systemd|fontconfig|freetype|nss3|nssutil3|smime3|ssl3|nspr4|plc4|plds4"
    r"|pipewire-0\.3|z|expat|selinux)\.so")
HOST_PACKAGES = """libc6 (>= 2.39), libstdc++6 (>= 14), libgcc-s1, libgl1, libegl1, libgles2, libopengl0, libgbm1, libdrm2, libx11-6, libx11-xcb1, libxcb1,
libpulse0, libpulse-mainloop-glib0, libasound2t64, libdbus-1-3, libudev1, libsystemd0, libfontconfig1, libfreetype6, libnss3, libnspr4, zlib1g,
libexpat1, libselinux1"""


def run(*command, **options):
    return subprocess.run([str(part) for part in command], check=True, text=True, **options)


def output(*command):
    return run(*command, stdout=subprocess.PIPE).stdout


def build():
    environment = dict(os.environ)
    cargo = environment.get("CARGO_HOME", str(Path.home() / ".cargo"))
    environment["CXXFLAGS"] = f"-ffile-prefix-map={SOURCE}=/kachel"
    environment["RUSTFLAGS"] = f"--remap-path-prefix={SOURCE}=/kachel --remap-path-prefix={cargo}=/cargo"
    run("cmake", "-S", SOURCE, "-B", BUILD / "build", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_INSTALL_PREFIX=/opt/kachel",
        "-DKDE_INSTALL_LIBEXECDIR=libexec", "-DKACHEL_SPIKES=OFF", "-DBUILD_TESTING=OFF", "-Wno-dev", env=environment)
    run("cmake", "--build", BUILD / "build", env=environment)
    shutil.rmtree(ROOT, ignore_errors=True)
    run("cmake", "--install", BUILD / "build", "--strip", env={**environment, "DESTDIR": str(ROOT)}, stdout=subprocess.DEVNULL)


def copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    if source.is_dir():
        shutil.copytree(source, target, dirs_exist_ok=True, ignore=shutil.ignore_patterns("*.a", "*.prl", "objects-*"))
    else:
        shutil.copy(source, target)


def copy_qt():
    for name in PLUGINS:
        if (QT / "plugins" / name).exists():
            copy(QT / "plugins" / name, OPT / "plugins" / name)
    for module in json.loads(output("/usr/lib/qt6/libexec/qmlimportscanner", "-rootPath", SOURCE / "src", "-importPath", QT / "qml")):
        path = Path(module.get("path", ""))
        if path.is_relative_to(QT / "qml"):
            copy(path, OPT / "qml" / path.relative_to(QT / "qml"))
        elif "path" not in module and module["type"] == "module" and not module["name"].startswith(("org.kachel", "QtQuick.Controls.")):
            sys.exit(f"The QML module {module['name']} is not installed.")
    # Chosen while the app runs, which the scanner cannot see.
    for name in ("org/kde/desktop", "org/kde/qqc2desktopstyle", "org/kde/kirigami", "org/kde/sonnet", "QtQuick/Controls", "QtQuick/Templates"):
        if (QT / "qml" / name).exists():
            copy(QT / "qml" / name, OPT / "qml" / name)
    copy(Path("/usr/lib/qt6/libexec/QtWebEngineProcess"), OPT / "libexec/QtWebEngineProcess")
    # Measures how busy the computer is. The one of Plasma 5 has another name and another way to talk.
    copy(Path("/usr/bin/ksystemstats"), OPT / "libexec/ksystemstats")
    copy(Path("/usr/share/qt6/resources"), OPT / "resources")
    copy(Path("/usr/share/qt6/translations/qtwebengine_locales"), OPT / "translations/qtwebengine_locales")
    copy(Path("/usr/share/color-schemes"), OPT / "share/color-schemes")
    paths = "Plugins=plugins\nQmlImports=qml\nLibraryExecutables=libexec\nData=.\nTranslations=translations\n"
    for folder in ("bin", "libexec"):
        (OPT / folder / "qt.conf").write_text("[Paths]\nPrefix=..\n" + paths)


def copy_node():
    archive = BUILD / f"node-{NODE}-linux-x64.tar.xz"
    if not archive.exists():
        urllib.request.urlretrieve(f"https://nodejs.org/dist/{NODE}/{archive.name}", archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != NODE_SHA256:
        archive.unlink()
        sys.exit("The download of Node.js is damaged.")
    folder = archive.name.removesuffix(".tar.xz")
    with tarfile.open(archive) as files:
        for name, target in (("bin/node", OPT / "libexec/kachel-node"), ("LICENSE", OPT / "share/licenses/nodejs")):
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(files.extractfile(f"{folder}/{name}").read())
    (OPT / "libexec/kachel-node").chmod(0o755)
    run("strip", OPT / "libexec/kachel-node")


def programs():
    return [OPT / "bin/kachel", OPT / "libexec/kachel-webplugin", OPT / "libexec/QtWebEngineProcess", OPT / "libexec/ksystemstats"]


def binaries():
    return programs() + [path for path in OPT.rglob("*.so*") if path.is_file()]


def copy_libraries():
    needed, seen = binaries(), set()
    while needed:
        for name, path in re.findall(r"^\s*(\S+) => (\S+)", output("ldd", needed.pop()), re.MULTILINE):
            if path == "not":
                sys.exit(f"{name} is missing.")
            if name in seen or HOST.match(name):
                continue
            seen.add(name)
            if not path.startswith(str(OPT)):
                copy(Path(path).resolve(), OPT / "lib" / name)
    # The path of a program also counts for the libraries it loads, unless they have one themselves.
    # Nothing is set for the programs that Kachel starts in turn.
    for path in binaries():
        if output("patchelf", "--print-rpath", path).strip():
            run("patchelf", "--remove-rpath", path)
    for program in programs():
        run("patchelf", "--force-rpath", "--set-rpath", "$ORIGIN/../lib", program)


def check_glibc():
    for path in binaries():
        versions = [tuple(map(int, found.split("."))) for found in re.findall(r"GLIBC_(\d+\.\d+)", output("objdump", "-T", path))]
        if versions and max(versions) > NEWEST_GLIBC:
            sys.exit(f"{path} needs a C library that is too new: {max(versions)}")


def copy_licenses():
    """Every package that a file was taken from says in one file under which terms."""
    files = {str(LIB / path.name) for path in (OPT / "lib").iterdir()} | {str(QT / "plugins/platforms/libqxcb.so"), str(QT / "qml/QtQuick/qmldir")}
    found = subprocess.run(["dpkg", "-S", *files], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout
    for package in {line.split(":")[0] for line in found.splitlines()}:
        terms = Path("/usr/share/doc") / package / "copyright"
        if terms.exists():
            copy(terms, OPT / "share/licenses" / package)


def arrange():
    share, usr = OPT / "share", ROOT / "usr/share"
    for name in ("applications", "mime", "icons", "gnome-shell"):
        (usr / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.move(share / name, usr / name)
    rules = ROOT / "usr/lib/udev/rules.d"
    rules.parent.mkdir(parents=True)
    shutil.move(OPT / "lib/udev/rules.d", rules)
    (OPT / "lib/udev").rmdir()
    (ROOT / "usr/bin").mkdir()
    (ROOT / "usr/bin/kachel").symlink_to("/opt/kachel/bin/kachel")
    service = usr / "dbus-1/services/org.kde.ksystemstats1.service"
    service.parent.mkdir(parents=True)
    service.write_text("[D-BUS Service]\nName=org.kde.ksystemstats1\nExec=/opt/kachel/libexec/ksystemstats\n")
    profile = ROOT / "etc/apparmor.d/kachel"
    profile.parent.mkdir(parents=True)
    paths = "/{" + ",".join(str(path.relative_to(ROOT)) for path in programs()[:3]) + "}"
    profile.write_text((SOURCE / "packaging/apparmor.in").read_text().replace("@KACHEL_PROGRAMS@", paths))


def package():
    version = re.search(r"set\(KACHEL_VERSION (\S+)\)", (SOURCE / "CMakeLists.txt").read_text())[1].replace("-", "~") + "-1~ubuntu24.04"
    control = ROOT / "DEBIAN"
    control.mkdir()
    size = int(output("du", "-sk", ROOT).split()[0])
    (control / "control").write_text(
        f"Package: kachel\nVersion: {version}\nArchitecture: amd64\nMaintainer: MineMax6543 <MineMax6543@users.noreply.github.com>\n"
        f"Installed-Size: {size}\nSection: utils\nPriority: optional\nHomepage: https://github.com/MineMax6543/kachel\n"
        f"Depends: {' '.join(HOST_PACKAGES.split())}\nRecommends: xdg-desktop-portal\n"
        "Description: App for the Stream Deck that runs Stream Deck plugins\n Comes with the libraries that Ubuntu 24.04 is too old for.\n")
    shutil.copy(SOURCE / "packaging/postinst", control / "postinst")
    shutil.copy(SOURCE / "packaging/conffiles", control / "conffiles")
    run("chmod", "-R", "u=rwX,go=rX", ROOT)
    (control / "postinst").chmod(0o755)
    run("dpkg-deb", "--root-owner-group", "-Zxz", "--build", ROOT, BUILD / f"kachel_{version}_amd64.deb")


build()
copy_qt()
copy_node()
copy_libraries()
check_glibc()
copy_licenses()
arrange()
package()
