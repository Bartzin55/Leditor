// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "text_area.h"
#include "language.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

inline QByteArrayView editorBytes(const TextArea &area) {
    return {static_cast<const char *>(area.SendScintillaPtrResult(QsciScintilla::SCI_GETCHARACTERPOINTER)),
            area.length()};
}
inline QByteArray contentHash(QByteArrayView contents, bool bom) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (bom) hash.addData(QByteArrayView("\xef\xbb\xbf", 3));
    hash.addData(contents);
    return hash.result();
}
inline bool sameDiskContents(const TextArea &area) {
    QFile input(area.path);
    if (!QFileInfo(input).isFile() || !input.open(QIODevice::ReadOnly)) return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&input) && hash.result() == area.diskHash;
}
inline QString writeDocument(TextArea &area, const QString &path, bool background) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) return file.errorString();
    const auto data = editorBytes(area);
    if ((area.bom && file.write("\xef\xbb\xbf", 3) != 3) || file.write(data.data(), data.size()) != data.size())
        return file.errorString();
    const auto digest = contentHash(data, area.bom);
    // Before committing a background write, verify the file still matches
    // the bytes this editor opened or last saved.
    if (background && !sameDiskContents(area))
        return Leditor::tr("File changed or is unavailable on disk. Use Save As to keep your edits.");
    if (!file.commit()) return file.errorString();
    area.diskHash = digest;
    area.autoError.clear();
    area.setModified(false);
    return {};
}
