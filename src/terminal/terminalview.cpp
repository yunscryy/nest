#include "terminalview.hpp"

#include <qclipboard.h>
#include <qdir.h>
#include <qfontdatabase.h>
#include <qfontmetrics.h>
#include <qguiapplication.h>
#include <qpainter.h>
#include <qregularexpression.h>

#include <algorithm>
#include <cmath>

namespace nest::terminal {

NestTerminalView::NestTerminalView(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setFlag(ItemAcceptsInputMethod, true);
    setFlag(ItemHasContents, true);
    setFocus(true);
    setOpaquePainting(false);

    updateMetrics();
    buildPalette();

    m_blinkTimer.setInterval(530);
    connect(&m_blinkTimer, &QTimer::timeout, this, [this]() {
        if (hasActiveFocus() && m_emu.cursorVisible()) {
            m_cursorBlinkVisible = !m_cursorBlinkVisible;
            update();
        }
    });
    m_blinkTimer.start();

    m_repaintTimer.setSingleShot(true);
    m_repaintTimer.setInterval(8); // ~120fps coalescing for heavy output bursts
    connect(&m_repaintTimer, &QTimer::timeout, this, [this]() {
        const int maxOff = m_emu.scrollbackCount();
        if (m_scrollOffset > maxOff)
            m_scrollOffset = maxOff;
        if (!m_lastSearchQuery.isEmpty())
            m_emu.searchText(m_lastSearchQuery);
        emit scrollChanged();
        update();
    });

    connect(&m_emu, &TerminalEmulator::screenUpdated, this, [this]() {
        if (!m_repaintTimer.isActive())
            m_repaintTimer.start();
    });
    connect(&m_emu, &TerminalEmulator::titleChanged, this, &NestTerminalView::titleChanged);
    connect(&m_emu, &TerminalEmulator::currentDirChanged, this, &NestTerminalView::currentDirChanged);
    connect(&m_emu, &TerminalEmulator::commandFinished, this, &NestTerminalView::commandResultChanged);
    connect(&m_emu, &TerminalEmulator::processExited, this, [this](int code) {
        emit runningChanged();
        emit exited(code);
    });
}

NestTerminalView::~NestTerminalView() {
    m_emu.stop();
}

void NestTerminalView::updateMetrics() {
    QString fam = m_fontFamily.trimmed();
    if (fam.isEmpty())
        fam = QStringLiteral("monospace");
    m_font = QFont(fam, std::clamp(m_fontSize, 7, 36));
    m_font.setStyleHint(QFont::Monospace);
    m_font.setFixedPitch(true);
    const QFontMetricsF fm(m_font);
    m_cellW = std::max(4.0, fm.horizontalAdvance(QLatin1Char('M')));
    m_cellH = std::max(10.0, std::ceil(fm.height() + 1.0));
    m_ascent = std::ceil(fm.ascent());
}

void NestTerminalView::updatePtySize() {
    const qreal w = std::max<qreal>(40.0, width() - m_pad * 2);
    const qreal h = std::max<qreal>(40.0, height() - m_pad * 2);
    const int cols = std::max(10, static_cast<int>(std::floor(w / m_cellW)));
    const int rows = std::max(4, static_cast<int>(std::floor(h / m_cellH)));
    m_emu.resizeGrid(cols, rows);
}

void NestTerminalView::buildPalette() {
    // 16 standard ANSI colors (balanced foot/Catppuccin-inspired dark or light-friendly tones)
    static constexpr const char* kDark16[16] = {
        "#242424", "#f62b5a", "#47b413", "#e3c401", "#24acd4", "#f2affd", "#13c299", "#e6e6e6",
        "#616161", "#ff4d51", "#35d450", "#e9e836", "#5dc5f8", "#feabf2", "#24dfc4", "#ffffff"
    };
    static constexpr const char* kLight16[16] = {
        "#202124", "#c5221f", "#188038", "#b06000", "#1967d2", "#9334e6", "#007b83", "#5f6368",
        "#4d5156", "#d93025", "#1e8e3e", "#e37400", "#1a73e8", "#a142f4", "#129eaf", "#ffffff"
    };
    const bool useLightAnsi = (m_paletteMode == QLatin1String("auto")) && (m_bgColor.lightnessF() > 0.55);
    const auto* base = useLightAnsi ? kLight16 : kDark16;
    for (int i = 0; i < 16; ++i)
        m_palette256[static_cast<size_t>(i)] = QColor(QLatin1String(base[i]));

    if (m_paletteMode == QLatin1String("auto") && m_accentColor.isValid()) {
        m_palette256[4] = m_accentColor;
        m_palette256[12] = m_accentColor.lighter(115);
    }

    // 216-color cube (16..231)
    static constexpr uint8_t levels[6] = { 0, 95, 135, 175, 215, 255 };
    for (int r = 0; r < 6; ++r) {
        for (int g = 0; g < 6; ++g) {
            for (int b = 0; b < 6; ++b) {
                const int idx = 16 + r * 36 + g * 6 + b;
                m_palette256[static_cast<size_t>(idx)] = QColor(levels[r], levels[g], levels[b]);
            }
        }
    }
    // 24 grayscale ramps (232..255)
    for (int i = 0; i < 24; ++i) {
        const int v = 8 + i * 10;
        m_palette256[static_cast<size_t>(232 + i)] = QColor(v, v, v);
    }
}

QColor NestTerminalView::resolveColor(const ColorSpec& spec, bool isFg, bool bold) const {
    if (spec.kind == ColorSpec::DefaultFg)
        return m_fgColor;
    if (spec.kind == ColorSpec::DefaultBg)
        return m_bgColor;
    if (spec.kind == ColorSpec::Rgb)
        return QColor(spec.r, spec.g, spec.b);
    int idx = spec.index;
    if (isFg && bold && idx < 8)
        idx += 8;
    return m_palette256[static_cast<size_t>(std::clamp(idx, 0, 255))];
}

bool NestTerminalView::isCellSelected(int absLine, int col) const {
    if (!m_hasSelection)
        return false;
    int l0 = m_selStartLine, c0 = m_selStartCol;
    int l1 = m_selEndLine, c1 = m_selEndCol;
    if (l0 > l1 || (l0 == l1 && c0 > c1)) {
        std::swap(l0, l1);
        std::swap(c0, c1);
    }
    if (absLine < l0 || absLine > l1)
        return false;
    if (l0 == l1)
        return col >= c0 && col <= c1;
    if (absLine == l0)
        return col >= c0;
    if (absLine == l1)
        return col <= c1;
    return true;
}

void NestTerminalView::paint(QPainter* painter) {
    painter->setRenderHint(QPainter::TextAntialiasing, true);
    const QColor canvasBg = (m_paletteMode == QLatin1String("dark"))
        ? QColor(QStringLiteral("#14161a"))
        : m_bgColor;

    const int rows = m_emu.rows();
    const int cols = m_emu.cols();
    const int sbCount = m_emu.scrollbackCount();
    const int firstAbsLine = std::max(0, sbCount - m_scrollOffset);
    const auto& matches = m_emu.searchMatches();

    for (int visRow = 0; visRow < rows; ++visRow) {
        const int absLine = firstAbsLine + visRow;
        const TermLine* line = m_emu.lineAtAbsolute(absLine);
        if (!line)
            continue;
        const qreal y = m_pad + visRow * m_cellH;

        // 1. Background pass (coalesced contiguous runs, including selection & search matches)
        auto resolvedCellBg = [&](int col) -> QColor {
            const TermCell& tc = line->cells[static_cast<size_t>(col)];
            QColor cbg = tc.attr.inverse
                ? resolveColor(tc.attr.fg, true, tc.attr.bold)
                : resolveColor(tc.attr.bg, false, false);
            if (!tc.attr.inverse && tc.attr.bg.kind == ColorSpec::DefaultBg)
                cbg = canvasBg;
            if (isCellSelected(absLine, col))
                return m_selectionColor;
            if (!matches.isEmpty()) {
                for (int mi = 0; mi < matches.size(); ++mi) {
                    const SearchMatch& sm = matches[mi];
                    if (sm.line == absLine && col >= sm.startCol && col < sm.endCol)
                        return (mi == m_searchIndex) ? m_activeMatchColor : m_matchColor;
                }
            }
            return cbg;
        };

        int c = 0;
        while (c < cols) {
            const QColor bg = resolvedCellBg(c);
            int runEnd = c + 1;
            while (runEnd < cols && resolvedCellBg(runEnd) == bg)
                ++runEnd;
            if (bg != canvasBg) {
                painter->fillRect(QRectF(m_pad + c * m_cellW, y, (runEnd - c) * m_cellW, m_cellH), bg);
            }
            c = runEnd;
        }

        // 2. Foreground glyph pass (coalesced by style + color)
        c = 0;
        while (c < cols) {
            const TermCell& cell = line->cells[static_cast<size_t>(c)];
            if (cell.width == 0 || cell.ch == U' ' || cell.ch == U'\0') {
                ++c;
                continue;
            }
            QColor fg = cell.attr.inverse
                ? (cell.attr.bg.kind == ColorSpec::DefaultBg ? canvasBg : resolveColor(cell.attr.bg, false, false))
                : resolveColor(cell.attr.fg, true, cell.attr.bold);
            if (!cell.attr.inverse && cell.attr.fg.kind == ColorSpec::DefaultFg && m_paletteMode == QLatin1String("dark"))
                fg = QColor(QStringLiteral("#e6e8ed"));
            if (cell.attr.dim)
                fg.setAlphaF(fg.alphaF() * 0.62);

            QFont f = m_font;
            if (cell.attr.bold) f.setBold(true);
            if (cell.attr.italic) f.setItalic(true);
            painter->setFont(f);
            painter->setPen(fg);

            const qreal x = m_pad + c * m_cellW;
            const char32_t u = cell.ch;
            painter->drawText(QPointF(x, y + m_ascent), QString::fromUcs4(&u, 1));

            const int wCells = std::max<int>(1, cell.width);
            if (cell.attr.underline || cell.attr.hyperlinkId != 0) {
                const qreal uy = y + m_ascent + 1.5;
                painter->drawLine(QPointF(x, uy), QPointF(x + wCells * m_cellW, uy));
            }
            if (cell.attr.strike) {
                const qreal sy = y + m_cellH * 0.52;
                painter->drawLine(QPointF(x, sy), QPointF(x + wCells * m_cellW, sy));
            }
            c += wCells;
        }
    }

    // 3. M3E Cursor
    const int curAbsLine = sbCount + m_emu.cursorRow();
    const int curVisRow = curAbsLine - firstAbsLine;
    if (m_emu.cursorVisible() && m_cursorBlinkVisible && curVisRow >= 0 && curVisRow < rows) {
        const qreal cx = m_pad + m_emu.cursorCol() * m_cellW;
        const qreal cy = m_pad + curVisRow * m_cellH;
        const QColor curColor = m_accentColor.isValid() ? m_accentColor : m_fgColor;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        if (m_cursorStyle == QLatin1String("block")) {
            QColor fill = curColor;
            fill.setAlphaF(hasActiveFocus() ? 0.72 : 0.32);
            painter->setBrush(fill);
            painter->drawRoundedRect(QRectF(cx, cy, m_cellW, m_cellH), 3.0, 3.0);
        } else if (m_cursorStyle == QLatin1String("underline")) {
            painter->setBrush(curColor);
            painter->drawRoundedRect(QRectF(cx, cy + m_cellH - 2.5, m_cellW, 2.5), 1.25, 1.25);
        } else {
            painter->setBrush(curColor);
            painter->drawRoundedRect(QRectF(cx, cy + 1.5, 2.2, std::max(4.0, m_cellH - 3.0)), 1.1, 1.1);
        }
        painter->restore();
    }
}

void NestTerminalView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        updatePtySize();
        update();
    }
}

void NestTerminalView::pixelToCell(const QPointF& pos, int& outCol, int& outAbsLine) const {
    const int col = static_cast<int>(std::floor((pos.x() - m_pad) / m_cellW));
    const int visRow = static_cast<int>(std::floor((pos.y() - m_pad) / m_cellH));
    outCol = std::clamp(col, 0, std::max(0, m_emu.cols() - 1));
    const int firstAbsLine = std::max(0, m_emu.scrollbackCount() - m_scrollOffset);
    outAbsLine = std::clamp(firstAbsLine + visRow, 0, std::max(0, m_emu.totalLines() - 1));
}

QString NestTerminalView::urlAtCell(int absLine, int col) const {
    const QString osc8 = m_emu.hyperlinkAt(absLine, col);
    if (!osc8.isEmpty())
        return osc8;
    const QString line = m_emu.lineText(absLine);
    static const QRegularExpression rx(QStringLiteral(R"(https?://[^\s<>"'`\)\]]+)"));
    auto it = rx.globalMatch(line);
    while (it.hasNext()) {
        const auto m = it.next();
        if (col >= m.capturedStart() && col < m.capturedEnd())
            return m.captured();
    }
    return {};
}

void NestTerminalView::keyPressEvent(QKeyEvent* event) {
    m_cursorBlinkVisible = true;
    const Qt::KeyboardModifiers mods = event->modifiers();
    const int key = event->key();
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);

    if (ctrl && shift && key == Qt::Key_C) {
        copySelection();
        event->accept();
        return;
    }
    if ((ctrl && shift && key == Qt::Key_V) || (shift && key == Qt::Key_Insert)) {
        pasteClipboard();
        event->accept();
        return;
    }
    if (ctrl && shift && key == Qt::Key_F) {
        emit searchToggleRequested();
        event->accept();
        return;
    }
    if (ctrl && (key == Qt::Key_Plus || key == Qt::Key_Equal)) {
        zoomIn();
        event->accept();
        return;
    }
    if (ctrl && key == Qt::Key_Minus) {
        zoomOut();
        event->accept();
        return;
    }
    if (ctrl && key == Qt::Key_0) {
        resetZoom();
        event->accept();
        return;
    }
    if (shift && key == Qt::Key_PageUp) {
        scrollLines(std::max(1, m_emu.rows() - 2));
        event->accept();
        return;
    }
    if (shift && key == Qt::Key_PageDown) {
        scrollLines(-std::max(1, m_emu.rows() - 2));
        event->accept();
        return;
    }

    if (m_scrollOffset != 0)
        scrollToBottom();
    if (m_hasSelection && !event->text().isEmpty()) {
        m_hasSelection = false;
        emit selectionChanged();
        update();
    }

    if (m_emu.handleKeyPress(key, mods, event->text()))
        event->accept();
    else
        QQuickPaintedItem::keyPressEvent(event);
}

void NestTerminalView::inputMethodEvent(QInputMethodEvent* event) {
    if (!event->commitString().isEmpty()) {
        if (m_scrollOffset != 0)
            scrollToBottom();
        m_emu.writeInput(event->commitString().toUtf8());
    }
    event->accept();
}

void NestTerminalView::mousePressEvent(QMouseEvent* event) {
    forceActiveFocus();
    int col = 0, line = 0;
    pixelToCell(event->position(), col, line);

    if (event->button() == Qt::RightButton) {
        const QPointF sp = mapToScene(event->position());
        emit contextMenuRequested(sp.x(), sp.y());
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier)) {
        const QString u = urlAtCell(line, col);
        if (!u.isEmpty()) {
            emit openUrlRequested(u);
            event->accept();
            return;
        }
    }

    if (m_emu.mouseTrackingActive() && !event->modifiers().testFlag(Qt::ShiftModifier)) {
        const int btn = event->button() == Qt::MiddleButton ? 1
            : (event->button() == Qt::RightButton ? 2 : 0);
        const int rowInScreen = std::max(0, line - std::max(0, m_emu.scrollbackCount() - m_scrollOffset));
        if (m_emu.handleMouseEvent(0, btn, col, rowInScreen, event->modifiers())) {
            event->accept();
            return;
        }
    }

    if (event->button() == Qt::MiddleButton) {
        if (QClipboard* cb = QGuiApplication::clipboard()) {
            const QString txt = cb->text(QClipboard::Selection);
            if (!txt.isEmpty())
                m_emu.pasteText(txt);
        }
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        m_hasSelection = false;
        m_draggingSelection = true;
        m_selStartLine = line;
        m_selStartCol = col;
        m_selEndLine = line;
        m_selEndCol = col;
        emit selectionChanged();
        update();
        event->accept();
    }
}

void NestTerminalView::mouseMoveEvent(QMouseEvent* event) {
    if (m_draggingSelection) {
        int col = 0, line = 0;
        pixelToCell(event->position(), col, line);
        m_selEndLine = line;
        m_selEndCol = col;
        m_hasSelection = (m_selStartLine != m_selEndLine || m_selStartCol != m_selEndCol);
        emit selectionChanged();
        update();
        event->accept();
    }
}

void NestTerminalView::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && m_draggingSelection) {
        m_draggingSelection = false;
        if (m_hasSelection) {
            if (QClipboard* cb = QGuiApplication::clipboard())
                cb->setText(selectedText(), QClipboard::Selection);
        }
        event->accept();
        return;
    }
    if (m_emu.mouseTrackingActive()) {
        int col = 0, line = 0;
        pixelToCell(event->position(), col, line);
        const int rowInScreen = std::max(0, line - std::max(0, m_emu.scrollbackCount() - m_scrollOffset));
        m_emu.handleMouseEvent(1, 0, col, rowInScreen, event->modifiers());
    }
}

void NestTerminalView::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton)
        return;
    int col = 0, line = 0;
    pixelToCell(event->position(), col, line);
    m_emu.selectWordAt(line, col, m_selStartLine, m_selStartCol, m_selEndLine, m_selEndCol);
    m_hasSelection = true;
    m_draggingSelection = false;
    if (QClipboard* cb = QGuiApplication::clipboard())
        cb->setText(selectedText(), QClipboard::Selection);
    emit selectionChanged();
    update();
    event->accept();
}

void NestTerminalView::wheelEvent(QWheelEvent* event) {
    const int dy = event->angleDelta().y();
    if (dy == 0)
        return;
    const int steps = (dy > 0) ? 3 : -3;
    if (m_emu.mouseTrackingActive() && !event->modifiers().testFlag(Qt::ShiftModifier)) {
        int col = 0, line = 0;
        pixelToCell(event->position(), col, line);
        const int rowInScreen = std::max(0, line - std::max(0, m_emu.scrollbackCount() - m_scrollOffset));
        m_emu.handleMouseEvent(dy > 0 ? 3 : 4, 0, col, rowInScreen, event->modifiers());
        event->accept();
        return;
    }
    if (m_emu.altScreenActive()) {
        // Send Up/Down arrows in alternate screen apps like less/man
        const QByteArray seq = (dy > 0) ? QByteArrayLiteral("\x1b[A") : QByteArrayLiteral("\x1b[B");
        for (int i = 0; i < 3; ++i)
            m_emu.writeInput(seq);
        event->accept();
        return;
    }
    scrollLines(steps);
    event->accept();
}

void NestTerminalView::focusInEvent(QFocusEvent* event) {
    QQuickPaintedItem::focusInEvent(event);
    m_cursorBlinkVisible = true;
    update();
}

void NestTerminalView::focusOutEvent(QFocusEvent* event) {
    QQuickPaintedItem::focusOutEvent(event);
    update();
}

bool NestTerminalView::start(const QString& workingDir) {
    m_initialDir = workingDir;
    updatePtySize();
    const bool ok = m_emu.startShell(workingDir, m_shellPath, m_emu.cols(), m_emu.rows());
    emit runningChanged();
    update();
    return ok;
}

void NestTerminalView::restart() {
    start(m_emu.currentDir().isEmpty() ? m_initialDir : m_emu.currentDir());
}

void NestTerminalView::stop() {
    m_emu.stop();
    emit runningChanged();
}

QString NestTerminalView::selectedText() const {
    if (!m_hasSelection)
        return {};
    return m_emu.extractText(m_selStartLine, m_selStartCol, m_selEndLine, m_selEndCol);
}

void NestTerminalView::copySelection() {
    const QString txt = selectedText();
    if (txt.isEmpty())
        return;
    if (QClipboard* cb = QGuiApplication::clipboard())
        cb->setText(txt, QClipboard::Clipboard);
}

void NestTerminalView::pasteClipboard() {
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        const QString txt = cb->text(QClipboard::Clipboard);
        if (!txt.isEmpty()) {
            scrollToBottom();
            m_emu.pasteText(txt);
        }
    }
}

void NestTerminalView::clear() {
    m_hasSelection = false;
    m_scrollOffset = 0;
    m_emu.clearScreenAndScrollback();
    m_emu.writeInput(QByteArrayLiteral("\x0c")); // trigger shell prompt redraw cleanly
    emit selectionChanged();
    emit scrollChanged();
}

void NestTerminalView::scrollToBottom() {
    if (m_scrollOffset != 0) {
        m_scrollOffset = 0;
        emit scrollChanged();
        update();
    }
}

void NestTerminalView::scrollLines(int delta) {
    const int next = std::clamp(m_scrollOffset + delta, 0, m_emu.scrollbackCount());
    if (next != m_scrollOffset) {
        m_scrollOffset = next;
        emit scrollChanged();
        update();
    }
}

void NestTerminalView::search(const QString& query) {
    m_lastSearchQuery = query;
    const int count = m_emu.searchText(query);
    m_searchIndex = (count > 0) ? count - 1 : -1;
    if (m_searchIndex >= 0)
        jumpToMatch(m_searchIndex);
    emit searchStateChanged();
    update();
}

void NestTerminalView::nextMatch() {
    const int count = m_emu.searchMatches().size();
    if (count <= 0)
        return;
    m_searchIndex = (m_searchIndex + 1) % count;
    jumpToMatch(m_searchIndex);
    emit searchStateChanged();
    update();
}

void NestTerminalView::prevMatch() {
    const int count = m_emu.searchMatches().size();
    if (count <= 0)
        return;
    m_searchIndex = (m_searchIndex - 1 + count) % count;
    jumpToMatch(m_searchIndex);
    emit searchStateChanged();
    update();
}

void NestTerminalView::jumpToMatch(int idx) {
    const auto& matches = m_emu.searchMatches();
    if (idx < 0 || idx >= matches.size())
        return;
    const int targetLine = matches[idx].line;
    const int sb = m_emu.scrollbackCount();
    const int desiredFirst = std::clamp(targetLine - m_emu.rows() / 2, 0, sb);
    m_scrollOffset = sb - desiredFirst;
    emit scrollChanged();
}

void NestTerminalView::zoomIn() { setFontSize(std::min(28, m_fontSize + 1)); }
void NestTerminalView::zoomOut() { setFontSize(std::max(8, m_fontSize - 1)); }
void NestTerminalView::resetZoom() { setFontSize(m_defaultFontSize); }
void NestTerminalView::sendRawText(const QString& text) { m_emu.writeInput(text.toUtf8()); }

void NestTerminalView::setFontFamily(const QString& family) {
    if (m_fontFamily == family) return;
    m_fontFamily = family;
    updateMetrics();
    updatePtySize();
    emit fontChanged();
    update();
}

void NestTerminalView::setFontSize(int sz) {
    sz = std::clamp(sz, 8, 28);
    if (m_fontSize == sz) return;
    m_fontSize = sz;
    updateMetrics();
    updatePtySize();
    emit fontChanged();
    update();
}

void NestTerminalView::setCursorStyle(const QString& style) {
    if (m_cursorStyle == style) return;
    m_cursorStyle = style;
    emit appearanceChanged();
    update();
}

void NestTerminalView::setScrollbackLines(int lines) {
    m_emu.setMaxScrollback(lines);
    emit appearanceChanged();
    emit scrollChanged();
}

void NestTerminalView::setShellPath(const QString& sh) {
    if (m_shellPath == sh) return;
    m_shellPath = sh;
    emit appearanceChanged();
}

void NestTerminalView::setPaletteMode(const QString& mode) {
    if (m_paletteMode == mode) return;
    m_paletteMode = mode;
    buildPalette();
    emit appearanceChanged();
    update();
}

void NestTerminalView::setBgColor(const QColor& c) {
    if (m_bgColor == c) return;
    m_bgColor = c;
    buildPalette();
    emit appearanceChanged();
    update();
}

void NestTerminalView::setFgColor(const QColor& c) {
    if (m_fgColor == c) return;
    m_fgColor = c;
    emit appearanceChanged();
    update();
}

void NestTerminalView::setAccentColor(const QColor& c) {
    if (m_accentColor == c) return;
    m_accentColor = c;
    buildPalette();
    emit appearanceChanged();
    update();
}

void NestTerminalView::setSelectionColor(const QColor& c) {
    if (m_selectionColor == c) return;
    m_selectionColor = c;
    emit appearanceChanged();
    update();
}

void NestTerminalView::setMatchColor(const QColor& c) {
    if (m_matchColor == c) return;
    m_matchColor = c;
    emit appearanceChanged();
    update();
}

void NestTerminalView::setActiveMatchColor(const QColor& c) {
    if (m_activeMatchColor == c) return;
    m_activeMatchColor = c;
    emit appearanceChanged();
    update();
}

void NestTerminalView::setContentPadding(int px) {
    if (m_pad == px) return;
    m_pad = std::max(0, px);
    updatePtySize();
    emit fontChanged();
    update();
}

} // namespace nest::terminal
