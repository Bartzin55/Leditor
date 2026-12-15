// SPDX-License-Identifier: GPL-3.0-or-later
#include "fonts.h"
#include "bridge.h"
#include <QFontDatabase>
#include <QRawFont>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <algorithm>
#include <utility>

namespace {
struct FontAsset { Bytes name, data, license; };
extern "C" FontAsset ed_font_asset(size_t index);

// Only publish completed files. QTemporaryFile::rename refuses to overwrite
// existing destinations, including a file created by a concurrent launch.
bool install(const QString &path, Bytes data) {
    if (QFileInfo::exists(path)) return true;
    QTemporaryFile file(path + ".XXXXXX");
    if (!file.open() || file.write(reinterpret_cast<const char *>(data.data), data.len) != qint64(data.len)
            || !file.flush()) return false;
    file.close();
    if (!file.rename(path)) return QFileInfo::exists(path);
    file.setAutoRemove(false);
    return true;
}

bool uniformWidths(const QRawFont &raw) {
    if (!raw.isValid()) return false;
    QString sample;
    for (int c = 32; c < 127; ++c)
        if (raw.supportsCharacter(c)) sample.append(QChar(c));
    if (sample.size() < 3) return false;
    const auto widths = raw.advancesForGlyphIndexes(raw.glyphIndexesForString(sample));
    if (widths.isEmpty() || widths.front().x() <= 0) return false;
    for (const auto &advance : widths)
        if (qAbs(advance.x() - widths.front().x()) > 0.05) return false;
    return true;
}

bool fontFile(const QString &filename) {
    return filename.endsWith(".ttf", Qt::CaseInsensitive) || filename.endsWith(".otf", Qt::CaseInsensitive);
}
}

// FixedFont can resolve to the desktop's proportional UI font. Ask the
// platform for its generic monospace face, then pin a verified real family
// so that Scintilla can recreate it from the family name alone.
QFont systemMonospace() {
    static const auto resolved = [] {
        QFont base = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        QStringList choices;
#ifdef Q_OS_LINUX
        choices << QStringLiteral("monospace");
#endif
        choices << base.family() << QStringLiteral("JetBrains Mono");
        for (const auto &name : choices) {
            QFont probe(name);
            probe.setPixelSize(64);
            probe.setHintingPreference(QFont::PreferNoHinting);
            const auto raw = QRawFont::fromFont(probe);
            if (!uniformWidths(raw)) continue;
            probe.setFamily(raw.familyName());
            if (!uniformWidths(QRawFont::fromFont(probe))) continue;
            base.setFamily(raw.familyName());
            base.setStyleName({});
            return base;
        }
        // The on-disk font may have been replaced or damaged.
        for (size_t i = 0; ; ++i) {
            const auto asset = ed_font_asset(i);
            if (!asset.name.len) break;
            auto bytes = QByteArray::fromRawData(reinterpret_cast<const char *>(asset.data.data), asset.data.len);
            if (!uniformWidths(QRawFont(bytes,64,QFont::PreferNoHinting))) continue;
            const auto id = QFontDatabase::addApplicationFontFromData(bytes);
            if (id < 0) continue;
            base.setFamily(QFontDatabase::applicationFontFamilies(id).first());
            return base;
        }
        base.setStyleHint(QFont::Monospace);
        base.setFixedPitch(true);
        return base;
    }();
    return resolved;
}

FontCatalog::FontCatalog() :
    directory(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Leditor/fonts") {
    writable = directory.mkpath(".");
    for (size_t i = 0; ; ++i) {
        const auto asset = ed_font_asset(i);
        if (!asset.name.len) break;
        const auto name = QString::fromUtf8(reinterpret_cast<const char *>(asset.name.data), asset.name.len);
        if (!install(directory.filePath(name + ".OFL.txt"), asset.license) ||
            !install(directory.filePath(name), asset.data)) {
            writable = false;
            embedded.insert(name, QByteArray::fromRawData(reinterpret_cast<const char *>(asset.data.data), asset.data.len));
        }
    }
    refresh();
}

FontCatalog::Face FontCatalog::load(const QByteArray &bytes) {
    Face face;
    if (bytes.isEmpty()) return face;
    // Some monospaced fonts lack a fixed-pitch flag. Check the actual file
    // before registration so a system fallback cannot disguise bad input.
    QRawFont raw(bytes, 64, QFont::PreferNoHinting);
    if (!uniformWidths(raw)) return face;
    face.id = QFontDatabase::addApplicationFontFromData(bytes);
    if (face.id >= 0) face.family = QFontDatabase::applicationFontFamilies(face.id).value(0);
    return face;
}

void FontCatalog::refresh() {
    QMap<QString, Face> next;
    for (const auto &info : directory.entryInfoList(QDir::Files | QDir::NoSymLinks)) {
        const auto key = info.fileName();
        if (!fontFile(key) || !info.isFile()) continue;
        const auto old = files.value(key);
        if (old.modified == info.lastModified() && old.size == info.size()) {
            next.insert(key, files.take(key));
            continue;
        }
        QFile input(info.absoluteFilePath());
        Face face;
        if (input.open(QIODevice::ReadOnly)) {
            // Ignore unrelated or malformed files without buffering their entire contents.
            const auto signature = input.peek(4);
            if (signature == "OTTO" || signature == QByteArray("\0\1\0\0",4) || signature == "true")
                face = load(input.readAll());
        }
        face.size = info.size();
        face.modified = info.lastModified();
        next.insert(key,face);
    }
    for (auto it = embedded.cbegin(); it != embedded.cend(); ++it)
        if (!next.contains(it.key()))
            next.insert(it.key(), files.contains(it.key()) ? files.take(it.key()) : load(it.value()));
    for (const auto &stale : std::as_const(files))
        if (stale.id >= 0) QFontDatabase::removeApplicationFont(stale.id);
    files.swap(next);
}

QStringList FontCatalog::families() const {
    QStringList names;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const auto label = it->family.isEmpty() ? it.key() : it->family;
        if (!names.contains(label,Qt::CaseInsensitive)) names.append(label);
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

bool FontCatalog::supports(const QString &family) const {
    if (family.isEmpty()) return true;
    return std::any_of(files.cbegin(),files.cend(),[&](const Face &face){ return face.family == family; });
}
