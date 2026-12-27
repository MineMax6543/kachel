// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSettings>

using namespace Qt::StringLiterals;

#ifdef Q_OS_WIN
static QSettings programs()
{
    return QSettings(uR"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)"_s, QSettings::NativeFormat);
}

bool Autostart::isEnabled()
{
    return programs().contains(u"Kachel"_s);
}

bool Autostart::setEnabled(bool enabled)
{
    QSettings settings = programs();
    if (enabled) {
        settings.setValue(u"Kachel"_s, u"\"%1\" --background"_s.arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())));
    } else {
        settings.remove(u"Kachel"_s);
    }
    settings.sync();
    return settings.status() == QSettings::NoError;
}
#else
static QString file()
{
    return QDir::homePath() + "/Library/LaunchAgents/org.kachel.kachel.plist"_L1;
}

bool Autostart::isEnabled()
{
    return QFile::exists(file());
}

bool Autostart::setEnabled(bool enabled)
{
    if (!enabled) {
        return !QFile::exists(file()) || QFile::remove(file());
    }
    QDir().mkpath(QFileInfo(file()).path());
    QSaveFile out(file());
    if (!out.open(QIODevice::WriteOnly)) {
        return false;
    }
    out.write(uR"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>org.kachel.kachel</string>
<key>ProgramArguments</key><array><string>%1</string><string>--background</string></array>
<key>RunAtLoad</key><true/>
</dict></plist>
)"_s.arg(QCoreApplication::applicationFilePath().toHtmlEscaped()).toUtf8());
    return out.commit();
}
#endif
