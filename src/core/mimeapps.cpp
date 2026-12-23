#include "mimeapps.hpp"

#include <qdesktopservices.h>
#include <qdir.h>
#include <qdiriterator.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qmimedatabase.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qset.h>
#include <qsettings.h>
#include <qstandardpaths.h>
#include <qurl.h>

#include <algorithm>

#include "appcontroller.hpp"
#include "i18n.hpp"
#include "pluginmanager.hpp"

namespace nest::core {

namespace {

struct DesktopApp {
    QString id;
    QString name;
    QString nameRu;
    QString genericName;
    QString genericNameRu;
    QString comment;
    QString commentRu;
    QString icon;
    QString exec;
    QString workPath;
    QString type;
    QString url;
    QStringList mimeTypes;
    QStringList categories;
    bool noDisplay = false;
    bool terminal = false;
};

DesktopApp parseDesktopFile(const QString& filePath, const QString& id) {
    DesktopApp app;
    app.id = id;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return app;

    bool inDesktopEntry = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            inDesktopEntry = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inDesktopEntry)
            continue;

        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed();
        const QString val = line.mid(eq + 1).trimmed();

        if (key == QLatin1String("Name") && app.name.isEmpty())
            app.name = val;
        else if (key == QLatin1String("Name[ru]") && app.nameRu.isEmpty())
            app.nameRu = val;
        else if (key == QLatin1String("GenericName") && app.genericName.isEmpty())
            app.genericName = val;
        else if (key == QLatin1String("GenericName[ru]") && app.genericNameRu.isEmpty())
            app.genericNameRu = val;
        else if (key == QLatin1String("Comment") && app.comment.isEmpty())
            app.comment = val;
        else if (key == QLatin1String("Comment[ru]") && app.commentRu.isEmpty())
            app.commentRu = val;
        else if (key == QLatin1String("Icon") && app.icon.isEmpty())
            app.icon = val;
        else if (key == QLatin1String("Exec") && app.exec.isEmpty())
            app.exec = val;
        else if (key == QLatin1String("Path") && app.workPath.isEmpty())
            app.workPath = val;
        else if (key == QLatin1String("Type") && app.type.isEmpty())
            app.type = val;
        else if (key == QLatin1String("URL") && app.url.isEmpty())
            app.url = val;
        else if (key == QLatin1String("MimeType"))
            app.mimeTypes = val.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        else if (key == QLatin1String("Categories"))
            app.categories = val.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        else if (key == QLatin1String("NoDisplay"))
            app.noDisplay = (val.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0);
        else if (key == QLatin1String("Hidden") && val.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0)
            app.noDisplay = true;
        else if (key == QLatin1String("Terminal"))
            app.terminal = (val.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0);
    }
    return app;
}

QList<DesktopApp> scanDesktopApps(bool includeNoDisplay = false) {
    QList<DesktopApp> apps;
    QSet<QString> seenIds;
    const QStringList dataDirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString& baseDir : dataDirs) {
        if (!QFileInfo::exists(baseDir))
            continue;
        QDirIterator it(baseDir, { QStringLiteral("*.desktop") }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString fp = it.next();
            QString rel = QDir(baseDir).relativeFilePath(fp);
            rel.replace(QLatin1Char('/'), QLatin1Char('-'));
            if (seenIds.contains(rel))
                continue;
            seenIds.insert(rel);

            DesktopApp app = parseDesktopFile(fp, rel);
            if ((includeNoDisplay || !app.noDisplay) && !app.name.isEmpty() && !app.exec.isEmpty())
                apps.append(std::move(app));
        }
    }
    return apps;
}

QStringList splitCommandLine(const QString& cmd) {
    QStringList args;
    QString current;
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;

    for (QChar ch : cmd) {
        if (escaped) {
            current += ch;
            escaped = false;
            continue;
        }
        if (ch == QLatin1Char('\\') && !inSingle) {
            escaped = true;
            continue;
        }
        if (ch == QLatin1Char('\'') && !inDouble) {
            inSingle = !inSingle;
            continue;
        }
        if (ch == QLatin1Char('"') && !inSingle) {
            inDouble = !inDouble;
            continue;
        }
        if (ch.isSpace() && !inSingle && !inDouble) {
            if (!current.isEmpty()) {
                args.append(current);
                current.clear();
            }
            continue;
        }
        current += ch;
    }
    if (!current.isEmpty())
        args.append(current);
    return args;
}

enum class LinuxExecKind {
    None = 0,
    Desktop,
    Binary,
    Script,
};

QByteArray readFileHead(const QString& path, qint64 maxBytes = 8) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.read(maxBytes);
}

LinuxExecKind classifyLinuxExecutable(const QFileInfo& fi, const QString& mime) {
    if (!fi.exists() || fi.isDir())
        return LinuxExecKind::None;
    const QString absPath = fi.absoluteFilePath();
    const QString nameLow = fi.fileName().toLower();
    const QString ext = fi.suffix().toLower();

    if (ext == QLatin1String("desktop") || mime == QLatin1String("application/x-desktop"))
        return LinuxExecKind::Desktop;
    if (ext == QLatin1String("appimage") || mime == QLatin1String("application/x-iso9660-appimage") ||
        mime == QLatin1String("application/vnd.appimage")) {
        return LinuxExecKind::Binary;
    }

    static const QSet<QString> kScriptExts = {
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("ksh"), QStringLiteral("fish"), QStringLiteral("run"),
    };
    if (kScriptExts.contains(ext) || mime == QLatin1String("application/x-shellscript") ||
        mime == QLatin1String("application/x-sh") || mime == QLatin1String("text/x-shellscript")) {
        return LinuxExecKind::Script;
    }

    const QByteArray head = readFileHead(absPath, 4);
    const bool isElf = (head.size() >= 4 && head.at(0) == '\x7f' && head.at(1) == 'E' &&
                        head.at(2) == 'L' && head.at(3) == 'F');
    if (isElf) {
        if (mime == QLatin1String("application/x-executable") ||
            mime == QLatin1String("application/x-pie-executable") ||
            (mime == QLatin1String("application/x-sharedlib") && !nameLow.contains(QLatin1String(".so"))) ||
            ext == QLatin1String("bin") || (ext.isEmpty() && fi.isExecutable())) {
            return LinuxExecKind::Binary;
        }
    }

    if (ext.isEmpty() && fi.isExecutable() && head.startsWith("#!"))
        return LinuxExecKind::Script;

    return LinuxExecKind::None;
}

QString resolveTerminalCandidate(const QString& rawCandidate) {
    const QString trimmed = rawCandidate.trimmed();
    if (trimmed.isEmpty())
        return {};
    const QStringList tokens = splitCommandLine(trimmed);
    const QString first = tokens.isEmpty() ? trimmed : tokens.first();
    if (first.isEmpty())
        return {};
    if (first.endsWith(QLatin1String(".desktop"), Qt::CaseInsensitive)) {
        const QStringList appDirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
        for (const QString& dir : appDirs) {
            const QString dp = dir + QLatin1Char('/') + first;
            if (!QFileInfo::exists(dp))
                continue;
            const DesktopApp app = parseDesktopFile(dp, first);
            const QStringList execTokens = splitCommandLine(app.exec);
            if (!execTokens.isEmpty()) {
                const QString resolved = resolveTerminalCandidate(execTokens.first());
                if (!resolved.isEmpty())
                    return resolved;
            }
        }
        return {};
    }
    const QFileInfo fi(first);
    if (fi.isAbsolute())
        return (fi.exists() && fi.isExecutable()) ? fi.absoluteFilePath() : QString();
    return QStandardPaths::findExecutable(first);
}

QString detectHyprCaelestiaTerminal() {
    QString cfgHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");

    const QString varsLua = cfgHome + QStringLiteral("/hypr/variables.lua");
    if (QFileInfo::exists(varsLua)) {
        QFile f(varsLua);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString content = QString::fromUtf8(f.read(65536));
            static const QRegularExpression reLua(QStringLiteral(R"((?:^|[\s,{])terminal\s*=\s*["']([^"']+)["'])"));
            const QRegularExpressionMatch m = reLua.match(content);
            if (m.hasMatch()) {
                const QString exe = resolveTerminalCandidate(m.captured(1));
                if (!exe.isEmpty())
                    return exe;
            }
        }
    }

    QStringList hyprFiles;
    hyprFiles.append(cfgHome + QStringLiteral("/hypr/hyprland.conf"));
    for (const QString& sub : { QStringLiteral("/hypr/hyprland"), QStringLiteral("/hypr/config") }) {
        const QDir d(cfgHome + sub);
        if (d.exists()) {
            const QStringList entries = d.entryList({ QStringLiteral("*.conf") }, QDir::Files, QDir::Name);
            for (const QString& name : entries)
                hyprFiles.append(d.filePath(name));
        }
    }
    static const QRegularExpression reHyprTerm(QStringLiteral(R"(^\s*\$terminal\s*=\s*(.+)$)"));
    for (const QString& hf : std::as_const(hyprFiles)) {
        QFile f(hf);
        if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            const QRegularExpressionMatch m = reHyprTerm.match(line);
            if (m.hasMatch()) {
                QString val = m.captured(1).section(QLatin1Char('#'), 0, 0).trimmed();
                if ((val.startsWith(QLatin1Char('"')) && val.endsWith(QLatin1Char('"'))) ||
                    (val.startsWith(QLatin1Char('\'')) && val.endsWith(QLatin1Char('\'')))) {
                    val = val.mid(1, val.size() - 2);
                }
                const QString exe = resolveTerminalCandidate(val);
                if (!exe.isEmpty())
                    return exe;
            }
        }
    }

    const QString caelestiaShell = cfgHome + QStringLiteral("/caelestia/shell.json");
    if (QFileInfo::exists(caelestiaShell)) {
        QFile f(caelestiaShell);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject()) {
                const QJsonObject root = doc.object();
                const QStringList candidates = {
                    root.value(QStringLiteral("apps")).toObject().value(QStringLiteral("terminal")).toString(),
                    root.value(QStringLiteral("general")).toObject().value(QStringLiteral("apps")).toObject().value(QStringLiteral("terminal")).toString(),
                    root.value(QStringLiteral("terminal")).toString(),
                };
                for (const QString& c : candidates) {
                    const QString exe = resolveTerminalCandidate(c);
                    if (!exe.isEmpty())
                        return exe;
                }
            }
        }
    }
    return {};
}

QString detectXdgTerminalsList() {
    QString cfgHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");

    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP")
        .split(QLatin1Char(':'), Qt::SkipEmptyParts);

    QStringList listPaths;
    for (const QString& de : desktops) {
        const QString lowDe = de.trimmed().toLower();
        if (!lowDe.isEmpty())
            listPaths.append(cfgHome + QLatin1Char('/') + lowDe + QStringLiteral("-xdg-terminals.list"));
    }
    listPaths.append(cfgHome + QStringLiteral("/xdg-terminals.list"));
    for (const QString& de : desktops) {
        const QString lowDe = de.trimmed().toLower();
        if (!lowDe.isEmpty())
            listPaths.append(QStringLiteral("/etc/xdg/") + lowDe + QStringLiteral("-xdg-terminals.list"));
    }
    listPaths.append(QStringLiteral("/etc/xdg/xdg-terminals.list"));
    listPaths.append(QStringLiteral("/usr/share/xdg-terminals/xdg-terminals.list"));

    for (const QString& lp : std::as_const(listPaths)) {
        QFile f(lp);
        if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            const QString exe = resolveTerminalCandidate(line);
            if (!exe.isEmpty())
                return exe;
        }
    }
    return {};
}

QString findPreferredTerminal() {
    // 1. xdg-terminal-exec
    const QString xte = QStandardPaths::findExecutable(QStringLiteral("xdg-terminal-exec"));
    if (!xte.isEmpty())
        return xte;

    // 2. $TERMINAL
    const QString envTerm = resolveTerminalCandidate(qEnvironmentVariable("TERMINAL"));
    if (!envTerm.isEmpty())
        return envTerm;

    // 3. Caelestia / Hyprland configs
    const QString hyprTerm = detectHyprCaelestiaTerminal();
    if (!hyprTerm.isEmpty())
        return hyprTerm;

    // 4. xdg-terminals.list
    const QString xdgListTerm = detectXdgTerminalsList();
    if (!xdgListTerm.isEmpty())
        return xdgListTerm;

    // 5. KDE kdeglobals
    QString cfgHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");
    const QString kdeGlobals = cfgHome + QStringLiteral("/kdeglobals");
    if (QFileInfo::exists(kdeGlobals)) {
        QSettings kde(kdeGlobals, QSettings::IniFormat);
        const QString kdeTerm = resolveTerminalCandidate(kde.value(QStringLiteral("General/TerminalApplication")).toString());
        if (!kdeTerm.isEmpty())
            return kdeTerm;
    }

    // 6. GNOME gsettings
    const QString gsettings = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
    if (!gsettings.isEmpty()) {
        QProcess proc;
        proc.start(gsettings, { QStringLiteral("get"), QStringLiteral("org.gnome.desktop.default-applications.terminal"),
                                QStringLiteral("exec") });
        if (proc.waitForFinished(400) && proc.exitCode() == 0) {
            QString val = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            if ((val.startsWith(QLatin1Char('\'')) && val.endsWith(QLatin1Char('\''))) ||
                (val.startsWith(QLatin1Char('"')) && val.endsWith(QLatin1Char('"')))) {
                val = val.mid(1, val.size() - 2);
            }
            const QString gTerm = resolveTerminalCandidate(val);
            if (!gTerm.isEmpty())
                return gTerm;
        }
    }

    // 7. Generic fallback list without hardcoding kitty first
    static const QStringList kFallbacks = {
        QStringLiteral("foot"),
        QStringLiteral("alacritty"),
        QStringLiteral("ghostty"),
        QStringLiteral("wezterm"),
        QStringLiteral("konsole"),
        QStringLiteral("gnome-terminal"),
        QStringLiteral("kgx"),
        QStringLiteral("ptyxis"),
        QStringLiteral("xfce4-terminal"),
        QStringLiteral("kitty"),
        QStringLiteral("mate-terminal"),
        QStringLiteral("lxterminal"),
        QStringLiteral("qterminal"),
        QStringLiteral("tilix"),
        QStringLiteral("terminator"),
        QStringLiteral("urxvt"),
        QStringLiteral("st"),
        QStringLiteral("xterm"),
    };
    for (const QString& term : kFallbacks) {
        const QString exe = QStandardPaths::findExecutable(term);
        if (!exe.isEmpty())
            return exe;
    }
    return {};
}

QString resolveConfiguredTerminalExe() {
    const QString configured = AppController::instance()->terminalApp().trimmed();
    if (!configured.isEmpty() && configured != QLatin1String("auto") && configured != QLatin1String("nest")) {
        const QString resolved = resolveTerminalCandidate(configured);
        if (!resolved.isEmpty())
            return resolved;
    }
    return findPreferredTerminal();
}

bool launchDesktopTerminalById(const QString& desktopId, const QString& workDir) {
    if (!desktopId.endsWith(QLatin1String(".desktop"), Qt::CaseInsensitive))
        return false;
    const QStringList appDirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString& dir : appDirs) {
        const QString dp = dir + QLatin1Char('/') + desktopId;
        if (!QFileInfo::exists(dp))
            continue;
        const DesktopApp app = parseDesktopFile(dp, desktopId);
        QStringList tokens = splitCommandLine(app.exec);
        QStringList clean;
        for (const QString& t : tokens) {
            if (!t.startsWith(QLatin1Char('%')))
                clean.append(t);
        }
        if (clean.isEmpty())
            continue;
        const QString prog = clean.takeFirst();
        if (QFileInfo(prog).baseName().toLower() == QLatin1String("flatpak")) {
            return QProcess::startDetached(prog, clean, workDir);
        }
        break;
    }
    return false;
}

bool launchCommandInTerminal(const QString& termExe, const QStringList& cmd, const QString& workDir) {
    if (termExe.isEmpty() || cmd.isEmpty())
        return false;
    QStringList tArgs;
    const QString base = QFileInfo(termExe).baseName().toLower();
    if (base == QLatin1String("xdg-terminal-exec")) {
        tArgs << QStringLiteral("--dir=") + workDir << QStringLiteral("--");
    } else if (base == QLatin1String("wezterm")) {
        tArgs << QStringLiteral("start") << QStringLiteral("--cwd") << workDir << QStringLiteral("--");
    } else if (base == QLatin1String("gnome-terminal") || base == QLatin1String("mate-terminal") ||
               base == QLatin1String("kgx")) {
        tArgs << QStringLiteral("--working-directory=") + workDir << QStringLiteral("--");
    } else if (base == QLatin1String("ptyxis")) {
        tArgs << QStringLiteral("--working-directory") << workDir << QStringLiteral("--");
    } else if (base == QLatin1String("xfce4-terminal")) {
        tArgs << QStringLiteral("--working-directory=") + workDir << QStringLiteral("-x");
    } else if (base == QLatin1String("konsole")) {
        tArgs << QStringLiteral("--workdir") << workDir << QStringLiteral("-e");
    } else if (base == QLatin1String("kitty")) {
        tArgs << QStringLiteral("--directory") << workDir;
    } else if (base == QLatin1String("alacritty")) {
        tArgs << QStringLiteral("--working-directory") << workDir << QStringLiteral("-e");
    } else if (base == QLatin1String("foot") || base == QLatin1String("footclient")) {
        tArgs << QStringLiteral("--working-directory=") + workDir;
    } else if (base == QLatin1String("ghostty")) {
        tArgs << QStringLiteral("--working-directory=") + workDir << QStringLiteral("-e");
    } else {
        tArgs << QStringLiteral("-e");
    }
    tArgs.append(cmd);
    return QProcess::startDetached(termExe, tArgs, workDir);
}

bool isOwnNestDesktopId(const QString& id) {
    return id.compare(QLatin1String("dev.nest.FileManager.desktop"), Qt::CaseInsensitive) == 0 ||
           id.compare(QLatin1String("dev.nest.FileManager"), Qt::CaseInsensitive) == 0 ||
           id.compare(QLatin1String("nest.desktop"), Qt::CaseInsensitive) == 0;
}

} // namespace

MimeApps::MimeApps(QObject* parent)
    : QObject(parent) {}

QString MimeApps::mimeTypeForPath(const QString& path) const {
    if (path.isEmpty())
        return {};
    QMimeDatabase db;
    return db.mimeTypeForFile(path, QMimeDatabase::MatchDefault).name();
}

QString MimeApps::defaultAppForPath(const QString& path) const {
    const QString mime = mimeTypeForPath(path);
    if (mime.isEmpty())
        return {};
    const QString overrideId = AppController::instance()->mimeDefaultOverride(mime);
    if (!overrideId.isEmpty())
        return overrideId;
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (xdgMime.isEmpty())
        return {};
    QProcess proc;
    proc.start(xdgMime, { QStringLiteral("query"), QStringLiteral("default"), mime });
    if (proc.waitForFinished(500))
        return QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    return {};
}

bool MimeApps::hasExternalDefaultAppForPath(const QString& path) const {
    const QString defId = defaultAppForPath(path).trimmed();
    if (defId.isEmpty())
        return false;
    if (defId == QLatin1String("__nest_builtin__") ||
        defId.startsWith(QLatin1String("__nest_plugin__:")) ||
        isOwnNestDesktopId(defId)) {
        return false;
    }
    return true;
}

bool MimeApps::setDefaultApp(const QString& path, const QString& desktopId) {
    const QString mime = mimeTypeForPath(path);
    if (mime.isEmpty() || desktopId.isEmpty())
        return false;
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (xdgMime.isEmpty())
        return false;
    QProcess proc;
    proc.start(xdgMime, { QStringLiteral("default"), desktopId, mime });
    return proc.waitForFinished(1000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

bool MimeApps::openFile(const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists()) {
        emit errorMessage(QStringLiteral("File does not exist: %1").arg(path));
        return false;
    }

    const QString absPath = fi.absoluteFilePath();
    const QString mime = mimeTypeForPath(absPath);

    const LinuxExecKind execKind = classifyLinuxExecutable(fi, mime);
    if (execKind == LinuxExecKind::Desktop)
        return launchExecutable(absPath, false);
    if (execKind != LinuxExecKind::None) {
        if (fi.isExecutable())
            return launchExecutable(absPath, false);
        emit executablePermissionRequired(absPath);
        return false;
    }

    const QString overrideId = AppController::instance()->mimeDefaultOverride(mime);
    if (!overrideId.isEmpty() && overrideId != QLatin1String("__nest_builtin__") &&
        !overrideId.startsWith(QLatin1String("__nest_plugin__:")) &&
        !isOwnNestDesktopId(overrideId)) {
        const QList<DesktopApp> all = scanDesktopApps(true);
        for (const DesktopApp& app : all) {
            if (app.id == overrideId)
                return openWith(overrideId, { absPath });
        }
    }

    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (!xdgMime.isEmpty()) {
        QString defaultId;
        if (!mime.isEmpty()) {
            QProcess proc;
            proc.start(xdgMime, { QStringLiteral("query"), QStringLiteral("default"), mime });
            if (proc.waitForFinished(500))
                defaultId = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        }

        if (!defaultId.isEmpty() && !isOwnNestDesktopId(defaultId)) {
            const QList<DesktopApp> all = scanDesktopApps(true);
            for (const DesktopApp& app : all) {
                if (app.id == defaultId)
                    return openWith(defaultId, { absPath });
            }
        }

        emit noDefaultAppForFile(absPath);
        return false;
    }

    if (QDesktopServices::openUrl(QUrl::fromLocalFile(absPath)))
        return true;

    emit noDefaultAppForFile(absPath);
    return false;
}

bool MimeApps::launchExecutable(const QString& path, bool makeExecutableFirst) {
    QFileInfo fi(path);
    if (!fi.exists() || fi.isDir()) {
        emit errorMessage(QStringLiteral("File does not exist: %1").arg(path));
        return false;
    }

    const QString absPath = fi.absoluteFilePath();
    const QString mime = mimeTypeForPath(absPath);
    const LinuxExecKind execKind = classifyLinuxExecutable(fi, mime);

    if (execKind == LinuxExecKind::Desktop) {
        const DesktopApp dapp = parseDesktopFile(absPath, fi.fileName());
        if (dapp.type.compare(QLatin1String("Link"), Qt::CaseInsensitive) == 0 && !dapp.url.isEmpty())
            return QDesktopServices::openUrl(QUrl(dapp.url));
        const QStringList tokens = splitCommandLine(dapp.exec);
        if (tokens.isEmpty()) {
            emit errorMessage(QStringLiteral("Invalid desktop entry: %1").arg(fi.fileName()));
            return false;
        }
        QStringList cleanCmd;
        for (const QString& tok : tokens) {
            if (tok == QLatin1String("%f") || tok == QLatin1String("%F") || tok == QLatin1String("%u") ||
                tok == QLatin1String("%U") || tok == QLatin1String("%i") || tok == QLatin1String("%c") ||
                tok == QLatin1String("%k") || tok.startsWith(QLatin1Char('%'))) {
                continue;
            }
            cleanCmd.append(tok);
        }
        if (cleanCmd.isEmpty())
            return false;
        const QString workDir = (!dapp.workPath.isEmpty() && QFileInfo::exists(dapp.workPath))
            ? dapp.workPath
            : fi.absolutePath();
        if (dapp.terminal) {
            const QString termExe = resolveConfiguredTerminalExe();
            if (!termExe.isEmpty() && launchCommandInTerminal(termExe, cleanCmd, workDir))
                return true;
        }
        const QString prog = cleanCmd.takeFirst();
        if (!QProcess::startDetached(prog, cleanCmd, workDir)) {
            emit errorMessage(QStringLiteral("Failed to launch %1").arg(fi.fileName()));
            return false;
        }
        return true;
    }

    if (makeExecutableFirst && !fi.isExecutable()) {
        QFile::setPermissions(absPath, fi.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        fi.refresh();
    }

    const QString workDir = fi.absolutePath();
    const QByteArray head = readFileHead(absPath, 4);
    const bool hasShebang = head.startsWith("#!");
    const bool isElf = (head.size() >= 4 && head.at(0) == '\x7f' && head.at(1) == 'E' &&
                        head.at(2) == 'L' && head.at(3) == 'F');
    const QString ext = fi.suffix().toLower();

    if (execKind == LinuxExecKind::Script) {
        QString interp;
        if (!hasShebang) {
            if (ext == QLatin1String("bash"))
                interp = QStandardPaths::findExecutable(QStringLiteral("bash"));
            else if (ext == QLatin1String("zsh"))
                interp = QStandardPaths::findExecutable(QStringLiteral("zsh"));
            else if (ext == QLatin1String("fish"))
                interp = QStandardPaths::findExecutable(QStringLiteral("fish"));
            else if (ext == QLatin1String("ksh"))
                interp = QStandardPaths::findExecutable(QStringLiteral("ksh"));
            if (interp.isEmpty())
                interp = QStringLiteral("/bin/sh");
        }
        const QString termExe = resolveConfiguredTerminalExe();
        if (!termExe.isEmpty()) {
            const QStringList wrapperCmd = {
                QStringLiteral("/bin/sh"),
                QStringLiteral("-c"),
                QStringLiteral("if [ -n \"$1\" ]; then \"$1\" \"$2\"; else \"$2\"; fi; rc=$?; printf \"\\n[Exit code: %d — press Enter to close]\" \"$rc\"; read -r _ || true"),
                QStringLiteral("nest-run"),
                interp,
                absPath
            };
            if (launchCommandInTerminal(termExe, wrapperCmd, workDir))
                return true;
        }
        if (!interp.isEmpty()) {
            if (QProcess::startDetached(interp, { absPath }, workDir))
                return true;
        } else if (QProcess::startDetached(absPath, {}, workDir)) {
            return true;
        }
    }

    if (ext == QLatin1String("appimage") || isElf || hasShebang) {
        if (QProcess::startDetached(absPath, {}, workDir))
            return true;
    }

    if (QProcess::startDetached(absPath, {}, workDir))
        return true;

    emit errorMessage(QStringLiteral("Failed to launch %1").arg(fi.fileName()));
    return false;
}

QVariantList MimeApps::appsForPath(const QString& path) const {
    QMimeDatabase db;
    const QMimeType mt = db.mimeTypeForFile(path, QMimeDatabase::MatchDefault);
    QSet<QString> matchMimes;
    matchMimes.insert(mt.name());
    for (const QString& parent : mt.allAncestors())
        matchMimes.insert(parent);

    QString systemDefaultId;
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (!xdgMime.isEmpty()) {
        QProcess proc;
        proc.start(xdgMime, { QStringLiteral("query"), QStringLiteral("default"), mt.name() });
        if (proc.waitForFinished(500))
            systemDefaultId = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    }

    const QString overrideId = AppController::instance()->mimeDefaultOverride(mt.name());
    const bool isVisual = AppController::isVisualMediaFile(path);
    const bool isAudio = AppController::isAudioMediaFile(path);
    const bool isText = AppController::isTextFile(path);
    const bool isAutoText = AppController::isAutoInAppTextFile(path);
    const bool canOpenInNest = isVisual || isAudio || isText;
    const QVariantList pluginViewers = PluginManager::instance()->viewersForPath(path);
    const QVariantMap overridePluginViewer = PluginManager::instance()->matchViewerForPath(path, true);
    const bool hasPluginOverride = !overridePluginViewer.isEmpty();

    const auto isOwnDesktopId = [](const QString& id) {
        return id.compare(QLatin1String("dev.nest.FileManager.desktop"), Qt::CaseInsensitive) == 0 ||
               id.compare(QLatin1String("dev.nest.FileManager"), Qt::CaseInsensitive) == 0 ||
               id.compare(QLatin1String("nest.desktop"), Qt::CaseInsensitive) == 0;
    };

    bool builtinIsDefault = false;
    QString defaultPluginKey;
    QString effectiveExtDefault = systemDefaultId;
    if (!overrideId.isEmpty()) {
        if (overrideId == QLatin1String("__nest_builtin__")) {
            builtinIsDefault = canOpenInNest;
            effectiveExtDefault.clear();
        } else if (overrideId.startsWith(QLatin1String("__nest_plugin__:"))) {
            defaultPluginKey = overrideId.mid(QStringLiteral("__nest_plugin__:").size());
            effectiveExtDefault.clear();
        } else {
            effectiveExtDefault = overrideId;
        }
    } else if (isOwnDesktopId(systemDefaultId)) {
        if (hasPluginOverride)
            defaultPluginKey = overridePluginViewer.value(QStringLiteral("key")).toString();
        else
            builtinIsDefault = canOpenInNest;
        effectiveExtDefault.clear();
    } else if (systemDefaultId.isEmpty() && (hasPluginOverride || isVisual || isAudio || isAutoText || !pluginViewers.isEmpty())) {
        if (hasPluginOverride || !canOpenInNest)
            defaultPluginKey = pluginViewers.first().toMap().value(QStringLiteral("key")).toString();
        else
            builtinIsDefault = true;
    }

    const QList<DesktopApp> all = scanDesktopApps();
    QList<DesktopApp> matched;
    QList<DesktopApp> others;

    for (const DesktopApp& app : all) {
        if (isOwnDesktopId(app.id))
            continue;
        bool hits = false;
        for (const QString& appMime : app.mimeTypes) {
            if (matchMimes.contains(appMime)) {
                hits = true;
                break;
            }
        }
        if (hits)
            matched.append(app);
        else if (!app.mimeTypes.isEmpty())
            others.append(app);
    }

    auto sorter = [&](const DesktopApp& a, const DesktopApp& b) {
        const bool aDef = (a.id == effectiveExtDefault);
        const bool bDef = (b.id == effectiveExtDefault);
        if (aDef != bDef)
            return aDef;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    };
    std::sort(matched.begin(), matched.end(), sorter);
    std::sort(others.begin(), others.end(), sorter);

    const auto* t = I18n::instance();
    const bool ru = t->isRussian();
    QVariantList out;

    for (const QVariant& pvv : pluginViewers) {
        const QVariantMap pv = pvv.toMap();
        const QString key = pv.value(QStringLiteral("key")).toString();
        const QString name = pv.value(QStringLiteral("name")).toString();
        const QString desc = pv.value(QStringLiteral("description")).toString();
        const QString iconSrc = pv.value(QStringLiteral("iconSource")).toString();
        out.append(QVariantMap{
            { QStringLiteral("id"), QStringLiteral("__nest_plugin__:") + key },
            { QStringLiteral("name"), name + QStringLiteral(" (nest)") },
            { QStringLiteral("description"), desc },
            { QStringLiteral("icon"), QStringLiteral("dev.nest.FileManager") },
            { QStringLiteral("iconSource"), iconSrc },
            { QStringLiteral("exec"), QString() },
            { QStringLiteral("isBuiltin"), false },
            { QStringLiteral("isPluginViewer"), true },
            { QStringLiteral("pluginViewerKey"), key },
            { QStringLiteral("isDefault"), !builtinIsDefault && key == defaultPluginKey },
            { QStringLiteral("recommended"), true },
        });
    }

    if (canOpenInNest) {
        QString descKey = QStringLiteral("open_in_nest_text_desc");
        if (isVisual)
            descKey = QStringLiteral("open_in_nest_media_desc");
        else if (isAudio)
            descKey = QStringLiteral("open_in_nest_audio_desc");

        out.append(QVariantMap{
            { QStringLiteral("id"), QStringLiteral("__nest_builtin__") },
            { QStringLiteral("name"), t->tr(QStringLiteral("open_in_nest")) },
            { QStringLiteral("description"), t->tr(descKey) },
            { QStringLiteral("icon"), QStringLiteral("dev.nest.FileManager") },
            { QStringLiteral("exec"), QString() },
            { QStringLiteral("isBuiltin"), true },
            { QStringLiteral("isPluginViewer"), false },
            { QStringLiteral("isDefault"), builtinIsDefault },
            { QStringLiteral("recommended"), true },
        });
    }

    auto appendApp = [&](const DesktopApp& app, bool recommended) {
        const QString dispName = (ru && !app.nameRu.isEmpty()) ? app.nameRu : app.name;
        QString desc;
        if (ru && !app.genericNameRu.isEmpty())
            desc = app.genericNameRu;
        else if (!app.genericName.isEmpty())
            desc = app.genericName;
        else if (ru && !app.commentRu.isEmpty())
            desc = app.commentRu;
        else
            desc = app.comment;
        if (desc.compare(dispName, Qt::CaseInsensitive) == 0)
            desc.clear();

        out.append(QVariantMap{
            { QStringLiteral("id"), app.id },
            { QStringLiteral("name"), dispName },
            { QStringLiteral("description"), desc },
            { QStringLiteral("icon"), app.icon.isEmpty() ? QStringLiteral("application-x-executable") : app.icon },
            { QStringLiteral("exec"), app.exec },
            { QStringLiteral("isBuiltin"), false },
            { QStringLiteral("isPluginViewer"), false },
            { QStringLiteral("isDefault"), !builtinIsDefault && defaultPluginKey.isEmpty() && app.id == effectiveExtDefault },
            { QStringLiteral("recommended"), recommended },
        });
    };

    for (const DesktopApp& app : matched)
        appendApp(app, true);
    for (const DesktopApp& app : others)
        appendApp(app, false);

    return out;
}

bool MimeApps::openWith(const QString& desktopId, const QStringList& paths) {
    if (desktopId.isEmpty() || paths.isEmpty())
        return false;

    const QList<DesktopApp> all = scanDesktopApps(true);
    DesktopApp target;
    bool found = false;
    for (const DesktopApp& app : all) {
        if (app.id == desktopId) {
            target = app;
            found = true;
            break;
        }
    }
    if (!found) {
        emit errorMessage(QStringLiteral("Application not found: %1").arg(desktopId));
        return false;
    }

    const QStringList tokens = splitCommandLine(target.exec);
    if (tokens.isEmpty())
        return false;

    const QString program = tokens.first();
    QStringList args;
    bool insertedPaths = false;

    for (int i = 1; i < tokens.size(); ++i) {
        const QString& tok = tokens.at(i);
        if (tok == QLatin1String("%f") || tok == QLatin1String("%F")) {
            args.append(paths);
            insertedPaths = true;
        } else if (tok == QLatin1String("%u") || tok == QLatin1String("%U")) {
            for (const QString& p : paths)
                args.append(QUrl::fromLocalFile(p).toString());
            insertedPaths = true;
        } else if (tok == QLatin1String("%i") || tok == QLatin1String("%c") || tok == QLatin1String("%k") ||
                   tok.startsWith(QLatin1Char('%'))) {
            // Strip desktop entry field codes not holding file paths
        } else {
            args.append(tok);
        }
    }

    if (!insertedPaths)
        args.append(paths);

    const QString workDir = QFileInfo(paths.first()).absolutePath();
    if (!QProcess::startDetached(program, args, workDir)) {
        emit errorMessage(QStringLiteral("Failed to launch %1").arg(target.name));
        return false;
    }
    return true;
}

bool MimeApps::openTerminal(const QString& dirPath) {
    const QString workDir = QFileInfo(dirPath).isDir() ? dirPath : QDir::homePath();
    const QString configured = AppController::instance()->terminalApp().trimmed();
    if (!configured.isEmpty() && configured != QLatin1String("auto") && configured != QLatin1String("nest")) {
        if (launchDesktopTerminalById(configured, workDir))
            return true;
    }
    const QString exe = resolveConfiguredTerminalExe();
    if (exe.isEmpty()) {
        emit errorMessage(QStringLiteral("No terminal emulator found on PATH"));
        return false;
    }

    const QString base = QFileInfo(exe).baseName().toLower();
    QStringList args;
    if (base == QLatin1String("xdg-terminal-exec"))
        args << (QStringLiteral("--dir=") + workDir);
    else if (base == QLatin1String("wezterm"))
        args << QStringLiteral("start") << QStringLiteral("--cwd") << workDir;
    else if (base == QLatin1String("kitty"))
        args << QStringLiteral("--directory") << workDir;
    else if (base == QLatin1String("qterminal") || base == QLatin1String("tilix") ||
             base == QLatin1String("blackbox") || base == QLatin1String("deepin-terminal"))
        args << QStringLiteral("-w") << workDir;
    else if (base == QLatin1String("lxterminal") || base == QLatin1String("foot") ||
             base == QLatin1String("footclient") || base == QLatin1String("ghostty") ||
             base == QLatin1String("kgx"))
        args << (QStringLiteral("--working-directory=") + workDir);
    else if (base == QLatin1String("konsole"))
        args << QStringLiteral("--workdir") << workDir;
    else if (base == QLatin1String("alacritty") || base == QLatin1String("ptyxis") ||
             base == QLatin1String("gnome-terminal") || base == QLatin1String("xfce4-terminal") ||
             base == QLatin1String("mate-terminal") || base == QLatin1String("terminator") ||
             base == QLatin1String("rio"))
        args << QStringLiteral("--working-directory") << workDir;
    else if (base == QLatin1String("sakura") || base == QLatin1String("terminology"))
        args << QStringLiteral("-d") << workDir;
    else if (base == QLatin1String("roxterm"))
        args << (QStringLiteral("--directory=") + workDir);

    if (QProcess::startDetached(exe, args, workDir))
        return true;

    if (!args.isEmpty() && QProcess::startDetached(exe, {}, workDir))
        return true;

    emit errorMessage(QStringLiteral("No terminal emulator found on PATH"));
    return false;
}

QVariantList MimeApps::detectInstalledTerminals() {
    QVariantList result;
    QSet<QString> seenCanonPaths;
    QSet<QString> seenIds;

    const bool ru = I18n::instance()->isRussian();
    const QList<DesktopApp> apps = scanDesktopApps(false);
    for (const DesktopApp& app : apps) {
        if (!app.categories.contains(QLatin1String("TerminalEmulator"), Qt::CaseInsensitive))
            continue;
        if (isOwnNestDesktopId(app.id) ||
            app.id.compare(QLatin1String("dev.nest.Terminal.desktop"), Qt::CaseInsensitive) == 0)
            continue;
        if (app.id.endsWith(QLatin1String("-server.desktop"), Qt::CaseInsensitive))
            continue;

        const QStringList rawTokens = splitCommandLine(app.exec);
        QStringList tokens;
        for (const QString& t : rawTokens) {
            if (!t.startsWith(QLatin1Char('%')))
                tokens.append(t);
        }
        if (tokens.isEmpty())
            continue;
        if (tokens.contains(QLatin1String("--server")) ||
            tokens.contains(QLatin1String("--daemon")) ||
            tokens.contains(QLatin1String("+open")))
            continue;

        QString binToken;
        for (int i = 0; i < tokens.size(); ++i) {
            const QString& tk = tokens[i];
            if (i == 0 && (tk == QLatin1String("env") || tk == QLatin1String("/usr/bin/env")))
                continue;
            if (tk.contains(QLatin1Char('=')) && !tk.startsWith(QLatin1Char('-')) && !tk.startsWith(QLatin1Char('/')))
                continue;
            binToken = tk;
            break;
        }
        if (binToken.isEmpty())
            continue;

        const QString resolvedExe = resolveTerminalCandidate(binToken);
        if (resolvedExe.isEmpty())
            continue;

        const QString displayName = (ru && !app.nameRu.isEmpty()) ? app.nameRu : app.name;
        QString id;
        if (QFileInfo(resolvedExe).baseName().toLower() == QLatin1String("flatpak")) {
            id = app.id;
            if (seenIds.contains(id))
                continue;
            seenIds.insert(id);
        } else {
            QString canon = QFileInfo(resolvedExe).canonicalFilePath();
            if (canon.isEmpty())
                canon = resolvedExe;
            if (seenCanonPaths.contains(canon))
                continue;
            seenCanonPaths.insert(canon);

            const QString fname = QFileInfo(resolvedExe).fileName();
            id = (QStandardPaths::findExecutable(fname) == resolvedExe) ? fname : resolvedExe;
            if (seenIds.contains(id))
                continue;
            seenIds.insert(id);
        }

        result.append(QVariantMap{
            { QStringLiteral("id"), id },
            { QStringLiteral("name"), displayName },
            { QStringLiteral("exec"), resolvedExe },
        });
    }

    static const QStringList kKnownBins = {
        QStringLiteral("foot"),
        QStringLiteral("alacritty"),
        QStringLiteral("ghostty"),
        QStringLiteral("wezterm"),
        QStringLiteral("konsole"),
        QStringLiteral("gnome-terminal"),
        QStringLiteral("kgx"),
        QStringLiteral("ptyxis"),
        QStringLiteral("xfce4-terminal"),
        QStringLiteral("kitty"),
        QStringLiteral("mate-terminal"),
        QStringLiteral("lxterminal"),
        QStringLiteral("qterminal"),
        QStringLiteral("tilix"),
        QStringLiteral("terminator"),
        QStringLiteral("rio"),
        QStringLiteral("sakura"),
        QStringLiteral("contour"),
        QStringLiteral("tabby"),
        QStringLiteral("blackbox"),
        QStringLiteral("warp-terminal"),
        QStringLiteral("urxvt"),
        QStringLiteral("st"),
        QStringLiteral("xterm"),
    };
    for (const QString& bin : kKnownBins) {
        const QString exe = QStandardPaths::findExecutable(bin);
        if (exe.isEmpty())
            continue;
        QString canon = QFileInfo(exe).canonicalFilePath();
        if (canon.isEmpty())
            canon = exe;
        if (seenCanonPaths.contains(canon) || seenIds.contains(bin))
            continue;
        seenCanonPaths.insert(canon);
        seenIds.insert(bin);
        result.append(QVariantMap{
            { QStringLiteral("id"), bin },
            { QStringLiteral("name"), bin },
            { QStringLiteral("exec"), exe },
        });
    }

    std::sort(result.begin(), result.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value(QStringLiteral("name")).toString().compare(
                   b.toMap().value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) < 0;
    });
    return result;
}

QString MimeApps::detectAutoTerminalName() {
    QString exe = findPreferredTerminal();
    if (exe.isEmpty())
        return {};
    if (QFileInfo(exe).baseName().toLower() == QLatin1String("xdg-terminal-exec")) {
        const QString listed = detectXdgTerminalsList();
        if (!listed.isEmpty())
            exe = listed;
    }
    QString canon = QFileInfo(exe).canonicalFilePath();
    if (canon.isEmpty())
        canon = exe;
    const QVariantList terms = detectInstalledTerminals();
    for (const QVariant& v : terms) {
        const QVariantMap m = v.toMap();
        const QString tex = m.value(QStringLiteral("exec")).toString();
        QString tCanon = QFileInfo(tex).canonicalFilePath();
        if (tCanon.isEmpty())
            tCanon = tex;
        if (tCanon == canon)
            return m.value(QStringLiteral("name")).toString();
    }
    return QFileInfo(exe).fileName();
}

} // namespace nest::core
