// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "text_area.h"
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
        text = new TextArea;
        text->setObjectName("editor");
        stack->addWidget(welcome);
        stack->addWidget(text);
        setCentralWidget(stack);
        auto *file = menuBar()->addMenu(Leditor::tr("&File"));
        auto add = [&](QString label, QKeySequence key, Action action) {
            auto *item = file->addAction(label);
            item->setShortcut(key);
            connect(item, &QAction::triggered, this, [this, action] { invoke(action); });
            return item;
        };
        add(Leditor::tr("&New file"), QKeySequence::New, Action::New);
        add(Leditor::tr("&Open file…"), QKeySequence::Open, Action::Open);
        closeFile = add(Leditor::tr("&Close file"), QKeySequence::Close, Action::Close);
        file->addSeparator();
        saveFile = add(Leditor::tr("&Save"), QKeySequence::Save, Action::Save);
        saveAs = add(Leditor::tr("Save &as…"), QKeySequence::SaveAs, Action::SaveAs);
        setStyleSheet(QStringLiteral(
            "QMainWindow#leditor,QMenuBar,QMenu {background:#232323;color:#f2f2f2;}"
            "QMenuBar {border-bottom:1px solid #454545;} QMenuBar::item {padding:3px 12px;}"
            "QMenu {border:1px solid #505050;padding:3px;} QMenu::item {padding:5px 26px 5px 12px;}"
            "QMenu::item:disabled {color:#888;} QMenu::separator {height:1px;background:#454545;}"
            "QMenuBar::item:selected,QMenu::item:selected:enabled {background:#225e99;}"
            "QLabel#welcome {background:#121212;color:#f3f3f3;border:1px solid #484848;}"
            "QsciScintilla#editor {border:1px solid #484848;background:#121212;}"));
        connect(text, &QsciScintilla::modificationChanged, this, &QWidget::setWindowModified);
        display(false, {});
    }
    bool invoke(Action action) {
        if (busy) return false;
        QScopedValueRollback<bool> guard(busy, true);
        return dispatch(state, this, action);
    }
    void display(bool open, const QString &path) {
        for (auto *action : {closeFile, saveFile, saveAs}) action->setEnabled(open);
        stack->setCurrentWidget(open ? static_cast<QWidget *>(text) : welcome);
        setWindowTitle(open ? Leditor::tr("%1[*] - Leditor").arg(
            path.isEmpty() ? Leditor::tr("Untitled") : QDir::toNativeSeparators(path))
                            : QStringLiteral("Leditor"));
        setWindowModified(open && text->isModified());
        if (open) text->setFocus();
    }
    TextArea *text;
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
    QAction *closeFile, *saveFile, *saveAs;
};

int ui_run(void *state, Dispatch dispatch, Bytes catalog) {
    int argc = 1;
    char name[] = "leditor";
    char *argv[] = {name, nullptr};
    QApplication app(argc, argv);
    QApplication::setApplicationName("Leditor");
    QApplication::setApplicationVersion("0.1.0-alpha");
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
    auto *label = new QLabel(Leditor::tr("There are unsaved changes"), &dialog);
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
    w->display(true, string(path));
}
void ui_show_document(Window *w, Bytes path, Bytes text, int eol) {
    w->display(true, string(path));
    w->text->loadText(text, eol);
}
void ui_welcome(Window *w) {
    w->text->loadText({nullptr, 0}, 2);
    w->display(false, {});
}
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
