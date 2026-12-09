// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QFileIconProvider>
#include <QMimeDatabase>
#include <QPainter>
#include <QHash>

class ExplorerIcons : public QFileIconProvider {
public:
    ExplorerIcons() : directory(folderIcon()) {
        // QFileSystemModel can request icons from its worker thread. Construct
        // the pixmaps on the GUI thread and share only the finished icons.
        for (const auto &mark : QStringList{"01","▷","♪","◇","Z","≡"}) {
            QPixmap pix(24,24); pix.fill(Qt::transparent);
            QPainter p(&pix); p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen); p.setBrush(QColor("#51a7d3"));
            p.drawPolygon(QPolygon({{4,1},{15,1},{20,6},{20,23},{4,23}}));
            p.setBrush(QColor("#23516c")); p.drawPolygon(QPolygon({{15,1},{20,6},{15,6}}));
            p.setPen(QColor("#112a37")); QFont f=p.font(); f.setBold(true); f.setPixelSize(13); p.setFont(f);
            p.drawText(QRect(4,6,16,16),Qt::AlignCenter,mark); p.end();
            cache.insert(mark,QIcon(pix));
        }
    }
    QIcon icon(const QFileInfo &file) const override {
        if (file.isDir()) return directory;
        const auto mime = QMimeDatabase().mimeTypeForFile(file, QMimeDatabase::MatchExtension);
        const QString name = mime.name();
        QString mark = "01";
        if (name.startsWith("video/")) mark = "▷";
        else if (name.startsWith("audio/")) mark = "♪";
        else if (name.startsWith("image/")) mark = "◇";
        else if (name.contains("zip") || name.contains("tar") || name.contains("rar") ||
                 name.contains("compressed") || name.contains("7z") || name.contains("xz")) mark = "Z";
        else if (name.startsWith("text/") || mime.inherits("text/plain") || name.endsWith("json")) mark = "≡";
        return cache.value(mark);
    }
private:
    QHash<QString,QIcon> cache;
    QIcon directory;
    static QIcon folderIcon() {
        static const QIcon icon = [] {
            QIcon result;
            for (bool open : {false,true}) {
                QPixmap pix(24,24); pix.fill(Qt::transparent);
                QPainter p(&pix); p.setPen(Qt::NoPen); p.setBrush(QColor("#aebbc5"));
                p.drawRoundedRect(2,4,9,6,1,1); p.drawRoundedRect(2,7,20,14,1,1);
                if (open) { p.setBrush(QColor("#77add0")); p.drawPolygon(QPolygon({{2,20},{5,10},{23,10},{20,21}})); }
                p.end(); result.addPixmap(pix,QIcon::Normal,open ? QIcon::On : QIcon::Off);
            }
            return result;
        }();
        return icon;
    }
};
