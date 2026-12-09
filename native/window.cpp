// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "footer.h"
#include <QActionGroup>
#include <QSettings>
#include "text_area.h"
#include "tab_bar.h"
#include <Qsci/qscicommandset.h>
#include <QHeaderView>
#include <QTableWidget>
#include <QDialogButtonBox>
#include <QDate>
#include <QClipboard>
#include <QInputDialog>
#include <QLineEdit>
#include <QSpinBox>
#include <QWidgetAction>
#include <QSignalBlocker>
#include <QSet>
#include <QFileInfo>
#include <filesystem>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QStackedWidget>
#include <QTranslator>
#include <QVBoxLayout>

namespace {
QString string(Bytes bytes) {
    if (!bytes.len) return {};
    return QString::fromUtf8(reinterpret_cast<const char *>(bytes.data), bytes.len);
}

}

struct Window : QMainWindow {
    Window(void *state, Dispatch dispatch, Language &language) : state(state), dispatch(dispatch), language(language) {
        setObjectName("leditor");
        resize(1000, 580);
        stack = new QStackedWidget(this);
        stack->setContentsMargins(4, 2, 4, 4);
        auto *central = new QWidget;
        auto *layout = new QVBoxLayout(central);
        layout->setContentsMargins(4, 0, 4, 3);
        layout->setSpacing(1);
        auto *row = new QHBoxLayout;
        row->setSpacing(2);
        tabs = new DocumentBar;
        row->addWidget(tabs);
        plus = new QToolButton;
        plus->setText("+");
        plus->setAccessibleName(Leditor::tr("New tab"));
        plus->setToolTip(plus->accessibleName());
        connect(plus, &QToolButton::clicked, this, [this] { invoke(Action::New); });
        row->addWidget(plus);
        row->addStretch();
        layout->addLayout(row);
        layout->addWidget(stack);
        footer = new Footer;
        layout->addWidget(footer);
        setCentralWidget(central);
        createMenus();
        connect(tabs, &QTabBar::currentChanged, this, [this] { activate(); });
        tabs->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(tabs, &QTabBar::customContextMenuRequested, this, [this](QPoint pos) { tabMenu(pos); });
        setStyleSheet(QStringLiteral(
            "QTabBar::tab {background:#171717;color:#eee;border:1px solid #494949;padding:3px 6px;}"
            "QTabBar::tab:selected {background:#393939;} QToolButton {background:#232323;color:white;border:0;}"
            "QToolButton:hover {background:#365b80;} QDialog,QTableWidget,QHeaderView::section {background:#232323;color:#eee;}"
            "QMenu QLabel {color:#eee;} QDialog QLabel {color:#eee;} QMainWindow#leditor,QMenuBar,QMenu {background:#232323;color:#f2f2f2;}"
            "QMenuBar {border-bottom:1px solid #454545;} QMenuBar::item {padding:3px 12px;}"
            "QMenu {border:1px solid #505050;padding:3px;} QMenu::item {padding:5px 26px 5px 12px;}"
            "QMenu::item:disabled {color:#888;} QMenu::separator {height:1px;background:#454545;}"
            "QMenuBar::item:selected,QMenu::item:selected:enabled {background:#225e99;}"
            "QsciScintilla#editor {border:1px solid #484848;background:#121212;}"));
        restoreGeometry(prefs.value("window/geometry").toByteArray());
        invoke(Action::New);
    }
    bool invoke(Action action) {
        if (busy) return false;
        QScopedValueRollback<bool> guard(busy, true);
        return dispatch(state, this, action);
    }
    void activate() {
        const int i = tabs->currentIndex();
        text = static_cast<TextArea *>(tabs->tabData(i).value<QWidget *>());
        if (text) stack->setCurrentWidget(text);
        for (auto *item : {saveFile, saveAs, closeFile}) item->setEnabled(text != nullptr);
        tabs->setVisible(text != nullptr);
        plus->setVisible(text != nullptr);
        updateHistory();
        updateClipboard();
        setWindowTitle(text ? Leditor::tr("%1[*] - Leditor").arg(
                text->path.isEmpty() ? text->displayName : QDir::toNativeSeparators(text->path)) : QStringLiteral("Leditor"));
        setWindowModified(text && text->isModified());
        if (text) {
            text->setFocus();
            updateFooter();
        }
    }
    void updateFooter() {
        if (text) footer->refresh(*text, saving);
    }
    void showSaving(bool active) {
        saving = active;
        updateFooter();
        // Writing is synchronous. Paint the status before I/O without dispatching input.
        if (active) footer->repaint();
    }
    void updateClipboard() {
        cut->setEnabled(text != nullptr);
        copy->setEnabled(text != nullptr);
        paste->setEnabled(text && text->SendScintilla(QsciScintilla::SCI_CANPASTE));
    }
    void updateHistory() {
        undo->setEnabled(text && text->isUndoAvailable());
        redo->setEnabled(text && text->isRedoAvailable());
    }
    void addDocument(QString path, Bytes bytes, int eol) {
        auto *area = new TextArea;
        area->setObjectName("editor");
        area->configure(numbers->isChecked(), wrap->isChecked());
        area->configureIndent(spaces->isChecked(), width->value());
        area->SendScintilla(QsciScintilla::SCI_SETZOOM, prefs.value("view/zoom", 0).toInt());
        connect(area, &QsciScintilla::SCN_ZOOM, this, [this, area] {
            prefs.setValue("view/zoom", static_cast<int>(area->SendScintilla(QsciScintilla::SCI_GETZOOM)));
        });
        connectEditorMenu(area);
        stack->addWidget(area);
        int index;
        {
            QSignalBlocker block(tabs);
            index = tabs->addTab("");
            tabs->setTabData(index, QVariant::fromValue<QWidget *>(area));
        }
        auto *button = tabs->decorate(index, Leditor::tr("Close tab"));
        connect(button, &QToolButton::clicked, this, [this, area] {
            onTab(area, Action::Close);
        });
        connect(area, &QsciScintilla::modificationChanged, this, [this, area](bool dirty) {
            const int tab = tabs->indexOfPage(area);
            if (tab >= 0) tabs->mark(tab, dirty);
            if (area == text) setWindowModified(dirty);
        });
        connect(area, &QsciScintilla::SCN_UPDATEUI, this, [this, area](int flags) {
            if (area == text && (flags & (QsciScintilla::SC_UPDATE_CONTENT | QsciScintilla::SC_UPDATE_SELECTION))) {
                updateHistory();
                updateFooter();
            }
        });
        tabs->setCurrentIndex(index);
        activate();
        area->loadText(bytes, eol);
        nameDocument(path);
    }
    void nameDocument(const QString &path, const QString &alias = {}) {
        const int i = tabs->currentIndex();
        text->path = path;
        text->defaultTitle = alias.isEmpty() && path.isEmpty();
        text->displayName = path.isEmpty() ? (alias.isEmpty() ? Leditor::tr("Untitled") : alias)
                                           : QFileInfo(path).fileName();
        tabs->setTabText(i, QString(text->displayName).replace("&", "&&"));
        tabs->setTabToolTip(i, QDir::toNativeSeparators(path));
        activate();
    }
    void removeDocument() {
        const int i = tabs->currentIndex();
        auto *old = text;
        stack->removeWidget(old);
        tabs->removeTab(i);
        old->deleteLater();
        activate();
    }
    // Stack order matches Rust's document vector. Tab order is purely visual.
    int activeDocument() const { return stack->currentIndex(); }
    void selectDocument(int index) { tabs->setCurrentIndex(tabs->indexOfPage(stack->widget(index))); }
    int documentIndex(TextArea *area) const { return stack->indexOf(area); }

    void createMenus();
    void createEditMenu();
    void changeLanguage(const QString &code);
    void connectEditorMenu(TextArea *area);
    void tabMenu(QPoint pos);
    void onTab(TextArea *target, Action action) {
        QPointer<TextArea> previous = text;
        tabs->setCurrentIndex(tabs->indexOfPage(target));
        const bool completed = invoke(action);
        if (previous && previous != target && (action != Action::Duplicate || !completed)) {
            const int index = tabs->indexOfPage(previous);
            if (index >= 0) tabs->setCurrentIndex(index);
        }
    }
    void shortcuts();
    void about();
    DocumentBar *tabs;
    TextArea *text = nullptr;
    QByteArray selectedPath;
protected:
    void closeEvent(QCloseEvent *event) override {
        if (invoke(Action::Quit)) {
            prefs.setValue("window/geometry", saveGeometry());
            prefs.sync();
            event->accept();
        } else event->ignore();
    }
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
    QSpinBox *width;
    QAction *closeFile, *saveFile, *saveAs;
};

void Window::changeLanguage(const QString &code) {
    if (language.code == code) return;
    prefs.setValue("ui/language", code);
    language.select(code);
    // Rebuild translated menus only. Documents and their undo stacks stay in place.
    for (auto *action : menuBar()->actions()) {
        menuBar()->removeAction(action);
        action->menu()->deleteLater();
    }
    createMenus();
    plus->setAccessibleName(Leditor::tr("New tab"));
    plus->setToolTip(plus->accessibleName());
    for (int i = 0; i < tabs->count(); ++i) {
        auto *area = static_cast<TextArea *>(tabs->tabData(i).value<QWidget *>());
        if (area->defaultTitle) {
            area->displayName = Leditor::tr("Untitled");
            tabs->setTabText(i, area->displayName);
        }
        auto *close = tabs->tabButton(i, QTabBar::RightSide)->findChild<QToolButton *>();
        close->setAccessibleName(Leditor::tr("Close tab"));
        close->setToolTip(close->accessibleName());
    }
    activate();
}

void Window::createMenus() {
    auto *file = menuBar()->addMenu(Leditor::tr("&File"));
    auto add = [&](QString label, QKeySequence key, Action action) {
        auto *item = file->addAction(label);
        item->setShortcut(key);
        connect(item, &QAction::triggered, this, [this, action] { invoke(action); });
        return item;
    };
    add(Leditor::tr("&New file"), QKeySequence::New, Action::New);
    add(Leditor::tr("&Open file…"), QKeySequence::Open, Action::Open);
    closeFile = add(Leditor::tr("&Close file"), QKeySequence(QStringLiteral("Ctrl+W")), Action::Close);
    file->addSeparator();
    saveFile = add(Leditor::tr("&Save"), QKeySequence::Save, Action::Save);
    saveAs = add(Leditor::tr("Save &as…"), QKeySequence(QStringLiteral("Ctrl+Shift+S")), Action::SaveAs);
    createEditMenu();
    auto *view = menuBar()->addMenu(Leditor::tr("&View"));
    numbers = view->addAction(Leditor::tr("Line numbers"));
    wrap = view->addAction(Leditor::tr("Word wrap"));
    numbers->setCheckable(true);
    wrap->setCheckable(true);
    numbers->setChecked(prefs.value("view/lineNumbers", true).toBool());
    wrap->setChecked(prefs.value("view/wordWrap", false).toBool());
    for (auto *item : {numbers, wrap}) {
        connect(item, &QAction::toggled, this, [this] {
            prefs.setValue("view/lineNumbers", numbers->isChecked());
            prefs.setValue("view/wordWrap", wrap->isChecked());
            for (int i = 0; i < stack->count(); ++i)
                static_cast<TextArea *>(stack->widget(i))->configure(numbers->isChecked(), wrap->isChecked());
        });
    }
    auto *other = menuBar()->addMenu(Leditor::tr("&Other"));
    auto *languages = other->addMenu(Leditor::tr("Language"));
    auto *group = new QActionGroup(languages);
    auto addLanguage = [&](const QString &name, const QString &code) {
        auto *option = languages->addAction(name);
        group->addAction(option);
        option->setCheckable(true);
        option->setChecked(language.code == code);
        connect(option, &QAction::triggered, this, [this, code] { changeLanguage(code); });
    };
    addLanguage(QStringLiteral("English"), "en");
    addLanguage(QStringLiteral("Português (Brasil)"), "pt_BR");
    addLanguage(QStringLiteral("Español"), "es");
    connect(other->addAction(Leditor::tr("Keyboard shortcuts")), &QAction::triggered,
            this, [this] { shortcuts(); });
    connect(other->addAction(Leditor::tr("About")), &QAction::triggered,
            this, [this] { about(); });
}

void Window::createEditMenu() {
    auto *edit = menuBar()->addMenu(Leditor::tr("&Edit"));
    undo = edit->addAction(Leditor::tr("Undo"));
    redo = edit->addAction(Leditor::tr("Redo"));
    undo->setShortcut(QKeySequence(QStringLiteral("Ctrl+Z")));
    redo->setShortcut(QKeySequence(QStringLiteral("Ctrl+Y")));
    connect(undo, &QAction::triggered, this, [this] { if (text) text->undo(); });
    connect(redo, &QAction::triggered, this, [this] { if (text) text->redo(); });
    edit->addSeparator();
    auto clipboardAction = [&](const QString &label, QKeySequence::StandardKey key,
                               void (TextArea::*operation)()) {
        auto *item = edit->addAction(label);
        item->setShortcuts(key);
        connect(item, &QAction::triggered, this, [this, operation] {
            if (text) (text->*operation)();
        });
        return item;
    };
    cut = clipboardAction(Leditor::tr("Cut"), QKeySequence::Cut, &TextArea::cutText);
    copy = clipboardAction(Leditor::tr("Copy"), QKeySequence::Copy, &TextArea::copyText);
    paste = clipboardAction(Leditor::tr("Paste"), QKeySequence::Paste, &TextArea::paste);
    connect(QApplication::clipboard(), &QClipboard::dataChanged, edit, [this] { updateClipboard(); });
    connect(edit, &QMenu::aboutToShow, this, [this] { updateClipboard(); });
    edit->addSeparator();
    auto *cases = edit->addMenu(Leditor::tr("Convert case"));
    auto addCase = [&](const QString &label, LetterCase mode) {
        cases->addAction(label, this, [this, mode] { if (text) convertCase(*text, mode); });
    };
    addCase(Leditor::tr("Uppercase the first letter"), LetterCase::First);
    addCase(Leditor::tr("Uppercase The First Letter Of Each Word"), LetterCase::EachWord);
    addCase(Leditor::tr("UPPERCASE ALL"), LetterCase::Upper);
    addCase(Leditor::tr("lowercase all"), LetterCase::Lower);
    auto *above = edit->addAction(Leditor::tr("Insert line above"), this, [this] { if (text) insertAbove(*text); });
    above->setShortcuts({QKeySequence(QStringLiteral("Shift+Return")), QKeySequence(QStringLiteral("Shift+Enter"))});
    edit->addAction(Leditor::tr("Insert line below"), this, [this] {
        if (text) text->SendScintilla(QsciScintilla::SCI_NEWLINE);
    });
    edit->addSeparator();
    spaces = edit->addAction(Leditor::tr("Convert tabs to spaces"));
    spaces->setCheckable(true);
    spaces->setChecked(prefs.value("edit/spaces", false).toBool());
    auto *field = new QWidget(edit);
    auto *fieldLayout = new QHBoxLayout(field);
    auto *label = new QLabel(Leditor::tr("Number of spaces"), field);
    width = new QSpinBox(field);
    width->setRange(1, 8);
    width->setValue(prefs.value("edit/width", 4).toInt());
    width->setAccessibleName(label->text());
    label->setBuddy(width);
    fieldLayout->addWidget(label);
    fieldLayout->addWidget(width);
    auto *widthAction = new QWidgetAction(edit);
    widthAction->setDefaultWidget(field);
    edit->addAction(widthAction);
    auto applyIndent = [this] {
        prefs.setValue("edit/spaces", spaces->isChecked());
        prefs.setValue("edit/width", width->value());
        for (int i = 0; i < stack->count(); ++i)
            static_cast<TextArea *>(stack->widget(i))->configureIndent(spaces->isChecked(), width->value());
        updateFooter();
    };
    connect(spaces, &QAction::toggled, this, applyIndent);
    connect(width, &QSpinBox::valueChanged, this, applyIndent);
}

void Window::connectEditorMenu(TextArea *area) {
    area->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(area, &QWidget::customContextMenuRequested, this, [this, area](QPoint pos) {
        if (area != text) return;
        updateHistory();
        updateClipboard();
        QMenu menu(this);
        menu.addActions({undo, redo});
        menu.addSeparator();
        menu.addActions({cut, copy, paste});
        auto *del = menu.addAction(Leditor::tr("Delete"), area, &TextArea::removeSelectedText);
        del->setEnabled(area->hasSelectedText());
        menu.addSeparator();
        menu.addAction(Leditor::tr("Select all"), area, [area] { area->selectAll(); });
        menu.exec(area->viewport()->mapToGlobal(pos));
    });
}

void Window::tabMenu(QPoint pos) {
    const int index = tabs->tabAt(pos);
    if (index < 0) return;
    auto *target = static_cast<TextArea *>(tabs->tabData(index).value<QWidget *>());
    QMenu menu(this);
    auto add = [&](const QString &label, Action action) {
        menu.addAction(label, this, [this, target, action] { onTab(target, action); });
    };
    add(Leditor::tr("Close"), Action::Close);
    add(Leditor::tr("Close all"), Action::CloseAll);
    menu.addSeparator();
    add(Leditor::tr("Save"), Action::Save);
    add(Leditor::tr("Save as…"), Action::SaveAs);
    menu.addSeparator();
    add(Leditor::tr("Duplicate"), Action::Duplicate);
    add(Leditor::tr("Rename…"), Action::Rename);
    menu.exec(tabs->mapToGlobal(pos));
}

void Window::about() {
    QDialog dialog(this);
    dialog.setWindowTitle(Leditor::tr("About"));
    auto *layout = new QVBoxLayout(&dialog);
    for (const auto &line : {QStringLiteral("Leditor"),
             Leditor::tr("Version: %1").arg(QApplication::applicationVersion()),
             Leditor::tr("Release date: %1").arg(QLocale().toString(QDate(2026, 12, 5), QLocale::ShortFormat)),
             Leditor::tr("GitHub:")}) {
        auto *label = new QLabel(line);
        label->setAlignment(Qt::AlignCenter);
        layout->addWidget(label);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
    buttons->setCenterButtons(true);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    dialog.exec();
}
void Window::shortcuts() {
    QDialog dialog(this);
    dialog.setWindowTitle(Leditor::tr("Keyboard shortcuts"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *table = new QTableWidget(0, 2);
    table->setHorizontalHeaderLabels({Leditor::tr("Shortcut"), Leditor::tr("Function")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->hide();
    QSet<QString> used;
    auto add = [&](QKeySequence key, QString label) {
        QString name = key.toString(QKeySequence::NativeText);
        if (name.isEmpty() || used.contains(name)) return;
        used.insert(name);
        int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(name));
        table->setItem(row, 1, new QTableWidgetItem(label));
    };
    add(QKeySequence(Qt::Key_Tab), Leditor::tr("Indent or insert one tab unit"));
    add(QKeySequence(QStringLiteral("Shift+Tab")), Leditor::tr("Unindent current or selected lines"));
    for (auto *menu : menuBar()->findChildren<QMenu *>())
        for (auto *action : menu->actions())
            for (auto key : action->shortcuts()) add(key, QString(action->text()).remove('&'));
    // Read the engine's active key map, including alternate bindings.
    QsciScintilla defaults;
    auto *engine = text ? static_cast<QsciScintilla *>(text) : &defaults;
    for (auto *cmd : engine->standardCommands()->commands()) {
        add(QKeySequence(cmd->key()), cmd->description());
        add(QKeySequence(cmd->alternateKey()), cmd->description());
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(table);
    dialog.resize(580, 430);
    dialog.exec();
}

int ui_run(void *state, Dispatch dispatch, Bytes english, Bytes portuguese, Bytes spanish, Bytes version) {
    int argc = 1;
    char name[] = "leditor";
    char *argv[] = {name, nullptr};
    QApplication app(argc, argv);
    QApplication::setApplicationName("Leditor");
    QApplication::setApplicationVersion(string(version));
    QApplication::setOrganizationName("Leditor");
    Language language(english, portuguese, spanish);
    language.select(QSettings().value("ui/language", Language::systemDefault()).toString());
    Window window(state, dispatch, language);
    window.show();
    return app.exec();
}

bool ui_needs_prompt(Window *w) {
    return w->text->isModified() || (w->text->path.isEmpty() &&
            (!w->text->defaultTitle || w->text->length() != 0));
}

Choice ui_confirm(Window *w) {
    QDialog dialog(w);
    dialog.setWindowTitle(w->text->displayName + QStringLiteral(" - Leditor"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(12, 11, 12, 10);
    layout->setSpacing(16);
    auto *label = new QLabel(w->text->isModified() ? Leditor::tr("There are unsaved changes")
                                                    : Leditor::tr("Save this untitled document?"), &dialog);
    label->setAlignment(Qt::AlignCenter);
    layout->addWidget(label);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(12);
    layout->addLayout(buttons);
    auto add = [&](const QString &caption, const char *id, Choice result) {
        auto *button = new QPushButton(caption, &dialog);
        button->setObjectName(id);
        buttons->addWidget(button);
        QObject::connect(button, &QPushButton::clicked, &dialog,
                         [&dialog, result] { dialog.done(static_cast<int>(result)); });
        return button;
    };
    add(Leditor::tr("Cancel"), "cancel", Choice::Cancel);
    add(Leditor::tr("Don't save"), "discard", Choice::Discard);
    auto *save = add(Leditor::tr("Save"), "save", Choice::Save);
    save->setDefault(true);
    save->setFocus();
    dialog.setStyleSheet(QStringLiteral(
        "QDialog {background:#121212;} QLabel {color:#fafafa;}"
        "QPushButton {background:#191919;color:white;border:1px solid #525252;"
        "min-width:62px;padding:4px 7px;} QPushButton#discard {background:#ba2929;}"
        "QPushButton#save {background:#1768b3;} QPushButton:focus {border:1px solid #dbebff;}"
        "QPushButton:pressed {color:#ddd;}"));
    return static_cast<Choice>(dialog.exec()); // Escape and title-bar close return Rejected (0).
}

Bytes ui_choose(Window *w, bool save, Bytes current) {
    QString path;
    if (save) {
        const QString initial = current.len ? string(current) : w->text->displayName;
        path = QFileDialog::getSaveFileName(w, Leditor::tr("Save as"), initial);
    } else {
        path = QFileDialog::getOpenFileName(w, Leditor::tr("Open file"));
    }
    w->selectedPath = path.toUtf8();
    return {reinterpret_cast<const std::uint8_t *>(w->selectedPath.constData()),
            static_cast<std::size_t>(w->selectedPath.size())};
}

bool ui_write(Window *w, Bytes path, bool bom) {
    const int other = ui_find(w, path);
    if (other >= 0 && other != ui_active(w)) {
        QMessageBox::warning(w, "Leditor", Leditor::tr("This file is already open in another tab."));
        return false;
    }
    w->showSaving(true);
    QSaveFile file(string(path));
    file.setDirectWriteFallback(false);
    bool ok = file.open(QIODevice::WriteOnly);
    if (ok && bom) ok = file.write("\xef\xbb\xbf", 3) == 3;
    if (ok) {
        // No event loop or editor mutation while Scintilla lends us the raw UTF-8 buffer.
        const auto size = w->text->SendScintilla(QsciScintilla::SCI_GETLENGTH);
        if (size < 0) ok = false;
        if (size > 0) {
            const auto data = static_cast<const char *>(
                w->text->SendScintillaPtrResult(QsciScintilla::SCI_GETCHARACTERPOINTER));
            ok = data && file.write(data, size) == size;
        }
    }
    ok = ok && file.commit();
    w->showSaving(false);
    if (ok) return true;
    const auto message = file.errorString();
    if (file.isOpen()) file.cancelWriting();
    QMessageBox::critical(w, "Leditor", Leditor::tr("Could not save the file.\n%1").arg(message));
    return false;
}
void ui_saved(Window *w, Bytes path) {
    w->text->setModified(false);
    w->nameDocument(string(path));
}
void ui_show_document(Window *w, Bytes path, Bytes text, int eol) {
    w->addDocument(string(path), text, eol);
}
int ui_active(Window *w) { return w->activeDocument(); }
void ui_select(Window *w, int index) { w->selectDocument(index); }
int ui_find(Window *w, Bytes path) {
    const QFileInfo wanted(string(path));
    for (int i = 0; i < w->tabs->count(); ++i) {
        auto *area = static_cast<TextArea *>(w->tabs->tabData(i).value<QWidget *>());
        const QString &open = area->path;
        if (open.isEmpty()) continue;
        const QFileInfo existing(open);
        std::error_code error;
        if (std::filesystem::equivalent(existing.filesystemFilePath(), wanted.filesystemFilePath(), error))
            return w->documentIndex(area);
#ifdef Q_OS_WIN
        constexpr auto sensitivity = Qt::CaseInsensitive;
#else
        constexpr auto sensitivity = Qt::CaseSensitive;
#endif
        if (existing.absoluteFilePath().compare(wanted.absoluteFilePath(), sensitivity) == 0)
            return w->documentIndex(area);
    }
    return -1;
}
void ui_duplicate(Window *w) {
    auto *source = w->text;
    const auto size = source->SendScintilla(QsciScintilla::SCI_GETLENGTH);
    const auto buffer = static_cast<const char *>(
        source->SendScintillaPtrResult(QsciScintilla::SCI_GETCHARACTERPOINTER));
    const QByteArray snapshot(buffer, size);
    const int eol = source->SendScintilla(QsciScintilla::SCI_GETEOLMODE);
    w->addDocument({}, {}, eol);
    if (size) {
        w->text->SendScintilla(QsciScintilla::SCI_ADDTEXT, size, snapshot.constData());
        w->text->SendScintilla(QsciScintilla::SCI_GOTOPOS, 0);
    }
}

Bytes ui_rename(Window *w) {
    auto *area = w->text;
    bool ok;
    const QString name = QInputDialog::getText(w, Leditor::tr("Rename"), Leditor::tr("New name"),
                                               QLineEdit::Normal, area->displayName, &ok);
    if (!ok) return {};
    if (name.trimmed().isEmpty() || name == "." || name == ".." ||
        QFileInfo(name).fileName() != name || QDir::isAbsolutePath(name)
#ifdef Q_OS_WIN
        || name.contains(':') || name.contains('\\')
#endif
    ) {
        QMessageBox::warning(w, "Leditor", Leditor::tr("Enter a file name without a folder."));
        return {};
    }
    QString result = name;
    if (!area->path.isEmpty()) {
        QFile file(area->path);
        result = QFileInfo(file).dir().absoluteFilePath(name);
        const QByteArray destination = result.toUtf8();
        const int other = ui_find(w, {reinterpret_cast<const std::uint8_t *>(destination.constData()),
                                      static_cast<std::size_t>(destination.size())});
        if (other >= 0 && other != ui_active(w)) {
            QMessageBox::warning(w, "Leditor", Leditor::tr("This file is already open in another tab."));
            return {};
        }
        // QFile::rename refuses to overwrite an existing destination.
        if (name != area->displayName && !file.rename(result)) {
            QMessageBox::warning(w, "Leditor", Leditor::tr("Could not rename the file.\n%1").arg(file.errorString()));
            return {};
        }
        w->nameDocument(result);
    } else {
        w->nameDocument({}, name);
    }
    w->selectedPath = result.toUtf8();
    return {reinterpret_cast<const std::uint8_t *>(w->selectedPath.constData()),
            static_cast<std::size_t>(w->selectedPath.size())};
}

bool ui_confirm_close_all(Window *w) {
    return QMessageBox::question(w, Leditor::tr("Close all"), Leditor::tr("Close all open tabs?"),
                                 QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes;
}
void ui_close(Window *w) { w->removeDocument(); }
void ui_open_error(Window *w, OpenError kind, Bytes detail) {
    QString message;
    switch (kind) {
        case OpenError::Io: message = Leditor::tr("Could not open the file.\n%1").arg(string(detail)); break;
        case OpenError::InvalidUtf8: message = Leditor::tr("This file is not valid UTF-8."); break;
        case OpenError::NotRegular: message = Leditor::tr("Select a regular text file."); break;
        case OpenError::TooLarge: message = Leditor::tr("This file exceeds the editor's size limit."); break;
    }
    QMessageBox::critical(w, "Leditor", message);
}
