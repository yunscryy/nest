#pragma once

#include <qcolor.h>
#include <qelapsedtimer.h>
#include <qhash.h>
#include <qobject.h>
#include <qsocketnotifier.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qvector.h>

#include <cstdint>
#include <deque>
#include <vector>

namespace nest::terminal {

struct ColorSpec {
    enum Kind : uint8_t {
        DefaultFg = 0,
        DefaultBg = 1,
        Indexed = 2,
        Rgb = 3
    };
    Kind kind = DefaultFg;
    uint8_t index = 0;
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    bool operator==(const ColorSpec& o) const noexcept {
        return kind == o.kind && index == o.index && r == o.r && g == o.g && b == o.b;
    }
};

struct CellAttr {
    ColorSpec fg{ ColorSpec::DefaultFg };
    ColorSpec bg{ ColorSpec::DefaultBg };
    bool bold = false;
    bool dim = false;
    bool italic = false;
    bool underline = false;
    bool strike = false;
    bool inverse = false;
    uint16_t hyperlinkId = 0;

    bool operator==(const CellAttr& o) const noexcept {
        return fg == o.fg && bg == o.bg && bold == o.bold && dim == o.dim &&
               italic == o.italic && underline == o.underline &&
               strike == o.strike && inverse == o.inverse &&
               hyperlinkId == o.hyperlinkId;
    }
};

struct TermCell {
    char32_t ch = U' ';
    CellAttr attr;
    uint8_t width = 1; // 1 = normal, 2 = wide leading cell, 0 = wide trailing continuation
};

struct TermLine {
    std::vector<TermCell> cells;
    bool wrapped = false;

    void resize(int cols, const CellAttr& fillAttr = {});
    [[nodiscard]] QString toPlainText() const;
};

struct SearchMatch {
    int line = 0;   // absolute line index (0 = oldest in scrollback)
    int startCol = 0;
    int endCol = 0; // exclusive
};

class TerminalEmulator : public QObject {
    Q_OBJECT

public:
    explicit TerminalEmulator(QObject* parent = nullptr);
    ~TerminalEmulator() override;

    bool startShell(const QString& workingDir, const QString& shellOverride = {},
                    int cols = 80, int rows = 24);
    void stop();
    [[nodiscard]] bool isRunning() const noexcept { return m_childPid > 0 && !m_exited; }
    [[nodiscard]] int rows() const noexcept { return m_rows; }
    [[nodiscard]] int cols() const noexcept { return m_cols; }
    void resizeGrid(int cols, int rows);

    void feedOutput(const QByteArray& bytes);
    void writeInput(const QByteArray& bytes);
    void pasteText(const QString& text);

    bool handleKeyPress(int qtKey, Qt::KeyboardModifiers mods, const QString& text);
    bool handleMouseEvent(int type /* 0=press,1=release,2=move,3=wheelUp,4=wheelDown */,
                          int button /* 0=left,1=mid,2=right */, int col, int row,
                          Qt::KeyboardModifiers mods);

    // Viewport & scrollback inspection
    [[nodiscard]] int scrollbackCount() const noexcept { return m_altActive ? 0 : static_cast<int>(m_scrollback.size()); }
    [[nodiscard]] int totalLines() const noexcept { return scrollbackCount() + m_rows; }
    [[nodiscard]] const TermLine* lineAtAbsolute(int absLine) const noexcept;
    [[nodiscard]] int maxScrollback() const noexcept { return m_maxScrollback; }
    void setMaxScrollback(int maxLines);

    [[nodiscard]] int cursorCol() const noexcept { return m_cursorCol; }
    [[nodiscard]] int cursorRow() const noexcept { return m_cursorRow; }
    [[nodiscard]] bool cursorVisible() const noexcept { return m_cursorVisible; }
    [[nodiscard]] bool altScreenActive() const noexcept { return m_altActive; }
    [[nodiscard]] bool mouseTrackingActive() const noexcept { return m_mouseMode != 0; }
    [[nodiscard]] QString title() const noexcept { return m_title; }
    [[nodiscard]] QString currentDir() const noexcept { return m_cwd; }
    [[nodiscard]] int lastExitCode() const noexcept { return m_lastExitCode; }
    [[nodiscard]] qint64 lastCommandMs() const noexcept { return m_lastCommandMs; }
    [[nodiscard]] bool hasCommandResult() const noexcept { return m_hasCommandResult; }
    [[nodiscard]] QString hyperlinkAt(int absLine, int col) const;

    // Selection & Search
    void clearScreenAndScrollback();
    [[nodiscard]] QString extractText(int startAbsLine, int startCol, int endAbsLine, int endCol) const;
    [[nodiscard]] QString lineText(int absLine) const;
    void selectWordAt(int absLine, int col, int& outStartLine, int& outStartCol,
                      int& outEndLine, int& outEndCol) const;

    int searchText(const QString& query);
    [[nodiscard]] const QVector<SearchMatch>& searchMatches() const noexcept { return m_searchMatches; }

signals:
    void screenUpdated();
    void titleChanged(const QString& title);
    void currentDirChanged(const QString& dir);
    void commandFinished(int exitCode, qint64 durationMs);
    void bellTriggered();
    void processExited(int exitCode);

private:
    enum ParseState {
        Ground,
        Escape,
        EscapeIntermediate,
        CsiEntry,
        OscString,
        DcsString,
        IgnoreUntilSt
    };

    struct SavedCursor {
        int col = 0;
        int row = 0;
        CellAttr attr;
        bool autoWrap = true;
        bool g0Box = false;
        bool g1Box = false;
        bool glIsG1 = false;
        bool originMode = false;
    };

    void onPtyReadyRead();
    void resetTerminal(bool hard);
    void resetScreen(std::vector<TermLine>& buf, int cols, int rows);
    std::vector<TermLine>& activeScreen() noexcept { return m_altActive ? m_altScreen : m_mainScreen; }
    const std::vector<TermLine>& activeScreen() const noexcept { return m_altActive ? m_altScreen : m_mainScreen; }

    void processCodepoint(char32_t cp);
    void putPrintableChar(char32_t cp);
    void handleC0(uint8_t byte);
    void handleEscFinal(uint8_t byte);
    void handleCsi();
    void handleSgr(const QList<int>& params);
    void handleOsc();
    void setDecPrivateMode(int mode, bool enable);
    void saveCursorState();
    void restoreCursorState();

    void scrollUpInRegion(int count);
    void scrollDownInRegion(int count);
    void eraseInDisplay(int mode);
    void eraseInLine(int mode);
    void insertLines(int count);
    void deleteLines(int count);
    void insertChars(int count);
    void deleteChars(int count);
    void eraseChars(int count);
    void newline();
    void reverseIndex();
    void enterAltScreen();
    void leaveAltScreen();
    void clampCursor();
    void pollCwdFallback();

    int m_masterFd = -1;
    qint64 m_childPid = -1;
    bool m_exited = false;
    QSocketNotifier* m_readNotifier = nullptr;

    int m_cols = 80;
    int m_rows = 24;
    int m_maxScrollback = 10000;

    std::vector<TermLine> m_mainScreen;
    std::vector<TermLine> m_altScreen;
    std::deque<TermLine> m_scrollback;
    bool m_altActive = false;

    int m_cursorCol = 0;
    int m_cursorRow = 0;
    bool m_pendingWrap = false;
    int m_scrollTop = 0;
    int m_scrollBottom = 23;

    CellAttr m_curAttr;
    bool m_cursorVisible = true;
    bool m_autoWrap = true;
    bool m_appCursorKeys = false;
    bool m_bracketedPaste = false;
    bool m_originMode = false;
    bool m_g0Box = false;
    bool m_g1Box = false;
    bool m_glIsG1 = false;
    int m_mouseMode = 0;     // 0=none, 1000=press/rel, 1002=drag, 1003=any
    bool m_sgrMouse = false;

    SavedCursor m_savedMain;
    SavedCursor m_savedAlt;

    ParseState m_parseState = Ground;
    bool m_prevWasEsc = false;
    QByteArray m_utf8Buf;
    QByteArray m_csiBuf;
    QByteArray m_escInterBuf;
    QByteArray m_oscBuf;

    QString m_title;
    QString m_cwd;
    QHash<uint16_t, QString> m_hyperlinks;
    uint16_t m_nextHyperlinkId = 1;

    bool m_commandRunning = false;
    QElapsedTimer m_commandTimer;
    int m_lastExitCode = 0;
    qint64 m_lastCommandMs = 0;
    bool m_hasCommandResult = false;

    QVector<SearchMatch> m_searchMatches;
};

} // namespace nest::terminal
