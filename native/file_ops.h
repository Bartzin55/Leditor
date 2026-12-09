// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "language.h"
#include <QDir>
#include <QFileInfo>
extern "C" {
Bytes ed_transfer(Bytes,Bytes,bool);
void ed_bytes_free(Bytes);
}
namespace fileops {
inline bool inside(const QString &path, const QString &root) {
    if (path.isEmpty() || root.isEmpty()) return false;
    const auto rel = QDir(root).relativeFilePath(path);
    return !QDir::isAbsolutePath(rel) && rel != ".." && !rel.startsWith("../");
}
inline QString rebased(const QString &path, const QString &from, const QString &to) {
    if (!inside(path, from)) return path;
    if (to.isEmpty()) return {};
    return QDir::cleanPath(QDir(to).filePath(QDir(from).relativeFilePath(path)));
}
inline Bytes utf8(QByteArrayView b) {return {reinterpret_cast<const uint8_t *>(b.data()),size_t(b.size())};}
inline QByteArray take(Bytes b) {
    QByteArray value(reinterpret_cast<const char *>(b.data),qsizetype(b.len));
    ed_bytes_free(b);
    return value;
}
inline bool occupied(const QString &path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}
inline QString transfer(const QString &from,const QString &to,bool move) {
    const auto message = take(ed_transfer(utf8(from.toUtf8()),utf8(to.toUtf8()),move));
    if (message == "Invalid source or file name.") return Leditor::tr("Invalid source or file name.");
    if (message == "An item with that name already exists.") return Leditor::tr("An item with that name already exists.");
    if (message == "Choose a destination outside the source folder.") return Leditor::tr("Choose a destination outside the source folder.");
    return QString::fromUtf8(message);
}
}
