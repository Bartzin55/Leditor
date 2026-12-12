// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImageReader>
#include <QPainter>
#include <QScrollArea>

// Paint the visible region from the original image. At 800% a pre-scaled
// pixmap would cost up to 64 times the memory of the decoded image.
class ImageCanvas final : public QWidget {
    QImage source;
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(rect(), source);
    }
public:
    explicit ImageCanvas(QImage image) : source(std::move(image)) {
        setObjectName("imageCanvas");
    }
    void zoom(int percent) {
        resize((source.size() * (percent / 100.0)).expandedTo(QSize(1,1)));
        update();
    }
    static QImage load(const QString &path) {
        if (path.isEmpty()) return {};
        QImageReader reader(path);
        reader.setDecideFormatFromContent(true);
        const auto format = reader.format().toLower();
        if (format != "png" && format != "jpeg" && format != "jpg") return {};
        reader.setAutoTransform(true);
        return reader.read();
    }
};
