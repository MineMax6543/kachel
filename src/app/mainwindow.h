// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include <memory>

class QQmlApplicationEngine;
class QQuickWindow;

/** The editor window. It exists only while it is open, so the tray app stays small. */
class MainWindow : public QObject
{
    Q_OBJECT
public:
    explicit MainWindow(QObject *parent = nullptr);
    ~MainWindow() override;

    /** Opens the window or brings it to the front. */
    void show();
    void toggle();

Q_SIGNALS:
    void closed();

private:
    QQuickWindow *window() const;

    std::unique_ptr<QQmlApplicationEngine> m_engine;
};
