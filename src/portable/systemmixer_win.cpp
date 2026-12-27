// SPDX-License-Identifier: GPL-3.0-or-later
#include "portable/systemapps.h"
#include "portable/systemmixer.h"

#include <windows.h>

#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <cmath>
#include <functional>

using Microsoft::WRL::ComPtr;

namespace
{
ComPtr<IMMDevice> device(EDataFlow direction)
{
    static const HRESULT ready = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); // stays for as long as Kachel runs
    Q_UNUSED(ready)
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> found;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)))) {
        devices->GetDefaultAudioEndpoint(direction, eConsole, &found);
    }
    return found;
}

template<typename T>
ComPtr<T> open(EDataFlow direction)
{
    ComPtr<T> part;
    if (const ComPtr<IMMDevice> found = device(direction)) {
        found->Activate(__uuidof(T), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(part.GetAddressOf()));
    }
    return part;
}

/** Every app that plays or recently played something. An app can have several sounds. */
void forEachApp(const std::function<void(const InstalledApps::Info &, ISimpleAudioVolume *)> &visit)
{
    ComPtr<IAudioSessionEnumerator> sessions;
    const auto manager = open<IAudioSessionManager2>(eRender);
    int count = 0;
    if (!manager || FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&count))) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> session;
        ComPtr<IAudioSessionControl2> details;
        ComPtr<ISimpleAudioVolume> volume;
        AudioSessionState state = AudioSessionStateInactive;
        DWORD process = 0;
        if (FAILED(sessions->GetSession(i, &session)) || FAILED(session.As(&details)) || FAILED(session.As(&volume)) || FAILED(session->GetState(&state))
            || state != AudioSessionStateActive || details->IsSystemSoundsSession() == S_OK || FAILED(details->GetProcessId(&process))) {
            continue;
        }
        if (const QString app = SystemApps::ofProcess(process); !app.isEmpty()) {
            visit(InstalledApps::find(app), volume.Get());
        }
    }
}

int toPercent(float volume)
{
    return int(std::lround(volume * 100));
}
}

QMap<QString, AudioMixer::Level> SystemMixer::read()
{
    QMap<QString, Level> levels;
    float volume = 0;
    BOOL muted = FALSE;
    for (const bool input : {false, true}) {
        const auto endpoint = open<IAudioEndpointVolume>(input ? eCapture : eRender);
        if (endpoint && SUCCEEDED(endpoint->GetMasterVolumeLevelScalar(&volume)) && SUCCEEDED(endpoint->GetMute(&muted))) {
            levels.insert(input ? Input : Output, Level{toPercent(volume), muted != FALSE, {}});
        }
    }
    forEachApp([&](const InstalledApps::Info &app, ISimpleAudioVolume *sound) {
        if (SUCCEEDED(sound->GetMasterVolume(&volume)) && SUCCEEDED(sound->GetMute(&muted))) {
            levels.insert(app.name, Level{toPercent(volume), muted != FALSE, app.icon});
        }
    });
    return levels;
}

void SystemMixer::write(const QString &target, std::optional<int> percent, std::optional<bool> muted)
{
    if (target == Output || target == Input) {
        if (const auto endpoint = open<IAudioEndpointVolume>(target == Input ? eCapture : eRender)) {
            if (percent) {
                endpoint->SetMasterVolumeLevelScalar(float(*percent) / 100, nullptr);
            }
            if (muted) {
                endpoint->SetMute(*muted, nullptr);
            }
        }
        return;
    }
    forEachApp([&](const InstalledApps::Info &app, ISimpleAudioVolume *sound) {
        if (app.name != target) {
            return;
        }
        if (percent) {
            sound->SetMasterVolume(float(*percent) / 100, nullptr);
        }
        if (muted) {
            sound->SetMute(*muted, nullptr);
        }
    });
}
