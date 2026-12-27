// SPDX-License-Identifier: GPL-3.0-or-later
// Windows and macOS cannot press keys yet.
#include "kde/keysender.h"

KeySender::KeySender(const QString &tokenFile, QObject *parent)
    : QObject(parent)
    , m_tokenFile(tokenFile)
{
}

KeySender::~KeySender() = default;

bool KeySender::isSupported()
{
    return false;
}

QList<int> KeySender::keysyms(const QKeySequence &)
{
    return {};
}

void KeySender::press(const QList<int> &)
{
    Q_EMIT refused();
}

void KeySender::release(const QList<int> &)
{
}

void KeySender::type(const QString &)
{
    Q_EMIT refused();
}

void KeySender::handleClosed()
{
}
