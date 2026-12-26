// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/iconmodel.h"

#include "core/imageloader.h"

#include <algorithm>

using namespace Qt::StringLiterals;

IconModel::IconModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

IconLibrary *IconModel::library()
{
    return &m_library;
}

QVariantList IconModel::packs()
{
    QVariantList list;
    if (!m_open) {
        return list;
    }
    const auto packs = m_library.packs();
    for (const IconLibrary::Pack &pack : packs) {
        list.append(QVariantMap{{u"id"_s, pack.id}, {u"name"_s, pack.name}, {u"author"_s, pack.author}, {u"version"_s, pack.version}, {u"icons"_s, pack.icons}, {u"own"_s, pack.own}});
    }
    return list;
}

void IconModel::open()
{
    if (!m_open) {
        m_open = true;
        Q_EMIT packsChanged();
    }
    if (!m_library.pack(m_pack)) {
        const auto packs = m_library.packs();
        m_pack = packs.isEmpty() ? QString() : packs.first().id;
        Q_EMIT packChanged();
    }
    filter();
}

QString IconModel::pack() const
{
    return m_pack;
}

void IconModel::setPack(const QString &id)
{
    if (id != m_pack) {
        m_pack = id;
        filter();
        Q_EMIT packChanged();
    }
}

void IconModel::show(const QString &id)
{
    ++m_revision;
    m_open = true;
    m_pack = id;
    Q_EMIT packsChanged();
    Q_EMIT packChanged();
    filter();
}

void IconModel::remove(const QString &id)
{
    m_library.remove(id);
    ++m_revision;
    Q_EMIT packsChanged();
    open();
}

QString IconModel::filterText() const
{
    return m_text;
}

void IconModel::setFilterText(const QString &text)
{
    if (text != m_text) {
        m_text = text;
        filter();
        Q_EMIT filterTextChanged();
    }
}

void IconModel::filter()
{
    beginResetModel();
    m_icons = m_library.search(m_pack, m_text);
    endResetModel();
}

int IconModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_icons.size());
}

QVariant IconModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const int icon = m_icons.at(index.row());
    switch (role) {
    case NumberRole:
        return icon;
    case Qt::DisplayRole:
    case NameRole:
        return m_library.iconName(m_pack, icon);
    case SourceRole:
        return u"image://iconlibrary/%1/%2/"_s.arg(m_revision).arg(icon) + QString::fromLatin1(QUrl::toPercentEncoding(m_pack));
    default:
        return {};
    }
}

QHash<int, QByteArray> IconModel::roleNames() const
{
    return {{NumberRole, "number"}, {NameRole, "name"}, {SourceRole, "source"}};
}

bool IconModel::isIconPackFile(const QUrl &file)
{
    return file.isLocalFile() && file.path().endsWith(".streamDeckIconPack"_L1, Qt::CaseInsensitive);
}

IconProvider::IconProvider(IconLibrary *library)
    : QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading)
    , m_library(library)
{
}

QImage IconProvider::requestImage(const QString &id, QSize *size, const QSize &requested)
{
    const QByteArray data = m_library->data(QUrl::fromPercentEncoding(id.section(u'/', 2).toUtf8()), id.section(u'/', 1, 1).toInt());
    const QSize wanted(std::clamp(requested.width(), 16, 512), std::clamp(requested.height(), 16, 512));
    QImage image = ImageLoader::decode(data, wanted);
    if (image.isNull()) {
        image = QImage(wanted, QImage::Format_ARGB32_Premultiplied); // an error would only fill the log
        image.fill(Qt::transparent);
    }
    *size = image.size();
    return image;
}
