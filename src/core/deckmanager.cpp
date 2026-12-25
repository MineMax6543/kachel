// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/deckmanager.h"

#include "device/devicemonitor.h"
#include "device/fakedevice.h"
#include "device/hidrawdevice.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDir>
#include <QLoggingCategory>

#include <algorithm>
#include <chrono>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

Q_LOGGING_CATEGORY(lcDecks, "kachel.decks", QtInfoMsg)

DeckManager::DeckManager(ProfileStore *store, ActionRegistry *registry, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_registry(registry)
{
    m_retry.setInterval(3s);
    connect(&m_retry, &QTimer::timeout, this, &DeckManager::scan);
    QDBusConnection::systemBus().connect(u"org.freedesktop.login1"_s, u"/org/freedesktop/login1"_s, u"org.freedesktop.login1.Manager"_s, u"PrepareForSleep"_s, this, SLOT(prepareForSleep(bool)));
}

DeckManager::~DeckManager()
{
    while (!m_decks.empty()) {
        const QString id = m_decks.back().controller->device()->id();
        m_decks.pop_back();
        Q_EMIT deviceDisconnected(id);
    }
}

void DeckManager::start()
{
    m_monitor = new DeviceMonitor(this);
    connect(m_monitor, &DeviceMonitor::hidrawAdded, this, &DeckManager::scan);
    scan();
}

void DeckManager::addVirtualDeck()
{
    add(std::make_unique<FakeDevice>());
}

void DeckManager::add(std::unique_ptr<DeckDevice> device, const QString &node)
{
    DeckDevice *raw = device.get();
    // Queued: the controller must not be deleted while its device is emitting.
    connect(raw, &DeckDevice::disconnected, this, [this, raw] { remove(raw); }, Qt::QueuedConnection);
    Q_EMIT deviceConnected(raw);
    m_decks.push_back({node, std::make_unique<DeckController>(std::move(device), m_store, m_registry)});
    Q_EMIT decksChanged();
}

void DeckManager::remove(const DeckDevice *device)
{
    const auto it = std::ranges::find_if(m_decks, [device](const Deck &deck) {
        return deck.controller->device() == device;
    });
    if (it == m_decks.end()) {
        return;
    }
    qCInfo(lcDecks) << "Lost" << device->name() << it->node;
    Q_EMIT deckRemoved(it->controller.get());
    const QString id = device->id();
    std::unique_ptr<DeckController> removed = std::move(it->controller);
    m_decks.erase(it);
    removed.reset();
    Q_EMIT deviceDisconnected(id);
    Q_EMIT decksChanged();
    if (m_monitor) {
        m_retry.start();
    }
}

QList<DeckController *> DeckManager::decks() const
{
    QList<DeckController *> decks;
    for (const Deck &deck : m_decks) {
        decks.append(deck.controller.get());
    }
    return decks;
}

std::optional<ActionEvent> DeckManager::find(const QString &context) const
{
    for (const Deck &deck : m_decks) {
        if (auto event = deck.controller->find(context)) {
            return event;
        }
    }
    return std::nullopt;
}

DeckController *DeckManager::deck(const QString &id) const
{
    const auto it = std::ranges::find_if(m_decks, [&id](const Deck &deck) {
        return deck.controller->device()->id() == id;
    });
    return it == m_decks.end() ? nullptr : it->controller.get();
}

ProfileStore *DeckManager::store() const
{
    return m_store;
}

DeckManager::Problem DeckManager::problem() const
{
    return m_problem;
}

QString DeckManager::problemDetail() const
{
    return m_problemDetail;
}

void DeckManager::setProblem(Problem problem, const QString &detail)
{
    if (problem != m_problem || detail != m_problemDetail) {
        m_problem = problem;
        m_problemDetail = detail;
        if (problem != Problem::None) {
            qCWarning(lcDecks) << "Deck not usable:" << problem << detail;
        }
        Q_EMIT problemChanged();
    }
}

QString DeckManager::userOf(const QString &node)
{
    const QString self = QString::number(QCoreApplication::applicationPid());
    const QStringList processes = QDir(u"/proc"_s).entryList({u"[0-9]*"_s}, QDir::Dirs);
    for (const QString &process : processes) {
        if (process == self) {
            continue;
        }
        const QDir descriptors(u"/proc/%1/fd"_s.arg(process));
        const QStringList entries = descriptors.entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot);
        const bool uses = std::ranges::any_of(entries, [&](const QString &entry) {
            return QFile::symLinkTarget(descriptors.filePath(entry)) == node;
        });
        if (uses) {
            QFile name(u"/proc/%1/comm"_s.arg(process));
            return name.open(QIODevice::ReadOnly) ? QString::fromUtf8(name.readAll()).trimmed() : process;
        }
    }
    return {};
}

void DeckManager::scan()
{
    Problem problem = Problem::None;
    QString detail;
    const QStringList nodes = HidrawDevice::findNodes();
    for (const QString &node : nodes) {
        if (std::ranges::find(m_decks, node, &Deck::node) != m_decks.end()) {
            continue;
        }
        const QByteArray path = QFile::encodeName(node);
        if (::access(path.constData(), R_OK | W_OK) != 0) {
            problem = Problem::NoAccess;
            detail = node;
            continue;
        }
        // Two programs drawing on the same deck would fight over every key.
        if (const QString user = userOf(node); !user.isEmpty()) {
            problem = Problem::InUse;
            detail = user;
            continue;
        }
        auto device = HidrawDevice::open(node, &detail);
        if (!device) {
            problem = Problem::Failed;
            continue;
        }
        qCInfo(lcDecks) << "Using" << device->name() << "at" << node << "firmware" << device->firmware();
        add(std::move(device), node);
    }
    setProblem(problem, detail);
    // Neither another program closing the deck nor changed permissions send an event.
    problem == Problem::None ? m_retry.stop() : m_retry.start();
}

void DeckManager::prepareForSleep(bool sleeping)
{
    if (sleeping) {
        for (const Deck &deck : m_decks) {
            deck.controller->saveNow();
        }
        return;
    }
    // Decks lose their pictures if USB power was cut, but not always the connection.
    QTimer::singleShot(1500ms, this, [this] {
        for (const Deck &deck : m_decks) {
            deck.controller->refresh();
        }
        if (m_monitor) {
            scan();
        }
        Q_EMIT wokeUp();
    });
}
