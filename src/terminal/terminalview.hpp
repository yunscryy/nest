#pragma once

#include "terminalemulator.hpp"

#include <qcolor.h>
#include <qfont.h>
#include <qqmlintegration.h>
#include <qquickpainteditem.h>
#include <qtimer.h>

#include <array>

namespace nest::terminal {

class NestTerminalView : public QQuickPaintedItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(NestTerminalView)

    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(QString currentDir READ currentDir NOTIFY currentDirChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(int scrollOffset READ scrollOffset NOTIFY scrollChanged)
    Q_PROPERTY(int maxScrollOffset READ maxScrollOffset NOTIFY scrollChanged)
    Q_PROPERTY(int lastExitCode READ lastExitCode NOTIFY commandResultChanged)
    Q_PROPERTY(qint64 lastCommandMs READ lastCommandMs NOTIFY commandResultChanged)
    Q_PROPERTY(bool hasCommandResult READ hasCommandResult NOTIFY commandResultChanged)

    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY fontChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY fontChanged)
    Q_PROPERTY(QString cursorStyle READ cursorStyle WRITE setCursorStyle NOTIFY appearanceChanged)
    Q_PROPERTY(int scrollbackLines READ scrollbackLines WRITE setScrollbackLines NOTIFY appearanceChanged)
    Q_PROPERTY(QString shellPath READ shellPath WRITE setShellPath NOTIFY appearanceChanged)
    Q_PROPERTY(QString paletteMode READ paletteMode WRITE setPaletteMode NOTIFY appearanceChanged)

    Q_PROPERTY(QColor bgColor READ bgColor WRITE setBgColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor fgColor READ fgColor WRITE setFgColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor matchColor READ matchColor WRITE setMatchColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor activeMatchColor READ activeMatchColor WRITE setActiveMatchColor NOTIFY appearanceChanged)

    Q_PROPERTY(int searchMatchCount READ searchMatchCount NOTIFY searchStateChanged)
    Q_PROPERTY(int searchCurrentIndex READ searchCurrentIndex NOTIFY searchStateChanged)
    Q_PROPERTY(int contentPadding READ contentPadding WRITE setContentPadding NOTIFY fontChanged)

public:
    explicit NestTerminalView(QQuickItem* parent = nullptr);
    ~NestTerminalView() override;

    void paint(QPainter* painter) override;

    [[nodiscard]] QString title() const { return m_emu.title(); }
    [[nodiscard]] QString currentDir() const { return m_emu.currentDir(); }
    [[nodiscard]] bool running() const { return m_emu.isRunning(); }
    [[nodiscard]] bool hasSelection() const noexcept { return m_hasSelection; }
    [[nodiscard]] int scrollOffset() const noexcept { return m_scrollOffset; }
    [[nodiscard]] int maxScrollOffset() const noexcept { return m_emu.scrollbackCount(); }
    [[nodiscard]] int lastExitCode() const { return m_emu.lastExitCode(); }
    [[nodiscard]] qint64 lastCommandMs() const { return m_emu.lastCommandMs(); }
    [[nodiscard]] bool hasCommandResult() const { return m_emu.hasCommandResult(); }

    [[nodiscard]] QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString& family);

    [[nodiscard]] int fontSize() const noexcept { return m_fontSize; }
    void setFontSize(int sz);

    [[nodiscard]] QString cursorStyle() const { return m_cursorStyle; }
    void setCursorStyle(const QString& style);

    [[nodiscard]] int scrollbackLines() const { return m_emu.maxScrollback(); }
    void setScrollbackLines(int lines);

    [[nodiscard]] QString shellPath() const { return m_shellPath; }
    void setShellPath(const QString& sh);

    [[nodiscard]] QString paletteMode() const { return m_paletteMode; }
    void setPaletteMode(const QString& mode);

    [[nodiscard]] QColor bgColor() const { return m_bgColor; }
    void setBgColor(const QColor& c);

    [[nodiscard]] QColor fgColor() const { return m_fgColor; }
    void setFgColor(const QColor& c);

    [[nodiscard]] QColor accentColor() const { return m_accentColor; }
    void setAccentColor(const QColor& c);

    [[nodiscard]] QColor selectionColor() const { return m_selectionColor; }
    void setSelectionColor(const QColor& c);

    [[nodiscard]] QColor matchColor() const { return m_matchColor; }
    void setMatchColor(const QColor& c);

    [[nodiscard]] QColor activeMatchColor() const { return m_activeMatchColor; }
    void setActiveMatchColor(const QColor& c);

    [[nodiscard]] int searchMatchCount() const { return m_emu.searchMatches().size(); }
    [[nodiscard]] int searchCurrentIndex() const noexcept { return m_searchIndex; }

    [[nodiscard]] int contentPadding() const noexcept { return m_pad; }
    void setContentPadding(int px);

    Q_INVOKABLE bool start(const QString& workingDir);
    Q_INVOKABLE void restart();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void copySelection();
    Q_INVOKABLE void pasteClipboard();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void scrollToBottom();
    Q_INVOKABLE void scrollLines(int delta);
    Q_INVOKABLE void search(const QString& query);
    Q_INVOKABLE void nextMatch();
    Q_INVOKABLE void prevMatch();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void resetZoom();
    Q_INVOKABLE QString selectedText() const;
    Q_INVOKABLE void sendRawText(const QString& text);

signals:
    void titleChanged();
    void currentDirChanged();
    void runningChanged();
    void selectionChanged();
    void scrollChanged();
    void commandResultChanged();
    void fontChanged();
    void appearanceChanged();
    void searchStateChanged();
    void searchToggleRequested();
    void openUrlRequested(const QString& url);
    void contextMenuRequested(qreal winX, qreal winY);
    void exited(int exitCode);

protected:
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void keyPressEvent(QKeyEvent* event) override;
    void inputMethodEvent(QInputMethodEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    void updateMetrics();
    void updatePtySize();
    void buildPalette();
    [[nodiscard]] QColor resolveColor(const ColorSpec& spec, bool isFg, bool bold) const;
    void pixelToCell(const QPointF& pos, int& outCol, int& outAbsLine) const;
    bool isCellSelected(int absLine, int col) const;
    void jumpToMatch(int idx);
    QString urlAtCell(int absLine, int col) const;

    TerminalEmulator m_emu;
    QString m_initialDir;
    QString m_shellPath;
    QString m_fontFamily = QStringLiteral("JetBrains Mono Nerd Font");
    int m_fontSize = 12;
    int m_defaultFontSize = 12;
    QString m_cursorStyle = QStringLiteral("beam");
    QString m_paletteMode = QStringLiteral("auto");
    int m_pad = 12;

    QFont m_font;
    qreal m_cellW = 8.0;
    qreal m_cellH = 17.0;
    qreal m_ascent = 13.0;

    QColor m_bgColor{ QStringLiteral("#181a1f") };
    QColor m_fgColor{ QStringLiteral("#e4e6eb") };
    QColor m_accentColor{ QStringLiteral("#8ab4f8") };
    QColor m_selectionColor{ QStringLiteral("#4268a8") };
    QColor m_matchColor{ QStringLiteral("#6a5b20") };
    QColor m_activeMatchColor{ QStringLiteral("#d49b24") };
    std::array<QColor, 256> m_palette256;

    int m_scrollOffset = 0; // lines scrolled UP from bottom (0 = pinned to bottom)
    bool m_hasSelection = false;
    bool m_draggingSelection = false;
    int m_selStartLine = 0;
    int m_selStartCol = 0;
    int m_selEndLine = 0;
    int m_selEndCol = 0;

    int m_searchIndex = -1;
    QString m_lastSearchQuery;

    bool m_cursorBlinkVisible = true;
    QTimer m_blinkTimer;
    QTimer m_repaintTimer;
};

} // namespace nest::terminal
