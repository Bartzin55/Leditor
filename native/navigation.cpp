// SPDX-License-Identifier: GPL-3.0-or-later
#include "navigation.h"
#include <QHBoxLayout>
#include <QPainter>

LineBar::LineBar() {
    setObjectName("lineBar");
    setAttribute(Qt::WA_StyledBackground);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(6,3,6,3);
    field = new QLineEdit;
    field->setObjectName("lineNumber");
    field->setMinimumWidth(32);
    field->setMaximumWidth(164);
    field->installEventFilter(this);
    go = new QPushButton;
    hint = new QLabel;
    hint->setWordWrap(true);
    closeButton = new QToolButton;
    closeButton->setText(QStringLiteral("×"));
    layout->addWidget(field); layout->addWidget(go);
    layout->addWidget(hint,1); layout->addWidget(closeButton);
    connect(field,&QLineEdit::textChanged,this,[this]{refresh();});
    connect(field,&QLineEdit::returnPressed,this,[this]{submit();});
    connect(go,&QPushButton::clicked,this,[this]{submit();});
    connect(closeButton,&QToolButton::clicked,this,[this]{toggle();});
    translate(); hide();
}
void LineBar::translate() {
    go->setText(Leditor::tr("Go to line"));
    field->setAccessibleName(Leditor::tr("Line number"));
    closeButton->setAccessibleName(Leditor::tr("Close"));
    closeButton->setToolTip(closeButton->accessibleName());
    refresh();
}
void LineBar::attach(TextArea *area) {
    if (area && area->nonText()) area = nullptr;
    if (editor == area) return;
    disconnect(linesChanged);
    editor = area;
    if (!area) { hide(); return; }
    linesChanged = connect(area,&QsciScintilla::linesChanged,this,[this]{refresh();});
    if (!isHidden()) {
        field->setText(QString::number(area->SendScintilla(QsciScintilla::SCI_LINEFROMPOSITION,
                           area->SendScintilla(QsciScintilla::SCI_GETCURRENTPOS))+1));
        field->selectAll();
    }
    refresh();
}
void LineBar::refresh() {
    const int count = editor ? editor->lines() : 1;
    const bool valid = ed_line(slice(field->text().toUtf8()),count) >= 0;
    go->setEnabled(editor && valid);
    hint->setText(Leditor::tr("Line 1 to %1. Press Enter to go.").arg(count));
    hint->setStyleSheet(!valid && !field->text().isEmpty() && editor ?
        QStringLiteral("color:%1").arg(editor->theme.error) : QString());
}
void LineBar::submit() {
    if (!editor) return;
    const int line = ed_line(slice(field->text().toUtf8()),editor->lines());
    if (line < 0) return;
    ed_jump(engine(*editor),line);
    toggle();
}
void LineBar::toggle() {
    if (!isHidden()) { hide(); if (editor) editor->setFocus(); }
    else if (editor) {
        const int line = editor->SendScintilla(QsciScintilla::SCI_LINEFROMPOSITION,
                              editor->SendScintilla(QsciScintilla::SCI_GETCURRENTPOS));
        field->setText(QString::number(line+1)); show(); refresh();
        field->setFocus(Qt::ShortcutFocusReason); field->selectAll();
    }
}
bool LineBar::eventFilter(QObject *obj,QEvent *event) {
    if (event->type()==QEvent::ShortcutOverride) {
        auto *key=static_cast<QKeyEvent *>(event);
        if (key->modifiers()==Qt::ControlModifier && (key->key()==Qt::Key_G || key->key()==Qt::Key_F))
            return false;
        event->accept(); return true;
    }
    return QWidget::eventFilter(obj,event);
}

Minimap::Minimap() {
    restyle.setSingleShot(true);
    restyle.setInterval(150);
    connect(&restyle, &QTimer::timeout, this, [this] {
        if (isVisible() && editor && editor->syntaxIndex) {
            finishStyles();
            dirty = true;
            update();
        }
    });
    setObjectName("minimap");
    setFixedWidth(86);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_OpaquePaintEvent);
    hide();
}
void Minimap::attach(TextArea *area) {
    if (area && area->nonText()) area=nullptr;
    if (editor==area) return;
    restyle.stop();
    disconnect(changed); disconnect(scrolled);
    editor=area; dirty=true; update();
    if (!editor) return;
    changed=connect(area,&QsciScintilla::textChanged,this,[this]{
        // Wait for a pause in typing before styling a large off-screen tail.
        if (isVisible() && editor->syntaxIndex) restyle.start();
        dirty=true;
        update();
    });
    scrolled=connect(area,&QsciScintilla::SCN_UPDATEUI,this,[this](int){ update(); });
}
void Minimap::finishStyles() {
    using S = QsciScintilla;
    const long first = editor->SendScintilla(S::SCI_GETENDSTYLED);
    if (first < editor->length()) editor->SendScintilla(S::SCI_COLOURISE, first, -1L);
}
void Minimap::rebuild() {
    texture=QImage(size(),QImage::Format_Indexed8);
    if (texture.isNull()) return;
    using S = QsciScintilla;
    syntaxIndex = editor->syntaxIndex;
    paper = QColor(editor->theme.paper);
    QVector<QRgb> palette(256, QColor(editor->theme.muted).rgb());
    palette[0] = QColor(editor->theme.margin).rgb();
    if (syntaxIndex) {
        // The minimap also samples lines below Scintilla's painted viewport.
        if (!restyle.isActive()) finishStyles();
        for (int i = 0; i < 255; ++i) {
            const auto color = editor->SendScintilla(S::SCI_STYLEGETFORE, i);
            palette[i+1] = qRgb(color & 255, (color >> 8) & 255, (color >> 16) & 255);
        }
    }
    texture.setColorTable(palette);
    QByteArray cells(width()*height(),0);
    ed_map_draw(engine(*editor),reinterpret_cast<uint8_t *>(cells.data()),width(),height());
    for (int y=0;y<height();++y)
        std::copy_n(cells.constData()+y*width(),width(),texture.scanLine(y));
    tabWidth=editor->tabWidth(); dirty=false;
}
void Minimap::paintEvent(QPaintEvent *) {
    QPainter p(this);
    if (!editor) { p.fillRect(rect(),palette().base()); return; }
    const auto &t=editor->theme;
    if (dirty || texture.size()!=size() || tabWidth!=editor->tabWidth() ||
        syntaxIndex!=editor->syntaxIndex || paper!=QColor(t.paper)) rebuild();
    p.drawImage(0,0,texture);
    using S=QsciScintilla;
    const int count=editor->lines();
    const long first=editor->SendScintilla(S::SCI_GETFIRSTVISIBLELINE);
    const auto docLine=[&](long display){return std::clamp<int>(
        editor->SendScintilla(S::SCI_DOCLINEFROMVISIBLE,display),0,count-1);};
    const int a=ed_map_y(docLine(first),count,height());
    const int b=ed_map_y(docLine(first+editor->SendScintilla(S::SCI_LINESONSCREEN))+1,count,height());
    QColor tint(t.accent); tint.setAlpha(45);
    p.fillRect(QRect(0,a,width(),std::max(2,b-a)),tint);
    p.setPen(QColor(t.border)); p.drawLine(0,0,0,height());
}
void Minimap::mousePressEvent(QMouseEvent *event) {
    if (editor && event->button()==Qt::LeftButton) {
        const auto pos=event->position().toPoint();
        ed_map_click(engine(*editor),pos.x(),pos.y(),width(),height());
        editor->setFocus(Qt::MouseFocusReason);
        event->accept();
    }
}
