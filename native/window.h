// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "footer.h"
#include "tab_bar.h"
#include "folders.h"
#include "session.h"
#include <QMainWindow>
#include <QMenu>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>

struct Window : QMainWindow {
    Window(void *state, Dispatch dispatch, Language &language);
    bool invoke(Action action);
    void activate();
    void updateFooter();
    void prepareManualSave();
    void showSaving(bool active);
    void updateClipboard();
    void updateHistory();
    void addDocument(QString path, Bytes bytes, int eol);
    void nameDocument(const QString &path, const QString &alias = {});
    void removeDocument();
    // Stack order matches Rust's document vector. Tab order is purely visual.
    int activeDocument() const { return stack->currentIndex(); }
    void selectDocument(int index) { tabs->setCurrentIndex(tabs->indexOfPage(stack->widget(index))); }
    int documentIndex(TextArea *area) const { return stack->indexOf(area); }

    bool openPath(const QString &path);
    QString pendingOpen;
    bool starting = true;
    void autoSave(TextArea *area, bool final);
    void scheduleCheckpoint();
    bool checkpoint();
    void restoreLastSession();
    void sessionOptions(QMenu *other);
    void editingOptions(QMenu *edit);
    void viewingOptions(QMenu *view);
    QAction *setting(QMenu *menu, const QString &label, const QString &key, bool initial);
    void notice(const QString &message);
    void createMenus();
    void createEditMenu();
    void changeLanguage(const QString &code);
    void connectEditorMenu(TextArea *area);
    void tabMenu(QPoint pos);
    void onTab(TextArea *target, Action action);
    void shortcuts();
    void about();
    DocumentBar *tabs;
    TextArea *text = nullptr;
    QByteArray selectedPath;
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    void *state;
    Dispatch dispatch;
    bool busy = false;
    QStackedWidget *stack;
    Language &language;
    QSettings prefs;
    Footer *footer;
    bool saving = false;
    QToolButton *plus;
    QAction *undo, *redo, *cut, *copy, *paste, *wrap, *numbers, *spaces;
    QSpinBox *width, *zoomBox;
    QAction *automatic, *restore, *matchBraces, *showSpace, *guides, *pairs, *trim;
    Folders *folders;
    Session session;
    QTimer checkpointTimer;
    QCborArray missingTabs;
    QStringList missingFolders;
    QString reportedSessionError;
    QAction *closeFile, *saveFile, *saveAs;
};
