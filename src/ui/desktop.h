// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QKeySequence>
#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration>

class AudioMixer;

/** What the settings of the desktop actions offer to choose from. Lists hold objects with id and name. */
class Desktop : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    /** Names of the apps that play sound. */
    Q_PROPERTY(QStringList audioApps READ audioApps NOTIFY audioAppsChanged)
public:
    explicit Desktop(QObject *parent = nullptr);

    /** An object with id, name and icon. */
    Q_INVOKABLE static QVariantMap appInfo(const QString &app);
    Q_INVOKABLE static QVariantList shortcutGroups();
    Q_INVOKABLE static QVariantList shortcuts(const QString &group);
    Q_INVOKABLE static QVariantList virtualDesktops();
    Q_INVOKABLE static QVariantList activities();

    QStringList audioApps() const;
    /** Must be called before the first window opens. */
    static void setMixer(AudioMixer *mixer);

    /** Shortcuts are saved as text that does not depend on the language. */
    Q_INVOKABLE static QKeySequence keysFromText(const QString &text);
    Q_INVOKABLE static QString textFromKeys(const QKeySequence &keys);

Q_SIGNALS:
    void audioAppsChanged();

private:
    QStringList m_audioApps;
};
