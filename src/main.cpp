#include <qcommandlineparser.h>
#include <qcoreapplication.h>
#include <qdbusconnection.h>
#include <qdbusconnectioninterface.h>
#include <qdebug.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qfontdatabase.h>
#include <qguiapplication.h>
#include <qicon.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocalsocket.h>
#include <qpixmapcache.h>
#include <qpointer.h>
#include <qqmlapplicationengine.h>
#include <qqmlcomponent.h>
#include <qqmlcontext.h>
#include <qquickwindow.h>
#include <qregularexpression.h>
#include <qstandardpaths.h>
#include <qsurfaceformat.h>
#include <qtimer.h>

#include <cstdio>
#include <cstring>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#ifdef Q_OS_LINUX
#include <sys/prctl.h>
#endif

#include "core/appcontroller.hpp"
#include "core/archivehelper.hpp"
#include "core/filemanager1service.hpp"
#include "core/i18n.hpp"
#include "core/pluginmanager.hpp"
#include "core/portalservice.hpp"
#include "core/thumbnailprovider.hpp"
#include "core/windowlaunchconfig.hpp"
#include "core/wmhelper.hpp"
#include "theme/colours.hpp"
#include "theme/tokens.hpp"

namespace {

void collectSpecToken(const QString& rawToken, QStringList* outExts, bool* outWildcard) {
    const QString t = rawToken.trimmed();
    if (t.isEmpty())
        return;
    if (t.startsWith(QLatin1String("glob:"), Qt::CaseInsensitive)) {
        const QString collapsed = nest::core::PortalService::collapseCaseBrackets(t.mid(5).trimmed().toLower());
        if (collapsed == QLatin1String("*") || collapsed == QLatin1String("*.*")) {
            *outWildcard = true;
            return;
        }
        if (!collapsed.isEmpty())
            outExts->append(QStringLiteral("glob:") + collapsed);
        return;
    }
    nest::core::PortalService::normalizeGlobPattern(t, outExts, outWildcard);
}

QVariantList parseFilterSpecs(const QString& spec) {
    QVariantList out;
    if (spec.trimmed().isEmpty())
        return out;

    if (spec.contains(QLatin1Char('|'))) {
        const QStringList groups = spec.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString& g : groups) {
            const int bar = g.indexOf(QLatin1Char('|'));
            if (bar < 0)
                continue;
            const QString label = g.left(bar).trimmed();
            const QStringList rawExts = g.mid(bar + 1).split(QLatin1Char(','), Qt::SkipEmptyParts);
            QStringList exts;
            bool wildcard = false;
            for (const QString& e : rawExts)
                collectSpecToken(e, &exts, &wildcard);
            if (!wildcard && !label.isEmpty() && !exts.isEmpty()) {
                out.append(QVariantMap{
                    { QStringLiteral("label"), label },
                    { QStringLiteral("extensions"), exts },
                });
            }
        }
        return out;
    }

    // Qt / Zenity / Electron style fallback: "Images (*.png *.jpg);;All Files (*)"
    const QStringList groups = spec.split(QStringLiteral(";;"), Qt::SkipEmptyParts);
    static const QRegularExpression kWsOrComma(QStringLiteral("[\\s,;]+"));
    for (const QString& g : groups) {
        const int lp = g.lastIndexOf(QLatin1Char('('));
        const int rp = g.lastIndexOf(QLatin1Char(')'));
        if (lp < 0 || rp <= lp)
            continue;
        const QString label = g.left(lp).trimmed();
        const QString inner = g.mid(lp + 1, rp - lp - 1).trimmed();
        const QStringList rawPats = inner.split(kWsOrComma, Qt::SkipEmptyParts);
        QStringList exts;
        bool wildcard = false;
        for (const QString& pat : rawPats)
            collectSpecToken(pat, &exts, &wildcard);
        if (!wildcard && !label.isEmpty() && !exts.isEmpty()) {
            out.append(QVariantMap{
                { QStringLiteral("label"), label },
                { QStringLiteral("extensions"), exts },
            });
        }
    }
    return out;
}

} // namespace

int main(int argc, char* argv[]) {
    bool isPortalDaemon = false;
    bool isFileManager1Daemon = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--portal") == 0)
            isPortalDaemon = true;
        else if (std::strcmp(argv[i], "--filemanager1") == 0)
            isFileManager1Daemon = true;
    }
    if (isPortalDaemon || isFileManager1Daemon) {
#ifdef Q_OS_LINUX
        prctl(PR_SET_NAME, isPortalDaemon ? "nest-portal" : "nest-dbus", 0, 0, 0);
#endif
        QCoreApplication coreApp(argc, argv);
        coreApp.setApplicationName(QStringLiteral("nest"));
        coreApp.setOrganizationName(QStringLiteral("nest"));
        coreApp.setApplicationVersion(QStringLiteral("1.2.0"));
        if (isPortalDaemon) {
            nest::core::PortalService portal;
            if (!portal.start())
                return 1;
            return coreApp.exec();
        }
        nest::core::FileManager1Service fm1(true);
        if (!fm1.start())
            return 1;
        return coreApp.exec();
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("nest — Material 3 Expressive File Manager for Linux"));
    const QCommandLineOption helpOpt = parser.addHelpOption();
    const QCommandLineOption versionOpt = parser.addVersionOption();
    QCommandLineOption newWindowOpt(QStringList{ QStringLiteral("n"), QStringLiteral("new-window") },
        QStringLiteral("Open a new window instead of reusing an existing instance."));
    parser.addOption(newWindowOpt);
    QCommandLineOption mediaOpt(QStringLiteral("media"),
        QStringLiteral("Open a photo or video directly in standalone media mode."), QStringLiteral("file"));
    parser.addOption(mediaOpt);
    QCommandLineOption textOpt(QStringLiteral("text"),
        QStringLiteral("Open a text file directly in standalone editor mode."), QStringLiteral("file"));
    parser.addOption(textOpt);
    QCommandLineOption audioOpt(QStringLiteral("audio"),
        QStringLiteral("Open an audio file directly in standalone player mode."), QStringLiteral("file"));
    parser.addOption(audioOpt);
    QCommandLineOption tabStateOpt(QStringLiteral("tab-state"),
        QStringLiteral("Serialized JSON viewer state for detached windows."), QStringLiteral("json"));
    tabStateOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(tabStateOpt);
    QCommandLineOption pluginViewerOpt(QStringLiteral("plugin-viewer"),
        QStringLiteral("Open file with a specific plugin viewer (<pluginId>:<viewerId>)."), QStringLiteral("id"));
    parser.addOption(pluginViewerOpt);
    QCommandLineOption pluginPageOpt(QStringLiteral("plugin-page"),
        QStringLiteral("Open a plugin page URI (plugin://<pluginId>/<pageId>)."), QStringLiteral("uri"));
    parser.addOption(pluginPageOpt);
    QCommandLineOption standaloneOpt(QStringLiteral("standalone"),
        QStringLiteral("Launch plugin page in a standalone window."));
    parser.addOption(standaloneOpt);
    QCommandLineOption windowTitleOpt(QStringLiteral("window-title"),
        QStringLiteral("Custom window title for standalone plugin window."), QStringLiteral("title"));
    windowTitleOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(windowTitleOpt);
    QCommandLineOption windowIconOpt(QStringLiteral("window-icon"),
        QStringLiteral("Custom window icon for standalone plugin window."), QStringLiteral("icon"));
    windowIconOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(windowIconOpt);
    QCommandLineOption posOpt(QStringLiteral("pos"), QStringLiteral("Initial playback position in ms."), QStringLiteral("ms"));
    posOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(posOpt);
    QCommandLineOption mutedOpt(QStringLiteral("muted"), QStringLiteral("Start video playback muted."));
    mutedOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(mutedOpt);
    QCommandLineOption dumpShotOpt(QStringLiteral("dump-screenshot"),
        QStringLiteral("Save initial window frame to PNG and exit."), QStringLiteral("file"));
    parser.addOption(dumpShotOpt);
    QCommandLineOption dumpActionOpt(QStringLiteral("dump-action"),
        QStringLiteral("Internal screenshot verification action."), QStringLiteral("action"));
    dumpActionOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(dumpActionOpt);

    QCommandLineOption savePickerOpt(QStringLiteral("save"),
        QStringLiteral("Open standalone Save file/folder picker dialog."));
    parser.addOption(savePickerOpt);
    QCommandLineOption openPickerOpt(QStringLiteral("open"),
        QStringLiteral("Open standalone Open/Upload file picker dialog."));
    parser.addOption(openPickerOpt);
    QCommandLineOption multipleOpt(QStringLiteral("multiple"),
        QStringLiteral("Allow selecting multiple files or folders in --open picker mode."));
    parser.addOption(multipleOpt);
    QCommandLineOption directoryOpt(QStringLiteral("directory"),
        QStringLiteral("Select directories instead of files in --open picker mode."));
    parser.addOption(directoryOpt);
    QCommandLineOption extractModeOpt(QStringLiteral("extract-mode"),
        QStringLiteral("Use Save picker window as archive extraction destination selector."));
    parser.addOption(extractModeOpt);
    QCommandLineOption suggestedNameOpt(QStringLiteral("suggested-name"),
        QStringLiteral("Suggested filename or folder name in --save picker mode."), QStringLiteral("name"));
    parser.addOption(suggestedNameOpt);
    QCommandLineOption titleOpt(QStringLiteral("title"),
        QStringLiteral("Custom dialog window title in picker mode."), QStringLiteral("title"));
    parser.addOption(titleOpt);
    QCommandLineOption acceptLabelOpt(QStringLiteral("accept-label"),
        QStringLiteral("Custom confirmation button label in picker mode."), QStringLiteral("label"));
    parser.addOption(acceptLabelOpt);
    QCommandLineOption filtersOpt(QStringLiteral("filters"),
        QStringLiteral("Semicolon-separated filters e.g. \"Images|png,jpg;Text|txt,md\"."), QStringLiteral("spec"));
    parser.addOption(filtersOpt);
    QCommandLineOption filterIndexOpt(QStringLiteral("filter-index"),
        QStringLiteral("Initial selected filter index in picker mode."), QStringLiteral("index"));
    filterIndexOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(filterIndexOpt);
    QCommandLineOption parentWindowOpt(QStringLiteral("parent-window"),
        QStringLiteral("XDG Foreign / X11 parent window identifier for modal/picker association."), QStringLiteral("handle"));
    parentWindowOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(parentWindowOpt);
    QCommandLineOption viewModeOpt(QStringLiteral("view-mode"),
        QStringLiteral("Initial folder view mode (grid or list) for new windows."), QStringLiteral("mode"));
    viewModeOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(viewModeOpt);
    QCommandLineOption resultFileOpt(QStringLiteral("result-file"),
        QStringLiteral("Write selected picker paths to this file on confirm."), QStringLiteral("path"));
    parser.addOption(resultFileOpt);
    QCommandLineOption revealOpt(QStringLiteral("reveal"),
        QStringLiteral("Reveal specified file or folder in its parent directory."), QStringLiteral("path"));
    parser.addOption(revealOpt);
    QCommandLineOption propsOpt(QStringLiteral("properties"),
        QStringLiteral("Open Properties dialog for specified path."), QStringLiteral("path"));
    parser.addOption(propsOpt);
    QCommandLineOption portalOpt(QStringLiteral("portal"),
        QStringLiteral("Run XDG Desktop Portal FileChooser backend service."));
    parser.addOption(portalOpt);
    QCommandLineOption fm1Opt(QStringLiteral("filemanager1"),
        QStringLiteral("Run org.freedesktop.FileManager1 D-Bus helper service."));
    parser.addOption(fm1Opt);
    parser.addPositionalArgument(QStringLiteral("paths"), QStringLiteral("Directories or file to open"),
        QStringLiteral("[paths...]"));

    QStringList rawArgs;
    rawArgs.reserve(argc);
    for (int i = 0; i < argc; ++i)
        rawArgs.append(QString::fromLocal8Bit(argv[i]));

    const bool parsedOk = parser.parse(rawArgs);
    const bool cliMetaRequested = !parsedOk || parser.isSet(helpOpt) || parser.isSet(versionOpt);

    const bool isSavePicker = parsedOk && parser.isSet(savePickerOpt);
    const bool isOpenPicker = parsedOk && parser.isSet(openPickerOpt);
    const QString pickerMode = isSavePicker ? QStringLiteral("save") : (isOpenPicker ? QStringLiteral("open") : QString());
    const bool isPicker = !pickerMode.isEmpty();

    auto normalizeLocalArg = [](QString p) -> QString {
        if (p.startsWith(QLatin1String("file://")))
            p = QUrl(p).toLocalFile();
        const QFileInfo fi(p);
        return fi.exists() ? QDir::cleanPath(fi.absoluteFilePath()) : QString();
    };

    QStringList revealPaths;
    QStringList propsPaths;
    if (parsedOk && !isPicker) {
        for (const QString& raw : parser.values(revealOpt)) {
            const QString clean = normalizeLocalArg(raw);
            if (!clean.isEmpty())
                revealPaths.append(clean);
        }
        for (const QString& raw : parser.values(propsOpt)) {
            const QString clean = normalizeLocalArg(raw);
            if (!clean.isEmpty())
                propsPaths.append(clean);
        }
    }

    const bool explicitRevealOrProps = !revealPaths.isEmpty() || !propsPaths.isEmpty();
    QString mediaPath;
    if (parsedOk && !isPicker && !explicitRevealOrProps && parser.isSet(mediaOpt)) {
        QString p = parser.value(mediaOpt);
        if (p.startsWith(QLatin1String("file://")))
            p = QUrl(p).toLocalFile();
        const QFileInfo fi(p);
        if (fi.exists() && !fi.isDir())
            mediaPath = fi.absoluteFilePath();
    }

    QString textPath;
    if (parsedOk && !isPicker && !explicitRevealOrProps && parser.isSet(textOpt) && mediaPath.isEmpty()) {
        QString p = parser.value(textOpt);
        if (p.startsWith(QLatin1String("file://")))
            p = QUrl(p).toLocalFile();
        const QFileInfo fi(p);
        if (fi.exists() && !fi.isDir())
            textPath = fi.absoluteFilePath();
    }

    QString audioPath;
    bool audioStandalone = false;
    if (parsedOk && !isPicker && !explicitRevealOrProps && parser.isSet(audioOpt) && mediaPath.isEmpty() && textPath.isEmpty()) {
        QString p = parser.value(audioOpt);
        if (p.startsWith(QLatin1String("file://")))
            p = QUrl(p).toLocalFile();
        const QFileInfo fi(p);
        if (fi.exists() && !fi.isDir()) {
            audioPath = fi.absoluteFilePath();
            audioStandalone = true;
        }
    }

    QVariantMap startupTabState;
    if (parsedOk && !isPicker && parser.isSet(tabStateOpt)) {
        const QJsonDocument stDoc = QJsonDocument::fromJson(parser.value(tabStateOpt).toUtf8());
        if (stDoc.isObject())
            startupTabState = stDoc.object().toVariantMap();
    }

    QString pluginViewerKey = (parsedOk && !isPicker && !explicitRevealOrProps) ? parser.value(pluginViewerOpt).trimmed() : QString();
    QString pluginFilePath;
    QString pluginPageUri = (parsedOk && !isPicker) ? parser.value(pluginPageOpt).trimmed() : QString();
    bool pluginStandalone = parsedOk && !isPicker && parser.isSet(standaloneOpt) && !pluginPageUri.isEmpty();
    const QString customWinTitle = (parsedOk && !isPicker) ? parser.value(windowTitleOpt).trimmed() : QString();
    const QString customWinIcon = (parsedOk && !isPicker) ? parser.value(windowIconOpt).trimmed() : QString();

    bool openedExternalMediaFile = false;
    QStringList startPaths;
    if (parsedOk) {
        const QStringList posArgs = parser.positionalArguments();
        for (const QString& arg : posArgs) {
            if (arg.startsWith(QLatin1String("plugin://")) && pluginPageUri.isEmpty() && !isPicker) {
                pluginPageUri = arg;
                continue;
            }
            if (arg == QLatin1String("trash:///") || arg == QLatin1String("trash://")) {
                startPaths.append(QStringLiteral("trash:///"));
                continue;
            }
            if (arg == QLatin1String("recent:///") || arg == QLatin1String("recent://")) {
                startPaths.append(QStringLiteral("recent:///"));
                continue;
            }
            if (!explicitRevealOrProps && nest::core::ArchiveHelper::isArchiveUri(arg)) {
                startPaths.append(arg);
                continue;
            }
            QString p = arg;
            if (p.startsWith(QLatin1String("file://")))
                p = QUrl(p).toLocalFile();
            const QFileInfo fi(p);
            if (fi.exists()) {
                if (isPicker) {
                    startPaths.append(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath());
                } else if (explicitRevealOrProps) {
                    startPaths.append(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath());
                } else if (!pluginViewerKey.isEmpty() && posArgs.size() == 1 && !fi.isDir()) {
                    pluginFilePath = fi.absoluteFilePath();
                    openedExternalMediaFile = true;
                    startPaths.append(fi.absolutePath());
                } else if (mediaPath.isEmpty() && textPath.isEmpty() && audioPath.isEmpty() && posArgs.size() == 1 &&
                           !fi.isDir()) {
                    const QString abs = fi.absoluteFilePath();
                    if (nest::core::ArchiveHelper::isArchiveFile(abs)) {
                        startPaths.append(nest::core::ArchiveHelper::makeArchiveUri(abs));
                        continue;
                    }
                    const QVariantMap pvMatch = nest::core::PluginManager::matchViewerManifestOnly(abs);
                    const bool isBuiltinAudio = nest::core::AppController::isAudioMediaFile(abs);
                    const bool isBuiltinVisual = nest::core::AppController::isVisualMediaFile(abs);
                    const bool isBuiltinText = nest::core::AppController::isTextFile(abs);
                    const bool isAnyBuiltin = isBuiltinAudio || isBuiltinVisual || isBuiltinText;
                    const bool pvWins = !pvMatch.isEmpty() && (
                        pvMatch.value(QStringLiteral("userSelected")).toBool() ||
                        pvMatch.value(QStringLiteral("overrideBuiltin")).toBool() ||
                        !isAnyBuiltin);

                    if (pvWins) {
                        pluginViewerKey = pvMatch.value(QStringLiteral("key")).toString();
                        pluginFilePath = abs;
                        openedExternalMediaFile = true;
                    } else if (isBuiltinAudio) {
                        audioPath = abs;
                        audioStandalone = true;
                        openedExternalMediaFile = true;
                    } else if (isBuiltinVisual) {
                        mediaPath = abs;
                        openedExternalMediaFile = true;
                    } else if (isBuiltinText) {
                        textPath = abs;
                        openedExternalMediaFile = true;
                    } else {
                        // Unsupported file opened externally: open parent folder and select/highlight the file
                        revealPaths.append(abs);
                    }
                    startPaths.append(fi.absolutePath());
                } else {
                    if (!fi.isDir())
                        revealPaths.append(fi.absoluteFilePath());
                    startPaths.append(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath());
                }
            }
        }
    }
    if (!mediaPath.isEmpty() && startPaths.isEmpty())
        startPaths.append(QFileInfo(mediaPath).absolutePath());
    if (!textPath.isEmpty() && startPaths.isEmpty())
        startPaths.append(QFileInfo(textPath).absolutePath());
    if (!audioPath.isEmpty() && startPaths.isEmpty())
        startPaths.append(QFileInfo(audioPath).absolutePath());
    if (!pluginFilePath.isEmpty() && startPaths.isEmpty())
        startPaths.append(QFileInfo(pluginFilePath).absolutePath());
    if (!pluginPageUri.isEmpty() && !pluginStandalone && startPaths.isEmpty()) {
        QString uriWithCwd = pluginPageUri;
        startPaths.append(uriWithCwd);
    }
    if (!revealPaths.isEmpty() && startPaths.isEmpty())
        startPaths.append(QFileInfo(revealPaths.first()).absolutePath());
    if (!propsPaths.isEmpty() && startPaths.isEmpty())
        startPaths.append(QFileInfo(propsPaths.first()).absolutePath());

    const QString winMode = isPicker ? QStringLiteral("balanced") : nest::core::AppController::readSavedWindowMode();
    if (winMode == QLatin1String("single"))
        audioStandalone = false;
    if (!isPicker && !pluginPageUri.isEmpty() && winMode == QLatin1String("multi"))
        pluginStandalone = true;

    const int posMs = (parsedOk && parser.isSet(posOpt)) ? qMax(0, parser.value(posOpt).toInt()) : 0;
    const bool startMuted = parsedOk && parser.isSet(mutedOpt);
    const QString dumpPath = parsedOk ? parser.value(dumpShotOpt) : QString();
    const QString dumpAction = parsedOk ? parser.value(dumpActionOpt) : QString();

    const bool hasPluginViewerStandalone = !isPicker && (winMode != QLatin1String("single")) && !pluginFilePath.isEmpty();
    const bool anyStandalone = !isPicker && (
        pluginStandalone || hasPluginViewerStandalone ||
        ((winMode != QLatin1String("single")) && (!mediaPath.isEmpty() || !textPath.isEmpty() || audioStandalone)));
    const QString initialRole = isPicker ? QStringLiteral("picker")
        : (pluginStandalone || hasPluginViewerStandalone ? QStringLiteral("plugin")
            : (anyStandalone ? QStringLiteral("media") : QStringLiteral("explorer")));
    const QString initialSub = pluginStandalone ? QStringLiteral("page")
        : (hasPluginViewerStandalone ? QStringLiteral("viewer")
            : (audioStandalone ? QStringLiteral("audio")
                : (!textPath.isEmpty() ? QStringLiteral("text") : (!mediaPath.isEmpty() ? QStringLiteral("media") : QString()))));

    QJsonObject launchCfgJson;
    if (!startPaths.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupPaths"), QJsonArray::fromStringList(startPaths));
    if (parsedOk && !parser.value(viewModeOpt).isEmpty())
        launchCfgJson.insert(QStringLiteral("startupViewMode"), parser.value(viewModeOpt));
    if (!revealPaths.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupRevealPaths"), QJsonArray::fromStringList(revealPaths));
    if (!propsPaths.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupPropertiesPaths"), QJsonArray::fromStringList(propsPaths));
    if (!mediaPath.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupMediaPath"), mediaPath);
    if (posMs > 0)
        launchCfgJson.insert(QStringLiteral("startupMediaPosMs"), posMs);
    if (startMuted)
        launchCfgJson.insert(QStringLiteral("startupMediaMuted"), true);
    if (!audioPath.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupAudioPath"), audioPath);
    if (audioStandalone)
        launchCfgJson.insert(QStringLiteral("startupAudioStandalone"), true);
    if (!textPath.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupTextPath"), textPath);
    if (!pluginViewerKey.isEmpty() && !pluginFilePath.isEmpty()) {
        launchCfgJson.insert(QStringLiteral("startupPluginViewerId"), pluginViewerKey);
        launchCfgJson.insert(QStringLiteral("startupPluginFilePath"), pluginFilePath);
        if (hasPluginViewerStandalone)
            launchCfgJson.insert(QStringLiteral("startupStandalonePlugin"), true);
    }
    if (!pluginPageUri.isEmpty()) {
        launchCfgJson.insert(QStringLiteral("startupPluginPageUri"), pluginPageUri);
        if (pluginStandalone)
            launchCfgJson.insert(QStringLiteral("startupStandalonePlugin"), true);
    }
    if (!customWinTitle.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupWindowTitle"), customWinTitle);
    if (!customWinIcon.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupWindowIcon"), customWinIcon);
    if (!startupTabState.isEmpty())
        launchCfgJson.insert(QStringLiteral("startupTabState"), QJsonObject::fromVariantMap(startupTabState));
    if (isPicker) {
        bool okIdx = false;
        const int parsedIdx = parser.isSet(filterIndexOpt) ? parser.value(filterIndexOpt).toInt(&okIdx) : 0;
        const int initialFilterIdx = (okIdx && parsedIdx >= 0) ? parsedIdx : 0;
        launchCfgJson.insert(QStringLiteral("pickerMode"), pickerMode);
        if (parser.isSet(multipleOpt))
            launchCfgJson.insert(QStringLiteral("pickerMultiple"), true);
        if (parser.isSet(directoryOpt))
            launchCfgJson.insert(QStringLiteral("pickerDirectory"), true);
        if (parser.isSet(extractModeOpt))
            launchCfgJson.insert(QStringLiteral("pickerExtractMode"), true);
        if (!parser.value(suggestedNameOpt).isEmpty())
            launchCfgJson.insert(QStringLiteral("pickerSuggestedName"), parser.value(suggestedNameOpt));
        if (!parser.value(titleOpt).isEmpty())
            launchCfgJson.insert(QStringLiteral("pickerTitle"), parser.value(titleOpt));
        if (!parser.value(acceptLabelOpt).isEmpty())
            launchCfgJson.insert(QStringLiteral("pickerAcceptLabel"), parser.value(acceptLabelOpt));
        const QVariantList filters = parseFilterSpecs(parser.value(filtersOpt));
        if (!filters.isEmpty())
            launchCfgJson.insert(QStringLiteral("pickerFilters"), QJsonArray::fromVariantList(filters));
        if (initialFilterIdx > 0)
            launchCfgJson.insert(QStringLiteral("pickerInitialFilterIndex"), initialFilterIdx);
        if (!parser.value(parentWindowOpt).isEmpty())
            launchCfgJson.insert(QStringLiteral("pickerParentWindow"), parser.value(parentWindowOpt));
        if (!parser.value(resultFileOpt).isEmpty())
            launchCfgJson.insert(QStringLiteral("pickerResultFile"), parser.value(resultFileOpt));
    }
    launchCfgJson.insert(QStringLiteral("windowRole"), initialRole);
    if (!initialSub.isEmpty())
        launchCfgJson.insert(QStringLiteral("windowSubRole"), initialSub);

    // Pre-GUI IPC fast path (zero QGuiApplication/GPU overhead when a warm host process exists)
    if (!cliMetaRequested && dumpPath.isEmpty()) {
        if (!isPicker) {
            QStringList ipcPayload;
            if (!revealPaths.isEmpty()) {
                for (const QString& p : std::as_const(revealPaths))
                    ipcPayload.append(QStringLiteral("__REVEAL__:") + p);
            } else if (!propsPaths.isEmpty()) {
                for (const QString& p : std::as_const(propsPaths))
                    ipcPayload.append(QStringLiteral("__PROPS__:") + p);
            } else if (!pluginFilePath.isEmpty()) {
                ipcPayload = QStringList{ QStringLiteral("__OPEN_PLUGIN_VIEWER__:") + pluginViewerKey + QLatin1Char('|') + pluginFilePath };
            } else if (!pluginPageUri.isEmpty()) {
                ipcPayload = QStringList{ QStringLiteral("__OPEN_PLUGIN_PAGE__:") + pluginPageUri };
            } else if (!mediaPath.isEmpty()) {
                ipcPayload = QStringList{ QStringLiteral("__OPEN_MEDIA__:") + mediaPath };
            } else if (!audioPath.isEmpty()) {
                ipcPayload = QStringList{ QStringLiteral("__OPEN_AUDIO__:") + audioPath };
            } else if (!textPath.isEmpty()) {
                ipcPayload = QStringList{ QStringLiteral("__OPEN_TEXT__:") + textPath };
            } else {
                ipcPayload = startPaths.isEmpty() ? QStringList{ QStringLiteral("__FOCUS__") } : startPaths;
            }

            const bool hasRevealOrProps = !revealPaths.isEmpty() || !propsPaths.isEmpty();
            bool shouldTryReuseExplorer = false;
            if (pluginStandalone)
                shouldTryReuseExplorer = false;
            else if (winMode == QLatin1String("single"))
                shouldTryReuseExplorer = true;
            else
                shouldTryReuseExplorer = hasRevealOrProps;

            if (shouldTryReuseExplorer && nest::core::AppController::trySendToExistingInstance(ipcPayload))
                return 0;
        }

        int spawnRc = 0;
        QStringList spawnPaths;
        if (nest::core::AppController::trySpawnWindowInExistingProcess(launchCfgJson, isPicker, &spawnRc, &spawnPaths)) {
            if (isPicker && spawnRc == 0) {
                for (const QString& c : std::as_const(spawnPaths))
                    std::fprintf(stdout, "%s\n", c.toUtf8().constData());
                std::fflush(stdout);
            }
            return spawnRc;
        }
    }

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    if (qEnvironmentVariableIsEmpty("PULSE_PROP_application.name"))
        qputenv("PULSE_PROP_application.name", "nest");
    if (qEnvironmentVariableIsEmpty("PULSE_PROP_application.icon_name"))
        qputenv("PULSE_PROP_application.icon_name", "dev.nest.FileManager");
    if (qEnvironmentVariableIsEmpty("PULSE_PROP_media.role"))
        qputenv("PULSE_PROP_media.role", "music");
    if (qEnvironmentVariableIsEmpty("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES"))
        qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", ",");
#ifdef __GLIBC__
    mallopt(M_ARENA_MAX, 2);
    mallopt(M_MMAP_THRESHOLD, 128 * 1024);
    mallopt(M_TRIM_THRESHOLD, 128 * 1024);
#endif

    QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
    fmt.setAlphaBufferSize(8);
    fmt.setDepthBufferSize(24);
    fmt.setStencilBufferSize(8);
    QSurfaceFormat::setDefaultFormat(fmt);
    QQuickWindow::setDefaultAlphaBuffer(true);

    QGuiApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(true);
    QPixmapCache::setCacheLimit(2048);
    app.setApplicationName(QStringLiteral("nest"));
    app.setOrganizationName(QStringLiteral("nest"));
    app.setApplicationVersion(QStringLiteral("1.2.0"));
    app.setDesktopFileName(QStringLiteral("dev.nest.FileManager"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/dev.nest.FileManager.svg")));
    if (!customWinIcon.isEmpty()) {
        if (QFileInfo::exists(customWinIcon))
            app.setWindowIcon(QIcon(customWinIcon));
        else if (QIcon::hasThemeIcon(customWinIcon))
            app.setWindowIcon(QIcon::fromTheme(customWinIcon));
    }
    if (pluginStandalone && pluginPageUri.startsWith(QLatin1String("plugin://dev.nest.terminal")))
        app.setDesktopFileName(QStringLiteral("dev.nest.Terminal"));

    if (cliMetaRequested)
        parser.process(app);

    auto loadBundledFont = [](const QString& fileName) {
        const QString appDir = QCoreApplication::applicationDirPath();
        const QString canonicalDir = QFileInfo(QCoreApplication::applicationFilePath()).canonicalPath();
        QStringList candidates;
        auto addDir = [&](const QString& dir) {
            if (dir.isEmpty())
                return;
            candidates << QDir::cleanPath(dir + QStringLiteral("/../share/nest/fonts/") + fileName);
            candidates << QDir::cleanPath(dir + QStringLiteral("/../data/fonts/") + fileName);
        };
        addDir(appDir);
        if (canonicalDir != appDir)
            addDir(canonicalDir);
        for (const QString& dataDir : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            candidates << QDir::cleanPath(dataDir + QStringLiteral("/nest/fonts/") + fileName);
        candidates << QStringLiteral("/usr/local/share/nest/fonts/") + fileName;
        candidates << QStringLiteral("/usr/share/nest/fonts/") + fileName;
        candidates.removeDuplicates();
        for (const QString& p : candidates) {
            if (QFileInfo::exists(p) && QFontDatabase::addApplicationFont(p) >= 0)
                return;
        }
        qWarning() << "nest: failed to load bundled icon font" << fileName;
    };
    loadBundledFont(QStringLiteral("MaterialSymbolsRounded.ttf"));
    loadBundledFont(QStringLiteral("MaterialSymbolsRoundedFilled.ttf"));
    loadBundledFont(QStringLiteral("KittyTuneFlex.ttf"));

    // Initialize singletons after QGuiApplication exists (safe QFontDatabase, D-Bus & QStyleHints)
    Q_UNUSED(nest::core::I18n::instance());
    app.setFont(nest::theme::Tokens::instance()->font()->body()->medium());
    Q_UNUSED(nest::theme::Colours::instance());
    auto* appCtrl = nest::core::AppController::instance();

    if (isPicker && appCtrl->nativeTilingWm() && appCtrl->pickerWindowMode() == QLatin1String("floating"))
        app.setDesktopFileName(QStringLiteral("dev.nest.FileManager.dialog"));

    if (dumpPath.isEmpty()) {
        appCtrl->startIpcServer(initialRole, initialSub);
        if (!isPicker && QDBusConnection::sessionBus().isConnected() &&
            !QDBusConnection::sessionBus().interface()->isServiceRegistered(QStringLiteral("org.freedesktop.FileManager1"))) {
            auto* fm1 = new nest::core::FileManager1Service(false, &app);
            fm1->start();
        }
    }

    QQmlApplicationEngine engine;
    appCtrl->setQmlEngine(&engine);
    engine.addImageProvider(QStringLiteral("nest-icon"), new nest::core::IconProvider());
    engine.addImageProvider(QStringLiteral("nest-thumb"), new nest::core::ThumbnailProvider());
    engine.addImageProvider(QStringLiteral("nest-plugin"), new nest::core::PluginIconProvider());
    nest::core::PluginManager::instance()->initialize(&engine);

    QQmlComponent mainWinComp(&engine, QStringLiteral("Nest.UI"), QStringLiteral("MainWindow"));
    int directPickerExitCode = 0;

    auto spawnWindow = [&](nest::core::WindowLaunchConfig* cfg, QPointer<QLocalSocket> replySocket) -> QQuickWindow* {
        if (!cfg) {
            if (replySocket)
                replySocket->disconnectFromServer();
            return nullptr;
        }
        QQmlEngine::setObjectOwnership(cfg, QQmlEngine::CppOwnership);

        if (mainWinComp.isError()) {
            for (const QQmlError& e : mainWinComp.errors())
                qWarning("QML MainWindow load error: %s", qPrintable(e.toString()));
            if (replySocket)
                replySocket->disconnectFromServer();
            delete cfg;
            return nullptr;
        }

        QObject* obj = mainWinComp.createWithInitialProperties(
            { { QStringLiteral("winCfg"), QVariant::fromValue(static_cast<QObject*>(cfg)) } });
        auto* rootWin = qobject_cast<QQuickWindow*>(obj);
        if (!rootWin) {
            if (replySocket)
                replySocket->disconnectFromServer();
            delete cfg;
            delete obj;
            return nullptr;
        }

        cfg->setParent(rootWin);
        appCtrl->registerManagedWindow(rootWin, cfg);
        rootWin->setFormat(fmt);

        QObject::connect(cfg, &nest::core::WindowLaunchConfig::pickerFinished, rootWin,
            [rootWin, replySocket, &directPickerExitCode](int exitCode, const QStringList& paths) {
                if (replySocket && replySocket->state() == QLocalSocket::ConnectedState) {
                    QJsonObject doneObj;
                    doneObj.insert(QStringLiteral("exitCode"), exitCode);
                    doneObj.insert(QStringLiteral("paths"), QJsonArray::fromStringList(paths));
                    replySocket->write(QByteArrayLiteral("DONE:") + QJsonDocument(doneObj).toJson(QJsonDocument::Compact) + '\n');
                    replySocket->flush();
                    replySocket->disconnectFromServer();
                } else {
                    directPickerExitCode = exitCode;
                    if (exitCode == 0) {
                        for (const QString& c : paths)
                            std::fprintf(stdout, "%s\n", c.toUtf8().constData());
                        std::fflush(stdout);
                    }
                }
                rootWin->setProperty("forceClosing", true);
                rootWin->close();
            });

        if (cfg->isPickerMode() && appCtrl->nativeTilingWm() && appCtrl->pickerWindowMode() == QLatin1String("floating")) {
            rootWin->setFlag(Qt::Dialog, true);
            rootWin->resize(880, 560);
            rootWin->setMinimumSize(QSize(880, 560));
            rootWin->setMaximumSize(QSize(880, 560));
            rootWin->create();
            nest::core::WmHelper::setTransientParent(rootWin, cfg->pickerParentWindow());
            rootWin->show();
            QTimer::singleShot(180, rootWin, [rootWin]() {
                if (rootWin) {
                    rootWin->setMinimumSize(QSize(520, 400));
                    rootWin->setMaximumSize(QSize(16777215, 16777215));
                }
            });
        } else {
            if (!cfg->isPickerMode())
                rootWin->resize(appCtrl->windowWidth(), appCtrl->windowHeight());
            rootWin->show();
        }

        if (replySocket && replySocket->state() == QLocalSocket::ConnectedState) {
            replySocket->write(QByteArrayLiteral("ACK\n"));
            replySocket->flush();
        }
        return rootWin;
    };

    QObject::connect(appCtrl, &nest::core::AppController::spawnWindowRequested, &app,
        [&](const QJsonObject& cfgObj, QLocalSocket* replySocket) {
            spawnWindow(nest::core::WindowLaunchConfig::fromJson(cfgObj), QPointer<QLocalSocket>(replySocket));
        });

    auto* initialCfg = nest::core::WindowLaunchConfig::fromJson(launchCfgJson);
    QQuickWindow* initialWin = spawnWindow(initialCfg, QPointer<QLocalSocket>());
    if (!initialWin)
        return -1;

    if (!dumpPath.isEmpty()) {
        if (!dumpAction.isEmpty()) {
            QTimer::singleShot(450, initialWin, [initialWin, dumpAction]() {
                QMetaObject::invokeMethod(initialWin, "runDumpAction", Q_ARG(QString, dumpAction));
            });
        }
        QTimer::singleShot(!dumpAction.isEmpty() ? 1600 : 1100, initialWin, [initialWin, dumpPath]() {
            const QImage frame = initialWin->grabWindow();
            frame.save(dumpPath, "PNG");
            initialWin->setProperty("forceClosing", true);
            QCoreApplication::quit();
        });
    }

    const int rc = app.exec();
    return (isPicker && directPickerExitCode != 0) ? directPickerExitCode : rc;
}
