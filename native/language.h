// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bridge.h"
#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

struct Leditor { Q_DECLARE_TR_FUNCTIONS(Leditor) };

class Language {
    Bytes en, pt, es;
    QTranslator appText, qtText, engineText;
public:
    QString code;
    Language(Bytes english, Bytes portuguese, Bytes spanish)
        : en(english), pt(portuguese), es(spanish) {}
    static QString systemDefault() {
        const auto language = QLocale::system().uiLanguages().value(0).left(2).toLower();
        return language == "es" ? "es" : language == "pt" ? "pt_BR" : "en";
    }
    void select(QString requested) {
        if (requested != "pt_BR" && requested != "es") requested = "en";
        if (requested == code) return;
        for (auto *translator : {&appText, &qtText, &engineText})
            qApp->removeTranslator(translator);
        code = requested;
        const auto catalog = code == "pt_BR" ? pt : code == "es" ? es : en;
        const auto dir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        if (code != "en") {
            if (qtText.load("qtbase_" + code, dir)) qApp->installTranslator(&qtText);
            if (engineText.load("qscintilla_" + code.toLower(), dir)) qApp->installTranslator(&engineText);
        }
        if (appText.load(catalog.data, static_cast<int>(catalog.len))) qApp->installTranslator(&appText);
    }
};
