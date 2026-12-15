// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include "pdf_view.h"
#include "explorer_icons.h"
#include "file_save.h"
#include <QCloseEvent>
#include <QActionGroup>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QPainter>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSplitter>
#include <filesystem>

namespace {
QString string(Bytes bytes) {
    if (!bytes.len) return {};
    return QString::fromUtf8(reinterpret_cast<const char *>(bytes.data), bytes.len);
}

}

Window::Window(void *state, Dispatch dispatch, Language &language) : state(state), dispatch(dispatch), language(language) {
    setObjectName("leditor");
    resize(1000, 580);
    stack = new QStackedWidget(this);
    stack->setContentsMargins(4, 2, 4, 4);
    auto *central = new QWidget;
    central->setObjectName("workspace");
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
    auto *split = new QSplitter;
    split->setObjectName("explorerSplit");
    panel = new QWidget;
    panel->setObjectName("explorerPanel");
    auto *sidebar = new QVBoxLayout(panel);
    sidebar->setContentsMargins(2,0,2,2); sidebar->setSpacing(1);
    auto *toolbar = new QHBoxLayout;
    explorerTitle = new QLabel;
    toolbar->addWidget(explorerTitle);
    auto button = [&](QStyle::StandardPixmap icon) {
        auto *b = new QToolButton;
        b->setIcon(style()->standardIcon(icon)); toolbar->addWidget(b); return b;
    };
    newFileButton = button(QStyle::SP_FileIcon);
    auto fileIcon = newFileButton->icon().pixmap(20,20);
    {
        QPainter mark(&fileIcon);
        mark.setPen(QPen(QColor("#72bafa"),3));
        mark.drawLine(14,10,14,19); mark.drawLine(10,15,19,15);
    }
    newFileButton->setIcon(fileIcon);
    newFolderButton = button(QStyle::SP_FileDialogNewFolder);
    toolbar->addStretch();
    collapse = button(QStyle::SP_ArrowLeft);
    reveal = new QToolButton;
    reveal->setIcon(style()->standardIcon(QStyle::SP_ArrowRight));
    row->insertWidget(0,reveal);
    sidebar->addLayout(toolbar);
    folders = new Folders;
    sidebar->addWidget(folders);
    connect(newFileButton,&QToolButton::clicked,this,[this]{ folders->createSelected(false); });
    connect(newFolderButton,&QToolButton::clicked,this,[this]{ folders->createSelected(true); });
    connect(collapse,&QToolButton::clicked,this,[this]{ setExplorer(false); });
    connect(reveal,&QToolButton::clicked,this,[this]{ setExplorer(true); });
    folders->openFile = [this](const QString &path) { openPath(path); };
    folders->changed = [this] {
        bool open = folders->count() > 0;
        newFileButton->setEnabled(open); newFolderButton->setEnabled(open);
        if (closeRoot) closeRoot->setEnabled(open);
        trackPaths(); scheduleCheckpoint();
    };
    folders->pathsChanged = [this](QString from,QString to){ reconcile(from,to); };
    folders->pending = [this](QString path) {
        for (int i=0; i<stack->count(); ++i) {
            auto *a=static_cast<TextArea *>(stack->widget(i));
            if (fileops::inside(a->path,path) && a->isModified()) return true;
        }
        return false;
    };
    auto *documents = new QWidget;
    documents->setObjectName("documents");
    auto *docLayout = new QVBoxLayout(documents);
    docLayout->setContentsMargins(0,0,0,0); docLayout->setSpacing(0);
    docLayout->addLayout(row);
    auto *editorRow = new QHBoxLayout;
    editorRow->setSpacing(0);
    minimap = new Minimap;
    editorRow->addWidget(stack,1); editorRow->addWidget(minimap);
    auto *vertical = new QSplitter(Qt::Vertical);
    vertical->setObjectName("terminalSplit");
    vertical->setChildrenCollapsible(false);
    vertical->setHandleWidth(5);
    auto *editor = new QWidget;
    auto *editLayout = new QVBoxLayout(editor);
    editLayout->setContentsMargins(0,0,0,0);
    editLayout->setSpacing(0);
    editLayout->addLayout(editorRow,1);
    findBar = new FindBar; editLayout->addWidget(findBar);
    lineBar = new LineBar; editLayout->addWidget(lineBar);
    terminal = new TerminalPanel;
    terminal->directory = [this] {
        return folders->currentIndex() < 0 ? QDir::homePath() : folders->tabToolTip(folders->currentIndex());
    };
    terminal->visibilityChanged = [this](bool shown) {
        showTerminal->setChecked(shown);
        closeTerminal->setEnabled(shown);
        if (!shown && text) text->setFocus();
    };
    vertical->addWidget(editor);
    vertical->addWidget(terminal);
    vertical->setSizes({380,150});
    vertical->setStretchFactor(0,1);
    docLayout->addWidget(vertical,1);
    split->addWidget(panel); split->addWidget(documents);
    split->setChildrenCollapsible(false); split->setStretchFactor(1,1); split->setSizes({220,780});
    layout->addWidget(split);
    explorerLabels();
    pathTimer.setSingleShot(true);
    connect(&pathTimer,&QTimer::timeout,this,[this]{ checkPaths(); });
    connect(&watcher,&QFileSystemWatcher::directoryChanged,this,[this]{ pathTimer.start(80); });
    footer = new Footer;
    layout->addWidget(footer);
    setCentralWidget(central);
    editorFamily = prefs.value("view/font").toString();
    createMenus();
    if (!fonts.installed())
        notice(Leditor::tr("Could not install the fonts in %1. Built-in fonts are still available.").arg(fonts.path()));
    connect(tabs, &QTabBar::currentChanged, this, [this] { activate(); });
    tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tabs, &QTabBar::customContextMenuRequested, this, [this](QPoint pos) { tabMenu(pos); });
    startTheme();
    restoreGeometry(prefs.value("window/geometry").toByteArray());
    checkpointTimer.setSingleShot(true);
    checkpointTimer.setInterval(950);
    connect(&checkpointTimer, &QTimer::timeout, this, [this] {
        if (busy) { scheduleCheckpoint(); return; }
        checkpoint();
    });
    connect(tabs, &QTabBar::tabMoved, this, [this] { scheduleCheckpoint(); });
    restoreLastSession();
    if (!tabs->count()) invoke(Action::New);
    starting = false;
    setExplorer(prefs.value("view/explorer",folders->count()>0).toBool());
    folders->changed();
}

bool Window::invoke(Action action) {
    if (busy || (text && text->nonText() && (action == Action::Save || action == Action::SaveAs || action == Action::Duplicate))) return false;
    QScopedValueRollback<bool> guard(busy, true);
    return dispatch(state, this, action);
}

void Window::toggleLine() {
    if (!text || text->nonText()) return;
    if (!findBar->isHidden()) findBar->toggle();
    lineBar->toggle();
}
void Window::toggleFind() {
    if (!text || text->nonText()) return;
    if (!lineBar->isHidden()) lineBar->toggle();
    findBar->toggle();
}
void Window::activate() {
    const int i = tabs->currentIndex();
    text = static_cast<TextArea *>(tabs->tabData(i).value<QWidget *>());
    if (text) stack->setCurrentWidget(text);
    findBar->attach(text);
    lineBar->attach(text);
    minimap->attach(text);
    lineAction->setEnabled(text && !text->nonText());
    minimap->setVisible(text && !text->nonText() && mapAction->isChecked());
    for (auto *item : {saveFile, saveAs, closeFile}) item->setEnabled(text != nullptr);
    syntaxMenu->setEnabled(text && !text->nonText());
    if (text) modes->actions().at(text->syntaxIndex)->setChecked(true);
    editCommands->setEnabled(text && !text->nonText());
    if (text && text->nonText()) { saveFile->setEnabled(false); saveAs->setEnabled(false); }
    tabs->setVisible(text != nullptr);
    plus->setVisible(text != nullptr);
    updateHistory();
    updateClipboard();
    setWindowTitle(text ? Leditor::tr("%1[*] - Leditor").arg(
            text->path.isEmpty() ? text->displayName : QDir::toNativeSeparators(text->path)) : QStringLiteral("Leditor"));
    setWindowModified(text && text->isModified());
    if (text) {
        if (!findBar->isAncestorOf(QApplication::focusWidget()) && !lineBar->isAncestorOf(QApplication::focusWidget())) text->setFocus();
        QSignalBlocker block(zoomBox);
        zoomBox->setValue(text->zoomPercent);
        updateFooter();
        scheduleCheckpoint();
    }
}

void Window::updateFooter() {
    footer->setVisible(text && !text->unsupported);
    if (text && !text->unsupported) footer->refresh(*text, saving);
}

void Window::prepareManualSave() {
    text->autoTimer.stop();
    if (trim->isChecked()) line_edits::trim(*text, false);
    text->deferredTrim = -1;
}

void Window::showSaving(bool active) {
    saving = active;
    updateFooter();
    // Writing is synchronous. Paint the status before I/O without dispatching input.
    if (active) footer->repaint();
}

void Window::updateClipboard() {
    cut->setEnabled(text != nullptr);
    copy->setEnabled(text != nullptr);
    paste->setEnabled(text && text->SendScintilla(QsciScintilla::SCI_CANPASTE));
}

void Window::updateHistory() {
    undo->setEnabled(text && text->isUndoAvailable());
    redo->setEnabled(text && text->isRedoAvailable());
}

void Window::addDocument(QString path, Bytes bytes, int eol) {
    auto *area = new TextArea;
    area->setObjectName("editor");
    area->colors(Theme::forDark(darkTheme));
    area->editorFont(editorFamily);
    area->toggleFind = [this]{ toggleFind(); };
    area->toggleLine = [this]{ toggleLine(); };
    area->toggleExplorer = [this]{ setExplorer(panel->isHidden()); };
    area->configure(numbers->isChecked(), wrap->isChecked());
    area->configureIndent(spaces->isChecked(), width->value(), smart->isChecked());
    area->ruler(edge->isChecked(), column->value());
    area->visuals(matchBraces->isChecked(), showSpace->isChecked(), guides->isChecked());
    area->autoPairs = pairs->isChecked();
    area->autocomplete(completion->isChecked());
    const int oldZoom = prefs.value("view/zoom", 0).toInt();
    area->setPercent(prefs.value("view/zoomPercent", 100 + qRound(10000.0 * oldZoom / area->baseSize)).toInt());
    area->zoomChanged = [this, area](int pct) {
        if (area != text) return;
        QSignalBlocker block(zoomBox);
        zoomBox->setValue(pct);
        updateFooter();
        if (!starting) prefs.setValue("view/zoomPercent", pct);
    };
    area->autoTimer.setSingleShot(true);
    area->autoTimer.setInterval(650);
    connect(area, &QsciScintilla::textChanged, this, [this, area] {
        if (!starting && automatic->isChecked()) area->autoTimer.start();
        scheduleCheckpoint();
    });
    connect(&area->autoTimer, &QTimer::timeout, this, [this, area] {
        if (documentIndex(area) < 0 || !automatic->isChecked()) return;
        if (busy || QApplication::activeModalWidget()) { area->autoTimer.start(); return; }
        autoSave(area, false);
    });
    connect(area, &QsciScintilla::cursorPositionChanged, this, [this, area](int line, int) {
        if (area->deferredTrim >= 0 && area->deferredTrim != line && automatic->isChecked())
            area->autoTimer.start();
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

void Window::nameDocument(const QString &path, const QString &alias) {
    const int i = tabs->currentIndex();
    const bool changed = text->path != path;
    text->path = path;
    text->defaultTitle = alias.isEmpty() && path.isEmpty();
    text->displayName = path.isEmpty() ? (alias.isEmpty() ? Leditor::tr("Untitled") : alias)
                                       : QFileInfo(path).fileName();
    if (changed) detectSyntax(text);
    tabs->setTabText(i, QString(text->displayName).replace("&", "&&"));
    tabs->setTabIcon(i, ExplorerIcons::shared().document(text->defaultTitle ? QString() : text->displayName));
    tabs->setTabToolTip(i, QDir::toNativeSeparators(path));
    activate();
    trackPaths();
}

void Window::removeDocument() {
    const int i = tabs->currentIndex();
    auto *old = text;
    old->autoTimer.stop();
    stack->removeWidget(old);
    tabs->removeTab(i);
    old->deleteLater();
    trackPaths();
    activate();
}

bool Window::openPath(const QString &path) {
    QScopedValueRollback<QString> requested(pendingOpen, path);
    return invoke(Action::Open);
}

void Window::onTab(TextArea *target, Action action) {
    QPointer<TextArea> previous = text;
    tabs->setCurrentIndex(tabs->indexOfPage(target));
    const bool completed = invoke(action);
    if (previous && previous != target && (action != Action::Duplicate || !completed)) {
        const int index = tabs->indexOfPage(previous);
        if (index >= 0) tabs->setCurrentIndex(index);
    }
}

void Window::closeEvent(QCloseEvent *event) {
    if (busy || !terminal->confirmExit()) { event->ignore(); return; }
    checkPaths();
    if (restore->isChecked() && session.owned()) {
        checkpointTimer.stop();
        for (int i = 0; i < stack->count(); ++i) autoSave(static_cast<TextArea *>(stack->widget(i)), true);
        reportedSessionError.clear();
        if (!checkpoint()) { event->ignore(); return; }
    } else if (!invoke(Action::Quit)) { event->ignore(); return; }
    checkpointTimer.stop();
    prefs.setValue("window/geometry", saveGeometry());
    prefs.sync();
    event->accept();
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

int ui_count(Window *w) { return w->tabs->count(); }
Bytes ui_path(Window *w) {
    w->selectedPath = w->text->path.toUtf8();
    return {reinterpret_cast<const std::uint8_t *>(w->selectedPath.constData()),std::size_t(w->selectedPath.size())};
}
struct MimeFacts { Bytes name; bool plain,zip,unknown; };
extern "C" MimeFacts ui_mime(Bytes path,Bytes sample,bool extension) {
    QMimeDatabase db;
    const auto mime=extension ? db.mimeTypeForFile(decodeUtf8(path),QMimeDatabase::MatchExtension)
        : db.mimeTypeForData(QByteArray::fromRawData(reinterpret_cast<const char *>(sample.data),qsizetype(sample.len)));
    static thread_local QByteArray name;
    name=mime.name().toUtf8();
    return {slice(name),mime.inherits("text/plain"),mime.inherits("application/zip"),mime.isDefault()};
}
void ui_binary(Window *w, Bytes path, bool pdf) {
    w->addDocument(string(path),{},0);
    if (pdf) {
        auto *view = new PdfView(w->text->viewport());
        if (view->load(string(path))) {
            w->text->showPreview(view, [view](int pct) { view->zoom(pct); });
        } else {
            delete view;
        }
    } else {
        auto image = ImageCanvas::load(string(path));
        if (!image.isNull()) w->text->showImage(std::move(image));
    }
    if (!w->text->preview()) {
        w->text->unsupportedPage(Window::previewError(pdf), pdf);
        w->tabs->setTabTextColor(w->tabs->currentIndex(),w->warningColor());
    }
    w->activate();
}
bool ui_needs_prompt(Window *w) {
    if (w->text->nonText()) return false;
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
    return static_cast<Choice>(dialog.exec()); // Escape and title-bar close return Rejected (0).
}

Bytes ui_choose(Window *w, bool save, Bytes current) {
    QString path;
    if (save) {
        const QString initial = current.len ? string(current) : w->text->displayName;
        path = QFileDialog::getSaveFileName(w, Leditor::tr("Save as"), initial);
    } else {
        path = w->pendingOpen.isEmpty() ? QFileDialog::getOpenFileName(w, Leditor::tr("Open file")) : w->pendingOpen;
    }
    w->selectedPath = path.toUtf8();
    return {reinterpret_cast<const std::uint8_t *>(w->selectedPath.constData()),
            static_cast<std::size_t>(w->selectedPath.size())};
}

bool ui_write(Window *w, Bytes path) {
    if (w->text->nonText()) return false;
    w->prepareManualSave();
    w->showSaving(true);
    const auto message = writeDocument(*w->text, string(path), false);
    w->showSaving(false);
    if (message.isEmpty()) return true;
    QMessageBox::critical(w, "Leditor", Leditor::tr("Could not save the file.\n%1").arg(message));
    return false;
}
void ui_saved(Window *w, Bytes path) {
    w->text->setModified(false);
    w->nameDocument(string(path));
}
void ui_show_document(Window *w, Bytes path, Bytes text, int eol, bool bom) {
    w->addDocument(string(path), text, eol);
    w->text->bom = bom;
    if (path.len) w->text->diskHash = contentHash(editorBytes(*w->text), bom);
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
    w->text->bom = source->bom;
    if (size) {
        w->text->SendScintilla(QsciScintilla::SCI_ADDTEXT, size, snapshot.constData());
        w->text->SendScintilla(QsciScintilla::SCI_GOTOPOS, 0);
    }
}

Bytes ui_rename_prompt(Window *w) {
    bool ok;
    const auto name=QInputDialog::getText(w,Leditor::tr("Rename"),Leditor::tr("New name"),
        QLineEdit::Normal,w->text->displayName,&ok);
    if (!ok) return {};
    w->selectedPath=name.toUtf8();
    return slice(w->selectedPath);
}
void ui_file_warning(Window *w,int code,Bytes detail) {
    const QString text=code==0 ? Leditor::tr("This file is already open in another tab.") :
        code==1 ? Leditor::tr("Enter a file name without a folder.") :
        Leditor::tr("Could not rename the file.\n%1").arg(Leditor::tr(decodeUtf8(detail).toUtf8().constData()));
    QMessageBox::warning(w,"Leditor",text);
}
void ui_rebind(Window *w,Bytes old,Bytes name) {
    if (old.len) w->reconcile(decodeUtf8(old),decodeUtf8(name));
    else w->nameDocument({},decodeUtf8(name));
}
bool ui_disk_matches(Window *w) { return sameDiskContents(*w->text); }
bool ui_confirm_overwrite(Window *w) {
    return QMessageBox::question(w,Leditor::tr("Save"),
        Leditor::tr("The file on disk has changed or is missing. Save your version to this path?"),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes;
}

bool ui_confirm_close_all(Window *w) {
    return QMessageBox::question(w, Leditor::tr("Close all"), Leditor::tr("Close all open tabs?"),
                                 QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes;
}
void ui_close(Window *w) { w->removeDocument(); }
void ui_open_error(Window *w, OpenError kind, Bytes detail) {
    if (w->starting) return; // Restoration reports unavailable paths together.
    QString message;
    switch (kind) {
        case OpenError::Io: message = Leditor::tr("Could not open the file.\n%1").arg(string(detail)); break;
        case OpenError::InvalidUtf8: return; // Handled by ui_binary.
        case OpenError::NotRegular: message = Leditor::tr("Select a regular text file."); break;
        case OpenError::TooLarge: message = Leditor::tr("This file exceeds the editor's size limit."); break;
    }
    QMessageBox::critical(w, "Leditor", message);
}

