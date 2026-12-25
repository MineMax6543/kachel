// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/pulsemixer.h"

#include <PulseAudioQt/Client>
#include <PulseAudioQt/Context>
#include <PulseAudioQt/Sink>
#include <PulseAudioQt/SinkInput>
#include <PulseAudioQt/Source>

#include <PulseAudioQt/server.h>

#include <algorithm>
#include <chrono>
#include <functional>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
namespace Pulse = PulseAudioQt;

namespace
{
/** Streams of apps carry the app's name; the name of the stream itself is often “Playback”. */
QString appName(const Pulse::Stream *stream)
{
    if (stream->isVirtualStream()) {
        return {}; // belongs to an effect or a virtual device
    }
    const QString name = stream->properties()[u"application.name"_s].toString();
    return name.isEmpty() && stream->client() ? stream->client()->name() : name;
}
}

PulseMixer::PulseMixer(QObject *parent)
    : AudioMixer(parent)
{
    m_changed.setSingleShot(true);
    m_changed.setInterval(20ms);
    connect(&m_changed, &QTimer::timeout, this, &AudioMixer::changed);
}

void PulseMixer::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    Pulse::Context::setApplicationId(u"org.kachel.kachel"_s);
    Pulse::Context *context = Pulse::Context::instance();
    const auto update = [this] {
        m_changed.start();
    };
    connect(context->server(), &Pulse::Server::defaultSinkChanged, this, update);
    connect(context->server(), &Pulse::Server::defaultSourceChanged, this, update);
    connect(context, &Pulse::Context::sinkAdded, this, &PulseMixer::follow);
    connect(context, &Pulse::Context::sourceAdded, this, &PulseMixer::follow);
    const auto followApp = [this](Pulse::SinkInput *input) {
        follow(input);
        // The name of the app can arrive after the stream.
        connect(input, &Pulse::Stream::clientChanged, &m_changed, qOverload<>(&QTimer::start));
        connect(input, &Pulse::PulseObject::propertiesChanged, &m_changed, qOverload<>(&QTimer::start));
    };
    connect(context, &Pulse::Context::sinkInputAdded, this, followApp);
    connect(context, &Pulse::Context::sinkRemoved, this, update);
    connect(context, &Pulse::Context::sourceRemoved, this, update);
    connect(context, &Pulse::Context::sinkInputRemoved, this, update);
    // The context is shared and may already know some.
    const auto sinks = context->sinks();
    std::ranges::for_each(sinks, std::bind_front(&PulseMixer::follow, this));
    const auto sources = context->sources();
    std::ranges::for_each(sources, std::bind_front(&PulseMixer::follow, this));
    const auto inputs = context->sinkInputs();
    std::ranges::for_each(inputs, followApp);
}

void PulseMixer::follow(Pulse::VolumeObject *object)
{
    connect(object, &Pulse::VolumeObject::volumeChanged, &m_changed, qOverload<>(&QTimer::start));
    connect(object, &Pulse::VolumeObject::mutedChanged, &m_changed, qOverload<>(&QTimer::start));
    m_changed.start();
}

QList<Pulse::VolumeObject *> PulseMixer::find(const QString &target) const
{
    if (!m_started || target.isEmpty()) {
        return {};
    }
    const Pulse::Context *context = Pulse::Context::instance();
    QList<Pulse::VolumeObject *> found;
    if (target == Output) {
        found.append(context->server()->defaultSink());
    } else if (target == Input) {
        found.append(context->server()->defaultSource());
    } else {
        const auto inputs = context->sinkInputs();
        for (Pulse::SinkInput *input : inputs) {
            if (input->hasVolume() && appName(input) == target) {
                found.append(input);
            }
        }
    }
    found.removeAll(nullptr);
    return found;
}

std::optional<AudioMixer::Level> PulseMixer::level(const QString &target) const
{
    const auto found = find(target);
    if (found.isEmpty()) {
        return std::nullopt;
    }
    const Pulse::VolumeObject *object = found.first();
    return Level{int(qRound64(double(object->volume()) * 100 / double(Pulse::normalVolume()))), object->isMuted(), object->iconName()};
}

void PulseMixer::setVolume(const QString &target, int percent)
{
    const auto found = find(target);
    for (Pulse::VolumeObject *object : found) {
        object->setVolume(qRound64(double(percent) * double(Pulse::normalVolume()) / 100));
    }
}

void PulseMixer::setMuted(const QString &target, bool muted)
{
    const auto found = find(target);
    for (Pulse::VolumeObject *object : found) {
        object->setMuted(muted);
    }
}

QStringList PulseMixer::apps() const
{
    if (!m_started) {
        return {};
    }
    QStringList names;
    const auto inputs = Pulse::Context::instance()->sinkInputs();
    for (const Pulse::SinkInput *input : inputs) {
        if (const QString name = appName(input); !name.isEmpty()) {
            names.append(name);
        }
    }
    names.removeDuplicates();
    names.sort(Qt::CaseInsensitive);
    return names;
}
