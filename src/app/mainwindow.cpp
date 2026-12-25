// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mainwindow.h"

#include <KLocalizedQmlContext>
#include <KWindowSystem>

#include <QQmlApplicationEngine>
#include <QQuickWindow>

using namespace Qt::StringLiterals;

MainWindow::MainWindow(QObject *parent)
    : QObject(parent)
{
}

MainWindow::~MainWindow() = default;

QQuickWindow *MainWindow::window() const
{
    return m_engine ? qobject_cast<QQuickWindow *>(m_engine->rootObjects().value(0)) : nullptr;
}

void MainWindow::show()
{
    if (!m_engine) {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        KLocalization::setupLocalizedContext(m_engine.get());
        m_engine->loadFromModule("org.kachel.ui", "Main");
        if (QQuickWindow *window = this->window()) {
            // Queued: the window must not be deleted from inside its own signal.
            connect(
                window,
                &QWindow::visibleChanged,
                this,
                [this](bool visible) {
                    if (!visible) {
                        m_engine.reset();
                        Q_EMIT closed();
                    }
                },
                Qt::QueuedConnection);
        }
    }
    if (QQuickWindow *window = this->window()) {
        window->show();
        KWindowSystem::updateStartupId(window);
        window->raise();
        KWindowSystem::activateWindow(window);
    }
}

void MainWindow::toggle()
{
    QQuickWindow *window = this->window();
    if (window && window->isActive()) {
        window->close();
    } else {
        show();
    }
}
