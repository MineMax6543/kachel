// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QQuickPaintedItem>
#include <QtQmlIntegration>

/** Shows a picture with the rounded corners of a deck key. */
class KeyImage : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QImage image READ image WRITE setImage NOTIFY imageChanged)
    /** Seen where the picture is transparent. */
    Q_PROPERTY(QColor backdrop MEMBER m_backdrop NOTIFY lookChanged)
    /** Of the corners, as a share of the width. */
    Q_PROPERTY(double roundness MEMBER m_roundness NOTIFY lookChanged)
public:
    explicit KeyImage(QQuickItem *parent = nullptr);

    QImage image() const;
    void setImage(const QImage &image);
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void imageChanged();
    void lookChanged();

private:
    QImage m_image;
    QColor m_backdrop = Qt::black;
    double m_roundness = 0.13;
};
