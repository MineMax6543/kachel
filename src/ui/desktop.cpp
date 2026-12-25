// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/desktop.h"

#include "kde/audiomixer.h"
#include "kde/installedapps.h"
#include "kde/plasma.h"

#include <QPointer>

using namespace Qt::StringLiterals;

namespace
{
QVariantList toVariants(const QList<Plasma::Item> &items)
{
    QVariantList list;
    for (const Plasma::Item &item : items) {
        list.append(QVariantMap{{u"id"_s, item.id}, {u"name"_s, item.name}});
    }
    return list;
}

QPointer<AudioMixer> s_mixer;
}

Desktop::Desktop(QObject *parent)
    : QObject(parent)
{
    if (s_mixer) {
        m_audioApps = s_mixer->apps();
        // Also emitted for every change of a volume, which must not rebuild an open list.
        connect(s_mixer, &AudioMixer::changed, this, [this] {
            if (const QStringList apps = s_mixer->apps(); apps != m_audioApps) {
                m_audioApps = apps;
                Q_EMIT audioAppsChanged();
            }
        });
    }
}

QVariantMap Desktop::appInfo(const QString &app)
{
    const InstalledApps::Info info = InstalledApps::find(app);
    return {{u"id"_s, app}, {u"name"_s, info.name}, {u"icon"_s, info.icon}};
}

QVariantList Desktop::shortcutGroups()
{
    return toVariants(Plasma::shortcutGroups());
}

QVariantList Desktop::shortcuts(const QString &group)
{
    return toVariants(Plasma::shortcuts(group));
}

QVariantList Desktop::virtualDesktops()
{
    return toVariants(Plasma::virtualDesktops());
}

QVariantList Desktop::activities()
{
    return toVariants(Plasma::activities());
}

QStringList Desktop::audioApps() const
{
    return m_audioApps;
}

void Desktop::setMixer(AudioMixer *mixer)
{
    s_mixer = mixer;
}

QKeySequence Desktop::keysFromText(const QString &text)
{
    return QKeySequence::fromString(text, QKeySequence::PortableText);
}

QString Desktop::textFromKeys(const QKeySequence &keys)
{
    return keys.toString(QKeySequence::PortableText);
}
