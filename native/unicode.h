// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine.h"
#include <QCollator>
#include <QRegularExpression>
#include <QTextBoundaryFinder>

inline QString capitalize(QString value, bool eachWord) {
    static const QRegularExpression letter(QStringLiteral("\\p{L}"));
    if (!eachWord) {
        const auto match = letter.match(value);
        if (match.hasMatch())
            value.replace(match.capturedStart(), match.capturedLength(), match.captured().toUpper());
        return value;
    }
    QTextBoundaryFinder words(QTextBoundaryFinder::Word, value);
    QString result;
    qsizetype copied = 0;
    do {
        if (words.boundaryReasons().testFlag(QTextBoundaryFinder::StartOfItem)) {
            const qsizetype begin = words.position();
            const qsizetype end = words.toNextBoundary();
            if (end < 0) break;
            const auto match = letter.match(QStringView(value).sliced(begin, end - begin).toString());
            if (match.hasMatch()) {
                const qsizetype pos = begin + match.capturedStart();
                result += QStringView(value).sliced(copied, pos - copied);
                result += match.captured().toUpper();
                copied = pos + match.capturedLength();
            }
            continue;
        }
        if (words.toNextBoundary() < 0) break;
    } while (words.position() < value.size());
    result += QStringView(value).sliced(copied);
    return result;
}

using EmitText = void (*)(void *,Bytes);
struct LocaleOps {
    void *context;
    int (*compare)(void *,Bytes,Bytes);
    void (*segments)(Bytes,void *,EmitText);
    void (*capitalizeText)(Bytes,bool,void *,EmitText);
};
inline QString decodeUtf8(Bytes b) {
    return QString::fromUtf8(reinterpret_cast<const char *>(b.data),qsizetype(b.len));
}
inline LocaleOps localeOps(QCollator &order) {
    order.setCaseSensitivity(Qt::CaseInsensitive);
    return {&order, [](void *p,Bytes a,Bytes b) {
        return static_cast<QCollator *>(p)->compare(decodeUtf8(a),decodeUtf8(b));
    }, [](Bytes value,void *out,EmitText emitText) {
        const QString source=decodeUtf8(value);
        QTextBoundaryFinder iter(QTextBoundaryFinder::Grapheme,source);
        qsizetype start=0,end;
        while ((end=iter.toNextBoundary())>=0) {
            emitText(out,slice(QStringView(source).sliced(start,end-start).toUtf8()));
            start=end;
        }
    }, [](Bytes value,bool words,void *out,EmitText emitText) {
        emitText(out,slice(capitalize(decodeUtf8(value),words).toUtf8()));
    }};
}
extern "C" {
void ed_case(Sci,LocaleOps,int);
void ed_sort_lines(Sci,LocaleOps);
void ed_sort_chars(Sci,LocaleOps);
}
