// SPDX-License-Identifier: GPL-3.0-or-later
// Windows has a folder that is nowhere on the disk, with everything from the start menu, also the
// apps from its store. The names in there are what profiles keep.
#include "portable/systemapps.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QImage>

#include <windows.h>

#include <appmodel.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>

using Microsoft::WRL::ComPtr;
using namespace Qt::StringLiterals;

namespace
{
/** PKEY_Link_TargetParsingPath: the program that a link starts. */
constexpr PROPERTYKEY LinkTarget{{0xb9b4b3fc, 0x2b51, 0x4a42, {0xb5, 0xd8, 0x32, 0x41, 0x46, 0xaf, 0xcf, 0x25}}, 2};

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

/** Installed apps by the path of their program in small letters. */
QHash<QString, QString> &programs()
{
    static QHash<QString, QString> known;
    return known;
}

QString programOf(IShellItem *item)
{
    ComPtr<IShellItem2> link;
    wchar_t *text = nullptr;
    if (FAILED(item->QueryInterface(IID_PPV_ARGS(&link))) || FAILED(link->GetString(LinkTarget, &text))) {
        return {};
    }
    const QString path = QDir::fromNativeSeparators(QString::fromWCharArray(text)).toLower();
    CoTaskMemFree(text);
    return path;
}

/** The start menu also has websites, instructions and programs that remove others. */
bool isApp(const InstalledApps::Info &app)
{
    static const QStringList documents{u".url"_s, u".txt"_s, u".chm"_s, u".htm"_s, u".html"_s, u".pdf"_s, u".rtf"_s};
    const bool document = std::ranges::any_of(documents, [&app](const QString &end) {
        return app.id.endsWith(end, Qt::CaseInsensitive);
    });
    return !app.id.isEmpty() && !app.name.isEmpty() && !document && !app.id.startsWith("http"_L1) && !app.id.contains("\\unins"_L1, Qt::CaseInsensitive)
        && !app.name.startsWith("Uninstall "_L1);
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
    programs().clear();
    QList<InstalledApps::Info> apps;
    ComPtr<IShellItem> item;
    while (items->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        const InstalledApps::Info app{nameOf(item.Get(), SIGDN_PARENTRELATIVEPARSING), nameOf(item.Get(), SIGDN_NORMALDISPLAY), {}};
        if (isApp(app)) {
            apps.append(app);
            if (const QString program = programOf(item.Get()); !program.isEmpty() && !programs().contains(program)) {
                programs().insert(program, app.id);
            }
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

QString SystemApps::ofProcess(unsigned long process)
{
    const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle) {
        return {};
    }
    wchar_t text[1024];
    UINT32 length = UINT32(std::size(text));
    const bool fromStore = GetApplicationUserModelId(handle, &length, text) == ERROR_SUCCESS;
    const QString app = fromStore ? QString::fromWCharArray(text) : QString();
    DWORD size = DWORD(std::size(text));
    const bool hasPath = QueryFullProcessImageNameW(handle, 0, text, &size);
    CloseHandle(handle);
    if (fromStore || !hasPath) {
        return app;
    }
    if (programs().isEmpty()) {
        all();
    }
    const QString path = QDir::fromNativeSeparators(QString::fromWCharArray(text, int(size)));
    return programs().value(path.toLower(), QFileInfo(path).fileName());
}
