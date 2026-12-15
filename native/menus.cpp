// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include <Qsci/qscicommandset.h>
#include <QActionGroup>
#include <QClipboard>
#include <QDate>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QMenuBar>
#include <QTableWidget>
#include <QWidgetAction>

static const QString radioMenuStyle = QStringLiteral(
        "QMenu { menu-scrollable: 1; }"
        "QMenu::indicator:exclusive {width:8px;height:8px;border-radius:5px;"
        "border:1px solid #868e98;background:transparent;}"
        "QMenu::indicator:exclusive:checked {background:#50adf8;border:1px solid #427caa;}"
        "QMenu::indicator:exclusive:checked:selected {background:white;border-color:white;}");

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
    explorerLabels();
    findBar->translate();
    lineBar->translate();
    minimap->setAccessibleName(Leditor::tr("Minimap"));
    plus->setAccessibleName(Leditor::tr("New tab"));
    plus->setToolTip(plus->accessibleName());
    for (int i = 0; i < tabs->count(); ++i) {
        auto *area = static_cast<TextArea *>(tabs->tabData(i).value<QWidget *>());
        if (area->unsupported) area->unsupported->setText(previewError(area->failedPdf));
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
    workspaceKeys.clear();
    auto bind = [this](QAction *action, const char *keys) {
        action->setShortcut(QKeySequence(QString::fromLatin1(keys)));
        workspaceKeys.append(action);
    };
    auto *file = menuBar()->addMenu(Leditor::tr("&File"));
    auto add = [&](QString label, QKeySequence key, Action action) {
        auto *item = file->addAction(label);
        item->setShortcut(key);
        connect(item, &QAction::triggered, this, [this, action] { invoke(action); });
        return item;
    };
    add(Leditor::tr("&New file"), QKeySequence::New, Action::New);
    add(Leditor::tr("&Open file…"), QKeySequence::Open, Action::Open);
    auto *openRoot = file->addAction(Leditor::tr("Open folder…"), this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, Leditor::tr("Open folder"));
        if (!dir.isEmpty()) { folders->open(dir); setExplorer(true); }
    });
    closeRoot = file->addAction(Leditor::tr("Close folder"),this,[this]{folders->closeRoot(folders->currentIndex());});
    closeRoot->setEnabled(folders->count() > 0);
    auto *newRoot = file->addAction(Leditor::tr("New folder…"),this,[this]{
        const QString parent = QFileDialog::getExistingDirectory(this,Leditor::tr("Choose parent folder"));
        if (!parent.isEmpty()) { folders->createIn(parent,true,true); if (folders->count()) setExplorer(true); }
    });
    bind(openRoot,"Ctrl+Shift+O");
    bind(closeRoot,"Ctrl+Shift+W");
    bind(newRoot,"Ctrl+Shift+N");
    closeFile = add(Leditor::tr("&Close file"), QKeySequence(QStringLiteral("Ctrl+W")), Action::Close);
    file->addSeparator();
    saveFile = add(Leditor::tr("&Save"), QKeySequence::Save, Action::Save);
    saveAs = add(Leditor::tr("Save &as…"), QKeySequence(QStringLiteral("Ctrl+Shift+S")), Action::SaveAs);
    createEditMenu();
    auto *view = menuBar()->addMenu(Leditor::tr("&View"));
    auto *toggle = view->addAction(Leditor::tr("Toggle File Explorer"),this,[this]{setExplorer(panel->isHidden());});
    toggle->setShortcut(QKeySequence("Ctrl+D"));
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
    fontOptions(view);
    syntaxOptions(view);
    viewingOptions(view);
    auto *windowMenu = menuBar()->addMenu(Leditor::tr("&Window"));
    auto cycle = [this](int delta) {
        const int count = tabs->count();
        if (count) tabs->setCurrentIndex((tabs->currentIndex()+delta+count)%count);
        if (text) text->setFocus();
    };
    bind(windowMenu->addAction(Leditor::tr("Next tab"),this,[cycle]{ cycle(1); }),"Ctrl+Tab");
    bind(windowMenu->addAction(Leditor::tr("Previous tab"),this,[cycle]{ cycle(-1); }),"Ctrl+Shift+Tab");
    auto *term = menuBar()->addMenu(Leditor::tr("&Terminal"));
    bind(term->addAction(Leditor::tr("Open new terminal"),terminal,&TerminalPanel::open),"Ctrl+T");
    closeTerminal = term->addAction(Leditor::tr("Close terminal"),terminal,&TerminalPanel::closeCurrent);
    bind(closeTerminal,"Alt+Del");
    closeTerminal->setEnabled(!terminal->isHidden());
    showTerminal = term->addAction(Leditor::tr("Show terminal area"),terminal,&TerminalPanel::toggle);
    bind(showTerminal,"Ctrl+J");
    showTerminal->setCheckable(true);
    showTerminal->setChecked(!terminal->isHidden());
    terminal->translate();
    auto *other = menuBar()->addMenu(Leditor::tr("&Other"));
    sessionOptions(other);
    themeOptions(other);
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
    editCommands = edit->menuAction();
    auto *search = edit->addAction(Leditor::tr("Find and replace"),this,[this]{ toggleFind(); });
    search->setShortcut(QKeySequence::Find);
    edit->addSeparator();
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
        if (text && !text->nonText()) text->newline();
    });
    edit->addSeparator();
    smart = setting(edit, Leditor::tr("Smart indentation"), "edit/smart", true);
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
            static_cast<TextArea *>(stack->widget(i))->configureIndent(spaces->isChecked(), width->value(), smart->isChecked());
        updateFooter();
    };
    connect(smart, &QAction::toggled, this, applyIndent);
    connect(spaces, &QAction::toggled, this, applyIndent);
    connect(width, &QSpinBox::valueChanged, this, applyIndent);
    editingOptions(edit);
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
        auto *item = menu.addAction(label, this, [this, target, action] { onTab(target, action); });
        if (target->nonText() && (action == Action::Save || action == Action::SaveAs || action == Action::Duplicate)) item->setEnabled(false);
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
             Leditor::tr("Release date: %1").arg(QLocale().toString(QDate(2026, 12, 15), QLocale::ShortFormat)),
             Leditor::tr("GitHub:")}) {
        auto *label = new QLabel(line);
        label->setAlignment(Qt::AlignCenter);
        layout->addWidget(label);
    }
    auto *link = new QLabel(QStringLiteral("<a href='https://github.com/Bartzin55/Leditor'>github.com/Bartzin55/Leditor</a>"));
    link->setObjectName("repositoryLink"); link->setAlignment(Qt::AlignCenter);
    link->setTextInteractionFlags(Qt::TextBrowserInteraction);
    link->setOpenExternalLinks(true);
    layout->addWidget(link);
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
    add(QKeySequence(Qt::Key_Return), Leditor::tr("New line (preserve indentation when smart indentation is on)"));
    add(QKeySequence(Qt::Key_Backspace), Leditor::tr("Delete back or remove one smart indent"));
    add(QKeySequence(Qt::Key_Tab), Leditor::tr("Indent or insert one tab unit"));
    add(QKeySequence(QStringLiteral("Shift+Tab")), Leditor::tr("Unindent current or selected lines"));
    for (auto *menu : menuBar()->findChildren<QMenu *>())
        for (auto *action : menu->actions())
            for (auto key : action->shortcuts()) add(key, QString(action->text()).remove('&'));
    for (const auto &entry : {qMakePair(Leditor::tr("Ctrl + wheel up"), Leditor::tr("Zoom in")),
                              qMakePair(Leditor::tr("Ctrl + wheel down"), Leditor::tr("Zoom out"))}) {
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(entry.first));
        table->setItem(row, 1, new QTableWidgetItem(entry.second));
    }
    add(QKeySequence("Ctrl+Shift+C"),Leditor::tr("Copy terminal selection"));
    add(QKeySequence("Ctrl+Shift+V"),Leditor::tr("Paste into terminal"));
    // Read the engine's active key map, including alternate bindings.
    QsciScintilla defaults;
    auto *engine = text ? static_cast<QsciScintilla *>(text) : &defaults;
    for (auto *cmd : engine->standardCommands()->commands()) {
        add(QKeySequence(cmd->key()), cmd->description());
        add(QKeySequence(cmd->alternateKey()), cmd->description());
    }
    for (const auto &key : {"Ctrl+C","Ctrl+X","Ctrl+V","Delete","F2","F12"}) {
        const int row = table->rowCount(); table->insertRow(row);
        table->setItem(row,0,new QTableWidgetItem(QString::fromLatin1(key)));
        QString label = QString(key) == "Ctrl+C" ? Leditor::tr("Copy") : QString(key) == "Ctrl+X" ? Leditor::tr("Cut") :
            QString(key) == "Ctrl+V" ? Leditor::tr("Paste") : QString(key) == "Delete" ? Leditor::tr("Delete") : Leditor::tr("Rename…");
        table->setItem(row,1,new QTableWidgetItem(Leditor::tr("File Explorer") + " · " + label));
    }
    for (auto item : {qMakePair(QStringLiteral("Ctrl+C"),Leditor::tr("Copy selected PDF text")),
                      qMakePair(QStringLiteral("↑ / ↓"),Leditor::tr("Select a suggestion")),
                      qMakePair(QStringLiteral("Enter / Tab"),Leditor::tr("Accept a suggestion")),
                      qMakePair(QStringLiteral("Esc"),Leditor::tr("Dismiss suggestions")),
                      qMakePair(QStringLiteral("Enter"),Leditor::tr("Go to the entered line")),
                      qMakePair(QStringLiteral("↑ / ↓"),Leditor::tr("Search bar: switch fields")),
                      qMakePair(QStringLiteral("Enter / Shift+Enter"),Leditor::tr("Find: next / previous match")),
                      qMakePair(QStringLiteral("Enter / Shift+Enter"),Leditor::tr("Replace: one / all occurrences"))}) {
        int row = table->rowCount(); table->insertRow(row);
        table->setItem(row,0,new QTableWidgetItem(item.first));
        table->setItem(row,1,new QTableWidgetItem(item.second));
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(table);
    dialog.resize(580, 430);
    dialog.exec();
}

QAction *Window::setting(QMenu *menu, const QString &label, const QString &key, bool initial) {
    auto *item = menu->addAction(label);
    item->setCheckable(true);
    item->setChecked(prefs.value(key, initial).toBool());
    connect(item, &QAction::toggled, this, [this, key](bool enabled) { prefs.setValue(key, enabled); });
    return item;
}

void Window::viewingOptions(QMenu *view) {
    lineAction = view->addAction(Leditor::tr("Go to line"),this,[this]{toggleLine();});
    lineAction->setShortcut(QKeySequence("Ctrl+G"));
    lineAction->setEnabled(text && !text->nonText());
    mapAction = setting(view,Leditor::tr("Minimap"),"view/minimap",false);
    minimap->setAccessibleName(mapAction->text());
    connect(mapAction,&QAction::toggled,this,[this](bool on){
        minimap->setVisible(on && text && !text->nonText());
    });
    view->addSeparator();
    auto zoomAction = [&](const QString &caption, QList<QKeySequence> keys, int step) {
        auto *item = view->addAction(caption, this, [this, step] {
            if (text) text->setPercent(step ? text->zoomPercent + step : 100);
        });
        item->setShortcuts(keys);
    };
    zoomAction(Leditor::tr("Zoom in"), {QKeySequence("Ctrl++"), QKeySequence("Ctrl+Shift++")}, 5);
    zoomAction(Leditor::tr("Zoom out"), {QKeySequence("Ctrl+-")}, -5);
    zoomAction(Leditor::tr("Reset zoom"), {QKeySequence("Ctrl+=")}, 0);
    auto *field = new QWidget(view);
    auto *row = new QHBoxLayout(field);
    auto *label = new QLabel(Leditor::tr("Zoom"), field);
    zoomBox = new QSpinBox(field);
    zoomBox->setRange(5, 800);
    zoomBox->setValue(text ? text->zoomPercent : 100);
    zoomBox->setKeyboardTracking(false);
    zoomBox->setSuffix("%");
    zoomBox->setAccessibleName(label->text());
    label->setBuddy(zoomBox);
    row->addWidget(label); row->addWidget(zoomBox);
    auto *widgetAction = new QWidgetAction(view);
    widgetAction->setDefaultWidget(field);
    view->addAction(widgetAction);
    connect(zoomBox, &QSpinBox::valueChanged, this, [this](int pct) { if (text) text->setPercent(pct); });
    view->addSeparator();
    matchBraces = setting(view, Leditor::tr("Match brackets"), "view/brackets", true);
    showSpace = setting(view, Leditor::tr("Show whitespace"), "view/whitespace", true);
    guides = setting(view, Leditor::tr("Indentation guides"), "view/guides", true);
    for (auto *option : {matchBraces, showSpace, guides})
        connect(option, &QAction::toggled, this, [this] {
            for (int i = 0; i < stack->count(); ++i)
                static_cast<TextArea *>(stack->widget(i))->visuals(matchBraces->isChecked(), showSpace->isChecked(), guides->isChecked());
        });
}

void Window::editingOptions(QMenu *edit) {
    edit->addSeparator();
    completion = setting(edit, Leditor::tr("Autocomplete"), "edit/autocomplete", true);
    connect(completion, &QAction::toggled, this, [this](bool enabled) {
        for (int i = 0; i < stack->count(); ++i)
            static_cast<TextArea *>(stack->widget(i))->autocomplete(enabled);
    });
    pairs = setting(edit, Leditor::tr("Auto-close delimiters"), "edit/pairs", true);
    connect(pairs, &QAction::toggled, this, [this](bool enabled) {
        for (int i = 0; i < stack->count(); ++i) static_cast<TextArea *>(stack->widget(i))->autoPairs = enabled;
    });
    trim = setting(edit, Leditor::tr("Trim trailing whitespace on save"), "edit/trim", false);
    edit->addSeparator();
    auto *lines = edit->addAction(Leditor::tr("Sort selected lines"), this, [this] { if (text) line_edits::sortLines(*text); });
    auto *chars = edit->addAction(Leditor::tr("Sort selected characters"), this, [this] { if (text) line_edits::sortCharacters(*text); });
    connect(edit, &QMenu::aboutToShow, edit, [this, lines, chars] {
        const bool selected = text && !text->SendScintilla(QsciScintilla::SCI_GETSELECTIONEMPTY);
        lines->setEnabled(selected); chars->setEnabled(selected);
    });
}


void Window::detectSyntax(TextArea *area) {
    if (!area->manualSyntax && !area->nonText())
        area->syntax(detect->isChecked() ? ed_detect(slice(area->displayName.toUtf8())) : 0);
}

void Window::syntaxOptions(QMenu *view) {
    syntaxMenu = view->addMenu(Leditor::tr("Syntax Highlighting"));
    syntaxMenu->setStyleSheet(radioMenuStyle);
    detect = setting(syntaxMenu, Leditor::tr("Detect language"), "view/detectLanguage", true);
    syntaxMenu->addSeparator();
    modes = new QActionGroup(syntaxMenu);
    for (size_t i = 0; ; ++i) {
        const auto mode = ed_mode(i);
        if (!mode.name.len) break;
        auto *action = syntaxMenu->addAction(i ? decodeUtf8(mode.name) : Leditor::tr("Plain text"));
        action->setCheckable(true);
        modes->addAction(action);
        connect(action, &QAction::triggered, this, [this, i] {
            if (!text || text->nonText()) return;
            text->manualSyntax = true;
            text->syntax(i);
        });
    }
    connect(detect, &QAction::toggled, this, [this] {
        for (int i = 0; i < stack->count(); ++i) {
            auto *area = static_cast<TextArea *>(stack->widget(i));
            if (area == text) area->manualSyntax = false;
            detectSyntax(area);
        }
        if (text) modes->actions().at(text->syntaxIndex)->setChecked(true);
    });

    auto *ruler = view->addMenu(Leditor::tr("Ruler"));
    edge = setting(ruler, Leditor::tr("Show ruler"), "view/ruler", false);
    auto *field = new QWidget(ruler);
    auto *row = new QHBoxLayout(field);
    auto *label = new QLabel(Leditor::tr("Column"), field);
    column = new QSpinBox(field);
    column->setRange(10, 200);
    column->setValue(prefs.value("view/rulerColumn", 80).toInt());
    column->setAccessibleName(label->text());
    column->setKeyboardTracking(false);
    label->setBuddy(column);
    row->addWidget(label);
    row->addWidget(column);
    auto *action = new QWidgetAction(ruler);
    action->setDefaultWidget(field);
    ruler->addAction(action);
    auto apply = [this] {
        prefs.setValue("view/rulerColumn", column->value());
        for (int i = 0; i < stack->count(); ++i)
            static_cast<TextArea *>(stack->widget(i))->ruler(edge->isChecked(), column->value());
    };
    connect(column, &QSpinBox::valueChanged, this, apply);
    connect(edge, &QAction::toggled, this, apply);
}

void Window::applyFont(const QString &family) {
    editorFamily = family;
    prefs.setValue("view/font", family);
    for (int i = 0; i < stack->count(); ++i)
        static_cast<TextArea *>(stack->widget(i))->editorFont(family);
}

void Window::fontOptions(QMenu *view) {
    auto *menu = view->addMenu(Leditor::tr("Fonts"));
    menu->setObjectName("fontMenu");
    menu->setStyleSheet(radioMenuStyle);
    auto *group = new QActionGroup(menu);
    auto warn = [this](const QString &name) {
        notice(Leditor::tr("Leditor cannot use “%1”. Please choose another monospaced TTF or OTF font.").arg(name));
    };
    auto populate = [this,menu,group,warn] {
        if (!fonts.supports(editorFamily)) {
            warn(editorFamily);
            applyFont({});
        }
        menu->clear();
        auto add = [&](const QString &family) {
            auto *action = menu->addAction(family.isEmpty() ? Leditor::tr("System Default")
                                                           : QString(family).replace("&", "&&"));
            group->addAction(action);
            action->setCheckable(true);
            action->setData(family);
            action->setChecked(family == editorFamily);
        };
        add({});
        menu->addSeparator();
        for (const auto &name : fonts.families()) add(name);
    };
    populate();
    connect(menu, &QMenu::aboutToShow, this, [this,populate] {
        fonts.refresh();
        populate();
    });
    connect(group, &QActionGroup::triggered, this, [this,group,warn](QAction *action) {
        const QString name = action->data().toString();
        if (fonts.supports(name)) {
            applyFont(name);
            return;
        }
        for (auto *option : group->actions())
            if (option->data().toString() == editorFamily) option->setChecked(true);
        warn(name);
    });
}
