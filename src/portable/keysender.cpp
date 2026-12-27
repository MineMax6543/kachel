// SPDX-License-Identifier: GPL-3.0-or-later
// For trying the portable build on Linux, which cannot press keys.
#include "kde/keysender.h"

KeySender::KeySender(const QString &, QObject *parent)
    : QObject(parent)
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
