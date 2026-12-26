// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/iconlibrary.h"

#include <QCollator>
#include <QDir>
#include <QLoggingCategory>

#include <algorithm>

using Bridge::text;
using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcIcons, "kachel.icons", QtInfoMsg)

void IconLibrary::setFolders(const QString &folder, const QStringList &bundled)
{
    const QMutexLocker lock(&m_mutex);
    m_folder = folder;
    m_bundled = bundled;
    m_loaded = false;
}

void IconLibrary::load()
{
    if (m_loaded) {
        return;
    }
    m_loaded = true;
    m_packs.clear();
    // The first one with an ID counts, so users can replace the packs of the app.
    const QStringList folders = QStringList{m_folder} + m_bundled;
    for (const QString &folder : folders) {
        const QFileInfoList files = QDir(folder).entryInfoList({u"*.streamDeckIconPack"_s}, QDir::Files, QDir::Name);
        for (const QFileInfo &file : files) {
            try {
                auto pack = core::open_icon_pack(text(file.filePath()));
                const core::IconPackInfo info = pack->info();
                Pack about{.id = text(info.id), .name = text(info.name), .author = text(info.author), .version = text(info.version), .icons = info.icons, .own = folder == m_folder};
                m_packs.try_emplace(about.id, Entry{about, std::move(pack)});
            } catch (const rust::Error &problem) {
                qCWarning(lcIcons) << "Cannot read" << file.filePath() << "-" << problem.what();
            }
        }
    }
}

QList<IconLibrary::Pack> IconLibrary::packs()
{
    const QMutexLocker lock(&m_mutex);
    load();
    QList<Pack> list;
    for (const auto &[id, entry] : m_packs) {
        list.append(entry.about);
    }
    const QCollator collator;
    std::ranges::sort(list, [&collator](const Pack &a, const Pack &b) {
        return a.own != b.own ? a.own : collator.compare(a.name, b.name) < 0;
    });
    return list;
}

std::optional<IconLibrary::Pack> IconLibrary::pack(const QString &id)
{
    const QMutexLocker lock(&m_mutex);
    load();
    const auto found = m_packs.find(id);
    return found == m_packs.end() ? std::nullopt : std::optional(found->second.about);
}

IconLibrary::Error IconLibrary::install(const QString &file, QString *id, QString *detail)
{
    const QMutexLocker lock(&m_mutex);
    const core::IconPackResult result = core::install_icon_pack(text(file), text(m_folder));
    *id = text(result.id);
    *detail = text(result.detail);
    m_loaded = m_loaded && result.id.empty();
    return !result.id.empty() ? Error::None : result.encrypted ? Error::Encrypted : Error::Unreadable;
}

bool IconLibrary::remove(const QString &id)
{
    const QMutexLocker lock(&m_mutex);
    m_loaded = false;
    return core::remove_icon_pack(text(m_folder), text(id));
}

QList<int> IconLibrary::search(const QString &pack, const QString &words)
{
    const QMutexLocker lock(&m_mutex);
    load();
    QList<int> icons;
    if (const auto found = m_packs.find(pack); found != m_packs.end()) {
        for (const auto icon : found->second.pack->search(text(words))) {
            icons.append(int(icon));
        }
    }
    return icons;
}

QString IconLibrary::iconName(const QString &pack, int icon)
{
    const QMutexLocker lock(&m_mutex);
    const auto found = m_packs.find(pack);
    return found == m_packs.end() || icon < 0 ? QString() : text(found->second.pack->icon_name(size_t(icon)));
}

QByteArray IconLibrary::data(const QString &pack, int icon)
{
    const QMutexLocker lock(&m_mutex);
    const auto found = m_packs.find(pack);
    if (found == m_packs.end() || icon < 0) {
        return {};
    }
    const rust::Vec<uint8_t> data = found->second.pack->data(size_t(icon));
    return QByteArray(reinterpret_cast<const char *>(data.data()), qsizetype(data.size()));
}
