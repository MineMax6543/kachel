// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"

/** Actions made of other ones. The core does their steps; this only describes them. */
class MultiActions : public ActionBackend
{
    Q_OBJECT
public:
    using ActionBackend::ActionBackend;

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QUrl settingsComponent(const QString &action) const override;
};
