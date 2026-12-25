// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/deckdevice.h"

#include <QList>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

/**
 * A Stream Deck XL reached through /dev/hidraw*. All I/O after opening happens on one
 * thread owned by the device; signals are delivered in the thread the object lives in.
 */
class HidrawDevice : public DeckDevice
{
    Q_OBJECT
public:
    /** Device nodes of all supported decks that are plugged in. */
    static QStringList findNodes();
    /** Returns nullptr and sets @p error if the node cannot be used. */
    static std::unique_ptr<HidrawDevice> open(const QString &node, QString *error = nullptr);

    ~HidrawDevice() override;

    QString id() const override;
    QString name() const override;
    int columns() const override;
    int rows() const override;
    int keyPixels() const override;
    QString firmware() const;

    void setKeyImage(int key, const QImage &image) override;
    void setBrightness(int percent) override;

private:
    HidrawDevice(int fd, int wakeFd);
    void run();
    bool sendPending();
    void wake();

    const int m_fd;
    const int m_wakeFd;
    QString m_serial;
    QString m_firmware;

    std::mutex m_mutex;
    std::map<int, QImage> m_pendingImages;
    std::optional<int> m_pendingBrightness;
    std::atomic_bool m_stop = false;
    QList<bool> m_keys; // I/O thread only
    std::thread m_thread;
};
