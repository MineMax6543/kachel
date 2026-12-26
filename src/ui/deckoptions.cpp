// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/deckoptions.h"

#include "core/imageloader.h"

DeckOptions::DeckOptions(ProfileStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

void DeckOptions::setDeck(DeckController *deck)
{
    if (m_deck) {
        m_deck->disconnect(this);
    }
    m_deck = deck;
    if (deck) {
        connect(deck, &DeckController::optionsChanged, this, &DeckOptions::changed);
        connect(deck, &DeckController::sleepChanged, this, &DeckOptions::asleepChanged);
    }
    Q_EMIT changed();
    Q_EMIT asleepChanged();
}

QString DeckOptions::serial() const
{
    return m_deck ? m_deck->device()->id() : QString();
}

QString DeckOptions::firmware() const
{
    return m_deck ? m_deck->device()->firmware() : QString();
}

bool DeckOptions::hasScreen() const
{
    return !m_deck || m_deck->device()->hasScreen();
}

double DeckOptions::screenRatio() const
{
    const QSize size = m_deck && hasScreen() ? m_deck->device()->screenSize() : QSize(16, 9);
    return double(size.width()) / size.height();
}

Screensaver DeckOptions::screensaver() const
{
    return m_deck ? m_deck->screensaver() : Screensaver();
}

int DeckOptions::screensaverMinutes() const
{
    return screensaver().minutes;
}

void DeckOptions::setScreensaverMinutes(int minutes)
{
    if (m_deck) {
        Screensaver changed = screensaver();
        changed.minutes = minutes;
        m_deck->setScreensaver(changed);
    }
}

bool DeckOptions::screensaverWhenLocked() const
{
    return screensaver().whenLocked;
}

void DeckOptions::setScreensaverWhenLocked(bool enabled)
{
    if (m_deck) {
        Screensaver changed = screensaver();
        changed.whenLocked = enabled;
        m_deck->setScreensaver(changed);
    }
}

QUrl DeckOptions::screensaverPicture() const
{
    const QString path = screensaver().picture;
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

QUrl DeckOptions::exitPicture() const
{
    const QString path = m_deck ? m_deck->exitPicture() : QString();
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

bool DeckOptions::asleep() const
{
    return m_deck && m_deck->isAsleep();
}

std::optional<QString> DeckOptions::import(const QUrl &file) const
{
    if (file.isEmpty()) {
        return QString();
    }
    if (ImageLoader::loadPhoto(file.toLocalFile(), QSize(16, 16)).isNull()) {
        return std::nullopt;
    }
    const QString stored = m_store->importImage(file.toLocalFile());
    return stored.isEmpty() ? std::nullopt : std::optional(stored);
}

bool DeckOptions::chooseScreensaverPicture(const QUrl &file)
{
    const auto path = import(file);
    if (!m_deck || !path) {
        return false;
    }
    Screensaver changed = screensaver();
    changed.picture = *path;
    m_deck->setScreensaver(changed);
    return true;
}

bool DeckOptions::chooseExitPicture(const QUrl &file)
{
    const auto path = import(file);
    if (!m_deck || !path) {
        return false;
    }
    m_deck->setExitPicture(*path);
    return true;
}

void DeckOptions::previewScreensaver()
{
    if (m_deck) {
        m_deck->previewScreensaver();
    }
}

bool DeckOptions::navigationRight() const
{
    return m_deck && m_deck->navigationRight();
}

void DeckOptions::setNavigationRight(bool right)
{
    if (m_deck) {
        m_deck->setNavigationRight(right);
    }
}
