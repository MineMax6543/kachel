// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/iconlibrary.h"

#include <QAbstractListModel>
#include <QQuickImageProvider>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration>

/** The icons of one pack that match a search, and the packs to choose from. */
class IconModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    /** Objects with id, name, author, version, icons (a number) and own (whether it can be removed). Empty until open(). */
    Q_PROPERTY(QVariantList packs READ packs NOTIFY packsChanged)
    Q_PROPERTY(QString pack READ pack WRITE setPack NOTIFY packChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
public:
    enum Role { NumberRole = Qt::UserRole, NameRole, SourceRole };

    explicit IconModel(QObject *parent = nullptr);

    IconLibrary *library();

    QVariantList packs();
    QString pack() const;
    void setPack(const QString &id);
    QString filterText() const;
    void setFilterText(const QString &text);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** Reads the packs if that has not happened yet, and lists the icons of one. */
    Q_INVOKABLE void open();
    Q_INVOKABLE void remove(const QString &id);
    /** To be called after a pack was added. Lists its icons. */
    void show(const QString &id);

    static bool isIconPackFile(const QUrl &file);

Q_SIGNALS:
    void packsChanged();
    void packChanged();
    void filterTextChanged();

private:
    void filter();

    mutable IconLibrary m_library;
    bool m_open = false; ///< Until then nothing is read, because most sessions do not need any icons.
    QString m_pack;
    QString m_text;
    QList<int> m_icons;
    int m_revision = 0; ///< part of the addresses, because the same numbers may mean other icons later
};

/** Draws icons for image://iconlibrary/<revision>/<number>/<pack>, outside of the main thread. */
class IconProvider : public QQuickImageProvider
{
public:
    explicit IconProvider(IconLibrary *library);
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;

private:
    IconLibrary *const m_library;
};
