// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bridge.h"
#include "theme.h"
#include "document_stats.h"
#include "text_commands.h"
#include "line_edits.h"
#include <Qsci/qscicommandset.h>
#include <QWheelEvent>
#include <QElapsedTimer>
#include <functional>
#include <cmath>
#include <Qsci/qsciscintilla.h>
#include <QEvent>
#include <QKeyEvent>
#include <QFontDatabase>
#include <QTimer>
#include <Qsci/qscistyle.h>
#include <QLabel>
#include <QStyle>
#include <QVBoxLayout>
#include <algorithm>
#include <climits>

class TextArea : public QsciScintilla {
public:
    TextArea() {
        setUtf8(true);
        for (auto id : {QsciCommand::ZoomIn, QsciCommand::ZoomOut}) {
            if (auto *cmd = standardCommands()->find(id)) {
                cmd->setKey(0);
                cmd->setAlternateKey(0);
            }
        }
        for (auto *cmd : standardCommands()->commands()) {
            if (cmd->key() == (Qt::CTRL | Qt::Key_D).toCombined()) cmd->setKey(0);
            if (cmd->alternateKey() == (Qt::CTRL | Qt::Key_D).toCombined()) cmd->setAlternateKey(0);
        }
        setMargins(1);
        setMarginType(0, TextMarginRightJustified);
        connect(this, &QsciScintilla::linesChanged, this, [this] { updateMargin(); });
        // A resize or completed wrap layout can reveal rows without a cursor event.
        connect(this, &QsciScintillaBase::SCN_PAINTED, this, [this] { updateNumbers(); });
        setWrapMode(WrapNone);
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setCaretLineVisible(true);
        SendScintilla(SCI_SETCARETLINEVISIBLEALWAYS, 1);
        const QFont marginFont = font();
        setMarginsFont(marginFont);
        QsciStyle(ActiveNumberStyle, QString(), QColor("#ffda24"), QColor("#1a1a1a"),
                  marginFont).apply(this);
        colors(theme);
        baseSize = SendScintilla(SCI_STYLEGETSIZEFRACTIONAL, 0);
        SendScintilla(SCI_STYLESETBOLD, STYLE_BRACELIGHT, 1L);
        SendScintilla(SCI_STYLESETUNDERLINE, STYLE_BRACELIGHT, 1L);
        SendScintilla(SCI_SETWHITESPACESIZE, 2);
        SendScintilla(SCI_SETMARGINLEFT, 0UL, 6L);
        SendScintilla(SCI_SETENDATLASTLINE, 1);
        SendScintilla(SCI_SETSCROLLWIDTH, 1);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        // Scintilla's width tracking only grows and only measures painted lines.
        // Measure edited lines with its own layout (tabs, Unicode, font metrics).
        connect(this, &QsciScintillaBase::SCN_MODIFIED, this,
                [this](int pos, int type, const char *, int, int linesAdded,
                       int, int, int, int, int) {
            if (!(type & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))) return;
            stats.changed(pos, linesAdded);
            const int line = SendScintilla(SCI_LINEFROMPOSITION, pos);
            if (linesAdded != 0) widths.full = true;
            widths.first = std::min(widths.first, line);
            widths.last = std::max(widths.last, line);
            measureTimer.start(20);
        });
        connect(this, &QsciScintillaBase::SCN_ZOOM, this, [this] {
            widths.full = true;
            measureTimer.start(20);
        });
        measureTimer.setSingleShot(true);
        measureTimer.setInterval(20);
        connect(&measureTimer, &QTimer::timeout, this, [this] { measure(); });
    }

    DocumentStats stats{*this};
    bool defaultTitle = true;
    QTimer autoTimer;
    bool bom = false, autoPairs = false;
    int deferredTrim = -1;
    QString autoError;
    QByteArray diskHash;
    int zoomPercent = 100, baseSize = 1000;
    std::function<void(int)> zoomChanged;
    std::function<void()> toggleExplorer, toggleFind, toggleLine;
    Theme theme = Theme::forDark(true);
    void colors(const Theme &t) {
        theme = t;
        setPaper(QColor(t.paper)); setColor(QColor(t.ink));
        setMarginsBackgroundColor(QColor(t.margin)); setMarginsForegroundColor(QColor(t.muted));
        setCaretForegroundColor(QColor(t.ink)); setCaretLineBackgroundColor(QColor(t.line));
        setMatchedBraceForegroundColor(QColor(t.gold)); setMatchedBraceBackgroundColor(QColor(t.line));
        SendScintilla(SCI_STYLESETFORE,ActiveNumberStyle,QColor(t.gold));
        SendScintilla(SCI_STYLESETBACK,ActiveNumberStyle,QColor(t.margin));
        setWhitespaceForegroundColor(QColor(t.spaces)); setIndentationGuidesForegroundColor(QColor(t.guide));
        setIndentationGuidesBackgroundColor(QColor(t.paper));
        setSelectionBackgroundColor(QColor(t.selection)); setSelectionForegroundColor(Qt::white);
    }
    void setPercent(int value) {
        zoomPercent = std::clamp(value, 5, 800);
        const int scaled = std::max(1, qRound(baseSize * zoomPercent / 100.0));
        for (int style : {0, int(STYLE_DEFAULT), int(STYLE_LINENUMBER), ActiveNumberStyle,
                          int(STYLE_BRACELIGHT), int(STYLE_BRACEBAD), int(STYLE_INDENTGUIDE)})
            SendScintilla(SCI_STYLESETSIZEFRACTIONAL, style, scaled);
        updateMargin();
        // Reuse the widest measured line while the wheel is moving.
        // Coalesce the exact full measurement until the gesture goes idle.
        ed_width_hint(engine(*this),widths);
        widths.full = true;
        measureTimer.start(180);
        if (zoomChanged) zoomChanged(zoomPercent);
    }
    void visuals(bool matching, bool whitespace, bool guides) {
        setBraceMatching(matching ? SloppyBraceMatch : NoBraceMatch);
        if (!matching) SendScintilla(SCI_BRACEHIGHLIGHT, -1L, -1L);
        setWhitespaceVisibility(whitespace ? WsVisible : WsInvisible);
        SendScintilla(SCI_SETINDENTATIONGUIDES, guides ? SC_IV_LOOKBOTH : SC_IV_NONE);
    }
    QLabel *unsupported = nullptr;
    void unsupportedPage(const QString &label) {
        setReadOnly(true); setFocusPolicy(Qt::NoFocus);
        auto *surface = new QWidget(viewport());
        surface->setObjectName("unsupportedSurface");
        surface->setAttribute(Qt::WA_StyledBackground);
        auto *cover = new QVBoxLayout(viewport());
        cover->setContentsMargins(0,0,0,0); cover->addWidget(surface);
        auto *layout = new QVBoxLayout(surface);
        auto *icon = new QLabel;
        icon->setAlignment(Qt::AlignCenter);
        icon->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(48,48));
        unsupported = new QLabel(label);
        unsupported->setAlignment(Qt::AlignCenter);
        layout->addStretch(); layout->addWidget(icon); layout->addWidget(unsupported); layout->addStretch();
        setContextMenuPolicy(Qt::NoContextMenu);
    }
    QString path;
    QString displayName;

    void configureIndent(bool spaces, int width) {
        setIndentationsUseTabs(!spaces);
        if (tabWidth() != width) stats.invalidate();
        setTabWidth(width);
        setIndentationWidth(width);
        widths.full = true;
        measureTimer.start();
    }

    void cutText() {
        if (hasSelectedText()) cut();
        else SendScintilla(SCI_LINECUT);
    }
    void copyText() { SendScintilla(SCI_COPYALLOWLINE); }

    void configure(bool numbers, bool wrap) {
        showNumbers = numbers;
        updateMargin();
        setWrapMode(wrap ? WrapWord : WrapNone);
        if (!wrap) { widths.full = true; measureTimer.start(); }
    }

    void loadText(Bytes text, int eol) {
        ed_load(engine(*this),text,eol);
        margin.first = -1;
        updateNumbers();
        widths.full = true;
        measureTimer.start();
    }

protected:
    void wheelEvent(QWheelEvent *event) override {
        if (!(event->modifiers() & Qt::ControlModifier)) { QsciScintilla::wheelEvent(event); return; }
        event->accept();
        if (snap.isValid() && snap.elapsed() < 180) return;
        const auto step = ed_wheel(zoomPercent,wheelRemainder,event->pixelDelta().y(),event->angleDelta().y());
        wheelRemainder = step.remainder;
        if (step.snap) snap.start();
        if (step.percent != zoomPercent) setPercent(step.percent);
    }
    void keyPressEvent(QKeyEvent *event) override {
        const int key = event->key();
        const auto mods = event->modifiers();
        if (key == Qt::Key_G && mods == Qt::ControlModifier && toggleLine) { toggleLine(); event->accept(); return; }
        if (event->matches(QKeySequence::Find) && toggleFind) { toggleFind(); event->accept(); return; }
        if (key == Qt::Key_D && mods == Qt::ControlModifier && toggleExplorer) {
            toggleExplorer(); event->accept(); return;
        }
        if ((mods & Qt::ControlModifier) && !(mods & (Qt::AltModifier | Qt::MetaModifier)) &&
            (key == Qt::Key_Plus || key == Qt::Key_Minus || key == Qt::Key_Equal)) {
            setPercent(key == Qt::Key_Equal ? 100 : zoomPercent + (key == Qt::Key_Plus ? 5 : -5));
        } else if (autoPairs && !(mods & (Qt::ControlModifier | Qt::MetaModifier)) &&
                   event->text().size() == 1 && line_edits::pair(*this, event->text().front())) {
            event->accept();
        } else if ((key == Qt::Key_Return || key == Qt::Key_Enter) &&
            (mods & ~Qt::KeypadModifier) == Qt::ShiftModifier) insertAbove(*this);
        else if (event->matches(QKeySequence::Cut)) cutText();
        else if (event->matches(QKeySequence::Copy)) copyText();
        else if (event->matches(QKeySequence::Paste)) paste();
        else if ((key == Qt::Key_Backtab || key == Qt::Key_Tab) &&
                 (mods == Qt::ShiftModifier || (key == Qt::Key_Backtab && !mods))) {
            ed_outdent(engine(*this));
        } else if (key == Qt::Key_Tab && !mods) {
            ed_tab(engine(*this));
        } else {
            QsciScintilla::keyPressEvent(event);
            return;
        }
        event->accept();
    }

    void changeEvent(QEvent *event) override {
        QsciScintilla::changeEvent(event);
        if (event->type() == QEvent::FontChange) {
            widths.full = true;
            measureTimer.start(20);
        }
    }

private:
    QElapsedTimer snap;
    double wheelRemainder = 0;
    static constexpr int ActiveNumberStyle = 40;
    MarginRange margin;
    bool showNumbers = true;
    void updateNumbers() {
        if (showNumbers) margin=ed_numbers(engine(*this),margin,STYLE_LINENUMBER,ActiveNumberStyle);
    }
    void updateMargin() {
        if (showNumbers) setMarginWidth(0, QString(QString::number(lines()).size() + 1, '9'));
        else setMarginWidth(0, 0);
        margin.first = -1;
        updateNumbers();
    }
    QTimer measureTimer;
    WidthCache widths;
    void measure() { widths=ed_measure(engine(*this),widths); }
};
