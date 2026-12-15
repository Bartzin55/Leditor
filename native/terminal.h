// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QWidget>
#include <functional>

class DocumentBar;
class QStackedWidget;
class QToolButton;
class QTimer;
class TerminalView;

class TerminalPanel final : public QWidget {
public:
    TerminalPanel();
    std::function<QString()> directory;
    std::function<void(bool)> visibilityChanged;
    void open();
    void toggle();
    void closeCurrent();
    bool confirmExit();
    void translate();
    void setDark(bool value);
private:
    DocumentBar *tabs;
    QStackedWidget *pages;
    QToolButton *plus;
    QTimer *timer;
    int serial = 0, ticks = 0;
    bool dark = true, confirming = false;
    TerminalView *page(int i) const;
    void remove(TerminalView *view);
    void display(bool show);
    void refresh();
    bool confirm();
};
