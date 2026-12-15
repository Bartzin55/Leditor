// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "footer.h"
#include "terminal.h"
#include "fonts.h"
#include "find_bar.h"
#include "navigation.h"
#include "tab_bar.h"
#include "folders.h"
#include "session.h"
#include <QMainWindow>
#include <QFileSystemWatcher>
#include <QMenu>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>

struct Window : QMainWindow {
    Window(void *state, Dispatch dispatch, Language &language);
    bool invoke(Action action);
    static QString previewError(bool pdf) {
        return pdf ? Leditor::tr("Could not open this PDF. It may be damaged or password protected.")
                   : Leditor::tr("Unsupported File format");
    }
    void activate();
    void updateFooter();
    void prepareManualSave();
    void showSaving(bool active);
    void updateClipboard();
    void updateHistory();
    void addDocument(QString path, Bytes bytes, int eol);
    void nameDocument(const QString &path, const QString &alias = {});
    void removeDocument();
    // Controller indices use stack order; dragging a tab only changes its visual position.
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
    void syntaxOptions(QMenu *view);
    void detectSyntax(TextArea *area);
    void viewingOptions(QMenu *view);
    QAction *setting(QMenu *menu, const QString &label, const QString &key, bool initial);
    void notice(const QString &message);
    void createMenus();
    void createEditMenu();
    void changeLanguage(const QString &code);
    void connectEditorMenu(TextArea *area);
    void setExplorer(bool visible);
    void trackPaths();
    void reconcile(const QString &from, const QString &to);
    void checkPaths();
    void explorerLabels();
    void tabMenu(QPoint pos);
    void onTab(TextArea *target, Action action);
    void shortcuts();
    void about();
    QColor warningColor() const { return QColor(Theme::forDark(darkTheme).error); }
    DocumentBar *tabs;
    TextArea *text = nullptr;
    QByteArray selectedPath;
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void closeEvent(QCloseEvent *event) override;
private:
    void *state;
    Dispatch dispatch;
    bool busy = false;
    QStackedWidget *stack;
    Language &language;
    QSettings prefs;
    FontCatalog fonts;
    QString editorFamily;
    void fontOptions(QMenu *view);
    void applyFont(const QString &family);
    Footer *footer;
    TerminalPanel *terminal;
    QAction *showTerminal, *closeTerminal;
    QList<QAction *> workspaceKeys;
    FindBar *findBar;
    LineBar *lineBar;
    Minimap *minimap;
    QAction *lineAction, *mapAction, *detect, *smart, *edge;
    QMenu *syntaxMenu;
    QActionGroup *modes;
    QSpinBox *column;
    void toggleLine();
    void toggleFind();
    bool themeApplied = false, darkTheme = true;
    void startTheme();
    void applyTheme();
    void themeOptions(QMenu *other);
    bool saving = false;
    QToolButton *plus;
    QAction *undo, *redo, *cut, *copy, *paste, *wrap, *numbers, *spaces;
    QSpinBox *width, *zoomBox;
    QAction *automatic, *restore, *matchBraces, *showSpace, *guides, *pairs, *trim, *completion;
    Folders *folders;
    QWidget *panel;
    QLabel *explorerTitle;
    QToolButton *reveal, *collapse, *newFileButton, *newFolderButton;
    QAction *editCommands = nullptr;
    QAction *closeRoot = nullptr;
    QFileSystemWatcher watcher;
    QTimer pathTimer;
    Session session;
    QTimer checkpointTimer;
    QCborArray missingTabs;
    QStringList missingFolders;
    QString reportedSessionError;
    QAction *closeFile, *saveFile, *saveAs;
};
