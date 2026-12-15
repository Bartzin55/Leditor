// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine.h"
#include <QFileIconProvider>
#include <QFileInfo>
#include <QPixmap>

extern "C" Bytes ed_icon_png(size_t index);
extern "C" size_t ed_file_icon(Bytes extension);
extern "C" size_t ed_folder_icon(bool open);

class ExplorerIcons final : public QFileIconProvider {
public:
    static ExplorerIcons &shared() {
        static ExplorerIcons provider;
        return provider;
    }
    QIcon document(const QString &name) const {
        const auto extension = name.isEmpty() ? QByteArray("txt") : QFileInfo(name).suffix().toUtf8();
        return icons.at(ed_file_icon(slice(extension)));
    }
    QIcon icon(const QFileInfo &file) const override {
        return file.isDir() ? directory : document(file.fileName());
    }
private:
    // QFileSystemModel may query from its worker. Build once on the GUI thread.
    ExplorerIcons() {
        for (size_t i = 0; ; ++i) {
            const auto png = ed_icon_png(i);
            if (!png.len) break;
            QPixmap pixmap;
            pixmap.loadFromData(png.data, uint(png.len), "PNG");
            const auto small = pixmap.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            icons.append(QIcon(small));
            for (bool open : {false, true})
                if (i == ed_folder_icon(open))
                    directory.addPixmap(small, QIcon::Normal, open ? QIcon::On : QIcon::Off);
        }
    }
    QList<QIcon> icons;
    QIcon directory;
};
