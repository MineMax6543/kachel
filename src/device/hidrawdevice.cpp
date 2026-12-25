// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/hidrawdevice.h"

#include "device/deckprotocol.h"

#include <QDir>
#include <QFile>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace
{
bool writeAll(int fd, const QByteArray &report)
{
    ssize_t written = -1;
    do {
        written = ::write(fd, report.constData(), size_t(report.size()));
    } while (written < 0 && errno == EINTR);
    return written == report.size();
}

bool sendFeature(int fd, QByteArray report)
{
    return ::ioctl(fd, HIDIOCSFEATURE(size_t(report.size())), report.data()) >= 0;
}

QByteArray readFeature(int fd, char reportId)
{
    QByteArray report(DeckProtocol::FeatureReportSize, '\0');
    report[0] = reportId;
    const int length = ::ioctl(fd, HIDIOCGFEATURE(size_t(report.size())), report.data());
    return length > 0 ? report.left(length) : QByteArray();
}
}

QStringList HidrawDevice::findNodes()
{
    const QByteArray wanted = QByteArrayLiteral(":00000FD9:0000006C");
    QStringList nodes;
    const QDir sys(QStringLiteral("/sys/class/hidraw"));
    const QStringList entries = sys.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        QFile uevent(sys.filePath(entry) + QStringLiteral("/device/uevent"));
        if (uevent.open(QIODevice::ReadOnly) && uevent.readAll().contains(wanted)) {
            nodes.append(QStringLiteral("/dev/") + entry);
        }
    }
    return nodes;
}

std::unique_ptr<HidrawDevice> HidrawDevice::open(const QString &node, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return nullptr;
    };

    const int fd = ::open(QFile::encodeName(node).constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        return fail(QStringLiteral("Cannot open %1: %2").arg(node, QString::fromLocal8Bit(std::strerror(errno))));
    }
    // Keeps a second instance of this app from drawing on the same deck.
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        ::close(fd);
        return fail(QStringLiteral("%1 is already in use").arg(node));
    }
    const QString serial = DeckProtocol::parseSerial(readFeature(fd, 0x06));
    if (serial.isEmpty()) {
        ::close(fd);
        return fail(QStringLiteral("%1 did not report a serial number").arg(node));
    }
    const int wakeFd = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (wakeFd < 0) {
        ::close(fd);
        return fail(QStringLiteral("Cannot create an event descriptor"));
    }

    std::unique_ptr<HidrawDevice> device(new HidrawDevice(fd, wakeFd));
    device->m_serial = serial;
    device->m_firmware = DeckProtocol::parseFirmware(readFeature(fd, 0x05));
    device->m_thread = std::thread(&HidrawDevice::run, device.get());
    return device;
}

HidrawDevice::HidrawDevice(int fd, int wakeFd)
    : m_fd(fd)
    , m_wakeFd(wakeFd)
    , m_keys(DeckProtocol::KeyCount, false)
{
}

HidrawDevice::~HidrawDevice()
{
    m_stop = true;
    wake();
    if (m_thread.joinable()) {
        m_thread.join();
    }
    // Leaves the deck in its default look instead of showing stale keys.
    sendFeature(m_fd, DeckProtocol::showLogoReport());
    ::close(m_wakeFd);
    ::close(m_fd);
}

QString HidrawDevice::id() const
{
    return m_serial;
}

QString HidrawDevice::name() const
{
    return QStringLiteral("Stream Deck XL");
}

int HidrawDevice::columns() const
{
    return DeckProtocol::Columns;
}

int HidrawDevice::rows() const
{
    return DeckProtocol::Rows;
}

int HidrawDevice::keyPixels() const
{
    return DeckProtocol::KeyPixels;
}

QString HidrawDevice::firmware() const
{
    return m_firmware;
}

void HidrawDevice::setKeyImage(int key, const QImage &image)
{
    if (key < 0 || key >= DeckProtocol::KeyCount) {
        return;
    }
    {
        const std::lock_guard lock(m_mutex);
        m_pendingImages.insert_or_assign(key, image);
    }
    wake();
}

void HidrawDevice::setBrightness(int percent)
{
    {
        const std::lock_guard lock(m_mutex);
        m_pendingBrightness = percent;
    }
    wake();
}

void HidrawDevice::wake()
{
    const quint64 one = 1;
    [[maybe_unused]] const auto written = ::write(m_wakeFd, &one, sizeof one);
}

bool HidrawDevice::sendPending()
{
    std::optional<int> brightness;
    std::map<int, QImage>::node_type image;
    {
        const std::lock_guard lock(m_mutex);
        brightness.swap(m_pendingBrightness);
        if (!m_pendingImages.empty()) {
            image = m_pendingImages.extract(m_pendingImages.begin());
        }
        // One image per round, so key presses are still read during a flood of updates.
        if (!m_pendingImages.empty()) {
            wake();
        }
    }
    if (brightness && !sendFeature(m_fd, DeckProtocol::brightnessReport(*brightness))) {
        return false;
    }
    if (!image.empty()) {
        const auto reports = DeckProtocol::keyImageReports(image.key(), DeckProtocol::encodeKeyImage(image.mapped()));
        for (const QByteArray &report : reports) {
            if (!writeAll(m_fd, report)) {
                return false;
            }
        }
    }
    return true;
}

void HidrawDevice::run()
{
    QByteArray buffer(DeckProtocol::InputReportSize, '\0');
    bool alive = true;
    while (alive && !m_stop) {
        pollfd fds[] = {{m_fd, POLLIN, 0}, {m_wakeFd, POLLIN, 0}};
        if (::poll(fds, 2, -1) < 0) {
            alive = errno == EINTR;
            continue;
        }
        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            alive = false;
            break;
        }
        if (fds[0].revents & POLLIN) {
            const ssize_t length = ::read(m_fd, buffer.data(), size_t(buffer.size()));
            if (length < 0 && errno != EAGAIN && errno != EINTR) {
                alive = false;
                break;
            }
            if (const auto keys = DeckProtocol::parseKeyReport(buffer.left(std::max<ssize_t>(length, 0)))) {
                for (int i = 0; i < keys->size(); ++i) {
                    if (keys->at(i) != m_keys.at(i)) {
                        Q_EMIT keyChanged(i, keys->at(i));
                    }
                }
                m_keys = *keys;
            }
        }
        if (fds[1].revents & POLLIN) {
            quint64 count = 0;
            [[maybe_unused]] const auto length = ::read(m_wakeFd, &count, sizeof count);
            alive = m_stop || sendPending();
        }
    }
    if (!alive) {
        Q_EMIT disconnected();
    }
}
