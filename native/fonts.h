// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDateTime>
#include <QDir>
#include <QFont>
#include <QMap>
#include <QStringList>

QFont systemMonospace();

class FontCatalog {
    struct Face {
        QDateTime modified;
        qint64 size = 0;
        int id = -1;
        QString family;
    };
    QDir directory;
    QMap<QString, Face> files;
    QMap<QString, QByteArray> embedded;
    bool writable = true;
    static Face load(const QByteArray &bytes);
public:
    FontCatalog();
    void refresh();
    QStringList families() const;
    bool supports(const QString &family) const;
    bool installed() const { return writable; }
    QString path() const { return QDir::toNativeSeparators(directory.absolutePath()); }
};
