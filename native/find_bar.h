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
    ~FindBar() override { ed_search_free(model); }
    void attach(TextArea *area);
    void toggle();
    void translate();
protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    enum Indicator { Yellow = 8, Green, Ink };
    QLineEdit *find, *replacement;
    QToolButton *previous, *next;
    QPushButton *replaceOne, *replaceAll;
    QCheckBox *matchCase;
    QLabel *message;
    QGridLayout *grid;
    bool compact = false;
    QPointer<TextArea> editor;
    SearchModel *model=ed_search_new();
    SearchBounds bounds() const;
    QTimer refreshTimer;
    QMetaObject::Connection changed, moved;
    bool editing = false;
    void clearMarks();
    void scan(bool go = false);
    void navigate(int step);
    void replace(bool all);
    void updateMessage();
};
