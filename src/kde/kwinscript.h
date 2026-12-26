// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QTimer>

class QDBusContext;

/**
 * A script that runs inside KWin and reports to an object of ours. Wayland does not tell apps about
 * each other's windows. It is loaded again when KWin restarts, and unloaded with this object.
 */
class KWinScript : public QObject
{
    Q_OBJECT
public:
    /**
     * In @p source, %1 becomes our name on the bus and %2 becomes @p path, where @p receiver, which
     * must outlive this, is exported.
     */
    KWinScript(const QString &name, const QString &source, const QString &path, QObject *receiver);
    ~KWinScript() override;

    void start();
    /** Whether KWin and nobody else is calling. */
    static bool isCaller(const QDBusContext &context);

Q_SIGNALS:
    void failed(const QString &message);

private:
    void load();

    const QString m_name;
    const QString m_source;
    const QString m_path;
    QTimer m_retry;
    int m_attempts = 0;
};
