// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "language.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <filesystem>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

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
inline bool validName(const QString &name) {
    if (name.trimmed().isEmpty() || name == "." || name == ".." ||
        name.contains('/') || name.contains(QChar::Null)) return false;
#ifdef Q_OS_WIN
    static const QRegularExpression reserved(R"(^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$))",
                                               QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression forbidden(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]"));
    if (name.endsWith('.') || name.endsWith(' ') || reserved.match(name).hasMatch() ||
        forbidden.match(name).hasMatch()) return false;
#endif
    return true;
}
inline bool occupied(const QString &path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}
// An existence check alone allows another process to create the destination before rename.
inline QString renameExclusive(const QString &from, const QString &to) {
#ifdef Q_OS_WIN
    if (MoveFileExW(reinterpret_cast<LPCWSTR>(from.utf16()), reinterpret_cast<LPCWSTR>(to.utf16()), 0)) return {};
    const std::error_code error(GetLastError(), std::system_category());
#else
    if (::syscall(SYS_renameat2, AT_FDCWD, QFile::encodeName(from).constData(),
                  AT_FDCWD, QFile::encodeName(to).constData(), 1U) == 0) return {};
    const std::error_code error(errno, std::generic_category());
#endif
    return QString::fromLocal8Bit(error.message().c_str());
}
inline QString transfer(const QString &from, const QString &to, bool move) {
    namespace fs = std::filesystem;
    const QFileInfo source(from), dest(to);
    if (!occupied(from) || QDir(from).isRoot() || !validName(dest.fileName()))
        return Leditor::tr("Invalid source or file name.");
    if (occupied(to)) return Leditor::tr("An item with that name already exists.");
    const auto parent = dest.dir().canonicalPath();
    if (parent.isEmpty() || (source.isDir() && inside(parent, source.canonicalFilePath())))
        return Leditor::tr("Choose a destination outside the source folder.");
    if (move) return renameExclusive(from, to);
    QTemporaryDir stage(QDir(parent).filePath(".leditor-copy-XXXXXX"));
    if (!stage.isValid()) return stage.errorString();
    const auto copy = stage.filePath("item");
    std::error_code error;
    fs::copy(source.filesystemFilePath(), QFileInfo(copy).filesystemFilePath(),
             fs::copy_options::recursive | fs::copy_options::copy_symlinks, error);
    if (error) return QString::fromLocal8Bit(error.message().c_str());
    return renameExclusive(copy, to);
}
inline QString duplicatePath(const QString &path) {
    const QFileInfo info(path);
    const QString suffix = info.suffix().isEmpty() || info.completeBaseName().isEmpty()
                               ? QString() : "." + info.suffix();
    const QString stem = info.fileName().chopped(suffix.size());
    for (qint64 n = 2; ; ++n) {
        const auto next = info.dir().filePath(stem + "-" + QString::number(n) + suffix);
        if (!occupied(next)) return next;
    }
}
}
