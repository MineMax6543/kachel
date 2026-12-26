// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "kde/keysender.h"

/** Starting things and controlling the desktop. */
class DesktopActions : public ActionBackend
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView LaunchApp{"kachel.app"};
    static constexpr QLatin1StringView OpenFile{"kachel.open"};
    static constexpr QLatin1StringView OpenWebsite{"kachel.website"};
    static constexpr QLatin1StringView RunCommand{"kachel.command"};
    static constexpr QLatin1StringView Hotkey{"kachel.hotkey"};
    static constexpr QLatin1StringView HotkeySwitch{"kachel.hotkey.switch"};
    static constexpr QLatin1StringView TypeText{"kachel.text"};
    static constexpr QLatin1StringView KdeShortcut{"kachel.shortcut"};
    static constexpr QLatin1StringView VirtualDesktop{"kachel.desktop"};
    static constexpr QLatin1StringView Activity{"kachel.activity"};

    /** @p keyToken: where the permission to press keys is remembered. */
    explicit DesktopActions(const QString &keyToken, QObject *parent = nullptr);
    ~DesktopActions() override;

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QUrl settingsComponent(const QString &action) const override;
    void appear(const ActionEvent &event) override;
    void settingsEdited(const ActionEvent &event) override;
    void disappear(const ActionEvent &event) override;
    void keyDown(const ActionEvent &event) override;
    void keyUp(const ActionEvent &event) override;

private:
    /** Shows what the settings say on the key: an app's icon, a hotkey, a name. */
    void refresh(const ActionEvent &event);
    void releaseKeys(const QString &context);

    KeySender m_keys;
    QHash<QString, QList<int>> m_held; ///< keys held down, by context
    QString m_lastTyped; ///< context of the key that needed the keyboard last
};
