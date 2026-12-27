// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusVariant>
#include <QObject>

/**
 * Makes the app light or dark, as the desktop is. Plasma does that itself. Elsewhere it takes some
 * help: Qt reports the setting late or, with its theme for GTK, not until it changes.
 */
class DesktopColors : public QObject
{
    Q_OBJECT
public:
    explicit DesktopColors(QObject *parent = nullptr);

private Q_SLOTS:
    void settingChanged(const QString &group, const QString &key, const QDBusVariant &value);

private:
    void apply(const QVariant &value);
};
