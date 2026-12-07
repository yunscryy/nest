#include "terminalemulator.hpp"

#include <qdir.h>
#include <qfileinfo.h>
#include <qstandardpaths.h>
#include <qtimer.h>
#include <qurl.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <pty.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace nest::terminal {

namespace {

int charCellWidth(char32_t cp) {
    if (cp < 0x20 || cp == 0x7f)
        return 0;
    // Zero-width combining marks
    if ((cp >= 0x0300 && cp <= 0x036F) ||
        (cp >= 0x1AB0 && cp <= 0x1AFF) ||
        (cp >= 0x1DC0 && cp <= 0x1DFF) ||
        (cp >= 0x20D0 && cp <= 0x20FF) ||
        (cp >= 0xFE00 && cp <= 0xFE0F) ||
        (cp >= 0xFE20 && cp <= 0xFE2F) ||
        cp == 0x200B || cp == 0x200C || cp == 0x200D) {
        return 0;
    }
    // Common wide CJK / Emoji blocks
    if ((cp >= 0x1100 && cp <= 0x115F) ||
        (cp >= 0x2E80 && cp <= 0xA4CF && cp != 0x303F) ||
        (cp >= 0xAC00 && cp <= 0xD7A3) ||
        (cp >= 0xF900 && cp <= 0xFAFF) ||
        (cp >= 0xFE10 && cp <= 0xFE19) ||
        (cp >= 0xFE30 && cp <= 0xFE6F) ||
        (cp >= 0xFF00 && cp <= 0xFF60) ||
        (cp >= 0xFFE0 && cp <= 0xFFE6) ||
        (cp >= 0x1F300 && cp <= 0x1FAFF)) {
        return 2;
    }
    return 1;
}

char32_t mapDecBoxChar(char32_t cp) {
    switch (cp) {
    case U'j': return U'┘';
    case U'k': return U'┐';
    case U'l': return U'┌';
    case U'm': return U'└';
    case U'n': return U'┼';
    case U'q': return U'─';
    case U't': return U'├';
    case U'u': return U'┤';
    case U'v': return U'┴';
    case U'w': return U'┬';
    case U'x': return U'│';
    case U'a': return U'▒';
    case U'f': return U'°';
    case U'g': return U'±';
    case U'y': return U'≤';
    case U'z': return U'≥';
    case U'{': return U'π';
    case U'|': return U'≠';
    case U'}': return U'£';
    case U'~': return U'·';
    default: return cp;
    }
}

QString detectDefaultShell() {
    const QString fishCfg = QDir::homePath() + QStringLiteral("/.config/fish/config.fish");
    if (QFileInfo::exists(fishCfg)) {
        const QString fishBin = QStandardPaths::findExecutable(QStringLiteral("fish"));
        if (!fishBin.isEmpty())
            return fishBin;
    }
    const QByteArray envShell = qgetenv("SHELL");
    if (!envShell.isEmpty()) {
        const QString s = QString::fromLocal8Bit(envShell);
        if (QFileInfo::exists(s))
            return s;
    }
    if (struct passwd* pw = getpwuid(getuid())) {
        if (pw->pw_shell && *pw->pw_shell) {
            const QString s = QString::fromLocal8Bit(pw->pw_shell);
            if (QFileInfo::exists(s))
                return s;
        }
    }
    if (QFileInfo::exists(QStringLiteral("/bin/bash")))
        return QStringLiteral("/bin/bash");
    return QStringLiteral("/bin/sh");
}

} // namespace

void TermLine::resize(int cols, const CellAttr& fillAttr) {
    TermCell blank;
    blank.ch = U' ';
    blank.attr = fillAttr;
    blank.width = 1;
    cells.resize(static_cast<size_t>(std::max(1, cols)), blank);
}

QString TermLine::toPlainText() const {
    QString out;
    out.reserve(static_cast<int>(cells.size()));
    int lastNonSpace = -1;
    for (int i = 0; i < static_cast<int>(cells.size()); ++i) {
        const TermCell& c = cells[static_cast<size_t>(i)];
        if (c.width == 0)
            continue;
        if (c.ch != U' ')
            lastNonSpace = out.size();
        const char32_t code = c.ch;
        out.append(QString::fromUcs4(&code, 1));
    }
    if (!wrapped)
        out.truncate(lastNonSpace + 1);
    return out;
}

TerminalEmulator::TerminalEmulator(QObject* parent)
    : QObject(parent) {
    resetTerminal(true);
}

TerminalEmulator::~TerminalEmulator() {
    stop();
}

void TerminalEmulator::resetTerminal(bool hard) {
    if (hard) {
        m_mainScreen.clear();
        m_altScreen.clear();
        m_scrollback.clear();
        m_hyperlinks.clear();
        m_hyperlinks.insert(0, {});
        m_nextHyperlinkId = 1;
        m_altActive = false;
        m_title.clear();
    }
    m_curAttr = {};
    m_cursorVisible = true;
    m_autoWrap = true;
    m_appCursorKeys = false;
    m_bracketedPaste = false;
    m_originMode = false;
    m_g0Box = false;
    m_g1Box = false;
    m_glIsG1 = false;
    m_mouseMode = 0;
    m_sgrMouse = false;
    m_cursorCol = 0;
    m_cursorRow = 0;
    m_pendingWrap = false;
    m_scrollTop = 0;
    m_scrollBottom = std::max(0, m_rows - 1);
    m_parseState = Ground;
    m_utf8Buf.clear();
    m_csiBuf.clear();
    m_escInterBuf.clear();
    m_oscBuf.clear();
    resetScreen(m_mainScreen, m_cols, m_rows);
    resetScreen(m_altScreen, m_cols, m_rows);
    saveCursorState();
}

void TerminalEmulator::resetScreen(std::vector<TermLine>& buf, int cols, int rows) {
    buf.clear();
    buf.resize(static_cast<size_t>(std::max(1, rows)));
    for (TermLine& line : buf) {
        line.wrapped = false;
        line.resize(cols);
    }
}

bool TerminalEmulator::startShell(const QString& workingDir, const QString& shellOverride,
                                  int cols, int rows) {
    stop();
    m_cols = std::max(10, cols);
    m_rows = std::max(4, rows);
    resetTerminal(true);

    QString dir = workingDir;
    if (dir.isEmpty() || !QFileInfo::exists(dir) || !QFileInfo(dir).isDir())
        dir = QDir::homePath();
    m_cwd = dir;
    emit currentDirChanged(m_cwd);

    QString shell = shellOverride.trimmed();
    if (shell.isEmpty() || !QFileInfo::exists(shell))
        shell = detectDefaultShell();
    m_title = QFileInfo(shell).fileName();
    emit titleChanged(m_title);

    struct winsize ws{};
    ws.ws_col = static_cast<unsigned short>(m_cols);
    ws.ws_row = static_cast<unsigned short>(m_rows);
    ws.ws_xpixel = 0;
    ws.ws_ypixel = 0;

    int masterFd = -1;
    pid_t pid = forkpty(&masterFd, nullptr, nullptr, &ws);
    if (pid < 0)
        return false;

    if (pid == 0) {
        // Child process
        ::setenv("TERM", "xterm-256color", 1);
        ::setenv("COLORTERM", "truecolor", 1);
        ::setenv("TERM_PROGRAM", "nesterminal", 1);
        ::setenv("NEST_TERMINAL", "1", 1);
        const QByteArray cwdBytes = QDir::toNativeSeparators(dir).toLocal8Bit();
        if (!cwdBytes.isEmpty())
            ::chdir(cwdBytes.constData());

        const QByteArray shBytes = shell.toLocal8Bit();
        const QByteArray shName = QFileInfo(shell).fileName().toLocal8Bit();
        char* argv[] = {
            const_cast<char*>(shName.constData()),
            nullptr
        };
        ::execvp(shBytes.constData(), argv);
        ::_exit(127);
    }

    m_masterFd = masterFd;
    m_childPid = static_cast<qint64>(pid);
    m_exited = false;

    const int flags = ::fcntl(m_masterFd, F_GETFL, 0);
    if (flags >= 0)
        ::fcntl(m_masterFd, F_SETFL, flags | O_NONBLOCK);

    m_readNotifier = new QSocketNotifier(m_masterFd, QSocketNotifier::Read, this);
    connect(m_readNotifier, &QSocketNotifier::activated, this, &TerminalEmulator::onPtyReadyRead);
    return true;
}

void TerminalEmulator::stop() {
    if (m_readNotifier) {
        m_readNotifier->setEnabled(false);
        delete m_readNotifier;
        m_readNotifier = nullptr;
    }
    if (m_masterFd >= 0) {
        ::close(m_masterFd);
        m_masterFd = -1;
    }
    if (m_childPid > 0) {
        int status = 0;
        const pid_t w = ::waitpid(static_cast<pid_t>(m_childPid), &status, WNOHANG);
        if (w == 0) {
            ::kill(static_cast<pid_t>(m_childPid), SIGHUP);
            ::usleep(15000);
            if (::waitpid(static_cast<pid_t>(m_childPid), &status, WNOHANG) == 0) {
                ::kill(static_cast<pid_t>(m_childPid), SIGTERM);
                ::waitpid(static_cast<pid_t>(m_childPid), &status, WNOHANG);
            }
        }
        m_childPid = -1;
    }
    m_exited = true;
}

void TerminalEmulator::resizeGrid(int newCols, int newRows) {
    newCols = std::max(10, newCols);
    newRows = std::max(4, newRows);
    if (newCols == m_cols && newRows == m_rows)
        return;

    auto resizeBuf = [&](std::vector<TermLine>& buf, bool pushToScrollback) {
        if (newRows < static_cast<int>(buf.size())) {
            const int drop = static_cast<int>(buf.size()) - newRows;
            int cut = std::min(drop, std::max(0, m_cursorRow - newRows + 1));
            if (pushToScrollback && cut > 0) {
                for (int i = 0; i < cut; ++i) {
                    m_scrollback.push_back(std::move(buf[static_cast<size_t>(i)]));
                    while (static_cast<int>(m_scrollback.size()) > m_maxScrollback)
                        m_scrollback.pop_front();
                }
                buf.erase(buf.begin(), buf.begin() + cut);
                m_cursorRow = std::max(0, m_cursorRow - cut);
            }
            buf.resize(static_cast<size_t>(newRows));
        } else if (newRows > static_cast<int>(buf.size())) {
            const int grow = newRows - static_cast<int>(buf.size());
            if (pushToScrollback) {
                const int pull = std::min(grow, static_cast<int>(m_scrollback.size()));
                for (int i = 0; i < pull; ++i) {
                    buf.insert(buf.begin(), std::move(m_scrollback.back()));
                    m_scrollback.pop_back();
                    ++m_cursorRow;
                }
            }
            const size_t prev = buf.size();
            buf.resize(static_cast<size_t>(newRows));
            for (size_t i = prev; i < buf.size(); ++i) {
                buf[i].wrapped = false;
                buf[i].resize(newCols);
            }
        }
        for (TermLine& line : buf)
            line.resize(newCols);
    };

    resizeBuf(m_mainScreen, !m_altActive);
    resizeBuf(m_altScreen, false);

    m_cols = newCols;
    m_rows = newRows;
    m_scrollTop = 0;
    m_scrollBottom = m_rows - 1;
    m_pendingWrap = false;
    clampCursor();

    if (m_masterFd >= 0) {
        struct winsize ws{};
        ws.ws_col = static_cast<unsigned short>(m_cols);
        ws.ws_row = static_cast<unsigned short>(m_rows);
        ::ioctl(m_masterFd, TIOCSWINSZ, &ws);
    }
    emit screenUpdated();
}

void TerminalEmulator::setMaxScrollback(int maxLines) {
    m_maxScrollback = std::clamp(maxLines, 100, 100000);
    while (static_cast<int>(m_scrollback.size()) > m_maxScrollback)
        m_scrollback.pop_front();
}

void TerminalEmulator::onPtyReadyRead() {
    if (m_masterFd < 0)
        return;
    char buf[16384];
    QByteArray chunk;
    for (;;) {
        const ssize_t n = ::read(m_masterFd, buf, sizeof(buf));
        if (n > 0) {
            chunk.append(buf, static_cast<int>(n));
            if (chunk.size() >= 65536)
                break;
        } else if (n == 0) {
            break;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            break;
        }
    }
    if (!chunk.isEmpty())
        feedOutput(chunk);

    if (m_childPid > 0) {
        int status = 0;
        const pid_t w = ::waitpid(static_cast<pid_t>(m_childPid), &status, WNOHANG);
        if (w == static_cast<pid_t>(m_childPid)) {
            m_exited = true;
            m_childPid = -1;
            if (m_readNotifier) {
                m_readNotifier->setEnabled(false);
            }
            const int code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
            emit processExited(code);
        }
    }
}

void TerminalEmulator::writeInput(const QByteArray& bytes) {
    if (m_masterFd < 0 || bytes.isEmpty())
        return;
    const char* ptr = bytes.constData();
    ssize_t rem = bytes.size();
    while (rem > 0) {
        const ssize_t w = ::write(m_masterFd, ptr, static_cast<size_t>(rem));
        if (w > 0) {
            ptr += w;
            rem -= w;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            ::usleep(1000);
        } else {
            break;
        }
    }
}

void TerminalEmulator::pasteText(const QString& text) {
    if (text.isEmpty())
        return;
    QByteArray out = text.toUtf8();
    out.replace("\r\n", "\r");
    out.replace('\n', '\r');
    if (m_bracketedPaste) {
        writeInput("\x1b[200~" + out + "\x1b[201~");
    } else {
        writeInput(out);
    }
}

void TerminalEmulator::feedOutput(const QByteArray& bytes) {
    for (int i = 0; i < bytes.size(); ++i) {
        const uint8_t b = static_cast<uint8_t>(bytes.at(i));

        // C0 controls executed immediately even inside CSI/ESC (xterm behavior, except inside OSC/DCS)
        if (m_parseState == Ground || m_parseState == Escape ||
            m_parseState == EscapeIntermediate || m_parseState == CsiEntry) {
            if (b < 0x20 && b != 0x1B && b != 0x18 && b != 0x1A) {
                handleC0(b);
                continue;
            }
            if (b == 0x1B) {
                m_utf8Buf.clear();
                m_parseState = Escape;
                m_csiBuf.clear();
                m_escInterBuf.clear();
                continue;
            }
            if (b == 0x18 || b == 0x1A) {
                m_parseState = Ground;
                continue;
            }
        }

        switch (m_parseState) {
        case Ground: {
            if (b < 0x80) {
                if (!m_utf8Buf.isEmpty())
                    m_utf8Buf.clear();
                processCodepoint(static_cast<char32_t>(b));
            } else {
                m_utf8Buf.append(static_cast<char>(b));
                const uint8_t lead = static_cast<uint8_t>(m_utf8Buf.at(0));
                int expected = 1;
                if ((lead & 0xE0) == 0xC0) expected = 2;
                else if ((lead & 0xF0) == 0xE0) expected = 3;
                else if ((lead & 0xF8) == 0xF0) expected = 4;
                else {
                    m_utf8Buf.clear();
                    break;
                }
                if (m_utf8Buf.size() >= expected) {
                    const QString decoded = QString::fromUtf8(m_utf8Buf);
                    m_utf8Buf.clear();
                    const auto ucs = decoded.toUcs4();
                    for (char32_t cp : ucs)
                        processCodepoint(cp);
                }
            }
            break;
        }
        case Escape: {
            if (b == '[') {
                m_parseState = CsiEntry;
                m_csiBuf.clear();
            } else if (b == ']') {
                m_parseState = OscString;
                m_oscBuf.clear();
                m_prevWasEsc = false;
            } else if (b == 'P' || b == 'X' || b == '^' || b == '_') {
                m_parseState = IgnoreUntilSt;
                m_prevWasEsc = false;
            } else if (b >= 0x20 && b <= 0x2F) {
                m_escInterBuf.append(static_cast<char>(b));
                m_parseState = EscapeIntermediate;
            } else {
                handleEscFinal(b);
                m_parseState = Ground;
            }
            break;
        }
        case EscapeIntermediate: {
            if (b >= 0x20 && b <= 0x2F) {
                m_escInterBuf.append(static_cast<char>(b));
            } else {
                if (!m_escInterBuf.isEmpty()) {
                    const char spec = m_escInterBuf.at(0);
                    if (spec == '(')
                        m_g0Box = (b == '0');
                    else if (spec == ')')
                        m_g1Box = (b == '0');
                }
                m_parseState = Ground;
            }
            break;
        }
        case CsiEntry: {
            if (b >= 0x40 && b <= 0x7E) {
                m_csiBuf.append(static_cast<char>(b));
                handleCsi();
                m_parseState = Ground;
            } else if (m_csiBuf.size() < 256) {
                m_csiBuf.append(static_cast<char>(b));
            }
            break;
        }
        case OscString: {
            if (b == 0x07) {
                handleOsc();
                m_parseState = Ground;
            } else if (m_prevWasEsc && b == '\\') {
                if (!m_oscBuf.isEmpty())
                    m_oscBuf.chop(1); // remove preceding ESC
                handleOsc();
                m_parseState = Ground;
            } else {
                m_prevWasEsc = (b == 0x1B);
                if (m_oscBuf.size() < 8192)
                    m_oscBuf.append(static_cast<char>(b));
            }
            break;
        }
        case DcsString:
        case IgnoreUntilSt: {
            if (b == 0x07 || (m_prevWasEsc && b == '\\')) {
                m_parseState = Ground;
            } else {
                m_prevWasEsc = (b == 0x1B);
            }
            break;
        }
        }
    }
    emit screenUpdated();
}

void TerminalEmulator::handleC0(uint8_t byte) {
    switch (byte) {
    case 0x07: // BEL
        emit bellTriggered();
        break;
    case 0x08: // BS
        m_pendingWrap = false;
        if (m_cursorCol > 0)
            --m_cursorCol;
        break;
    case 0x09: { // HT
        m_pendingWrap = false;
        const int nextTab = ((m_cursorCol / 8) + 1) * 8;
        m_cursorCol = std::min(m_cols - 1, nextTab);
        break;
    }
    case 0x0A: // LF
    case 0x0B: // VT
    case 0x0C: // FF
        newline();
        break;
    case 0x0D: // CR
        m_pendingWrap = false;
        m_cursorCol = 0;
        break;
    case 0x0E: // SO
        m_glIsG1 = true;
        break;
    case 0x0F: // SI
        m_glIsG1 = false;
        break;
    default:
        break;
    }
}

void TerminalEmulator::handleEscFinal(uint8_t byte) {
    switch (byte) {
    case '7':
        saveCursorState();
        break;
    case '8':
        restoreCursorState();
        break;
    case 'D':
        newline();
        break;
    case 'E':
        m_cursorCol = 0;
        newline();
        break;
    case 'M':
        reverseIndex();
        break;
    case 'c':
        resetTerminal(true);
        break;
    default:
        break;
    }
}

void TerminalEmulator::processCodepoint(char32_t cp) {
    if (cp == 0x7F)
        return;
    const bool useBox = m_glIsG1 ? m_g1Box : m_g0Box;
    if (useBox)
        cp = mapDecBoxChar(cp);
    putPrintableChar(cp);
}

void TerminalEmulator::putPrintableChar(char32_t cp) {
    const int cw = charCellWidth(cp);
    if (cw == 0)
        return;

    auto& scr = activeScreen();
    if (m_pendingWrap) {
        if (m_autoWrap) {
            if (m_cursorRow >= 0 && m_cursorRow < m_rows)
                scr[static_cast<size_t>(m_cursorRow)].wrapped = true;
            m_cursorCol = 0;
            newline();
        }
        m_pendingWrap = false;
    }

    if (cw == 2 && m_cursorCol >= m_cols - 1) {
        if (m_autoWrap) {
            scr[static_cast<size_t>(m_cursorRow)].cells[static_cast<size_t>(m_cursorCol)] = { U' ', m_curAttr, 1 };
            scr[static_cast<size_t>(m_cursorRow)].wrapped = true;
            m_cursorCol = 0;
            newline();
        } else {
            return;
        }
    }

    clampCursor();
    TermLine& line = scr[static_cast<size_t>(m_cursorRow)];

    // If overwriting second half of a wide char, clear the first half
    if (line.cells[static_cast<size_t>(m_cursorCol)].width == 0 && m_cursorCol > 0) {
        line.cells[static_cast<size_t>(m_cursorCol - 1)] = { U' ', m_curAttr, 1 };
    }
    // If overwriting first half of an old wide char with a narrow char, clear trailing cell
    if (line.cells[static_cast<size_t>(m_cursorCol)].width == 2 && m_cursorCol + 1 < m_cols) {
        line.cells[static_cast<size_t>(m_cursorCol + 1)] = { U' ', m_curAttr, 1 };
    }

    line.cells[static_cast<size_t>(m_cursorCol)] = { cp, m_curAttr, static_cast<uint8_t>(cw) };
    if (cw == 2 && m_cursorCol + 1 < m_cols) {
        if (line.cells[static_cast<size_t>(m_cursorCol + 1)].width == 2 && m_cursorCol + 2 < m_cols)
            line.cells[static_cast<size_t>(m_cursorCol + 2)] = { U' ', m_curAttr, 1 };
        line.cells[static_cast<size_t>(m_cursorCol + 1)] = { U'\0', m_curAttr, 0 };
    }

    if (m_cursorCol + cw >= m_cols) {
        m_cursorCol = m_cols - 1;
        m_pendingWrap = m_autoWrap;
    } else {
        m_cursorCol += cw;
    }
}

void TerminalEmulator::handleCsi() {
    if (m_csiBuf.isEmpty())
        return;
    const char finalChar = m_csiBuf.at(m_csiBuf.size() - 1);
    QString raw = QString::fromLatin1(m_csiBuf.left(m_csiBuf.size() - 1));

    bool isPrivate = false;
    bool isGreater = false;
    if (raw.startsWith(QLatin1Char('?'))) {
        isPrivate = true;
        raw.remove(0, 1);
    } else if (raw.startsWith(QLatin1Char('>'))) {
        isGreater = true;
        raw.remove(0, 1);
    }

    QList<int> params;
    if (!raw.isEmpty()) {
        const QStringList parts = raw.split(QLatin1Char(';'));
        for (const QString& p : parts) {
            bool ok = false;
            const int v = p.toInt(&ok);
            params.append(ok ? v : 0);
        }
    }
    auto pAt = [&](int idx, int defVal) -> int {
        if (idx >= params.size())
            return defVal;
        return params[idx] == 0 ? defVal : params[idx];
    };

    if (isGreater)
        return; // Ignore XTVERSION / DA2 etc. safely

    if (isPrivate) {
        if (finalChar == 'h' || finalChar == 'l') {
            const bool en = (finalChar == 'h');
            for (int v : params)
                setDecPrivateMode(v, en);
        }
        return;
    }

    switch (finalChar) {
    case 'A':
        m_pendingWrap = false;
        m_cursorRow = std::max(m_scrollTop, m_cursorRow - pAt(0, 1));
        break;
    case 'B':
        m_pendingWrap = false;
        m_cursorRow = std::min(m_scrollBottom, m_cursorRow + pAt(0, 1));
        break;
    case 'C':
        m_pendingWrap = false;
        m_cursorCol = std::min(m_cols - 1, m_cursorCol + pAt(0, 1));
        break;
    case 'D':
        m_pendingWrap = false;
        m_cursorCol = std::max(0, m_cursorCol - pAt(0, 1));
        break;
    case 'E':
        m_pendingWrap = false;
        m_cursorCol = 0;
        m_cursorRow = std::min(m_scrollBottom, m_cursorRow + pAt(0, 1));
        break;
    case 'F':
        m_pendingWrap = false;
        m_cursorCol = 0;
        m_cursorRow = std::max(m_scrollTop, m_cursorRow - pAt(0, 1));
        break;
    case 'G':
    case '`':
        m_pendingWrap = false;
        m_cursorCol = std::clamp(pAt(0, 1) - 1, 0, m_cols - 1);
        break;
    case 'd':
        m_pendingWrap = false;
        m_cursorRow = std::clamp((m_originMode ? m_scrollTop : 0) + pAt(0, 1) - 1, 0, m_rows - 1);
        break;
    case 'H':
    case 'f': {
        m_pendingWrap = false;
        const int r = pAt(0, 1) - 1 + (m_originMode ? m_scrollTop : 0);
        const int c = pAt(1, 1) - 1;
        m_cursorRow = std::clamp(r, 0, m_rows - 1);
        m_cursorCol = std::clamp(c, 0, m_cols - 1);
        break;
    }
    case 'J':
        eraseInDisplay(params.isEmpty() ? 0 : params[0]);
        break;
    case 'K':
        eraseInLine(params.isEmpty() ? 0 : params[0]);
        break;
    case 'L':
        insertLines(pAt(0, 1));
        break;
    case 'M':
        deleteLines(pAt(0, 1));
        break;
    case 'P':
        deleteChars(pAt(0, 1));
        break;
    case '@':
        insertChars(pAt(0, 1));
        break;
    case 'X':
        eraseChars(pAt(0, 1));
        break;
    case 'S':
        scrollUpInRegion(pAt(0, 1));
        break;
    case 'T':
        scrollDownInRegion(pAt(0, 1));
        break;
    case 'r': {
        const int t = std::clamp(pAt(0, 1) - 1, 0, m_rows - 1);
        const int b = std::clamp(pAt(1, m_rows) - 1, 0, m_rows - 1);
        if (t < b) {
            m_scrollTop = t;
            m_scrollBottom = b;
        } else {
            m_scrollTop = 0;
            m_scrollBottom = m_rows - 1;
        }
        m_cursorCol = 0;
        m_cursorRow = m_originMode ? m_scrollTop : 0;
        m_pendingWrap = false;
        break;
    }
    case 's':
        saveCursorState();
        break;
    case 'u':
        restoreCursorState();
        break;
    case 'm':
        if (params.isEmpty())
            handleSgr({ 0 });
        else
            handleSgr(params);
        break;
    case 'n':
        if (!params.isEmpty() && params[0] == 6) {
            writeInput(QStringLiteral("\x1b[%1;%2R").arg(m_cursorRow + 1).arg(m_cursorCol + 1).toLatin1());
        } else if (!params.isEmpty() && params[0] == 5) {
            writeInput(QByteArrayLiteral("\x1b[0n"));
        }
        break;
    case 'c':
        writeInput(QByteArrayLiteral("\x1b[?62;22c"));
        break;
    default:
        break;
    }
}

void TerminalEmulator::handleSgr(const QList<int>& params) {
    for (int i = 0; i < params.size(); ++i) {
        const int p = params[i];
        if (p == 0) {
            const uint16_t link = m_curAttr.hyperlinkId;
            m_curAttr = {};
            m_curAttr.hyperlinkId = link;
        } else if (p == 1) {
            m_curAttr.bold = true;
        } else if (p == 2) {
            m_curAttr.dim = true;
        } else if (p == 3) {
            m_curAttr.italic = true;
        } else if (p == 4) {
            m_curAttr.underline = true;
        } else if (p == 7) {
            m_curAttr.inverse = true;
        } else if (p == 9) {
            m_curAttr.strike = true;
        } else if (p == 22) {
            m_curAttr.bold = false;
            m_curAttr.dim = false;
        } else if (p == 23) {
            m_curAttr.italic = false;
        } else if (p == 24) {
            m_curAttr.underline = false;
        } else if (p == 27) {
            m_curAttr.inverse = false;
        } else if (p == 29) {
            m_curAttr.strike = false;
        } else if (p >= 30 && p <= 37) {
            m_curAttr.fg = ColorSpec{ ColorSpec::Indexed, static_cast<uint8_t>(p - 30) };
        } else if (p == 39) {
            m_curAttr.fg = ColorSpec{ ColorSpec::DefaultFg };
        } else if (p >= 40 && p <= 47) {
            m_curAttr.bg = ColorSpec{ ColorSpec::Indexed, static_cast<uint8_t>(p - 40) };
        } else if (p == 49) {
            m_curAttr.bg = ColorSpec{ ColorSpec::DefaultBg };
        } else if (p >= 90 && p <= 97) {
            m_curAttr.fg = ColorSpec{ ColorSpec::Indexed, static_cast<uint8_t>(p - 90 + 8) };
        } else if (p >= 100 && p <= 107) {
            m_curAttr.bg = ColorSpec{ ColorSpec::Indexed, static_cast<uint8_t>(p - 100 + 8) };
        } else if (p == 38 || p == 48) {
            ColorSpec& target = (p == 38) ? m_curAttr.fg : m_curAttr.bg;
            if (i + 1 < params.size() && params[i + 1] == 5 && i + 2 < params.size()) {
                target = ColorSpec{ ColorSpec::Indexed, static_cast<uint8_t>(std::clamp(params[i + 2], 0, 255)) };
                i += 2;
            } else if (i + 1 < params.size() && params[i + 1] == 2 && i + 4 < params.size()) {
                target = ColorSpec{
                    ColorSpec::Rgb, 0,
                    static_cast<uint8_t>(std::clamp(params[i + 2], 0, 255)),
                    static_cast<uint8_t>(std::clamp(params[i + 3], 0, 255)),
                    static_cast<uint8_t>(std::clamp(params[i + 4], 0, 255))
                };
                i += 4;
            }
        }
    }
}

void TerminalEmulator::handleOsc() {
    const QString s = QString::fromUtf8(m_oscBuf);
    const int semi = s.indexOf(QLatin1Char(';'));
    if (semi < 0)
        return;
    const QString code = s.left(semi);
    const QString payload = s.mid(semi + 1);

    if (code == QLatin1String("0") || code == QLatin1String("2")) {
        if (m_title != payload) {
            m_title = payload;
            emit titleChanged(m_title);
        }
    } else if (code == QLatin1String("7")) {
        const QUrl u(payload);
        const QString local = u.isLocalFile() ? u.toLocalFile() : QUrl::fromPercentEncoding(payload.toUtf8());
        if (!local.isEmpty() && local != m_cwd && QFileInfo::exists(local)) {
            m_cwd = local;
            emit currentDirChanged(m_cwd);
        }
    } else if (code == QLatin1String("8")) {
        // OSC 8 ; params ; uri
        const int semi2 = payload.indexOf(QLatin1Char(';'));
        const QString uri = semi2 >= 0 ? payload.mid(semi2 + 1) : payload;
        if (uri.isEmpty()) {
            m_curAttr.hyperlinkId = 0;
        } else {
            const uint16_t hid = m_nextHyperlinkId++;
            if (m_nextHyperlinkId == 0)
                m_nextHyperlinkId = 1;
            m_hyperlinks.insert(hid, uri);
            m_curAttr.hyperlinkId = hid;
        }
    } else if (code == QLatin1String("133")) {
        // Shell integration: A=prompt start, B=cmd start, C=cmd exec, D;exit=cmd done
        if (payload.startsWith(QLatin1Char('C'))) {
            m_commandRunning = true;
            m_commandTimer.restart();
        } else if (payload.startsWith(QLatin1Char('D'))) {
            int exitCode = 0;
            const int sc = payload.indexOf(QLatin1Char(';'));
            if (sc >= 0) {
                bool ok = false;
                const int parsed = payload.mid(sc + 1).section(QLatin1Char(';'), 0, 0).toInt(&ok);
                if (ok)
                    exitCode = parsed;
            }
            const qint64 dur = m_commandRunning ? m_commandTimer.elapsed() : 0;
            m_commandRunning = false;
            m_lastExitCode = exitCode;
            m_lastCommandMs = dur;
            m_hasCommandResult = true;
            emit commandFinished(exitCode, dur);
            pollCwdFallback();
        } else if (payload.startsWith(QLatin1Char('A'))) {
            pollCwdFallback();
        }
    }
}

void TerminalEmulator::pollCwdFallback() {
    if (m_childPid <= 0)
        return;
    const QFileInfo fi(QStringLiteral("/proc/%1/cwd").arg(m_childPid));
    const QString target = fi.symLinkTarget();
    if (!target.isEmpty() && target != m_cwd && QFileInfo::exists(target)) {
        m_cwd = target;
        emit currentDirChanged(m_cwd);
    }
}

void TerminalEmulator::setDecPrivateMode(int mode, bool enable) {
    switch (mode) {
    case 1:
        m_appCursorKeys = enable;
        break;
    case 6:
        m_originMode = enable;
        m_cursorCol = 0;
        m_cursorRow = enable ? m_scrollTop : 0;
        break;
    case 7:
        m_autoWrap = enable;
        break;
    case 25:
        m_cursorVisible = enable;
        break;
    case 47:
    case 1047:
    case 1049:
        if (enable)
            enterAltScreen();
        else
            leaveAltScreen();
        break;
    case 1000:
    case 1002:
    case 1003:
        m_mouseMode = enable ? mode : 0;
        break;
    case 1006:
        m_sgrMouse = enable;
        break;
    case 2004:
        m_bracketedPaste = enable;
        break;
    default:
        break;
    }
}

void TerminalEmulator::saveCursorState() {
    SavedCursor& dst = m_altActive ? m_savedAlt : m_savedMain;
    dst.col = m_cursorCol;
    dst.row = m_cursorRow;
    dst.attr = m_curAttr;
    dst.autoWrap = m_autoWrap;
    dst.g0Box = m_g0Box;
    dst.g1Box = m_g1Box;
    dst.glIsG1 = m_glIsG1;
    dst.originMode = m_originMode;
}

void TerminalEmulator::restoreCursorState() {
    const SavedCursor& src = m_altActive ? m_savedAlt : m_savedMain;
    m_cursorCol = src.col;
    m_cursorRow = src.row;
    m_curAttr = src.attr;
    m_autoWrap = src.autoWrap;
    m_g0Box = src.g0Box;
    m_g1Box = src.g1Box;
    m_glIsG1 = src.glIsG1;
    m_originMode = src.originMode;
    m_pendingWrap = false;
    clampCursor();
}

void TerminalEmulator::enterAltScreen() {
    if (m_altActive)
        return;
    saveCursorState();
    m_altActive = true;
    resetScreen(m_altScreen, m_cols, m_rows);
    m_cursorCol = 0;
    m_cursorRow = 0;
    m_pendingWrap = false;
}

void TerminalEmulator::leaveAltScreen() {
    if (!m_altActive)
        return;
    m_altActive = false;
    restoreCursorState();
}

void TerminalEmulator::clampCursor() {
    m_cursorCol = std::clamp(m_cursorCol, 0, std::max(0, m_cols - 1));
    m_cursorRow = std::clamp(m_cursorRow, 0, std::max(0, m_rows - 1));
}

void TerminalEmulator::newline() {
    m_pendingWrap = false;
    if (m_cursorRow == m_scrollBottom) {
        scrollUpInRegion(1);
    } else if (m_cursorRow < m_rows - 1) {
        ++m_cursorRow;
    }
}

void TerminalEmulator::reverseIndex() {
    m_pendingWrap = false;
    if (m_cursorRow == m_scrollTop) {
        scrollDownInRegion(1);
    } else if (m_cursorRow > 0) {
        --m_cursorRow;
    }
}

void TerminalEmulator::scrollUpInRegion(int count) {
    auto& scr = activeScreen();
    const int top = std::clamp(m_scrollTop, 0, m_rows - 1);
    const int bot = std::clamp(m_scrollBottom, top, m_rows - 1);
    count = std::clamp(count, 1, bot - top + 1);

    for (int i = 0; i < count; ++i) {
        if (!m_altActive && top == 0) {
            m_scrollback.push_back(std::move(scr[static_cast<size_t>(top)]));
            while (static_cast<int>(m_scrollback.size()) > m_maxScrollback)
                m_scrollback.pop_front();
        }
        for (int r = top; r < bot; ++r)
            scr[static_cast<size_t>(r)] = std::move(scr[static_cast<size_t>(r + 1)]);
        scr[static_cast<size_t>(bot)] = TermLine{};
        scr[static_cast<size_t>(bot)].resize(m_cols, CellAttr{ ColorSpec{ ColorSpec::DefaultFg }, m_curAttr.bg });
    }
}

void TerminalEmulator::scrollDownInRegion(int count) {
    auto& scr = activeScreen();
    const int top = std::clamp(m_scrollTop, 0, m_rows - 1);
    const int bot = std::clamp(m_scrollBottom, top, m_rows - 1);
    count = std::clamp(count, 1, bot - top + 1);

    for (int i = 0; i < count; ++i) {
        for (int r = bot; r > top; --r)
            scr[static_cast<size_t>(r)] = std::move(scr[static_cast<size_t>(r - 1)]);
        scr[static_cast<size_t>(top)] = TermLine{};
        scr[static_cast<size_t>(top)].resize(m_cols, CellAttr{ ColorSpec{ ColorSpec::DefaultFg }, m_curAttr.bg });
    }
}

void TerminalEmulator::eraseInDisplay(int mode) {
    auto& scr = activeScreen();
    CellAttr clearAttr;
    clearAttr.bg = m_curAttr.bg;
    if (mode == 0) {
        eraseInLine(0);
        for (int r = m_cursorRow + 1; r < m_rows; ++r) {
            scr[static_cast<size_t>(r)] = TermLine{};
            scr[static_cast<size_t>(r)].resize(m_cols, clearAttr);
        }
    } else if (mode == 1) {
        for (int r = 0; r < m_cursorRow; ++r) {
            scr[static_cast<size_t>(r)] = TermLine{};
            scr[static_cast<size_t>(r)].resize(m_cols, clearAttr);
        }
        eraseInLine(1);
    } else if (mode == 2 || mode == 3) {
        if (mode == 3 && !m_altActive)
            m_scrollback.clear();
        for (int r = 0; r < m_rows; ++r) {
            scr[static_cast<size_t>(r)] = TermLine{};
            scr[static_cast<size_t>(r)].resize(m_cols, clearAttr);
        }
    }
}

void TerminalEmulator::eraseInLine(int mode) {
    auto& scr = activeScreen();
    if (m_cursorRow < 0 || m_cursorRow >= m_rows)
        return;
    TermLine& line = scr[static_cast<size_t>(m_cursorRow)];
    CellAttr clearAttr;
    clearAttr.bg = m_curAttr.bg;
    const TermCell blank{ U' ', clearAttr, 1 };
    if (mode == 0) {
        for (int c = m_cursorCol; c < m_cols; ++c)
            line.cells[static_cast<size_t>(c)] = blank;
        line.wrapped = false;
    } else if (mode == 1) {
        for (int c = 0; c <= m_cursorCol && c < m_cols; ++c)
            line.cells[static_cast<size_t>(c)] = blank;
    } else if (mode == 2) {
        std::fill(line.cells.begin(), line.cells.end(), blank);
        line.wrapped = false;
    }
}

void TerminalEmulator::insertLines(int count) {
    if (m_cursorRow < m_scrollTop || m_cursorRow > m_scrollBottom)
        return;
    const int oldTop = m_scrollTop;
    m_scrollTop = m_cursorRow;
    scrollDownInRegion(count);
    m_scrollTop = oldTop;
}

void TerminalEmulator::deleteLines(int count) {
    if (m_cursorRow < m_scrollTop || m_cursorRow > m_scrollBottom)
        return;
    const int oldTop = m_scrollTop;
    m_scrollTop = m_cursorRow;
    scrollUpInRegion(count);
    m_scrollTop = oldTop;
}

void TerminalEmulator::insertChars(int count) {
    auto& scr = activeScreen();
    TermLine& line = scr[static_cast<size_t>(m_cursorRow)];
    count = std::clamp(count, 1, m_cols - m_cursorCol);
    for (int c = m_cols - 1; c >= m_cursorCol + count; --c)
        line.cells[static_cast<size_t>(c)] = line.cells[static_cast<size_t>(c - count)];
    for (int c = m_cursorCol; c < m_cursorCol + count; ++c)
        line.cells[static_cast<size_t>(c)] = TermCell{ U' ', m_curAttr, 1 };
}

void TerminalEmulator::deleteChars(int count) {
    auto& scr = activeScreen();
    TermLine& line = scr[static_cast<size_t>(m_cursorRow)];
    count = std::clamp(count, 1, m_cols - m_cursorCol);
    for (int c = m_cursorCol; c < m_cols - count; ++c)
        line.cells[static_cast<size_t>(c)] = line.cells[static_cast<size_t>(c + count)];
    for (int c = m_cols - count; c < m_cols; ++c)
        line.cells[static_cast<size_t>(c)] = TermCell{ U' ', m_curAttr, 1 };
}

void TerminalEmulator::eraseChars(int count) {
    auto& scr = activeScreen();
    TermLine& line = scr[static_cast<size_t>(m_cursorRow)];
    const int end = std::min(m_cols, m_cursorCol + count);
    for (int c = m_cursorCol; c < end; ++c)
        line.cells[static_cast<size_t>(c)] = TermCell{ U' ', m_curAttr, 1 };
}

const TermLine* TerminalEmulator::lineAtAbsolute(int absLine) const noexcept {
    if (absLine < 0)
        return nullptr;
    const int sb = scrollbackCount();
    if (absLine < sb)
        return &m_scrollback[static_cast<size_t>(absLine)];
    const int row = absLine - sb;
    const auto& scr = activeScreen();
    if (row >= 0 && row < static_cast<int>(scr.size()))
        return &scr[static_cast<size_t>(row)];
    return nullptr;
}

QString TerminalEmulator::hyperlinkAt(int absLine, int col) const {
    const TermLine* line = lineAtAbsolute(absLine);
    if (!line || col < 0 || col >= static_cast<int>(line->cells.size()))
        return {};
    const uint16_t hid = line->cells[static_cast<size_t>(col)].attr.hyperlinkId;
    return hid ? m_hyperlinks.value(hid) : QString();
}

void TerminalEmulator::clearScreenAndScrollback() {
    m_scrollback.clear();
    eraseInDisplay(2);
    m_cursorCol = 0;
    m_cursorRow = 0;
    emit screenUpdated();
}

QString TerminalEmulator::extractText(int startAbsLine, int startCol, int endAbsLine, int endCol) const {
    if (startAbsLine > endAbsLine || (startAbsLine == endAbsLine && startCol > endCol)) {
        std::swap(startAbsLine, endAbsLine);
        std::swap(startCol, endCol);
    }
    QStringList parts;
    for (int r = startAbsLine; r <= endAbsLine; ++r) {
        const TermLine* line = lineAtAbsolute(r);
        if (!line)
            continue;
        const int maxC = static_cast<int>(line->cells.size()) - 1;
        const int c0 = (r == startAbsLine) ? std::clamp(startCol, 0, maxC) : 0;
        const int c1 = (r == endAbsLine) ? std::clamp(endCol, 0, maxC) : maxC;
        QString rowStr;
        int lastNonSpace = -1;
        for (int c = c0; c <= c1; ++c) {
            const TermCell& cell = line->cells[static_cast<size_t>(c)];
            if (cell.width == 0)
                continue;
            if (cell.ch != U' ')
                lastNonSpace = rowStr.size();
            const char32_t code = cell.ch;
            rowStr.append(QString::fromUcs4(&code, 1));
        }
        if (r != endAbsLine && !line->wrapped)
            rowStr.truncate(lastNonSpace + 1);
        else if (r == endAbsLine)
            rowStr.truncate(lastNonSpace + 1);
        parts.append(rowStr);
        if (r < endAbsLine && !line->wrapped)
            parts.last().append(QLatin1Char('\n'));
    }
    return parts.join(QString());
}

QString TerminalEmulator::lineText(int absLine) const {
    const TermLine* l = lineAtAbsolute(absLine);
    return l ? l->toPlainText() : QString();
}

void TerminalEmulator::selectWordAt(int absLine, int col, int& outStartLine, int& outStartCol,
                                    int& outEndLine, int& outEndCol) const {
    outStartLine = absLine;
    outEndLine = absLine;
    outStartCol = col;
    outEndCol = col;
    const TermLine* l = lineAtAbsolute(absLine);
    if (!l || l->cells.empty())
        return;
    auto isWordChar = [](char32_t c) {
        return (c >= U'0' && c <= U'9') || (c >= U'A' && c <= U'Z') ||
               (c >= U'a' && c <= U'z') || c == U'_' || c == U'-' || c == U'.' ||
               c == U'/' || c >= 0x80;
    };
    const int maxC = static_cast<int>(l->cells.size()) - 1;
    col = std::clamp(col, 0, maxC);
    const bool word = isWordChar(l->cells[static_cast<size_t>(col)].ch);
    while (outStartCol > 0 && isWordChar(l->cells[static_cast<size_t>(outStartCol - 1)].ch) == word)
        --outStartCol;
    while (outEndCol < maxC && isWordChar(l->cells[static_cast<size_t>(outEndCol + 1)].ch) == word)
        ++outEndCol;
}

int TerminalEmulator::searchText(const QString& query) {
    m_searchMatches.clear();
    if (query.isEmpty())
        return 0;
    const int tot = totalLines();
    const int qLen = query.size();
    for (int r = 0; r < tot; ++r) {
        const TermLine* line = lineAtAbsolute(r);
        if (!line)
            continue;
        const QString plain = line->toPlainText();
        int from = 0;
        while ((from = plain.indexOf(query, from, Qt::CaseInsensitive)) >= 0) {
            m_searchMatches.append(SearchMatch{ r, from, from + qLen });
            from += std::max(1, qLen);
        }
    }
    return m_searchMatches.size();
}

bool TerminalEmulator::handleKeyPress(int qtKey, Qt::KeyboardModifiers mods, const QString& text) {
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);

    auto modParam = [&]() -> int {
        int m = 1;
        if (shift) m += 1;
        if (alt) m += 2;
        if (ctrl) m += 4;
        return m;
    };

    auto csiKey = [&](char finalChar) {
        const int mp = modParam();
        if (mp > 1)
            writeInput(QStringLiteral("\x1b[1;%1%2").arg(mp).arg(QLatin1Char(finalChar)).toLatin1());
        else if (m_appCursorKeys)
            writeInput(QStringLiteral("\x1bO%1").arg(QLatin1Char(finalChar)).toLatin1());
        else
            writeInput(QStringLiteral("\x1b[%1").arg(QLatin1Char(finalChar)).toLatin1());
    };

    auto tildeKey = [&](int code) {
        const int mp = modParam();
        if (mp > 1)
            writeInput(QStringLiteral("\x1b[%1;%2~").arg(code).arg(mp).toLatin1());
        else
            writeInput(QStringLiteral("\x1b[%1~").arg(code).toLatin1());
    };

    switch (qtKey) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        writeInput(alt ? QByteArrayLiteral("\x1b\r") : QByteArrayLiteral("\r"));
        return true;
    case Qt::Key_Backspace:
        if (ctrl && !alt)
            writeInput(QByteArrayLiteral("\x08"));
        else if (alt)
            writeInput(QByteArrayLiteral("\x1b\x7f"));
        else
            writeInput(QByteArrayLiteral("\x7f"));
        return true;
    case Qt::Key_Tab:
        writeInput(QByteArrayLiteral("\t"));
        return true;
    case Qt::Key_Backtab:
        writeInput(QByteArrayLiteral("\x1b[Z"));
        return true;
    case Qt::Key_Escape:
        writeInput(QByteArrayLiteral("\x1b"));
        return true;
    case Qt::Key_Up: csiKey('A'); return true;
    case Qt::Key_Down: csiKey('B'); return true;
    case Qt::Key_Right: csiKey('C'); return true;
    case Qt::Key_Left: csiKey('D'); return true;
    case Qt::Key_Home: csiKey('H'); return true;
    case Qt::Key_End: csiKey('F'); return true;
    case Qt::Key_Insert: tildeKey(2); return true;
    case Qt::Key_Delete: tildeKey(3); return true;
    case Qt::Key_PageUp: tildeKey(5); return true;
    case Qt::Key_PageDown: tildeKey(6); return true;
    case Qt::Key_F1: writeInput(QByteArrayLiteral("\x1bOP")); return true;
    case Qt::Key_F2: writeInput(QByteArrayLiteral("\x1bOQ")); return true;
    case Qt::Key_F3: writeInput(QByteArrayLiteral("\x1bOR")); return true;
    case Qt::Key_F4: writeInput(QByteArrayLiteral("\x1bOS")); return true;
    case Qt::Key_F5: tildeKey(15); return true;
    case Qt::Key_F6: tildeKey(17); return true;
    case Qt::Key_F7: tildeKey(18); return true;
    case Qt::Key_F8: tildeKey(19); return true;
    case Qt::Key_F9: tildeKey(20); return true;
    case Qt::Key_F10: tildeKey(21); return true;
    case Qt::Key_F11: tildeKey(23); return true;
    case Qt::Key_F12: tildeKey(24); return true;
    default:
        break;
    }

    if (ctrl && qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        const char ch = static_cast<char>(qtKey - Qt::Key_A + 1);
        if (alt)
            writeInput(QByteArray(1, '\x1b') + QByteArray(1, ch));
        else
            writeInput(QByteArray(1, ch));
        return true;
    }
    if (ctrl && qtKey == Qt::Key_BracketLeft) {
        writeInput(QByteArrayLiteral("\x1b"));
        return true;
    }
    if (ctrl && qtKey == Qt::Key_Backslash) {
        writeInput(QByteArrayLiteral("\x1c"));
        return true;
    }
    if (ctrl && qtKey == Qt::Key_BracketRight) {
        writeInput(QByteArrayLiteral("\x1d"));
        return true;
    }
    if (ctrl && qtKey == Qt::Key_Space) {
        writeInput(QByteArray(1, '\0'));
        return true;
    }

    if (!text.isEmpty()) {
        QByteArray utf8 = text.toUtf8();
        if (alt)
            utf8.prepend('\x1b');
        writeInput(utf8);
        return true;
    }
    return false;
}

bool TerminalEmulator::handleMouseEvent(int type, int button, int col, int row, Qt::KeyboardModifiers mods) {
    if (m_mouseMode == 0)
        return false;
    if (type == 2 && m_mouseMode < 1002)
        return false;
    col = std::clamp(col + 1, 1, 999);
    row = std::clamp(row + 1, 1, 999);

    int cb = button;
    if (type == 3) cb = 64;
    else if (type == 4) cb = 65;
    else if (type == 2) cb += 32;
    if (mods.testFlag(Qt::ShiftModifier)) cb += 4;
    if (mods.testFlag(Qt::AltModifier)) cb += 8;
    if (mods.testFlag(Qt::ControlModifier)) cb += 16;

    if (m_sgrMouse) {
        const char endCh = (type == 1) ? 'm' : 'M';
        writeInput(QStringLiteral("\x1b[<%1;%2;%3%4").arg(cb).arg(col).arg(row).arg(QLatin1Char(endCh)).toLatin1());
    } else if (col <= 223 && row <= 223) {
        if (type == 1)
            cb = 3;
        QByteArray seq("\x1b[M", 3);
        seq.append(static_cast<char>(32 + cb));
        seq.append(static_cast<char>(32 + col));
        seq.append(static_cast<char>(32 + row));
        writeInput(seq);
    }
    return true;
}

} // namespace nest::terminal
