// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "text_area.h"
#include "language.h"
#include <QImage>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>

class LineBar : public QWidget {
    QPointer<TextArea> editor;
    QLineEdit *field;
    QPushButton *go;
    QLabel *hint;
    QToolButton *closeButton;
    QMetaObject::Connection linesChanged;
    void refresh();
    void submit();
protected:
    bool eventFilter(QObject *,QEvent *) override;
public:
    LineBar();
    void attach(TextArea *);
    void toggle();
    void translate();
};

class Minimap : public QWidget {
    QPointer<TextArea> editor;
    QImage texture;
    bool dirty = true;
    int tabWidth = 0;
    size_t syntaxIndex = 0;
    QColor paper;
    QTimer restyle;
    void finishStyles();
    QMetaObject::Connection changed,scrolled;
    void rebuild();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
public:
    Minimap();
    void attach(TextArea *);
};
