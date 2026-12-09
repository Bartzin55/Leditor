// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QCborArray>
#include <QCborMap>
#include <QDir>
#include <QFile>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>

class Session {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString file = QDir(dir).filePath("session.cbor");
    QLockFile lock{file + ".lock"};
public:
    QString error;
    bool owned() const { return lock.isLocked(); }
    bool acquire() {
        if (owned()) return true;
        lock.setStaleLockTime(0);
        return QDir().mkpath(dir) && lock.tryLock(0);
    }
    void disable() {
        if (owned()) {
            QFile::remove(file);
            lock.unlock();
        }
    }
    bool read(QCborMap &data) {
        QFile input(file);
        if (!input.exists()) return true;
        if (!input.open(QIODevice::ReadOnly)) { error = input.errorString(); return false; }
        QCborParserError parse;
        const auto root = QCborValue::fromCbor(input.readAll(), &parse);
        data = root.toMap();
        if (parse.error != QCborError::NoError || data.value(QStringLiteral("version")).toInteger() != 1 ||
            !data.value(QStringLiteral("tabs")).isArray()) {
            error = file;
            return false;
        }
        return true;
    }
    void release() { if (owned()) lock.unlock(); }
    bool write(const QCborMap &data) {
        QSaveFile output(file);
        if (output.open(QIODevice::WriteOnly)) {
#ifndef Q_OS_WIN
            if (!output.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
                error = output.errorString();
                return false;
            }
#endif
            const auto bytes = QCborValue(data).toCbor();
            if (output.write(bytes) == bytes.size() && output.commit()) { error.clear(); return true; }
        }
        error = output.errorString();
        return false;
    }
};
