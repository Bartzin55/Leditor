// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include <QActionGroup>
#include <QStyleHints>

void Window::themeOptions(QMenu *other) {
    auto *menu = other->addMenu(Leditor::tr("Themes"));
    auto *group = new QActionGroup(menu);
    const auto mode = prefs.value("ui/theme","system").toString();
    auto option = [&](const QString &key,const QString &label) {
        auto *action = menu->addAction(label);
        group->addAction(action); action->setCheckable(true); action->setChecked(key == mode);
        connect(action,&QAction::triggered,this,[this,key] {
            prefs.setValue("ui/theme",key); applyTheme();
        });
    };
    option("system",Leditor::tr("System default"));
    option("light",Leditor::tr("Light theme"));
    option("dark",Leditor::tr("Dark theme"));
}

void Window::startTheme() {
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
    connect(qApp->styleHints(),&QStyleHints::colorSchemeChanged,this,[this] { applyTheme(); });
#endif
    qApp->installEventFilter(this);
    applyTheme();
}

bool Window::eventFilter(QObject *obj,QEvent *event) {
    if (obj == qApp && event->type() == QEvent::ApplicationPaletteChange)
        QTimer::singleShot(0,this,[this]{ applyTheme(); });
    // QScintilla, tab widgets and the PTY claim shortcut overrides. Route
    // only workspace commands through the same actions used by the menus.
    if ((event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress)
            && obj==qApp->focusWidget() && qApp->focusWidget()->window()==this) {
        auto *key = static_cast<QKeyEvent *>(event);
        auto code = key->keyCombination();
        if (key->key()==Qt::Key_Backtab)
            code = QKeyCombination(key->modifiers() | Qt::ShiftModifier,Qt::Key_Tab);
        for (auto *action : workspaceKeys) {
            if (action->shortcut()[0]!=code) continue;
            event->accept();
            if (event->type()==QEvent::KeyPress && action->isEnabled()
                    && (!key->isAutoRepeat() || key->key()==Qt::Key_Tab || key->key()==Qt::Key_Backtab))
                action->trigger();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj,event);
}

void Window::applyTheme() {
    const auto mode = prefs.value("ui/theme","system").toString();
    bool dark = mode == "dark";
    if (mode != "light" && mode != "dark") {
        dark = qApp->palette().color(QPalette::Window).lightness() < 128;
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
        const auto scheme = qApp->styleHints()->colorScheme();
        if (scheme != Qt::ColorScheme::Unknown) dark = scheme == Qt::ColorScheme::Dark;
#endif
    }
    if (themeApplied && dark == darkTheme) return;
    themeApplied = true; darkTheme = dark;
    const auto t = Theme::forDark(dark);
    auto p = qApp->palette();
    p.setColor(QPalette::Window,t.window); p.setColor(QPalette::WindowText,t.ink);
    p.setColor(QPalette::Text,t.ink); p.setColor(QPalette::Base,t.paper);
    p.setColor(QPalette::AlternateBase,t.panel); p.setColor(QPalette::Button,t.button);
    p.setColor(QPalette::ButtonText,t.ink); p.setColor(QPalette::PlaceholderText,t.muted);
    p.setColor(QPalette::Highlight,t.selection); p.setColor(QPalette::HighlightedText,Qt::white);
    p.setColor(QPalette::Link,t.accent);
    setPalette(p);
    QString css = QStringLiteral(
        "QMainWindow#leditor,QMenuBar,QMenu,QDialog,QMessageBox,QInputDialog {background:@window;color:@ink;}"
        "#workspace,#documents,#explorerSplit,QSplitter#explorerSplit::handle,"
        "QTabBar#documentTabs {background:@window;border:0;}"
        "QMenu QLabel,QDialog QLabel,QCheckBox {color:@ink;}"
        "QTabBar {color:@ink;} QTabBar::tab {background:@margin;border:1px solid @border;padding:3px 6px;}"
        "QTabBar::tab:selected {background:@button;}"
        "QToolButton {background:@window;color:@ink;border:0;} QToolButton:hover {background:@tint;}"
        "QMenuBar {border-bottom:1px solid @border;} QMenuBar::item {padding:3px 12px;}"
        "QMenu {border:1px solid @border;padding:3px;} QMenu::item {padding:5px 26px 5px 12px;}"
        "QMenu::item:disabled,QPushButton:disabled,QToolButton:disabled {color:@muted;}"
        "QMenu::separator {height:1px;background:@border;}"
        "QMenuBar::item:selected,QMenu::item:selected:enabled {background:@selection;color:white;}"
        "QTableWidget,QTreeView,QListView {background:@paper;alternate-background-color:@panel;color:@ink;"
        "selection-background-color:@selection;selection-color:white;}"
        "QHeaderView::section,QPushButton {background:@button;color:@ink;border:1px solid @border;padding:3px 7px;}"
        "QPushButton:hover {background:@tint;} QPushButton:focus,QToolButton:focus {border:1px solid @accent;}"
        "QPushButton#discard {background:#a92a36;color:white;} QPushButton#save {background:#1768a8;color:white;}"
        "QLineEdit,QSpinBox,QComboBox {background:@paper;color:@ink;border:1px solid @border;padding:2px 4px;"
        "selection-background-color:@selection;selection-color:white;} QLineEdit:focus {border:1px solid @accent;}"
        "#explorerPanel,QTreeView {background:@panel;} #explorerPanel QLabel {color:@ink;} QTreeView {border:0;}"
        "QTreeView::item:selected {background:@selection;color:white;}"
        "QsciScintilla#editor {border:1px solid @border;background:@paper;}"
        "#unsupportedSurface,#unsupportedSurface QLabel {background:@paper;color:@ink;font-weight:bold;}"
        "QSplitter#terminalSplit::handle {background:@window;border-top:1px solid @border;}"
        "QSplitter#terminalSplit::handle:hover {background:@accent;}"
        "#terminalTabs #dirtyDot {color:#34b954;background:transparent;}"
        "#dirtyDot {color:@gold;background:transparent;} #footer QLabel {color:@muted;} #saveStatus {padding:0 3px;}"
        "#lineBar,#findBar {background:@window;border-top:1px solid @border;} #findBar QLabel {color:@ink;}"
        "#findBar QLabel[role=error] {color:@error;} #findBar QLabel[role=success] {color:@success;}"
        "#findBar QLabel[role=notice] {color:@gold;}");
    for (auto token : {qMakePair("@window",t.window),qMakePair("@ink",t.ink),qMakePair("@margin",t.margin),
                       qMakePair("@border",t.border),qMakePair("@button",t.button),qMakePair("@tint",t.tint),
                       qMakePair("@muted",t.muted),qMakePair("@selection",t.selection),qMakePair("@paper",t.paper),
                       qMakePair("@panel",t.panel),qMakePair("@accent",t.accent),qMakePair("@gold",t.gold),
                       qMakePair("@error",t.error),qMakePair("@success",t.success)})
        css.replace(token.first,token.second);
    setStyleSheet(css);
    for (int i=0;i<stack->count();++i) {
        auto *a = static_cast<TextArea *>(stack->widget(i));
        a->colors(t);
        if (a->unsupported) tabs->setTabTextColor(tabs->indexOfPage(a),QColor(t.error));
    }
    terminal->setDark(dark);
    minimap->update(); lineBar->translate();
    updateFooter();
}
