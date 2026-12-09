// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "language.h"
#include "text_area.h"
#include <QCheckBox>
#include <QLineEdit>
#include <QGridLayout>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>

class FindBar : public QWidget {
public:
    explicit FindBar(QWidget *parent = nullptr);
    void attach(TextArea *area);
    void toggle();
    void translate();
protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    struct Match { int start, end; };
    enum class Status { Results, OneReplaced, AllReplaced };
    enum Indicator { Yellow = 8, Green, Ink };
    QLineEdit *find, *replacement;
    QToolButton *previous, *next;
    QPushButton *replaceOne, *replaceAll;
    QCheckBox *matchCase;
    QLabel *message;
    QGridLayout *grid;
    bool compact = false;
    QPointer<TextArea> editor;
    QVector<Match> hits;
    int current = -1, replaced = 0;
    Status status = Status::Results;
    QTimer refreshTimer;
    QMetaObject::Connection changed, moved;
    bool editing = false;
    void clearMarks();
    void paint(int indicator, Match range, bool fill);
    void scan(bool go = false);
    int nearViewport() const;
    void choose(int index, bool go);
    void navigate(int step);
    void replace(bool all);
    void updateMessage();
};
