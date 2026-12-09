// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "text_area.h"
#include "tab_bar.h"
#include <Qsci/qscicommandset.h>
#include <QHeaderView>
#include <QTableWidget>
#include <QDialogButtonBox>
#include <QDate>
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

struct Leditor {
    Q_DECLARE_TR_FUNCTIONS(Leditor)
};


}

struct Window : QMainWindow {
    Window(void *state, Dispatch dispatch) : state(state), dispatch(dispatch) {
        setObjectName("leditor");
        resize(1000, 580);
        stack = new QStackedWidget(this);
        stack->setContentsMargins(4, 2, 4, 4);
        welcome = new QLabel(Leditor::tr("Open or create a file"), stack);
        welcome->setObjectName("welcome");
        welcome->setAlignment(Qt::AlignCenter);
        stack->addWidget(welcome);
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
        setCentralWidget(central);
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
        auto *edit = menuBar()->addMenu(Leditor::tr("&Edit"));
        undo = edit->addAction(Leditor::tr("Undo"));
        redo = edit->addAction(Leditor::tr("Redo"));
        undo->setShortcut(QKeySequence(QStringLiteral("Ctrl+Z")));
        redo->setShortcut(QKeySequence(QStringLiteral("Ctrl+Y")));
        connect(undo, &QAction::triggered, this, [this] { if (text) text->undo(); });
        connect(redo, &QAction::triggered, this, [this] { if (text) text->redo(); });
        auto *view = menuBar()->addMenu(Leditor::tr("&View"));
        numbers = view->addAction(Leditor::tr("Line numbers"));
        wrap = view->addAction(Leditor::tr("Word wrap"));
        for (auto *item : {numbers, wrap}) {
            item->setCheckable(true);
            connect(item, &QAction::toggled, this, [this] {
                for (int i = 1; i < stack->count(); ++i)
                    static_cast<TextArea *>(stack->widget(i))->configure(numbers->isChecked(), wrap->isChecked());
            });
        }
        numbers->setChecked(true);
        auto *other = menuBar()->addMenu(Leditor::tr("&Other"));
        connect(other->addAction(Leditor::tr("Keyboard shortcuts")), &QAction::triggered,
                this, [this] { shortcuts(); });
        connect(other->addAction(Leditor::tr("About")), &QAction::triggered,
                this, [this] { about(); });
        connect(tabs, &QTabBar::currentChanged, this, [this] { activate(); });
        setStyleSheet(QStringLiteral(
            "QTabBar::tab {background:#171717;color:#eee;border:1px solid #494949;padding:3px 6px;}"
            "QTabBar::tab:selected {background:#393939;} QToolButton {background:#232323;color:white;border:0;}"
            "QToolButton:hover {background:#365b80;} QDialog,QTableWidget,QHeaderView::section {background:#232323;color:#eee;}"
            "QDialog QLabel {color:#eee;} QMainWindow#leditor,QMenuBar,QMenu {background:#232323;color:#f2f2f2;}"
            "QMenuBar {border-bottom:1px solid #454545;} QMenuBar::item {padding:3px 12px;}"
            "QMenu {border:1px solid #505050;padding:3px;} QMenu::item {padding:5px 26px 5px 12px;}"
            "QMenu::item:disabled {color:#888;} QMenu::separator {height:1px;background:#454545;}"
            "QMenuBar::item:selected,QMenu::item:selected:enabled {background:#225e99;}"
            "QLabel#welcome {background:#121212;color:#f3f3f3;border:1px solid #484848;}"
            "QsciScintilla#editor {border:1px solid #484848;background:#121212;}"));
        activate();
    }
    bool invoke(Action action) {
        if (busy) return false;
        QScopedValueRollback<bool> guard(busy, true);
        return dispatch(state, this, action);
    }
    void activate() {
        const int i = tabs->currentIndex();
        text = i >= 0 ? static_cast<TextArea *>(stack->widget(i + 1)) : nullptr;
        stack->setCurrentIndex(i + 1);
        for (auto *item : {saveFile, saveAs, closeFile}) item->setEnabled(text != nullptr);
        tabs->setVisible(text != nullptr);
        plus->setVisible(text != nullptr);
        updateHistory();
        const QString path = tabs->tabData(i).toString();
        setWindowTitle(text ? Leditor::tr("%1[*] - Leditor").arg(
                path.isEmpty() ? Leditor::tr("Untitled") : QDir::toNativeSeparators(path)) : QStringLiteral("Leditor"));
        setWindowModified(text && text->isModified());
        if (text) text->setFocus();
    }
    void updateHistory() {
        undo->setEnabled(text && text->isUndoAvailable());
        redo->setEnabled(text && text->isRedoAvailable());
    }
    void addDocument(QString path, Bytes bytes, int eol) {
        auto *area = new TextArea;
        area->setObjectName("editor");
        area->configure(numbers->isChecked(), wrap->isChecked());
        stack->addWidget(area);
        const int index = tabs->addTab("");
        auto *button = tabs->decorate(index, Leditor::tr("Close tab"));
        connect(button, &QToolButton::clicked, this, [this, area] {
            tabs->setCurrentIndex(stack->indexOf(area) - 1);
            invoke(Action::Close);
        });
        connect(area, &QsciScintilla::modificationChanged, this, [this, area](bool dirty) {
            tabs->mark(stack->indexOf(area) - 1, dirty);
            if (area == text) setWindowModified(dirty);
        });
        connect(area, &QsciScintilla::SCN_UPDATEUI, this, [this](int) { updateHistory(); });
        tabs->setCurrentIndex(index);
        area->loadText(bytes, eol);
        nameDocument(path);
    }
    void nameDocument(const QString &path) {
        const int i = tabs->currentIndex();
        tabs->setTabData(i, path);
        tabs->setTabText(i, path.isEmpty() ? Leditor::tr("Untitled") : QFileInfo(path).fileName().replace("&","&&"));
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
    void shortcuts();
    void about();
    DocumentBar *tabs;
    TextArea *text = nullptr;
    QByteArray selectedPath;
protected:
    void closeEvent(QCloseEvent *event) override {
        if (invoke(Action::Quit)) event->accept(); else event->ignore();
    }
private:
    void *state;
    Dispatch dispatch;
    bool busy = false;
    QStackedWidget *stack;
    QLabel *welcome;
    QToolButton *plus;
    QAction *undo, *redo, *wrap, *numbers;
    QAction *closeFile, *saveFile, *saveAs;
};

void Window::about() {
    QDialog dialog(this);
    dialog.setWindowTitle(Leditor::tr("About"));
    auto *layout = new QVBoxLayout(&dialog);
    for (const auto &line : {QStringLiteral("Leditor"),
             Leditor::tr("Version: %1").arg(QApplication::applicationVersion()),
             Leditor::tr("Release date: %1").arg(QLocale(QLocale::English, QLocale::UnitedStates).toString(QDate(2026, 12, 4), "MM/dd/yyyy")),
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

int ui_run(void *state, Dispatch dispatch, Bytes catalog) {
    int argc = 1;
    char name[] = "leditor";
    char *argv[] = {name, nullptr};
    QApplication app(argc, argv);
    QApplication::setApplicationName("Leditor");
    QApplication::setApplicationVersion("0.2.0-alpha");
    QTranslator translator;
    if (translator.load(catalog.data, static_cast<int>(catalog.len)))
        app.installTranslator(&translator);
    Window window(state, dispatch);
    window.show();
    return app.exec();
}

bool ui_modified(Window *w) { return w->text->isModified(); }

Choice ui_confirm(Window *w) {
    QDialog dialog(w);
    dialog.setWindowTitle("Leditor");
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
        const QString initial = current.len ? string(current) : Leditor::tr("Untitled");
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
    if (ok && file.commit()) return true;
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
int ui_active(Window *w) { return w->tabs->currentIndex(); }
void ui_select(Window *w, int index) { w->tabs->setCurrentIndex(index); }
int ui_find(Window *w, Bytes path) {
    const QFileInfo wanted(string(path));
    for (int i = 0; i < w->tabs->count(); ++i) {
        const QString open = w->tabs->tabData(i).toString();
        if (open.isEmpty()) continue;
        const QFileInfo existing(open);
        std::error_code error;
        if (std::filesystem::equivalent(existing.filesystemFilePath(), wanted.filesystemFilePath(), error))
            return i;
#ifdef Q_OS_WIN
        constexpr auto sensitivity = Qt::CaseInsensitive;
#else
        constexpr auto sensitivity = Qt::CaseSensitive;
#endif
        if (existing.absoluteFilePath().compare(wanted.absoluteFilePath(), sensitivity) == 0)
            return i;
    }
    return -1;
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
