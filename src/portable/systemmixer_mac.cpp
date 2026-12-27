// SPDX-License-Identifier: GPL-3.0-or-later
#include "portable/systemmixer.h"

#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>

#include <cmath>

namespace
{
template<typename T>
std::optional<T> get(AudioObjectID object, AudioObjectPropertySelector what, AudioObjectPropertyScope scope)
{
    const AudioObjectPropertyAddress address{what, scope, 0};
    T value{};
    UInt32 size = sizeof(value);
    if (!AudioObjectHasProperty(object, &address) || AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value) != noErr) {
        return {};
    }
    return value;
}

template<typename T>
void set(AudioObjectID object, AudioObjectPropertySelector what, AudioObjectPropertyScope scope, T value)
{
    const AudioObjectPropertyAddress address{what, scope, 0};
    if (AudioObjectHasProperty(object, &address)) {
        AudioObjectSetPropertyData(object, &address, 0, nullptr, sizeof(value), &value);
    }
}

AudioObjectID device(bool input)
{
    return get<AudioObjectID>(kAudioObjectSystemObject, input ? kAudioHardwarePropertyDefaultInputDevice : kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal).value_or(kAudioObjectUnknown);
}

AudioObjectPropertyScope scopeOf(bool input)
{
    return input ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput;
}
}

QMap<QString, AudioMixer::Level> SystemMixer::read()
{
    QMap<QString, Level> levels;
    for (const bool input : {false, true}) {
        const AudioObjectID object = device(input);
        // Some have no volume of their own, such as screens.
        if (const auto volume = get<Float32>(object, kAudioHardwareServiceDeviceProperty_VirtualMainVolume, scopeOf(input))) {
            const bool muted = get<UInt32>(object, kAudioDevicePropertyMute, scopeOf(input)).value_or(0) != 0;
            levels.insert(input ? Input : Output, Level{int(std::lround(*volume * 100)), muted, {}});
        }
    }
    return levels;
}

void SystemMixer::write(const QString &target, std::optional<int> percent, std::optional<bool> muted)
{
    if (target != Output && target != Input) {
        return;
    }
    const bool input = target == Input;
    const AudioObjectID object = device(input);
    if (percent) {
        set(object, kAudioHardwareServiceDeviceProperty_VirtualMainVolume, scopeOf(input), Float32(*percent) / 100);
    }
    if (muted) {
        set(object, kAudioDevicePropertyMute, scopeOf(input), UInt32(*muted));
    }
}
