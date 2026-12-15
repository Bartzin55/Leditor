// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QAbstractScrollArea>
#include <QCache>
#include <QImage>
#include <QMap>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfSelection>

class PdfView final : public QAbstractScrollArea {
public:
    explicit PdfView(QWidget *parent = nullptr);
    bool load(const QString &path);
    void zoom(int percent);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void scrollContentsBy(int, int) override { viewport()->update(); }
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool event(QEvent *) override;

private:
    struct Position { int page; QPointF point; };
    QPdfDocument document;
    QVector<QSizeF> points;
    QVector<QRect> pages;
    QCache<quint64, QImage> tiles{32 * 1024 * 1024};
    QMap<int, QPdfSelection> selected, dragText;
    Position anchor{-1, {}};
    qreal scale = 96.0 / 72.0;
    qreal pixelRatio = 1;
    void layoutPages();
    QPoint offset() const;
    int pageAt(int y) const;
    Position position(QPoint mouse) const;
    void selectTo(QPoint mouse);
    void drawPage(QPainter &painter, int page, const QRect &visible);
};
