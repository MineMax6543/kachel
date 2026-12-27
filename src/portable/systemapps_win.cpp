// SPDX-License-Identifier: GPL-3.0-or-later
// Windows has a folder that is nowhere on the disk, with everything from the start menu, also the
// apps from its store. The names in there are what profiles keep.
#include "portable/systemapps.h"

#include <QImage>

#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
using namespace Qt::StringLiterals;

namespace
{
/** Everything here needs it, and tests have no window system that did it already. */
class Com
{
public:
    Com()
        : m_ready(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    {
    }
    ~Com()
    {
        if (m_ready) {
            CoUninitialize();
        }
    }
    Q_DISABLE_COPY_MOVE(Com)

private:
    const bool m_ready;
};

QString nameOf(IShellItem *item, SIGDN kind)
{
    wchar_t *text = nullptr;
    if (FAILED(item->GetDisplayName(kind, &text))) {
        return {};
    }
    const QString name = QString::fromWCharArray(text);
    CoTaskMemFree(text);
    return name;
}

std::wstring address(const QString &id)
{
    return ("shell:AppsFolder\\"_L1 + id).toStdWString();
}
}

QList<InstalledApps::Info> SystemApps::all()
{
    const Com com;
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> items;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder)))
        || FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)))) {
        return {};
    }
    QList<InstalledApps::Info> apps;
    ComPtr<IShellItem> item;
    while (items->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        const InstalledApps::Info app{nameOf(item.Get(), SIGDN_PARENTRELATIVEPARSING), nameOf(item.Get(), SIGDN_NORMALDISPLAY), {}};
        // The start menu also has links to websites.
        if (!app.id.isEmpty() && !app.name.isEmpty() && !app.id.startsWith("http"_L1)) {
            apps.append(app);
        }
    }
    return apps;
}

QString SystemApps::icon(const QString &id)
{
    const Com com;
    ComPtr<IShellItemImageFactory> pictures;
    HBITMAP bitmap = nullptr;
    if (FAILED(SHCreateItemFromParsingName(address(id).c_str(), nullptr, IID_PPV_ARGS(&pictures))) || FAILED(pictures->GetImage(SIZE{128, 128}, SIIGBF_ICONONLY, &bitmap))) {
        return {};
    }
    const QImage image = QImage::fromHBITMAP(bitmap);
    DeleteObject(bitmap);
    return InstalledApps::keepIcon(id, image);
}

bool SystemApps::start(const QString &id)
{
    const Com com;
    const std::wstring file = address(id);
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_FLAG_NO_UI;
    info.lpFile = file.c_str();
    info.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&info);
}
